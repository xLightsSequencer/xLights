#include "test_seq_automation_common.h"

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
