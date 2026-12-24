#include <algorithm>
#include <functional>
#include <list>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include <pugixml.hpp>

#include "XmlSerializer/XmlSerializer.h"
#include "models/Model.h"
#include "models/ModelGroup.h"
#include "models/ModelManager.h"
#include "models/SubModel.h"
#include "models/TwoPointScreenLocation.h"
#include "outputs/OutputManager.h"

namespace {

struct ShowFixture {
    OutputManager om;
    ModelManager mm{ &om };

    Model* Add(const std::string& xml) {
        pugi::xml_document doc;
        REQUIRE(doc.load_string(xml.c_str()));
        return mm.createAndAddModel(doc.first_child(), 100, 100);
    }

    Model* Line(const std::string& name, int nodes, const std::string& startChannel = "1", const std::string& extra = "") {
        return Add("<model name=\"" + name + "\" DisplayAs=\"Single Line\" NumStrings=\"1\" NodesPerString=\"" + std::to_string(nodes) +
                   "\" StartChannel=\"" + startChannel + "\" " + extra + "/>");
    }

    ModelGroup* Group(const std::string& name, const std::string& members, const std::string& extra = "") {
        Model* m = Add("<modelGroup name=\"" + name + "\" models=\"" + members + "\" " + extra + "/>");
        auto* g = dynamic_cast<ModelGroup*>(m);
        REQUIRE(g != nullptr);
        return g;
    }
};

} // namespace

TEST_CASE("Group lists its member names in order", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5);
    f.Line("B", 5);
    f.Line("C", 5);
    ModelGroup* g = f.Group("G", "C,A,B");
    CHECK(g->ModelNames() == std::vector<std::string>{ "C", "A", "B" });
    CHECK(g->GetModelCount() == 3);
    CHECK(g->GetDisplayAs() == DisplayAsType::ModelGroup);
    CHECK(g->GetName() == "G");
}

TEST_CASE("Group resolves members to model pointers", "[models][group]") {
    ShowFixture f;
    Model* a = f.Line("A", 5);
    Model* b = f.Line("B", 5);
    ModelGroup* g = f.Group("G", "A,B");
    REQUIRE(g->Models().size() == 2);
    CHECK(g->Models()[0] == a);
    CHECK(g->Models()[1] == b);
    CHECK(g->GetModel("A") == a);
    CHECK(g->GetModel("Missing") == nullptr);
    CHECK(g->GetFirstModel() == a);
}

TEST_CASE("Group keeps names of members that do not exist but does not resolve them", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5);
    ModelGroup* g = f.Group("G", "A,Ghost");
    CHECK(g->ModelNames().size() == 2);
    CHECK(g->Models().size() == 1);
    CHECK(g->GetModelCount() == 1);
}

TEST_CASE("Group member names are trimmed and blanks skipped", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5);
    f.Line("B", 5);
    ModelGroup* g = f.Group("G", " A , ,B,,");
    CHECK(g->ModelNames() == std::vector<std::string>{ "A", "B" });
}

TEST_CASE("Empty group is valid", "[models][group]") {
    ShowFixture f;
    ModelGroup* g = f.Group("G", "");
    CHECK(g->ModelNames().empty());
    CHECK(g->GetModelCount() == 0);
    CHECK(g->GetFirstModel() == nullptr);
    CHECK(g->GetFirstChannel() == 0);
    CHECK(g->GetLastChannel() == 0);
    CHECK(g->GetFlatModels().empty());
    CHECK_FALSE(g->OnlyContainsModel("A"));
}

TEST_CASE("Group channel range spans its members", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5, "100");
    f.Line("B", 5, "500");
    f.Line("Outside", 5, "1000");
    ModelGroup* g = f.Group("G", "A,B");
    f.mm.RecalcStartChannels();
    CHECK(g->GetFirstChannel() == 99);
    CHECK(g->GetLastChannel() == 499 + 15 - 1);
}

TEST_CASE("Group buffer node count adds up the member nodes", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5, "1");
    f.Line("B", 7, "100");
    ModelGroup* g = f.Group("G", "A,B");
    f.mm.RecalcStartChannels();
    std::vector<NodeBaseClassPtr> nodes;
    int w = 0, h = 0;
    g->InitRenderBufferNodes("Default", "2D", "None", nodes, w, h, 0);
    CHECK(nodes.size() == 12);
}

TEST_CASE("Group buffer styles include the group specific styles", "[models][group]") {
    ShowFixture f;
    ModelGroup* g = f.Group("G", "");
    const auto& styles = g->GetBufferStyles();
    for (const char* s : { "Default", "Horizontal Stack", "Vertical Stack", "Overlay - Centered", "Per Model Default", "Single Line" }) {
        INFO(s);
        CHECK(std::find(styles.begin(), styles.end(), s) != styles.end());
    }
}

TEST_CASE("Adding a member twice does not duplicate it", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5);
    ModelGroup* g = f.Group("G", "A");
    g->AddModel("A");
    g->AddModel("  A  ");
    CHECK(g->ModelNames().size() == 1);
}

TEST_CASE("Adding a member resolves it immediately", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5);
    Model* b = f.Line("B", 5);
    ModelGroup* g = f.Group("G", "A");
    g->AddModel("B");
    CHECK(g->ModelNames() == std::vector<std::string>{ "A", "B" });
    CHECK(g->DirectlyContainsModel(b));
    CHECK(g->DirectlyContainsModel(std::string("B")));
    CHECK_FALSE(g->DirectlyContainsModel(std::string("C")));
}

TEST_CASE("Removing a member removes its submodel entries too", "[models][group]") {
    ShowFixture f;
    f.Add(R"(<model name="T" DisplayAs="Tree 360" NumStrings="1" NodesPerString="10" StrandsPerString="1" StartChannel="1">
        <subModel name="h" layout="horizontal" type="ranges" bufferstyle="Default" line0="1-5"/>
    </model>)");
    f.Line("A", 5);
    ModelGroup* g = f.Group("G", "A,T,T/h");
    g->ModelRemoved("T");
    CHECK(g->ModelNames() == std::vector<std::string>{ "A" });
}

TEST_CASE("Which members go when a model is removed", "[models][group]") {
    CHECK(ModelGroup::MemberGoesWithModel("Arch", "Arch"));
    CHECK(ModelGroup::MemberGoesWithModel("Arch/Left", "Arch"));
    CHECK(ModelGroup::MemberGoesWithModel(" Arch ", "Arch"));
    CHECK(ModelGroup::MemberGoesWithModel(" Arch/Left", "Arch"));
    CHECK(ModelGroup::MemberGoesWithModel("Arch", " Arch "));
    CHECK_FALSE(ModelGroup::MemberGoesWithModel("ArchX", "Arch"));
    CHECK_FALSE(ModelGroup::MemberGoesWithModel("ArchX/Left", "Arch"));
    CHECK_FALSE(ModelGroup::MemberGoesWithModel("Arc", "Arch"));
    CHECK_FALSE(ModelGroup::MemberGoesWithModel("Other/Arch", "Arch"));
}

TEST_CASE("A group lists a model exactly when removing it changes the group", "[models][group]") {
    ShowFixture f;
    f.Line("T", 5);
    f.Line("TX", 5);
    f.Line("U", 5);
    ModelGroup* exact = f.Group("Exact", "T,U");
    ModelGroup* sub = f.Group("Sub", "T/Left,U");
    ModelGroup* longer = f.Group("Longer", "TX,U");
    ModelGroup* padded = f.Group("Padded", "U");
    padded->AddModel(" T ");
    for (ModelGroup* g : { exact, sub, longer, padded }) {
        INFO(g->GetName());
        const bool lists = g->ListsModelOrSubmodelOf("T");
        const auto before = g->ModelNames();
        g->ModelRemoved("T");
        CHECK(lists == (g->ModelNames() != before));
    }
    CHECK(exact->ModelNames() == std::vector<std::string>{ "U" });
    CHECK(sub->ModelNames() == std::vector<std::string>{ "U" });
    CHECK(longer->ModelNames() == std::vector<std::string>{ "TX", "U" });
    CHECK(padded->ModelNames() == std::vector<std::string>{ "U" });
}

TEST_CASE("RemoveDuplicates keeps the first occurrence", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5);
    f.Line("B", 5);
    ModelGroup* g = f.Group("G", "");
    g->SetModels({ "A", "B", "A", "B", "A" });
    CHECK(g->ModelNames().size() == 5);
    CHECK(g->RemoveDuplicates());
    CHECK(g->ModelNames() == std::vector<std::string>{ "A", "B" });
    CHECK_FALSE(g->RemoveDuplicates());
}

TEST_CASE("Nested groups are searched for contained models", "[models][group]") {
    ShowFixture f;
    Model* a = f.Line("A", 5);
    Model* b = f.Line("B", 5);
    Model* c = f.Line("C", 5);
    ModelGroup* inner = f.Group("Inner", "A,B");
    ModelGroup* outer = f.Group("Outer", "Inner,C");
    CHECK(outer->ContainsModel(a));
    CHECK(outer->ContainsModel(b));
    CHECK(outer->ContainsModel(c));
    CHECK(inner->ContainsModel(a));
    CHECK_FALSE(inner->ContainsModel(c));
    CHECK(outer->ContainsModelGroup(inner));
    CHECK_FALSE(inner->ContainsModelGroup(outer));
    CHECK_FALSE(outer->DirectlyContainsModel(a));
}

TEST_CASE("Flat model list expands nested groups without duplicates", "[models][group]") {
    ShowFixture f;
    Model* a = f.Line("A", 5);
    Model* b = f.Line("B", 5);
    Model* c = f.Line("C", 5);
    f.Group("Inner", "A,B");
    ModelGroup* outer = f.Group("Outer", "C,Inner,A");
    auto flat = outer->GetFlatModels();
    CHECK(flat == std::list<Model*>{ c, a, b });
    auto dup = outer->GetFlatModels(false);
    CHECK(dup == std::list<Model*>{ c, a, b, a });
}

TEST_CASE("Inactive members are excluded from the active model list", "[models][group]") {
    ShowFixture f;
    Model* a = f.Line("A", 5);
    f.Line("Off", 5, "1", "Active=\"0\"");
    ModelGroup* g = f.Group("G", "A,Off");
    CHECK(g->Models().size() == 2);
    REQUIRE(g->ActiveModels().size() == 1);
    CHECK(g->ActiveModels()[0] == a);
    CHECK(g->GetFlatModels().size() == 1);
    CHECK(g->GetFlatModels(true, false).size() == 2);
}

TEST_CASE("Group loading skips duplicate members", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5);
    f.Line("B", 5, "100");
    ModelGroup* g = f.Group("G", "A,B,A,B,A");
    CHECK(g->ModelNames() == std::vector<std::string>{ "A", "B" });
}

TEST_CASE("A group cannot add itself as a member", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5);
    ModelGroup* g = f.Group("G", "A");
    g->AddModel("G");
    CHECK(g->ModelNames() == std::vector<std::string>{ "A" });
    g->SetModels({ "A", "G" });
    CHECK(g->ModelNames() == std::vector<std::string>{ "A" });
    CHECK(g->MemberWouldCreateLoop("G"));
    CHECK_FALSE(g->MemberWouldCreateLoop("A"));
    CHECK_FALSE(g->MemberWouldCreateLoop("Unknown"));
}

TEST_CASE("A group naming itself in XML never resolves itself as a member", "[models][group]") {
    ShowFixture f;
    Model* a = f.Line("A", 5);
    ModelGroup* g = f.Group("G", "A,G");
    REQUIRE(g->Models().size() == 1);
    CHECK(g->Models()[0] == a);
}

TEST_CASE("A self naming group is flattened without recursing", "[models][group]") {
    ShowFixture f;
    Model* a = f.Line("A", 5);
    ModelGroup* g = f.Group("G", "A,G");
    CHECK(g->GetFlatModels() == std::list<Model*>{ a });
}

TEST_CASE("Groups that would contain each other are refused", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5);
    ModelGroup* one = f.Group("One", "A");
    ModelGroup* two = f.Group("Two", "One");
    CHECK(two->ContainsModelGroup(one));
    CHECK(one->MemberWouldCreateLoop("Two"));
    one->AddModel("Two");
    CHECK(one->ModelNames() == std::vector<std::string>{ "A" });
    one->SetModels({ "A", "Two" });
    CHECK(one->ModelNames() == std::vector<std::string>{ "A" });
}

TEST_CASE("Mutually referencing groups survive a recalculation", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5);
    f.Group("One", "A,Two");
    f.Group("Two", "One");
    f.mm.RecalcStartChannels();
    ModelGroup* one = dynamic_cast<ModelGroup*>(f.mm["One"]);
    REQUIRE(one != nullptr);
    CHECK(one->GetFlatModels().size() == 1);
}

TEST_CASE("Submodels can be group members", "[models][group][submodel]") {
    ShowFixture f;
    Model* t = f.Add(R"(<model name="T" DisplayAs="Tree 360" NumStrings="1" NodesPerString="10" StrandsPerString="1" StartChannel="1">
        <subModel name="h" layout="horizontal" type="ranges" bufferstyle="Default" line0="1-5"/>
    </model>)");
    ModelGroup* g = f.Group("G", "T/h");
    REQUIRE(g->Models().size() == 1);
    CHECK(g->Models()[0]->GetDisplayAs() == DisplayAsType::SubModel);
    CHECK(g->GetModel("T/h") == g->Models()[0]);
    CHECK_FALSE(g->ContainsModel(t));
    CHECK(g->ContainsModelOrSubmodel(t));
    CHECK(g->ContainsModel(t->GetSubModel("h")));
    CHECK(g->GetFirstModel() == t);
    CHECK(g->OnlyContainsModel("T"));
}

TEST_CASE("Group buffer with a submodel counts only the submodel nodes", "[models][group][submodel]") {
    ShowFixture f;
    f.Add(R"(<model name="T" DisplayAs="Tree 360" NumStrings="1" NodesPerString="10" StrandsPerString="1" StartChannel="1">
        <subModel name="h" layout="horizontal" type="ranges" bufferstyle="Default" line0="1-5"/>
    </model>)");
    ModelGroup* g = f.Group("G", "T/h");
    std::vector<NodeBaseClassPtr> nodes;
    int w = 0, h = 0;
    g->InitRenderBufferNodes("Default", "2D", "None", nodes, w, h, 0);
    CHECK(nodes.size() == 5);
}

TEST_CASE("Group membership of a model is not confused by a longer model name", "[models][group]") {
    ShowFixture f;
    Model* tree1 = f.Line("Tree1", 5);
    f.Line("Tree10", 5, "100");
    ModelGroup* g = f.Group("G", "Tree10");
    CHECK_FALSE(g->ContainsModelOrSubmodel(tree1));
    CHECK_FALSE(g->OnlyContainsModel("Tree1"));
    CHECK(f.mm.GetGroupsContainingModelOrSubmodel(tree1).empty());
}

TEST_CASE("Groups containing a model are found through nested groups", "[models][group]") {
    ShowFixture f;
    Model* a = f.Line("A", 5);
    f.Line("B", 5);
    f.Group("Inner", "A");
    f.Group("Outer", "Inner");
    f.Group("Other", "B");
    auto groups = f.mm.GetGroupsContainingModel(a);
    std::sort(groups.begin(), groups.end());
    CHECK(groups == std::vector<std::string>{ "Inner", "Outer" });
    auto objs = f.mm.GetModelGroups(a);
    CHECK(objs.size() == 2);
    CHECK(f.mm.GetGroupsContainingModelOrSubmodel(a).size() == 2);
}

TEST_CASE("GetGroupsContainingModel tolerates a null model", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5);
    f.Group("G", "A");
    CHECK(f.mm.GetGroupsContainingModel(nullptr).empty());
}

TEST_CASE("Renaming a model renames it inside groups", "[models][group]") {
    ShowFixture f;
    f.Add(R"(<model name="T" DisplayAs="Tree 360" NumStrings="1" NodesPerString="10" StrandsPerString="1" StartChannel="1">
        <subModel name="h" layout="horizontal" type="ranges" bufferstyle="Default" line0="1-5"/>
    </model>)");
    f.Line("A", 5);
    ModelGroup* g = f.Group("G", "A,T,T/h");
    CHECK(f.mm.Rename("T", "Tree"));
    CHECK(g->ModelNames() == std::vector<std::string>{ "A", "Tree", "Tree/h" });
    CHECK(g->Models().size() == 3);
}

TEST_CASE("Renaming a model to an existing name merges duplicate group entries", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5);
    f.Line("B", 5, "100");
    ModelGroup* g = f.Group("G", "A,B");
    f.mm.Rename("A", "B2");
    CHECK(g->ModelNames() == std::vector<std::string>{ "B2", "B" });
    CHECK(g->ModelRenamed("B2", "B"));
    CHECK(g->ModelNames() == std::vector<std::string>{ "B" });
}

TEST_CASE("Renaming a submodel in a group updates the entry", "[models][group][submodel]") {
    ShowFixture f;
    f.Add(R"(<model name="T" DisplayAs="Tree 360" NumStrings="1" NodesPerString="10" StrandsPerString="1" StartChannel="1">
        <subModel name="h" layout="horizontal" type="ranges" bufferstyle="Default" line0="1-5"/>
    </model>)");
    ModelGroup* g = f.Group("G", "T/h");
    CHECK(f.mm.RenameSubModel("T/h", "T/top"));
    CHECK(g->ModelNames() == std::vector<std::string>{ "T/top" });
    CHECK_FALSE(f.mm.RenameSubModel("T/nothing", "T/x"));
}

TEST_CASE("Deleting a model removes it from every group", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5);
    f.Line("B", 5, "100");
    ModelGroup* g = f.Group("G", "A,B");
    ModelGroup* outer = f.Group("Outer", "G,A");
    CHECK(f.mm.Delete("A"));
    CHECK(f.mm["A"] == nullptr);
    CHECK(g->ModelNames() == std::vector<std::string>{ "B" });
    CHECK(outer->ModelNames() == std::vector<std::string>{ "G" });
    CHECK(g->Models().size() == 1);
}

TEST_CASE("Deleting a model that does not exist returns false", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5);
    CHECK_FALSE(f.mm.Delete("Missing"));
    CHECK_FALSE(f.mm.Delete(""));
    CHECK(f.mm.size() == 1);
}

TEST_CASE("Deleting a model re-points models chained to it", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5, "10");
    f.Line("B", 5, ">A:1");
    Model* c = f.Line("C", 5, ">B:1");
    CHECK(f.mm.Delete("B"));
    f.mm.RecalcStartChannels();
    CHECK(c->GetModelStartChannel() == ">A:1");
    CHECK(c->GetFirstChannel() == 9 + 15);
}

TEST_CASE("Deleting a model that a group depends on leaves the group usable", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5);
    ModelGroup* g = f.Group("G", "A");
    f.mm.Delete("A");
    CHECK(g->GetModelCount() == 0);
    CHECK(g->GetFirstChannel() == 0);
    CHECK(g->GetLastChannel() == 0);
}

TEST_CASE("Replacing a model keeps group membership by name", "[models][group]") {
    ShowFixture f;
    Model* a = f.Line("A", 5);
    ModelGroup* g = f.Group("G", "A");
    pugi::xml_document doc;
    REQUIRE(doc.load_string(R"(<model name="A" DisplayAs="Single Line" NumStrings="1" NodesPerString="9" StartChannel="1"/>)"));
    Model* replacement = f.mm.CreateModel(doc.first_child(), 100, 100);
    f.mm.ReplaceModel("A", replacement);
    REQUIRE(f.mm["A"] == replacement);
    CHECK(f.mm["A"] != a);
    REQUIRE(g->Models().size() == 1);
    CHECK(g->Models()[0] == replacement);
    CHECK(g->Models()[0]->GetNodeCount() == 9);
}

TEST_CASE("Group replacement modes reconcile memberships", "[models][group]") {
    ShowFixture f;
    f.Line("Source", 5);
    f.Line("Target", 5, "100");
    ModelGroup* srcGroup = f.Group("SrcGroup", "Source");
    ModelGroup* tgtGroup = f.Group("TgtGroup", "Target");

    f.mm.ReconcileReplacedModelGroups("Source", { "Target" }, ReplaceGroupMode::NoChange);
    CHECK(srcGroup->ModelNames() == std::vector<std::string>{ "Source" });
    CHECK(tgtGroup->ModelNames() == std::vector<std::string>{ "Target" });

    f.mm.ReconcileReplacedModelGroups("Source", { "Target" }, ReplaceGroupMode::MergeSourceIntoTarget);
    CHECK(srcGroup->ModelNames() == std::vector<std::string>{ "Source", "Target" });
    CHECK(tgtGroup->ModelNames() == std::vector<std::string>{ "Target" });

    f.mm.ReconcileReplacedModelGroups("Source", { "Target" }, ReplaceGroupMode::MergeSourceIntoTarget);
    CHECK(srcGroup->ModelNames() == std::vector<std::string>{ "Source", "Target" });
}

TEST_CASE("Group replacement mode ReplaceWithSource drops the old memberships", "[models][group]") {
    ShowFixture f;
    f.Line("Source", 5);
    f.Line("Target", 5, "100");
    ModelGroup* srcGroup = f.Group("SrcGroup", "Source");
    ModelGroup* tgtGroup = f.Group("TgtGroup", "Target");
    f.mm.ReconcileReplacedModelGroups("Source", { "Target" }, ReplaceGroupMode::ReplaceWithSource);
    CHECK(srcGroup->ModelNames() == std::vector<std::string>{ "Source", "Target" });
    CHECK(tgtGroup->ModelNames().empty());
}

TEST_CASE("Group replacement ignores empty requests", "[models][group]") {
    ShowFixture f;
    f.Line("Source", 5);
    ModelGroup* g = f.Group("G", "Source");
    f.mm.ReconcileReplacedModelGroups("", { "Target" }, ReplaceGroupMode::MergeSourceIntoTarget);
    f.mm.ReconcileReplacedModelGroups("Source", {}, ReplaceGroupMode::MergeSourceIntoTarget);
    CHECK(g->ModelNames() == std::vector<std::string>{ "Source" });
}

TEST_CASE("Group centre and offset settings come from XML", "[models][group]") {
    ShowFixture f;
    ModelGroup* g = f.Group("G", "", "centreDefined=\"1\" centrex=\"0.25\" centrey=\"0.75\" centreMinx=\"1\" centreMiny=\"2\" centreMaxx=\"3\" centreMaxy=\"4\" XCentreOffset=\"5\" YCentreOffset=\"6\" GridSize=\"100\" layout=\"vertical\" DefaultCamera=\"3D\"");
    CHECK(g->GetCentreDefined());
    CHECK(g->GetCentreX() == 0.25f);
    CHECK(g->GetCentreY() == 0.75f);
    CHECK(g->GetCentreMinx() == 1);
    CHECK(g->GetCentreMiny() == 2);
    CHECK(g->GetCentreMaxx() == 3);
    CHECK(g->GetCentreMaxy() == 4);
    CHECK(g->GetXCentreOffset() == 5);
    CHECK(g->GetYCentreOffset() == 6);
    CHECK(g->GetGridSize() == 100);
    CHECK(g->GetLayout() == "vertical");
    CHECK(g->GetDefaultCamera() == "3D");
}

TEST_CASE("Group centre is undefined unless centreDefined is set", "[models][group]") {
    ShowFixture f;
    ModelGroup* g = f.Group("G", "", "centrex=\"0.25\" centrey=\"0.75\"");
    CHECK_FALSE(g->GetCentreDefined());
}

TEST_CASE("Group aliases load from XML", "[models][group]") {
    ShowFixture f;
    Model* m = f.Add(R"(<modelGroup name="G" models=""><Aliases><alias name="Old G"/></Aliases></modelGroup>)");
    REQUIRE(m != nullptr);
    CHECK(m->IsAlias("Old G"));
}

TEST_CASE("Group with thousands of members loads", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5);
    std::vector<std::string> members;
    for (int i = 0; i < 3000; ++i) {
        members.push_back(i % 2 == 0 ? "A" : "Missing");
    }
    ModelGroup* g = f.Group("G", "");
    g->SetModels(members);
    CHECK(g->ModelNames().size() == 3000);
    CHECK(g->Models().size() == 1500);
    CHECK(g->RemoveDuplicates());
    CHECK(g->ModelNames() == std::vector<std::string>{ "A", "Missing" });
}

TEST_CASE("Model manager starts empty and tracks additions", "[models][manager]") {
    ShowFixture f;
    CHECK(f.mm.size() == 0);
    CHECK(f.mm.begin() == f.mm.end());
    f.Line("A", 5);
    f.Line("B", 5);
    CHECK(f.mm.size() == 2);
    CHECK(f.mm["A"] != nullptr);
    CHECK(f.mm.GetModel("B") != nullptr);
    CHECK(f.mm["C"] == nullptr);
    CHECK(f.mm[""] == nullptr);
}

TEST_CASE("Model manager iterates models in name order", "[models][manager]") {
    ShowFixture f;
    f.Line("Zed", 5);
    f.Line("Alpha", 5, "100");
    f.Line("Mid", 5, "200");
    std::vector<std::string> names;
    for (const auto& it : f.mm) {
        names.push_back(it.first);
    }
    CHECK(names == std::vector<std::string>{ "Alpha", "Mid", "Zed" });
}

TEST_CASE("Model lookup tolerates surrounding whitespace", "[models][manager]") {
    ShowFixture f;
    Model* a = f.Line("A", 5);
    CHECK(f.mm["  A "] == a);
}

TEST_CASE("Model lookup finds submodels by path", "[models][manager]") {
    ShowFixture f;
    f.Add(R"(<model name="T" DisplayAs="Tree 360" NumStrings="1" NodesPerString="10" StrandsPerString="1" StartChannel="1">
        <subModel name="h" layout="horizontal" type="ranges" bufferstyle="Default" line0="1-5"/>
    </model>)");
    CHECK(f.mm["T/h"] != nullptr);
    CHECK(f.mm[" T / h "] != nullptr);
    CHECK(f.mm["T/"] == nullptr);
    CHECK(f.mm["/h"] == nullptr);
    CHECK(f.mm["/"] == nullptr);
}

TEST_CASE("GenerateModelName keeps unique names and numbers clashes", "[models][manager]") {
    ShowFixture f;
    f.Line("Tree", 5);
    f.Line("Arch 1", 5, "100");
    f.Line("Pole_1", 5, "200");
    f.Line("Bar-1", 5, "300");
    f.Line("Star1", 5, "400");
    CHECK(f.mm.GenerateModelName("Fresh") == "Fresh");
    CHECK(f.mm.GenerateModelName("Tree") == "Tree-2");
    CHECK(f.mm.GenerateModelName("Arch 1") == "Arch 2");
    CHECK(f.mm.GenerateModelName("Pole_1") == "Pole_2");
    CHECK(f.mm.GenerateModelName("Bar-1") == "Bar-2");
    CHECK(f.mm.GenerateModelName("Star1") == "Star2");
    CHECK(f.mm.GetLastGeneratedModelName() == "Star2");
}

TEST_CASE("GenerateModelName skips names that are taken", "[models][manager]") {
    ShowFixture f;
    f.Line("Tree", 5);
    f.Line("Tree-2", 5, "100");
    f.Line("Tree-3", 5, "200");
    CHECK(f.mm.GenerateModelName("Tree") == "Tree-4");
}

TEST_CASE("Model manager clear removes everything", "[models][manager]") {
    ShowFixture f;
    Model* a = f.Line("A", 5);
    f.Group("G", "A");
    CHECK(f.mm.IsModelValid(a));
    f.mm.clear();
    CHECK(f.mm.size() == 0);
    CHECK(f.mm["A"] == nullptr);
    CHECK(f.mm["G"] == nullptr);
}

TEST_CASE("IsModelValid recognises live models and submodels", "[models][manager]") {
    ShowFixture f;
    Model* t = f.Add(R"(<model name="T" DisplayAs="Tree 360" NumStrings="1" NodesPerString="10" StrandsPerString="1" StartChannel="1">
        <subModel name="h" layout="horizontal" type="ranges" bufferstyle="Default" line0="1-5"/>
    </model>)");
    CHECK(f.mm.IsModelValid(t));
    CHECK(f.mm.IsModelValid(t->GetSubModel("h")));
    CHECK(f.mm.IsModelValid(nullptr));
    ShowFixture other;
    Model* stranger = other.Line("X", 5);
    CHECK_FALSE(f.mm.IsModelValid(stranger));
}

TEST_CASE("Model generation changes when models change", "[models][manager]") {
    ShowFixture f;
    auto g0 = f.mm.GetModelGeneration();
    f.Line("A", 5);
    auto g1 = f.mm.GetModelGeneration();
    CHECK(g1 != g0);
    f.mm.Delete("A");
    CHECK(f.mm.GetModelGeneration() != g1);
}

TEST_CASE("Adding a model with an existing name replaces the old one", "[models][manager]") {
    ShowFixture f;
    f.Line("A", 5);
    Model* second = f.Line("A", 8);
    CHECK(f.mm.size() == 1);
    CHECK(f.mm["A"] == second);
    CHECK(f.mm["A"]->GetNodeCount() == 8);
}

TEST_CASE("Adding a null model is ignored", "[models][manager]") {
    ShowFixture f;
    f.mm.AddModel(nullptr);
    CHECK(f.mm.size() == 0);
}

TEST_CASE("Rename to the same name or an unsafe name behaves", "[models][manager]") {
    ShowFixture f;
    f.Line("A", 5);
    f.mm.Rename("A", "A");
    CHECK(f.mm["A"] != nullptr);
    CHECK(f.mm.size() == 1);
    f.mm.Rename("A", "  Padded  ");
    CHECK(f.mm["Padded"] != nullptr);
    CHECK(f.mm["A"] == nullptr);
}

TEST_CASE("Renaming a submodel through the model manager is refused", "[models][manager][submodel]") {
    ShowFixture f;
    f.Add(R"(<model name="T" DisplayAs="Tree 360" NumStrings="1" NodesPerString="10" StrandsPerString="1" StartChannel="1">
        <subModel name="h" layout="horizontal" type="ranges" bufferstyle="Default" line0="1-5"/>
    </model>)");
    CHECK_FALSE(f.mm.Rename("T/h", "x"));
    CHECK(f.mm["T/h"] != nullptr);
}

TEST_CASE("Shadow model relationships are reported", "[models][manager]") {
    ShowFixture f;
    Model* a = f.Line("A", 5);
    f.Line("S", 5, "100", "ShadowModelFor=\"A\"");
    CHECK(f.mm.IsModelShadowing(a));
    CHECK(f.mm.GetModelsShadowing(a) == std::list<std::string>{ "S" });
    Model* s = f.mm["S"];
    CHECK_FALSE(f.mm.IsModelShadowing(s));
    CHECK(s->GetShadowModelFor() == "A");
}

TEST_CASE("Renaming a model updates models shadowing it", "[models][manager]") {
    ShowFixture f;
    f.Line("A", 5);
    Model* s = f.Line("S", 5, "100", "ShadowModelFor=\"A\"");
    f.mm.Rename("A", "B");
    CHECK(s->GetShadowModelFor() == "B");
}

TEST_CASE("Model sets track membership and renames", "[models][manager]") {
    ShowFixture f;
    f.Line("A", 5);
    f.Line("B", 5, "100");
    f.Line("C", 5, "200");
    auto& sets = f.mm.GetSetManager();
    ModelSet* s = sets.CreateSet({ "A", "B" }, "Pair");
    REQUIRE(s != nullptr);
    CHECK(sets.GetSetContaining("A") == s);
    CHECK(sets.GetSetContaining("C") == nullptr);
    f.mm.Rename("A", "A2");
    CHECK(sets.GetSetContaining("A2") == s);
    CHECK(sets.GetSetContaining("A") == nullptr);
    f.mm.Delete("B");
    CHECK(sets.GetSetContaining("A2") == nullptr);
}

TEST_CASE("A group makes its nodes only when they are asked for", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5, "1");
    f.Line("B", 3, "16");
    f.Line("C", 4, "100");
    ModelGroup* inner = f.Group("Inner", "A,B");
    ModelGroup* outer = f.Group("Outer", "Inner,C");

    CHECK_FALSE(inner->HasNodes());
    CHECK_FALSE(outer->HasNodes());
    CHECK(inner->GetBuiltNodeCount() == 8);
    CHECK(outer->GetBuiltNodeCount() == 12);

    // Channels and sizes come without the nodes.
    using Ranges = std::vector<std::pair<uint32_t, uint32_t>>;
    CHECK(outer->GetChannelRanges() == Ranges{ { 0, 23 }, { 99, 110 } });
    CHECK(outer->ContainsChannel(23, 23));
    CHECK_FALSE(outer->ContainsChannel(24, 98));
    CHECK(outer->ContainsChannel(24, 99));
    int wi = 0;
    int ht = 0;
    for (const auto& style : { "Default", "Single Line", "Horizontal Per Model", "Vertical Stack" }) {
        INFO(style);
        outer->GetBufferSize(style, "2D", "None", wi, ht, 0);
        CHECK(wi * ht >= 1);
    }
    std::vector<NodeBaseClassPtr> line;
    outer->InitRenderBufferNodes("Single Line", "2D", "None", line, wi, ht, 0);
    CHECK(line.size() == 12);
    CHECK_FALSE(outer->HasNodes());
    CHECK_FALSE(inner->HasNodes());

    // Asking for them makes the same count and size, and the group keeps them.
    const int defaultWi = outer->GetDefaultBufferWi();
    const int defaultHt = outer->GetDefaultBufferHt();
    std::vector<NodeBaseClassPtr> nodes;
    outer->InitRenderBufferNodes("Default", "2D", "None", nodes, wi, ht, 0);
    CHECK(outer->HasNodes());
    CHECK_FALSE(inner->HasNodes());
    REQUIRE(nodes.size() == 12);
    CHECK(wi == defaultWi);
    CHECK(ht == defaultHt);
    CHECK(nodes[0]->ActChan == 0);
    CHECK(nodes[8]->ActChan == 99);
    for (const auto& n : nodes) {
        for (const auto& c : n->Coords) {
            CHECK((c.bufX >= 0 && c.bufX < wi && c.bufY >= 0 && c.bufY < ht));
        }
    }
    CHECK(outer->GetNodeCount() == 12);
    outer->RebuildBuffers();
    CHECK(outer->HasNodes());
}

TEST_CASE("Rendering a group makes the nodes of the groups inside it", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5);
    ModelGroup* inner = f.Group("Inner", "A");
    ModelGroup* outer = f.Group("Outer", "Inner");
    outer->EnsureNodesForRender(false);
    CHECK(outer->HasNodes());
    CHECK_FALSE(inner->HasNodes());
    outer->EnsureNodesForRender(true);
    CHECK(inner->HasNodes());
}

TEST_CASE("Preparing a group for a render updates the nodes it already has", "[models][group]") {
    ShowFixture f;
    Model* a = f.Line("A", 5);
    f.Line("B", 3, "16");
    ModelGroup* g = f.Group("G", "A,B");
    g->EnsureNodesForRender(false);
    REQUIRE(g->GetBuiltNodeCount() == 8);
    a->SetActive(false);
    g->EnsureNodesForRender(false);
    CHECK(g->HasNodes());
    CHECK(g->GetBuiltNodeCount() == 3);
}

TEST_CASE("Making a nested group inactive updates the group containing it", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5, "1");
    f.Line("B", 3, "16");
    f.Line("C", 4, "100");
    ModelGroup* inner = f.Group("Inner", "A,B");
    ModelGroup* outer = f.Group("Outer", "Inner,C");
    REQUIRE(outer->GetNodeCount() == 12);
    inner->SetActive(false);
    CHECK(outer->CheckForChanges());
    CHECK(outer->GetNodeCount() == 4);
    CHECK_FALSE(outer->ContainsChannel(0, 23));
    CHECK(outer->ActiveModels().size() == 1);
    // Settled: nothing is rebuilt again until something changes.
    CHECK_FALSE(outer->CheckForChanges());
    inner->SetActive(true);
    CHECK(outer->CheckForChanges());
    CHECK(outer->GetNodeCount() == 12);

    // Rebuilding a group that hasn't changed leaves the ones around it alone.
    inner->RebuildBuffers();
    CHECK_FALSE(outer->CheckForChanges());
}

TEST_CASE("Making a model inactive updates a group of its submodels", "[models][group][submodel]") {
    ShowFixture f;
    Model* tree = f.Add(R"(<model name="T" DisplayAs="Tree 360" NumStrings="1" NodesPerString="10" StrandsPerString="1" StartChannel="1">
        <subModel name="h" layout="horizontal" type="ranges" bufferstyle="Default" line0="1-5"/>
    </model>)");
    f.Line("C", 4, "100");
    ModelGroup* g = f.Group("G", "T/h,C");
    REQUIRE(g->GetNodeCount() == 9);
    tree->SetActive(false);
    CHECK(g->CheckForChanges());
    CHECK(g->GetNodeCount() == 4);
    CHECK_FALSE(g->ContainsChannel(0, 14));
    CHECK(g->ActiveModels().size() == 1);
    CHECK_FALSE(g->CheckForChanges());
}

TEST_CASE("Only some buffer styles use the nodes of the groups inside a group", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5);
    f.Line("B", 3, "16");
    f.Group("Inner", "A,B");
    ModelGroup* outer = f.Group("Outer", "Inner");
    CHECK(outer->StyleUsesNestedGroupNodes("Per Preview", "A 3D camera"));
    CHECK(outer->StyleUsesNestedGroupNodes("Per Model Default", "2D"));
    CHECK_FALSE(outer->StyleUsesNestedGroupNodes("", ""));

    // A style said not to use them must lay the group out without making them.
    int without = 0;
    for (const auto& style : outer->GetBufferStyles()) {
        INFO(style);
        if (outer->StyleUsesNestedGroupNodes(style, "2D")) {
            continue;
        }
        ++without;
        ShowFixture f2;
        f2.Line("A", 5);
        f2.Line("B", 3, "16");
        ModelGroup* inner2 = f2.Group("Inner", "A,B");
        ModelGroup* outer2 = f2.Group("Outer", "Inner");
        int wi = 0;
        int ht = 0;
        std::vector<NodeBaseClassPtr> nodes;
        outer2->InitRenderBufferNodes(style, "2D", "None", nodes, wi, ht, 0);
        CHECK(nodes.size() == 8);
        CHECK_FALSE(inner2->HasNodes());
    }
    CHECK(without >= 5);

    ModelGroup* stack = f.Group("Stack", "Inner", "layout=\"Vertical Stack\"");
    CHECK(stack->StyleUsesNestedGroupNodes("Default", "2D"));
}

TEST_CASE("A group given other members of the same size gets their channels", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5, "1");
    f.Line("B", 5, "100");
    ModelGroup* g = f.Group("G", "A");
    REQUIRE_FALSE(g->HasNodes());
    g->SetModels({ "B" });
    CHECK(g->GetNodeCount() == 5);
    CHECK(g->NodeStartChannel(0) == 99);
    CHECK(g->ContainsChannel(99, 99));
    CHECK_FALSE(g->ContainsChannel(0, 14));
}

TEST_CASE("A group with a changed member gives its new nodes", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5);
    f.Line("B", 3, "16");
    ModelGroup* g = f.Group("G", "A,B");
    REQUIRE_FALSE(g->HasNodes());
    g->SetModels({ "B" });
    CHECK(g->GetNodeCount() == 3);
    CHECK(g->NodeStartChannel(0) == 15);
}

TEST_CASE("A group leaves out a member made inactive before its nodes are made", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5, "1");
    Model* b = f.Line("B", 3, "16");
    f.Line("C", 4, "100");
    f.Group("Inner", "A,B");
    ModelGroup* outer = f.Group("Outer", "Inner,C");
    REQUIRE_FALSE(outer->HasNodes());
    b->SetActive(false);
    for (const auto& style : { "Default", "Default Model As A Pixel" }) {
        INFO(style);
        int wi = 0;
        int ht = 0;
        std::vector<NodeBaseClassPtr> nodes;
        outer->InitRenderBufferNodes(style, "2D", "None", nodes, wi, ht, 0);
        REQUIRE(nodes.size() == 9);
        CHECK(nodes[5]->ActChan == 99);
        for (const auto& n : nodes) {
            for (const auto& c : n->Coords) {
                CHECK((c.bufX >= 0 && c.bufX < wi && c.bufY >= 0 && c.bufY < ht));
            }
        }
    }
    CHECK(outer->GetBuiltNodeCount() == 9);
}

TEST_CASE("The size of a per model default group does not make its nodes", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5);
    ModelGroup* g = f.Group("G", "A", "layout=\"perModelDefault\"");
    int wi = 0;
    int ht = 0;
    g->GetBufferSize("Default", "2D", "None", wi, ht, 0);
    CHECK(wi == g->GetDefaultBufferWi());
    CHECK_FALSE(g->HasNodes());
}

TEST_CASE("Working out the channels again leaves a group alone when nothing moved", "[models][group]") {
    ShowFixture f;
    Model* tree = f.Add(R"(<model name="T" DisplayAs="Tree 360" NumStrings="1" NodesPerString="10" StrandsPerString="1" StartChannel="1">
        <subModel name="h" layout="horizontal" type="ranges" bufferstyle="Default" line0="1-5"/>
    </model>)");
    Model* a = f.Line("A", 4, ">T:1");
    ModelGroup* inner = f.Group("Inner", "T/h,A");
    ModelGroup* outer = f.Group("Outer", "Inner");
    f.mm.RecalcStartChannels();
    outer->CheckForChanges();
    const uint32_t innerBuilds = inner->GetRebuildCount();
    const uint32_t outerBuilds = outer->GetRebuildCount();

    f.mm.RecalcStartChannels();
    f.mm.RecalcStartChannels();
    CHECK_FALSE(outer->CheckForChanges());
    CHECK(inner->GetRebuildCount() == innerBuilds);
    CHECK(outer->GetRebuildCount() == outerBuilds);

    // A start channel the others follow.
    tree->SetStartChannel("101");
    f.mm.RecalcStartChannels();
    CHECK(outer->CheckForChanges());
    CHECK(outer->ContainsChannel(100, 100));
    CHECK(outer->ContainsChannel(130, 130));
    CHECK_FALSE(outer->ContainsChannel(0, 29));
    f.mm.RecalcStartChannels();
    CHECK_FALSE(outer->CheckForChanges());

    // Only the model A follows gets longer.
    f.Line("Before", 6, "1");
    a->SetStartChannel(">Before:1");
    f.mm.RecalcStartChannels();
    CHECK(outer->CheckForChanges());
    CHECK(outer->ContainsChannel(18, 18));
    f.Line("Before", 8, "1");
    f.mm.RecalcStartChannels();
    CHECK(outer->CheckForChanges());
    CHECK_FALSE(outer->ContainsChannel(18, 18));
    CHECK(outer->ContainsChannel(24, 24));
}

TEST_CASE("Working out the channels again picks up a member that moved", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5, "1");
    Model* b = f.Line("B", 5, "16");
    ModelGroup* g = f.Group("G", "A,B");
    f.mm.RecalcStartChannels();
    g->CheckForChanges();
    const int width = g->GetDefaultBufferWi();
    const int height = g->GetDefaultBufferHt();

    // Straight to the location, which leaves the change count alone.
    const float home = b->GetModelScreenLocation().GetWorldPos_Y();
    b->GetModelScreenLocation().SetWorldPos_Y(home + 150);
    REQUIRE_FALSE(g->CheckForChanges());
    f.mm.RecalcStartChannels();
    CHECK(g->CheckForChanges());
    CHECK(g->GetDefaultBufferHt() > height);

    // Moved, copied by the group because the group was edited, and moved back.
    b->GetModelScreenLocation().SetWorldPos_Y(home);
    f.mm.RecalcStartChannels();
    CHECK(g->CheckForChanges());
    b->GetModelScreenLocation().SetWorldPos_Y(home + 150);
    g->RebuildBuffers(); // as an edit of the group does
    CHECK(g->GetDefaultBufferHt() > height);
    b->GetModelScreenLocation().SetWorldPos_Y(home);
    f.mm.RecalcStartChannels();
    CHECK(g->CheckForChanges());
    CHECK(g->GetDefaultBufferWi() == width);
    CHECK(g->GetDefaultBufferHt() == height);
}

TEST_CASE("A group containing the group of a moved member picks it up too", "[models][group]") {
    ShowFixture f;
    f.Line("A", 5, "1");
    Model* b = f.Line("B", 5, "16");
    f.Group("Inner", "B");
    ModelGroup* outer = f.Group("Outer", "A,Inner");
    f.mm.RecalcStartChannels();
    outer->CheckForChanges();
    const int height = outer->GetDefaultBufferHt();
    const float home = b->GetModelScreenLocation().GetWorldPos_Y();

    b->GetModelScreenLocation().SetWorldPos_Y(home + 150);
    outer->RebuildBuffers();
    REQUIRE(outer->GetDefaultBufferHt() > height);
    b->GetModelScreenLocation().SetWorldPos_Y(home);
    f.mm.RecalcStartChannels();
    CHECK(outer->CheckForChanges());
    CHECK(outer->GetDefaultBufferHt() == height);
    f.mm.RecalcStartChannels();
    CHECK_FALSE(outer->CheckForChanges());
}

TEST_CASE("Working out the channels leaves a model prepared for the 3D view", "[models][group]") {
    ShowFixture f;
    Model* a = f.Line("A", 5, "1");
    f.Group("G", "A");
    f.mm.RecalcStartChannels();
    struct Peek : TwoPointScreenLocation {
        static bool Is3D(const TwoPointScreenLocation& l) { return l.*(&Peek::draw_3d); }
    };
    auto& loc = dynamic_cast<TwoPointScreenLocation&>(a->GetModelScreenLocation());
    loc.PrepareToDraw(true, false);
    f.mm.RecalcStartChannels();
    CHECK(Peek::Is3D(loc));
}
