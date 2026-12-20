// Submodels of DMX models: each channel takes the part of a pixel's colour its
// job calls for, and the default submodels a light bar makes for its White,
// Amber, UV and Strobe cells, kept in step with the cells.

#include <memory>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "models/DMX/DmxLightBar.h"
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
std::string SubModelXsq(const std::string& model, const std::string& modelEffect,
                        const std::vector<std::pair<std::string, std::string>>& subEffects) {
    std::vector<std::string> pals;
    auto pal = [&pals](const std::string& c) {
        pals.push_back(renderhelp::Pal(c));
        return std::to_string(pals.size() - 1);
    };
    auto eff = [&pal](const std::string& color) {
        return "<Effect ref=\"0\" name=\"On\" startTime=\"0\" endTime=\"1000\" palette=\"" + pal(color) + "\"/>";
    };
    std::string body = "<Element type=\"model\" name=\"" + model + "\"><EffectLayer>" + (modelEffect.empty() ? "" : eff(modelEffect)) + "</EffectLayer>";
    for (const auto& [sub, color] : subEffects) {
        body += "<SubModelEffectLayer name=\"" + sub + "\">" + eff(color) + "</SubModelEffectLayer>";
    }
    body += "</Element>";
    std::string out = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xsequence BaseChannel=\"0\" ChanCtrlBasic=\"0\" ChanCtrlColor=\"0\" FixedPointTiming=\"1\" ModelBlending=\"true\">"
                      "<head><version>2024.01</version><mediaFile></mediaFile><sequenceTiming>50 ms</sequenceTiming><sequenceType>Animation</sequenceType><sequenceDuration>1.000</sequenceDuration></head>"
                      "<DisplayElements><Element collapsed=\"0\" type=\"model\" name=\"" + model + "\" visible=\"1\"/></DisplayElements>"
                      "<EffectDB><Effect></Effect></EffectDB><ColorPalettes>";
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
