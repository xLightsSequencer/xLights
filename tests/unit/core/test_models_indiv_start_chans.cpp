#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include <pugixml.hpp>

#include "XmlSerializer/XmlSerializer.h"
#include "models/CustomModel.h"
#include "models/Model.h"
#include "models/ModelManager.h"
#include "models/MultiPointModel.h"
#include "models/Node.h"
#include "outputs/ControllerEthernet.h"
#include "outputs/Output.h"
#include "outputs/OutputManager.h"
#include "support/TempDir.h"
#include "xLightsVersion.h"

// Each string of a model with "Indiv Start Chans" must use its own start channel,
// even when it is nowhere near the previous string (for example on another controller).

namespace {

struct ShowFixture {
    OutputManager om;
    ModelManager mm{ &om };

    Model* Add(const std::string& xml) {
        pugi::xml_document doc;
        REQUIRE(doc.load_string(xml.c_str()));
        Model* m = mm.createAndAddModel(doc.first_child(), 100, 100);
        REQUIRE(m != nullptr);
        mm.RecalcStartChannels();
        return m;
    }
};

std::vector<uint32_t> Channels(const Model* m) {
    std::vector<uint32_t> r;
    for (uint32_t i = 0; i < m->GetNodeCount(); ++i) {
        r.push_back(m->GetNode(i)->ActChan);
    }
    return r;
}

// count nodes from start, three channels apart
void Run(std::vector<uint32_t>& v, uint32_t start, int count) {
    for (int i = 0; i < count; ++i) {
        v.push_back(start + i * 3);
    }
}

std::vector<std::string> IndivStarts(const Model* m) {
    std::vector<std::string> r;
    for (size_t i = 0; i < m->IndivStartChannelCount(); ++i) {
        r.push_back(m->GetIndividualStartChannel(i));
    }
    return r;
}

// What the desktop and iPad "Indiv Start Chans" toggles do: fill each string from ComputeStringStartChannel
void TurnOnIndivStarts(Model* m) {
    m->SetHasIndividualStartChannels(true);
    int c = m->GetNumStrings();
    m->ResizeIndivStartChannels(c);
    for (int x = 0; x < c; ++x) {
        m->SetIndividualStartChannel(x, m->ComputeStringStartChannel(x));
    }
    m->Setup();
}

bool StringsOverlap(const Model* m) {
    std::vector<std::pair<uint32_t, uint32_t>> ranges;
    for (uint32_t i = 0; i < m->GetNodeCount(); ++i) {
        ranges.push_back({ m->GetNode(i)->ActChan, m->GetNode(i)->GetChanCount() });
    }
    std::sort(ranges.begin(), ranges.end());
    for (size_t i = 1; i < ranges.size(); ++i) {
        if (ranges[i].first < ranges[i - 1].first + ranges[i - 1].second) {
            return true;
        }
    }
    return false;
}

std::string MultiPointPoints(int count) {
    std::string data;
    for (int i = 0; i < count; ++i) {
        data += (i ? "," : "") + std::to_string(i * 10) + ",0,0";
    }
    return "NumPoints=\"" + std::to_string(count) + "\" PointData=\"" + data + "\"";
}

std::string Icicles(const std::string& name, const std::string& extra) {
    return "<model name=\"" + name + "\" DisplayAs=\"Icicles\" StartChannel=\"1\" NumStrings=\"3\" NodesPerString=\"10\" DropPattern=\"3,4,5,4\" " + extra + "/>";
}

std::string Custom(const std::string& name, const std::string& extra) {
    return "<model name=\"" + name + "\" DisplayAs=\"Custom\" StartChannel=\"1\" CustomWidth=\"6\" CustomHeight=\"1\" CustomModel=\"1,2,3,4,5,6\" CustomStrings=\"3\" " + extra + "/>";
}

} // namespace

TEST_CASE("Icicles strings use their own individual start channels", "[models][indivstart]") {
    ShowFixture f;

    SECTION("strings far apart") {
        Model* m = f.Add(Icicles("I", "Advanced=\"1\" String1=\"1\" String2=\"31\" String3=\"1001\""));
        std::vector<uint32_t> want;
        Run(want, 0, 10);
        Run(want, 30, 10);
        Run(want, 1000, 10);
        CHECK(Channels(m) == want);
        CHECK(m->GetFirstChannel() == 0);
        CHECK(m->GetLastChannel() == 1029);
    }

    SECTION("a string below the first one") {
        Model* m = f.Add(Icicles("I", "Advanced=\"1\" String1=\"5001\" String2=\"5031\" String3=\"101\""));
        std::vector<uint32_t> want;
        Run(want, 5000, 10);
        Run(want, 5030, 10);
        Run(want, 100, 10);
        CHECK(Channels(m) == want);
        CHECK(m->GetFirstChannel() == 100);
        CHECK(m->NodesPerString(2) == 10);
    }

    SECTION("single colour strings, one node each") {
        Model* m = f.Add(Icicles("I", "StringType=\"Single Color White\" Advanced=\"1\" String1=\"1\" String2=\"11\" String3=\"21\""));
        CHECK(Channels(m) == std::vector<uint32_t>{ 0, 10, 20 });
    }

    SECTION("without individual start channels the strings stay back to back") {
        Model* m = f.Add(Icicles("I", "String1=\"1\" String2=\"31\" String3=\"1001\""));
        std::vector<uint32_t> want;
        Run(want, 0, 30);
        CHECK(Channels(m) == want);
    }
}

TEST_CASE("Custom model strings use their own individual start channels", "[models][indivstart][custom]") {
    ShowFixture f;

    SECTION("strings far apart") {
        Model* m = f.Add(Custom("C", "NodeStart1=\"1\" NodeStart2=\"3\" NodeStart3=\"5\" Advanced=\"1\" String1=\"1\" String2=\"301\" String3=\"601\""));
        CHECK(Channels(m) == std::vector<uint32_t>{ 0, 3, 300, 303, 600, 603 });
        CHECK(m->GetLastChannel() == 605);
        CHECK(m->NodesPerString(0) == 2);
        CHECK(m->NodesPerString(1) == 2);
        CHECK(m->NodesPerString(2) == 2);
        CHECK(m->NodesPerString() == 6);
    }

    SECTION("a string below the first one, uneven lengths") {
        Model* m = f.Add(Custom("C", "NodeStart1=\"1\" NodeStart2=\"2\" NodeStart3=\"5\" Advanced=\"1\" String1=\"1001\" String2=\"1004\" String3=\"31\""));
        CHECK(Channels(m) == std::vector<uint32_t>{ 1000, 1003, 1006, 1009, 30, 33 });
        CHECK(m->NodesPerString(0) == 1);
        CHECK(m->NodesPerString(1) == 3);
        CHECK(m->NodesPerString(2) == 2);
    }

    SECTION("start nodes out of order") {
        Model* m = f.Add(Custom("C", "NodeStart1=\"4\" NodeStart2=\"1\" NodeStart3=\"6\" Advanced=\"1\" String1=\"301\" String2=\"1\" String3=\"901\""));
        CHECK(Channels(m) == std::vector<uint32_t>{ 0, 3, 6, 300, 303, 900 });
        CHECK(m->NodesPerString(0) == 2);
        CHECK(m->NodesPerString(1) == 3);
        CHECK(m->NodesPerString(2) == 1);
    }

    SECTION("without individual start channels the nodes stay back to back") {
        Model* m = f.Add(Custom("C", "NodeStart1=\"1\" NodeStart2=\"3\" NodeStart3=\"5\""));
        CHECK(Channels(m) == std::vector<uint32_t>{ 0, 3, 6, 9, 12, 15 });
        CHECK(m->NodesPerString(0) == 2);
        CHECK(m->NodesPerString(2) == 2);
    }
}

TEST_CASE("MultiPoint strings use their own individual start channels", "[models][indivstart][multipoint]") {
    ShowFixture f;
    const std::string points = R"(NumPoints="6" PointData="0,0,0,10,0,0,20,0,0,30,0,0,40,0,0,50,0,0")";
    auto multi = [&](const std::string& extra) {
        return "<model name=\"M\" DisplayAs=\"MultiPoint\" StartChannel=\"1\" MultiStrings=\"3\" " + points + " " + extra + "/>";
    };

    SECTION("even split") {
        Model* m = f.Add(multi(R"(Advanced="1" String1="1" String2="31" String3="1001")"));
        CHECK(Channels(m) == std::vector<uint32_t>{ 0, 3, 30, 33, 1000, 1003 });
        CHECK(m->NodesPerString(0) == 2);
        CHECK(m->NodesPerString(2) == 2);
    }

    SECTION("start nodes, a string below the first one") {
        Model* m = f.Add(multi(R"(MultiNode1="1" MultiNode2="4" MultiNode3="6" Advanced="1" String1="5001" String2="101" String3="2001")"));
        CHECK(Channels(m) == std::vector<uint32_t>{ 5000, 5003, 5006, 100, 103, 2000 });
        for (uint32_t k = 0; k < 6; ++k) {
            CHECK(m->GetNodeNumber((size_t)k) == k + 1);
        }
    }

    SECTION("start nodes out of order") {
        Model* m = f.Add(multi(R"(MultiNode1="3" MultiNode2="1" MultiNode3="5" Advanced="1" String1="1001" String2="1" String3="2001")"));
        CHECK(Channels(m) == std::vector<uint32_t>{ 0, 3, 1000, 1003, 2000, 2003 });
        CHECK(m->NodesPerString(0) == 2);
        CHECK(m->NodesPerString(1) == 2);
        CHECK(m->NodesPerString(2) == 2);
    }

    SECTION("start nodes out of order, without individual start channels, still count each string's own nodes") {
        Model* m = f.Add(multi(R"(MultiNode1="3" MultiNode2="1" MultiNode3="5")"));
        CHECK(m->NodesPerString(0) == 2);
        CHECK(m->NodesPerString(1) == 2);
        CHECK(m->NodesPerString(2) == 2);
    }

    SECTION("right to left, each string counts down from its own end") {
        Model* m = f.Add(multi(R"(Dir="R" MultiNode1="1" MultiNode2="4" MultiNode3="6" Advanced="1" String1="1" String2="1001" String3="2001")"));
        CHECK(Channels(m) == std::vector<uint32_t>{ 6, 3, 0, 1003, 1000, 2000 });
        for (uint32_t k = 0; k < 6; ++k) {
            CHECK(m->GetNodeNumber((size_t)k) == 6 - k);
        }
    }

    SECTION("without individual start channels the points stay back to back") {
        Model* m = f.Add(multi(R"(MultiNode1="1" MultiNode2="4" MultiNode3="6")"));
        CHECK(Channels(m) == std::vector<uint32_t>{ 0, 3, 6, 9, 12, 15 });
    }

    SECTION("right to left without individual start channels counts down from the model's highest channel") {
        // String1 starts at its start node (channel 103). Every point is on string 0, so the first point takes
        // the highest channel and the last String1's start, whatever each string's node count
        Model* m = f.Add("<model name=\"M\" DisplayAs=\"MultiPoint\" StartChannel=\"101\" MultiStrings=\"3\" Dir=\"R\" " + points + R"( MultiNode1="2" MultiNode2="4" MultiNode3="6"/>)");
        CHECK(Channels(m) == std::vector<uint32_t>{ 118, 115, 112, 109, 106, 103 });
    }
}

TEST_CASE("Turning on Indiv Start Chans fills each string after the previous string's own nodes", "[models][indivstart][defaults]") {
    ShowFixture f;

    SECTION("MultiPoint, even split") {
        Model* m = f.Add("<model name=\"M\" DisplayAs=\"MultiPoint\" StartChannel=\"1\" MultiStrings=\"3\" " + MultiPointPoints(30) + "/>");
        auto off = Channels(m);
        TurnOnIndivStarts(m);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1", "31", "61" });
        CHECK(Channels(m) == off);
    }

    SECTION("MultiPoint, start nodes") {
        Model* m = f.Add("<model name=\"M\" DisplayAs=\"MultiPoint\" StartChannel=\"1\" MultiStrings=\"3\" MultiNode1=\"1\" MultiNode2=\"4\" MultiNode3=\"6\" " + MultiPointPoints(6) + "/>");
        auto off = Channels(m);
        TurnOnIndivStarts(m);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1", "10", "16" });
        CHECK(Channels(m) == off);
    }

    SECTION("MultiPoint, uneven RGBW strings") {
        Model* m = f.Add("<model name=\"M\" DisplayAs=\"MultiPoint\" StartChannel=\"1\" StringType=\"RGBW Nodes\" MultiStrings=\"3\" MultiNode1=\"1\" MultiNode2=\"2\" MultiNode3=\"6\" " + MultiPointPoints(7) + "/>");
        auto off = Channels(m);
        TurnOnIndivStarts(m);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1", "5", "21" });
        CHECK(Channels(m) == off);
    }

    SECTION("MultiPoint right to left: each string counts down inside its own channels") {
        Model* m = f.Add("<model name=\"M\" DisplayAs=\"MultiPoint\" StartChannel=\"1\" Dir=\"R\" MultiStrings=\"3\" MultiNode1=\"1\" MultiNode2=\"4\" MultiNode3=\"6\" " + MultiPointPoints(6) + "/>");
        TurnOnIndivStarts(m);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1", "10", "16" });
        CHECK(Channels(m) == std::vector<uint32_t>{ 6, 3, 0, 12, 9, 15 });
    }

    SECTION("Icicles under Smart Remote Ts: each string after the previous string's own lights") {
        Model* m = f.Add(R"(<model name="I" DisplayAs="Icicles" StartChannel="1" NumStrings="3" NodesPerString="10" DropPattern="3,4,5,4"><ControllerConnection Port="1" Protocol="ws2811" ts="3"/></model>)");
        REQUIRE(m->GetSmartTs() == 3);
        auto off = Channels(m);
        TurnOnIndivStarts(m);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1", "31", "61" });
        CHECK(Channels(m) == off);
    }

    SECTION("Custom, start nodes") {
        Model* m = f.Add(Custom("C", "NodeStart1=\"1\" NodeStart2=\"3\" NodeStart3=\"5\""));
        auto off = Channels(m);
        TurnOnIndivStarts(m);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1", "7", "13" });
        CHECK(Channels(m) == off);
    }

    SECTION("Custom, uneven RGBW strings") {
        Model* m = f.Add(R"(<model name="C" DisplayAs="Custom" StartChannel="1" StringType="RGBW Nodes" CustomWidth="4" CustomHeight="3" CustomModel="1,2,3,4;8,7,6,5;9,10,11,12" CustomStrings="4" NodeStart1="1" NodeStart2="2" NodeStart3="7" NodeStart4="10"/>)");
        auto off = Channels(m);
        TurnOnIndivStarts(m);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1", "5", "25", "37" });
        CHECK(Channels(m) == off);
    }

    SECTION("Custom with unused node numbers") {
        Model* m = f.Add(R"(<model name="C" DisplayAs="Custom" StartChannel="1" CustomWidth="4" CustomHeight="2" CustomModel="1,2,,4;5,6,8," CustomStrings="2"/>)");
        auto off = Channels(m);
        TurnOnIndivStarts(m);
        // loading sets String2's start node to 5, half of the highest node number
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1", "13" });
        CHECK(Channels(m) == off);
    }

    SECTION("Custom relative to another model keeps that form") {
        f.Add(R"(<model name="A" DisplayAs="Single Line" StartChannel="1" NumStrings="1" NodesPerString="10"/>)");
        Model* m = f.Add("<model name=\"C\" DisplayAs=\"Custom\" StartChannel=\">A:1\" CustomWidth=\"6\" CustomHeight=\"1\" CustomModel=\"1,2,3,4,5,6\" CustomStrings=\"3\" NodeStart1=\"1\" NodeStart2=\"3\" NodeStart3=\"5\"/>");
        auto off = Channels(m);
        REQUIRE(off.front() == 30);
        TurnOnIndivStarts(m);
        CHECK(IndivStarts(m) == std::vector<std::string>{ ">A:1", ">A:7", ">A:13" });
        CHECK(Channels(m) == off);
    }

    SECTION("the filled strings take String1's form, not the model start channel's") {
        f.Add(R"(<model name="A" DisplayAs="Single Line" StartChannel="1" NumStrings="1" NodesPerString="10"/>)");
        Model* m = f.Add("<model name=\"C\" DisplayAs=\"Custom\" StartChannel=\"31\" CustomWidth=\"6\" CustomHeight=\"1\" CustomModel=\"1,2,3,4,5,6\" CustomStrings=\"3\" NodeStart1=\"1\" NodeStart2=\"3\" NodeStart3=\"5\" Advanced=\"1\" String1=\">A:1\" String2=\"\" String3=\"\"/>");
        CHECK(m->ComputeStringStartChannel(1) == ">A:7");
        CHECK(m->ComputeStringStartChannel(2) == ">A:13");
        m->ResetIndividualStartChannels();
        CHECK(IndivStarts(m) == std::vector<std::string>{ ">A:1", ">A:7", ">A:13" });
    }

    SECTION("Custom with start nodes out of order: strings follow one another without overlapping") {
        Model* m = f.Add(Custom("C", "NodeStart1=\"4\" NodeStart2=\"1\" NodeStart3=\"6\""));
        TurnOnIndivStarts(m);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1", "7", "16" });
        CHECK(Channels(m) == std::vector<uint32_t>{ 6, 9, 12, 0, 3, 15 });
        CHECK_FALSE(StringsOverlap(m));
    }

    SECTION("Custom with a string that loses a tied start node") {
        Model* m = f.Add(R"(<model name="C" DisplayAs="Custom" StartChannel="1" CustomWidth="10" CustomHeight="1" CustomModel="1,2,3,4,5,6,7,8,9,10" CustomStrings="3" NodeStart1="1" NodeStart2="5" NodeStart3="5"/>)");
        auto off = Channels(m);
        TurnOnIndivStarts(m);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1", "13", "13" });
        CHECK(Channels(m) == off);
    }
}

// What CustomPropertyAdapter and the iPad bridge do when the string count changes
void ChangeCustomStrings(CustomModel* m, int strings) {
    auto following = m->GetStringsFollowingPrevious();
    m->SetNumStrings(strings);
    m->SetIndivStartNodesCount(strings);
    for (int x = 0; x < strings; ++x) {
        m->SetIndivStartNode(x, m->ComputeStringStartNode(x));
    }
    m->RefillStringsFollowingPrevious(following);
    m->Setup();
}

// What MultiPointPropertyAdapter and the iPad bridge do when the string count changes
void ChangeMultiPointStrings(MultiPointModel* m, int strings) {
    auto following = m->GetStringsFollowingPrevious();
    m->SetNumStrings(strings);
    if (m->HasIndivStartNodes()) {
        m->SetIndivStartNodesCount(strings);
        for (int x = 0; x < strings; ++x) {
            m->SetIndivStartNode(x, m->ComputeStringStartNode(x));
        }
    }
    m->RefillStringsFollowingPrevious(following);
    m->Setup();
}

TEST_CASE("Changing the string count re-splits the per-string start channels", "[models][indivstart][defaults]") {
    ShowFixture f;

    SECTION("Custom, fewer strings") {
        auto* m = dynamic_cast<CustomModel*>(f.Add(Custom("C", "NodeStart1=\"1\" NodeStart2=\"3\" NodeStart3=\"5\" Advanced=\"1\" String1=\"1\" String2=\"7\" String3=\"13\"")));
        REQUIRE(m != nullptr);
        ChangeCustomStrings(m, 2);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1", "10" });
        CHECK(Channels(m) == std::vector<uint32_t>{ 0, 3, 6, 9, 12, 15 });
    }

    SECTION("MultiPoint, more strings") {
        auto* m = dynamic_cast<MultiPointModel*>(f.Add("<model name=\"M\" DisplayAs=\"MultiPoint\" StartChannel=\"1\" MultiStrings=\"2\" Advanced=\"1\" String1=\"1\" String2=\"46\" " + MultiPointPoints(30) + "/>"));
        REQUIRE(m != nullptr);
        ChangeMultiPointStrings(m, 3);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1", "31", "61" });
        std::vector<uint32_t> want;
        Run(want, 0, 30);
        CHECK(Channels(m) == want);
    }

    SECTION("Custom, a String1 set apart from the model start channel is kept") {
        auto* m = dynamic_cast<CustomModel*>(f.Add(Custom("C", "NodeStart1=\"1\" NodeStart2=\"3\" NodeStart3=\"5\" Advanced=\"1\" String1=\"5001\" String2=\"5007\" String3=\"5013\"")));
        REQUIRE(m != nullptr);
        ChangeCustomStrings(m, 2);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "5001", "5010" });
        std::vector<uint32_t> want;
        Run(want, 5000, 6);
        CHECK(Channels(m) == want);
    }

    SECTION("MultiPoint, a String1 set apart from the model start channel is kept") {
        auto* m = dynamic_cast<MultiPointModel*>(f.Add("<model name=\"M\" DisplayAs=\"MultiPoint\" StartChannel=\"1\" MultiStrings=\"2\" Advanced=\"1\" String1=\"5001\" String2=\"5046\" " + MultiPointPoints(30) + "/>"));
        REQUIRE(m != nullptr);
        ChangeMultiPointStrings(m, 3);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "5001", "5031", "5061" });
        std::vector<uint32_t> want;
        Run(want, 5000, 30);
        CHECK(Channels(m) == want);
    }

    SECTION("Custom, a string set by hand is kept and the ones after it follow it") {
        // String2 is on its own; String3 followed it. Four strings start at nodes 1, 2, 4, 5
        auto* m = dynamic_cast<CustomModel*>(f.Add(Custom("C", "NodeStart1=\"1\" NodeStart2=\"3\" NodeStart3=\"5\" Advanced=\"1\" String1=\"1\" String2=\"1001\" String3=\"1007\"")));
        REQUIRE(m != nullptr);
        ChangeCustomStrings(m, 4);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1", "1001", "1007", "1010" });
    }

    SECTION("MultiPoint, a string set by hand is kept") {
        auto* m = dynamic_cast<MultiPointModel*>(f.Add("<model name=\"M\" DisplayAs=\"MultiPoint\" StartChannel=\"1\" MultiStrings=\"2\" Advanced=\"1\" String1=\"1\" String2=\"2001\" " + MultiPointPoints(30) + "/>"));
        REQUIRE(m != nullptr);
        ChangeMultiPointStrings(m, 3);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1", "2001", "2031" });
    }

    SECTION("nothing to do without individual start channels") {
        Model* m = f.Add(Custom("C", "NodeStart1=\"1\" NodeStart2=\"3\" NodeStart3=\"5\""));
        m->ResetIndividualStartChannels();
        CHECK(m->IndivStartChannelCount() == 0);
        CHECK_FALSE(m->HasIndividualStartChannels());
    }

    SECTION("a string added without a start channel follows the previous string") {
        auto* m = dynamic_cast<MultiPointModel*>(f.Add("<model name=\"M\" DisplayAs=\"MultiPoint\" StartChannel=\"1\" MultiStrings=\"3\" Advanced=\"1\" String1=\"1\" String2=\"31\" String3=\"61\" " + MultiPointPoints(30) + "/>"));
        REQUIRE(m != nullptr);
        m->SetNumStrings(4);
        m->Setup();
        REQUIRE(m->IndivStartChannelCount() == 3);
        // starts 1, 8, 16, 23: the third string has 7 nodes
        CHECK(m->GetStringStartChan(3) == 60 + 7 * 3);
        CHECK(m->ComputeStringStartChannel(3) == "82");
    }
}

TEST_CASE("Strings that followed the previous string move with a start node or point count edit", "[models][indivstart][defaults]") {
    ShowFixture f;

    SECTION("Custom start node: a following string moves") {
        Model* m = f.Add(R"(<model name="C" DisplayAs="Custom" StartChannel="1" CustomWidth="6" CustomHeight="1" CustomModel="1,2,3,4,5,6" CustomStrings="2" NodeStart1="1" NodeStart2="4" Advanced="1" String1="1" String2="10"/>)");
        auto following = m->GetStringsFollowingPrevious();
        m->SetIndivStartNode(1, 5);
        m->RefillStringsFollowingPrevious(following);
        m->Setup();
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1", "13" });
        CHECK(Channels(m) == std::vector<uint32_t>{ 0, 3, 6, 9, 12, 15 });
    }

    SECTION("Custom start node: a string set by hand stays") {
        Model* m = f.Add(R"(<model name="C" DisplayAs="Custom" StartChannel="1" CustomWidth="6" CustomHeight="1" CustomModel="1,2,3,4,5,6" CustomStrings="2" NodeStart1="1" NodeStart2="4" Advanced="1" String1="1" String2="1001"/>)");
        auto following = m->GetStringsFollowingPrevious();
        m->SetIndivStartNode(1, 5);
        m->RefillStringsFollowingPrevious(following);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1", "1001" });
    }

    SECTION("MultiPoint point count") {
        auto* m = dynamic_cast<MultiPointModel*>(f.Add("<model name=\"M\" DisplayAs=\"MultiPoint\" StartChannel=\"1\" MultiStrings=\"3\" Advanced=\"1\" String1=\"1\" String2=\"31\" String3=\"5001\" " + MultiPointPoints(30) + "/>"));
        REQUIRE(m != nullptr);
        auto following = m->GetStringsFollowingPrevious();
        m->SetNumPoints(60);
        m->RefillStringsFollowingPrevious(following);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1", "61", "5001" });
    }
}

TEST_CASE("Moving the model start channel moves String1 and the strings that followed it", "[models][indivstart][defaults]") {
    ShowFixture f;

    SECTION("Icicles: following strings move") {
        Model* m = f.Add(Icicles("I", "Advanced=\"1\" String1=\"1\" String2=\"31\" String3=\"61\""));
        m->SetStartChannelAndString1("1001");
        f.mm.RecalcStartChannels();
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1001", "1031", "1061" });
        std::vector<uint32_t> want;
        Run(want, 1000, 30);
        CHECK(Channels(m) == want);
    }

    SECTION("Icicles: a string set by hand stays") {
        Model* m = f.Add(Icicles("I", "Advanced=\"1\" String1=\"1\" String2=\"31\" String3=\"5001\""));
        m->SetStartChannelAndString1("1001");
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1001", "1031", "5001" });
    }

    SECTION("other model types keep String2..N as entered") {
        Model* m = f.Add(R"(<model name="L" DisplayAs="Single Line" StartChannel="1" NumStrings="2" NodesPerString="10" Advanced="1" String1="1" String2="31"/>)");
        m->SetStartChannelAndString1("1001");
        CHECK(m->GetModelStartChannel() == "1001");
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1001", "31" });
    }
}

TEST_CASE("An empty per-string start channel is placed like a missing one", "[models][indivstart][defaults]") {
    ShowFixture f;

    SECTION("MultiPoint: the empty string follows the previous string") {
        Model* m = f.Add("<model name=\"M\" DisplayAs=\"MultiPoint\" StartChannel=\"1\" MultiStrings=\"4\" Advanced=\"1\" String1=\"1\" String2=\"31\" String3=\"61\" String4=\"\" " + MultiPointPoints(30) + "/>");
        // starts 1, 8, 16, 23: the third string has 7 nodes
        CHECK(m->GetStringStartChan(3) == 60 + 7 * 3);
        CHECK(m->ComputeStringStartChannel(3) == "82");
        CHECK_FALSE(StringsOverlap(m));
        CHECK(m->CouldComputeStartChannel);
    }

    SECTION("Custom: a string added without a start channel stays put after saving and reloading") {
        auto* m = dynamic_cast<CustomModel*>(f.Add(R"(<model name="C" DisplayAs="Custom" StartChannel="1" CustomWidth="6" CustomHeight="1" CustomModel="1,2,3,4,5,6" CustomStrings="2" Advanced="1" String1="1" String2="10"/>)"));
        REQUIRE(m != nullptr);
        std::string msg;
        REQUIRE(m->ChangeStringCount(3, msg));
        m->Setup();
        REQUIRE(m->IndivStartChannelCount() == 2);
        // start nodes 1, 3, 5
        const std::vector<uint32_t> want{ 0, 3, 9, 12, 15, 18 };
        CHECK(Channels(m) == want);

        pugi::xml_document doc;
        XmlSerializingVisitor v(&doc);
        m->Accept(v);
        REQUIRE(doc.first_child());
        REQUIRE(doc.first_child().attribute("String3"));
        CHECK(std::string(doc.first_child().attribute("String3").value()).empty());

        ShowFixture g;
        Model* r = g.mm.createAndAddModel(doc.first_child(), 100, 100);
        REQUIRE(r != nullptr);
        g.mm.RecalcStartChannels();
        REQUIRE(r->IndivStartChannelCount() == 3);
        CHECK(Channels(r) == want);
        CHECK_FALSE(StringsOverlap(r));
        CHECK(r->CouldComputeStartChannel);
    }

    SECTION("Custom: consecutive empty strings each follow the one before") {
        Model* m = f.Add(Custom("C", "Advanced=\"1\" String1=\"101\" String2=\"\" String3=\"\""));
        CHECK(Channels(m) == std::vector<uint32_t>{ 100, 103, 106, 109, 112, 115 });
        CHECK(m->ComputeStringStartChannel(1) == "107");
        CHECK(m->ComputeStringStartChannel(2) == "113");
        CHECK(m->CouldComputeStartChannel);
    }

    SECTION("Icicles: an empty string follows the previous string") {
        Model* m = f.Add(Icicles("I", "Advanced=\"1\" String1=\"1001\" String2=\"1031\" String3=\"\""));
        std::vector<uint32_t> want;
        Run(want, 1000, 30);
        CHECK(Channels(m) == want);
        CHECK(m->CouldComputeStartChannel);
    }

    SECTION("any model type: an empty string follows the previous string") {
        Model* m = f.Add(R"(<model name="L" DisplayAs="Single Line" StartChannel="101" NumStrings="3" NodesPerString="10" Advanced="1" String1="101" String2="" String3="2001"/>)");
        std::vector<uint32_t> want;
        Run(want, 100, 20);
        Run(want, 2000, 10);
        CHECK(Channels(m) == want);
        CHECK(m->CouldComputeStartChannel);
    }

    SECTION("a string whose start channel can't be worked out follows the previous string, and is still reported") {
        Model* m = f.Add(Icicles("I", "Advanced=\"1\" String1=\"1001\" String2=\"1031\" String3=\">Gone:1\""));
        std::vector<uint32_t> want;
        Run(want, 1000, 30);
        CHECK(Channels(m) == want);
        CHECK_FALSE(m->CouldComputeStartChannel);
    }

    SECTION("a string set to channel 1 is still placed there") {
        Model* m = f.Add(Custom("C", "Advanced=\"1\" String1=\"101\" String2=\"1\" String3=\"\""));
        CHECK(Channels(m) == std::vector<uint32_t>{ 100, 103, 0, 3, 6, 9 });
    }
}

TEST_CASE("A string relative to another model waits for that model's channels", "[models][indivstart]") {
    // The model start channel is absolute, so only String2 and String3 depend on Garage, which is
    // worked out after Aaa in name order
    ShowFixture f;
    Model* m = f.Add(Icicles("Aaa", "Advanced=\"1\" String1=\"1\" String2=\">Garage:1\" String3=\">Garage:31\""));
    f.Add(R"(<model name="Garage" DisplayAs="Single Line" StartChannel="501" NumStrings="1" NodesPerString="10"/>)");
    f.mm.RecalcStartChannels();
    std::vector<uint32_t> want;
    Run(want, 0, 10);
    Run(want, 530, 10);
    Run(want, 560, 10);
    CHECK(Channels(m) == want);
    CHECK(m->CouldComputeStartChannel);
}

TEST_CASE("Models saved before each string used its own start channel keep their channels on load", "[models][indivstart][migrate]") {
    // Saved by 2026.22 unless noted. String2..N hold what the old editors filled in, which those versions ignored
    const std::string pts6 = R"(NumPoints="6" PointData="0,0,0,10,0,0,20,0,0,30,0,0,40,0,0,50,0,0")";
    const std::string models =
        R"(<model name="A" DisplayAs="Single Line" StartChannel="1" NumStrings="1" NodesPerString="10" SourceVersion="2026.22"/>)"
        // Custom filled one whole model apart (old toggle without start nodes, string-count change, iPad toggle)
        R"(<model name="CWhole" DisplayAs="Custom" StartChannel="1" CustomWidth="6" CustomHeight="1" CustomModel="1,2,3,4,5,6" CustomStrings="3" NodeStart1="1" NodeStart2="3" NodeStart3="5" SourceVersion="2026.22" Advanced="1" String1="1" String2="19" String3="37"/>)"
        // Custom filled a whole model apart by the old toggle with no start nodes: the strings split evenly
        R"(<model name="CNoNodes" DisplayAs="Custom" StartChannel="501" CustomWidth="6" CustomHeight="1" CustomModel="1,2,3,4,5,6" CustomStrings="3" SourceVersion="2026.22" Advanced="1" String1="501" String2="519" String3="537"/>)"
        // Custom moved after the option was on: only String1 followed, and the packing started at the lowest string
        R"(<model name="CMoved" DisplayAs="Custom" StartChannel="1001" CustomWidth="6" CustomHeight="1" CustomModel="1,2,3,4,5,6" CustomStrings="3" NodeStart1="1" NodeStart2="3" NodeStart3="5" SourceVersion="2026.22" Advanced="1" String1="1001" String2="19" String3="37"/>)"
        // Custom relative to another model, String2..N stale
        R"(<model name="CRel" DisplayAs="Custom" StartChannel=">A:1" CustomWidth="6" CustomHeight="1" CustomModel="1,2,3,4,5,6" CustomStrings="3" NodeStart1="1" NodeStart2="3" NodeStart3="5" SourceVersion="2026.22" Advanced="1" String1=">A:1" String2="49" String3="67"/>)"
        // MultiPoint filled one node apart
        R"(<model name="MNode" DisplayAs="MultiPoint" StartChannel="1" MultiStrings="2" )" + pts6 + R"( SourceVersion="2026.22" Advanced="1" String1="1" String2="4"/>)"
        // MultiPoint right to left: 2026.22 counted down from String1 plus its base length (start nodes 1 and 4: 3), so
        // String2 and String3 ran below the start channel; 2026.23 (#7635) counts down from the model's highest channel
        R"(<model name="MRtoL" DisplayAs="MultiPoint" StartChannel="101" MultiStrings="3" Dir="R" )" + pts6 + R"( MultiNode1="1" MultiNode2="4" MultiNode3="6" SourceVersion="2026.22" Advanced="1" String1="101" String2="104" String3="107"/>)"
        // Icicles moved after the option was on
        R"(<model name="IMoved" DisplayAs="Icicles" StartChannel="1001" NumStrings="3" NodesPerString="10" DropPattern="3,4,5,4" SourceVersion="2026.22" Advanced="1" String1="1001" String2="31" String3="61"/>)"
        // chained after IMoved: starts after the packed block, as before
        R"(<model name="AfterI" DisplayAs="Single Line" StartChannel=">IMoved:1" NumStrings="1" NodesPerString="10" SourceVersion="2026.22"/>)"
        // Icicles filled Ts times too far apart under Smart Remote Ts
        R"(<model name="ITs" DisplayAs="Icicles" StartChannel="2001" NumStrings="3" NodesPerString="10" DropPattern="3,4,5,4" SourceVersion="2026.22" Advanced="1" String1="2001" String2="2091" String3="2181"><ControllerConnection Port="1" Protocol="ws2811" ts="3"/></model>)"
        // Icicles moved, saved by a 2026.22.1 nightly, which still packed the strings
        R"(<model name="INightly" DisplayAs="Icicles" StartChannel="4001" NumStrings="3" NodesPerString="10" DropPattern="3,4,5,4" SourceVersion="2026.22.1" Advanced="1" String1="4001" String2="31" String3="61"/>)"
        // Icicles moved, saved before models carried a SourceVersion
        R"(<model name="INone" DisplayAs="Icicles" StartChannel="10001" NumStrings="3" NodesPerString="10" DropPattern="3,4,5,4" Advanced="1" String1="10001" String2="31" String3="61"/>)"
        // Icicles moved, saved by the 2026.23 release and by a nightly after it, which still packed the strings
        R"(<model name="IRelease" DisplayAs="Icicles" StartChannel="12001" NumStrings="3" NodesPerString="10" DropPattern="3,4,5,4" SourceVersion="2026.23" Advanced="1" String1="12001" String2="31" String3="61"/>)"
        R"(<model name="INightly23" DisplayAs="Icicles" StartChannel="14001" NumStrings="3" NodesPerString="10" DropPattern="3,4,5,4" SourceVersion="2026.23.1" Advanced="1" String1="14001" String2="31" String3="61"/>)"
        // saved by versions that place each string: left alone
        R"(<model name="IKept" DisplayAs="Icicles" StartChannel="3001" NumStrings="3" NodesPerString="10" DropPattern="3,4,5,4" Advanced="1" String1="3001" String2="5001" String3="7001" SourceVersion="2026.23.2"/>)"
        R"(<model name="ILater" DisplayAs="Icicles" StartChannel="8001" NumStrings="3" NodesPerString="10" DropPattern="3,4,5,4" Advanced="1" String1="8001" String2="6001" String3="9001" SourceVersion="2026.24"/>)";

    auto load = [&](ShowFixture& f) {
        pugi::xml_document doc;
        REQUIRE(doc.load_string(("<xrgb><models>" + models + "</models></xrgb>").c_str()));
        f.mm.LoadModels(doc.child("xrgb").child("models"), 100, 100);
    };
    ShowFixture f;
    load(f);
    auto model = [&](const char* name) {
        Model* m = f.mm.GetModel(name);
        REQUIRE(m != nullptr);
        return m;
    };
    std::vector<uint32_t> want;

    SECTION("Custom filled a whole model apart") {
        Model* m = model("CWhole");
        Run(want, 0, 6);
        CHECK(Channels(m) == want);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1", "7", "13" });
    }

    SECTION("Custom filled a whole model apart with no start nodes") {
        Model* m = model("CNoNodes");
        Run(want, 500, 6);
        CHECK(Channels(m) == want);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "501", "507", "513" });
    }

    SECTION("Custom moved: packed from its lowest string start") {
        Model* m = model("CMoved");
        Run(want, 18, 6);
        CHECK(Channels(m) == want);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "19", "25", "31" });
    }

    SECTION("Custom relative to another model keeps that form") {
        Model* m = model("CRel");
        Run(want, 30, 6);
        CHECK(Channels(m) == want);
        CHECK(IndivStarts(m) == std::vector<std::string>{ ">A:1", ">A:7", ">A:13" });
    }

    SECTION("MultiPoint filled one node apart") {
        Model* m = model("MNode");
        Run(want, 0, 6);
        CHECK(Channels(m) == want);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1", "10" });
    }

    SECTION("MultiPoint right to left: where 2026.23 places it") {
        // 2026.23 shipped #7635, so a show saved by it keeps its channels, and an older one gets what 2026.23 gives it:
        // the first point on the model's highest channel, the last on its start channel
        Model* m = model("MRtoL");
        CHECK(Channels(m) == std::vector<uint32_t>{ 115, 112, 109, 106, 103, 100 });
        CHECK(IndivStarts(m) == std::vector<std::string>{ "110", "104", "101" });
    }

    SECTION("Icicles moved") {
        Model* m = model("IMoved");
        Run(want, 1000, 30);
        CHECK(Channels(m) == want);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1001", "1031", "1061" });
    }

    SECTION("a model chained after a rewritten one starts where it did") {
        Model* m = model("AfterI");
        Run(want, 1090, 10);
        CHECK(Channels(m) == want);
    }

    SECTION("Icicles under Smart Remote Ts") {
        Model* m = model("ITs");
        Run(want, 2000, 30);
        CHECK(Channels(m) == want);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "2001", "2031", "2061" });
    }

    SECTION("Icicles saved by a nightly from before the change") {
        Model* m = model("INightly");
        Run(want, 4000, 30);
        CHECK(Channels(m) == want);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "4001", "4031", "4061" });
    }

    SECTION("Icicles saved by the 2026.23 release, and by a nightly after it") {
        Model* m = model("IRelease");
        Run(want, 12000, 30);
        CHECK(Channels(m) == want);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "12001", "12031", "12061" });
        Model* n = model("INightly23");
        std::vector<uint32_t> wantN;
        Run(wantN, 14000, 30);
        CHECK(Channels(n) == wantN);
        CHECK(IndivStarts(n) == std::vector<std::string>{ "14001", "14031", "14061" });
    }

    SECTION("Icicles saved with no SourceVersion") {
        Model* m = model("INone");
        Run(want, 10000, 30);
        CHECK(Channels(m) == want);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "10001", "10031", "10061" });
    }

    SECTION("saved and loaded again: the rewritten values stay, and a string set by hand afterwards is kept") {
        model("INightly")->SetIndividualStartChannel(2, "20001");
        pugi::xml_document saved;
        pugi::xml_node out = saved.append_child("xrgb").append_child("models");
        for (const char* name : { "A", "CWhole", "CRel", "INightly" }) {
            XmlSerializingVisitor v(out);
            model(name)->Accept(v);
        }
        for (pugi::xml_node n = out.first_child(); n; n = n.next_sibling()) {
            REQUIRE(std::string(n.name()) == "model");
            CHECK(std::string(n.attribute("SourceVersion").as_string()) == xlights_version_string);
        }

        ShowFixture g;
        g.mm.LoadModels(out, 100, 100);
        Model* c = g.mm.GetModel("CWhole");
        REQUIRE(c != nullptr);
        Run(want, 0, 6);
        CHECK(Channels(c) == want);
        CHECK(IndivStarts(c) == std::vector<std::string>{ "1", "7", "13" });

        Model* r = g.mm.GetModel("CRel");
        REQUIRE(r != nullptr);
        std::vector<uint32_t> wantRel;
        Run(wantRel, 30, 6);
        CHECK(Channels(r) == wantRel);
        CHECK(IndivStarts(r) == std::vector<std::string>{ ">A:1", ">A:7", ">A:13" });

        Model* i = g.mm.GetModel("INightly");
        REQUIRE(i != nullptr);
        std::vector<uint32_t> wantI;
        Run(wantI, 4000, 20);
        Run(wantI, 20000, 10);
        CHECK(Channels(i) == wantI);
        CHECK(IndivStarts(i) == std::vector<std::string>{ "4001", "4031", "20001" });
    }

    SECTION("a model saved by this version is left alone") {
        Model* m = model("IKept");
        Run(want, 3000, 10);
        Run(want, 5000, 10);
        Run(want, 7000, 10);
        CHECK(Channels(m) == want);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "3001", "5001", "7001" });
    }

    SECTION("a model saved by a later release is left alone") {
        Model* m = model("ILater");
        Run(want, 8000, 10);
        Run(want, 6000, 10);
        Run(want, 9000, 10);
        CHECK(Channels(m) == want);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "8001", "6001", "9001" });
    }

    SECTION("a model already rewritten is left as it is") {
        for (const char* name : { "CWhole", "CNoNodes", "CMoved", "CRel", "MNode", "MRtoL", "IMoved", "ITs", "INightly", "IRelease", "INightly23", "INone" }) {
            CAPTURE(name);
            auto before = IndivStarts(model(name));
            CHECK_FALSE(model(name)->MigratePackedIndivStrings());
            CHECK(IndivStarts(model(name)) == before);
        }
    }
}

namespace {
// Two E1.31 controllers: 10.0.0.5 universes 1-2 (channels 1-1020) and 10.0.0.6 universe 1 (1021-1530)
struct ControllerShow : ShowFixture {
    ControllerShow() {
        auto* c1 = new ControllerEthernet(&om);
        c1->SetName("Ctl1");
        c1->SetIP("10.0.0.5");
        c1->AddOutput();
        c1->GetOutputs().back()->SetUniverse(2);
        om.AddController(c1);
        auto* c2 = new ControllerEthernet(&om);
        c2->SetName("Ctl2");
        c2->SetIP("10.0.0.6");
        om.AddController(c2);
        om.SomethingChanged();
    }
};
} // namespace

TEST_CASE("String start channels on a controller universe keep that form", "[models][indivstart][migrate]") {
    ControllerShow f;
    std::vector<uint32_t> want;

    SECTION("loading a model saved before the change packs from String1 in its #ip:universe:channel form") {
        pugi::xml_document doc;
        REQUIRE(doc.load_string(R"(<xrgb><models><model name="I" DisplayAs="Icicles" StartChannel="#10.0.0.5:1:481" NumStrings="3" NodesPerString="10" DropPattern="3,4,5,4" SourceVersion="2026.22" Advanced="1" String1="#10.0.0.5:1:481" String2="#10.0.0.6:1:1" String3="#10.0.0.6:1:31"/></models></xrgb>)"));
        f.mm.LoadModels(doc.child("xrgb").child("models"), 100, 100);
        Model* m = f.mm.GetModel("I");
        REQUIRE(m != nullptr);
        Run(want, 480, 30);
        CHECK(Channels(m) == want);
        // String2 runs over into universe 2
        CHECK(IndivStarts(m) == std::vector<std::string>{ "#10.0.0.5:1:481", "#10.0.0.5:2:1", "#10.0.0.5:2:31" });
    }

    SECTION("moving the model to another controller moves the strings that followed String1") {
        Model* m = f.Add(Icicles("I", "Advanced=\"1\" String1=\"#10.0.0.5:1:1\" String2=\"#10.0.0.5:1:31\" String3=\"#10.0.0.5:1:61\""));
        m->SetStartChannelAndString1("#10.0.0.6:1:1");
        f.mm.RecalcStartChannels();
        CHECK(IndivStarts(m) == std::vector<std::string>{ "#10.0.0.6:1:1", "#10.0.0.6:1:31", "#10.0.0.6:1:61" });
        Run(want, 1020, 30);
        CHECK(Channels(m) == want);
    }
}

TEST_CASE("String start channels that refer to each other or with @ are worked out", "[models][indivstart][startchannel]") {
    ShowFixture f;

    SECTION("a string at the start of a model later in name order") {
        Model* m = f.Add(Icicles("Aaa", "Advanced=\"1\" String1=\"1\" String2=\"@Garage:1\" String3=\"@Garage:31\""));
        f.Add(R"(<model name="Garage" DisplayAs="Single Line" StartChannel="501" NumStrings="1" NodesPerString="20"/>)");
        f.mm.RecalcStartChannels();
        std::vector<uint32_t> want;
        Run(want, 0, 10);
        Run(want, 500, 10);
        Run(want, 530, 10);
        CHECK(Channels(m) == want);
        CHECK(m->CouldComputeStartChannel);
    }

    SECTION("two models whose strings refer to each other finish and stay put") {
        Model* a = f.Add(Icicles("A", "StartChannel=\"1\" Advanced=\"1\" String1=\"1\" String2=\">B:1\" String3=\"\""));
        Model* b = f.Add(Icicles("B", "StartChannel=\"1001\" Advanced=\"1\" String1=\"1001\" String2=\">A:1\" String3=\"\""));
        f.mm.RecalcStartChannels();
        auto ca = Channels(a);
        auto cb = Channels(b);
        CHECK(ca.front() == 0);
        CHECK(cb.front() == 1000);
        f.mm.RecalcStartChannels();
        f.mm.RecalcStartChannels();
        CHECK(Channels(a) == ca);
        CHECK(Channels(b) == cb);
    }
}

TEST_CASE("Moving a Custom or MultiPoint start channel moves the strings that followed String1", "[models][indivstart][defaults]") {
    ShowFixture f;
    f.Add(R"(<model name="A" DisplayAs="Single Line" StartChannel="1" NumStrings="1" NodesPerString="10"/>)");
    const std::string startNodes = "NodeStart1=\"1\" NodeStart2=\"3\" NodeStart3=\"5\" ";

    SECTION("Custom: following strings move") {
        Model* m = f.Add(Custom("C", startNodes + "Advanced=\"1\" String1=\"1\" String2=\"7\" String3=\"13\""));
        m->SetStartChannelAndString1("1001");
        f.mm.RecalcStartChannels();
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1001", "1007", "1013" });
        std::vector<uint32_t> want;
        Run(want, 1000, 6);
        CHECK(Channels(m) == want);
    }

    SECTION("Custom: a string set by hand stays") {
        Model* m = f.Add(Custom("C", startNodes + "Advanced=\"1\" String1=\"1\" String2=\"7\" String3=\"5001\""));
        m->SetStartChannelAndString1("1001");
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1001", "1007", "5001" });
    }

    SECTION("Custom relative to another model: following strings move in the new form") {
        Model* m = f.Add(Custom("C", "StartChannel=\">A:1\" " + startNodes + "Advanced=\"1\" String1=\">A:1\" String2=\">A:7\" String3=\">A:13\""));
        m->SetStartChannelAndString1(">A:11");
        CHECK(IndivStarts(m) == std::vector<std::string>{ ">A:11", ">A:17", ">A:23" });
        m->SetStartChannelAndString1("2001");
        CHECK(IndivStarts(m) == std::vector<std::string>{ "2001", "2007", "2013" });
    }

    SECTION("MultiPoint: following strings move") {
        Model* m = f.Add("<model name=\"M\" DisplayAs=\"MultiPoint\" StartChannel=\"1\" MultiStrings=\"2\" Advanced=\"1\" String1=\"1\" String2=\"10\" " + MultiPointPoints(6) + "/>");
        m->SetStartChannelAndString1("1001");
        f.mm.RecalcStartChannels();
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1001", "1010" });
        std::vector<uint32_t> want;
        Run(want, 1000, 6);
        CHECK(Channels(m) == want);
    }

    SECTION("MultiPoint: a string set by hand stays") {
        Model* m = f.Add("<model name=\"M\" DisplayAs=\"MultiPoint\" StartChannel=\"1\" MultiStrings=\"2\" Advanced=\"1\" String1=\"1\" String2=\"5001\" " + MultiPointPoints(6) + "/>");
        m->SetStartChannelAndString1("1001");
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1001", "5001" });
    }
}

TEST_CASE("Importing a model saved before the change keeps where its strings were", "[models][indivstart][migrate]") {
    ShowFixture f;
    auto import = [&](const std::string& xml) {
        pugi::xml_document doc;
        REQUIRE(doc.load_string(xml.c_str()));
        Model* base = f.mm.CreateDefaultModel("Custom", "1");
        REQUIRE(base != nullptr);
        bool cancelled = false;
        std::unique_ptr<Model> m(base->CreateDefaultModelFromSavedModelNode(base, doc.first_child(), f.mm, cancelled));
        REQUIRE(m != nullptr);
        CHECK_FALSE(cancelled);
        return m;
    };
    std::vector<uint32_t> want;

    SECTION("an exported model from an older version is packed again") {
        auto m = import(R"(<iciclemodel name="I" DisplayAs="Icicles" StartChannel="1001" NumStrings="3" NodesPerString="10" DropPattern="3,4,5,4" SourceVersion="2026.22.1" Advanced="1" String1="1001" String2="31" String3="61"/>)");
        Run(want, 1000, 30);
        CHECK(Channels(m.get()) == want);
        CHECK(IndivStarts(m.get()) == std::vector<std::string>{ "1001", "1031", "1061" });
    }

    SECTION("an exported model from this version keeps its strings") {
        auto m = import(R"(<iciclemodel name="I" DisplayAs="Icicles" StartChannel="1001" NumStrings="3" NodesPerString="10" DropPattern="3,4,5,4" SourceVersion="2026.23.2" Advanced="1" String1="1001" String2="31" String3="61"/>)");
        Run(want, 1000, 10);
        Run(want, 30, 10);
        Run(want, 60, 10);
        CHECK(Channels(m.get()) == want);
        CHECK(IndivStarts(m.get()) == std::vector<std::string>{ "1001", "31", "61" });
    }

    SECTION("a shadow model it brings is packed again too") {
        auto m = import(R"(<custommodel name="Face" CustomWidth="2" CustomHeight="1" CustomModel="1,2" SourceVersion="2026.22">
            <shadowmodels>
              <model name="Spot" DisplayAs="MultiPoint" StartChannel="1" MultiStrings="2" NumPoints="6" PointData="0,0,0,10,0,0,20,0,0,30,0,0,40,0,0,50,0,0" SourceVersion="2026.22" Advanced="1" String1="1" String2="4"/>
            </shadowmodels>
          </custommodel>)");
        Model* spot = f.mm.GetModel("Spot");
        REQUIRE(spot != nullptr);
        Run(want, 0, 6);
        CHECK(Channels(spot) == want);
        CHECK(IndivStarts(spot) == std::vector<std::string>{ "1", "10" });
    }
}

TEST_CASE("Custom and MultiPoint nodes below the lowest start node join that string", "[models][indivstart]") {
    ShowFixture f;
    const std::string custom2 = R"(DisplayAs="Custom" StartChannel="1" CustomWidth="6" CustomHeight="1" CustomModel="1,2,3,4,5,6" CustomStrings="2")";
    const std::string multi2 = "DisplayAs=\"MultiPoint\" StartChannel=\"1\" MultiStrings=\"2\" " + MultiPointPoints(6);

    SECTION("Custom, first string") {
        Model* m = f.Add("<model name=\"C\" " + custom2 + R"( NodeStart1="3" NodeStart2="5" Advanced="1" String1="1" String2="1001"/>)");
        CHECK(Channels(m) == std::vector<uint32_t>{ 0, 3, 6, 9, 1000, 1003 });
        CHECK(m->NodesPerString(0) == 4);
        CHECK(m->NodesPerString(1) == 2);
        CHECK(m->GetNodePhysicalStringIndex(0) == 0);
    }

    SECTION("Custom, a later string") {
        Model* m = f.Add("<model name=\"C\" " + custom2 + R"( NodeStart1="4" NodeStart2="2" Advanced="1" String1="1001" String2="1"/>)");
        CHECK(Channels(m) == std::vector<uint32_t>{ 0, 3, 6, 1000, 1003, 1006 });
        CHECK(m->NodesPerString(0) == 3);
        CHECK(m->NodesPerString(1) == 3);
        CHECK(m->GetNodePhysicalStringIndex(0) == 1);
    }

    SECTION("MultiPoint") {
        Model* m = f.Add("<model name=\"M\" " + multi2 + R"( MultiNode1="3" MultiNode2="5" Advanced="1" String1="1" String2="1001"/>)");
        CHECK(Channels(m) == std::vector<uint32_t>{ 0, 3, 6, 9, 1000, 1003 });
        CHECK(m->NodesPerString(0) == 4);
        CHECK(m->NodesPerString(1) == 2);
    }

    SECTION("MultiPoint right to left") {
        Model* m = f.Add("<model name=\"M\" " + multi2 + R"( Dir="R" MultiNode1="3" MultiNode2="5" Advanced="1" String1="1" String2="1001"/>)");
        CHECK(Channels(m) == std::vector<uint32_t>{ 9, 6, 3, 0, 1003, 1000 });
    }

    SECTION("MultiPoint start node past the last point") {
        Model* m = f.Add("<model name=\"M\" " + multi2 + R"( MultiNode1="1" MultiNode2="9" Advanced="1" String1="1" String2="1001"/>)");
        CHECK(Channels(m) == std::vector<uint32_t>{ 0, 3, 6, 9, 12, 15 });
        CHECK(m->NodesPerString(0) == 6);
        CHECK(m->NodesPerString(1) == 0);
    }
}

TEST_CASE("Custom strings with tied start nodes", "[models][indivstart][custom]") {
    ShowFixture f;
    const std::string custom10 = R"(DisplayAs="Custom" StartChannel="1" CustomWidth="10" CustomHeight="1" CustomModel="1,2,3,4,5,6,7,8,9,10" CustomStrings="3")";

    SECTION("the later string takes the nodes, the other has none") {
        Model* m = f.Add("<model name=\"C\" " + custom10 + R"( NodeStart1="1" NodeStart2="5" NodeStart3="5" Advanced="1" String1="1" String2="1001" String3="2001"/>)");
        std::vector<uint32_t> want;
        Run(want, 0, 4);
        Run(want, 2000, 6);
        CHECK(Channels(m) == want);
        CHECK(m->NodesPerString(0) == 4);
        CHECK(m->NodesPerString(1) == 0);
        CHECK(m->NodesPerString(2) == 6);
    }

    SECTION("start nodes past the last node tie at it") {
        Model* m = f.Add("<model name=\"C\" " + custom10 + R"( NodeStart1="1" NodeStart2="10" NodeStart3="50" Advanced="1" String1="1" String2="1001" String3="2001"/>)");
        CHECK(m->NodesPerString(0) == 9);
        CHECK(m->NodesPerString(1) == 0);
        CHECK(m->NodesPerString(2) == 1);
        CHECK(m->GetNode(9)->ActChan == 2000);
        CHECK(m->GetNodePhysicalStringIndex(8) == 0);
        CHECK(m->GetNodePhysicalStringIndex(9) == 2);
        CHECK(dynamic_cast<CustomModel*>(m)->GetCustomNodeStringNumber(10) == 3);
    }
}

TEST_CASE("Custom string lengths count unused node numbers", "[models][indivstart][custom]") {
    ShowFixture f;
    const std::string gaps = R"(DisplayAs="Custom" StartChannel="1" CustomWidth="4" CustomHeight="2" CustomModel="1,2,,4;5,6,8,")";

    SECTION("one string") {
        Model* m = f.Add("<model name=\"C\" " + gaps + R"( CustomStrings="1" Advanced="1" String1="1"/>)");
        CHECK(m->NodesPerString() == 8);
        CHECK(m->NodesPerString(0) == 8);
    }

    SECTION("two strings far apart") {
        Model* m = f.Add("<model name=\"C\" " + gaps + R"( CustomStrings="2" NodeStart1="1" NodeStart2="5" Advanced="1" String1="1" String2="1001"/>)");
        CHECK(Channels(m) == std::vector<uint32_t>{ 0, 3, 9, 1000, 1003, 1009 });
        CHECK(m->NodesPerString() == 8);
        CHECK(m->NodesPerString(0) == 4);
        CHECK(m->NodesPerString(1) == 4);
    }
}

TEST_CASE("A one-string Custom keeps counting its nodes with Indiv Start Chans left on", "[models][indivstart][custom]") {
    // The flag stays set after the string count drops to 1, and can't be cleared then
    ShowFixture f;
    std::string data;
    for (int n = 11; n <= 60; ++n) {
        data += (n > 11 ? "," : "") + std::to_string(n);
    }
    Model* m = f.Add(R"(<model name="C" DisplayAs="Custom" StartChannel="1" CustomWidth="50" CustomHeight="1" CustomModel=")" + data + R"(" CustomStrings="1" Advanced="1" String1="1"/>)");
    CHECK(m->NodesPerString() == 50);
    CHECK(m->NodesPerString(0) == 50);
}

TEST_CASE("Custom string highlighting matches where the nodes are placed", "[models][indivstart][custom]") {
    ShowFixture f;
    // nodes 1,2,4,5,6,8; loading stores start nodes 1 and 5
    const std::string gaps = R"(DisplayAs="Custom" StartChannel="1" CustomWidth="4" CustomHeight="2" CustomModel="1,2,,4;5,6,8," CustomStrings="2")";

    SECTION("a string added without a start node splits the highest node number") {
        auto* m = dynamic_cast<CustomModel*>(f.Add("<model name=\"C\" " + gaps + R"( Advanced="1" String1="1" String2="1001"/>)"));
        REQUIRE(m != nullptr);
        CHECK(m->GetCustomNodeStringNumber(5) == 2);
        // the third string starts at node 6, two thirds of the way to node 8
        m->SetNumStrings(3);
        CHECK(m->GetCustomNodeStringNumber(5) == 2);
        CHECK(m->GetCustomNodeStringNumber(6) == 3);
        m->Setup();
        REQUIRE(m->GetNodeNumber((size_t)3) == 5);
        CHECK(m->GetNode(3)->ActChan == 1000);
        CHECK(m->GetNodePhysicalStringIndex(3) == 1);
        CHECK(m->GetNode(4)->ActChan == 1003);
        CHECK(m->GetNodePhysicalStringIndex(4) == 2);
        CHECK(m->GetCustomNodeStringNumber(5) == 2);
    }
}

TEST_CASE("Custom Check Sequence flags a start node past the last node when strings are far apart", "[models][indivstart][custom]") {
    ShowFixture f;
    Model* m = f.Add(R"(<model name="C" DisplayAs="Custom" StartChannel="1" CustomWidth="6" CustomHeight="1" CustomModel="1,2,3,4,5,6" CustomStrings="2" NodeStart1="1" NodeStart2="9" Advanced="1" String1="1" String2="10001"/>)");
    bool flagged = false;
    for (const auto& msg : m->CheckModelSettings()) {
        flagged = flagged || msg.find("outside the node count 6") != std::string::npos;
    }
    CHECK(flagged);
}

// Every multi-string model type: turning on individual start channels must move each
// string's block of channels to that string's own start and change nothing else.
// Built with the option off and on; a node keeps its offset within its string.

namespace {

enum class Check {
    Both,         // option off: one packed block; option on: each string moves to its own start
    OnSeparately  // only option off is checked in this test case; option on has its own Icicles, Custom and MultiPoint test case
};

struct AllModelCase {
    const char* name;
    std::string attrs; // DisplayAs plus the type's own settings
    int strings;
    Check check = Check::Both;
    bool packed = true; // false where unused node numbers leave gaps by design
    // false where String1, pinned to the model's start channel, can't keep the option-off layout
    // (start nodes out of order), or for Poly Line's uneven split (a separate problem)
    bool defaultsKeepLayout = true;
};

// Not here: reversed MultiPoint, Star / Circle single colour strings with fewer
// layers than strings, Tree with a first strand, Poly Line with an uneven automatic
// split or out of order start nodes when reversed, and layered Arches with more than
// one arch (one physical string). Those are separate problems. MultiPoint rows set
// start nodes in order: with the option off it ignores them, so only then is the off
// build a fair baseline.
std::vector<AllModelCase> AllModelCases() {
    return {
        { "Arches", R"(DisplayAs="Arches" NumArches="3" NodesPerArch="8")", 3 },
        { "Arches right to left", R"(DisplayAs="Arches" NumArches="3" NodesPerArch="8" Dir="R")", 3 },
        { "Arches 3 lights per node", R"(DisplayAs="Arches" NumArches="2" NodesPerArch="5" LightsPerNode="3")", 2 },
        { "Arches single colour", R"(DisplayAs="Arches" NumArches="4" NodesPerArch="5" StringType="Single Color White")", 4 },
        { "Arches 3 channel RGB right to left", R"(DisplayAs="Arches" NumArches="2" NodesPerArch="4" LightsPerNode="2" StringType="3 Channel RGB" Dir="R")", 2 },
        { "Arches RGBW right to left", R"(DisplayAs="Arches" NumArches="4" NodesPerArch="6" StringType="RGBW Nodes" Dir="R")", 4 },

        { "Candy Canes", R"(DisplayAs="Candy Canes" NumCanes="3" NodesPerCane="6")", 3 },
        { "Candy Canes right to left", R"(DisplayAs="Candy Canes" NumCanes="3" NodesPerCane="6" Dir="R")", 3 },
        { "Candy Canes right to left, alternate nodes", R"(DisplayAs="Candy Canes" NumCanes="4" NodesPerCane="5" Dir="R" AlternateNodes="true")", 4 },
        { "Candy Canes single colour", R"(DisplayAs="Candy Canes" NumCanes="2" NodesPerCane="6" StringType="Single Color White")", 2 },
        { "Candy Canes single colour as saved", R"(DisplayAs="Candy Canes" NumCanes="3" NodesPerCane="1" LightsPerNode="6" StringType="Single Color White")", 3 },
        { "Candy Canes 3 channel RGB right to left, sticks", R"(DisplayAs="Candy Canes" NumCanes="2" NodesPerCane="9" StringType="3 Channel RGB" Dir="R" CandyCaneSticks="true")", 2 },
        { "Candy Canes RGBW, sticks reversed", R"(DisplayAs="Candy Canes" NumCanes="4" NodesPerCane="6" LightsPerNode="2" StringType="RGBW Nodes" CandyCaneSticks="true" CandyCaneReverse="true")", 4 },

        { "Channel Block", R"(DisplayAs="Channel Block" NumChannels="3" StringType="Single Color White")", 3 },
        { "Channel Block 2 channels", R"(DisplayAs="Channel Block" NumChannels="2" StringType="Single Color White")", 2 },
        { "Channel Block 4 channels", R"(DisplayAs="Channel Block" NumChannels="4" StringType="Single Color White")", 4 },
        { "Channel Block default string type", R"(DisplayAs="Channel Block" NumChannels="3")", 3 },
        { "Channel Block legacy parm1", R"(DisplayAs="Channel Block" parm1="3" StringType="Single Color White")", 3 },

        { "Circle", R"(DisplayAs="Circle" NumStrings="3" NodesPerString="10")", 3 },
        { "Circle RGBW", R"(DisplayAs="Circle" NumStrings="2" NodesPerString="12" StringType="RGBW Nodes")", 2 },
        { "Circle right to left, bottom start", R"(DisplayAs="Circle" NumStrings="4" NodesPerString="8" Dir="R" StartSide="B")", 4 },
        { "Circle layers not aligned to strings", R"(DisplayAs="Circle" NumStrings="3" NodesPerString="10" LayerSizes="6,10,14")", 3 },
        { "Circle inside out, legacy sizes", R"(DisplayAs="Circle" NumStrings="3" NodesPerString="10" circleSizes="14,10,6" InsideOut="1" centerPercent="40")", 3 },
        { "Circle single colour, layer per string", R"(DisplayAs="Circle" NumStrings="3" NodesPerString="10" StringType="Single Color White" LayerSizes="10,10,10")", 3 },

        { "Horiz Matrix", R"(DisplayAs="Horiz Matrix" NumStrings="3" NodesPerString="10" StrandsPerString="2")", 3 },
        { "Horiz Matrix right to left, top start", R"(DisplayAs="Horiz Matrix" NumStrings="2" NodesPerString="12" StrandsPerString="3" Dir="R" StartSide="T")", 2 },
        { "Horiz Matrix no zig zag, RGBW", R"(DisplayAs="Horiz Matrix" NumStrings="4" NodesPerString="8" StrandsPerString="2" NoZig="true" StringType="RGBW Nodes")", 4 },
        { "Horiz Matrix alternate nodes, node single colour", R"(DisplayAs="Horiz Matrix" NumStrings="3" NodesPerString="10" StrandsPerString="2" AlternateNodes="true" StringType="Node Single Color" Dir="R")", 3 },
        { "Horiz Matrix single colour", R"(DisplayAs="Horiz Matrix" NumStrings="4" NodesPerString="10" StrandsPerString="2" StringType="Single Color White" StartSide="T")", 4 },
        { "Vert Matrix", R"(DisplayAs="Vert Matrix" NumStrings="3" NodesPerString="10" StrandsPerString="2")", 3 },
        { "Vert Matrix alternate nodes, right to left, top start", R"(DisplayAs="Vert Matrix" NumStrings="4" NodesPerString="9" StrandsPerString="3" AlternateNodes="true" Dir="R" StartSide="T")", 4 },
        { "Vert Matrix no zig zag, one strand", R"(DisplayAs="Vert Matrix" NumStrings="3" NodesPerString="10" StrandsPerString="1" NoZig="true" Dir="R")", 3 },
        { "Matrix Vertical attribute, 3 channel RGB", R"(DisplayAs="Horiz Matrix" Vertical="true" NumStrings="2" NodesPerString="6" StrandsPerString="2" StringType="3 Channel RGB")", 2 },

        { "Tree", R"(DisplayAs="Tree" NumStrings="3" NodesPerString="10" StrandsPerString="2")", 3 },
        { "Tree flat, right to left, top start, no zig zag", R"(DisplayAs="Tree" TreeType="1" NumStrings="2" NodesPerString="8" StrandsPerString="4" Dir="R" StartSide="T" NoZig="true")", 2 },
        { "Tree ribbon RGBW, alternate nodes", R"(DisplayAs="Tree" TreeType="2" NumStrings="4" NodesPerString="12" StrandsPerString="3" StringType="RGBW Nodes" AlternateNodes="true")", 4 },
        { "Tree horizontal strands", R"(DisplayAs="Tree" NumStrings="3" NodesPerString="10" StrandsPerString="2" StrandDir="Horizontal" Dir="R")", 3 },
        { "Tree single colour", R"(DisplayAs="Tree" NumStrings="3" NodesPerString="10" StrandsPerString="2" StringType="Single Color White")", 3 },
        { "Tree horizontal 3 channel RGB", R"(DisplayAs="Tree" NumStrings="4" NodesPerString="6" StrandsPerString="1" StrandDir="Horizontal" StringType="3 Channel RGB" StartSide="T")", 4 },

        { "Sphere", R"(DisplayAs="Sphere" NumStrings="3" NodesPerString="10" StrandsPerString="2")", 3 },
        { "Sphere right to left, top start, partial", R"(DisplayAs="Sphere" NumStrings="2" NodesPerString="12" StrandsPerString="3" Dir="R" StartSide="T" Degrees="180" StartLatitude="-60" EndLatitude="60")", 2 },
        { "Sphere RGBW, alternate nodes", R"(DisplayAs="Sphere" NumStrings="4" NodesPerString="8" StrandsPerString="2" AlternateNodes="true" StringType="RGBW Nodes")", 4 },
        { "Sphere no zig zag, node single colour", R"(DisplayAs="Sphere" NumStrings="3" NodesPerString="10" StrandsPerString="5" NoZig="true" StringType="Node Single Color")", 3 },
        { "Sphere single colour", R"(DisplayAs="Sphere" NumStrings="4" NodesPerString="10" StrandsPerString="2" StringType="Single Color White")", 4 },
        { "Sphere one node per strand", R"(DisplayAs="Sphere" NumStrings="3" NodesPerString="4" StrandsPerString="4" Dir="R")", 3 },

        { "MultiPoint", R"(DisplayAs="MultiPoint" MultiStrings="2" NumPoints="6" PointData="0,0,0,10,0,0,20,0,0,30,0,0,40,0,0,50,0,0" MultiNode1="1" MultiNode2="4")", 2, Check::OnSeparately },
        { "MultiPoint uneven start nodes, RGBW", R"(DisplayAs="MultiPoint" MultiStrings="3" NumPoints="7" PointData="0,0,0,10,0,0,20,0,0,30,0,0,40,0,0,50,0,0,60,0,0" MultiNode1="1" MultiNode2="2" MultiNode3="6" StringType="RGBW Nodes")", 3, Check::OnSeparately },

        { "Poly Line", R"(DisplayAs="Poly Line" PolyStrings="3" NodesPerString="30" NumPoints="2" PointData="0,0,0,10,0,0")", 3 },
        { "Poly Line 4 strings", R"(DisplayAs="Poly Line" PolyStrings="4" NodesPerString="40" NumPoints="2" PointData="0,0,0,10,0,0")", 4 },
        { "Poly Line right to left, 2 lights per node", R"(DisplayAs="Poly Line" PolyStrings="3" NodesPerString="30" LightsPerNode="2" NumPoints="2" PointData="0,0,0,10,0,0" Dir="R")", 3 },
        { "Poly Line drops, alternate nodes, right to left", R"(DisplayAs="Poly Line" PolyStrings="2" NodesPerString="32" DropPattern="3,4,5,4" AlternateNodes="true" NumPoints="2" PointData="0,0,0,10,0,0" Dir="R")", 2 },
        { "Poly Line segment sizes, right to left", R"(DisplayAs="Poly Line" PolyStrings="3" NumPoints="3" PointData="0,0,0,10,0,0,10,10,0" Seg1="10" Seg2="20" Dir="R")", 3 },
        { "Poly Line start nodes out of order", R"(DisplayAs="Poly Line" PolyStrings="3" NodesPerString="30" NumPoints="2" PointData="0,0,0,10,0,0" PolyNode1="11" PolyNode2="1" PolyNode3="16")", 3, Check::Both, true, false },
        { "Poly Line uneven start nodes, right to left", R"(DisplayAs="Poly Line" PolyStrings="3" NodesPerString="30" NumPoints="2" PointData="0,0,0,10,0,0" PolyNode1="1" PolyNode2="6" PolyNode3="16" Dir="R")", 3, Check::Both, true, false },

        { "Single Line", R"(DisplayAs="Single Line" NumStrings="3" NodesPerString="10")", 3 },
        { "Single Line right to left", R"(DisplayAs="Single Line" NumStrings="3" NodesPerString="10" Dir="R")", 3 },
        { "Single Line single colour, right to left", R"(DisplayAs="Single Line" NumStrings="4" NodesPerString="10" Dir="R" StringType="Single Color White")", 4 },
        { "Single Line RGBW, 3 lights per node, right to left", R"(DisplayAs="Single Line" NumStrings="2" NodesPerString="7" LightsPerNode="3" Dir="R" StringType="RGBW Nodes")", 2 },
        { "Single Line 4 channel RGBW", R"(DisplayAs="Single Line" NumStrings="3" NodesPerString="5" StringType="4 Channel RGBW")", 3 },
        { "Single Line one pixel per string, right to left", R"(DisplayAs="Single Line" NumStrings="4" NodesPerString="1" Dir="R")", 4 },

        { "Spinner", R"(DisplayAs="Spinner" NumStrings="3" NodesPerArm="5" ArmsPerString="2")", 3 },
        { "Spinner right to left, top start", R"(DisplayAs="Spinner" NumStrings="3" NodesPerArm="5" ArmsPerString="2" Dir="R" StartSide="T")", 3 },
        { "Spinner zig zag, node single colour", R"(DisplayAs="Spinner" NumStrings="2" NodesPerArm="8" ArmsPerString="1" ZigZag="true" StringType="Node Single Color")", 2 },
        { "Spinner alternate", R"(DisplayAs="Spinner" NumStrings="4" NodesPerArm="4" ArmsPerString="3" Alternate="true")", 4 },
        { "Spinner RGBW, partial arc", R"(DisplayAs="Spinner" NumStrings="3" NodesPerArm="4" ArmsPerString="2" StringType="RGBW Nodes" Arc="180" StartAngle="45" Hollow="10")", 3 },
        { "Spinner single colour", R"(DisplayAs="Spinner" NumStrings="3" NodesPerArm="5" ArmsPerString="2" StringType="Single Color White")", 3 },
        { "Spinner 3 channel RGB, right to left", R"(DisplayAs="Spinner" NumStrings="4" NodesPerArm="5" ArmsPerString="1" StringType="3 Channel RGB" Dir="R")", 4 },

        { "Star", R"(DisplayAs="Star" NumStrings="3" NodesPerString="20" StarPoints="5")", 3 },
        { "Star legacy direction and start side", R"(DisplayAs="Star" NumStrings="3" NodesPerString="20" StarPoints="5" Dir="R" StartSide="T")", 3 },
        { "Star layers not aligned to strings", R"(DisplayAs="Star" NumStrings="3" NodesPerString="20" StarPoints="6" LayerSizes="25,20,15" StarStartLocation="Bottom Ctr-CCW")", 3 },
        { "Star inside start, layers short of the nodes", R"(DisplayAs="Star" NumStrings="2" NodesPerString="25" StarPoints="5" LayerSizes="10,10" StarStartLocation="Top Ctr-CW Inside")", 2 },
        { "Star RGBW, 4 layers", R"(DisplayAs="Star" NumStrings="4" NodesPerString="15" StarPoints="5" StringType="RGBW Nodes" LayerSizes="20,16,14,10" StarStartLocation="Left Bottom-CW")", 4 },
        { "Star single colour, layer per string", R"(DisplayAs="Star" NumStrings="3" NodesPerString="20" StarPoints="5" StringType="Single Color White" LayerSizes="20,20,20")", 3 },

        { "Wreath", R"(DisplayAs="Wreath" NumStrings="3" NodesPerString="10")", 3 },
        { "Wreath right to left, top start", R"(DisplayAs="Wreath" NumStrings="2" NodesPerString="12" Dir="R" StartSide="T")", 2 },
        { "Wreath single colour", R"(DisplayAs="Wreath" NumStrings="4" NodesPerString="10" StringType="Single Color White")", 4 },
        { "Wreath RGBW, right to left", R"(DisplayAs="Wreath" NumStrings="3" NodesPerString="8" Dir="R" StringType="RGBW Nodes")", 3 },
        { "Wreath 4 channel RGBW", R"(DisplayAs="Wreath" NumStrings="2" NodesPerString="6" StringType="4 Channel RGBW")", 2 },

        { "Icicles", R"(DisplayAs="Icicles" NumStrings="3" NodesPerString="10" DropPattern="3,4,5,4")", 3, Check::OnSeparately },
        { "Icicles right to left, alternate nodes", R"(DisplayAs="Icicles" Dir="R" AlternateNodes="true" NumStrings="2" NodesPerString="12" DropPattern="5,3")", 2, Check::OnSeparately },
        { "Icicles single colour", R"(DisplayAs="Icicles" StringType="Single Color White" NumStrings="4" NodesPerString="8")", 4, Check::OnSeparately },
        { "Icicles 4 channel RGBW", R"(DisplayAs="Icicles" StringType="4 Channel RGBW" NumStrings="3" NodesPerString="6" DropPattern="2,3")", 3, Check::OnSeparately },
        { "Icicles RGBW, empty drop", R"(DisplayAs="Icicles" StringType="RGBW Nodes" StartSide="T" NumStrings="4" NodesPerString="7" DropPattern="4,0,2")", 4, Check::OnSeparately },
        { "Icicles node single colour", R"(DisplayAs="Icicles" StringType="Node Single Color" NumStrings="2" NodesPerString="9")", 2, Check::OnSeparately },

        { "Custom", R"(DisplayAs="Custom" CustomWidth="6" CustomHeight="1" CustomModel="1,2,3,4,5,6" CustomStrings="3")", 3, Check::OnSeparately },
        { "Custom uneven start nodes, RGBW", R"(DisplayAs="Custom" StringType="RGBW Nodes" CustomWidth="4" CustomHeight="3" CustomModel="1,2,3,4;8,7,6,5;9,10,11,12" CustomStrings="4" NodeStart1="1" NodeStart2="2" NodeStart3="7" NodeStart4="10")", 4, Check::OnSeparately },
        { "Custom start nodes out of order, compressed", R"(DisplayAs="Custom" CustomWidth="4" CustomHeight="2" CustomModelCompressed="1,0,0;2,0,1;3,0,2;4,0,3;5,1,3;6,1,2;7,1,1;8,1,0" CustomStrings="2" NodeStart1="5" NodeStart2="1")", 2, Check::OnSeparately, true, false },
        { "Custom 2 layers", R"(DisplayAs="Custom" CustomWidth="3" CustomHeight="2" Depth="2" CustomModel="1,2,3;6,5,4|7,8,9;12,11,10" CustomStrings="3")", 3, Check::OnSeparately },
        { "Custom single colour, shared and blank cells", R"(DisplayAs="Custom" StringType="Single Color White" CustomWidth="4" CustomHeight="2" CustomModel="1,2,,3;4,1,5,6" CustomStrings="3")", 3, Check::OnSeparately },
        { "Custom unused node numbers", R"(DisplayAs="Custom" CustomWidth="4" CustomHeight="2" CustomModel="1,2,,4;5,6,8," CustomStrings="2")", 2, Check::OnSeparately, false },
    };
}

// One-based start channel for each string: far apart, with the last string below the first
std::vector<int32_t> SpreadStarts(int strings) {
    std::vector<int32_t> r;
    for (int i = 0; i < strings - 1; ++i) {
        r.push_back(10000 * (i + 1) + 1);
    }
    r.push_back(1);
    return r;
}

void CheckIndivStarts(const AllModelCase& tc, bool checkOff, bool checkOn) {
    INFO(tc.name);
    auto starts = SpreadStarts(tc.strings);

    ShowFixture offShow;
    Model* off = offShow.Add("<model name=\"Off\" StartChannel=\"" + std::to_string(starts[0]) + "\" " + tc.attrs + "/>");
    uint32_t n = off->GetNodeCount();
    REQUIRE(n > 0);

    if (checkOff && tc.packed) {
        std::vector<std::pair<uint32_t, uint32_t>> ranges;
        for (uint32_t k = 0; k < n; ++k) {
            ranges.push_back({ off->GetNode(k)->ActChan, off->GetNode(k)->GetChanCount() });
        }
        std::sort(ranges.begin(), ranges.end());
        uint32_t next = (uint32_t)starts[0] - 1;
        bool packed = true;
        for (const auto& [chan, count] : ranges) {
            packed = packed && chan == next;
            next = chan + count;
        }
        CHECK(packed);
    }
    if (!checkOn) {
        return;
    }

    std::string indiv = " Advanced=\"1\"";
    for (int i = 0; i < tc.strings; ++i) {
        indiv += " String" + std::to_string(i + 1) + "=\"" + std::to_string(starts[i]) + "\"";
    }
    ShowFixture onShow;
    Model* on = onShow.Add("<model name=\"On\" StartChannel=\"" + std::to_string(starts[0]) + "\" " + tc.attrs + indiv + "/>");
    REQUIRE(on->GetNodeCount() == n);

    // Reversed Candy Canes reorder their string starts, so pair the two builds by string slot
    std::vector<int32_t> offStarts, onStarts, wantStarts;
    for (int i = 0; i < tc.strings; ++i) {
        offStarts.push_back(off->GetStringStartChan(i));
        onStarts.push_back(on->GetStringStartChan(i));
        wantStarts.push_back(starts[i] - 1);
    }
    auto sortedOn = onStarts;
    std::sort(sortedOn.begin(), sortedOn.end());
    std::sort(wantStarts.begin(), wantStarts.end());
    CHECK(sortedOn == wantStarts);

    int wrong = 0;
    std::string firstWrong;
    for (uint32_t k = 0; k < n; ++k) {
        uint32_t offChan = off->GetNode(k)->ActChan;
        int str = -1;
        for (int i = 0; i < tc.strings; ++i) {
            if ((uint32_t)offStarts[i] <= offChan && (str < 0 || offStarts[i] >= offStarts[str])) {
                str = i;
            }
        }
        REQUIRE(str >= 0);
        uint32_t want = (uint32_t)onStarts[str] + (offChan - (uint32_t)offStarts[str]);
        uint32_t got = on->GetNode(k)->ActChan;
        if (got != want && wrong++ == 0) {
            firstWrong = "node " + std::to_string(k) + " (string slot " + std::to_string(str + 1) + "): " + std::to_string(got) + ", expected " + std::to_string(want);
        }
    }
    INFO(firstWrong);
    CHECK(wrong == 0);
}

} // namespace

TEST_CASE("Individual start channels move each string of every model type", "[models][indivstart][allmodels]") {
    for (const auto& tc : AllModelCases()) {
        CheckIndivStarts(tc, true, tc.check == Check::Both);
    }
}

TEST_CASE("Individual start channels move each string of Icicles, Custom and MultiPoint variants", "[models][indivstart]") {
    for (const auto& tc : AllModelCases()) {
        if (tc.check == Check::OnSeparately) {
            CheckIndivStarts(tc, false, true);
        }
    }
}

TEST_CASE("Turning on individual start channels leaves every model type's channels where they were", "[models][indivstart][allmodels][defaults]") {
    for (const auto& tc : AllModelCases()) {
        if (!tc.defaultsKeepLayout) {
            continue;
        }
        INFO(tc.name);
        ShowFixture show;
        Model* m = show.Add("<model name=\"M\" StartChannel=\"1\" " + tc.attrs + "/>");
        auto off = Channels(m);
        TurnOnIndivStarts(m);
        CHECK(Channels(m) == off);
    }
}

namespace {
Model* LoadOne(ShowFixture& f, const std::string& xml, const char* name) {
    pugi::xml_document doc;
    REQUIRE(doc.load_string(("<xrgb><models>" + xml + "</models></xrgb>").c_str()));
    f.mm.LoadModels(doc.child("xrgb").child("models"), 100, 100);
    Model* m = f.mm.GetModel(name);
    REQUIRE(m != nullptr);
    return m;
}

const std::string kOldIcicles = R"(DisplayAs="Icicles" NumStrings="3" NodesPerString="10" DropPattern="3,4,5,4" SourceVersion="2026.22" Advanced="1")";
} // namespace

TEST_CASE("A base show folder model saved before the change keeps where its strings were", "[models][indivstart][migrate][basemerge]") {
    const std::string base = R"(<model name="I" StartChannel="1001" )" + kOldIcicles + R"( String1="1001" String2="301" String3="601")";
    TempDir dir;
    ShowFixture f;
    LoadOne(f, base + R"( FromBase="1"/>)", "I");
    std::vector<uint32_t> want;
    Run(want, 1000, 30);
    bool accept = false, reject = false, changed = false;

    SECTION("the base model is the one already loaded") {
        dir.Write("xlights_rgbeffects.xml", "<xrgb><models>" + base + "/></models></xrgb>");
        REQUIRE(f.mm.MergeFromBase(dir.path.string(), false, accept, reject, &changed));
        Model* m = f.mm.GetModel("I");
        CHECK(Channels(m) == want);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1001", "1031", "1061" });
        CHECK_FALSE(changed);
    }

    SECTION("the base model changed") {
        dir.Write("xlights_rgbeffects.xml", "<xrgb><models>" + base + R"( Description="v2"/></models></xrgb>)");
        REQUIRE(f.mm.MergeFromBase(dir.path.string(), false, accept, reject, &changed));
        Model* m = f.mm.GetModel("I");
        CHECK(m->GetDescription() == "v2");
        CHECK(Channels(m) == want);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1001", "1031", "1061" });
        CHECK(changed);
    }
}

TEST_CASE("A start channel entry naming a model that isn't there doesn't hold back the models chained after it", "[models][indivstart][startchannel]") {
    ShowFixture f;
    // An entry past the string count, left from when the model had four strings, names a deleted model
    Model* c = f.Add(Icicles("Ccc", R"(Advanced="1" String1="1001" String2="1031" String3="1061")"));
    c->ResizeIndivStartChannels(4);
    c->SetIndividualStartChannel(3, ">Gone:1");
    Model* b = f.Add(R"(<model name="Bbb" DisplayAs="Single Line" StartChannel=">Ccc:1" NumStrings="1" NodesPerString="10"/>)");
    f.mm.RecalcStartChannels();
    CHECK(c->CouldComputeStartChannel);
    CHECK(b->CouldComputeStartChannel);
    std::vector<uint32_t> want;
    Run(want, 1090, 10);
    CHECK(Channels(b) == want);
}

TEST_CASE("String1 relative to another model waits for that model when the model start channel doesn't", "[models][indivstart][startchannel]") {
    ShowFixture f;
    Model* m = f.Add(Icicles("Aaa", R"(Advanced="1" String1=">Garage:1" String2="" String3="")"));
    f.Add(R"(<model name="Garage" DisplayAs="Single Line" StartChannel="501" NumStrings="1" NodesPerString="10"/>)");
    f.mm.RecalcStartChannels();
    std::vector<uint32_t> want;
    Run(want, 530, 30);
    CHECK(Channels(m) == want);
    CHECK(m->CouldComputeStartChannel);
}

TEST_CASE("Start channels written with < wait for the model they name", "[models][indivstart][startchannel]") {
    ShowFixture f;
    std::vector<uint32_t> want;

    SECTION("the model start channel") {
        Model* m = f.Add(R"(<model name="Aaa" DisplayAs="Single Line" StartChannel="<Garage:1" NumStrings="1" NodesPerString="10"/>)");
        f.Add(R"(<model name="Garage" DisplayAs="Single Line" StartChannel="501" NumStrings="1" NodesPerString="10"/>)");
        f.mm.RecalcStartChannels();
        Run(want, 530, 10);
        CHECK(Channels(m) == want);
    }

    SECTION("a string") {
        Model* m = f.Add(Icicles("Aaa", R"(Advanced="1" String1="1" String2="<Garage:1" String3="")"));
        f.Add(R"(<model name="Garage" DisplayAs="Single Line" StartChannel="501" NumStrings="1" NodesPerString="10"/>)");
        f.mm.RecalcStartChannels();
        Run(want, 0, 10);
        Run(want, 530, 10);
        Run(want, 560, 10);
        CHECK(Channels(m) == want);
    }
}

TEST_CASE("A model saved before the change is rewritten even when some of its start channels don't resolve", "[models][indivstart][migrate]") {
    std::vector<uint32_t> want;

    SECTION("String2..N naming a deleted model: the version that saved them never read them") {
        ShowFixture f;
        Model* m = LoadOne(f, R"(<model name="I" StartChannel="1001" )" + kOldIcicles + R"( String1="1001" String2=">Gone:1" String3="601"/>)", "I");
        Run(want, 1000, 30);
        CHECK(Channels(m) == want);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1001", "1031", "1061" });
    }

    SECTION("String1 relative to a model that isn't there yet: the strings follow it in that form") {
        ShowFixture f;
        Model* m = LoadOne(f, R"(<model name="I" StartChannel=">Gone:1" )" + kOldIcicles + R"( String1=">Gone:1" String2="301" String3="601"/>)", "I");
        CHECK(IndivStarts(m) == std::vector<std::string>{ ">Gone:1", ">Gone:31", ">Gone:61" });
        f.Add(R"(<model name="Gone" DisplayAs="Single Line" StartChannel="501" NumStrings="1" NodesPerString="10"/>)");
        f.mm.RecalcStartChannels();
        Run(want, 530, 30);
        CHECK(Channels(m) == want);
    }

    SECTION("String1 on a controller that isn't in the show: the strings count on in its universe") {
        ShowFixture f;
        Model* m = LoadOne(f, R"(<model name="I" StartChannel="#10.0.0.9:1:1" )" + kOldIcicles + R"( String1="#10.0.0.9:1:1" String2="301" String3="601"/>)", "I");
        CHECK(IndivStarts(m) == std::vector<std::string>{ "#10.0.0.9:1:1", "#10.0.0.9:1:31", "#10.0.0.9:1:61" });
        Run(want, 0, 30);
        CHECK(Channels(m) == want);
    }
}

TEST_CASE("Poly Line strings with uneven start nodes follow the previous string by its own length", "[models][indivstart][polyline]") {
    ShowFixture f;
    // 60 nodes, strings at nodes 1, 5 and 50
    const std::string poly = R"(<model name="P" DisplayAs="Poly Line" StartChannel="1" PolyStrings="3" NodesPerString="60" NumPoints="2" PointData="0,0,0,10,0,0" PolyNode1="1" PolyNode2="5" PolyNode3="50" Advanced="1" String1="1")";

    SECTION("strings with no start channel of their own start at their start nodes") {
        Model* m = f.Add(poly + "/>");
        REQUIRE(m->GetNodeCount() == 60);
        CHECK(m->GetStringStartChan(1) == 12);
        CHECK(m->GetStringStartChan(2) == 147);
    }

    SECTION("strings at their start nodes count as following the previous string") {
        Model* m = f.Add(poly + R"( String2="13" String3="148"/>)");
        CHECK(m->StartChannelAfterPreviousString(1) == "13");
        CHECK(m->StartChannelAfterPreviousString(2) == "148");
        CHECK(m->GetStringsFollowingPrevious() == std::vector<bool>{ false, true, true });
    }
}

TEST_CASE("Packed positions are worked out from where every model was before any was rewritten", "[models][indivstart][migrate]") {
    // Before the change Ice ended at 1090, so Cus's String1 (>Ice:1) was below String2 and the packing started
    // at String1. Ice's stale String2..N put its end at 5060, above String2.
    ShowFixture f;
    LoadOne(f,
            R"(<model name="Ice" StartChannel="1001" )" + kOldIcicles + R"( String1="1001" String2="5001" String3="5031"/>)"
            R"(<model name="Cus" DisplayAs="Custom" StartChannel=">Ice:1" CustomWidth="6" CustomHeight="1" CustomModel="1,2,3,4,5,6" CustomStrings="3" NodeStart1="1" NodeStart2="3" NodeStart3="5" SourceVersion="2026.22" Advanced="1" String1=">Ice:1" String2="2001" String3="3001"/>)",
            "Cus");
    Model* m = f.mm.GetModel("Cus");
    std::vector<uint32_t> want;
    Run(want, 1090, 6);
    CHECK(Channels(m) == want);
    CHECK(IndivStarts(m) == std::vector<std::string>{ ">Ice:1", ">Ice:7", ">Ice:13" });
}

TEST_CASE("A string start channel that runs onto the next controller names that controller", "[models][indivstart][migrate]") {
    ControllerShow f;
    // Ctl1's universe 2 ends at 1020; String2 starts at 1021, Ctl2's first channel
    Model* m = LoadOne(f, R"(<model name="I" StartChannel="#10.0.0.5:2:481" )" + kOldIcicles + R"( String1="#10.0.0.5:2:481" String2="301" String3="601"/>)", "I");
    CHECK(IndivStarts(m) == std::vector<std::string>{ "#10.0.0.5:2:481", "#10.0.0.6:1:1", "#10.0.0.6:1:31" });
    std::vector<uint32_t> want;
    Run(want, 990, 30);
    CHECK(Channels(m) == want);
}

TEST_CASE("MultiPoint strings without start nodes start at the even split", "[models][indivstart][multipoint]") {
    ShowFixture f;
    Model* m = f.Add(R"(<model name="M" DisplayAs="MultiPoint" StartChannel="1" MultiStrings="2" )" + MultiPointPoints(6) + "/>");
    CHECK(m->GetStringStartChan(0) == 0);
    CHECK(m->GetStringStartChan(1) == 9);
    CHECK(m->NodesPerString(1) == 3);
}

TEST_CASE("MultiPoint string highlighting and the wiring view use each point's own string", "[models][indivstart][multipoint]") {
    ShowFixture f;
    const std::string mp = R"(<model name="M" DisplayAs="MultiPoint" StartChannel="1" MultiStrings="2" )" + MultiPointPoints(6);

    SECTION("with individual start channels") {
        Model* m = f.Add(mp + R"( Advanced="1" String1="1" String2="301"/>)");
        CHECK(m->GetNodePhysicalStringIndex(0) == 0);
        CHECK(m->GetNodePhysicalStringIndex(2) == 0);
        CHECK(m->GetNodePhysicalStringIndex(3) == 1);
        CHECK(m->GetNodePhysicalStringIndex(5) == 1);
    }

    SECTION("without") {
        Model* m = f.Add(mp + R"( MultiNode1="1" MultiNode2="5"/>)");
        CHECK(m->GetNodePhysicalStringIndex(3) == 0);
        CHECK(m->GetNodePhysicalStringIndex(4) == 1);
    }
}

TEST_CASE("MultiPoint under Smart Remote Ts splits its points over every string", "[models][indivstart][multipoint]") {
    ShowFixture f;
    Model* m = f.Add(R"(<model name="M" DisplayAs="MultiPoint" StartChannel="1" MultiStrings="4" )" + MultiPointPoints(8) +
                     R"( Advanced="1" String1="1" String2="101" String3="201" String4="301"><ControllerConnection Port="1" Protocol="ws2811" ts="2"/></model>)");
    CHECK(Channels(m) == std::vector<uint32_t>{ 0, 3, 100, 103, 200, 203, 300, 303 });
    CHECK(m->ComputeStringStartNode(2) == 5);
    CHECK(m->ComputeStringStartNode(3) == 7);
}

TEST_CASE("Deleting a model moves the strings that started relative to it into its place", "[models][indivstart][startchannel]") {
    ShowFixture f;
    f.Add(R"(<model name="S" DisplayAs="Single Line" StartChannel="1001" NumStrings="1" NodesPerString="10"/>)");
    std::vector<uint32_t> want;

    SECTION("strings after it") {
        Model* m = f.Add(Icicles("I", R"(Advanced="1" String1="1" String2=">S:1" String3=">S:31")"));
        // the iPad marks the models this names as changed, so their records are saved with the delete
        CHECK(m->IndivStartChannelsName("S"));
        CHECK_FALSE(m->IndivStartChannelsName("T"));
        REQUIRE(f.mm.Delete("S", false));
        CHECK_FALSE(m->IndivStartChannelsName("S"));
        f.mm.RecalcStartChannels();
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1", "1001", "1031" });
        Run(want, 0, 10);
        Run(want, 1000, 20);
        CHECK(Channels(m) == want);
        CHECK(m->CouldComputeStartChannel);
    }

    SECTION("a model chained to it, String1 included") {
        Model* m = f.Add(R"(<model name="J" DisplayAs="Icicles" StartChannel=">S:1" NumStrings="3" NodesPerString="10" DropPattern="3,4,5,4" Advanced="1" String1=">S:1" String2=">S:31" String3=">S:61"/>)");
        REQUIRE(f.mm.Delete("S", false));
        f.mm.RecalcStartChannels();
        CHECK(m->ModelStartChannel == "1001");
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1001", "1031", "1061" });
        Run(want, 1000, 30);
        CHECK(Channels(m) == want);
    }

    SECTION("a string at its start") {
        Model* m = f.Add(Icicles("I", R"(Advanced="1" String1="1" String2="@S:1" String3="@S:31")"));
        REQUIRE(f.mm.Delete("S", false));
        f.mm.RecalcStartChannels();
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1", "1001", "1031" });
    }
}

TEST_CASE("An unset Custom start node is the split the nodes are placed with", "[models][indivstart][custom]") {
    ShowFixture f;
    // nodes 1,2,4,5,6,8: the split is of the highest node number, 8
    const std::string gaps = R"(DisplayAs="Custom" StartChannel="1" CustomWidth="4" CustomHeight="2" CustomModel="1,2,,4;5,6,8," CustomStrings="3")";

    SECTION("shown and filled in") {
        Model* m = f.Add("<model name=\"C\" " + gaps + "/>");
        CHECK(m->ComputeStringStartNode(1) == 3);
        CHECK(m->ComputeStringStartNode(2) == 6);
    }

    SECTION("loaded without start nodes") {
        Model* m = f.Add("<model name=\"C\" " + gaps + R"( Advanced="1" String1="1" String2="1001" String3="2001"/>)");
        CHECK(m->GetIndivStartNode(1) == 3);
        CHECK(m->GetIndivStartNode(2) == 6);
    }
}

TEST_CASE("A base show folder record saved before the change isn't changed by its stale String2..N", "[models][indivstart][migrate][basemerge]") {
    // the base folder still has the 2026.22 record; the show's copy was loaded, rewritten and saved by this version
    const std::string base = R"(<model name="I" StartChannel="1001" )" + kOldIcicles + R"( String1="1001" String2="301" String3="601"/>)";
    const std::string mine = R"(<model name="I" StartChannel="1001" DisplayAs="Icicles" NumStrings="3" NodesPerString="10" DropPattern="3,4,5,4" SourceVersion="2026.23.2" Advanced="1" String1="1001" String2="1031" String3="1061" FromBase="1"/>)";
    TempDir dir;
    dir.Write("xlights_rgbeffects.xml", "<xrgb><models>" + base + "</models><modelGroups/></xrgb>");

    SECTION("merged into the layout file before it is loaded") {
        pugi::xml_document doc;
        REQUIRE(doc.load_string(("<xrgb><models>" + mine + "</models><modelGroups/></xrgb>").c_str()));
        pugi::xml_node models = doc.child("xrgb").child("models");
        bool changed = false;
        REQUIRE(ModelManager::MergeBaseXml(dir.path.string(), models, doc.child("xrgb").child("modelGroups"), &changed));
        CHECK_FALSE(changed);
        CHECK(std::string(models.child("model").attribute("String2").as_string()) == "1031");
    }

    SECTION("merged into the loaded show: the model is kept, not replaced") {
        ShowFixture f;
        Model* m = LoadOne(f, mine, "I");
        bool accept = false, reject = false, changed = true;
        REQUIRE(f.mm.MergeFromBase(dir.path.string(), false, accept, reject, &changed));
        CHECK_FALSE(changed);
        CHECK(f.mm.GetModel("I") == m);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "1001", "1031", "1061" });
    }
}

TEST_CASE("A model from another show's layout saved before models had a SourceVersion is rewritten", "[models][indivstart][migrate]") {
    ShowFixture f;
    pugi::xml_document doc;
    REQUIRE(doc.load_string(R"(<model name="I" StartChannel="1001" DisplayAs="Icicles" NumStrings="3" NodesPerString="10" DropPattern="3,4,5,4" Advanced="1" String1="1001" String2="301" String3="601"/>)"));
    Model* m = f.mm.createAndAddModelFromFile(doc.first_child(), 100, 100);
    REQUIRE(m != nullptr);
    f.mm.RecalcStartChannels();
    std::vector<uint32_t> want;
    Run(want, 1000, 30);
    CHECK(Channels(m) == want);
    CHECK(IndivStarts(m) == std::vector<std::string>{ "1001", "1031", "1061" });
}

TEST_CASE("Filled-in string start channels keep the < form", "[models][indivstart][defaults]") {
    ShowFixture f;
    f.Add(R"(<model name="A" DisplayAs="Single Line" StartChannel="1" NumStrings="1" NodesPerString="10"/>)");
    Model* m = f.Add(R"(<model name="C" DisplayAs="Custom" StartChannel="<A:1" CustomWidth="6" CustomHeight="1" CustomModel="1,2,3,4,5,6" CustomStrings="3" NodeStart1="1" NodeStart2="3" NodeStart3="5"/>)");
    TurnOnIndivStarts(m);
    CHECK(IndivStarts(m) == std::vector<std::string>{ "<A:1", "<A:7", "<A:13" });
}

TEST_CASE("A #universe:channel start channel on a universe number two controllers use is written as a channel", "[models][indivstart][migrate]") {
    // universe 1 is on both controllers, so #1:1 would name Ctl1's
    ControllerShow f;
    Model* m = LoadOne(f, R"(<model name="I" StartChannel="#2:481" )" + kOldIcicles + R"( String1="#2:481" String2="301" String3="601"/>)", "I");
    CHECK(IndivStarts(m) == std::vector<std::string>{ "#2:481", "1021", "1051" });
    std::vector<uint32_t> want;
    Run(want, 990, 30);
    CHECK(Channels(m) == want);
}

TEST_CASE("A MultiPoint whose hand-set String2..N already follow one another is rewritten to where it was", "[models][indivstart][migrate][multipoint]") {
    // 2026.23 placed every point from String1 and never read String2..N, so a String2 typed in to follow String1
    // only looks like the layout this version places
    ShowFixture f;
    std::vector<uint32_t> want;

    SECTION("left to right, the strings' start nodes out of order") {
        Model* m = LoadOne(f, R"(<model name="M" DisplayAs="MultiPoint" StartChannel="110" MultiStrings="2" )" + MultiPointPoints(6) +
                                  R"( MultiNode1="4" MultiNode2="1" Advanced="1" String1="110" String2="101" SourceVersion="2026.23"/>)", "M");
        Run(want, 109, 6);
        CHECK(Channels(m) == want);
        CHECK(IndivStarts(m) == std::vector<std::string>{ "119", "110" });
        f.mm.RecalcStartChannels();
        CHECK(Channels(m) == want);
    }

    SECTION("right to left") {
        Model* m = LoadOne(f, R"(<model name="M" DisplayAs="MultiPoint" StartChannel="101" MultiStrings="2" Dir="R" )" + MultiPointPoints(6) +
                                  R"( MultiNode1="1" MultiNode2="4" Advanced="1" String1="101" String2="92" SourceVersion="2026.23"/>)", "M");
        CHECK(Channels(m) == std::vector<uint32_t>{ 115, 112, 109, 106, 103, 100 });
        CHECK(IndivStarts(m) == std::vector<std::string>{ "110", "101" });
        f.mm.RecalcStartChannels();
        CHECK(Channels(m) == std::vector<uint32_t>{ 115, 112, 109, 106, 103, 100 });
    }
}

TEST_CASE("A base show folder record saved before the change isn't changed by its rewritten String1", "[models][indivstart][migrate][basemerge]") {
    // The show's copies were loaded, rewritten and saved by this version. The rewrite moved String1 too: Custom
    // packs from its lowest string, and right to left MultiPoint's String1 holds the top of the model. The points
    // are written as the serializer writes them, as both files were.
    const std::string pts6 = R"(NumPoints="6" PointData="0.000000,0.000000,0.000000,10.000000,0.000000,0.000000,20.000000,0.000000,0.000000,30.000000,0.000000,0.000000,40.000000,0.000000,0.000000,50.000000,0.000000,0.000000")";
    const std::string base =
        R"(<model name="C" DisplayAs="Custom" StartChannel="1001" CustomWidth="6" CustomHeight="1" CustomModel="1,2,3,4,5,6" CustomStrings="3" NodeStart1="1" NodeStart2="3" NodeStart3="5" SourceVersion="2026.22" Advanced="1" String1="1001" String2="19" String3="37"/>)"
        R"(<model name="M" DisplayAs="MultiPoint" StartChannel="101" MultiStrings="3" Dir="R" )" + pts6 + R"( MultiNode1="1" MultiNode2="4" MultiNode3="6" SourceVersion="2026.22" Advanced="1" String1="101" String2="104" String3="107"/>)";
    const std::string mine =
        R"(<model name="C" DisplayAs="Custom" StartChannel="1001" CustomWidth="6" CustomHeight="1" CustomModel="1,2,3,4,5,6" CustomStrings="3" NodeStart1="1" NodeStart2="3" NodeStart3="5" SourceVersion="2026.23.2" Advanced="1" String1="19" String2="25" String3="31" FromBase="1"/>)"
        R"(<model name="M" DisplayAs="MultiPoint" StartChannel="101" MultiStrings="3" Dir="R" )" + pts6 + R"( MultiNode1="1" MultiNode2="4" MultiNode3="6" SourceVersion="2026.23.2" Advanced="1" String1="110" String2="104" String3="101" FromBase="1"/>)";
    TempDir dir;
    dir.Write("xlights_rgbeffects.xml", "<xrgb><models>" + base + "</models><modelGroups/></xrgb>");

    SECTION("merged into the layout file before it is loaded") {
        pugi::xml_document doc;
        REQUIRE(doc.load_string(("<xrgb><models>" + mine + "</models><modelGroups/></xrgb>").c_str()));
        bool changed = false;
        REQUIRE(ModelManager::MergeBaseXml(dir.path.string(), doc.child("xrgb").child("models"), doc.child("xrgb").child("modelGroups"), &changed));
        CHECK_FALSE(changed);
    }

    SECTION("merged into the loaded show") {
        ShowFixture f;
        pugi::xml_document doc;
        REQUIRE(doc.load_string(("<xrgb><models>" + mine + "</models></xrgb>").c_str()));
        f.mm.LoadModels(doc.child("xrgb").child("models"), 100, 100);
        Model* c = f.mm.GetModel("C");
        Model* m = f.mm.GetModel("M");
        bool accept = false, reject = false, changed = true;
        REQUIRE(f.mm.MergeFromBase(dir.path.string(), false, accept, reject, &changed));
        CHECK_FALSE(changed);
        CHECK(f.mm.GetModel("C") == c);
        CHECK(f.mm.GetModel("M") == m);
    }
}

TEST_CASE("MultiPoint start nodes are saved", "[models][indivstart][multipoint][serialization]") {
    // They decide which points each string takes, so a save that dropped them moved the strings at the next load
    ShowFixture f;
    Model* m = LoadOne(f, R"(<model name="M" DisplayAs="MultiPoint" StartChannel="1" MultiStrings="3" )" + MultiPointPoints(6) +
                              R"( MultiNode1="1" MultiNode2="2" MultiNode3="5" Advanced="1" String1="1" String2="101" String3="201" SourceVersion="2026.23.2"/>)", "M");
    std::vector<uint32_t> placed = Channels(m);
    CHECK(placed == std::vector<uint32_t>{ 0, 100, 103, 106, 200, 203 });
    pugi::xml_document doc;
    pugi::xml_node out = doc.append_child("models");
    XmlSerializingVisitor v(out);
    m->Accept(v);
    pugi::xml_node saved = out.first_child();
    CHECK(std::string(saved.attribute("MultiNode1").as_string()) == "1");
    CHECK(std::string(saved.attribute("MultiNode2").as_string()) == "2");
    CHECK(std::string(saved.attribute("MultiNode3").as_string()) == "5");
    ShowFixture g;
    g.mm.LoadModels(out, 100, 100);
    Model* again = g.mm.GetModel("M");
    REQUIRE(again != nullptr);
    CHECK(Channels(again) == placed);
}
