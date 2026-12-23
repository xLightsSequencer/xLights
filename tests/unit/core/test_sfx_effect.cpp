#include <catch2/catch_test_macros.hpp>

#include "test_render_common.h"

#include "effects/SFXEffect.h"
#include "models/Model.h"
#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "render/SequenceElements.h"

#include <cmath>
#include <string>

using namespace renderhelp;

namespace {

// 4 nozzles; per nozzle: height, [valve], R, G, B. No pump delay to allow for.
std::string Fountain(bool valve, const std::string& extra = "") {
    return std::string("<model name=\"F\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" "
                       "EmitterHeads=\"4\" FountainColor=\"1\" EmitterResponse=\"0\" FountainValve=\"") +
           (valve ? "1" : "0") + "\" " + extra + "/>";
}
// 2 heads; per head: fire (on/off), safety (held at 153).
std::string Flame(const std::string& extra = "") {
    return "<model name=\"L\" DisplayAs=\"DmxFlame\" StartChannel=\"1\" StringType=\"Single Color White\" "
           "EmitterHeads=\"2\" FlameSafetyMin=\"100\" FlameSafetyMax=\"200\" " + extra + "/>";
}

ShowSpec Sfx(const std::string& models, const std::string& model, const std::string& settings, const std::string& palette = "") {
    ShowSpec s;
    s.models = models;
    s.modelElements = { model };
    s.effects = { Eff(model, 0, "SFX", 0, 1000, palette.empty() ? Pal("#FF0000") : palette, settings) };
    return s;
}

// The show with a timing track "T" holding marks at the given times.
std::string WithMarks(const ShowSpec& s, const std::vector<int>& marks) {
    std::string xsq = BuildXsq(s);
    const std::string de = "<DisplayElements>";
    xsq.insert(xsq.find(de) + de.size(), "<Element collapsed=\"0\" type=\"timing\" name=\"T\" visible=\"1\" active=\"1\" views=\"\"/>");
    std::string layer = "<Element type=\"timing\" name=\"T\"><EffectLayer>";
    for (const int m : marks) {
        layer += "<Effect label=\"\" startTime=\"" + std::to_string(m) + "\" endTime=\"" + std::to_string(m + 50) + "\"/>";
    }
    layer += "</EffectLayer></Element>";
    const std::string ee = "<ElementEffects>";
    xsq.insert(xsq.find(ee) + ee.size(), layer);
    return xsq;
}

constexpr int kStride = 4; // height, R, G, B

} // namespace

TEST_CASE("SFX Steady holds every nozzle at the level, through the calibration", "[sfx][effect]") {
    Rendered r = Render(Sfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Steady"));
    REQUIRE(r.rendered);
    for (int k = 0; k < 4; ++k) {
        INFO("nozzle " << k);
        CHECK(r.at(10, k * kStride) == 255);
        CHECK(r.at(10, k * kStride + 1) == 255); // the palette's red on the lights
        CHECK(r.at(10, k * kStride + 2) == 0);
    }
    Rendered half = Render(Sfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_MaxLevel=50,E_CHOICE_SFX_Lights=Off"));
    REQUIRE(half.rendered);
    CHECK(half.at(10, 0) == 128);
    CHECK(half.at(10, 1) == 0);

    // A height range of 40..200 on the pump: half is the middle of it.
    Rendered cal = Render(Sfx(Fountain(false, "EmitterHeightStart=\"40\" EmitterHeightMax=\"200\""), "F", "E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_MaxLevel=50"));
    REQUIRE(cal.rendered);
    CHECK(cal.at(10, 0) == 120);
}

TEST_CASE("SFX Chase gives each nozzle its turn in order", "[sfx][effect]") {
    Rendered r = Render(Sfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Chase"));
    REQUIRE(r.rendered);
    // 4 turns of 250 ms.
    for (int k = 0; k < 4; ++k) {
        INFO("nozzle " << k);
        const int mid = (k * 250 + 125) / 50;
        CHECK(r.at(mid, k * kStride) > 200);
        for (int other = 0; other < 4; ++other) {
            if (other != k) {
                CHECK(r.at(mid, other * kStride) == 0);
            }
        }
    }
    Rendered rev = Render(Sfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Chase,E_CHOICE_SFX_Direction=Reverse"));
    REQUIRE(rev.rendered);
    CHECK(rev.at(2, 3 * kStride) > 200);
    CHECK(rev.at(2, 0) == 0);
}

TEST_CASE("SFX opens a fountain's valve with its jet", "[sfx][effect]") {
    // Per nozzle: height, valve, R, G, B.
    Rendered r = Render(Sfx(Fountain(true), "F", "E_CHOICE_SFX_Pattern=Chase"));
    REQUIRE(r.rendered);
    CHECK(r.at(2, 0) > 200);
    CHECK(r.at(2, 1) == 255);
    CHECK(r.at(2, 5 + 0) == 0);
    CHECK(r.at(2, 5 + 1) == 0);
}

TEST_CASE("SFX only moves the heads that take part", "[sfx][effect]") {
    Rendered r = Render(Sfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Heads=Even"));
    REQUIRE(r.rendered);
    CHECK(r.at(10, 0 * kStride) == 0);
    CHECK(r.at(10, 1 * kStride) == 255);
    CHECK(r.at(10, 2 * kStride) == 0);
    CHECK(r.at(10, 3 * kStride) == 255);
    CHECK(r.at(10, 0 * kStride + 1) == 0); // and leaves their lights alone
}

TEST_CASE("SFX shots fire on a timing track's marks", "[sfx][effect][timing]") {
    ShowSpec s = Sfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Shot,E_CHOICE_SFX_TimingTrack=T,E_SLIDER_SFX_ShotMs=200");
    Show show(s, WithMarks(s, { 200, 600 }));
    REQUIRE(show.result.rendered);
    const Rendered& r = show.result;
    CHECK(r.at(2, 0) <= 1); // idling between jets, not running
    CHECK(r.at(4, 0) == 255);
    CHECK(r.at(7, 0) == 255);
    CHECK(r.at(9, 0) <= 1);
    CHECK(r.at(12, 0) == 255);
    CHECK(r.at(17, 0) <= 1);
}

TEST_CASE("SFX holds a shot for its timing mark's length when asked", "[sfx][effect][timing]") {
    auto spans = [](const ShowSpec& s) {
        // Marks at 200-250 ms and 500-900 ms.
        std::string xsq = WithMarks(s, { 200, 500 });
        const std::string second = "startTime=\"500\" endTime=\"550\"";
        REQUIRE(xsq.find(second) != std::string::npos);
        xsq.replace(xsq.find(second), second.size(), "startTime=\"500\" endTime=\"900\"");
        return xsq;
    };
    {
        ShowSpec s = Sfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Shot,E_CHOICE_SFX_TimingTrack=T,E_SLIDER_SFX_ShotMs=100,E_CHECKBOX_SFX_MarkHold=1");
        Show show(s, spans(s));
        REQUIRE(show.result.rendered);
        const Rendered& r = show.result;
        CHECK(r.at(4, 0) == 255);
        CHECK(r.at(6, 0) <= 1);
        CHECK(r.at(10, 0) == 255);
        CHECK(r.at(16, 0) == 255);
        CHECK(r.at(18, 0) <= 1);
    }
    {
        // Without it every shot is the Shot Length.
        ShowSpec s = Sfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Shot,E_CHOICE_SFX_TimingTrack=T,E_SLIDER_SFX_ShotMs=100");
        Show show(s, spans(s));
        REQUIRE(show.result.rendered);
        CHECK(show.result.at(10, 0) == 255);
        CHECK(show.result.at(14, 0) <= 1);
    }
}

TEST_CASE("SFX sends a slow head's command early so it hits on the mark", "[sfx][effect][timing]") {
    // 300 ms from the command to full height.
    const std::string slow = Fountain(false, "FountainPumpDelay=\"300\"");
    {
        ShowSpec s = Sfx(slow, "F", "E_CHOICE_SFX_Pattern=Shot,E_CHOICE_SFX_TimingTrack=T,E_SLIDER_SFX_ShotMs=200");
        Show show(s, WithMarks(s, { 600 }));
        REQUIRE(show.result.rendered);
        Model* m = show.ctx->AllModels.GetModel("F");
        REQUIRE(m != nullptr);
        CHECK(m->GetSfxHeadInfo(0).leadMs == 300);
        CHECK(show.result.at(5, 0) == 0);
        CHECK(show.result.at(6, 0) == 255); // 300 ms ahead of the mark
        CHECK(show.result.at(9, 0) == 255);
        CHECK(show.result.at(10, 0) == 0);
    }
    {
        ShowSpec s = Sfx(slow, "F", "E_CHOICE_SFX_Pattern=Shot,E_CHOICE_SFX_TimingTrack=T,E_SLIDER_SFX_ShotMs=200,E_CHECKBOX_SFX_HitOnTime=0");
        Show show(s, WithMarks(s, { 600 }));
        REQUIRE(show.result.rendered);
        CHECK(show.result.at(11, 0) == 0);
        CHECK(show.result.at(12, 0) == 255);
    }
}

TEST_CASE("SFX keeps a flame inside its burn and duty limits, armed throughout", "[sfx][effect][fire]") {
    // At most 200 ms of fire, then as long again off (50% duty).
    Rendered r = Render(Sfx(Flame("FlameMaxBurn=\"0.2\""), "L", "E_CHOICE_SFX_Pattern=Steady"));
    REQUIRE(r.rendered);
    for (int head = 0; head < 2; ++head) {
        INFO("head " << head);
        const int fire = head * 2;
        CHECK(r.at(0, fire) == 255);
        CHECK(r.at(3, fire) == 255);
        CHECK(r.at(4, fire) == 0);
        CHECK(r.at(7, fire) == 0);
        CHECK(r.at(8, fire) == 255);
        CHECK(r.at(11, fire) == 255);
        CHECK(r.at(12, fire) == 0);
        for (int f = 0; f < 20; ++f) {
            CHECK(r.at(f, fire + 1) == 153);
        }
    }
    // A longer burn limit lets the whole second through.
    Rendered whole = Render(Sfx(Flame("FlameMaxBurn=\"3\""), "L", "E_CHOICE_SFX_Pattern=Steady"));
    REQUIRE(whole.rendered);
    CHECK(whole.at(6, 0) == 255);
    CHECK(whole.at(18, 0) == 255);
}

TEST_CASE("SFX fires an on/off machine on the upper half of a pattern", "[sfx][effect][fire]") {
    Rendered r = Render(Sfx(Flame(), "L", "E_CHOICE_SFX_Pattern=Chase"));
    REQUIRE(r.rendered);
    // Two turns of 500 ms; a turn rises and falls, and fires in the middle.
    CHECK(r.at(0, 0) == 0);
    CHECK(r.at(5, 0) == 255);
    CHECK(r.at(5, 2) == 0);
    CHECK(r.at(15, 0) == 0);
    CHECK(r.at(15, 2) == 255);
}

TEST_CASE("SFX random patterns fire only when asked", "[sfx][effect][fire]") {
    auto fired = [](const Rendered& r) {
        int n = 0;
        for (int f = 0; f < 20; ++f) {
            n += r.at(f, 0) > 0 || r.at(f, 2) > 0 ? 1 : 0;
        }
        return n;
    };
    Rendered off = Render(Sfx(Flame(), "L", "E_CHOICE_SFX_Pattern=Dance,E_TEXTCTRL_SFX_Cycles=4.0"));
    REQUIRE(off.rendered);
    CHECK(fired(off) == 0);
    CHECK(off.at(10, 1) == 153); // still armed by the model's hold
    Rendered on = Render(Sfx(Flame(), "L", "E_CHOICE_SFX_Pattern=Dance,E_TEXTCTRL_SFX_Cycles=4.0,E_CHECKBOX_SFX_RandomFire=1"));
    REQUIRE(on.rendered);
    CHECK(fired(on) > 0);
    // A fountain dances either way.
    Rendered water = Render(Sfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Dance,E_TEXTCTRL_SFX_Cycles=4.0"));
    REQUIRE(water.rendered);
    int moved = 0;
    for (int f = 0; f < 20; ++f) {
        moved += water.at(f, 0) > 1 ? 1 : 0;
    }
    CHECK(moved > 0);
}

namespace {
// A, B: one nozzle each (height, valve, R, G, B); a pixel line; C: 3 nozzles.
const std::string kMixed =
    "<model name=\"A\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" EmitterHeads=\"1\" FountainColor=\"1\" FountainValve=\"1\" EmitterResponse=\"0\"/>"
    "<model name=\"B\" DisplayAs=\"DmxFountain\" StartChannel=\"6\" StringType=\"Single Color White\" EmitterHeads=\"1\" FountainColor=\"1\" FountainValve=\"1\" EmitterResponse=\"0\"/>"
    "<model name=\"P\" DisplayAs=\"Single Line\" StartChannel=\"11\" NumStrings=\"1\" NodesPerString=\"4\" StringType=\"RGB Nodes\"/>"
    "<model name=\"C\" DisplayAs=\"DmxFountain\" StartChannel=\"23\" StringType=\"Single Color White\" EmitterHeads=\"3\" FountainColor=\"1\" FountainValve=\"1\" EmitterResponse=\"0\"/>";
const int kHeadHeight[5] = { 0, 5, 22, 27, 32 };

ShowSpec Mixed(const std::string& settings) {
    ShowSpec s;
    s.models = kMixed;
    s.groups = R"(<modelGroup name="G" models="A,B,P,C" layout="minimalGrid" GridSize="400"/><modelGroup name="Outer" models="G" layout="minimalGrid" GridSize="400"/>)";
    s.modelElements = { "G" };
    s.effects = { Eff("G", 0, "SFX", 0, 1000, Pal("#00FF00"), settings) };
    return s;
}
} // namespace

TEST_CASE("SFX on a group runs one pattern over every member's heads", "[sfx][effect][group]") {
    Rendered r = Render(Mixed("E_CHOICE_SFX_Pattern=Chase"));
    REQUIRE(r.rendered);
    // 5 heads, a 200 ms turn each, in member order.
    for (int k = 0; k < 5; ++k) {
        INFO("head " << k);
        const int mid = (k * 200 + 100) / 50;
        CHECK(r.at(mid, kHeadHeight[k]) > 200);
        CHECK(r.at(mid, kHeadHeight[k] + 1) == 255); // its valve
        CHECK(r.at(mid, kHeadHeight[k] + 3) == 255); // green lights
        for (int other = 0; other < 5; ++other) {
            if (other != k) {
                CHECK(r.at(mid, kHeadHeight[other]) == 0);
            }
        }
    }
    // The pixel model in the group is not touched.
    for (int ch = 10; ch < 22; ++ch) {
        CHECK(r.at(10, ch) == 0);
    }
    CHECK(SFXEffect::GatherHeads(nullptr).empty());
}

TEST_CASE("SFX reaches the heads of a group inside a group", "[sfx][effect][group]") {
    ShowSpec s = Mixed("E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_MaxLevel=50");
    s.modelElements = { "Outer" };
    s.effects[0].model = "Outer";
    Show show(s);
    REQUIRE(show.result.rendered);
    for (int k = 0; k < 5; ++k) {
        INFO("head " << k);
        CHECK(show.result.at(10, kHeadHeight[k]) == 128);
    }
    Model* outer = show.ctx->AllModels.GetModel("Outer");
    REQUIRE(outer != nullptr);
    const auto heads = SFXEffect::GatherHeads(outer);
    REQUIRE(heads.size() == 5);
    CHECK(heads[0].model->GetName() == "A");
    CHECK(heads[4].model->GetName() == "C");
    CHECK(heads[4].head == 2);
    CHECK(heads[4].instance == 2);
}

TEST_CASE("SFX on a group layers with a pixel effect on the same group", "[sfx][effect][group]") {
    ShowSpec s = Mixed("E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_MaxLevel=50,E_CHOICE_SFX_Lights=Off");
    s.effects.push_back(Eff("G", 1, "On", 0, 1000, Pal("#0000FF"), ""));
    Rendered r = Render(s);
    REQUIRE(r.rendered);
    // The pixel line takes the layer below; the nozzles' heights are the SFX layer's.
    for (int px = 0; px < 4; ++px) {
        CHECK(r.at(10, 10 + px * 3 + 2) == 255);
        CHECK(r.at(10, 10 + px * 3) == 0);
    }
    for (int k = 0; k < 5; ++k) {
        INFO("head " << k);
        CHECK(r.at(10, kHeadHeight[k]) == 128);
        // With the SFX lights off, the layer below colours the water.
        CHECK(r.at(10, kHeadHeight[k] + 4) == 255);
    }
}

TEST_CASE("SFX Shape plays the value curve over each head's turn", "[sfx][effect][shape]") {
    // A ramp from the low level to the high one.
    const std::string ramp = "E_VALUECURVE_SFX_Shape=Active=TRUE|Id=ID_VALUECURVE_SFX_Shape|Type=Ramp|Min=0.00|Max=100.00|P1=0.00|P2=100.00|RV=TRUE|";
    Rendered r = Render(Sfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Shape,E_CHOICE_SFX_Lights=Off," + ramp));
    REQUIRE(r.rendered);
    // 4 turns of 250 ms; the second head's runs 250..500.
    CHECK(r.at(4, 1 * kStride) <= 1);
    CHECK(r.at(6, 1 * kStride) > 20);
    CHECK(r.at(9, 1 * kStride) > r.at(7, 1 * kStride));
    CHECK(r.at(9, 1 * kStride) > 180);
    CHECK(r.at(11, 1 * kStride) <= 1);
    CHECK(r.at(9, 0 * kStride) <= 1);

    Rendered hold = Render(Sfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Shape,E_CHOICE_SFX_Lights=Off,E_CHOICE_SFX_BetweenTurns=Hold Level," + ramp));
    REQUIRE(hold.rendered);
    CHECK(hold.at(4, 1 * kStride) <= 1);    // before its first turn
    CHECK(hold.at(11, 1 * kStride) == 255); // holding the top of the ramp
    CHECK(hold.at(19, 1 * kStride) == 255);

    Rendered all = Render(Sfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Shape,E_CHOICE_SFX_ShapeMode=Together,E_CHOICE_SFX_Lights=Off," + ramp));
    REQUIRE(all.rendered);
    for (int k = 0; k < 4; ++k) {
        INFO("nozzle " << k);
        CHECK(all.at(10, k * kStride) > 110);
        CHECK(all.at(10, k * kStride) < 145);
        CHECK(all.at(18, k * kStride) > 220);
    }
}

TEST_CASE("SFX lights follow the jets", "[sfx][effect][lights]") {
    const std::string twoColours = "C_BUTTON_Palette1=#FF0000,C_BUTTON_Palette2=#0000FF,C_CHECKBOX_Palette1=1,C_CHECKBOX_Palette2=1";
    // Per Head: red on the first nozzle, blue on the last, dark while a nozzle is off.
    Rendered chase = Render(Sfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Chase", twoColours));
    REQUIRE(chase.rendered);
    CHECK(chase.at(2, 1) > 200);
    CHECK(chase.at(2, 3) == 0);
    CHECK(chase.at(17, 3 * kStride + 3) > 200);
    CHECK(chase.at(17, 3 * kStride + 1) == 0);
    CHECK(chase.at(17, 1) == 0);
    CHECK(chase.at(17, 3) == 0);

    // Follow Level: the first colour at a low jet, the last at the top.
    Rendered low = Render(Sfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Lights=Follow Level", twoColours));
    REQUIRE(low.rendered);
    CHECK(low.at(10, 1) < 10);
    CHECK(low.at(10, 3) > 245);
    Rendered wave = Render(Sfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Finale,E_CHOICE_SFX_Lights=Follow Level", twoColours));
    REQUIRE(wave.rendered);
    CHECK(wave.at(1, 1) > wave.at(1, 3)); // still low: mostly the first colour

    // Flash On Hit: full as the shot starts, settled later in it.
    ShowSpec s = Sfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Shot,E_CHOICE_SFX_TimingTrack=T,E_SLIDER_SFX_ShotMs=600,E_CHOICE_SFX_Lights=Flash On Hit");
    Show show(s, WithMarks(s, { 200 }));
    REQUIRE(show.result.rendered);
    CHECK(show.result.at(3, 1) == 0);
    CHECK(show.result.at(4, 1) == 255);
    CHECK(show.result.at(14, 1) > 60);
    CHECK(show.result.at(14, 1) < 100);
    CHECK(show.result.at(17, 1) == 0);

    // Colour Timeline: each head runs through the palette over its turn,
    // and Hold Colour keeps the last colour lit after it.
    Rendered line = Render(Sfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Chase,E_CHOICE_SFX_Lights=Colour Timeline", twoColours));
    REQUIRE(line.rendered);
    CHECK(line.at(1, 1) > line.at(1, 3));
    CHECK(line.at(3, 3) > line.at(3, 1));
    CHECK(line.at(10, 1) == 0);
    CHECK(line.at(10, 3) == 0);
    const std::string ramp = "E_VALUECURVE_SFX_Shape=Active=TRUE|Id=ID_VALUECURVE_SFX_Shape|Type=Ramp|Min=0.00|Max=100.00|P1=0.00|P2=100.00|RV=TRUE|";
    Rendered held = Render(Sfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Shape,E_CHOICE_SFX_Lights=Colour Timeline,E_CHOICE_SFX_BetweenTurns=Hold Colour," + ramp, twoColours));
    REQUIRE(held.rendered);
    CHECK(held.at(10, 0) <= 1);  // the jet has stopped
    CHECK(held.at(10, 3) > 245); // its last colour stays
    CHECK(held.at(10, 1) < 10);
}

TEST_CASE("SFX stops a flame unit whose heads may not all burn together for long", "[sfx][effect][fire]") {
    // Each head may burn 3 s, but both together only 300 ms.
    Rendered r = Render(Sfx(Flame("FlameMaxBurn=\"3\" FlameMaxBurnAll=\"0.3\""), "L", "E_CHOICE_SFX_Pattern=Steady"));
    REQUIRE(r.rendered);
    for (int head = 0; head < 2; ++head) {
        INFO("head " << head);
        CHECK(r.at(0, head * 2) == 255);
        CHECK(r.at(5, head * 2) == 255);
        CHECK(r.at(6, head * 2) == 0);
        CHECK(r.at(15, head * 2) == 0);
    }
    // One head at a time never reaches the limit.
    Rendered one = Render(Sfx(Flame("FlameMaxBurn=\"3\" FlameMaxBurnAll=\"0.3\""), "L", "E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Heads=Odd"));
    REQUIRE(one.rendered);
    CHECK(one.at(15, 0) == 255);
    CHECK(one.at(15, 2) == 0);
}

TEST_CASE("A flame unit cut for burning all together rests as for its own cut", "[sfx][effect][fire]") {
    // Shots at 0 and 500 ms, 450 ms each. Together the heads may burn 300 ms;
    // at 50% duty a cut head rests as long as its 3 s burn.
    const std::string shots = "E_CHOICE_SFX_Pattern=Shot,E_TEXTCTRL_SFX_Cycles=2.0,E_SLIDER_SFX_ShotMs=450";
    Rendered r = Render(Sfx(Flame("FlameMaxBurn=\"3\" FlameMaxBurnAll=\"0.3\" FlameMaxDuty=\"50\""), "L", shots));
    REQUIRE(r.rendered);
    for (int head = 0; head < 2; ++head) {
        INFO("head " << head);
        CHECK(r.at(2, head * 2) == 255);
        CHECK(r.at(7, head * 2) == 0);
        CHECK(r.at(12, head * 2) == 0); // the second shot is in the rest
    }
    // Without the all-together limit the second shot fires.
    Rendered free = Render(Sfx(Flame("FlameMaxBurn=\"3\" FlameMaxDuty=\"50\""), "L", shots));
    REQUIRE(free.rendered);
    CHECK(free.at(12, 0) == 255);
}

TEST_CASE("SFX lights a fountain's white channel as pixel effects do", "[sfx][effect][fountain]") {
    // One nozzle: height, red, green, blue, white.
    const std::string rgbw = "<model name=\"F\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" EmitterHeads=\"1\" "
                             "FountainColor=\"2\" EmitterResponse=\"0\"/>";
    ShowSpec white = Sfx(rgbw, "F", "E_CHOICE_SFX_Pattern=Steady");
    white.effects[0].palette = Pal("#FFFFFF");
    Rendered w = Render(white);
    REQUIRE(w.rendered);
    CHECK(w.at(5, 4) == 255);
    Rendered red = Render(Sfx(rgbw, "F", "E_CHOICE_SFX_Pattern=Steady"));
    REQUIRE(red.rendered);
    CHECK(red.at(5, 1) == 255);
    CHECK(red.at(5, 4) == 0);
}

TEST_CASE("A DMX model with no heads after a fountain in a group leaves the fountain's channels alone", "[sfx][effect][group]") {
    ShowSpec s;
    s.models = "<model name=\"F\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" EmitterHeads=\"4\" FountainColor=\"1\" EmitterResponse=\"0\"/>"
               "<model name=\"D\" DisplayAs=\"DmxGeneral\" StartChannel=\"21\" StringType=\"Single Color White\" DmxChannelCount=\"4\"/>";
    s.groups = R"(<modelGroup name="G" models="F,D" layout="minimalGrid" GridSize="400"/>)";
    s.modelElements = { "G" };
    s.effects = { Eff("G", 0, "SFX", 0, 1000, Pal("#FF0000"), "E_CHOICE_SFX_Pattern=Chase,E_TEXTCTRL_SFX_Cycles=1.0,E_SLIDER_SFX_Overlap=0") };
    Rendered r = Render(s);
    REQUIRE(r.rendered);
    // The first head's turn (a chase fades each turn in and out): lit red,
    // the others dark.
    CHECK(r.at(3, 0) > 200);
    CHECK(r.at(3, 1) > 200);
    CHECK(r.at(3, 2) == 0);
    CHECK(r.at(3, 3) == 0);
    for (int head = 1; head < 4; ++head) {
        INFO("head " << head);
        CHECK(r.at(3, head * 4) == 0);
        CHECK(r.at(3, head * 4 + 1) == 0);
    }
    // The last head's turn.
    CHECK(r.at(18, 12) > 200);
    CHECK(r.at(18, 13) > 200);
    CHECK(r.at(18, 0) == 0);
    // After a prop whose two servos share a channel (one pixel for two nodes),
    // renumbering from the start of the group moved its second node.
    ShowSpec two;
    two.models = "<model name=\"P\" DisplayAs=\"DmxServo\" StartChannel=\"1\" StringType=\"Single Color White\" DmxChannelCount=\"2\" NumServos=\"2\" Bits16=\"0\">"
                 "<Servo1 Channel=\"1\" MinLimit=\"20\" MaxLimit=\"220\"/><Servo2 Channel=\"1\" MinLimit=\"20\" MaxLimit=\"220\"/></model>"
                 "<model name=\"F\" DisplayAs=\"DmxFountain\" StartChannel=\"11\" StringType=\"Single Color White\" EmitterHeads=\"2\" FountainColor=\"0\" EmitterResponse=\"0\"/>"
                 "<model name=\"D\" DisplayAs=\"DmxGeneral\" StartChannel=\"21\" StringType=\"Single Color White\" DmxChannelCount=\"4\"/>";
    two.groups = R"(<modelGroup name="G" models="P,F,D" layout="minimalGrid" GridSize="400"/>)";
    two.modelElements = { "G" };
    two.effects = { Eff("G", 0, "SFX", 0, 1000, Pal("#FF0000"), "E_CHOICE_SFX_Pattern=Steady") };
    Rendered t = Render(two);
    REQUIRE(t.rendered);
    CHECK(t.at(5, 0) == 220);
    CHECK(t.at(5, 10) == 255);
    CHECK(t.at(5, 11) == 255);
}

namespace {
std::string CheckSfx(const std::string& models, const std::string& model, const std::string& settings) {
    ShowSpec s = Sfx(models, model, settings);
    Show show(s);
    REQUIRE(show.result.loaded);
    Element* row = show.ctx->GetSequenceElements().GetElement(model);
    REQUIRE(row != nullptr);
    Effect* e = row->GetEffectLayer(0)->GetEffect(0);
    REQUIRE(e != nullptr);
    RenderableEffect* fx = show.ctx->GetEffectManager().GetEffect("SFX");
    REQUIRE(fx != nullptr);
    std::string all;
    for (const auto& line : fx->CheckEffectSettings(e->GetSettings(), nullptr, show.ctx->AllModels.GetModel(model), e, false)) {
        all += line + "\n";
    }
    return all;
}

// The marks Create Timing makes from the one SFX effect on `model`.
std::vector<std::pair<int, int>> Cues(const ShowSpec& s, const std::string& model) {
    Show show(s);
    REQUIRE(show.result.loaded);
    Element* row = show.ctx->GetSequenceElements().GetElement(model);
    REQUIRE(row != nullptr);
    Effect* e = row->GetEffectLayer(0)->GetEffect(0);
    REQUIRE(e != nullptr);
    RenderableEffect* fx = show.ctx->GetEffectManager().GetEffect("SFX");
    REQUIRE(fx != nullptr);
    return fx->GetTimingCues(e, show.ctx->AllModels.GetModel(model), nullptr, 50);
}
} // namespace

TEST_CASE("Create Timing gets one mark for each time an SFX effect fires", "[sfx][effect][cues]") {
    // Four shots in a second that starts 2 s in. The flames take 60 ms to
    // come, and a command is never sent before the effect starts, so the
    // first shot comes late and is over when the pattern says; the others
    // land on the first frame that is not early.
    ShowSpec s;
    s.models = Flame("FlameMaxBurn=\"3\"");
    s.modelElements = { "L" };
    s.effects = { Eff("L", 0, "SFX", 2000, 3000, Pal("#FF0000"), "E_CHOICE_SFX_Pattern=Shot,E_TEXTCTRL_SFX_Cycles=4.0,E_SLIDER_SFX_ShotMs=100") };
    const auto shots = Cues(s, "L");
    for (const auto& c : shots) {
        UNSCOPED_INFO("cue " << c.first << " - " << c.second);
    }
    REQUIRE(shots.size() == 4);
    CHECK(shots[0].first == 2060);
    CHECK(shots[0].second == 2110);
    for (size_t i = 1; i < shots.size(); ++i) {
        CHECK(shots[i].first == 2010 + (int)i * 250);
        CHECK(shots[i].second - shots[i].first == 100);
    }

    // Each head's turn of a chase is its own mark, though they touch.
    s.effects = { Eff("L", 0, "SFX", 2000, 3000, Pal("#FF0000"), "E_CHOICE_SFX_Pattern=Chase,E_TEXTCTRL_SFX_Cycles=1.0,E_SLIDER_SFX_Overlap=0") };
    const auto chase = Cues(s, "L");
    for (const auto& c : chase) {
        UNSCOPED_INFO("chase " << c.first << " - " << c.second);
    }
    REQUIRE(chase.size() == 2);
    CHECK(chase[0].first >= 2000);
    CHECK(chase[0].second <= 2560);
    CHECK(chase[1].first >= 2500);
    CHECK(chase[1].first >= chase[0].second);
    CHECK(chase[1].second <= 3000);

    // Both heads together are one mark.
    s.effects = { Eff("L", 0, "SFX", 2000, 3000, Pal("#FF0000"), "E_CHOICE_SFX_Pattern=Steady") };
    const auto steady = Cues(s, "L");
    REQUIRE(steady.size() == 1);
    CHECK(steady[0].first == 2060);
    CHECK(steady[0].second == 3000);

    // A head sitting a random pattern out gives none.
    s.effects = { Eff("L", 0, "SFX", 2000, 3000, Pal("#FF0000"), "E_CHOICE_SFX_Pattern=Dance") };
    CHECK(Cues(s, "L").empty());
}

TEST_CASE("Create Timing marks only the fire when an SFX effect has fire and water", "[sfx][effect][cues]") {
    ShowSpec s;
    s.models = Flame() + "<model name=\"W\" DisplayAs=\"DmxFountain\" StartChannel=\"20\" StringType=\"Single Color White\" EmitterHeads=\"2\" FountainColor=\"0\" EmitterResponse=\"0\"/>";
    s.groups = R"(<modelGroup name="G" models="W,L" layout="minimalGrid" GridSize="400"/>)";
    s.modelElements = { "G" };
    // The water has the first half of the chase, the flames the second.
    s.effects = { Eff("G", 0, "SFX", 0, 1000, Pal("#FF0000"), "E_CHOICE_SFX_Pattern=Chase,E_TEXTCTRL_SFX_Cycles=1.0,E_SLIDER_SFX_Overlap=0") };
    const auto fire = Cues(s, "G");
    for (const auto& c : fire) {
        UNSCOPED_INFO("cue " << c.first << " - " << c.second);
    }
    REQUIRE(fire.size() == 2);
    CHECK(fire[0].first >= 500);
    CHECK(fire[1].first > fire[0].first);
    CHECK(fire[1].second <= 1000);

    // Flames sitting a random pattern out leave the water to be marked.
    s.effects = { Eff("G", 0, "SFX", 0, 1000, Pal("#FF0000"), "E_CHOICE_SFX_Pattern=Dance") };
    CHECK_FALSE(Cues(s, "G").empty());

    // Water alone is marked.
    s.modelElements = { "W" };
    s.effects = { Eff("W", 0, "SFX", 0, 1000, Pal("#FF0000"), "E_CHOICE_SFX_Pattern=Chase,E_TEXTCTRL_SFX_Cycles=1.0,E_SLIDER_SFX_Overlap=0") };
    const auto water = Cues(s, "W");
    for (const auto& c : water) {
        UNSCOPED_INFO("water " << c.first << " - " << c.second);
    }
    REQUIRE(water.size() == 2);
    CHECK(water[0].first < 100);
    CHECK(water[0].second <= water[1].first);
    CHECK(water[1].second == 1000);

    // Shots that hand over from one head to the other with no gap touch,
    // and stay a mark each.
    s.effects = { Eff("W", 0, "SFX", 0, 1000, Pal("#FF0000"), "E_CHOICE_SFX_Pattern=Shot,E_TEXTCTRL_SFX_Cycles=4.0,E_SLIDER_SFX_ShotMs=250,E_CHOICE_SFX_ShotOrder=Alternate") };
    const auto handed = Cues(s, "W");
    REQUIRE(handed.size() == 4);
    for (size_t i = 0; i < handed.size(); ++i) {
        CHECK(handed[i].first == (int)i * 250);
        CHECK(handed[i].second == (int)i * 250 + 250);
    }
}

TEST_CASE("Check Sequence says what the machines' limits took out of an SFX effect", "[sfx][effect][check]") {
    // A second of fire asked of a head that may burn 200 ms.
    const std::string cut = CheckSfx(Flame("FlameMaxBurn=\"0.2\""), "L", "E_CHOICE_SFX_Pattern=Steady");
    CHECK(cut.find("cut short") != std::string::npos);
    CHECK(cut.find("'L' head 1") != std::string::npos);
    const std::string all = CheckSfx(Flame("FlameMaxBurn=\"3\" FlameMaxBurnAll=\"0.3\""), "L", "E_CHOICE_SFX_Pattern=Steady");
    CHECK(all.find("every head at once") != std::string::npos);
    const std::string fine = CheckSfx(Flame("FlameMaxBurn=\"3\""), "L", "E_CHOICE_SFX_Pattern=Steady");
    CHECK(fine.find("cut short") == std::string::npos);
    const std::string dance = CheckSfx(Flame(), "L", "E_CHOICE_SFX_Pattern=Dance");
    CHECK(dance.find("2 heads that fire sit it out") != std::string::npos);
    const std::string allowed = CheckSfx(Flame(), "L", "E_CHOICE_SFX_Pattern=Dance,E_CHECKBOX_SFX_RandomFire=1");
    CHECK(allowed.find("sit it out") == std::string::npos);
    const std::string lost = CheckSfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Shot,E_CHECKBOX_SFX_MarkHold=1");
    CHECK(lost.find("has no timing track") != std::string::npos);
    CHECK(fine.find("has no timing track") == std::string::npos);
    const std::string track = CheckSfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Shot,E_CHOICE_SFX_TimingTrack=Nope");
    CHECK(track.find("does not exist") != std::string::npos);
    ShowSpec p;
    p.models = SingleLine("M", 1, 10);
    p.effects = { Eff("M", 0, "SFX", 0, 1000, Pal("#FFFFFF"), "") };
    Show pix(p);
    Effect* e = pix.ctx->GetSequenceElements().GetElement("M")->GetEffectLayer(0)->GetEffect(0);
    std::string none;
    for (const auto& line : pix.ctx->GetEffectManager().GetEffect("SFX")->CheckEffectSettings(e->GetSettings(), nullptr, pix.ctx->AllModels.GetModel("M"), e, false)) {
        none += line;
    }
    CHECK(none.find("no special-effect heads") != std::string::npos);
}

TEST_CASE("SFX Leapfrog steps by the time the water is in the air", "[sfx][effect][leapfrog]") {
    auto firstOn = [](const Rendered& r, int ch, int frames) {
        for (int f = 0; f < frames; ++f) {
            if (r.at(f, ch) > 1) {
                return f;
            }
        }
        return -1;
    };
    ShowSpec s = Sfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Leapfrog,E_SLIDER_SFX_ShotMs=100,E_CHOICE_SFX_Lights=Off,E_CHECKBOX_SFX_LeapLand=0");
    s.effects[0].endMs = 8000;
    s.durationMs = 8000;
    Show show(s);
    REQUIRE(show.result.rendered);
    const int flight = show.ctx->AllModels.GetModel("F")->GetSfxHeadInfo(0).flightMs;
    REQUIRE(flight > 300);
    REQUIRE(flight < 2500);
    for (int k = 0; k < 4; ++k) {
        INFO("nozzle " << k);
        CHECK(firstOn(show.result, k * kStride, 160) == (k * flight + 49) / 50);
    }

    // A quarter of the height is half the time in the air.
    s.effects[0].settings += ",E_SLIDER_SFX_MaxLevel=25";
    Rendered low = Render(s);
    REQUIRE(low.rendered);
    const int half = (int)std::lround(flight * 0.5);
    CHECK(firstOn(low, 3 * kStride, 160) == (3 * half + 49) / 50);

    // Heads whose output does not fly follow one another.
    Rendered fire = Render(Sfx(Flame(), "L", "E_CHOICE_SFX_Pattern=Leapfrog,E_SLIDER_SFX_ShotMs=200,E_CHECKBOX_SFX_HitOnTime=0"));
    REQUIRE(fire.rendered);
    CHECK(fire.at(0, 0) == 255);
    CHECK(fire.at(3, 2) == 0);
    CHECK(fire.at(4, 2) == 255);
    CHECK(fire.at(4, 0) == 0);
}

TEST_CASE("SFX Leapfrog picks the height that lands each burst on the next head", "[sfx][effect][leapfrog]") {
    const std::string leaning = Fountain(false, "EmitterFixedTilt=\"40\"");
    ShowSpec s = Sfx(leaning, "F", "E_CHOICE_SFX_Pattern=Leapfrog,E_SLIDER_SFX_ShotMs=100,E_CHOICE_SFX_Lights=Off");
    s.effects[0].endMs = 4000;
    s.durationMs = 4000;
    Show show(s);
    REQUIRE(show.result.rendered);
    const Model* m = show.ctx->AllModels.GetModel("F");
    const SfxHeadInfo a = m->GetSfxHeadInfo(0);
    const SfxHeadInfo b = m->GetSfxHeadInfo(1);
    const float gap = std::hypot(b.mx - a.mx, b.mz - a.mz);
    REQUIRE(gap > 0.0f);
    int flight = 0;
    const float level = m->GetSfxLevelForReach(0, gap, flight);
    REQUIRE(level > 0.02f);
    REQUIRE(level < 0.9f);
    REQUIRE(flight > 100);
    // Twice as far takes more height and longer in the air.
    int farFlight = 0;
    const float farLevel = m->GetSfxLevelForReach(0, gap * 2.0f, farFlight);
    CHECK(farLevel > level);
    CHECK(farFlight > flight);
    CHECK(m->GetSfxLevelForReach(0, 10000.0f, farFlight) < 0.0f);

    CHECK(show.result.at(0, 0) == (int)std::lround(level * 255.0f));
    auto firstOn = [&](int ch) {
        for (int f = 0; f < 80; ++f) {
            if (show.result.at(f, ch) > 1) {
                return f;
            }
        }
        return -1;
    };
    CHECK(firstOn(kStride) == (flight + 49) / 50);
    CHECK(show.result.at(firstOn(3 * kStride), 3 * kStride) == (int)std::lround(level * 255.0f));

    // Turned off, or aimed straight up, the level is used.
    s.effects[0].settings += ",E_CHECKBOX_SFX_LeapLand=0";
    Rendered off = Render(s);
    REQUIRE(off.rendered);
    CHECK(off.at(0, 0) == 255);
    ShowSpec up = Sfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Leapfrog,E_SLIDER_SFX_ShotMs=100");
    Show vertical(up);
    REQUIRE(vertical.result.rendered);
    CHECK(vertical.result.at(0, 0) == 255);
    int none = 0;
    CHECK(vertical.ctx->AllModels.GetModel("F")->GetSfxLevelForReach(0, gap, none) < 0.0f);
}

TEST_CASE("SFX Cross leans neighbouring heads at each other", "[sfx][effect][cross]") {
    // 2 nozzles; per nozzle: height, pan, tilt.
    const std::string aimed = "<model name=\"F\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" EmitterHeads=\"2\" "
                              "FountainColor=\"0\" EmitterResponse=\"0\" EmitterPanChannel=\"1\" EmitterTiltChannel=\"1\"/>";
    Rendered r = Render(Sfx(aimed, "F", "E_CHOICE_SFX_Pattern=Cross,E_TEXTCTRL_SFX_Cycles=1.0,E_SLIDER_SFX_CrossLean=100,E_SLIDER_SFX_MinLevel=50"));
    REQUIRE(r.rendered);
    // The tilts fully apart for the whole effect, the pans still.
    for (const int f : { 0, 5, 10, 19 }) {
        INFO("frame " << f);
        CHECK(r.at(f, 2) == 255);
        CHECK(r.at(f, 3 + 2) == 0);
        CHECK(r.at(f, 1) == 128);
    }
    // The heights swap over the pulse, neither below the low level.
    CHECK(r.at(0, 0) == 255);
    CHECK(r.at(0, 3) == 128);
    CHECK(r.at(10, 0) == 128);
    CHECK(r.at(10, 3) == 255);

    // The default lean is half the range; another pattern does not lean.
    Rendered half = Render(Sfx(aimed, "F", "E_CHOICE_SFX_Pattern=Cross"));
    REQUIRE(half.rendered);
    CHECK(half.at(5, 2) == 191);
    CHECK(half.at(5, 3 + 2) == 64);
    Rendered steady = Render(Sfx(aimed, "F", "E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_CrossLean=100"));
    REQUIRE(steady.rendered);
    CHECK(steady.at(5, 2) == 128);

    // Check Sequence: heads that cannot aim.
    const std::string plain = "<model name=\"F\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" EmitterHeads=\"2\" FountainColor=\"0\" EmitterResponse=\"0\"/>";
    CHECK(CheckSfx(plain, "F", "E_CHOICE_SFX_Pattern=Cross").find("nothing crosses") != std::string::npos);
    CHECK(CheckSfx(aimed, "F", "E_CHOICE_SFX_Pattern=Cross").find("nothing crosses") == std::string::npos);
    CHECK(CheckSfx(plain, "F", "E_CHOICE_SFX_Pattern=Steady").find("nothing crosses") == std::string::npos);
}

TEST_CASE("SFX runs a pattern along the layout when asked, not the group's order", "[sfx][effect][order]") {
    // Three single jets, listed in the group right to left.
    auto jet = [](const std::string& name, int start, int x) {
        return "<model name=\"" + name + "\" DisplayAs=\"DmxFountain\" StartChannel=\"" + std::to_string(start) + "\" StringType=\"Single Color White\" EmitterHeads=\"1\" "
               "FountainColor=\"0\" EmitterResponse=\"0\" WorldPosX=\"" + std::to_string(x) + "\" WorldPosY=\"0\" WorldPosZ=\"0\"/>";
    };
    ShowSpec s;
    s.models = jet("A", 1, 300) + jet("B", 2, 200) + jet("C", 3, 100);
    s.groups = R"(<modelGroup name="G" models="A,B,C" layout="minimalGrid" GridSize="400"/>)";
    s.modelElements = { "G" };
    const std::string chase = "E_CHOICE_SFX_Pattern=Chase,E_TEXTCTRL_SFX_Cycles=1.0,E_SLIDER_SFX_Overlap=0";
    // First, middle and last thirds of the second.
    s.effects = { Eff("G", 0, "SFX", 0, 1000, Pal("#FF0000"), chase) };
    Rendered group = Render(s);
    REQUIRE(group.rendered);
    CHECK(group.at(3, 0) > 100);
    CHECK(group.at(3, 2) == 0);
    CHECK(group.at(16, 2) > 100);
    CHECK(group.at(16, 0) == 0);

    s.effects = { Eff("G", 0, "SFX", 0, 1000, Pal("#FF0000"), chase + ",E_CHOICE_SFX_Order=Left To Right") };
    Rendered layout = Render(s);
    REQUIRE(layout.rendered);
    CHECK(layout.at(3, 2) > 100);
    CHECK(layout.at(3, 0) == 0);
    CHECK(layout.at(10, 1) > 100);
    CHECK(layout.at(16, 0) > 100);
    CHECK(layout.at(16, 2) == 0);

    // Heads chosen by number are counted along that order too: the first
    // of the row is C.
    s.effects = { Eff("G", 0, "SFX", 0, 1000, Pal("#FF0000"), "E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Order=Left To Right,E_CHOICE_SFX_Heads=Range,E_SPINCTRL_SFX_HeadsFirst=1,E_SPINCTRL_SFX_HeadsLast=1") };
    Rendered first = Render(s);
    REQUIRE(first.rendered);
    CHECK(first.at(10, 2) == 255);
    CHECK(first.at(10, 0) == 0);
    CHECK(first.at(10, 1) == 0);
}

TEST_CASE("SFX heads level with each other fire together when asked", "[sfx][effect][order]") {
    // Two rows of two single jets, the rows a little out of line. Channels:
    // front 1 and 3, back 2 and 4.
    auto jet = [](const std::string& name, int start, int x, int z) {
        return "<model name=\"" + name + "\" DisplayAs=\"DmxFountain\" StartChannel=\"" + std::to_string(start) + "\" StringType=\"Single Color White\" EmitterHeads=\"1\" "
               "FountainColor=\"0\" EmitterResponse=\"0\" WorldPosX=\"" + std::to_string(x) + "\" WorldPosY=\"0\" WorldPosZ=\"" + std::to_string(z) + "\"/>";
    };
    ShowSpec s;
    s.models = jet("A", 1, 0, 300) + jet("B", 2, 0, 0) + jet("C", 3, 300, 296) + jet("D", 4, 300, 4);
    s.groups = R"(<modelGroup name="G" models="A,B,C,D" layout="minimalGrid" GridSize="400"/>)";
    s.modelElements = { "G" };
    // Which channels are up, as bits, at a frame.
    auto up = [&s](const std::string& settings, int frame) {
        s.effects = { Eff("G", 0, "SFX", 0, 1000, Pal("#FF0000"), settings) };
        Rendered r = Render(s);
        REQUIRE(r.rendered);
        int bits = 0;
        for (int ch = 0; ch < 4; ++ch) {
            bits |= r.at(frame, ch) > 100 ? 1 << ch : 0;
        }
        return bits;
    };
    const std::string together = ",E_CHOICE_SFX_Order=Front To Back,E_CHECKBOX_SFX_LevelTogether=1";
    for (const std::string pattern : { "E_CHOICE_SFX_Pattern=Chase", "E_CHOICE_SFX_Pattern=Shape", "E_CHOICE_SFX_Pattern=Shot,E_CHOICE_SFX_ShotOrder=In Turn,E_TEXTCTRL_SFX_Cycles=2.0" }) {
        INFO(pattern);
        CHECK(up(pattern + together, 5) == 0b0101);
        CHECK(up(pattern + together, 15) == 0b1010);
        // Start At counts rows.
        CHECK(up(pattern + together + ",E_SPINCTRL_SFX_StartAt=2", 5) == 0b1010);
    }
    // So does choosing heads.
    CHECK(up("E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Heads=Even" + together, 10) == 0b1010);
    // Off, or in the group's order, one at a time.
    CHECK(up("E_CHOICE_SFX_Pattern=Chase,E_CHOICE_SFX_Order=Front To Back", 2) == 0b0001);
    CHECK(up("E_CHOICE_SFX_Pattern=Chase,E_CHECKBOX_SFX_LevelTogether=1", 2) == 0b0001);
}

TEST_CASE("SFX takes turns by head, by model or by member of the group", "[sfx][effect][order]") {
    // Channels: A 1-2, B 3-4, and C 5 and D 6 in a group of their own, whose
    // middle is left of B though C is right of it.
    auto jets = [](const std::string& name, int start, int heads, int x) {
        return "<model name=\"" + name + "\" DisplayAs=\"DmxFountain\" StartChannel=\"" + std::to_string(start) + "\" StringType=\"Single Color White\" EmitterHeads=\"" + std::to_string(heads) + "\" "
               "FountainColor=\"0\" EmitterResponse=\"0\" WorldPosX=\"" + std::to_string(x) + "\" WorldPosY=\"0\" WorldPosZ=\"0\"/>";
    };
    ShowSpec s;
    s.models = jets("A", 1, 2, 900) + jets("B", 3, 2, 300) + jets("C", 5, 1, 500) + jets("D", 6, 1, -900);
    s.groups = R"(<modelGroup name="N" models="C,D" layout="minimalGrid" GridSize="400"/>)"
               R"(<modelGroup name="G" models="A,B,N" layout="minimalGrid" GridSize="400"/>)";
    // Which channels are up, as bits, at a frame.
    auto up = [&s](const std::string& on, const std::string& settings, int frame) {
        s.modelElements = { on };
        s.effects = { Eff(on, 0, "SFX", 0, 1000, Pal("#FF0000"), settings) };
        Rendered r = Render(s);
        REQUIRE(r.rendered);
        int bits = 0;
        for (int ch = 0; ch < 6; ++ch) {
            bits |= r.at(frame, ch) > 100 ? 1 << ch : 0;
        }
        return bits;
    };
    const std::string chase = "E_CHOICE_SFX_Pattern=Chase";
    const std::string model = ",E_CHOICE_SFX_TurnsBy=Model";
    const std::string member = ",E_CHOICE_SFX_TurnsBy=Group Member";
    // Six turns.
    CHECK(up("G", chase, 1) == 0b000001);
    CHECK(up("G", chase + ",E_CHOICE_SFX_TurnsBy=Head", 1) == 0b000001);
    // Four.
    CHECK(up("G", chase + model, 2) == 0b000011);
    CHECK(up("G", chase + model, 7) == 0b001100);
    CHECK(up("G", chase + model, 12) == 0b010000);
    CHECK(up("G", chase + model, 17) == 0b100000);
    // Three.
    CHECK(up("G", chase + member, 3) == 0b000011);
    CHECK(up("G", chase + member, 10) == 0b001100);
    CHECK(up("G", chase + member, 16) == 0b110000);
    // In place by the middle of each.
    const std::string across = ",E_CHOICE_SFX_Order=Left To Right";
    CHECK(up("G", chase + member + across, 3) == 0b110000);
    CHECK(up("G", chase + member + across, 10) == 0b001100);
    CHECK(up("G", chase + member + across, 16) == 0b000011);
    // Start At, Direction and Heads count them.
    CHECK(up("G", chase + member + ",E_SPINCTRL_SFX_StartAt=2", 3) == 0b001100);
    CHECK(up("G", chase + member + ",E_CHOICE_SFX_Direction=Reverse", 3) == 0b110000);
    CHECK(up("G", "E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Heads=Even" + model, 10) == 0b101100);
    // A single model is one of either.
    CHECK(up("A", chase, 5) == 0b000001);
    CHECK(up("A", chase + model, 10) == 0b000011);
    CHECK(up("A", chase + member, 10) == 0b000011);
}

TEST_CASE("SFX Leapfrog by rows lands each burst on the nearest head of the next row", "[sfx][effect][leapfrog][order]") {
    // Two rows of two: 1 and 2 at the front, 3 and 4 behind them.
    ShowSpec s = Sfx(Fountain(false, "EmitterArrangement=\"4\" EmitterFixedTilt=\"40\""), "F",
                     "E_CHOICE_SFX_Pattern=Leapfrog,E_SLIDER_SFX_ShotMs=100,E_CHOICE_SFX_Lights=Off,E_CHOICE_SFX_Order=Front To Back,E_CHECKBOX_SFX_LevelTogether=1");
    s.effects[0].endMs = 4000;
    s.durationMs = 4000;
    Show show(s);
    REQUIRE(show.result.rendered);
    const Model* m = show.ctx->AllModels.GetModel("F");
    auto levelTo = [m](int from, int to) {
        const SfxHeadInfo a = m->GetSfxHeadInfo(from);
        const SfxHeadInfo b = m->GetSfxHeadInfo(to);
        int flight = 0;
        return (int)std::lround(m->GetSfxLevelForReach(from, std::hypot(b.mx - a.mx, b.mz - a.mz), flight) * 255.0f);
    };
    REQUIRE(levelTo(1, 3) > 1);
    REQUIRE(levelTo(1, 2) > levelTo(1, 3) + 1);
    CHECK(show.result.at(0, 0 * kStride) == levelTo(0, 2));
    CHECK(show.result.at(0, 1 * kStride) == levelTo(1, 3));
    CHECK(show.result.at(0, 2 * kStride) <= 1);
    CHECK(show.result.at(0, 3 * kStride) <= 1);
}

TEST_CASE("SFX heads are ordered where the model's scale and rotation put them", "[sfx][effect][order]") {
    // A row of three nozzles 600 wide, and a single jet. Channels: W 1-3, J 4.
    auto show = [](const std::string& turn, int jetX) {
        ShowSpec s;
        s.models = "<model name=\"W\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" EmitterHeads=\"3\" FountainColor=\"0\" "
                   "EmitterResponse=\"0\" WorldPosX=\"0\" WorldPosY=\"0\" WorldPosZ=\"0\" ScaleX=\"600\" ScaleY=\"600\" ScaleZ=\"600\" " + turn + "/>"
                   "<model name=\"J\" DisplayAs=\"DmxFountain\" StartChannel=\"4\" StringType=\"Single Color White\" EmitterHeads=\"1\" FountainColor=\"0\" "
                   "EmitterResponse=\"0\" WorldPosX=\"" + std::to_string(jetX) + "\" WorldPosY=\"0\" WorldPosZ=\"0\"/>";
        s.groups = R"(<modelGroup name="G" models="W,J" layout="minimalGrid" GridSize="400"/>)";
        s.modelElements = { "G" };
        return s;
    };
    // Which channel is up in each quarter of a one-lap chase.
    auto turns = [](const ShowSpec& spec) {
        Rendered r = Render(spec);
        REQUIRE(r.rendered);
        std::vector<int> order;
        for (const int f : { 2, 7, 12, 17 }) {
            int best = -1;
            for (int ch = 0; ch < 4; ++ch) {
                if (r.at(f, ch) > 100 && (best < 0 || r.at(f, ch) > r.at(f, best))) {
                    best = ch;
                }
            }
            order.push_back(best);
        }
        return order;
    };
    const std::string chase = "E_CHOICE_SFX_Pattern=Chase,E_TEXTCTRL_SFX_Cycles=1.0,E_SLIDER_SFX_Overlap=0,E_CHOICE_SFX_Order=Left To Right";
    // The jet far to the right: the row, then the jet.
    ShowSpec distant = show("", 5000);
    distant.effects = { Eff("G", 0, "SFX", 0, 1000, Pal("#FF0000"), chase) };
    const std::vector<int> plain = turns(distant);
    INFO("far " << plain[0] << plain[1] << plain[2] << plain[3]);
    REQUIRE(plain[3] == 3);
    // The jet a little right of the middle of the row: between its second
    // and third nozzles.
    ShowSpec mid = show("", 50);
    mid.effects = { Eff("G", 0, "SFX", 0, 1000, Pal("#FF0000"), chase) };
    const std::vector<int> split = turns(mid);
    INFO("mid " << split[0] << split[1] << split[2] << split[3]);
    CHECK(split[0] == plain[0]);
    CHECK(split[1] == plain[1]);
    CHECK(split[2] == 3);
    CHECK(split[3] == plain[2]);
    // The row turned half way round: its nozzles the other way.
    ShowSpec turned = show("RotateY=\"180\"", 5000);
    turned.effects = { Eff("G", 0, "SFX", 0, 1000, Pal("#FF0000"), chase) };
    const std::vector<int> back = turns(turned);
    INFO("turned " << back[0] << back[1] << back[2] << back[3]);
    CHECK(back[0] == plain[2]);
    CHECK(back[1] == plain[1]);
    CHECK(back[2] == plain[0]);
    CHECK(back[3] == 3);
}

TEST_CASE("A flame sitting a random pattern out is not armed by it", "[sfx][effect][fire]") {
    // 2 heads; per head: fire, safety. The safety follows the fire.
    const std::string flame = "<model name=\"L\" DisplayAs=\"DmxFlame\" StartChannel=\"1\" StringType=\"Single Color White\" "
                              "EmitterHeads=\"2\" FlameSafetyMin=\"100\" FlameSafetyMax=\"200\" EmitterArmMode=\"1\"/>";
    Rendered out = Render(Sfx(flame, "L", "E_CHOICE_SFX_Pattern=Dance,E_TEXTCTRL_SFX_Cycles=4.0"));
    REQUIRE(out.rendered);
    int armed = 0;
    for (int f = 0; f < 20; ++f) {
        armed += out.at(f, 1) != 0 || out.at(f, 3) != 0 ? 1 : 0;
    }
    CHECK(armed == 0);
    // Allowed to fire, it is armed for the whole effect.
    Rendered in = Render(Sfx(flame, "L", "E_CHOICE_SFX_Pattern=Dance,E_TEXTCTRL_SFX_Cycles=4.0,E_CHECKBOX_SFX_RandomFire=1"));
    REQUIRE(in.rendered);
    CHECK(in.at(10, 1) == 153);
    CHECK(in.at(10, 3) == 153);
}

TEST_CASE("SFX Leapfrog with one head taking part does not land on a head sitting out", "[sfx][effect][leapfrog]") {
    auto peak = [](const std::string& land) {
        // Leaning nozzles, so a burst could reach a neighbour.
        Rendered r = Render(Sfx(Fountain(false, "EmitterFixedTilt=\"40\""), "F", "E_CHOICE_SFX_Pattern=Leapfrog,E_SLIDER_SFX_ShotMs=200,E_SLIDER_SFX_MaxLevel=50,E_CHOICE_SFX_Lights=Off,"
                                                      "E_CHECKBOX_SFX_HitOnTime=0,E_CHOICE_SFX_Heads=Range,E_SPINCTRL_SFX_HeadsFirst=1,E_SPINCTRL_SFX_HeadsLast=1,"
                                                      "E_CHECKBOX_SFX_LeapLand=" + land));
        REQUIRE(r.rendered);
        int top = 0;
        for (int f = 0; f < 20; ++f) {
            top = std::max(top, (int)r.at(f, 0));
        }
        return top;
    };
    CHECK(peak("0") > 100);
    CHECK(peak("1") == peak("0"));
}

TEST_CASE("Check Sequence reports starts a command sent early cannot make", "[sfx][effect][check][lead]") {
    // Four nozzles whose pump takes 800 ms to answer: in a one second chase
    // the turns of the first three are over before a command could have
    // them there.
    const std::string slow = Fountain(false, "FountainPumpDelay=\"800\"");
    const std::string chase = "E_CHOICE_SFX_Pattern=Chase,E_TEXTCTRL_SFX_Cycles=1.0,E_SLIDER_SFX_Overlap=0";
    const std::string early = CheckSfx(slow, "F", chase);
    INFO(early);
    CHECK(early.find("3 starts come sooner after the effect's start than the heads can answer") != std::string::npos);
    CHECK(CheckSfx(slow, "F", chase + ",E_CHECKBOX_SFX_HitOnTime=0").find("come sooner") == std::string::npos);
    CHECK(CheckSfx(Fountain(false), "F", chase).find("come sooner") == std::string::npos);
}

TEST_CASE("SFX levels are shares of the height through a fountain's height curve", "[sfx][effect][gamma]") {
    // Height reads back as (value / 255) squared: half the height is 180.
    const std::string curved = "<model name=\"F\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" EmitterHeads=\"1\" "
                               "FountainColor=\"0\" EmitterResponse=\"0\" EmitterHeightGamma=\"2\"/>";
    Rendered half = Render(Sfx(curved, "F", "E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_MaxLevel=50"));
    REQUIRE(half.rendered);
    CHECK(half.at(5, 0) == 180);
    Rendered full = Render(Sfx(curved, "F", "E_CHOICE_SFX_Pattern=Steady"));
    REQUIRE(full.rendered);
    CHECK(full.at(5, 0) == 255);
}

TEST_CASE("A fountain with a height curve below 1 idles above 0 between shots", "[sfx][effect][gamma]") {
    ShowSpec s = Sfx(Fountain(false, "EmitterHeightGamma=\"0.5\""), "F", "E_CHOICE_SFX_Pattern=Shot,E_CHOICE_SFX_TimingTrack=T,E_SLIDER_SFX_ShotMs=200");
    Show show(s, WithMarks(s, { 200, 600 }));
    REQUIRE(show.result.rendered);
    CHECK(show.result.at(4, 0) == 255);
    CHECK(show.result.at(9, 0) == 1); // idling between shots, not stopped
}

TEST_CASE("SFX shots on a timing track with no marks in the effect do not fire", "[sfx][effect][timing]") {
    ShowSpec s = Sfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Shot,E_CHOICE_SFX_TimingTrack=T,E_SLIDER_SFX_ShotMs=200,E_TEXTCTRL_SFX_Cycles=4.0");
    Show show(s, WithMarks(s, {}));
    REQUIRE(show.result.rendered);
    int fired = 0;
    for (int f = 0; f < 20; ++f) {
        for (int head = 0; head < 4; ++head) {
            fired += show.result.at(f, head * kStride) > 1 ? 1 : 0;
        }
    }
    CHECK(fired == 0);
    Element* row = show.ctx->GetSequenceElements().GetElement("F");
    REQUIRE(row != nullptr);
    Effect* e = row->GetEffectLayer(0)->GetEffect(0);
    std::string all;
    for (const auto& line : show.ctx->GetEffectManager().GetEffect("SFX")->CheckEffectSettings(e->GetSettings(), nullptr, show.ctx->AllModels.GetModel("F"), e, false)) {
        all += line + "\n";
    }
    INFO(all);
    CHECK(all.find("there are none inside it, so nothing fires") != std::string::npos);
    // Shape in turn the same.
    ShowSpec shape = Sfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Shape,E_CHOICE_SFX_ShapeMode=In Turn,E_CHOICE_SFX_TimingTrack=T");
    Show shaped(shape, WithMarks(shape, {}));
    REQUIRE(shaped.result.rendered);
    Effect* se = shaped.ctx->GetSequenceElements().GetElement("F")->GetEffectLayer(0)->GetEffect(0);
    std::string shapeWarn;
    for (const auto& line : shaped.ctx->GetEffectManager().GetEffect("SFX")->CheckEffectSettings(se->GetSettings(), nullptr, shaped.ctx->AllModels.GetModel("F"), se, false)) {
        shapeWarn += line + "\n";
    }
    CHECK(shapeWarn.find("there are none inside it, so nothing fires") != std::string::npos);
    // Without a track the shots go by the cycles.
    Rendered free = Render(Sfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Shot,E_SLIDER_SFX_ShotMs=200,E_TEXTCTRL_SFX_Cycles=4.0"));
    REQUIRE(free.rendered);
    CHECK(free.at(1, 0) == 255);
}

TEST_CASE("Two servos on one channel do not move the next model's heads in a group", "[sfx][effect][servo][group]") {
    ShowSpec s;
    s.models = "<model name=\"P\" DisplayAs=\"DmxServo\" StartChannel=\"1\" StringType=\"Single Color White\" DmxChannelCount=\"2\" NumServos=\"2\" Bits16=\"0\">"
               "<Servo1 Channel=\"1\" MinLimit=\"20\" MaxLimit=\"220\"/><Servo2 Channel=\"1\" MinLimit=\"20\" MaxLimit=\"220\"/></model>"
               "<model name=\"F\" DisplayAs=\"DmxFountain\" StartChannel=\"11\" StringType=\"Single Color White\" EmitterHeads=\"2\" FountainColor=\"0\" EmitterResponse=\"0\"/>";
    s.groups = R"(<modelGroup name="G" models="P,F" layout="minimalGrid" GridSize="400"/>)";
    s.modelElements = { "G" };
    s.effects = { Eff("G", 0, "SFX", 0, 1000, Pal("#FF0000"), "E_CHOICE_SFX_Pattern=Steady") };
    Rendered r = Render(s);
    REQUIRE(r.rendered);
    CHECK(r.at(5, 0) == 220);
    CHECK(r.at(5, 1) == 0);
    CHECK(r.at(5, 10) == 255);
    CHECK(r.at(5, 11) == 255);
}

TEST_CASE("SFX on a group the loader cut out of a loop, or an empty one, renders", "[sfx][effect][group]") {
    ShowSpec s;
    s.models = "<model name=\"F\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" EmitterHeads=\"2\" FountainColor=\"0\" EmitterResponse=\"0\"/>";
    s.groups = R"(<modelGroup name="A" models="F,B" layout="minimalGrid" GridSize="400"/><modelGroup name="B" models="A" layout="minimalGrid" GridSize="400"/>)"
               R"(<modelGroup name="E" models="Gone" layout="minimalGrid" GridSize="400"/>)";
    s.modelElements = { "A", "E" };
    s.effects = { Eff("A", 0, "SFX", 0, 1000, Pal("#FF0000"), "E_CHOICE_SFX_Pattern=Steady"), Eff("E", 0, "SFX", 0, 1000, Pal("#FF0000"), "E_CHOICE_SFX_Pattern=Steady") };
    Show show(s);
    REQUIRE(show.result.rendered);
    CHECK(show.result.at(5, 0) == 255);
    for (const char* name : { "A", "E" }) {
        Model* g = show.ctx->AllModels.GetModel(name);
        REQUIRE(g != nullptr);
        std::vector<NodeBaseClassPtr> nodes;
        int w = 0;
        int h = 0;
        g->InitRenderBufferNodes(Model::SFX_CHANNELS_BUFFER_STYLE, "2D", "None", nodes, w, h, 0);
        INFO(name);
        CHECK(w >= 1);
        CHECK(h >= 1);
    }
}

TEST_CASE("SFX aims the heads that have pan and tilt channels", "[sfx][effect][aim]") {
    // 2 nozzles; per nozzle: height, pan, tilt.
    const std::string aimed = "<model name=\"F\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" EmitterHeads=\"2\" "
                              "FountainColor=\"0\" EmitterResponse=\"0\" EmitterPanChannel=\"1\" EmitterTiltChannel=\"1\"/>";
    Rendered fixed = Render(Sfx(aimed, "F", "E_CHOICE_SFX_Pattern=Steady"));
    REQUIRE(fixed.rendered);
    CHECK(fixed.at(5, 0) == 255);
    CHECK(fixed.at(5, 1) == 128);
    CHECK(fixed.at(5, 2) == 128);

    // A quarter of the way through one swing: the tilts apart, the pans still.
    Rendered r = Render(Sfx(aimed, "F", "E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Aim=Scissor,E_SLIDER_SFX_AimRange=100"));
    REQUIRE(r.rendered);
    CHECK(r.at(5, 0) == 255);
    CHECK(r.at(5, 1) == 128);
    CHECK(r.at(5, 2) == 255);
    CHECK(r.at(5, 3 + 1) == 128);
    CHECK(r.at(5, 3 + 2) == 0);
    CHECK(r.at(15, 2) == 0);
    CHECK(r.at(15, 3 + 2) == 255);

    // Twice round in the effect, half the range.
    Rendered fast = Render(Sfx(aimed, "F", "E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Aim=Sweep,E_TEXTCTRL_SFX_AimCycles=2.0"));
    REQUIRE(fast.rendered);
    CHECK(fast.at(2, 2) > 180);
    CHECK(fast.at(2, 2) < 195);
    CHECK(fast.at(2, 3 + 2) == fast.at(2, 2));
    CHECK(fast.at(7, 2) < 75);
}

namespace {
// A servo (ch 1, limits 20..220), a cylinder (ch 2) and a double-acting
// cylinder (extend ch 3, retract ch 4), each 100 ms out and 200 ms back.
const char* kProp =
    "<model name=\"P\" DisplayAs=\"DmxServo\" StartChannel=\"1\" StringType=\"Single Color White\" DmxChannelCount=\"4\" NumServos=\"3\" Bits16=\"0\">"
    "<Servo1 Channel=\"1\" MinLimit=\"20\" MaxLimit=\"220\"/>"
    "<Servo2 Channel=\"2\" Drive=\"Pneumatic\" ExtendTime=\"100\" RetractTime=\"200\"/>"
    "<Servo3 Channel=\"3\" Drive=\"Pneumatic Double\" RetractChannel=\"4\" ExtendTime=\"100\" RetractTime=\"200\"/></model>";
} // namespace

TEST_CASE("SFX moves servos between their limits and cylinders out and back", "[sfx][effect][servo]") {
    Rendered on = Render(Sfx(kProp, "P", "E_CHOICE_SFX_Pattern=Steady"));
    REQUIRE(on.rendered);
    CHECK(on.at(10, 0) == 220);
    CHECK(on.at(10, 1) == 255);
    CHECK(on.at(10, 2) == 255);
    CHECK(on.at(10, 3) == 0);
    Rendered half = Render(Sfx(kProp, "P", "E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_MaxLevel=50"));
    REQUIRE(half.rendered);
    CHECK(half.at(10, 0) == 120);

    // A chase: 3 turns of 333 ms. Out of its turn a servo goes to its min
    // limit, a cylinder back, and a double-acting one is driven back.
    Rendered r = Render(Sfx(kProp, "P", "E_CHOICE_SFX_Pattern=Chase,E_CHECKBOX_SFX_HitOnTime=0"));
    REQUIRE(r.rendered);
    CHECK(r.at(3, 0) > 150);
    CHECK(r.at(3, 1) == 0);
    CHECK(r.at(3, 2) == 0);
    CHECK(r.at(3, 3) == 255);
    CHECK(r.at(9, 0) == 20);
    CHECK(r.at(9, 1) == 255);
    CHECK(r.at(16, 1) == 0);
    CHECK(r.at(16, 2) == 255);
    CHECK(r.at(16, 3) == 0);
}

TEST_CASE("SFX sends a cylinder early so it is out on time, and lets a stroke finish", "[sfx][effect][servo]") {
    // The cylinder's 100 ms stroke starts that much before its turn.
    auto firstOut = [](const Rendered& r) {
        for (int f = 0; f < 20; ++f) {
            if (r.at(f, 1) == 255) {
                return f;
            }
        }
        return -1;
    };
    Rendered r = Render(Sfx(kProp, "P", "E_CHOICE_SFX_Pattern=Chase"));
    Rendered late = Render(Sfx(kProp, "P", "E_CHOICE_SFX_Pattern=Chase,E_CHECKBOX_SFX_HitOnTime=0"));
    REQUIRE(r.rendered);
    REQUIRE(late.rendered);
    REQUIRE(firstOut(late) > 2);
    CHECK(firstOut(r) == firstOut(late) - 2);

    // 50 ms shots on marks 150 ms apart: each stays out its 100 ms stroke, and
    // the second waits for the 200 ms stroke back to finish.
    ShowSpec s = Sfx(kProp, "P", "E_CHOICE_SFX_Pattern=Shot,E_SLIDER_SFX_ShotMs=50,E_CHOICE_SFX_TimingTrack=T,E_CHOICE_SFX_Heads=Range,E_SPINCTRL_SFX_HeadsFirst=2,E_SPINCTRL_SFX_HeadsLast=2,E_CHECKBOX_SFX_HitOnTime=0");
    Show show(s, WithMarks(s, { 200, 350, 700 }));
    REQUIRE(show.result.rendered);
    const Rendered& shots = show.result;
    CHECK(shots.at(4, 1) == 255);
    CHECK(shots.at(5, 1) == 255);
    CHECK(shots.at(6, 1) == 0);
    CHECK(shots.at(7, 1) == 0);
    CHECK(shots.at(8, 1) == 0);
    CHECK(shots.at(14, 1) == 255);
}

TEST_CASE("SFX runs a pattern across servo props and fountains in one group", "[sfx][effect][servo][group]") {
    ShowSpec s;
    s.models = std::string("<model name=\"A\" DisplayAs=\"DmxServo3d\" StartChannel=\"1\" StringType=\"Single Color White\" DmxChannelCount=\"1\" NumServos=\"1\" Bits16=\"0\">"
                           "<Servo1 Channel=\"1\" Drive=\"Pneumatic\" ExtendTime=\"0\" RetractTime=\"0\"/></model>"
                           "<model name=\"B\" DisplayAs=\"DmxServo\" StartChannel=\"2\" StringType=\"Single Color White\" DmxChannelCount=\"2\" NumServos=\"1\" Bits16=\"1\">"
                           "<Servo1 Channel=\"1\" MinLimit=\"1000\" MaxLimit=\"3000\"/></model>");
    s.groups = R"(<modelGroup name="G" models="A,B" layout="minimalGrid" GridSize="400"/>)";
    s.modelElements = { "G" };
    s.effects = { Eff("G", 0, "SFX", 0, 1000, Pal("#FF0000"), "E_CHOICE_SFX_Pattern=Chase,E_SLIDER_SFX_Overlap=0") };
    Rendered r = Render(s);
    REQUIRE(r.rendered);
    // First half: the cylinder is out and the 16 bit servo sits at its min limit.
    CHECK(r.at(5, 0) == 255);
    CHECK((r.at(5, 1) << 8 | r.at(5, 2)) == 1000);
    CHECK(r.at(15, 0) == 0);
    CHECK((r.at(15, 1) << 8 | r.at(15, 2)) > 2500);
}

TEST_CASE("SFX works out an effect's plan once, not on every frame", "[sfx][effect][plan]") {
    ShowSpec s;
    s.models = Fountain(false) + Flame();
    s.groups = R"(<modelGroup name="G" models="F,L" layout="minimalGrid" GridSize="400"/>)";
    s.modelElements = { "G" };
    s.durationMs = 20000;
    s.effects = { Eff("G", 0, "SFX", 0, 20000, Pal("#FF0000"), "E_CHOICE_SFX_Pattern=Wave") };
    const int before = SFXEffect::PlanBuildCount();
    Rendered r = Render(s);
    REQUIRE(r.rendered);
    CHECK(r.at(200, 0) > 0);
    CHECK(SFXEffect::PlanBuildCount() - before <= 2);
}

TEST_CASE("SFX does nothing on a model without heads", "[sfx][effect]") {
    ShowSpec s;
    s.models = SingleLine("M", 1, 10);
    s.effects = { Eff("M", 0, "SFX", 0, 1000, Pal("#FFFFFF"), "E_CHOICE_SFX_Pattern=Steady") };
    Rendered r = Render(s);
    REQUIRE(r.rendered);
    for (int ch = 0; ch < 30; ++ch) {
        CHECK(r.at(10, ch) == 0);
    }
}

TEST_CASE("Each machine tells the SFX effect its limits", "[sfx][model]") {
    ShowSpec s;
    s.models =
        "<model name=\"F\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" EmitterHeads=\"2\" FountainColor=\"1\" FountainValve=\"1\" FountainMinValveCycle=\"120\" EmitterResponse=\"800\" FountainPumpDelay=\"100\"/>"
        "<model name=\"N\" DisplayAs=\"DmxFountain\" StartChannel=\"20\" StringType=\"Single Color White\" EmitterHeads=\"1\" FountainColor=\"0\" FountainValve=\"0\" FountainMinPumpRestart=\"7\"/>"
        "<model name=\"L\" DisplayAs=\"DmxFlame\" StartChannel=\"30\" StringType=\"Single Color White\" EmitterHeads=\"2\" FlameMaxBurn=\"2\" FlameMaxDuty=\"25\"/>"
        "<model name=\"S\" DisplayAs=\"DmxColdSpark\" StartChannel=\"40\" StringType=\"Single Color White\" EmitterHeads=\"1\" ColdSparkFireMode=\"1\" ColdSparkMinTrigger=\"400\" ColdSparkMaxFire=\"12\" ColdSparkMinGap=\"1.5\"/>"
        "<model name=\"V\" DisplayAs=\"DmxColdSpark\" StartChannel=\"50\" StringType=\"Single Color White\" EmitterHeads=\"1\" ColdSparkFireMode=\"0\" ColdSparkMinTrigger=\"400\" ColdSparkMaxFire=\"12\" ColdSparkMinGap=\"1.5\"/>";
    s.modelElements = { "F" };
    s.effects = { Eff("F", 0, "On", 0, 1000, Pal("#FFFFFF"), "") };
    Show show(s);
    REQUIRE(show.result.loaded);
    auto info = [&](const char* name) {
        Model* m = show.ctx->AllModels.GetModel(name);
        REQUIRE(m != nullptr);
        REQUIRE(m->GetSfxHeadCount() > 0);
        return m->GetSfxHeadInfo(0);
    };
    const SfxHeadInfo f = info("F");
    CHECK(f.variable);
    CHECK_FALSE(f.fire);
    CHECK(f.hasValve);
    CHECK(f.hasLights);
    CHECK(f.valve.minCycleMs == 120);
    CHECK(f.minRestartMs == 0);
    CHECK(f.leadMs == 900);
    CHECK(show.ctx->AllModels.GetModel("F")->GetSfxHeadCount() == 2);

    const SfxHeadInfo n = info("N");
    CHECK_FALSE(n.hasValve);
    CHECK_FALSE(n.hasLights);
    CHECK(n.minRestartMs == 7000);

    const SfxHeadInfo l = info("L");
    CHECK(l.fire);
    CHECK_FALSE(l.variable);
    CHECK(l.output.maxOnMs == 2000);
    CHECK(l.output.restMs == 6000); // 2 s on in every 8 is 25%
    CHECK(l.output.dutyWindowMs == 60000);
    CHECK(l.output.dutyMaxOnMs == 15000);

    const SfxHeadInfo c = info("S");
    CHECK(c.fire);
    CHECK_FALSE(c.variable);
    CHECK(c.output.minOnMs == 400);
    CHECK(c.output.maxOnMs == 12000);
    CHECK(c.output.minOffMs == 1500);
    // The machine needs its trigger length and its gap whatever the fire
    // channel does.
    const SfxHeadInfo v = info("V");
    CHECK(v.output.minOnMs == 400);
    CHECK(v.output.minOffMs == 1500);

    CHECK(show.ctx->AllModels.GetModel("F")->GetSfxHeadInfo(-1).leadMs == 0);
    // A pixel model has none.
    ShowSpec p;
    p.models = SingleLine("M", 1, 4);
    Show pix(p);
    CHECK(pix.ctx->AllModels.GetModel("M")->GetSfxHeadCount() == 0);
}

TEST_CASE("A finished render marks the sequence data as changed", "[sfx][render][seqdata]") {
    Show show(Sfx(Fountain(false), "F", "E_CHOICE_SFX_Pattern=Steady"));
    REQUIRE(show.result.rendered);
    const SequenceData& data = show.ctx->GetSeqData();
    const uint64_t before = data.Version();
    CHECK(before != 0);
    CHECK(data.Version() == before);
    REQUIRE(show.ctx->RenderAndWait(60000));
    CHECK(data.Version() != before);
}
