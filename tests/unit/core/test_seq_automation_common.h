#pragma once

// Shared fixture for the SeqAutomation command tests
// (test_seq_automation_*.cpp): a headless show with a 3x4 matrix "Grid" (one
// submodel "Top", so it also has strand rows), a single line "Line", a group
// "All", and a sequence at 40 fps (25 ms frames) holding model rows for
// "Grid" and "Line". Commands run through RunSeqAutomation exactly as the
// automation transports call them.

#include <catch2/catch_test_macros.hpp>

#include "support/TempDir.h"
#include "render/CommandExecutor.h"
#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "render/HeadlessRenderContext.h"
#include "render/SeqAutomation.h"
#include "collab/CollabController.h"
#include "render/SeqAutomationConsent.h"
#include "render/SeqAutomationInternal.h"
#include "render/SequenceCommands.h"
#include "render/SequenceElements.h"
#include "render/SequenceMutationGuard.h"
#include "render/SequenceViewManager.h"
#include "render/UndoManager.h"
#include "utils/FileUtils.h"

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace seqauto_test {

using nlohmann::json;

struct FixFileReset {
    ~FixFileReset() {
        FileUtils::SetFixFileShowDir("");
        FileUtils::SetFixFileDirectories({});
        FileUtils::ClearNonExistentFiles();
    }
};

struct AutoShow {
    TempDir dir;
    FixFileReset reset;
    AutoShow() {
        dir.Write("xlights_networks.xml", "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xrgb version=\"2\"/>\n");
        dir.Write("xlights_rgbeffects.xml",
                  "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xrgb>\n<models>\n"
                  "<model name=\"Grid\" DisplayAs=\"Matrix\" StartChannel=\"1\" NumStrings=\"3\" NodesPerString=\"4\" StrandsPerString=\"1\">"
                  "<subModel name=\"Top\" layout=\"horizontal\" type=\"ranges\" bufferstyle=\"Default\" line0=\"1-2\"/></model>\n"
                  "<model name=\"Line\" DisplayAs=\"Single Line\" StartChannel=\"100\" NumStrings=\"1\" NodesPerString=\"4\"/>\n"
                  "</models>\n<modelGroups>\n"
                  "<modelGroup name=\"All\" models=\"Grid,Line\" layout=\"minimalGrid\" GridSize=\"400\" selected=\"0\"/>\n"
                  "</modelGroups>\n</xrgb>\n");
    }
};

struct TestHost : ISeqAutomationHost {
    HeadlessRenderContext& ctx;
    int durationMS = 60000;
    bool open = true;
    bool collabClient = false;
    PhonemeDictionary* phonemes = nullptr;
    int afterEdits = 0;
    bool lastRowsChanged = false;
    int undoRedoCalls = 0;
    // Consent
    bool requireConsent = false;
    bool canPrompt = true;
    SeqAutomationSessions* sessions = nullptr;
    std::vector<std::string> prompted; // request ids shown to the "user"
    int64_t now = 1000000;
    std::string sequenceFile = "/show/Test.xsq";

    explicit TestHost(HeadlessRenderContext& c) : ctx(c) {}
    xLightsShowContext& Show() override { return ctx; }
    bool HasOpenSequence() const override { return open; }
    int SequenceDurationMS() const override { return durationMS; }
    std::string SequenceName() const override { return "Test"; }
    void AfterEdit(bool rowsChanged) override {
        ++afterEdits;
        lastRowsChanged = rowsChanged;
    }
    bool UndoRedo(bool redo) override {
        ++undoRedoCalls;
        return ISeqAutomationHost::UndoRedo(redo);
    }
    PhonemeDictionary* Phonemes() override { return phonemes; }
    bool IsCollabClient() const override { return collabClient; }
    std::string SequenceFile() const override { return sequenceFile; }
    bool RequiresConsent() const override { return requireConsent; }
    SeqAutomationSessions* Sessions() override { return sessions; }
    bool PromptForConsent(const EditSessionRequest& request) override {
        if (!canPrompt) return false;
        prompted.push_back(request.id);
        return true;
    }
    int64_t NowMS() const override { return now; }
    std::vector<Collab::SequenceChange> applied;
    std::string busy;
    void EditsApplied(const Collab::SequenceChange& change) override { applied.push_back(change); }
    std::string BusyReason() const override { return busy; }
    std::vector<std::vector<std::string>> importedVideos;
    void ImportedVideos(const std::vector<std::string>& files) override { importedVideos.push_back(files); }
};

struct AutoRenderContext : HeadlessRenderContext {
    bool abortSucceeds = true;
    bool AbortRender(int maxTimeMs = 60000) override {
        return abortSucceeds && HeadlessRenderContext::AbortRender(maxTimeMs);
    }
};

struct AutoFixture {
    AutoShow show;
    AutoRenderContext ctx;
    SequenceElements& se;
    TestHost host;

    AutoFixture() : se(ctx.GetSequenceElements()), host(ctx) {
        REQUIRE(ctx.LoadShowFolder(show.dir.path.string()));
        se.SetViewsManager(&ctx._sequenceViewManager);
        se.SetFrequency(40);
        AddModelRow("Grid");
        AddModelRow("Line");
    }

    ModelElement* AddModelRow(const std::string& name) {
        SeqMutationGuard::Scope setup;
        auto* m = dynamic_cast<ModelElement*>(se.AddElement(name, "model", true, false, false, false, false));
        REQUIRE(m != nullptr);
        if (m->GetEffectLayerCount() == 0) {
            m->AddEffectLayer();
        }
        return m;
    }
    TimingElement* AddTimingRow(const std::string& name, int layers = 1) {
        SeqMutationGuard::Scope setup;
        auto* t = dynamic_cast<TimingElement*>(se.AddElement(se.GetNumberOfTimingElements(), name, "timing", true, false, false, false, false));
        REQUIRE(t != nullptr);
        while ((int)t->GetEffectLayerCount() < layers) {
            t->AddEffectLayer();
        }
        return t;
    }
    // Seeds an effect directly (not through the executor: no undo step).
    Effect* Seed(const std::string& row, int layer, const std::string& name, int start, int end,
                 const std::string& settings = "", const std::string& palette = "") {
        SeqMutationGuard::Scope setup;
        Element* el = se.GetElement(row);
        REQUIRE(el != nullptr);
        while ((int)el->GetEffectLayerCount() <= layer) {
            el->AddEffectLayer();
        }
        Effect* e = el->GetEffectLayer(layer)->AddEffect(0, name, settings, palette, start, end, 0, false);
        REQUIRE(e != nullptr);
        return e;
    }

    SeqAutomationResult Run(const std::string& cmd, const json& args = json::object()) {
        auto r = RunSeqAutomation(host, cmd, args);
        REQUIRE(r.has_value());
        return *r;
    }
    std::string Describe(bool ids = true) const { return DescribeSequence(se, ids); }
    UndoManager& Undo() { return se.get_undo_mgr(); }
    uint64_t History() { return se.get_undo_mgr().GetHistorySerial(); }

    struct UndoState {
        bool canUndo = false;
        std::string label;
        bool operator==(const UndoState&) const = default;
    };
    UndoState Undoable() { return { Undo().CanUndo(), Undo().CanUndo() ? Undo().GetUndoString() : std::string() }; }

    // A failed command must leave the document and the undo stack as they
    // were (a rolled-back step may still bump the history serial).
    void RequireNoChange(const SeqAutomationResult& r, const std::string& before, const UndoState& undoBefore) {
        INFO(r.body.dump());
        REQUIRE(r.code >= 400);
        REQUIRE(r.body.value("worked", true) == false);
        REQUIRE(Describe() == before);
        REQUIRE(Undoable() == undoBefore);
    }
};

inline std::string Uid(const Effect* e) {
    return SeqAuto::UidString(e->GetUid());
}

} // namespace seqauto_test
