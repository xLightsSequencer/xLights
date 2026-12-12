#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include <pugixml.hpp>

#include "models/Model.h"
#include "models/ModelManager.h"
#include "models/Node.h"
#include "outputs/OutputManager.h"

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
