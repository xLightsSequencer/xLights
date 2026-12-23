#include "test_seq_automation_common.h"

// addRows, removeRows, moveRow and setRowVisible.

using namespace seqauto_test;

namespace {

std::vector<std::string> Order(AutoFixture& f) {
    std::vector<std::string> out;
    for (size_t i = 0; i < f.se.GetElementCount(MASTER_VIEW); ++i) {
        out.push_back(f.se.GetElement(i, MASTER_VIEW)->GetName());
    }
    return out;
}

using Names = std::vector<std::string>;

} // namespace

TEST_CASE("Rows: addRows appends a group, reports present rows, one undo step", "[automation][rows]") {
    AutoFixture f;
    const std::string before = f.Describe();
    auto r = f.Run("addRows", { { "models", { "All", "Grid" } } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["added"] == json::array({ "All" }));
    REQUIRE(r.body["alreadyPresent"] == json::array({ "Grid" }));
    REQUIRE(r.body["undo"] == "Add Rows");
    REQUIRE(f.host.lastRowsChanged);
    REQUIRE(Order(f) == Names{ "Grid", "Line", "All" });
    REQUIRE(f.se.GetElement("All")->GetEffectLayerCount() == 1);

    f.Undo().UndoLastStep();
    REQUIRE(f.Describe() == before);
    REQUIRE(Order(f) == Names{ "Grid", "Line" });
}

TEST_CASE("Rows: addRows position", "[automation][rows]") {
    AutoFixture f;
    f.AddTimingRow("Beats");
    REQUIRE(f.Run("removeRows", { { "rows", { "Line" } } }).code == 200);
    REQUIRE(f.Run("addRows", { { "models", { "All", "Line" } }, { "index", 0 } }).code == 200);
    REQUIRE(Order(f) == Names{ "Beats", "All", "Line", "Grid" });
    REQUIRE(f.Run("removeRows", { { "rows", { "All" } } }).code == 200);
    REQUIRE(f.Run("addRows", { { "model", "All" }, { "after", "Line" } }).code == 200);
    REQUIRE(Order(f) == Names{ "Beats", "Line", "All", "Grid" });
    REQUIRE(f.Run("removeRows", { { "rows", { "All" } } }).code == 200);
    REQUIRE(f.Run("addRows", { { "model", "All" }, { "before", "Line" } }).code == 200);
    REQUIRE(Order(f) == Names{ "Beats", "All", "Line", "Grid" });
}

TEST_CASE("Rows: addRows argument errors leave nothing behind", "[automation][rows]") {
    AutoFixture f;
    f.AddTimingRow("Beats");
    const std::string before = f.Describe();
    auto u = f.Undoable();
    f.RequireNoChange(f.Run("addRows"), before, u);
    f.RequireNoChange(f.Run("addRows", { { "models", { "All", "Nope" } } }), before, u);
    f.RequireNoChange(f.Run("addRows", { { "models", { "Grid/Top" } } }), before, u);
    f.RequireNoChange(f.Run("addRows", { { "models", { "Beats" } } }), before, u);
    f.RequireNoChange(f.Run("addRows", { { "models", { "All" } }, { "after", "Nope" } }), before, u);
    f.RequireNoChange(f.Run("addRows", { { "models", { "All" } }, { "after", "Beats" } }), before, u);
    f.RequireNoChange(f.Run("addRows", { { "models", { "All" } }, { "index", 9 } }), before, u);
    f.RequireNoChange(f.Run("addRows", { { "models", { "All" } }, { "index", 0 }, { "after", "Grid" } }), before, u);
    REQUIRE(f.Run("addRows", { { "models", { "Nope" } } }).code == 404);
}

TEST_CASE("Rows: removeRows with effects, undo restores rows and effects", "[automation][rows]") {
    AutoFixture f;
    Effect* a = f.Seed("Grid", 0, "On", 1000, 2000);
    f.Seed("Grid", 1, "Bars", 0, 500);
    f.Seed("Line", 0, "On", 0, 100);
    const std::string uid = Uid(a);
    const std::string before = f.Describe();

    auto r = f.Run("removeRows", { { "rows", { "Grid" } } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["removed"] == json::array({ "Grid" }));
    REQUIRE(r.body["effectsRemoved"] == 2);
    REQUIRE(r.body["undo"] == "Remove Rows");
    REQUIRE(f.se.GetElement("Grid") == nullptr);
    REQUIRE(Order(f) == Names{ "Line" });
    REQUIRE(f.Run("getEffect", { { "uid", uid } }).code == 404);

    REQUIRE(f.Undo().CanUndo());
    f.Undo().UndoLastStep();
    REQUIRE(f.Describe() == before);
    REQUIRE(Order(f) == Names{ "Grid", "Line" });
    REQUIRE(f.Run("getEffect", { { "uid", uid } }).code == 200);
    REQUIRE(f.se.GetElement("Grid")->GetEffectLayerCount() == 2);
}

TEST_CASE("Rows: removeRows keeps named views, so undo and refusals leave them whole", "[automation][rows]") {
    AutoFixture f;
    SequenceView* view = f.se.GetViewsManager()->AddView("Front");
    REQUIRE(view != nullptr);
    view->AddModel(std::string("Grid"));
    view->AddModel(std::string("Line"));
    const std::string models = view->GetModelsString();

    REQUIRE(f.Run("removeRows", { { "rows", { "Grid" } } }).code == 200);
    CHECK(view->GetModelsString() == models);
    f.Undo().UndoLastStep();
    CHECK(view->GetModelsString() == models);

    // A later row holds a locked effect: the whole command rolls back.
    Effect* locked = f.Seed("Line", 0, "On", 0, 100);
    locked->SetLocked(true);
    auto r = f.Run("removeRows", { { "rows", { "Grid", "Line" } } });
    INFO(r.body.dump());
    REQUIRE(r.code >= 400);
    CHECK(f.se.GetElement("Grid") != nullptr);
    CHECK(view->GetModelsString() == models);
}

TEST_CASE("Rows: removeRows several rows is one undo step", "[automation][rows]") {
    AutoFixture f;
    f.Seed("Grid", 0, "On", 0, 100);
    const std::string before = f.Describe();
    auto r = f.Run("removeRows", { { "rows", { "Grid", "Line" } } });
    REQUIRE(r.code == 200);
    REQUIRE(Order(f).empty());
    f.Undo().UndoLastStep();
    REQUIRE(f.Describe() == before);
}

TEST_CASE("Rows: removeRows refusals", "[automation][rows]") {
    AutoFixture f;
    f.AddTimingRow("Beats");
    Effect* e = f.Seed("Line", 0, "On", 0, 100);
    const std::string before = f.Describe();
    auto u = f.Undoable();
    f.RequireNoChange(f.Run("removeRows"), before, u);
    REQUIRE(f.Run("removeRows", { { "rows", { "Nope" } } }).code == 404);
    f.RequireNoChange(f.Run("removeRows", { { "rows", { "Beats" } } }), before, u);
    f.RequireNoChange(f.Run("removeRows", { { "rows", { "Grid/Top" } } }), before, u);
    // the second row is refused, so the first removal is rolled back too
    {
        SeqMutationGuard::Scope setup;
        e->SetLocked(true);
    }
    const std::string locked = f.Describe();
    f.RequireNoChange(f.Run("removeRows", { { "rows", { "Grid", "Line" } } }), locked, u);
    REQUIRE(f.se.GetElement("Grid") != nullptr);
}

TEST_CASE("Rows: moveRow before, after and index", "[automation][rows]") {
    AutoFixture f;
    f.AddTimingRow("Beats");
    f.AddModelRow("Extra");
    REQUIRE(Order(f) == Names{ "Beats", "Grid", "Line", "Extra" });
    const std::string before = f.Describe();

    auto r = f.Run("moveRow", { { "row", "Extra" }, { "before", "Grid" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["moved"] == true);
    REQUIRE(r.body["undo"] == "Move Row");
    REQUIRE(Order(f) == Names{ "Beats", "Extra", "Grid", "Line" });
    f.Undo().UndoLastStep();
    REQUIRE(f.Describe() == before);

    REQUIRE(f.Run("moveRow", { { "row", "Grid" }, { "after", "Extra" } }).code == 200);
    REQUIRE(Order(f) == Names{ "Beats", "Line", "Extra", "Grid" });
    REQUIRE(f.Run("moveRow", { { "row", "Grid" }, { "index", 0 } }).code == 200);
    REQUIRE(Order(f) == Names{ "Beats", "Grid", "Line", "Extra" });
    REQUIRE(f.Run("moveRow", { { "row", "Grid" }, { "index", 2 } }).code == 200);
    REQUIRE(Order(f) == Names{ "Beats", "Line", "Extra", "Grid" });
    auto same = f.Run("moveRow", { { "row", "Grid" }, { "after", "Extra" } });
    REQUIRE(same.code == 200);
    REQUIRE(same.body["moved"] == false);
    REQUIRE(same.body["order"] == json::array({ "Line", "Extra", "Grid" }));
}

TEST_CASE("Rows: moveRow argument errors", "[automation][rows]") {
    AutoFixture f;
    f.AddTimingRow("Beats");
    const std::string before = f.Describe();
    auto u = f.Undoable();
    f.RequireNoChange(f.Run("moveRow"), before, u);
    f.RequireNoChange(f.Run("moveRow", { { "row", "Grid" } }), before, u);
    f.RequireNoChange(f.Run("moveRow", { { "row", "Nope" }, { "index", 0 } }), before, u);
    f.RequireNoChange(f.Run("moveRow", { { "row", "Grid" }, { "before", "Nope" } }), before, u);
    f.RequireNoChange(f.Run("moveRow", { { "row", "Grid" }, { "before", "Beats" } }), before, u);
    f.RequireNoChange(f.Run("moveRow", { { "row", "Beats" }, { "index", 0 } }), before, u);
    f.RequireNoChange(f.Run("moveRow", { { "row", "Grid/Top" }, { "index", 0 } }), before, u);
    f.RequireNoChange(f.Run("moveRow", { { "row", "Grid" }, { "index", 5 } }), before, u);
    f.RequireNoChange(f.Run("moveRow", { { "row", "Grid" }, { "index", 0 }, { "before", "Line" } }), before, u);
}

TEST_CASE("Rows: setRowVisible hides and shows, keeps effects", "[automation][rows]") {
    AutoFixture f;
    f.AddTimingRow("Beats");
    f.Seed("Grid", 0, "On", 0, 100);
    auto u = f.Undoable();
    auto r = f.Run("setRowVisible", { { "rows", { "Grid", "Beats" } }, { "visible", false } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["changed"] == json::array({ "Grid", "Beats" }));
    REQUIRE_FALSE(f.se.GetElement("Grid")->GetVisible());
    REQUIRE_FALSE(f.se.GetElement("Beats")->GetVisible());
    REQUIRE(f.se.GetElement("Grid")->GetEffectCount() == 1);
    REQUIRE(f.Undoable() == u);

    auto again = f.Run("setRowVisible", { { "row", "Grid" }, { "visible", false } });
    REQUIRE(again.body["changed"].empty());
    REQUIRE(f.Run("setRowVisible", { { "row", "Grid" }, { "visible", true } }).code == 200);
    REQUIRE(f.se.GetElement("Grid")->GetVisible());

    REQUIRE(f.Run("setRowVisible", { { "row", "Grid" } }).code == 400);
    REQUIRE(f.Run("setRowVisible", { { "visible", true } }).code == 400);
    REQUIRE(f.Run("setRowVisible", { { "row", "Nope" }, { "visible", true } }).code == 404);
    REQUIRE(f.Run("setRowVisible", { { "row", "Grid/Top" }, { "visible", true } }).code == 409);
}

TEST_CASE("Rows: row commands are structural edits, refused on a collab client", "[automation][rows]") {
    AutoFixture f;
    f.host.collabClient = true;
    REQUIRE(f.Run("addRows", { { "model", "All" } }).code >= 400);
    REQUIRE(f.Run("removeRows", { { "row", "Grid" } }).code >= 400);
    REQUIRE(f.Run("moveRow", { { "row", "Grid" }, { "index", 1 } }).code >= 400);
    REQUIRE(Order(f) == Names{ "Grid", "Line" });
}
