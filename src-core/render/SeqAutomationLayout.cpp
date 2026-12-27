/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// Layout commands: read and change models, groups and view objects. Every
// change is an edit of the layout's records (xlights_rgbeffects.xml as memory
// holds it), applied the way a live collaboration session applies a commit,
// so the app rebuilds only what changed and keeps the open sequence.

#include "SeqAutomationInternal.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string_view>

#include <nlohmann/json.hpp>

#include "XmlSerializer/XmlSerializer.h"
#include "collab/CollabLayout.h"
#include "models/Model.h"
#include "render/SequenceElements.h"
#include "models/ModelManager.h"
#include "utils/LayoutObjectId.h"
#include "utils/LayoutRecords.h"
#include "xLightsShowContext.h"

#include <log.h>

namespace SeqAuto {

const char* LayoutKindName(LayoutKind k) {
    switch (k) {
    case LayoutKind::Model: return "model";
    case LayoutKind::Group: return "group";
    case LayoutKind::Object: return "object";
    }
    return "model";
}

std::optional<LayoutKind> ParseLayoutKind(const std::string& s) {
    std::string l = s;
    std::transform(l.begin(), l.end(), l.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    if (l == "model") return LayoutKind::Model;
    if (l == "group" || l == "modelgroup") return LayoutKind::Group;
    if (l == "object" || l == "viewobject" || l == "view_object") return LayoutKind::Object;
    return std::nullopt;
}

namespace {
const char* SectionName(LayoutKind k) {
    switch (k) {
    case LayoutKind::Model: return "models";
    case LayoutKind::Group: return "modelGroups";
    case LayoutKind::Object: return "view_objects";
    }
    return "models";
}
const char* RecordTag(LayoutKind k) {
    switch (k) {
    case LayoutKind::Model: return "model";
    case LayoutKind::Group: return "modelGroup";
    case LayoutKind::Object: return "view_object";
    }
    return "model";
}
} // namespace

pugi::xml_node LayoutSection(pugi::xml_node root, LayoutKind kind) {
    pugi::xml_node s = root.child(SectionName(kind));
    if (!s) s = root.append_child(SectionName(kind));
    return s;
}

pugi::xml_node FindLayoutRecord(pugi::xml_node root, const std::string& name, const std::optional<LayoutKind>& kind, LayoutKind& found) {
    for (LayoutKind k : { LayoutKind::Model, LayoutKind::Group, LayoutKind::Object }) {
        if (kind && *kind != k) continue;
        pugi::xml_node n = LayoutRecords::FindByName(root.child(SectionName(k)), RecordTag(k), name);
        if (n) {
            found = k;
            return n;
        }
    }
    return {};
}

namespace {
std::string Lower(const std::string& s) {
    std::string l = s;
    std::transform(l.begin(), l.end(), l.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return l;
}

// The count attributes of the model types, and what the editors let each go to.
const char* const kCountAttributes[] = {
    "NumStrings", "NodesPerString", "StrandsPerString", "NumArches", "NodesPerArch", "NumCanes", "NodesPerCane", "NumChannels",
    "CubeWidth", "CubeHeight", "CubeDepth", "CustomWidth", "CustomHeight", "DmxChannelCount", "NodesPerArm", "ArmsPerString",
    "NumPoints", "PolyStrings", "StarPoints", "TopNodes", "SideNodes", "BottomNodes", "LightsPerNode", "Depth", "parm1", "parm2", "parm3",
};
constexpr long kMaxCount = 10000;
constexpr long long kMaxNodes = 2000000;
constexpr long kMaxGroupGridSize = 4000;
constexpr long kMaxObjectExtent = 100000;
constexpr double kMaxTerrainPoints = 1000000;

bool IsFileAttribute(const std::string& key) {
    const std::string l = Lower(key);
    return l.find("file") != std::string::npos || l == "image" || l == "custombkgimage" || l == "backgroundimage";
}

bool ParseWhole(const std::string& v, long& out) {
    char* end = nullptr;
    out = std::strtol(v.c_str(), &end, 10);
    return !v.empty() && end != nullptr && *end == '\0';
}
} // namespace

bool IsModelSizeAttribute(const std::string& key) {
    return std::any_of(std::begin(kCountAttributes), std::end(kCountAttributes), [&](const char* k) { return key == k; });
}

bool IsObjectSizeAttribute(const std::string& key) {
    return key == "GridWidth" || key == "GridHeight" || key == "TerrianWidth" || key == "TerrianDepth" || key == "TerrianLineSpacing";
}

SeqAutomationResult CheckLayoutAttribute(ISeqAutomationHost& host, LayoutKind kind, const std::string& key, const std::string& value) {
    SeqAutomationResult ok;
    ok.code = 0;
    if (!LayoutRecords::IsValidAttributeName(key)) return BadArgs("'" + key + "' isn't a valid attribute name.");
    if (IsFileAttribute(key) && !value.empty() && value != "0" && !CallerMayUseFiles(host) && !FileInShow(host, value)) {
        return Error(403, "'" + value + "' (" + key + ") isn't in the show or media folders; only programs on this computer may use other files. Put the file in the show folder first.");
    }
    if (kind == LayoutKind::Object && (key == "GridLineSpacing" || key == "Spacing" || key == "TerrianLineSpacing")) {
        long n = 0;
        if (!ParseWhole(value, n) || n < 1) return BadArgs("'" + key + "' must be a whole number of at least 1.");
    }
    if (kind == LayoutKind::Object && (key == "GridWidth" || key == "GridHeight" || key == "TerrianWidth" || key == "TerrianDepth")) {
        long n = 0;
        if (!ParseWhole(value, n) || n < 1 || n > kMaxObjectExtent) return BadArgs("'" + key + "' must be a whole number from 1 to " + std::to_string(kMaxObjectExtent) + ".");
    }
    if (kind == LayoutKind::Group && key == "GridSize") {
        long n = 0;
        if (!ParseWhole(value, n) || n < 1 || n > kMaxGroupGridSize) return BadArgs("'GridSize' must be a whole number from 1 to " + std::to_string(kMaxGroupGridSize) + ".");
    }
    if (kind == LayoutKind::Model && IsModelSizeAttribute(key)) {
        long n = 0;
        if (!ParseWhole(value, n) || n < 0 || n > kMaxCount) return BadArgs("'" + key + "' must be a whole number from 0 to " + std::to_string(kMaxCount) + ".");
    }
    return ok;
}

SeqAutomationResult CheckLayoutRecordSize(pugi::xml_node rec) {
    SeqAutomationResult ok;
    ok.code = 0;
    if (std::string_view(rec.name()) == "view_object") {
        auto get = [&](const char* k, long fallback) { return (double)std::strtol(rec.attribute(k).as_string(std::to_string(fallback).c_str()), nullptr, 10); };
        const double spacing = std::max(1.0, get("TerrianLineSpacing", 50));
        const double wide = std::clamp(get("TerrianWidth", 1000), 0.0, (double)kMaxObjectExtent) / spacing + 1;
        const double deep = std::clamp(get("TerrianDepth", 1000), 0.0, (double)kMaxObjectExtent) / spacing + 1;
        if (std::floor(wide) * std::floor(deep) > kMaxTerrainPoints) {
            return BadArgs("That terrain would have more than " + std::to_string((long long)kMaxTerrainPoints) + " points; use a larger line spacing or a smaller size. Nothing was changed.");
        }
        return ok;
    }
    constexpr double kFactorCap = 1e7;
    // One dimension as the deserializer reads it: the named attribute, else
    // the legacy parm slot, else 1.
    auto slot = [&](std::initializer_list<const char*> names, const char* parm) {
        double v = 0;
        bool found = false;
        for (const char* k : names) {
            if (rec.attribute(k)) {
                found = true;
                v = std::max(v, (double)std::strtol(rec.attribute(k).as_string("1"), nullptr, 10));
            }
        }
        if (!found && rec.attribute(parm)) v = (double)std::strtol(rec.attribute(parm).as_string("1"), nullptr, 10);
        else if (!found) v = 1;
        return std::min(kFactorCap, std::max(1.0, v));
    };
    const std::string type = rec.attribute("DisplayAs").as_string();
    const bool perNodeLights = type == "Arches" || type == "Candy Canes" || type == "Single Line" || type == "Poly Line";
    double depth = 1;
    if (rec.attribute("CubeDepth")) depth = std::max(depth, slot({ "CubeDepth" }, "parm3"));
    if (rec.attribute("ArmsPerString")) depth = std::max(depth, slot({ "ArmsPerString" }, "parm3"));
    if (type == "Custom" && rec.attribute("Depth")) depth = std::max(depth, slot({ "Depth" }, "parm3"));
    if ((type == "Cube" || type == "Spinner") && rec.attribute("parm3")) depth = std::max(depth, slot({}, "parm3"));
    double lights = 1;
    if (rec.attribute("LightsPerNode")) lights = std::min(1000.0, slot({ "LightsPerNode" }, "parm3"));
    else if (perNodeLights && rec.attribute("parm3")) lights = std::min(1000.0, slot({}, "parm3"));
    const double wide = slot({ "NumStrings", "PolyStrings", "NumArches", "NumCanes", "NumChannels", "CubeWidth", "CustomWidth", "DmxChannelCount" }, "parm1");
    const double deep = slot({ "NodesPerString", "NodesPerArch", "NodesPerCane", "CubeHeight", "CustomHeight", "NodesPerArm", "SideNodes" }, "parm2");
    if (wide * deep * depth * lights > (double)kMaxNodes) {
        return BadArgs("That would make more than " + std::to_string(kMaxNodes) + " nodes; the layout editor doesn't allow models that large. Nothing was changed.");
    }
    return ok;
}

Model* ScratchModel(ISeqAutomationHost& host, pugi::xml_node record) {
    const NoAppWork quiet(host);
    ModelManager& mm = host.Show().AllModels;
    Model* m = mm.CreateModel(record, mm.GetPreviewWidth(), mm.GetPreviewHeight());
    // The inputs are bounded before this builds; a type whose node count
    // comes from somewhere else still can't leave a model past the cap.
    if (m != nullptr && (long long)m->GetNodeCount() > kMaxNodes) {
        delete m;
        return nullptr;
    }
    return m;
}

void WriteSubModels(pugi::xml_node record, Model& model, const std::vector<std::string>& names) {
    if (names.empty()) return;
    pugi::xml_document doc = XmlSerializer().SerializeModel(&model);
    pugi::xml_node from = doc.document_element().child("model");
    for (const auto& name : names) {
        pugi::xml_node src = from.find_child_by_attribute("subModel", "name", name.c_str());
        if (!src) continue;
        pugi::xml_node dst = record.find_child_by_attribute("subModel", "name", name.c_str());
        if (!dst) {
            record.append_copy(src);
            continue;
        }
        for (pugi::xml_attribute a = dst.first_attribute(); a;) {
            pugi::xml_attribute next = a.next_attribute();
            if (strncmp(a.name(), "line", 4) == 0) dst.remove_attribute(a);
            a = next;
        }
        for (pugi::xml_attribute a : src.attributes()) {
            if (strncmp(a.name(), "line", 4) == 0) dst.append_copy(a);
        }
    }
}

namespace {
// The name of a group that contains itself, directly or through other groups
// ("" when there is none).
std::string FindGroupCycle(pugi::xml_node root) {
    std::map<std::string, std::vector<std::string>> members;
    for (pugi::xml_node g : root.child("modelGroups").children("modelGroup")) {
        members[g.attribute("name").as_string()] = LayoutRecords::SplitMembers(g.attribute("models").as_string());
    }
    std::map<std::string, int> state; // 1 on the path, 2 finished
    std::string found;
    std::function<bool(const std::string&)> visit = [&](const std::string& name) {
        auto it = members.find(name);
        if (it == members.end()) return false;
        int& st = state[name];
        if (st == 1) {
            found = name;
            return true;
        }
        if (st == 2) return false;
        st = 1;
        for (const auto& m : it->second) {
            if (visit(m)) return true;
        }
        state[name] = 2;
        return false;
    };
    for (const auto& g : members) {
        if (visit(g.first)) return found;
    }
    return {};
}

std::string FindGroupCycle(const std::string& rgbEffects) {
    pugi::xml_document doc;
    if (!doc.load_string(rgbEffects.c_str(), pugi::parse_default)) return {};
    return FindGroupCycle(doc.document_element());
}

} // namespace

NoAppWork::NoAppWork(ISeqAutomationHost& host) :
    _work(*host.Show().GetOutputModelManager()), _was(_work.IsASAPWorkDisabled()) {
    _work.DisableASAPWork(true);
}

NoAppWork::~NoAppWork() {
    _work.DisableASAPWork(_was);
}

SeqAutomationResult RunLayoutEdit(ISeqAutomationHost& host, const std::string& label,
                                  const std::function<SeqAutomationResult(pugi::xml_node root)>& body, const LayoutSettle& settle) {
    return RunShowEdit(host, label, [&](pugi::xml_node root, std::string&) { return body(root); }, settle);
}

SeqAutomationResult RunShowEdit(ISeqAutomationHost& host, const std::string& label,
                                const std::function<SeqAutomationResult(pugi::xml_node root, std::string& networks)>& body, const LayoutSettle& settle) {
    Collab::LayoutFiles before;
    if (!host.SerializeLayout(before)) {
        return Error(503, "This app can't change its layout from automation right now.");
    }
    pugi::xml_document doc;
    if (!doc.load_string(before.rgbEffects.c_str(), pugi::parse_default)) {
        return Error(500, "The layout in memory could not be read.");
    }
    pugi::xml_node root = doc.document_element();
    if (!root) {
        return Error(500, "The layout in memory could not be read.");
    }
    SeqAutomationResult r;
    Collab::LayoutFiles after;
    after.networks = before.networks;
    try {
        r = body(root, after.networks);
    } catch (const std::exception& ex) {
        spdlog::error("Automation layout edit '{}' threw: {}", label, ex.what());
        return Error(500, label + " failed: " + ex.what());
    }
    if (r.code >= 400) return r;

    {
        std::ostringstream out;
        doc.save(out, "  ");
        after.rgbEffects = out.str();
    }
    if (std::string loop = FindGroupCycle(root); !loop.empty() && FindGroupCycle(before.rgbEffects).empty()) {
        return BadArgs("That would make group '" + loop + "' contain itself, directly or through other groups. Nothing was changed.");
    }
    nlohmann::json delta = Collab::LayoutDelta::Diff(before, after);
    if (delta.is_null()) {
        r.body["changed"] = nlohmann::json::array();
        return r;
    }
    std::string why;
    if (!host.ApplyLayout(before, after, why)) {
        return Error(503, (why.empty() ? std::string("The layout could not be changed right now.") : why) + " Nothing was changed; try again.");
    }
    if (settle) {
        Collab::LayoutFiles settled = after;
        std::string settleWhy;
        if (settle(after, settled) && !Collab::LayoutDelta::Diff(after, settled).is_null()) {
            // The settled controllers are already in memory. When the first
            // apply reloaded (and marked) them there is no need to again: a
            // reload waits for the pings the last one started.
            Collab::LayoutFiles current = after;
            if (before.networks != after.networks) current.networks = settled.networks;
            if (host.ApplyLayout(current, settled, settleWhy)) {
                after = std::move(settled);
                delta = Collab::LayoutDelta::Diff(before, after);
            } else {
                r.body["warnings"].push_back("The values that follow from the change (such as start channels) could not be brought up to date: " +
                                             (settleWhy.empty() ? std::string("the layout is busy") : settleWhy));
            }
        }
    }
    host.PushLayoutUndo(label, before, after);
    r.body["undo"] = label;
    r.body["undoHow"] = "The user takes this back with Undo in the layout editor. The undo command only knows the sequence: it would take back a sequence edit instead.";
    r.body["changed"] = Collab::LayoutDelta::Describe(delta);
    return r;
}

SeqAutomationResult CheckBesideArray(const nlohmann::json& args, const char* key, bool modelBeside) {
    static const std::set<std::string> forAll = { "label", "session", "cmd" };
    for (auto& [k, v] : args.items()) {
        if (k == key || v.is_null() || forAll.count(k) > 0 || (modelBeside && k == "model")) continue;
        return BadArgs("'" + k + "' does nothing beside '" + key + "': give it in each item, or leave '" + key + "' out. Nothing was changed.");
    }
    return SeqAutomationResult{ 0, {} };
}

SeqAutomationResult RunLayoutItems(ISeqAutomationHost& host, const nlohmann::json& args, const char* key, const std::string& manyLabel, bool modelBeside,
                                   const std::function<SeqAutomationResult(const nlohmann::json& item, LayoutItemEdit& out)>& prepare) {
    const bool many = args.contains(key) && !args[key].is_null();
    if (many && (!args[key].is_array() || args[key].empty())) return BadArgs(std::string("'") + key + "' must be a non-empty array of objects.");
    if (many) {
        if (auto bad = CheckBesideArray(args, key, modelBeside); bad.code != 0) return bad;
    }
    const size_t count = many ? args[key].size() : 1;
    auto failed = [&](SeqAutomationResult r, size_t i) {
        if (many) r.body["msg"] = std::string(key) + "[" + std::to_string(i) + "]: " + r.body.value("msg", std::string());
        return r;
    };
    std::vector<LayoutItemEdit> items(count);
    std::set<std::string> names;
    for (size_t i = 0; i < count; ++i) {
        nlohmann::json item = many ? args[key][i] : args;
        if (!item.is_object()) return failed(BadArgs("must be an object."), i);
        if (many && args.contains("model") && !item.contains("model")) item["model"] = args["model"];
        if (auto r = prepare(item, items[i]); r.code >= 400) return failed(std::move(r), i);
        if (!names.insert(items[i].name).second) return failed(BadArgs("'" + items[i].name + "' is in the array twice. Nothing was changed."), i);
    }
    return RunLayoutEdit(host, LabelOr(args, many ? manyLabel : items[0].label), [&](pugi::xml_node root) -> SeqAutomationResult {
        nlohmann::json done = nlohmann::json::array();
        std::set<std::string> check;
        for (size_t i = 0; i < count; ++i) {
            auto r = items[i].edit(root);
            if (r.code >= 400) return failed(std::move(r), i);
            if (many) r.body.erase("worked"); // said once, for all
            done.push_back(std::move(r.body));
            if (!items[i].checkModel.empty()) check.insert(items[i].checkModel);
        }
        for (const auto& name : check) {
            LayoutKind kind = LayoutKind::Model;
            const std::unique_ptr<Model> m(ScratchModel(host, FindLayoutRecord(root, name, LayoutKind::Model, kind)));
            if (m == nullptr) return BadArgs("With that change '" + name + "' isn't a valid model. Nothing was changed.");
        }
        if (!many) return Ok(done[0]);
        nlohmann::json body = nlohmann::json::object();
        body[key] = std::move(done);
        return Ok(body);
    });
}

namespace {

nlohmann::json RecordToJson(pugi::xml_node n, bool children) {
    nlohmann::json attrs = nlohmann::json::object();
    for (pugi::xml_attribute a : n.attributes()) {
        attrs[a.name()] = a.value();
    }
    nlohmann::json j = nlohmann::json::object();
    j["attributes"] = attrs;
    if (children) {
        nlohmann::json kids = nlohmann::json::array();
        for (pugi::xml_node c : n.children()) {
            if (c.type() != pugi::node_element) continue;
            std::ostringstream out;
            c.print(out, "", pugi::format_raw);
            kids.push_back(out.str());
        }
        j["children"] = kids;
    }
    return j;
}

SeqAutomationResult CmdGetLayoutRecord(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    const std::string name = StringOr(args, "name", "", err);
    const std::string kindText = StringOr(args, "kind", "", err);
    const bool children = BoolOr(args, "children", true, err);
    if (!err.empty()) return BadArgs(err);
    if (name.empty()) return BadArgs("'name' is required: a model, group or view object.");
    std::optional<LayoutKind> kind;
    if (!kindText.empty()) {
        kind = ParseLayoutKind(kindText);
        if (!kind) return BadArgs("'kind' must be \"model\", \"group\" or \"object\".");
    }
    pugi::xml_document doc;
    LayoutKind found = LayoutKind::Model;
    pugi::xml_node n;
    if (host.SerializeModelRecord(name, doc)) {
        n = doc.document_element().child("model");
        if (!n) {
            found = LayoutKind::Group;
            n = doc.document_element().child("modelGroup");
        }
        if (kind && *kind != found) n = {};
    }
    if (!n) {
        Collab::LayoutFiles files;
        if (!host.SerializeLayout(files)) return Error(503, "This app can't read its layout from automation right now.");
        if (!doc.load_string(files.rgbEffects.c_str())) return Error(500, "The layout in memory could not be read.");
        n = FindLayoutRecord(doc.document_element(), name, kind, found);
    }
    if (!n) return NotFound("No " + std::string(kind ? LayoutKindName(*kind) : "model, group or view object") + " named '" + name + "'.");
    nlohmann::json body = RecordToJson(n, children);
    body["name"] = name;
    body["kind"] = LayoutKindName(found);
    return Ok(body);
}

// Attributes a generic set must not touch: the name (renaming cascades) and
// what each show keeps for itself.
bool ProtectedAttribute(const std::string& key, std::string& why) {
    if (key == "name" || key == "Name") {
        why = "rename with renameModel";
        return true;
    }
    if (key == "DisplayAs") {
        why = "the model type can't be changed; add a new model with addModel";
        return true;
    }
    if (LayoutRecords::IsBookkeepingAttribute(key)) {
        why = "it is bookkeeping xLights keeps itself";
        return true;
    }
    return false;
}

// Attributes of a model that no start channel or controller depends on.
bool LeavesChannelsAlone(const std::string& key) {
    static const std::set<std::string> keys = { "Description", "TagColour", "LayoutGroup", "PixelSize", "Antialias", "Transparency", "BlackTransparency",
                                                "WorldPosX", "WorldPosY", "WorldPosZ", "ScaleX", "ScaleY", "ScaleZ", "RotateX", "RotateY", "RotateZ" };
    return keys.count(key) > 0;
}

SeqAutomationResult CmdSetLayoutAttributes(ISeqAutomationHost& host, const nlohmann::json& args) {
    if (!args.contains("changes") || !args["changes"].is_array() || args["changes"].empty()) {
        return BadArgs("'changes' is required: [{\"name\":..., \"attributes\":{key: value or null}}, ...].");
    }
    const nlohmann::json changes = args["changes"];
    bool channelsMayMove = false;
    // A changed model can move the start channels its controller port decides
    // (its controller, chain or channel count): settle them as the app does.
    LayoutSettle settle = [&](const Collab::LayoutFiles& applied, Collab::LayoutFiles& settled) {
        return channelsMayMove && SettleControllerStarts(host, applied, settled);
    };
    return RunLayoutEdit(host, LabelOr(args, "Set layout properties"), [&](pugi::xml_node root) -> SeqAutomationResult {
        const NoAppWork quiet(host);
        nlohmann::json results = nlohmann::json::array();
        for (size_t i = 0; i < changes.size(); ++i) {
            const nlohmann::json& c = changes[i];
            const std::string at = "changes[" + std::to_string(i) + "]";
            if (!c.is_object()) return BadArgs(at + " must be an object.");
            std::string err;
            const std::string name = StringOr(c, "name", "", err);
            const std::string kindText = StringOr(c, "kind", "", err);
            if (!err.empty()) return BadArgs(at + ": " + err);
            if (name.empty()) return BadArgs(at + ": 'name' is required.");
            std::optional<LayoutKind> kind;
            if (!kindText.empty()) {
                kind = ParseLayoutKind(kindText);
                if (!kind) return BadArgs(at + ": 'kind' must be \"model\", \"group\" or \"object\".");
            }
            if (!c.contains("attributes") || !c["attributes"].is_object() || c["attributes"].empty()) {
                return BadArgs(at + ": 'attributes' must be an object of key -> value (null removes the attribute).");
            }
            LayoutKind found = LayoutKind::Model;
            bool sizeChanged = false;
            pugi::xml_node n = FindLayoutRecord(root, name, kind, found);
            if (!n) return NotFound(at + ": no model, group or view object named '" + name + "'. Nothing was changed.");
            pugi::xml_document before;
            before.append_copy(n);
            for (auto& [key, val] : c["attributes"].items()) {
                channelsMayMove |= found == LayoutKind::Model && !LeavesChannelsAlone(key);
                std::string why;
                if (key.empty()) return BadArgs(at + ": an attribute name is empty.");
                if (!LayoutRecords::IsValidAttributeName(key)) return BadArgs(at + "'" + key + "' isn't a valid attribute name.");
                if (ProtectedAttribute(key, why)) return BadArgs(at + ": '" + key + "' can't be set here (" + why + "). Nothing was changed.");
                if (val.is_null()) {
                    n.remove_attribute(key.c_str());
                    continue;
                }
                auto s = ScalarToString(val);
                if (!s) return BadArgs(at + ": the value of '" + key + "' must be a string, number, boolean or null.");
                if (auto bad = CheckLayoutAttribute(host, found, key, *s); bad.code != 0) {
                    bad.body["msg"] = at + ": " + bad.body["msg"].get<std::string>() + " Nothing was changed.";
                    return bad;
                }
                LayoutRecords::SetAttribute(n, key.c_str(), *s);
                sizeChanged |= (found == LayoutKind::Model && IsModelSizeAttribute(key)) || (found == LayoutKind::Object && IsObjectSizeAttribute(key));
            }
            if (sizeChanged) {
                if (auto bad = CheckLayoutRecordSize(n); bad.code != 0) return bad;
            }
            std::vector<std::string> followed;
            if (found != LayoutKind::Object) {
                // The app rebuilds the record from these attributes; one that
                // doesn't make a model would leave a hole in the layout.
                std::unique_ptr<Model> m(ScratchModel(host, n));
                if (m == nullptr) return BadArgs(at + ": with those values '" + name + "' isn't a valid " + LayoutKindName(found) + ". Nothing was changed.");
                // A rebuilt model doesn't know what its default submodels were,
                // so they are made to follow the change here, as an edit in the app does.
                if (found == LayoutKind::Model && !m->GetDefaultSubModels().empty()) {
                    if (std::unique_ptr<Model> was(ScratchModel(host, before.first_child())); was != nullptr) {
                        followed = m->FollowDefaultSubModels(was->GetDefaultSubModels());
                        WriteSubModels(n, *m, followed);
                    }
                }
            }
            nlohmann::json done = { { "name", name }, { "kind", LayoutKindName(found) } };
            if (!followed.empty()) done["subModels"] = followed;
            results.push_back(done);
        }
        nlohmann::json body;
        body["records"] = results;
        return Ok(body);
    }, settle);
}

SeqAutomationResult CmdSaveLayout(ISeqAutomationHost& host, const nlohmann::json& args) {
    (void)args;
    std::string why;
    if (!host.SaveLayout(why)) {
        return Error(503, why.empty() ? std::string("The layout was not saved.") : why);
    }
    nlohmann::json body;
    body["msg"] = "Layout and controller tab saved.";
    return Ok(body);
}

} // namespace

void RegisterLayoutCommands(std::vector<SeqAutomationCommand>& out) {
    out.push_back({ "getLayoutRecord",
                    "Get one model, group or view object of the layout as stored: every attribute (and, unless children is "
                    "false, its child elements such as submodels, faces and states as XML). The attributes are what "
                    "setLayoutAttributes changes.",
                    nlohmann::json::parse(R"({"type":"object","properties":{
                        "name":{"type":"string","description":"The model, group or view object."},
                        "kind":{"type":"string","enum":["model","group","object"],"description":"Only look for this kind of record."},
                        "children":{"type":"boolean","description":"Include child elements (default true)."}},
                        "required":["name"]})"),
                    &CmdGetLayoutRecord, false, false, false });
    SeqAutomationCommand set{ "setLayoutAttributes",
                              "Set or remove attributes of models, groups or view objects in the layout, as one layout undo step "
                              "(all or nothing). Use getLayoutRecord to see a record's attributes. The name, the model type "
                              "(DisplayAs) and the layout id can't be set here. Needs an edit session asked for with \"layout\": true.",
                              nlohmann::json::parse(R"({"type":"object","properties":{
                        "changes":{"type":"array","items":{"type":"object","properties":{
                            "name":{"type":"string"},
                            "kind":{"type":"string","enum":["model","group","object"]},
                            "attributes":{"type":"object","description":"key -> value; null removes the attribute."}},
                            "required":["name","attributes"]}},
                        "label":{"type":"string","description":"The undo step's name."}},
                        "required":["changes"]})"),
                              &CmdSetLayoutAttributes, true, false, false };
    set.layout = true;
    out.push_back(std::move(set));
    SeqAutomationCommand save{ "saveLayout",
                               "Save the layout (models, groups, view objects and controllers) to the show folder, the way the "
                               "app's Save Layout does. Layout changes are in memory until saved. Programs on this computer need no "
                               "edit session; web pages and other computers need one asked for with \"layout\": true.",
                               nlohmann::json::parse(R"({"type":"object","properties":{}})"), &CmdSaveLayout, true, false, false };
    save.layout = true;
    save.trustLocal = true;
    out.push_back(std::move(save));
}

} // namespace SeqAuto

bool ISeqAutomationHost::SerializeNetworks(std::string& out) {
    Collab::LayoutFiles files;
    if (!SerializeLayout(files)) return false;
    out = std::move(files.networks);
    return true;
}

bool SerializeModelInMemory(const ModelManager& models, const std::string& name, pugi::xml_document& out) {
    const Model* m = models.GetModel(name);
    if (m == nullptr || m->GetDisplayAs() == DisplayAsType::SubModel || m->GetName() != name) return false;
    out = XmlSerializer().SerializeModel(m);
    return true;
}

bool LayoutUndoTarget(const Collab::LayoutFiles& before, const Collab::LayoutFiles& after, const Collab::LayoutFiles& current,
                      Collab::LayoutFiles& target, std::string& why) {
    if (Collab::LayoutDelta::Diff(after, current).is_null()) {
        target = before;
        return true;
    }
    // A three-way merge from the step's result: the user's later edits are
    // "mine", the layout before the step is "theirs" and wins where both touch
    // the same record.
    auto outcome = Collab::LayoutMerge::Merge(after, current, before, Collab::LayoutMerge::Policy::Theirs);
    if (!outcome.ok) {
        why = outcome.text.empty() ? std::string("The layout has changed too much since then.") : outcome.text;
        return false;
    }
    if (std::string loop = SeqAuto::FindGroupCycle(outcome.result.rgbEffects); !loop.empty() && SeqAuto::FindGroupCycle(current.rgbEffects).empty()) {
        why = "Taking that back would make group '" + loop + "' contain itself.";
        return false;
    }
    target = std::move(outcome.result);
    return true;
}

std::vector<std::string> LayoutUndoModelsWithEffects(const Collab::LayoutFiles& current, const Collab::LayoutFiles& target, SequenceElements& seq) {
    struct Rec {
        std::string name, id;
    };
    // Models and groups both have sequence rows. A renamed record keeps its
    // id, so a rename is a match and not a removal (the apply matches the same way).
    auto records = [](const std::string& rgbEffects) {
        std::vector<Rec> out;
        pugi::xml_document doc;
        if (!doc.load_string(rgbEffects.c_str(), pugi::parse_default)) return out;
        pugi::xml_node root = doc.document_element();
        for (pugi::xml_node m : root.child("models").children("model")) out.push_back({ m.attribute("name").as_string(), LayoutObjectId::Read(m) });
        for (pugi::xml_node g : root.child("modelGroups").children("modelGroup")) out.push_back({ g.attribute("name").as_string(), LayoutObjectId::Read(g) });
        return out;
    };
    const std::vector<Rec> mine = records(current.rgbEffects);
    const std::vector<Rec> result = records(target.rgbEffects);
    std::vector<char> taken(result.size(), 0);
    std::vector<char> matched(mine.size(), 0);
    for (size_t i = 0; i < mine.size(); ++i) {
        if (mine[i].id.empty()) continue;
        for (size_t j = 0; j < result.size(); ++j) {
            if (!taken[j] && result[j].id == mine[i].id) {
                taken[j] = matched[i] = 1;
                break;
            }
        }
    }
    for (size_t i = 0; i < mine.size(); ++i) {
        if (matched[i]) continue;
        for (size_t j = 0; j < result.size(); ++j) {
            if (taken[j] || result[j].name != mine[i].name || (!mine[i].id.empty() && !result[j].id.empty())) continue;
            taken[j] = matched[i] = 1;
            break;
        }
    }
    std::vector<std::string> lost;
    for (size_t i = 0; i < mine.size(); ++i) {
        if (matched[i]) continue;
        Element* el = seq.GetElement(mine[i].name);
        if (el != nullptr && el->GetType() == ElementType::ELEMENT_TYPE_MODEL && el->GetEffectCount() > 0) lost.push_back(mine[i].name);
    }
    return lost;
}
