// The SFX effect on light bars: each cell is a head whose level is its
// brightness, with a strobe rate for bars that have one.

#include <algorithm>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "test_render_common.h"

#include "effects/RenderableEffect.h"
#include "models/DMX/DmxLightBar.h"
#include "models/Model.h"
#include "models/SfxHead.h"
#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "render/SequenceElements.h"

using namespace renderhelp;

namespace {

std::string Bar(const std::string& attrs, const std::string& name = "B", int start = 1) {
    return "<model name=\"" + name + "\" DisplayAs=\"DmxLightBar\" StartChannel=\"" + std::to_string(start) +
           "\" StringType=\"Single Color White\" LightBarColumns=\"4\" " + attrs + "/>";
}

// The usual LED bar shutter: open 0-9, then a strobe from 1 to 20 Hz.
const std::string kShutter = "DmxShutterRangeType0=\"Open\" DmxShutterRangeMin0=\"0\" DmxShutterRangeMax0=\"9\" "
                             "DmxShutterRangeType1=\"Strobe\" DmxShutterRangeMin1=\"10\" DmxShutterRangeMax1=\"255\" "
                             "DmxShutterRangeFrom1=\"1\" DmxShutterRangeTo1=\"20\" ";

ShowSpec Sfx(const std::string& models, const std::string& model, const std::string& settings, const std::string& palette = "") {
    ShowSpec s;
    s.models = models;
    s.modelElements = { model };
    s.effects = { Eff(model, 0, "SFX", 0, 1000, palette.empty() ? Pal("#FF0000") : palette, settings) };
    return s;
}

} // namespace

TEST_CASE("SFX lights a light bar's cells to the level", "[sfx][effect][lightbar]") {
    // Colour cells with no dimmer: the colour carries the level.
    Rendered full = Render(Sfx(Bar("LightBarCellChannels=\"RGB\""), "B", "E_CHOICE_SFX_Pattern=Steady"));
    REQUIRE(full.rendered);
    Rendered half = Render(Sfx(Bar("LightBarCellChannels=\"RGB\""), "B", "E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_MaxLevel=50"));
    REQUIRE(half.rendered);
    for (int cell = 0; cell < 4; ++cell) {
        INFO("cell " << cell);
        CHECK(full.at(10, cell * 3) == 255);
        CHECK(full.at(10, cell * 3 + 1) == 0);
        CHECK(full.at(10, cell * 3 + 2) == 0);
        CHECK(half.at(10, cell * 3) > 120);
        CHECK(half.at(10, cell * 3) < 136);
    }
    // After the effect: dark.
    ShowSpec early = Sfx(Bar("LightBarCellChannels=\"RGB\""), "B", "E_CHOICE_SFX_Pattern=Steady");
    early.effects = { Eff("B", 0, "SFX", 0, 500, Pal("#FF0000"), "E_CHOICE_SFX_Pattern=Steady") };
    Rendered after = Render(early);
    REQUIRE(after.rendered);
    CHECK(after.at(5, 0) == 255);
    CHECK(after.at(15, 0) == 0);

    // A chase lights one cell at a time.
    Rendered chase = Render(Sfx(Bar("LightBarCellChannels=\"RGB\""), "B", "E_CHOICE_SFX_Pattern=Chase,E_TEXTCTRL_SFX_Cycles=1.0,E_SLIDER_SFX_Overlap=0"));
    REQUIRE(chase.rendered);
    for (int cell = 0; cell < 4; ++cell) {
        INFO("cell " << cell);
        const int mid = cell * 5 + 2;
        CHECK(chase.at(mid, cell * 3) > 200);
        CHECK(chase.at(mid, ((cell + 2) % 4) * 3) == 0);
    }
}

TEST_CASE("SFX uses a light bar's dimmers and holds its other channels", "[sfx][effect][lightbar]") {
    // Before the cells: master dimmer, shutter. Per cell: dimmer, R, G, B.
    const std::string bar = Bar("LightBarCellChannels=\"DRGB\" LightBarChannelsBefore=\"DS\" LightBarDimmerLevel=\"180\" " + kShutter);
    Rendered r = Render(Sfx(bar, "B", "E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_MaxLevel=50"));
    REQUIRE(r.rendered);
    CHECK(r.at(10, 0) == 180); // the master dimmer at the model's level
    CHECK(r.at(10, 1) == 0);   // the shutter open
    for (int cell = 0; cell < 4; ++cell) {
        INFO("cell " << cell);
        const int at = 2 + cell * 4;
        CHECK(r.at(10, at) > 120);
        CHECK(r.at(10, at) < 136);
        // The colour at full: the dimmer carries the level.
        CHECK(r.at(10, at + 1) == 255);
        CHECK(r.at(10, at + 2) == 0);
    }

    // In a wave the cells sit at different levels: each dimmer carries its
    // own, and the colour stays at full under all of them.
    Rendered wave = Render(Sfx(bar, "B", "E_CHOICE_SFX_Pattern=Wave,E_SLIDER_SFX_MinLevel=20"));
    REQUIRE(wave.rendered);
    bool differ = false;
    for (int cell = 0; cell < 4; ++cell) {
        INFO("cell " << cell);
        CHECK(wave.at(7, 2 + cell * 4) > 30);
        CHECK(wave.at(7, 2 + cell * 4 + 1) == 255);
        differ = differ || wave.at(7, 2 + cell * 4) + 20 < wave.at(7, 2);
        differ = differ || wave.at(7, 2 + cell * 4) > wave.at(7, 2) + 20;
    }
    CHECK(differ);

    // White-only cells are lit by their white.
    Rendered w = Render(Sfx(Bar("LightBarCellChannels=\"DW\""), "B", "E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_MaxLevel=50"));
    REQUIRE(w.rendered);
    CHECK(w.at(10, 0) > 120);
    CHECK(w.at(10, 0) < 136);
    CHECK(w.at(10, 1) == 255);
    Rendered plain = Render(Sfx(Bar("LightBarCellChannels=\"W\""), "B", "E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_MaxLevel=50"));
    REQUIRE(plain.rendered);
    CHECK(plain.at(10, 0) > 120);
    CHECK(plain.at(10, 0) < 136);

    // A fixed value (a mode channel) goes out with the cells.
    Rendered mode = Render(Sfx(Bar("LightBarCellChannels=\"RGB\" LightBarChannelsAfter=\"-\" DmxPresetChannel0=\"13\" DmxPresetValue0=\"77\" DmxPresetDesc0=\"Mode\""), "B",
                               "E_CHOICE_SFX_Pattern=Steady"));
    REQUIRE(mode.rendered);
    CHECK(mode.at(10, 12) == 77);

    // With Lights Off the dimmer still carries the level.
    Rendered off = Render(Sfx(bar, "B", "E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Lights=Off"));
    REQUIRE(off.rendered);
    CHECK(off.at(10, 2) == 255);
    CHECK(off.at(10, 3) == 0);
}

TEST_CASE("SFX strobes a light bar at the rate asked for", "[sfx][effect][lightbar][strobe]") {
    const std::string shared = Bar("LightBarCellChannels=\"RGB\" LightBarChannelsBefore=\"S\" " + kShutter);
    Rendered open = Render(Sfx(shared, "B", "E_CHOICE_SFX_Pattern=Steady"));
    REQUIRE(open.rendered);
    CHECK(open.at(10, 0) == 0);
    Rendered slow = Render(Sfx(shared, "B", "E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_Strobe=5"));
    Rendered fast = Render(Sfx(shared, "B", "E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_Strobe=20"));
    REQUIRE(slow.rendered);
    REQUIRE(fast.rendered);
    CHECK(slow.at(10, 0) >= 10);
    CHECK(slow.at(10, 0) < 100);
    CHECK(fast.at(10, 0) == 255);

    // Following the level, a half-level bar flashes at about half the rate.
    Rendered follows = Render(Sfx(shared, "B", "E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_MaxLevel=50,E_SLIDER_SFX_Strobe=20,E_CHECKBOX_SFX_StrobeFollows=1"));
    REQUIRE(follows.rendered);
    CHECK(follows.at(10, 0) > 100);
    CHECK(follows.at(10, 0) < 160);

    // Cells with strobes of their own: only the lit cell's flashes, and the
    // shared shutter stays open.
    const std::string own = Bar("LightBarCellChannels=\"RGBS\" LightBarChannelsBefore=\"S\" " + kShutter);
    Rendered chase = Render(Sfx(own, "B", "E_CHOICE_SFX_Pattern=Chase,E_TEXTCTRL_SFX_Cycles=1.0,E_SLIDER_SFX_Overlap=0,E_SLIDER_SFX_Strobe=20"));
    REQUIRE(chase.rendered);
    CHECK(chase.at(2, 0) == 0);
    CHECK(chase.at(2, 1 + 3) == 255);
    CHECK(chase.at(2, 1 + 2 * 4 + 3) == 0);
    // The same while the last cell is the one lit.
    CHECK(chase.at(17, 0) == 0);
    CHECK(chase.at(17, 1 + 3 * 4 + 3) == 255);
    CHECK(chase.at(17, 1 + 3) == 0);
}

TEST_CASE("SFX orders a turned light bar's cells by where they end up", "[sfx][effect][lightbar][order]") {
    // The cell (0-3) lit in each quarter of a one-lap chase from the bottom up.
    auto turns = [](const std::string& turn) {
        Rendered r = Render(Sfx(Bar("LightBarCellChannels=\"RGB\" ScaleX=\"400\" ScaleY=\"40\" ScaleZ=\"40\" " + turn), "B",
                                "E_CHOICE_SFX_Pattern=Chase,E_TEXTCTRL_SFX_Cycles=1.0,E_SLIDER_SFX_Overlap=0,E_CHOICE_SFX_Order=Bottom To Top"));
        REQUIRE(r.rendered);
        std::vector<int> order;
        for (const int f : { 2, 7, 12, 17 }) {
            int lit = -1;
            for (int cell = 0; cell < 4; ++cell) {
                if (r.at(f, cell * 3) > 100) {
                    lit = cell;
                }
            }
            order.push_back(lit);
        }
        return order;
    };
    // Lying flat the cells are level, so they keep their own order.
    CHECK(turns("") == std::vector<int>{ 0, 1, 2, 3 });
    // Stood on one end or the other, the bottom cell goes first.
    const std::vector<int> up = turns("RotateZ=\"90\"");
    const std::vector<int> down = turns("RotateZ=\"-90\"");
    INFO("up " << up[0] << up[1] << up[2] << up[3] << " down " << down[0] << down[1] << down[2] << down[3]);
    CHECK(up != down);
    CHECK(std::vector<int>(up.rbegin(), up.rend()) == down);
    CHECK((up == std::vector<int>{ 0, 1, 2, 3 } || down == std::vector<int>{ 0, 1, 2, 3 }));
}

TEST_CASE("SFX with its lights off still shows the level on a light bar", "[sfx][effect][lightbar]") {
    // The cells have no dimmer: their colour is the level.
    Rendered r = Render(Sfx(Bar("LightBarCellChannels=\"RGB\""), "B", "E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_MaxLevel=50,E_CHOICE_SFX_Lights=Off", Pal("#FF0000")));
    REQUIRE(r.rendered);
    for (int ch = 0; ch < 12; ++ch) {
        INFO("channel " << ch + 1);
        CHECK(std::abs((int)r.at(5, ch) - 128) <= 1);
    }
}

TEST_CASE("Check Sequence reports a light bar swung faster than its flash limit", "[sfx][effect][lightbar][check][flashlimit]") {
    auto check = [](const std::string& settings) {
        ShowSpec s = Sfx(Bar("LightBarCellChannels=\"RGB\" LightBarMaxFlashRate=\"3\""), "B", settings);
        Show show(s);
        REQUIRE(show.result.loaded);
        Effect* e = show.ctx->GetSequenceElements().GetElement("B")->GetEffectLayer(0)->GetEffect(0);
        REQUIRE(e != nullptr);
        std::string all;
        for (const auto& line : show.ctx->GetEffectManager().GetEffect("SFX")->CheckEffectSettings(e->GetSettings(), nullptr, show.ctx->AllModels.GetModel("B"), e, false)) {
            all += line + "\n";
        }
        return all;
    };
    // Ten swings in the second between 5% and full, never dark.
    const std::string fast = check("E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_MinLevel=5,E_TEXTCTRL_SFX_Cycles=10.0");
    INFO(fast);
    CHECK(fast.find("about 10 times a second without going dark") != std::string::npos);
    CHECK(check("E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_MinLevel=5,E_TEXTCTRL_SFX_Cycles=2.0").find("without going dark") == std::string::npos);
    CHECK(check("E_CHOICE_SFX_Pattern=Steady").find("without going dark") == std::string::npos);
}

TEST_CASE("A light bar's shared shutter flashes whichever cell is lit", "[sfx][effect][lightbar][strobe]") {
    // One shutter before four RGB cells; a chase lights one cell at a time.
    const std::string bar = Bar("LightBarCellChannels=\"RGB\" LightBarChannelsBefore=\"S\" " + kShutter);
    Rendered chase = Render(Sfx(bar, "B", "E_CHOICE_SFX_Pattern=Chase,E_TEXTCTRL_SFX_Cycles=1.0,E_SLIDER_SFX_Overlap=0,E_SLIDER_SFX_Strobe=20"));
    REQUIRE(chase.rendered);
    Rendered steady = Render(Sfx(bar, "B", "E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_Strobe=20"));
    REQUIRE(steady.rendered);
    REQUIRE(steady.at(5, 0) >= 10);
    // The first cell's turn, the last cell dark: still flashing.
    CHECK(chase.at(2, 1) > 0);
    CHECK(chase.at(2, 0) == steady.at(5, 0));
    CHECK(chase.at(17, 0) == steady.at(5, 0));
}

TEST_CASE("A light bar cell aimed at the middle of its tilt goes there, not to Tilt Hold", "[sfx][effect][lightbar]") {
    // Five cells, each with a tilt after its colour; Tilt Hold 40.
    const std::string bar = "<model name=\"B\" DisplayAs=\"DmxLightBar\" StartChannel=\"1\" StringType=\"Single Color White\" LightBarColumns=\"5\" "
                            "LightBarCellChannels=\"RGBT\" LightBarTiltHold=\"40\"/>";
    Rendered fan = Render(Sfx(bar, "B", "E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Aim=Fan,E_SLIDER_SFX_AimRange=100"));
    REQUIRE(fan.rendered);
    // The middle cell of a fan stays at the middle.
    for (const int f : { 3, 8, 13 }) {
        CHECK(std::abs((int)fan.at(f, 2 * 4 + 3) - 128) <= 1);
    }
    Rendered none = Render(Sfx(bar, "B", "E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Aim=Fan,E_SLIDER_SFX_AimRange=0"));
    REQUIRE(none.rendered);
    CHECK(std::abs((int)none.at(5, 3) - 128) <= 1);
    // Not aimed, the cells hold.
    Rendered fixed = Render(Sfx(bar, "B", "E_CHOICE_SFX_Pattern=Steady"));
    REQUIRE(fixed.rendered);
    CHECK(fixed.at(5, 3) == 40);
}

TEST_CASE("SFX tilts a light bar with the aim", "[sfx][effect][lightbar]") {
    const std::string bar = Bar("LightBarCellChannels=\"RGB\" LightBarChannelsBefore=\"T\"");
    Rendered fixed = Render(Sfx(bar, "B", "E_CHOICE_SFX_Pattern=Steady"));
    REQUIRE(fixed.rendered);
    CHECK(fixed.at(5, 0) == 128); // the model's hold value
    Rendered sweep = Render(Sfx(bar, "B", "E_CHOICE_SFX_Pattern=Steady,E_CHOICE_SFX_Aim=Sweep,E_SLIDER_SFX_AimRange=100"));
    REQUIRE(sweep.rendered);
    int lo = 255;
    int hi = 0;
    for (int f = 0; f < 20; ++f) {
        lo = std::min<int>(lo, sweep.at(f, 0));
        hi = std::max<int>(hi, sweep.at(f, 0));
    }
    CHECK(lo < 40);
    CHECK(hi > 215);
}

TEST_CASE("SFX drives a light bar in a group beside other heads", "[sfx][effect][lightbar]") {
    ShowSpec s;
    // 2 nozzles (height only) on channels 1-2, the bar's 12 from 3.
    s.models = "<model name=\"F\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" EmitterHeads=\"2\" "
               "FountainColor=\"0\" EmitterResponse=\"0\"/>" +
               Bar("LightBarCellChannels=\"RGB\"", "B", 3);
    s.groups = R"(<modelGroup name="G" models="F,B" layout="minimalGrid" GridSize="400"/>)";
    s.modelElements = { "G" };
    s.effects = { Eff("G", 0, "SFX", 0, 1000, Pal("#00FF00"), "E_CHOICE_SFX_Pattern=Steady") };
    Rendered r = Render(s);
    REQUIRE(r.rendered);
    CHECK(r.at(10, 0) == 255);
    CHECK(r.at(10, 1) == 255);
    for (int cell = 0; cell < 4; ++cell) {
        INFO("cell " << cell);
        CHECK(r.at(10, 2 + cell * 3) == 0);
        CHECK(r.at(10, 2 + cell * 3 + 1) == 255);
    }
}

TEST_CASE("A light bar describes its cells as SFX heads", "[sfx][lightbar]") {
    ShowSpec s;
    s.models = Bar("LightBarCellChannels=\"RGBT\" LightBarChannelsBefore=\"S\" " + kShutter) + Bar("LightBarCellChannels=\"W\"", "W", 100);
    s.modelElements = { "B" };
    Show show(s, BuildXsq(s));
    const Model* b = show.ctx->AllModels.GetModel("B");
    const Model* w = show.ctx->AllModels.GetModel("W");
    REQUIRE(b != nullptr);
    REQUIRE(w != nullptr);
    CHECK(b->GetSfxHeadCount() == 4);
    const SfxHeadInfo info = b->GetSfxHeadInfo(1);
    CHECK(info.variable);
    CHECK(info.lightOutput);
    CHECK(info.hasLights);
    CHECK(info.hasTilt);
    CHECK(info.hasStrobe);
    CHECK_FALSE(info.fire);
    CHECK(b->GetSfxHeadInfo(0).x < b->GetSfxHeadInfo(3).x);
    const SfxHeadInfo white = w->GetSfxHeadInfo(0);
    CHECK_FALSE(white.hasLights);
    CHECK_FALSE(white.hasTilt);
    CHECK_FALSE(white.hasStrobe);
    // A shutter that only opens and closes has no rate to set.
    ShowSpec plain;
    plain.models = Bar("LightBarCellChannels=\"RGB\" LightBarChannelsBefore=\"S\"");
    plain.modelElements = { "B" };
    Show other(plain, BuildXsq(plain));
    REQUIRE(other.ctx->AllModels.GetModel("B") != nullptr);
    CHECK_FALSE(other.ctx->AllModels.GetModel("B")->GetSfxHeadInfo(0).hasStrobe);
}

TEST_CASE("A light bar's flash-rate limit holds the SFX strobe and its flashes", "[sfx][effect][lightbar][strobe][flashlimit]") {
    const std::string free = Bar("LightBarCellChannels=\"RGB\" LightBarChannelsBefore=\"S\" " + kShutter);
    const std::string held = Bar("LightBarCellChannels=\"RGB\" LightBarChannelsBefore=\"S\" LightBarMaxFlashRate=\"3\" " + kShutter);
    // 20 a second asked for: the limited bar gets what 3 a second asks for.
    Rendered three = Render(Sfx(free, "B", "E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_Strobe=3"));
    Rendered fast = Render(Sfx(free, "B", "E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_Strobe=20"));
    Rendered capped = Render(Sfx(held, "B", "E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_Strobe=20"));
    REQUIRE(three.rendered);
    REQUIRE(fast.rendered);
    REQUIRE(capped.rendered);
    CHECK(fast.at(10, 0) == 255);
    CHECK(three.at(10, 0) >= 10);
    CHECK(three.at(10, 0) < 60);
    CHECK(capped.at(10, 0) == three.at(10, 0));
    // Under the limit nothing changes.
    Rendered under = Render(Sfx(held, "B", "E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_Strobe=2"));
    Rendered two = Render(Sfx(free, "B", "E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_Strobe=2"));
    REQUIRE(under.rendered);
    REQUIRE(two.rendered);
    CHECK(under.at(10, 0) == two.at(10, 0));

    // Cells switched on and off count as flashes: five shots in the second
    // light a free cell five times and a limited one at most three.
    auto starts = [](const Rendered& r) {
        int n = r.at(0, 1) > 0 ? 1 : 0;
        for (int f = 1; f < 20; ++f) {
            n += r.at(f, 1) > 0 && r.at(f - 1, 1) == 0 ? 1 : 0;
        }
        return n;
    };
    const std::string chase = "E_CHOICE_SFX_Pattern=Shot,E_CHOICE_SFX_ShotOrder=All,E_TEXTCTRL_SFX_Cycles=5.0,E_SLIDER_SFX_ShotMs=100";
    Rendered quick = Render(Sfx(free, "B", chase));
    Rendered slowed = Render(Sfx(held, "B", chase));
    REQUIRE(quick.rendered);
    REQUIRE(slowed.rendered);
    CHECK(starts(quick) == 5);
    CHECK(starts(slowed) <= 3);
    CHECK(starts(slowed) >= 1);

    // The head says so.
    ShowSpec s;
    s.models = held;
    s.modelElements = { "B" };
    s.effects = { Eff("B", 0, "SFX", 0, 1000, Pal("#FF0000"), "E_CHOICE_SFX_Pattern=Steady,E_SLIDER_SFX_Strobe=20") };
    Show show(s);
    Model* b = show.ctx->AllModels.GetModel("B");
    REQUIRE(b != nullptr);
    CHECK(b->GetSfxHeadInfo(0).strobeMaxHz == 3.0f);
    CHECK(b->GetSfxHeadInfo(0).output.minCycleMs == 334);

    // And Check Sequence reports the strobe it held back.
    Effect* e = show.ctx->GetSequenceElements().GetElement("B")->GetEffectLayer(0)->GetEffect(0);
    REQUIRE(e != nullptr);
    std::string all;
    for (const auto& line : show.ctx->GetEffectManager().GetEffect("SFX")->CheckEffectSettings(e->GetSettings(), nullptr, b, e, false)) {
        all += line + "\n";
    }
    INFO(all);
    CHECK(all.find("20 flashes a second, more than the 3 that 'B' allows") != std::string::npos);
}
