#include <string>

#include <catch2/catch_test_macros.hpp>

#include <pugixml.hpp>

#include "models/Model.h"
#include "models/ModelManager.h"
#include "outputs/OutputManager.h"
#include "utils/FloatChecks.h"

namespace {

struct ShowFixture {
    OutputManager om;
    ModelManager mm{ &om };

    Model* Make(const std::string& attrs) {
        pugi::xml_document doc;
        std::string xml = "<model name=\"S\" DisplayAs=\"Sphere\" StartChannel=\"1\" " + attrs + "/>";
        REQUIRE(doc.load_string(xml.c_str()));
        Model* m = mm.createAndAddModel(doc.first_child(), 100, 100);
        REQUIRE(m != nullptr);
        mm.RecalcStartChannels();
        return m;
    }
};

void CheckAllCoordsFinite(const Model* m) {
    REQUIRE(m->GetNodeCount() > 0);
    for (uint32_t i = 0; i < m->GetNodeCount(); ++i) {
        const auto& c = m->GetNode(i)->Coords[0];
        INFO("node " << i);
        CHECK(xl::isfinite(c.screenX));
        CHECK(xl::isfinite(c.screenY));
        CHECK(xl::isfinite(c.screenZ));
    }
}

} // namespace

TEST_CASE("Sphere with one node per string has finite node positions", "[models]") {
    ShowFixture f;
    Model* m = f.Make("NumStrings=\"4\" NodesPerString=\"1\"");
    CHECK(m->GetDefaultBufferHt() == 1);
    CheckAllCoordsFinite(m);
}

TEST_CASE("Sphere with as many strands as nodes per string has finite node positions", "[models]") {
    ShowFixture f;
    Model* m = f.Make("NumStrings=\"1\" NodesPerString=\"4\" StrandsPerString=\"4\"");
    CHECK(m->GetDefaultBufferWi() == 4);
    CHECK(m->GetDefaultBufferHt() == 1);
    CheckAllCoordsFinite(m);
}
