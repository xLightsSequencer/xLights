// "Keep XY" submodel ranges: an open-ended range such as "5-" must not produce a
// negative node index, and the submodel's start channel must be the first channel
// of its nodes (as it is for the default buffer style).
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <string>

#include <pugixml.hpp>

#include "models/Model.h"
#include "models/ModelManager.h"
#include "models/SubModel.h"
#include "outputs/OutputManager.h"

namespace {

struct LineShow {
    OutputManager om;
    ModelManager mm{ &om };
    Model* Line(const std::string& subModels) {
        std::string xml = "<model name=\"Line\" DisplayAs=\"Single Line\" parm1=\"1\" parm2=\"10\" parm3=\"1\" "
                          "StringType=\"RGB Nodes\" StartChannel=\"31\">" +
                          subModels + "</model>";
        pugi::xml_document doc;
        REQUIRE(doc.load_string(xml.c_str()));
        Model* m = mm.createAndAddModel(doc.first_child(), 100, 100);
        REQUIRE(m != nullptr);
        om.SomethingChanged();
        mm.RecalcStartChannels();
        return m;
    }
};

std::string Sub(const std::string& name, const std::string& style, const std::string& range) {
    return "<subModel name=\"" + name + "\" layout=\"horizontal\" type=\"ranges\" bufferstyle=\"" + style + "\" line0=\"" + range + "\"/>";
}

} // namespace

TEST_CASE("Keep XY submodel with an open-ended range stays inside the parent", "[models]") {
    const std::string range = GENERATE(std::string("5-"), std::string("5-0"));
    INFO("range " << range);
    LineShow s;
    Model* m = s.Line(Sub("XY", "Keep XY", range));
    auto* sm = dynamic_cast<SubModel*>(m->GetSubModel("XY"));
    REQUIRE(sm != nullptr);
    CHECK(sm->GetNodeCount() == 5);
    // nodes 1-5 of a line starting at channel 31 (0-based 30)
    CHECK(sm->GetFirstChannel() == 30);
    CHECK_FALSE(sm->IsNodesAllValid());
}

TEST_CASE("Keep XY submodel start channel matches the default buffer style", "[models]") {
    LineShow s;
    Model* m = s.Line(Sub("Default", "Default", "3-6") + Sub("XY", "Keep XY", "3-6"));
    Model* def = m->GetSubModel("Default");
    Model* xy = m->GetSubModel("XY");
    REQUIRE(def != nullptr);
    REQUIRE(xy != nullptr);
    // node 3 of a line starting at channel 31 begins at channel 37
    CHECK(def->GetModelStartChannel() == "37");
    CHECK(xy->GetModelStartChannel() == "37");
}
