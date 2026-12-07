#include "test_seq_automation_common.h"

// getLayers, insertLayer, deleteLayer, setLayerName and clearTimeRange.

using namespace seqauto_test;

namespace {

std::vector<std::pair<int, int>> Spans(AutoFixture& f, const std::string& row, int layer) {
    std::vector<std::pair<int, int>> out;
    for (const Effect* e : f.se.GetElement(row)->GetEffectLayer(layer)->GetEffects()) {
        out.push_back({ e->GetStartTimeMS(), e->GetEndTimeMS() });
    }
    std::sort(out.begin(), out.end());
    return out;
}

using Spans_t = std::vector<std::pair<int, int>>;

} // namespace

TEST_CASE("Layers: getLayers reports index, name, count and extent", "[automation][layers]") {
    AutoFixture f;
    f.Seed("Grid", 0, "On", 1000, 2000);
    f.Seed("Grid", 0, "On", 5000, 6000);
    f.Seed("Grid", 1, "Bars", 0, 500);
    f.se.GetElement("Grid")->GetEffectLayer(1)->SetLayerName("Second");
    f.AddModelRow("Empty");

    auto r = f.Run("getLayers", { { "row", "Grid" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["row"] == "Grid");
    const json& l = r.body["layers"];
    REQUIRE(l.size() == 2);
    REQUIRE(l[0]["index"] == 0);
    REQUIRE(l[0]["effects"] == 2);
    REQUIRE(l[0]["start"] == 1000);
    REQUIRE(l[0]["end"] == 6000);
    REQUIRE(l[1]["name"] == "Second");

    auto e = f.Run("getLayers", { { "row", "Empty" } });
    REQUIRE(e.body["layers"][0]["effects"] == 0);
    REQUIRE_FALSE(e.body["layers"][0].contains("start"));

    auto sub = f.Run("getLayers", { { "row", "Grid/Top" } });
    REQUIRE(sub.code == 200);
}

TEST_CASE("Layers: getLayers argument errors", "[automation][layers]") {
    AutoFixture f;
    REQUIRE(f.Run("getLayers").code == 400);
    REQUIRE(f.Run("getLayers", { { "row", "Nope" } }).code == 404);
}

TEST_CASE("Layers: insertLayer at top pushes existing effects down and is one undo step", "[automation][layers]") {
    AutoFixture f;
    Effect* e = f.Seed("Grid", 0, "On", 1000, 2000);
    const std::string uid = Uid(e);
    const std::string before = f.Describe();

    auto r = f.Run("insertLayer", { { "row", "Grid" }, { "name", "Top" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["layers"] == 2);
    REQUIRE(r.body["undo"] == "Insert Layer");
    REQUIRE(f.host.lastRowsChanged);
    REQUIRE(f.se.GetElement("Grid")->GetEffectLayer(0)->GetLayerName() == "Top");
    REQUIRE(f.Run("getEffect", { { "uid", uid } }).body["effect"]["layer"] == 1);

    REQUIRE(f.Undo().CanUndo());
    f.Undo().UndoLastStep();
    REQUIRE(f.Describe() == before);
}

TEST_CASE("Layers: insertLayer count, append and bad arguments", "[automation][layers]") {
    AutoFixture f;
    auto r = f.Run("insertLayer", { { "row", "Grid" }, { "index", 1 }, { "count", 3 } });
    REQUIRE(r.code == 200);
    REQUIRE(r.body["layers"] == 4);

    const std::string before = f.Describe();
    auto u = f.Undoable();
    f.RequireNoChange(f.Run("insertLayer", { { "row", "Grid" }, { "index", 9 } }), before, u);
    f.RequireNoChange(f.Run("insertLayer", { { "row", "Grid" }, { "index", -1 } }), before, u);
    f.RequireNoChange(f.Run("insertLayer", { { "row", "Grid" }, { "count", 0 } }), before, u);
    f.RequireNoChange(f.Run("insertLayer", { { "row", "Nope" } }), before, u);
    f.RequireNoChange(f.Run("insertLayer", { { "row", "Grid" }, { "index", "x" } }), before, u);
}

TEST_CASE("Layers: setLayerName and its errors", "[automation][layers]") {
    AutoFixture f;
    auto r = f.Run("setLayerName", { { "row", "Grid" }, { "index", 0 }, { "name", "Base" } });
    REQUIRE(r.code == 200);
    REQUIRE(f.se.GetElement("Grid")->GetEffectLayer(0)->GetLayerName() == "Base");
    REQUIRE_FALSE(f.host.lastRowsChanged);

    const std::string before = f.Describe();
    auto u = f.Undoable();
    f.RequireNoChange(f.Run("setLayerName", { { "row", "Grid" }, { "index", 5 }, { "name", "x" } }), before, u);
    f.RequireNoChange(f.Run("setLayerName", { { "row", "Grid" }, { "index", 0 } }), before, u);
    f.RequireNoChange(f.Run("setLayerName", { { "row", "Grid" }, { "name", "x" } }), before, u);

    f.Undo().UndoLastStep();
    REQUIRE(f.se.GetElement("Grid")->GetEffectLayer(0)->GetLayerName() == "");
}

TEST_CASE("Layers: deleteLayer refuses a non-empty layer unless told, and undoes whole", "[automation][layers]") {
    AutoFixture f;
    f.Seed("Grid", 0, "On", 0, 1000);
    f.Seed("Grid", 1, "Bars", 0, 500);
    f.Seed("Grid", 1, "Bars", 1000, 1500);
    const std::string before = f.Describe();
    auto u = f.Undoable();

    f.RequireNoChange(f.Run("deleteLayer", { { "row", "Grid" }, { "index", 1 } }), before, u);
    f.RequireNoChange(f.Run("deleteLayer", { { "row", "Grid" }, { "index", 7 } }), before, u);
    f.RequireNoChange(f.Run("deleteLayer", { { "row", "Grid" }, { "index", 1 }, { "ifNotEmpty", "maybe" } }), before, u);

    auto r = f.Run("deleteLayer", { { "row", "Grid" }, { "index", 1 }, { "ifNotEmpty", "delete" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["layers"] == 1);
    REQUIRE(f.host.lastRowsChanged);
    REQUIRE(f.se.GetElement("Grid")->GetEffectLayerCount() == 1);

    f.Undo().UndoLastStep();
    REQUIRE(f.Describe() == before);
}

TEST_CASE("Layers: deleting an empty layer needs no flag; an only layer is cleared", "[automation][layers]") {
    AutoFixture f;
    f.Seed("Grid", 1, "On", 0, 100);
    f.Run("deleteLayer", { { "row", "Grid" }, { "index", 1 }, { "ifNotEmpty", "delete" } });
    f.Run("insertLayer", { { "row", "Grid" }, { "index", 1 } });
    REQUIRE(f.Run("deleteLayer", { { "row", "Grid" }, { "index", 1 } }).code == 200);
    REQUIRE(f.se.GetElement("Grid")->GetEffectLayerCount() == 1);

    f.Seed("Grid", 0, "On", 0, 100);
    const std::string before = f.Describe();
    auto r = f.Run("deleteLayer", { { "row", "Grid" }, { "index", 0 }, { "ifNotEmpty", "delete" } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["cleared"] == true);
    REQUIRE(f.se.GetElement("Grid")->GetEffectLayerCount() == 1);
    REQUIRE(f.se.GetElement("Grid")->GetEffectLayer(0)->GetEffectCount() == 0);
    f.Undo().UndoLastStep();
    REQUIRE(f.Describe() == before);
}

TEST_CASE("Layers: deleteLayer refuses a layer holding a locked effect", "[automation][layers]") {
    AutoFixture f;
    f.Seed("Grid", 1, "On", 0, 100)->SetLocked(true);
    const std::string before = f.Describe();
    auto u = f.Undoable();
    f.RequireNoChange(f.Run("deleteLayer", { { "row", "Grid" }, { "index", 1 }, { "ifNotEmpty", "delete" } }), before, u);
}

TEST_CASE("Layers: clearTimeRange trim deletes inside, trims edges", "[automation][layers]") {
    AutoFixture f;
    f.Seed("Grid", 0, "On", 0, 2000);      // straddles start
    f.Seed("Grid", 0, "On", 3000, 4000);   // inside
    f.Seed("Grid", 0, "On", 8000, 12000);  // straddles end
    f.Seed("Grid", 0, "On", 15000, 16000); // outside
    const std::string before = f.Describe();

    auto r = f.Run("clearTimeRange", { { "row", "Grid" }, { "start", 1000 }, { "end", 10000 } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["deleted"] == 1);
    REQUIRE(r.body["trimmed"] == 2);
    REQUIRE(r.body["split"] == 0);
    REQUIRE(r.body["undo"] == "Clear Time Range");
    REQUIRE(Spans(f, "Grid", 0) == Spans_t{ { 0, 1000 }, { 10000, 12000 }, { 15000, 16000 } });

    f.Undo().UndoLastStep();
    REQUIRE(f.Describe() == before);
}

TEST_CASE("Layers: clearTimeRange trim splits an effect spanning the window, keeping its settings", "[automation][layers]") {
    AutoFixture f;
    Effect* e = f.Seed("Grid", 0, "Bars", 0, 10000, "E_SLIDER_Bars_BarCount=4",
                       "C_BUTTON_Palette1=#ff0000,C_CHECKBOX_Palette1=1");
    const std::string uid = Uid(e);
    const std::string before = f.Describe();

    auto r = f.Run("clearTimeRange", { { "row", "Grid" }, { "start", 4000 }, { "end", 6000 } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["split"] == 1);
    REQUIRE(r.body["created"].size() == 1);
    const std::string newUid = r.body["created"][0];
    REQUIRE(newUid != uid);
    REQUIRE(Spans(f, "Grid", 0) == Spans_t{ { 0, 4000 }, { 6000, 10000 } });

    auto tail = f.Run("getEffect", { { "uid", newUid } }).body["effect"];
    auto head = f.Run("getEffect", { { "uid", uid } }).body["effect"];
    REQUIRE(tail["name"] == "Bars");
    REQUIRE(tail["settings"] == head["settings"]);
    REQUIRE(tail["palette"] == head["palette"]);
    REQUIRE(tail["settings"]["E_SLIDER_Bars_BarCount"] == "4");
    REQUIRE(tail["start"] == 6000);
    REQUIRE(tail["end"] == 10000);

    f.Undo().UndoLastStep();
    REQUIRE(f.Describe() == before);
    REQUIRE_FALSE(f.Undo().CanUndo());
}

TEST_CASE("Layers: clearTimeRange overlapping and inside modes", "[automation][layers]") {
    AutoFixture f;
    f.Seed("Grid", 0, "On", 0, 2000);
    f.Seed("Grid", 0, "On", 3000, 4000);
    f.Seed("Grid", 0, "On", 8000, 12000);
    f.Seed("Grid", 0, "On", 14000, 15000);

    auto inside = f.Run("clearTimeRange", { { "row", "Grid" }, { "start", 1000 }, { "end", 10000 }, { "mode", "inside" } });
    REQUIRE(inside.code == 200);
    REQUIRE(inside.body["deleted"] == 1);
    REQUIRE(inside.body["trimmed"] == 0);
    REQUIRE(Spans(f, "Grid", 0) == Spans_t{ { 0, 2000 }, { 8000, 12000 }, { 14000, 15000 } });

    auto over = f.Run("clearTimeRange", { { "row", "Grid" }, { "start", 1000 }, { "end", 10000 }, { "mode", "overlapping" } });
    REQUIRE(over.code == 200);
    REQUIRE(over.body["deleted"] == 2);
    REQUIRE(Spans(f, "Grid", 0) == Spans_t{ { 14000, 15000 } });
}

TEST_CASE("Layers: clearTimeRange skips locked effects unless includeLocked", "[automation][layers]") {
    AutoFixture f;
    Effect* locked = f.Seed("Grid", 0, "On", 3000, 4000);
    locked->SetLocked(true);
    Effect* lockedSpan = f.Seed("Grid", 1, "On", 0, 10000);
    lockedSpan->SetLocked(true);
    f.Seed("Grid", 0, "On", 5000, 6000);

    auto r = f.Run("clearTimeRange", { { "row", "Grid" }, { "start", 2000 }, { "end", 8000 } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["deleted"] == 1);
    REQUIRE(r.body["skippedLocked"].size() == 2);
    REQUIRE(Spans(f, "Grid", 0) == Spans_t{ { 3000, 4000 } });
    REQUIRE(Spans(f, "Grid", 1) == Spans_t{ { 0, 10000 } });

    auto all = f.Run("clearTimeRange", { { "row", "Grid" }, { "start", 2000 }, { "end", 8000 }, { "includeLocked", true } });
    INFO(all.body.dump());
    REQUIRE(all.code == 200);
    REQUIRE(all.body["skippedLocked"].empty());
    REQUIRE(all.body["deleted"] == 1);
    REQUIRE(all.body["split"] == 1);
    REQUIRE(Spans(f, "Grid", 0).empty());
    REQUIRE(Spans(f, "Grid", 1) == Spans_t{ { 0, 2000 }, { 8000, 10000 } });
    REQUIRE(lockedSpan->IsLocked());
    const Effect* tail = f.ctx.GetSequenceElements().GetElement("Grid")->GetEffectLayer(1)->GetEffectAtTime(9000);
    REQUIRE(tail != nullptr);
    REQUIRE(tail->IsLocked());
}

TEST_CASE("Layers: clearTimeRange across rows and a layer subset in one undo step", "[automation][layers]") {
    AutoFixture f;
    f.Seed("Grid", 0, "On", 1000, 2000);
    f.Seed("Grid", 1, "On", 1000, 2000);
    f.Seed("Line", 0, "On", 1000, 2000);
    f.Seed("Grid/Top", 0, "On", 1000, 2000);
    const std::string before = f.Describe();

    auto r = f.Run("clearTimeRange", { { "rows", json::array({ "Grid", "Line", "Grid/Top" }) }, { "layers", json::array({ 0 }) },
                                       { "start", 0 }, { "end", 5000 } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["deleted"] == 3);
    REQUIRE(Spans(f, "Grid", 0).empty());
    REQUIRE(Spans(f, "Grid", 1).size() == 1);
    REQUIRE(Spans(f, "Line", 0).empty());

    f.Undo().UndoLastStep();
    REQUIRE(f.Describe() == before);
    REQUIRE_FALSE(f.Undo().CanUndo());
}

TEST_CASE("Layers: clearTimeRange snaps to frames unless snap is false", "[automation][layers]") {
    AutoFixture f;
    f.Seed("Grid", 0, "On", 0, 10000);
    auto r = f.Run("clearTimeRange", { { "row", "Grid" }, { "start", 4012 }, { "end", 5988 } });
    REQUIRE(r.code == 200);
    REQUIRE(r.body["start"] == 4000);
    REQUIRE(r.body["end"] == 6000);
    REQUIRE(Spans(f, "Grid", 0) == Spans_t{ { 0, 4000 }, { 6000, 10000 } });

    auto n = f.Run("clearTimeRange", { { "row", "Grid" }, { "start", 6010 }, { "end", 7000 }, { "snap", false } });
    REQUIRE(n.code == 200);
    REQUIRE(n.body["start"] == 6010);
    REQUIRE(Spans(f, "Grid", 0) == Spans_t{ { 0, 4000 }, { 6000, 6010 }, { 7000, 10000 } });
}

TEST_CASE("Layers: clearTimeRange refuses timing tracks without includeTiming", "[automation][layers]") {
    AutoFixture f;
    f.AddTimingRow("Beats");
    f.Seed("Beats", 0, "1", 1000, 2000);
    f.Seed("Grid", 0, "On", 1000, 2000);
    const std::string before = f.Describe();
    auto u = f.Undoable();
    f.RequireNoChange(f.Run("clearTimeRange", { { "rows", json::array({ "Grid", "Beats" }) }, { "start", 0 }, { "end", 5000 } }), before, u);

    auto r = f.Run("clearTimeRange", { { "row", "Beats" }, { "start", 0 }, { "end", 5000 }, { "includeTiming", true } });
    REQUIRE(r.code == 200);
    REQUIRE(r.body["deleted"] == 1);
}

TEST_CASE("Layers: clearTimeRange argument errors change nothing", "[automation][layers]") {
    AutoFixture f;
    f.Seed("Grid", 0, "On", 1000, 2000);
    const std::string before = f.Describe();
    auto u = f.Undoable();
    f.RequireNoChange(f.Run("clearTimeRange", { { "start", 0 }, { "end", 100 } }), before, u);
    f.RequireNoChange(f.Run("clearTimeRange", { { "row", "Nope" }, { "start", 0 }, { "end", 100 } }), before, u);
    f.RequireNoChange(f.Run("clearTimeRange", { { "row", "Grid" }, { "start", 100 } }), before, u);
    f.RequireNoChange(f.Run("clearTimeRange", { { "row", "Grid" }, { "start", 500 }, { "end", 500 } }), before, u);
    f.RequireNoChange(f.Run("clearTimeRange", { { "row", "Grid" }, { "start", 0 }, { "end", 100 }, { "mode", "zap" } }), before, u);
    f.RequireNoChange(f.Run("clearTimeRange", { { "row", "Grid" }, { "start", 0 }, { "end", 100 }, { "layers", json::array({ 3 }) } }), before, u);
    f.RequireNoChange(f.Run("clearTimeRange", { { "row", "Grid" }, { "start", 0 }, { "end", 100 }, { "layers", "some" } }), before, u);
}

TEST_CASE("Layers: ClearLayerWindow issues commands without opening its own step", "[automation][layers]") {
    AutoFixture f;
    f.Seed("Grid", 0, "On", 0, 10000);
    f.Seed("Grid", 0, "On", 12000, 14000);
    const std::string before = f.Describe();
    SeqAuto::ClearStats stats;
    std::string err;
    {
        ScopedCommandBatch batch(f.se.GetCommandExecutor(), "Outer");
        REQUIRE(SeqAuto::ClearLayerWindow(f.host, f.se.GetElement("Grid")->GetEffectLayer(0), 4000, 13000, "trim", false, stats, err));
    }
    REQUIRE(stats.trimmed == 2);
    REQUIRE(f.Undo().GetUndoString() == "Undo: Outer");
    f.Undo().UndoLastStep();
    REQUIRE(f.Describe() == before);
}

TEST_CASE("Layers: structural layer commands are refused on a collab client", "[automation][layers]") {
    AutoFixture f;
    f.host.collabClient = true;
    REQUIRE(f.Run("insertLayer", { { "row", "Grid" } }).code == 409);
    REQUIRE(f.Run("deleteLayer", { { "row", "Grid" }, { "index", 0 } }).code == 409);
    REQUIRE(f.Run("clearTimeRange", { { "row", "Grid" }, { "start", 0 }, { "end", 100 } }).code == 409);
    REQUIRE(f.Run("getLayers", { { "row", "Grid" } }).code == 200);
    REQUIRE(f.Run("setLayerName", { { "row", "Grid" }, { "index", 0 }, { "name", "x" } }).code == 200);
}

TEST_CASE("Layers: an index past 32 bits is refused, not wrapped to layer 0", "[automation][layers]") {
    AutoFixture f;
    f.Seed("Grid", 1, "On", 0, 100);
    const std::string before = f.Describe();
    const auto u = f.Undoable();
    auto r = f.Run("deleteLayer", { { "row", "Grid" }, { "index", 4294967296LL }, { "force", true } });
    INFO(r.body.dump());
    CHECK(r.code == 400);
    f.RequireNoChange(r, before, u);
    CHECK(f.Run("deleteLayer", { { "row", "Grid" }, { "index", "4294967296" }, { "force", true } }).code == 400);
}
