#include <set>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include <pugixml.hpp>

#include "XmlSerializer/XmlSerializeFunctions.h"
#include "XmlSerializer/XmlSerializingVisitor.h"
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

TEST_CASE("Sphere with one node per string exports as a 3D custom model", "[models]") {
    ShowFixture f;
    Model* m = f.Make("NumStrings=\"12\" NodesPerString=\"1\"");
    REQUIRE(m->GetDefaultBufferHt() == 1);

    pugi::xml_document out;
    XmlSerializingVisitor v(&out);
    m->ExportAsCustomXModel3D(v);
    pugi::xml_node cm = out.child("custommodel");
    REQUIRE(cm);

    // Every node lands in its own cell, all in the row the lowest lights of any sphere
    // export to: y == miny maps to row scale * BufferHt, the second-to-last row of the grid.
    std::set<int> found;
    for (const auto& layer : XmlSerialize::ParseCustomModel(cm.attribute("CustomModel").as_string())) {
        REQUIRE(layer.size() >= 2);
        for (size_t r = 0; r < layer.size(); ++r) {
            for (int n : layer[r]) {
                if (n != -1) {
                    CHECK(found.insert(n).second);
                    CHECK(r == layer.size() - 2);
                }
            }
        }
    }
    CHECK(found.size() == m->GetNodeCount());
}
