// With "Allow Pixel Effects To Fire" off, only the DMX and SFX effects may
// raise a fire or arm channel of a flame, spark or CO2 machine, whatever the
// buffer style, row, layer, mix or transition.

#include <algorithm>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "test_gpu_common.h"
#include "test_render_common.h"

using renderhelp::Eff;
using renderhelp::Pal;
using renderhelp::Rendered;
using renderhelp::ShowSpec;

namespace {

constexpr int kFrame = 10; // 500 ms, inside a 0-1000 ms effect
const std::string kWhite = Pal("#FFFFFF");
const std::string kAllow = "EmitterAllowPixelFire=\"1\" ";
// The arm is left to the effects, so a rendered arm value isn't the held one.
const std::string kFreeArm = "EmitterArmMode=\"2\" ";

std::string Mdl(const std::string& name, const std::string& type, int start, const std::string& attrs, const std::string& children = "") {
    return "<model name=\"" + name + "\" DisplayAs=\"" + type + "\" StartChannel=\"" + std::to_string(start) +
           "\" StringType=\"Single Color White\" " + attrs + ">" + children + "</model>";
}

// Fire, safety, fire, safety on channels 1-4.
std::string Flame(const std::string& attrs = "", const std::string& children = "") {
    return Mdl("L", "DmxFlame", 1, "EmitterHeads=\"2\" " + kFreeArm + attrs, children);
}

std::string DmxSliders(int v1, int v2, int v3, int v4) {
    return "E_SLIDER_DMX1=" + std::to_string(v1) + ",E_SLIDER_DMX2=" + std::to_string(v2) +
           ",E_SLIDER_DMX3=" + std::to_string(v3) + ",E_SLIDER_DMX4=" + std::to_string(v4);
}

Rendered Run(const std::string& models, std::vector<renderhelp::EffectSpec> effects, bool blending = true, const std::string& xsq = "") {
    ShowSpec s;
    s.durationMs = 1500;
    s.models = models;
    s.modelElements = { "L" };
    s.modelBlending = blending;
    s.effects = std::move(effects);
    renderhelp::Show show(s, xsq);
    REQUIRE(show.result.rendered);
    return show.result;
}

// The highest value of channels [from, from + count) in any frame.
int Peak(const Rendered& r, int from = 0, int count = 4) {
    int peak = 0;
    for (const auto& f : r.data) {
        for (int c = from; c < from + count; ++c) {
            peak = std::max(peak, (int)f.at((size_t)c));
        }
    }
    return peak;
}

std::vector<int> Channels(const Rendered& r, int frame = kFrame, int from = 0, int count = 4) {
    std::vector<int> out;
    for (int c = from; c < from + count; ++c) {
        out.push_back(r.at((unsigned)frame, (unsigned)c));
    }
    return out;
}

// One effect, on a strand or node row of a flame, which the ShowSpec can't hold.
std::string RowXsq(const std::string& row, const std::string& effect, const std::string& settings) {
    return "<?xml version=\"1.0\"?><xsequence BaseChannel=\"0\" ChanCtrlBasic=\"0\" ChanCtrlColor=\"0\" FixedPointTiming=\"1\" ModelBlending=\"true\">"
           "<head><version>2024.01</version><sequenceTiming>50 ms</sequenceTiming><sequenceType>Animation</sequenceType><sequenceDuration>1.500</sequenceDuration></head>"
           "<DisplayElements><Element collapsed=\"0\" type=\"model\" name=\"L\" visible=\"1\"/></DisplayElements>"
           "<EffectDB><Effect>" + settings + "</Effect></EffectDB>"
           "<ColorPalettes><ColorPalette>C_BUTTON_Palette1=#FFFFFF,C_CHECKBOX_Palette1=1</ColorPalette></ColorPalettes>"
           "<ElementEffects><Element type=\"model\" name=\"L\"><EffectLayer/>" +
           (row == "strand" ? "<Strand index=\"0\">" : "<Strand index=\"0\"><Node index=\"0\">") +
           "<Effect ref=\"0\" name=\"" + effect + "\" startTime=\"0\" endTime=\"1000\" palette=\"0\"/>" +
           (row == "strand" ? "</Strand>" : "</Node></Strand>") + "</Element></ElementEffects></xsequence>";
}

const std::string kState = "<stateInfo Name=\"S\" Type=\"SingleNode\" CustomColors=\"0\" s1=\"Head 1 Fire\" s1-Name=\"on\"/>";
const std::string kFace = "<faceInfo Name=\"F\" Type=\"SingleNode\" CustomColors=\"0\" Mouth-AI=\"Head 1 Fire\"/>";
const std::string kCanvas = ",T_CHECKBOX_Canvas=1";

} // namespace

TEST_CASE("A pixel effect doesn't open a one-jet CO2 valve", "[dmx][emitter][safety][pixelfire][render]") {
    const std::vector<renderhelp::EffectSpec> on = { Eff("L", 0, "On", 0, 1000, kWhite) };
    CHECK(Peak(Run(Mdl("L", "DmxCO2", 1, "EmitterHeads=\"1\""), on), 0, 1) == 0);
    CHECK(Run(Mdl("L", "DmxCO2", 1, "EmitterHeads=\"1\" " + kAllow), on).at(kFrame, 0) == 255);
}

TEST_CASE("Effects that write a fire machine's channels as pixels don't fire it", "[dmx][emitter][safety][pixelfire][render]") {
    struct Case {
        const char* effect;
        std::string settings;
        std::string children;
    };
    const std::vector<Case> cases = {
        { "Plasma", "E_CHOICE_Plasma_Color=Normal", "" },
        { "Butterfly", "E_CHOICE_Butterfly_Colors=Palette", "" },
        { "Pinwheel", "E_CHOICE_Pinwheel_Style=New Render Method,E_SLIDER_Pinwheel_Thickness=100", "" },
        { "Life", "E_SLIDER_Life_Count=100", "" },
        { "Warp", "E_CHOICE_Warp_Type=mirror", "" },
        { "State", "E_CHOICE_State_StateDefinition=S,E_CHOICE_State_State=on,E_CHOICE_State_Mode=Default,E_CHOICE_State_Color=Allocate", kState },
        { "Faces", "E_CHOICE_Faces_FaceDefinition=F,E_CHOICE_Faces_Phoneme=AI,E_CHOICE_Faces_Eyes=(off)", kFace },
        { "Servo", "E_CHOICE_Channel=Head 1 Fire,E_CHECKBOX_16bit=0,E_TEXTCTRL_Servo=100,E_TEXTCTRL_EndValue=100", "" },
        { "Adjust", "E_CHOICE_Action=Reverse", "" },
    };
    for (const auto& c : cases) {
        DYNAMIC_SECTION(c.effect) {
            const std::vector<renderhelp::EffectSpec> effects = { Eff("L", 0, c.effect, 0, 1000, kWhite, c.settings) };
            CHECK(Peak(Run(Flame("", c.children), effects)) == 0);
            CHECK(Peak(Run(Flame("", c.children), effects, false)) == 0);
            // The case really drives the channels where that is allowed. (Warp
            // needs something below it; see the canvas cases.)
            if (std::string(c.effect) != "Warp") {
                CHECK(Peak(Run(Flame(kAllow, c.children), effects)) > 0);
            }
        }
    }
}

TEST_CASE("A lower Per Head layer doesn't fire a machine through layer 1's raw channels", "[dmx][emitter][safety][pixelfire][render]") {
    for (bool blending : { true, false }) {
        INFO("model blending " << blending);
        // Layer 0 has an effect later on, so it exists and is empty at kFrame.
        const std::vector<renderhelp::EffectSpec> effects = { Eff("L", 1, "On", 0, 1000, kWhite, "B_CHOICE_BufferStyle=Per Head"),
                                                              Eff("L", 0, "Off", 1200, 1400, kWhite) };
        CHECK(Peak(Run(Flame(), effects, blending)) == 0);
        CHECK(Run(Flame(kAllow), effects, blending).at(kFrame, 0) == 255);
    }
}

TEST_CASE("Pixel effects on a fire machine's strand and node rows don't fire it", "[dmx][emitter][safety][pixelfire][render]") {
    for (const char* row : { "strand", "node" }) {
        INFO(row);
        CHECK(Peak(Run(Flame(), {}, true, RowXsq(row, "On", ""))) == 0);
        CHECK(Run(Flame(kAllow), {}, true, RowXsq(row, "On", "")).at(kFrame, 0) == 255);
    }
}

TEST_CASE("Pixels left in a persistent layer don't fire a machine", "[dmx][emitter][safety][pixelfire][render]") {
    SECTION("A pixel effect after a DMX effect") {
        const auto r = Run(Flame(), { Eff("L", 0, "DMX", 0, 500, kWhite, DmxSliders(200, 150, 0, 0)),
                                      Eff("L", 0, "On", 500, 1000, kWhite, "B_CHECKBOX_OverlayBkg=1") });
        CHECK(Channels(r, 5) == std::vector<int>{ 200, 150, 0, 0 });
        CHECK(Channels(r, 15) == std::vector<int>{ 0, 0, 0, 0 });
    }
    SECTION("An SFX effect after a pixel effect") {
        // The SFX effect only writes the heads it is using.
        const std::string sfx = "E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Heads=Odd,B_CHECKBOX_OverlayBkg=1";
        const auto alone = Run(Flame(), { Eff("L", 0, "SFX", 500, 1000, kWhite, sfx) });
        const auto after = Run(Flame(), { Eff("L", 0, "Plasma", 0, 500, kWhite), Eff("L", 0, "SFX", 500, 1000, kWhite, sfx) });
        CHECK(Channels(after, 5) == std::vector<int>{ 0, 0, 0, 0 });
        CHECK(Channels(after, 15) == Channels(alone, 15));
    }
}

TEST_CASE("Preset channels under a pixel effect don't fire a machine", "[dmx][emitter][safety][pixelfire][render]") {
    const std::string preset = "DmxPresetChannel0=\"1\" DmxPresetValue0=\"200\" DmxPresetDesc0=\"x\" ";
    CHECK(Peak(Run(Flame(preset), { Eff("L", 0, "On", 0, 1000, kWhite) })) == 0);
    CHECK(Run(Flame(preset + kAllow), { Eff("L", 0, "On", 0, 1000, kWhite) }).at(kFrame, 0) == 200);
}

TEST_CASE("Blur, zoom and transitions don't move a pixel effect onto a fire channel", "[dmx][emitter][safety][pixelfire][render]") {
    const std::string plasma = "E_CHOICE_Plasma_Color=Normal";
    CHECK(Peak(Run(Flame(), { Eff("L", 0, "Plasma", 0, 1000, kWhite, plasma + ",B_SLIDER_Blur=5") })) == 0);
    CHECK(Peak(Run(Flame(), { Eff("L", 0, "Plasma", 0, 1000, kWhite, plasma + ",B_SLIDER_Rotation=50") })) == 0);
    for (const char* type : { "Fold", "Swap", "Doorway", "Star", "Blobs", "Pinwheel", "Bow Tie", "Shatter", "Circles" }) {
        INFO(type);
        const std::string fade = std::string(",T_CHOICE_In_Transition_Type=") + type + ",T_TEXTCTRL_Fadein=1.00,T_CHOICE_Out_Transition_Type=" + type;
        // A DMX effect that fires nothing, coming in over a lit pixel layer.
        CHECK(Peak(Run(Mdl("L", "DmxCO2", 1, "EmitterHeads=\"1\""), { Eff("L", 0, "DMX", 0, 1000, kWhite, "E_SLIDER_DMX1=0" + fade), Eff("L", 1, "On", 0, 1000, kWhite) }), 0, 1) == 0);
        CHECK(Peak(Run(Flame(), { Eff("L", 0, "DMX", 0, 1000, kWhite, DmxSliders(0, 0, 0, 0) + fade), Eff("L", 1, "Plasma", 0, 1000, kWhite, plasma) })) == 0);
        CHECK(Peak(Run(Flame(), { Eff("L", 0, "Plasma", 0, 1000, kWhite, plasma + fade), Eff("L", 1, "DMX", 0, 1000, kWhite, DmxSliders(0, 0, 0, 0)) })) == 0);
    }
}

TEST_CASE("A canvas layer can lower a DMX effect's fire but never raise it", "[dmx][emitter][safety][pixelfire][render]") {
    auto canvas = [](const std::string& name, const std::string& settings, const std::string& sliders, bool blending = true) {
        return Run(Flame(), { Eff("L", 0, name, 0, 1000, kWhite, settings + kCanvas), Eff("L", 1, "DMX", 0, 1000, kWhite, sliders) }, blending);
    };
    for (bool blending : { true, false }) {
        INFO("model blending " << blending);
        CHECK(Channels(canvas("Adjust", "E_CHOICE_Action=None", DmxSliders(200, 150, 100, 0), blending)) == std::vector<int>{ 200, 150, 100, 0 });
        CHECK(Channels(canvas("Adjust", "E_CHOICE_Action=Reverse", DmxSliders(200, 150, 100, 0), blending)) == std::vector<int>{ 55, 105, 100, 0 });
        CHECK(Channels(canvas("Adjust", "E_CHOICE_Action=Set Maximum,E_SPINCTRL_Value1=120", DmxSliders(200, 150, 100, 0), blending)) == std::vector<int>{ 120, 120, 100, 0 });
        CHECK(Channels(canvas("Adjust", "E_CHOICE_Action=Adjust By Value,E_SPINCTRL_Value1=50", DmxSliders(200, 150, 100, 0), blending)) == std::vector<int>{ 200, 150, 100, 0 });
        const auto warp = Channels(canvas("Warp", "E_CHOICE_Warp_Type=mirror", DmxSliders(200, 0, 0, 0), blending));
        CHECK(warp[0] <= 200);
        CHECK(warp[1] == 0);
        CHECK(warp[2] == 0);
        CHECK(warp[3] == 0);
    }
    SECTION("Over a pixel layer") {
        CHECK(Peak(Run(Flame(), { Eff("L", 0, "Adjust", 0, 1000, kWhite, "E_CHOICE_Action=None" + kCanvas),
                                  Eff("L", 1, "Plasma", 0, 1000, kWhite, "E_CHOICE_Plasma_Color=Normal") })) == 0);
    }
    SECTION("Over another canvas") {
        const auto r = Run(Flame(), { Eff("L", 0, "Adjust", 0, 1000, kWhite, "E_CHOICE_Action=Adjust By Value,E_SPINCTRL_Value1=90" + kCanvas),
                                      Eff("L", 1, "Adjust", 0, 1000, kWhite, "E_CHOICE_Action=Set Maximum,E_SPINCTRL_Value1=120" + kCanvas),
                                      Eff("L", 2, "DMX", 0, 1000, kWhite, DmxSliders(200, 0, 60, 0)) });
        CHECK(Channels(r) == std::vector<int>{ 120, 0, 60, 0 });
    }
    SECTION("Over an earlier row's values") {
        const std::string sfx = "E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Heads=Odd";
        auto rows = [&](const std::string& action) {
            ShowSpec s;
            s.durationMs = 1500;
            s.models = Flame();
            s.groups = R"(<modelGroup name="G" models="L" layout="minimalGrid" GridSize="400"/>)";
            s.modelElements = { "G", "L" };
            s.effects = { Eff("G", 0, "SFX", 0, 1000, kWhite, sfx) };
            if (!action.empty()) {
                s.effects.push_back(Eff("L", 0, "Adjust", 0, 1000, kWhite, "E_CHOICE_Action=" + action + kCanvas + ",T_LayersSelected=Blend"));
                s.effects.push_back(Eff("L", 1, "Off", 1200, 1400, kWhite));
            }
            const auto r = renderhelp::Render(s);
            REQUIRE(r.rendered);
            return Channels(r);
        };
        const auto alone = rows("");
        CHECK(alone[0] > 0);
        CHECK(alone[2] == 0);
        CHECK(rows("None") == alone);
        CHECK(rows("Adjust By Value,E_SPINCTRL_Value1=50") == alone);
        CHECK(rows("Set Maximum,E_SPINCTRL_Value1=20")[0] == 20);
    }
    SECTION("Frozen while the DMX effect goes off") {
        const auto r = Run(Flame(), { Eff("L", 0, "Adjust", 0, 1000, kWhite, "E_CHOICE_Action=None,T_SPINCTRL_FreezeEffectAtFrame=5" + kCanvas),
                                      Eff("L", 1, "DMX", 0, 400, kWhite, DmxSliders(200, 0, 0, 0)) });
        CHECK(r.at(2, 0) == 200);
        CHECK(r.at(15, 0) == 0);
    }
    SECTION("An SFX effect on a canvas over a pixel layer") {
        const std::string sfx = "E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Heads=Odd";
        const auto alone = Run(Flame(), { Eff("L", 0, "SFX", 0, 1000, kWhite, sfx) });
        const auto over = Run(Flame(), { Eff("L", 0, "SFX", 0, 1000, kWhite, sfx + kCanvas), Eff("L", 1, "Plasma", 0, 1000, kWhite) });
        CHECK(Channels(over) == Channels(alone));
    }
}

TEST_CASE("No layer mix lets a pixel effect raise a DMX effect's fire", "[dmx][emitter][safety][pixelfire][render]") {
    const std::vector<int> dmx{ 90, 0, 60, 0 };
    for (const char* mix : { "Normal", "Effect 1", "Effect 2", "1 is Mask", "2 is Mask", "1 is Unmask", "2 is Unmask", "1 is True Unmask", "2 is True Unmask",
                             "1 reveals 2", "2 reveals 1", "Layered", "Average", "Bottom-Top", "Left-Right", "Shadow 1 on 2", "Shadow 2 on 1",
                             "Additive", "Additive (Normalized)", "Subtractive", "Brightness", "Max", "Min", "Highlight", "Highlight Vibrant" }) {
        for (bool blending : { true, false }) {
            INFO(mix << ", model blending " << blending);
            const std::string t = std::string("T_CHOICE_LayerMethod=") + mix;
            auto below = Channels(Run(Flame(), { Eff("L", 0, "Plasma", 0, 1000, kWhite, t), Eff("L", 1, "DMX", 0, 1000, kWhite, DmxSliders(90, 0, 60, 0)) }, blending));
            auto above = Channels(Run(Flame(), { Eff("L", 0, "DMX", 0, 1000, kWhite, DmxSliders(90, 0, 60, 0) + "," + t), Eff("L", 1, "Plasma", 0, 1000, kWhite) }, blending));
            for (size_t c = 0; c < dmx.size(); ++c) {
                INFO("channel " << c);
                CHECK(below[c] <= dmx[c]);
                CHECK(above[c] <= dmx[c]);
            }
        }
    }
    // A pixel layer that masked the DMX effect's fire off still does.
    const auto masked = Run(Flame(), { Eff("L", 0, "Servo", 0, 1000, kWhite, "E_CHOICE_Channel=Head 1 Fire,E_CHECKBOX_16bit=0,E_TEXTCTRL_Servo=100,E_TEXTCTRL_EndValue=100,T_CHOICE_LayerMethod=1 is Mask"),
                                       Eff("L", 1, "DMX", 0, 1000, kWhite, DmxSliders(90, 0, 60, 0)) });
    CHECK(masked.at(kFrame, 0) == 0);
    CHECK(masked.at(kFrame, 2) == 60);
}

TEST_CASE("A pixel layer that gates a DMX effect's fire lets it through", "[dmx][emitter][safety][pixelfire][render]") {
    const std::string servo = "E_CHOICE_Channel=Head 1 Fire,E_CHECKBOX_16bit=0,E_TEXTCTRL_Servo=100,E_TEXTCTRL_EndValue=100";
    auto fire = [&](const std::string& mix, bool pixelAbove, int dmx, const std::string& attrs = "", bool blending = true) {
        const std::string t = ",T_CHOICE_LayerMethod=" + mix;
        const std::string sliders = DmxSliders(dmx, 0, 0, 0);
        return (int)(pixelAbove ? Run(Flame(attrs), { Eff("L", 0, "Servo", 0, 1000, kWhite, servo + t), Eff("L", 1, "DMX", 0, 1000, kWhite, sliders) }, blending)
                                : Run(Flame(attrs), { Eff("L", 0, "DMX", 0, 1000, kWhite, sliders + t), Eff("L", 1, "Servo", 0, 1000, kWhite, servo) }, blending))
            .at(kFrame, 0);
    };
    struct Case {
        const char* mix;
        bool pixelAbove;
    };
    // The same as with the setting on: these can't come out above the DMX effect.
    for (const Case& c : { Case{ "1 is True Unmask", true }, Case{ "2 is True Unmask", false }, Case{ "1 is Unmask", true }, Case{ "2 is Unmask", false },
                           Case{ "Min", true }, Case{ "Min", false }, Case{ "Brightness", true }, Case{ "Brightness", false }, Case{ "Highlight", false } }) {
        for (bool blending : { true, false }) {
            INFO(c.mix << (c.pixelAbove ? ", pixel layer above" : ", pixel layer below") << ", model blending " << blending);
            const int got = fire(c.mix, c.pixelAbove, 200, "", blending);
            CHECK(got > 0);
            CHECK(got == fire(c.mix, c.pixelAbove, 200, kAllow, blending));
            CHECK(fire(c.mix, c.pixelAbove, 0, "", blending) == 0);
            CHECK(fire(c.mix, c.pixelAbove, 30, "", blending) <= 30);
        }
    }
    CHECK(fire("1 is True Unmask", true, 200) == 200);
    CHECK(fire("2 is True Unmask", false, 200) == 200);
    // Adds the two, so it is held to the DMX effect's value.
    CHECK(fire("Highlight Vibrant", false, 200) == 200);
    // A gate that is dark stays shut.
    const auto shut = Run(Flame(), { Eff("L", 0, "Servo", 0, 1000, kWhite, "E_CHOICE_Channel=Head 1 Fire,E_CHECKBOX_16bit=0,E_TEXTCTRL_Servo=0,E_TEXTCTRL_EndValue=0,T_CHOICE_LayerMethod=1 is True Unmask"),
                                     Eff("L", 1, "DMX", 0, 1000, kWhite, DmxSliders(200, 0, 0, 0)) });
    CHECK(shut.at(kFrame, 0) == 0);
}

TEST_CASE("A group's SFX Channels buffer doesn't let a pixel effect fire its members", "[dmx][emitter][safety][pixelfire][group][render]") {
    ShowSpec s;
    s.durationMs = 1500;
    s.models = Flame() + renderhelp::SingleLine("Line", 11, 4);
    s.groups = R"(<modelGroup name="G" models="Line,L" layout="minimalGrid" GridSize="400"/>)";
    s.modelElements = { "G" };
    s.effects = { Eff("G", 0, "Plasma", 0, 1000, kWhite, "B_CHOICE_BufferStyle=SFX Channels") };
    const auto r = renderhelp::Render(s);
    REQUIRE(r.rendered);
    CHECK(Peak(r) == 0);
    CHECK(Peak(r, 10, 12) > 0); // the pixel model still lights
}

TEST_CASE("DMX and SFX effects drive a fire machine as before", "[dmx][emitter][safety][pixelfire][render]") {
    const auto sliders = DmxSliders(200, 150, 100, 50);
    const std::vector<int> want{ 200, 150, 100, 50 };
    for (bool blending : { true, false }) {
        INFO("model blending " << blending);
        CHECK(Channels(Run(Flame(), { Eff("L", 0, "DMX", 0, 1000, kWhite, sliders) }, blending)) == want);
        // An empty layer above, and a pixel layer below.
        CHECK(Channels(Run(Flame(), { Eff("L", 1, "DMX", 0, 1000, kWhite, sliders), Eff("L", 0, "Off", 1200, 1400, kWhite) }, blending)) == want);
        CHECK(Channels(Run(Flame(), { Eff("L", 0, "DMX", 0, 1000, kWhite, sliders), Eff("L", 1, "Plasma", 0, 1000, kWhite) }, blending)) == want);
        // The setting changes nothing for them, on a canvas or not.
        for (const char* name : { "DMX", "SFX" }) {
            for (const std::string& extra : { std::string(), kCanvas }) {
                INFO(name << extra);
                const std::string settings = (std::string(name) == "DMX" ? sliders : "E_CHOICE_SFX_Pattern=Steady") + extra;
                const std::vector<renderhelp::EffectSpec> effects = { Eff("L", 0, name, 0, 1000, kWhite, settings), Eff("L", 1, "DMX", 300, 900, kWhite, DmxSliders(20, 30, 40, 50)) };
                const auto off = Run(Flame(), effects, blending);
                CHECK(off.data == Run(Flame(kAllow), effects, blending).data);
                CHECK(off.at(kFrame, 0) > 0);
            }
        }
    }
    SECTION("On a strand row") {
        CHECK(Channels(Run(Flame(), {}, true, RowXsq("strand", "DMX", sliders))) == want);
    }
    SECTION("From an earlier row, under a transparent pixel row") {
        ShowSpec s;
        s.durationMs = 1500;
        s.models = Flame();
        s.groups = R"(<modelGroup name="G" models="L" layout="minimalGrid" GridSize="400"/>)";
        s.modelElements = { "L", "G" };
        s.effects = { Eff("L", 0, "DMX", 0, 1000, kWhite, sliders), Eff("G", 0, "On", 0, 1000, kWhite, "T_CHOICE_DMXChannels=Lights Only") };
        const auto r = renderhelp::Render(s);
        REQUIRE(r.rendered);
        CHECK(Channels(r) == want);
    }
    SECTION("Through a Lights Only pixel layer of its own row") {
        CHECK(Channels(Run(Flame(), { Eff("L", 0, "On", 0, 1000, kWhite, "T_CHOICE_DMXChannels=Lights Only"), Eff("L", 1, "DMX", 0, 1000, kWhite, sliders) })) == want);
    }
    SECTION("Through a Duplicate effect") {
        ShowSpec s;
        s.durationMs = 1500;
        s.models = Flame() + Mdl("D", "DmxFlame", 11, "EmitterHeads=\"2\" " + kFreeArm);
        s.modelElements = { "L", "D" };
        s.effects = { Eff("L", 0, "DMX", 0, 1000, kWhite, sliders), Eff("L", 1, "Plasma", 0, 1000, kWhite),
                      Eff("D", 0, "Duplicate", 0, 1000, kWhite, "E_CHOICE_Duplicate_Model=L,E_SPINCTRL_Duplicate_Layer=1") };
        const auto r = renderhelp::Render(s);
        REQUIRE(r.rendered);
        CHECK(Channels(r, kFrame, 10) == want);
    }
}

TEST_CASE("A Duplicate of a pixel effect doesn't fire a machine", "[dmx][emitter][safety][pixelfire][render]") {
    ShowSpec s;
    s.models = Flame() + Mdl("D", "DmxFlame", 11, "EmitterHeads=\"2\" " + kFreeArm);
    s.modelElements = { "L", "D" };
    s.effects = { Eff("L", 0, "Plasma", 0, 1000, kWhite), Eff("D", 0, "Duplicate", 0, 1000, kWhite, "E_CHOICE_Duplicate_Model=L,E_SPINCTRL_Duplicate_Layer=1") };
    const auto r = renderhelp::Render(s);
    REQUIRE(r.rendered);
    CHECK(Peak(r, 10, 4) == 0);
}

TEST_CASE("A held arm stays on under pixel effects that can't fire", "[dmx][emitter][safety][pixelfire][render]") {
    for (const char* name : { "On", "Plasma" }) {
        const auto r = Run(Mdl("L", "DmxFlame", 1, "EmitterHeads=\"2\""), { Eff("L", 0, name, 0, 1000, kWhite) });
        for (unsigned f = 0; f < r.frames; ++f) {
            INFO(name << " frame " << f);
            CHECK(Channels(r, (int)f) == std::vector<int>{ 0, 153, 0, 153 });
        }
    }
}

TEST_CASE("A GPU blend doesn't fire a machine from a pixel layer", "[dmx][emitter][safety][pixelfire][render][gpu]") {
    XL_REQUIRE_GPU();
    gpuhelp::GpuPreference keep;
    GPURenderUtils::SetEnabled(true);
    // As many heads as there can be, Per Head over an empty raw layer.
    const auto r = Run(Mdl("L", "DmxFlame", 1, "EmitterHeads=\"128\" " + kFreeArm),
                       { Eff("L", 1, "On", 0, 1000, kWhite, "B_CHOICE_BufferStyle=Per Head"), Eff("L", 0, "Off", 1200, 1400, kWhite) }, false);
    CHECK(Peak(r, 0, 256) == 0);
}
