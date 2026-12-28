/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// Layout commands that add, rename and delete models and edit groups. Like
// every layout command they edit the layout's records and let the app apply
// the result, so the references other records hold to a model (group member
// lists, chained start channels, model sets) are rewritten here, the way
// ModelManager::Rename and Delete update the objects in memory.

#include "SeqAutomationInternal.h"
#include "SeqAutomationModelMeta.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <memory>
#include <ctime>
#include <set>

#include <nlohmann/json.hpp>

#include "Element.h"
#include "SequenceElements.h"
#include "ShowMergeApply.h"
#include "XmlSerializer/XmlSerializer.h"
#include "models/Model.h"
#include "models/ModelManager.h"
#include "models/ModelScreenLocation.h"
#include "utils/LayoutObjectId.h"
#include "utils/LayoutRenameHints.h"
#include "utils/LayoutRecords.h"
#include "utils/ShowSaveMerge.h"
#include "xLightsShowContext.h"

namespace SeqAuto {

// Model, group and view object names share one space. The editors strip
// these characters from a name, so a name that has any is refused rather than
// quietly changed.
bool ValidLayoutName(const std::string& name, std::string& why) {
    if (name.empty()) {
        why = "the name is empty";
        return false;
    }
    // SafeModelName strips only tab, CR and LF; the message promises every control character.
    const bool control = std::any_of(name.begin(), name.end(), [](unsigned char c) { return c < 0x20 || c == 0x7f; });
    if (control || Model::SafeModelName(name) != name) {
        why = "names can't start or end with a space or contain , ~ ! ; < > \" ' & : | / \\ @ or control characters";
        return false;
    }
    return true;
}

namespace {

// What CreateDefaultModel builds. It reports anything else through a dialog,
// so the types are checked here first.
struct ModelTypeInfo {
    const char* type;
    const char* description;
};
const ModelTypeInfo kModelTypes[] = {
    { "Arches", "Arches (strings of lights over a path)" },
    { "Candy Canes", "Candy canes" },
    { "Channel Block", "Channel block: plain channels with no pixels" },
    { "Circle", "Circle or ring of lights" },
    { "Cube", "Cube (3D)" },
    { "Custom", "Custom: any shape drawn on a grid" },
    { "DmxColdSpark", "DMX cold spark machines" },
    { "DmxCO2", "DMX CO2 jets" },
    { "DmxFlame", "DMX flame effect" },
    { "DmxFloodArea", "DMX flood area light" },
    { "DmxFloodlight", "DMX floodlight" },
    { "DmxFountain", "DMX fountain" },
    { "DmxGeneral", "DMX fixture, general" },
    { "DmxMovingHead", "DMX moving head" },
    { "DmxMovingHeadAdv", "DMX moving head, advanced" },
    { "DmxServo", "DMX servo" },
    { "DmxServo3d", "DMX servo, 3D" },
    { "DmxServo3Axis", "DMX servo with three axes" },
    { "DmxSkull", "DMX skull" },
    { "DmxSmoke", "DMX smoke machine" },
    { "DmxSnow", "DMX snow machine" },
    { "DmxBubble", "DMX bubble machine" },
    { "DmxLightBar", "DMX light bar, blinder, moving bar or other multi-cell fixture" },
    { "DmxBlinder", "DMX blinder: a DmxLightBar that starts as 2 x 2 white cells" },
    { "DmxStrobeBar", "DMX strobe bar: a DmxLightBar that starts as 8 white cells" },
    { "DmxMovingBar", "DMX moving bar: a DmxLightBar that starts as 8 RGBW cells that tilt" },
    { "Icicles", "Icicles" },
    { "Image", "A picture shown in the layout" },
    { "Label", "A text label" },
    { "Matrix", "Matrix or panel of pixels" },
    { "MultiPoint", "Multi point line" },
    { "Poly Line", "Poly line: a line through several points" },
    { "Single Line", "Single line of lights" },
    { "Sphere", "Sphere (3D)" },
    { "Spinner", "Spinner or starburst" },
    { "Star", "Star" },
    { "Tree", "Tree: a cone, flat or ribbon of strings" },
    { "Window Frame", "Window frame" },
    { "Wreath", "Wreath" },
};

bool KnownModelType(const std::string& type) {
    return std::any_of(std::begin(kModelTypes), std::end(kModelTypes), [&](const ModelTypeInfo& t) { return type == t.type; });
}

bool NameTaken(pugi::xml_node root, const std::string& name) {
    LayoutKind k;
    return (bool)FindLayoutRecord(root, name, std::nullopt, k);
}

// `base`, then base-2, base-3 ... the first name no record has.
std::string UniqueName(pugi::xml_node root, const std::string& base) {
    if (!NameTaken(root, base)) return base;
    for (int i = 2;; ++i) {
        std::string n = base + "-" + std::to_string(i);
        if (!NameTaken(root, n)) return n;
    }
}

// A member of a group list or model set: the model itself, or "Model/Sub".
bool MemberIs(const std::string& member, const std::string& name) {
    return member == name || member.substr(0, member.find('/')) == name;
}

bool RenameMember(std::string& member, const std::string& from, const std::string& to) {
    if (member == from) {
        member = to;
        return true;
    }
    const size_t slash = member.find('/');
    if (slash != std::string::npos && member.substr(0, slash) == from) {
        member = to + member.substr(slash);
        return true;
    }
    return false;
}

bool RenameInList(pugi::xml_node node, const char* attr, const std::string& from, const std::string& to) {
    pugi::xml_attribute a = node.attribute(attr);
    if (!a) return false;
    std::vector<std::string> members = LayoutRecords::SplitMembers(a.value());
    bool changed = false;
    for (auto& m : members) changed |= RenameMember(m, from, to);
    if (!changed) return false;
    std::vector<std::string> unique;
    for (auto& m : members) {
        if (std::find(unique.begin(), unique.end(), m) == unique.end()) unique.push_back(m);
    }
    a.set_value(LayoutRecords::JoinMembers(unique).c_str());
    return true;
}

// "@Model:1", "<Model:1" and ">Model:1" start channels name another model.
bool RenameChainedStart(pugi::xml_attribute a, const std::string& from, const std::string& to) {
    const std::string v = a.value();
    if (v.size() < 2 || (v[0] != '@' && v[0] != '<' && v[0] != '>')) return false;
    const size_t colon = v.find(':');
    if (colon == std::string::npos || v.substr(1, colon - 1) != from) return false;
    a.set_value((v.substr(0, 1) + to + v.substr(colon)).c_str());
    return true;
}

bool IsIndividualStartAttribute(const std::string& n) {
    return n.size() > 6 && n.compare(0, 6, "String") == 0 && std::all_of(n.begin() + 6, n.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
}

void CascadeRename(pugi::xml_node root, const std::string& from, const std::string& to) {
    for (pugi::xml_node m : LayoutSection(root, LayoutKind::Model).children("model")) {
        for (pugi::xml_attribute a : m.attributes()) {
            const std::string n = a.name();
            if (n == "StartChannel" || IsIndividualStartAttribute(n)) {
                RenameChainedStart(a, from, to);
            } else if (n == "ModelChain") {
                if (std::string(a.value()) == ">" + from) a.set_value((">" + to).c_str());
            } else if (n == "MotionParent" || n == "ShadowModelFor") {
                if (std::string(a.value()) == from) a.set_value(to.c_str());
            }
        }
    }
    for (pugi::xml_node g : LayoutSection(root, LayoutKind::Group).children("modelGroup")) {
        RenameInList(g, "models", from, to);
    }
    for (pugi::xml_node s : root.child("modelSets").children("modelSet")) {
        RenameInList(s, "models", from, to);
    }
    for (pugi::xml_node v : root.child("views").children("view")) {
        RenameInList(v, "models", from, to);
    }
}

void CascadeDelete(pugi::xml_node root, const std::string& name, const std::string& startChannel) {
    for (pugi::xml_node g : LayoutSection(root, LayoutKind::Group).children("modelGroup")) {
        pugi::xml_attribute a = g.attribute("models");
        if (!a) continue;
        std::vector<std::string> kept;
        for (auto& m : LayoutRecords::SplitMembers(a.value())) {
            if (!MemberIs(m, name)) kept.push_back(m);
        }
        a.set_value(LayoutRecords::JoinMembers(kept).c_str());
    }
    // A set needs two members to exist (ModelSet::IsPersistable).
    std::vector<pugi::xml_node> emptied;
    for (pugi::xml_node s : root.child("modelSets").children("modelSet")) {
        pugi::xml_attribute a = s.attribute("models");
        if (!a) continue;
        std::vector<std::string> kept;
        for (auto& m : LayoutRecords::SplitMembers(a.value())) {
            if (m != name) kept.push_back(m);
        }
        a.set_value(LayoutRecords::JoinMembers(kept).c_str());
        if (kept.size() < 2) emptied.push_back(s);
    }
    for (auto& s : emptied) s.parent().remove_child(s);
    const std::string chained = ">" + name + ":1";
    for (pugi::xml_node m : LayoutSection(root, LayoutKind::Model).children("model")) {
        if (std::string(m.attribute("StartChannel").value()) == chained) {
            LayoutRecords::SetAttribute(m, "StartChannel", startChannel);
        }
        if (std::string(m.attribute("MotionParent").value()) == name) {
            m.remove_attribute("MotionParent");
            m.remove_attribute("MotionParentPart");
        }
    }
}

bool ReadNames(const nlohmann::json& args, const char* key, std::vector<std::string>& out, std::string& err) {
    auto l = GetStringList(args, key, err);
    if (!err.empty()) return false;
    if (l) out = *l;
    return true;
}

// ---- listModelTypes ------------------------------------------------------

SeqAutomationResult CmdListModelTypes(ISeqAutomationHost& host, const nlohmann::json& args) {
    (void)args;
    const NoAppWork quiet(host);
    ModelManager& mm = host.Show().AllModels;
    nlohmann::json types = nlohmann::json::array();
    for (const auto& t : kModelTypes) {
        nlohmann::json j;
        j["type"] = t.type;
        j["description"] = t.description;
        Model* m = mm.CreateDefaultModel(t.type);
        if (m != nullptr) {
            pugi::xml_document doc = XmlSerializer().SerializeModel(m);
            nlohmann::json attrs = nlohmann::json::object();
            for (pugi::xml_attribute a : doc.document_element().child("model").attributes()) {
                const std::string n = a.name();
                if (n == "name" || n == "DisplayAs" || LayoutRecords::IsBookkeepingAttribute(n)) continue;
                attrs[n] = a.value();
            }
            j["defaults"] = attrs;
            delete m;
        }
        types.push_back(j);
    }
    nlohmann::json body;
    body["types"] = types;
    body["msg"] = "Pass a type to addModel. 'defaults' are the attributes a new model of the type starts with; override any of them through addModel's attributes (the string / node counts are NumStrings, NodesPerString and similar). describeModelType says what each attribute means, its range and choices, where the model's location sits relative to its lights and, for DMX types, the channels and setup.";
    return Ok(body);
}

// ---- describeModelType ---------------------------------------------------

nlohmann::json AttrToJson(const ModelAttrMeta& a, const std::map<std::string, std::string>& defaults) {
    nlohmann::json j = nlohmann::json::object();
    j["key"] = a.key;
    j["label"] = a.label;
    j["valueType"] = a.type;
    j["description"] = a.description;
    j["section"] = a.section;
    auto it = defaults.find(a.key);
    if (it != defaults.end()) j["default"] = it->second;
    if (a.hasRange) {
        j["min"] = a.min;
        j["max"] = a.max;
    }
    if (!a.units.empty()) j["units"] = a.units;
    if (!a.choices.empty()) {
        nlohmann::json ch = nlohmann::json::array();
        for (const auto& [value, label] : a.choices) ch.push_back({ { "value", value }, { "label", label } });
        j["choices"] = ch;
    }
    if (a.type == "bool") {
        const std::string d = it != defaults.end() ? it->second : "";
        if (d == "true" || d == "false") j["values"] = nlohmann::json::array({ "true", "false" });
        else if (d == "True" || d == "False") j["values"] = nlohmann::json::array({ "True", "False" });
        else if (d == "TRUE" || d == "FALSE") j["values"] = nlohmann::json::array({ "TRUE", "FALSE" });
        else j["values"] = nlohmann::json::array({ "1", "0" });
    }
    if (a.optional && it == defaults.end()) j["optional"] = true;
    return j;
}

SeqAutomationResult CmdDescribeModelType(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    const std::string type = StringOr(args, "type", "", err);
    if (!err.empty()) return BadArgs(err);
    nlohmann::json body = nlohmann::json::object();
    if (type.empty()) {
        nlohmann::json names = nlohmann::json::array();
        for (const auto& t : kModelTypes) names.push_back(t.type);
        body["types"] = names;
        nlohmann::json common = nlohmann::json::array();
        for (const auto& a : CommonModelAttributes()) common.push_back(AttrToJson(a, {}));
        body["common"] = common;
        body["msg"] = "Pass a type for that type's attributes, location and notes; 'common' are the attributes every type has. Type \"ModelGroup\" describes groups (setGroup's attributes).";
        return Ok(body);
    }
    if (type == "ModelGroup") {
        // What setGroup starts a new group with.
        const std::map<std::string, std::string> defaults = { { "LayoutGroup", "Default" }, { "GridSize", "400" }, { "layout", "minimalGrid" }, { "DefaultCamera", "2D" } };
        nlohmann::json attrs = nlohmann::json::array();
        for (const auto& a : GroupAttributes()) attrs.push_back(AttrToJson(a, defaults));
        body["type"] = type;
        body["description"] = "A group of models, submodels and other groups that effects can be put on as one.";
        body["attributes"] = attrs;
        body["msg"] = "Make and edit groups with setGroup (members, layoutGroup and these attributes). A group has no channels, wiring or location of its own.";
        return Ok(body);
    }
    const ModelTypeInfo* info = nullptr;
    for (const auto& t : kModelTypes) {
        if (type == t.type) info = &t;
    }
    if (info == nullptr) return NotFound("'" + type + "' is not a model type addModel makes; see listModelTypes.");
    const ModelTypeMeta* meta = FindModelTypeMeta(type);
    if (meta == nullptr) return Error(500, "No description is written for '" + type + "'.");

    std::map<std::string, std::string> defaults;
    std::vector<std::string> styles;
    nlohmann::json subModels = nlohmann::json::array();
    const NoAppWork quiet(host);
    if (Model* m = host.Show().AllModels.CreateDefaultModel(type)) {
        pugi::xml_document doc = XmlSerializer().SerializeModel(m);
        for (pugi::xml_attribute a : doc.document_element().child("model").attributes()) {
            const std::string n = a.name();
            if (n == "name" || n == "DisplayAs" || LayoutRecords::IsBookkeepingAttribute(n)) continue;
            defaults[n] = a.value();
        }
        styles = m->GetBufferStyles();
        for (const auto& d : m->GetDefaultSubModels()) subModels.push_back({ { "name", d.name }, { "lines", d.lines }, { "bufferStyle", d.bufferStyle } });
        delete m;
    }

    body["type"] = type;
    body["description"] = info->description;
    body["locationType"] = meta->locationType;
    body["location"] = meta->locationNote;
    nlohmann::json notes = nlohmann::json::array();
    for (const auto& n : meta->notes) {
        if (!n.empty()) notes.push_back(n);
    }
    body["notes"] = notes;
    nlohmann::json bs = nlohmann::json::array();
    for (const auto& s : styles) bs.push_back({ { "name", s }, { "description", BufferStyleDescription(s) } });
    body["bufferStyles"] = bs;
    if (!subModels.empty()) {
        body["defaultSubModels"] = subModels;
        notes.push_back("A new model of this type comes with submodels for its own parts (defaultSubModels, as they are with the default settings), "
                        "each a row effects can go on. addModel makes them for the attributes given. setLayoutAttributes adds the ones a change "
                        "brings and moves the ones nobody edited; one whose part is gone stays until deleteSubModel.");
        body["notes"] = notes;
    }
    nlohmann::json attrs = nlohmann::json::array();
    std::set<std::string> described;
    for (const auto& a : meta->attributes) {
        attrs.push_back(AttrToJson(a, defaults));
        described.insert(a.key);
    }
    body["attributes"] = attrs;
    nlohmann::json common = nlohmann::json::array();
    for (const auto& a : CommonModelAttributes()) {
        common.push_back(AttrToJson(a, defaults));
        described.insert(a.key);
    }
    body["common"] = common;
    nlohmann::json other = nlohmann::json::array();
    for (const auto& [k, v] : defaults) {
        if (!described.count(k)) other.push_back(k);
    }
    if (!other.empty()) body["undescribed"] = other;
    body["msg"] = "attributes and common are the keys getLayoutRecord shows and addModel / setLayoutAttributes take. 'default' is what a new model starts with; an attribute without one is only present once set. Location attributes are best set with setModelLocation, wiring (controller, port, start channel) with setModelWiring. Values are strings; booleans use the 'values' given.";
    return Ok(body);
}

// ---- addModel ------------------------------------------------------------

SeqAutomationResult AddOne(ISeqAutomationHost& host, pugi::xml_node root, const nlohmann::json& spec, const std::string& at, nlohmann::json& made) {
    if (!spec.is_object()) return BadArgs(at + "must be an object.");
    const NoAppWork quiet(host);
    std::string err;
    const std::string type = StringOr(spec, "type", "", err);
    const std::string wanted = StringOr(spec, "name", "", err);
    std::string layoutGroup = StringOr(spec, "layoutGroup", "", err);
    if (layoutGroup.empty()) layoutGroup = "Default";
    if (!err.empty()) return BadArgs(at + err);
    if (type.empty()) return BadArgs(at + "'type' is required (see listModelTypes).");
    if (!KnownModelType(type)) return BadArgs(at + "'" + type + "' is not a model type addModel makes; see listModelTypes. Nothing was changed.");

    std::string name;
    if (!wanted.empty()) {
        std::string why;
        if (!ValidLayoutName(wanted, why)) return BadArgs(at + "'" + wanted + "' can't be a name: " + why + ". Nothing was changed.");
        if (NameTaken(root, wanted)) return Refused(at + "the name '" + wanted + "' is already used by a model, group or view object. Nothing was changed.");
        name = wanted;
    } else {
        name = UniqueName(root, type);
    }

    ModelManager& mm = host.Show().AllModels;
    Model* m = mm.CreateDefaultModel(type);
    if (m == nullptr) return Error(500, at + "xLights could not make a default '" + type + "'.");
    m->SetName(name);
    pugi::xml_document one = XmlSerializer().SerializeModel(m);
    delete m;
    pugi::xml_node src = one.document_element().child("model");
    if (!src) return Error(500, at + "the new model could not be written out.");

    pugi::xml_node rec = LayoutSection(root, LayoutKind::Model).append_copy(src);
    LayoutObjectId::Write(rec, LayoutObjectId::Generate());
    LayoutRecords::SetAttribute(rec, "LayoutGroup", layoutGroup);
    if (spec.contains("attributes") && !spec["attributes"].is_null()) {
        if (!spec["attributes"].is_object()) return BadArgs(at + "'attributes' must be an object of key -> value.");
        for (auto& [key, val] : spec["attributes"].items()) {
            std::string why;
            if (key.empty()) return BadArgs(at + "an attribute name is empty.");
            if (!LayoutRecords::IsValidAttributeName(key)) return BadArgs(at + "'" + key + "' isn't a valid attribute name.");
            if (key == "name" || key == "Name") return BadArgs(at + "use 'name', not an attribute, to name the model.");
            if (key == "DisplayAs") return BadArgs(at + "the model type is 'type', not an attribute.");
            if (LayoutRecords::IsBookkeepingAttribute(key)) return BadArgs(at + "'" + key + "' is bookkeeping xLights keeps itself.");
            if (val.is_null()) {
                rec.remove_attribute(key.c_str());
                continue;
            }
            auto s = ScalarToString(val);
            if (!s) return BadArgs(at + "the value of '" + key + "' must be a string, number, boolean or null.");
            if (auto bad = CheckLayoutAttribute(host, LayoutKind::Model, key, *s); bad.code != 0) return bad;
            LayoutRecords::SetAttribute(rec, key.c_str(), *s);
        }
    }
    if (auto bad = CheckLayoutRecordSize(rec); bad.code != 0) return bad;
    // The default submodels fit the default model; make them again for this one.
    while (rec.remove_child("subModel")) {
    }
    std::unique_ptr<Model> check(ScratchModel(host, rec));
    if (check == nullptr) return BadArgs(at + "with those attributes the new " + type + " isn't a valid model. Nothing was changed.");
    const std::vector<std::string> subModels = check->FollowDefaultSubModels({});
    WriteSubModels(rec, *check, subModels);
    check.reset();
    if (spec.contains("center") && !spec["center"].is_null()) {
        nlohmann::json change = { { "center", spec["center"] } };
        // "units" may sit beside center or inside it.
        if (spec.contains("units")) change["units"] = spec["units"];
        if (spec["center"].is_object() && spec["center"].contains("units")) {
            change["units"] = spec["center"]["units"];
            change["center"].erase("units");
        }
        pugi::xml_node layoutRoot;
        for (pugi::xml_node c : rec.root().children()) {
            if (c.type() == pugi::node_element) {
                layoutRoot = c;
                break;
            }
        }
        if (auto bad = ConvertLocationUnits(layoutRoot, change); bad.code != 0) {
            bad.body["msg"] = at + bad.body.value("msg", std::string());
            return bad;
        }
        bool moved = false;
        const std::string why = SetRecordLocation(host, rec, LayoutKind::Model, change, moved);
        if (!why.empty()) return BadArgs(at + why + ". Nothing was changed.");
    }
    made = { { "name", name }, { "type", type } };
    if (!subModels.empty()) made["subModels"] = subModels;
    return Ok();
}

SeqAutomationResult CmdAddModel(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::vector<nlohmann::json> specs;
    const bool many = args.contains("models");
    if (many) {
        if (!args["models"].is_array() || args["models"].empty()) return BadArgs("'models' must be a non-empty array of {type, name?, layoutGroup?, attributes?, center?}.");
        if (auto bad = CheckBesideArray(args, "models", false); bad.code != 0) return bad;
        for (const auto& s : args["models"]) specs.push_back(s);
    } else {
        specs.push_back(args);
    }
    return RunLayoutEdit(host, LabelOr(args, many ? "Add models" : "Add model"), [&](pugi::xml_node root) -> SeqAutomationResult {
        nlohmann::json made = nlohmann::json::array();
        for (size_t i = 0; i < specs.size(); ++i) {
            nlohmann::json one;
            auto r = AddOne(host, root, specs[i], many ? "models[" + std::to_string(i) + "]: " : "", one);
            if (r.code >= 400) return r;
            made.push_back(one);
        }
        nlohmann::json body;
        body["models"] = made;
        if (!many) body["name"] = made[0]["name"];
        return Ok(body);
    });
}

// ---- renameModel ---------------------------------------------------------

SeqAutomationResult CmdRenameModel(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    const std::string from = StringOr(args, "from", "", err);
    const std::string to = StringOr(args, "to", "", err);
    if (!err.empty()) return BadArgs(err);
    if (from.empty() || to.empty()) return BadArgs("'from' (the current name) and 'to' (the new name) are required.");
    if (from == to) return BadArgs("'from' and 'to' are the same name.");
    std::string why;
    if (!ValidLayoutName(to, why)) return BadArgs("'" + to + "' can't be a name: " + why + ".");
    // The sequence's timing tracks are rows named like models; the row rename
    // would fail and the effects on the model's row be left behind.
    if (host.HasOpenSequence()) {
        Element* clash = Seq(host).GetElement(to);
        if (clash != nullptr && clash->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
            return Refused("The open sequence has a timing track named '" + to + "'; pick another name. Nothing was changed.");
        }
    }
    // The rename carries the model's sequence row (and the submodel and strand
    // rows that have effects) to the new name, which an edit session limited to
    // some rows can't do.
    if (host.HasOpenSequence()) {
        if (const auto& allowed = host.SessionRows(); !allowed.empty()) {
            Element* el = Seq(host).GetElement(from);
            if (el != nullptr && el->GetType() == ElementType::ELEMENT_TYPE_MODEL) {
                std::vector<Element*> rows{ el };
                auto* me = dynamic_cast<ModelElement*>(el);
                if (me != nullptr) {
                    for (int i = 0; i < me->GetSubModelCount(); ++i) {
                        if (me->GetSubModel(i) != nullptr && me->GetSubModel(i)->HasEffects()) rows.push_back(me->GetSubModel(i));
                    }
                    for (int i = 0; i < me->GetStrandCount(); ++i) {
                        if (me->GetStrand(i) != nullptr && me->GetStrand(i)->HasEffects()) rows.push_back(me->GetStrand(i));
                    }
                }
                for (Element* row : rows) {
                    const bool ok = row == nullptr || std::any_of(allowed.begin(), allowed.end(), [&](const std::string& a) { return FindRow(host, a) == row; });
                    if (!ok) {
                        return Refused("Renaming '" + from + "' renames its sequence rows, and the edit session only allows changes to some rows. Nothing was changed.");
                    }
                }
            }
        }
    }
    return RunLayoutEdit(host, LabelOr(args, "Rename " + from), [&](pugi::xml_node root) -> SeqAutomationResult {
        LayoutKind kind = LayoutKind::Model;
        pugi::xml_node rec = FindLayoutRecord(root, from, std::nullopt, kind);
        if (!rec) return NotFound("No model or group named '" + from + "'.");
        if (kind == LayoutKind::Object) return BadArgs("'" + from + "' is a view object; only models and groups are renamed here.");
        if (NameTaken(root, to)) return Refused("The name '" + to + "' is already used by a model, group or view object. Nothing was changed.");
        LayoutRecords::SetAttribute(rec, "name", to);
        CascadeRename(root, from, to);
        // So other sequences saved under the old name can follow the rename.
        LayoutRenameHints hints;
        hints.Load(root.child(LayoutRenameHints::SECTION));
        hints.Add({ LayoutRenameHints::TYPE_MODEL, from, to, std::time(nullptr), LayoutObjectId::Read(rec) });
        hints.WriteTo(root);
        nlohmann::json body;
        body["from"] = from;
        body["to"] = to;
        body["kind"] = LayoutKindName(kind);
        return Ok(body);
    });
}

// ---- deleteModels --------------------------------------------------------

SeqAutomationResult CmdDeleteModels(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    std::vector<std::string> names;
    if (!ReadNames(args, "names", names, err)) return BadArgs(err);
    const bool deleteEffects = BoolOr(args, "deleteEffects", false, err);
    if (!err.empty()) return BadArgs(err);
    if (names.empty()) return BadArgs("'names' is required: the models and groups to delete.");
    {
        std::set<std::string> seen;
        std::vector<std::string> unique;
        for (auto& n : names) {
            if (seen.insert(n).second) unique.push_back(n);
        }
        names = unique;
    }

    bool sequenceChanged = false;
    SeqAutomationResult r = RunLayoutEdit(host, LabelOr(args, names.size() == 1 ? "Delete " + names[0] : "Delete models"), [&](pugi::xml_node root) -> SeqAutomationResult {
        std::vector<pugi::xml_node> records;
        for (const auto& n : names) {
            LayoutKind kind = LayoutKind::Model;
            pugi::xml_node rec = FindLayoutRecord(root, n, std::nullopt, kind);
            if (!rec) return NotFound("No model or group named '" + n + "'. Nothing was deleted.");
            if (kind == LayoutKind::Object) return BadArgs("'" + n + "' is a view object; only models and groups are deleted here. Nothing was deleted.");
            records.push_back(rec);
        }
        std::vector<ShowSaveMerge::SequenceChange> rows;
        nlohmann::json withEffects = nlohmann::json::array();
        if (host.HasOpenSequence()) {
            for (const auto& n : names) {
                Element* el = Seq(host).GetElement(n);
                if (el == nullptr || el->GetType() != ElementType::ELEMENT_TYPE_MODEL) continue;
                ShowSaveMerge::SequenceChange c;
                c.model = n;
                c.effects = el->GetEffectCount();
                if (c.effects > 0) withEffects.push_back({ { "name", n }, { "effects", c.effects } });
                rows.push_back(c);
            }
        }
        if (!withEffects.empty() && !deleteEffects) {
            SeqAutomationResult refusal = Refused("The open sequence has effects on rows of these models (including their submodel and strand rows). "
                                                  "Nothing was deleted. Pass deleteEffects:true to remove the rows and their effects.");
            refusal.body["withEffects"] = withEffects;
            return refusal;
        }
        if (!rows.empty() && host.IsCollabClient()) {
            return Refused("Deleting models removes their sequence rows, which is not available while joined to a collaboration session; run it on the host. Nothing was deleted.");
        }
        if (const auto& allowed = host.SessionRows(); !allowed.empty()) {
            // The rows go through the sequence, which the edit session
            // limits; the layout change can't be taken back by the row check.
            for (const auto& c : rows) {
                Element* row = Seq(host).GetElement(c.model);
                const bool ok = std::any_of(allowed.begin(), allowed.end(), [&](const std::string& a) { return FindRow(host, a) == row; });
                if (!ok) {
                    return Refused("Deleting '" + c.model + "' removes its sequence rows, and the edit session only allows changes to some rows. Nothing was deleted.");
                }
            }
        }
        for (size_t i = 0; i < names.size(); ++i) {
            const std::string chainStart = records[i].attribute("StartChannel").value();
            CascadeDelete(root, names[i], chainStart);
            records[i].parent().remove_child(records[i]);
        }
        // Last, once nothing can refuse: the rows go first as their own
        // sequence undo step (the layout apply would remove them without one).
        if (!rows.empty()) {
            ShowMergeApply::ApplySequenceChanges(host.Show(), rows);
            sequenceChanged = true;
        }
        nlohmann::json body;
        body["deleted"] = names;
        body["effectsDeleted"] = withEffects;
        if (sequenceChanged) body["sequenceUndo"] = "The rows were removed as one sequence undo step, separate from the layout undo step.";
        return Ok(body);
    });
    if (r.code >= 400 && sequenceChanged) {
        // The layout could not be applied after the rows were removed.
        RollBackLastStep(host, true, r);
    }
    return r;
}

// ---- setGroup ------------------------------------------------------------

bool GroupMemberExists(pugi::xml_node root, const std::string& member) {
    if (NameTaken(root, member)) {
        LayoutKind k;
        FindLayoutRecord(root, member, std::nullopt, k);
        return k != LayoutKind::Object;
    }
    const size_t slash = member.find('/');
    if (slash == std::string::npos) return false;
    LayoutKind k;
    pugi::xml_node parent = FindLayoutRecord(root, member.substr(0, slash), LayoutKind::Model, k);
    if (!parent) return false;
    for (pugi::xml_node s : parent.children("subModel")) {
        if (member.substr(slash + 1) == s.attribute("name").value()) return true;
    }
    return false;
}

// Whether `group` can be reached from `from` through groups listing groups.
bool GroupReaches(pugi::xml_node root, const std::string& from, const std::string& group, std::set<std::string>& seen) {
    if (!seen.insert(from).second) return false;
    LayoutKind k;
    pugi::xml_node g = FindLayoutRecord(root, from, LayoutKind::Group, k);
    if (!g) return false;
    for (auto& m : LayoutRecords::SplitMembers(g.attribute("models").value())) {
        if (m == group || GroupReaches(root, m, group, seen)) return true;
    }
    return false;
}

SeqAutomationResult PrepareGroup(ISeqAutomationHost& host, const nlohmann::json& args, LayoutItemEdit& out) {
    std::string err;
    const std::string name = StringOr(args, "name", "", err);
    const bool create = BoolOr(args, "create", false, err);
    const std::string layoutGroup = StringOr(args, "layoutGroup", "", err);
    if (!err.empty()) return BadArgs(err);
    if (name.empty()) return BadArgs("'name' is required: the group to create or edit.");
    std::vector<std::string> members, add, remove;
    const bool setMembers = args.contains("members") && !args["members"].is_null();
    if (!ReadNames(args, "members", members, err) || !ReadNames(args, "addMembers", add, err) || !ReadNames(args, "removeMembers", remove, err)) return BadArgs(err);
    if (setMembers && (!add.empty() || !remove.empty())) return BadArgs("Use 'members' (the whole list) or 'addMembers' / 'removeMembers', not both.");
    if (args.contains("attributes") && !args["attributes"].is_null() && !args["attributes"].is_object()) return BadArgs("'attributes' must be an object of key -> value.");

    out.name = name;
    out.label = (create ? "Add group " : "Edit group ") + name;
    out.edit = [=, &host](pugi::xml_node root) -> SeqAutomationResult {
        LayoutKind kind = LayoutKind::Group;
        pugi::xml_node rec = FindLayoutRecord(root, name, std::nullopt, kind);
        if (rec && kind != LayoutKind::Group) return Refused("'" + name + "' is a " + LayoutKindName(kind) + ", not a group.");
        if (rec && create) return Refused("A group named '" + name + "' already exists (leave 'create' out to edit it).");
        if (!rec) {
            if (!create) return NotFound("No group named '" + name + "'. Pass create:true to make one.");
            std::string why;
            if (!ValidLayoutName(name, why)) return BadArgs("'" + name + "' can't be a name: " + why + ".");
            rec = LayoutSection(root, LayoutKind::Group).append_child("modelGroup");
            LayoutRecords::SetAttribute(rec, "name", name);
            LayoutRecords::SetAttribute(rec, "DisplayAs", "ModelGroup");
            LayoutRecords::SetAttribute(rec, "LayoutGroup", "Default");
            LayoutRecords::SetAttribute(rec, "GridSize", "400");
            LayoutRecords::SetAttribute(rec, "layout", "minimalGrid");
            LayoutRecords::SetAttribute(rec, "DefaultCamera", "2D");
            LayoutRecords::SetAttribute(rec, "models", "");
            LayoutObjectId::Write(rec, LayoutObjectId::Generate());
        }
        if (!layoutGroup.empty()) LayoutRecords::SetAttribute(rec, "LayoutGroup", layoutGroup);

        if (args.contains("attributes") && args["attributes"].is_object()) {
            for (auto& [key, val] : args["attributes"].items()) {
                if (key.empty()) return BadArgs("an attribute name is empty.");
                if (!LayoutRecords::IsValidAttributeName(key)) return BadArgs("'" + key + "' isn't a valid attribute name.");
                if (key == "name" || key == "Name") return BadArgs("a group is renamed with renameModel.");
                if (key == "DisplayAs") return BadArgs("'DisplayAs' can't be changed.");
                if (key == "models") return BadArgs("set the members with 'members', 'addMembers' and 'removeMembers'.");
                if (LayoutRecords::IsBookkeepingAttribute(key)) return BadArgs("'" + key + "' is bookkeeping xLights keeps itself.");
                if (val.is_null()) {
                    rec.remove_attribute(key.c_str());
                    continue;
                }
                auto s = ScalarToString(val);
                if (!s) return BadArgs("the value of '" + key + "' must be a string, number, boolean or null.");
                if (auto bad = CheckLayoutAttribute(host, LayoutKind::Group, key, *s); bad.code != 0) return bad;
                LayoutRecords::SetAttribute(rec, key.c_str(), *s);
            }
        }

        if (setMembers || !add.empty() || !remove.empty()) {
            std::vector<std::string> list = setMembers ? std::vector<std::string>() : LayoutRecords::SplitMembers(rec.attribute("models").value());
            const std::vector<std::string>& adding = setMembers ? members : add;
            for (const auto& m : adding) {
                if (m == name) return BadArgs("A group can't contain itself. Nothing was changed.");
                if (!GroupMemberExists(root, m)) return NotFound("'" + m + "' isn't a model, group or Model/SubModel in the layout. Nothing was changed.");
                std::set<std::string> seen;
                if (GroupReaches(root, m, name, seen)) return BadArgs("'" + m + "' already contains '" + name + "', so the group would contain itself. Nothing was changed.");
                if (std::find(list.begin(), list.end(), m) == list.end()) list.push_back(m);
            }
            for (const auto& m : remove) {
                list.erase(std::remove(list.begin(), list.end(), m), list.end());
            }
            LayoutRecords::SetAttribute(rec, "models", LayoutRecords::JoinMembers(list));
        }
        nlohmann::json body;
        body["name"] = name;
        body["created"] = create;
        body["members"] = LayoutRecords::SplitMembers(rec.attribute("models").value());
        return Ok(body);
    };
    return Ok();
}

SeqAutomationResult CmdSetGroup(ISeqAutomationHost& host, const nlohmann::json& args) {
    return RunLayoutItems(host, args, "groups", "Set groups", false, [&host](const nlohmann::json& item, LayoutItemEdit& out) { return PrepareGroup(host, item, out); });
}

} // namespace

void RegisterLayoutModelsCommands(std::vector<SeqAutomationCommand>& out) {
    out.push_back({ "listModelTypes",
                    "List the model types addModel can make, each with a description and 'defaults': the attributes a new model "
                    "of that type starts with (counts of strings and nodes, orientation...), which addModel's attributes override. "
                    "Use describeModelType for what a type's attributes mean (labels, ranges, choices), where its location sits "
                    "relative to its lights, and for DMX types their channels and setup.",
                    nlohmann::json::parse(R"({"type":"object","properties":{}})"), &CmdListModelTypes, false, false, false });

    out.push_back({ "describeModelType",
                    "Explain one model type (from listModelTypes): every attribute a client can set, with the exact stored key, a label, "
                    "what it means for this type (counts, start corner, DMX channel settings...), value type, default, range, choices with "
                    "their stored values and units; what the model's location (center, start/end, points) means relative to its lights; "
                    "its buffer styles and what they do; and notes such as, for DMX emitters (cold spark, fountain, CO2, flame, smoke, snow, bubble), the "
                    "channel layout, calibration, arm/safety windows and the warm-up Check Sequence enforces. 'common' are the attributes "
                    "every type has (string type, pixel style, start channel...). Without a type, lists the types and the common "
                    "attributes.",
                    nlohmann::json::parse(R"({"type":"object","properties":{
                        "type":{"type":"string","description":"A type from listModelTypes, for example \"Tree\" or \"DmxColdSpark\"; \"ModelGroup\" for groups."}}})"),
                    &CmdDescribeModelType, false, false, false });

    SeqAutomationCommand add{ "addModel",
                              "Add one model (or several, with 'models') to the layout as one layout undo step, all or nothing. It "
                              "starts as xLights' default model of that type (see listModelTypes), with a name made unique when none "
                              "is given, no controller and start channel 1, and is placed at the origin unless 'center' is given. "
                              "'attributes' override the defaults (the same attributes getLayoutRecord shows; the name and type "
                              "can't be set there). Replies with the final name. Needs an edit session asked for with \"layout\": true.",
                              nlohmann::json::parse(R"({"type":"object","properties":{
                        "type":{"type":"string","description":"A type from listModelTypes, for example \"Arches\" or \"Matrix\"."},
                        "name":{"type":"string","description":"The name; refused (409) when taken. Made unique when left out."},
                        "layoutGroup":{"type":"string","description":"The preview the model is in (default \"Default\", the house preview)."},
                        "attributes":{"type":"object","description":"key -> value; null removes the attribute."},
                        "center":{"type":"object","description":"Where to put it: the same 'center' as setModelLocation and getLayout (world units, y up, unless 'units' is given); omitted axes stay at 0. Size, rotation and end points are set afterwards with setModelLocation.","properties":{"x":{"type":"number"},"y":{"type":"number"},"z":{"type":"number"},"units":{"type":"string","enum":["ft","in","m","cm"],"description":"Same as the 'units' beside center."}},"required":["x","y"]},
                        "units":{"type":"string","enum":["ft","in","m","cm"],"description":"Give center in feet, inches, metres or centimetres from the world origin instead of world units, converted with the layout's ruler (getLayout 'scale'). Refused (409) when the layout has no ruler; add one with addViewObject type Ruler."},
                        "models":{"type":"array","description":"Add several: each item takes the fields above (type, name, layoutGroup, attributes, center). Use this or the top-level fields.","items":{"type":"object"}},
                        "label":{"type":"string","description":"The undo step's name."}}})"),
                              &CmdAddModel, true, false, false };
    add.layout = true;
    out.push_back(std::move(add));

    SeqAutomationCommand rename{ "renameModel",
                                 "Rename a model or group as one layout undo step. Everything that refers to it follows: group member "
                                 "lists (including Model/SubModel entries), start channels chained to it, model sets, and the "
                                 "sequence's row for it, which keeps its effects. Refused (409) when the new name is taken by a "
                                 "model, group or view object, and (400) when it has characters names can't hold. Needs an edit "
                                 "session asked for with \"layout\": true.",
                                 nlohmann::json::parse(R"({"type":"object","properties":{
                        "from":{"type":"string","description":"The current name."},
                        "to":{"type":"string","description":"The new name."},
                        "label":{"type":"string"}},"required":["from","to"]})"),
                                 &CmdRenameModel, true, false, false };
    rename.layout = true;
    out.push_back(std::move(rename));

    SeqAutomationCommand del{ "deleteModels",
                              "Delete models and groups from the layout as one layout undo step, all or nothing. They are taken out "
                              "of groups and model sets, and models chained to one start where it started. When the open sequence has "
                              "effects on their rows (submodel and strand rows included) the call is refused (409, listing them) "
                              "unless deleteEffects is true; then the rows and their effects are removed first as one sequence undo "
                              "step. The sequence and layout undo stacks are separate: undoing the layout brings the models back "
                              "but not the rows, so undo the sequence step too. Needs an edit session asked for with \"layout\": true.",
                              nlohmann::json::parse(R"({"type":"object","properties":{
                        "names":{"type":"array","items":{"type":"string"},"description":"Models and groups to delete."},
                        "deleteEffects":{"type":"boolean","description":"Also remove their rows and effects from the open sequence."},
                        "label":{"type":"string"}},"required":["names"]})"),
                              &CmdDeleteModels, true, false, false };
    del.layout = true;
    out.push_back(std::move(del));

    SeqAutomationCommand group{ "setGroup",
                                "Create or edit a model group as one layout undo step. 'members' replaces the member list; "
                                "'addMembers' / 'removeMembers' change it. Members are models, groups or \"Model/SubModel\" and "
                                "must exist; a group can't contain itself, directly or through another group. A new group needs "
                                "create:true. Needs name, or 'groups' to set several at once. Needs an edit session asked for with \"layout\": true.",
                                nlohmann::json::parse(R"({"type":"object","properties":{
                        "name":{"type":"string","description":"The group."},
                        "create":{"type":"boolean","description":"Make a new group (409 when it exists). Without it the group must exist."},
                        "members":{"type":"array","items":{"type":"string"},"description":"The complete member list."},
                        "addMembers":{"type":"array","items":{"type":"string"}},
                        "removeMembers":{"type":"array","items":{"type":"string"}},
                        "layoutGroup":{"type":"string","description":"The layout preview group."},
                        "attributes":{"type":"object","description":"Other group attributes (describeModelType with type \"ModelGroup\" explains them); null removes one."},
                        "groups":{"type":"array","description":"Set several in one call and one undo step, all or nothing: each item takes the fields above, which may not be given beside the array, and a group only once. A later one may have an earlier new one as a member.","items":{"type":"object"}},
                        "label":{"type":"string"}}})"),
                                &CmdSetGroup, true, false, false };
    group.layout = true;
    out.push_back(std::move(group));
}

} // namespace SeqAuto
