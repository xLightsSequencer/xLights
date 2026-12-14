// DMX fixtures in model groups must render as they always have: a group's
// effects reach a fixture one channel at a time, the same whether or not the
// fixture has colour channels. Each case renders a fixture with colour
// channels and the same fixture with them turned off, and expects the same
// output (and, where the value is known, that value).

#include <algorithm>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "test_gpu_common.h"
#include "test_render_common.h"

namespace {

constexpr int kFrame = 10; // inside a 0-1000 ms effect

// A 12 channel head (RGB on 9-11, dimmer on 12) and a 4 channel floodlight
// (RGB, with a fixed value on 4); the same two with no colour channels.
const std::string kHead = "<model name=\"MH\" DisplayAs=\"DmxMovingHead\" StartChannel=\"1\" StringType=\"Single Color White\" "
                          "DmxChannelCount=\"12\" DmxRedChannel=\"9\" DmxGreenChannel=\"10\" DmxBlueChannel=\"11\" MhDimmerChannel=\"12\" WorldPosX=\"-100\"/>";
const std::string kHeadPlain = "<model name=\"MH\" DisplayAs=\"DmxMovingHead\" StartChannel=\"1\" StringType=\"Single Color White\" "
                               "DmxChannelCount=\"12\" DmxRedChannel=\"0\" DmxGreenChannel=\"0\" DmxBlueChannel=\"0\" MhDimmerChannel=\"12\" WorldPosX=\"-100\"/>";
const std::string kFlood = "<model name=\"FL\" DisplayAs=\"DmxFloodlight\" StartChannel=\"21\" StringType=\"Single Color White\" DmxChannelCount=\"4\" "
                           "DmxRedChannel=\"1\" DmxGreenChannel=\"2\" DmxBlueChannel=\"3\" DmxPresetChannel0=\"4\" DmxPresetValue0=\"200\" DmxPresetDesc0=\"Shutter\" WorldPosX=\"100\"/>";
const std::string kFloodPlain = "<model name=\"FL\" DisplayAs=\"DmxFloodlight\" StartChannel=\"21\" StringType=\"Single Color White\" DmxChannelCount=\"4\" "
                                "DmxRedChannel=\"0\" DmxGreenChannel=\"0\" DmxBlueChannel=\"0\" DmxPresetChannel0=\"4\" DmxPresetValue0=\"200\" DmxPresetDesc0=\"Shutter\" WorldPosX=\"100\"/>";
// A 20 node pixel line between them.
const std::string kLine = "<model name=\"Line\" DisplayAs=\"Single Line\" StartChannel=\"41\" NumStrings=\"1\" NodesPerString=\"20\" StringType=\"RGB Nodes\" WorldPosX=\"0\"/>";

std::string DmxSliders(int count) {
    std::string s;
    for (int i = 1; i <= count; ++i) {
        s += "E_SLIDER_DMX" + std::to_string(i) + "=" + std::to_string(i * 10) + ",";
    }
    return s;
}

std::vector<int> Channels(const renderhelp::Rendered& r, int from, int count) {
    std::vector<int> out;
    for (int c = from; c < from + count; ++c) {
        out.push_back(r.at(kFrame, c));
    }
    return out;
}

const std::vector<int> kHeadDmx = { 10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120 };
const std::vector<int> kFloodDmx = { 10, 20, 30, 40 };

} // namespace

TEST_CASE("The DMX effect on a lower group layer reaches every channel of its fixtures", "[dmx][group][render]") {
    // Nothing on layer 0, so the blended result lands in layer 0's nodes.
    for (bool colour : { true, false }) {
        INFO("colour channels " << colour);
        renderhelp::ShowSpec s;
        s.durationMs = 1500;
        s.models = (colour ? kHead : kHeadPlain) + (colour ? kFlood : kFloodPlain);
        s.groups = R"(<modelGroup name="G" models="MH,FL" layout="minimalGrid" GridSize="400"/>)";
        s.modelElements = { "G" };
        for (const char* style : { "Per Model Default", "Per Model Per Preview" }) {
            INFO(style);
            s.effects = { renderhelp::Eff("G", 1, "DMX", 0, 1000, renderhelp::Pal("#FFFFFF"), DmxSliders(12) + "B_CHOICE_BufferStyle=" + style) };
            auto r = renderhelp::Render(s);
            REQUIRE(r.rendered);
            CHECK(Channels(r, 0, 12) == kHeadDmx);
            CHECK(Channels(r, 20, 4) == kFloodDmx);
        }
    }
}

TEST_CASE("The DMX effect on a group writes every channel in the Per Model styles", "[dmx][group][render]") {
    renderhelp::ShowSpec s;
    s.durationMs = 1500;
    s.models = kHead + kFlood;
    s.groups = R"(<modelGroup name="G" models="MH,FL" layout="minimalGrid" GridSize="400"/>)";
    s.modelElements = { "G" };
    for (const char* style : { "Per Model Default", "Per Model Per Preview", "Per Model Single Line" }) {
        INFO(style);
        s.effects = { renderhelp::Eff("G", 0, "DMX", 0, 1000, renderhelp::Pal("#FFFFFF"), DmxSliders(12) + "B_CHOICE_BufferStyle=" + style) };
        auto r = renderhelp::Render(s);
        REQUIRE(r.rendered);
        CHECK(Channels(r, 0, 12) == kHeadDmx);
        CHECK(Channels(r, 20, 4) == kFloodDmx);
    }
    // with a value-curve sub-buffer, which rebuilds the group's nodes as the
    // effect runs
    const std::string full = "Active=TRUE|Id=ID_VALUECURVE_SubBuffer|Type=Flat|Min=1.00|Max=200.00|P1=100.00|RV=TRUE|";
    s.effects = { renderhelp::Eff("G", 0, "DMX", 0, 1000, renderhelp::Pal("#FFFFFF"),
                                  DmxSliders(12) + "B_CHOICE_BufferStyle=Per Model Default,B_CUSTOM_SubBuffer=0x0x" + full + "x100") };
    auto sub = renderhelp::Render(s);
    REQUIRE(sub.rendered);
    CHECK(Channels(sub, 0, 12) == kHeadDmx);
    CHECK(Channels(sub, 20, 4) == kFloodDmx);
}

TEST_CASE("A group effect blended over a fixture's own effect mixes channel for channel", "[dmx][group][render]") {
    // The head runs its own DMX effect; the group (head, floodlight, line)
    // has an effect too. Row order decides which is on top; both are tried.
    auto run = [](bool colour, const std::vector<std::string>& rows, const std::string& groupEffect, const std::string& groupColour, const std::string& groupSettings) {
        renderhelp::ShowSpec s;
        s.durationMs = 1500;
        s.models = (colour ? kHead : kHeadPlain) + (colour ? kFlood : kFloodPlain) + kLine;
        s.groups = R"(<modelGroup name="G" models="MH,FL,Line" layout="minimalGrid" GridSize="400"/>)";
        s.modelElements = rows;
        s.effects = { renderhelp::Eff("MH", 0, "DMX", 0, 1000, renderhelp::Pal("#FFFFFF"), DmxSliders(12)),
                      renderhelp::Eff("G", 0, groupEffect, 0, 1000, renderhelp::Pal(groupColour), groupSettings) };
        auto r = renderhelp::Render(s);
        REQUIRE(r.rendered);
        return Channels(r, 0, 12);
    };
    for (const auto& rows : std::vector<std::vector<std::string>>{ { "G", "MH" }, { "MH", "G" } }) {
        INFO(rows[0] << " first");
        // a transparent group effect: the head's own values come through
        CHECK(run(true, rows, "Off", "#FFFFFF", "E_CHECKBOX_Off_Transparent=1") == kHeadDmx);
        CHECK(run(false, rows, "Off", "#FFFFFF", "E_CHECKBOX_Off_Transparent=1") == kHeadDmx);
        // a partial mix of red over the head's values
        CHECK(run(true, rows, "On", "#FF0000", "T_SLIDER_EffectLayerMix=50") == run(false, rows, "On", "#FF0000", "T_SLIDER_EffectLayerMix=50"));
    }
}

TEST_CASE("DMX fixtures in a group don't move the group's pixel models", "[dmx][group][render]") {
    auto line = [](bool colour, const std::string& style) {
        renderhelp::ShowSpec s;
        s.durationMs = 1500;
        s.models = (colour ? kHead : kHeadPlain) + (colour ? kFlood : kFloodPlain) + kLine;
        s.groups = R"(<modelGroup name="G" models="MH,Line,FL" layout="minimalGrid" GridSize="400"/>)";
        s.modelElements = { "G" };
        s.effects = { renderhelp::Eff("G", 0, "Bars", 0, 1000, renderhelp::Pal("#FF0000", "#0000FF", "C_BUTTON_Palette3=#00FF00,C_CHECKBOX_Palette3=1"),
                                      "E_SLIDER_Bars_BarCount=3,E_CHOICE_Bars_Direction=Left,E_SLIDER_Bars_Cycles=0,B_CHOICE_BufferStyle=" + style) };
        auto r = renderhelp::Render(s);
        REQUIRE(r.rendered);
        return Channels(r, 40, 60);
    };
    for (const char* style : { "Default", "Per Preview", "Horizontal Stack", "Vertical Stack", "Single Line" }) {
        INFO(style);
        CHECK(line(true, style) == line(false, style));
    }
    // the bars do vary along the line, so the comparison means something
    const auto l = line(false, "Single Line");
    bool varies = false;
    for (size_t i = 3; i < l.size(); ++i) {
        varies = varies || l[i] != l[i % 3];
    }
    CHECK(varies);
}

TEST_CASE("A DMX General with no colour type saved still takes a group effect channel by channel", "[dmx][group][render]") {
    // No DmxColorType or colour channel attributes: loads as RGB on 1-3.
    const std::string gen = "<model name=\"Gen\" DisplayAs=\"DmxGeneral\" StartChannel=\"1\" StringType=\"Single Color White\" DmxChannelCount=\"6\"/>";
    const std::string plain = "<model name=\"Gen\" DisplayAs=\"DmxGeneral\" StartChannel=\"1\" StringType=\"Single Color White\" DmxChannelCount=\"6\" "
                              "DmxRedChannel=\"0\" DmxGreenChannel=\"0\" DmxBlueChannel=\"0\"/>";
    auto run = [&](const std::string& model) {
        renderhelp::ShowSpec s;
        s.durationMs = 1500;
        s.models = model + kLine;
        s.groups = R"(<modelGroup name="G" models="Gen,Line" layout="minimalGrid" GridSize="400"/>)";
        s.modelElements = { "G" };
        s.effects = { renderhelp::Eff("G", 0, "Bars", 0, 1000, renderhelp::Pal("#FF0000", "#808080", "C_BUTTON_Palette3=#400000,C_CHECKBOX_Palette3=1"),
                                      "E_SLIDER_Bars_BarCount=6,E_CHOICE_Bars_Direction=Left,E_SLIDER_Bars_Cycles=0,B_CHOICE_BufferStyle=Single Line") };
        auto r = renderhelp::Render(s);
        REQUIRE(r.rendered);
        return Channels(r, 0, 6);
    };
    const auto a = run(gen);
    CHECK(a == run(plain));
    // channels past the colour ones still get the effect
    CHECK((a[3] != 0 || a[4] != 0 || a[5] != 0));
}

namespace {
// Models whose group slots are one pixel per head or cell, with several
// channels behind each pixel: a 2-head flame (fire, safety per head), a
// 2-cell RGB bar with dimmer and strobe in front, and a double-acting
// cylinder (extend, retract).
struct SlotFixture {
    const char* name;
    std::string xml;
    int start; // 0-based first channel
    int count;
};
const std::vector<SlotFixture> kSlotFixtures = {
    { "Flame", "<model name=\"X\" DisplayAs=\"DmxFlame\" StartChannel=\"1\" StringType=\"Single Color White\" EmitterHeads=\"2\" "
               "EmitterAllowPixelFire=\"1\" EmitterArmMode=\"1\" WorldPosX=\"-100\"/>", 0, 4 },
    { "Light bar", "<model name=\"X\" DisplayAs=\"DmxLightBar\" StartChannel=\"1\" StringType=\"Single Color White\" LightBarColumns=\"2\" "
                   "LightBarCellChannels=\"RGB\" LightBarChannelsBefore=\"DS\" WorldPosX=\"-100\"/>", 0, 8 },
    { "Cylinder", "<model name=\"X\" DisplayAs=\"DmxServo3d\" StartChannel=\"1\" StringType=\"Single Color White\" DmxChannelCount=\"2\" NumServos=\"1\" "
                  "Bits16=\"0\" WorldPosX=\"-100\"><Servo1 Channel=\"1\" Drive=\"Pneumatic Double\" RetractChannel=\"2\"/></model>", 0, 2 },
};
} // namespace

TEST_CASE("A transparent group effect passes a head-slot model's own channels through", "[dmx][group][render]") {
    for (const auto& f : kSlotFixtures) {
        INFO(f.name);
        std::vector<int> own;
        for (int i = 1; i <= f.count; ++i) {
            own.push_back(i * 10);
        }
        for (const auto& rows : std::vector<std::vector<std::string>>{ { "G", "X" }, { "X", "G" } }) {
            INFO(rows[0] << " first");
            renderhelp::ShowSpec s;
            s.durationMs = 1500;
            s.models = f.xml + "<model name=\"Line\" DisplayAs=\"Single Line\" StartChannel=\"41\" NumStrings=\"1\" NodesPerString=\"20\" StringType=\"RGB Nodes\" WorldPosX=\"0\"/>";
            s.groups = R"(<modelGroup name="G" models="X,Line" layout="minimalGrid" GridSize="400"/>)";
            s.modelElements = rows;
            s.effects = { renderhelp::Eff("X", 0, "DMX", 0, 1000, renderhelp::Pal("#FFFFFF"), DmxSliders(f.count)),
                          renderhelp::Eff("G", 0, "Off", 0, 1000, renderhelp::Pal("#FFFFFF"), "E_CHECKBOX_Off_Transparent=1") };
            auto r = renderhelp::Render(s);
            REQUIRE(r.rendered);
            CHECK(Channels(r, f.start, f.count) == own);
        }
    }
}

TEST_CASE("A group effect on a lower layer reaches head-slot models as on the top layer", "[dmx][group][render]") {
    for (const auto& f : kSlotFixtures) {
        INFO(f.name);
        for (const char* style : { "Default", "Per Model Default", "Per Preview" }) {
            INFO(style);
            auto run = [&](int layer) {
                renderhelp::ShowSpec s;
                s.durationMs = 1500;
                s.models = f.xml;
                s.groups = R"(<modelGroup name="G" models="X" layout="minimalGrid" GridSize="400"/>)";
                s.modelElements = { "G" };
                s.effects = { renderhelp::Eff("G", layer, "On", 0, 1000, renderhelp::Pal("#C08040"), std::string("B_CHOICE_BufferStyle=") + style) };
                auto r = renderhelp::Render(s);
                REQUIRE(r.rendered);
                return Channels(r, f.start, f.count);
            };
            const auto top = run(0);
            CHECK(top == run(1));
            CHECK(top != std::vector<int>(f.count, 0));
        }
    }
}

TEST_CASE("A part-transparent group effect mixes a head-slot model's own channels with the effect's", "[dmx][group][render]") {
    for (const auto& f : kSlotFixtures) {
        INFO(f.name);
        auto run = [&](bool ownEffect, const std::string& mix) {
            renderhelp::ShowSpec s;
            s.durationMs = 1500;
            s.models = f.xml;
            s.groups = R"(<modelGroup name="G" models="X" layout="minimalGrid" GridSize="400"/>)";
            s.modelElements = { "X", "G" };
            s.effects = { renderhelp::Eff("G", 0, "On", 0, 1000, renderhelp::Pal("#C08040"), mix) };
            if (ownEffect) {
                s.effects.push_back(renderhelp::Eff("X", 0, "DMX", 0, 1000, renderhelp::Pal("#FFFFFF"), DmxSliders(f.count)));
            }
            auto r = renderhelp::Render(s);
            REQUIRE(r.rendered);
            return Channels(r, f.start, f.count);
        };
        const auto full = run(false, "");
        const auto mixed = run(true, "T_SLIDER_EffectLayerMix=50");
        bool between = true, differs = false;
        for (int i = 0; i < f.count; ++i) {
            const int own = (i + 1) * 10;
            between = between && mixed[i] >= std::min(own, full[i]) && mixed[i] <= std::max(own, full[i]);
            differs = differs || (mixed[i] != own && mixed[i] != full[i]);
        }
        INFO("full " << ::Catch::Detail::stringify(full) << " mixed " << ::Catch::Detail::stringify(mixed));
        CHECK(between);
        CHECK(differs);
    }
}

TEST_CASE("Head-slot models keep their own channels under a transparent group effect with GPU blending", "[dmx][group][render][gpu]") {
    XL_REQUIRE_GPU();
    gpuhelp::GpuPreference keep;
    GPURenderUtils::SetEnabled(true);
    // a big matrix in the group, so the GPU would take the blend
    renderhelp::ShowSpec s;
    s.durationMs = 1500;
    s.models = kSlotFixtures[0].xml + renderhelp::Matrix("M", 101, gpuhelp::kSide, gpuhelp::kSide);
    s.groups = R"(<modelGroup name="G" models="X,M" layout="minimalGrid" GridSize="400"/>)";
    s.modelElements = { "X", "G" };
    s.effects = { renderhelp::Eff("X", 0, "DMX", 0, 1000, renderhelp::Pal("#FFFFFF"), DmxSliders(4)),
                  renderhelp::Eff("G", 0, "Off", 0, 1000, renderhelp::Pal("#FFFFFF"), "E_CHECKBOX_Off_Transparent=1") };
    auto r = renderhelp::Render(s);
    REQUIRE(r.rendered);
    CHECK(Channels(r, 0, 4) == std::vector<int>{ 10, 20, 30, 40 });
}

TEST_CASE("A head-slot group effect over all-zero data blends the same on every frame", "[dmx][group][render]") {
    // A render into fresh data loads the all-zero model-blending input on the
    // first frame only and keeps it; every frame must still blend channel by
    // channel, so a steady effect gives the first frame's values throughout.
    for (const auto& f : kSlotFixtures) {
        INFO(f.name);
        for (const char* mix : { "", "T_SLIDER_EffectLayerMix=50" }) {
            INFO("mix '" << mix << "'");
            renderhelp::ShowSpec s;
            s.durationMs = 1500;
            s.models = f.xml;
            s.groups = R"(<modelGroup name="G" models="X" layout="minimalGrid" GridSize="400"/>)";
            s.modelElements = { "G" };
            s.effects = { renderhelp::Eff("G", 0, "On", 0, 1000, renderhelp::Pal("#C08040"), mix) };
            auto r = renderhelp::Render(s);
            REQUIRE(r.rendered);
            std::vector<int> first;
            for (int c = f.start; c < f.start + f.count; ++c) {
                first.push_back(r.at(0, c));
            }
            CHECK(first != std::vector<int>(f.count, 0));
            for (unsigned int frame = 1; frame < 20; ++frame) {
                INFO("frame " << frame);
                std::vector<int> v;
                for (int c = f.start; c < f.start + f.count; ++c) {
                    v.push_back(r.at(frame, c));
                }
                CHECK(v == first);
            }
        }
    }
}
