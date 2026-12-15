#include <algorithm>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include <pugixml.hpp>

#include "models/Model.h"
#include "models/ModelGroup.h"
#include "models/ModelManager.h"
#include "models/Node.h"
#include "outputs/OutputManager.h"

namespace {

struct ScaledStackShow {
    OutputManager om;
    ModelManager mm{ &om };

    Model* Add(const std::string& xml) {
        pugi::xml_document doc;
        REQUIRE(doc.load_string(xml.c_str()));
        Model* m = mm.createAndAddModel(doc.first_child(), 100, 100);
        REQUIRE(m != nullptr);
        return m;
    }

    ModelGroup* Build() {
        Add(R"(<model name="M1" DisplayAs="Horiz Matrix" NumStrings="10" NodesPerString="10" StrandsPerString="1" StartChannel="1" WorldPosX="100" WorldPosY="100"/>)");
        Add(R"(<model name="M2" DisplayAs="Horiz Matrix" NumStrings="10" NodesPerString="10" StrandsPerString="1" StartChannel="1" WorldPosX="300" WorldPosY="100"/>)");
        Add(R"(<model name="M3" DisplayAs="Horiz Matrix" NumStrings="10" NodesPerString="10" StrandsPerString="1" StartChannel="1" WorldPosX="500" WorldPosY="100"/>)");
        mm.RecalcStartChannels();
        auto* g = dynamic_cast<ModelGroup*>(Add(R"(<modelGroup name="G" models="M1,M2,M3" layout="minimalGrid" GridSize="400"/>)"));
        REQUIRE(g != nullptr);
        return g;
    }
};

struct Extent {
    int w = 0;
    int h = 0;
    int maxX = -1;
    int maxY = -1;
};

Extent BuildStack(Model* g, const std::string& style) {
    std::vector<NodeBaseClassPtr> nodes;
    Extent e;
    g->InitRenderBufferNodes(style, "2D", "None", nodes, e.w, e.h, 0);
    for (const auto& n : nodes) {
        for (const auto& c : n->Coords) {
            e.maxX = std::max(e.maxX, c.bufX);
            e.maxY = std::max(e.maxY, c.bufY);
        }
    }
    return e;
}

}

TEST_CASE("Horizontal scaled stack fills the buffer when a member is inactive", "[models][group]") {
    ScaledStackShow show;
    ModelGroup* g = show.Build();
    show.mm.GetModel("M3")->SetActive(false);

    Extent e = BuildStack(g, "Horizontal Stack - Scaled");
    CHECK(e.w == 20);
    CHECK(e.h == 10);
    CHECK(e.maxX >= e.w - 2);
    CHECK(e.maxX < e.w);
}

TEST_CASE("Vertical scaled stack fills the buffer when a member is inactive", "[models][group]") {
    ScaledStackShow show;
    ModelGroup* g = show.Build();
    show.mm.GetModel("M2")->SetActive(false);

    Extent e = BuildStack(g, "Vertical Stack - Scaled");
    CHECK(e.w == 10);
    CHECK(e.h == 20);
    CHECK(e.maxY >= e.h - 2);
    CHECK(e.maxY < e.h);
}
