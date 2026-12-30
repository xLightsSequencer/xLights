#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include <pugixml.hpp>

#include "models/Model.h"
#include "models/ModelManager.h"
#include "models/Node.h"
#include "outputs/OutputManager.h"

// A right-to-left MultiPoint model puts its last point on the start channel and its first point on the
// highest channel, inside the model's own channels however many strings it has.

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

std::string MultiPoint(int points, const std::string& extra, const std::string& start = "101") {
    std::string data;
    for (int i = 0; i < points; ++i) {
        data += (i ? "," : "") + std::to_string(i * 10) + ",0,0";
    }
    return "<model name=\"M\" DisplayAs=\"MultiPoint\" StartChannel=\"" + start + "\" NumPoints=\"" + std::to_string(points) +
           "\" PointData=\"" + data + "\" " + extra + "/>";
}

// count down from the highest channel to the start, step channels apart
std::vector<uint32_t> Down(uint32_t start, int count, int step) {
    std::vector<uint32_t> v;
    for (int i = count - 1; i >= 0; --i) {
        v.push_back(start + i * step);
    }
    return v;
}

} // namespace

TEST_CASE("Right to left MultiPoint stays inside its own channels", "[models][multipoint]") {
    ShowFixture f;

    SECTION("one string") {
        Model* m = f.Add(MultiPoint(6, R"(MultiStrings="1" Dir="R")"));
        CHECK(Channels(m) == Down(100, 6, 3));
        CHECK(m->GetFirstChannel() == 100);
        CHECK(m->GetLastChannel() == 117);
    }

    SECTION("three strings") {
        Model* m = f.Add(MultiPoint(6, R"(MultiStrings="3" Dir="R")"));
        CHECK(Channels(m) == Down(100, 6, 3));
        CHECK(m->GetFirstChannel() == 100);
        CHECK(m->GetLastChannel() == 117);
    }

    SECTION("three strings with start nodes") {
        Model* m = f.Add(MultiPoint(6, R"(MultiStrings="3" Dir="R" MultiNode1="1" MultiNode2="4" MultiNode3="6")"));
        CHECK(Channels(m) == Down(100, 6, 3));
    }

    SECTION("RGBW") {
        Model* m = f.Add(MultiPoint(3, R"(MultiStrings="2" Dir="R" StringType="RGBW Nodes")"));
        CHECK(Channels(m) == Down(100, 3, 4));
    }

    SECTION("left to right is unchanged") {
        Model* m = f.Add(MultiPoint(6, R"(MultiStrings="3")"));
        CHECK(Channels(m) == std::vector<uint32_t>{ 100, 103, 106, 109, 112, 115 });
    }

    SECTION("it doesn't reach into the model before it") {
        // 100 points, 2 strings from channel 301: the first point used to land on 448 and the last on 151
        Model* before = f.Add(R"(<model name="Before" DisplayAs="Single Line" StartChannel="1" NumStrings="1" NodesPerString="100"/>)");
        Model* m = f.Add(MultiPoint(100, R"(MultiStrings="2" Dir="R")", "301"));
        CHECK(Channels(m) == Down(300, 100, 3));
        CHECK(m->GetFirstChannel() > before->GetLastChannel());
    }
}

TEST_CASE("Right to left MultiPoint string start channels hold each string's own points", "[models][multipoint]") {
    ShowFixture f;
    // 10 points over 3 strings: points 1-3, 4-6 and 7-10. Right to left the last string takes the lowest channels.
    Model* m = f.Add(MultiPoint(10, R"(MultiStrings="3" Dir="R")"));
    CHECK(Channels(m) == Down(100, 10, 3));
    CHECK(m->GetStringStartChan(0) == 121);
    CHECK(m->GetStringStartChan(1) == 112);
    CHECK(m->GetStringStartChan(2) == 100);
    CHECK(m->GetFirstChannel() == 100);

    // what controller upload reads: each string's channels from its start, NodesPerString(s) nodes long
    int node = 0;
    for (int s = 0; s < 3; ++s) {
        uint32_t lo = m->GetStringStartChan(s);
        uint32_t hi = lo + m->NodesPerString(s) * 3;
        for (int n = 0; n < m->NodesPerString(s); ++n, ++node) {
            CHECK(m->GetNode(node)->ActChan >= lo);
            CHECK(m->GetNode(node)->ActChan < hi);
        }
    }
    CHECK(node == 10);

    SECTION("left to right keeps point order") {
        Model* l = f.Add(MultiPoint(10, R"(MultiStrings="3")", "1"));
        CHECK(l->GetStringStartChan(0) == 0);
        CHECK(l->GetStringStartChan(1) == 9);
        CHECK(l->GetStringStartChan(2) == 18);
    }
}

TEST_CASE("MultiPoint starts at its start channel whatever String1's start node is", "[models][multipoint]") {
    // Through 2026.03 the start nodes didn't move the model; from 2026.04 the points began at String1's start node,
    // so the model ran that far past its own channels. 6 RGB points from channel 101 take 100..117.
    ShowFixture f;
    const std::vector<uint32_t> ltor{ 100, 103, 106, 109, 112, 115 };

    SECTION("left to right") {
        Model* m = f.Add(MultiPoint(6, R"(MultiStrings="2" MultiNode1="3" MultiNode2="5")"));
        CHECK(Channels(m) == ltor);
        // String1 also has the points below its start node
        CHECK(m->GetStringStartChan(0) == 100);
        CHECK(m->GetStringStartChan(1) == 112);
        CHECK(m->NodesPerString(0) == 4);
        CHECK(m->NodesPerString(1) == 2);
    }

    SECTION("start nodes out of order") {
        Model* m = f.Add(MultiPoint(6, R"(MultiStrings="3" MultiNode1="3" MultiNode2="1" MultiNode3="5")"));
        CHECK(Channels(m) == ltor);
        CHECK(m->GetStringStartChan(0) == 106);
        CHECK(m->GetStringStartChan(1) == 100);
        CHECK(m->GetStringStartChan(2) == 112);
    }

    SECTION("right to left") {
        Model* m = f.Add(MultiPoint(6, R"(MultiStrings="2" Dir="R" MultiNode1="3" MultiNode2="5")"));
        CHECK(Channels(m) == Down(100, 6, 3));
        CHECK(m->GetStringStartChan(0) == 106);
        CHECK(m->GetStringStartChan(1) == 100);
    }

    SECTION("right to left, a start node past the last point") {
        Model* m = f.Add(MultiPoint(6, R"(MultiStrings="2" Dir="R" MultiNode1="9" MultiNode2="1")"));
        CHECK(Channels(m) == Down(100, 6, 3));
        CHECK(m->GetStringStartChan(1) == 100);
    }

    SECTION("a single colour string") {
        Model* m = f.Add(MultiPoint(6, R"(MultiStrings="2" StringType="Single Color White" MultiNode1="3" MultiNode2="5")"));
        CHECK(m->GetFirstChannel() == 100);
        CHECK(m->GetStringStartChan(0) == 100);
    }

    SECTION("it doesn't reach into the model after it") {
        Model* m = f.Add(MultiPoint(6, R"(MultiStrings="2" MultiNode1="3" MultiNode2="5")"));
        Model* after = f.Add(R"(<model name="After" DisplayAs="Single Line" StartChannel="119" NumStrings="1" NodesPerString="10"/>)");
        CHECK(m->GetLastChannel() < after->GetFirstChannel());
    }

    SECTION("turning individual start channels on leaves the points where they were") {
        Model* m = f.Add(MultiPoint(6, R"(MultiStrings="2" MultiNode1="3" MultiNode2="5")"));
        m->SetHasIndividualStartChannels(true);
        m->ResetIndividualStartChannels();
        f.mm.RecalcStartChannels();
        CHECK(Channels(m) == ltor);
    }
}
