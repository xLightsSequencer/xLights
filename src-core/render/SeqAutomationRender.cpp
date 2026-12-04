/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// Letting a client see the show: render status, a picture of a frame or of
// the layout, the colours of one model's lights, and what a model is and
// where it sits.

#include "SeqAutomationInternal.h"

#include "Element.h"
#include "LayoutRaster.h"
#include "SequenceData.h"
#include "SequenceElements.h"
#include "xLightsShowContext.h"

#include "../models/Model.h"
#include "../models/ModelGroup.h"
#include "../models/ModelManager.h"
#include "../models/ModelScreenLocation.h"
#include "../utils/Base64.h"
#include "../utils/ExternalHooks.h"

#include <algorithm>
#include <fstream>

namespace SeqAuto {

namespace {

// Rows waiting to be rendered (dirty ranges not yet picked up).
std::vector<std::string> DirtyRows(ISeqAutomationHost& host, size_t limit) {
    std::vector<std::string> out;
    SequenceElements& se = Seq(host);
    auto check = [&](Element* el) {
        if (el == nullptr || out.size() >= limit) return;
        int s = -1, e = -1;
        el->GetDirtyRange(s, e);
        if (s != -1) out.push_back(el->GetFullName());
    };
    for (size_t i = 0; i < se.GetElementCount(); ++i) {
        Element* el = se.GetElement(i);
        check(el);
        if (ModelElement* me = dynamic_cast<ModelElement*>(el)) {
            for (int s = 0; s < me->GetSubModelAndStrandCount(); ++s) check(me->GetSubModel(s));
        }
    }
    return out;
}

bool RenderIdle(ISeqAutomationHost& host, std::vector<std::string>* dirty = nullptr) {
    std::vector<std::string> rows = DirtyRows(host, 50);
    const bool jobsDone = host.Show().IsRenderDone();
    const bool remoteWaiting = host.Show().GetRemoteRenderScheduler().HasDeferred();
    if (dirty != nullptr) *dirty = rows;
    return jobsDone && rows.empty() && !remoteWaiting;
}

// Files are written only for callers trusted with the whole computer.
bool MayWriteFiles(ISeqAutomationHost& host) {
    const auto kind = host.Caller().kind;
    return kind == AutomationCaller::Kind::InProcess || kind == AutomationCaller::Kind::Local;
}

// Puts the PNG in the reply, or writes it to args["file"].
std::optional<SeqAutomationResult> DeliverImage(ISeqAutomationHost& host, const nlohmann::json& args, const xlImage& image,
                                                nlohmann::json& body) {
    std::vector<uint8_t> png;
    if (!image.SaveAsPNG(png)) return Error(500, "Could not encode the image.");
    body["width"] = image.GetWidth();
    body["height"] = image.GetHeight();
    std::string err;
    const std::string file = StringOr(args, "file", "", err);
    if (!err.empty()) return BadArgs(err);
    if (!file.empty()) {
        if (!MayWriteFiles(host)) {
            return Error(403, "Only programs on this computer may write files; leave out 'file' to get the image in the reply.");
        }
        ObtainAccessToURL(file, true);
        std::ofstream out(file, std::ios::binary);
        out.write(reinterpret_cast<const char*>(png.data()), (std::streamsize)png.size());
        if (!out) return Error(500, "Could not write '" + file + "'.");
        body["file"] = file;
    } else {
        body["image"] = Base64::Encode(png.data(), png.size());
        body["mimeType"] = "image/png";
    }
    return std::nullopt;
}

nlohmann::json ModelBoxes(const LayoutRasterResult& r, bool withColour, bool withLit) {
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& m : r.models) {
        nlohmann::json j = nlohmann::json::object();
        j["name"] = m.name;
        j["x"] = m.x;
        j["y"] = m.y;
        j["w"] = m.w;
        j["h"] = m.h;
        j["nodes"] = m.nodes;
        if (withColour) j["colour"] = (std::string)m.colour;
        if (withLit) j["lit"] = m.lit;
        arr.push_back(j);
    }
    return arr;
}

std::optional<SeqAutomationResult> ReadRasterArgs(const nlohmann::json& args, LayoutRasterOptions& o) {
    std::string err;
    const long long width = IntOr(args, "width", 800, err);
    const long long height = IntOr(args, "height", 0, err);
    const long long pointSize = IntOr(args, "pointSize", 0, err);
    o.layoutGroup = StringOr(args, "preview", "Default", err);
    o.showOff = BoolOr(args, "showOff", true, err);
    auto models = GetStringList(args, "models", err);
    const std::string one = StringOr(args, "model", "", err);
    if (!err.empty()) return BadArgs(err);
    if (models) o.models = *models;
    if (!one.empty()) o.models.push_back(one);
    if (width < 16 || width > 4096 || (height != 0 && (height < 16 || height > 4096))) {
        return BadArgs("'width' and 'height' must be 16 to 4096.");
    }
    if (pointSize < 0 || pointSize > 64) {
        return BadArgs("'pointSize' must be 0 to 64.");
    }
    if (pointSize * 2 > width) {
        return BadArgs("'pointSize' can be at most half the 'width'.");
    }
    o.width = (int)width;
    o.height = (int)height;
    o.pointSize = (int)pointSize;
    return std::nullopt;
}

SeqAutomationResult CmdGetRenderStatus(ISeqAutomationHost& host, const nlohmann::json& args) {
    (void)args;
    std::vector<std::string> dirty;
    nlohmann::json body = nlohmann::json::object();
    body["idle"] = RenderIdle(host, &dirty);
    body["pendingRows"] = dirty;
    body["msg"] = body["idle"].get<bool>() ? "Everything is rendered." : "Rendering; poll again in a second or so.";
    return Ok(body);
}

SeqAutomationResult CmdExportFrame(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    auto time = GetInt(args, "time", err);
    const std::string view = StringOr(args, "view", "layout", err);
    if (!err.empty()) return BadArgs(err);
    if (!time) return BadArgs("'time' (ms) is required.");
    if (view != "layout" && view != "buffer") return BadArgs("'view' must be \"layout\" or \"buffer\".");
    if (*time < 0 || *time >= host.SequenceDurationMS()) return BadArgs("'time' is outside the sequence.");
    const SequenceData& data = host.Show().GetSeqData();
    if (!data.IsValidData()) return Error(503, "The sequence has no rendered data yet.");

    LayoutRasterOptions o;
    if (auto bad = ReadRasterArgs(args, o)) return *bad;
    o.bufferView = view == "buffer";
    if (o.bufferView && o.models.size() != 1) return BadArgs("view \"buffer\" needs one 'model'.");
    o.data = &data;
    o.frame = (int)(*time / std::max(1, FrameMS(host)));
    LayoutRasterResult r = RasterizeLayout(host.Show().AllModels, o);
    if (!r.error.empty()) return NotFound(r.error);

    nlohmann::json body = nlohmann::json::object();
    body["time"] = o.frame * FrameMS(host);
    body["frame"] = o.frame;
    body["rendered"] = RenderIdle(host);
    body["models"] = ModelBoxes(r, false, true);
    if (auto bad = DeliverImage(host, args, r.image, body)) return *bad;
    return Ok(body);
}

SeqAutomationResult CmdExportLayoutImage(ISeqAutomationHost& host, const nlohmann::json& args) {
    LayoutRasterOptions o;
    if (auto bad = ReadRasterArgs(args, o)) return *bad;
    LayoutRasterResult r = RasterizeLayout(host.Show().AllModels, o);
    if (!r.error.empty()) return NotFound(r.error);
    nlohmann::json body = nlohmann::json::object();
    body["models"] = ModelBoxes(r, true, false);
    nlohmann::json bounds = nlohmann::json::object();
    bounds["minX"] = r.minX;
    bounds["minY"] = r.minY;
    bounds["maxX"] = r.maxX;
    bounds["maxY"] = r.maxY;
    body["worldBounds"] = bounds;
    if (auto bad = DeliverImage(host, args, r.image, body)) return *bad;
    return Ok(body);
}

SeqAutomationResult CmdGetModelPixels(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    const std::string name = StringOr(args, "model", "", err);
    auto time = GetInt(args, "time", err);
    const int maxNodes = (int)IntOr(args, "maxNodes", 5000, err);
    if (!err.empty()) return BadArgs(err);
    if (name.empty() || !time) return BadArgs("'model' and 'time' (ms) are required.");
    Model* m = host.Show().AllModels[name];
    if (m == nullptr || dynamic_cast<ModelGroup*>(m) != nullptr) return NotFound("No such model: " + name + " (groups aren't supported).");
    const SequenceData& data = host.Show().GetSeqData();
    if (!data.IsValidData()) return Error(503, "The sequence has no rendered data yet.");
    const int frame = (int)(*time / std::max(1, FrameMS(host)));
    if (*time < 0 || frame >= (int)data.NumFrames()) {
        return BadArgs("'time' must be within the sequence (0 to " + std::to_string((long long)data.NumFrames() * FrameMS(host)) + " ms).");
    }
    std::vector<xlColor> colours = ModelFrameColours(*m, data, frame);
    nlohmann::json pixels = nlohmann::json::array();
    int lit = 0;
    for (size_t i = 0; i < colours.size(); ++i) {
        const xlColor& c = colours[i];
        if (c.red || c.green || c.blue) ++lit;
        if ((int)i < maxNodes) pixels.push_back((std::string)c);
    }
    nlohmann::json body = nlohmann::json::object();
    body["model"] = name;
    body["frame"] = frame;
    body["time"] = frame * FrameMS(host);
    body["nodes"] = colours.size();
    body["lit"] = lit;
    body["pixels"] = pixels;
    body["truncated"] = (int)colours.size() > maxNodes;
    body["rendered"] = RenderIdle(host);
    return Ok(body);
}

nlohmann::json Names(const std::vector<std::string>& v) {
    nlohmann::json a = nlohmann::json::array();
    for (const auto& s : v) a.push_back(s);
    return a;
}

nlohmann::json ModelInfo(ISeqAutomationHost& host, Model* m, bool full) {
    nlohmann::json j = nlohmann::json::object();
    j["name"] = m->GetName();
    j["type"] = m->GetDisplayAsString();
    j["layoutGroup"] = m->GetLayoutGroup();
    if (ModelGroup* g = dynamic_cast<ModelGroup*>(m)) {
        j["members"] = Names(g->ModelNames());
        return j;
    }
    j["nodes"] = m->GetNodeCount();
    const ModelScreenLocation& loc = m->GetModelScreenLocation();
    j["center"] = { { "x", loc.GetHcenterPos() }, { "y", loc.GetVcenterPos() }, { "z", loc.GetDcenterPos() } };
    // The extent of its lights in the layout (world units, y up). Two- and
    // three-point locations build the transform TranslatePoint uses here.
    loc.PrepareToDraw(false, false);
    float x0 = 1e30f, y0 = 1e30f, z0 = 1e30f, x1 = -1e30f, y1 = -1e30f, z1 = -1e30f;
    for (uint32_t n = 0; n < m->GetNodeCount(); ++n) {
        std::vector<std::tuple<float, float, float>> pts;
        m->GetNode3DScreenCoords((int)n, pts);
        for (auto [sx, sy, sz] : pts) {
            loc.TranslatePoint(sx, sy, sz);
            x0 = std::min(x0, sx), x1 = std::max(x1, sx);
            y0 = std::min(y0, sy), y1 = std::max(y1, sy);
            z0 = std::min(z0, sz), z1 = std::max(z1, sz);
        }
    }
    if (x0 <= x1) {
        j["bounds"] = { { "minX", x0 }, { "maxX", x1 }, { "minY", y0 }, { "maxY", y1 }, { "minZ", z0 }, { "maxZ", z1 } };
    }
    if (!full) return j;
    const glm::vec3 rot = loc.GetRotation();
    j["rotation"] = { { "x", rot.x }, { "y", rot.y }, { "z", rot.z } };
    j["strings"] = m->GetNumStrings();
    j["channelsPerNode"] = m->GetChanCountPerNode();
    j["firstChannel"] = m->GetFirstChannel() + 1;
    j["stringType"] = m->GetStringType();
    j["controller"] = m->GetControllerName();
    j["buffer"] = { { "width", m->GetDefaultBufferWi() }, { "height", m->GetDefaultBufferHt() } };
    nlohmann::json subs = nlohmann::json::array();
    for (Model* s : m->GetSubModels()) {
        if (s != nullptr) subs.push_back(m->GetName() + "/" + s->GetName());
    }
    j["submodels"] = subs;
    j["groups"] = Names(host.Show().AllModels.GetGroupsContainingModel(m));
    nlohmann::json faces = nlohmann::json::array();
    for (const auto& [face, defs] : m->GetFaceInfo()) faces.push_back(face);
    j["faces"] = faces;
    nlohmann::json states = nlohmann::json::array();
    for (const auto& [state, defs] : m->GetStateInfo()) states.push_back(state);
    j["states"] = states;
    return j;
}

SeqAutomationResult CmdGetModelInfo(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    const std::string one = StringOr(args, "model", "", err);
    auto list = GetStringList(args, "models", err);
    const std::string group = StringOr(args, "preview", "", err);
    if (!err.empty()) return BadArgs(err);
    ModelManager& mm = host.Show().AllModels;
    nlohmann::json out = nlohmann::json::array();
    std::vector<std::string> missing;
    std::vector<std::string> names = list ? *list : std::vector<std::string>{};
    if (!one.empty()) names.push_back(one);
    if (!names.empty()) {
        for (const auto& n : names) {
            Model* m = mm[n];
            if (m == nullptr) {
                missing.push_back(n);
                continue;
            }
            out.push_back(ModelInfo(host, m, true));
        }
    } else {
        // Every model (and group), briefly.
        for (auto it = mm.begin(); it != mm.end(); ++it) {
            Model* m = it->second;
            if (m == nullptr) continue;
            if (!group.empty() && group != "All Models" && m->GetLayoutGroup() != group && m->GetLayoutGroup() != "All Previews") continue;
            out.push_back(ModelInfo(host, m, false));
        }
    }
    nlohmann::json body = nlohmann::json::object();
    body["models"] = out;
    if (!missing.empty()) body["missing"] = missing;
    if (!names.empty() && out.empty()) return NotFound("No such models.");
    return Ok(body);
}

constexpr const char* kRasterProps = R"(
    "width":{"type":"integer","description":"Image width in pixels (16-4096, default 800)."},
    "height":{"type":"integer","description":"Image height; default from the layout's aspect."},
    "preview":{"type":"string","description":"Layout group to draw (default \"Default\", the house preview; \"All Models\" for every model)."},
    "models":{"type":"array","items":{"type":"string"},"description":"Only these models (groups expand to their members)."},
    "model":{"type":"string","description":"Only this model."},
    "pointSize":{"type":"integer","description":"Dot size in pixels, 1 to 64; default from the density."},
    "showOff":{"type":"boolean","description":"Draw unlit lights dimly so the layout shows (default true)."},
    "file":{"type":"string","description":"Write the PNG here instead of returning it (programs on this computer only)."})";

} // namespace

void RegisterRenderCommands(std::vector<SeqAutomationCommand>& out) {
    out.push_back({ "getRenderStatus",
                    "Whether the sequence is fully rendered (idle) or edits are still rendering (pendingRows). Poll after editing "
                    "and before exportFrame / getModelPixels.",
                    nlohmann::json::parse(R"({"type":"object","properties":{}})"), &CmdGetRenderStatus, false, false, true });
    out.push_back({ "exportFrame",
                    "A picture (PNG) of the show at one moment: every light drawn as a dot at its place in the layout (front "
                    "view), coloured from the rendered sequence. Returns the image (MCP: an image you can look at) and each "
                    "model's box in image pixels. view \"buffer\" draws one model's lights on its render grid instead. Check "
                    "getRenderStatus first so recent edits are included (\"rendered\" says whether they were).",
                    nlohmann::json::parse(std::string(R"({"type":"object","properties":{
                        "time":{"type":"integer","description":"Milliseconds from the start."},
                        "view":{"type":"string","enum":["layout","buffer"],"description":"layout (default) or buffer (one model)."},)") +
                                          kRasterProps + R"(},"required":["time"]})"),
                    &CmdExportFrame, false, false, true });
    out.push_back({ "exportLayoutImage",
                    "A picture (PNG) of the layout: every light drawn as a dot at its place (front view), each model in its own "
                    "colour, with each model's box in image pixels and colour, so you can see which models exist and where.",
                    nlohmann::json::parse(std::string(R"({"type":"object","properties":{)") + kRasterProps + R"(}})"),
                    &CmdExportLayoutImage, false, false, false });
    out.push_back({ "getModelPixels",
                    "The colour (#rrggbb) of each light of one model at one moment, from the rendered sequence, in node order.",
                    nlohmann::json::parse(R"({"type":"object","properties":{
                        "model":{"type":"string"},
                        "time":{"type":"integer","description":"Milliseconds from the start."},
                        "maxNodes":{"type":"integer","description":"At most this many colours (default 5000)."}},
                        "required":["model","time"]})"),
                    &CmdGetModelPixels, false, false, true });
    out.push_back({ "getModelInfo",
                    "What models are and where they sit. With model / models: type, light count, centre, rotation and extent "
                    "in the layout (world units, y up), strings, channels, controller, render buffer size, submodels, groups "
                    "containing it, faces and states (groups: their members). With neither: every model briefly (type, "
                    "layout group, light count, centre, extent), optionally only one layout group (preview).",
                    nlohmann::json::parse(R"({"type":"object","properties":{
                        "model":{"type":"string"},
                        "models":{"type":"array","items":{"type":"string"}},
                        "preview":{"type":"string","description":"With neither model nor models: only this layout group."}}})"),
                    &CmdGetModelInfo, false, false, false });
}

} // namespace SeqAuto
