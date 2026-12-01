// Pixel effects driving DMX emitter heads through the "Per Head" buffer style,
// rendered end to end through the real render engine.

#include <algorithm>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "models/DMX/DmxColdSpark.h"
#include "models/DMX/DmxEmitter.h"
#include "models/DMX/DmxFountain.h"
#include "test_render_common.h"

using namespace renderhelp;

namespace {

// 4 nozzles, per nozzle: height, [valve], R, G, B.
std::string FountainXml(bool valve, bool sixteenBit = false) {
    return std::string("<model name=\"F\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" "
                       "EmitterHeads=\"4\" FountainColor=\"1\" FountainValve=\"") +
           (valve ? "1" : "0") + "\" EmitterHeight16Bit=\"" + (sixteenBit ? "1" : "0") + "\"/>";
}

ShowSpec OneEffect(const std::string& models, const std::string& model, const std::string& effect,
                   const std::string& palette, const std::string& settings) {
    ShowSpec s;
    s.models = models;
    s.modelElements = { model };
    s.effects = { Eff(model, 0, effect, 0, 1000, palette, settings) };
    return s;
}

constexpr int kFrame = 10; // well inside the 1 s effect

} // namespace

TEST_CASE("Emitters offer the Per Head buffer style", "[dmx][emitter][render]") {
    ShowSpec s = OneEffect(FountainXml(false), "F", "On", Pal("#FF0000"), "");
    Show show(s);
    REQUIRE(show.result.loaded);
    Model* m = show.ctx->AllModels.GetModel("F");
    REQUIRE(m != nullptr);
    const auto& styles = m->GetBufferStyles();
    CHECK(std::find(styles.begin(), styles.end(), DmxEmitter::PER_HEAD_BUFFER_STYLE) != styles.end());
    CHECK(m->AdjustBufferStyle("Per Head") == "Per Head");
    int w = 0, h = 0;
    m->GetBufferSize("Per Head", "2D", "None", w, h, 0);
    CHECK(w == 4);
    CHECK(h == 1);
    m->GetBufferSize("Default", "2D", "None", w, h, 0);
    CHECK(w == 16);
}

TEST_CASE("A colour on a Per Head buffer sets every nozzle's height and lights", "[dmx][emitter][render]") {
    Rendered r = Render(OneEffect(FountainXml(false), "F", "On", Pal("#FF0000"), "B_CHOICE_BufferStyle=Per Head"));
    REQUIRE(r.rendered);
    REQUIRE(r.channels >= 16);
    for (int k = 0; k < 4; ++k) {
        INFO("nozzle " << k);
        CHECK(r.at(kFrame, k * 4 + 0) == 255); // height = brightness
        CHECK(r.at(kFrame, k * 4 + 1) == 255); // red
        CHECK(r.at(kFrame, k * 4 + 2) == 0);   // green
        CHECK(r.at(kFrame, k * 4 + 3) == 0);   // blue
    }
}

TEST_CASE("Pixel effects on the Default buffer still leave the heads alone", "[dmx][emitter][render]") {
    // The DMX-style buffer only routes the first pixel through a colour
    // ability, which emitters do not have.
    Rendered r = Render(OneEffect(FountainXml(false), "F", "On", Pal("#FF0000"), "B_CHOICE_BufferStyle=Default"));
    REQUIRE(r.rendered);
    for (int c = 0; c < 16; ++c) {
        INFO("channel " << c);
        CHECK(r.at(kFrame, c) == 0);
    }
}

TEST_CASE("A dim pixel gives a low jet with the valve fully open", "[dmx][emitter][render]") {
    Rendered r = Render(OneEffect(FountainXml(true), "F", "On", Pal("#000064"), "B_CHOICE_BufferStyle=Per Head"));
    REQUIRE(r.rendered);
    for (int k = 0; k < 4; ++k) {
        INFO("nozzle " << k);
        CHECK(r.at(kFrame, k * 5 + 0) == 100); // height
        CHECK(r.at(kFrame, k * 5 + 1) == 255); // valve open while lit
        CHECK(r.at(kFrame, k * 5 + 2) == 0);
        CHECK(r.at(kFrame, k * 5 + 3) == 0);
        CHECK(r.at(kFrame, k * 5 + 4) == 100); // blue
    }
}

TEST_CASE("Full brightness is full 16 bit height", "[dmx][emitter][render]") {
    Rendered r = Render(OneEffect(FountainXml(false, true), "F", "On", Pal("#00FF00"), "B_CHOICE_BufferStyle=Per Head"));
    REQUIRE(r.rendered);
    CHECK(r.at(kFrame, 0) == 255); // coarse
    CHECK(r.at(kFrame, 1) == 255); // fine
    CHECK(r.at(kFrame, 3) == 255); // green
}

TEST_CASE("A spatial effect gives each nozzle its own pixel", "[dmx][emitter][render]") {
    // Two-colour bars moving sideways: some nozzles red, some dark, and each
    // nozzle's height always matches its own red channel.
    Rendered r = Render(OneEffect(FountainXml(false), "F", "Bars", Pal("#FF0000", "#000000"),
                                  "E_CHOICE_Bars_Direction=Left,E_SLIDER_Bars_BarCount=1,B_CHOICE_BufferStyle=Per Head"));
    REQUIRE(r.rendered);
    bool sawDifferent = false;
    for (unsigned int f = 0; f < 20; ++f) {
        int minH = 255, maxH = 0;
        for (int k = 0; k < 4; ++k) {
            INFO("frame " << f << " nozzle " << k);
            int hgt = r.at(f, k * 4);
            CHECK(hgt == r.at(f, k * 4 + 1));
            CHECK(r.at(f, k * 4 + 2) == 0);
            minH = std::min(minH, hgt);
            maxH = std::max(maxH, hgt);
        }
        if (maxH - minH > 100) {
            sawDifferent = true;
        }
    }
    CHECK(sawDifferent);
}

TEST_CASE("The DMX effect still sets raw channel values", "[dmx][emitter][render]") {
    // Grey values pass through every channel role unchanged, including a valve
    // level below the open threshold.
    Rendered r = Render(OneEffect(FountainXml(true), "F", "DMX", Pal("#FFFFFF"),
                                  "E_SLIDER_DMX1=200,E_SLIDER_DMX2=50,E_SLIDER_DMX3=17,E_SLIDER_DMX4=0,E_SLIDER_DMX5=255,"
                                  "E_SLIDER_DMX6=1,E_SLIDER_DMX7=129"));
    REQUIRE(r.rendered);
    CHECK(r.at(kFrame, 0) == 200);
    CHECK(r.at(kFrame, 1) == 50);
    CHECK(r.at(kFrame, 2) == 17);
    CHECK(r.at(kFrame, 3) == 0);
    CHECK(r.at(kFrame, 4) == 255);
    CHECK(r.at(kFrame, 5) == 1);
    CHECK(r.at(kFrame, 6) == 129);
}

TEST_CASE("A colour on a Per Head buffer fires the cold spark heads", "[dmx][coldspark][render]") {
    const std::string xml = "<model name=\"S\" DisplayAs=\"DmxColdSpark\" StartChannel=\"1\" StringType=\"Single Color White\" EmitterHeads=\"3\"/>";
    ShowSpec spec = OneEffect(xml, "S", "On", Pal("#806040"), "B_CHOICE_BufferStyle=Per Head");
    spec.durationMs = 1500;
    Rendered r = Render(spec);
    REQUIRE(r.rendered);
    for (int k = 0; k < 3; ++k) {
        INFO("head " << k);
        CHECK(r.at(kFrame, k * 2 + 0) == 0x80); // height = brightest component
        CHECK(r.at(kFrame, k * 2 + 1) == 250);  // armed (the default arm on value) while lit
    }
    // After the effect ends the heads are off and disarmed.
    CHECK(r.at(r.frames - 1, 0) == 0);
    CHECK(r.at(r.frames - 1, 1) == 0);
}

TEST_CASE("Per Head holds pan and tilt at the fixed aim; the DMX effect moves them", "[dmx][emitter][render][aim]") {
    const std::string xml = "<model name=\"F\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" "
                            "EmitterHeads=\"2\" FountainColor=\"0\" EmitterPanChannel=\"1\" EmitterTiltChannel=\"1\"/>";
    // Per head: height, pan, tilt.
    Rendered r = Render(OneEffect(xml, "F", "On", Pal("#FF0000"), "B_CHOICE_BufferStyle=Per Head"));
    REQUIRE(r.rendered);
    for (int k = 0; k < 2; ++k) {
        INFO("nozzle " << k);
        CHECK(r.at(kFrame, k * 3 + 0) == 255);
        CHECK(r.at(kFrame, k * 3 + 1) == 128);
        CHECK(r.at(kFrame, k * 3 + 2) == 128);
    }
    Rendered d = Render(OneEffect(xml, "F", "DMX", Pal("#FFFFFF"), "E_SLIDER_DMX1=255,E_SLIDER_DMX2=3,E_SLIDER_DMX3=250"));
    REQUIRE(d.rendered);
    CHECK(d.at(kFrame, 0) == 255);
    CHECK(d.at(kFrame, 1) == 3);
    CHECK(d.at(kFrame, 2) == 250);
}

TEST_CASE("Per Head fires flames with a safety value inside the window", "[dmx][flame][render]") {
    const std::string xml = "<model name=\"L\" DisplayAs=\"DmxFlame\" StartChannel=\"1\" StringType=\"Single Color White\" "
                            "EmitterHeads=\"2\" FlameSafetyMin=\"100\" FlameSafetyMax=\"200\"/>";
    // A dim pixel still fires an on/off flame.
    Rendered r = Render(OneEffect(xml, "L", "On", Pal("#202020"), "B_CHOICE_BufferStyle=Per Head"));
    REQUIRE(r.rendered);
    for (int k = 0; k < 2; ++k) {
        INFO("head " << k);
        CHECK(r.at(kFrame, k * 2 + 0) == 255);
        CHECK(r.at(kFrame, k * 2 + 1) == 153); // the safety on value, inside the window
    }
    const std::string var = "<model name=\"L\" DisplayAs=\"DmxFlame\" StartChannel=\"1\" StringType=\"Single Color White\" "
                            "EmitterHeads=\"1\" FlameFireMode=\"1\" FlameSafety=\"0\"/>";
    Rendered v = Render(OneEffect(var, "L", "On", Pal("#406080"), "B_CHOICE_BufferStyle=Per Head"));
    REQUIRE(v.rendered);
    CHECK(v.at(kFrame, 0) == 0x80); // variable: brightness is the flame height
}
