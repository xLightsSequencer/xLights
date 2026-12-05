#include "test_seq_automation_common.h"

#include "render/CommandExecutor.h"
#include "render/Element.h"
#include "render/SequenceElementCommands.h"
#include "render/UndoManager.h"

// Atomicity of automation edits: a failed or vetoed edit is never published to
// the executor's observers (the collaboration session among them), move never
// loses effects, row-limited sessions guard layout row deletes, fixed timing
// tracks are read-only, and mark counts are capped.

using namespace seqauto_test;

namespace {

struct CountingObserver : ICommandObserver {
    int applied = 0;
    void OnCommandApplied(const SequenceCommand&, const SequenceCommand&) override { ++applied; }
};

struct CountingRedirect : IUndoRedirect {
    int undos = 0;
    bool RedirectUndo() override { ++undos; return true; }
    bool RedirectRedo() override { return false; }
    bool RedirectCanUndo() override { return true; }
    bool RedirectCanRedo() override { return false; }
    std::string RedirectUndoString() override { return "x"; }
    std::string RedirectRedoString() override { return "x"; }
};

} // namespace

TEST_CASE("a failed edit is never published and rollback skips the redirect", "[automation][atomic]") {
    AutoFixture f;
    f.Seed("Grid", 0, "On", 1000, 2000);
    CountingObserver obs;
    CountingRedirect redirect;
    f.se.GetCommandExecutor().AddObserver(&obs);
    f.Undo().SetRedirect(&redirect);
    const std::string before = f.Describe();

    // Second op overlaps the seeded effect, so it fails after the first applied.
    json ops = json::array({ { { "op", "add" }, { "row", "Line" }, { "layer", 0 }, { "name", "On" }, { "start", 0 }, { "end", 1000 } },
                             { { "op", "add" }, { "row", "Grid" }, { "layer", 0 }, { "name", "On" }, { "start", 1500 }, { "end", 1800 } } });
    auto r = f.Run("editEffects", { { "ops", ops } });
    INFO(r.body.dump());
    REQUIRE(r.code >= 400);
    REQUIRE(f.Describe() == before);
    REQUIRE(obs.applied == 0);
    REQUIRE(redirect.undos == 0);

    // A good edit is published as before.
    auto ok = f.Run("editEffects", { { "ops", json::array({ ops[0] }) } });
    REQUIRE(ok.code == 200);
    REQUIRE(obs.applied > 0);
    REQUIRE(redirect.undos == 0);

    f.se.GetCommandExecutor().RemoveObserver(&obs);
    f.Undo().SetRedirect(nullptr);
}

TEST_CASE("fixed-interval timing tracks can't be edited", "[automation][atomic]") {
    AutoFixture f;
    TimingElement* t = f.AddTimingRow("Fixed", 1);
    {
        SeqMutationGuard::Scope setup;
        t->SetFixedTiming(500);
    }
    Effect* mark = f.Seed("Fixed", 0, "x", 0, 500);
    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();

    auto add = f.Run("editEffects", { { "ops", json::array({ { { "op", "add" }, { "row", "Fixed" }, { "layer", 0 }, { "name", "m" }, { "start", 500 }, { "end", 1000 } } }) } });
    f.RequireNoChange(add, before, undoBefore);
    REQUIRE(add.code == 409);
    auto upd = f.Run("editEffects", { { "ops", json::array({ { { "op", "move" }, { "uid", Uid(mark) }, { "start", 100 }, { "end", 600 } } }) } });
    f.RequireNoChange(upd, before, undoBefore);
    REQUIRE(upd.code == 409);
    auto clear = f.Run("clearTimeRange", { { "row", "Fixed" }, { "start", 0 }, { "end", 1000 }, { "includeTiming", true } });
    f.RequireNoChange(clear, before, undoBefore);
    REQUIRE(clear.code == 409);
    auto ins = f.Run("insertLayer", { { "row", "Fixed" } });
    f.RequireNoChange(ins, before, undoBefore);
    REQUIRE(ins.code == 409);
    auto del = f.Run("deleteLayer", { { "row", "Fixed" }, { "index", 0 }, { "ifNotEmpty", "delete" } });
    f.RequireNoChange(del, before, undoBefore);
    REQUIRE(del.code == 409);
}

TEST_CASE("timing marks are capped", "[automation][atomic]") {
    AutoFixture f;
    f.AddTimingRow("Bars", 1);
    json marks = json::array();
    for (int i = 0; i < 100001; ++i) marks.push_back({ { "start", i * 50 }, { "end", i * 50 + 50 }, { "label", "x" } });
    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    auto r = f.Run("setTimingMarks", { { "track", "Bars" }, { "marks", marks } });
    f.RequireNoChange(r, before, undoBefore);
    REQUIRE(r.code == 400);
    REQUIRE(r.body["msg"].get<std::string>().find("at most") != std::string::npos);
}

namespace {

struct SessionFixture : AutoFixture {
    SeqAutomationSessions table;
    SessionFixture() {
        host.sessions = &table;
        host.requireConsent = true;
    }
    std::string Approved(const json& rows, bool layout = false) {
        json args = { { "client", "Claude" }, { "purpose", "test" }, { "rows", rows }, { "layout", layout } };
        auto r = Run("requestEditSession", args);
        REQUIRE(r.code == 200);
        const std::string id = r.body["request"];
        REQUIRE(table.Approve(id, host.now));
        return Run("getEditSession", { { "request", id } }).body["session"];
    }
    json AddOn(const std::string& row, int start, int end) {
        return { { "op", "add" }, { "row", row }, { "layer", 0 }, { "name", "On" }, { "start", start }, { "end", end } };
    }
};

} // namespace

TEST_CASE("an unknown effect type is refused on submodel layers too", "[automation][atomic]") {
    AutoFixture f;
    auto* grid = dynamic_cast<ModelElement*>(f.se.GetElement("Grid"));
    REQUIRE(grid != nullptr);
    SubModelElement* sub = nullptr;
    {
        SeqMutationGuard::Scope setup;
        sub = grid->GetSubModel("Left", true);
        REQUIRE(sub != nullptr);
        if (sub->GetEffectLayerCount() == 0) sub->AddEffectLayer();
    }
    EffectLayer* layer = sub->GetEffectLayer(0);
    REQUIRE(layer != nullptr);
    CommandExecutor& exec = f.se.GetCommandExecutor();

    const auto undoBefore = f.History();
    CHECK(exec.AddEffect(layer, "NoSuchEffect", "", "", 0, 1000, 0, false) == nullptr);
    CHECK(layer->GetEffectCount() == 0);
    CHECK(f.History() == undoBefore);

    Effect* ok = exec.AddEffect(layer, "On", "", "", 0, 1000, 0, false);
    REQUIRE(ok != nullptr);
    CHECK_FALSE(exec.ModifyEffect(ok, std::string("NoSuchEffect"), SettingsChange{}, SettingsChange{}));
    CHECK(ok->GetEffectName() == "On");
}

namespace {
bool AddTrack(AutoFixture& f, const std::string& name) {
    ElementSnapshot snap;
    snap.timing = true;
    snap.name = name;
    snap.subType = "";
    snap.fixedTimingMS = 0;
    LayerSnapshot l;
    l.name = "Layer";
    snap.layers.push_back(l);
    const Element* last = f.se.GetElement("Line");
    return f.se.GetCommandExecutor().Execute(std::make_unique<AddElementCommand>(snap, last->GetUid())).Ok();
}
} // namespace

TEST_CASE("a rollback that cannot undo publishes the edit instead of hiding it", "[automation][atomic]") {
    AutoFixture f;
    CountingObserver obs;
    f.se.GetCommandExecutor().AddObserver(&obs);
    f.ctx.abortSucceeds = false;

    auto r = SeqAuto::RunEdit(f.host, "Add Track", true, [&]() -> SeqAutomationResult {
        REQUIRE(AddTrack(f, "Late"));
        return SeqAuto::Refused("vetoed");
    });
    INFO(r.body.dump());
    CHECK(r.code >= 400);
    CHECK(r.body["rollbackFailed"] == true);
    CHECK(r.body["msg"].get<std::string>().find("on the Undo stack") != std::string::npos);
    CHECK(f.se.GetElement("Late") != nullptr);
    CHECK(obs.applied > 0);

    // With the render stopping normally the same failure is undone and never published.
    f.ctx.abortSucceeds = true;
    f.Undo().UndoLastStepLocal();
    obs.applied = 0;
    auto r2 = SeqAuto::RunEdit(f.host, "Add Track", true, [&]() -> SeqAutomationResult {
        REQUIRE(AddTrack(f, "Late2"));
        return SeqAuto::Refused("vetoed");
    });
    CHECK(r2.code == 409);
    CHECK(f.se.GetElement("Late2") == nullptr);
    CHECK(obs.applied == 0);
    f.se.GetCommandExecutor().RemoveObserver(&obs);
}

TEST_CASE("undo reports success when a redirect performed the step", "[automation][atomic]") {
    AutoFixture f;
    CountingRedirect redirect;
    f.Undo().SetRedirect(&redirect);
    const auto serial = f.Undo().GetHistorySerial();

    auto r = f.Run("undo");
    INFO(r.body.dump());
    CHECK(r.code == 200);
    CHECK(redirect.undos == 1);
    CHECK(f.Undo().GetHistorySerial() == serial); // the step ran elsewhere, so the local history didn't move
    CHECK(r.body["undone"].size() == 1);

    f.Undo().SetRedirect(nullptr);
}

TEST_CASE("a row-limited session edit outside its rows is never published", "[automation][atomic]") {
    SessionFixture f;
    const std::string token = f.Approved(json::array({ "Grid" }));
    CountingObserver obs;
    f.se.GetCommandExecutor().AddObserver(&obs);
    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    auto r = f.Run("editEffects", { { "session", token }, { "ops", json::array({ f.AddOn("Grid", 2000, 3000), f.AddOn("Line", 0, 1000) }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 409);
    f.RequireNoChange(r, before, undoBefore);
    REQUIRE(obs.applied == 0);
    f.se.GetCommandExecutor().RemoveObserver(&obs);
}

TEST_CASE("move that would lose effects is refused with nothing changed", "[automation][atomic]") {
    AutoFixture f;
    f.Seed("Grid", 0, "On", 1000, 2000);
    f.Seed("Grid", 0, "On", 59000, 60000);
    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    auto r = f.Run("copyEffects", { { "from", "Grid" }, { "to", "Line" }, { "offset", 500 }, { "move", true } });
    INFO(r.body.dump());
    f.RequireNoChange(r, before, undoBefore);
    REQUIRE(r.code == 409);

    AutoFixture g;
    g.Seed("Grid", 0, "On", 1000, 2000);
    g.Seed("Grid", 0, "On", 59000, 60000);
    const std::string before2 = g.Describe();
    const auto undo2 = g.Undoable();
    auto out = g.Run("copyEffects", { { "from", "Grid" }, { "to", "Line" }, { "offset", 60000 }, { "move", true } });
    g.RequireNoChange(out, before2, undo2);
    REQUIRE(out.code == 409);

    AutoFixture h;
    h.Seed("Grid", 0, "On", 1000, 2000);
    h.Seed("Line", 0, "On", 1500, 2500);
    const std::string before3 = h.Describe();
    const auto undo3 = h.Undoable();
    auto overlap = h.Run("copyEffects", { { "from", "Grid" }, { "to", "Line" }, { "move", true }, { "mode", "merge" } });
    h.RequireNoChange(overlap, before3, undo3);
    REQUIRE(overlap.code == 409);
    (void)before;
    (void)undoBefore;
}

TEST_CASE("deleteModels with deleteEffects is refused up front outside the session rows", "[automation][atomic]") {
    SessionFixture f;
    const std::string token = f.Approved(json::array({ "Grid" }), true);
    f.Seed("Line", 0, "On", 0, 1000);
    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    auto r = f.Run("deleteModels", { { "session", token }, { "names", json::array({ "Line" }) }, { "deleteEffects", true } });
    INFO(r.body.dump());
    REQUIRE(r.code == 409);
    REQUIRE(r.body["msg"].get<std::string>().find("Nothing was deleted") != std::string::npos);
    REQUIRE(f.host.layoutApplies == 0);
    REQUIRE(f.host.layoutUndo.empty());
    f.RequireNoChange(r, before, undoBefore);
    REQUIRE(f.se.GetElement("Line") != nullptr);
}

TEST_CASE("a step already shared with a collaboration session is not rolled back through it", "[automation][atomic]") {
    AutoFixture f;
    f.Seed("Grid", 0, "On", 0, 1000);
    CountingRedirect redirect;
    f.Undo().SetRedirect(&redirect);
    // The rows go first as a sequence step; then the layout apply fails.
    f.host.applyRefusal = "the render did not stop";
    auto r = f.Run("deleteModels", { { "names", json::array({ "Grid" }) }, { "deleteEffects", true } });
    INFO(r.body.dump());
    CHECK(r.code == 500);
    CHECK(redirect.undos == 0);
    CHECK(r.body["msg"].get<std::string>().find("collaboration") != std::string::npos);
    f.Undo().SetRedirect(nullptr);
}
