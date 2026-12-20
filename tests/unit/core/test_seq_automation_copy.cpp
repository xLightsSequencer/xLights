#include "test_seq_automation_common.h"

// copyEffects: copy / remap effects between rows.

using namespace seqauto_test;

namespace {

using Span = std::pair<int, int>;

std::vector<Span> Spans(AutoFixture& f, const std::string& row, int layer) {
    std::vector<Span> out;
    Element* el = f.se.GetElement(row);
    if (el == nullptr || layer >= (int)el->GetEffectLayerCount()) return out;
    for (const Effect* e : el->GetEffectLayer(layer)->GetEffects()) out.push_back({ e->GetStartTimeMS(), e->GetEndTimeMS() });
    std::sort(out.begin(), out.end());
    return out;
}

const std::string kSettings = "E_SLIDER_Bars_BarCount=3";
const std::string kPalette = "C_BUTTON_Palette1=#FF0000,C_CHECKBOX_Palette1=1";

} // namespace

TEST_CASE("Copy: a window copies to another row with settings, palette and times", "[automation][copy]") {
    AutoFixture f;
    f.Seed("Grid", 0, "Bars", 1000, 2000, kSettings, kPalette);
    f.Seed("Grid", 0, "On", 3000, 4000);
    auto r = f.Run("copyEffects", { { "from", "Grid" }, { "to", "Line" }, { "start", 0 }, { "end", 2500 } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["copied"] == 1);
    REQUIRE(r.body["targets"][0]["uids"].size() == 1);
    REQUIRE(Spans(f, "Line", 0) == std::vector<Span>{ { 1000, 2000 } });
    Effect* c = f.se.GetElement("Line")->GetEffectLayer(0)->GetEffects()[0];
    REQUIRE(c->GetEffectName() == "Bars");
    REQUIRE(c->GetSettingsAsString() == f.se.GetElement("Grid")->GetEffectLayer(0)->GetEffects()[0]->GetSettingsAsString());
    REQUIRE(c->GetPaletteAsString() == f.se.GetElement("Grid")->GetEffectLayer(0)->GetEffects()[0]->GetPaletteAsString());
    REQUIRE(Spans(f, "Grid", 0).size() == 2);
}

TEST_CASE("Copy: effects crossing the window are clipped", "[automation][copy]") {
    AutoFixture f;
    f.Seed("Grid", 0, "On", 500, 3000);
    auto r = f.Run("copyEffects", { { "from", "Grid" }, { "to", "Line" }, { "start", 1000 }, { "end", 2000 } });
    REQUIRE(r.code == 200);
    REQUIRE(Spans(f, "Line", 0) == std::vector<Span>{ { 1000, 2000 } });
}

TEST_CASE("Copy: offset shifts and clips to the sequence", "[automation][copy]") {
    AutoFixture f;
    f.Seed("Grid", 0, "On", 1000, 2000);
    f.Seed("Grid", 0, "On", 59000, 60000);
    auto r = f.Run("copyEffects", { { "from", "Grid" }, { "to", "Line" }, { "offset", 500 } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(Spans(f, "Line", 0) == std::vector<Span>{ { 1500, 2500 }, { 59500, 60000 } });

    auto r2 = f.Run("copyEffects", { { "from", "Grid" }, { "to", "Line" }, { "offset", 60000 } });
    REQUIRE(r2.code == 200);
    REQUIRE(r2.body["copied"] == 0);
    REQUIRE(r2.body["skipped"] == 2);
}

TEST_CASE("Copy: a copy reports the effects clipped at the sequence edge, a move refuses", "[automation][copy]") {
    AutoFixture f;
    Effect* edge = f.Seed("Grid", 0, "On", 59000, 60000);
    f.Seed("Grid", 0, "On", 1000, 2000);
    auto r = f.Run("copyEffects", { { "from", "Grid" }, { "to", "Line" }, { "offset", 500 } });
    REQUIRE(r.code == 200);
    REQUIRE(r.body["clipped"] == json::array({ Uid(edge) }));

    auto none = f.Run("copyEffects", { { "from", "Grid" }, { "to", "Line" }, { "offset", 100 }, { "start", 0 }, { "end", 3000 } });
    REQUIRE(none.code == 200);
    REQUIRE(none.body["clipped"].empty());

    const std::string before = f.Describe();
    const auto undoBefore = f.Undoable();
    f.RequireNoChange(f.Run("copyEffects", { { "from", "Grid" }, { "to", "Grid" }, { "move", true }, { "offset", 500 } }), before, undoBefore);
    auto refused = f.Run("copyEffects", { { "from", "Grid" }, { "to", "Grid" }, { "move", true }, { "offset", 500 } });
    REQUIRE(refused.code == 409);
}

TEST_CASE("Copy: same row with an offset repeats a phrase", "[automation][copy]") {
    AutoFixture f;
    f.Seed("Grid", 0, "On", 1000, 2000);
    auto r = f.Run("copyEffects", { { "from", "Grid" }, { "to", "Grid" }, { "start", 1000 }, { "end", 2000 }, { "offset", 5000 }, { "mode", "merge" } });
    REQUIRE(r.code == 200);
    REQUIRE(Spans(f, "Grid", 0) == std::vector<Span>{ { 1000, 2000 }, { 6000, 7000 } });
    REQUIRE(f.Run("copyEffects", { { "from", "Grid" }, { "to", "Grid" } }).code == 400);
}

TEST_CASE("Copy: replace clears the target window, merge skips overlaps", "[automation][copy]") {
    SECTION("replace") {
        AutoFixture f;
        f.Seed("Grid", 0, "Bars", 1000, 2000);
        f.Seed("Line", 0, "On", 0, 1500);
        f.Seed("Line", 0, "On", 5000, 6000);
        auto r = f.Run("copyEffects", { { "from", "Grid" }, { "to", "Line" }, { "start", 1000 }, { "end", 2000 } });
        REQUIRE(r.code == 200);
        REQUIRE(Spans(f, "Line", 0) == std::vector<Span>{ { 0, 1000 }, { 1000, 2000 }, { 5000, 6000 } });
    }
    SECTION("merge") {
        AutoFixture f;
        f.Seed("Grid", 0, "Bars", 1000, 2000);
        f.Seed("Grid", 0, "Bars", 3000, 4000);
        f.Seed("Line", 0, "On", 0, 1500);
        auto r = f.Run("copyEffects", { { "from", "Grid" }, { "to", "Line" }, { "mode", "merge" } });
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        REQUIRE(r.body["copied"] == 1);
        REQUIRE(r.body["skipped"] == 1);
        REQUIRE(Spans(f, "Line", 0) == std::vector<Span>{ { 0, 1500 }, { 3000, 4000 } });
    }
}

TEST_CASE("Copy: several targets and layers are created on the target", "[automation][copy]") {
    AutoFixture f;
    f.Seed("Grid", 0, "On", 1000, 2000);
    f.Seed("Grid", 1, "Bars", 1000, 3000);
    f.AddModelRow("Third");
    auto r = f.Run("copyEffects", { { "from", "Grid" }, { "to", json::array({ "Line", "Third" }) } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(r.body["copied"] == 4);
    REQUIRE(r.body["targets"].size() == 2);
    for (const char* row : { "Line", "Third" }) {
        REQUIRE(f.se.GetElement(row)->GetEffectLayerCount() == 2);
        REQUIRE(Spans(f, row, 1) == std::vector<Span>{ { 1000, 3000 } });
    }
    auto r2 = f.Run("copyEffects", { { "from", "Grid" }, { "to", "Third" }, { "layers", json::array({ 1 }) }, { "toLayer", 0 } });
    REQUIRE(r2.code == 200);
    REQUIRE(Spans(f, "Third", 0) == std::vector<Span>{ { 1000, 3000 } });
}

TEST_CASE("Copy: move removes the copied part from the source", "[automation][copy]") {
    AutoFixture f;
    f.Seed("Grid", 0, "On", 1000, 2000);
    f.Seed("Grid", 0, "On", 3000, 4000);
    auto r = f.Run("copyEffects", { { "from", "Grid" }, { "to", "Line" }, { "start", 0 }, { "end", 2500 }, { "move", true } });
    INFO(r.body.dump());
    REQUIRE(r.code == 200);
    REQUIRE(Spans(f, "Grid", 0) == std::vector<Span>{ { 3000, 4000 } });
    REQUIRE(Spans(f, "Line", 0) == std::vector<Span>{ { 1000, 2000 } });
    REQUIRE(r.body["undo"] == "Move Effects");
}

TEST_CASE("Copy: move within one row shifts effects", "[automation][copy]") {
    AutoFixture f;
    f.Seed("Grid", 0, "On", 1000, 2000);
    auto r = f.Run("copyEffects", { { "from", "Grid" }, { "to", "Grid" }, { "move", true }, { "offset", 500 } });
    REQUIRE(r.code == 200);
    REQUIRE(Spans(f, "Grid", 0) == std::vector<Span>{ { 1500, 2500 } });
}

TEST_CASE("Copy: one undo step restores everything", "[automation][copy]") {
    AutoFixture f;
    f.Seed("Grid", 0, "On", 1000, 2000);
    f.Seed("Grid", 1, "Bars", 1000, 3000);
    f.Seed("Line", 0, "On", 500, 1500);
    const std::string before = f.Describe();
    auto r = f.Run("copyEffects", { { "from", "Grid" }, { "to", "Line" }, { "move", true } });
    REQUIRE(r.code == 200);
    REQUIRE(f.Describe() != before);
    REQUIRE(f.Undo().CanUndo());
    f.Undo().UndoLastStep();
    REQUIRE(f.Describe() == before);
}

TEST_CASE("Copy: bad arguments change nothing", "[automation][copy]") {
    AutoFixture f;
    f.Seed("Grid", 0, "On", 1000, 2000);
    f.AddTimingRow("Beats");
    const std::string before = f.Describe();
    const auto ub = f.Undoable();
    f.RequireNoChange(f.Run("copyEffects", {}), before, ub);
    f.RequireNoChange(f.Run("copyEffects", { { "from", "Grid" } }), before, ub);
    f.RequireNoChange(f.Run("copyEffects", { { "from", "Nope" }, { "to", "Line" } }), before, ub);
    f.RequireNoChange(f.Run("copyEffects", { { "from", "Grid" }, { "to", "Nope" } }), before, ub);
    f.RequireNoChange(f.Run("copyEffects", { { "from", "Grid" }, { "to", "Beats" } }), before, ub);
    f.RequireNoChange(f.Run("copyEffects", { { "from", "Grid" }, { "to", "Line" }, { "mode", "x" } }), before, ub);
    f.RequireNoChange(f.Run("copyEffects", { { "from", "Grid" }, { "to", "Line" }, { "start", 2000 }, { "end", 1000 } }), before, ub);
    f.RequireNoChange(f.Run("copyEffects", { { "from", "Grid" }, { "to", "Line" }, { "layers", json::array({ 5 }) } }), before, ub);
}

TEST_CASE("Copy: an offset past the largest time is refused, not wrapped", "[automation][copy]") {
    AutoFixture f;
    f.host.durationMS = 0;
    f.Seed("Grid", 0, "On", 2147483000, 2147483600);
    const std::string before = f.Describe();
    for (const char* mode : { "merge", "replace" }) {
        auto r = f.Run("copyEffects", { { "from", "Grid" }, { "to", "Line" }, { "offset", 1000 }, { "mode", mode } });
        INFO(r.body.dump());
        CHECK(r.code == 400);
        CHECK(f.Describe() == before);
    }
}
