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
