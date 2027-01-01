#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <pugixml.hpp>

#include "XmlSerializer/XmlSerializer.h"

#include "models/Model.h"
#include "models/ModelGroup.h"
#include "models/ModelManager.h"
#include "outputs/OutputManager.h"
#include "render/HeadlessRenderContext.h"
#include "render/UICallbacks.h"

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

std::vector<std::string> Members(ModelManager& mm, const std::string& group) {
    auto* g = dynamic_cast<ModelGroup*>(mm.GetModel(group));
    REQUIRE(g != nullptr);
    return std::vector<std::string>(g->ModelNames().begin(), g->ModelNames().end());
}

std::vector<std::string> SubModelNames(Model* m) {
    std::vector<std::string> names;
    for (int i = 0; i < m->GetNumSubModels(); ++i) names.push_back(m->GetSubModel(i)->GetName());
    return names;
}

// Answers the import's questions: every group in the file, and `yes` to
// adding the model to groups the layout already has.
class AnsweringUi : public UICallbacks {
public:
    bool yes = true;
    mutable int prompts = 0;
    void ShowMessage(const std::string&, const std::string&) const override {}
    bool PromptYesNo(const std::string&, const std::string&) const override {
        ++prompts;
        return yes;
    }
    std::string PromptForDirectory(const std::string&, const std::string&) const override { return ""; }
    std::string PromptForFile(const std::string&, const std::string&, const std::string&) const override { return ""; }
    long PromptForNumber(const std::string&, const std::string&, long d, long, long) const override { return d; }
    std::string PromptForText(const std::string&, const std::string&, const std::string& d) const override { return d; }
    std::vector<std::string> ChooseFromList(const std::string&, const std::vector<std::string>& options) const override { return options; }
    ProgressToken BeginProgress(const std::string&, int) override { return 1; }
    void UpdateProgress(ProgressToken, int, const std::string&) override {}
    void EndProgress(ProgressToken) override {}
};

// A show with a layout already in it, imported into the way the layout does.
struct ShowWithUi : public HeadlessRenderContext {
    AnsweringUi ui;
    pugi::xml_document doc;

    UICallbacks* GetUICallbacks() override { return &ui; }

    // Loaded as a layout load does, names kept as they are.
    Model* Existing(const std::string& xml) {
        pugi::xml_document d;
        REQUIRE(d.load_string(xml.c_str()));
        Model* m = AllModels.createAndAddModel(d.first_child(), 1000, 1000);
        REQUIRE(m != nullptr);
        return m;
    }
    Model* Import(const std::string& xml) {
        REQUIRE(doc.load_string(xml.c_str()));
        Model* base = AllModels.CreateDefaultModel("Custom", "1");
        REQUIRE(base != nullptr);
        bool cancelled = false;
        Model* m = base->CreateDefaultModelFromSavedModelNode(base, doc.document_element(), AllModels, cancelled);
        REQUIRE_FALSE(cancelled);
        REQUIRE(m != nullptr);
        AllModels.AddModel(m);
        AllModels.RemapImportedReferences();
        return m;
    }
    // Every model of a <models> file, read and then added as the desktop
    // layout does.
    std::vector<Model*> ImportAll(const std::string& xml) {
        REQUIRE(doc.load_string(xml.c_str()));
        AllModels.ClearImportRecord();
        std::vector<Model*> read;
        std::vector<std::string> fileNames;
        for (auto n = doc.document_element().first_child(); n; n = n.next_sibling()) {
            Model* base = AllModels.CreateDefaultModel("Custom", "1");
            REQUIRE(base != nullptr);
            bool cancelled = false;
            Model* m = base->CreateDefaultModelFromSavedModelNode(base, n, AllModels, cancelled);
            REQUIRE_FALSE(cancelled);
            REQUIRE(m != nullptr);
            read.push_back(m);
            fileNames.push_back(n.attribute("name").as_string());
        }
        std::map<std::string, std::string> renames;
        for (size_t i = 0; i < read.size(); ++i) {
            if (i > 0) {
                read[i]->name = AllModels.GenerateModelName(read[i]->name);
            }
            AllModels.AddModel(read[i]);
            renames.emplace(fileNames[i], read[i]->GetName());
        }
        AllModels.RemapImportedReferences(renames);
        return read;
    }
    // Each model of a <models> file added as soon as it is read, as the iPad does.
    std::vector<Model*> ImportAllAsIPad(const std::string& xml) {
        REQUIRE(doc.load_string(xml.c_str()));
        AllModels.ClearImportRecord();
        std::vector<Model*> read;
        std::map<std::string, std::string> renames;
        for (auto n = doc.document_element().first_child(); n; n = n.next_sibling()) {
            Model* base = AllModels.CreateDefaultModel("Custom", "1");
            REQUIRE(base != nullptr);
            bool cancelled = false;
            Model* m = base->CreateDefaultModelFromSavedModelNode(base, n, AllModels, cancelled);
            REQUIRE_FALSE(cancelled);
            REQUIRE(m != nullptr);
            if (!read.empty()) {
                m->SetName(AllModels.GenerateModelName(m->GetName()));
            }
            AllModels.AddModel(m);
            renames.emplace(n.attribute("name").as_string(), m->GetName());
            read.push_back(m);
        }
        AllModels.RemapImportedReferences(renames);
        return read;
    }
};

// The spinner an earlier import (before names were cleaned) left in the layout.
const char* kOldSpinner = R"(<model name="OldSpinner" DisplayAs="Single Line" NumStrings="1" NodesPerString="3" StartChannel="1">
        <subModel name="Spoke 1" layout="horizontal" type="ranges" line0="1"/>
        <subModel name="Spoke/4" layout="horizontal" type="ranges" line0="2"/>
    </model>)";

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

TEST_CASE("A face's outline state is exported with the model and follows a cleaned name on import", "[import][names]") {
    ImportFixture f;
    Model* m = f.Import(R"(<custommodel name="Head" CustomWidth="2" CustomHeight="1" CustomModel="1,2">
        <faceInfo Name="Mouth/O" Type="NodeRange" Mouth-O="1" StateOutline="On, Off"/>
        <stateInfo Name="On, Off" Type="NodeRange" CustomColors="1" s1="2"/>
    </custommodel>)");
    CHECK(m->GetFaceInfo().at("MouthO").at("StateOutline") == "On Off");
    CHECK(m->GetStateInfo().count("On Off") == 1);

    XmlSerializer serializer;
    pugi::xml_document saved = serializer.SerializeModel(m);
    pugi::xml_node face = saved.find_node([](pugi::xml_node n) { return std::string(n.name()) == "faceInfo"; });
    CHECK(std::string(face.attribute("StateOutline").as_string()) == "On Off");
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
    f.mm.ClearImportRecord();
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

    f.mm.ClearImportRecord();
    CHECK(f.mm.ImportedNameChangesMessage().empty());
}

TEST_CASE("A model file with clean names changes nothing", "[import][names]") {
    ImportFixture f;
    f.mm.ClearImportRecord();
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
    f.mm.ClearImportRecord();
    Model* m = f.Import(R"(<custommodel name="Spinner" CustomWidth="3" CustomHeight="1" CustomModel="1,2,3">
        <subModel name="Spoke4" layout="horizontal" type="ranges" line0="1"/>
        <subModel name="Spoke/4" layout="horizontal" type="ranges" line0="2"/>
        <subModel name="Arm/1" layout="horizontal" type="ranges" line0="1"/>
        <subModel name="Arm1" layout="horizontal" type="ranges" line0="3"/>
        <subModel name="///" layout="horizontal" type="ranges" line0="3"/>
    </custommodel>)");
    REQUIRE(m->GetNumSubModels() == 5);
    // a name the file already has clean keeps it, whichever comes first
    CHECK(SubModelNames(m) == std::vector<std::string>{ "Spoke4", "Spoke4-2", "Arm1-2", "Arm1", "Submodel" });
}

TEST_CASE("Groups in an imported file point at the submodels they named, even when cleaned names clash", "[import][names]") {
    ImportFixture f;
    Model* m = f.Import(R"(<custommodel name="Spinner" CustomWidth="4" CustomHeight="1" CustomModel="1,2,3,4">
        <subModel name="Spoke4" layout="horizontal" type="ranges" line0="1"/>
        <subModel name="Spoke/4" layout="horizontal" type="ranges" line0="2"/>
        <subModel name="Arm/1" layout="horizontal" type="ranges" line0="3"/>
        <subModel name="Arm1" layout="horizontal" type="ranges" line0="4"/>
        <modelGroup name="Dirty" models="EXPORTEDMODEL/Spoke/4,EXPORTEDMODEL/Arm/1" layout="minimalGrid" GridSize="400"/>
        <modelGroup name="Clean" models="EXPORTEDMODEL/Spoke4,EXPORTEDMODEL/Arm1" layout="minimalGrid" GridSize="400"/>
    </custommodel>)");
    REQUIRE(SubModelNames(m) == std::vector<std::string>{ "Spoke4", "Spoke4-2", "Arm1-2", "Arm1" });
    CHECK(Members(f.mm, "Dirty") == std::vector<std::string>{ "Spinner/Spoke4-2", "Spinner/Arm1-2" });
    CHECK(Members(f.mm, "Clean") == std::vector<std::string>{ "Spinner/Spoke4", "Spinner/Arm1" });
}

TEST_CASE("Merging into a layout's group adds the imported model's renamed submodels", "[import][names]") {
    ShowWithUi show;
    show.Existing(kOldSpinner);
    show.Existing(R"(<modelGroup name="Spokes" models="OldSpinner/Spoke 1,OldSpinner/Spoke/4" layout="minimalGrid" GridSize="400"/>)");
    show.Import(R"(<custommodel name="NewSpinner" CustomWidth="2" CustomHeight="1" CustomModel="1,2">
        <subModel name="Spoke 1" layout="horizontal" type="ranges" line0="1"/>
        <subModel name="Spoke/4" layout="horizontal" type="ranges" line0="2"/>
        <modelGroup name="Spokes" models="EXPORTEDMODEL/Spoke 1,EXPORTEDMODEL/Spoke/4" layout="minimalGrid" GridSize="400"/>
    </custommodel>)");
    CHECK(Members(show.AllModels, "Spokes") == std::vector<std::string>{ "OldSpinner/Spoke 1", "OldSpinner/Spoke/4",
                                                                        "NewSpinner/Spoke 1", "NewSpinner/Spoke4" });
}

TEST_CASE("A layout's group whose name has characters a new name can't have still takes the import", "[import][names]") {
    ShowWithUi show;
    show.Existing(kOldSpinner);
    show.Existing(R"(<modelGroup name="All: Spokes" models="OldSpinner/Spoke 1" layout="minimalGrid" GridSize="400"/>)");
    show.Import(R"(<custommodel name="NewSpinner" CustomWidth="2" CustomHeight="1" CustomModel="1,2">
        <subModel name="Spoke 1" layout="horizontal" type="ranges" line0="1"/>
        <modelGroup name="All: Spokes" models="EXPORTEDMODEL/Spoke 1" layout="minimalGrid" GridSize="400"/>
    </custommodel>)");
    CHECK(Members(show.AllModels, "All: Spokes") == std::vector<std::string>{ "OldSpinner/Spoke 1", "NewSpinner/Spoke 1" });
    CHECK(show.AllModels.GetModel("All Spokes") == nullptr);

    // a layout group under the cleaned name takes it too
    show.Existing(R"(<modelGroup name="Arms" models="OldSpinner/Spoke 1" layout="minimalGrid" GridSize="400"/>)");
    show.Import(R"(<custommodel name="ThirdSpinner" CustomWidth="2" CustomHeight="1" CustomModel="1,2">
        <subModel name="Spoke 1" layout="horizontal" type="ranges" line0="1"/>
        <modelGroup name="Arms:" models="EXPORTEDMODEL/Spoke 1" layout="minimalGrid" GridSize="400"/>
    </custommodel>)");
    CHECK(Members(show.AllModels, "Arms") == std::vector<std::string>{ "OldSpinner/Spoke 1", "ThirdSpinner/Spoke 1" });

    // declining to add it makes a new group, under a name a group can have
    show.ui.yes = false;
    show.Import(R"(<custommodel name="FourthSpinner" CustomWidth="2" CustomHeight="1" CustomModel="1,2">
        <subModel name="Spoke 1" layout="horizontal" type="ranges" line0="1"/>
        <modelGroup name="All: Spokes" models="EXPORTEDMODEL/Spoke 1" layout="minimalGrid" GridSize="400"/>
    </custommodel>)");
    CHECK(Members(show.AllModels, "All Spokes") == std::vector<std::string>{ "FourthSpinner/Spoke 1" });
}

TEST_CASE("Models in one file keep pointing at each other when their names are cleaned", "[import][names]") {
    OutputManager om;
    ModelManager mm{ &om };
    pugi::xml_document doc;
    REQUIRE(doc.load_string(R"(<models>
        <model name="Arch/Left" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1">
            <modelGroup name="Arches" models="EXPORTEDMODEL,Arch/Right,Arch/Right/Top/1,Shadow/Left" layout="minimalGrid" GridSize="400"/>
            <shadowmodels>
                <model name="Shadow/Left" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1" ShadowModelFor="Arch/Left"/>
            </shadowmodels>
        </model>
        <model name="Arch/Right" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel=">Arch/Left:1" MotionParent="Arch/Left">
            <subModel name="Top/1" layout="horizontal" type="ranges" line0="1"/>
        </model>
    </models>)"));

    // what the layout does with a file of several models: each one is read,
    // added under the name it was given, then the references are remapped
    mm.ClearImportRecord();
    bool cancelled = false;
    Model* base = mm.CreateDefaultModel("Custom", "1");
    Model* left = base->CreateDefaultModelFromSavedModelNode(base, doc.document_element(), mm, cancelled);
    REQUIRE(left != nullptr);
    mm.AddModel(left);
    base = mm.CreateDefaultModel("Custom", "1");
    Model* right = base->CreateDefaultModelFromSavedModelNode(base, doc.document_element().first_child().next_sibling(), mm, cancelled);
    REQUIRE(right != nullptr);
    REQUIRE_FALSE(cancelled);
    mm.AddModel(right);
    mm.RemapImportedReferences({ { "Arch/Left", left->GetName() }, { "Arch/Right", right->GetName() } });
    mm.RecalcStartChannels();

    REQUIRE(left->GetName() == "ArchLeft");
    REQUIRE(right->GetName() == "ArchRight");
    CHECK(right->GetModelStartChannel() == ">ArchLeft:1");
    CHECK(right->GetFirstChannel() == left->GetLastChannel() + 1);
    CHECK(right->GetMotionParent() == "ArchLeft");
    Model* shadow = mm.GetModel("ShadowLeft");
    REQUIRE(shadow != nullptr);
    CHECK(shadow->GetShadowModelFor() == "ArchLeft");
    CHECK(Members(mm, "Arches") == std::vector<std::string>{ "ArchLeft", "ArchRight", "ArchRight/Top1", "ShadowLeft" });
}

TEST_CASE("Repeated face and state definitions in an imported file are merged", "[import][names]") {
    ImportFixture f;
    f.mm.ClearImportRecord();
    Model* m = f.Import(R"(<custommodel name="Singer" CustomWidth="3" CustomHeight="1" CustomModel="1,2,3">
        <faceInfo Name="Mouth" Type="NodeRange" Mouth-AI="1"/>
        <faceInfo Name="Mouth" Type="NodeRange" Eyes-Open="2"/>
        <faceInfo Name="Mouth/O" Type="NodeRange" Mouth-O="1"/>
        <faceInfo Name="Mouth/O" Type="NodeRange" Eyes-Closed="2"/>
        <faceInfo Name="MouthO" Type="NodeRange" Mouth-E="3"/>
        <stateInfo Name="On/Off" Type="NodeRange" s1="1" s1-Name="A"/>
        <stateInfo Name="On/Off" Type="NodeRange" s2="2" s2-Name="B"/>
    </custommodel>)");
    const auto& faces = m->GetFaceInfo();
    REQUIRE(faces.size() == 3);
    REQUIRE(faces.count("Mouth") == 1);
    CHECK(faces.at("Mouth").count("Mouth-AI") == 1);
    CHECK(faces.at("Mouth").count("Eyes-Open") == 1);
    // the file's own clean name keeps it; the different name that cleans the same gets a number
    REQUIRE(faces.count("MouthO") == 1);
    CHECK(faces.at("MouthO").count("Mouth-E") == 1);
    CHECK(faces.at("MouthO").count("Mouth-O") == 0);
    REQUIRE(faces.count("MouthO-2") == 1);
    CHECK(faces.at("MouthO-2").count("Mouth-O") == 1);
    CHECK(faces.at("MouthO-2").count("Eyes-Closed") == 1);

    const auto& states = m->GetStateInfo();
    REQUIRE(states.size() == 1);
    REQUIRE(states.count("OnOff") == 1);
    CHECK(states.at("OnOff").count("s001") == 1);
    CHECK(states.at("OnOff").count("s002") == 1);

    std::vector<std::string> seen;
    for (const auto& c : f.mm.GetImportedNameChanges()) seen.push_back(c.kind + ":" + c.from + ">" + c.to);
    CHECK(seen == std::vector<std::string>{ "Face:Mouth/O>MouthO-2", "State:On/Off>OnOff" });
}

namespace {

struct MultiModelImport {
    OutputManager om;
    ModelManager mm{ &om };
    pugi::xml_document doc;

    Model* Read(pugi::xml_node n) {
        bool cancelled = false;
        Model* base = mm.CreateDefaultModel("Custom", "1");
        Model* m = base->CreateDefaultModelFromSavedModelNode(base, n, mm, cancelled);
        REQUIRE_FALSE(cancelled);
        REQUIRE(m != nullptr);
        return m;
    }
    // Every model is read before any is added, then each sibling gets a
    // name no model has, as the desktop layout does.
    std::vector<Model*> ImportAsDesktop(const char* xml) {
        REQUIRE(doc.load_string(xml));
        mm.ClearImportRecord();
        std::vector<Model*> read;
        std::map<std::string, std::string> renames;
        for (auto n = doc.document_element().first_child(); n; n = n.next_sibling()) {
            read.push_back(Read(n));
        }
        mm.AddModel(read[0]);
        renames[doc.document_element().first_child().attribute("name").as_string()] = read[0]->GetName();
        size_t i = 1;
        for (auto n = doc.document_element().first_child().next_sibling(); n; n = n.next_sibling(), ++i) {
            read[i]->name = mm.GenerateModelName(read[i]->name);
            mm.AddModel(read[i]);
            renames.emplace(n.attribute("name").as_string(), read[i]->GetName());
        }
        mm.RemapImportedReferences(renames);
        return read;
    }
    // Each model is added as soon as it is read, as the iPad does.
    std::vector<Model*> ImportAsIPad(const char* xml) {
        REQUIRE(doc.load_string(xml));
        mm.ClearImportRecord();
        std::vector<Model*> read;
        std::map<std::string, std::string> renames;
        for (auto n = doc.document_element().first_child(); n; n = n.next_sibling()) {
            Model* m = Read(n);
            if (!read.empty()) {
                m->SetName(mm.GenerateModelName(m->GetName()));
            }
            mm.AddModel(m);
            renames.emplace(n.attribute("name").as_string(), m->GetName());
            read.push_back(m);
        }
        mm.RemapImportedReferences(renames);
        return read;
    }
};

// Each model's own group, the other's group entry and the chained start
// channel name the model the file meant, not one that took its name.
void CheckModelsPointAtEachOther(MultiModelImport& f, const std::vector<Model*>& read) {
    REQUIRE(read.size() == 2);
    const std::string first = read[0]->GetName();
    const std::string second = read[1]->GetName();
    REQUIRE(first != second);
    CHECK(f.mm.GetModel(first) == read[0]);
    CHECK(f.mm.GetModel(second) == read[1]);
    CHECK(read[1]->GetModelStartChannel() == ">" + first + ":1");
    CHECK(Members(f.mm, "Pair") == std::vector<std::string>{ first, second });
    CHECK(Members(f.mm, "Second") == std::vector<std::string>{ second });
}

// Numbered like models the layout already has.
const char* kNumbered = R"(<models>
        <model name="Arch 1" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1">
            <modelGroup name="Pair" models="EXPORTEDMODEL,Arch 2" layout="minimalGrid" GridSize="400"/>
        </model>
        <model name="Arch 2" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel=">Arch 1:1">
            <modelGroup name="Second" models="EXPORTEDMODEL" layout="minimalGrid" GridSize="400"/>
        </model>
    </models>)";

// Two different names that clean to the same one.
const char* kCleanTheSame = R"(<models>
        <model name="Arch/1" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1">
            <modelGroup name="Pair" models="EXPORTEDMODEL,Arch:1" layout="minimalGrid" GridSize="400"/>
        </model>
        <model name="Arch:1" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel=">Arch/1:1">
            <modelGroup name="Second" models="EXPORTEDMODEL" layout="minimalGrid" GridSize="400"/>
        </model>
    </models>)";

const char* kLayoutArch1 = R"(<model name="Arch 1" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1"/>)";

} // namespace

TEST_CASE("A model's new name is never another model's name in the same file", "[import][names]") {
    SECTION("numbered like the layout's models, read all at once (desktop)") {
        MultiModelImport f;
        pugi::xml_document d;
        REQUIRE(d.load_string(kLayoutArch1));
        REQUIRE(f.mm.createAndAddModel(d.first_child(), 1000, 1000) != nullptr);
        CheckModelsPointAtEachOther(f, f.ImportAsDesktop(kNumbered));
    }
    SECTION("numbered like the layout's models, added as read (iPad)") {
        MultiModelImport f;
        pugi::xml_document d;
        REQUIRE(d.load_string(kLayoutArch1));
        REQUIRE(f.mm.createAndAddModel(d.first_child(), 1000, 1000) != nullptr);
        CheckModelsPointAtEachOther(f, f.ImportAsIPad(kNumbered));
    }
    SECTION("names that clean the same, read all at once (desktop)") {
        MultiModelImport f;
        CheckModelsPointAtEachOther(f, f.ImportAsDesktop(kCleanTheSame));
    }
    SECTION("names that clean the same, added as read (iPad)") {
        MultiModelImport f;
        CheckModelsPointAtEachOther(f, f.ImportAsIPad(kCleanTheSame));
    }
}

namespace {

std::vector<std::string> ChangesSeen(const ModelManager& mm) {
    std::vector<std::string> seen;
    for (const auto& c : mm.GetImportedNameChanges()) seen.push_back(c.kind + ":" + c.from + ">" + c.to);
    return seen;
}

} // namespace

TEST_CASE("A cleaned model name the show already has is listed under the name the model got", "[import][names]") {
    SECTION("the same file imported again") {
        ImportFixture f;
        const char* xml = R"(<custommodel name="Arch/Left" CustomWidth="2" CustomHeight="1" CustomModel="1,2"/>)";
        f.mm.ClearImportRecord();
        Model* first = f.Import(xml);
        REQUIRE(first->GetName() == "ArchLeft");
        f.mm.ClearImportRecord();
        Model* again = f.Import(xml);
        CHECK(again->GetName() == "ArchLeft-2");
        CHECK(f.mm.GetModel("ArchLeft") == first);
        CHECK(ChangesSeen(f.mm) == std::vector<std::string>{ "Model:Arch/Left>" + again->GetName() });
        CHECK(f.mm.ImportedNameChangesMessage().find("Model 'Arch/Left' is now '" + again->GetName() + "'") != std::string::npos);
    }
    SECTION("a group the same import made took the cleaned name first") {
        MultiModelImport f;
        auto read = f.ImportAsDesktop(R"(<models>
            <model name="Arch/Left" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1">
                <modelGroup name="ArchRight" models="EXPORTEDMODEL" layout="minimalGrid" GridSize="400"/>
            </model>
            <model name="Arch/Right" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1"/>
        </models>)");
        REQUIRE(read.size() == 2);
        REQUIRE(dynamic_cast<ModelGroup*>(f.mm.GetModel("ArchRight")) != nullptr);
        CHECK(read[1]->GetName() == "ArchRight-2");
        CHECK(Has(ChangesSeen(f.mm), "Model:Arch/Right>" + read[1]->GetName()));
        CHECK_FALSE(Has(ChangesSeen(f.mm), "Model:Arch/Right>ArchRight"));
    }
}

TEST_CASE("Merging a current-format file into a layout's group adds the members under their new names", "[import][names]") {
    // The exporter writes a group's members as they are named in the show
    // ("Spinner/Spoke/4"), not as EXPORTEDMODEL/<submodel>, and a <models>
    // file's group can name another model of the file.
    ShowWithUi show;
    show.Existing(kOldSpinner);
    // an earlier "Spinner" whose submodel has the file's old name
    show.Existing(R"(<model name="Spinner" DisplayAs="Single Line" NumStrings="1" NodesPerString="3" StartChannel="1">
        <subModel name="Spoke/4" layout="horizontal" type="ranges" line0="2"/>
    </model>)");
    show.Existing(R"(<modelGroup name="Spokes" models="OldSpinner/Spoke 1" layout="minimalGrid" GridSize="400"/>)");
    auto read = show.ImportAll(R"(<models>
        <model name="Spinner" DisplayAs="Single Line" NumStrings="1" NodesPerString="3" StartChannel="1">
            <subModel name="Spoke/4" layout="horizontal" type="ranges" line0="2"/>
            <modelGroup name="Spokes" models="Spinner/Spoke/4,Arch/Right,Spinner/Spoke/4" layout="minimalGrid" GridSize="400"/>
        </model>
        <model name="Arch/Right" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1"/>
    </models>)");
    REQUIRE(read.size() == 2);
    const std::string spinner = read[0]->GetName();
    REQUIRE(spinner != "Spinner");
    REQUIRE(read[1]->GetName() == "ArchRight");
    REQUIRE(read[0]->GetSubModel("Spoke4") != nullptr);
    CHECK(show.ui.prompts == 1);
    CHECK(Members(show.AllModels, "Spokes") == std::vector<std::string>{ "OldSpinner/Spoke 1", spinner + "/Spoke4", "ArchRight" });
    CHECK(show.AllModels.GetModel(spinner + "/Spoke4") == read[0]->GetSubModel("Spoke4"));
    // nothing is left over for the next import to add
    show.AllModels.RemapImportedReferences();
    CHECK(Members(show.AllModels, "Spokes").size() == 3);
}

TEST_CASE("A group naming the imported model finds it, not an associated model that took its number", "[import][names]") {
    ShowWithUi show;
    show.Existing(R"(<model name="Arch 1" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1"/>)");
    Model* m = show.Import(R"(<model name="Arch 1" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1">
        <modelGroup name="G" models="EXPORTEDMODEL" layout="minimalGrid" GridSize="400"/>
        <associatedmodels>
            <model name="Arch 2" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1"/>
        </associatedmodels>
    </model>)");
    Model* associated = show.AllModels.GetModel("Arch 2");
    REQUIRE(associated != nullptr);
    CHECK(associated != m);
    CHECK(m->GetName() != "Arch 1");
    CHECK(m->GetName() != "Arch 2");
    CHECK(Members(show.AllModels, "G") == std::vector<std::string>{ m->GetName() });
}

TEST_CASE("A file's group never merges into a model of the same name", "[import][names]") {
    ShowWithUi show;
    show.Existing(R"(<model name="Arches" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1"/>)");
    SECTION("under the cleaned name") {
        show.AllModels.ClearImportRecord();
        show.Import(R"(<custommodel name="NewArch" CustomWidth="2" CustomHeight="1" CustomModel="1,2">
            <modelGroup name="Arches:" models="EXPORTEDMODEL" layout="minimalGrid" GridSize="400"/>
        </custommodel>)");
        CHECK(show.ui.prompts == 0);
        CHECK(Has(ChangesSeen(show.AllModels), "Group:Arches:>Arches-2"));
        CHECK(Members(show.AllModels, "Arches-2") == std::vector<std::string>{ "NewArch" });
    }
    SECTION("under the file's own name") {
        show.Import(R"(<custommodel name="NewArch" CustomWidth="2" CustomHeight="1" CustomModel="1,2">
            <modelGroup name="Arches" models="EXPORTEDMODEL" layout="minimalGrid" GridSize="400"/>
        </custommodel>)");
        CHECK(show.ui.prompts == 0);
        CHECK(Members(show.AllModels, "Arches_1") == std::vector<std::string>{ "NewArch" });
    }
    Model* arches = show.AllModels.GetModel("Arches");
    REQUIRE(arches != nullptr);
    CHECK(arches->GetDisplayAs() != DisplayAsType::ModelGroup);
}

TEST_CASE("A model with no name in the file gets one, and empty references stay empty", "[import][names]") {
    const char* xml = R"(<models>
        <model name="Arch/Left" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1"/>
        <model name="  " DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel=">Arch/Left:1"/>
        <model DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1"/>
    </models>)";
    auto check = [](MultiModelImport& f, const std::vector<Model*>& read) {
        REQUIRE(read.size() == 3);
        CHECK(read[0]->GetName() == "ArchLeft");
        CHECK(read[1]->GetName() == "Model");
        CHECK(read[2]->GetName() == "Model-2");
        CHECK(f.mm.GetModel("") == nullptr);
        for (Model* m : read) {
            CHECK(m->GetMotionParent().empty());
            CHECK(m->GetShadowModelFor().empty());
        }
        // a model that had no name still has its own references remapped
        CHECK(read[1]->GetModelStartChannel() == ">ArchLeft:1");
        CHECK(ChangesSeen(f.mm) == std::vector<std::string>{ "Model:Arch/Left>ArchLeft", "Model:>Model", "Model:>Model-2" });
    };
    SECTION("read all at once (desktop)") {
        MultiModelImport f;
        check(f, f.ImportAsDesktop(xml));
    }
    SECTION("added as read (iPad)") {
        MultiModelImport f;
        check(f, f.ImportAsIPad(xml));
    }
}

TEST_CASE("A merge puts a member naming a later model of the file at that model, not at a submodel of the renamed one", "[import][names]") {
    ShowWithUi show;
    show.Existing(kOldSpinner);
    show.Existing(R"(<model name="Arch" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1"/>)");
    show.Existing(R"(<modelGroup name="Spokes" models="OldSpinner/Spoke 1" layout="minimalGrid" GridSize="400"/>)");
    auto read = show.ImportAll(R"(<models>
        <model name="Arch" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1">
            <subModel name="Spoke 1" layout="horizontal" type="ranges" line0="1"/>
            <modelGroup name="Spokes" models="Arch/Right,Arch/Spoke 1" layout="minimalGrid" GridSize="400"/>
            <modelGroup name="NewG" models="Arch/Right,Arch/Spoke 1" layout="minimalGrid" GridSize="400"/>
        </model>
        <model name="Arch/Right" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1"/>
    </models>)");
    REQUIRE(read.size() == 2);
    const std::string arch = read[0]->GetName();
    REQUIRE(arch != "Arch");
    REQUIRE(read[1]->GetName() == "ArchRight");
    CHECK(show.ui.prompts == 1);
    const std::vector<std::string> expected{ "ArchRight", arch + "/Spoke 1" };
    CHECK(Members(show.AllModels, "NewG") == expected);
    CHECK(Members(show.AllModels, "Spokes") == std::vector<std::string>{ "OldSpinner/Spoke 1", "ArchRight", arch + "/Spoke 1" });
    CHECK(show.AllModels.GetModel(arch + "/Spoke 1") == read[0]->GetSubModel("Spoke 1"));
    CHECK(show.AllModels.GetModel(arch + "/Right") == nullptr);
}

TEST_CASE("Models the file gives the same name, or none, get a name each", "[import][names]") {
    SECTION("no name") {
        const char* xml = R"(<models>
            <model name="Arch/Left" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1"/>
            <model DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel=">Arch/Left:1"/>
            <model DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel=">Arch/Left:2"/>
        </models>)";
        auto check = [](MultiModelImport& f, const std::vector<Model*>& read) {
            REQUIRE(read.size() == 3);
            CHECK(read[1]->GetName() == "Model");
            CHECK(read[2]->GetName() == "Model-2");
            CHECK(read[1]->GetModelStartChannel() == ">ArchLeft:1");
            CHECK(read[2]->GetModelStartChannel() == ">ArchLeft:2");
            CHECK(ChangesSeen(f.mm) == std::vector<std::string>{ "Model:Arch/Left>ArchLeft", "Model:>Model", "Model:>Model-2" });
        };
        SECTION("read all at once (desktop)") {
            MultiModelImport f;
            check(f, f.ImportAsDesktop(xml));
        }
        SECTION("added as read (iPad)") {
            MultiModelImport f;
            check(f, f.ImportAsIPad(xml));
        }
    }
    SECTION("the same name") {
        const char* xml = R"(<models>
            <model name="Arch/Left" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1">
                <subModel name="Spoke1" layout="horizontal" type="ranges" line0="1"/>
                <subModel name="Spoke/1" layout="horizontal" type="ranges" line0="2"/>
                <modelGroup name="Spokes" models="Arch/Left/Spoke/1" layout="minimalGrid" GridSize="400"/>
            </model>
            <model name="Arch/Left" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1">
                <subModel name="Spoke/1" layout="horizontal" type="ranges" line0="3"/>
            </model>
            <model name="Arch/Right" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel=">Arch/Left:1"/>
        </models>)";
        auto check = [](MultiModelImport& f, const std::vector<Model*>& read) {
            REQUIRE(read.size() == 3);
            CHECK(read[0]->GetName() == "ArchLeft");
            CHECK(read[1]->GetName() == "ArchLeft-2");
            // a reference finds the first model of the name, as before the names were cleaned
            CHECK(read[2]->GetModelStartChannel() == ">ArchLeft:1");
            CHECK(Members(f.mm, "Spokes") == std::vector<std::string>{ "ArchLeft/Spoke1-2" });
            CHECK(f.mm.GetModel("ArchLeft/Spoke1-2") == read[0]->GetSubModel("Spoke1-2"));
            CHECK(Has(ChangesSeen(f.mm), "Model:Arch/Left>ArchLeft"));
            CHECK(Has(ChangesSeen(f.mm), "Model:Arch/Left>ArchLeft-2"));
            CHECK(Has(ChangesSeen(f.mm), "Model:Arch/Right>ArchRight"));
            CHECK(f.mm.GetModel("ArchLeft-2/Spoke1") == read[1]->GetSubModel("Spoke1"));
        };
        SECTION("read all at once (desktop)") {
            MultiModelImport f;
            check(f, f.ImportAsDesktop(xml));
        }
        SECTION("added as read (iPad)") {
            MultiModelImport f;
            check(f, f.ImportAsIPad(xml));
        }
    }
}

TEST_CASE("An associated model read twice by the import keeps one name", "[import][names]") {
    for (const std::string& name : { std::string(), std::string("Arch/Left") }) {
        CAPTURE(name);
        ImportFixture f;
        f.mm.ClearImportRecord();
        const std::string nameAttr = name.empty() ? "" : "name=\"" + name + "\" ";
        Model* m = f.Import(R"(<model name="Arch" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1">
            <associatedmodels>
                <model )" + nameAttr + R"(DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1"/>
            </associatedmodels>
        </model>)");
        const std::string given = name.empty() ? "Model" : "ArchLeft";
        CHECK(m->GetName() == "Arch");
        CHECK(f.mm.GetModel(given) != nullptr);
        CHECK(f.mm.GetModel(given + "-2") == nullptr);
        CHECK(ChangesSeen(f.mm) == std::vector<std::string>{ "Model:" + name + ">" + given });
    }
}

TEST_CASE("A group two models of the file list holds each member once", "[import][names]") {
    // The exporter writes a chosen group into every exported model's node.
    enum class Order { Desktop, IPad };
    auto import = [](ShowWithUi& show, Order order, const std::string& xml) {
        return order == Order::Desktop ? show.ImportAll(xml) : show.ImportAllAsIPad(xml);
    };
    const Order order = GENERATE(Order::Desktop, Order::IPad);
    CAPTURE(order == Order::Desktop ? "desktop" : "iPad");
    SECTION("names the import cleans") {
        ShowWithUi show;
        auto read = import(show, order, R"(<models>
            <model name="Arch/Left" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1">
                <subModel name="Spoke/1" layout="horizontal" type="ranges" line0="1"/>
                <modelGroup name="G" models="Arch/Left/Spoke/1,Arch/Right" layout="minimalGrid" GridSize="400"/>
            </model>
            <model name="Arch/Right" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1">
                <modelGroup name="G" models="Arch/Left/Spoke/1,Arch/Right" layout="minimalGrid" GridSize="400"/>
            </model>
        </models>)");
        REQUIRE(read.size() == 2);
        REQUIRE(read[0]->GetName() == "ArchLeft");
        REQUIRE(read[1]->GetName() == "ArchRight");
        CHECK(show.ui.prompts == 1);
        CHECK(Members(show.AllModels, "G") == std::vector<std::string>{ "ArchLeft/Spoke1", "ArchRight" });
        CHECK(show.AllModels.GetModel("G_1") == nullptr);
    }
    SECTION("clean names imported again") {
        ShowWithUi show;
        show.Existing(R"(<model name="A" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1">
            <subModel name="S" layout="horizontal" type="ranges" line0="1"/>
        </model>)");
        show.Existing(R"(<model name="B" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1"/>)");
        auto read = import(show, order, R"(<models>
            <model name="A" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1">
                <subModel name="S" layout="horizontal" type="ranges" line0="1"/>
                <modelGroup name="G" models="A/S,B" layout="minimalGrid" GridSize="400"/>
            </model>
            <model name="B" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1">
                <modelGroup name="G" models="A/S,B" layout="minimalGrid" GridSize="400"/>
            </model>
        </models>)");
        REQUIRE(read.size() == 2);
        const std::string a = read[0]->GetName();
        const std::string b = read[1]->GetName();
        REQUIRE(a != "A");
        REQUIRE(b != "B");
        CHECK(show.ui.prompts == 1);
        CHECK(Members(show.AllModels, "G") == std::vector<std::string>{ a + "/S", b });
        CHECK(show.AllModels.GetModel(a + "/S") == read[0]->GetSubModel("S"));
    }
    SECTION("a group the show already has") {
        ShowWithUi show;
        show.Existing(R"(<model name="Other" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1"/>)");
        show.Existing(R"(<modelGroup name="G" models="Other" layout="minimalGrid" GridSize="400"/>)");
        auto read = import(show, order, R"(<models>
            <model name="Arch/Left" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1">
                <subModel name="Spoke/1" layout="horizontal" type="ranges" line0="1"/>
                <modelGroup name="G" models="Arch/Left/Spoke/1,Arch/Right" layout="minimalGrid" GridSize="400"/>
            </model>
            <model name="Arch/Right" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1">
                <modelGroup name="G" models="Arch/Left/Spoke/1,Arch/Right" layout="minimalGrid" GridSize="400"/>
            </model>
        </models>)");
        REQUIRE(read.size() == 2);
        // each model of the file asks
        CHECK(show.ui.prompts == 2);
        CHECK(Members(show.AllModels, "G") == std::vector<std::string>{ "Other", "ArchLeft/Spoke1", "ArchRight" });
    }
    SECTION("the group lists a member twice") {
        ShowWithUi show;
        show.Existing(R"(<model name="B" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1"/>)");
        auto read = import(show, order, R"(<models>
            <model name="B" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1">
                <modelGroup name="G" models="B,B" layout="minimalGrid" GridSize="400"/>
            </model>
        </models>)");
        REQUIRE(read.size() == 1);
        const std::string b = read[0]->GetName();
        REQUIRE(b != "B");
        CHECK(Members(show.AllModels, "G") == std::vector<std::string>{ b });
    }
}

TEST_CASE("Group members written after a comma and a space find the names the import gave", "[import][names]") {
    SECTION("a new group") {
        ShowWithUi show;
        Model* m = show.Import(R"(<custommodel name="Arch:X" CustomWidth="2" CustomHeight="1" CustomModel="1,2">
            <subModel name="Spoke/4" layout="horizontal" type="ranges" line0="1"/>
            <modelGroup name="Arches" models="EXPORTEDMODEL, EXPORTEDMODEL/Spoke/4" layout="minimalGrid" GridSize="400"/>
        </custommodel>)");
        REQUIRE(m->GetName() == "ArchX");
        CHECK(Members(show.AllModels, "Arches") == std::vector<std::string>{ "ArchX", "ArchX/Spoke4" });
        CHECK(show.AllModels.GetModel("ArchX/Spoke4") == m->GetSubModel("Spoke4"));
    }
    SECTION("merged into a layout's group") {
        ShowWithUi show;
        show.Existing(kOldSpinner);
        show.Existing(R"(<modelGroup name="Spokes" models="OldSpinner/Spoke 1,OldSpinner/Spoke/4" layout="minimalGrid" GridSize="400"/>)");
        show.Import(R"(<custommodel name="NewSpinner" CustomWidth="2" CustomHeight="1" CustomModel="1,2">
            <subModel name="Spoke 1" layout="horizontal" type="ranges" line0="1"/>
            <subModel name="Spoke/4" layout="horizontal" type="ranges" line0="2"/>
            <modelGroup name="Spokes" models="EXPORTEDMODEL/Spoke 1, EXPORTEDMODEL/Spoke/4" layout="minimalGrid" GridSize="400"/>
        </custommodel>)");
        CHECK(Members(show.AllModels, "Spokes") == std::vector<std::string>{ "OldSpinner/Spoke 1", "OldSpinner/Spoke/4",
                                                                            "NewSpinner/Spoke 1", "NewSpinner/Spoke4" });
    }
    SECTION("merged, naming another model of the file") {
        ShowWithUi show;
        show.Existing(kOldSpinner);
        show.Existing(R"(<modelGroup name="Spokes" models="OldSpinner/Spoke 1" layout="minimalGrid" GridSize="400"/>)");
        auto read = show.ImportAll(R"(<models>
            <model name="Spinner" DisplayAs="Single Line" NumStrings="1" NodesPerString="3" StartChannel="1">
                <subModel name="Spoke/4" layout="horizontal" type="ranges" line0="2"/>
                <modelGroup name="Spokes" models="Spinner/Spoke/4, Arch/Right" layout="minimalGrid" GridSize="400"/>
            </model>
            <model name="Arch/Right" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1"/>
        </models>)");
        REQUIRE(read.size() == 2);
        REQUIRE(read[0]->GetName() == "Spinner");
        REQUIRE(read[1]->GetName() == "ArchRight");
        CHECK(Members(show.AllModels, "Spokes") == std::vector<std::string>{ "OldSpinner/Spoke 1", "Spinner/Spoke4", "ArchRight" });
    }
}

TEST_CASE("A group of the file listing another of its groups finds it under the name it got", "[import][names]") {
    ShowWithUi show;
    SECTION("cleaned") {
        show.Import(R"(<custommodel name="Arch" CustomWidth="2" CustomHeight="1" CustomModel="1,2">
            <modelGroup name="Arch/All" models="EXPORTEDMODEL" layout="minimalGrid" GridSize="400"/>
            <modelGroup name="Yard" models="Arch/All" layout="minimalGrid" GridSize="400"/>
        </custommodel>)");
        CHECK(Members(show.AllModels, "ArchAll") == std::vector<std::string>{ "Arch" });
        CHECK(Members(show.AllModels, "Yard") == std::vector<std::string>{ "ArchAll" });
    }
    SECTION("numbered past a show model of the same name") {
        show.Existing(R"(<model name="Arches" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1"/>)");
        show.Import(R"(<custommodel name="NewArch" CustomWidth="2" CustomHeight="1" CustomModel="1,2">
            <modelGroup name="Yard" models="Arches" layout="minimalGrid" GridSize="400"/>
            <modelGroup name="Arches" models="EXPORTEDMODEL" layout="minimalGrid" GridSize="400"/>
        </custommodel>)");
        CHECK(Members(show.AllModels, "Arches_1") == std::vector<std::string>{ "NewArch" });
        CHECK(Members(show.AllModels, "Yard") == std::vector<std::string>{ "Arches_1" });
    }
}

TEST_CASE("References find a model whose name in the file has spaces around it", "[import][names]") {
    const char* file = R"(<models>
        <model name="Arch " DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1"/>
        <model name="Partner" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel=">Arch:1" MotionParent="Arch"/>
    </models>)";
    ShowWithUi show;
    show.Existing(R"(<model name="Arch" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1"/>)");
    std::vector<Model*> read;
    SECTION("read all at once (desktop)") {
        read = show.ImportAll(file);
    }
    SECTION("added as read (iPad)") {
        read = show.ImportAllAsIPad(file);
    }
    REQUIRE(read.size() == 2);
    REQUIRE(read[0]->GetName() != "Arch");
    CHECK(read[1]->GetModelStartChannel() == ">" + read[0]->GetName() + ":1");
    CHECK(read[1]->GetMotionParent() == read[0]->GetName());
}

TEST_CASE("A file's group named by a layout group's alias merges into that group", "[import][groups]") {
    ShowWithUi show;
    show.Existing(kOldSpinner);
    Model* spokes = show.Existing(R"(<modelGroup name="Spokes" models="OldSpinner/Spoke 1" layout="minimalGrid" GridSize="400"/>)");
    SECTION("the file uses the alias") {
        REQUIRE(spokes->AddAlias("All Spokes"));
        show.Import(R"(<custommodel name="NewSpinner" CustomWidth="2" CustomHeight="1" CustomModel="1,2">
            <subModel name="Spoke 1" layout="horizontal" type="ranges" line0="1"/>
            <modelGroup name="All Spokes" models="EXPORTEDMODEL/Spoke 1" layout="minimalGrid" GridSize="400"/>
        </custommodel>)");
        CHECK(show.AllModels.GetModel("All Spokes") == nullptr);
        CHECK(show.ui.prompts == 0);
        CHECK(Members(show.AllModels, "Spokes") == std::vector<std::string>{ "OldSpinner/Spoke 1", "NewSpinner/Spoke 1" });
    }
    SECTION("the file uses a group's own name, which another group has as an alias") {
        Model* other = show.Existing(R"(<modelGroup name="Other" models="OldSpinner/Spoke/4" layout="minimalGrid" GridSize="400"/>)");
        REQUIRE(other->AddAlias("Spokes"));
        show.Import(R"(<custommodel name="NewSpinner" CustomWidth="2" CustomHeight="1" CustomModel="1,2">
            <subModel name="Spoke 1" layout="horizontal" type="ranges" line0="1"/>
            <modelGroup name="Spokes" models="EXPORTEDMODEL/Spoke 1" layout="minimalGrid" GridSize="400"/>
        </custommodel>)");
        CHECK(Members(show.AllModels, "Spokes") == std::vector<std::string>{ "OldSpinner/Spoke 1", "NewSpinner/Spoke 1" });
        CHECK(Members(show.AllModels, "Other") == std::vector<std::string>{ "OldSpinner/Spoke/4" });
    }
}

TEST_CASE("A shadow model's group is made once", "[import][groups]") {
    ImportFixture f;
    f.mm.ClearImportRecord();
    f.Import(R"(<model name="Arch" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1">
        <shadowmodels>
            <model name="Shadow" DisplayAs="Single Line" NumStrings="1" NodesPerString="5" StartChannel="1">
                <modelGroup name="Shadows" models="EXPORTEDMODEL" layout="minimalGrid" GridSize="400"/>
            </model>
        </shadowmodels>
    </model>)");
    f.mm.RemapImportedReferences();
    CHECK(Members(f.mm, "Shadows") == std::vector<std::string>{ "Shadow" });
    CHECK(f.mm.GetModel("Shadows_1") == nullptr);
}
