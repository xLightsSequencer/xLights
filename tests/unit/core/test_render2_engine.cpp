#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <functional>
#include <mutex>
#include <set>
#include <chrono>
#include <thread>

#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "render/GPURenderUtils.h"
#include "render/IRenderProgressSink.h"
#include "models/Model.h"
#include "render/PixelBuffer.h"
#include "render/RenderBuffer.h"
#include "render/RenderEngine.h"
#include "render/RenderProgressInfo.h"
#include "render/SequenceElements.h"
#include "render/SequenceMutationGuard.h"
#include "utils/UtilClasses.h"

#include "test_render_common.h"


using namespace renderhelp;

namespace {

using Rgb = Rendered::Rgb;
const Rgb kBlack{ 0, 0, 0 };
const Rgb kRed{ 255, 0, 0 };
const Rgb kGreen{ 0, 255, 0 };
const Rgb kBlue{ 0, 0, 255 };

bool WaitDone(HeadlessRenderContext& ctx, int timeoutMs = 60000) {
    auto start = std::chrono::steady_clock::now();
    while (!ctx.IsRenderDone()) {
        if (std::chrono::steady_clock::now() - start > std::chrono::milliseconds(timeoutMs)) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return true;
}

void FillAll(SequenceData& sd, uint8_t v) {
    for (unsigned f = 0; f < sd.NumFrames(); ++f) {
        for (unsigned c = 0; c < sd.NumChannels(); ++c) sd[f][c] = v;
    }
}

Effect* FirstEffect(HeadlessRenderContext& ctx, const std::string& model, int layer = 0) {
    Element* el = ctx._sequenceElements.GetElement(model);
    REQUIRE(el != nullptr);
    EffectLayer* l = el->GetEffectLayer(layer);
    REQUIRE(l != nullptr);
    REQUIRE(l->GetEffectCount() > 0);
    return l->GetEffect(0);
}

void ResetDirty(HeadlessRenderContext& ctx) {
    for (size_t i = 0; i < ctx._sequenceElements.GetElementCount(); ++i) {
        Element* el = ctx._sequenceElements.GetElement(i);
        int changes, st, ed;
        el->GetAndResetDirtyRange(changes, st, ed);
    }
}

ShowSpec TwoModels() {
    ShowSpec s;
    s.models = SingleLine("A", 1, 2) + SingleLine("B", 7, 2);
    s.modelElements = { "A", "B" };
    s.effects.push_back(Eff("A", 0, "On", 0, 1000, Pal("#FF0000")));
    s.effects.push_back(Eff("B", 0, "On", 0, 1000, Pal("#00FF00")));
    return s;
}

struct CountingSink : IRenderProgressSink {
    std::atomic<int>* setups;
    std::atomic<int>* completes;
    CountingSink(std::atomic<int>* s, std::atomic<int>* c) : setups(s), completes(c) {}
    void SetupJobProgress(IRenderJobStatus*) override { ++*setups; }
    void OnRenderSetupComplete() override { ++*completes; }
};

} // namespace

TEST_CASE("Partial render with clear only rewrites its frame range", "[render2][engine]") {
    Show show(TwoModels());
    REQUIRE(show.result.rendered);
    auto& sd = show.ctx->_seqData;
    FillAll(sd, 0x11);
    auto* eng = show.ctx->_renderEngine.get();
    REQUIRE(eng != nullptr);
    std::atomic<int> cbCount{ 0 };
    eng->Render(show.ctx->_sequenceElements, sd, eng->GetRenderTree().GetModels(), {}, 5, 9, nullptr, true,
                [&cbCount](bool) { ++cbCount; });
    REQUIRE(WaitDone(*show.ctx));
    CHECK(cbCount == 1);
    show.Capture();
    for (unsigned f = 0; f < 20; ++f) {
        INFO("frame " << f);
        if (f >= 5 && f <= 9) {
            CHECK(show.result.rgb(f, 0) == kRed);
            CHECK(show.result.rgb(f, 2) == kGreen);
        } else {
            CHECK(show.result.rgb(f, 0) == Rgb{ 0x11, 0x11, 0x11 });
            CHECK(show.result.rgb(f, 2) == Rgb{ 0x11, 0x11, 0x11 });
        }
    }
}

TEST_CASE("Full render with clear zeroes channels no model writes", "[render2][engine]") {
    // A on channels 1-6, B on 10-15: 7-9 belong to no model, so only the clear
    // can change them.
    ShowSpec spec;
    spec.models = SingleLine("A", 1, 2) + SingleLine("B", 10, 2);
    spec.modelElements = { "A", "B" };
    spec.effects.push_back(Eff("A", 0, "On", 0, 1000, Pal("#FF0000")));
    spec.effects.push_back(Eff("B", 0, "On", 0, 1000, Pal("#00FF00")));
    Show show(spec);
    REQUIRE(show.result.rendered);
    auto& sd = show.ctx->_seqData;
    REQUIRE(sd.NumChannels() >= 15);
    FillAll(sd, 0x11);
    auto* eng = show.ctx->_renderEngine.get();
    REQUIRE(eng != nullptr);
    eng->Render(show.ctx->_sequenceElements, sd, eng->GetRenderTree().GetModels(), {}, 0, (int)sd.NumFrames() - 1, nullptr, true,
                [](bool) {});
    REQUIRE(WaitDone(*show.ctx));
    show.Capture();
    for (unsigned f = 0; f < sd.NumFrames(); ++f) {
        INFO("frame " << f);
        CHECK(show.result.rgb(f, 0) == kRed);
        CHECK(show.result.rgb(f, 2) == kBlack);
        CHECK(show.result.rgb(f, 3) == kGreen);
    }
}

TEST_CASE("Full re-render with clear drops output from an effect that was shortened", "[render2][engine]") {
    // The iPad's RenderAll re-renders the whole sequence with clear=true into
    // the data the previous render filled.
    Show show(TwoModels());
    REQUIRE(show.result.rendered);
    for (unsigned f = 0; f < 20; ++f) REQUIRE(show.result.rgb(f, 0) == kRed);
    FirstEffect(*show.ctx, "A")->SetEndTimeMS(500);
    auto& sd = show.ctx->_seqData;
    auto* eng = show.ctx->_renderEngine.get();
    REQUIRE(eng != nullptr);
    eng->Render(show.ctx->_sequenceElements, sd, eng->GetRenderTree().GetModels(), {}, 0, (int)sd.NumFrames() - 1, nullptr, true,
                [](bool) {});
    REQUIRE(WaitDone(*show.ctx));
    show.Capture();
    for (unsigned f = 0; f < 20; ++f) {
        INFO("frame " << f);
        CHECK(show.result.rgb(f, 0) == (f < 10 ? kRed : kBlack));
        CHECK(show.result.rgb(f, 2) == kGreen);
    }
}

TEST_CASE("Partial render clamps an out of range frame range", "[render2][engine]") {
    Show show(TwoModels());
    REQUIRE(show.result.rendered);
    auto& sd = show.ctx->_seqData;
    FillAll(sd, 0);
    auto* eng = show.ctx->_renderEngine.get();
    eng->Render(show.ctx->_sequenceElements, sd, eng->GetRenderTree().GetModels(), {}, -10, 500, nullptr, true, [](bool) {});
    REQUIRE(WaitDone(*show.ctx));
    show.Capture();
    CHECK(show.result.rgb(0, 0) == kRed);
    CHECK(show.result.rgb(19, 2) == kGreen);
}

TEST_CASE("Restricted render only touches the restricted model's channels", "[render2][engine]") {
    Show show(TwoModels());
    REQUIRE(show.result.rendered);
    auto& sd = show.ctx->_seqData;
    FillAll(sd, 0x11);
    auto* eng = show.ctx->_renderEngine.get();
    std::list<Model*> restrict{ show.ctx->AllModels["B"] };
    REQUIRE(restrict.front() != nullptr);
    eng->Render(show.ctx->_sequenceElements, sd, eng->GetRenderTree().GetModels(), restrict, 0, 19, nullptr, true, [](bool) {});
    REQUIRE(WaitDone(*show.ctx));
    show.Capture();
    CHECK(show.result.rgb(4, 0) == Rgb{ 0x11, 0x11, 0x11 });
    CHECK(show.result.rgb(4, 1) == Rgb{ 0x11, 0x11, 0x11 });
    CHECK(show.result.rgb(4, 2) == kGreen);
    CHECK(show.result.rgb(4, 3) == kGreen);
}

TEST_CASE("Restricted clear render blanks a model with no effects", "[render2][engine]") {
    ShowSpec s;
    s.models = SingleLine("A", 1, 2) + SingleLine("B", 7, 2);
    s.modelElements = { "A", "B" };
    s.effects.push_back(Eff("A", 0, "On", 0, 1000, Pal("#FF0000")));
    Show show(s);
    REQUIRE(show.result.rendered);
    auto& sd = show.ctx->_seqData;
    auto* eng = show.ctx->_renderEngine.get();
    std::list<Model*> restrict{ show.ctx->AllModels["B"] };

    SECTION("clear") {
        FillAll(sd, 0x22);
        eng->Render(show.ctx->_sequenceElements, sd, eng->GetRenderTree().GetModels(), restrict, 0, 19, nullptr, true, [](bool) {});
        REQUIRE(WaitDone(*show.ctx));
        show.Capture();
        CHECK(show.result.rgb(3, 2) == kBlack);
        CHECK(show.result.rgb(3, 0) == Rgb{ 0x22, 0x22, 0x22 });
    }
    SECTION("no clear leaves it alone") {
        FillAll(sd, 0x22);
        eng->Render(show.ctx->_sequenceElements, sd, eng->GetRenderTree().GetModels(), restrict, 0, 19, nullptr, false, [](bool) {});
        REQUIRE(WaitDone(*show.ctx));
        show.Capture();
        CHECK(show.result.rgb(3, 2) == Rgb{ 0x22, 0x22, 0x22 });
    }
}

TEST_CASE("Render reports each job to the progress sink", "[render2][engine]") {
    Show show(TwoModels());
    REQUIRE(show.result.rendered);
    auto* eng = show.ctx->_renderEngine.get();
    std::atomic<int> setups{ 0 }, completes{ 0 };
    std::atomic<int> timerStarts{ 0 };
    std::atomic<int> allDone{ 0 };
    eng->SetOnRenderStatusTimerStart([&] { ++timerStarts; });
    eng->SetOnAllRenderJobsComplete([&] { ++allDone; });
    eng->Render(show.ctx->_sequenceElements, show.ctx->_seqData, eng->GetRenderTree().GetModels(), {}, 0, 19,
                std::make_unique<CountingSink>(&setups, &completes), true, [](bool) {});
    REQUIRE(WaitDone(*show.ctx));
    CHECK(timerStarts == 1);
    CHECK(setups == 2);
    CHECK(completes == 1);
    eng->SetOnRenderStatusTimerStart(nullptr);
    eng->SetOnAllRenderJobsComplete(nullptr);
}

TEST_CASE("Render with nothing to do completes immediately", "[render2][engine]") {
    ShowSpec s;
    s.effects.clear();
    s.effects.push_back(Eff("M", 0, "On", 0, 1000, Pal("#FF0000")));
    Show show(s);
    REQUIRE(show.result.rendered);
    auto* eng = show.ctx->_renderEngine.get();
    std::atomic<int> cb{ 0 };
    // no models at all
    eng->Render(show.ctx->_sequenceElements, show.ctx->_seqData, {}, {}, 0, 19, nullptr, true, [&cb](bool) { ++cb; });
    REQUIRE(WaitDone(*show.ctx));
    CHECK(cb == 1);
    show.Capture();
    CHECK(show.result.rgb(3, 0) == kRed);
}

TEST_CASE("RenderEffectForModel re-renders the edited time span", "[render2][engine]") {
    Show show(TwoModels());
    REQUIRE(show.result.rendered);
    Effect* e = FirstEffect(*show.ctx, "A");
    e->SetPalette("C_BUTTON_Palette1=#0000FF,C_CHECKBOX_Palette1=1");
    // forget the dirty range the edit recorded so only the asked-for span renders
    ResetDirty(*show.ctx);
    show.ctx->RenderEffectForModel("A", 0, 400, false);
    REQUIRE(WaitDone(*show.ctx));
    show.Capture();
    for (unsigned f = 0; f <= 8; ++f) CHECK(show.result.rgb(f, 0) == kBlue);
    for (unsigned f = 9; f < 20; ++f) CHECK(show.result.rgb(f, 0) == kRed);
    for (unsigned f = 0; f < 20; ++f) CHECK(show.result.rgb(f, 2) == kGreen);
}

TEST_CASE("RenderEffectForModel widens to the element's dirty range", "[render2][engine]") {
    Show show(TwoModels());
    REQUIRE(show.result.rendered);
    ResetDirty(*show.ctx);
    // the edit marks the whole effect (0-1000ms) dirty on A
    FirstEffect(*show.ctx, "A")->SetPalette("C_BUTTON_Palette1=#0000FF,C_CHECKBOX_Palette1=1");
    show.ctx->RenderEffectForModel("A", 0, 100, false);
    REQUIRE(WaitDone(*show.ctx));
    show.Capture();
    for (unsigned f = 0; f < 20; ++f) CHECK(show.result.rgb(f, 0) == kBlue);
    // the dirty range was consumed by the render
    int st, ed;
    show.ctx->_sequenceElements.GetElement("A")->GetDirtyRange(st, ed);
    CHECK(st == -1);
}

TEST_CASE("RenderEffectForModel ignores unknown models and suspended renders", "[render2][engine]") {
    Show show(TwoModels());
    REQUIRE(show.result.rendered);
    Effect* e = FirstEffect(*show.ctx, "A");
    e->SetPalette("C_BUTTON_Palette1=#0000FF,C_CHECKBOX_Palette1=1");
    show.ctx->RenderEffectForModel("NoSuchModel", 0, 1000, false);
    auto* eng = show.ctx->_renderEngine.get();
    eng->RenderEffectForModel("A", 0, 1000, show.ctx->_sequenceElements, show.ctx->_seqData, true, show.ctx->modelsChangeCount);
    REQUIRE(WaitDone(*show.ctx));
    show.Capture();
    CHECK(show.result.rgb(5, 0) == kRed);
}

TEST_CASE("RenderEffectForModel extends to a persistent effect at the edit end", "[render2][engine]") {
    ShowSpec s;
    s.effects.push_back(Eff("M", 0, "On", 0, 500, Pal("#FF0000")));
    s.effects.push_back(Eff("M", 0, "On", 500, 1000, Pal("#00FF00"), "B_CHECKBOX_OverlayBkg=1"));
    Show show(s);
    REQUIRE(show.result.rendered);
    CHECK(show.result.rgb(15, 0) == kGreen);
    FillAll(show.ctx->_seqData, 0);
    ResetDirty(*show.ctx);
    // the edit ends where the persistent effect starts, so its whole span is redone
    show.ctx->RenderEffectForModel("M", 0, 500, false);
    REQUIRE(WaitDone(*show.ctx));
    show.Capture();
    CHECK(show.result.rgb(2, 0) == kRed);
    CHECK(show.result.rgb(19, 0) == kGreen);
}

TEST_CASE("RenderDirtyModels renders only the changed model and range", "[render2][engine]") {
    Show show(TwoModels());
    REQUIRE(show.result.rendered);
    auto* eng = show.ctx->_renderEngine.get();
    ResetDirty(*show.ctx);

    SECTION("nothing dirty renders nothing") {
        FillAll(show.ctx->_seqData, 0x33);
        eng->RenderDirtyModels(show.ctx->_sequenceElements, show.ctx->_seqData, false, show.ctx->modelsChangeCount);
        REQUIRE(WaitDone(*show.ctx));
        show.Capture();
        CHECK(show.result.rgb(5, 0) == Rgb{ 0x33, 0x33, 0x33 });
    }
    SECTION("an edited effect is re-rendered") {
        FillAll(show.ctx->_seqData, 0x33);
        Effect* e = FirstEffect(*show.ctx, "A");
        e->SetPalette("C_BUTTON_Palette1=#0000FF,C_CHECKBOX_Palette1=1");
        int st, ed;
        show.ctx->_sequenceElements.GetElement("A")->GetDirtyRange(st, ed);
        CHECK(st == 0);
        CHECK(ed == 1000);
        eng->RenderDirtyModels(show.ctx->_sequenceElements, show.ctx->_seqData, false, show.ctx->modelsChangeCount);
        REQUIRE(WaitDone(*show.ctx));
        show.Capture();
        CHECK(show.result.rgb(5, 0) == kBlue);
        CHECK(show.result.rgb(5, 2) == Rgb{ 0x33, 0x33, 0x33 });
    }
    SECTION("suspended does nothing") {
        FillAll(show.ctx->_seqData, 0x33);
        FirstEffect(*show.ctx, "A")->SetPalette("C_BUTTON_Palette1=#0000FF,C_CHECKBOX_Palette1=1");
        eng->RenderDirtyModels(show.ctx->_sequenceElements, show.ctx->_seqData, true, show.ctx->modelsChangeCount);
        REQUIRE(WaitDone(*show.ctx));
        show.Capture();
        CHECK(show.result.rgb(5, 0) == Rgb{ 0x33, 0x33, 0x33 });
    }
}

TEST_CASE("ExportModelData copies one model's channels", "[render2][engine]") {
    Show show(TwoModels());
    REQUIRE(show.result.rendered);
    auto* eng = show.ctx->_renderEngine.get();
    auto exp = eng->ExportModelData("B", show.ctx->_seqData);
    REQUIRE(exp.data != nullptr);
    CHECK(exp.chansPerNode == 3);
    CHECK(exp.data->NumFrames() == 20);
    CHECK(exp.data->NumChannels() == 6);
    for (unsigned f : { 0u, 19u }) {
        CHECK((*exp.data)[f][0] == 0);
        CHECK((*exp.data)[f][1] == 255);
        CHECK((*exp.data)[f][2] == 0);
        CHECK((*exp.data)[f][4] == 255);
    }
    CHECK(eng->ExportModelData("Missing", show.ctx->_seqData).data == nullptr);
}

TEST_CASE("Render tree lists every model and rebuilds on change", "[render2][engine]") {
    ShowSpec s;
    s.models = SingleLine("A", 1, 2) + SingleLine("B", 7, 2);
    s.groups = R"(<modelGroup name="G" models="A,B"/>)";
    s.modelElements = { "A", "B", "G" };
    s.effects.push_back(Eff("G", 0, "On", 0, 1000, Pal("#FF0000")));
    Show show(s);
    REQUIRE(show.result.rendered);
    auto* eng = show.ctx->_renderEngine.get();
    auto models = eng->GetRenderTree().GetModels();
    std::set<std::string> names;
    for (auto* m : models) names.insert(m->GetName());
    CHECK(names.count("A") == 1);
    CHECK(names.count("B") == 1);
    CHECK(names.count("G") == 1);
    unsigned before = eng->GetRenderTree().renderTreeChangeCount;
    eng->BuildRenderTree(show.ctx->_sequenceElements, show.ctx->modelsChangeCount + 1);
    CHECK(eng->GetRenderTree().renderTreeChangeCount == before + 1);
    CHECK(eng->GetRenderTree().renderTreeChangeCount != before);
    CHECK(eng->GetRenderTree().GetModels().size() == models.size());
}

TEST_CASE("Rendering a group's member alone gives the group's colour on its nodes", "[render2][engine]") {
    ShowSpec s;
    s.models = SingleLine("A", 1, 2) + SingleLine("B", 7, 2);
    s.groups = R"(<modelGroup name="G" models="A,B"/>)";
    s.modelElements = { "A", "B", "G" };
    s.effects.push_back(Eff("G", 0, "On", 0, 1000, Pal("#FF0000")));
    Show show(s);
    REQUIRE(show.result.rendered);
    FillAll(show.ctx->_seqData, 0);
    show.ctx->RenderEffectForModel("G", 0, 1000, false);
    REQUIRE(WaitDone(*show.ctx));
    show.Capture();
    for (unsigned n = 0; n < 4; ++n) CHECK(show.result.rgb(10, n) == kRed);
}

TEST_CASE("Aborting a long render stops it and leaves the engine usable", "[render2][engine]") {
    ShowSpec small;
    small.models = Matrix("M", 1, 64, 64);
    small.durationMs = 100;
    small.effects.push_back(Eff("M", 0, "On", 0, 100, Pal("#FF0000")));
    Show show(small);
    REQUIRE(show.result.rendered);

    ShowSpec s = small;
    s.durationMs = 30000;
    s.effects.clear();
    s.effects.push_back(Eff("M", 0, "Plasma", 0, 30000, Pal("#FF0000", "#00FF00"), "B_SLIDER_Blur=8"));
    REQUIRE(show.ctx->OpenSequence(show.dir.Write("long.xsq", BuildXsq(s))));
    auto* eng = show.ctx->_renderEngine.get();
    REQUIRE(eng != nullptr);
    eng->BuildRenderTree(show.ctx->_sequenceElements, show.ctx->modelsChangeCount);
    eng->ResetAbortedRenderJobs();
    std::atomic<int> calls{ 0 };
    std::atomic<bool> aborted{ false };
    eng->Render(show.ctx->_sequenceElements, show.ctx->_seqData, eng->GetRenderTree().GetModels(), {}, 0,
                (int)show.ctx->_seqData.NumFrames() - 1, nullptr, true, [&](bool a) { aborted = a; ++calls; });
    // Wait for the pool to finish the setup and publish the jobs, so the abort
    // stops running jobs rather than a batch that has not started.
    int batches = 0, rows = 0;
    for (int i = 0; i < 2000 && rows == 0; ++i) {
        batches = 0;
        show.ctx->ForEachRenderProgress([&](RenderProgressInfo* rpi) {
            ++batches;
            rows = rpi->numRows.load();
        });
        if (rows == 0) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(batches == 1);
    REQUIRE(rows == 1);
    CHECK_FALSE(eng->IsRenderDone());
    eng->LogUnfinishedRenderJobs("test");
    eng->CheckForStalledRender();
    CHECK(show.ctx->AbortRender(30000));
    CHECK(show.ctx->IsRenderDone());
    CHECK(calls == 1);
    CHECK(aborted);
    CHECK(eng->GetAbortedRenderJobs() > 0);
    // the last frame was cleared by the setup and never reached
    CHECK(show.ctx->_seqData[(int)show.ctx->_seqData.NumFrames() - 1][0] == 0);

    // still renders afterwards
    eng->Render(show.ctx->_sequenceElements, show.ctx->_seqData, eng->GetRenderTree().GetModels(), {}, 0, 1, nullptr, true, [](bool) {});
    REQUIRE(WaitDone(*show.ctx));
    show.Capture();
    bool lit = false;
    for (unsigned n = 0; n < 64 * 64; ++n) {
        auto c = show.result.rgb(0, n);
        if (c.r || c.g || c.b) lit = true;
    }
    CHECK(lit);
}

TEST_CASE("Show context resolves show and media relative paths", "[render2][engine]") {
    Show show(TwoModels());
    REQUIRE(show.result.loaded);
    auto& ctx = *show.ctx;
    const std::string dir = ctx.showDirectory;
    const std::string sep = dir.substr(dir.size() - 1) == "/" ? "" : "/";
    CHECK(ctx.IsInShowFolder(dir + sep + "images/a.png"));
    CHECK_FALSE(ctx.IsInShowFolder("/elsewhere/a.png"));
    ctx.mediaDirectories = { "/media/one", "/media/two" };
    CHECK(ctx.IsInShowOrMediaFolder("/media/two/b.png"));
    CHECK(ctx.IsInShowOrMediaFolder(dir + sep + "c.png"));
    CHECK_FALSE(ctx.IsInShowOrMediaFolder("/media/three/b.png"));
    CHECK(ctx.MakeRelativePath(dir + "/sub/x.png") == "sub/x.png");
    CHECK(ctx.MakeRelativePath("/other/x.png") == "/other/x.png");
    CHECK(ctx.MakeRelativePath(dir) == dir);
    // nothing in flight
    int batches = 0;
    ctx.ForEachRenderProgress([&](RenderProgressInfo*) { ++batches; });
    CHECK(batches == 0);
    ctx.ForEachRenderProgress(nullptr);
}

TEST_CASE("SignalAbort on an idle engine is harmless", "[render2][engine]") {
    Show show(TwoModels());
    REQUIRE(show.result.rendered);
    auto* eng = show.ctx->_renderEngine.get();
    eng->SignalAbort();
    eng->CheckForStalledRender();
    eng->LogUnfinishedRenderJobs("test");
    CHECK(eng->IsRenderDone());
    CHECK(RenderEngine::RecommendedPoolSize() >= 1);
}

namespace {

// A GPU backend whose blur output on row "D" lands when the buffer is next
// waited on, the way the Vulkan Shader effect's readback does.  It also plays
// the effect edit that races a render: while D renders frame 0 it moves D's
// effect out of the sequence, so D's gate no longer waits for row "U", which
// it holds inside its own blur.  D's output for frame 0 is then skipped.
class SkippedOutputGPU : public GPURenderUtils {
public:
    static GPURenderUtils* Current() { return INSTANCE; }
    static void Restore(GPURenderUtils* gpu) { INSTANCE = gpu; }

    EffectLayer* downstreamLayer = nullptr;
    std::mutex lock;
    std::condition_variable released;
    bool upstreamHeld = false;
    bool upstreamReleased = false;
    bool deferred = false;
    bool landed = false;
    bool landedOnItsOwnPixels = false;

protected:
    bool enabled() override { return true; }
    void enable(bool) override {}
    void doCleanUp(PixelBufferClass*) override {}
    void doCleanUp(RenderBuffer*) override {}
    void doSetupRenderBuffer(PixelBufferClass*, RenderBuffer*, int) override {}
    void doCommitRenderBuffer(RenderBuffer*) override {}
    bool doBlur(RenderBuffer* rb, int) override {
        if (rb->GetModelName() == "U") {
            std::unique_lock<std::mutex> l(lock);
            if (!upstreamHeld) {
                upstreamHeld = true;
                released.wait_for(l, std::chrono::seconds(5), [this] { return upstreamReleased; });
            }
            return false;
        }
        if (rb->GetModelName() != "D") {
            return false;
        }
        {
            std::unique_lock<std::mutex> l(lock);
            if (deferred) {
                return false;
            }
            deferred = true;
            pending = rb;
            pendingPixels.assign((const uint8_t*)rb->GetPixels(), (const uint8_t*)(rb->GetPixels() + rb->GetPixelCount()));
        }
        std::unique_lock<std::recursive_mutex> el(downstreamLayer->GetLock());
        SeqMutationGuard::Scope edit;
        Effect* e = downstreamLayer->GetEffect(0);
        e->SetEndTimeMS(3000);
        e->SetStartTimeMS(2000);
        return true;
    }
    void doWaitForRenderCompletion(RenderBuffer* rb) override {
        std::unique_lock<std::mutex> l(lock);
        if (rb != pending) {
            return;
        }
        landed = true;
        // Landing anywhere but on the frame's own, unchanged pixels means the
        // output outlived its frame.
        landedOnItsOwnPixels = rb->GetPixelCount() * sizeof(xlColor) == pendingPixels.size() &&
                               std::memcmp(rb->GetPixels(), pendingPixels.data(), pendingPixels.size()) == 0;
        pending = nullptr;
        upstreamReleased = true;
        released.notify_all();
    }
    bool doHasPendingGPUWork(RenderBuffer* rb) override {
        std::unique_lock<std::mutex> l(lock);
        return rb == pending;
    }
    bool doRotoZoom(RenderBuffer*, RotoZoomSettings&) override { return false; }
    bool doTransitions(PixelBufferClass*, int, RenderBuffer*) override { return false; }
    bool doBlendLayers(PixelBufferClass*, int, const std::vector<bool>&, int, bool) override { return false; }
    void setPrioritizeGraphics(bool) override {}

private:
    RenderBuffer* pending = nullptr;
    std::vector<uint8_t> pendingPixels;
};

// Puts the real backend back after the fake's destructor has cleared INSTANCE.
struct RestoreGPU {
    GPURenderUtils* saved = SkippedOutputGPU::Current();
    ~RestoreGPU() { SkippedOutputGPU::Restore(saved); }
};

} // namespace

TEST_CASE("A skipped output lands the row's pending GPU work on its own frame", "[render2][engine][gpu-fake]") {
    ShowSpec s;
    s.models = Matrix("U", 1, 8, 8) + Matrix("D", 1, 8, 8);
    s.modelElements = { "U", "D" };
    s.effects.push_back(Eff("U", 0, "On", 0, 1000, Pal("#FF0000"), "B_SLIDER_Blur=4"));
    s.effects.push_back(Eff("D", 0, "On", 0, 1000, Pal("#00FF00"), "B_SLIDER_Blur=4"));
    RestoreGPU restore;
    Show show(s);
    REQUIRE(show.result.rendered);
    // D renders over U where they share channels
    CHECK(show.result.rgb(0, 27) == kGreen);

    SkippedOutputGPU gpu;
    Element* d = show.ctx->_sequenceElements.GetElement("D");
    REQUIRE(d != nullptr);
    gpu.downstreamLayer = d->GetEffectLayer(0);
    REQUIRE(show.ctx->RenderAndWait(60000));
    show.Capture();

    // The setup worked: D's frame-0 output was skipped, leaving U's colour.
    REQUIRE(gpu.deferred);
    REQUIRE(show.result.rgb(0, 27) == kRed);

    CHECK(gpu.landed);
    CHECK(gpu.landedOnItsOwnPixels);
}

namespace {

// Holds the render memory governor at `mb` for the scope. Setting
// XL_RENDER_MEM_LIMIT_MB instead does nothing once an earlier test has rendered.
struct MemoryLimitOverride {
    explicit MemoryLimitOverride(long mb) { RenderEngine::SetMemoryLimitOverrideMB(mb); }
    ~MemoryLimitOverride() { RenderEngine::SetMemoryLimitOverrideMB(-1); }
    MemoryLimitOverride(const MemoryLimitOverride&) = delete;
    MemoryLimitOverride& operator=(const MemoryLimitOverride&) = delete;
};

// With `downstream` set, holds row "U" inside its blur on frame `holdFrame`
// until row "G" (`downstream`) has produced that frame, then takes G's render
// lock so G, once it has suspended at the upstream gate, can't resume.  U
// renders on and releases the lock on `releaseFrame`, so G resumes on a frame
// it already produced with upstream several frames ahead - the state a busy
// job pool leaves a row in.  Every GPU stage stays on the CPU either way.
class HoldUpstreamGPU : public GPURenderUtils {
public:
    ModelElement* downstream = nullptr;
    int holdFrame = 0;
    int releaseFrame = 0;
    std::mutex lock;
    std::condition_variable produced;
    bool downstreamProduced = false;
    bool downstreamLocked = false;
    bool downstreamReleased = false;

protected:
    bool enabled() override { return true; }
    void enable(bool) override {}
    void doCleanUp(PixelBufferClass*) override {}
    void doCleanUp(RenderBuffer*) override {}
    void doSetupRenderBuffer(PixelBufferClass*, RenderBuffer*, int) override {}
    void doCommitRenderBuffer(RenderBuffer*) override {}
    bool doBlur(RenderBuffer* rb, int) override {
        if (downstream == nullptr) {
            return false;
        }
        if (rb->GetModelName() == "G" && rb->curPeriod == holdFrame) {
            std::unique_lock<std::mutex> l(lock);
            downstreamProduced = true;
            produced.notify_all();
        } else if (rb->GetModelName() == "U" && rb->curPeriod == holdFrame && !downstreamLocked) {
            {
                std::unique_lock<std::mutex> l(lock);
                produced.wait_for(l, std::chrono::seconds(10), [this] { return downstreamProduced; });
            }
            // Blocks until G's slice ends, i.e. G has suspended waiting for this frame.
            downstream->GetRenderLock().lock();
            downstreamLocked = true;
        } else if (rb->GetModelName() == "U" && rb->curPeriod == releaseFrame && downstreamLocked && !downstreamReleased) {
            downstreamReleased = true;
            downstream->GetRenderLock().unlock();
        }
        return false;
    }
    void doWaitForRenderCompletion(RenderBuffer*) override {}
    bool doHasPendingGPUWork(RenderBuffer*) override { return false; }
    bool doRotoZoom(RenderBuffer*, RotoZoomSettings&) override { return false; }
    bool doTransitions(PixelBufferClass*, int, RenderBuffer*) override { return false; }
    bool doBlendLayers(PixelBufferClass*, int, const std::vector<bool>&, int, bool) override { return false; }
    void setPrioritizeGraphics(bool) override {}
};

} // namespace

TEST_CASE("A frame produced before an upstream wait is not produced again by a parallel window", "[render2][engine][gpu-fake]") {
    // Throttle frame-parallel windows to one frame each, as under memory
    // pressure; a 600x600 group buffer is well over the 1 MB a slot must cost.
    MemoryLimitOverride memoryLimit(1);
    const int twinkleStart = 10;                     // 500 ms at 50 ms frames
    const unsigned firstUnsharedChannel = 8 * 8 * 3; // U covers the first 192 channels of M
    ShowSpec s;
    s.models = Matrix("U", 1, 8, 8) + Matrix("M", 1, 600, 600);
    s.groups = R"(<modelGroup name="G" models="M"/>)";
    s.modelElements = { "U", "G" };
    s.effects.push_back(Eff("U", 0, "On", 0, 1000, Pal("#FF0000"), "B_SLIDER_Blur=4"));
    // A short effect opens G's first window, which applies the throttle; G
    // then runs through idle frames to Twinkle, a Snapshottable effect.
    s.effects.push_back(Eff("G", 0, "On", 0, 150, Pal("#0000FF")));
    s.effects.push_back(Eff("G", 0, "Twinkle", 500, 1000, Pal("#00FF00"), "B_SLIDER_Blur=4,E_SLIDER_Twinkle_Count=50,E_SLIDER_Twinkle_Steps=20"));
    RestoreGPU restore;
    HoldUpstreamGPU gpu;

    Show show(s);
    REQUIRE(show.result.rendered);
    const std::vector<std::vector<uint8_t>> expected = show.result.data;
    REQUIRE(expected.size() == 20);
    size_t lit = 0;
    for (unsigned c = firstUnsharedChannel; c < expected[15].size(); ++c) {
        lit += expected[15][c] != 0;
    }
    REQUIRE(lit > 0);

    // RenderAndWait clears seqData first; G's model-blending preload must not
    // read the reference render's output.
    gpu.downstream = dynamic_cast<ModelElement*>(show.ctx->_sequenceElements.GetElement("G"));
    REQUIRE(gpu.downstream != nullptr);
    gpu.holdFrame = twinkleStart;
    gpu.releaseFrame = twinkleStart + 5;
    REQUIRE(show.ctx->RenderAndWait(60000));
    show.Capture();
    REQUIRE(gpu.downstreamProduced);
    REQUIRE(gpu.downstreamLocked);
    REQUIRE(gpu.downstreamReleased);

    int differingFrames = 0;
    for (size_t f = twinkleStart; f < expected.size(); ++f) {
        if (!std::equal(show.result.data[f].begin() + firstUnsharedChannel, show.result.data[f].end(),
                        expected[f].begin() + firstUnsharedChannel)) {
            ++differingFrames;
        }
    }
    CHECK(differingFrames == 0);
}

TEST_CASE("Writing a layer through PixelBufferClass drops its known-clear mark", "[render2][engine]") {
    // An idle layer skips its clear while it is marked known clear, so every
    // write to it must drop the mark. SetColors reaches a layer the render loop
    // marked when a submodel's blend layer index moves with an inherited Duplicate.
    Show show(TwoModels());
    REQUIRE(show.result.rendered);
    Model* a = show.ctx->GetModel("A");
    REQUIRE(a != nullptr);
    PixelBufferClass pb(show.ctx.get());
    pb.InitBuffer(*a, 2, show.ctx->_seqData.FrameTime());
    pb.SetLayerKnownClear(1, true);
    REQUIRE(pb.IsLayerKnownClear(1));
    std::vector<uint8_t> data(show.ctx->_seqData.NumChannels(), 0x40);
    pb.SetColors(1, data.data(), (unsigned)data.size());
    CHECK_FALSE(pb.IsLayerKnownClear(1));
}

TEST_CASE("A transition over a layer that has gone idle sees it as black", "[render2][engine]") {
    // Fold reads the layer below the transitioning one. That layer had an
    // effect earlier and is now idle, so it skips its clear after the first
    // idle frame; the output must match a show where it was never used.
    auto spec = [](bool earlyLowerEffect) {
        ShowSpec s;
        s.models = Matrix("M", 1, 8, 8);
        s.modelElements = { "M" };
        s.effects.push_back(Eff("M", 0, "On", 400, 900, Pal("#00FF00"), "T_CHOICE_In_Transition_Type=Fold,T_TEXTCTRL_Fadein=0.3"));
        if (earlyLowerEffect) {
            s.effects.push_back(Eff("M", 1, "On", 0, 200, Pal("#FF0000")));
        }
        s.effects.push_back(Eff("M", 1, "On", 950, 1000, Pal("#0000FF")));
        return s;
    };
    Show used(spec(true));
    Show unused(spec(false));
    REQUIRE(used.result.rendered);
    REQUIRE(unused.result.rendered);
    REQUIRE(used.result.data.size() == 20);
    CHECK(used.result.rgb(0, 0) == kRed);
    for (size_t f = 8; f < 18; ++f) {
        INFO("frame " << f);
        CHECK(used.result.data[f] == unused.result.data[f]);
    }
}

namespace {

std::string LineWith(const std::string& name, int startChannel, int nodes, const std::string& type, const std::string& inner) {
    return "<model name=\"" + name + "\" DisplayAs=\"Single Line\" StartChannel=\"" + std::to_string(startChannel) +
           "\" NumStrings=\"1\" NodesPerString=\"" + std::to_string(nodes) + "\" StringType=\"" + type + "\">" + inner + "</model>";
}

std::vector<xlColor> TestColors(size_t n) {
    std::vector<xlColor> c;
    for (size_t i = 0; i < n; ++i) {
        c.emplace_back((uint8_t)(i * 37 + 5), (uint8_t)(i * 91 + 13), (uint8_t)(i * 53 + 200));
    }
    return c;
}

// The same final blend colours through the node path (copied into the
// layer-0 nodes, then GetColors) and through the output map (DeferNodeColors,
// then GetColors) must write the same channels and leave the nodes the same.
// `prepare` runs on both buffers' layer-0 nodes before either writes.
// Returns the number of output-map segments the map buffer used.
using PrepareNodes = std::function<void(const std::vector<NodeBaseClassPtr>&)>;
size_t CheckOutputMapMatchesNodePath(Show& show, const std::string& model, const std::vector<bool>& restrict, unsigned numChannels,
                                     const PrepareNodes& prepare = {}) {
    Model* m = show.ctx->GetModel(model);
    REQUIRE(m != nullptr);
    PixelBufferClass nodePb(show.ctx.get());
    PixelBufferClass mapPb(show.ctx.get());
    nodePb.InitBuffer(*m, 1, show.ctx->_seqData.FrameTime());
    mapPb.InitBuffer(*m, 1, show.ctx->_seqData.FrameTime());
    if (prepare) {
        prepare(nodePb.BufferForLayer(0, -1).GetNodes());
        prepare(mapPb.BufferForLayer(0, -1).GetNodes());
    }
    const auto& nodes = nodePb.BufferForLayer(0, -1).GetNodes();
    REQUIRE(!nodes.empty());
    const std::vector<xlColor> colors = TestColors(nodes.size());

    const size_t frameSize = show.ctx->_seqData.NumChannels() + 8;
    std::vector<uint8_t> viaNodes(frameSize, 0x5A);
    std::vector<uint8_t> viaMap(frameSize, 0x5A);
    for (size_t i = 0; i < nodes.size(); ++i) {
        nodes[i]->SetColor(colors[i]);
    }
    nodePb.GetColors(viaNodes.data(), restrict, numChannels);
    REQUIRE(mapPb.DeferNodeColors(colors.data(), colors.size()));
    mapPb.GetColors(viaMap.data(), restrict, numChannels);

    // Report the first difference as numbers: printing the whole frame as
    // characters is unreadable (and trips Catch2 on bytes that aren't UTF-8).
    int firstChannel = -1;
    for (size_t c = 0; c < viaMap.size() && firstChannel < 0; ++c) {
        if (viaMap[c] != viaNodes[c]) {
            firstChannel = (int)c;
        }
    }
    if (firstChannel >= 0) {
        INFO("channel " << firstChannel << ": map " << (int)viaMap[firstChannel] << ", nodes " << (int)viaNodes[firstChannel]);
        CHECK(firstChannel == -1);
    }
    int firstNode = -1;
    for (size_t i = 0; i < nodes.size() && firstNode < 0; ++i) {
        if (mapPb.GetNodeColor(i) != nodePb.GetNodeColor(i)) {
            firstNode = (int)i;
        }
    }
    if (firstNode >= 0) {
        INFO("node " << firstNode << ": map " << mapPb.GetNodeColor(firstNode).GetRGB() << ", nodes " << nodePb.GetNodeColor(firstNode).GetRGB());
        CHECK(firstNode == -1);
    }
    return mapPb.GetOutputMapSegmentCount();
}

} // namespace

TEST_CASE("The output map writes what the node path writes", "[render2][engine][outputmap]") {
    ShowSpec s;
    s.models = LineWith("GRBCurve", 1, 20, "GRB Nodes", R"(<dimmingCurve><all gamma="2.2" brightness="-10"/></dimmingCurve>)") +
               LineWith("BGRRed", 61, 20, "BGR Nodes", R"(<dimmingCurve><red gamma="1.8"/><blue brightness="30"/></dimmingCurve>)") +
               LineWith("Plain", 121, 20, "RGB Nodes", "");
    s.modelElements = { "GRBCurve", "BGRRed", "Plain" };
    s.effects.push_back(Eff("Plain", 0, "On", 0, 1000, Pal("#FF0000")));
    Show show(s);
    REQUIRE(show.result.rendered);
    const unsigned numChannels = show.ctx->_seqData.NumChannels();
    REQUIRE(numChannels >= 180);

    for (const char* model : { "GRBCurve", "BGRRed", "Plain" }) {
        INFO(model);
        SECTION(std::string(model) + " unrestricted") {
            CheckOutputMapMatchesNodePath(show, model, {}, numChannels);
        }
        SECTION(std::string(model) + " restricted to some nodes") {
            // Only the nodes whose start channel is in the first half of each model.
            std::vector<bool> restrict(numChannels, false);
            for (unsigned c = 0; c < numChannels; ++c) {
                restrict[c] = (c % 60) < 30;
            }
            CheckOutputMapMatchesNodePath(show, model, restrict, numChannels);
        }
    }
    SECTION("last node clamped at the end of the frame") {
        // BGRRed covers channels 61-120 (0-based 60-119): end the frame two
        // channels into its last node, and before its last two nodes start.
        CheckOutputMapMatchesNodePath(show, "BGRRed", {}, 118);
        CheckOutputMapMatchesNodePath(show, "BGRRed", {}, 113);
    }
}

TEST_CASE("The output map writes what the node path writes for model groups", "[render2][engine][outputmap]") {
    ShowSpec s;
    s.models = LineWith("GRBCurve", 1, 20, "GRB Nodes", R"(<dimmingCurve><all gamma="2.2" brightness="-10"/></dimmingCurve>)") +
               LineWith("BGRRed", 61, 20, "BGR Nodes", R"(<dimmingCurve><red gamma="1.8"/><blue brightness="30"/></dimmingCurve>)") +
               LineWith("Plain", 121, 20, "RGB Nodes", "") +
               LineWith("RedOnly", 181, 10, "Single Color Red", R"(<dimmingCurve><all gamma="2.0"/></dimmingCurve>)");
    // Mixed: plain RGB with and without curves, two channel orders and
    // single-colour nodes. Nested: Plain twice, so shared channels (last
    // node wins). Solo: one RGB model, the uniform path.
    s.groups = R"(<modelGroup name="Mixed" models="GRBCurve,Plain,RedOnly,BGRRed"/>)"
               R"(<modelGroup name="Inner" models="Plain,GRBCurve"/>)"
               R"(<modelGroup name="Nested" models="Inner,Plain,BGRRed"/>)"
               R"(<modelGroup name="Solo" models="BGRRed"/>)";
    s.modelElements = { "GRBCurve", "BGRRed", "Plain", "RedOnly" };
    s.effects.push_back(Eff("Plain", 0, "On", 0, 1000, Pal("#FF0000")));
    Show show(s);
    REQUIRE(show.result.rendered);
    const unsigned numChannels = show.ctx->_seqData.NumChannels();
    REQUIRE(numChannels > 180); // RedOnly starts at channel 181

    for (const char* group : { "Mixed", "Nested", "Solo" }) {
        INFO(group);
        CheckOutputMapMatchesNodePath(show, group, {}, numChannels);
        // Only GRBCurve's channels and the first half of Plain's.
        std::vector<bool> restrict(numChannels, false);
        for (unsigned c = 0; c < numChannels; ++c) {
            restrict[c] = c < 60 || (c >= 120 && c < 150);
        }
        CheckOutputMapMatchesNodePath(show, group, restrict, numChannels);
        // The frame ends inside Plain's 4th node; RedOnly and BGRRed's tail
        // (in Solo, part of BGRRed) fall outside it.
        CheckOutputMapMatchesNodePath(show, group, {}, 130);
        CheckOutputMapMatchesNodePath(show, group, {}, 110);
    }
}

namespace {

// A channel restriction holding the 0-based channels `in` accepts.
std::vector<bool> RestrictWhere(unsigned numChannels, const std::function<bool(unsigned)>& in) {
    std::vector<bool> r(numChannels, false);
    for (unsigned c = 0; c < numChannels; ++c) {
        r[c] = in(c);
    }
    return r;
}

// NodeBaseClass has no setter for its channel offsets; this reaches them the
// way a subclass may.
struct NodeOffsets : NodeBaseClass {
    static uint8_t* Of(NodeBaseClass& n) {
        return n.*(&NodeOffsets::offsets);
    }
};

const char* const kVariableSubBuffer = "0x0xActive=TRUE|Id=ID_VALUECURVE_SubBuffer|Type=Flat|Min=1.00|Max=200.00|P1=50.00|RV=TRUE|x100";

} // namespace

TEST_CASE("The output map writes runs of every channel order and length", "[render2][engine][outputmap]") {
    const std::vector<std::string> orders = { "RGB", "RBG", "GRB", "GBR", "BRG", "BGR" };
    const std::vector<int> lengths = { 1, 2, 3, 4, 5, 7, 9 };
    struct Line {
        std::string name;
        unsigned start; // 0-based
        int nodes;
    };
    std::vector<Line> lines;
    ShowSpec s;
    s.models.clear();
    s.modelElements.clear();
    unsigned next = 0;
    for (bool curve : { false, true }) {
        for (const auto& order : orders) {
            for (int len : lengths) {
                Line l{ order + std::to_string(len) + (curve ? "c" : ""), next, len };
                s.models += LineWith(l.name, (int)l.start + 1, len, order + " Nodes",
                                     curve ? R"(<dimmingCurve><red gamma="1.8"/><blue brightness="30"/></dimmingCurve>)" : "");
                s.modelElements.push_back(l.name);
                lines.push_back(l);
                next += 3 * len;
            }
        }
    }
    s.models += Matrix("Mat", (int)next + 1, 20, 20);
    s.modelElements.push_back("Mat");
    s.effects.push_back(Eff("Mat", 0, "On", 0, 1000, Pal("#FF0000")));
    Show show(s);
    REQUIRE(show.result.rendered);
    const unsigned numChannels = show.ctx->_seqData.NumChannels();
    REQUIRE(numChannels >= next + 1200);

    CHECK(CheckOutputMapMatchesNodePath(show, "Mat", {}, numChannels) == 1);
    for (const auto& l : lines) {
        INFO(l.name);
        const unsigned first = l.start;
        const unsigned end = l.start + 3 * l.nodes;
        CHECK(CheckOutputMapMatchesNodePath(show, l.name, {}, numChannels) == 1);
        // The frame ends at every channel of the run, and just past it.
        for (unsigned fe = first; fe <= end + 1; ++fe) {
            INFO("frame ends at " << fe);
            CheckOutputMapMatchesNodePath(show, l.name, {}, fe);
        }
        // Restrictions that cut the run: a node in the middle out; only the
        // first node in; the last node out; only channels that start no node.
        const unsigned mid = first + 3 * (l.nodes / 2);
        CheckOutputMapMatchesNodePath(show, l.name, RestrictWhere(numChannels, [&](unsigned c) { return c != mid; }), numChannels);
        CheckOutputMapMatchesNodePath(show, l.name, RestrictWhere(numChannels, [&](unsigned c) { return c >= first && c < first + 3; }), numChannels);
        CheckOutputMapMatchesNodePath(show, l.name, RestrictWhere(numChannels, [&](unsigned c) { return c < end - 3; }), numChannels);
        CheckOutputMapMatchesNodePath(show, l.name, RestrictWhere(numChannels, [&](unsigned c) { return c >= first && (c - first) % 3 == 1; }), numChannels);
        // A restriction and a frame end inside the same run.
        CheckOutputMapMatchesNodePath(show, l.name, RestrictWhere(numChannels, [&](unsigned c) { return c != first; }), end - 1);
    }
}

TEST_CASE("The output map writes nodes whose channel offsets are not a permutation one at a time", "[render2][engine][outputmap]") {
    ShowSpec s;
    s.models = LineWith("Plain", 1, 20, "RGB Nodes", "") +
               LineWith("Curve", 61, 20, "GRB Nodes", R"(<dimmingCurve><all gamma="2.2" brightness="-10"/></dimmingCurve>)");
    s.modelElements = { "Plain", "Curve" };
    s.effects.push_back(Eff("Plain", 0, "On", 0, 1000, Pal("#FF0000")));
    Show show(s);
    REQUIRE(show.result.rendered);
    const unsigned numChannels = show.ctx->_seqData.NumChannels();
    // Two channels of a node share an offset, so one of its channels is
    // written twice (the later colour wins) and one not at all.
    auto duplicates = [](const std::vector<NodeBaseClassPtr>& nodes) {
        REQUIRE(nodes.size() == 20);
        const uint8_t sets[3][3] = { { 0, 0, 2 }, { 2, 1, 2 }, { 1, 1, 1 } };
        const size_t at[3] = { 3, 4, 10 };
        for (int k = 0; k < 3; ++k) {
            memcpy(NodeOffsets::Of(*nodes[at[k]]), sets[k], 3);
        }
    };
    for (const char* model : { "Plain", "Curve" }) {
        INFO(model);
        // Runs 0-2, 5-9 and 11-19, and nodes 3, 4 and 10 on their own.
        CHECK(CheckOutputMapMatchesNodePath(show, model, {}, numChannels, duplicates) == 6);
        const unsigned first = std::string(model) == "Plain" ? 0 : 60;
        CheckOutputMapMatchesNodePath(show, model, RestrictWhere(numChannels, [&](unsigned c) { return c != first + 12; }), numChannels, duplicates);
        CheckOutputMapMatchesNodePath(show, model, {}, first + 14, duplicates);
    }
}

TEST_CASE("The output map keeps node order across groups whose members overlap or leave gaps", "[render2][engine][outputmap]") {
    ShowSpec s;
    // OvB starts one channel inside OvA's last node and OvC two channels
    // inside OvB's; Far leaves a gap after OvC.
    s.models = LineWith("OvA", 1, 4, "RGB Nodes", "") +
               LineWith("OvB", 12, 4, "GRB Nodes", R"(<dimmingCurve><all gamma="2.2"/></dimmingCurve>)") +
               LineWith("OvC", 22, 4, "RGB Nodes", "") +
               LineWith("Far", 100, 5, "RGB Nodes", "");
    s.groups = R"(<modelGroup name="Overlap" models="OvA,OvB,OvC"/>)"
               R"(<modelGroup name="Backward" models="OvC,OvB,OvA"/>)"
               R"(<modelGroup name="Gap" models="OvA,Far"/>)"
               R"(<modelGroup name="Again" models="Overlap,OvB,OvA"/>)";
    s.modelElements = { "OvA", "OvB", "OvC", "Far" };
    s.effects.push_back(Eff("OvA", 0, "On", 0, 1000, Pal("#FF0000")));
    Show show(s);
    REQUIRE(show.result.rendered);
    const unsigned numChannels = show.ctx->_seqData.NumChannels();
    REQUIRE(numChannels >= 114);

    CHECK(CheckOutputMapMatchesNodePath(show, "Overlap", {}, numChannels) == 3);
    CHECK(CheckOutputMapMatchesNodePath(show, "Gap", {}, numChannels) == 2);
    for (const char* group : { "Overlap", "Backward", "Gap", "Again" }) {
        INFO(group);
        CheckOutputMapMatchesNodePath(show, group, {}, numChannels);
        for (unsigned fe = 0; fe <= 34; ++fe) {
            INFO("frame ends at " << fe);
            CheckOutputMapMatchesNodePath(show, group, {}, fe);
        }
        CheckOutputMapMatchesNodePath(show, group, RestrictWhere(numChannels, [](unsigned c) { return c < 11 || c >= 21; }), numChannels);
        CheckOutputMapMatchesNodePath(show, group, RestrictWhere(numChannels, [](unsigned c) { return c % 9 != 0; }), numChannels);
    }
}

TEST_CASE("The output map writes a submodel whose nodes run backwards node by node", "[render2][engine][outputmap]") {
    ShowSpec s;
    s.models = "<model name=\"Line\" DisplayAs=\"Single Line\" StartChannel=\"1\" NumStrings=\"1\" NodesPerString=\"20\" StringType=\"BGR Nodes\">"
               "<subModel name=\"Rev\" layout=\"horizontal\" type=\"ranges\" bufferstyle=\"Default\" line0=\"20-1\"/>"
               "<subModel name=\"Fwd\" layout=\"horizontal\" type=\"ranges\" bufferstyle=\"Default\" line0=\"1-20\"/>"
               "<dimmingCurve><green gamma=\"2.0\"/></dimmingCurve></model>";
    s.modelElements = { "Line" };
    s.effects.push_back(Eff("Line", 0, "On", 0, 1000, Pal("#FF0000")));
    Show show(s);
    REQUIRE(show.result.rendered);
    const unsigned numChannels = show.ctx->_seqData.NumChannels();
    CHECK(CheckOutputMapMatchesNodePath(show, "Line/Rev", {}, numChannels) == 20);
    CHECK(CheckOutputMapMatchesNodePath(show, "Line/Fwd", {}, numChannels) == 1);
    for (const char* sub : { "Line/Rev", "Line/Fwd" }) {
        INFO(sub);
        CheckOutputMapMatchesNodePath(show, sub, RestrictWhere(numChannels, [](unsigned c) { return c < 30; }), numChannels);
        CheckOutputMapMatchesNodePath(show, sub, {}, 31);
    }
}

TEST_CASE("The output map follows a change of channel restriction", "[render2][engine][outputmap]") {
    ShowSpec s;
    s.models = LineWith("Plain", 1, 20, "RGB Nodes", "");
    s.modelElements = { "Plain" };
    s.effects.push_back(Eff("Plain", 0, "On", 0, 1000, Pal("#FF0000")));
    Show show(s);
    REQUIRE(show.result.rendered);
    const unsigned numChannels = show.ctx->_seqData.NumChannels();
    Model* m = show.ctx->GetModel("Plain");
    REQUIRE(m != nullptr);
    PixelBufferClass pb(show.ctx.get());
    pb.InitBuffer(*m, 1, show.ctx->_seqData.FrameTime());
    const std::vector<xlColor> colors = TestColors(pb.GetNodeCount());
    const std::vector<bool> all(numChannels, true);
    const std::vector<bool> half = RestrictWhere(numChannels, [](unsigned c) { return c < 30; });
    std::vector<uint8_t> frame(numChannels, 0);
    REQUIRE(pb.DeferNodeColors(colors.data(), colors.size()));
    pb.GetColors(frame.data(), all, numChannels);
    CHECK(frame[59] != 0);
    std::fill(frame.begin(), frame.end(), 0);
    REQUIRE(pb.DeferNodeColors(colors.data(), colors.size()));
    pb.GetColors(frame.data(), half, numChannels);
    for (unsigned c = 30; c < 60; ++c) {
        INFO("channel " << c);
        CHECK(frame[c] == 0);
    }
    CHECK(frame[29] != 0);
}

TEST_CASE("Rebuilding layer-0 nodes drops the output map", "[render2][engine][outputmap]") {
    ShowSpec s;
    s.models = Matrix("M", 1, 10, 10);
    s.modelElements = { "M" };
    s.effects.push_back(Eff("M", 0, "On", 0, 1000, Pal("#FF0000")));
    Show show(s);
    REQUIRE(show.result.rendered);
    const unsigned numChannels = show.ctx->_seqData.NumChannels();
    Model* m = show.ctx->GetModel("M");
    REQUIRE(m != nullptr);
    const std::vector<xlColor> colors = TestColors(100);

    SECTION("a variable sub-buffer rebuild") {
        SettingsMap settings;
        settings["CUSTOM_SubBuffer"] = kVariableSubBuffer;
        // The same frame through the node path and the map, then the
        // sub-buffer rebuilds the nodes: both must be left with the new nodes.
        PixelBufferClass nodePb(show.ctx.get());
        PixelBufferClass mapPb(show.ctx.get());
        for (PixelBufferClass* pb : { &nodePb, &mapPb }) {
            pb->InitBuffer(*m, 1, show.ctx->_seqData.FrameTime());
            pb->SetLayerSettings(0, settings, true);
            REQUIRE(pb->IsVariableSubBuffer(0));
            REQUIRE(pb->GetNodeCount() == colors.size());
        }
        std::vector<uint8_t> viaNodes(numChannels, 0);
        std::vector<uint8_t> viaMap(numChannels, 0);
        const auto& nodes = nodePb.BufferForLayer(0, -1).GetNodes();
        for (size_t i = 0; i < nodes.size(); ++i) {
            nodes[i]->SetColor(colors[i]);
        }
        nodePb.GetColors(viaNodes.data(), {}, numChannels);
        REQUIRE(mapPb.DeferNodeColors(colors.data(), colors.size()));
        mapPb.GetColors(viaMap.data(), {}, numChannels);
        REQUIRE(viaMap == viaNodes);
        REQUIRE(mapPb.GetOutputMapSegmentCount() > 0);

        nodePb.PrepareVariableSubBuffer(0, 0);
        mapPb.PrepareVariableSubBuffer(0, 0);
        CHECK(mapPb.GetOutputMapSegmentCount() == 0);
        // The rebuilt nodes must not pick up the previous frame's colours.
        int firstNode = -1;
        for (size_t i = 0; i < colors.size() && firstNode < 0; ++i) {
            if (mapPb.GetNodeColor(i) != nodePb.GetNodeColor(i)) {
                firstNode = (int)i;
            }
        }
        CHECK(firstNode == -1);
    }
    SECTION("a layer settings change and a buffer reset") {
        PixelBufferClass pb(show.ctx.get());
        pb.InitBuffer(*m, 1, show.ctx->_seqData.FrameTime());
        std::vector<uint8_t> frame(numChannels, 0);
        REQUIRE(pb.DeferNodeColors(colors.data(), colors.size()));
        pb.GetColors(frame.data(), {}, numChannels);
        REQUIRE(pb.GetOutputMapSegmentCount() == 1);
        SettingsMap settings;
        settings["CUSTOM_SubBuffer"] = "0x0x50x100";
        pb.SetLayerSettings(0, settings, true);
        CHECK(pb.GetOutputMapSegmentCount() == 0);
        REQUIRE(pb.DeferNodeColors(colors.data(), colors.size()));
        CHECK(pb.GetOutputMapSegmentCount() == 1);
        pb.InitBuffer(*m, 1, show.ctx->_seqData.FrameTime());
        CHECK(pb.GetOutputMapSegmentCount() == 0);
    }
}
