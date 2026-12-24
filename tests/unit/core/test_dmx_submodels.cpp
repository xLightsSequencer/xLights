// Submodels of DMX models: each channel takes the part of a pixel's colour its
// job calls for, and the default submodels a light bar makes for its White,
// Amber, UV and Strobe cells, kept in step with the cells.

#include <memory>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "models/DMX/DmxBubble.h"
#include "models/DMX/DmxColorAbilityRGB.h"
#include "models/DMX/DmxFountain.h"
#include "models/DMX/DmxLightBar.h"
#include "models/DMX/DmxSkull.h"
#include "models/SubModel.h"
#include "test_dmx2_support.h"
#include "test_render_common.h"

namespace {

std::vector<std::string> Lines(const Model* sm) {
    const auto* s = dynamic_cast<const SubModel*>(sm);
    REQUIRE(s != nullptr);
    std::vector<std::string> r;
    for (int i = 0; i < s->GetNumRanges(); ++i) {
        r.push_back(s->GetRange(i));
    }
    return r;
}

const Model::DefaultSubModel* Find(const std::vector<Model::DefaultSubModel>& v, const std::string& name) {
    for (const auto& d : v) {
        if (d.name == name) {
            return &d;
        }
    }
    return nullptr;
}

// One effect per submodel row of model `model`, written by hand: BuildXsq only writes the model's own layers.
// `effect` and `settings` are what the submodel rows get.
std::string SubModelXsq(const std::string& model, const std::string& modelEffect,
                        const std::vector<std::pair<std::string, std::string>>& subEffects,
                        const std::string& effect = "On", const std::string& settings = "") {
    std::vector<std::string> pals;
    auto pal = [&pals](const std::string& c) {
        pals.push_back(renderhelp::Pal(c));
        return std::to_string(pals.size() - 1);
    };
    auto eff = [&pal](const std::string& color, const std::string& type) {
        return "<Effect ref=\"0\" name=\"" + type + "\" startTime=\"0\" endTime=\"1000\" palette=\"" + pal(color) + "\"/>";
    };
    std::string body = "<Element type=\"model\" name=\"" + model + "\"><EffectLayer>" + (modelEffect.empty() ? "" : eff(modelEffect, "On")) + "</EffectLayer>";
    for (const auto& [sub, color] : subEffects) {
        body += "<SubModelEffectLayer name=\"" + sub + "\">" + eff(color, effect) + "</SubModelEffectLayer>";
    }
    body += "</Element>";
    std::string out = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xsequence BaseChannel=\"0\" ChanCtrlBasic=\"0\" ChanCtrlColor=\"0\" FixedPointTiming=\"1\" ModelBlending=\"true\">"
                      "<head><version>2024.01</version><mediaFile></mediaFile><sequenceTiming>50 ms</sequenceTiming><sequenceType>Animation</sequenceType><sequenceDuration>1.000</sequenceDuration></head>"
                      "<DisplayElements><Element collapsed=\"0\" type=\"model\" name=\"" + model + "\" visible=\"1\"/></DisplayElements>"
                      "<EffectDB><Effect>" + settings + "</Effect></EffectDB><ColorPalettes>";
    for (const auto& p : pals) {
        out += "<ColorPalette>" + renderhelp::XmlEscape(p) + "</ColorPalette>";
    }
    return out + "</ColorPalettes><ElementEffects>" + body + "</ElementEffects></xsequence>";
}

renderhelp::Show RenderSubModels(const std::string& models, const std::string& model, const std::string& modelEffect,
                                 const std::vector<std::pair<std::string, std::string>>& subEffects) {
    renderhelp::ShowSpec spec;
    spec.models = models;
    return renderhelp::Show(spec, SubModelXsq(model, modelEffect, subEffects));
}

std::string Sub(const std::string& name, const std::string& line0) {
    return "<subModel name=\"" + name + "\" layout=\"horizontal\" type=\"ranges\" bufferstyle=\"Default\" line0=\"" + line0 + "\"/>";
}

// 4 RGBA cells and nothing else: cell c is channels 4c+1 (red) to 4c+4 (amber).
const std::string kBar = "<model name=\"B\" DisplayAs=\"DmxLightBar\" StartChannel=\"1\" StringType=\"Single Color White\" "
                         "LightBarColumns=\"4\" LightBarRows=\"1\" LightBarCellChannels=\"RGBA\" LightBarChannelsBefore=\"\">" +
                         Sub("Amber", "4,8,12,16") + Sub("Reds", "1,5,9,13") + Sub("Greens", "2,6,10,14") + "</model>";

constexpr int kFrame = 5;

} // namespace

TEST_CASE("A light bar submodel channel takes its part of a pixel's colour", "[dmx][lightbar][submodel]") {
    // Orange: amber takes the brightness, red and green their own parts. Plain single-colour nodes took the
    // smallest part, so every one of these was 0.
    auto show = RenderSubModels(kBar, "B", "", { { "Amber", "#FF8000" }, { "Reds", "#FF8000" }, { "Greens", "#FF8000" } });
    REQUIRE(show.result.rendered);
    for (int c = 0; c < 4; ++c) {
        INFO("cell " << c);
        CHECK(show.result.at(kFrame, 4 * c + 0) == 255);
        CHECK(show.result.at(kFrame, 4 * c + 1) == 128);
        CHECK(show.result.at(kFrame, 4 * c + 2) == 0);
        CHECK(show.result.at(kFrame, 4 * c + 3) == 255);
    }
}

TEST_CASE("An Amber submodel lights the amber channels the bar's own effects leave dark", "[dmx][lightbar][submodel]") {
    // Pixel effects on the bar never drive amber; an effect on the submodel row does, over them.
    auto show = RenderSubModels(kBar, "B", "#0000FF", { { "Amber", "#FFFFFF" } });
    REQUIRE(show.result.rendered);
    for (int c = 0; c < 4; ++c) {
        INFO("cell " << c);
        CHECK(show.result.at(kFrame, 4 * c + 0) == 0);
        CHECK(show.result.at(kFrame, 4 * c + 1) == 0);
        CHECK(show.result.at(kFrame, 4 * c + 2) == 255);
        CHECK(show.result.at(kFrame, 4 * c + 3) == 255);
    }
}

TEST_CASE("A DMX model's submodel takes colour on its colour channels and brightness elsewhere", "[dmx][submodel]") {
    SECTION("RGB colour channels") {
        const std::string models = "<model name=\"G\" DisplayAs=\"DmxGeneral\" StartChannel=\"1\" StringType=\"Single Color White\" DmxChannelCount=\"5\" "
                                   "DmxRedChannel=\"2\" DmxGreenChannel=\"3\" DmxBlueChannel=\"4\">" + Sub("All", "1-5") + "</model>";
        auto show = RenderSubModels(models, "G", "", { { "All", "#FF8000" } });
        REQUIRE(show.result.rendered);
        CHECK(show.result.at(kFrame, 0) == 255);
        CHECK(show.result.at(kFrame, 1) == 255);
        CHECK(show.result.at(kFrame, 2) == 128);
        CHECK(show.result.at(kFrame, 3) == 0);
        CHECK(show.result.at(kFrame, 4) == 255);
    }
    SECTION("no colour channels") {
        const std::string models = "<model name=\"G\" DisplayAs=\"DmxGeneral\" StartChannel=\"1\" StringType=\"Single Color White\" DmxChannelCount=\"4\" "
                                   "DmxRedChannel=\"0\" DmxGreenChannel=\"0\" DmxBlueChannel=\"0\">" + Sub("Pair", "2-3") + "</model>";
        auto show = RenderSubModels(models, "G", "", { { "Pair", "#0000FF" } });
        REQUIRE(show.result.rendered);
        CHECK(show.result.at(kFrame, 0) == 0);
        CHECK(show.result.at(kFrame, 1) == 255);
        CHECK(show.result.at(kFrame, 2) == 255);
        CHECK(show.result.at(kFrame, 3) == 0);
    }
}

TEST_CASE("Light bar default submodels", "[dmx][lightbar][submodel]") {
    dmx2::Show show;
    SECTION("one line per row of cells, bottom row first, left to right") {
        // Cell 1 is top left: cells 0-3 are the top row, 4-7 the bottom one. Amber is channel 2 + 4c + 4.
        auto* lb = dmx2::As<DmxLightBar>(show.Add(dmx2::Dmx("DmxLightBar",
            "LightBarColumns=\"4\" LightBarRows=\"2\" LightBarCellChannels=\"RGBA\" LightBarChannelsBefore=\"DS\"")));
        const auto d = lb->GetDefaultSubModels();
        REQUIRE(d.size() == 1);
        CHECK(d[0].name == "Amber");
        CHECK(d[0].lines == std::vector<std::string>{ "22,26,30,34", "6,10,14,18" });
    }
    SECTION("grouped channels make ranges") {
        auto* lb = dmx2::As<DmxLightBar>(show.Add(dmx2::Dmx("DmxLightBar",
            "LightBarColumns=\"4\" LightBarRows=\"2\" LightBarCellChannels=\"RGBA\" LightBarChannelsBefore=\"DS\" LightBarCellLayout=\"1\"")));
        const auto d = lb->GetDefaultSubModels();
        REQUIRE(d.size() == 1);
        CHECK(d[0].lines == std::vector<std::string>{ "31-34", "27-30" });
    }
    SECTION("white only beside colour, plus UV and per-cell strobe") {
        auto* lb = dmx2::As<DmxLightBar>(show.Add(dmx2::Dmx("DmxLightBar",
            "LightBarColumns=\"2\" LightBarRows=\"1\" LightBarCellChannels=\"RGBWAUS\" LightBarChannelsBefore=\"\"")));
        const auto d = lb->GetDefaultSubModels();
        REQUIRE(d.size() == 4);
        CHECK(Find(d, "White")->lines == std::vector<std::string>{ "4,11" });
        CHECK(Find(d, "Amber")->lines == std::vector<std::string>{ "5,12" });
        CHECK(Find(d, "UV")->lines == std::vector<std::string>{ "6,13" });
        CHECK(Find(d, "Strobe")->lines == std::vector<std::string>{ "7,14" });

        auto* blinder = dmx2::As<DmxLightBar>(show.Add(dmx2::Dmx("DmxLightBar",
            "LightBarColumns=\"2\" LightBarRows=\"2\" LightBarCellChannels=\"W\"")));
        CHECK(blinder->GetDefaultSubModels().empty());
    }
}

TEST_CASE("A new light bar gets its default submodels; a loaded one keeps the ones it has", "[dmx][lightbar][submodel]") {
    dmx2::Show show;
    std::unique_ptr<Model> moving(show.mm.CreateDefaultModel("DmxMovingBar", "1"));
    REQUIRE(moving->GetNumSubModels() == 1);
    CHECK(moving->GetSubModel("White") != nullptr);
    std::unique_ptr<Model> plain(show.mm.CreateDefaultModel("DmxLightBar", "1"));
    CHECK(plain->GetNumSubModels() == 0);

    auto* lb = show.Add(dmx2::Dmx("DmxLightBar", "LightBarColumns=\"4\" LightBarRows=\"1\" LightBarCellChannels=\"RGBA\" LightBarChannelsBefore=\"\""));
    CHECK(lb->GetNumSubModels() == 0);
    CHECK(lb->AddDefaultSubModels() == 1);
    CHECK(lb->AddDefaultSubModels() == 0);
    CHECK(Lines(lb->GetSubModel("Amber")) == std::vector<std::string>{ "4,8,12,16" });
}

TEST_CASE("Default submodels follow the cells until they are edited", "[dmx][lightbar][submodel]") {
    dmx2::Show show;
    auto* lb = dmx2::As<DmxLightBar>(show.Add(dmx2::Dmx("DmxLightBar",
        "LightBarColumns=\"4\" LightBarRows=\"1\" LightBarCellChannels=\"RGBAU\" LightBarChannelsBefore=\"\"")));
    REQUIRE(lb->AddDefaultSubModels() == 2);
    // The user's own UV submodel: only the first two cells.
    dynamic_cast<SubModel*>(lb->GetSubModel("UV"))->SetRangeLines({ "5,10" });
    lb->Setup();

    lb->SetColumns(6);
    lb->Setup();
    CHECK(Lines(lb->GetSubModel("Amber")) == std::vector<std::string>{ "4,9,14,19,24,29" });
    CHECK(Lines(lb->GetSubModel("UV")) == std::vector<std::string>{ "5,10" });
    // the submodel's nodes follow too
    CHECK(lb->GetSubModel("Amber")->GetNodeCount() == 6);

    auto warns = [lb](const std::string& sub) {
        for (const auto& s : lb->CheckModelSettings()) {
            if (s.find("submodel '" + sub + "'") != std::string::npos) {
                return true;
            }
        }
        return false;
    };
    CHECK_FALSE(warns("UV"));

    // A job the cells gain gets its submodel. The edited UV stays put, now on amber and white channels.
    lb->SetCellChannels("RGBWAU");
    lb->Setup();
    REQUIRE(lb->GetSubModel("White") != nullptr);
    CHECK(Lines(lb->GetSubModel("White")) == std::vector<std::string>{ "4,10,16,22,28,34" });
    CHECK(Lines(lb->GetSubModel("Amber")) == std::vector<std::string>{ "5,11,17,23,29,35" });
    CHECK(Lines(lb->GetSubModel("UV")) == std::vector<std::string>{ "5,10" });
    CHECK_FALSE(warns("White"));
    CHECK_FALSE(warns("Amber"));
    CHECK(warns("UV"));

    // One they lose leaves its submodel where it was, and Check Sequence says so.
    lb->SetCellChannels("RGBWU");
    lb->Setup();
    REQUIRE(lb->GetSubModel("Amber") != nullptr);
    CHECK(Lines(lb->GetSubModel("Amber")) == std::vector<std::string>{ "5,11,17,23,29,35" });
    CHECK(warns("Amber"));
}

TEST_CASE("A pixel effect on a fire machine's submodel only fires it when the model allows", "[dmx][emitter][submodel]") {
    // 2 heads: fire, safety, fire, safety.
    auto flame = [](const std::string& attrs) {
        return "<model name=\"X\" DisplayAs=\"DmxFlame\" StartChannel=\"1\" StringType=\"Single Color White\" EmitterHeads=\"2\" " + attrs + ">" + Sub("All", "1-4") + "</model>";
    };
    SECTION("not allowed: fire stays off, the held safety stays on") {
        auto show = RenderSubModels(flame(""), "X", "", { { "All", "#FFFFFF" } });
        REQUIRE(show.result.rendered);
        CHECK(show.result.at(kFrame, 0) == 0);
        CHECK(show.result.at(kFrame, 1) == 153);
        CHECK(show.result.at(kFrame, 2) == 0);
        CHECK(show.result.at(kFrame, 3) == 153);
    }
    SECTION("not allowed, safety not held: nothing is written") {
        auto show = RenderSubModels(flame("EmitterArmMode=\"2\""), "X", "", { { "All", "#FF0000" } });
        REQUIRE(show.result.rendered);
        for (int c = 0; c < 4; ++c) {
            CHECK(show.result.at(kFrame, c) == 0);
        }
    }
    SECTION("allowed: it fires") {
        auto show = RenderSubModels(flame("EmitterAllowPixelFire=\"1\""), "X", "", { { "All", "#FFFFFF" } });
        REQUIRE(show.result.rendered);
        CHECK(show.result.at(kFrame, 0) == 255);
        CHECK(show.result.at(kFrame, 2) == 255);
    }
    SECTION("a fountain is not a fire machine: its submodel still runs the pump") {
        const std::string models = "<model name=\"X\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" EmitterHeads=\"2\">" + Sub("All", "1-2") + "</model>";
        auto show = RenderSubModels(models, "X", "", { { "All", "#FFFFFF" } });
        REQUIRE(show.result.rendered);
        CHECK(show.result.at(kFrame, 0) == 255);
    }
}

TEST_CASE("Fountain default submodels split pumps, valves and lights", "[dmx][fountain][submodel]") {
    using L = std::vector<std::string>;
    dmx2::Show show;
    auto add = [&show](const std::string& attrs) { return dmx2::As<DmxFountain>(show.Add(dmx2::Dmx("DmxFountain", attrs))); };
    auto names = [](const std::vector<Model::DefaultSubModel>& v) {
        L r;
        for (const auto& d : v) {
            r.push_back(d.name);
        }
        return r;
    };
    SECTION("a line has no parts") {
        const auto d = add("EmitterHeads=\"3\"")->GetDefaultSubModels();
        CHECK(names(d) == L{ "Pumps", "Lights" });
        CHECK(Find(d, "Pumps")->lines == L{ "1,5,9" });
        CHECK(Find(d, "Lights")->lines == L{ "2,6,10", "3,7,11", "4,8,12" });
        CHECK(Find(d, "Lights")->bufferStyle == "Stacked Strands");
    }
    SECTION("ring with center, 16 bit, valve and RGBW") {
        auto* f = add("EmitterHeads=\"4\" EmitterArrangement=\"2\"");
        f->SetHeight16Bit(true);
        f->SetHasValve(true);
        f->SetColorMode(DmxFountain::ColorMode::RGBW);
        f->Setup();
        const auto d = f->GetDefaultSubModels();
        CHECK(names(d) == L{ "Pumps", "Valves", "Lights", "White", "Perimeter Pumps", "Perimeter Valves", "Perimeter Lights",
                             "Perimeter White", "Center Pumps", "Center Valves", "Center Lights", "Center White" });
        CHECK(Find(d, "Perimeter Pumps")->lines == L{ "1,8,15", "2,9,16" });
        CHECK(Find(d, "Center Pumps")->lines == L{ "22", "23" });
        CHECK(Find(d, "Center Valves")->lines == L{ "24" });
        CHECK(Find(d, "Center White")->lines == L{ "28" });
    }
    SECTION("a grid's edge runs clockwise from the front left") {
        // Pumps only, so channel n is nozzle n: 4 columns, 3 rows.
        auto* f = add("EmitterHeads=\"12\" EmitterArrangement=\"4\"");
        f->SetColorMode(DmxFountain::ColorMode::None);
        f->Setup();
        const auto d = f->GetDefaultSubModels();
        CHECK(names(d) == L{ "Pumps", "Perimeter Pumps", "Center Pumps" });
        CHECK(Find(d, "Perimeter Pumps")->lines == L{ "1,5,9-12,8,4-2" });
        CHECK(Find(d, "Center Pumps")->lines == L{ "6-7" });
        // Nothing inside a 2 x 2.
        f->SetNumHeads(4);
        f->Setup();
        CHECK(names(f->GetDefaultSubModels()) == L{ "Pumps" });
    }
    SECTION("a square's sides share their corners") {
        auto* f = add("EmitterHeads=\"8\" EmitterArrangement=\"3\"");
        f->SetColorMode(DmxFountain::ColorMode::None);
        f->Setup();
        const auto d = f->GetDefaultSubModels();
        CHECK(names(d) == L{ "Pumps", "Front Pumps", "Back Pumps", "Left Pumps", "Right Pumps" });
        CHECK(Find(d, "Front Pumps")->lines == L{ "2-1,8" });
        CHECK(Find(d, "Back Pumps")->lines == L{ "4-6" });
        CHECK(Find(d, "Left Pumps")->lines == L{ "2-4" });
        CHECK(Find(d, "Right Pumps")->lines == L{ "8-6" });
    }
}

TEST_CASE("A new fountain gets its default submodels and they follow its settings", "[dmx][fountain][submodel]") {
    using L = std::vector<std::string>;
    dmx2::Show show;
    std::unique_ptr<Model> made(show.mm.CreateDefaultModel("DmxFountain", "1"));
    auto* f = dmx2::As<DmxFountain>(made.get());
    REQUIRE(f->GetNumSubModels() == 2);
    // One pixel per nozzle, its red, green and blue together.
    CHECK(f->GetSubModel("Lights")->GetDefaultBufferWi() == 5);
    CHECK(f->GetSubModel("Lights")->GetDefaultBufferHt() == 1);
    CHECK(f->GetSubModel("Lights")->GetNodeCount() == 15);

    f->SetArrangement(DmxEmitter::Arrangement::RingCenter);
    f->SetHasValve(true);
    f->Setup();
    CHECK(Lines(f->GetSubModel("Pumps")) == L{ "1,6,11,16,21" });
    CHECK(Lines(f->GetSubModel("Center Lights")) == L{ "23", "24", "25" });
    CHECK(Lines(f->GetSubModel("Perimeter Valves")) == L{ "2,7,12,17" });

    auto warns = [f](const std::string& sub) {
        for (const auto& s : f->CheckModelSettings()) {
            if (s.find("submodel '" + sub + "'") != std::string::npos) {
                return true;
            }
        }
        return false;
    };
    // An edited one stays put; Check Sequence says when it is on the wrong kind of channel.
    dynamic_cast<SubModel*>(f->GetSubModel("Pumps"))->SetRangeLines({ "1,6" });
    f->Setup();
    CHECK_FALSE(warns("Pumps"));
    f->SetHasValve(false);
    f->Setup();
    CHECK(Lines(f->GetSubModel("Pumps")) == L{ "1,6" });
    CHECK(warns("Pumps"));
    CHECK_FALSE(warns("Lights"));

    auto* loaded = show.Add(dmx2::Dmx("DmxFountain", "EmitterHeads=\"5\" EmitterArrangement=\"2\""));
    CHECK(loaded->GetNumSubModels() == 0);
}

TEST_CASE("Effects on a fountain's Pumps and Lights submodels don't touch each other", "[dmx][fountain][submodel]") {
    auto stacked = [](const std::string& name, const std::string& lines) {
        return "<subModel name=\"" + name + "\" layout=\"horizontal\" type=\"ranges\" bufferstyle=\"Stacked Strands\" " + lines + "/>";
    };
    const std::string models = "<model name=\"F\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" EmitterHeads=\"3\">" +
                               stacked("Pumps", "line0=\"1,5,9\"") +
                               stacked("Lights", "line0=\"2,6,10\" line1=\"3,7,11\" line2=\"4,8,12\"") + "</model>";
    auto lights = RenderSubModels(models, "F", "", { { "Lights", "#FF8000" } });
    REQUIRE(lights.result.rendered);
    auto both = RenderSubModels(models, "F", "", { { "Pumps", "#404040" }, { "Lights", "#FF8000" } });
    REQUIRE(both.result.rendered);
    for (int n = 0; n < 3; ++n) {
        INFO("nozzle " << n);
        CHECK(lights.result.at(kFrame, 4 * n + 0) == 0);
        CHECK(both.result.at(kFrame, 4 * n + 0) == 0x40);
        CHECK(both.result.at(kFrame, 4 * n + 1) == 255);
        CHECK(both.result.at(kFrame, 4 * n + 2) == 128);
        CHECK(both.result.at(kFrame, 4 * n + 3) == 0);
    }
}

TEST_CASE("A fountain submodel's pumps go through the height calibration", "[dmx][fountain][submodel]") {
    auto models = [](const std::string& attrs, const std::string& line) {
        return "<model name=\"F\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" EmitterHeads=\"2\" "
               "EmitterHeightStart=\"50\" EmitterHeightMax=\"150\" " + attrs + ">" + Sub("Pumps", line) + "</model>";
    };
    auto at = [](const std::string& m, const std::string& color, int ch) {
        auto show = RenderSubModels(m, "F", "", { { "Pumps", color } });
        REQUIRE(show.result.rendered);
        return (int)show.result.at(kFrame, ch);
    };
    const std::string eight = models("", "1,5");
    CHECK(at(eight, "#FFFFFF", 0) == 150);
    CHECK(at(eight, "#FFFFFF", 4) == 150);
    CHECK(at(eight, "#000000", 0) == 0);
    CHECK(at(eight, "#333333", 0) == 70); // a fifth of the way from 50 to 150

    const std::string sixteen = models("EmitterHeight16Bit=\"1\"", "1-2,6-7");
    CHECK((at(sixteen, "#333333", 0) << 8 | at(sixteen, "#333333", 1)) == 70 * 257);

    // The DMX effect's values are the channel's own.
    renderhelp::ShowSpec spec;
    spec.models = eight;
    renderhelp::Show dmx(spec, SubModelXsq("F", "", { { "Pumps", "#FFFFFF" } }, "DMX", "E_SLIDER_DMX1=200,E_SLIDER_DMX2=30"));
    REQUIRE(dmx.result.rendered);
    CHECK(dmx.result.at(kFrame, 0) == 200);
    CHECK(dmx.result.at(kFrame, 4) == 30);
}

namespace {

std::vector<std::string> Names(const std::vector<Model::DefaultSubModel>& v) {
    std::vector<std::string> r;
    for (const auto& d : v) {
        r.push_back(d.name);
    }
    return r;
}

// 8 bit: jaw 1, pan 2, eye colour 3-5, eye brightness 6.
std::string Skull(const std::string& subs, const std::string& attrs = "HasColor=\"1\"") {
    return "<model name=\"S\" DisplayAs=\"DmxSkull\" StartChannel=\"1\" StringType=\"Single Color White\" DmxChannelCount=\"6\" Bits16=\"0\" "
           "HasJaw=\"1\" HasPan=\"1\" HasTilt=\"0\" HasNod=\"0\" HasEyeUD=\"0\" HasEyeLR=\"0\" DmxColorType=\"0\" "
           "DmxRedChannel=\"3\" DmxGreenChannel=\"4\" DmxBlueChannel=\"5\" DmxEyeBrtChannel=\"6\" " +
           attrs + "><JawServo Channel=\"1\" MinLimit=\"50\" MaxLimit=\"150\"/><PanServo Channel=\"2\" MinLimit=\"0\" MaxLimit=\"100\"/>" + subs + "</model>";
}

} // namespace

TEST_CASE("A servo submodel keeps its servos inside their limits", "[dmx][servo][submodel]") {
    auto at = [](const std::string& m, const std::string& sub, const std::string& color, int ch) {
        auto show = RenderSubModels(m, "S", "", { { sub, color } });
        REQUIRE(show.result.rendered);
        return (int)show.result.at(kFrame, ch);
    };
    const std::string head = "<model name=\"S\" DisplayAs=\"DmxServo\" StartChannel=\"1\" StringType=\"Single Color White\" ";
    const std::string eight = head + "DmxChannelCount=\"2\" NumServos=\"2\" Bits16=\"0\"><Servo1 Channel=\"1\" MinLimit=\"50\" MaxLimit=\"150\"/>"
                                     "<Servo2 Channel=\"2\" MinLimit=\"0\" MaxLimit=\"100\"/>" + Sub("Both", "1-2") + Sub("Servo 2", "2") + "</model>";
    CHECK(at(eight, "Both", "#FFFFFF", 0) == 150);
    CHECK(at(eight, "Both", "#FFFFFF", 1) == 100);
    CHECK(at(eight, "Both", "#333333", 0) == 70);
    CHECK(at(eight, "Both", "#000000", 0) == 50);
    CHECK(at(eight, "Servo 2", "#FFFFFF", 0) == 0); // the other servo isn't touched

    const std::string sixteen = head + "DmxChannelCount=\"2\" NumServos=\"1\" Bits16=\"1\"><Servo1 Channel=\"1\" MinLimit=\"1000\" MaxLimit=\"40000\"/>" +
                                Sub("Servo 1", "1-2") + "</model>";
    CHECK((at(sixteen, "Servo 1", "#FFFFFF", 0) << 8 | at(sixteen, "Servo 1", "#FFFFFF", 1)) == 40000);
    CHECK((at(sixteen, "Servo 1", "#000000", 0) << 8 | at(sixteen, "Servo 1", "#000000", 1)) == 1000);

    const std::string cylinder = head + "DmxChannelCount=\"2\" NumServos=\"1\" Bits16=\"0\"><Servo1 Channel=\"1\" Drive=\"Pneumatic Double\" RetractChannel=\"2\"/>" +
                                 Sub("Servo 1", "1-2") + "</model>";
    CHECK(at(cylinder, "Servo 1", "#A0A0A0", 0) == 255);
    CHECK(at(cylinder, "Servo 1", "#A0A0A0", 1) == 0);
    CHECK(at(cylinder, "Servo 1", "#202020", 0) == 0);
    CHECK(at(cylinder, "Servo 1", "#202020", 1) == 255);

    // The DMX effect's values are the channel's own.
    renderhelp::ShowSpec spec;
    spec.models = eight;
    renderhelp::Show dmx(spec, SubModelXsq("S", "", { { "Both", "#FFFFFF" } }, "DMX", "E_SLIDER_DMX1=200,E_SLIDER_DMX2=30"));
    REQUIRE(dmx.result.rendered);
    CHECK(dmx.result.at(kFrame, 0) == 200);
    CHECK(dmx.result.at(kFrame, 1) == 30);
}

TEST_CASE("A skull submodel moves within the limits and lights the eyes", "[dmx][skull][submodel]") {
    const std::string models = Skull(Sub("Jaw", "1") + Sub("Pan", "2") +
                                     "<subModel name=\"Eyes\" layout=\"horizontal\" type=\"ranges\" bufferstyle=\"Stacked Strands\" line0=\"3\" line1=\"4\" line2=\"5\" line3=\"6\"/>");
    auto show = RenderSubModels(models, "S", "", { { "Jaw", "#FFFFFF" }, { "Pan", "#808080" }, { "Eyes", "#402000" } });
    REQUIRE(show.result.rendered);
    CHECK(show.result.at(kFrame, 0) == 150);
    CHECK(show.result.at(kFrame, 1) == 50);
    CHECK(show.result.at(kFrame, 2) == 0x40);
    CHECK(show.result.at(kFrame, 3) == 0x20);
    CHECK(show.result.at(kFrame, 4) == 0);
    CHECK(show.result.at(kFrame, 5) == 255); // the colour already carries the level

    auto dark = RenderSubModels(models, "S", "", { { "Eyes", "#000000" } });
    REQUIRE(dark.result.rendered);
    CHECK(dark.result.at(kFrame, 0) == 0); // no effect on the jaw, nothing written
    CHECK(dark.result.at(kFrame, 5) == 0);

    renderhelp::ShowSpec spec;
    spec.models = Skull(Sub("Brt", "6"));
    renderhelp::Show dmx(spec, SubModelXsq("S", "", { { "Brt", "#FFFFFF" } }, "DMX", "E_SLIDER_DMX1=77"));
    REQUIRE(dmx.result.rendered);
    CHECK(dmx.result.at(kFrame, 5) == 77);
}

TEST_CASE("Skull, servo and bubble submodels on another part's channels are reported", "[dmx][servo][skull][bubble][submodel]") {
    dmx2::Show show;
    auto warning = [](Model* m, const std::string& sub) -> std::string {
        for (const auto& s : m->CheckModelSettings()) {
            if (s.find("submodel '" + sub + "'") != std::string::npos) {
                return s;
            }
        }
        return "";
    };
    auto has = [](const std::string& s, const std::string& what) { return s.find(what) != std::string::npos; };
    SECTION("skull") {
        auto* ok = show.Add(Skull(Sub("Jaw", "1") + Sub("Pan", "2") + Sub("Eyes", "3-6") + Sub("Everything", "1-6") + Sub("Tilt", "")));
        for (const char* n : { "Jaw", "Pan", "Eyes", "Everything", "Tilt" }) {
            INFO(n);
            CHECK(warning(ok, n) == "");
        }
        auto* bad = show.Add(Skull(Sub("Jaw", "1-2") + Sub("Eyes", "2-5") + Sub("Nod", "1")));
        CHECK(has(warning(bad, "Jaw"), "channel 2, which belongs to Pan"));
        CHECK(has(warning(bad, "Eyes"), "channel 2, which belongs to Pan"));
        CHECK(has(warning(bad, "Nod"), "channel 1, which belongs to Jaw")); // it has no nod servo
    }
    SECTION("servos") {
        auto servos = [&show](const std::string& type, const std::string& subs) {
            return show.Add("<model name=\"S\" DisplayAs=\"" + type + "\" StartChannel=\"1\" StringType=\"Single Color White\" DmxChannelCount=\"5\" NumServos=\"2\" Bits16=\"1\">"
                            "<Servo1 Channel=\"1\"/><Servo2 Channel=\"3\"/>" + subs + "</model>");
        };
        for (const char* type : { "DmxServo", "DmxServo3d" }) {
            INFO(type);
            auto* ok = servos(type, Sub("Servo 1", "1-2") + Sub("Servo 2", "3-5")); // 5 is nobody's
            CHECK(warning(ok, "Servo 1") == "");
            CHECK(warning(ok, "Servo 2") == "");
            auto* bad = servos(type, Sub("Servo 1", "1-3") + Sub("Servo 2", "5") + Sub("Servo 3", "4"));
            CHECK(has(warning(bad, "Servo 1"), "channel 3, which belongs to Servo 2"));
            CHECK(has(warning(bad, "Servo 2"), "none of the channels of Servo 2"));
            CHECK(has(warning(bad, "Servo 3"), "channel 4, which belongs to Servo 2")); // there is no third servo
        }
    }
    SECTION("bubble machine") {
        auto* m = dynamic_cast<DmxBubble*>(show.Add(dmx2::Dmx("DmxBubble", "EmitterHeads=\"2\"")));
        REQUIRE(m != nullptr);
        m->SetColorMode(DmxBubble::ColorMode::RGB);
        m->Setup();
        m->AddDefaultSubModels();
        REQUIRE(m->GetSubModel("Lights") != nullptr);
        CHECK(warning(m, "Lights") == "");
        m->SetColorMode(DmxBubble::ColorMode::None);
        m->Setup();
        CHECK(has(warning(m, "Lights"), "belongs to the bubble output"));
    }
}

TEST_CASE("Skull, servo and bubble default submodels", "[dmx][servo][skull][bubble][submodel]") {
    using L = std::vector<std::string>;
    dmx2::Show show;
    SECTION("skull: only the parts it has") {
        auto* s = show.Add(Skull(""));
        CHECK(s->GetNumSubModels() == 0); // loaded, nothing added
        const auto d = s->GetDefaultSubModels();
        CHECK(Names(d) == L{ "Eyes", "Jaw", "Pan" });
        REQUIRE(Find(d, "Eyes") != nullptr);
        CHECK(Find(d, "Eyes")->lines == L{ "3", "4", "5", "6" });
        CHECK(Find(d, "Jaw")->lines == L{ "1" });
        CHECK(Names(show.Add(Skull("", "HasColor=\"0\""))->GetDefaultSubModels()) == L{ "Jaw", "Pan" });
    }
    SECTION("new skull and servo models get theirs") {
        std::unique_ptr<Model> skull(show.mm.CreateDefaultModel("DmxSkull", "1"));
        REQUIRE(skull != nullptr);
        // It has no eye colour channels until the user sets them.
        CHECK(skull->GetSubModel("Eyes") == nullptr);
        auto* sk = dynamic_cast<DmxSkull*>(skull.get());
        REQUIRE(sk != nullptr);
        auto* rgb = dynamic_cast<DmxColorAbilityRGB*>(sk->GetColorAbility());
        REQUIRE(rgb != nullptr);
        rgb->SetRedChannel(16);
        rgb->SetGreenChannel(17);
        rgb->SetBlueChannel(18);
        sk->SetEyeBrightnessChannel(15);
        sk->Setup();
        REQUIRE(sk->GetSubModel("Eyes") != nullptr);
        CHECK(Lines(sk->GetSubModel("Eyes")) == L{ "16", "17", "18", "15" });
        REQUIRE(skull->GetSubModel("Jaw") != nullptr);
        CHECK(Lines(skull->GetSubModel("Jaw")).size() == 2); // 16 bit
        std::unique_ptr<Model> three(show.mm.CreateDefaultModel("DmxServo3Axis", "1"));
        REQUIRE(three != nullptr);
        CHECK(three->GetNumSubModels() == 3);
        REQUIRE(three->GetSubModel("Servo 2") != nullptr);
        CHECK(Lines(three->GetSubModel("Servo 2")) == L{ "3", "4" });
        std::unique_ptr<Model> one(show.mm.CreateDefaultModel("DmxServo", "1"));
        REQUIRE(one != nullptr);
        CHECK(one->GetNumSubModels() == 0);
    }
    SECTION("bubble machine: lights only, when it has them") {
        CHECK(show.Add(dmx2::Dmx("DmxBubble", "EmitterHeads=\"2\""))->GetDefaultSubModels().empty());
        auto* b = dynamic_cast<DmxBubble*>(show.Add(dmx2::Dmx("DmxBubble", "EmitterHeads=\"2\"")));
        REQUIRE(b != nullptr);
        b->SetColorMode(DmxBubble::ColorMode::RGB);
        b->Setup();
        const auto d = b->GetDefaultSubModels();
        CHECK(Names(d) == L{ "Lights" });
        REQUIRE(d.size() == 1);
        CHECK(d[0].lines.size() == 3);
    }
}
