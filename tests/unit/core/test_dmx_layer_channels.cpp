// A layer's "DMX Channels" setting: a layer can drive only the output
// (heights, fire, valves) or only the lights of channel-node models, and
// the other channels come from the layers below.

#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "test_gpu_common.h"
#include "test_render_common.h"

namespace {

constexpr int kFrame = 10; // inside a 0-1000 ms effect

// Two nozzles, each height then red, green, blue.
const std::string kFountain = "<model name=\"X\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" "
                              "EmitterHeads=\"2\" FountainColor=\"1\" WorldPosX=\"-100\"/>";
const std::string kLine = "<model name=\"Line\" DisplayAs=\"Single Line\" StartChannel=\"41\" NumStrings=\"1\" NodesPerString=\"20\" "
                          "StringType=\"RGB Nodes\" WorldPosX=\"100\"/>";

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

// The fountain's own DMX effect (10..80) on layer 1, and a red On on layer
// 0 of `top` set to drive `channels`.
renderhelp::Rendered Run(const std::string& top, const std::string& channels, const std::string& style, bool blending = true) {
    renderhelp::ShowSpec s;
    s.durationMs = 1500;
    s.modelBlending = blending;
    s.models = kFountain + kLine;
    s.groups = R"(<modelGroup name="G" models="X,Line" layout="minimalGrid" GridSize="400"/>)";
    // Later rows blend over earlier ones.
    s.modelElements = { "X", "G" };
    std::string settings = "B_CHOICE_BufferStyle=" + style;
    if (!channels.empty()) {
        settings += ",T_CHOICE_DMXChannels=" + channels;
    }
    s.effects = { renderhelp::Eff("X", 1, "DMX", 0, 1000, renderhelp::Pal("#FFFFFF"), DmxSliders(8)),
                  renderhelp::Eff(top, 0, "On", 0, 1000, renderhelp::Pal("#FF0000"), settings) };
    auto r = renderhelp::Render(s);
    REQUIRE(r.rendered);
    return r;
}

} // namespace

TEST_CASE("A layer set to Lights Only colours the lights and leaves the heights to the layers below", "[dmx][layerchannels][render]") {
    const auto r = Run("X", "Lights Only", "Per Head");
    CHECK(Channels(r, 0, 8) == std::vector<int>{ 10, 255, 0, 0, 50, 255, 0, 0 });
}

TEST_CASE("A layer set to Output Only drives the heights and leaves the lights to the layers below", "[dmx][layerchannels][render]") {
    const auto r = Run("X", "Output Only", "Per Head");
    CHECK(Channels(r, 0, 8) == std::vector<int>{ 255, 20, 30, 40, 255, 60, 70, 80 });
}

TEST_CASE("A layer driving all channels covers the layers below", "[dmx][layerchannels][render]") {
    const auto all = Run("X", "", "Per Head");
    CHECK(Channels(all, 0, 8) == std::vector<int>{ 255, 255, 0, 0, 255, 255, 0, 0 });
    CHECK(Channels(Run("X", "All", "Per Head"), 0, 8) == Channels(all, 0, 8));
}

TEST_CASE("Lights Only works on a group and leaves its pixel models alone", "[dmx][layerchannels][group][render]") {
    for (const char* style : { "Default", "Per Model Default" }) {
        INFO(style);
        const auto r = Run("G", "Lights Only", style);
        const auto ch = Channels(r, 0, 8);
        CHECK(ch[0] == 10);
        CHECK(ch[4] == 50);
        CHECK(ch[1] == 255);
        CHECK(ch[5] == 255);
        // The pixel line takes the effect as usual.
        CHECK(Channels(r, 40, 3) == std::vector<int>{ 255, 0, 0 });
    }
}

TEST_CASE("Lights Only on a model's only layer leaves its other channels off", "[dmx][layerchannels][render]") {
    renderhelp::ShowSpec s;
    s.durationMs = 1500;
    s.models = kFountain;
    s.modelElements = { "X" };
    s.effects = { renderhelp::Eff("X", 0, "On", 0, 1000, renderhelp::Pal("#00FF00"), "B_CHOICE_BufferStyle=Per Head,T_CHOICE_DMXChannels=Lights Only") };
    auto r = renderhelp::Render(s);
    REQUIRE(r.rendered);
    CHECK(Channels(r, 0, 8) == std::vector<int>{ 0, 0, 255, 0, 0, 0, 255, 0 });
}

TEST_CASE("Without model blending a filtered layer leaves the other channels to earlier rows", "[dmx][layerchannels][group][render]") {
    for (const char* style : { "Default", "Per Model Default" }) {
        INFO(style);
        const auto lights = Run("G", "Lights Only", style, false);
        CHECK(Channels(lights, 0, 8) == std::vector<int>{ 10, 255, 0, 0, 50, 255, 0, 0 });
        CHECK(Channels(lights, 40, 3) == std::vector<int>{ 255, 0, 0 });
        const auto output = Run("G", "Output Only", style, false);
        CHECK(Channels(output, 0, 8) == std::vector<int>{ 255, 20, 30, 40, 255, 60, 70, 80 });
        CHECK(Channels(output, 40, 3) == std::vector<int>{ 255, 0, 0 });
        // A row driving everything still replaces the earlier one.
        CHECK(Channels(Run("G", "All", style, false), 0, 8) == std::vector<int>{ 255, 255, 0, 0, 255, 255, 0, 0 });
    }
}

TEST_CASE("Without model blending, layers that drive both parts between them replace earlier rows", "[dmx][layerchannels][group][render]") {
    renderhelp::ShowSpec s;
    s.durationMs = 1500;
    s.modelBlending = false;
    s.models = kFountain + kLine;
    s.groups = R"(<modelGroup name="G" models="X,Line" layout="minimalGrid" GridSize="400"/>)";
    s.modelElements = { "X", "G" };
    // The Lights Only layer ends first, so the lights then come from the row below.
    s.effects = { renderhelp::Eff("X", 0, "DMX", 0, 1000, renderhelp::Pal("#FFFFFF"), DmxSliders(8)),
                  renderhelp::Eff("G", 0, "On", 0, 700, renderhelp::Pal("#00FF00"), "T_CHOICE_DMXChannels=Lights Only"),
                  renderhelp::Eff("G", 1, "On", 0, 1000, renderhelp::Pal("#FF0000"), "T_CHOICE_DMXChannels=Output Only") };
    auto r = renderhelp::Render(s);
    REQUIRE(r.rendered);
    CHECK(Channels(r, 0, 8) == std::vector<int>{ 255, 0, 255, 0, 255, 0, 255, 0 });
    CHECK(r.at(16, 0) == 255);
    CHECK(r.at(16, 1) == 20);
    CHECK(r.at(16, 6) == 70);
}

TEST_CASE("Output Only works when the GPU would blend the group", "[dmx][layerchannels][group][render][gpu]") {
    XL_REQUIRE_GPU();
    gpuhelp::GpuPreference keep;
    GPURenderUtils::SetEnabled(true);
    // A big matrix in the group, so the GPU would take the blend. Green on
    // layer 1 lights the nozzles; a dim red on layer 0 drives only the
    // heights, so the lights stay green.
    renderhelp::ShowSpec s;
    s.durationMs = 1500;
    s.models = kFountain + renderhelp::Matrix("M", 101, gpuhelp::kSide, gpuhelp::kSide);
    s.groups = R"(<modelGroup name="G" models="X,M" layout="minimalGrid" GridSize="400"/>)";
    s.modelBlending = false; // model blending would take the CPU blend anyway
    s.modelElements = { "G" };
    s.effects = { renderhelp::Eff("G", 1, "On", 0, 1000, renderhelp::Pal("#00FF00"), ""),
                  renderhelp::Eff("G", 0, "On", 0, 1000, renderhelp::Pal("#400000"), "T_CHOICE_DMXChannels=Output Only") };
    auto r = renderhelp::Render(s);
    REQUIRE(r.rendered);
    const auto ch = Channels(r, 0, 8);
    CHECK(ch[1] == 0);
    CHECK(ch[2] == 255);
    CHECK(ch[5] == 0);
    CHECK(ch[6] == 255);
    CHECK(ch[0] < 255);
}
