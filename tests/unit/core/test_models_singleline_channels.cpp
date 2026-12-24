#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include <pugixml.hpp>

#include "models/Model.h"
#include "models/ModelManager.h"
#include "models/Node.h"
#include "outputs/OutputManager.h"

// Single Line channel placement and the node numbers worked out from it.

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

std::vector<uint32_t> NodeNumbers(const Model* m) {
    std::vector<uint32_t> r;
    for (uint32_t i = 0; i < m->GetNodeCount(); ++i) {
        r.push_back(m->GetNodeNumber((size_t)i));
    }
    return r;
}

std::vector<uint32_t> Range(uint32_t from, uint32_t to) {
    std::vector<uint32_t> v;
    if (from <= to) {
        for (uint32_t i = from; i <= to; ++i) v.push_back(i);
    } else {
        for (uint32_t i = from; i >= to; --i) v.push_back(i);
    }
    return v;
}

std::string Line(const std::string& extra, const std::string& children = "") {
    return "<model name=\"L\" DisplayAs=\"Single Line\" StartChannel=\"1\" " + extra + ">" + children + "</model>";
}

} // namespace

TEST_CASE("Right to left Single Line counts down within each string", "[models][singleline]") {
    ShowFixture f;

    SECTION("without Smart Ts the channels are unchanged") {
        Model* m = f.Add(Line(R"(NumStrings="4" NodesPerString="3" Dir="R")"));
        CHECK(Channels(m) == std::vector<uint32_t>{ 6, 3, 0, 15, 12, 9, 24, 21, 18, 33, 30, 27 });
    }

    SECTION("with Smart Ts each string mirrors its left to right channels") {
        Model* ltor = f.Add(Line(R"(NumStrings="4" NodesPerString="3")", R"(<ControllerConnection ts="2"/>)"));
        std::vector<uint32_t> forward = Channels(ltor);
        REQUIRE(forward == std::vector<uint32_t>{ 0, 3, 6, 18, 21, 24, 36, 39, 42, 54, 57, 60 });

        ShowFixture g;
        Model* rtol = g.Add(Line(R"(NumStrings="4" NodesPerString="3" Dir="R")", R"(<ControllerConnection ts="2"/>)"));
        // Used to start NodesPerString() (a whole Ts group) past each string's start: 33 30 27 51 ...,
        // and the last string ran below the model's start
        CHECK(Channels(rtol) == std::vector<uint32_t>{ 6, 3, 0, 24, 21, 18, 42, 39, 36, 60, 57, 54 });
        CHECK(rtol->GetFirstChannel() == ltor->GetFirstChannel());
        CHECK(rtol->GetLastChannel() == ltor->GetLastChannel());
    }
}

TEST_CASE("Node numbers count nodes, not three-channel steps", "[models][singleline]") {
    ShowFixture f;

    SECTION("RGB") {
        Model* m = f.Add(Line(R"(NumStrings="1" NodesPerString="10")"));
        CHECK(NodeNumbers(m) == Range(1, 10));
    }

    SECTION("RGBW") {
        Model* m = f.Add(Line(R"(NumStrings="1" NodesPerString="10" StringType="RGBW Nodes")"));
        REQUIRE(m->GetNode(1)->ActChan - m->GetNode(0)->ActChan == 4);
        // Used to give 1 2 3 5 6 7 9 10 11 13
        CHECK(NodeNumbers(m) == Range(1, 10));
    }

    SECTION("RGBW, two strings, right to left") {
        Model* m = f.Add(Line(R"(NumStrings="2" NodesPerString="10" StringType="RGBW Nodes" Dir="R")"));
        std::vector<uint32_t> expected = Range(10, 1);
        std::vector<uint32_t> second = Range(20, 11);
        expected.insert(expected.end(), second.begin(), second.end());
        CHECK(NodeNumbers(m) == expected);
    }

    SECTION("one channel per node") {
        Model* m = f.Add(Line(R"(NumStrings="1" NodesPerString="10" StringType="Node Single Color")"));
        REQUIRE(m->GetNodeCount() == 10);
        REQUIRE(m->GetNode(1)->ActChan - m->GetNode(0)->ActChan == 1);
        // Used to give 1 1 1 2 2 2 3 3 3 4
        CHECK(NodeNumbers(m) == Range(1, 10));
    }
}
