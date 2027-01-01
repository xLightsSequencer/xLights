/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// Layout commands for a model's submodels, faces and states: the subModel,
// faceInfo and stateInfo child elements of its record, written the way the
// serializer writes them (BaseSerializingVisitor::WriteSubmodels and
// WriteFacesAndStates) and read the way the deserializer reads them
// (XmlSerialize::ParseSubModelNode, DeserializeFaceInfo, DeserializeStateInfo).
// Like every layout command they edit the layout's records and let the app
// apply the result; a renamed submodel's sequence row follows through
// ShowMergeApply, which matches submodels by layout id.

#include "SeqAutomationInternal.h"
#include "../effects/FacesEffect.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>

#include <nlohmann/json.hpp>

#include "CommandExecutor.h"
#include "Effect.h"
#include "EffectLayer.h"
#include "Element.h"
#include "SequenceElements.h"
#include "collab/CollabLayout.h"
#include "models/Model.h"
#include "models/ModelManager.h"
#include "utils/LayoutObjectId.h"
#include "utils/LayoutRecords.h"
#include "xLightsShowContext.h"

namespace SeqAuto {

namespace {

constexpr size_t kMaxValueLength = 200000;
constexpr size_t kMaxStrands = 10000;
constexpr int kMaxStateIndex = 999;

const char* const kPhonemes[] = { "AI", "E", "etc", "FV", "L", "MBP", "O", "rest", "U", "WQ" };
const char* const kImagePlacements[] = { "Centered", "Scaled", "Scale Keep Aspect Ratio", "Scale Keep Aspect Ratio Crop" };
const char* const kBufferStyles[] = { "Default", "Keep XY", "Stacked Strands" };

// Submodel, face and state names: what the editors keep of a name
// (Model::SafeModelName with '@' allowed). A name they would change is
// refused rather than quietly changed.
bool ValidChildName(const std::string& name, std::string& why) {
    if (name.empty()) {
        why = "the name is empty";
        return false;
    }
    const bool control = std::any_of(name.begin(), name.end(), [](unsigned char c) { return c < 0x20 || c == 0x7f; });
    if (control || Model::SafeModelName(name, true) != name) {
        why = "names can't start or end with a space or contain , ~ ! ; < > \" ' & : | / \\ or control characters";
        return false;
    }
    return true;
}

// The object `args[key]`, or an empty object when it is missing or null.
nlohmann::json ObjectArg(const nlohmann::json& args, const char* key) {
    if (args.contains(key) && args[key].is_object()) return args[key];
    return nlohmann::json::object();
}

bool IsHexColor(const std::string& c) {
    return c.size() == 7 && c[0] == '#' && std::all_of(c.begin() + 1, c.end(), [](unsigned char ch) { return std::isxdigit(ch) != 0; });
}

std::string RemoveSpaces(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c != ' ' && c != '\t') out.push_back(c);
    }
    return out;
}

bool ParseNodeNumber(const std::string& s, long& out) {
    if (s.empty() || s.size() > 9 || !std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c) != 0; })) return false;
    out = std::strtol(s.c_str(), nullptr, 10);
    return true;
}

// A node list such as "1-10,15,20-18": node numbers from 1 to `nodeCount`
// and ranges of them, either way round. `allowBlank` allows empty entries
// (a submodel row's gaps). Writes the list without spaces to `out`.
bool CheckNodeList(const std::string& raw, uint32_t nodeCount, bool allowBlank, std::string& out, std::string& why) {
    if (raw.size() > kMaxValueLength) {
        why = "the node list is too long";
        return false;
    }
    out = RemoveSpaces(raw);
    size_t pos = 0;
    while (pos <= out.size()) {
        size_t next = out.find(',', pos);
        const std::string tok = out.substr(pos, next == std::string::npos ? std::string::npos : next - pos);
        pos = next == std::string::npos ? out.size() + 1 : next + 1;
        if (tok.empty()) {
            if (allowBlank || out.empty()) continue;
            why = "the node list '" + raw + "' has an empty entry";
            return false;
        }
        const size_t dash = tok.find('-');
        long a = 0, b = 0;
        bool ok;
        if (dash == std::string::npos) {
            ok = ParseNodeNumber(tok, a);
            b = a;
        } else {
            ok = ParseNodeNumber(tok.substr(0, dash), a) && ParseNodeNumber(tok.substr(dash + 1), b);
        }
        if (!ok) {
            why = "'" + tok + "' isn't a node number or a range like 1-10";
            return false;
        }
        if (a < 1 || b < 1 || a > (long)nodeCount || b > (long)nodeCount) {
            why = "'" + tok + "' is outside the model's nodes (1-" + std::to_string(nodeCount) + ")";
            return false;
        }
    }
    return true;
}

// A SingleNode list: node names of the model ("Node 3" or a name given to
// the node), comma separated, as the effects look them up.
bool CheckNodeNames(const std::string& raw, Model* model, std::string& why) {
    if (raw.size() > kMaxValueLength) {
        why = "the node list is too long";
        return false;
    }
    std::set<std::string> names;
    for (size_t i = 0; i < model->GetNodeCount(); ++i) {
        names.insert(model->GetNodeName(i, true));
        names.insert("Node " + std::to_string(i + 1));
    }
    size_t pos = 0;
    while (pos <= raw.size()) {
        size_t next = raw.find(',', pos);
        const std::string tok = raw.substr(pos, next == std::string::npos ? std::string::npos : next - pos);
        pos = next == std::string::npos ? raw.size() + 1 : next + 1;
        if (tok.empty() && raw.empty()) break;
        if (names.count(tok) == 0) {
            why = "'" + tok + "' isn't the name of one of the model's nodes (\"Node 1\" ... \"Node " + std::to_string(model->GetNodeCount()) + "\" or a node name)";
            return false;
        }
    }
    return true;
}

// The model `name` in memory with its record; not a group.
SeqAutomationResult FindModel(ISeqAutomationHost& host, pugi::xml_node root, const std::string& name, pugi::xml_node& rec, Model*& model) {
    if (name.empty()) return BadArgs("'model' is required.");
    LayoutKind kind = LayoutKind::Model;
    rec = FindLayoutRecord(root, name, std::nullopt, kind);
    if (!rec) return NotFound("No model named '" + name + "'.");
    if (kind != LayoutKind::Model) return BadArgs("'" + name + "' is a " + LayoutKindName(kind) + "; only models have submodels, faces and states.");
    model = host.Show().AllModels.GetModel(name);
    if (model == nullptr) return NotFound("No model named '" + name + "'.");
    return Ok();
}

SeqAutomationResult ReadModel(ISeqAutomationHost& host, const std::string& name, pugi::xml_document& doc, pugi::xml_node& rec, Model*& model) {
    if (name.empty()) return BadArgs("'model' is required.");
    if (host.SerializeModelRecord(name, doc)) {
        rec = doc.document_element().child("model");
        model = host.Show().AllModels.GetModel(name);
        if (rec && model != nullptr) return Ok();
    }
    Collab::LayoutFiles files;
    if (!host.SerializeLayout(files)) return Error(503, "This app can't read its layout from automation right now.");
    if (!doc.load_string(files.rgbEffects.c_str())) return Error(500, "The layout in memory could not be read.");
    return FindModel(host, doc.document_element(), name, rec, model);
}

// The reply of getSubModels, getFaces and getStates: the children `tag` of the
// model's record under `list`, or with namesOnly just what they are called.
SeqAutomationResult ReadDefinitions(ISeqAutomationHost& host, const nlohmann::json& args, const char* tag, const char* nameAttr, const char* list,
                                    nlohmann::json (*toJson)(pugi::xml_node)) {
    std::string err;
    const std::string name = StringOr(args, "model", "", err);
    const bool namesOnly = BoolOr(args, "namesOnly", false, err);
    const auto only = GetStringList(args, "names", err);
    if (!err.empty()) return BadArgs(err);
    pugi::xml_document doc;
    pugi::xml_node rec;
    Model* model = nullptr;
    if (auto r = ReadModel(host, name, doc, rec, model); r.code >= 400) return r;
    nlohmann::json out = nlohmann::json::array();
    std::set<std::string> missing;
    if (only) missing.insert(only->begin(), only->end()); // an empty list is all of them, as in getLayout
    const std::set<std::string> want = missing;
    for (pugi::xml_node n : rec.children(tag)) {
        const std::string is = n.attribute(nameAttr).as_string();
        if (!want.empty() && want.count(is) == 0) continue;
        missing.erase(is);
        out.push_back(namesOnly ? nlohmann::json(is) : toJson(n));
    }
    nlohmann::json body;
    body["model"] = name;
    body["nodeCount"] = model->GetNodeCount();
    body[namesOnly ? "names" : list] = out;
    if (!missing.empty()) body["notFound"] = missing;
    return Ok(body);
}

pugi::xml_node ChildNamed(pugi::xml_node rec, const char* tag, const char* nameAttr, const std::string& name) {
    for (pugi::xml_node c : rec.children(tag)) {
        if (name == c.attribute(nameAttr).as_string()) return c;
    }
    return {};
}

// Where a new child goes: after the last one of its tag, else after the last
// of `after`, else first (the order the serializer writes them in).
pugi::xml_node InsertChild(pugi::xml_node rec, const char* tag, const char* after) {
    pugi::xml_node last;
    for (pugi::xml_node c : rec.children(tag)) last = c;
    if (!last && after != nullptr) {
        for (pugi::xml_node c : rec.children(after)) last = c;
    }
    if (last) return rec.insert_child_after(tag, last);
    return rec.prepend_child(tag);
}

void ClearAttributes(pugi::xml_node n, bool keepId) {
    std::vector<std::string> names;
    for (pugi::xml_attribute a : n.attributes()) {
        if (keepId && LayoutObjectId::IsIdAttribute(a.name())) continue;
        names.push_back(a.name());
    }
    for (const auto& a : names) n.remove_attribute(a.c_str());
}

// ---- references in the layout and the sequence -----------------------------

// Rewrites "model/from" in group, model set and view member lists ("" `to`
// removes it).
void CascadeSubModel(pugi::xml_node root, const std::string& from, const std::string& to) {
    auto rewrite = [&](pugi::xml_node n) {
        pugi::xml_attribute a = n.attribute("models");
        if (!a) return;
        std::vector<std::string> members = LayoutRecords::SplitMembers(a.value());
        if (std::find(members.begin(), members.end(), from) == members.end()) return;
        std::vector<std::string> out;
        for (auto& m : members) {
            std::string v = m == from ? to : m;
            if (!v.empty() && std::find(out.begin(), out.end(), v) == out.end()) out.push_back(v);
        }
        a.set_value(LayoutRecords::JoinMembers(out).c_str());
    };
    for (pugi::xml_node g : root.child("modelGroups").children("modelGroup")) rewrite(g);
    for (pugi::xml_node s : root.child("modelSets").children("modelSet")) rewrite(s);
    for (pugi::xml_node v : root.child("views").children("view")) rewrite(v);
}

SubModelElement* SubModelRow(ISeqAutomationHost& host, const std::string& model, const std::string& sub) {
    if (!host.HasOpenSequence()) return nullptr;
    auto* me = dynamic_cast<ModelElement*>(Seq(host).GetElement(model));
    if (me == nullptr) return nullptr;
    for (int i = 0; i < me->GetSubModelCount(); ++i) {
        SubModelElement* s = me->GetSubModel(i);
        if (s != nullptr && s->GetName() == sub) return s;
    }
    return nullptr;
}

int EffectCount(Element* row) {
    int n = 0;
    for (size_t i = 0; row != nullptr && i < row->GetEffectLayerCount(); ++i) n += row->GetEffectLayer(i)->GetEffectCount();
    return n;
}

// "" when the edit session allows changes to every row in `rows`, else a refusal.
std::string RowsOutsideSession(ISeqAutomationHost& host, const std::vector<Element*>& rows, const std::string& what) {
    const auto& allowed = host.SessionRows();
    if (allowed.empty()) return {};
    for (Element* row : rows) {
        const bool ok = std::any_of(allowed.begin(), allowed.end(), [&](const std::string& a) { return FindRow(host, a) == row; });
        if (!ok) return what + ", and the edit session only allows changes to some rows. Nothing was changed.";
    }
    return {};
}

// Effects on the model's rows (model, submodel and strand layers, node
// layers) of `effectNames` whose `key` setting is `value`.
struct Use {
    Element* row;
    Effect* effect;
    const char* key; // the setting holding the name
};
std::vector<Use> DefinitionUses(ISeqAutomationHost& host, const std::string& model, const std::vector<std::string>& effectNames, const char* key, const std::string& value) {
    std::vector<Use> out;
    if (!host.HasOpenSequence()) return out;
    auto* me = dynamic_cast<ModelElement*>(Seq(host).GetElement(model));
    if (me == nullptr) return out;
    auto scan = [&](Element* row, EffectLayer* layer) {
        for (int k = 0; layer != nullptr && k < layer->GetEffectCount(); ++k) {
            Effect* e = layer->GetEffect(k);
            const bool named = std::find(effectNames.begin(), effectNames.end(), e->GetEffectName()) != effectNames.end();
            if (named && e->GetSettings().Get(key, "") == value) out.push_back({ row, e, key });
        }
    };
    for (size_t j = 0; j < me->GetEffectLayerCount(); ++j) scan(me, me->GetEffectLayer(j));
    for (int j = 0; j < me->GetSubModelAndStrandCount(); ++j) {
        SubModelElement* sub = me->GetSubModel(j);
        if (sub == nullptr) continue;
        for (size_t l = 0; l < sub->GetEffectLayerCount(); ++l) scan(sub, sub->GetEffectLayer(l));
        if (auto* strand = dynamic_cast<StrandElement*>(sub)) {
            for (int k = 0; k < strand->GetNodeLayerCount(); ++k) scan(strand, strand->GetNodeLayer(k));
        }
    }
    return out;
}

std::vector<Element*> RowsOf(const std::vector<Use>& uses) {
    std::vector<Element*> rows;
    for (const auto& u : uses) {
        if (std::find(rows.begin(), rows.end(), u.row) == rows.end()) rows.push_back(u.row);
    }
    return rows;
}

// ---- submodels ---------------------------------------------------------------

nlohmann::json SubModelToJson(pugi::xml_node s) {
    nlohmann::json j;
    j["name"] = s.attribute("name").as_string();
    const std::string type = s.attribute("type").as_string("ranges");
    j["type"] = type == "ranges" ? "ranges" : "subbuffer";
    j["layout"] = std::string(s.attribute("layout").as_string("vertical")) == "vertical" ? "vertical" : "horizontal";
    j["bufferStyle"] = s.attribute("bufferstyle").as_string("Default");
    if (type == "ranges") {
        nlohmann::json strands = nlohmann::json::array();
        for (int i = 0;; ++i) {
            pugi::xml_attribute a = s.attribute(("line" + std::to_string(i)).c_str());
            if (!a) break;
            strands.push_back(a.value());
        }
        j["strands"] = strands;
    } else {
        j["subBuffer"] = s.attribute("subBuffer").as_string();
    }
    nlohmann::json aliases = nlohmann::json::array();
    for (pugi::xml_node a : s.child("Aliases").children("alias")) aliases.push_back(a.attribute("name").as_string());
    if (!aliases.empty()) j["aliases"] = aliases;
    return j;
}

// "x1xy1xx2xy2": the corners of a rectangle in percent of the model's buffer.
bool CheckSubBuffer(const std::string& v, std::string& why) {
    if (v.empty()) return true;
    std::vector<std::string> parts;
    size_t pos = 0;
    while (true) {
        size_t next = v.find('x', pos);
        parts.push_back(v.substr(pos, next == std::string::npos ? std::string::npos : next - pos));
        if (next == std::string::npos) break;
        pos = next + 1;
    }
    if (parts.size() != 4) {
        why = "'subBuffer' must be \"x1xy1xx2xy2\": four numbers from 0 to 100 joined by x, like \"0x0x50x100\"";
        return false;
    }
    for (const auto& p : parts) {
        char* end = nullptr;
        const double d = std::strtod(p.c_str(), &end);
        if (p.empty() || end == nullptr || *end != '\0' || d < 0 || d > 100) {
            why = "'subBuffer' must be \"x1xy1xx2xy2\": four numbers from 0 to 100 joined by x, like \"0x0x50x100\"";
            return false;
        }
    }
    return true;
}

SeqAutomationResult CmdGetSubModels(ISeqAutomationHost& host, const nlohmann::json& args) {
    return ReadDefinitions(host, args, "subModel", "name", "subModels", &SubModelToJson);
}

SeqAutomationResult PrepareSubModel(ISeqAutomationHost& host, const nlohmann::json& args, LayoutItemEdit& out) {
    std::string err;
    const std::string modelName = StringOr(args, "model", "", err);
    const std::string name = StringOr(args, "name", "", err);
    std::string type = StringOr(args, "type", "ranges", err);
    const std::string layout = StringOr(args, "layout", "horizontal", err);
    const std::string bufferStyle = StringOr(args, "bufferStyle", "Default", err);
    const std::string subBuffer = StringOr(args, "subBuffer", "", err);
    if (!err.empty()) return BadArgs(err);
    std::string why;
    if (!ValidChildName(name, why)) return BadArgs("'" + name + "' can't be a submodel name: " + why + ".");
    std::transform(type.begin(), type.end(), type.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    if (type != "ranges" && type != "subbuffer") return BadArgs("'type' must be \"ranges\" or \"subbuffer\".");
    if (layout != "horizontal" && layout != "vertical") return BadArgs("'layout' must be \"horizontal\" or \"vertical\".");
    if (std::none_of(std::begin(kBufferStyles), std::end(kBufferStyles), [&](const char* s) { return bufferStyle == s; })) {
        return BadArgs("'bufferStyle' must be \"Default\", \"Keep XY\" or \"Stacked Strands\".");
    }
    std::vector<std::string> strands;
    if (type == "ranges") {
        if (!args.contains("strands") || !args["strands"].is_array() || args["strands"].empty()) {
            return BadArgs("A ranges submodel needs 'strands': an array of node lists, one per row, like [\"1-10\", \"20-11\"].");
        }
        if (args["strands"].size() > kMaxStrands) return BadArgs("A submodel can have at most " + std::to_string(kMaxStrands) + " strands.");
        for (const auto& s : args["strands"]) {
            if (!s.is_string()) return BadArgs("Each of 'strands' must be a string such as \"1-10,15\".");
            strands.push_back(s.get<std::string>());
        }
        if (args.contains("subBuffer") && !subBuffer.empty()) return BadArgs("'subBuffer' is for type \"subbuffer\"; a ranges submodel uses 'strands'.");
    } else {
        if (args.contains("strands")) return BadArgs("'strands' is for type \"ranges\"; a subbuffer submodel uses 'subBuffer'.");
        if (!CheckSubBuffer(subBuffer, why)) return BadArgs(why + ".");
    }

    out.name = modelName + "/" + name;
    out.label = "Set submodel " + out.name;
    out.checkModel = modelName;
    out.edit = [=, &host](pugi::xml_node root) -> SeqAutomationResult {
        pugi::xml_node rec;
        Model* model = nullptr;
        if (auto r = FindModel(host, root, modelName, rec, model); r.code >= 400) return r;
        std::vector<std::string> lines;
        if (type == "ranges") {
            bool anyNode = false;
            for (size_t i = 0; i < strands.size(); ++i) {
                std::string line, bad;
                if (!CheckNodeList(strands[i], model->GetNodeCount(), true, line, bad)) return BadArgs("strands[" + std::to_string(i) + "]: " + bad + ". Nothing was changed.");
                anyNode |= line.find_first_of("0123456789") != std::string::npos;
                lines.push_back(line);
            }
            if (!anyNode) return BadArgs("The strands name no nodes. Nothing was changed.");
        }
        pugi::xml_node s = ChildNamed(rec, "subModel", "name", name);
        const bool created = !s;
        if (created) {
            s = rec.append_child("subModel");
            LayoutObjectId::Write(s, LayoutObjectId::Generate());
        } else {
            ClearAttributes(s, true);
        }
        // Children (the submodel's aliases) are kept.
        LayoutRecords::SetAttribute(s, "name", name);
        LayoutRecords::SetAttribute(s, "layout", layout);
        LayoutRecords::SetAttribute(s, "type", type);
        LayoutRecords::SetAttribute(s, "bufferstyle", bufferStyle);
        if (type == "ranges") {
            for (size_t i = 0; i < lines.size(); ++i) LayoutRecords::SetAttribute(s, ("line" + std::to_string(i)).c_str(), lines[i]);
        } else {
            LayoutRecords::SetAttribute(s, "subBuffer", subBuffer);
        }
        nlohmann::json body;
        body["model"] = modelName;
        body["name"] = name;
        body["created"] = created;
        return Ok(body);
    };
    return Ok();
}

SeqAutomationResult CmdSetSubModel(ISeqAutomationHost& host, const nlohmann::json& args) {
    return RunLayoutItems(host, args, "subModels", "Set submodels", true, [&host](const nlohmann::json& item, LayoutItemEdit& out) { return PrepareSubModel(host, item, out); });
}

SeqAutomationResult CmdRenameSubModel(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    const std::string modelName = StringOr(args, "model", "", err);
    const std::string from = StringOr(args, "from", "", err);
    const std::string to = StringOr(args, "to", "", err);
    if (!err.empty()) return BadArgs(err);
    if (from.empty() || to.empty()) return BadArgs("'from' (the current name) and 'to' (the new name) are required.");
    if (from == to) return BadArgs("'from' and 'to' are the same name.");
    std::string why;
    if (!ValidChildName(to, why)) return BadArgs("'" + to + "' can't be a submodel name: " + why + ".");
    // The row follows the rename (ShowMergeApply); a row with effects is an
    // edit of that row, which a session limited to other rows can't make.
    if (SubModelElement* row = SubModelRow(host, modelName, from); row != nullptr && row->HasEffects()) {
        if (std::string refusal = RowsOutsideSession(host, { row }, "Renaming '" + modelName + "/" + from + "' renames its sequence row"); !refusal.empty()) {
            return Refused(refusal);
        }
    }
    if (SubModelElement* clash = SubModelRow(host, modelName, to); clash != nullptr && clash->HasEffects()) {
        return Refused("The open sequence still has effects on a row named '" + modelName + "/" + to + "' (left from a submodel removed earlier); pick another name. Nothing was changed.");
    }
    return RunLayoutEdit(host, LabelOr(args, "Rename submodel " + modelName + "/" + from), [&](pugi::xml_node root) -> SeqAutomationResult {
        pugi::xml_node rec;
        Model* model = nullptr;
        if (auto r = FindModel(host, root, modelName, rec, model); r.code >= 400) return r;
        pugi::xml_node s = ChildNamed(rec, "subModel", "name", from);
        if (!s) return NotFound("'" + modelName + "' has no submodel named '" + from + "'.");
        if (ChildNamed(rec, "subModel", "name", to)) return Refused("'" + modelName + "' already has a submodel named '" + to + "'. Nothing was changed.");
        if (LayoutObjectId::Read(s).empty()) LayoutObjectId::Write(s, LayoutObjectId::Generate());
        LayoutRecords::SetAttribute(s, "name", to);
        CascadeSubModel(root, modelName + "/" + from, modelName + "/" + to);
        nlohmann::json body;
        body["model"] = modelName;
        body["from"] = from;
        body["to"] = to;
        return Ok(body);
    });
}

SeqAutomationResult CmdDeleteSubModel(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    const std::string modelName = StringOr(args, "model", "", err);
    const std::string name = StringOr(args, "name", "", err);
    const bool deleteEffects = BoolOr(args, "deleteEffects", false, err);
    if (!err.empty()) return BadArgs(err);
    if (name.empty()) return BadArgs("'name' is required: the submodel to delete.");
    SubModelElement* row = SubModelRow(host, modelName, name);
    const int effects = EffectCount(row);
    if (effects > 0) {
        if (!deleteEffects) {
            SeqAutomationResult refusal = Refused("The open sequence has " + std::to_string(effects) + " effect(s) on the row '" + modelName + "/" + name +
                                                  "'. Nothing was deleted. Pass deleteEffects:true to remove them.");
            refusal.body["effects"] = effects;
            return refusal;
        }
        if (std::string refusal = RowsOutsideSession(host, { row }, "Deleting '" + modelName + "/" + name + "' removes the effects on its row"); !refusal.empty()) {
            return Refused(refusal);
        }
    }
    bool sequenceChanged = false;
    SeqAutomationResult r = RunLayoutEdit(host, LabelOr(args, "Delete submodel " + modelName + "/" + name), [&](pugi::xml_node root) -> SeqAutomationResult {
        pugi::xml_node rec;
        Model* model = nullptr;
        if (auto f = FindModel(host, root, modelName, rec, model); f.code >= 400) return f;
        pugi::xml_node s = ChildNamed(rec, "subModel", "name", name);
        if (!s) return NotFound("'" + modelName + "' has no submodel named '" + name + "'.");
        rec.remove_child(s);
        CascadeSubModel(root, modelName + "/" + name, "");
        if (effects > 0) {
            // Last, once nothing can refuse: the effects go as their own
            // sequence undo step. The row itself stays (empty), so undoing
            // that step and the layout step brings both back.
            auto sr = RunEdit(host, "Delete effects of " + modelName + "/" + name, true, [&]() -> SeqAutomationResult {
                std::vector<Effect*> all;
                for (size_t i = 0; i < row->GetEffectLayerCount(); ++i) {
                    EffectLayer* layer = row->GetEffectLayer(i);
                    for (int k = 0; k < layer->GetEffectCount(); ++k) all.push_back(layer->GetEffect(k));
                }
                for (Effect* e : all) {
                    if (!Exec(host).DeleteEffect(e)) return Error(500, "An effect on '" + modelName + "/" + name + "' could not be removed. Nothing was changed.");
                }
                return Ok();
            });
            if (sr.code >= 400) return sr;
            sequenceChanged = true;
        }
        nlohmann::json body;
        body["model"] = modelName;
        body["deleted"] = name;
        body["effectsDeleted"] = effects;
        if (sequenceChanged) body["sequenceUndo"] = "The effects were removed as one sequence undo step, separate from the layout undo step.";
        return Ok(body);
    });
    if (r.code >= 400 && sequenceChanged) RollBackLastStep(host, true, r);
    return r;
}

// ---- faces -------------------------------------------------------------------

std::vector<std::string> FaceParts(const std::string& type) {
    const bool ranges = type == "NodeRange";
    std::vector<std::string> p{ "FaceOutline" };
    if (ranges) p.push_back("FaceOutline2");
    for (const char* ph : kPhonemes) p.push_back(std::string("Mouth-") + ph);
    if (ranges) {
        for (const char* ph : kPhonemes) p.push_back(std::string("Mouth-") + ph + "2");
    }
    p.push_back("Eyes-Open");
    if (ranges) {
        p.push_back("Eyes-Open2");
        p.push_back("Eyes-Open3");
    }
    p.push_back("Eyes-Closed");
    if (ranges) {
        p.push_back("Eyes-Closed2");
        p.push_back("Eyes-Closed3");
    }
    return p;
}

std::vector<std::string> MatrixImageKeys() {
    std::vector<std::string> k;
    for (const char* ph : kPhonemes) {
        k.push_back(std::string("Mouth-") + ph + "-EyesOpen");
        k.push_back(std::string("Mouth-") + ph + "-EyesClosed");
    }
    return k;
}

bool Contains(const std::vector<std::string>& v, const std::string& s) {
    return std::find(v.begin(), v.end(), s) != v.end();
}

bool EndsWith(const std::string& s, const std::string& suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

// The face type as the faces editor reads a record (a missing Type comes
// from the old name-based faces).
std::string FaceType(pugi::xml_node f) {
    std::string type = f.attribute("Type").as_string();
    if (type.empty()) {
        const std::string name = f.attribute("Name").as_string();
        type = name == "Coro" || name == "SingleNode" ? "SingleNode" : name == "NodeRange" ? "NodeRange" : "Matrix";
    }
    if (type == "Coro") type = "SingleNode";
    if (type != "SingleNode" && type != "NodeRange") type = "Matrix";
    return type;
}

nlohmann::json FaceToJson(pugi::xml_node f) {
    const std::string type = FaceType(f);
    const auto parts = FaceParts("NodeRange");
    const auto images = MatrixImageKeys();
    nlohmann::json j;
    j["name"] = f.attribute("Name").as_string();
    j["type"] = type;
    nlohmann::json nodes = nlohmann::json::object(), colors = nlohmann::json::object(), imgs = nlohmann::json::object(), extra = nlohmann::json::object();
    for (pugi::xml_attribute a : f.attributes()) {
        const std::string k = a.name();
        if (k == "Name" || k == "Type") continue;
        if (k == "CustomColors") {
            j["customColors"] = std::string(a.value()) == "1";
        } else if (k == "ImagePlacement") {
            j["imagePlacement"] = a.value();
        } else if (k == FacesEffect::STATE_OUTLINE_KEY) {
            j["stateOutline"] = a.value();
        } else if (type == "Matrix" && Contains(images, k)) {
            imgs[k] = a.value();
        } else if (type != "Matrix" && Contains(parts, k)) {
            nodes[k] = a.value();
        } else if (type != "Matrix" && EndsWith(k, "-Color") && Contains(parts, k.substr(0, k.size() - 6))) {
            colors[k.substr(0, k.size() - 6)] = a.value();
        } else {
            extra[k] = a.value();
        }
    }
    if (type == "Matrix") {
        j["images"] = imgs;
    } else {
        j["nodes"] = nodes;
        if (!colors.empty()) j["colors"] = colors;
    }
    if (!extra.empty()) j["extra"] = extra;
    return j;
}

// Attributes a caller passes through `extra`: none the commands set
// themselves, and none the loader treats as files or node lists.
bool ExtraAllowed(const std::string& k, bool states, std::string& why) {
    if (!LayoutRecords::IsValidAttributeName(k)) {
        why = "'" + k + "' isn't a valid attribute name";
        return false;
    }
    if (k == "Name" || k == "Type" || k == "CustomColors" || k == "ImagePlacement" || k == FacesEffect::STATE_OUTLINE_KEY || LayoutRecords::IsBookkeepingAttribute(k)) {
        why = "'" + k + "' is set by its own argument";
        return false;
    }
    if (!states && (k.rfind("Mouth", 0) == 0 || k.rfind("Eyes", 0) == 0 || k.rfind("FaceOutline", 0) == 0 || EndsWith(k, "-Color"))) {
        why = "'" + k + "' is a face part; set it in 'nodes', 'colors' or 'images'";
        return false;
    }
    if (states && !k.empty() && k[0] == 's') {
        why = "'" + k + "' would be read as a state; set states in 'states'";
        return false;
    }
    return true;
}

SeqAutomationResult CmdGetFaces(ISeqAutomationHost& host, const nlohmann::json& args) {
    return ReadDefinitions(host, args, "faceInfo", "Name", "faces", &FaceToJson);
}

SeqAutomationResult PrepareFace(ISeqAutomationHost& host, const nlohmann::json& args, LayoutItemEdit& out) {
    std::string err;
    const std::string modelName = StringOr(args, "model", "", err);
    const std::string name = StringOr(args, "name", "", err);
    const std::string type = StringOr(args, "type", "", err);
    const std::string placement = StringOr(args, "imagePlacement", "", err);
    const std::string stateOutline = StringOr(args, "stateOutline", "", err);
    auto custom = GetBool(args, "customColors", err);
    if (!err.empty()) return BadArgs(err);
    std::string why;
    if (!ValidChildName(name, why)) return BadArgs("'" + name + "' can't be a face name: " + why + ".");
    if (type != "NodeRange" && type != "SingleNode" && type != "Matrix") return BadArgs("'type' must be \"NodeRange\", \"SingleNode\" or \"Matrix\".");
    for (const char* k : { "nodes", "colors", "images", "extra" }) {
        if (args.contains(k) && !args[k].is_null() && !args[k].is_object()) return BadArgs(std::string("'") + k + "' must be an object.");
    }
    const nlohmann::json nodes = ObjectArg(args, "nodes");
    const nlohmann::json colors = ObjectArg(args, "colors");
    const nlohmann::json images = ObjectArg(args, "images");
    const nlohmann::json extra = ObjectArg(args, "extra");
    const auto parts = FaceParts(type);
    if (type == "Matrix") {
        if (!nodes.empty()) return BadArgs("A Matrix face shows pictures: give 'images', not 'nodes'.");
        if (!colors.empty()) return BadArgs("A Matrix face has no part colors.");
        if (!placement.empty() && std::none_of(std::begin(kImagePlacements), std::end(kImagePlacements), [&](const char* p) { return placement == p; })) {
            return BadArgs("'imagePlacement' must be \"Centered\", \"Scaled\", \"Scale Keep Aspect Ratio\" or \"Scale Keep Aspect Ratio Crop\".");
        }
    } else {
        if (!images.empty()) return BadArgs("Only a Matrix face has 'images'.");
        if (!placement.empty()) return BadArgs("Only a Matrix face has 'imagePlacement'.");
    }
    if (!stateOutline.empty() && type != "NodeRange") return BadArgs("Only a NodeRange face has a 'stateOutline'.");
    const auto imageKeys = MatrixImageKeys();
    std::vector<std::pair<std::string, std::string>> imageValues;
    for (auto& [k, v] : images.items()) {
        if (!Contains(imageKeys, k)) return BadArgs("'images' keys are Mouth-<phoneme>-EyesOpen or Mouth-<phoneme>-EyesClosed (phonemes AI, E, etc, FV, L, MBP, O, rest, U, WQ); '" + k + "' isn't one.");
        if (!v.is_string()) return BadArgs("'images." + k + "' must be a file path.");
        const std::string path = v.get<std::string>();
        if (path.size() > 4096) return BadArgs("'images." + k + "' is too long.");
        if (!path.empty() && !CallerMayUseFiles(host) && !FileInShow(host, path)) {
            return Error(403, "'" + path + "' (images." + k + ") isn't in the show or media folders; only programs on this computer may use other files. Put the file in the show folder first.");
        }
        imageValues.emplace_back(k, path);
    }
    for (auto& [k, v] : colors.items()) {
        if (!Contains(parts, k)) return BadArgs("'colors' keys are the face parts of 'nodes'; '" + k + "' isn't one for a " + type + " face.");
        if (!v.is_string() || !IsHexColor(v.get<std::string>())) return BadArgs("'colors." + k + "' must be a color like \"#FF0000\".");
    }
    for (auto& [k, v] : extra.items()) {
        if (!ExtraAllowed(k, false, why)) return BadArgs("extra: " + why + ".");
        if (!ScalarToString(v)) return BadArgs("'extra." + k + "' must be a string, number or boolean.");
    }

    out.name = modelName + "/" + name;
    out.label = "Set face " + out.name;
    out.checkModel = modelName;
    out.edit = [=, &host](pugi::xml_node root) -> SeqAutomationResult {
        pugi::xml_node rec;
        Model* model = nullptr;
        if (auto r = FindModel(host, root, modelName, rec, model); r.code >= 400) return r;
        std::vector<std::pair<std::string, std::string>> nodeValues;
        for (auto& [k, v] : nodes.items()) {
            if (!Contains(parts, k)) {
                std::string list;
                for (const auto& p : parts) list += (list.empty() ? "" : ", ") + p;
                return BadArgs("'" + k + "' isn't a part of a " + type + " face; the parts are " + list + ".");
            }
            if (!v.is_string()) return BadArgs("'nodes." + k + "' must be a string.");
            std::string value = v.get<std::string>(), bad;
            if (type == "NodeRange") {
                std::string clean;
                if (!CheckNodeList(value, model->GetNodeCount(), false, clean, bad)) return BadArgs("nodes." + k + ": " + bad + ". Nothing was changed.");
                value = clean;
            } else if (!CheckNodeNames(value, model, bad)) {
                return BadArgs("nodes." + k + ": " + bad + ". Nothing was changed.");
            }
            if (!value.empty()) nodeValues.emplace_back(k, value);
        }
        if (!stateOutline.empty()) {
            const auto state = model->GetStateInfo().find(stateOutline);
            if (state == model->GetStateInfo().end()) {
                return BadArgs("'" + modelName + "' has no state named '" + stateOutline + "'; add it with setState first. Nothing was changed.");
            }
            if (!FacesEffect::IsOutlineState(state->second)) {
                return BadArgs("The state '" + stateOutline + "' can't be an outline: it must be a NodeRange state with customColors on. Nothing was changed.");
            }
        }
        pugi::xml_node f = ChildNamed(rec, "faceInfo", "Name", name);
        const bool created = !f;
        if (created) {
            f = InsertChild(rec, "faceInfo", nullptr);
        } else {
            ClearAttributes(f, false);
        }
        LayoutRecords::SetAttribute(f, "Name", name);
        LayoutRecords::SetAttribute(f, "Type", type);
        const bool customColors = custom ? *custom : (!colors.empty());
        if (type != "Matrix" && (custom || customColors)) LayoutRecords::SetAttribute(f, "CustomColors", customColors ? "1" : "0");
        for (const auto& [k, v] : nodeValues) LayoutRecords::SetAttribute(f, k.c_str(), v);
        for (auto& [k, v] : colors.items()) LayoutRecords::SetAttribute(f, (k + "-Color").c_str(), v.get<std::string>());
        for (const auto& [k, v] : imageValues) {
            if (!v.empty()) LayoutRecords::SetAttribute(f, k.c_str(), v);
        }
        if (!stateOutline.empty()) LayoutRecords::SetAttribute(f, FacesEffect::STATE_OUTLINE_KEY, stateOutline);
        if (type == "Matrix") LayoutRecords::SetAttribute(f, "ImagePlacement", placement.empty() ? std::string("Scaled") : placement);
        for (auto& [k, v] : extra.items()) LayoutRecords::SetAttribute(f, k.c_str(), *ScalarToString(v));
        nlohmann::json body;
        body["model"] = modelName;
        body["name"] = name;
        body["created"] = created;
        return Ok(body);
    };
    return Ok();
}

SeqAutomationResult CmdSetFace(ISeqAutomationHost& host, const nlohmann::json& args) {
    return RunLayoutItems(host, args, "faces", "Set faces", true, [&host](const nlohmann::json& item, LayoutItemEdit& out) { return PrepareFace(host, item, out); });
}

// ---- states ------------------------------------------------------------------

std::string StateType(pugi::xml_node s) {
    std::string type = s.attribute("Type").as_string();
    if (type.empty()) {
        const std::string name = s.attribute("Name").as_string();
        type = name == "NodeRange" ? "NodeRange" : "SingleNode";
    }
    return type == "NodeRange" ? "NodeRange" : "SingleNode";
}

// "s12", "s012-Name", "s3-Color" -> 12 / 12 / 3 and the suffix; -1 otherwise.
int StateIndex(const std::string& key, std::string& suffix) {
    if (key.size() < 2 || key[0] != 's') return -1;
    size_t i = 1;
    while (i < key.size() && std::isdigit((unsigned char)key[i])) ++i;
    if (i == 1 || i > 6) return -1;
    suffix = key.substr(i);
    if (!suffix.empty() && suffix != "-Name" && suffix != "-Color") return -1;
    return (int)std::strtol(key.substr(1, i - 1).c_str(), nullptr, 10);
}

nlohmann::json StateToJson(pugi::xml_node s) {
    nlohmann::json j;
    j["name"] = s.attribute("Name").as_string();
    j["type"] = StateType(s);
    std::map<int, nlohmann::json> rows;
    nlohmann::json extra = nlohmann::json::object();
    for (pugi::xml_attribute a : s.attributes()) {
        const std::string k = a.name();
        if (k == "Name" || k == "Type") continue;
        if (k == "CustomColors") {
            j["customColors"] = std::string(a.value()) == "1";
            continue;
        }
        std::string suffix;
        const int index = StateIndex(k, suffix);
        if (index < 0) {
            extra[k] = a.value();
            continue;
        }
        nlohmann::json& row = rows[index];
        row["index"] = index;
        if (suffix.empty()) row["nodes"] = a.value();
        else if (suffix == "-Name") row["name"] = a.value();
        else row["color"] = a.value();
    }
    nlohmann::json list = nlohmann::json::array();
    for (auto& [i, row] : rows) {
        if (!row.contains("name")) row["name"] = "";
        if (!row.contains("nodes")) row["nodes"] = "";
        list.push_back(row);
    }
    j["states"] = list;
    if (!extra.empty()) j["extra"] = extra;
    return j;
}

SeqAutomationResult CmdGetStates(ISeqAutomationHost& host, const nlohmann::json& args) {
    return ReadDefinitions(host, args, "stateInfo", "Name", "states", &StateToJson);
}

SeqAutomationResult PrepareState(ISeqAutomationHost& host, const nlohmann::json& args, LayoutItemEdit& out) {
    std::string err;
    const std::string modelName = StringOr(args, "model", "", err);
    const std::string name = StringOr(args, "name", "", err);
    const std::string type = StringOr(args, "type", "", err);
    auto custom = GetBool(args, "customColors", err);
    if (!err.empty()) return BadArgs(err);
    std::string why;
    if (!ValidChildName(name, why)) return BadArgs("'" + name + "' can't be a state name: " + why + ".");
    if (type != "NodeRange" && type != "SingleNode") return BadArgs("'type' must be \"NodeRange\" or \"SingleNode\".");
    if (!args.contains("states") || !args["states"].is_array() || args["states"].empty()) {
        return BadArgs("'states' is required: [{\"name\":\"on\", \"nodes\":\"1-10\", \"color\":\"#FF0000\"}, ...].");
    }
    if (args.contains("extra") && !args["extra"].is_null() && !args["extra"].is_object()) return BadArgs("'extra' must be an object.");
    const nlohmann::json extra = ObjectArg(args, "extra");
    for (auto& [k, v] : extra.items()) {
        if (!ExtraAllowed(k, true, why)) return BadArgs("extra: " + why + ".");
        if (!ScalarToString(v)) return BadArgs("'extra." + k + "' must be a string, number or boolean.");
    }
    struct Row {
        int index;
        std::string name, nodes, color;
    };
    std::vector<Row> rows;
    std::set<int> used;
    bool anyColor = false;
    const nlohmann::json& list = args["states"];
    if (list.size() > (size_t)kMaxStateIndex) return BadArgs("A state definition can have at most " + std::to_string(kMaxStateIndex) + " states.");
    for (size_t i = 0; i < list.size(); ++i) {
        const std::string at = "states[" + std::to_string(i) + "]";
        if (!list[i].is_object()) return BadArgs(at + " must be an object.");
        Row row;
        std::string e;
        row.name = StringOr(list[i], "name", "", e);
        row.nodes = StringOr(list[i], "nodes", "", e);
        row.color = StringOr(list[i], "color", "", e);
        const long long index = IntOr(list[i], "index", 0, e);
        if (!e.empty()) return BadArgs(at + ": " + e);
        if (index < 0 || index > kMaxStateIndex) return BadArgs(at + ": 'index' must be from 1 to " + std::to_string(kMaxStateIndex) + ".");
        row.index = index > 0 ? (int)index : 0;
        if (row.name.size() > 1000 || std::any_of(row.name.begin(), row.name.end(), [](unsigned char c) { return c < 0x20 || c == 0x7f; })) {
            return BadArgs(at + ": 'name' is too long or has control characters.");
        }
        // The states editor keeps state names in lower case; the State effect
        // and timing tracks match them that way.
        std::transform(row.name.begin(), row.name.end(), row.name.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        if (!row.color.empty() && !IsHexColor(row.color)) return BadArgs(at + ": 'color' must be a color like \"#FF0000\".");
        anyColor |= !row.color.empty();
        if (row.nodes.empty() && row.name.empty()) return BadArgs(at + " needs 'nodes' or a 'name'.");
        rows.push_back(row);
    }
    int next = 1;
    for (auto& row : rows) {
        if (row.index > 0 && !used.insert(row.index).second) return BadArgs("Two states have index " + std::to_string(row.index) + ".");
    }
    for (auto& row : rows) {
        if (row.index > 0) continue;
        while (used.count(next)) ++next;
        if (next > kMaxStateIndex) return BadArgs("Too many states.");
        row.index = next;
        used.insert(next);
    }

    out.name = modelName + "/" + name;
    out.label = "Set state " + out.name;
    out.checkModel = modelName;
    out.edit = [=, &host](pugi::xml_node root) mutable -> SeqAutomationResult {
        pugi::xml_node rec;
        Model* model = nullptr;
        if (auto r = FindModel(host, root, modelName, rec, model); r.code >= 400) return r;
        for (size_t i = 0; i < rows.size(); ++i) {
            if (rows[i].nodes.empty()) continue;
            std::string bad;
            if (type == "NodeRange") {
                std::string clean;
                if (!CheckNodeList(rows[i].nodes, model->GetNodeCount(), false, clean, bad)) return BadArgs("states[" + std::to_string(i) + "]: " + bad + ". Nothing was changed.");
                rows[i].nodes = clean;
            } else if (!CheckNodeNames(rows[i].nodes, model, bad)) {
                return BadArgs("states[" + std::to_string(i) + "]: " + bad + ". Nothing was changed.");
            }
        }
        pugi::xml_node s = ChildNamed(rec, "stateInfo", "Name", name);
        const bool created = !s;
        if (created) {
            s = InsertChild(rec, "stateInfo", "faceInfo");
        } else {
            ClearAttributes(s, false);
        }
        LayoutRecords::SetAttribute(s, "Name", name);
        LayoutRecords::SetAttribute(s, "Type", type);
        const bool customColors = custom ? *custom : anyColor;
        if (custom || customColors) LayoutRecords::SetAttribute(s, "CustomColors", customColors ? "1" : "0");
        for (const auto& row : rows) {
            char key[16];
            snprintf(key, sizeof(key), "s%03d", row.index);
            const std::string k = key;
            if (!row.nodes.empty()) LayoutRecords::SetAttribute(s, k.c_str(), row.nodes);
            if (!row.name.empty()) LayoutRecords::SetAttribute(s, (k + "-Name").c_str(), row.name);
            if (!row.color.empty()) LayoutRecords::SetAttribute(s, (k + "-Color").c_str(), row.color);
        }
        for (auto& [k, v] : extra.items()) LayoutRecords::SetAttribute(s, k.c_str(), *ScalarToString(v));
        nlohmann::json body;
        body["model"] = modelName;
        body["name"] = name;
        body["created"] = created;
        return Ok(body);
    };
    return Ok();
}

SeqAutomationResult CmdSetState(ISeqAutomationHost& host, const nlohmann::json& args) {
    return RunLayoutItems(host, args, "definitions", "Set states", true, [&host](const nlohmann::json& item, LayoutItemEdit& out) { return PrepareState(host, item, out); });
}

// ---- deleting and renaming faces and states ------------------------------------

struct DefinitionKind {
    const char* tag;  // faceInfo | stateInfo
    const char* noun; // face | state
    std::vector<std::string> effects;
    const char* setting; // the effect setting that names the definition
};
const DefinitionKind kFace{ "faceInfo", "face", { "Faces", "CoroFaces" }, "E_CHOICE_Faces_FaceDefinition" };
const DefinitionKind kState{ "stateInfo", "state", { "State" }, "E_CHOICE_State_StateDefinition" };

// The effects naming a face or state. A state is also named by Faces effects
// that use it as their outline.
std::vector<Use> UsesOf(ISeqAutomationHost& host, const std::string& model, const DefinitionKind& kind, const std::string& name) {
    auto uses = DefinitionUses(host, model, kind.effects, kind.setting, name);
    if (std::string_view(kind.tag) == "stateInfo") {
        const auto outlines = DefinitionUses(host, model, kFace.effects, "E_CHOICE_Faces_UseState", name);
        uses.insert(uses.end(), outlines.begin(), outlines.end());
    }
    return uses;
}

// Faces naming the state as their outline follow a rename; "" removes the name.
void SetFaceStateOutlines(pugi::xml_node rec, const std::string& from, const std::string& to) {
    for (pugi::xml_node f : rec.children("faceInfo")) {
        if (from != f.attribute("StateOutline").as_string()) continue;
        if (to.empty()) {
            f.remove_attribute("StateOutline");
        } else {
            LayoutRecords::SetAttribute(f, "StateOutline", to);
        }
    }
}

SeqAutomationResult DeleteDefinition(ISeqAutomationHost& host, const nlohmann::json& args, const DefinitionKind& kind) {
    std::string err;
    const std::string modelName = StringOr(args, "model", "", err);
    const std::string name = StringOr(args, "name", "", err);
    const bool force = BoolOr(args, "force", false, err);
    if (!err.empty()) return BadArgs(err);
    if (name.empty()) return BadArgs(std::string("'name' is required: the ") + kind.noun + " to delete.");
    const auto uses = UsesOf(host, modelName, kind, name);
    if (!uses.empty() && !force) {
        SeqAutomationResult refusal = Refused(std::to_string(uses.size()) + " effect(s) in the open sequence use the " + kind.noun + " '" + name +
                                              "'. Nothing was deleted. Pass force:true to delete it anyway (those effects then show nothing until changed).");
        refusal.body["effects"] = uses.size();
        return refusal;
    }
    return RunLayoutEdit(host, LabelOr(args, std::string("Delete ") + kind.noun + " " + modelName + "/" + name), [&](pugi::xml_node root) -> SeqAutomationResult {
        pugi::xml_node rec;
        Model* model = nullptr;
        if (auto r = FindModel(host, root, modelName, rec, model); r.code >= 400) return r;
        pugi::xml_node d = ChildNamed(rec, kind.tag, "Name", name);
        if (!d) return NotFound("'" + modelName + "' has no " + kind.noun + " named '" + name + "'.");
        rec.remove_child(d);
        if (std::string_view(kind.tag) == "stateInfo") {
            SetFaceStateOutlines(rec, name, "");
        }
        nlohmann::json body;
        body["model"] = modelName;
        body["deleted"] = name;
        body["effectsUsingIt"] = uses.size();
        return Ok(body);
    });
}

// Renames a face or state and points the effects that use it at the new
// name, as one sequence undo step next to the layout step (the desktop's
// faces editor does the same for faces, SequenceElements::RenameModelFaceReferences).
SeqAutomationResult RenameDefinition(ISeqAutomationHost& host, const nlohmann::json& args, const DefinitionKind& kind) {
    std::string err;
    const std::string modelName = StringOr(args, "model", "", err);
    const std::string from = StringOr(args, "from", "", err);
    const std::string to = StringOr(args, "to", "", err);
    if (!err.empty()) return BadArgs(err);
    if (from.empty() || to.empty()) return BadArgs("'from' (the current name) and 'to' (the new name) are required.");
    if (from == to) return BadArgs("'from' and 'to' are the same name.");
    std::string why;
    if (!ValidChildName(to, why)) return BadArgs("'" + to + "' can't be a " + kind.noun + " name: " + why + ".");
    const auto uses = UsesOf(host, modelName, kind, from);
    if (std::string refusal = RowsOutsideSession(host, RowsOf(uses), "Renaming the " + std::string(kind.noun) + " '" + from + "' changes the effects that use it"); !refusal.empty()) {
        return Refused(refusal);
    }
    bool sequenceChanged = false;
    SeqAutomationResult r = RunLayoutEdit(host, LabelOr(args, std::string("Rename ") + kind.noun + " " + modelName + "/" + from), [&](pugi::xml_node root) -> SeqAutomationResult {
        pugi::xml_node rec;
        Model* model = nullptr;
        if (auto f = FindModel(host, root, modelName, rec, model); f.code >= 400) return f;
        pugi::xml_node d = ChildNamed(rec, kind.tag, "Name", from);
        if (!d) return NotFound("'" + modelName + "' has no " + kind.noun + " named '" + from + "'.");
        if (ChildNamed(rec, kind.tag, "Name", to)) return Refused("'" + modelName + "' already has a " + kind.noun + " named '" + to + "'. Nothing was changed.");
        LayoutRecords::SetAttribute(d, "Name", to);
        if (std::string_view(kind.tag) == "stateInfo") {
            SetFaceStateOutlines(rec, from, to);
        }
        if (!uses.empty()) {
            auto sr = RunEdit(host, std::string("Rename ") + kind.noun + " in effects", false, [&]() -> SeqAutomationResult {
                for (const auto& u : uses) {
                    if (!Exec(host).SetEffectSetting(u.effect, u.key, to)) return Error(500, "An effect could not be changed. Nothing was changed.");
                }
                return Ok();
            });
            if (sr.code >= 400) return sr;
            sequenceChanged = true;
        }
        nlohmann::json body;
        body["model"] = modelName;
        body["from"] = from;
        body["to"] = to;
        body["effectsChanged"] = uses.size();
        if (sequenceChanged) body["sequenceUndo"] = "The effects that use it were changed as one sequence undo step, separate from the layout undo step.";
        return Ok(body);
    });
    if (r.code >= 400 && sequenceChanged) RollBackLastStep(host, false, r);
    return r;
}

SeqAutomationResult CmdDeleteFace(ISeqAutomationHost& host, const nlohmann::json& args) { return DeleteDefinition(host, args, kFace); }
SeqAutomationResult CmdRenameFace(ISeqAutomationHost& host, const nlohmann::json& args) { return RenameDefinition(host, args, kFace); }
SeqAutomationResult CmdDeleteState(ISeqAutomationHost& host, const nlohmann::json& args) { return DeleteDefinition(host, args, kState); }
SeqAutomationResult CmdRenameState(ISeqAutomationHost& host, const nlohmann::json& args) { return RenameDefinition(host, args, kState); }

const char* const kGetDefinitionsSchema = R"({"type":"object","properties":{
                        "model":{"type":"string"},
                        "names":{"description":"Only these (a name or an array of names); any the model doesn't have come back in 'notFound'. Left out or empty: all.","anyOf":[{"type":"string"},{"type":"array","items":{"type":"string"}}]},
                        "namesOnly":{"type":"boolean","description":"Reply with 'names', an array of the names, instead of the whole definitions."}},
                        "required":["model"]})";

void AddLayoutCommand(std::vector<SeqAutomationCommand>& out, const char* name, const char* description, const char* schema, SeqAutomationHandler handler) {
    SeqAutomationCommand c{ name, description, nlohmann::json::parse(schema), handler, true, false, false };
    c.layout = true;
    out.push_back(std::move(c));
}

} // namespace

void RegisterLayoutSubModelsCommands(std::vector<SeqAutomationCommand>& out) {
    out.push_back({ "getSubModels",
                    "List a model's submodels in the shape setSubModel takes: name, type (\"ranges\" or \"subbuffer\"), layout, "
                    "bufferStyle, and strands (one node list per row, nodes numbered from 1) or subBuffer. Also gives the "
                    "model's nodeCount and each submodel's aliases. names narrows the list; namesOnly gives just the names.",
                    nlohmann::json::parse(kGetDefinitionsSchema),
                    &CmdGetSubModels, false, false, false });
    AddLayoutCommand(out, "setSubModel",
                     "Create or replace one submodel of a model, as one layout undo step. A \"ranges\" submodel lists its nodes "
                     "row by row in 'strands' (\"1-10,15\", ranges may run backwards, empty entries leave gaps); a \"subbuffer\" "
                     "submodel is a rectangle of the model's buffer, 'subBuffer' = \"x1xy1xx2xy2\" in percent. Nodes outside "
                     "the model are refused. Replacing keeps the submodel's aliases and its place. Needs model, name and strands (or "
                     "type \"subbuffer\" and subBuffer), or 'subModels' to set several at once. Needs an edit session asked "
                     "for with \"layout\": true.",
                     R"({"type":"object","properties":{
                        "model":{"type":"string"},
                        "name":{"type":"string","description":"The submodel; created when the model has none of that name."},
                        "type":{"type":"string","enum":["ranges","subbuffer"],"description":"Default ranges."},
                        "layout":{"type":"string","enum":["horizontal","vertical"],"description":"How the strands stack in the buffer (ranges). Default horizontal."},
                        "bufferStyle":{"type":"string","enum":["Default","Keep XY","Stacked Strands"]},
                        "strands":{"type":"array","items":{"type":"string"},"description":"Node lists, one per row (ranges)."},
                        "subBuffer":{"type":"string","description":"\"x1xy1xx2xy2\", e.g. \"0x0x50x100\" (subbuffer)."},
                        "subModels":{"type":"array","description":"Set several in one call and one undo step, all or nothing: each item takes the fields above, a submodel only once. Of the fields above only 'model' may be given beside the array.","items":{"type":"object"}},
                        "label":{"type":"string"}}})",
                     &CmdSetSubModel);
    AddLayoutCommand(out, "renameSubModel",
                     "Rename a submodel as one layout undo step. Group member lists naming \"Model/Old\" follow, and so does the "
                     "submodel's row in the open sequence with its effects. Refused (409) when the model already has a submodel "
                     "of that name. Needs an edit session asked for with \"layout\": true.",
                     R"({"type":"object","properties":{"model":{"type":"string"},"from":{"type":"string"},"to":{"type":"string"},"label":{"type":"string"}},"required":["model","from","to"]})",
                     &CmdRenameSubModel);
    AddLayoutCommand(out, "deleteSubModel",
                     "Delete a submodel as one layout undo step; it is taken out of groups. When the open sequence has effects on "
                     "its row the call is refused (409) unless deleteEffects is true; then the effects are removed first as one "
                     "sequence undo step (undo both to get everything back). Needs an edit session asked for with \"layout\": true.",
                     R"({"type":"object","properties":{"model":{"type":"string"},"name":{"type":"string"},"deleteEffects":{"type":"boolean"},"label":{"type":"string"}},"required":["model","name"]})",
                     &CmdDeleteSubModel);

    out.push_back({ "getFaces",
                    "List a model's face definitions in the shape setFace takes: name, type (NodeRange, SingleNode or Matrix), "
                    "nodes (face part -> node list), colors and customColors, stateOutline, or for Matrix faces images and imagePlacement, "
                    "plus any other stored attributes in 'extra'. names narrows the list; namesOnly gives just the names.",
                    nlohmann::json::parse(kGetDefinitionsSchema),
                    &CmdGetFaces, false, false, false });
    AddLayoutCommand(out, "setFace",
                     "Create or replace one face definition (used by the Faces effect) as one layout undo step. NodeRange faces map "
                     "parts to node ranges (\"1-10,15\"); SingleNode faces map parts to node names (\"Node 3\"). Parts: FaceOutline, "
                     "Mouth-AI, Mouth-E, Mouth-etc, Mouth-FV, Mouth-L, Mouth-MBP, Mouth-O, Mouth-rest, Mouth-U, Mouth-WQ, Eyes-Open, "
                     "Eyes-Closed; NodeRange also FaceOutline2, Mouth-<phoneme>2, Eyes-Open2/3 and Eyes-Closed2/3. 'colors' gives "
                     "parts their own color (turns customColors on). Matrix faces show a picture per phoneme: 'images' keys are "
                     "Mouth-<phoneme>-EyesOpen / -EyesClosed. "
                     "A NodeRange face can name a 'stateOutline' (State as outline): a "
                     "NodeRange state of the model with customColors on, made with setState first. Faces effects placed from "
                     "then on show it as their outline; effects already in sequences don't change. Replacing a face without "
                     "'stateOutline' removes it. "
                     "Picture files must be in the show or media folders unless the caller "
                     "is a program on this computer. Needs model, name and type, or 'faces' to set several at once. Needs an edit session "
                     "asked for with \"layout\": true.",
                     R"({"type":"object","properties":{
                        "model":{"type":"string"},
                        "name":{"type":"string"},
                        "type":{"type":"string","enum":["NodeRange","SingleNode","Matrix"]},
                        "nodes":{"type":"object","description":"Face part -> nodes."},
                        "colors":{"type":"object","description":"Face part -> \"#RRGGBB\"."},
                        "customColors":{"type":"boolean"},
                        "stateOutline":{"type":"string","description":"NodeRange: name of the state that new Faces effects use as their outline."},
                        "images":{"type":"object","description":"Matrix: Mouth-<phoneme>-EyesOpen|EyesClosed -> picture file."},
                        "imagePlacement":{"type":"string","enum":["Centered","Scaled","Scale Keep Aspect Ratio","Scale Keep Aspect Ratio Crop"],"description":"Matrix only (default \"Scaled\")."},
                        "extra":{"type":"object","description":"Other attributes to keep (as getFaces reports them)."},
                        "faces":{"type":"array","description":"Set several in one call and one undo step, all or nothing: each item takes the fields above, a face only once. Of the fields above only 'model' may be given beside the array.","items":{"type":"object"}},
                        "label":{"type":"string"}}})",
                     &CmdSetFace);
    AddLayoutCommand(out, "renameFace",
                     "Rename a face definition as one layout undo step. Faces effects on the model's rows that use it are pointed "
                     "at the new name as one sequence undo step. Needs an edit session asked for with \"layout\": true.",
                     R"({"type":"object","properties":{"model":{"type":"string"},"from":{"type":"string"},"to":{"type":"string"},"label":{"type":"string"}},"required":["model","from","to"]})",
                     &CmdRenameFace);
    AddLayoutCommand(out, "deleteFace",
                     "Delete a face definition as one layout undo step. Refused (409) while effects in the open sequence use it, "
                     "unless force is true. Needs an edit session asked for with \"layout\": true.",
                     R"({"type":"object","properties":{"model":{"type":"string"},"name":{"type":"string"},"force":{"type":"boolean"},"label":{"type":"string"}},"required":["model","name"]})",
                     &CmdDeleteFace);

    out.push_back({ "getStates",
                    "List a model's state definitions in the shape setState takes: name, type (NodeRange or SingleNode), "
                    "customColors and states [{index, name, nodes, color}]. names narrows the list; namesOnly gives just the names.",
                    nlohmann::json::parse(kGetDefinitionsSchema),
                    &CmdGetStates, false, false, false });
    AddLayoutCommand(out, "setState",
                     "Create or replace one state definition (used by the State effect) as one layout undo step. Each state has a "
                     "name (kept in lower case), nodes (NodeRange: \"1-10,15\"; SingleNode: node names) and an optional color "
                     "(turns customColors on). 'index' keeps a state's slot (1-999); without it states fill the free slots in order. "
                     "Needs model, name, type and states, or 'definitions' to set several at once. "
                     "Needs an edit session asked for with \"layout\": true.",
                     R"({"type":"object","properties":{
                        "model":{"type":"string"},
                        "name":{"type":"string"},
                        "type":{"type":"string","enum":["NodeRange","SingleNode"]},
                        "customColors":{"type":"boolean"},
                        "states":{"type":"array","items":{"type":"object","properties":{"name":{"type":"string"},"nodes":{"type":"string"},"color":{"type":"string"},"index":{"type":"integer"}}}},
                        "extra":{"type":"object"},
                        "definitions":{"type":"array","description":"Set several in one call and one undo step, all or nothing: each item takes the fields above, a state only once. Of the fields above only 'model' may be given beside the array.","items":{"type":"object"}},
                        "label":{"type":"string"}}})",
                     &CmdSetState);
    AddLayoutCommand(out, "renameState",
                     "Rename a state definition as one layout undo step. State effects on the model's rows that use it, and Faces "
                     "effects using it as their outline, are pointed "
                     "at the new name as one sequence undo step. Needs an edit session asked for with \"layout\": true.",
                     R"({"type":"object","properties":{"model":{"type":"string"},"from":{"type":"string"},"to":{"type":"string"},"label":{"type":"string"}},"required":["model","from","to"]})",
                     &CmdRenameState);
    AddLayoutCommand(out, "deleteState",
                     "Delete a state definition as one layout undo step. Refused (409) while effects in the open sequence use it, "
                     "unless force is true. Needs an edit session asked for with \"layout\": true.",
                     R"({"type":"object","properties":{"model":{"type":"string"},"name":{"type":"string"},"force":{"type":"boolean"},"label":{"type":"string"}},"required":["model","name"]})",
                     &CmdDeleteState);
}

} // namespace SeqAuto
