/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "test_render_common.h"

using namespace renderhelp;

// An SFX effect on an upper layer writes the same channels as on the first
// layer: the layers' nodes have to line up, whatever style the first has.

namespace {

struct Kind {
    const char* what;
    std::string model; // named M, from channel 1
    int channels;
};

std::vector<Kind> Kinds() {
    return {
        { "servos on channels 3 and 5 of 6",
          "<model name=\"M\" DisplayAs=\"DmxServo\" StartChannel=\"1\" StringType=\"Single Color White\" DmxChannelCount=\"6\" NumServos=\"2\" Bits16=\"0\">"
          "<Servo1 Channel=\"3\" MinLimit=\"20\" MaxLimit=\"220\"/><Servo2 Channel=\"5\" MinLimit=\"40\" MaxLimit=\"200\"/></model>",
          6 },
        { "light bar",
          "<model name=\"M\" DisplayAs=\"DmxLightBar\" StartChannel=\"1\" StringType=\"Single Color White\" LightBarColumns=\"4\" LightBarCellChannels=\"RGB\"/>",
          12 },
        { "skull",
          "<model name=\"M\" DisplayAs=\"DmxSkull\" StartChannel=\"1\" StringType=\"Single Color White\" DmxChannelCount=\"10\" Bits16=\"0\" "
          "HasJaw=\"1\" HasPan=\"1\" HasTilt=\"1\" HasNod=\"1\" HasEyeUD=\"1\" HasEyeLR=\"1\" HasColor=\"1\" "
          "DmxEyeBrtChannel=\"7\" DmxRedChannel=\"8\" DmxGreenChannel=\"9\" DmxBlueChannel=\"10\">"
          "<PanServo Channel=\"1\" MinLimit=\"20\" MaxLimit=\"220\"/><TiltServo Channel=\"2\" MinLimit=\"40\" MaxLimit=\"240\"/>"
          "<NodServo Channel=\"3\" MinLimit=\"100\" MaxLimit=\"200\"/><JawServo Channel=\"4\" MinLimit=\"50\" MaxLimit=\"200\"/>"
          "<EyeUpDownServo Channel=\"5\" MinLimit=\"60\" MaxLimit=\"160\"/><EyeLeftRightServo Channel=\"6\" MinLimit=\"0\" MaxLimit=\"250\"/></model>",
          10 },
        { "fountain with lights",
          "<model name=\"M\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" EmitterHeads=\"3\" FountainColor=\"1\" EmitterResponse=\"0\"/>",
          12 },
        { "aimed fountain with a height curve",
          "<model name=\"M\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" EmitterHeads=\"2\" FountainColor=\"0\" "
          "EmitterResponse=\"0\" EmitterPanChannel=\"1\" EmitterTiltChannel=\"1\" EmitterHeightGamma=\"2\"/>",
          6 },
        { "flame with a safety channel",
          "<model name=\"M\" DisplayAs=\"DmxFlame\" StartChannel=\"1\" StringType=\"Single Color White\" EmitterHeads=\"2\" EmitterResponse=\"0\"/>",
          4 },
    };
}

const std::string kWave = "E_CHOICE_SFX_Pattern=Wave,E_TEXTCTRL_SFX_Cycles=1.0,E_SLIDER_SFX_MaxLevel=80,E_CHOICE_SFX_Lights=Follow Level,"
                          "E_CHOICE_SFX_Aim=Sweep,E_SLIDER_SFX_AimRange=60";

void CheckSame(const Kind& k, const ShowSpec& first, const ShowSpec& upper) {
    Rendered a = Render(first);
    Rendered b = Render(upper);
    REQUIRE(a.rendered);
    REQUIRE(b.rendered);
    bool any = false;
    for (const int f : { 3, 8, 13, 18 }) {
        for (int ch = 0; ch < k.channels; ++ch) {
            INFO(k.what << " frame " << f << " channel " << ch + 1);
            CHECK((int)b.at(f, ch) == (int)a.at(f, ch));
            any = any || a.at(f, ch) != 0;
        }
    }
    CHECK(any);
}

} // namespace

TEST_CASE("SFX on a model's upper layer writes what it writes on the first", "[sfx][effect][layers]") {
    for (const Kind& k : Kinds()) {
        ShowSpec first;
        first.models = k.model;
        first.modelElements = { "M" };
        first.effects = { Eff("M", 0, "SFX", 0, 1000, Pal("#FF0000", "#0000FF"), kWave) };
        ShowSpec upper = first;
        upper.effects = { Eff("M", 0, "On", 1000, 2000, Pal("#00FF00")), Eff("M", 1, "SFX", 0, 1000, Pal("#FF0000", "#0000FF"), kWave) };
        CheckSame(k, first, upper);
        first.modelBlending = upper.modelBlending = false;
        CheckSame(k, first, upper);
    }
}

TEST_CASE("A colour effect over an SFX layer writes what it writes alone", "[sfx][effect][layers]") {
    for (const Kind& k : Kinds()) {
        ShowSpec first;
        first.models = k.model + SingleLine("L", 101, 5);
        first.groups = R"(<modelGroup name="G" models="M,L" layout="minimalGrid" GridSize="400"/>)";
        first.modelElements = { "G" };
        first.durationMs = 2000;
        first.effects = { Eff("G", 0, "On", 0, 1000, Pal("#FF8040")) };
        ShowSpec upper = first;
        upper.effects = { Eff("G", 0, "SFX", 1000, 2000, Pal("#FF0000"), kWave), Eff("G", 1, "On", 0, 1000, Pal("#FF8040")) };
        Rendered a = Render(first);
        Rendered b = Render(upper);
        REQUIRE(a.rendered);
        REQUIRE(b.rendered);
        for (int ch = 0; ch < k.channels; ++ch) {
            INFO(k.what << " channel " << ch + 1);
            CHECK((int)b.at(8, ch) == (int)a.at(8, ch));
        }
    }
}

TEST_CASE("SFX on a group's upper layer writes what it writes on the first", "[sfx][effect][layers]") {
    for (const Kind& k : Kinds()) {
        ShowSpec first;
        first.models = k.model + SingleLine("L", 101, 5);
        first.groups = R"(<modelGroup name="G" models="M,L" layout="minimalGrid" GridSize="400"/>)";
        first.modelElements = { "G" };
        first.effects = { Eff("G", 0, "SFX", 0, 1000, Pal("#FF0000", "#0000FF"), kWave) };
        ShowSpec upper = first;
        upper.effects = { Eff("G", 0, "On", 1000, 2000, Pal("#00FF00")), Eff("G", 1, "SFX", 0, 1000, Pal("#FF0000", "#0000FF"), kWave) };
        CheckSame(k, first, upper);
        first.modelBlending = upper.modelBlending = false;
        CheckSame(k, first, upper);
    }
}
