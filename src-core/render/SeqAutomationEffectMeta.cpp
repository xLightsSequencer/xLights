/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// Automation commands that describe the effects and their settings
// (listEffectTypes, describeEffect) from resources/effectmetadata, so a client
// can write editEffects settings without guessing keys, ranges or choices.

#include "AutomationGuide.h"
#include "SeqAutomationInternal.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <mutex>
#include <set>

#include <nlohmann/json.hpp>

#include "../effects/EffectManager.h"
#include "../effects/EffectMetadataKeys.h"
#include "../effects/RenderableEffect.h"
#include "../effects/VUMeterEffect.h"
#include "../models/Model.h"
#include "../models/ModelManager.h"
#include "../utils/ExternalHooks.h"
#include "../utils/string_utils.h"
#include "Element.h"
#include "SequenceElements.h"
#include "SequenceFaces.h"
#include "xLightsShowContext.h"

namespace SeqAuto {

namespace {

using json = nlohmann::json;

// ---- shared panels -----------------------------------------------------------

struct PanelInfo {
    const char* name;
    const char* file;     // under the metadata dir
    const char* argument; // the editEffects field its keys go in
};

const PanelInfo kPanels[] = {
    { "Buffer", "shared/Buffer.json", "settings" },
    { "Color", "shared/Color.json", "palette" },
    { "Blending", "shared/Blending.json", "settings" },
};

// The metadata's one- or two-sentence "summary" of what the effect looks
// like or is for.
std::string Summary(const json& md) {
    return md.contains("summary") && md["summary"].is_string() ? md["summary"].get<std::string>() : std::string();
}

const PanelInfo* FindPanel(const std::string& name) {
    for (const auto& p : kPanels) {
        if (Lower(name) == Lower(p.name)) return &p;
    }
    return nullptr;
}

// The shared panels' metadata, read once per metadata directory.
const json& PanelMetadata(const std::string& dir, const PanelInfo& panel) {
    static std::mutex lock;
    static std::map<std::string, json> cache;
    static const json empty;
    if (dir.empty()) return empty;
    std::lock_guard<std::mutex> g(lock);
    const std::string path = dir + "/" + panel.file;
    auto it = cache.find(path);
    if (it != cache.end()) return it->second;
    json md;
    if (FileExists(path, false)) {
        std::ifstream f(path);
        if (f.is_open()) {
            md = json::parse(f, nullptr, false);
            if (md.is_discarded()) md = json();
        }
    }
    return cache.emplace(path, std::move(md)).first->second;
}

// ---- compound rows ---------------------------------------------------------------
//
// controlType "custom" rows are drawn by the panels' own code. Their
// "serializedSettings" (resources/effectmetadata/_schema.json) lists the keys
// each saves, in the same shape describeEffect returns; an empty list is a
// row that saves nothing. The panels ignore that field.

const json* SerializedSettings(const json& prop) {
    if (prop.contains("serializedSettings") && prop["serializedSettings"].is_array()) return &prop["serializedSettings"];
    return nullptr;
}

// ---- metadata -> settings ---------------------------------------------------------

double Num(const json& v, double def) {
    if (v.is_number()) return v.get<double>();
    if (v.is_string()) {
        const std::string s = v.get<std::string>();
        char* end = nullptr;
        double d = std::strtod(s.c_str(), &end);
        if (end != s.c_str()) return d;
    }
    if (v.is_boolean()) return v.get<bool>() ? 1.0 : 0.0;
    return def;
}

// A JSON number that prints without a trailing ".0" when whole.
json Number(double d) {
    if (std::fabs(d - std::round(d)) < 1e-9 && std::fabs(d) < 1e15) return (long long)std::llround(d);
    return d;
}

bool Truthy(const json& v) {
    if (v.is_boolean()) return v.get<bool>();
    if (v.is_number()) return v.get<double>() != 0;
    if (v.is_string()) return v.get<std::string>() == "1" || Lower(v.get<std::string>()) == "true";
    return false;
}

struct DescribeContext {
    ISeqAutomationHost& host;
    Model* model = nullptr; // from the "row" argument
    RenderableEffect* effect = nullptr;
};

std::vector<std::string> TimingTrackNames(ISeqAutomationHost& host, bool lyricOnly) {
    std::vector<std::string> out;
    if (!host.HasOpenSequence()) return out;
    SequenceElements& seq = Seq(host);
    for (size_t i = 0; i < seq.GetElementCount(); i++) {
        Element* e = seq.GetElement(i);
        if (e == nullptr || e->GetType() != ElementType::ELEMENT_TYPE_TIMING) continue;
        // Lyric tracks have phrase / word / phoneme layers (JsonEffectPanel's filter).
        const int layers = (int)e->GetEffectLayerCount();
        if (lyricOnly ? layers != 3 : layers > 1) continue;
        out.push_back(e->GetName());
    }
    return out;
}

// What a "dynamicOptions" source lists now. Model-scoped sources need the
// row argument; nullopt when the source can't be resolved here.
std::optional<std::vector<std::string>> DynamicOptions(DescribeContext& ctx, const std::string& source, const std::string& id) {
    if (source == "effect") {
        if (ctx.effect == nullptr) return std::nullopt;
        return ctx.effect->GetSettingOptions(id);
    }
    if (source == "timingTracks") {
        if (!ctx.host.HasOpenSequence()) return std::nullopt;
        return TimingTrackNames(ctx.host, false);
    }
    if (source == "lyricTimingTracks") {
        if (!ctx.host.HasOpenSequence()) return std::nullopt;
        return TimingTrackNames(ctx.host, true);
    }
    if (source == "vuMeterTimingTracks") {
        if (!ctx.host.HasOpenSequence()) return std::nullopt;
        // The type is not known here. Pulse takes every track that some type can use.
        return VUMeterEffect::TimingTrackChoices(Seq(ctx.host), "Pulse", "");
    }
    if (source == "elementsWithEffects") {
        if (!ctx.host.HasOpenSequence()) return std::nullopt;
        std::vector<std::string> names;
        for (const auto& it : Seq(ctx.host).GetAllElementNamesWithEffectsExtended()) {
            if (ctx.model == nullptr || it != ctx.model->GetFullName()) names.push_back(it);
        }
        return names;
    }
    if (ctx.model == nullptr) return std::nullopt;
    std::vector<std::string> out;
    if (source == "bufferStyles") {
        return ctx.model->GetBufferStyles();
    }
    if (source == "states") {
        for (const auto& it : ctx.model->GetStateInfo()) out.push_back(it.first);
        return out;
    }
    if (source == "faces") {
        out = SequenceFaces::GetFaceNames(ctx.model->GetFaceInfo(), ctx.host.HasOpenSequence() ? &Seq(ctx.host).GetSequenceFaces() : nullptr);
        if (std::find(out.begin(), out.end(), "Default") == out.end()) out.push_back("Default");
        return out;
    }
    if (source == "modelNodeNames") {
        const uint32_t n = ctx.model->GetNumChannels();
        for (uint32_t i = 0; i < n; i++) {
            std::string name = ctx.model->GetNodeName((size_t)i, false);
            if (name.empty() || name[0] == '-') continue;
            out.push_back(name);
        }
        return out;
    }
    return std::nullopt;
}

const char* SourceMeaning(const std::string& source) {
    if (source == "timingTracks") return "a timing track of the open sequence";
    if (source == "lyricTimingTracks") return "a lyric timing track (phrases / words / phonemes) of the open sequence";
    if (source == "vuMeterTimingTracks") return "a timing track of the open sequence: the Timing Event types need one with a single layer (not a lyric track), Pulse takes any";
    if (source == "elementsWithEffects") return "a model, submodel or strand with effects in the open sequence (pass 'row' to leave out the effect's own)";
    if (source == "states") return "a state definition of the effect's model (pass 'row' to list them)";
    if (source == "stateNames") return "a state of the chosen state definition, or <ALL>";
    if (source == "faces") return "a face definition of the effect's model or the sequence (pass 'row' to list them)";
    if (source == "bufferStyles") return "a render style the effect's model offers (pass 'row' to list them)";
    if (source == "modelNodeNames") return "a node (channel) name of the effect's model (pass 'row' to list them)";
    if (source == "cameras") return "2D, or a 3D camera (viewpoint) of the show";
    if (source == "audioTracks") return "an extra audio track of the sequence (e.g. a separated stem)";
    if (source == "effect") return "a value the effect itself defines";
    return "a list that depends on the show";
}

// Fills "options" for a choice: the static list, replaced by the live one
// when its source can be resolved.
void AddOptions(DescribeContext& ctx, json& s, const json& prop, const std::string& id) {
    const std::string source = prop.contains("dynamicOptions") && prop["dynamicOptions"].is_string() ? prop["dynamicOptions"].get<std::string>()
                               : prop.contains("optionsSource") && prop["optionsSource"].is_string() ? prop["optionsSource"].get<std::string>()
                                                                                                    : std::string();
    json options = prop.contains("options") && prop["options"].is_array() ? prop["options"] : json();
    if (!source.empty()) {
        s["optionsSource"] = SourceMeaning(source);
        if (auto live = DynamicOptions(ctx, source, id)) {
            if (!live->empty() || options.is_null()) options = *live;
        }
    }
    if (!options.is_null()) s["options"] = options;
}

// One metadata property (not custom) as describeEffect entries.
void AddProperty(DescribeContext& ctx, json& out, const std::string& filePrefix, const json& metaProp, const std::string& group) {
    json prop = metaProp;
    const std::string control = prop.value("controlType", std::string("slider"));
    const std::string id = prop.value("id", std::string());
    const std::string type = prop.value("type", std::string());
    const int divisor = EffectMetadataKeys::Divisor(prop);
    const std::string ctPrefix = EffectMetadataKeys::ControlTypePrefix(prop);
    std::string label = prop.value("label", std::string());
    if (label.empty()) label = prop.value("checkboxLabel", id);

    auto base = [&](const std::string& key) {
        json s;
        s["key"] = key;
        s["label"] = label;
        if (!type.empty()) s["type"] = type;
        s["control"] = control;
        return s;
    };
    auto finish = [&](json& s) {
        if (!group.empty()) s["group"] = group;
        if (prop.contains("description") && prop["description"].is_string()) s["description"] = prop["description"];
        out.push_back(std::move(s));
    };

    if (control == "point2d") {
        // Two raw sliders, E_SLIDER_<id>X / Y, each value x divisor.
        for (const char* axis : { "X", "Y" }) {
            const std::string a(axis);
            json s = base(filePrefix + "SLIDER_" + id + a);
            s["label"] = label + " " + a;
            const double mn = Num(prop.value("min" + a, prop.value("min", json(0))), 0);
            const double mx = Num(prop.value("max" + a, prop.value("max", json(100))), 100);
            const double df = Num(prop.value("default" + a, prop.value("default", json(0))), 0);
            s["min"] = Number(std::round(mn * divisor));
            s["max"] = Number(std::round(mx * divisor));
            s["default"] = Number(std::round(df * divisor));
            if (divisor > 1) s["divisor"] = divisor;
            if (prop.value("valueCurve", false)) {
                s["valueCurve"] = { { "key", EffectMetadataKeys::ValueCurveKey(filePrefix, id + a) }, { "min", s["min"] }, { "max", s["max"] } };
                if (divisor > 1) s["valueCurve"]["divisor"] = divisor;
            }
            finish(s);
        }
        return;
    }

    json s = base(EffectMetadataKeys::SettingKey(filePrefix, prop));
    const json def = prop.contains("default") ? prop["default"] : json();
    if (control == "slider") {
        const double rawMin = Num(prop.value("min", json(0)), 0);
        const double rawMax = Num(prop.value("max", json(100)), 100);
        if (divisor > 1 && ctPrefix != "SLIDER") {
            // The text box is saved: the shown value as a decimal string.
            s["min"] = Number(rawMin / divisor);
            s["max"] = Number(rawMax / divisor);
            s["default"] = Number(Num(def, 0));
            s["decimal"] = true;
        } else if (divisor > 1) {
            // The slider is saved: an integer, the shown value x divisor.
            s["min"] = Number(rawMin);
            s["max"] = Number(rawMax);
            s["default"] = Number(std::round(Num(def, 0) * divisor));
            s["divisor"] = divisor;
        } else {
            s["min"] = Number(rawMin);
            s["max"] = Number(rawMax);
            s["default"] = Number(Num(def, 0));
        }
        if (prop.value("valueCurve", false)) {
            json vc;
            vc["key"] = EffectMetadataKeys::ValueCurveKey(filePrefix, id);
            vc["min"] = Number(prop.contains("vcMin") ? Num(prop["vcMin"], rawMin) : rawMin);
            vc["max"] = Number(prop.contains("vcMax") ? Num(prop["vcMax"], rawMax) : rawMax);
            if (divisor > 1) vc["divisor"] = divisor;
            s["valueCurve"] = vc;
        }
    } else if (control == "checkbox" || control == "togglebutton") {
        s["default"] = Truthy(def) ? 1 : 0;
    } else if (control == "spin") {
        if (prop.contains("min")) s["min"] = Number(Num(prop["min"], 0));
        if (prop.contains("max")) s["max"] = Number(Num(prop["max"], 100));
        s["default"] = Number(Num(def, 0));
    } else if (control == "choice" || control == "combobox") {
        if (!def.is_null()) s["default"] = def;
        AddOptions(ctx, s, prop, id);
        if (control == "combobox") s["freeText"] = true;
    } else {
        if (!def.is_null() && !(def.is_string() && def.get<std::string>().empty())) s["default"] = def;
        if (prop.contains("options") && prop["options"].is_array()) {
            s["suggestions"] = prop["options"];
        }
        if (prop.contains("fileFilter") && prop["fileFilter"].is_string()) s["fileFilter"] = prop["fileFilter"];
    }
    finish(s);
}

// A compound row's serializedSettings (dynamic options resolved).
void AddCompoundRow(DescribeContext& ctx, json& out, const json& rowEntries, const json& prop, const std::string& group) {
    for (const auto& e : rowEntries) {
        json s = e;
        // A choice without its own options takes the row's.
        if (s.value("type", std::string()) == "enum" && !s.contains("options") && !s.contains("optionsSource") && prop.contains("options")) {
            s["options"] = prop["options"];
        }
        if (s.contains("optionsSource")) {
            const std::string source = s["optionsSource"].get<std::string>();
            s.erase("optionsSource");
            json fake = { { "optionsSource", source } };
            if (s.contains("options")) fake["options"] = s["options"];
            AddOptions(ctx, s, fake, std::string());
        }
        if (!group.empty()) s["group"] = group;
        out.push_back(std::move(s));
    }
}

// Property id -> the tab / section it is shown in.
std::map<std::string, std::string> GroupOf(const json& md) {
    std::map<std::string, std::string> g;
    if (!md.contains("groups") || !md["groups"].is_array()) return g;
    for (const auto& grp : md["groups"]) {
        if (grp.contains("tabs") && grp["tabs"].is_array()) {
            for (const auto& t : grp["tabs"]) {
                const std::string label = t.value("label", std::string());
                if (t.contains("properties")) {
                    for (const auto& id : t["properties"]) {
                        if (id.is_string()) g[id.get<std::string>()] = label;
                    }
                }
            }
        }
        if (grp.contains("properties") && grp["properties"].is_array()) {
            const std::string label = grp.value("label", std::string());
            for (const auto& id : grp["properties"]) {
                if (id.is_string() && !label.empty()) g[id.get<std::string>()] = label;
            }
        }
    }
    return g;
}

// Rewrites a visibility rule's property ids as setting keys.
json RuleWithKeys(const json& v, const std::map<std::string, std::string>& keyOf) {
    auto key = [&](const json& id) -> json {
        if (!id.is_string()) return id;
        auto it = keyOf.find(id.get<std::string>());
        return it == keyOf.end() ? id : json(it->second);
    };
    if (v.is_object()) {
        json o = json::object();
        for (auto it = v.begin(); it != v.end(); ++it) {
            const std::string& k = it.key();
            if (k == "property") {
                o["key"] = key(it.value());
            } else if (k == "any" || k == "enable" || k == "disable" || k == "show" || k == "hide") {
                json arr = json::array();
                if (it.value().is_array()) {
                    for (const auto& id : it.value()) arr.push_back(key(id));
                }
                o[k] = arr;
            } else {
                o[k] = RuleWithKeys(it.value(), keyOf);
            }
        }
        return o;
    }
    if (v.is_array()) {
        json a = json::array();
        for (const auto& x : v) a.push_back(RuleWithKeys(x, keyOf));
        return a;
    }
    return v;
}

// The value-curve types and what their parameters mean (ValueCurve::RenderType / GetValueAt). The examples use Min=0|Max=100.
json ValueCurveTypes() {
    static const char* const kRows[][3] = {
        { "Flat", "P1 (u) the value.", "Active=TRUE|Id=ID_VALUECURVE_X|Min=0|Max=100|P1=40|RV=TRUE|" },
        { "Ramp", "P1 (u) start, P2 (u) end.", "Active=TRUE|Id=ID_VALUECURVE_X|Type=Ramp|Min=0|Max=100|P1=10|P2=90|RV=TRUE|" },
        { "Ramp Up/Down", "P1 (u) start, P2 (u) value at the middle, P3 (u) end.", "Active=TRUE|Id=ID_VALUECURVE_X|Type=Ramp Up/Down|Min=0|Max=100|P1=0|P2=100|P3=0|RV=TRUE|" },
        { "Ramp Up/Down Hold", "P1 (u) start and end, P2 (u) held level, P3 hold width 0-100 (percent of the effect, centred).", "Active=TRUE|Id=ID_VALUECURVE_X|Type=Ramp Up/Down Hold|Min=0|Max=100|P1=0|P2=100|P3=50|RV=TRUE|" },
        { "Saw Tooth", "P1 (u) low, P2 (u) high, P3 number of teeth (1-100); each tooth rises to P2 mid-tooth then drops to P1.", "Active=TRUE|Id=ID_VALUECURVE_X|Type=Saw Tooth|Min=0|Max=100|P1=0|P2=100|P3=4|RV=TRUE|" },
        { "Square", "P1 (u) first (low) level, P2 (u) second level, P3 cycles (1-100); alternates P1,P2.", "Active=TRUE|Id=ID_VALUECURVE_X|Type=Square|Min=0|Max=100|P1=0|P2=100|P3=4|RV=TRUE|" },
        { "Sine", "P1 phase 0-100 (percent of a cycle), P2 amplitude 0-100 (percent of the range, min 1), P3 cycles x10 (10 = one cycle, 0-100), P4 (u) vertical centre: the middle of Min..Max centres it.", "Active=TRUE|Id=ID_VALUECURVE_X|Type=Sine|Min=0|Max=100|P1=0|P2=100|P3=10|P4=50|RV=TRUE|" },
        { "Decaying Sine", "As Sine (cosine from P1 phase) but the swing decays exponentially.", "Active=TRUE|Id=ID_VALUECURVE_X|Type=Decaying Sine|Min=0|Max=100|P1=0|P2=100|P3=30|P4=50|RV=TRUE|" },
        { "Abs Sine", "As Sine but |sin|: with P4 at the middle of Min..Max it rises from Min by up to P2 percent of the range; P4 (u) shifts it up or down.", "Active=TRUE|Id=ID_VALUECURVE_X|Type=Abs Sine|Min=0|Max=100|P1=0|P2=100|P3=20|P4=50|RV=TRUE|" },
        { "Parabolic Up", "y = -P1*(x-0.5)^2 + level, as a fraction of the range: P1 steepness 0-100 (0 acts as 1), P2 (u) level at the middle (a hump).", "Active=TRUE|Id=ID_VALUECURVE_X|Type=Parabolic Up|Min=0|Max=100|P1=2|P2=100|RV=TRUE|" },
        { "Parabolic Down", "y = P1*(x-0.5)^2 + level: P1 steepness 0-100 (0 acts as 1), P2 (u) level at the middle (a dip).", "Active=TRUE|Id=ID_VALUECURVE_X|Type=Parabolic Down|Min=0|Max=100|P1=2|P2=0|RV=TRUE|" },
        { "Exponential Up", "P1 rate 0-100 (0 acts as 1; bigger = more bent), P2 (u) vertical shift (the middle of Min..Max = no shift).", "Active=TRUE|Id=ID_VALUECURVE_X|Type=Exponential Up|Min=0|Max=100|P1=30|P2=50|RV=TRUE|" },
        { "Exponential Down", "As Exponential Up but falling.", "Active=TRUE|Id=ID_VALUECURVE_X|Type=Exponential Down|Min=0|Max=100|P1=30|P2=50|RV=TRUE|" },
        { "Logarithmic Up", "P1 rate 0-100 (about 5-20 stays in range; larger saturates), P2 (u) vertical shift (the middle of Min..Max = no shift).", "Active=TRUE|Id=ID_VALUECURVE_X|Type=Logarithmic Up|Min=0|Max=100|P1=10|P2=50|RV=TRUE|" },
        { "Logarithmic Down", "As Logarithmic Up but falling.", "Active=TRUE|Id=ID_VALUECURVE_X|Type=Logarithmic Down|Min=0|Max=100|P1=50|P2=50|RV=TRUE|" },
        { "Random", "P1 (u) minimum, P2 (u) maximum, P3 number of points (1-200). Fixed per curve Id and parameters, not re-rolled per render.", "Active=TRUE|Id=ID_VALUECURVE_X|Type=Random|Min=0|Max=100|P1=20|P2=80|P3=10|RV=TRUE|" },
        { "Custom", "Values=x:y;x:y;... points, x 0-1 across the effect (first 0, last 1), y 0-1 as a fraction of Min..Max; P1 repeats the shape 1-10 times.", "Active=TRUE|Id=ID_VALUECURVE_X|Type=Custom|Min=0|Max=100|P1=1|RV=TRUE|Values=0:0;0.5:1;1:0|" },
        { "Music", "Follows the song's loudness: P1 (u) value at silence, P2 (u) value at full volume, P3 gain -100..100 percent. AT=name picks an alternate audio track.", "Active=TRUE|Id=ID_VALUECURVE_X|Type=Music|Min=0|Max=100|P1=0|P2=100|P3=0|RV=TRUE|" },
        { "Inverted Music", "As Music with loudness inverted (P1 at full volume, P2 at silence).", "Active=TRUE|Id=ID_VALUECURVE_X|Type=Inverted Music|Min=0|Max=100|P1=0|P2=100|P3=0|RV=TRUE|" },
        { "Music Trigger Fade", "P1 (u) resting value, P2 (u) value when triggered, P3 trigger level 0-100 (percent of full volume), P4 fade-back time in frames (0-100).", "Active=TRUE|Id=ID_VALUECURVE_X|Type=Music Trigger Fade|Min=0|Max=100|P1=0|P2=100|P3=50|P4=10|RV=TRUE|" },
        { "Timing Track Toggle", "TT=timing track name (FT=label filter, FLR=Y if it is a regex): flips between P1 (u, start) and P2 (u) at each mark.", "Active=TRUE|Id=ID_VALUECURVE_X|Type=Timing Track Toggle|Min=0|Max=100|TT=Beats|P1=0|P2=100|RV=TRUE|" },
        { "Timing Track Fade Fixed", "TT as Toggle: jumps to P2 (u) at each mark, fades to P1 (u) over P3 frames (1-1000).", "Active=TRUE|Id=ID_VALUECURVE_X|Type=Timing Track Fade Fixed|Min=0|Max=100|TT=Beats|P1=0|P2=100|P3=10|RV=TRUE|" },
        { "Timing Track Fade Proportional", "TT as Toggle: jumps to P2 (u) at each mark, fades to P1 (u) over P3 percent (1-100) of the gap to the next mark.", "Active=TRUE|Id=ID_VALUECURVE_X|Type=Timing Track Fade Proportional|Min=0|Max=100|TT=Beats|P1=0|P2=100|P3=50|RV=TRUE|" },
    };
    json out = json::object();
    for (const auto& r : kRows) {
        out[r[0]] = std::string(r[1]) + " e.g. \"" + r[2] + "\"";
    }
    return out;
}

// The format notes the listed settings need.
json Formats(const json& settings, bool palette) {
    bool vc = false, color = false, decimal = false, raw = false;
    for (const auto& s : settings) {
        if (s.contains("valueCurve")) vc = true;
        if (s.value("type", std::string()) == "color") color = true;
        if (s.value("decimal", false)) decimal = true;
        if (s.contains("divisor") && !s.value("decimal", false)) raw = true;
    }
    json f = json::object();
    f["values"] = "Values are strings (numbers may be sent as JSON numbers); checkboxes are \"1\" / \"0\". A key that is left out takes its default.";
    if (decimal) f["decimal"] = "\"decimal\": true = the value is the number as shown, e.g. \"1.5\", within min..max.";
    if (raw) f["divisor"] = "\"divisor\" without \"decimal\" = the value is an integer, the shown number x divisor (divisor 10: \"15\" means 1.5); min / max / default are in those integer units.";
    if (color) f["color"] = "Colours are \"#RRGGBB\" hex, e.g. \"#FF8000\".";
    if (vc) {
        f["valueCurve"] =
            "A value curve animates a setting over the effect: set its valueCurve.key to a curve string; the plain key is then ignored. "
            "Example ramp from 1 to 5 for a setting whose valueCurve is {min:1,max:5}: "
            "\"Active=TRUE|Id=ID_VALUECURVE_Bars_BarCount|Type=Ramp|Min=1|Max=5|P1=1|P2=5|RV=TRUE|\". "
            "Min / Max must be the valueCurve's min / max; always send RV=TRUE, then the unit-less P values below marked (u) are in the "
            "setting's own units (with a divisor, raw integers: divisor 10 and P1=10 means 1.0) and the others are plain numbers. "
            "Per-type parameters and an example are in valueCurveTypes. Optional on any type: WRAP=TRUE (out-of-range values wrap "
            "instead of clamping, for curved types), TO=n (shift the curve n percent of the effect). "
            "Remove a curve by setting its key to null.";
        f["valueCurveTypes"] = ValueCurveTypes();
    }
    if (palette) {
        f["colorCurve"] =
            "A palette slot can hold a colour curve instead of a colour: "
            "\"Active=TRUE|Id=ID_BUTTON_Palette1|Values=x=0.000^c=#FF0000;x=1.000^c=#0000FF|\" fades red to blue over the effect. "
            "Each point is x (0..1) ^ c (colour), points separated by ';'. Add \"Type=Gradient|\" (default) or \"Type=Linear|\" "
            "and \"Timecurve=N|\" to vary across the model instead of over time (1 left to right, 2 top to bottom, 3 right to left, "
            "4 bottom to top, 5 radial in, 6 radial out, 7 clockwise, 8 counter-clockwise).";
    }
    return f;
}

std::string NoSpaces(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c != ' ') o.push_back(c);
    }
    return Lower(o);
}

RenderableEffect* FindEffectType(ISeqAutomationHost& host, const std::string& name) {
    EffectManager& em = host.Show().GetEffectManager();
    const std::string want = NoSpaces(name);
    for (RenderableEffect* e : em) {
        if (e != nullptr && NoSpaces(e->Name()) == want) return e;
    }
    return nullptr;
}

json Describe(DescribeContext& ctx, const std::string& name, const json& md, const char* argument) {
    const std::string filePrefix = EffectMetadataKeys::FilePrefix(md);
    const auto groups = GroupOf(md);

    json settings = json::array();
    json notes = json::array();
    std::map<std::string, std::string> keyOf;
    if (md.contains("properties") && md["properties"].is_array()) {
        for (const auto& prop : md["properties"]) {
            const std::string id = prop.value("id", std::string());
            if (prop.value("platform", std::string()) == "ipad") continue;
            auto g = groups.find(id);
            const std::string group = g == groups.end() ? std::string() : g->second;
            if (prop.value("controlType", std::string()) == "custom") {
                if (const json* ss = SerializedSettings(prop)) {
                    AddCompoundRow(ctx, settings, *ss, prop, group);
                } else if (prop.contains("description") && prop["description"].is_string()) {
                    notes.push_back(id + ": " + prop["description"].get<std::string>());
                }
                continue;
            }
            const size_t before = settings.size();
            AddProperty(ctx, settings, filePrefix, prop, group);
            if (settings.size() == before + 1) keyOf[id] = settings.back()["key"].get<std::string>();
        }
    }
    // A tab group that is saved: which tab is selected.
    if (md.contains("groups") && md["groups"].is_array()) {
        for (const auto& grp : md["groups"]) {
            if (!grp.contains("settingKey") || !grp["settingKey"].is_string() || !grp.contains("tabs")) continue;
            json opts = json::array();
            for (const auto& t : grp["tabs"]) opts.push_back(t.value("label", std::string()));
            json s;
            s["key"] = grp["settingKey"];
            s["label"] = "Selected tab";
            s["type"] = "enum";
            s["control"] = "tabs";
            if (!opts.empty()) s["default"] = opts[0];
            s["options"] = opts;
            s["description"] = "Which tab of the panel is selected; saved with the effect.";
            settings.push_back(std::move(s));
        }
    }

    json body;
    body["name"] = name;
    if (!Summary(md).empty()) body["summary"] = Summary(md);
    if (md.contains("description") && md["description"].is_string()) body["description"] = md["description"];
    body["argument"] = argument;
    body["settings"] = settings;
    if (md.contains("visibilityRules") && md["visibilityRules"].is_array() && !md["visibilityRules"].empty()) {
        body["rules"] = RuleWithKeys(md["visibilityRules"], keyOf);
        body["rulesNote"] = "UI enable / show rules: a listed key only matters while its rule's condition holds.";
    }
    // "notes" are written for the panels' developers (panel classes,
    // wxConfig); "clientNotes" are what a client needs.
    if (md.contains("clientNotes") && md["clientNotes"].is_array()) {
        for (const auto& n : md["clientNotes"]) notes.push_back(n);
    }
    if (md.value("canvasMode", false)) {
        notes.push_back("This effect works on what the layers below drew: give it T_CHECKBOX_Canvas=1 (describeEffect Blending).");
    }
    if (!notes.empty()) body["notes"] = notes;
    body["formats"] = Formats(settings, std::string(argument) == "palette");
    return body;
}

// ---- commands ---------------------------------------------------------------------

SeqAutomationResult CmdListEffectTypes(ISeqAutomationHost& host, const json&) {
    EffectManager& em = host.Show().GetEffectManager();
    json effects = json::array();
    for (RenderableEffect* e : em) {
        if (e == nullptr) continue;
        json j;
        j["name"] = e->Name();
        if (e->HasMetadata()) {
            const json& md = e->GetMetadata();
            j["summary"] = Summary(md);
        } else {
            j["summary"] = "No description (this effect has no metadata file).";
            j["noMetadata"] = true;
        }
        effects.push_back(std::move(j));
    }
    json panels = json::array();
    const std::string dir = em.GetMetadataDir();
    for (const auto& p : kPanels) {
        const json& md = PanelMetadata(dir, p);
        json j = { { "name", p.name }, { "summary", Summary(md) }, { "argument", p.argument } };
        if (md.is_null()) j["noMetadata"] = true;
        panels.push_back(std::move(j));
    }
    json body;
    body["effects"] = effects;
    body["panels"] = panels;
    body["usage"] = "describeEffect {name} gives the setting keys of an effect or panel. Every effect also takes the Buffer and Blending keys (in settings) and the Color keys (in palette).";
    body["designGuide"] = AutomationGuide::DesignGuide();
    return Ok(body);
}

SeqAutomationResult CmdDescribeEffect(ISeqAutomationHost& host, const json& args) {
    std::string e;
    auto name = GetString(args, "name", e);
    auto row = GetString(args, "row", e);
    if (!e.empty()) return BadArgs(e);
    if (!name || name->empty()) return BadArgs("'name' (an effect type from listEffectTypes, or Buffer, Color or Blending) is required.");

    DescribeContext ctx{ host };
    if (row && !row->empty()) {
        Model* m = host.Show().AllModels[*row];
        if (m == nullptr) return NotFound("No model named '" + *row + "'.");
        ctx.model = m;
    }

    if (const PanelInfo* p = FindPanel(*name)) {
        const json& md = PanelMetadata(host.Show().GetEffectManager().GetMetadataDir(), *p);
        if (md.is_null()) return Error(500, std::string("The ") + p->name + " panel's metadata could not be read.");
        json body = Describe(ctx, p->name, md, p->argument);
        body["kind"] = "panel";
        return Ok(body);
    }
    RenderableEffect* eff = FindEffectType(host, *name);
    if (eff == nullptr) return NotFound("No effect type or panel named '" + *name + "'; listEffectTypes lists them.");
    ctx.effect = eff;
    if (!eff->HasMetadata()) {
        json body;
        body["name"] = eff->Name();
        body["kind"] = "effect";
        body["argument"] = "settings";
        body["settings"] = json::array();
        body["notes"] = json::array({ "This effect has no settings description; copy settings from an existing effect of this type (getEffect)." });
        return Ok(body);
    }
    json body = Describe(ctx, eff->Name(), eff->GetMetadata(), "settings");
    body["kind"] = "effect";
    return Ok(body);
}

} // namespace

void RegisterEffectMetaCommands(std::vector<SeqAutomationCommand>& out) {
    out.push_back({ "listEffectTypes",
                    "List the effect types (with a one- or two-sentence summary each) and the shared Buffer, Color and Blending panels, with a "
                    "short guide to designing a good looking sequence. "
                    "Use describeEffect for the exact setting keys before writing settings with editEffects.",
                    json::parse(R"({"type":"object","properties":{}})"),
                    &CmdListEffectTypes, false, false, false });
    out.push_back({ "describeEffect",
                    "Describe the settings of one effect type, or of the Buffer / Color / Blending panel every effect also has: for each "
                    "setting the exact key to use in editEffects settings (palette for Color's C_ keys), label, type, default, min / max, "
                    "choice options, value-curve key and description, plus enable rules and value formats.",
                    json::parse(R"({"type":"object","properties":{
                        "name":{"type":"string","description":"Effect type (e.g. 'Bars', 'Color Wash'; case and spaces don't matter) or 'Buffer', 'Color', 'Blending'."},
                        "row":{"type":"string","description":"Optional model name: lists the model's own choices (states, faces, render styles, node names)."}},
                        "required":["name"]})"),
                    &CmdDescribeEffect, false, false, false });
}

} // namespace SeqAuto
