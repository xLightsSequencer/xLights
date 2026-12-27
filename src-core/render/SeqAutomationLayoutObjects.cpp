/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// View objects of the 3D layout: the house mesh, background images, gridlines,
// rulers and terrain. Added and deleted as records of view_objects, like every
// layout edit; moving and sizing them is setModelLocation / setLayoutAttributes.

#include "SeqAutomationInternal.h"

#include <algorithm>
#include <set>

#include <nlohmann/json.hpp>

#include "../XmlSerializer/XmlSerializingVisitor.h"
#include "../models/GridlinesObject.h"
#include "../models/ImageObject.h"
#include "../models/MeshObject.h"
#include "../models/ModelManager.h"
#include "../models/RulerObject.h"
#include "../models/TerrainObject.h"
#include "../models/ViewObjectManager.h"
#include "../utils/ExternalHooks.h"
#include "../utils/FileUtils.h"
#include "../utils/LayoutRecords.h"
#include "xLightsShowContext.h"

namespace SeqAuto {

namespace {

struct ObjectType {
    const char* name;
    const char* what;
    const char* attributes;
};

const ObjectType kTypes[] = {
    { "Mesh", "A 3D model (.obj file), typically the house. Give 'file'.",
      "ObjFile (the .obj), MeshOnly (1 draws just the mesh), Brightness (0-100), ScaleX/Y/Z, RotateX/Y/Z, WorldPosX/Y/Z" },
    { "Image", "A flat picture standing in the 3D layout, such as a photo of the house. Give 'file'.",
      "Image (the picture), Transparency (0-100), Brightness, ScaleX/Y/Z, RotateX/Y/Z, WorldPosX/Y/Z" },
    { "Gridlines", "A ground grid to line things up against.",
      "GridLineSpacing, GridWidth, GridHeight, GridColor (#rrggbb), GridAxis (1 shows the axes), PointToFront" },
    { "Ruler", "A measuring ruler drawn in the layout.", "Units (0 m, 1 cm, 2 mm, 3 yd, 4 ft, 5 in), Length (the real length of the ruler's drawn line, in Units)" },
    { "Terrain", "Ground terrain that can be shaped and have a picture on it. Give 'file' for the picture (optional).",
      "Image (the picture), Transparency, Brightness, Spacing, Width, Depth, HideGrid, HideImage, GridColor" },
};

const ObjectType* FindType(const std::string& t) {
    std::string l = t;
    std::transform(l.begin(), l.end(), l.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    for (const auto& ty : kTypes) {
        std::string n = ty.name;
        std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        if (n == l) return &ty;
    }
    return nullptr;
}

SeqAutomationResult CmdListViewObjectTypes(ISeqAutomationHost&, const nlohmann::json&) {
    nlohmann::json types = nlohmann::json::array();
    for (const auto& t : kTypes) {
        types.push_back({ { "type", t.name }, { "description", t.what }, { "attributes", t.attributes } });
    }
    nlohmann::json body;
    body["types"] = types;
    return Ok(body);
}

bool NameTaken(pugi::xml_node root, const std::string& name) {
    return LayoutRecords::FindByName(root.child("models"), "model", name) || LayoutRecords::FindByName(root.child("modelGroups"), "modelGroup", name) ||
           LayoutRecords::FindByName(root.child("view_objects"), "view_object", name);
}

std::string UniqueName(pugi::xml_node root, const std::string& base) {
    if (!NameTaken(root, base)) return base;
    for (int i = 2;; ++i) {
        std::string n = base + "-" + std::to_string(i);
        if (!NameTaken(root, n)) return n;
    }
}

// Resolves a mesh/image path the caller gave; "" and sets `fail` when refused.
std::string ResolveFile(ISeqAutomationHost& host, const std::string& file, SeqAutomationResult& fail) {
    if (!CallerMayUseFiles(host)) {
        if (!FileInShow(host, file)) {
            fail = Error(403, "'" + file + "' isn't in the show or media folders; only programs on this computer may use other files. Put the file in the show folder first.");
            return "";
        }
    }
    const std::string fixed = FileUtils::FixFile(host.Show().GetShowDirectory(), file);
    if (fixed.empty() || !FileExists(fixed)) {
        fail = NotFound("No file '" + file + "' in the show or media folders.");
        return "";
    }
    return fixed;
}

SeqAutomationResult AddOne(ISeqAutomationHost& host, pugi::xml_node root, const nlohmann::json& a, const std::string& at, std::string& createdName) {
    if (!a.is_object()) return BadArgs(at + " must be an object.");
    std::string err;
    const std::string typeText = StringOr(a, "type", "", err);
    const std::string nameArg = StringOr(a, "name", "", err);
    const std::string group = StringOr(a, "layoutGroup", "", err);
    const std::string file = StringOr(a, "file", "", err);
    if (!err.empty()) return BadArgs(at + err);
    const ObjectType* type = FindType(typeText);
    if (type == nullptr) {
        std::string list;
        for (const auto& t : kTypes) list += std::string(list.empty() ? "" : ", ") + t.name;
        return BadArgs(at + "'type' must be one of: " + list + ".");
    }
    const std::string typeName = type->name;
    const bool hasFile = typeName == "Mesh" || typeName == "Image" || typeName == "Terrain";
    if (!file.empty() && !hasFile) return BadArgs(at + "'file' only applies to Mesh, Image and Terrain.");
    if (!nameArg.empty() && NameTaken(root, nameArg)) return Refused(at + "the name '" + nameArg + "' is already used by a model, group or view object.");
    std::string why;
    if (!nameArg.empty() && !ValidLayoutName(nameArg, why)) return BadArgs(at + "'" + nameArg + "' can't be a name: " + why + ".");

    std::string resolved;
    if (!file.empty()) {
        SeqAutomationResult fail;
        resolved = ResolveFile(host, file, fail);
        if (resolved.empty()) return fail;
    }
    if (a.contains("attributes") && !a["attributes"].is_object()) return BadArgs(at + "'attributes' must be an object of key -> value.");

    ViewObjectManager& vm = host.Show().AllObjects;
    std::unique_ptr<ViewObject> obj;
    if (typeName == "Mesh") {
        auto m = std::make_unique<MeshObject>(vm);
        if (!resolved.empty()) m->SetObjectFile(resolved);
        obj = std::move(m);
    } else if (typeName == "Image") {
        auto m = std::make_unique<ImageObject>(vm);
        if (!resolved.empty()) m->SetImageFile(resolved);
        obj = std::move(m);
    } else if (typeName == "Gridlines") {
        obj = std::make_unique<GridlinesObject>(vm);
    } else if (typeName == "Ruler") {
        auto m = std::make_unique<RulerObject>(vm);
        m->GetObjectScreenLocation().SetVcenterPos(100);
        m->GetObjectScreenLocation().SetLeft(-50);
        m->GetObjectScreenLocation().SetMWidth(100);
        obj = std::move(m);
    } else {
        auto m = std::make_unique<TerrainObject>(vm);
        if (!resolved.empty()) m->SetImageFile(resolved);
        obj = std::move(m);
    }
    const std::string name = nameArg.empty() ? UniqueName(root, typeName) : nameArg;
    obj->SetName(name);
    if (!group.empty()) obj->SetLayoutGroup(group, true);

    pugi::xml_document scratch;
    pugi::xml_node holder = scratch.append_child("view_objects");
    {
        XmlSerializingVisitor visitor{ holder };
        obj->Accept(visitor);
    }
    pugi::xml_node rec = holder.child("view_object");
    if (!rec) return Error(500, at + "the new object could not be written.");

    if (a.contains("attributes")) {
        for (auto& [key, val] : a["attributes"].items()) {
            if (!LayoutRecords::IsValidAttributeName(key)) return BadArgs(at + "'" + key + "' isn't a valid attribute name.");
            if (key.empty() || key == "name" || key == "DisplayAs" || LayoutRecords::IsBookkeepingAttribute(key)) {
                return BadArgs(at + "'" + key + "' can't be set here.");
            }
            if (val.is_null()) {
                rec.remove_attribute(key.c_str());
                continue;
            }
            auto s = ScalarToString(val);
            if (!s) return BadArgs(at + "the value of '" + key + "' must be a string, number, boolean or null.");
            if (auto bad = CheckLayoutAttribute(host, LayoutKind::Object, key, *s); bad.code != 0) return bad;
            LayoutRecords::SetAttribute(rec, key.c_str(), *s);
        }
    }
    if (auto bad = CheckLayoutRecordSize(rec); bad.code != 0) return bad;
    // What the app will build from the record is what the caller gets.
    std::unique_ptr<ViewObject> check(vm.CreateObject(rec));
    if (!check) return BadArgs(at + "with those attributes the object can't be built.");
    if (a.contains("center") && !a["center"].is_null()) {
        nlohmann::json change = { { "center", a["center"] } };
        if (a.contains("units")) change["units"] = a["units"];
        if (a["center"].is_object() && a["center"].contains("units")) {
            change["units"] = a["center"]["units"];
            change["center"].erase("units");
        }
        if (auto bad = ConvertLocationUnits(root, change); bad.code != 0) {
            bad.body["msg"] = at + bad.body.value("msg", std::string());
            return bad;
        }
        bool moved = false;
        const std::string why = SetRecordLocation(host, rec, LayoutKind::Object, change, moved);
        if (!why.empty()) return BadArgs(at + why + ".");
    }

    if (typeName == "Ruler") {
        for (pugi::xml_node o : root.child("view_objects").children("view_object")) {
            if (std::string_view(o.attribute("DisplayAs").as_string()) == "Ruler") return Refused(at + "the layout already has a ruler (" + LayoutRecords::NameOf(o) + "); it can only have one.");
        }
    }
    LayoutSection(root, LayoutKind::Object).append_copy(rec);
    createdName = name;
    return Ok();
}

SeqAutomationResult CmdAddViewObject(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::vector<nlohmann::json> items;
    std::string prefix;
    if (args.contains("objects")) {
        if (!args["objects"].is_array() || args["objects"].empty()) return BadArgs("'objects' must be a non-empty array of {type, ...}.");
        if (auto bad = CheckBesideArray(args, "objects", false); bad.code != 0) return bad;
        for (const auto& o : args["objects"]) items.push_back(o);
    } else {
        items.push_back(args);
    }
    const bool many = args.contains("objects");
    return RunLayoutEdit(host, LabelOr(args, items.size() > 1 ? "Add view objects" : "Add view object"), [&](pugi::xml_node root) -> SeqAutomationResult {
        const NoAppWork quiet(host);
        nlohmann::json names = nlohmann::json::array();
        for (size_t i = 0; i < items.size(); ++i) {
            std::string created;
            auto r = AddOne(host, root, items[i], many ? "objects[" + std::to_string(i) + "]: " : std::string(), created);
            if (r.code >= 400) {
                r.body["msg"] = (r.body.contains("msg") && r.body["msg"].is_string() ? r.body["msg"].get<std::string>() : std::string()) + " Nothing was changed.";
                return r;
            }
            names.push_back(created);
        }
        nlohmann::json body;
        body["names"] = names;
        body["name"] = names[0];
        return Ok(body);
    });
}

SeqAutomationResult CmdDeleteViewObjects(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    auto names = GetStringList(args, "names", err);
    if (!err.empty()) return BadArgs(err);
    if (!names || names->empty()) return BadArgs("'names' is required: the view objects to delete.");
    return RunLayoutEdit(host, LabelOr(args, "Delete view objects"), [&](pugi::xml_node root) -> SeqAutomationResult {
        pugi::xml_node section = root.child("view_objects");
        std::set<std::string> seen;
        for (const auto& n : *names) {
            pugi::xml_node rec = LayoutRecords::FindByName(section, "view_object", n);
            if (!rec) return NotFound("No view object named '" + n + "'. Nothing was changed.");
            if (std::string(rec.attribute("DisplayAs").as_string()) == "Controller") {
                return Refused("'" + n + "' is a controller's object; it follows the controller list. Nothing was changed.");
            }
            seen.insert(n);
        }
        for (const auto& n : seen) {
            section.remove_child(LayoutRecords::FindByName(section, "view_object", n));
        }
        nlohmann::json body;
        body["deleted"] = nlohmann::json(*names);
        return Ok(body);
    });
}

} // namespace

void RegisterLayoutObjectsCommands(std::vector<SeqAutomationCommand>& out) {
    out.push_back({ "listViewObjectTypes",
                    "List the kinds of view object addViewObject can add to the layout (Mesh, Image, Gridlines, Ruler, Terrain) "
                    "with what each is for and its main attributes. View objects are the things around the models that help set "
                    "up a 3D layout: the house as a 3D mesh, a photo, a ground grid, a ruler.",
                    nlohmann::json::parse(R"({"type":"object","properties":{}})"), &CmdListViewObjectTypes, false, false, false });
    SeqAutomationCommand add{ "addViewObject",
                              "Add a view object to the 3D layout, as one layout undo step. To set up a 3D layout, add the house as a "
                              "Mesh (file = its .obj in the show folder) and a Gridlines ground, then place the models relative to it "
                              "with setModelLocation. The object starts at the origin with the editor's defaults; give 'center' "
                              "([x, y, z] in world units) to place it, or move it later with setModelLocation. Returns the name "
                              "(made unique when none is given). Several can be added in one call with 'objects'. Needs an edit "
                              "session asked for with \"layout\": true.",
                              nlohmann::json::parse(R"({"type":"object","properties":{
                        "type":{"type":"string","enum":["Mesh","Image","Gridlines","Ruler","Terrain"],"description":"See listViewObjectTypes."},
                        "name":{"type":"string","description":"Defaults to the type name, made unique. 409 if already used."},
                        "layoutGroup":{"type":"string","description":"The layout preview group it appears in (default: Default)."},
                        "file":{"type":"string","description":"For Mesh (.obj), Image and Terrain: a file in the show or media folder (relative path). Must exist."},
                        "center":{"type":"object","properties":{"x":{"type":"number"},"y":{"type":"number"},"z":{"type":"number"}},"description":"Where to put it: the same 'center' as setModelLocation and getLayout (world units, y up, unless 'units' is given); omitted axes keep the default."},
                        "units":{"type":"string","enum":["ft","in","m","cm"],"description":"Give center in feet, inches, metres or centimetres from the world origin, converted with the layout's ruler (getLayout 'scale'); refused (409) when the layout has no ruler."},
                        "attributes":{"type":"object","description":"Other attributes, key -> value (see listViewObjectTypes and getLayoutRecord)."},
                        "objects":{"type":"array","description":"Add several at once: each item takes the fields above.","items":{"type":"object"}},
                        "label":{"type":"string","description":"The undo step's name."}}})"),
                              &CmdAddViewObject, true, false, false };
    add.layout = true;
    out.push_back(std::move(add));
    SeqAutomationCommand del{ "deleteViewObjects",
                              "Delete view objects (mesh, image, gridlines, ruler, terrain) from the layout as one layout undo step, "
                              "all or nothing. Needs an edit session asked for with \"layout\": true.",
                              nlohmann::json::parse(R"({"type":"object","properties":{
                        "names":{"type":"array","items":{"type":"string"},"description":"The view objects to delete."},
                        "label":{"type":"string","description":"The undo step's name."}},"required":["names"]})"),
                              &CmdDeleteViewObjects, true, false, false };
    del.layout = true;
    out.push_back(std::move(del));
}

} // namespace SeqAuto
