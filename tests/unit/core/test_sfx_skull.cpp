// The SFX effect on a DMX Skull: one head, whose level opens the jaw.

#include <algorithm>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "test_render_common.h"

#include "models/DMX/DmxSkull.h"
#include "models/Model.h"
#include "models/SfxHead.h"

using namespace renderhelp;

namespace {

// Channels: 1 pan, 2 tilt, 3 nod, 4 jaw, 5 eye up/down, 6 eye left/right,
// 7 eye brightness, 8-10 eye red, green, blue. The jaw moves 50..200.
std::string Skull(const std::string& name = "S", int start = 1, const std::string& attrs = "HasJaw=\"1\" HasPan=\"1\" HasTilt=\"1\" HasNod=\"1\" HasEyeUD=\"1\" HasEyeLR=\"1\" HasColor=\"1\"") {
    return "<model name=\"" + name + "\" DisplayAs=\"DmxSkull\" StartChannel=\"" + std::to_string(start) +
           "\" StringType=\"Single Color White\" DmxChannelCount=\"10\" Bits16=\"0\" " + attrs +
           " DmxEyeBrtChannel=\"7\" DmxRedChannel=\"8\" DmxGreenChannel=\"9\" DmxBlueChannel=\"10\">"
           "<PanServo Channel=\"1\" MinLimit=\"20\" MaxLimit=\"220\"/><TiltServo Channel=\"2\" MinLimit=\"40\" MaxLimit=\"240\"/>"
           "<NodServo Channel=\"3\" MinLimit=\"100\" MaxLimit=\"200\"/><JawServo Channel=\"4\" MinLimit=\"50\" MaxLimit=\"200\"/>"
           "<EyeUpDownServo Channel=\"5\" MinLimit=\"60\" MaxLimit=\"160\"/><EyeLeftRightServo Channel=\"6\" MinLimit=\"0\" MaxLimit=\"250\"/></model>";
}

ShowSpec Sfx(const std::string& models, const std::string& model, const std::string& settings) {
    ShowSpec s;
    s.models = models;
    s.modelElements = { model };
    s.effects = { Eff(model, 0, "SFX", 0, 1000, Pal("#FF0000"), settings) };
    return s;
}

} // namespace

TEST_CASE("SFX opens a skull's jaw to the level and rests its other servos", "[sfx][effect][skull]") {
    Rendered full = Render(Sfx(Skull(), "S", "E_CHOICE_SFX_Pattern=Steady"));
    REQUIRE(full.rendered);
    CHECK(full.at(10, 3) == 200); // the jaw at its max limit
    CHECK(full.at(10, 0) == 120); // pan, tilt, nod and the eyes at the middle of theirs
    CHECK(full.at(10, 1) == 140);
    CHECK(full.at(10, 2) == 150);
    CHECK(full.at(10, 4) == 110);
    CHECK(full.at(10, 5) == 125);
    // The eyes: the palette's colour, at full brightness.
    CHECK(full.at(10, 6) == 255);
    CHECK(full.at(10, 7) == 255);
    CHECK(full.at(10, 8) == 0);
    CHECK(full.at(10, 9) == 0);

    Rendered half = Render(Sfx(Skull(), "S", "E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_MaxLevel=50"));
    REQUIRE(half.rendered);
    CHECK(half.at(10, 3) == 125);

    // Pan and tilt follow the aim.
    Rendered aimed = Render(Sfx(Skull(), "S", "E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Aim=Circle,E_SLIDER_SFX_AimRange=100"));
    REQUIRE(aimed.rendered);
    int lo = 255;
    int hi = 0;
    for (int f = 0; f < 20; ++f) {
        lo = std::min<int>(lo, aimed.at(f, 0));
        hi = std::max<int>(hi, aimed.at(f, 0));
    }
    CHECK(lo < 40);
    CHECK(hi > 200);
    CHECK(aimed.at(10, 3) == 200);
}

TEST_CASE("A skull is one SFX head, led by the first of jaw, nod, tilt and pan it has", "[sfx][skull]") {
    ShowSpec s;
    s.models = Skull() + Skull("N", 20, "HasJaw=\"0\" HasPan=\"1\" HasTilt=\"1\" HasNod=\"1\" HasEyeUD=\"0\" HasEyeLR=\"0\" HasColor=\"0\"") +
               Skull("T", 40, "HasJaw=\"0\" HasPan=\"1\" HasTilt=\"1\" HasNod=\"0\" HasEyeUD=\"0\" HasEyeLR=\"0\" HasColor=\"0\"") +
               Skull("E", 60, "HasJaw=\"0\" HasPan=\"0\" HasTilt=\"0\" HasNod=\"0\" HasEyeUD=\"1\" HasEyeLR=\"1\" HasColor=\"1\"");
    s.modelElements = { "N" };
    s.effects = { Eff("N", 0, "SFX", 0, 1000, Pal("#FF0000"), "E_CHOICE_SFX_Pattern=Steady") };
    Show show(s);
    REQUIRE(show.result.rendered);
    Model* jaw = show.ctx->AllModels.GetModel("S");
    Model* nod = show.ctx->AllModels.GetModel("N");
    Model* tilt = show.ctx->AllModels.GetModel("T");
    Model* eyes = show.ctx->AllModels.GetModel("E");
    REQUIRE(jaw != nullptr);
    REQUIRE(nod != nullptr);
    REQUIRE(tilt != nullptr);
    REQUIRE(eyes != nullptr);
    CHECK(jaw->GetSfxHeadCount() == 1);
    CHECK(jaw->GetSfxHeadInfo(0).variable);
    CHECK(jaw->GetSfxHeadInfo(0).hasPan);
    CHECK(jaw->GetSfxHeadInfo(0).hasTilt);
    CHECK(jaw->GetSfxHeadInfo(0).hasLights);
    CHECK_FALSE(jaw->GetSfxHeadInfo(0).fire);
    CHECK(nod->GetSfxHeadCount() == 1);
    CHECK_FALSE(nod->GetSfxHeadInfo(0).hasLights);
    // Tilt leads, so it is no longer an aim.
    CHECK(tilt->GetSfxHeadCount() == 1);
    CHECK_FALSE(tilt->GetSfxHeadInfo(0).hasTilt);
    CHECK(tilt->GetSfxHeadInfo(0).hasPan);
    // Only eyes: nothing to lead.
    CHECK(eyes->GetSfxHeadCount() == 0);
    // The nod leads on N (channels from 20): the nod at its max, no jaw sent.
    CHECK(show.result.at(10, 19 + 2) == 200);
    CHECK(show.result.at(10, 19 + 3) == 0);
    CHECK(show.result.at(10, 19 + 4) == 0);
}

TEST_CASE("SFX runs a wave across a group of skulls", "[sfx][effect][skull]") {
    ShowSpec s;
    s.models = Skull("A", 1) + Skull("B", 11) + Skull("C", 21);
    s.groups = R"(<modelGroup name="G" models="A,B,C" layout="minimalGrid" GridSize="400"/>)";
    s.modelElements = { "G" };
    s.effects = { Eff("G", 0, "SFX", 0, 1000, Pal("#FF0000"), "E_CHOICE_SFX_Pattern=Chase,E_TEXTCTRL_SFX_Cycles=1.0,E_SLIDER_SFX_Overlap=0") };
    Rendered r = Render(s);
    REQUIRE(r.rendered);
    // Each skull's jaw opens in its third of the second, and is shut (its
    // min limit) in the others.
    for (int k = 0; k < 3; ++k) {
        INFO("skull " << k);
        const int mid = k == 0 ? 3 : k == 1 ? 10 : 16;
        CHECK(r.at(mid, k * 10 + 3) > 150);
        CHECK(r.at(mid, ((k + 1) % 3) * 10 + 3) == 50);
        // Pan rests in the middle throughout.
        CHECK(r.at(mid, k * 10) == 120);
    }
}

TEST_CASE("SFX lights an RGBW skull's eyes through its white channel", "[sfx][effect][skull]") {
    // White on channel 11: a white palette lights it, not red, green and blue.
    const std::string rgbw = "<model name=\"S\" DisplayAs=\"DmxSkull\" StartChannel=\"1\" StringType=\"Single Color White\" DmxChannelCount=\"11\" Bits16=\"0\" "
                             "HasJaw=\"1\" HasColor=\"1\" DmxEyeBrtChannel=\"7\" DmxRedChannel=\"8\" DmxGreenChannel=\"9\" DmxBlueChannel=\"10\" DmxWhiteChannel=\"11\">"
                             "<JawServo Channel=\"4\" MinLimit=\"50\" MaxLimit=\"200\"/></model>";
    ShowSpec s = Sfx(rgbw, "S", "E_CHOICE_SFX_Pattern=Steady");
    s.effects[0].palette = Pal("#FFFFFF");
    Rendered r = Render(s);
    REQUIRE(r.rendered);
    CHECK(r.at(5, 6) == 255);
    CHECK(r.at(5, 10) == 255);
    CHECK(r.at(5, 7) == 0);
    // A colour still goes out on red, green and blue.
    ShowSpec red = Sfx(rgbw, "S", "E_CHOICE_SFX_Pattern=Steady");
    Rendered rr = Render(red);
    REQUIRE(rr.rendered);
    CHECK(rr.at(5, 7) == 255);
    CHECK(rr.at(5, 8) == 0);
}
