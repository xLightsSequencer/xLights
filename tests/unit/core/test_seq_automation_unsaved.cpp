#include "test_seq_automation_common.h"

#include <functional>

// Every automation command that changes the document marks the sequence
// changed (unsaved), and so does taking it back.

using namespace seqauto_test;

namespace {

json TwoViews() {
    return json::array({ { { "name", "Song" }, { "regions", json::array({ { { "name", "Verse" }, { "start", 0 }, { "end", 1000 } } }) } } });
}

} // namespace

TEST_CASE("Automation edits mark the sequence changed, and so does undoing them", "[automation][unsaved]") {
    AutoFixture f;
    REQUIRE(f.Run("addTimingTrack", { { "name", "Beats" } }).code == 200);
    Effect* e = f.Seed("Grid", 0, "On", 0, 1000);

    struct Case {
        std::string name;
        std::string cmd;
        json args;
    };
    const std::vector<Case> cases = {
        { "setTag", "setTag", { { "index", 2 }, { "ms", 500 } } },
        { "setSongStructure", "setSongStructure", { { "views", TwoViews() } } },
        { "setSequenceFace", "setSequenceFace", { { "name", "Sam" }, { "definition", { { "Type", "Matrix" } } } } },
        { "setTimingFixed", "setTimingFixed", { { "track", "Beats" }, { "ms", 50 } } },
        { "renameTimingTrack", "renameTimingTrack", { { "track", "Beats" }, { "name", "Drums" } } },
        { "setRowRenderDisabled", "setRowRenderDisabled", { { "row", "Line" }, { "disabled", true } } },
        { "setLayerName", "setLayerName", { { "row", "Line" }, { "index", 0 }, { "name", "Backdrop" } } },
        { "createSymbol", "createSymbol", { { "name", "Glow" }, { "effect", Uid(e) } } },
    };
    for (const auto& c : cases) {
        DYNAMIC_SECTION(c.name) {
            const unsigned before = f.se.GetChangeCount();
            auto r = f.Run(c.cmd, c.args);
            INFO(r.body.dump());
            REQUIRE(r.code == 200);
            REQUIRE(f.se.GetChangeCount() > before);
            const unsigned afterEdit = f.se.GetChangeCount();
            REQUIRE(f.Undo().CanUndo());
            f.Undo().UndoLastStep();
            REQUIRE(f.se.GetChangeCount() > afterEdit);
        }
    }
}

// Edits that don't change what is rendered, and callbacks that write the
// settings map directly, move the change count too, or closing would drop them
// without asking.
TEST_CASE("Executor edits mark the sequence changed without marking the row for rendering", "[seq][editing][unsaved]") {
    AutoFixture f;
    Effect* e = f.Seed("Grid", 0, "On", 0, 1000, "E_SLIDER_A=1", "C_BUTTON_Palette1=#FF0000,C_CHECKBOX_Palette1=1");
    EffectLayer* layer = e->GetParentEffectLayer();
    Element* row = layer->GetParentElement();
    CommandExecutor& exec = f.se.GetCommandExecutor();

    struct Case {
        std::string name;
        std::function<void()> edit;
        std::function<bool()> applied;
    };
    const std::vector<Case> cases = {
        { "lock", [&] { exec.SetEffectLocked(e, true); }, [&] { return e->IsLocked(); } },
        { "render disable", [&] { exec.SetEffectRenderDisabled(e, true); }, [&] { return e->IsEffectRenderDisabled(); } },
        { "description", [&] { exec.SetEffectSetting(e, "X_Effect_Description", std::string("note")); },
          [&] { return e->GetSettings().Contains("X_Effect_Description"); } },
        { "lock through EditEffect", [&] { exec.EditEffect(e, [](Effect& x) { x.SetLocked(true); }); }, [&] { return e->IsLocked(); } },
        { "convert to per model", [&] { layer->ConvertEffectsToPerModel(f.Undo()); },
          [&] { return e->GetSetting("B_CHOICE_BufferStyle") == "Per Model Default"; } },
        { "colour replace", [&] { layer->ReplaceColours(nullptr, "#FF0000", "#00FF00", false, f.Undo()); },
          [&] { return e->GetPaletteMap().Get("C_BUTTON_Palette1", "") == "#00FF00"; } },
    };
    for (const auto& c : cases) {
        DYNAMIC_SECTION(c.name) {
            int rowCount = 0, start = 0, end = 0;
            row->GetAndResetDirtyRange(rowCount, start, end);

            f.Undo().CreateUndoStep();
            const unsigned before = f.se.GetChangeCount();
            c.edit();
            REQUIRE(c.applied());
            CHECK(f.se.GetChangeCount() == before + 1);
            int rowCountAfter = 0;
            row->GetAndResetDirtyRange(rowCountAfter, start, end);
            CHECK(rowCountAfter == rowCount);
            CHECK(start == -1);
            std::vector<Element*> toRender;
            CHECK_FALSE(f.se.GetElementsToRender(toRender));

            // The same edit again changes nothing.
            const unsigned afterEdit = f.se.GetChangeCount();
            c.edit();
            CHECK(f.se.GetChangeCount() == afterEdit);

            f.Undo().UndoLastStep();
            REQUIRE_FALSE(c.applied());
            const unsigned afterUndo = f.se.GetChangeCount();
            CHECK(afterUndo > afterEdit);
            f.Undo().RedoLastStep();
            REQUIRE(c.applied());
            CHECK(f.se.GetChangeCount() > afterUndo);
        }
    }
}

TEST_CASE("An executor edit that already moves the change count moves it once", "[seq][editing][unsaved]") {
    AutoFixture f;
    Effect* e = f.Seed("Grid", 0, "On", 0, 1000, "E_SLIDER_A=1");
    CommandExecutor& exec = f.se.GetCommandExecutor();
    unsigned before = f.se.GetChangeCount();

    exec.SetEffectSetting(e, "E_SLIDER_A", std::string("2"));
    CHECK(f.se.GetChangeCount() == before + 1);

    before = f.se.GetChangeCount();
    CHECK_FALSE(exec.EditEffect(e, [](Effect&) {}));
    exec.SetEffectSetting(e, "E_SLIDER_A", std::string("2"));
    exec.SetEffectLocked(e, false);
    CHECK(f.se.GetChangeCount() == before);
}
