#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <pugixml.hpp>

#include "XmlSerializer/XmlSerializeFunctions.h"
#include "XmlSerializer/XmlSerializer.h"
#include "XmlSerializer/XmlSerializingVisitor.h"
#include "models/Model.h"
#include "models/ModelManager.h"
#include "models/PolyPointScreenLocation.h"
#include "models/TwoPointScreenLocation.h"
#include "outputs/OutputManager.h"

using Catch::Matchers::WithinAbs;

// Layouts saved before 2018 (versionNumber 1/2) kept positions as fractions of the
// preview; loading them must place the models in world units, not stack them at 0,0.

namespace {

constexpr int kPreviewW = 1240;
constexpr int kPreviewH = 720;

struct LegacyShow {
    OutputManager om;
    ModelManager mm{ &om };
    pugi::xml_document doc;

    void Load(const std::string& modelsXml) {
        REQUIRE(doc.load_string(("<models>" + modelsXml + "</models>").c_str()));
        mm.LoadModels(doc.child("models"), kPreviewW, kPreviewH);
    }
};

void CheckWorldPos(const Model* m, float x, float y) {
    REQUIRE(m != nullptr);
    glm::vec3 p = m->GetModelScreenLocation().GetWorldPosition();
    CHECK_THAT(p.x, WithinAbs(x, 0.01));
    CHECK_THAT(p.y, WithinAbs(y, 0.01));
    CHECK_THAT(p.z, WithinAbs(0.0, 0.01));
}

std::string Serialize(const Model* m) {
    pugi::xml_document out;
    XmlSerializingVisitor v(&out);
    m->Accept(v);
    std::ostringstream os;
    out.save(os, "", pugi::format_raw);
    return os.str();
}

} // namespace

TEST_CASE("Version 1 boxed model is placed from its preview fractions", "[models][serialization][legacy]") {
    LegacyShow s;
    s.Load(R"(<model name="Column" DisplayAs="Vert Matrix" StringType="RGB Nodes" parm1="4" parm2="38" parm3="1" StartChannel="1"
                     offsetXpct="0.6238" offsetYpct="0.4866" PreviewScaleX="0.0145" PreviewScaleY="0.2191" PreviewRotation="15" versionNumber="1"/>)");
    const Model* m = s.mm.GetModel("Column");
    CheckWorldPos(m, kPreviewW * 0.6238f, kPreviewH * 0.4866f);

    const ModelScreenLocation& loc = m->GetModelScreenLocation();
    // The model's size on screen was PreviewScaleX/Y of the preview.
    CHECK_THAT(loc.GetRenderWi() * loc.GetScaleMatrix().x, WithinAbs(kPreviewW * 0.0145, 0.01));
    CHECK_THAT(loc.GetRenderHt() * loc.GetScaleMatrix().y, WithinAbs(kPreviewH * 0.2191, 0.01));
    CHECK_THAT(loc.GetRotation().z, WithinAbs(15.0, 0.001));

    const std::string saved = Serialize(m);
    CHECK(saved.find("offsetXpct") == std::string::npos);
    CHECK(saved.find("PreviewScaleX") == std::string::npos);
}

TEST_CASE("Version 1 single line ends are converted to world units", "[models][serialization][legacy]") {
    LegacyShow s;
    s.Load(R"(<model name="Roof" DisplayAs="Single Line" StringType="RGB Nodes" parm1="1" parm2="50" parm3="1" StartChannel="1"
                     X1="0.1" Y1="0.2" X2="0.5" Y2="0.6" versionNumber="1"/>)");
    const Model* m = s.mm.GetModel("Roof");
    CheckWorldPos(m, 124.0f, 144.0f);
    const auto& loc = dynamic_cast<const TwoPointScreenLocation&>(m->GetModelScreenLocation());
    // the end is relative to the start: (0.5 - 0.1) * 1240, (0.6 - 0.2) * 720
    CHECK_THAT(loc.GetX2(), WithinAbs(496.0, 0.01));
    CHECK_THAT(loc.GetY2(), WithinAbs(288.0, 0.01));
    CHECK_THAT(loc.GetZ2(), WithinAbs(0.0, 0.01));
}

TEST_CASE("Version 1 arches ends are converted to world units", "[models][serialization][legacy]") {
    LegacyShow s;
    s.Load(R"(<model name="Arch" DisplayAs="Arches" StringType="RGB Nodes" parm1="1" parm2="25" parm3="1" StartChannel="1"
                     X1="0.25" Y1="0.5" X2="0.75" Y2="0.5" versionNumber="1"/>)");
    const Model* m = s.mm.GetModel("Arch");
    CheckWorldPos(m, 310.0f, 360.0f);
    const auto& loc = dynamic_cast<const TwoPointScreenLocation&>(m->GetModelScreenLocation());
    CHECK_THAT(loc.GetX2(), WithinAbs(620.0, 0.01));
    CHECK_THAT(loc.GetY2(), WithinAbs(0.0, 0.01));
}

TEST_CASE("Version 1 and 2 poly lines become relative points", "[models][serialization][legacy]") {
    // v1: x,y pairs and 5-value curves; v2: x,y,z triples and 7-value curves. Same shape either way.
    const std::string v1 = R"(<model name="Poly" DisplayAs="Poly Line" StringType="RGB Nodes" parm1="1" parm2="30" parm3="1" StartChannel="1"
                     NumPoints="3" PointData="0.1,0.2,0.3,0.4,0.5,0.2" cPointData="0,0.15,0.3,0.25,0.35" versionNumber="1"/>)";
    const std::string v2 = R"(<model name="Poly" DisplayAs="Poly Line" StringType="RGB Nodes" parm1="1" parm2="30" parm3="1" StartChannel="1"
                     NumPoints="3" PointData="0.1,0.2,0,0.3,0.4,0,0.5,0.2,0" cPointData="0,0.15,0.3,0,0.25,0.35,0," versionNumber="2"/>)";
    for (const std::string& xml : { v1, v2 }) {
        LegacyShow s;
        s.Load(xml);
        const Model* m = s.mm.GetModel("Poly");
        CheckWorldPos(m, 124.0f, 144.0f);
        const auto& loc = dynamic_cast<const PolyPointScreenLocation&>(m->GetModelScreenLocation());
        CHECK_THAT(loc.GetScaleMatrix().x, WithinAbs(1.0, 0.0001));
        REQUIRE(loc.GetNumPoints() == 3);
        CHECK_THAT(loc.GetPoint(0).x, WithinAbs(0.0, 0.01));
        CHECK_THAT(loc.GetPoint(0).y, WithinAbs(0.0, 0.01));
        CHECK_THAT(loc.GetPoint(1).x, WithinAbs(248.0, 0.01));
        CHECK_THAT(loc.GetPoint(1).y, WithinAbs(144.0, 0.01));
        CHECK_THAT(loc.GetPoint(2).x, WithinAbs(496.0, 0.01));
        CHECK_THAT(loc.GetPoint(2).y, WithinAbs(0.0, 0.01));
        // segment, cp0 xyz, cp1 xyz
        std::vector<float> c;
        std::stringstream ss(loc.GetCurveDataAsString());
        for (std::string item; std::getline(ss, item, ',');) {
            c.push_back(std::strtof(item.c_str(), nullptr));
        }
        REQUIRE(c.size() >= 7);
        CHECK(c[0] == 0.0f);
        CHECK_THAT(c[1], WithinAbs(62.0, 0.01));
        CHECK_THAT(c[2], WithinAbs(72.0, 0.01));
        CHECK_THAT(c[4], WithinAbs(186.0, 0.01));
        CHECK_THAT(c[5], WithinAbs(108.0, 0.01));
    }
}

TEST_CASE("Version 3 boxed rotation flips X and Y", "[models][serialization][legacy]") {
    LegacyShow s;
    s.Load(R"(<model name="Old3" DisplayAs="Vert Matrix" parm1="4" parm2="10" parm3="1" StartChannel="1"
                     WorldPosX="100" WorldPosY="50" WorldPosZ="0" ScaleX="2" ScaleY="2" ScaleZ="2"
                     RotateX="10" RotateY="20" RotateZ="30" versionNumber="3"/>
              <model name="Cur" DisplayAs="Vert Matrix" parm1="4" parm2="10" parm3="1" StartChannel="1"
                     WorldPosX="100" WorldPosY="50" WorldPosZ="0" ScaleX="2" ScaleY="2" ScaleZ="2"
                     RotateX="10" RotateY="20" RotateZ="30" versionNumber="8"/>)");
    glm::vec3 r3 = s.mm.GetModel("Old3")->GetModelScreenLocation().GetRotation();
    CHECK_THAT(r3.x, WithinAbs(-10.0, 0.001));
    CHECK_THAT(r3.y, WithinAbs(-20.0, 0.001));
    CHECK_THAT(r3.z, WithinAbs(30.0, 0.001));
    glm::vec3 r8 = s.mm.GetModel("Cur")->GetModelScreenLocation().GetRotation();
    CHECK_THAT(r8.x, WithinAbs(10.0, 0.001));
    CHECK_THAT(r8.y, WithinAbs(20.0, 0.001));
    CHECK_THAT(s.mm.GetModel("Cur")->GetModelScreenLocation().GetWorldPosition().x, WithinAbs(100.0, 0.001));
}

TEST_CASE("Legacy location upgrade leaves current and exported nodes alone", "[models][serialization][legacy]") {
    pugi::xml_document doc;
    // An old .xmodel polyline export: current relative PointData, no versionNumber, no WorldPos.
    const char* exported = R"(<polylinemodel name="P" NumPoints="2" PointData="0.000000,0.000000,0.000000,1.500000,0.000000,0.000000" cPointData=""/>)";
    REQUIRE(doc.load_string(exported));
    XmlSerialize::UpgradeLegacyScreenLocationNode(doc.first_child(), kPreviewW, kPreviewH);
    CHECK(std::string(doc.first_child().attribute("PointData").as_string()) == "0.000000,0.000000,0.000000,1.500000,0.000000,0.000000");
    CHECK(!doc.first_child().attribute("WorldPosX"));

    REQUIRE(doc.load_string(R"(<model name="M" DisplayAs="Single Line" WorldPosX="5" X2="10" Y2="0" Z2="0" versionNumber="8"/>)"));
    XmlSerialize::UpgradeLegacyScreenLocationNode(doc.first_child(), kPreviewW, kPreviewH);
    CHECK(std::string(doc.first_child().attribute("WorldPosX").as_string()) == "5");
    CHECK(std::string(doc.first_child().attribute("X2").as_string()) == "10");

    // A second pass over an upgraded node changes nothing.
    REQUIRE(doc.load_string(R"(<model name="L" DisplayAs="Single Line" X1="0.1" Y1="0.2" X2="0.5" Y2="0.6" versionNumber="1"/>)"));
    XmlSerialize::UpgradeLegacyScreenLocationNode(doc.first_child(), kPreviewW, kPreviewH);
    const std::string x2 = doc.first_child().attribute("X2").as_string();
    XmlSerialize::UpgradeLegacyScreenLocationNode(doc.first_child(), kPreviewW, kPreviewH);
    CHECK(std::string(doc.first_child().attribute("X2").as_string()) == x2);
    CHECK(std::string(doc.first_child().attribute("versionNumber").as_string()) == CUR_MODEL_POS_VER);
}
