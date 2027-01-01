#include <catch2/catch_test_macros.hpp>

#include "import_export/ImportDataRow.h"
#include "render/CommandExecutor.h"
#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "render/HeadlessRenderContext.h"
#include "render/SequenceBulkEdits.h"
#include "render/SequenceCommands.h"
#include "render/SequenceElements.h"
#include "render/SequenceMutationGuard.h"
#include "render/UndoManager.h"
#include "xLightsVersion.h"

#include <algorithm>
#include <map>
#include <string>
#include <utility>
#include <vector>

// Whole-sequence tools (Shift Effects, Promote Node Effects, Convert Data To
// Effects) change the sequence through commands, as one undo step.

namespace {
struct SeqFixture {
    HeadlessRenderContext ctx;
    SequenceElements& se;
    ModelElement* model = nullptr;
    EffectLayer* layer = nullptr;
    SeqFixture() : se(ctx.GetSequenceElements()) {
        se.SetViewsManager(&ctx._sequenceViewManager);
        SeqMutationGuard::Scope setup;
        model = dynamic_cast<ModelElement*>(se.AddElement("Tree", "model", true, false, true, false, false));
        layer = model->GetEffectLayerCount() > 0 ? model->GetEffectLayer(0) : model->AddEffectLayer();
    }
    UndoManager& Undo() { return se.get_undo_mgr(); }
    CommandExecutor& Exec() { return se.GetCommandExecutor(); }
    Effect* Add(EffectLayer* l, const std::string& name, int start, int end, const std::string& settings = "", const std::string& palette = "") {
        return Exec().AddEffect(l, name, settings, palette, start, end, 0, false, false);
    }
    std::string Describe() const { return DescribeSequence(se); }
};

struct Recorder : ICommandObserver {
    CommandExecutor& exec;
    std::vector<std::string> labels;
    explicit Recorder(CommandExecutor& e) : exec(e) { exec.AddObserver(this); }
    ~Recorder() override { exec.RemoveObserver(this); }
    void OnCommandApplied(const SequenceCommand& cmd, const SequenceCommand&) override {
        const BatchCommand* b = dynamic_cast<const BatchCommand*>(&cmd);
        labels.push_back(b != nullptr ? b->GetLabel() : CommandTypeName(cmd.Type()));
    }
};

std::vector<std::pair<int, int>> Times(EffectLayer* l) {
    std::vector<std::pair<int, int>> out;
    for (int i = 0; i < l->GetEffectCount(); ++i) {
        out.emplace_back(l->GetEffect(i)->GetStartTimeMS(), l->GetEffect(i)->GetEndTimeMS());
    }
    std::sort(out.begin(), out.end());
    return out;
}

#ifndef NDEBUG
struct GuardCount {
    SeqMutationGuard::Mode prev;
    GuardCount() : prev(SeqMutationGuard::GetMode()) {
        SeqMutationGuard::SetMode(SeqMutationGuard::Mode::Count);
        SeqMutationGuard::ResetViolationCount();
    }
    ~GuardCount() { SeqMutationGuard::SetMode(prev); }
};
#endif
} // namespace

TEST_CASE("Shift Effects moves, truncates and deletes in one undo step", "[seq][bulk][undo]") {
    SeqFixture f;
    f.Add(f.layer, "On", 0, 100);
    f.Add(f.layer, "On", 200, 300);
    f.Add(f.layer, "On", 400, 500);
    Effect* locked = f.Add(f.layer, "On", 600, 700);
    f.Exec().SetEffectLocked(locked, true, false);
    SeqMutationGuard::Scope setup;
    TimingElement* timing = dynamic_cast<TimingElement*>(f.se.AddElement("Beats", "timing", true, false, true, false, false));
    EffectLayer* marks = timing->GetEffectLayerCount() > 0 ? timing->GetEffectLayer(0) : timing->AddEffectLayer();
    f.Add(marks, "", 1000, 1100);
    f.Undo().Clear();
    std::string before = f.Describe();
    Recorder rec(f.Exec());
    {
#ifndef NDEBUG
        GuardCount guard;
#endif
        ShiftEffects(f.se, -250, false, false, "Shift Effects");
#ifndef NDEBUG
        CHECK(SeqMutationGuard::ViolationCount() == 0);
#endif
    }
    // the locked effect stays where it is
    CHECK(Times(f.layer) == std::vector<std::pair<int, int>>{ { 0, 50 }, { 150, 250 }, { 600, 700 } });
    CHECK(Times(marks) == std::vector<std::pair<int, int>>{ { 1000, 1100 } });
    CHECK(rec.labels == std::vector<std::string>{ "Shift Effects" });
    CHECK(f.Undo().GetUndoString() == "Undo: Shift Effects");
    f.Undo().UndoLastStep();
    CHECK(f.Describe() == before);
    CHECK_FALSE(f.Undo().CanUndo());

    ShiftEffects(f.se, 100, true, false, "Shift Effects And Timing");
    CHECK(Times(marks) == std::vector<std::pair<int, int>>{ { 1100, 1200 } });
}

TEST_CASE("Shift Effects never moves or deletes a locked effect", "[seq][bulk]") {
    SeqFixture f;
    Effect* gone = f.Add(f.layer, "On", 0, 100);
    Effect* moved = f.Add(f.layer, "On", 1000, 1100);
    f.Exec().SetEffectLocked(gone, true, false);
    f.Exec().SetEffectLocked(moved, true, false);
    ShiftEffects(f.se, -500, false, false, "Shift Effects");
    CHECK(Times(f.layer) == std::vector<std::pair<int, int>>{ { 0, 100 }, { 1000, 1100 } });
    gone->SetSelected(EFFECT_SELECTED);
    moved->SetSelected(EFFECT_SELECTED);
    ShiftEffects(f.se, -500, false, true, "Shift Selected Effects");
    CHECK(Times(f.layer) == std::vector<std::pair<int, int>>{ { 0, 100 }, { 1000, 1100 } });
    ShiftEffects(f.se, 500, false, true, "Shift Selected Effects");
    CHECK(Times(f.layer) == std::vector<std::pair<int, int>>{ { 0, 100 }, { 1000, 1100 } });
    CHECK_FALSE(f.Undo().CanUndo());
}

TEST_CASE("Shift Selected Effects skips clashes and only moves the selection", "[seq][bulk][undo]") {
    SeqFixture f;
    Effect* a = f.Add(f.layer, "On", 0, 100);
    Effect* b = f.Add(f.layer, "On", 200, 300);
    f.Add(f.layer, "On", 400, 500);
    Effect* c = f.Add(f.layer, "On", 700, 800);
    a->SetSelected(EFFECT_SELECTED);
    b->SetSelected(EFFECT_SELECTED);
    c->SetSelected(EFFECT_SELECTED);
    f.Undo().Clear();
    std::string before = f.Describe();
    ShiftEffects(f.se, 150, false, true, "Shift Selected Effects");
    // b would land on the unselected 400-500 effect and a on b, so both stay
    CHECK(Times(f.layer) == std::vector<std::pair<int, int>>{ { 0, 100 }, { 200, 300 }, { 400, 500 }, { 850, 950 } });
    f.Undo().UndoLastStep();
    CHECK(f.Describe() == before);

    ShiftEffects(f.se, -150, false, true, "Shift Selected Effects");
    // a is deleted (moved entirely before 0), b moves, c moves
    CHECK(Times(f.layer) == std::vector<std::pair<int, int>>{ { 50, 150 }, { 400, 500 }, { 550, 650 } });
    f.Undo().UndoLastStep();
    CHECK(f.Describe() == before);
}

namespace {
// A single-strand model with three node layers carrying `settings`.
StrandElement* NodesWith(SeqFixture& f, const std::vector<std::string>& settings) {
    StrandElement* strand = f.model->GetStrand(0, true);
    for (size_t n = 0; n < settings.size(); ++n) {
        NodeLayer* node = strand->GetNodeLayer((int)n, true);
        f.Add(node, "On", 100, 200, settings[n], "C_BUTTON_Palette1=#FF0000");
    }
    return strand;
}
} // namespace

TEST_CASE("Promote Node Effects collapses identical node effects in one undo step", "[seq][bulk][undo]") {
    SeqFixture f;
    f.Add(f.layer, "On", 0, 50); // the top layer is in use, so a new one is inserted
    StrandElement* strand = NodesWith(f, { "E_TEXTCTRL_Eff_On_Start=50", "E_TEXTCTRL_Eff_On_Start=50", "E_TEXTCTRL_Eff_On_Start=50" });
    f.Undo().Clear();
    std::string before = f.Describe();
    Recorder rec(f.Exec());
    int promoted = 0;
    {
#ifndef NDEBUG
        GuardCount guard;
#endif
        promoted = PromoteNodeEffects(f.se, f.model);
#ifndef NDEBUG
        CHECK(SeqMutationGuard::ViolationCount() == 0);
#endif
    }
    CHECK(promoted == 1);
    REQUIRE(f.model->GetEffectLayerCount() == 2);
    CHECK(Times(f.model->GetEffectLayer(0)) == std::vector<std::pair<int, int>>{ { 100, 200 } });
    CHECK(f.model->GetEffectLayer(0)->GetEffect(0)->GetSettings().Get("E_TEXTCTRL_Eff_On_Start", "") == "50");
    for (int n = 0; n < strand->GetNodeLayerCount(); ++n) {
        CHECK(strand->GetNodeLayer(n)->GetEffectCount() == 0);
    }
    CHECK(rec.labels == std::vector<std::string>{ "Promote Node Effects" });
    f.Undo().UndoLastStep();
    CHECK(f.Describe() == before);
    CHECK_FALSE(f.Undo().CanUndo());
}

TEST_CASE("Promote Node Effects with nothing to promote changes nothing", "[seq][bulk]") {
    SeqFixture f;
    f.Add(f.layer, "On", 0, 50);
    NodesWith(f, { "E_TEXTCTRL_Eff_On_Start=50", "E_TEXTCTRL_Eff_On_Start=60", "E_TEXTCTRL_Eff_On_Start=50" });
    f.Undo().Clear();
    std::string before = f.Describe();
    CHECK(PromoteNodeEffects(f.se, f.model) == 0);
    // no empty layer is left behind and no undo step is recorded
    CHECK(f.Describe() == before);
    CHECK_FALSE(f.Undo().CanUndo());
}

TEST_CASE("Convert Data To Effects adds through the executor", "[seq][bulk][undo]") {
    SeqFixture f;
    f.Add(f.layer, "On", 0, 50);
    f.Undo().Clear();
    std::string before = f.Describe();
    xlColorVector colors;
    for (int i = 0; i < 10; ++i) {
        colors.push_back(i < 4 ? xlRED : xlBLACK);
    }
    Recorder rec(f.Exec());
    int added = 0;
    {
#ifndef NDEBUG
        GuardCount guard;
#endif
        ScopedCommandBatch batch(f.Exec(), "Convert Data To Effects");
        added = ConvertDataRowToEffects(f.layer, colors, 50, true);
#ifndef NDEBUG
        CHECK(SeqMutationGuard::ViolationCount() == 0);
#endif
    }
    CHECK(added == 1);
    CHECK(Times(f.layer) == std::vector<std::pair<int, int>>{ { 0, 200 } });
    CHECK(rec.labels == std::vector<std::string>{ "Convert Data To Effects" });
    f.Undo().UndoLastStep();
    CHECK(f.Describe() == before);
}

// Apply Preset (iPad): the target effects are replaced by the preset's
// effects as one undo step.

namespace {
struct PresetLine {
    std::string name;
    int start;
    int end;
    int row = 0;
    int layer = 0;
};

std::string PresetData(const std::vector<PresetLine>& lines) {
    std::string out = "CopyFormat1\t0\t" + std::to_string(lines.size()) + "\t0\t0\t-1\tNO_PASTE_BY_CELL\n";
    for (const PresetLine& l : lines) {
        out += l.name + "\tE_TEXTCTRL_Eff_On_Start=50\tC_BUTTON_Palette1=#FF0000\t" + std::to_string(l.start) + "\t" + std::to_string(l.end) + "\t" +
               std::to_string(l.row) + "\t-1000\tNO_PASTE_BY_CELL\tLAYER:" + std::to_string(l.layer) + "\n";
    }
    return out;
}

using Changed = std::map<std::string, std::pair<int, int>>;

// Three models of one layer each, one grid row per layer.
struct PresetFixture : SeqFixture {
    std::vector<ModelElement*> models;
    PresetFixture() {
        SeqMutationGuard::Scope setup;
        models.push_back(model);
        for (const char* name : { "Arch", "Star" }) {
            models.push_back(dynamic_cast<ModelElement*>(se.AddElement(name, "model", true, false, true, false, false)));
            if (models.back()->GetEffectLayerCount() == 0) {
                models.back()->AddEffectLayer();
            }
        }
        se.PopulateRowInformation();
    }
    EffectLayer* Layer(int m, int l = 0) { return models[m]->GetEffectLayer(l); }
    std::vector<EffectLayer*> Rows() {
        std::vector<EffectLayer*> rows;
        for (int i = 0; i < se.GetRowInformationSize(); ++i) {
            Row_Information_Struct* r = se.GetRowInformation(i);
            rows.push_back(r->element->GetEffectLayer(r->layerIndex));
        }
        return rows;
    }
    int RowOf(EffectLayer* l) {
        std::vector<EffectLayer*> rows = Rows();
        auto it = std::find(rows.begin(), rows.end(), l);
        REQUIRE(it != rows.end());
        return (int)(it - rows.begin());
    }
    PresetTarget On(Effect* e) { return { RowOf(e->GetParentEffectLayer()), e->GetStartTimeMS(), e }; }

    // Applies the preset, requires that to be one undo step, and checks that
    // undo restores the state before and redo the state after.
    PresetApplyResult Apply(const std::string& data, const std::vector<PresetTarget>& targets, bool usingLayers = false,
                            const std::string& version = xlights_version_string) {
        Undo().Clear();
        const std::string before = Describe();
        const size_t rowsBefore = Rows().size();
        const unsigned serial = Undo().GetStepSerial();
        Recorder rec(Exec());
        PresetApplyResult r = ApplyPreset(se, data, version, Rows(), targets, usingLayers);
        const std::string after = Describe();
        const size_t rowsAfter = Rows().size();
        CHECK(after != before);
        CHECK(rec.labels == std::vector<std::string>{ "Apply Preset" });
        CHECK(Undo().GetStepSerial() == serial + 1);
        for (int i = 0; i < 2; ++i) {
            Undo().UndoLastStep();
            CHECK(Describe() == before);
            CHECK(Rows().size() == rowsBefore);
            CHECK_FALSE(Undo().CanUndo());
            CHECK(Undo().CanRedo());
            Undo().RedoLastStep();
            CHECK(Describe() == after);
            CHECK(Rows().size() == rowsAfter);
        }
        return r;
    }
};
} // namespace

TEST_CASE("Apply Preset replaces an effect in one undo step", "[seq][bulk][undo][preset]") {
    PresetFixture f;
    Effect* old = f.Add(f.Layer(0), "Bars", 1000, 2000, "E_SLIDER_Bars_BarCount=3", "C_BUTTON_Palette1=#00FF00");
    f.Add(f.Layer(0), "Bars", 3000, 4000);
    PresetApplyResult r = f.Apply(PresetData({ { "On", 500, 900 } }), { f.On(old) });
    CHECK(r.added == 1);
    // the range covers the removed effect too, which is longer
    CHECK(r.changed == Changed{ { "Tree", { 1000, 2000 } } });
    CHECK(Times(f.Layer(0)) == std::vector<std::pair<int, int>>{ { 1000, 1400 }, { 3000, 4000 } });
    CHECK(f.Layer(0)->GetEffect(0)->GetEffectName() == "On");
    CHECK(f.Layer(0)->GetEffect(0)->GetSettingsAsString() == "E_TEXTCTRL_Eff_On_Start=50");
    CHECK(f.Layer(0)->GetEffect(0)->GetPaletteAsString() == "C_BUTTON_Palette1=#FF0000");
}

TEST_CASE("Apply Preset keeps the times and rows of several effects", "[seq][bulk][undo][preset]") {
    PresetFixture f;
    Effect* old = f.Add(f.Layer(0), "Bars", 1000, 2000);
    PresetApplyResult r = f.Apply(PresetData({ { "On", 700, 900, 4 }, { "On", 500, 600, 3 }, { "On", 600, 700, 3 }, { "On", 500, 700, 9 } }), { f.On(old) });
    CHECK(r.added == 3); // the last one's row is below the grid
    CHECK(Times(f.Layer(0)) == std::vector<std::pair<int, int>>{ { 1000, 1100 }, { 1100, 1200 } });
    CHECK(Times(f.Layer(1)) == std::vector<std::pair<int, int>>{ { 1200, 1400 } });
    CHECK(r.changed == Changed{ { "Tree", { 1000, 2000 } }, { "Arch", { 1200, 1400 } } });
}

TEST_CASE("Apply Preset on several targets is one undo step", "[seq][bulk][undo][preset]") {
    PresetFixture f;
    Effect* a = f.Add(f.Layer(0), "Bars", 0, 500);
    Effect* b = f.Add(f.Layer(0), "Bars", 1000, 1500);
    Effect* c = f.Add(f.Layer(2), "Bars", 2000, 2500);
    f.Add(f.Layer(1), "Bars", 0, 500);
    PresetApplyResult r = f.Apply(PresetData({ { "On", 0, 200 }, { "On", 200, 400 } }), { f.On(a), f.On(c), f.On(b) });
    CHECK(r.added == 6);
    CHECK(Times(f.Layer(0)) == std::vector<std::pair<int, int>>{ { 0, 200 }, { 200, 400 }, { 1000, 1200 }, { 1200, 1400 } });
    CHECK(Times(f.Layer(1)) == std::vector<std::pair<int, int>>{ { 0, 500 } });
    CHECK(Times(f.Layer(2)) == std::vector<std::pair<int, int>>{ { 2000, 2200 }, { 2200, 2400 } });
    CHECK(r.changed == Changed{ { "Tree", { 0, 1500 } }, { "Star", { 2000, 2500 } } });
}

TEST_CASE("Apply Preset using layers adds layers that undo removes", "[seq][bulk][undo][preset]") {
    PresetFixture f;
    Effect* a = f.Add(f.Layer(0), "Bars", 0, 500);
    Effect* b = f.Add(f.Layer(1), "Bars", 1000, 1500);
    PresetApplyResult r = f.Apply(PresetData({ { "On", 0, 200, 0, 0 }, { "Bars", 100, 300, 1, 2 } }), { f.On(a), f.On(b) }, true);
    CHECK(r.added == 4);
    for (int m : { 0, 1 }) {
        REQUIRE(f.models[m]->GetEffectLayerCount() == 3);
        CHECK(Times(f.Layer(m, 0)) == std::vector<std::pair<int, int>>{ { m * 1000, m * 1000 + 200 } });
        CHECK(f.Layer(m, 1)->GetEffectCount() == 0);
        CHECK(Times(f.Layer(m, 2)) == std::vector<std::pair<int, int>>{ { m * 1000 + 100, m * 1000 + 300 } });
    }
    CHECK(f.Rows().size() == 7);
}

TEST_CASE("Apply Preset leaves a locked target alone", "[seq][bulk][undo][preset]") {
    PresetFixture f;
    Effect* locked = f.Add(f.Layer(0), "Bars", 1000, 2000, "X_Effect_Locked=True");
    REQUIRE(locked->IsLocked());
    SECTION("the only target") {
        f.Undo().Clear();
        const std::string before = f.Describe();
        PresetApplyResult r = ApplyPreset(f.se, PresetData({ { "On", 0, 200 } }), xlights_version_string, f.Rows(), { f.On(locked) }, false);
        CHECK(r.added == 0);
        CHECK(r.changed.empty());
        CHECK(f.Describe() == before);
        CHECK_FALSE(f.Undo().CanUndo());
    }
    SECTION("another target's preset reaches it") {
        Effect* open = f.Add(f.Layer(0), "Bars", 0, 1000);
        PresetApplyResult r = f.Apply(PresetData({ { "On", 0, 800 }, { "On", 800, 1200 } }), { f.On(open), f.On(locked) });
        CHECK(r.added == 1);
        CHECK(Times(f.Layer(0)) == std::vector<std::pair<int, int>>{ { 0, 800 }, { 1000, 2000 } });
    }
}

TEST_CASE("Apply Preset unlocks the effects of a preset saved from locked ones", "[seq][bulk][undo][preset]") {
    PresetFixture f;
    const std::string data = "CopyFormat1\t0\t1\t0\t0\t-1\tNO_PASTE_BY_CELL\n"
                             "On\tE_TEXTCTRL_Eff_On_Start=50,X_Effect_Locked=True\tC_BUTTON_Palette1=#FF0000\t0\t500\t0\t-1000\tNO_PASTE_BY_CELL\tLAYER:0\n";
    f.Apply(data, { { f.RowOf(f.Layer(0)), 1000 } });
    REQUIRE(f.Layer(0)->GetEffectCount() == 1);
    CHECK_FALSE(f.Layer(0)->GetEffect(0)->IsLocked());
    CHECK(f.Layer(0)->GetEffect(0)->GetSettingsAsString() == "E_TEXTCTRL_Eff_On_Start=50");
}

TEST_CASE("Apply Preset at a time without a target effect is undone", "[seq][bulk][undo][preset]") {
    PresetFixture f;
    PresetApplyResult r = f.Apply(PresetData({ { "On", 100, 200 } }), { { f.RowOf(f.Layer(1)), 700 } });
    CHECK(r.added == 1);
    CHECK(Times(f.Layer(1)) == std::vector<std::pair<int, int>>{ { 700, 800 } });
}

TEST_CASE("Apply Preset with a preset that holds no effects changes nothing", "[seq][bulk][preset]") {
    PresetFixture f;
    Effect* old = f.Add(f.Layer(0), "Bars", 1000, 2000);
    f.Undo().Clear();
    const std::string before = f.Describe();
    for (const std::string& data : { std::string(), PresetData({}), std::string("On\tx"), PresetData({ { "On", 500, 500 } }) }) {
        CHECK(ApplyPreset(f.se, data, xlights_version_string, f.Rows(), { f.On(old) }, false).changed.empty());
    }
    CHECK(f.Describe() == before);
    CHECK_FALSE(f.Undo().CanUndo());
}

TEST_CASE("Apply Preset takes a target that is listed twice once", "[seq][bulk][undo][preset]") {
    PresetFixture f;
    Effect* old = f.Add(f.Layer(0), "Bars", 1000, 2000);
    PresetApplyResult r = f.Apply(PresetData({ { "On", 0, 500 } }), { f.On(old), f.On(old) });
    CHECK(r.added == 1);
    CHECK(Times(f.Layer(0)) == std::vector<std::pair<int, int>>{ { 1000, 1500 } });
}

TEST_CASE("Apply Preset brings the settings of an older preset up to date", "[seq][bulk][undo][preset]") {
    const std::string old = "CopyFormat1\t0\t1\t0\t0\t-1\tNO_PASTE_BY_CELL\n"
                            "Circles\tE_CHECKBOX_Circles_Bubbles=1\tC_BUTTON_Palette1=#FF0000\t0\t500\t0\t-1000\tNO_PASTE_BY_CELL\tLAYER:0\n";
    PresetFixture f;
    const PresetTarget target{ f.RowOf(f.Layer(0)), 1000 };
    auto oldBubbles = [&]() { return f.Layer(0)->GetEffect(0)->GetSettings().GetBool("E_CHECKBOX_Circles_Pre_2027_01_Bubbles"); };
    SECTION("saved by an older version") {
        f.Apply(old, { target }, false, "2026.24.1");
        CHECK(oldBubbles());
    }
    SECTION("saved without a version, using layers") {
        f.Apply(old, { target }, true, "");
        CHECK(oldBubbles());
    }
    SECTION("saved by this version") {
        f.Apply(old, { target });
        CHECK_FALSE(oldBubbles());
    }
}

// The iPad undoes a delete or a move to another row outside UndoManager: it
// adds the effect again, unrecorded. Older recorded steps must still find it.
TEST_CASE("Undo of Apply Preset finds an effect that was deleted and put back", "[seq][bulk][undo][preset]") {
    PresetFixture f;
    Effect* old = f.Add(f.Layer(0), "Bars", 1000, 2000);
    f.Undo().Clear();
    const std::string before = f.Describe();
    ApplyPreset(f.se, PresetData({ { "On", 0, 500 } }), xlights_version_string, f.Rows(), { f.On(old) }, false);
    const std::string after = f.Describe();
    Effect* added = f.Layer(0)->GetEffect(0);
    const SeqObjectId uid = added->GetUid();
    const EffectState state = EffectState::Of(*added);
    auto put = [&](EffectLayer* layer, SeqObjectId as) {
        return f.Exec().AddEffect(layer, state.name, state.settings, state.palette, state.startTimeMS, state.endTimeMS, 0, false, false, as);
    };

    REQUIRE(f.Exec().DeleteEffect(added, false));
    SECTION("deleted") {}
    SECTION("moved to another row") {
        Effect* moved = put(f.Layer(1), kNoSeqObjectId);
        REQUIRE(moved != nullptr);
        CHECK(moved->GetUid() != uid);
        REQUIRE(f.Exec().DeleteEffect(moved, false));
    }
    REQUIRE(put(f.Layer(0), uid) != nullptr);
    CHECK(f.Describe() == after);

    f.Undo().UndoLastStep();
    CHECK(f.Describe() == before);
    f.Undo().RedoLastStep();
    CHECK(f.Describe() == after);
}

TEST_CASE("Redo of Apply Preset survives the host undoing an earlier edit of its own", "[seq][bulk][undo][preset]") {
    PresetFixture f;
    Effect* old = f.Add(f.Layer(0), "Bars", 1000, 2000);
    const SeqObjectId uid = old->GetUid();
    f.Undo().Clear();
    auto setBars = [&](const std::string& count) {
        REQUIRE(f.Exec().SetEffectSetting(f.Layer(0)->GetEffectFromUid(uid), "E_SLIDER_Bars_BarCount", count, false));
    };
    setBars("1");
    const std::string start = f.Describe();
    setBars("2");
    ApplyPreset(f.se, PresetData({ { "On", 0, 500 } }), xlights_version_string, f.Rows(), { f.On(old) }, false);
    const std::string after = f.Describe();

    f.Undo().UndoLastStep();
    f.Undo().SetHostReplaying(true);
    setBars("1");
    f.Undo().SetHostReplaying(false);
    CHECK(f.Describe() == start);
    REQUIRE(f.Undo().CanRedo());

    SECTION("redone") {
        f.Undo().SetHostReplaying(true);
        setBars("2");
        f.Undo().SetHostReplaying(false);
        REQUIRE(f.Undo().CanRedo());
        f.Undo().RedoLastStep();
        CHECK(f.Describe() == after);
    }
    SECTION("a new edit still drops it") {
        setBars("3");
        CHECK_FALSE(f.Undo().CanRedo());
    }
}
