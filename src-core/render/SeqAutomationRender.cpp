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
#include "ViewpointMgr.h"
#include "xLightsShowContext.h"

#include "../media/VideoWriter.h"

#include "ModelGifExporter.h"
#include "../models/DMX/DmxEmitter.h"
#include "../models/DMX/DmxModel.h"
#include "../models/Model.h"
#include "../models/ModelGroup.h"
#include "../models/ModelManager.h"
#include "../models/ModelScreenLocation.h"
#include "../utils/Base64.h"
#include "../utils/ExternalHooks.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <random>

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
        // Timing rows don't render. Models that depend on one are marked dirty
        // themselves, and without any, nothing clears its range.
        if (el != nullptr && el->GetType() == ElementType::ELEMENT_TYPE_TIMING) continue;
        check(el);
        if (ModelElement* me = dynamic_cast<ModelElement*>(el)) {
            for (int s = 0; s < me->GetSubModelAndStrandCount(); ++s) check(me->GetSubModel(s));
        }
    }
    return out;
}

// Files are written only for callers trusted with the whole computer.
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
        if (!CallerMayUseFiles(host)) {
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

nlohmann::json ModelBoxes(const std::vector<LayoutRasterModel>& models, bool withColour, bool withLit) {
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& m : models) {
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

// "3D" (the preview's saved 3D view, when there is one) and the named 3D cameras.
std::vector<std::string> CameraNames(ISeqAutomationHost& host) {
    std::vector<std::string> names;
    ViewpointMgr& vm = host.Show().viewpoint_mgr;
    if (vm.GetDefaultCamera3D() != nullptr) names.push_back("3D");
    for (int i = 0; i < vm.GetNum3DCameras(); ++i) {
        if (PreviewCamera* c = vm.GetCamera3D(i)) names.push_back(c->GetName());
    }
    return names;
}

std::optional<SeqAutomationResult> ReadRasterArgs(ISeqAutomationHost& host, const nlohmann::json& args, LayoutRasterOptions& o,
                                                  int defaultWidth = 800) {
    std::string err;
    const long long width = IntOr(args, "width", defaultWidth, err);
    const long long height = IntOr(args, "height", 0, err);
    const long long pointSize = IntOr(args, "pointSize", 0, err);
    o.layoutGroup = StringOr(args, "preview", "Default", err);
    o.showOff = BoolOr(args, "showOff", true, err);
    auto models = GetStringList(args, "models", err);
    const std::string one = StringOr(args, "model", "", err);
    const std::string camera = StringOr(args, "camera", "", err);
    auto yaw = GetInt(args, "yaw", err);
    auto pitch = GetInt(args, "pitch", err);
    const std::string viewFrom = StringOr(args, "viewFrom", "", err);
    const std::string projection = StringOr(args, "projection", "", err);
    const std::string renderer = StringOr(args, "renderer", "auto", err);
    if (!err.empty()) return BadArgs(err);
    if (!projection.empty() && projection != "perspective" && projection != "orthographic") {
        return BadArgs("'projection' must be \"perspective\" or \"orthographic\".");
    }
    if (renderer == "auto") {
        o.renderer = LayoutRasterRenderer::Auto;
    } else if (renderer == "gpu") {
        o.renderer = LayoutRasterRenderer::Gpu;
    } else if (renderer == "cpu") {
        o.renderer = LayoutRasterRenderer::Cpu;
    } else {
        return BadArgs("'renderer' must be \"auto\", \"gpu\" or \"cpu\".");
    }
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
    host.Show().GetRenderPreviewSize(o.virtualWidth, o.virtualHeight);
    if (!projection.empty()) o.orthographic = projection == "orthographic";
    if (!viewFrom.empty()) {
        static const std::map<std::string, std::pair<float, float>> sides = {
            { "front", { 0.0f, 0.0f } }, { "back", { 180.0f, 0.0f } }, { "right", { 90.0f, 0.0f } },
            { "left", { -90.0f, 0.0f } }, { "top", { 0.0f, 90.0f } }, { "bottom", { 0.0f, -90.0f } },
        };
        auto side = sides.find(viewFrom);
        if (side == sides.end()) return BadArgs("'viewFrom' must be \"front\", \"back\", \"left\", \"right\", \"top\" or \"bottom\".");
        if (yaw || pitch || !camera.empty()) return BadArgs("Give one of 'viewFrom', 'yaw' / 'pitch' or 'camera'.");
        o.orbit = true;
        o.yaw = side->second.first;
        o.pitch = side->second.second;
        if (!o.orthographic) o.orthographic = true;
    } else if (yaw || pitch) {
        o.orbit = true;
        o.yaw = (float)yaw.value_or(0);
        o.pitch = (float)pitch.value_or(0);
    } else if (!camera.empty() && camera != "2D") {
        ViewpointMgr& vm = host.Show().viewpoint_mgr;
        o.camera = camera == "3D" ? vm.GetDefaultCamera3D() : vm.GetNamedCamera3D(camera);
        if (o.camera == nullptr) {
            std::string list;
            for (const auto& n : CameraNames(host)) list += (list.empty() ? "" : ", ") + n;
            return NotFound("No 3D camera '" + camera + "'. Cameras: " + (list.empty() ? std::string("none (use yaw / pitch for a 3D view)") : list) + ".");
        }
        host.Show().GetRenderPreviewSize(o.cameraAspectW, o.cameraAspectH);
    } else if (projection == "perspective") {
        return BadArgs("The 2D front view has no perspective; add 'viewFrom', 'yaw' / 'pitch' or a 3D 'camera'.");
    }
    // The house preview's view objects (meshes, terrain, images) go with a
    // whole preview, not a chosen set of models.
    if (o.models.empty() && (o.layoutGroup == "Default" || o.layoutGroup == "All Models")) {
        for (const auto& it : host.Show().AllObjects) {
            if (it.second != nullptr) o.viewObjects.push_back(it.second);
        }
    }
    return std::nullopt;
}

void AddRendererInfo(nlohmann::json& body, const LayoutRasterizer& raster) {
    body["renderer"] = raster.Renderer();
    if (raster.SmallLights()) {
        // In 3D a light's size doesn't follow the picture's size.
        body["hint"] = raster.Is3D()
                           ? "Most lights are drawn about 1 pixel across (each model's own pixel size, as the house preview's 3D view "
                             "draws it), so they look faint and dense props run together. To see each light, pass a \"pointSize\" "
                             "or \"renderer\":\"cpu\"."
                           : "Most lights are drawn about 1 pixel across at this size (each model's own pixel size, as the house preview "
                             "would draw it in a window this big), so they look faint and dense props run together. To see each light, "
                             "pass a larger width, a \"pointSize\", or \"renderer\":\"cpu\".";
    }
}

std::optional<SeqAutomationResult> GpuDrawFailed(const LayoutRasterizer& raster) {
    if (!raster.GpuFailed()) return std::nullopt;
    return Error(503, "The picture couldn't be drawn on the GPU here (with OpenGL, a preview window must be on screen); use renderer \"cpu\" or \"auto\".");
}

SeqAutomationResult RasterError(const LayoutRasterizer& raster) {
    return raster.GpuMissing() ? Error(503, raster.Error()) : NotFound(raster.Error());
}

// Drawing runs on the app's main thread and any caller may ask for it, so
// the total drawing work is bounded, not just the size of the output. A 30
// second clip of a 50,000 node show at 20 fps and small dots is about a fifth
// of this.
constexpr double kMaxDrawWork = 4e9;

std::optional<SeqAutomationResult> CheckDrawWork(const LayoutRasterizer& raster, double frames) {
    if (raster.FrameCost() * frames > kMaxDrawWork) {
        return BadArgs("That would take too long to draw; use a smaller width or dot size, fewer frames, or fewer models.");
    }
    return std::nullopt;
}

// A directory only this user can enter, created fresh (create_directory fails
// on anything already there, symlinks included), so a shared temp folder can't
// be used to pre-place or read the clip.
std::filesystem::path MakePrivateTempDir() {
    std::error_code ec;
    const std::filesystem::path base = std::filesystem::temp_directory_path(ec);
    if (ec) return {};
    std::random_device rd;
    for (int attempt = 0; attempt < 16; ++attempt) {
        const uint64_t r = ((uint64_t)rd() << 32) ^ rd();
        char name[40];
        snprintf(name, sizeof(name), "xlights-clip-%016llx", (unsigned long long)r);
        const std::filesystem::path dir = base / name;
        if (std::filesystem::create_directory(dir, ec) && !ec) {
            std::filesystem::permissions(dir, std::filesystem::perms::owner_all, std::filesystem::perm_options::replace, ec);
            return dir;
        }
    }
    return {};
}

int TimeToFrame(ISeqAutomationHost& host, long long ms) {
    return (int)(ms / std::max(1, FrameMS(host)));
}

SeqAutomationResult CmdGetRenderStatus(ISeqAutomationHost& host, const nlohmann::json& args) {
    (void)args;
    std::vector<std::string> dirty;
    nlohmann::json body = nlohmann::json::object();
    body["idle"] = RenderIdle(host, &dirty);
    body["pendingRows"] = dirty;
    if (!body["idle"].get<bool>()) {
        body["msg"] = "Rendering; poll again in a second or so.";
        return Ok(body);
    }
    const bool layoutChanged = host.Show().GetSeqData().LayoutIsNewer();
    if (layoutChanged) body["layoutChanged"] = true;
    if (AddRenderCompleteness(host, body)) {
        body["msg"] = "The render finished incomplete: some models may be dark or out of date (skippedRows, when known). Run renderAll again.";
    } else if (layoutChanged) {
        body["msg"] = "Nothing is rendering, but the layout was edited after the last full render: models whose size, wiring or group changed can be out "
                      "of date. Run renderAll before you trust a picture of them.";
    } else {
        body["msg"] = "Everything is rendered.";
    }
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
    if (auto bad = ReadRasterArgs(host, args, o)) return *bad;
    o.bufferView = view == "buffer";
    if (o.bufferView && o.models.size() != 1) return BadArgs("view \"buffer\" needs one 'model'.");
    if (o.bufferView && (o.camera != nullptr || o.orbit || o.orthographic)) return BadArgs("view \"buffer\" has no camera.");
    const int frame = TimeToFrame(host, *time);
    LayoutRasterizer raster(host.Show().AllModels, o);
    if (!raster.Error().empty()) return RasterError(raster);
    if (auto bad = CheckDrawWork(raster, 1)) return *bad;
    LayoutRasterResult r;
    r.image = raster.Draw(&data, frame, &r.models);
    if (auto bad = GpuDrawFailed(raster)) return *bad;

    nlohmann::json body = nlohmann::json::object();
    body["time"] = frame * FrameMS(host);
    body["frame"] = frame;
    body["rendered"] = FramesAreCurrent(host);
    body["models"] = ModelBoxes(r.models, false, true);
    AddRendererInfo(body, raster);
    if (auto bad = DeliverImage(host, args, r.image, body)) return *bad;
    return Ok(body);
}

SeqAutomationResult CmdExportLayoutImage(ISeqAutomationHost& host, const nlohmann::json& args) {
    LayoutRasterOptions o;
    if (auto bad = ReadRasterArgs(host, args, o)) return *bad;
    LayoutRasterizer raster(host.Show().AllModels, o);
    if (!raster.Error().empty()) return RasterError(raster);
    if (auto bad = CheckDrawWork(raster, 1)) return *bad;
    LayoutRasterResult r;
    r.image = raster.Draw(nullptr, -1, &r.models);
    if (auto bad = GpuDrawFailed(raster)) return *bad;
    nlohmann::json body = nlohmann::json::object();
    body["models"] = ModelBoxes(r.models, true, false);
    nlohmann::json bounds = nlohmann::json::object();
    bounds["minX"] = raster.MinX();
    bounds["minY"] = raster.MinY();
    bounds["maxX"] = raster.MaxX();
    bounds["maxY"] = raster.MaxY();
    body["worldBounds"] = bounds;
    body["cameras"] = CameraNames(host);
    AddRendererInfo(body, raster);
    if (auto bad = DeliverImage(host, args, r.image, body)) return *bad;
    return Ok(body);
}

// Several moments of a range: tiled into one PNG ("sheet", what a model can
// look at), an MP4 video, or an animated GIF.
SeqAutomationResult CmdExportClip(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    auto start = GetInt(args, "start", err);
    auto end = GetInt(args, "end", err);
    const std::string format = StringOr(args, "format", "sheet", err);
    const int frames = (int)IntOr(args, "frames", 12, err);
    const int columnsArg = (int)IntOr(args, "columns", 0, err);
    const bool isGif = format == "gif";
    const int fps = (int)IntOr(args, "fps", isGif ? 10 : 20, err);
    if (!err.empty()) return BadArgs(err);
    if (!start || !end) return BadArgs("'start' and 'end' (ms) are required.");
    if (*end <= *start) return BadArgs("'end' must be later than 'start'.");
    if (*start < 0 || *end > host.SequenceDurationMS()) return BadArgs("'start' / 'end' must be a range inside the sequence.");
    if (format != "sheet" && format != "mp4" && format != "gif") return BadArgs("'format' must be \"sheet\", \"mp4\" or \"gif\".");
    const SequenceData& data = host.Show().GetSeqData();
    if (!data.IsValidData()) return Error(503, "The sequence has no rendered data yet.");

    LayoutRasterOptions o;
    if (auto bad = ReadRasterArgs(host, args, o, format == "sheet" || isGif ? 320 : 640)) return *bad;
    const int frameMS = std::max(1, FrameMS(host));
    nlohmann::json body = nlohmann::json::object();
    body["rendered"] = FramesAreCurrent(host);

    if (format == "sheet") {
        if (frames < 1 || frames > 64) return BadArgs("'frames' must be 1 to 64.");
        const int columns = columnsArg > 0 ? std::min(columnsArg, frames) : (int)std::ceil(std::sqrt((double)frames));
        const int rows = (frames + columns - 1) / columns;
        constexpr int gap = 4;
        // Shrink tiles so the sheet fits 4096 pixels across.
        o.width = std::min(o.width, (4096 - gap * (columns - 1)) / columns);
        if (o.width < 16) return BadArgs("Too many columns for the sheet width.");
        LayoutRasterizer raster(host.Show().AllModels, o);
        if (!raster.Error().empty()) return RasterError(raster);
        if (auto bad = CheckDrawWork(raster, frames)) return *bad;
        const int tw = raster.Width(), th = raster.Height();
        if ((long long)rows * (th + gap) > 4096) return BadArgs("The sheet would be taller than 4096 pixels; use fewer frames or a smaller width.");
        xlImage sheet(columns * tw + gap * (columns - 1), rows * th + gap * (rows - 1));
        uint8_t* sp = sheet.GetData();
        for (int i = 0; i < sheet.GetWidth() * sheet.GetHeight(); ++i) {
            sp[i * 4 + 0] = sp[i * 4 + 1] = sp[i * 4 + 2] = 40; // gaps between tiles
            sp[i * 4 + 3] = 255;
        }
        nlohmann::json tiles = nlohmann::json::array();
        std::vector<LayoutRasterModel> boxes;
        for (int k = 0; k < frames; ++k) {
            const long long t = frames == 1 ? *start : *start + (long long)(*end - frameMS - *start) * k / (frames - 1);
            const int frame = TimeToFrame(host, t);
            std::vector<LayoutRasterModel> info;
            xlImage tile = raster.Draw(&data, frame, &info);
            if (k == 0) boxes = info;
            const int tx = (k % columns) * (tw + gap), ty = (k / columns) * (th + gap);
            for (int y = 0; y < th; ++y) {
                std::copy_n(tile.GetData() + (size_t)y * tw * 4, (size_t)tw * 4, sp + ((size_t)(ty + y) * sheet.GetWidth() + tx) * 4);
            }
            int lit = 0;
            for (const auto& m : info) lit += m.lit;
            tiles.push_back({ { "index", k }, { "time", frame * frameMS }, { "frame", frame }, { "x", tx }, { "y", ty }, { "lit", lit } });
        }
        body["format"] = "sheet";
        body["tiles"] = tiles;
        body["tileWidth"] = tw;
        body["tileHeight"] = th;
        body["models"] = ModelBoxes(boxes, false, false); // boxes within a tile
        if (auto bad = GpuDrawFailed(raster)) return *bad;
        AddRendererInfo(body, raster);
        if (auto bad = DeliverImage(host, args, sheet, body)) return *bad;
        return Ok(body);
    }

    // MP4 or GIF.
    if (fps < 1 || fps > 60) return BadArgs("'fps' must be 1 to 60.");
    const long long count = (*end - *start) * fps / 1000;
    if (count < 1) return BadArgs("The range is shorter than one video frame.");
    if (count > 3600) return BadArgs("At most 3600 video frames (e.g. 3 minutes at 20 fps).");
    const std::string file = StringOr(args, "file", "", err);
    if (!err.empty()) return BadArgs(err);
    if (!file.empty() && !CallerMayUseFiles(host)) {
        return Error(403, "Only programs on this computer may write files; leave out 'file' to get the video in the reply.");
    }
    LayoutRasterizer raster(host.Show().AllModels, o);
    if (!raster.Error().empty()) return RasterError(raster);
    const int vw = isGif ? raster.Width() : raster.Width() & ~1, vh = isGif ? raster.Height() : raster.Height() & ~1; // H.264 wants even sizes
    // Encoding runs on the app's main thread, so bound the work: about 30
    // seconds of 1280x720 at 20 fps.
    constexpr long long kMaxClipPixels = 1280LL * 720 * 600;
    if ((long long)vw * vh * count > kMaxClipPixels) {
        return BadArgs("That clip is too big to encode (" + std::to_string(vw) + "x" + std::to_string(vh) + ", " + std::to_string(count) +
                       " frames); use a smaller width, a lower fps or a shorter range.");
    }
    if (auto bad = CheckDrawWork(raster, (double)count)) return *bad;
    std::error_code ec;
    const std::filesystem::path tempDir = MakePrivateTempDir();
    if (tempDir.empty()) return Error(500, "Could not make a temporary folder for the video.");
    const std::string temp = (tempDir / (isGif ? "clip.gif" : "clip.mp4")).string();
    try {
      if (isGif) {
        xlImage last;
        const bool wrote = ModelGifExporter::WriteRgbaGif(temp, vw, vh, (int)count, (int)std::lround(100.0 / fps), [&](int index) -> const uint8_t* {
            const long long t = std::min<long long>(*start + (long long)index * 1000 / fps, *end - 1);
            last = raster.Draw(&data, TimeToFrame(host, t));
            return last.GetData();
        });
        if (!wrote) throw std::runtime_error("the GIF encoder failed");
      } else {
        VideoWriterParams params;
        params.width = vw;
        params.height = vh;
        params.fps = fps;
        params.inputChannels = 3;
        params.cpuFrames = true;
        params.videoCodec = "H.264";
        VideoWriter writer(temp, params, /*videoOnly*/ true);
        writer.setGetVideoCallback([&](VideoWriterFrame& vf, unsigned index) {
            const long long t = std::min<long long>(*start + (long long)index * 1000 / fps, *end - 1);
            xlImage img = raster.Draw(&data, TimeToFrame(host, t));
            const uint8_t* rgba = img.GetData();
            for (int y = 0; y < vh; ++y) {
                for (int x = 0; x < vw; ++x) {
                    const uint8_t* src = rgba + ((size_t)y * raster.Width() + x) * 4;
                    uint8_t* dst = vf.rgbBuffer + ((size_t)y * vw + x) * 3;
                    dst[0] = src[0];
                    dst[1] = src[1];
                    dst[2] = src[2];
                }
            }
            return true;
        });
        writer.initialize();
        writer.exportFrames((int)count);
        writer.completeExport();
      }
    } catch (const std::exception& ex) {
        std::filesystem::remove_all(tempDir, ec);
        return Error(500, std::string("Could not write the clip: ") + ex.what());
    }
    if (auto bad = GpuDrawFailed(raster)) {
        std::filesystem::remove_all(tempDir, ec);
        return *bad;
    }
    const uintmax_t size = std::filesystem::file_size(temp, ec);
    if (!ec && file.empty() && size > 32u * 1024 * 1024) {
        std::filesystem::remove_all(tempDir, ec);
        return Error(413, "The clip is over 32 MB; pass 'file', or a smaller width / shorter range.");
    }
    std::ifstream in(temp, std::ios::binary);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();
    std::filesystem::remove_all(tempDir, ec);
    if (bytes.empty()) return Error(500, "The clip came out empty.");
    body["format"] = isGif ? "gif" : "mp4";
    AddRendererInfo(body, raster);
    body["width"] = vw;
    body["height"] = vh;
    body["fps"] = fps;
    body["frames"] = count;
    if (!file.empty()) {
        ObtainAccessToURL(file, true);
        std::ofstream out(file, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()), (std::streamsize)bytes.size());
        if (!out) return Error(500, "Could not write '" + file + "'.");
        body["file"] = file;
    } else {
        if (bytes.size() > 32u * 1024 * 1024) return Error(413, "The clip is over 32 MB; pass 'file', or a smaller width / shorter range.");
        if (isGif) {
            body["image"] = Base64::Encode(bytes.data(), bytes.size());
            body["mimeType"] = "image/gif";
        } else {
            body["video"] = Base64::Encode(bytes.data(), bytes.size());
            body["mimeType"] = "video/mp4";
        }
    }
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
    body["rendered"] = FramesAreCurrent(host);
    return Ok(body);
}

nlohmann::json Names(const std::vector<std::string>& v) {
    nlohmann::json a = nlohmann::json::array();
    for (const auto& s : v) a.push_back(s);
    return a;
}

const char* EmitterRoleName(DmxEmitter::ChannelRole r) {
    switch (r) {
    case DmxEmitter::ChannelRole::Height: return "height";
    case DmxEmitter::ChannelRole::HeightFine: return "heightFine";
    case DmxEmitter::ChannelRole::Gate: return "gate";
    case DmxEmitter::ChannelRole::Red: return "red";
    case DmxEmitter::ChannelRole::Green: return "green";
    case DmxEmitter::ChannelRole::Blue: return "blue";
    case DmxEmitter::ChannelRole::White: return "white";
    case DmxEmitter::ChannelRole::Pan: return "pan";
    case DmxEmitter::ChannelRole::Tilt: return "tilt";
    case DmxEmitter::ChannelRole::Trigger: return "trigger";
    case DmxEmitter::ChannelRole::Fan: return "fan";
    case DmxEmitter::ChannelRole::Haze: return "haze";
    }
    return "";
}

nlohmann::json WorldPoint(const ModelScreenLocation& loc, float x, float y, float z) {
    loc.TranslatePoint(x, y, z);
    return { { "x", x }, { "y", y }, { "z", z } };
}

// DMX models: what each channel is and its absolute number; for emitters
// (cold spark, fountain, CO2, flame, smoke, snow, bubble) each head's channels, nozzle and aim.
void AddDmxInfo(nlohmann::json& j, Model* m) {
    auto* dmx = dynamic_cast<DmxModel*>(m);
    if (dmx == nullptr) return;
    const int first = (int)m->GetFirstChannel() + 1;
    const int count = dmx->GetDmxChannelCount();
    auto* emitter = dynamic_cast<DmxEmitter*>(m);
    std::vector<DmxEmitter::ChannelInfo> info;
    if (emitter != nullptr) info = emitter->GetChannelInfo();
    nlohmann::json chans = nlohmann::json::array();
    for (int i = 0; i < count; ++i) {
        nlohmann::json c = { { "index", i + 1 }, { "channel", first + i }, { "name", m->GetNodeName((size_t)i, true) } };
        if ((size_t)i < info.size()) {
            c["head"] = info[i].head + 1;
            c["role"] = EmitterRoleName(info[i].role);
        }
        chans.push_back(c);
    }
    j["channelCount"] = count;
    j["channels"] = chans;
    if (emitter == nullptr) return;

    const ModelScreenLocation& loc = m->GetModelScreenLocation();
    loc.PrepareToDraw(false, false);
    const glm::vec3 sc = loc.GetScaleMatrix();
    const float sx = std::abs(sc.x), sy = std::abs(sc.y), sz = std::abs(sc.z);
    const float maxH = emitter->GetMaxHeight();
    nlohmann::json e = nlohmann::json::object();
    e["heads"] = emitter->GetNumHeads();
    e["maxHeightMetres"] = maxH;
    e["ballistic"] = emitter->IsBallistic();
    if (maxH > 0) e["worldUnitsPerMetre"] = sy / maxH;
    e["note"] = "nozzle is where each head's output leaves, in world units (y up). reach is the point full output reaches along the head's fixed aim in a straight line (for sprays and sparks that fly in an arc, the real path is shorter sideways; a vertical jet's top is its reach). aim is the unit direction from nozzle to reach.";
    nlohmann::json heads = nlohmann::json::array();
    for (int h = 0; h < emitter->GetNumHeads(); ++h) {
        float x = 0, z = 0;
        emitter->GetHeadPosition(h, x, z);
        const float y = DmxEmitter::kNozzleY;
        nlohmann::json hj = nlohmann::json::object();
        hj["head"] = h + 1;
        hj["nozzle"] = WorldPoint(loc, x, y, z);
        // The unit-box point full output reaches: the aim in metres over the max height,
        // each axis scaled the way the preview draws it.
        const auto dir = emitter->GetAimDirection(h, 0.5f, 0.5f);
        const float ax = sx > 0.0001f ? sy / sx : 1.0f;
        const float az = sz > 0.0001f ? sy / sz : 1.0f;
        nlohmann::json reach = WorldPoint(loc, x + dir.x * ax, y + dir.y, z + dir.z * az);
        hj["reach"] = reach;
        const double dx = reach["x"].get<double>() - hj["nozzle"]["x"].get<double>();
        const double dy = reach["y"].get<double>() - hj["nozzle"]["y"].get<double>();
        const double dz = reach["z"].get<double>() - hj["nozzle"]["z"].get<double>();
        const double len = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (len > 1e-9) hj["aim"] = { { "x", dx / len }, { "y", dy / len }, { "z", dz / len } };
        nlohmann::json hc = nlohmann::json::object();
        for (int i = 0; i < (int)info.size(); ++i) {
            if (info[i].head == h) hc[EmitterRoleName(info[i].role)] = first + i;
        }
        hj["channels"] = hc;
        heads.push_back(hj);
    }
    e["headPositions"] = heads;
    j["emitter"] = e;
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
            x0 = std::min(x0, sx); x1 = std::max(x1, sx);
            y0 = std::min(y0, sy); y1 = std::max(y1, sy);
            z0 = std::min(z0, sz); z1 = std::max(z1, sz);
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
    // The buffer styles effects can use on this model and the grid each gives.
    nlohmann::json styles = nlohmann::json::array();
    for (const auto& style : m->GetBufferStyles()) {
        int w = 0, h = 0;
        m->GetBufferSize(style, "2D", "None", w, h, 0);
        styles.push_back({ { "name", style }, { "width", w }, { "height", h } });
    }
    j["bufferStyles"] = styles;
    AddDmxInfo(j, m);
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
    "pointSize":{"type":"integer","description":"Light size in pixels, 1 to 64; default: each model's own pixel size as the house preview draws it (cpu: from the spacing of its lights)."},
    "renderer":{"type":"string","enum":["auto","gpu","cpu"],"description":"gpu: as the house preview draws it (pixel styles and sizes, glows, DMX fixtures, meshes); use it to judge how the show looks. cpu: one dot per light at its exact colour, sized from the spacing of each model's lights, lit lights on top of unlit, and the same on every computer; use it to see each light (small pictures, dense props, chases, every-other-node patterns), to read exact colours, where lights overlap, or to compare pictures. auto (default): gpu where there is one. The reply's renderer says which drew it, and a hint when the lights came out too small to see one by one."},
    "showOff":{"type":"boolean","description":"Draw unlit lights dimly so the layout shows (default true)."},
    "camera":{"type":"string","description":"\"2D\" (default, front view), \"3D\" (the preview's saved 3D view) or a named 3D camera (exportLayoutImage lists them); keeps that camera's framing."},
    "yaw":{"type":"integer","description":"Orbit view: degrees around the layout's centre (0 front, positive from the right). Overrides camera."},
    "pitch":{"type":"integer","description":"Orbit view: degrees from above (positive) or below."},
    "viewFrom":{"type":"string","enum":["front","back","left","right","top","bottom"],"description":"3D view square on from that side of the layout, fitted to the picture; right is the right-hand side seen from the front, and top has the front of the layout at the bottom. Orthographic unless projection says otherwise. Use instead of camera or yaw / pitch."},
    "projection":{"type":"string","enum":["perspective","orthographic"],"description":"3D views: orthographic draws near and far lights at the same scale, so spacing and alignment can be judged; perspective is the default for yaw / pitch, and a camera has its own setting."},
    "file":{"type":"string","description":"Write the file here instead of returning it (programs on this computer only)."})";

} // namespace

bool RenderIdle(ISeqAutomationHost& host, std::vector<std::string>* dirty) {
    std::vector<std::string> rows = DirtyRows(host, 50);
    const bool jobsDone = host.Show().IsRenderDone();
    const bool remoteWaiting = host.Show().GetRemoteRenderScheduler().HasDeferred();
    if (dirty != nullptr) *dirty = rows;
    return jobsDone && rows.empty() && !remoteWaiting;
}

bool FramesAreCurrent(ISeqAutomationHost& host) {
    return RenderIdle(host) && !host.Show().GetSeqData().LayoutIsNewer();
}

bool AddRenderCompleteness(ISeqAutomationHost& host, nlohmann::json& body) {
    nlohmann::json skipped = nlohmann::json::array();
    for (const auto& name : host.Show().RowsLeftOutOfRender()) {
        if (host.Show().AllModels.GetModel(name) != nullptr) skipped.push_back(name);
    }
    const bool incomplete = host.LastFullRenderIncomplete() || !skipped.empty();
    body["incomplete"] = incomplete;
    body["skippedRows"] = skipped;
    return incomplete;
}

void RegisterRenderCommands(std::vector<SeqAutomationCommand>& out) {
    out.push_back({ "getRenderStatus",
                    "Whether rendering is done (idle) or edits are still rendering (pendingRows). Once idle, incomplete: true means the "
                    "last render was stopped or had to leave models out (skippedRows), so they are dark or out of date: run renderAll "
                    "again before you trust a picture or save. layoutChanged: true means the layout was edited after the last full render, "
                    "which doesn't render again by itself: run renderAll when the edit changed how models light up. Poll after editing and before exportFrame / getModelPixels.",
                    nlohmann::json::parse(R"({"type":"object","properties":{}})"), &CmdGetRenderStatus, false, false, true });
    out.push_back({ "exportFrame",
                    "A picture (PNG) of the show at one moment as the house preview draws it (front view unless a camera is "
                    "given), coloured from the rendered sequence. Returns the image (MCP: an image you can look at) and each "
                    "model's box in image pixels. view \"buffer\" draws one model's lights on its render grid instead. Check "
                    "getRenderStatus first so recent edits are included (\"rendered\" says whether they were).",
                    nlohmann::json::parse(std::string(R"({"type":"object","properties":{
                        "time":{"type":"integer","description":"Milliseconds from the start."},
                        "view":{"type":"string","enum":["layout","buffer"],"description":"layout (default) or buffer (one model)."},)") +
                                          kRasterProps + R"(},"required":["time"]})"),
                    &CmdExportFrame, false, false, true });
    out.push_back({ "exportLayoutImage",
                    "A picture (PNG) of the layout as the house preview draws it (front view unless a camera is given), each "
                    "model in its own colour, with each model's box in image pixels and colour, so you can see which models exist and where.",
                    nlohmann::json::parse(std::string(R"({"type":"object","properties":{)") + kRasterProps + R"(}})"),
                    &CmdExportLayoutImage, false, false, false });
    out.push_back({ "exportClip",
                    "Several moments of a time range. format \"sheet\" (default): frames tiled into one PNG you can look at, "
                    "with each tile's time and position, to judge motion. Even steps can meet every beat at the same point, "
                    "so shift or shorten the range before calling a prop dark. For smoothness take a short range and "
                    "set frames to the number of sequence frames in it. When lights "
                    "look faint, set pointSize to 3 or more. format \"mp4\": a video (MCP: an embedded "
                    "resource), for people. format \"gif\": an animated GIF that loops (MCP: an image), for people and chat; keep it small. Same view options as exportFrame.",
                    nlohmann::json::parse(std::string(R"({"type":"object","properties":{
                        "start":{"type":"integer","description":"Milliseconds."},
                        "end":{"type":"integer","description":"Milliseconds."},
                        "format":{"type":"string","enum":["sheet","mp4","gif"]},
                        "frames":{"type":"integer","description":"sheet: how many moments, evenly spaced (1-64, default 12)."},
                        "columns":{"type":"integer","description":"sheet: tiles per row (default about square)."},
                        "fps":{"type":"integer","description":"mp4 / gif: frames per second (1-60, default 20 for mp4, 10 for gif; a GIF's delay is in hundredths of a second). A clip is limited to about 30 s of 1280x720 at 20 fps."},)") +
                                          kRasterProps + R"(},"required":["start","end"]})"),
                    &CmdExportClip, false, false, true });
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
                    "containing it, faces and states, its buffer styles with the grid each gives, and for DMX models each channel's name "
                    "and absolute channel number and, for emitters (cold spark, fountain, CO2, flame, smoke, snow, bubble), each head's world-space "
                    "nozzle, where full output reaches and its channel numbers (groups: their members). With neither: every model briefly (type, "
                    "layout group, light count, centre, extent), optionally only one layout group (preview).",
                    nlohmann::json::parse(R"({"type":"object","properties":{
                        "model":{"type":"string"},
                        "models":{"type":"array","items":{"type":"string"}},
                        "preview":{"type":"string","description":"With neither model nor models: only this layout group."}}})"),
                    &CmdGetModelInfo, false, false, false });
}

} // namespace SeqAuto
