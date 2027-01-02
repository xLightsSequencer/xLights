#include "test_seq_automation_common.h"

#include "models/Model.h"
#include "models/ModelGroup.h"
#include "models/ModelManager.h"
#include "models/SubModel.h"
#include "render/Element.h"
#include "utils/ModelEditorHelpers.h"

#include <list>
#include <map>
#include <pugixml.hpp>

// The submodel editor saves with one OK, which can delete submodels and give their names to others. Names can
// also change places. Whatever names a submodel has to follow all of that at once.

using namespace seqauto_test;

namespace {

using Names = std::vector<std::string>;

struct Part {
    std::string name;
    std::string line;
    ModelEditors::SubModelIdentity identity;
};

// What each submodel is known by: its nodes and where its effect starts.
const std::map<std::string, std::pair<std::string, int>> OWN{ { "Arm", { "1-2", 1000 } }, { "Leg", { "3-4", 3000 } }, { "Tail", { "5-6", 5000 } }, { "Hand", { "7-8", 7000 } }, { "Arm-1", { "9-10", 8000 } } };

struct Fixture : AutoFixture {
    std::vector<Part> window; // what the submodel editor shows
    Names opened;

    Fixture() {
        Grid()->RemoveAllSubModels();
        {
            SeqMutationGuard::Scope setup;
            Rows()->RemoveSubModel("Top");
        }
        GiveSubModels("Grid", { "Arm", "Leg", "Tail" });
        OpenWindow();
    }

    // Every submodel has nodes, an effect and an alias of its own.
    void GiveSubModels(const std::string& model, const Names& names) {
        Model* m = ctx.AllModels.GetModel(model);
        REQUIRE(m != nullptr);
        for (const auto& name : names) {
            auto* sm = new SubModel(m, name, false, true, "Default");
            m->AddSubmodel(sm);
            sm->AddDefaultBuffer(OWN.at(name).first);
            sm->AddAlias("first " + name);
        }
        ctx.AllModels.ResetModelGroups();
        for (const auto& name : names) AddRow(model, name);
    }
    void AddRow(const std::string& model, const std::string& name) {
        {
            SeqMutationGuard::Scope setup;
            Rows(model)->GetSubModel(name, true);
        }
        se.PopulateRowInformation();
        Seed(model + "/" + name, 0, "On", OWN.at(name).second, OWN.at(name).second + 500);
    }
    void AddOther(const Names& names) {
        REQUIRE(Run("addModel", { { "type", "Matrix" }, { "name", "Other" }, { "attributes", { { "NumStrings", "3" }, { "NodesPerString", "4" } } } }).code == 200);
        AddModelRow("Other");
        GiveSubModels("Other", names);
    }

    Model* Grid() { return ctx.AllModels.GetModel("Grid"); }
    ModelElement* Rows(const std::string& model = "Grid") {
        auto* me = dynamic_cast<ModelElement*>(se.GetElement(model));
        REQUIRE(me != nullptr);
        return me;
    }

    void ClearRow(const std::string& row, const std::string& model = "Grid") {
        SeqMutationGuard::Scope setup;
        Rows(model)->GetSubModel(row, false)->GetEffectLayer(0)->DeleteEffectByIndex(0);
        REQUIRE(StartTimes(row, model).empty());
    }

    // ---- the submodel editor ----
    void OpenWindow() {
        window.clear();
        opened.clear();
        for (const auto* m : Grid()->GetSubModels()) {
            window.push_back({ m->GetName(), dynamic_cast<const SubModel*>(m)->GetRange(0), { m->GetName(), {}, {} } });
            opened.push_back(m->GetName());
        }
    }
    void Delete(const std::string& name) {
        REQUIRE(std::erase_if(window, [&](const Part& p) { return p.name == name; }) == 1);
    }
    // OWN's nodes under this name, over the one that has it now if there is one
    void Import(const std::string& name) {
        Part part{ name, OWN.at(name).first, { {}, name, {} } };
        if (auto it = std::find_if(window.begin(), window.end(), [&](const Part& p) { return p.name == name; }); it != window.end()) {
            part.identity = it->identity;
            if (part.identity.addedAs.empty()) part.identity.addedAs = name;
            window.erase(it);
        }
        window.push_back(part);
    }
    // By position, as names can be the same for a moment.
    void SetName(size_t i, const std::string& name) { window.at(i).name = name; }

    void Ok() {
        Save("Grid");
        OpenWindow();
    }
    // Aliases saves first when the selected submodel is new or renamed, and the window stays open.
    void OpenAliases() { Save("Grid"); }
    void ExportTo(const std::string& model) { Save(model); }

    // The steps of SubModelsPanel::SaveSubModelInfoIntoThisModel
    void Save(const std::string& model) {
        Model* m = ctx.AllModels.GetModel(model);
        std::map<std::string, std::pair<std::list<std::string>, std::string>> current;
        Names names;
        for (const auto* sub : m->GetSubModels()) {
            names.push_back(sub->GetName());
            current[sub->GetName()] = { sub->GetAliases(), sub->GetObjectId() };
        }
        std::vector<ModelEditors::SubModelEntry> entries;
        for (const auto& p : window) entries.push_back({ p.name, p.identity });
        const auto save = ModelEditors::PlanSubModelSave(model, entries, names, opened);
        m->RemoveAllSubModels();
        for (size_t i = 0; i < window.size(); ++i) {
            auto* sm = new SubModel(m, window[i].name, false, true, "Default");
            const std::string& match = save.standsFor[i];
            if (!match.empty()) sm->SetObjectId(current[match].second);
            m->AddSubmodel(sm);
            sm->AddDefaultBuffer(window[i].line);
            if (match.empty()) continue;
            for (const auto& alias : current[match].first) sm->AddAlias(alias);
        }
        ctx.AllModels.ResetModelGroups();
        ctx.AllModels.RenameSubModels(model, save.changes);
        ctx._sequenceViewManager.SubModelsRenamed(save.changes.FullNames(model));
        for (auto& p : window) p.identity.savedAs[model] = p.name;
        // xLightsFrame::EnsureSequenceElementsAreOrderedCorrectly: rows of submodels the model hasn't got go
        SeqMutationGuard::Scope rows;
        for (const auto& row : RowNames(model)) {
            if (m->GetSubModel(row) == nullptr) Rows(model)->RemoveSubModel(row);
        }
        se.PopulateRowInformation();
    }

    // ---- what came of it ----
    Names RowNames(const std::string& model = "Grid") {
        Names names;
        for (int i = 0; i < Rows(model)->GetSubModelCount(); ++i) names.push_back(Rows(model)->GetSubModel(i)->GetName());
        return names;
    }
    // The submodel that had this name at the start is called `now`, and what was its own is still its own.
    void CheckFollowed(const std::string& was, const std::string& now, const std::string& model = "Grid") {
        INFO(was << " of " << model << " is " << now << " now");
        const auto* sm = dynamic_cast<const SubModel*>(ctx.AllModels.GetModel(model)->GetSubModel(now));
        REQUIRE(sm != nullptr);
        CHECK(sm->GetRange(0) == OWN.at(was).first);
        CHECK(sm->IsAlias("first " + was));
        CHECK(sm->GetAliases().size() == 1);
        CHECK(StartTimes(now, model) == std::vector<int>{ OWN.at(was).second });
    }
    std::vector<int> StartTimes(const std::string& row, const std::string& model = "Grid") {
        const Names rows = RowNames(model);
        REQUIRE(std::count(rows.begin(), rows.end(), row) == 1);
        std::vector<int> times;
        for (int i = 0; i < Rows(model)->GetSubModelCount(); ++i) {
            const SubModelElement* s = Rows(model)->GetSubModel(i);
            if (s->GetName() != row) continue;
            for (size_t l = 0; l < s->GetEffectLayerCount(); ++l) {
                for (int k = 0; k < s->GetEffectLayer(l)->GetEffectCount(); ++k) times.push_back(s->GetEffectLayer(l)->GetEffect(k)->GetStartTimeMS());
            }
        }
        return times;
    }
    ModelGroup* Group(const std::string& name, const Names& members) {
        REQUIRE(Run("setGroup", { { "name", name }, { "create", true }, { "members", members } }).code == 200);
        return Group(name);
    }
    ModelGroup* Group(const std::string& name) {
        auto* g = dynamic_cast<ModelGroup*>(ctx.AllModels.GetModel(name));
        REQUIRE(g != nullptr);
        return g;
    }
    int View(const std::string& name, const std::string& models) {
        auto& vm = ctx._sequenceViewManager;
        vm.AddView(name)->SetModels(models);
        se.AddView(name);
        const int index = vm.GetViewIndex(name);
        se.PopulateView(models, index);
        return index;
    }
    // The submodel rows a view shows, with where their first effect starts.
    std::map<std::string, int> Shown(int view) {
        se.SetCurrentView(view);
        se.PopulateRowInformation();
        std::map<std::string, int> shown;
        for (int i = 0; i < se.GetRowInformationSize(); ++i) {
            const auto* row = se.GetRowInformation(i);
            if (row->element->GetType() != ElementType::ELEMENT_TYPE_SUBMODEL) continue;
            CHECK(shown.count(row->displayName) == 0);
            shown[row->displayName] = row->element->GetEffectLayer(0)->GetEffect(0)->GetStartTimeMS();
        }
        return shown;
    }
};

const std::string DUPLICATE_OF = "E_CHOICE_Duplicate_Model";

} // namespace

TEST_CASE("A submodel that gets the name of a deleted one keeps its effects", "[submodels][layout][renametogether]") {
    Fixture f;
    ModelGroup* arm = f.Group("Has Arm", { "Grid/Arm", "Line" });
    ModelGroup* leg = f.Group("Has Leg", { "Grid/Leg", "Line" });
    ModelGroup* both = f.Group("Has Both", { "Grid/Leg", "Grid/Arm", "Grid/Tail" });
    f.Delete("Leg");
    f.SetName(0, "Leg");
    f.Ok();

    f.CheckFollowed("Arm", "Leg");
    f.CheckFollowed("Tail", "Tail");
    CHECK(f.RowNames().size() == 2); // the effects of the deleted one are gone
    CHECK(arm->ModelNames() == Names{ "Grid/Leg", "Line" });
    CHECK(arm->Models() == std::vector<Model*>{ f.Grid()->GetSubModel("Leg"), f.ctx.AllModels.GetModel("Line") });
    // The deleted one is not in a group any more, and the renamed one does not take its place.
    CHECK(leg->ModelNames() == Names{ "Line" });
    CHECK(both->ModelNames() == Names{ "Grid/Leg", "Grid/Tail" });
}

TEST_CASE("Two submodels that change names keep their effects", "[submodels][layout][renametogether]") {
    Fixture f;
    ModelGroup* arm = f.Group("Has Arm", { "Grid/Arm", "Line" });
    ModelGroup* leg = f.Group("Has Leg", { "Grid/Leg" });
    ModelGroup* both = f.Group("Has Both", { "Grid/Arm", "Grid/Leg" });
    f.SetName(0, "Leg");
    f.SetName(1, "Arm");
    f.Ok();

    f.CheckFollowed("Arm", "Leg");
    f.CheckFollowed("Leg", "Arm");
    CHECK(arm->ModelNames() == Names{ "Grid/Leg", "Line" });
    CHECK(leg->ModelNames() == Names{ "Grid/Arm" });
    CHECK(both->ModelNames() == Names{ "Grid/Leg", "Grid/Arm" });

    // There is no undo in the window, but changing them back brings all back.
    f.SetName(0, "Arm");
    f.SetName(1, "Leg");
    f.Ok();
    f.CheckFollowed("Arm", "Arm");
    f.CheckFollowed("Leg", "Leg");
    CHECK(arm->ModelNames() == Names{ "Grid/Arm", "Line" });
    CHECK(leg->ModelNames() == Names{ "Grid/Leg" });
}

TEST_CASE("Three submodels that pass their names round keep their effects", "[submodels][layout][renametogether]") {
    Fixture f;
    ModelGroup* two = f.Group("Has Two", { "Grid/Arm", "Grid/Leg" });
    f.SetName(0, "Leg");
    f.SetName(1, "Tail");
    f.SetName(2, "Arm");
    f.Ok();
    f.CheckFollowed("Arm", "Leg");
    f.CheckFollowed("Leg", "Tail");
    f.CheckFollowed("Tail", "Arm");
    CHECK(two->ModelNames() == Names{ "Grid/Leg", "Grid/Tail" });
}

TEST_CASE("A submodel gets the name that another one gives up", "[submodels][layout][renametogether]") {
    Fixture f;
    ModelGroup* two = f.Group("Has Two", { "Grid/Arm", "Grid/Tail" });
    SECTION("listed before it") {
        f.SetName(0, "Leg");
        f.SetName(1, "Foot");
    }
    SECTION("listed after it") {
        std::swap(f.window[0], f.window[1]);
        f.SetName(1, "Leg");
        f.SetName(0, "Foot");
    }
    f.Ok();
    f.CheckFollowed("Arm", "Leg");
    f.CheckFollowed("Leg", "Foot");
    f.CheckFollowed("Tail", "Tail");
    CHECK(f.RowNames().size() == 3);
    CHECK(two->ModelNames() == Names{ "Grid/Leg", "Grid/Tail" });
}

TEST_CASE("A chain of names that ends at a deleted submodel", "[submodels][layout][renametogether]") {
    Fixture f;
    f.Delete("Tail");
    f.SetName(1, "Tail");
    f.SetName(0, "Leg");
    f.Ok();
    f.CheckFollowed("Arm", "Leg");
    f.CheckFollowed("Leg", "Tail");
    CHECK(f.RowNames().size() == 2);
}

TEST_CASE("Submodel names that differ only in upper and lower case are different names", "[submodels][layout][renametogether]") {
    Fixture f;
    ModelGroup* arm = f.Group("Has Arm", { "Grid/Arm" });
    f.SetName(0, "leg");
    SECTION("beside the other one") {
        f.Ok();
        f.CheckFollowed("Arm", "leg");
        f.CheckFollowed("Leg", "Leg");
        CHECK(arm->ModelNames() == Names{ "Grid/leg" });
    }
    SECTION("changing places with it") {
        f.Ok();
        f.SetName(0, "Leg");
        f.SetName(1, "leg");
        f.Ok();
        f.CheckFollowed("Arm", "Leg");
        f.CheckFollowed("Leg", "leg");
        CHECK(arm->ModelNames() == Names{ "Grid/Leg" });
    }
}

TEST_CASE("A deleted submodel does not leave its effects to the one that gets its name", "[submodels][layout][renametogether]") {
    Fixture f;
    SECTION("which has none") {
        f.ClearRow("Arm");
    }
    SECTION("which has no row") {
        SeqMutationGuard::Scope setup;
        f.Rows()->RemoveSubModel("Arm");
    }
    f.Delete("Leg");
    f.SetName(0, "Leg");
    f.Ok();
    SeqMutationGuard::Scope look;
    CHECK_FALSE(f.Rows()->GetSubModel("Leg", true)->HasEffects());
    CHECK_FALSE(f.Rows()->GetSubModel("Arm", true)->HasEffects());
}

TEST_CASE("Every view shows the effects with the renamed submodels", "[submodels][layout][renametogether]") {
    Fixture f;
    f.Rows()->ShowSubModels(true);
    const int one = f.View("One", "Grid,Line");
    const int two = f.View("Two", "Line,Grid");
    // Views list models, but nothing stops a file from naming a submodel
    f.ctx._sequenceViewManager.GetView("Two")->SetModels("Line,Grid,Grid/Arm,Grid/Tail");
    f.se.SetCurrentView(two);
    f.Delete("Tail");
    f.SetName(0, "Leg");
    f.SetName(1, "Arm");
    f.Ok();
    const std::map<std::string, int> expected{ { "Leg", 1000 }, { "Arm", 3000 } };
    CHECK(f.Shown(0) == expected);
    CHECK(f.Shown(one) == expected);
    CHECK(f.Shown(two) == expected);
    CHECK(f.ctx._sequenceViewManager.GetView("Two")->GetModelsString() == "Line,Grid,Grid/Leg,Grid/Tail");
}

TEST_CASE("Duplicate effects go on copying the same submodel", "[submodels][layout][renametogether]") {
    Fixture f;
    auto dup = [&](const std::string& row, int start, const std::string& source) {
        return f.Seed(row, 0, "Duplicate", start, start + 100, DUPLICATE_OF + "=" + source + ",E_SPINCTRL_Duplicate_Layer=1");
    };
    const Effect* arm = dup("Line", 0, "Grid/Arm");
    const Effect* leg = dup("Line", 200, "Grid/Leg");
    const Effect* tail = dup("Grid/Tail", 7000, "Grid/Tail");
    const Effect* model = dup("Line", 400, "Grid");
    SECTION("changing places") {
        f.SetName(0, "Leg");
        f.SetName(1, "Arm");
        f.Ok();
        CHECK(leg->GetSetting(DUPLICATE_OF) == "Grid/Arm");
    }
    SECTION("the name of a deleted one") {
        f.Delete("Leg");
        f.SetName(0, "Leg");
        f.Ok();
        CHECK(leg->GetSetting(DUPLICATE_OF) == ""); // Check Sequence reports it, as for any deleted one
    }
    CHECK(arm->GetSetting(DUPLICATE_OF) == "Grid/Leg");
    CHECK(tail->GetSetting(DUPLICATE_OF) == "Grid/Tail");
    CHECK(model->GetSetting(DUPLICATE_OF) == "Grid");
}

TEST_CASE("Start channels on a submodel follow its name", "[submodels][layout][renametogether]") {
    Fixture f;
    Model* line = f.ctx.AllModels.GetModel("Line");
    line->SetStartChannel("@Grid/Leg:1");
    f.ctx.AllModels.RecalcStartChannels();
    const auto channel = line->GetFirstChannel();
    REQUIRE(channel == f.Grid()->GetSubModel("Leg")->GetFirstChannel());
    REQUIRE(channel != f.Grid()->GetSubModel("Arm")->GetFirstChannel());
    f.SetName(0, "Leg");
    f.SetName(1, "Arm");
    f.Ok();
    CHECK(line->ModelStartChannel == "@Grid/Arm:1");
    f.ctx.AllModels.RecalcStartChannels();
    CHECK(line->GetFirstChannel() == channel);
}

TEST_CASE("Start channels of single strings follow the name of a submodel", "[submodels][layout][renametogether]") {
    Fixture f;
    f.AddOther({});
    Model* other = f.ctx.AllModels.GetModel("Other");
    other->SetHasIndividualStartChannels(true);
    other->ClearIndivStartChannels();
    for (const char* sc : { "@Grid/Arm:1", "@Grid/Leg:3", "100" }) other->AddIndivStartChannel(sc);
    f.SetName(0, "Leg");
    f.SetName(1, "Arm");
    f.Ok();
    CHECK(other->GetIndividualStartChannel(0) == "@Grid/Leg:1");
    CHECK(other->GetIndividualStartChannel(1) == "@Grid/Arm:3");
    CHECK(other->GetIndividualStartChannel(2) == "100");
}

// ---- the window stays open: Aliases, and Export SubModels to Other Models ----

TEST_CASE("Submodels exported to another model keep their effects there", "[submodels][layout][renametogether][submodelexport]") {
    Fixture f;
    f.AddOther({ "Arm", "Leg", "Tail" });
    ModelGroup* arm = f.Group("Has Arm", { "Other/Arm", "Line" });
    SECTION("a name that another one gives up") {
        f.SetName(0, "Leg");
        f.SetName(1, "Foot");
        SECTION("listed before it") {
        }
        SECTION("listed after it") {
            std::swap(f.window[0], f.window[1]);
        }
        f.ExportTo("Other");
        f.CheckFollowed("Leg", "Foot", "Other");
    }
    SECTION("the name of a deleted one") {
        f.Delete("Leg");
        f.SetName(0, "Leg");
        f.ExportTo("Other");
        CHECK(f.RowNames("Other").size() == 2);
    }
    SECTION("changing places") {
        f.SetName(0, "Leg");
        f.SetName(1, "Arm");
        f.ExportTo("Other");
        f.CheckFollowed("Leg", "Arm", "Other");
    }
    f.CheckFollowed("Arm", "Leg", "Other");
    f.CheckFollowed("Tail", "Tail", "Other");
    CHECK(arm->ModelNames() == Names{ "Other/Leg", "Line" });
    // The model of the window has not changed yet.
    f.CheckFollowed("Arm", "Arm");
    f.Ok();
    f.CheckFollowed("Arm", "Leg");
}

TEST_CASE("A second export starts from the names of the first one", "[submodels][layout][renametogether][submodelexport]") {
    Fixture f;
    f.AddOther({ "Arm", "Leg", "Tail" });
    f.SetName(0, "Leg");
    f.SetName(1, "Arm");
    f.ExportTo("Other");
    SECTION("nothing more changed") {
        f.ExportTo("Other");
        f.CheckFollowed("Arm", "Leg", "Other");
        f.CheckFollowed("Leg", "Arm", "Other");
    }
    SECTION("another name since") {
        f.SetName(0, "Hand");
        f.ExportTo("Other");
        f.CheckFollowed("Arm", "Hand", "Other");
        f.CheckFollowed("Leg", "Arm", "Other");
    }
    SECTION("deleted since, and its name given to another one") {
        f.Delete("Leg");
        f.SetName(0, "Leg");
        f.ExportTo("Other");
        f.CheckFollowed("Leg", "Leg", "Other");
        CHECK(f.RowNames("Other").size() == 2);
    }
}

TEST_CASE("An export after Aliases knows the names from before", "[submodels][layout][renametogether][submodelexport]") {
    Fixture f;
    f.AddOther({ "Arm", "Leg", "Tail" });
    ModelGroup* arm = f.Group("Has Arm", { "Other/Arm" });
    f.SetName(0, "Hand");
    f.OpenAliases();
    f.ExportTo("Other");
    f.CheckFollowed("Arm", "Hand", "Other");
    CHECK(arm->ModelNames() == Names{ "Other/Hand" });
    f.CheckFollowed("Arm", "Hand");
    f.SetName(1, "Arm");
    f.Ok();
    f.CheckFollowed("Arm", "Hand");
    f.CheckFollowed("Leg", "Arm");
}

TEST_CASE("An export to a model that has a submodel with the new name already", "[submodels][layout][renametogether][submodelexport]") {
    Fixture f;
    f.AddOther({ "Arm", "Hand" });
    std::vector<int> expected;
    SECTION("only that one has effects") {
        f.ClearRow("Arm", "Other");
        expected = { 7000 };
    }
    SECTION("only the renamed one has effects") {
        f.ClearRow("Hand", "Other");
        expected = { 1000 };
    }
    SECTION("both have effects") {
        expected = { 1000 };
    }
    f.SetName(0, "Hand");
    f.ExportTo("Other");
    CHECK(f.StartTimes("Hand", "Other") == expected);
    CHECK(f.RowNames("Other").size() <= 3); // Hand, Leg, Tail
}

TEST_CASE("An export to a model that only has a row and a group member with the old name", "[submodels][layout][renametogether][submodelexport]") {
    Fixture f;
    f.AddOther({ "Arm", "Leg" });
    ModelGroup* arm = f.Group("Has Arm", { "Other/Arm", "Line" });
    f.ctx.AllModels.GetModel("Other")->RemoveSubModel("Arm"); // as the iPad deletes one: the row stays
    f.SetName(0, "Hand");
    f.ExportTo("Other");
    CHECK(f.StartTimes("Hand", "Other") == std::vector<int>{ 1000 });
    CHECK(arm->ModelNames() == Names{ "Other/Hand", "Line" });
}

TEST_CASE("A submodel that is imported over a renamed one stands in for it", "[submodels][layout][renametogether]") {
    Fixture f;
    f.SetName(0, "Hand");
    f.window[0] = { "Hand", "9-10", f.window[0].identity };
    f.Ok();
    CHECK(f.StartTimes("Hand") == std::vector<int>{ 1000 });
    CHECK(f.Grid()->GetSubModel("Hand")->IsAlias("first Arm"));
}

TEST_CASE("Submodels that are deleted and imported again keep their effects under another name", "[submodels][layout][renametogether][submodelimport]") {
    Fixture f;
    ModelGroup* leg = f.Group("Has Leg", { "Grid/Leg", "Line" });
    SECTION("one") {
        f.Delete("Leg");
        f.Import("Leg");
        f.SetName(2, "Foot");
        SECTION("at once") {
        }
        SECTION("saved for Aliases in between") {
            f.OpenAliases();
        }
        SECTION("and another new one with its name") {
            f.window.push_back({ "Leg", "7-8", {} });
        }
        f.Ok();
        f.CheckFollowed("Arm", "Arm");
        f.CheckFollowed("Leg", "Foot");
        CHECK(leg->ModelNames() == Names{ "Grid/Foot", "Line" });
    }
    SECTION("all, and two change names") {
        for (const char* name : { "Arm", "Leg", "Tail" }) f.Delete(name);
        for (const char* name : { "Arm", "Leg", "Tail" }) f.Import(name);
        f.SetName(0, "Leg");
        f.SetName(1, "Arm");
        f.Ok();
        f.CheckFollowed("Arm", "Leg");
        f.CheckFollowed("Leg", "Arm");
        f.CheckFollowed("Tail", "Tail");
        CHECK(leg->ModelNames() == Names{ "Grid/Arm", "Line" });
    }
    SECTION("one, and it changes names with one that stayed") {
        f.Delete("Leg");
        f.Import("Leg");
        f.SetName(0, "Leg");
        f.SetName(2, "Arm");
        f.Ok();
        f.CheckFollowed("Arm", "Leg");
        f.CheckFollowed("Leg", "Arm");
        CHECK(leg->ModelNames() == Names{ "Grid/Arm", "Line" });
    }
    SECTION("over a new one with its name") {
        f.Delete("Leg");
        f.window.push_back({ "Leg", "7-8", {} });
        f.Import("Leg");
        f.SetName(2, "Foot");
        f.Ok();
        f.CheckFollowed("Leg", "Foot");
    }
    SECTION("twice") {
        f.Delete("Leg");
        f.Import("Leg");
        f.SetName(2, "Foot");
        f.Import("Leg");
        SECTION("in this order") {
        }
        SECTION("sorted since") {
            std::swap(f.window[2], f.window[3]);
        }
        f.Ok();
        f.CheckFollowed("Leg", "Foot");
        CHECK(leg->ModelNames() == Names{ "Grid/Foot", "Line" });
        CHECK(f.RowNames() == Names{ "Arm", "Foot", "Tail", "Leg" });
        CHECK(f.StartTimes("Leg").empty());
    }
}

TEST_CASE("A copy under the name of a deleted submodel stands for it", "[submodels][layout][renametogether][submodelimport]") {
    Fixture f;
    f.GiveSubModels("Grid", { "Arm-1" });
    f.OpenWindow();
    f.Delete("Arm-1");
    f.window.push_back({ "Arm-1", OWN.at("Arm-1").first, { {}, "Arm-1", {} } });
    f.SetName(3, "Foot");
    f.Ok();
    f.CheckFollowed("Arm", "Arm");
    f.CheckFollowed("Arm-1", "Foot");
}

TEST_CASE("An imported submodel keeps the effects in a model it is exported to", "[submodels][layout][renametogether][submodelexport][submodelimport]") {
    Fixture f;
    f.AddOther({ "Arm", "Leg", "Tail", "Hand" });
    ModelGroup* leg = f.Group("Has Leg", { "Other/Leg", "Line" });
    f.Delete("Leg");
    SECTION("from the start") {
    }
    SECTION("deleted there and saved for Aliases first") {
        f.OpenAliases();
    }
    f.Import("Leg");
    f.SetName(2, "Foot");
    SECTION("imported and renamed, then saved for Aliases") {
        f.OpenAliases();
    }
    SECTION("a submodel that only the other model has") {
        f.Import("Hand");
        f.SetName(3, "Wrist");
        f.ExportTo("Other");
        f.CheckFollowed("Hand", "Wrist", "Other");
    }
    f.ExportTo("Other");
    f.ExportTo("Other");
    f.CheckFollowed("Arm", "Arm", "Other");
    f.CheckFollowed("Leg", "Foot", "Other");
    CHECK(leg->ModelNames() == Names{ "Other/Foot", "Line" });
}

TEST_CASE("A new submodel does not get the effects that belonged to a name it only had for a moment", "[submodels][layout][renametogether]") {
    Fixture f;
    f.Delete("Leg");
    f.window.push_back({ "Leg", "3-4", {} }); // from Add, which names it itself
    f.SetName(2, "Foot");
    f.Ok();
    SeqMutationGuard::Scope look;
    CHECK_FALSE(f.Rows()->GetSubModel("Foot", true)->HasEffects());
}

// ---- as before ----

TEST_CASE("One renamed submodel, another order, a new and a deleted submodel", "[submodels][layout][renametogether]") {
    Fixture f;
    ModelGroup* group = f.Group("Has All", { "Grid/Arm", "Grid/Leg", "Grid/Tail" });
    SECTION("rename") {
        f.SetName(0, "Hand");
        f.Ok();
        f.CheckFollowed("Arm", "Hand");
        f.CheckFollowed("Leg", "Leg");
        CHECK(group->ModelNames() == Names{ "Grid/Hand", "Grid/Leg", "Grid/Tail" });
    }
    SECTION("order") {
        std::swap(f.window[0], f.window[2]);
        f.Ok();
        f.CheckFollowed("Arm", "Arm");
        f.CheckFollowed("Leg", "Leg");
        CHECK(group->ModelNames() == Names{ "Grid/Arm", "Grid/Leg", "Grid/Tail" });
    }
    SECTION("delete") {
        f.Delete("Leg");
        f.Ok();
        f.CheckFollowed("Arm", "Arm");
        CHECK(f.RowNames() == Names{ "Arm", "Tail" });
        // The group goes on naming it, for when it comes back.
        CHECK(group->ModelNames() == Names{ "Grid/Arm", "Grid/Leg", "Grid/Tail" });
    }
    SECTION("one with the name of a deleted one gets its effects") {
        f.Delete("Leg");
        SECTION("new") {
            f.window.push_back({ "Leg", "3-4", {} });
        }
        SECTION("imported") {
            f.Import("Leg");
        }
        f.Ok();
        f.CheckFollowed("Leg", "Leg");
        CHECK(group->ModelNames() == Names{ "Grid/Arm", "Grid/Leg", "Grid/Tail" });
    }
    SECTION("nothing") {
        const std::string before = f.host.LayoutText();
        f.Ok();
        CHECK(f.host.LayoutText() == before);
    }
}

TEST_CASE("A renamed submodel and a row that a submodel deleted earlier left", "[submodels][layout][renametogether]") {
    Fixture f;
    f.Seed("Grid/Tail", 0, "On", 6000, 7000);
    f.Grid()->RemoveSubModel("Tail"); // as the iPad deletes one: the row stays
    f.OpenWindow();
    SECTION("its own effects count") {
        f.SetName(0, "Tail");
        f.Ok();
        f.CheckFollowed("Arm", "Tail");
    }
    SECTION("without any it gets those of the row, to repair a sequence") {
        f.ClearRow("Arm");
        f.SetName(0, "Tail");
        f.Ok();
        CHECK(f.StartTimes("Tail") == std::vector<int>{ 5000, 6000 });
    }
    CHECK(f.RowNames().size() == 2);
}

// ---- layout changes that arrive from elsewhere: collaborators, layout undo, a merged file ----

TEST_CASE("Submodels renamed and deleted by one layout apply", "[submodels][layout][renametogether]") {
    Fixture f;
    f.Group("Has Arm", { "Grid/Arm" });
    const std::string before = f.host.LayoutText();
    pugi::xml_document doc;
    REQUIRE(doc.load_string(before.c_str()));
    pugi::xml_node grid = doc.select_node("//model[@name='Grid']").node();
    auto sub = [&](const char* name) { return grid.find_child_by_attribute("subModel", "name", name); };
    auto text = [&] {
        std::ostringstream os;
        doc.save(os, "", pugi::format_raw);
        return os.str();
    };
    auto apply = [&](const std::string& from, const std::string& to) {
        pugi::xml_document mine, result;
        REQUIRE(mine.load_string(from.c_str()));
        REQUIRE(result.load_string(to.c_str()));
        return ShowMergeApply::ApplyLayout(f.ctx, mine, result);
    };
    pugi::xml_node arm = sub("Arm");
    pugi::xml_node leg = sub("Leg");
    REQUIRE(arm);
    REQUIRE(leg);
    arm.attribute("name").set_value("Leg");
    SECTION("changing places, and back") {
        leg.attribute("name").set_value("Arm");
        auto changes = apply(before, text());
        f.CheckFollowed("Arm", "Leg");
        f.CheckFollowed("Leg", "Arm");
        CHECK(changes.removedWithEffects.empty());
        apply(text(), before);
        f.CheckFollowed("Arm", "Arm");
        f.CheckFollowed("Leg", "Leg");
    }
    SECTION("the name of a deleted one") {
        grid.remove_child(leg);
        auto changes = apply(before, text());
        f.CheckFollowed("Arm", "Leg");
        CHECK(changes.subModelsRenamed == std::vector<std::pair<std::string, std::string>>{ { "Grid/Arm", "Grid/Leg" } });
        CHECK(changes.removedWithEffects == Names{ "Grid/Leg" }); // the user is told
        apply(text(), before);
        f.CheckFollowed("Arm", "Arm");
        CHECK(f.Group("Has Arm")->ModelNames() == Names{ "Grid/Arm" });
    }
    SECTION("the name of a deleted one, when only that one had a row") {
        grid.remove_child(leg);
        {
            SeqMutationGuard::Scope setup;
            f.Rows()->RemoveSubModel("Arm");
        }
        auto changes = apply(before, text());
        CHECK(changes.subModelsRenamed.empty());
        CHECK(changes.removedWithEffects == Names{ "Grid/Leg" });
        REQUIRE(changes.Warnings().size() == 1);
        CHECK(changes.Warnings()[0].find("Grid/Leg") != std::string::npos);
        CHECK(f.RowNames() == Names{ "Tail", "Leg" }); // a row of its own, without effects
        CHECK(f.StartTimes("Leg").empty());
    }
}
