// Pixel effects driving servo and pneumatic props through the "Per Servo"
// buffer style and through model groups, rendered end to end.

#include <string>

#include <catch2/catch_test_macros.hpp>

#include "test_render_common.h"

using namespace renderhelp;

namespace {

constexpr int kFrame = 10;

// Three one-servo props: a proportional servo (ch 1), a single-acting
// cylinder (ch 2) and a double-acting one (extend ch 3, retract ch 4).
const char* kProps =
    "<model name=\"Arm\" DisplayAs=\"DmxServo\" StartChannel=\"1\" StringType=\"Single Color White\" DmxChannelCount=\"1\" NumServos=\"1\" Bits16=\"0\" WorldPosX=\"-200\">"
    "<Servo1 Channel=\"1\" MinLimit=\"0\" MaxLimit=\"255\"/></model>"
    "<model name=\"PopA\" DisplayAs=\"DmxServo\" StartChannel=\"2\" StringType=\"Single Color White\" DmxChannelCount=\"1\" NumServos=\"1\" Bits16=\"0\" WorldPosX=\"0\">"
    "<Servo1 Channel=\"1\" Drive=\"Pneumatic\"/></model>"
    "<model name=\"PopB\" DisplayAs=\"DmxServo3d\" StartChannel=\"3\" StringType=\"Single Color White\" DmxChannelCount=\"2\" NumServos=\"1\" Bits16=\"0\" WorldPosX=\"200\">"
    "<Servo1 Channel=\"1\" Drive=\"Pneumatic Double\" RetractChannel=\"2\"/></model>";

ShowSpec GroupEffect(const std::string& effect, const std::string& palette, const std::string& settings) {
    ShowSpec s;
    s.models = kProps;
    s.groups = R"(<modelGroup name="G" models="Arm,PopA,PopB" layout="minimalGrid" GridSize="400"/>)";
    s.modelElements = { "G" };
    s.effects = { Eff("G", 0, effect, 0, 1000, palette, settings) };
    return s;
}

} // namespace

TEST_CASE("A colour on a Per Servo buffer positions every servo", "[dmx][servo][render]") {
    ShowSpec s;
    s.models = "<model name=\"S\" DisplayAs=\"DmxServo\" StartChannel=\"1\" StringType=\"Single Color White\" DmxChannelCount=\"2\" "
               "NumServos=\"2\" Bits16=\"0\"><Servo1 Channel=\"1\" MinLimit=\"10\" MaxLimit=\"250\"/><Servo2 Channel=\"2\" MinLimit=\"0\" MaxLimit=\"100\"/></model>";
    s.modelElements = { "S" };
    s.effects = { Eff("S", 0, "On", 0, 1000, Pal("#808080"), "B_CHOICE_BufferStyle=Per Servo") };
    Rendered r = Render(s);
    REQUIRE(r.rendered);
    CHECK(r.at(kFrame, 0) == 130); // 10 + 240 * 128 / 255
    CHECK(r.at(kFrame, 1) == 50);  // 100 * 128 / 255
}

TEST_CASE("Pixel effects on a group drive servos and cylinders one slot each", "[dmx][servo][render][group]") {
    // Raw pixel levels would leave the cylinders' valves at 160 / 0.
    for (const char* style : { "Default", "Per Preview", "Horizontal Per Model", "Vertical Per Model", "Single Line",
                               "Horizontal Stack", "Overlay - Scaled", "Horizontal Per Model/Strand", "Per Model Default",
                               "Per Model Per Preview", "Per Model Single Line", "Per Model Default Deep" }) {
        Rendered r = Render(GroupEffect("On", Pal("#A0A0A0"), std::string("B_CHOICE_BufferStyle=") + style));
        REQUIRE(r.rendered);
        INFO(style);
        CHECK(r.at(kFrame, 0) == 160); // servo position = brightness
        CHECK(r.at(kFrame, 1) == 255); // cylinder out
        CHECK(r.at(kFrame, 2) == 255); // extend valve
        CHECK(r.at(kFrame, 3) == 0);   // retract valve
    }
    Rendered dark = Render(GroupEffect("On", Pal("#202020"), "B_CHOICE_BufferStyle=Default"));
    REQUIRE(dark.rendered);
    CHECK(dark.at(kFrame, 0) == 32);
    CHECK(dark.at(kFrame, 1) == 0);
    CHECK(dark.at(kFrame, 2) == 0);
    CHECK(dark.at(kFrame, 3) == 255);
}

TEST_CASE("A spatial effect on a group moves each prop on its own", "[dmx][servo][render][group]") {
    // A bar sweeping across the three slots: at some frame the props differ.
    Rendered r = Render(GroupEffect("Bars", Pal("#FFFFFF", "#000000"),
                                    "E_CHOICE_Bars_Direction=Left,E_SLIDER_Bars_BarCount=1,B_CHOICE_BufferStyle=Horizontal Per Model"));
    REQUIRE(r.rendered);
    bool differ = false;
    for (unsigned int f = 0; f < 20; ++f) {
        const bool armUp = r.at(f, 0) >= 128;
        const bool aOut = r.at(f, 1) == 255;
        const bool bOut = r.at(f, 2) == 255;
        CHECK(r.at(f, 3) == (bOut ? 0 : 255));
        if (armUp != aOut || aOut != bOut) {
            differ = true;
        }
    }
    CHECK(differ);
}
