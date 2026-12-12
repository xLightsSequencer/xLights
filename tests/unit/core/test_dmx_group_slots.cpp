// Moving heads, floodlights and other DMX fixtures with colour channels are
// one pixel in a model group: a pixel effect on the group gives each fixture
// what the same effect on the fixture alone gives it (its colour, its fixed
// channels, 0 on pan, tilt and the rest) instead of writing the colour into
// every channel. The DMX effect on a group keeps writing every channel in the
// Per Model styles.

#include <algorithm>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "diagnostics/CheckSequenceReport.h"
#include "diagnostics/SequenceChecker.h"
#include "models/DMX/DmxModel.h"
#include "render/SequenceElements.h"
#include "test_dmx2_support.h"
#include "test_render_common.h"

namespace {

constexpr int kFrame = 10; // inside a 0-1000 ms effect

// A 12 channel head (RGB on 9-11, dimmer on 12) on the left, and a 4 channel
// floodlight (RGB, shutter) on the right with its shutter held by a fixed
// channel.
const std::string kHead = "<model name=\"MH\" DisplayAs=\"DmxMovingHead\" StartChannel=\"1\" StringType=\"Single Color White\" "
                          "DmxChannelCount=\"12\" DmxRedChannel=\"9\" DmxGreenChannel=\"10\" DmxBlueChannel=\"11\" MhDimmerChannel=\"12\" WorldPosX=\"-100\"/>";
const std::string kFlood = "<model name=\"FL\" DisplayAs=\"DmxFloodlight\" StartChannel=\"21\" StringType=\"Single Color White\" DmxChannelCount=\"4\" "
                           "DmxRedChannel=\"1\" DmxGreenChannel=\"2\" DmxBlueChannel=\"3\" DmxPresetChannel0=\"4\" DmxPresetValue0=\"200\" DmxPresetDesc0=\"Shutter\" WorldPosX=\"100\"/>";
// A colour wheel head: wheel on 5, its dimmer on 6.
const std::string kWheel = "<model name=\"WH\" DisplayAs=\"DmxMovingHeadAdv\" StartChannel=\"31\" StringType=\"Single Color White\" DmxChannelCount=\"8\" "
                           "DmxColorType=\"1\" DmxColorWheelChannel=\"5\" DmxDimmerChannel=\"6\" "
                           "DmxColorWheelDMX0=\"5\" DmxColorWheelColor0=\"#FF0000\" DmxColorWheelDMX1=\"15\" DmxColorWheelColor1=\"#00FF00\" "
                           "DmxColorWheelDMX2=\"25\" DmxColorWheelColor2=\"#0000FF\" WorldPosX=\"200\"/>";
const std::string kGroup = R"(<modelGroup name="G" models="MH,FL,WH" layout="minimalGrid" GridSize="400"/>)";

renderhelp::ShowSpec Spec(const std::vector<std::string>& rows, std::vector<renderhelp::EffectSpec> effects) {
    renderhelp::ShowSpec s;
    s.durationMs = 1500;
    s.models = kHead + kFlood + kWheel;
    s.groups = kGroup;
    s.modelElements = rows;
    s.effects = std::move(effects);
    return s;
}

std::vector<int> Channels(const renderhelp::Rendered& r, int from, int count) {
    std::vector<int> out;
    for (int c = from; c < from + count; ++c) {
        out.push_back(r.at(kFrame, c));
    }
    return out;
}

} // namespace

TEST_CASE("A pixel effect on a group gives each DMX fixture what it gives the fixture alone", "[dmx][group][render]") {
    for (const char* colour : { "#204060", "#00FF00", "#FFFFFF" }) {
        for (const char* style : { "Default", "Per Preview", "Single Line", "Horizontal Per Model" }) {
            INFO(colour << " " << style);
            const std::string settings = std::string("B_CHOICE_BufferStyle=") + style;
            auto group = renderhelp::Render(Spec({ "G" }, { renderhelp::Eff("G", 0, "On", 0, 1000, renderhelp::Pal(colour), settings) }));
            REQUIRE(group.rendered);
            for (const char* m : { "MH", "FL", "WH" }) {
                INFO(m);
                auto alone = renderhelp::Render(Spec({ m }, { renderhelp::Eff(m, 0, "On", 0, 1000, renderhelp::Pal(colour), "") }));
                REQUIRE(alone.rendered);
                const int from = std::string(m) == "MH" ? 0 : std::string(m) == "FL" ? 20 : 30;
                const int count = std::string(m) == "MH" ? 12 : std::string(m) == "FL" ? 4 : 8;
                CHECK(Channels(group, from, count) == Channels(alone, from, count));
            }
        }
    }
    // and those are the colour channels and the fixed channel, nothing else
    auto r = renderhelp::Render(Spec({ "G" }, { renderhelp::Eff("G", 0, "On", 0, 1000, renderhelp::Pal("#204060"), "") }));
    CHECK(Channels(r, 0, 12) == std::vector<int>{ 0, 0, 0, 0, 0, 0, 0, 0, 0x20, 0x40, 0x60, 0 });
    CHECK(Channels(r, 20, 4) == std::vector<int>{ 0x20, 0x40, 0x60, 200 });
}

TEST_CASE("Group slots sit where the fixtures are", "[dmx][group][render]") {
    // One red bar and one blue bar across the group: the left head gets red,
    // the floodlight on the right blue.
    for (const char* style : { "Default", "Per Preview" }) {
        INFO(style);
        auto r = renderhelp::Render(Spec({ "G" }, { renderhelp::Eff("G", 0, "Bars", 0, 1000, renderhelp::Pal("#FF0000", "#0000FF"),
                                                                    std::string("E_SLIDER_Bars_BarCount=1,E_CHOICE_Bars_Direction=Left,E_SLIDER_Bars_Cycles=0,B_CHOICE_BufferStyle=") + style) }));
        REQUIRE(r.rendered);
        CHECK(Channels(r, 8, 3) == std::vector<int>{ 255, 0, 0 });
        CHECK(Channels(r, 20, 3) == std::vector<int>{ 0, 0, 255 });
    }
}

TEST_CASE("The DMX effect on a group still writes every channel in the Per Model styles", "[dmx][group][render]") {
    std::string dmx;
    for (int i = 1; i <= 12; ++i) {
        dmx += "E_SLIDER_DMX" + std::to_string(i) + "=" + std::to_string(i * 10) + ",";
    }
    for (const char* style : { "Per Model Default", "Per Model Per Preview", "Per Model Single Line" }) {
        INFO(style);
        auto r = renderhelp::Render(Spec({ "G" }, { renderhelp::Eff("G", 0, "DMX", 0, 1000, renderhelp::Pal("#FFFFFF"), dmx + "B_CHOICE_BufferStyle=" + style) }));
        REQUIRE(r.rendered);
        CHECK(Channels(r, 0, 12) == std::vector<int>{ 10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120 });
        CHECK(Channels(r, 20, 4) == std::vector<int>{ 10, 20, 30, 40 });
        CHECK(Channels(r, 30, 8) == std::vector<int>{ 10, 20, 30, 40, 50, 60, 70, 80 });
    }
    // with a value-curve sub-buffer, which rebuilds the group's nodes as the
    // effect runs
    {
        const std::string full = "Active=TRUE|Id=ID_VALUECURVE_SubBuffer|Type=Flat|Min=1.00|Max=200.00|P1=100.00|RV=TRUE|";
        auto sub = renderhelp::Render(Spec({ "G" }, { renderhelp::Eff("G", 0, "DMX", 0, 1000, renderhelp::Pal("#FFFFFF"),
                                                                      dmx + "B_CHOICE_BufferStyle=Per Model Default,B_CUSTOM_SubBuffer=0x0x" + full + "x100") }));
        REQUIRE(sub.rendered);
        CHECK(Channels(sub, 0, 12) == std::vector<int>{ 10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120 });
        CHECK(Channels(sub, 20, 4) == std::vector<int>{ 10, 20, 30, 40 });
    }
    // a group whose own layout is Per Model Default, with the Default style
    auto spec = Spec({ "G" }, { renderhelp::Eff("G", 0, "DMX", 0, 1000, renderhelp::Pal("#FFFFFF"), dmx + "B_CHOICE_BufferStyle=Default") });
    spec.groups = R"(<modelGroup name="G" models="MH,FL,WH" layout="perModelDefault" GridSize="400"/>)";
    auto r = renderhelp::Render(spec);
    REQUIRE(r.rendered);
    CHECK(Channels(r, 0, 12) == std::vector<int>{ 10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120 });
    CHECK(Channels(r, 20, 4) == std::vector<int>{ 10, 20, 30, 40 });
}

TEST_CASE("Layers of different styles on a group blend channel for channel", "[dmx][group][render]") {
    // The DMX effect in Per Model Default on top of a colour wash in Default:
    // every DMX value is lit, so it covers the layer below on every channel.
    std::string dmx;
    for (int i = 1; i <= 12; ++i) {
        dmx += "E_SLIDER_DMX" + std::to_string(i) + "=" + std::to_string(i * 10) + ",";
    }
    auto r = renderhelp::Render(Spec({ "G" }, { renderhelp::Eff("G", 0, "DMX", 0, 1000, renderhelp::Pal("#FFFFFF"), dmx + "B_CHOICE_BufferStyle=Per Model Default"),
                                                renderhelp::Eff("G", 1, "On", 0, 1000, renderhelp::Pal("#204060"), "B_CHOICE_BufferStyle=Default") }));
    REQUIRE(r.rendered);
    CHECK(Channels(r, 0, 12) == std::vector<int>{ 10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120 });
    CHECK(Channels(r, 20, 4) == std::vector<int>{ 10, 20, 30, 40 });
}

TEST_CASE("A DMX fixture with colour channels is one pixel in a group, with every channel on it", "[dmx][group]") {
    dmx2::Show show;
    auto* plain = dynamic_cast<DmxModel*>(show.Add("<model name=\"Gen\" DisplayAs=\"DmxGeneral\" StartChannel=\"1\" StringType=\"Single Color White\" DmxChannelCount=\"4\" DmxRedChannel=\"0\" DmxGreenChannel=\"0\" DmxBlueChannel=\"0\"/>"));
    auto* head = dynamic_cast<DmxModel*>(show.Add(kHead));
    REQUIRE(plain != nullptr);
    REQUIRE(head != nullptr);
    CHECK_FALSE(plain->HasGroupSlot());
    CHECK(plain->GetGroupHeadCount() == 0);
    CHECK(head->HasGroupSlot());
    CHECK(head->GetGroupHeadCount() == 1);

    std::vector<NodeBaseClassPtr> nodes;
    int w = 0, h = 0;
    plain->InitGroupMemberNodes("Default", "2D", "None", nodes, w, h, 0);
    CHECK(nodes.size() == 4);
    CHECK(w * h == 4);
    nodes.clear();
    // Every style of a model has the same nodes in the same order, so a
    // group can blend layers of different styles node for node.
    head->InitGroupMemberNodes("Default", "2D", "None", nodes, w, h, 0);
    REQUIRE(nodes.size() == 12);
    CHECK(w == 1);
    CHECK(h == 1);
    for (size_t i = 0; i < nodes.size(); ++i) {
        CHECK(nodes[i]->ActChan == i);
        CHECK(nodes[i]->Coords[0].bufX == 0);
    }
    {
        // a Per Model buffer is the fixture's own buffer: one pixel a channel
        Model::PerModelBuildScope perModel;
        CHECK(head->GetGroupHeadCount() == 0);
        nodes.clear();
        head->InitGroupMemberNodes("Default", "2D", "None", nodes, w, h, 0);
        CHECK(nodes.size() == 12);
        CHECK(w * h == 12);
    }
    CHECK_FALSE(Model::InPerModelBuild());
}

TEST_CASE("Moving heads with colour mix with pixel models in a group without a DMX warning", "[dmx][group][check][sequencechecker]") {
    auto groupWarnings = [](const std::string& members) {
        dmx2::Show show;
        show.Add(kHead);
        show.Add("<model name=\"Gen\" DisplayAs=\"DmxGeneral\" StartChannel=\"41\" StringType=\"Single Color White\" DmxChannelCount=\"4\" DmxRedChannel=\"0\" DmxGreenChannel=\"0\" DmxBlueChannel=\"0\"/>");
        show.Add("<model name=\"Line\" DisplayAs=\"Single Line\" StartChannel=\"61\" NumStrings=\"1\" NodesPerString=\"4\" StringType=\"RGB Nodes\"/>");
        show.Add("<modelGroup name=\"G\" models=\"" + members + "\" layout=\"minimalGrid\" GridSize=\"400\"/>");
        SequenceElements elements(nullptr);
        CheckSequenceReport report;
        for (const auto& sec : CheckSequenceReport::REPORT_SECTIONS) {
            report.AddSection(sec);
        }
        SequenceChecker checker(elements, show.mm, show.om, nullptr, "");
        checker.RunModelChecks(report);
        int n = 0;
        for (const auto& sec : report.GetSections()) {
            for (const auto& i : sec.issues) {
                if (i.category == "groupdmx") {
                    ++n;
                }
            }
        }
        return n;
    };
    CHECK(groupWarnings("MH,Line") == 0);
    CHECK(groupWarnings("Gen,Line") == 1);
}
