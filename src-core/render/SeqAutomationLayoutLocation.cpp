/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// getLayout and setModelLocation: where models and view objects sit in the
// layout, in world units (y up). A location is read from, and changed through,
// the record's screen location, so what the two commands exchange is exactly
// what the layout editor shows.

#include "SeqAutomationInternal.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <memory>
#include <set>
#include <string_view>

#include <nlohmann/json.hpp>

#include "collab/CollabLayout.h"
#include "models/BoxedScreenLocation.h"
#include "models/Model.h"
#include "models/ModelGroup.h"
#include "models/ModelManager.h"
#include "models/ModelScreenLocation.h"
#include "models/PolyPointScreenLocation.h"
#include "models/RulerObject.h"
#include "models/TerrainScreenLocation.h"
#include "models/ThreePointScreenLocation.h"
#include "models/TwoPointScreenLocation.h"
#include "models/ViewObject.h"
#include "models/ViewObjectManager.h"
#include "utils/FloatChecks.h"
#include "utils/LayoutRecords.h"
#include "xLightsShowContext.h"

namespace SeqAuto {

namespace {

using nlohmann::json;

// Differences below this are the same position (the layout files keep four
// decimals), so a read followed by a write of the same numbers changes nothing.
constexpr double kEps = 1e-4;

struct V3 {
    double x = 0, y = 0, z = 0;
    double& at(int i) { return i == 0 ? x : (i == 1 ? y : z); }
    double at(int i) const { return i == 0 ? x : (i == 1 ? y : z); }
};

enum class LocType { Boxed, TwoPoint, ThreePoint, PolyPoint, Terrain };

const char* LocTypeName(LocType t) {
    switch (t) {
    case LocType::Boxed: return "boxed";
    case LocType::TwoPoint: return "twoPoint";
    case LocType::ThreePoint: return "threePoint";
    case LocType::PolyPoint: return "polyPoint";
    case LocType::Terrain: return "terrain";
    }
    return "boxed";
}

std::optional<LocType> TypeOf(const ModelScreenLocation& loc) {
    if (dynamic_cast<const TerrainScreenLocation*>(&loc)) return LocType::Terrain;
    if (dynamic_cast<const ThreePointScreenLocation*>(&loc)) return LocType::ThreePoint;
    if (dynamic_cast<const TwoPointScreenLocation*>(&loc)) return LocType::TwoPoint;
    if (dynamic_cast<const PolyPointScreenLocation*>(&loc)) return LocType::PolyPoint;
    if (dynamic_cast<const BoxedScreenLocation*>(&loc)) return LocType::Boxed;
    return std::nullopt;
}

double Round5(double v) { return std::round(v * 1e5) / 1e5; }

json ToJson(const V3& v) {
    return { { "x", Round5(v.x) }, { "y", Round5(v.y) }, { "z", Round5(v.z) } };
}

// Degrees into [-180, 180): the range the layout accepts (outside it a
// rotation is reset to 0 when the layout loads).
double WrapDegrees(double d) {
    double r = std::fmod(d + 180.0, 360.0);
    if (r < 0) r += 360.0;
    return r - 180.0;
}

bool Differs(double a, double b) { return std::fabs(a - b) > kEps; }
bool DiffersAngle(double a, double b) { return std::fabs(WrapDegrees(a - b)) > kEps; }

std::string Num(double v) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%f", v);
    return buf;
}

// Everything a location holds, in the units the commands use.
struct LocValues {
    LocType type = LocType::Boxed;
    V3 center;
    std::optional<V3> rotation;      // boxed / terrain: x y z; threePoint: x only
    std::optional<V3> scale;         // boxed / terrain / polyPoint
    std::optional<V3> size;          // boxed / terrain: width height depth (depth only when hasDepth)
    bool hasDepth = false;
    std::optional<V3> start, end;    // twoPoint / threePoint
    std::optional<double> height;    // threePoint
    std::optional<double> angle;     // threePoint models that support it
    std::optional<double> shear;     // threePoint models that support it
    std::vector<V3> points;          // polyPoint, world coordinates
};

LocValues ReadLoc(const ModelScreenLocation& loc, LocType type) {
    LocValues v;
    v.type = type;
    const V3 pos{ loc.GetWorldPos_X(), loc.GetWorldPos_Y(), loc.GetWorldPos_Z() };
    switch (type) {
    case LocType::Boxed:
    case LocType::Terrain: {
        v.center = pos;
        const glm::vec3 r = loc.GetRotation();
        v.rotation = V3{ r.x, r.y, r.z };
        const glm::vec3 s = loc.GetScaleMatrix();
        v.scale = V3{ s.x, s.y, s.z };
        if (loc.GetRenderWi() >= 1.0f && loc.GetRenderHt() >= 1.0f) {
            V3 sz{ loc.GetRestorableMWidth(), loc.GetRestorableMHeight(), 0 };
            v.hasDepth = loc.GetSupportsZScaling();
            if (v.hasDepth) sz.z = loc.GetRestorableMDepth();
            v.size = sz;
        }
        break;
    }
    case LocType::TwoPoint:
    case LocType::ThreePoint: {
        const auto& tp = static_cast<const TwoPointScreenLocation&>(loc);
        v.start = pos;
        v.end = V3{ pos.x + tp.GetX2(), pos.y + tp.GetY2(), pos.z + tp.GetZ2() };
        v.center = V3{ (v.start->x + v.end->x) / 2, (v.start->y + v.end->y) / 2, (v.start->z + v.end->z) / 2 };
        if (type == LocType::ThreePoint) {
            const auto& th = static_cast<const ThreePointScreenLocation&>(loc);
            v.height = th.GetHeight();
            v.rotation = V3{ loc.GetRotateX(), 0, 0 };
            if (th.GetSupportsAngle()) v.angle = th.GetAngle();
            if (th.GetSupportsShear()) v.shear = th.GetShear();
        }
        break;
    }
    case LocType::PolyPoint: {
        const auto& pp = static_cast<const PolyPointScreenLocation&>(loc);
        const glm::vec3 s = loc.GetScaleMatrix();
        v.scale = V3{ s.x, s.y, s.z };
        for (int i = 0; i < pp.GetNumPoints(); ++i) {
            const glm::vec3 p = pp.GetPoint(i);
            v.points.push_back({ p.x * s.x + pos.x, p.y * s.y + pos.y, p.z * s.z + pos.z });
        }
        // The middle of the box the points span (curves aside).
        if (!v.points.empty()) {
            V3 lo = v.points[0], hi = v.points[0];
            for (const V3& p : v.points) {
                for (int a = 0; a < 3; ++a) {
                    lo.at(a) = std::min(lo.at(a), p.at(a));
                    hi.at(a) = std::max(hi.at(a), p.at(a));
                }
            }
            v.center = V3{ (lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2 };
        } else {
            v.center = pos;
        }
        break;
    }
    }
    return v;
}

json LocToJson(const LocValues& v) {
    json j = json::object();
    j["locationType"] = LocTypeName(v.type);
    j["center"] = ToJson(v.center);
    if (v.rotation) {
        j["rotation"] = v.type == LocType::ThreePoint ? json{ { "x", Round5(v.rotation->x) } } : ToJson(*v.rotation);
    }
    if (v.scale) j["scale"] = ToJson(*v.scale);
    if (v.size) {
        json s = { { "width", Round5(v.size->x) }, { "height", Round5(v.size->y) } };
        if (v.hasDepth) s["depth"] = Round5(v.size->z);
        j["size"] = s;
    }
    if (v.start) {
        j["start"] = ToJson(*v.start);
        j["end"] = ToJson(*v.end);
        const double dx = v.end->x - v.start->x, dy = v.end->y - v.start->y, dz = v.end->z - v.start->z;
        j["length"] = Round5(std::sqrt(dx * dx + dy * dy + dz * dz));
    }
    if (v.height) j["height"] = Round5(*v.height);
    if (v.angle) j["angle"] = Round5(*v.angle);
    if (v.shear) j["shear"] = Round5(*v.shear);
    if (v.type == LocType::PolyPoint) {
        json pts = json::array();
        for (const V3& p : v.points) pts.push_back(ToJson(p));
        j["points"] = pts;
    }
    return j;
}

// ---- real-world scale ---------------------------------------------------------
// The layout's ruler (RulerObject) says how long its drawn line is in real
// units; that is the only link between world units and feet or metres.

struct RulerScale {
    std::string name;
    int units = RULER_UNITS_M;   // the ruler's own units (the desktop's numbering)
    double realLength = 0;       // in `units`
    double worldLength = 0;      // world units the ruler spans
    [[nodiscard]] bool Usable() const { return realLength > 0 && worldLength > 0; }
    // World units in one `unit`: "f" feet, "i" inches, "m" metres, "cm" centimetres.
    [[nodiscard]] double WorldPer(const char* unit) const {
        if (!Usable()) return 0;
        return RulerObject::Convert(unit, units, 1.0f) * worldLength / realLength;
    }
};

const char* RulerUnitName(int u) {
    switch (u) {
    case RULER_UNITS_M: return "m";
    case RULER_UNITS_CM: return "cm";
    case RULER_UNITS_MM: return "mm";
    case RULER_UNITS_YARDS: return "yd";
    case RULER_UNITS_FEET: return "ft";
    case RULER_UNITS_INCHES: return "in";
    }
    return "m";
}

// The ruler of a layout record document (the root element of rgbeffects).
std::optional<RulerScale> RulerFromRecords(pugi::xml_node root) {
    for (pugi::xml_node o : root.child("view_objects").children("view_object")) {
        if (std::string_view(o.attribute("DisplayAs").as_string()) != "Ruler") continue;
        RulerScale s;
        s.name = o.attribute("name").as_string();
        s.units = o.attribute("Units").as_int(0);
        s.realLength = o.attribute("Length").as_double(1);
        const double dx = o.attribute("X2").as_double(0), dy = o.attribute("Y2").as_double(0), dz = o.attribute("Z2").as_double(0);
        s.worldLength = std::sqrt(dx * dx + dy * dy + dz * dz);
        return s;
    }
    return std::nullopt;
}

// Fallback when the layout can't be serialized: the show's live ruler.
std::optional<RulerScale> RulerFromMemory(ISeqAutomationHost& host) {
    for (auto it = host.Show().AllObjects.begin(); it != host.Show().AllObjects.end(); ++it) {
        auto* r = dynamic_cast<RulerObject*>(it->second);
        if (r == nullptr) continue;
        const auto* tp = dynamic_cast<const TwoPointScreenLocation*>(&r->GetBaseObjectScreenLocation());
        RulerScale s;
        s.name = r->GetName();
        s.units = RulerObject::GetUnits();
        s.realLength = r->GetLength();
        if (tp != nullptr) s.worldLength = std::sqrt((double)tp->GetX2() * tp->GetX2() + (double)tp->GetY2() * tp->GetY2() + (double)tp->GetZ2() * tp->GetZ2());
        return s;
    }
    return std::nullopt;
}

json ScaleToJson(const std::optional<RulerScale>& s) {
    json j = json::object();
    if (!s) {
        j["ruler"] = nullptr;
        j["msg"] = "This layout has no ruler, so world units have no real-world size. Add one with addViewObject {\"type\":\"Ruler\"}, "
                   "then set its Units and its Length (the real length of the ruler's drawn line) with setLayoutAttributes; "
                   "setModelLocation and addModel then accept \"units\": \"ft\" | \"in\" | \"m\" | \"cm\".";
        return j;
    }
    j["ruler"] = s->name;
    j["rulerUnits"] = RulerUnitName(s->units);
    j["rulerRealLength"] = Round5(s->realLength);
    j["rulerWorldLength"] = Round5(s->worldLength);
    if (!s->Usable()) {
        j["msg"] = "The ruler has no length (its two ends are at the same point, or its Length is 0), so it gives no scale. Move its ends apart or set its Length.";
        return j;
    }
    j["worldUnitsPerFoot"] = Round5(s->WorldPer("f"));
    j["worldUnitsPerInch"] = Round5(s->WorldPer("i"));
    j["worldUnitsPerMetre"] = Round5(s->WorldPer("m"));
    j["worldUnitsPerCentimetre"] = Round5(s->WorldPer("cm"));
    j["msg"] = "World units per real-world unit, from the ruler. setModelLocation and addModel accept \"units\": \"ft\" | \"in\" | \"m\" | \"cm\" to give positions and sizes in those (relative to the world origin; y up).";
    return j;
}

// ---- getLayout --------------------------------------------------------------

void AddBounds(json& j, Model* m, const ModelScreenLocation& loc) {
    // The extent of its lights in the layout, the way getModelInfo reports it.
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
        j["bounds"] = { { "minX", Round5(x0) }, { "maxX", Round5(x1) }, { "minY", Round5(y0) }, { "maxY", Round5(y1) }, { "minZ", Round5(z0) }, { "maxZ", Round5(z1) } };
    }
}

SeqAutomationResult CmdGetLayout(ISeqAutomationHost& host, const json& args) {
    std::string err;
    auto names = GetStringList(args, "names", err);
    const std::string group = StringOr(args, "layoutGroup", "", err);
    const bool bounds = BoolOr(args, "bounds", true, err);
    const bool namesOnly = BoolOr(args, "namesOnly", false, err);
    const std::string kindText = StringOr(args, "kind", "", err);
    if (!err.empty()) return BadArgs(err);
    std::optional<LayoutKind> kind;
    if (!kindText.empty()) {
        kind = ParseLayoutKind(kindText);
        if (!kind) return BadArgs("'kind' must be \"model\", \"group\" or \"object\".");
    }
    std::set<std::string> want;
    if (names) want.insert(names->begin(), names->end());
    std::set<std::string> seen;

    ModelManager& mm = host.Show().AllModels;
    json out = json::object();
    out["previewWidth"] = mm.GetPreviewWidth();
    out["previewHeight"] = mm.GetPreviewHeight();
    out["units"] = "world units, y up; rotations in degrees";

    std::set<std::string> groups{ "Default" };
    Collab::LayoutFiles files;
    std::optional<RulerScale> ruler;
    bool serialized = false;
    if (host.SerializeLayout(files)) {
        pugi::xml_document doc;
        if (doc.load_string(files.rgbEffects.c_str())) {
            serialized = true;
            for (pugi::xml_node g : doc.document_element().child("layoutGroups").children("layoutGroup")) {
                const std::string n = g.attribute("name").as_string();
                if (!n.empty()) groups.insert(n);
            }
            ruler = RulerFromRecords(doc.document_element());
        }
    }
    if (!serialized) ruler = RulerFromMemory(host);
    out["scale"] = ScaleToJson(ruler);

    json items = json::array();
    for (auto it = mm.begin(); it != mm.end(); ++it) {
        Model* m = it->second;
        if (m == nullptr) continue;
        if (!want.empty() && !want.count(m->GetName())) continue;
        groups.insert(m->GetLayoutGroup());
        if (!group.empty() && m->GetLayoutGroup() != group && m->GetLayoutGroup() != "All Previews") continue;
        ModelGroup* g = dynamic_cast<ModelGroup*>(m);
        if (kind && *kind != (g != nullptr ? LayoutKind::Group : LayoutKind::Model)) continue;
        seen.insert(m->GetName());
        json j = json::object();
        j["name"] = m->GetName();
        if (namesOnly) {
            j["kind"] = g != nullptr ? "group" : "model";
            items.push_back(j);
            continue;
        }
        j["type"] = m->GetDisplayAsString();
        j["layoutGroup"] = m->GetLayoutGroup();
        if (g != nullptr) {
            j["kind"] = "group";
            json members = json::array();
            for (const auto& n : g->ModelNames()) members.push_back(n);
            j["members"] = members;
            items.push_back(j);
            continue;
        }
        j["kind"] = "model";
        const ModelScreenLocation& loc = m->GetModelScreenLocation();
        j["locked"] = loc.IsLocked();
        if (auto t = TypeOf(loc)) {
            json l = LocToJson(ReadLoc(loc, *t));
            if (bounds) AddBounds(l, m, loc);
            j["location"] = l;
        }
        items.push_back(j);
    }
    ViewObjectManager& om = host.Show().AllObjects;
    for (auto it = om.begin(); it != om.end(); ++it) {
        ViewObject* o = it->second;
        if (o == nullptr) continue;
        if (!want.empty() && !want.count(o->GetName())) continue;
        if (!group.empty() && o->GetLayoutGroup() != group) continue;
        if (kind && *kind != LayoutKind::Object) continue;
        seen.insert(o->GetName());
        json j = json::object();
        j["name"] = o->GetName();
        j["kind"] = "object";
        if (namesOnly) {
            items.push_back(j);
            continue;
        }
        j["type"] = o->GetDisplayAsString();
        j["layoutGroup"] = o->GetLayoutGroup();
        const ModelScreenLocation& loc = o->GetBaseObjectScreenLocation();
        j["locked"] = loc.IsLocked();
        if (auto t = TypeOf(loc)) j["location"] = LocToJson(ReadLoc(loc, *t));
        items.push_back(j);
    }
    std::vector<std::string> missing;
    for (const auto& n : want) {
        if (!seen.count(n)) missing.push_back(n);
    }
    if (!missing.empty() && group.empty()) {
        std::string list;
        for (const auto& n : missing) list += (list.empty() ? "" : ", ") + n;
        return NotFound("No " + std::string(kind ? LayoutKindName(*kind) : "model, group or view object") + " named: " + list + ".");
    }
    out["layoutGroups"] = json(std::vector<std::string>(groups.begin(), groups.end()));
    out["items"] = items;
    return Ok(out);
}

// ---- setModelLocation -------------------------------------------------------

using Partial = std::array<std::optional<double>, 3>;

bool ParseNumber(const json& v, double& out) {
    if (!v.is_number()) return false;
    out = v.get<double>();
    return xl::isfinite(out) && std::fabs(out) < 1e9;
}

// {x?, y?, z?} (or the given key names): the axes present, each a finite number.
bool ParsePartial(const json& v, const std::string& what, const std::array<const char*, 3>& keys, Partial& out, std::string& err) {
    if (!v.is_object() || v.empty()) {
        err = "'" + what + "' must be an object with " + keys[0] + ", " + keys[1] + " and/or " + keys[2] + ".";
        return false;
    }
    for (auto& [k, val] : v.items()) {
        int idx = -1;
        for (int i = 0; i < 3; ++i) {
            if (k == keys[i]) idx = i;
        }
        if (idx < 0) {
            err = "'" + what + "." + k + "' isn't a field (use " + keys[0] + ", " + keys[1] + ", " + keys[2] + ").";
            return false;
        }
        double d = 0;
        if (!ParseNumber(val, d)) {
            err = "'" + what + "." + k + "' must be a finite number.";
            return false;
        }
        out[idx] = d;
    }
    return true;
}

const std::array<const char*, 3> kXYZ = { "x", "y", "z" };
const std::array<const char*, 3> kWHD = { "width", "height", "depth" };

// What the change asks for, by field.
struct Request {
    Partial center, rotation, scale, size, start, end;
    std::optional<double> height, angle, shear;
    std::optional<std::vector<V3>> points;
};

// Fields that only describe the location (getLayout gives them); sending them
// back is accepted and ignored.
bool IsReadOnlyField(const std::string& k) {
    return k == "name" || k == "kind" || k == "type" || k == "locationType" || k == "bounds" || k == "length" || k == "layoutGroup" || k == "locked";
}

bool ParseRequest(const json& c, Request& r, std::string& err) {
    for (auto& [k, val] : c.items()) {
        if (IsReadOnlyField(k)) continue;
        if (k == "center") {
            if (!ParsePartial(val, k, kXYZ, r.center, err)) return false;
        } else if (k == "rotation") {
            if (!ParsePartial(val, k, kXYZ, r.rotation, err)) return false;
        } else if (k == "scale") {
            if (!ParsePartial(val, k, kXYZ, r.scale, err)) return false;
        } else if (k == "size") {
            if (!ParsePartial(val, k, kWHD, r.size, err)) return false;
        } else if (k == "start") {
            if (!ParsePartial(val, k, kXYZ, r.start, err)) return false;
        } else if (k == "end") {
            if (!ParsePartial(val, k, kXYZ, r.end, err)) return false;
        } else if (k == "height" || k == "angle" || k == "shear") {
            double d = 0;
            if (!ParseNumber(val, d)) {
                err = "'" + k + "' must be a finite number.";
                return false;
            }
            (k == "height" ? r.height : (k == "angle" ? r.angle : r.shear)) = d;
        } else if (k == "points") {
            if (!val.is_array() || val.size() < 2) {
                err = "'points' must be an array of at least two {x,y,z} points.";
                return false;
            }
            std::vector<V3> pts;
            for (size_t i = 0; i < val.size(); ++i) {
                Partial p;
                const std::string at = "points[" + std::to_string(i) + "]";
                if (!ParsePartial(val[i], at, kXYZ, p, err)) return false;
                if (!p[0] || !p[1] || !p[2]) {
                    err = "'" + at + "' needs x, y and z.";
                    return false;
                }
                pts.push_back({ *p[0], *p[1], *p[2] });
            }
            r.points = std::move(pts);
        } else {
            err = "'" + k + "' isn't a location field (center, rotation, scale, size, start, end, points, height, angle, shear).";
            return false;
        }
    }
    return true;
}

bool Any(const Partial& p) { return p[0] || p[1] || p[2]; }

// The request's axes laid over `cur`.
V3 Overlay(const V3& cur, const Partial& p) {
    V3 r = cur;
    for (int i = 0; i < 3; ++i) {
        if (p[i]) r.at(i) = *p[i];
    }
    return r;
}

bool AnyDiffers(const V3& a, const V3& b) { return Differs(a.x, b.x) || Differs(a.y, b.y) || Differs(a.z, b.z); }

// Writes the axes of `now` that differ from `was` to attributes `a`, `b`, `c`.
void WriteAxes(pugi::xml_node rec, const char* const names[3], const V3& was, const V3& now) {
    for (int i = 0; i < 3; ++i) {
        if (Differs(was.at(i), now.at(i))) LayoutRecords::SetAttribute(rec, names[i], Num(now.at(i)));
    }
}

const char* const kPosAttrs[3] = { "WorldPosX", "WorldPosY", "WorldPosZ" };
// Below this a scale is written as 0.000000 and the object vanishes.
constexpr double kMinScale = 0.001;
const char* const kScaleAttrs[3] = { "ScaleX", "ScaleY", "ScaleZ" };
const char* const kRotAttrs[3] = { "RotateX", "RotateY", "RotateZ" };
const char* const kEndAttrs[3] = { "X2", "Y2", "Z2" };

// Why a field can't be used on this location type ("" when it can).
std::string NotApplicable(const Request& r, LocType t) {
    auto no = [&](const char* field, const char* use) {
        return std::string("'") + field + "' doesn't apply to a " + LocTypeName(t) + " location" + (use[0] ? std::string(" (") + use + ")" : std::string());
    };
    const bool boxed = t == LocType::Boxed || t == LocType::Terrain;
    const bool line = t == LocType::TwoPoint || t == LocType::ThreePoint;
    if (Any(r.rotation)) {
        if (!(boxed || t == LocType::ThreePoint)) return no("rotation", line ? "it is placed by its end points start and end" : "move its points");
        if (t == LocType::ThreePoint && (r.rotation[1] || r.rotation[2])) {
            return no(r.rotation[1] ? "rotation.y" : "rotation.z", "only rotation.x, the roll about the line between its end points, applies");
        }
    }
    if (Any(r.scale) && !(boxed || t == LocType::PolyPoint)) return no("scale", line ? "its size follows its end points" : "");
    if (Any(r.size) && !boxed) return no("size", line ? "set start and end" : "set points");
    if ((Any(r.start) || Any(r.end)) && !line) return no(Any(r.start) ? "start" : "end", t == LocType::PolyPoint ? "set points" : "set center");
    if (r.points && t != LocType::PolyPoint) return no("points", line ? "set start and end" : "");
    if (r.height && t != LocType::ThreePoint) return no("height", "");
    if (r.angle && t != LocType::ThreePoint) return no("angle", "");
    if (r.shear && t != LocType::ThreePoint) return no("shear", "");
    return "";
}

// Applies the request to `rec` (attribute writes only for what changes). `loc`
// is a scratch location built from the record; it may be altered. Returns an
// error message, or "" on success.
std::string ApplyRequest(pugi::xml_node rec, ModelScreenLocation& loc, LocType t, const Request& r, bool& changed) {
    const LocValues cur = ReadLoc(loc, t);
    const std::string na = NotApplicable(r, t);
    if (!na.empty()) return na;

    const V3 wantCenter = Overlay(cur.center, r.center);
    const bool centerMoves = Any(r.center) && AnyDiffers(wantCenter, cur.center);
    auto write = [&](auto&& fn) {
        fn();
        changed = true;
    };

    switch (t) {
    case LocType::Boxed:
    case LocType::Terrain: {
        V3 newScale = *cur.scale;
        const bool scaleAsked = Any(r.scale) && AnyDiffers(Overlay(*cur.scale, r.scale), *cur.scale);
        const bool sizeAsked = Any(r.size) && cur.size && AnyDiffers(Overlay(*cur.size, r.size), *cur.size);
        if (Any(r.size) && !cur.size) return "'size' isn't available for this one (it has no light grid to measure); set scale instead";
        if (Any(r.size) && !cur.hasDepth && r.size[2]) return "'size.depth' doesn't apply: this one has no depth to scale";
        if (scaleAsked && sizeAsked) return "give 'scale' or 'size', not both with different values";
        if (scaleAsked) {
            newScale = Overlay(*cur.scale, r.scale);
        } else if (sizeAsked) {
            const V3 sz = Overlay(*cur.size, r.size);
            if (!(sz.x >= kMinScale && sz.y >= kMinScale && (!cur.hasDepth || sz.z >= kMinScale))) return "'size' values must be at least 0.001";
            if (r.size[0]) loc.SetMWidth((float)sz.x);
            if (r.size[1]) loc.SetMHeight((float)sz.y);
            if (r.size[2]) loc.SetMDepth((float)sz.z);
            const glm::vec3 s = loc.GetScaleMatrix();
            newScale = V3{ s.x, s.y, s.z };
        }
        if (scaleAsked || sizeAsked) {
            if (!(newScale.x >= kMinScale && newScale.y >= kMinScale && newScale.z >= kMinScale)) return "'scale' values must be at least 0.001";
            write([&] { WriteAxes(rec, kScaleAttrs, *cur.scale, newScale); });
        }
        if (Any(r.rotation)) {
            V3 want = *cur.rotation;
            bool diff = false;
            for (int i = 0; i < 3; ++i) {
                if (r.rotation[i]) {
                    want.at(i) = WrapDegrees(*r.rotation[i]);
                    diff |= DiffersAngle(want.at(i), cur.rotation->at(i));
                }
            }
            if (diff) {
                write([&] {
                    for (int i = 0; i < 3; ++i) {
                        if (r.rotation[i] && DiffersAngle(want.at(i), cur.rotation->at(i))) LayoutRecords::SetAttribute(rec, kRotAttrs[i], Num(want.at(i)));
                    }
                });
            }
        }
        if (centerMoves) write([&] { WriteAxes(rec, kPosAttrs, cur.center, wantCenter); });
        break;
    }
    case LocType::TwoPoint:
    case LocType::ThreePoint: {
        V3 s = *cur.start, e = *cur.end;
        const V3 wantStart = Overlay(*cur.start, r.start), wantEnd = Overlay(*cur.end, r.end);
        const bool endsMove = (Any(r.start) && AnyDiffers(wantStart, *cur.start)) || (Any(r.end) && AnyDiffers(wantEnd, *cur.end));
        if (centerMoves && endsMove) return "give 'center' or 'start'/'end', not both with different values";
        if (endsMove) {
            s = wantStart;
            e = wantEnd;
        } else if (centerMoves) {
            for (int i = 0; i < 3; ++i) {
                const double d = wantCenter.at(i) - cur.center.at(i);
                s.at(i) += d;
                e.at(i) += d;
            }
        }
        if (endsMove || centerMoves) {
            const V3 oldRel{ cur.end->x - cur.start->x, cur.end->y - cur.start->y, cur.end->z - cur.start->z };
            const V3 newRel{ e.x - s.x, e.y - s.y, e.z - s.z };
            write([&] {
                WriteAxes(rec, kPosAttrs, *cur.start, s);
                WriteAxes(rec, kEndAttrs, oldRel, newRel);
            });
        }
        if (t == LocType::ThreePoint) {
            if (r.height && Differs(*r.height, *cur.height)) write([&] { LayoutRecords::SetAttribute(rec, "Height", Num(*r.height)); });
            if (r.angle) {
                if (!cur.angle) return "'angle' doesn't apply: this model has no angle setting";
                if (Differs(*r.angle, *cur.angle)) write([&] { LayoutRecords::SetAttribute(rec, "Angle", std::to_string((int)std::lround(*r.angle))); });
            }
            if (r.shear) {
                if (!cur.shear) return "'shear' doesn't apply: this model has no shear setting";
                if (Differs(*r.shear, *cur.shear)) write([&] { LayoutRecords::SetAttribute(rec, "Shear", Num(*r.shear)); });
            }
            if (r.rotation[0]) {
                const double want = WrapDegrees(*r.rotation[0]);
                if (DiffersAngle(want, cur.rotation->x)) write([&] { LayoutRecords::SetAttribute(rec, "RotateX", Num(want)); });
            }
        }
        break;
    }
    case LocType::PolyPoint: {
        V3 newScale = *cur.scale;
        if (Any(r.scale)) newScale = Overlay(*cur.scale, r.scale);
        const bool scaleChanges = Any(r.scale) && AnyDiffers(newScale, *cur.scale);
        if (scaleChanges && !(newScale.x >= kMinScale && newScale.y >= kMinScale && newScale.z >= kMinScale)) return "'scale' values must be at least 0.001";
        bool pointsChange = false;
        if (r.points) {
            pointsChange = r.points->size() != cur.points.size();
            for (size_t i = 0; !pointsChange && i < r.points->size(); ++i) pointsChange = AnyDiffers((*r.points)[i], cur.points[i]);
        }
        if (centerMoves && pointsChange) return "give 'center' or 'points', not both with different values";
        if (pointsChange) {
            if (!(newScale.x > 0 && newScale.y > 0 && newScale.z > 0)) return "the model's scale has a zero axis; set 'scale' too";
            // The record keeps point 1 at the position and the rest relative to
            // it, divided by the scale.
            const std::vector<V3>& w = *r.points;
            std::string data;
            for (size_t i = 0; i < w.size(); ++i) {
                if (i) data += ",";
                data += Num((w[i].x - w[0].x) / newScale.x) + "," + Num((w[i].y - w[0].y) / newScale.y) + "," + Num((w[i].z - w[0].z) / newScale.z);
            }
            write([&] {
                WriteAxes(rec, kPosAttrs, V3{ loc.GetWorldPos_X(), loc.GetWorldPos_Y(), loc.GetWorldPos_Z() }, w[0]);
                if (scaleChanges) WriteAxes(rec, kScaleAttrs, *cur.scale, newScale);
                LayoutRecords::SetAttribute(rec, "NumPoints", std::to_string(w.size()));
                LayoutRecords::SetAttribute(rec, "PointData", data);
                // Curve handles were placed for the old points.
                rec.remove_attribute("cPointData");
            });
        } else {
            if (scaleChanges) write([&] { WriteAxes(rec, kScaleAttrs, *cur.scale, newScale); });
            if (centerMoves) {
                // Moving the whole line: the points are relative to the position.
                write([&] {
                    const V3 pos{ loc.GetWorldPos_X(), loc.GetWorldPos_Y(), loc.GetWorldPos_Z() };
                    V3 np = pos;
                    for (int i = 0; i < 3; ++i) np.at(i) += wantCenter.at(i) - cur.center.at(i);
                    WriteAxes(rec, kPosAttrs, pos, np);
                });
            }
        }
        break;
    }
    }
    return "";
}

SeqAutomationResult CmdSetModelLocation(ISeqAutomationHost& host, const json& args) {
    if (!args.contains("changes") || !args["changes"].is_array() || args["changes"].empty()) {
        return BadArgs("'changes' is required: [{\"name\":..., \"center\":{x,y,z}, ...}, ...].");
    }
    const json changes = args["changes"];
    return RunLayoutEdit(host, LabelOr(args, "Move layout items"), [&](pugi::xml_node root) -> SeqAutomationResult {
        const NoAppWork quiet(host);
        json results = json::array();
        std::set<std::string> done;
        for (size_t i = 0; i < changes.size(); ++i) {
            const json& c = changes[i];
            const std::string at = "changes[" + std::to_string(i) + "]";
            if (!c.is_object()) return BadArgs(at + " must be an object.");
            std::string err;
            const std::string name = StringOr(c, "name", "", err);
            if (!err.empty()) return BadArgs(at + ": " + err);
            if (name.empty()) return BadArgs(at + ": 'name' is required.");
            Request req;
            json converted = c;
            if (auto bad = ConvertLocationUnits(root, converted); bad.code != 0) {
                bad.body["msg"] = at + ": " + bad.body.value("msg", std::string());
                return bad;
            }
            if (!ParseRequest(converted, req, err)) return BadArgs(at + ": " + err + " Nothing was changed.");

            LayoutKind found = LayoutKind::Model;
            pugi::xml_node rec = FindLayoutRecord(root, name, std::nullopt, found);
            if (!rec) return NotFound(at + ": no model or view object named '" + name + "'. Nothing was changed.");
            if (found == LayoutKind::Group) return BadArgs(at + ": '" + name + "' is a group; groups have no location (move its models).");
            if (rec.attribute("Locked").as_int(0) > 0) {
                return Refused(at + ": '" + name + "' is locked. Unlock it first with setLayoutAttributes {\"attributes\":{\"Locked\":null}}. Nothing was changed.");
            }

            std::unique_ptr<BaseObject> scratch;
            if (found == LayoutKind::Model) {
                scratch.reset(ScratchModel(host, rec));
            } else {
                try {
                    scratch.reset(host.Show().AllObjects.CreateObject(rec));
                } catch (const std::exception&) {
                }
            }
            if (!scratch) return BadArgs(at + ": '" + name + "' can't be built from its record. Nothing was changed.");
            ModelScreenLocation& loc = scratch->GetBaseObjectScreenLocation();
            auto type = TypeOf(loc);
            if (!type) return BadArgs(at + ": '" + name + "' has no location that can be set. Nothing was changed.");

            bool changed = false;
            const std::string why = ApplyRequest(rec, loc, *type, req, changed);
            if (!why.empty()) return BadArgs(at + " ('" + name + "'): " + why + ". Nothing was changed.");
            results.push_back({ { "name", name }, { "kind", LayoutKindName(found) }, { "locationType", LocTypeName(*type) }, { "moved", changed } });
        }
        json body;
        body["records"] = results;
        return Ok(body);
    });
}

} // namespace

SeqAutomationResult ConvertLocationUnits(pugi::xml_node root, json& change) {
    SeqAutomationResult ok;
    ok.code = 0;
    if (!change.is_object() || !change.contains("units")) return ok;
    const json u = change["units"];
    change.erase("units");
    if (u.is_null()) return ok;
    std::string name = u.is_string() ? u.get<std::string>() : std::string();
    for (auto& c : name) c = (char)std::tolower((unsigned char)c);
    const char* unit = nullptr;
    if (name == "ft" || name == "foot" || name == "feet") unit = "f";
    else if (name == "in" || name == "inch" || name == "inches") unit = "i";
    else if (name == "m" || name == "metre" || name == "metres" || name == "meter" || name == "meters") unit = "m";
    else if (name == "cm" || name == "centimetre" || name == "centimetres" || name == "centimeter" || name == "centimeters") unit = "cm";
    if (unit == nullptr) return BadArgs("'units' must be \"ft\", \"in\", \"m\" or \"cm\" (or left out for world units). Nothing was changed.");
    const std::optional<RulerScale> ruler = RulerFromRecords(root);
    if (!ruler) {
        return Refused("'units' needs a ruler in the layout to say how long a " + std::string(name) + " is, and this layout has none. Add one with addViewObject {\"type\":\"Ruler\"}, "
                       "set its Units and its Length (the real length of its drawn line) with setLayoutAttributes, or give world units. Nothing was changed.");
    }
    const double factor = ruler->WorldPer(unit);
    if (!(factor > 0)) {
        return Refused("The ruler '" + ruler->name + "' has no length (its two ends are at the same point, or its Length is 0), so it gives no scale. Fix the ruler or give world units. Nothing was changed.");
    }
    if (change.contains("scale")) {
        return BadArgs("'scale' is world units per light-grid step and can't be given with 'units'; give 'size' instead. Nothing was changed.");
    }
    auto scaleObj = [&](json& o) {
        if (!o.is_object()) return;
        for (auto& [k, v] : o.items()) {
            if (v.is_number()) v = v.get<double>() * factor;
        }
    };
    for (const char* k : { "center", "size", "start", "end" }) {
        if (change.contains(k)) scaleObj(change[k]);
    }
    if (change.contains("points") && change["points"].is_array()) {
        for (auto& p : change["points"]) scaleObj(p);
    }
    return ok;
}

std::string SetRecordLocation(ISeqAutomationHost& host, pugi::xml_node rec, LayoutKind kind, const json& change, bool& changed) {
    changed = false;
    Request req;
    std::string err;
    if (!ParseRequest(change, req, err)) return err;
    std::unique_ptr<BaseObject> scratch;
    if (kind == LayoutKind::Model) {
        scratch.reset(ScratchModel(host, rec));
    } else if (kind == LayoutKind::Object) {
        try {
            scratch.reset(host.Show().AllObjects.CreateObject(rec));
        } catch (const std::exception&) {
        }
    } else {
        return "groups have no location";
    }
    if (!scratch) return "it can't be built from its record";
    ModelScreenLocation& loc = scratch->GetBaseObjectScreenLocation();
    auto type = TypeOf(loc);
    if (!type) return "it has no location that can be set";
    return ApplyRequest(rec, loc, *type, req, changed);
}

void RegisterLayoutLocationCommands(std::vector<SeqAutomationCommand>& out) {
    out.push_back({ "getLayout",
                    "Read the layout: the preview canvas size, the layout groups (previews), and every model, group and view "
                    "object with where it sits. Coordinates are world units in the layout's 3D space: x to the right, y UP, "
                    "z toward the viewer (depth); the canvas is previewWidth x previewHeight units at z=0. Rotations are "
                    "degrees. Each model and view object has a \"location\" whose fields are exactly what setModelLocation "
                    "accepts, so read, change what you want, and send it back. Location types and their fields: "
                    "\"boxed\" (most models: trees, matrices, spheres, cubes, custom...; also meshes and images) has center "
                    "(the middle of the model, the point it rotates about), rotation {x,y,z} (Euler degrees: X is applied "
                    "first, then Y, then Z), scale {x,y,z} (world units per light-grid step) and size {width,height,depth} "
                    "(the extent of the light grid in world units; depth only for models with depth). \"twoPoint\" (lines, "
                    "single lines, rulers) has start and end (world points; center is their midpoint) and length. "
                    "\"threePoint\" (arches, candy canes, icicles...) has start and end (the two ends on the ground line), "
                    "center, height (the arc's height as a fraction of the span: it rises about span x height / 2 above "
                    "the line between start and end; negative flips it), rotation.x (roll about that line in degrees) and, "
                    "for models that have them, angle and shear. \"polyPoint\" (poly lines, multi-point models) has points "
                    "(world positions in order), scale, and center (the middle of the box the points span). \"terrain\" is "
                    "a boxed view object. Models also have bounds (the extent of their lights now, in world units; "
                    "pass bounds:false to skip). Groups only list their members. locked says the model can't be moved "
                    "until unlocked. Optional names / layoutGroup / kind narrow the list; namesOnly gives just names and kinds. \"scale\" says how big world units are in the real world, "
                    "from the layout's ruler view object: world units per foot / inch / metre / centimetre and the ruler's name; with no "
                    "ruler it says so and how to add one (addViewObject type Ruler).",
                    json::parse(R"({"type":"object","properties":{
                        "names":{"description":"Only these models, groups or view objects (a name or an array of names).","anyOf":[{"type":"string"},{"type":"array","items":{"type":"string"}}]},
                        "layoutGroup":{"type":"string","description":"Only items in this layout group (preview)."},
                        "kind":{"type":"string","enum":["model","group","object"],"description":"Only items of this kind."},
                        "namesOnly":{"type":"boolean","description":"Give only the name and kind of each item: much shorter for a big layout."},
                        "bounds":{"type":"boolean","description":"Include each model's bounds (default true; false is faster for big layouts)."}}})"),
                    &CmdGetLayout, false, false, false });
    SeqAutomationCommand set{ "setModelLocation",
                              "Move, rotate, resize or reshape models and view objects in the layout, as one layout undo step "
                              "(all or nothing). world units, y UP, z toward the viewer, rotations in degrees: read the "
                              "current values with getLayout and see its description for what each location type means. Each "
                              "change names a model or view object and gives only the fields to change; omitted fields keep "
                              "their value. Fields by location type: boxed/terrain: center, rotation, scale OR size; "
                              "twoPoint: center OR start/end; threePoint: center OR start/end, plus height, rotation.x, angle, "
                              "shear; polyPoint: center OR points (at least two world points; curve handles are dropped when "
                              "points change), scale. A field that doesn't apply to the type is refused (400) naming it, as is "
                              "giving two ways to say the same thing with different values (center and start/end, scale and "
                              "size). Vectors may be partial ({\"y\":3} moves only y). Differences under 0.0001 are ignored, so "
                              "sending back what getLayout gave changes nothing. Unknown names are 404; groups have no location "
                              "(400); a locked model is refused (409): unlock it first with setLayoutAttributes "
                              "{\"attributes\":{\"Locked\":null}}. To align or distribute, send one change per model. A change may carry "
                              "\"units\": \"ft\" | \"in\" | \"m\" | \"cm\" to give center, size, start, end and points in real units "
                              "from the world origin instead of world units (scale can't be combined with it); they are converted with the "
                              "layout's ruler (getLayout \"scale\") and refused (409) when the layout has no ruler. Needs an "
                              "edit session asked for with \"layout\": true.",
                              json::parse(R"({"type":"object","properties":{
                        "changes":{"type":"array","items":{"type":"object","properties":{
                            "name":{"type":"string","description":"The model or view object."},
                            "units":{"type":"string","enum":["ft","in","m","cm"],"description":"Give center, size, start, end and points in these real units instead of world units (needs a ruler in the layout)."},
                            "center":{"type":"object","description":"World position of the middle of the item (a line's midpoint, a poly line's box center). Moves the whole item.","properties":{"x":{"type":"number"},"y":{"type":"number","description":"Up."},"z":{"type":"number","description":"Depth, toward the viewer."}}},
                            "rotation":{"type":"object","description":"Degrees, -180..180 (wrapped into it). boxed/terrain: x, y, z. threePoint: x only.","properties":{"x":{"type":"number"},"y":{"type":"number"},"z":{"type":"number"}}},
                            "scale":{"type":"object","description":"Per-axis scale, at least 0.001 (boxed, terrain, polyPoint).","properties":{"x":{"type":"number"},"y":{"type":"number"},"z":{"type":"number"}}},
                            "size":{"type":"object","description":"Extent of the light grid in world units, at least 0.001 (boxed, terrain); sets scale. Use scale OR size.","properties":{"width":{"type":"number"},"height":{"type":"number"},"depth":{"type":"number"}}},
                            "start":{"type":"object","description":"World position of a two/three-point model's first end.","properties":{"x":{"type":"number"},"y":{"type":"number"},"z":{"type":"number"}}},
                            "end":{"type":"object","description":"World position of its second end.","properties":{"x":{"type":"number"},"y":{"type":"number"},"z":{"type":"number"}}},
                            "points":{"type":"array","description":"polyPoint: every point in order, world positions (at least 2).","items":{"type":"object","properties":{"x":{"type":"number"},"y":{"type":"number"},"z":{"type":"number"}},"required":["x","y","z"]}},
                            "height":{"type":"number","description":"threePoint: the arc height as a fraction of the span."},
                            "angle":{"type":"number","description":"threePoint models with an angle setting."},
                            "shear":{"type":"number","description":"threePoint models with a shear setting."}},
                            "required":["name"]}},
                        "label":{"type":"string","description":"The undo step's name."}},
                        "required":["changes"]})"),
                              &CmdSetModelLocation, true, false, false };
    set.layout = true;
    out.push_back(std::move(set));
}

} // namespace SeqAuto
