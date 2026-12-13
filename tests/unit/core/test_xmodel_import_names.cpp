#include <algorithm>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include <pugixml.hpp>

#include "models/Model.h"
#include "models/ModelGroup.h"
#include "models/ModelManager.h"
#include "outputs/OutputManager.h"

namespace {

struct ImportFixture {
    OutputManager om;
    ModelManager mm{ &om };
    pugi::xml_document doc;

    // Import a saved model file over a placeholder, the way the layout's
    // "import model" does, and add the result to the show.
    Model* Import(const std::string& xml) {
        REQUIRE(doc.load_string(xml.c_str()));
        Model* base = mm.CreateDefaultModel("Custom", "1");
        REQUIRE(base != nullptr);
        bool cancelled = false;
        Model* m = base->CreateDefaultModelFromSavedModelNode(base, doc.document_element(), mm, cancelled);
        REQUIRE_FALSE(cancelled);
        REQUIRE(m != nullptr);
        mm.AddModel(m);
        return m;
    }
};

bool Has(const std::vector<std::string>& v, const std::string& s) {
    return std::find(v.begin(), v.end(), s) != v.end();
}

} // namespace

TEST_CASE("An imported model's name drops characters a name can't have", "[import][names]") {
    ImportFixture f;
    Model* m = f.Import(R"(<custommodel name="Arch/Left, 1" CustomWidth="2" CustomHeight="1" CustomModel="1,2"/>)");
    CHECK(m->GetName() == "ArchLeft 1");
}

TEST_CASE("Submodels of an imported model named with a slash can be found", "[import][names]") {
    ImportFixture f;
    Model* m = f.Import(R"(<custommodel name="Spinner/Med" CustomWidth="2" CustomHeight="1" CustomModel="1,2">
        <subModel name="Spoke 1" layout="horizontal" type="ranges" line0="1"/>
    </custommodel>)");
    // a group or sequence row names a submodel as "<model>/<submodel>"
    Model* sm = f.mm.GetModel(m->GetName() + "/Spoke 1");
    REQUIRE(sm != nullptr);
    CHECK(sm->GetName() == "Spoke 1");
}

TEST_CASE("Imported submodel, face and state names drop characters a name can't have", "[import][names]") {
    ImportFixture f;
    Model* m = f.Import(R"(<custommodel name="Spinner" CustomWidth="2" CustomHeight="1" CustomModel="1,2">
        <subModel name="Spoke/4" layout="horizontal" type="ranges" line0="1"/>
        <subModel name="Spoke@5" layout="horizontal" type="ranges" line0="2"/>
        <faceInfo Name="Mouth/O" Type="NodeRange" Mouth-O="1"/>
        <stateInfo Name="On, Off" Type="NodeRange" s1="1" s1-Name="A"/>
    </custommodel>)");
    CHECK(m->GetSubModel("Spoke4") != nullptr);
    CHECK(m->GetSubModel("Spoke/4") == nullptr);
    // '@' is fine below the model level
    CHECK(m->GetSubModel("Spoke@5") != nullptr);
    CHECK(f.mm.GetModel("Spinner/Spoke4") != nullptr);
    CHECK(m->GetFaceInfo().count("MouthO") == 1);
    CHECK(m->GetFaceInfo().count("Mouth/O") == 0);
    CHECK(m->GetStateInfo().count("On Off") == 1);
    CHECK(m->GetStateInfo().count("On, Off") == 0);
}

TEST_CASE("Groups in an imported model file keep their cleaned submodels", "[import][names]") {
    ImportFixture f;
    Model* m = f.Import(R"(<custommodel name="Spinner" CustomWidth="2" CustomHeight="1" CustomModel="1,2">
        <subModel name="Spoke/4" layout="horizontal" type="ranges" line0="1"/>
        <modelGroup name="All: Spokes" models="EXPORTEDMODEL/Spoke/4" layout="minimalGrid" GridSize="400"/>
    </custommodel>)");
    REQUIRE(m->GetSubModel("Spoke4") != nullptr);
    auto* g = dynamic_cast<ModelGroup*>(f.mm.GetModel("All Spokes"));
    REQUIRE(g != nullptr);
    CHECK(Has(g->ModelNames(), "Spinner/Spoke4"));
    CHECK(f.mm.GetModel("All: Spokes") == nullptr);
}

TEST_CASE("Names already in a layout are kept as they are", "[import][names]") {
    // Cleaning an existing show's names would cut its sequences off from them.
    OutputManager om;
    ModelManager mm{ &om };
    pugi::xml_document doc;
    REQUIRE(doc.load_string(R"(<model name="Old/Name" DisplayAs="Single Line" NumStrings="1" NodesPerString="3" StartChannel="1">
        <subModel name="Part/1" layout="horizontal" type="ranges" line0="1"/>
    </model>)"));
    Model* m = mm.createAndAddModel(doc.first_child(), 1000, 1000);
    REQUIRE(m != nullptr);
    CHECK(m->GetName() == "Old/Name");
    CHECK(m->GetSubModel("Part/1") != nullptr);
}

TEST_CASE("The import lists every name it changed", "[import][names]") {
    ImportFixture f;
    f.mm.ClearImportedNameChanges();
    f.Import(R"(<custommodel name="Arch/Left" CustomWidth="2" CustomHeight="1" CustomModel="1,2">
        <subModel name="Spoke/4" layout="horizontal" type="ranges" line0="1"/>
        <subModel name=" Spoke 5 " layout="horizontal" type="ranges" line0="2"/>
        <faceInfo Name="Mouth/O" Type="NodeRange" Mouth-O="1"/>
        <stateInfo Name="On, Off" Type="NodeRange" s1="1" s1-Name="A"/>
        <modelGroup name="All: Spokes" models="EXPORTEDMODEL/Spoke/4" layout="minimalGrid" GridSize="400"/>
    </custommodel>)");
    const auto& changes = f.mm.GetImportedNameChanges();
    std::vector<std::string> seen;
    for (const auto& c : changes) seen.push_back(c.kind + ":" + c.from + ">" + c.to);
    CHECK(Has(seen, "Model:Arch/Left>ArchLeft"));
    CHECK(Has(seen, "Submodel:Spoke/4>Spoke4"));
    CHECK(Has(seen, "Face:Mouth/O>MouthO"));
    CHECK(Has(seen, "State:On, Off>On Off"));
    CHECK(Has(seen, "Group:All: Spokes>All Spokes"));
    // trimming alone is not reported (#6547 trims quietly)
    CHECK(seen.size() == 5);

    const std::string msg = f.mm.ImportedNameChangesMessage();
    CHECK(msg.find("Model 'Arch/Left' is now 'ArchLeft'") != std::string::npos);
    CHECK(msg.find("Submodel 'Spoke/4' is now 'Spoke4'") != std::string::npos);

    f.mm.ClearImportedNameChanges();
    CHECK(f.mm.ImportedNameChangesMessage().empty());
}

TEST_CASE("A model file with clean names changes nothing", "[import][names]") {
    ImportFixture f;
    f.mm.ClearImportedNameChanges();
    Model* m = f.Import(R"(<custommodel name="Spinner" CustomWidth="2" CustomHeight="1" CustomModel="1,2">
        <subModel name="Spoke 1" layout="horizontal" type="ranges" line0="1"/>
        <faceInfo Name="Mouth" Type="NodeRange" Mouth-O="1"/>
    </custommodel>)");
    CHECK(m->GetName() == "Spinner");
    CHECK(m->GetSubModel("Spoke 1") != nullptr);
    CHECK(f.mm.GetImportedNameChanges().empty());
    CHECK(f.mm.ImportedNameChangesMessage().empty());
}

TEST_CASE("Cleaned names that clash get a number", "[import][names]") {
    ImportFixture f;
    f.mm.ClearImportedNameChanges();
    Model* m = f.Import(R"(<custommodel name="Spinner" CustomWidth="3" CustomHeight="1" CustomModel="1,2,3">
        <subModel name="Spoke4" layout="horizontal" type="ranges" line0="1"/>
        <subModel name="Spoke/4" layout="horizontal" type="ranges" line0="2"/>
        <subModel name="Arm/1" layout="horizontal" type="ranges" line0="1"/>
        <subModel name="Arm1" layout="horizontal" type="ranges" line0="3"/>
        <subModel name="///" layout="horizontal" type="ranges" line0="3"/>
    </custommodel>)");
    REQUIRE(m->GetNumSubModels() == 5);
    std::vector<std::string> names;
    for (int i = 0; i < m->GetNumSubModels(); ++i) names.push_back(m->GetSubModel(i)->GetName());
    CHECK(names == std::vector<std::string>{ "Spoke4", "Spoke4-2", "Arm1", "Arm1-2", "Submodel" });
}
