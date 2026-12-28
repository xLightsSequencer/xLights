// What RecalcStartChannels does to channels, nodes and submodels.

#include <functional>
#include <sstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include <pugixml.hpp>

#include "models/CandyCaneModel.h"
#include "models/CubeModel.h"
#include "models/CustomModel.h"
#include "models/MatrixModel.h"
#include "models/Model.h"
#include "models/ModelGroup.h"
#include "models/ModelManager.h"
#include "models/PolyLineModel.h"
#include "models/SingleLineModel.h"
#include "models/SubModel.h"
#include "outputs/ControllerEthernet.h"
#include "outputs/OutputManager.h"

namespace {

struct ShowFixture {
    OutputManager om;
    ModelManager mm{ &om };

    ControllerEthernet* Controller(const std::string& name, const std::string& ip, int channels) {
        auto* c = new ControllerEthernet(&om);
        c->SetName(name);
        c->SetIP(ip);
        c->SetProtocol(OUTPUT_DDP);
        c->GetOutputs().front()->SetChannels(channels);
        om.AddController(c);
        om.SomethingChanged();
        return c;
    }

    Model* Add(const std::string& xml) {
        pugi::xml_document doc;
        REQUIRE(doc.load_string(xml.c_str()));
        Model* m = mm.createAndAddModel(doc.first_child(), 100, 100);
        REQUIRE(m != nullptr);
        return m;
    }

    Model* Line(const std::string& name, const std::string& start, int nodes = 10) {
        return Add("<model name=\"" + name + "\" DisplayAs=\"Single Line\" NumStrings=\"1\" NodesPerString=\"" + std::to_string(nodes) +
                   "\" StartChannel=\"" + start + "\" StringType=\"RGB Nodes\"/>");
    }

    ModelGroup* Group(const std::string& name, const std::string& members) {
        return dynamic_cast<ModelGroup*>(Add("<modelGroup name=\"" + name + "\" models=\"" + members + "\"/>"));
    }

    // Until a pass leaves every model as it was.
    void Settle() {
        for (int i = 0; i < 3; ++i) {
            mm.RecalcStartChannels();
        }
    }
};

std::vector<NodeBaseClass*> NodesOf(const Model* m) {
    std::vector<NodeBaseClass*> nodes;
    for (uint32_t i = 0; i < m->GetNodeCount(); ++i) {
        nodes.push_back(m->GetNode(i));
    }
    return nodes;
}

const xlColor kMarked(10, 20, 30);

xlColor ColorOf(const NodeBaseClass* node) {
    xlColor c;
    node->GetColor(c);
    return c;
}

// Everything the rebuild makes, for the model and its submodels.
std::string Dump(const Model* m) {
    std::ostringstream o;
    o << m->GetName() << ' ' << m->GetDefaultBufferWi() << 'x' << m->GetDefaultBufferHt() << " computed " << m->CouldComputeStartChannel << " starts";
    // a submodel's own string starts are a pass behind, and nothing places nodes by them
    for (int i = 0; m->GetDisplayAs() != DisplayAsType::SubModel && i < m->GetNumStrings(); ++i) {
        o << ' ' << m->GetStringStartChan(i);
    }
    o << '\n';
    for (NodeBaseClass* n : NodesOf(m)) {
        o << n->ActChan << '/' << n->StringNum << '/' << n->GetChanCount() << '/' << n->GetNodeType() << '/' << n->GetName();
        for (const auto& c : n->Coords) {
            o << " (" << c.bufX << ',' << c.bufY << ' ' << c.screenX << ',' << c.screenY << ',' << c.screenZ << ')';
        }
        o << '\n';
    }
    for (const Model* sm : m->GetSubModels()) {
        o << Dump(sm);
    }
    return o.str();
}

const char* const kTree = R"(<model name="T" DisplayAs="Tree 360" NumStrings="4" NodesPerString="10" StrandsPerString="1" StartChannel="1" StringType="RGB Nodes">
    <subModel name="h" layout="horizontal" type="ranges" bufferstyle="Default" line0="1-5"/>
    <subModel name="v" layout="vertical" type="ranges" bufferstyle="Default" line0="6-10" line1="11-15"/>
</model>)";
const char* const kPoly = R"(<model name="P" DisplayAs="Poly Line" PolyStrings="1" NodesPerString="30" LightsPerNode="1" DropPattern="1" ModelHeight="1"
    NumPoints="3" PointData="0,0,0,100,0,0,100,100,0" cPointData="" StartChannel="1" StringType="RGB Nodes"/>)";
const char* const kCanes = R"(<model name="C" DisplayAs="Candy Canes" NumCanes="4" NodesPerCane="6" LightsPerNode="1" StartChannel="1" Dir="R" StringType="RGB Nodes"/>)";
const char* const kCube = R"(<model name="Q" DisplayAs="Cube" CubeWidth="3" CubeHeight="3" CubeDepth="3" CubeStrings="3" StartChannel="1" StringType="RGB Nodes"/>)";
const char* const kCustom = R"(<model name="U" DisplayAs="Custom" CustomWidth="3" CustomHeight="2" Depth="1" CustomModel="1,2,3;6,5,4" StartChannel="1" StringType="RGB Nodes"/>)";
const char* const kMatrix = R"(<model name="M" DisplayAs="Matrix" NumStrings="4" NodesPerString="8" StrandsPerString="2" Vertical="true" StartChannel="1" StringType="RGB Nodes"/>)";

} // namespace

TEST_CASE("Models nothing changed for keep their nodes when start channels are recalculated", "[models][recalc]") {
    ShowFixture f;
    std::vector<Model*> models;
    for (const char* xml : { kTree, kPoly, kCanes, kCube, kCustom, kMatrix }) {
        models.push_back(f.Add(xml));
    }
    models.push_back(f.Line("A", "1000"));
    models.push_back(f.Line("B", ">A:1"));
    f.Settle();

    for (Model* m : models) {
        INFO(m->GetName());
        const auto nodes = NodesOf(m);
        const std::string dump = Dump(m);
        const auto count = m->GetChangeCount();
        REQUIRE_FALSE(nodes.empty());
        std::vector<std::vector<NodeBaseClass*>> subs;
        for (const Model* sm : m->GetSubModels()) {
            subs.push_back(NodesOf(sm));
        }

        // a new node can get the address of a deleted one, but not its color
        nodes.front()->SetColor(kMarked);

        CHECK_FALSE(f.mm.RecalcStartChannels());

        CHECK(NodesOf(m) == nodes);
        CHECK(ColorOf(m->GetNode(0)) == kMarked);
        for (size_t i = 0; i < subs.size(); ++i) {
            CHECK(NodesOf(m->GetSubModel((int)i)) == subs[i]);
        }
        CHECK(Dump(m) == dump);
        CHECK(m->GetChangeCount() == count);

        // the nodes kept are the ones a rebuild makes
        m->IncrementChangeCount();
        f.mm.RecalcStartChannels();
        CHECK(Dump(m) == dump);
    }
}

TEST_CASE("Models that stay where they are keep their nodes when others move", "[models][recalc]") {
    ShowFixture f;
    auto* first = f.Controller("Ctl1", "10.0.0.5", 300);
    f.Controller("Ctl2", "10.0.0.6", 300);
    Model* a = f.Line("A", "!Ctl1:1");
    Model* b = f.Line("B", "!Ctl2:1");
    f.Settle();
    const auto aNodes = NodesOf(a);
    const auto bFirst = b->GetFirstChannel();
    aNodes.front()->SetColor(kMarked);

    first->GetOutputs().front()->SetChannels(360);
    f.om.SomethingChanged();
    f.mm.RecalcStartChannels();

    CHECK(b->GetFirstChannel() == bFirst + 60);
    CHECK(NodesOf(a) == aNodes);
    CHECK(ColorOf(a->GetNode(0)) == kMarked);
}

TEST_CASE("Models on a controller move when its start channel does", "[models][recalc]") {
    ShowFixture f;
    auto* first = f.Controller("Ctl1", "10.0.0.5", 300);
    f.Controller("Ctl2", "10.0.0.6", 300);
    Model* a = f.Line("A", "!Ctl1:1");
    Model* b = f.Line("B", "!Ctl2:1");
    Model* c = f.Line("C", ">B:1");
    f.Settle();
    REQUIRE(b->GetFirstChannel() == 300);
    REQUIRE(c->GetFirstChannel() == 330);
    const auto aCount = a->GetChangeCount();
    const auto bCount = b->GetChangeCount();

    first->GetOutputs().front()->SetChannels(360);
    f.om.SomethingChanged();
    CHECK(f.mm.RecalcStartChannels());

    CHECK(b->GetFirstChannel() == 360);
    CHECK(c->GetFirstChannel() == 390);
    CHECK(b->GetChangeCount() != bCount);
    CHECK(a->GetChangeCount() == aCount);
}

TEST_CASE("Chained models and their submodels follow a model that grows", "[models][recalc]") {
    ShowFixture f;
    auto* line = dynamic_cast<SingleLineModel*>(f.Line("A", "1", 10));
    REQUIRE(line != nullptr);
    std::string xml = kTree;
    xml.replace(xml.find("StartChannel=\"1\""), 16, "StartChannel=\">A:1\"");
    Model* tree = f.Add(xml);
    Model* last = f.Line("Z", ">T:1");
    ModelGroup* g = f.Group("G", "T/v");
    REQUIRE(g != nullptr);
    f.Settle();
    REQUIRE(tree->GetFirstChannel() == 30);
    const Model* v = tree->GetSubModel("v");
    const auto subFirst = v->GetFirstChannel();
    const auto lastFirst = last->GetFirstChannel();
    const auto groupFirst = g->GetFirstChannel();

    line->SetNodesPerLine(12);
    CHECK(f.mm.RecalcStartChannels());

    CHECK(line->GetNodeCount() == 12);
    CHECK(tree->GetFirstChannel() == 36);
    CHECK(tree->GetSubModel("v") == v);
    CHECK(v->GetFirstChannel() == subFirst + 6);
    CHECK(last->GetFirstChannel() == lastFirst + 6);
    CHECK(g->GetFirstChannel() == groupFirst + 6);
}

TEST_CASE("A model chained to one that is missing resolves once it is there", "[models][recalc]") {
    ShowFixture f;
    Model* b = f.Line("B", ">A:1");
    f.Settle();
    CHECK_FALSE(b->CouldComputeStartChannel);
    f.mm.RecalcStartChannels();
    CHECK_FALSE(b->CouldComputeStartChannel);

    f.Line("A", "1", 20);
    f.Settle();
    CHECK(b->CouldComputeStartChannel);
    CHECK(b->GetFirstChannel() == 60);
}

// Also the setters that leave the change count alone.
TEST_CASE("Every edit reaches the nodes at the next recalculation", "[models][recalc]") {
    using Edit = std::function<void(Model*)>;
    struct Case {
        const char* what;
        const char* xml;
        Edit edit;
    };
    auto poly = [](Model* m) { return dynamic_cast<PolyLineModel*>(m); };
    const std::vector<Case> cases = {
        { "node names", kTree, [](Model* m) { m->SetNodeNames("one,two,three"); } },
        { "start side", kTree, [](Model* m) { m->SetStartSide("T"); } },
        { "direction", kTree, [](Model* m) { m->SetDirection("R"); } },
        { "direction flag", kTree, [](Model* m) { m->SetIsLtoR(false); } },
        { "start channel", kTree, [](Model* m) { m->SetStartChannel("500"); } },
        { "own start channels", kTree, [](Model* m) {
             m->SetHasIndividualStartChannels(true);
             for (const char* sc : { "1", "101", "201", "301" }) {
                 m->AddIndivStartChannel(sc);
             }
         } },
        { "submodel removed", kTree, [](Model* m) { m->RemoveSubModel("v"); } },
        { "submodel added", kTree, [](Model* m) {
             auto* sm = new SubModel(m, "new", false, true, "Default");
             m->AddSubmodel(sm);
             sm->AddDefaultBuffer("11-20");
         } },
        { "submodel lines", kTree, [](Model* m) { dynamic_cast<SubModel*>(m->GetSubModel(0))->SetRangeLines({ "3-9" }); } },
        { "strings", kMatrix, [](Model* m) { dynamic_cast<MatrixModel*>(m)->SetNumMatrixStrings(6); } },
        { "nodes per string", kMatrix, [](Model* m) { dynamic_cast<MatrixModel*>(m)->SetNodesPerString(12); } },
        { "strands per string", kMatrix, [](Model* m) { dynamic_cast<MatrixModel*>(m)->SetStrandsPerString(4); } },
        { "horizontal", kMatrix, [](Model* m) { dynamic_cast<MatrixModel*>(m)->SetVertical(false); } },
        { "alternate nodes", kMatrix, [](Model* m) { dynamic_cast<MatrixModel*>(m)->SetAlternateNodes(true); } },
        { "no zig zag", kMatrix, [](Model* m) { dynamic_cast<MatrixModel*>(m)->SetNoZigZag(true); } },
        { "canes", kCanes, [](Model* m) { m->SetDirection("L"); } },
        { "cube strings", kCube, [](Model* m) { dynamic_cast<CubeModel*>(m)->SetCubeStrings(9); } },
        { "poly drops", kPoly, [poly](Model* m) { poly(m)->SetDropPattern("2,3"); } },
        { "poly own sizes", kPoly, [poly](Model* m) { poly(m)->SetAutoDistribute(false); } },
        { "poly lights", kPoly, [poly](Model* m) { poly(m)->SetTotalLightCount(40); } },
        { "poly point", kPoly, [](Model* m) { dynamic_cast<PolyPointScreenLocation&>(m->GetModelScreenLocation()).SetPoint(1, 200, 50, 0); } },
    };

    for (const auto& c : cases) {
        INFO(c.what);
        ShowFixture f;
        Model* m = f.Add(c.xml);
        f.Settle();
        const std::string before = Dump(m);

        c.edit(m);
        f.mm.RecalcStartChannels();
        const std::string after = Dump(m);
        CHECK(after != before);

        m->IncrementChangeCount();
        f.mm.RecalcStartChannels();
        CHECK(Dump(m) == after);
    }
}

TEST_CASE("Poly line offsets, which are never saved, reach the nodes at the next recalculation", "[models][recalc]") {
    ShowFixture f;
    auto* poly = dynamic_cast<PolyLineModel*>(f.Add(kPoly));
    REQUIRE(poly != nullptr);
    poly->SetAutoDistribute(false);
    f.Settle();
    std::string before = Dump(poly);
    poly->SetLeadOffset(0, 2.0f);
    f.mm.RecalcStartChannels();
    CHECK(Dump(poly) != before);
    before = Dump(poly);
    poly->SetTrailOffset(1, 2.0f);
    f.mm.RecalcStartChannels();
    CHECK(Dump(poly) != before);
}

TEST_CASE("Nodes made outside the recalculation are replaced by it", "[models][recalc]") {
    ShowFixture f;
    Model* m = f.Add(kMatrix);
    auto* matrix = dynamic_cast<MatrixModel*>(m);
    f.Settle();
    const std::string before = Dump(m);

    matrix->SetVertical(false);
    m->Reinitialize();
    REQUIRE(Dump(m) != before);
    matrix->SetVertical(true);
    f.mm.RecalcStartChannels();
    CHECK(Dump(m) == before);
}

TEST_CASE("Reinitialize makes the nodes a recalculation makes", "[models][recalc]") {
    ShowFixture f;
    auto* matrix = dynamic_cast<MatrixModel*>(f.Add(kMatrix));
    REQUIRE(matrix != nullptr);
    auto* sm = new SubModel(matrix, "s", false, true, "Default");
    matrix->AddSubmodel(sm);
    sm->AddDefaultBuffer("1-8");
    f.Settle();
    REQUIRE(matrix->GetNodeCount() == 32);

    for (int strings : { 6, 3 }) {
        INFO(strings);
        matrix->SetNumMatrixStrings(strings);
        matrix->Reinitialize();
        CHECK(matrix->GetNodeCount() == (uint32_t)strings * 8);
        CHECK(matrix->GetChanCount() == (uint32_t)strings * 24);
        const std::string dump = Dump(matrix);
        matrix->IncrementChangeCount();
        f.mm.RecalcStartChannels();
        CHECK(Dump(matrix) == dump);
    }
}

TEST_CASE("Reinitialize leaves the nodes of groups and submodels", "[models][recalc][group]") {
    ShowFixture f;
    Model* tree = f.Add(kTree);
    ModelGroup* g = f.Group("G", "T");
    REQUIRE(g != nullptr);
    f.Settle();
    const auto groupNodes = g->GetNodeCount();
    REQUIRE(groupNodes > 0);
    g->Reinitialize();
    CHECK(g->GetNodeCount() == groupNodes);

    Model* v = tree->GetSubModel("v");
    const auto nodes = NodesOf(v);
    REQUIRE_FALSE(nodes.empty());
    v->Reinitialize();
    CHECK(NodesOf(v) == nodes);
}

TEST_CASE("A light count that a poly line corrects is corrected each time it is set", "[models][recalc]") {
    ShowFixture f;
    auto* poly = dynamic_cast<PolyLineModel*>(f.Add(kPoly));
    REQUIRE(poly != nullptr);
    poly->SetDropPattern("2");
    f.Settle();

    for (int i = 0; i < 6; ++i) {
        INFO(i);
        poly->SetTotalLightCount(41);
        f.mm.RecalcStartChannels();
        CHECK(poly->GetTotalLightCount() == 42);
        CHECK(poly->GetNodeCount() == 42);
    }
}

TEST_CASE("A poly line with fewer start nodes than strings spreads the other strings evenly", "[models][recalc]") {
    ShowFixture f;
    auto* poly = dynamic_cast<PolyLineModel*>(f.Add(kPoly));
    REQUIRE(poly != nullptr);
    poly->SetTotalLightCount(40);
    poly->SetNumStrings(2);
    poly->SetHasIndivStartNodes(true);
    poly->SetIndivStartNodesCount(2);
    poly->SetIndivStartNode(0, 1);
    poly->SetIndivStartNode(1, 11);
    poly->Reinitialize();

    poly->SetNumStrings(4);
    poly->Reinitialize();
    REQUIRE(poly->GetNodeCount() == 40);
    CHECK(poly->GetIndivStartNodesCount() == 2);
    // 40 nodes in 4 strings: the missing ones start at nodes 21 and 31
    CHECK(poly->GetNode(0)->ActChan == 0);
    CHECK(poly->GetNode(10)->ActChan == 30);
    CHECK(poly->GetNode(20)->ActChan == (uint32_t)poly->GetStringStartChan(2));
    CHECK(poly->GetNode(30)->ActChan == (uint32_t)poly->GetStringStartChan(3));
    CHECK(poly->NodesPerString(0) == 10);
    CHECK(poly->NodesPerString(1) == 30);
}

TEST_CASE("Groups containing a model are listed in order, once, through nesting, loops and submodels", "[models][recalc][group]") {
    ShowFixture f;
    Model* tree = f.Add(kTree);
    f.Line("A", "1000");
    f.Group("G4 both", "T/h,T");
    f.Group("G1 sub", "A,T/v");
    f.Group("G2 other", "A");
    f.Group("G3 nested twice", "G1 sub,G4 both,G2 other");
    f.Group("G5 loop", "G6 loop");
    f.Group("G6 loop", "G5 loop,T");
    f.Settle();

    CHECK(f.mm.GetGroupsContainingModel(tree) == std::vector<std::string>{ "G1 sub", "G3 nested twice", "G4 both", "G5 loop", "G6 loop" });
    CHECK(f.mm.GetGroupsContainingModel(tree->GetSubModel("v")) == std::vector<std::string>{ "G1 sub", "G3 nested twice" });
}
