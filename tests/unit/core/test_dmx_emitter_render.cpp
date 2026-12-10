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
    // Opted in to pixel firing, with the arm following the fire.
    const std::string xml = "<model name=\"S\" DisplayAs=\"DmxColdSpark\" StartChannel=\"1\" StringType=\"Single Color White\" EmitterHeads=\"3\" EmitterAllowPixelFire=\"1\" EmitterArmMode=\"1\"/>";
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
    // Opted in to pixel firing, with the safety following the fire.
    const std::string xml = "<model name=\"L\" DisplayAs=\"DmxFlame\" StartChannel=\"1\" StringType=\"Single Color White\" "
                            "EmitterHeads=\"2\" FlameSafetyMin=\"100\" FlameSafetyMax=\"200\" EmitterAllowPixelFire=\"1\" EmitterArmMode=\"1\"/>";
    // A dim pixel still fires an on/off flame.
    Rendered r = Render(OneEffect(xml, "L", "On", Pal("#202020"), "B_CHOICE_BufferStyle=Per Head"));
    REQUIRE(r.rendered);
    for (int k = 0; k < 2; ++k) {
        INFO("head " << k);
        CHECK(r.at(kFrame, k * 2 + 0) == 255);
        CHECK(r.at(kFrame, k * 2 + 1) == 153); // the safety on value, inside the window
    }
    const std::string var = "<model name=\"L\" DisplayAs=\"DmxFlame\" StartChannel=\"1\" StringType=\"Single Color White\" "
                            "EmitterHeads=\"1\" FlameFireMode=\"1\" FlameSafety=\"0\" EmitterAllowPixelFire=\"1\"/>";
    Rendered v = Render(OneEffect(var, "L", "On", Pal("#406080"), "B_CHOICE_BufferStyle=Per Head"));
    REQUIRE(v.rendered);
    CHECK(v.at(kFrame, 0) == 0x80); // variable: brightness is the flame height
}

namespace {
// Two single-nozzle fountains apart in the layout, then a 3-nozzle line;
// each nozzle: height, valve, R, G, B.
const std::string kGroupModels =
    "<model name=\"A\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" EmitterHeads=\"1\" FountainColor=\"1\" FountainValve=\"1\" WorldPosX=\"-200\" WorldPosY=\"0\" ScaleX=\"50\" ScaleY=\"50\"/>"
    "<model name=\"B\" DisplayAs=\"DmxFountain\" StartChannel=\"6\" StringType=\"Single Color White\" EmitterHeads=\"1\" FountainColor=\"1\" FountainValve=\"1\" WorldPosX=\"200\" WorldPosY=\"0\" ScaleX=\"50\" ScaleY=\"50\"/>"
    "<model name=\"C\" DisplayAs=\"DmxFountain\" StartChannel=\"11\" StringType=\"Single Color White\" EmitterHeads=\"3\" FountainColor=\"1\" FountainValve=\"1\" WorldPosX=\"0\" WorldPosY=\"300\" ScaleX=\"300\" ScaleY=\"50\"/>";

ShowSpec GroupEffect(const std::string& effect, const std::string& palette, const std::string& settings) {
    ShowSpec s;
    s.models = kGroupModels;
    s.groups = R"(<modelGroup name="G" models="A,B,C" layout="minimalGrid" GridSize="400"/>)";
    s.modelElements = { "G" };
    s.effects = { Eff("G", 0, effect, 0, 1000, palette, settings) };
    return s;
}
} // namespace

TEST_CASE("Pixel effects on a group drive emitter heads as Per Head does", "[dmx][emitter][render][group]") {
    // A valve fed the raw pixel level (96) would stay shut.
    for (const char* style : { "Default", "Per Preview", "Horizontal Per Model", "Vertical Per Model", "Single Line",
                               "Horizontal Stack", "Vertical Stack", "Horizontal Stack - Scaled", "Overlay - Centered",
                               "Overlay - Scaled", "Single Line Model As A Pixel", "Default Model As A Pixel",
                               "Horizontal Per Model/Strand", "Per Model Default", "Per Model Per Preview",
                               "Per Model Single Line", "Per Model Default Deep" }) {
        Rendered r = Render(GroupEffect("On", Pal("#200060"), std::string("B_CHOICE_BufferStyle=") + style));
        REQUIRE(r.rendered);
        for (int k = 0; k < 5; ++k) {
            INFO(style << " nozzle " << k);
            CHECK(r.at(kFrame, k * 5 + 0) == 96);  // height = brightest component
            CHECK(r.at(kFrame, k * 5 + 1) == 255); // valve open
            CHECK(r.at(kFrame, k * 5 + 2) == 32);
            CHECK(r.at(kFrame, k * 5 + 3) == 0);
            CHECK(r.at(kFrame, k * 5 + 4) == 96);
        }
    }
}

TEST_CASE("Flame and cold spark heads in a group fire with their safety and arm values", "[dmx][emitter][render][group]") {
    ShowSpec s;
    // Opted in to pixel firing, with the safety and arm following the fire.
    s.models = "<model name=\"L\" DisplayAs=\"DmxFlame\" StartChannel=\"1\" StringType=\"Single Color White\" EmitterHeads=\"2\" WorldPosX=\"-100\" EmitterAllowPixelFire=\"1\" EmitterArmMode=\"1\"/>"
               "<model name=\"S\" DisplayAs=\"DmxColdSpark\" StartChannel=\"5\" StringType=\"Single Color White\" EmitterHeads=\"2\" WorldPosX=\"100\" EmitterAllowPixelFire=\"1\" EmitterArmMode=\"1\"/>";
    s.groups = R"(<modelGroup name="G" models="L,S" layout="minimalGrid" GridSize="400"/>)";
    s.modelElements = { "G" };
    s.effects = { Eff("G", 0, "On", 0, 1000, Pal("#404040"), "") };
    Rendered r = Render(s);
    REQUIRE(r.rendered);
    for (int k = 0; k < 2; ++k) {
        INFO("head " << k);
        CHECK(r.at(kFrame, k * 2 + 0) == 255); // flame fire is a trigger
        CHECK(r.at(kFrame, k * 2 + 1) == 153); // safety on value
        CHECK(r.at(kFrame, 4 + k * 2 + 0) == 0x40); // spark height
        CHECK(r.at(kFrame, 4 + k * 2 + 1) == 250);  // arm on value
    }
}

TEST_CASE("Group buffers give each emitter head one slot", "[dmx][emitter][render][group]") {
    ShowSpec spec = GroupEffect("On", Pal("#FFFFFF"), "");
    Show show(spec);
    REQUIRE(show.result.loaded);
    Model* g = show.ctx->AllModels.GetModel("G");
    REQUIRE(g != nullptr);
    // Nodes in channel order: A (5), B (5), C (3 heads x 5).
    auto layout = [&](const std::string& style, int& w, int& h) {
        std::vector<NodeBaseClassPtr> nodes;
        g->InitRenderBufferNodes(style, "2D", "None", nodes, w, h, 0);
        REQUIRE(nodes.size() == 25);
        std::vector<std::pair<int, int>> heads;
        for (int head = 0; head < 5; ++head) {
            const auto& c0 = nodes[head * 5]->Coords[0];
            for (int ch = 1; ch < 5; ++ch) {
                INFO(style << " head " << head << " channel " << ch);
                CHECK(nodes[head * 5 + ch]->Coords[0].bufX == c0.bufX);
                CHECK(nodes[head * 5 + ch]->Coords[0].bufY == c0.bufY);
            }
            heads.push_back({ c0.bufX, c0.bufY });
        }
        return heads;
    };
    int w = 0, h = 0;
    auto hp = layout("Horizontal Per Model", w, h);
    CHECK(w == 3);
    CHECK(h == 3);
    CHECK(hp == std::vector<std::pair<int, int>>{ { 0, 0 }, { 1, 0 }, { 2, 0 }, { 2, 1 }, { 2, 2 } });
    auto sl = layout("Single Line", w, h);
    CHECK(w == 5);
    CHECK(h == 1);
    CHECK(sl == std::vector<std::pair<int, int>>{ { 0, 0 }, { 1, 0 }, { 2, 0 }, { 3, 0 }, { 4, 0 } });
    // Per Preview: the heads sit where they are in the layout. A is left of
    // B on the same row; C's three nozzles run left to right above them.
    auto pp = layout("Per Preview", w, h);
    INFO("A " << pp[0].first << "," << pp[0].second << " B " << pp[1].first << "," << pp[1].second);
    CHECK(pp[0].first < pp[1].first);
    CHECK(pp[0].second == pp[1].second);
    CHECK(pp[2].first < pp[3].first);
    CHECK(pp[3].first < pp[4].first);
    CHECK(pp[2].second > pp[0].second);
    CHECK(pp[2].second == pp[4].second);
}

TEST_CASE("Per Head writes heights through the model's calibration", "[dmx][emitter][render][calibration]") {
    const std::string xml = "<model name=\"F\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" "
                            "EmitterHeads=\"1\" FountainColor=\"0\" EmitterHeightStart=\"40\" EmitterHeightMax=\"200\"/>";
    ShowSpec spec = OneEffect(xml, "F", "On", Pal("#808080"), "B_CHOICE_BufferStyle=Per Head");
    spec.durationMs = 1500;
    Rendered r = Render(spec);
    REQUIRE(r.rendered);
    CHECK(r.at(kFrame, 0) == 120);
    CHECK(r.at(r.frames - 1, 0) == 0); // off after the effect

    const std::string wide = "<model name=\"F\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" "
                             "EmitterHeads=\"1\" FountainColor=\"0\" EmitterHeight16Bit=\"1\" EmitterHeightStart=\"40\" EmitterHeightMax=\"200\"/>";
    Rendered w = Render(OneEffect(wide, "F", "On", Pal("#FFFFFF"), "B_CHOICE_BufferStyle=Per Head"));
    REQUIRE(w.rendered);
    CHECK(w.at(kFrame, 0) == 200); // 200 * 257 = 0xC8C8
    CHECK(w.at(kFrame, 1) == 200);

    // The DMX effect still writes raw values.
    Rendered d = Render(OneEffect(xml, "F", "DMX", Pal("#FFFFFF"), "E_SLIDER_DMX1=255"));
    REQUIRE(d.rendered);
    CHECK(d.at(kFrame, 0) == 255);
}
