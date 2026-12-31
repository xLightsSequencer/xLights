#include "test_seq_automation_common.h"

#include <algorithm>
#include <cctype>

#include "effects/EffectManager.h"
#include "effects/EffectMetadataKeys.h"
#include "effects/RenderableEffect.h"
#include "models/Model.h"
#include "render/ColorCurve.h"
#include "render/PixelBuffer.h"
#include "render/RenderBuffer.h"
#include "render/ValueCurve.h"
#include "utils/FileUtils.h"

#include <catch2/catch_approx.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <regex>
#include <set>

// listEffectTypes / describeEffect: the effect metadata served to clients.

using namespace seqauto_test;

namespace {

const json* FindSetting(const json& body, const std::string& key) {
    for (const auto& s : body["settings"]) {
        if (s.value("key", std::string()) == key) return &s;
    }
    return nullptr;
}

json Describe(AutoFixture& f, const std::string& name) {
    auto r = f.Run("describeEffect", { { "name", name } });
    INFO(name << ": " << r.body.dump());
    REQUIRE(r.code == 200);
    return r.body;
}

std::set<std::string> Keys(const json& body) {
    std::set<std::string> k;
    for (const auto& s : body["settings"]) {
        if (s.contains("key")) k.insert(s["key"].get<std::string>());
    }
    return k;
}

// The quoted "Active=TRUE|..." example inside a format note.
std::string Example(const std::string& text) {
    std::smatch m;
    REQUIRE(std::regex_search(text, m, std::regex("\"(Active=TRUE[^\"]*)\"")));
    return m[1].str();
}

// A value for a setting that differs from its default, as the string stored.
std::optional<std::string> OtherValue(const json& s) {
    const std::string control = s.value("control", std::string());
    if (control == "checkbox") return s.value("default", 0) == 1 ? "0" : "1";
    if (control == "choice") {
        if (!s.contains("options") || s["options"].empty()) return std::nullopt;
        const std::string def = s.contains("default") && s["default"].is_string() ? s["default"].get<std::string>() : std::string();
        for (auto it = s["options"].rbegin(); it != s["options"].rend(); ++it) {
            if (it->is_string() && it->get<std::string>() != def) return it->get<std::string>();
        }
        return std::nullopt;
    }
    if (control == "slider") {
        const double mn = s["min"].get<double>();
        const double mx = s["max"].get<double>();
        const double def = s.contains("default") && s["default"].is_number() ? s["default"].get<double>() : mn;
        const double v = def == mx ? mn : mx;
        if (s.value("decimal", false)) {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%.1f", v);
            return std::string(buf);
        }
        return std::to_string((long long)std::llround(v));
    }
    return std::nullopt;
}

// Renders one effect on a w x h buffer for the given frames, CPU only, the
// way RenderEngine drives an effect (no layer blending).
std::vector<std::vector<xlColor>> RenderFrames(HeadlessRenderContext& ctx, const std::string& name, const std::string& settings,
                                               const std::string& palette, int w, int h, int frames) {
    std::unique_ptr<Model> model(ctx.AllModels.CreateDefaultModel("Single Line"));
    Element* el = ctx.GetSequenceElements().GetElement("EffectMetaRender");
    if (el == nullptr) {
        el = ctx.GetSequenceElements().AddElement("EffectMetaRender", "model", true, false, true, false, false);
        REQUIRE(el != nullptr);
        el->AddEffectLayer();
    }
    EffectLayer* layer = el->GetEffectLayer(0);
    Effect* e = layer->AddEffect(0, name, settings, palette, 0, frames * 50, 0, false);
    REQUIRE(e != nullptr);
    RenderableEffect* fx = ctx.GetEffectManager().GetEffect(name);
    REQUIRE(fx != nullptr);
    RenderBuffer rb(&ctx, nullptr, model.get());
    rb.InitBuffer(h, w, "None");
    xlColorVector colors;
    xlColorCurveVector curves;
    e->CopyPalette(colors, curves);
    rb.SetPalette(colors, curves);
    rb.SetFrameTimeInMs(50);
    rb.SetEffectDuration(0, frames * 50);
    SettingsMap sm;
    e->CopySettingsMap(sm, true);
    std::vector<std::vector<xlColor>> out;
    for (int p = 0; p < frames; ++p) {
        rb.Clear();
        rb.SetState(p, p == 0);
        fx->Render(e, sm, rb);
        out.emplace_back(rb.GetPixels(), rb.GetPixels() + (size_t)w * h);
    }
    layer->DeleteAllEffects();
    return out;
}

const char* kPalette = "C_BUTTON_Palette1=#FF0000,C_CHECKBOX_Palette1=1,C_BUTTON_Palette2=#0000FF,C_CHECKBOX_Palette2=1,C_BUTTON_Palette3=#00FF00,C_CHECKBOX_Palette3=1";

} // namespace

TEST_CASE("EffectMetadataKeys: the key rule", "[automation][effectmeta]") {
    using namespace EffectMetadataKeys;
    const json effect = json::object();
    const json color = { { "prefix", "C_" } };
    auto key = [](const json& md, json prop) {
        prop["id"] = "X";
        return SettingKey(md, prop);
    };
    CHECK(key(effect, { { "controlType", "slider" } }) == "E_SLIDER_X");
    CHECK(key(effect, { { "controlType", "slider" }, { "divisor", 1 } }) == "E_SLIDER_X");
    CHECK(key(effect, { { "controlType", "slider" }, { "divisor", 10 } }) == "E_TEXTCTRL_X");
    CHECK(key(effect, { { "controlType", "slider" }, { "divisor", 10 }, { "settingPrefix", "SLIDER" } }) == "E_SLIDER_X");
    CHECK(key(effect, { { "controlType", "slider" }, { "settingPrefix", "TEXTCTRL" } }) == "E_TEXTCTRL_X");
    CHECK(key(effect, { { "controlType", "checkbox" } }) == "E_CHECKBOX_X");
    CHECK(key(effect, { { "controlType", "togglebutton" } }) == "E_CHECKBOX_X");
    CHECK(key(effect, { { "controlType", "choice" } }) == "E_CHOICE_X");
    CHECK(key(effect, { { "controlType", "combobox" } }) == "E_CHOICE_X");
    CHECK(key(effect, { { "controlType", "spin" } }) == "E_SPINCTRL_X");
    CHECK(key(effect, { { "controlType", "text" } }) == "E_TEXTCTRL_X");
    CHECK(key(effect, { { "controlType", "filepicker" } }) == "E_FILEPICKERCTRL_X");
    CHECK(key(effect, { { "controlType", "fontpicker" } }) == "E_FONTPICKER_X");
    CHECK(key(effect, { { "controlType", "colourpicker" } }) == "E_COLOURPICKERCTRL_X");
    CHECK(key(effect, json::object()) == "E_SLIDER_X");
    CHECK(key(color, { { "controlType", "slider" } }) == "C_SLIDER_X");
    CHECK(ValueCurveKey("B_", "Zoom") == "B_VALUECURVE_Zoom");
}

TEST_CASE("Effect metadata: keys match what the render code reads", "[automation][effectmeta]") {
    // Literal keys from the effects' and PixelBuffer's own lookups (not built
    // from the metadata), one or more per control type.
    AutoFixture f;
    const std::vector<std::pair<std::string, std::string>> read = {
        { "Glediator", "E_FILEPICKERCTRL_Glediator_Filename" }, // GlediatorEffect.cpp
        { "VU Meter", "E_FILEPICKERCTRL_SVGFile" },             // VUMeterEffect.cpp
        { "Text", "E_FONTPICKER_Text_Font" },                   // TextEffect.cpp FONTPICKER_Text_Font
        { "Text", "E_CHOICE_Text_Font" },                       // TextEffect.cpp CHOICE_Text_Font
        { "Text", "E_FILEPICKERCTRL_Text_File" },
        { "Faces", "E_CHOICE_Faces_TimingTrack" },
        { "Faces", "E_TEXTCTRL_Faces_TransparentBlack" },
        { "Pictures", "E_TEXTCTRL_Pictures_Filename" },
        { "Video", "E_FILEPICKERCTRL_Video_Filename" },
        { "Shader", "E_0FILEPICKERCTRL_IFS" },
        { "Shape", "E_FILEPICKERCTRL_SVG" },
        { "Single Strand", "E_NOTEBOOK_SSEFFECT_TYPE" },
        { "Servo", "E_TEXTCTRL_EndValue" },
        { "Moving Head", "E_SLIDER_MHPan" },          // MovingHeadPanel's ID_SLIDER_MHPan (hand-written panel)
        { "Moving Head", "E_TEXTCTRL_MH1_Settings" }, // MovingHeadEffect.cpp
        { "Buffer", "B_SLIDER_Zoom" },       // PixelBuffer SLIDER_Zoom (raw, /10)
        { "Buffer", "B_SLIDER_Rotations" },
        { "Buffer", "B_CHOICE_BufferStyle" },
        { "Buffer", "B_SPINCTRL_BufferStagger" },
        { "Buffer", "B_CHECKBOX_OverlayBkg" },
        { "Buffer", "B_CUSTOM_SubBuffer" },
        { "Color", "C_CHECKBOXBRIGHTNESSLEVEL" },
        { "Color", "C_SLIDER_Color_HueAdjust" },
        { "Color", "C_COLOURPICKERCTRL_SparklesColour" },
        { "Blending", "T_TEXTCTRL_Fadein" },
        { "Blending", "T_CHOICE_In_Transition_Type" },
        { "Blending", "T_SPINCTRL_FreezeEffectAtFrame" },
        { "Blending", "T_SLIDER_In_Transition_Adjust" },
        { "Blending", "T_LayersSelected" },
    };
    for (const auto& [name, key] : read) {
        INFO(name << " " << key);
        CHECK(Keys(Describe(f, name)).count(key) == 1);
    }
}

TEST_CASE("listEffectTypes lists the effects and the shared panels, with no sequence open", "[automation][effectmeta]") {
    AutoFixture f;
    f.host.open = false;
    auto r = f.Run("listEffectTypes");
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    std::set<std::string> names;
    for (const auto& e : r.body["effects"]) {
        names.insert(e["name"].get<std::string>());
        CHECK_FALSE(e["summary"].get<std::string>().empty());
    }
    CHECK(names.count("Bars") == 1);
    CHECK(names.count("Color Wash") == 1);
    CHECK(names.size() == (size_t)std::count_if(f.ctx.GetEffectManager().begin(), f.ctx.GetEffectManager().end(), [](RenderableEffect* e) { return e != nullptr; }));
    std::set<std::string> panels;
    for (const auto& p : r.body["panels"]) {
        panels.insert(p["name"].get<std::string>());
        CHECK_FALSE(p.contains("noMetadata"));
        CHECK_FALSE(p["summary"].get<std::string>().empty());
    }
    CHECK(panels == std::set<std::string>{ "Buffer", "Color", "Blending" });
    // describeEffect needs no sequence either
    CHECK(f.Run("describeEffect", { { "name", "Bars" } }).code == 200);
}

TEST_CASE("describeEffect Bars: keys, ranges, divisor, choices, value curves, rules", "[automation][effectmeta]") {
    AutoFixture f;
    json b = Describe(f, "bars"); // case doesn't matter
    CHECK(b["name"] == "Bars");
    CHECK(b["kind"] == "effect");
    CHECK(b["argument"] == "settings");

    const json* count = FindSetting(b, "E_SLIDER_Bars_BarCount");
    REQUIRE(count != nullptr);
    CHECK((*count)["min"] == 1);
    CHECK((*count)["max"] == 5);
    CHECK((*count)["default"] == 1);
    CHECK((*count)["label"] == "Palette Rep");
    CHECK((*count)["valueCurve"]["key"] == "E_VALUECURVE_Bars_BarCount");
    CHECK_FALSE((*count)["description"].get<std::string>().empty());

    // divisor 10, no settingPrefix: the text box is saved, as the shown value
    const json* cycles = FindSetting(b, "E_TEXTCTRL_Bars_Cycles");
    REQUIRE(cycles != nullptr);
    CHECK(FindSetting(b, "E_SLIDER_Bars_Cycles") == nullptr);
    CHECK((*cycles)["decimal"] == true);
    CHECK((*cycles)["min"] == 0);
    CHECK((*cycles)["max"] == 30);
    CHECK((*cycles)["default"] == 1);
    CHECK((*cycles)["valueCurve"]["key"] == "E_VALUECURVE_Bars_Cycles");
    CHECK((*cycles)["valueCurve"]["min"] == 0);
    CHECK((*cycles)["valueCurve"]["max"] == 300);
    CHECK((*cycles)["valueCurve"]["divisor"] == 10);

    // settingPrefix TEXTCTRL on an integer slider
    REQUIRE(FindSetting(b, "E_TEXTCTRL_Bars_Center") != nullptr);

    const json* dir = FindSetting(b, "E_CHOICE_Bars_Direction");
    REQUIRE(dir != nullptr);
    CHECK((*dir)["default"] == "up");
    CHECK((*dir)["options"].size() == 15);
    CHECK((*dir)["options"].back() == "Custom");

    const json* hl = FindSetting(b, "E_CHECKBOX_Bars_Highlight");
    REQUIRE(hl != nullptr);
    CHECK((*hl)["default"] == 0);

    // visibility rules name keys, not ids
    REQUIRE(b.contains("rules"));
    bool found = false;
    for (const auto& rule : b["rules"]) {
        if (rule["when"].value("key", std::string()) == "E_CHOICE_Bars_Direction" && rule.contains("enable") &&
            rule["enable"][0] == "E_TEXTCTRL_Bars_Center") {
            found = true;
        }
    }
    CHECK(found);
    CHECK(b["formats"].contains("valueCurve"));
    CHECK(b["formats"].contains("decimal"));

    // spaces and case don't matter
    CHECK(Describe(f, "colorwash")["name"] == "Color Wash");
    CHECK(Describe(f, "Color Wash")["name"] == "Color Wash");
}

TEST_CASE("Liquid Warm Up Time is set in the hundredths of a second that the effect reads", "[automation][effectmeta]") {
    AutoFixture f;
    const json body = Describe(f, "Liquid");
    const json* s = FindSetting(body, "E_TEXTCTRL_WarmUpTime");
    REQUIRE(s != nullptr);
    CHECK_FALSE(s->value("decimal", false));
    CHECK((*s)["min"] == 0);
    CHECK((*s)["max"] == 2500);
}

TEST_CASE("Twinkle offers Re-Randomize only with the render method that uses it", "[automation][effectmeta]") {
    AutoFixture f;
    const json body = Describe(f, "Twinkle");
    REQUIRE(FindSetting(body, "E_CHECKBOX_Twinkle_ReRandom") != nullptr);
    bool found = false;
    for (const auto& rule : body.value("rules", json::array())) {
        if (rule["when"].value("key", std::string()) == "E_CHOICE_Twinkle_Style" && rule["when"].value("equals", std::string()) == "Old Render Method" &&
            rule.value("enable", json::array()) == json::array({ "E_CHECKBOX_Twinkle_ReRandom" })) {
            found = true;
        }
    }
    CHECK(found);
}

TEST_CASE("describeEffect: shared panels and their compound rows", "[automation][effectmeta]") {
    AutoFixture f;

    json c = Describe(f, "Color");
    CHECK(c["kind"] == "panel");
    CHECK(c["argument"] == "palette");
    auto ck = Keys(c);
    for (int i = 1; i <= 8; i++) {
        CHECK(ck.count("C_BUTTON_Palette" + std::to_string(i)) == 1);
        CHECK(ck.count("C_CHECKBOX_Palette" + std::to_string(i)) == 1);
    }
    for (const char* k : { "C_SLIDER_SparkleFrequency", "C_CHECKBOX_MusicSparkles", "C_COLOURPICKERCTRL_SparklesColour", "C_CHECKBOX_Chroma",
                           "C_SLIDER_ChromaSensitivity", "C_COLOURPICKERCTRL_ChromaColour", "C_CHECKBOXBRIGHTNESSLEVEL", "C_SLIDER_Brightness",
                           "C_SLIDER_Contrast", "C_SLIDER_Color_HueAdjust" }) {
        INFO(k);
        CHECK(ck.count(k) == 1);
    }
    const json* sparkles = FindSetting(c, "C_SLIDER_SparkleFrequency");
    REQUIRE(sparkles != nullptr);
    CHECK((*sparkles)["valueCurve"]["key"] == "C_VALUECURVE_SparkleFrequency");
    const json* brightness = FindSetting(c, "C_SLIDER_Brightness");
    REQUIRE(brightness != nullptr);
    CHECK((*brightness)["default"] == 100);
    CHECK(c["formats"].contains("colorCurve"));
    CHECK(c["formats"].contains("color"));

    json t = Describe(f, "blending");
    CHECK(t["argument"] == "settings");
    const json* method = FindSetting(t, "T_CHOICE_LayerMethod");
    REQUIRE(method != nullptr);
    CHECK((*method)["default"] == "Normal");
    // the offered methods are exactly the ones the blender knows
    std::set<std::string> offered;
    for (const auto& o : (*method)["options"]) offered.insert(o.get<std::string>());
    const auto known = PixelBufferClass::GetMixTypes();
    CHECK(offered == std::set<std::string>(known.begin(), known.end()));
    for (const char* k : { "T_CHECKBOX_LayerMorph", "T_SLIDER_EffectLayerMix", "T_CHECKBOX_Canvas", "T_LayersSelected", "T_CHOICE_In_Transition_Type",
                           "T_TEXTCTRL_Fadein", "T_CHOICE_Out_Transition_Type", "T_TEXTCTRL_Fadeout", "T_SLIDER_In_Transition_Adjust",
                           "T_CHECKBOX_Out_Transition_Reverse", "T_SPINCTRL_SuppressEffectUntil" }) {
        INFO(k);
        CHECK(FindSetting(t, k) != nullptr);
    }
    const json* inType = FindSetting(t, "T_CHOICE_In_Transition_Type");
    REQUIRE(inType != nullptr);
    CHECK((*inType)["group"] == "In Transition");

    json bu = Describe(f, "Buffer");
    const json* zoom = FindSetting(bu, "B_SLIDER_Zoom");
    REQUIRE(zoom != nullptr);
    // settingPrefix SLIDER with a divisor: the raw integer is saved
    CHECK((*zoom)["divisor"] == 10);
    CHECK_FALSE(zoom->contains("decimal"));
    CHECK((*zoom)["default"] == 10);
    CHECK((*zoom)["max"] == 30);
    CHECK(FindSetting(bu, "B_CUSTOM_SubBuffer") != nullptr);
    CHECK(FindSetting(bu, "B_CHOICE_BufferStyle") != nullptr);
    CHECK(bu["formats"].contains("divisor"));
}

TEST_CASE("describeEffect leaves out UI-only rows and lists every saved compound row", "[automation][effectmeta]") {
    AutoFixture f;
    std::vector<std::pair<std::string, json>> all; // describe name, metadata
    for (RenderableEffect* e : f.ctx.GetEffectManager()) {
        if (e != nullptr && e->HasMetadata()) all.emplace_back(e->Name(), e->GetMetadata());
    }
    REQUIRE(all.size() > 50);
    const std::string dir = f.ctx.GetEffectManager().GetMetadataDir();
    for (const char* p : { "Buffer", "Color", "Blending" }) {
        std::ifstream in(dir + "/shared/" + p + ".json");
        REQUIRE(in.is_open());
        all.emplace_back(p, json::parse(in));
    }
    for (const auto& [name, md] : all) {
        INFO(name);
        json body = Describe(f, name);
        std::string notes = body.contains("notes") ? body["notes"].dump() : std::string();
        for (const auto& s : body["settings"]) {
            INFO(s.dump());
            CHECK((s.contains("key") || s.contains("keyPattern")));
            CHECK(s.value("control", std::string()) != "custom");
            const std::string k = s.value("key", std::string());
            CHECK(k.find("ResetPanel") == std::string::npos);
            CHECK(k.find("RotoZoomPreset") == std::string::npos);
        }
        for (const auto& prop : md["properties"]) {
            const std::string id = prop.value("id", std::string());
            if (prop.value("platform", std::string()) == "ipad") {
                // touch editors that save nothing of their own
                for (const auto& k : Keys(body)) CHECK(k.find(id) == std::string::npos);
                continue;
            }
            if (prop.value("controlType", std::string()) != "custom") continue;
            // Every compound row is described (or known to save nothing):
            // an unknown one would fall back to a note with its UI prose.
            INFO("custom row " << id);
            CHECK(prop.contains("serializedSettings"));
            CHECK(notes.find("\"" + id + ": ") == std::string::npos);
        }
    }
    // the shared panels' "UI-only" reset rows and the roto-zoom preset menu
    json bu = Describe(f, "Buffer");
    CHECK(bu["settings"].dump().find("RotoZoomPreset") == std::string::npos);
}

TEST_CASE("describeEffect: State and Faces say to leave the unused source key out", "[automation][effectmeta]") {
    // A key sent as "" is stored as an empty setting rather than dropped, so clients are told to
    // leave the unused one out.
    AutoFixture f;
    for (const auto& [effect, keys] : std::vector<std::pair<std::string, std::vector<std::string>>>{
             { "State", { "E_CHOICE_State_State", "E_CHOICE_State_TimingTrack" } },
             { "Faces", { "E_CHOICE_Faces_Phoneme", "E_CHOICE_Faces_TimingTrack" } } }) {
        json d = Describe(f, effect);
        for (const auto& k : keys) {
            INFO(k);
            const json* s = FindSetting(d, k);
            REQUIRE(s != nullptr);
            std::string desc = s->value("description", std::string());
            std::transform(desc.begin(), desc.end(), desc.begin(), [](unsigned char c) { return (char)std::tolower(c); });
            CHECK(desc.find("leave") != std::string::npos);
            CHECK(desc.find("key out") != std::string::npos);
        }
    }
}

TEST_CASE("describeEffect: bad names and rows", "[automation][effectmeta]") {
    AutoFixture f;
    CHECK(f.Run("describeEffect", { { "name", "NoSuchEffect" } }).code == 404);
    CHECK(f.Run("describeEffect", json::object()).code == 400);
    CHECK(f.Run("describeEffect", { { "name", "Faces" }, { "row", "NoSuchModel" } }).code == 404);
    CHECK(f.Run("describeEffect", { { "name", "Faces" }, { "row", "Grid" } }).code == 200);
}

TEST_CASE("describeEffect: dynamic choices", "[automation][effectmeta]") {
    AutoFixture f;
    f.AddTimingRow("Beats");
    // "effect": the effect's own list
    json ss = Describe(f, "Single Strand");
    const json* fx = FindSetting(ss, "E_CHOICE_SingleStrand_FX");
    REQUIRE(fx != nullptr);
    RenderableEffect* eff = f.ctx.GetEffectManager().GetEffect("SingleStrand");
    REQUIRE(eff != nullptr);
    const auto want = eff->GetSettingOptions("SingleStrand_FX");
    REQUIRE(want.size() > 10);
    CHECK((*fx)["options"] == json(want));
    CHECK(fx->contains("optionsSource"));
    // timing tracks of the open sequence
    const json* tt = FindSetting(ss, "E_CHOICE_SingleStrand_TimingTrack");
    REQUIRE(tt != nullptr);
    CHECK((*tt)["options"] == json::array({ "Beats" }));
    // model-scoped: render styles of the row's model
    auto r = f.Run("describeEffect", { { "name", "Buffer" }, { "row", "Grid" } });
    REQUIRE(r.code == 200);
    const json* style = FindSetting(r.body, "B_CHOICE_BufferStyle");
    REQUIRE(style != nullptr);
    Model* grid = f.ctx.AllModels["Grid"];
    REQUIRE(grid != nullptr);
    CHECK((*style)["options"] == json(grid->GetBufferStyles()));
    // faces: the model's own first, then those of the sequence
    grid->AddFace({ { "Name", "Fang" }, { "Type", "NodeRange" }, { "Mouth-AI", "1-2" } });
    f.se.GetSequenceFaces().SetFace("Abel", { { "Type", "Matrix" } });
    r = f.Run("describeEffect", { { "name", "Faces" }, { "row", "Grid" } });
    REQUIRE(r.code == 200);
    const json* face = FindSetting(r.body, "E_CHOICE_Faces_FaceDefinition");
    REQUIRE(face != nullptr);
    CHECK((*face)["options"] == json::array({ "Fang", "Abel", "Default" }));
}

TEST_CASE("describeEffect VU Meter lists the timing tracks, lyric tracks too", "[automation][effectmeta][vutrack]") {
    AutoFixture f;
    f.AddTimingRow("Beats");
    f.AddTimingRow("Lyrics", 3);
    const json vu = Describe(f, "VU Meter");
    const json* tt = FindSetting(vu, "E_CHOICE_VUMeter_TimingTrack");
    REQUIRE(tt != nullptr);
    INFO(tt->dump());
    auto names = (*tt)["options"].get<std::vector<std::string>>();
    std::sort(names.begin(), names.end());
    CHECK(names == std::vector<std::string>{ "Beats", "Lyrics" });
    // it says which types can use which track
    REQUIRE(tt->contains("optionsSource"));
    const std::string source = (*tt)["optionsSource"].get<std::string>();
    CHECK(source.find("Timing Event") != std::string::npos);
    CHECK(source.find("Pulse") != std::string::npos);
}

TEST_CASE("Effect metadata: every choice has options or a source the schema and the iPad know", "[automation][effectmeta][vutrack]") {
    const auto root = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path();
    auto read = [&](const std::filesystem::path& file) {
        std::ifstream in(file);
        INFO(file.string());
        REQUIRE(in.good());
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    const auto dir = root / "resources" / "effectmetadata";
    const std::string schema = json::parse(read(dir / "_schema.json"))["definitions"]["property"]["properties"]["dynamicOptions"]["description"].get<std::string>();
    // Swift can't be linked here, so its switch is read as text
    const std::string ipad = read(root / "src-iPad" / "App" / "SequencerViewModel.swift");
    int sources = 0;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(dir)) {
        if (entry.path().extension() != ".json" || entry.path().filename() == "_schema.json") continue;
        const json md = json::parse(read(entry.path()));
        if (!md.contains("properties") || !md["properties"].is_array()) continue;
        for (const auto& prop : md["properties"]) {
            const std::string control = prop.value("controlType", std::string());
            if (control != "choice" && control != "combobox") continue;
            INFO(entry.path().filename().string() << ": " << prop["id"]);
            const std::string source = prop.value("dynamicOptions", std::string());
            CHECK((!source.empty() || (prop.contains("options") && !prop["options"].empty())));
            if (source.empty()) continue;
            ++sources;
            CHECK(schema.find("'" + source + "'") != std::string::npos);
            CHECK(ipad.find("\"" + source + "\"") != std::string::npos);
        }
    }
    CHECK(sources > 10);
}

TEST_CASE("describeEffect Duplicate lists the rows with effects, without the effect's own", "[automation][effectmeta]") {
    AutoFixture f;
    f.Seed("Grid", 0, "On", 0, 1000);
    f.Seed("Line", 0, "On", 0, 1000);
    {
        SeqMutationGuard::Scope setup;
        auto* grid = dynamic_cast<ModelElement*>(f.se.GetElement("Grid"));
        REQUIRE(grid != nullptr);
        SubModelElement* top = grid->GetSubModel("Top", true);
        REQUIRE(top != nullptr);
        if (top->GetEffectLayerCount() == 0) top->AddEffectLayer();
        top->GetEffectLayer(0)->AddEffect(0, "On", "", "", 0, 1000, 0, false);
    }
    auto models = [&](const json& args) {
        auto r = f.Run("describeEffect", args);
        REQUIRE(r.code == 200);
        const json* m = FindSetting(r.body, "E_CHOICE_Duplicate_Model");
        REQUIRE(m != nullptr);
        std::vector<std::string> names = (*m)["options"].get<std::vector<std::string>>();
        std::sort(names.begin(), names.end());
        return names;
    };
    CHECK(models({ { "name", "Duplicate" } }) == std::vector<std::string>{ "Grid", "Grid/Top", "Line" });
    CHECK(models({ { "name", "Duplicate" }, { "row", "Line" } }) == std::vector<std::string>{ "Grid", "Grid/Top" });
    CHECK(models({ { "name", "Duplicate" }, { "row", "Grid" } }) == std::vector<std::string>{ "Grid/Top", "Line" });
    CHECK(models({ { "name", "Duplicate" }, { "row", "Grid/Top" } }) == std::vector<std::string>{ "Grid", "Line" });
}

TEST_CASE("describeEffect: the value-curve and colour-curve examples parse", "[automation][effectmeta]") {
    AutoFixture f;
    // The value-curve example, read the way RenderableEffect::GetValueCurveDouble does.
    const json bars = Describe(f, "Bars");
    const std::string vcText = Example(bars["formats"]["valueCurve"].get<std::string>());
    const json* count = FindSetting(bars, "E_SLIDER_Bars_BarCount");
    REQUIRE(count != nullptr);
    CHECK(vcText.find("Id=" + std::string("ID_VALUECURVE_Bars_BarCount")) != std::string::npos);
    {
        ValueCurve vc(vcText);
        REQUIRE(vc.IsActive());
        vc.SetLimits((*count)["valueCurve"]["min"].get<float>(), (*count)["valueCurve"]["max"].get<float>());
        vc.SetDivisor(1);
        CHECK(std::fabs(vc.GetOutputValueAtDivided(0.0f, 0, 1000) - 1.0f) < 0.01f);
        CHECK(std::fabs(vc.GetOutputValueAtDivided(1.0f, 0, 1000) - 5.0f) < 0.01f);
        CHECK(std::fabs(vc.GetOutputValueAtDivided(0.5f, 0, 1000) - 3.0f) < 0.05f);
    }
    {
        // with a divisor the P values are raw: 10..50 on Cycles is 1.0..5.0
        ValueCurve vc("Active=TRUE|Id=ID_VALUECURVE_Bars_Cycles|Type=Ramp|Min=0|Max=300|P1=10|P2=50|RV=TRUE|");
        REQUIRE(vc.IsActive());
        vc.SetLimits(0, 300);
        vc.SetDivisor(10);
        CHECK(std::fabs(vc.GetOutputValueAtDivided(0.0f, 0, 1000) - 1.0f) < 0.01f);
        CHECK(std::fabs(vc.GetOutputValueAtDivided(1.0f, 0, 1000) - 5.0f) < 0.01f);
    }
    const std::string ccText = Example(Describe(f, "Color")["formats"]["colorCurve"].get<std::string>());
    ColorCurve cc(ccText);
    REQUIRE(cc.IsActive());
    CHECK(cc.GetValueAt(0.0f) == xlRED);
    CHECK(cc.GetValueAt(1.0f) == xlBLUE);

    // and a palette slot holding it reaches the effect as a colour curve
    auto r = f.Run("editEffects", { { "ops", json::array({ { { "op", "add" }, { "row", "Grid" }, { "name", "On" }, { "start", 0 }, { "end", 1000 },
                                                             { "palette", { { "C_BUTTON_Palette1", ccText }, { "C_CHECKBOX_Palette1", "1" } } } } }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    auto ref = SeqAuto::FindEffect(f.host, *SeqAuto::ParseUid(r.body["results"][0]["uid"]));
    REQUIRE(ref);
    xlColorVector colors;
    xlColorCurveVector curves;
    ref.effect->CopyPalette(colors, curves);
    REQUIRE(curves.size() == 1);
    CHECK(curves[0].IsActive());
    CHECK(curves[0].GetValueAt(1.0f) == xlBLUE);
}

TEST_CASE("Effect metadata: every slider / choice / checkbox key round-trips through editEffects", "[automation][effectmeta]") {
    AutoFixture f;
    json ops = json::array();
    std::vector<std::pair<std::string, std::map<std::string, std::string>>> expected; // per op: effect, key -> value
    int t = 0;
    auto addOp = [&](const std::string& effect, const json& body, const json& panelSettings, const json& panelPalette) {
        json settings = panelSettings.is_null() ? json::object() : panelSettings;
        json palette = panelPalette.is_null() ? json::object() : panelPalette;
        std::map<std::string, std::string> want;
        for (const auto& s : body["settings"]) {
            if (!s.contains("key")) continue;
            auto v = OtherValue(s);
            if (!v) continue;
            (body["argument"] == "palette" ? palette : settings)[s["key"].get<std::string>()] = *v;
        }
        for (auto& [k, v] : settings.items()) want[k] = v.get<std::string>();
        for (auto& [k, v] : palette.items()) want[k] = v.get<std::string>();
        ops.push_back({ { "op", "add" }, { "row", "Grid" }, { "name", effect }, { "start", t }, { "end", t + 50 }, { "settings", settings }, { "palette", palette } });
        expected.emplace_back(effect, want);
        t += 50;
    };
    int effects = 0;
    for (RenderableEffect* e : f.ctx.GetEffectManager()) {
        if (e == nullptr || !e->HasMetadata()) continue;
        addOp(e->Name(), Describe(f, e->Name()), json(), json());
        ++effects;
    }
    REQUIRE(effects > 50);
    // the shared panels' keys on a Bars effect
    json panelSettings = json::object(), panelPalette = json::object();
    for (const char* p : { "Buffer", "Blending", "Color" }) {
        json body = Describe(f, p);
        for (const auto& s : body["settings"]) {
            if (!s.contains("key")) continue;
            if (auto v = OtherValue(s)) (body["argument"] == "palette" ? panelPalette : panelSettings)[s["key"].get<std::string>()] = *v;
        }
    }
    REQUIRE(panelSettings.size() > 20);
    REQUIRE(panelPalette.size() > 10);
    addOp("Bars", json{ { "settings", json::array() }, { "argument", "settings" } }, panelSettings, panelPalette);

    f.host.durationMS = t + 1000;
    auto r = f.Run("editEffects", { { "ops", ops } });
    INFO(r.body.dump().substr(0, 2000));
    REQUIRE(r.code == 200);
    REQUIRE(r.body["results"].size() == expected.size());
    size_t checked = 0;
    for (size_t i = 0; i < expected.size(); i++) {
        auto g = f.Run("getEffect", { { "uid", r.body["results"][i]["uid"] } });
        REQUIRE(g.code == 200);
        const json& eff = g.body["effect"];
        INFO(expected[i].first);
        CHECK(eff["name"] == expected[i].first);
        for (const auto& [k, v] : expected[i].second) {
            INFO(k);
            const json& map = k.rfind("C_", 0) == 0 ? eff["palette"] : eff["settings"];
            REQUIRE(map.contains(k));
            CHECK(map[k] == v);
            ++checked;
        }
    }
    CHECK(checked > 400);
}

TEST_CASE("Effect metadata: the effect reads the described keys", "[automation][effectmeta]") {
    // One key per control type, set to a non-default value through the key
    // describeEffect gives: the render changes. A key the effect doesn't read
    // would leave it identical.
    AutoFixture f;
    json b = Describe(f, "Bars");
    auto base = RenderFrames(f.ctx, "Bars", "", kPalette, 16, 16, 12);
    for (const char* k : { "E_SLIDER_Bars_BarCount", "E_TEXTCTRL_Bars_Cycles", "E_CHOICE_Bars_Direction", "E_CHECKBOX_Bars_Highlight" }) {
        INFO(k);
        const json* s = FindSetting(b, k);
        REQUIRE(s != nullptr);
        // ("Custom" at the default angle draws the same as "up")
        auto v = std::string(k) == "E_CHOICE_Bars_Direction" ? std::optional<std::string>("Left") : OtherValue(*s);
        REQUIRE(v.has_value());
        const bool changed = RenderFrames(f.ctx, "Bars", std::string(k) + "=" + *v, kPalette, 16, 16, 12) != base;
        CHECK(changed);
        // the control: an unknown key changes nothing
        const bool unknownSame = RenderFrames(f.ctx, "Bars", std::string(k) + "X=" + *v, kPalette, 16, 16, 12) == base;
        CHECK(unknownSame);
    }
    // a decimal (divisor) value as stored: 3.5 cycles differs from 3 cycles
    const bool decimalRead = RenderFrames(f.ctx, "Bars", "E_TEXTCTRL_Bars_Cycles=3.5", kPalette, 16, 16, 12) !=
                             RenderFrames(f.ctx, "Bars", "E_TEXTCTRL_Bars_Cycles=3.0", kPalette, 16, 16, 12);
    CHECK(decimalRead);
}

TEST_CASE("Effect metadata: every effect and panel has a summary", "[automation][effectmeta]") {
    AutoFixture f;
    int n = 0;
    for (RenderableEffect* e : f.ctx.GetEffectManager()) {
        if (e == nullptr || !e->HasMetadata()) continue;
        INFO(e->Name());
        const json& md = e->GetMetadata();
        REQUIRE(md.contains("summary"));
        REQUIRE(md["summary"].is_string());
        CHECK(md["summary"].get<std::string>().size() > 20);
        CHECK(Describe(f, e->Name())["summary"] == md["summary"]);
        ++n;
    }
    CHECK(n > 50);
    for (const char* p : { "Buffer", "Color", "Blending" }) {
        INFO(p);
        CHECK(Describe(f, p)["summary"].get<std::string>().size() > 20);
    }
}

TEST_CASE("describeEffect: every value-curve type has parameters and an example that parses", "[automation][effectmeta][valuecurve]") {
    AutoFixture f;
    json b = Describe(f, "Bars");
    REQUIRE(b["formats"].contains("valueCurveTypes"));
    const json& types = b["formats"]["valueCurveTypes"];

    const std::set<std::string> expected = { "Flat", "Ramp", "Ramp Up/Down", "Ramp Up/Down Hold", "Saw Tooth", "Square", "Sine", "Decaying Sine",
                                             "Abs Sine", "Parabolic Up", "Parabolic Down", "Exponential Up", "Exponential Down", "Logarithmic Up",
                                             "Logarithmic Down", "Random", "Custom", "Music", "Inverted Music", "Music Trigger Fade",
                                             "Timing Track Toggle", "Timing Track Fade Fixed", "Timing Track Fade Proportional" };
    std::set<std::string> have;
    for (auto it = types.begin(); it != types.end(); ++it) have.insert(it.key());
    CHECK(have == expected);

    auto sample = [](ValueCurve& vc, float at) { return vc.GetValueAt(at, 0, 1000); };
    for (auto it = types.begin(); it != types.end(); ++it) {
        INFO(it.key());
        const std::string text = it.value().get<std::string>();
        std::smatch m;
        REQUIRE(std::regex_search(text, m, std::regex("e\\.g\\. \"(Active=TRUE[^\"]*)\"")));
        ValueCurve vc(m[1].str());
        CHECK(vc.IsActive());
        CHECK(vc.GetType() == it.key());
        CHECK(text.find("P1") != std::string::npos);
    }

    auto make = [&](const std::string& type) {
        const std::string text = types[type].get<std::string>();
        std::smatch m;
        REQUIRE(std::regex_search(text, m, std::regex("e\\.g\\. \"(Active=TRUE[^\"]*)\"")));
        return ValueCurve(m[1].str());
    };
    {
        ValueCurve vc = make("Flat");
        CHECK(sample(vc, 0.3f) == Catch::Approx(0.4f));
    }
    {
        ValueCurve vc = make("Ramp");
        CHECK(sample(vc, 0.0f) == Catch::Approx(0.1f));
        CHECK(sample(vc, 1.0f) == Catch::Approx(0.9f));
    }
    {
        ValueCurve vc = make("Ramp Up/Down");
        CHECK(sample(vc, 0.0f) == Catch::Approx(0.0f));
        CHECK(sample(vc, 0.5f) == Catch::Approx(1.0f));
        CHECK(sample(vc, 1.0f) == Catch::Approx(0.0f));
    }
    {
        ValueCurve vc = make("Ramp Up/Down Hold");
        CHECK(sample(vc, 0.0f) == Catch::Approx(0.0f));
        CHECK(sample(vc, 0.5f) == Catch::Approx(1.0f));
    }
    {
        ValueCurve vc = make("Saw Tooth");
        CHECK(sample(vc, 0.0f) == Catch::Approx(0.0f));
        CHECK(sample(vc, 0.125f) == Catch::Approx(1.0f).margin(0.01));
        CHECK(sample(vc, 0.25f) == Catch::Approx(0.0f).margin(0.01));
    }
    {
        ValueCurve vc = make("Square");
        CHECK(sample(vc, 0.05f) == Catch::Approx(0.0f));
        CHECK(sample(vc, 0.18f) == Catch::Approx(1.0f));
    }
    {
        // amplitude P2=100 centred by P4=50 spans the whole range
        ValueCurve vc = make("Sine");
        float lo = 1.0f, hi = 0.0f;
        for (int i = 0; i <= 100; i++) {
            lo = std::min(lo, sample(vc, i / 100.0f));
            hi = std::max(hi, sample(vc, i / 100.0f));
        }
        CHECK(lo == Catch::Approx(0.0f).margin(0.02));
        CHECK(hi == Catch::Approx(1.0f).margin(0.02));
        // P3=10 is one cycle: back to the start at the end
        CHECK(sample(vc, 0.0f) == Catch::Approx(0.5f).margin(0.01));
        CHECK(sample(vc, 0.25f) == Catch::Approx(1.0f).margin(0.03));
    }
    {
        ValueCurve vc = make("Abs Sine");
        for (int i = 0; i <= 100; i++) CHECK(sample(vc, i / 100.0f) >= -0.001f);
        CHECK(sample(vc, 0.0f) == Catch::Approx(0.0f).margin(0.01));
    }
    {
        ValueCurve vc = make("Parabolic Down"); // dips to P2 (0) in the middle
        CHECK(sample(vc, 0.5f) == Catch::Approx(0.0f).margin(0.01));
        CHECK(sample(vc, 0.0f) > 0.3f);
    }
    {
        ValueCurve vc = make("Parabolic Up"); // humps to P2 (100) in the middle
        CHECK(sample(vc, 0.5f) == Catch::Approx(1.0f).margin(0.01));
        CHECK(sample(vc, 0.0f) < 0.7f);
    }
    {
        ValueCurve up = make("Exponential Up");
        ValueCurve down = make("Exponential Down");
        CHECK(sample(up, 0.0f) == Catch::Approx(0.0f).margin(0.01));
        CHECK(sample(up, 1.0f) > sample(up, 0.0f));
        CHECK(sample(down, 0.0f) > sample(down, 1.0f));
    }
    {
        ValueCurve up = make("Logarithmic Up");
        ValueCurve down = make("Logarithmic Down");
        CHECK(sample(up, 1.0f) > sample(up, 0.0f));
        CHECK(sample(down, 0.0f) > sample(down, 1.0f));
    }
    {
        ValueCurve vc = make("Random");
        for (int i = 0; i <= 100; i++) {
            float v = sample(vc, i / 100.0f);
            CHECK(v >= 0.2f - 0.001f);
            CHECK(v <= 0.8f + 0.001f);
        }
    }
    {
        ValueCurve vc = make("Custom");
        CHECK(sample(vc, 0.0f) == Catch::Approx(0.0f));
        CHECK(sample(vc, 0.5f) == Catch::Approx(1.0f));
        CHECK(sample(vc, 1.0f) == Catch::Approx(0.0f));
    }
}

TEST_CASE("describeEffect Moving Head: slider keys and units match what the desktop panel saves", "[automation][effectmeta][movinghead]") {
    AutoFixture f;
    json b = Describe(f, "Moving Head");

    // MovingHeadPanel saves its divisor-10 sliders (BulkEditSliderF1) as E_SLIDER_ raw integers; the text box
    // (IDD_TEXTCTRL_) is never saved. The JSON says so with settingPrefix SLIDER.
    struct Row { const char* id; int min; int max; int def; int divisor; };
    for (const Row& r : { Row{ "MHPan", -1800, 1800, 0, 10 }, Row{ "MHTilt", -1800, 1800, 0, 10 }, Row{ "MHPanOffset", -1800, 1800, 0, 10 },
                          Row{ "MHTiltOffset", -1800, 1800, 0, 10 }, Row{ "MHCycles", 0, 100, 1, 10 }, Row{ "MHPathScale", -100, 100, 0, 10 },
                          Row{ "MHTimeOffset", -1000, 1000, 0, 10 }, Row{ "MHGroupings", 1, 6, 1, 1 } }) {
        INFO(r.id);
        const json* s = FindSetting(b, std::string("E_SLIDER_") + r.id);
        REQUIRE(s != nullptr);
        CHECK((*s)["min"] == r.min);
        CHECK((*s)["max"] == r.max);
        CHECK((*s)["default"] == r.def);
        CHECK_FALSE((*s).contains("decimal"));
        if (r.divisor > 1) {
            CHECK((*s)["divisor"] == r.divisor);
        } else {
            CHECK_FALSE((*s).contains("divisor"));
        }
        CHECK(FindSetting(b, std::string("E_TEXTCTRL_") + r.id) == nullptr);
    }
    const json* pan = FindSetting(b, "E_SLIDER_MHPan");
    CHECK((*pan)["valueCurve"]["key"] == "E_VALUECURVE_MHPan");
    CHECK((*pan)["valueCurve"]["min"] == -1800);
    CHECK((*pan)["valueCurve"]["max"] == 1800);
    CHECK((*pan)["valueCurve"]["divisor"] == 10);

    // the integer pattern sliders were never affected
    const json* w = FindSetting(b, "E_SLIDER_MHPatternWidth");
    REQUIRE(w != nullptr);
    CHECK((*w)["max"] == 180);
    CHECK_FALSE((*w).contains("divisor"));
    CHECK(Keys(b).count("E_TEXTCTRL_MH1_Settings") == 1);
}

TEST_CASE("Moving Head metadata: the shared key rule gives E_SLIDER_ for the divisor sliders (as the iPad builds them)", "[automation][effectmeta][movinghead]") {
    AutoFixture f;
    json b = Describe(f, "Moving Head");
    CHECK_FALSE(b.contains("rawDivisorSliders"));
    RenderableEffect* eff = f.ctx.GetEffectManager().GetEffect("Moving Head");
    REQUIRE(eff != nullptr);
    const json& meta = eff->GetMetadata();
    CHECK_FALSE(meta.contains("rawDivisorSliders"));
    int seen = 0;
    for (const auto& p : meta["properties"]) {
        const std::string id = p.value("id", std::string());
        for (const char* want : { "MHPan", "MHTilt", "MHPanOffset", "MHTiltOffset", "MHCycles", "MHPathScale", "MHTimeOffset" }) {
            if (id == want) {
                CHECK(EffectMetadataKeys::SettingKey(std::string("E_"), p) == std::string("E_SLIDER_") + want);
                seen++;
            }
        }
    }
    CHECK(seen == 7);
}
