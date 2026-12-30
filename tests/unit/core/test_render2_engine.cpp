#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <chrono>
#include <thread>

#include "support/PromptFreeScope.h"
#include "support/TempDir.h"
#include "render/DimmingCurve.h"
#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "render/GPURenderUtils.h"
#include "render/IRenderProgressSink.h"
#include "models/Model.h"
#include "models/ModelGroup.h"
#include "models/SingleLineModel.h"
#include "render/PixelBuffer.h"
#include "render/RenderBuffer.h"
#include "render/RenderEngine.h"
#include "render/RenderProgressInfo.h"
#include "render/SequenceData.h"
#include "render/SequenceElements.h"
#include "render/SequenceMutationGuard.h"
#include "utils/UtilClasses.h"
#include "utils/UtilFunctions.h"

#include "test_render_common.h"
#include "test_seq_automation_common.h"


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

// Holds the render memory governor at `mb` for the scope, and ends any memory
// warning sent in it. Setting XL_RENDER_MEM_LIMIT_MB instead does nothing once
// an earlier test has rendered.
struct MemoryLimitOverride {
    explicit MemoryLimitOverride(long mb) { RenderEngine::SetMemoryLimitOverrideMB(mb); }
    ~MemoryLimitOverride() {
        RenderEngine::SetMemoryLimitOverrideMB(-1);
        RenderEngine::EndMemoryWarning();
    }
    MemoryLimitOverride(const MemoryLimitOverride&) = delete;
    MemoryLimitOverride& operator=(const MemoryLimitOverride&) = delete;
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

#ifdef USE_MMAP_BLOCKS
TEST_CASE("Only a full unrestricted clear swaps file-backed data for empty storage", "[render2][engine]") {
    struct Restore {
        ~Restore() { SequenceData::SetFileBackedForTesting(false); }
    } restore;
    SequenceData::SetFileBackedForTesting(true);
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
    REQUIRE(sd.NumFrames() == 20);
    FillAll(sd, 0x11);
    auto* eng = show.ctx->_renderEngine.get();
    REQUIRE(eng != nullptr);
    const auto swaps = SequenceData::fileBackedSwaps.load();
    const Rgb kOld{ 0x11, 0x11, 0x11 };

    SECTION("whole sequence") {
        eng->Render(show.ctx->_sequenceElements, sd, eng->GetRenderTree().GetModels(), {}, 0, 19, nullptr, true, [](bool) {});
        REQUIRE(WaitDone(*show.ctx));
        CHECK(SequenceData::fileBackedSwaps.load() == swaps + 1);
        show.Capture();
        for (unsigned f = 0; f < 20; ++f) {
            INFO("frame " << f);
            CHECK(show.result.rgb(f, 0) == kRed);
            CHECK(show.result.rgb(f, 2) == kBlack);
            CHECK(show.result.rgb(f, 3) == kGreen);
        }
    }
    SECTION("frame range") {
        eng->Render(show.ctx->_sequenceElements, sd, eng->GetRenderTree().GetModels(), {}, 0, 18, nullptr, true, [](bool) {});
        REQUIRE(WaitDone(*show.ctx));
        CHECK(SequenceData::fileBackedSwaps.load() == swaps);
        show.Capture();
        CHECK(show.result.rgb(18, 2) == kBlack);
        CHECK(show.result.rgb(19, 0) == kOld);
        CHECK(show.result.rgb(19, 2) == kOld);
    }
    SECTION("restricted to a model") {
        std::list<Model*> restrict{ show.ctx->AllModels["B"] };
        REQUIRE(restrict.front() != nullptr);
        eng->Render(show.ctx->_sequenceElements, sd, eng->GetRenderTree().GetModels(), restrict, 0, 19, nullptr, true, [](bool) {});
        REQUIRE(WaitDone(*show.ctx));
        CHECK(SequenceData::fileBackedSwaps.load() == swaps);
        show.Capture();
        CHECK(show.result.rgb(4, 0) == kOld);
        CHECK(show.result.rgb(4, 2) == kOld);
        CHECK(show.result.rgb(4, 3) == kGreen);
    }
}
#endif

#ifdef __APPLE__
namespace {

constexpr int kBigNodes = 22000; // 66000 channels, enough for a row to write directly

std::string BigMatrix(const std::string& name, int startChannel, const std::string& inner = "", int nodes = kBigNodes) {
    return "<model name=\"" + name + "\" DisplayAs=\"Matrix\" StartChannel=\"" + std::to_string(startChannel) +
           "\" NumStrings=\"1\" NodesPerString=\"" + std::to_string(nodes) + "\" StrandsPerString=\"100\" StringType=\"RGB Nodes\">" + inner + "</model>";
}

EffectSpec BigBars(const std::string& model, int startMs = 0, int endMs = 1000, const std::string& extra = "") {
    return Eff(model, 0, "Bars", startMs, endMs, Pal("#FF8020", "#10C0F0"), "E_SLIDER_Bars_BarCount=3" + extra);
}

struct FileBacked {
    FileBacked() {
        SequenceData::SetFileBackedForTesting(true);
        SequenceData::SetBlockSizeLimitForTesting(1200000);
    }
    ~FileBacked() {
        SequenceData::SetFileBackedForTesting(false);
        SequenceData::SetBlockSizeLimitForTesting(0);
        SequenceData::FailTempFilesForTesting(-1, -1);
        SequenceData::FailDirectWritesForTesting(-1);
    }
};

size_t LitBytes(const Rendered& r) {
    size_t n = 0;
    for (const auto& f : r.data) {
        n += f.size() - std::count(f.begin(), f.end(), 0);
    }
    return n;
}

// Renders the show from file-backed data and checks it against a render in memory.
// Returns how many frames were written directly.
uint64_t DirectWritesMatchingMemory(const ShowSpec& spec) {
    const Rendered memory = Render(spec);
    REQUIRE(memory.rendered);
    REQUIRE(LitBytes(memory) > 0);
    FileBacked fileBacked;
    const auto writes = SequenceData::directWrites.load();
    const Rendered direct = Render(spec);
    REQUIRE(direct.rendered);
    CHECK((direct.data == memory.data));
    return SequenceData::directWrites.load() - writes;
}

void FullRender(Show& show) {
    auto* eng = show.ctx->_renderEngine.get();
    auto& sd = show.ctx->_seqData;
    eng->Render(show.ctx->_sequenceElements, sd, eng->GetRenderTree().GetModels(), {}, 0, (int)sd.NumFrames() - 1, nullptr, true, [](bool) {});
    REQUIRE(WaitDone(*show.ctx));
}

} // namespace

TEST_CASE("Big rows write file-backed frames directly with the same output", "[render2][engine][direct]") {
    // A, B and C meet in the middle of pages, S shares one with C, and no model
    // owns the channels between S and Last.
    ShowSpec spec;
    const std::string curve = GENERATE("", R"(<dimmingCurve><all gamma="2.2" brightness="-10"/></dimmingCurve>)");
    spec.models = BigMatrix("A", 5, curve) + BigMatrix("B", 66005, curve) + BigMatrix("C", 132005, curve) + SingleLine("S", 198005, 40) +
                  SingleLine("Last", 199001, 2);
    spec.modelElements = { "A", "B", "C", "S", "Last" };
    spec.effects = { BigBars("A"), BigBars("B", 0, 700), BigBars("C", 300, 1000), Eff("S", 0, "On", 0, 1000, Pal("#FFFFFF")),
                     Eff("Last", 0, "On", 0, 1000, Pal("#00FF00")) };
    spec.modelBlending = GENERATE(true, false);
    INFO("blending " << spec.modelBlending << " curve " << !curve.empty());
    CHECK(DirectWritesMatchingMemory(spec) >= 20 + 14 + 14);
}

TEST_CASE("A row over a directly written one blends with it", "[render2][engine][direct]") {
    ShowSpec spec;
    spec.models = BigMatrix("A", 5) + SingleLine("S", 66005, 10);
    spec.groups = R"(<modelGroup name="G" models="A,S"/>)";
    spec.modelElements = { "A", "S", "G" };
    spec.effects = { BigBars("A"), Eff("G", 0, "On", 200, 600, Pal("#0000FF"), "T_SLIDER_EffectLayerMix=50") };
    CHECK(DirectWritesMatchingMemory(spec) == 20);
}

TEST_CASE("A big row over other rows is written directly with the same output", "[render2][engine][direct]") {
    ShowSpec spec;
    const std::string curve = GENERATE("", R"(<dimmingCurve><all gamma="2.2" brightness="-10"/></dimmingCurve>)");
    spec.modelBlending = GENERATE(true, false);
    INFO("blending " << spec.modelBlending << " curve " << !curve.empty());
    // A's first and last pages also hold channels of L and R.
    spec.models = SingleLine("L", 1, 5) + BigMatrix("A", 16, curve) + SingleLine("R", 66016, 10);
    spec.effects = { Eff("L", 0, "On", 0, 1000, Pal("#FF0000")), Eff("R", 0, "On", 0, 1000, Pal("#0000FF")) };
    const std::string mix = "T_SLIDER_EffectLayerMix=50";
    uint64_t least = 20;

    SECTION("a model inside it") {
        spec.models += SingleLine("S", 2000, 10);
        spec.modelElements = { "S", "L", "R", "A" };
        // A loads black until S starts.
        spec.effects.push_back(Eff("S", 0, "On", 500, 1000, Pal("#00FF00")));
        spec.effects.push_back(BigBars("A", 0, 1000, "," + mix));
    }
    SECTION("a group it is in") {
        spec.groups = R"(<modelGroup name="G" models="L,A,R"/>)";
        spec.modelElements = { "L", "R", "G", "A" };
        spec.effects.push_back(BigBars("G"));
        spec.effects.push_back(Eff("A", 0, "On", 200, 600, Pal("#00FF00"), mix));
        least = 8;
    }
    SECTION("another matrix written directly") {
        spec.models += BigMatrix("B", 16);
        spec.modelElements = { "L", "R", "B", "A" };
        spec.effects.push_back(BigBars("B"));
        spec.effects.push_back(Eff("A", 0, "On", 200, 600, Pal("#00FF00"), mix));
        least = 20 + 8;
    }
    SECTION("and under one more") {
        spec.groups = R"(<modelGroup name="G" models="L,A,R"/>)";
        spec.models += SingleLine("S", 40000, 10);
        spec.modelElements = { "S", "L", "R", "A", "G" };
        spec.effects.push_back(Eff("S", 0, "On", 0, 1000, Pal("#00FF00")));
        spec.effects.push_back(BigBars("A", 0, 1000, "," + mix));
        spec.effects.push_back(Eff("G", 0, "On", 300, 800, Pal("#0000FF"), mix));
    }
    CHECK(DirectWritesMatchingMemory(spec) >= least);
}

TEST_CASE("Groups, small models and models with gaps are not written directly", "[render2][engine][direct]") {
    ShowSpec spec;
    spec.models = BigMatrix("A", 5);
    spec.modelElements = { "A" };
    spec.effects = { BigBars("A") };

    SECTION("a group") {
        spec.models += SingleLine("S", 66005, 10);
        spec.groups = R"(<modelGroup name="G" models="A,S"/>)";
        spec.modelElements = { "G" };
        spec.effects = { BigBars("G") };
    }
    SECTION("a model with a gap another one is in") {
        spec.models = R"(<model name="A" DisplayAs="Matrix" StartChannel="1" NumStrings="2" NodesPerString="11000" StrandsPerString="50" StringType="RGB Nodes" Advanced="1" String1="1" String2="33101"/>)" +
                      SingleLine("S", 33010, 10);
        spec.modelElements = { "A", "S" };
        spec.effects.push_back(Eff("S", 0, "On", 0, 1000, Pal("#00FF00")));
    }
    SECTION("a model that is not big enough") {
        spec.models = BigMatrix("A", 5, "", 21800);
    }
    CHECK(DirectWritesMatchingMemory(spec) == 0);
}

TEST_CASE("Rows with submodel, strand or node effects are not written directly", "[render2][engine][direct]") {
    ShowSpec spec;
    spec.models = BigMatrix("A", 5, R"(<subModel name="s" layout="horizontal" type="ranges" bufferstyle="Default" line0="1-5000"/>)");
    spec.modelElements = { "A" };
    spec.effects = { BigBars("A") };
    std::string open, close;
    SECTION("submodel") {
        open = R"(<SubModelEffectLayer name="s">)";
        close = "</SubModelEffectLayer>";
    }
    SECTION("strand") {
        open = R"(<Strand index="1">)";
        close = "</Strand>";
    }
    SECTION("node") {
        open = R"(<Strand index="0"><Node index="2">)";
        close = "</Node></Strand>";
    }
    // the same effect again, on part of the model
    std::string xsq = BuildXsq(spec);
    const std::string layer = "<EffectLayer>";
    const size_t start = xsq.find(layer) + layer.size();
    const size_t end = xsq.find("</EffectLayer>", start);
    REQUIRE(end != std::string::npos);
    xsq.insert(xsq.find("</Element>", end), open + xsq.substr(start, end - start) + close);

    Show memory(spec, xsq);
    REQUIRE(memory.result.rendered);
    REQUIRE_FALSE((memory.result.data == Render(spec).data));
    FileBacked fileBacked;
    const auto writes = SequenceData::directWrites.load();
    Show file(spec, xsq);
    REQUIRE(file.result.rendered);
    CHECK((file.result.data == memory.result.data));
    CHECK(SequenceData::directWrites.load() == writes);
}

TEST_CASE("Only a render that swapped the storage writes directly", "[render2][engine][direct]") {
    ShowSpec spec;
    spec.models = BigMatrix("A", 5) + SingleLine("S", 66005, 10);
    spec.modelElements = { "A", "S" };
    spec.effects = { BigBars("A"), Eff("S", 0, "On", 0, 1000, Pal("#00FF00")) };
    Show memory(spec);
    REQUIRE(memory.result.rendered);
    FileBacked fileBacked;
    Show show(spec);
    REQUIRE(show.result.rendered);
    REQUIRE((show.result.data == memory.result.data));
    const auto writes = SequenceData::directWrites.load();

    SECTION("not a frame range") {
        for (Show* s : { &memory, &show }) {
            auto* eng = s->ctx->_renderEngine.get();
            FillAll(s->ctx->_seqData, 0x11);
            eng->Render(s->ctx->_sequenceElements, s->ctx->_seqData, eng->GetRenderTree().GetModels(), {}, 3, 12, nullptr, true, [](bool) {});
            REQUIRE(WaitDone(*s->ctx));
        }
        CHECK(SequenceData::directWrites.load() == writes);
    }
    SECTION("not without a clear") {
        for (Show* s : { &memory, &show }) {
            auto* eng = s->ctx->_renderEngine.get();
            FillAll(s->ctx->_seqData, 0x11);
            eng->Render(s->ctx->_sequenceElements, s->ctx->_seqData, eng->GetRenderTree().GetModels(), {}, 0, 19, nullptr, false, [](bool) {});
            REQUIRE(WaitDone(*s->ctx));
        }
        CHECK(SequenceData::directWrites.load() == writes);
    }
    SECTION("not when there was no file to swap in") {
        FillAll(show.ctx->_seqData, 0x11);
        SequenceData::FailTempFilesForTesting(0, -1);
        FullRender(show);
        CHECK(SequenceData::directWrites.load() == writes);
    }
    SECTION("an edit, then a full render that drops the old output") {
        for (Show* s : { &memory, &show }) {
            Effect* e = FirstEffect(*s->ctx, "A");
            e->SetPalette("C_BUTTON_Palette1=#0000FF,C_CHECKBOX_Palette1=1");
            ResetDirty(*s->ctx);
            s->ctx->RenderEffectForModel("A", 0, 400, false);
            REQUIRE(WaitDone(*s->ctx));
            s->Capture();
        }
        CHECK(SequenceData::directWrites.load() == writes);
        CHECK((show.result.data == memory.result.data));
        for (Show* s : { &memory, &show }) {
            FirstEffect(*s->ctx, "A")->SetEndTimeMS(500);
            FullRender(*s);
        }
        CHECK(SequenceData::directWrites.load() == writes + 10);
    }
    memory.Capture();
    show.Capture();
    CHECK((show.result.data == memory.result.data));
}

TEST_CASE("A failed direct write leaves the output as it was", "[render2][engine][direct]") {
    // With a dimming curve, taking a frame's colours a second time would dim them twice.
    ShowSpec spec;
    spec.models = BigMatrix("A", 5, R"(<dimmingCurve><all gamma="2.2" brightness="-10"/></dimmingCurve>)");
    spec.modelElements = { "A" };
    spec.effects = { BigBars("A") };
    const Rendered memory = Render(spec);
    REQUIRE(memory.rendered);
    const int good = GENERATE(0, 7);
    FileBacked fileBacked;
    SequenceData::FailDirectWritesForTesting(good);
    const auto writes = SequenceData::directWrites.load();
    const Rendered direct = Render(spec);
    REQUIRE(direct.rendered);
    CHECK((direct.data == memory.data));
    CHECK(SequenceData::directWrites.load() == writes + good);
}
#endif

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

namespace {
// Stops every render the moment it is asked whether that is done.
struct StoppingContext : HeadlessRenderContext {
    bool stop = false;
    bool IsRenderDone() override {
        if (stop && _renderEngine) {
            for (RenderProgressInfo* r : _renderEngine->GetRenderProgressInfo()) r->abortRequested = true;
        }
        return HeadlessRenderContext::IsRenderDone();
    }
};
} // namespace

TEST_CASE("A full render that was stopped leaves the frames older than the layout", "[render2][engine]") {
    Show show(TwoModels());
    REQUIRE(show.result.rendered);
    StoppingContext ctx;
    REQUIRE(ctx.LoadShowFolder(show.dir.path.string()));
    REQUIRE(ctx.OpenSequence(show.xsqPath));
    REQUIRE(ctx.RenderAndWait(60000));
    auto& sd = ctx._seqData;
    sd.SetLayoutIsNewer(true);
    ctx.stop = true;
    CHECK_FALSE(ctx.RenderAndWait(60000));
    CHECK(sd.LayoutIsNewer());
    ctx.stop = false;
    REQUIRE(ctx.RenderAndWait(60000));
    CHECK_FALSE(sd.LayoutIsNewer());
}

TEST_CASE("A layout edit made while a full render runs is newer than its frames", "[render2][engine]") {
    SequenceData sd;
    sd.SetLayoutIsNewer(true);
    const uint32_t atStart = sd.LayoutEdits();
    sd.SetLayoutIsNewer(true);
    sd.RenderedLayoutEdits(atStart);
    CHECK(sd.LayoutIsNewer());
    sd.RenderedLayoutEdits(sd.LayoutEdits());
    CHECK_FALSE(sd.LayoutIsNewer());
    sd.RenderedLayoutEdits(atStart); // an older one that ends later
    CHECK_FALSE(sd.LayoutIsNewer());
}

TEST_CASE("Only a full render brings the frames up to a newer layout", "[render2][engine]") {
    Show show(TwoModels());
    REQUIRE(show.result.rendered);
    auto& sd = show.ctx->_seqData;
    CHECK_FALSE(sd.LayoutIsNewer());
    sd.SetLayoutIsNewer(true);
    show.ctx->RenderEffectForModel("A", 0, 1000000, true);
    REQUIRE(WaitDone(*show.ctx));
    CHECK(sd.LayoutIsNewer());

    // A time range that happens to be the whole sequence, as RenderTimeSlice renders it.
    auto* eng = show.ctx->_renderEngine.get();
    eng->Render(show.ctx->_sequenceElements, sd, eng->GetRenderTree().GetModels(), {}, 0, (int)sd.NumFrames() - 1, nullptr, true, [](bool) {});
    REQUIRE(WaitDone(*show.ctx));
    CHECK(sd.LayoutIsNewer());

    REQUIRE(show.ctx->RenderAndWait(60000));
    CHECK_FALSE(sd.LayoutIsNewer());
}

#ifdef USE_MMAP_BLOCKS
TEST_CASE("Nothing is rendered when its frames could fill the storage", "[render2][engine][freestorage]") {
    struct Reset {
        ~Reset() {
            SequenceData::SetFileBackedForTesting(false);
            SequenceData::SetFreeStorageForTesting(-1);
        }
    } reset;
    SequenceData::SetFileBackedForTesting(true);
    Show show(TwoModels());
    REQUIRE(show.result.rendered);
    auto& sd = show.ctx->_seqData;
    auto* eng = show.ctx->_renderEngine.get();
    ResetDirty(*show.ctx);
    // New files, so that every frame needs storage again.
    REQUIRE(sd.ZeroFileBackedBlocks());
    std::vector<SequenceData::Storage> told;
    eng->SetOnStorageShort([&](const SequenceData::Storage& s) { told.push_back(s); });
    SequenceData::SetFreeStorageForTesting(0);

    SECTION("an edit") {
        show.ctx->RenderEffectForModel("A", 0, 1000, false);
        CHECK(show.ctx->IsRenderDone());
        REQUIRE(told.size() == 1);
        CHECK(told[0].needed > 0);
        CHECK(told[0].available == 0);
        show.Capture();
        CHECK(show.result.rgb(5, 0) == Rgb{ 0, 0, 0 });
        CHECK(show.ctx->RowsLeftOutOfRender() == std::vector<std::string>{ "A" });

        SequenceData::SetFreeStorageForTesting(100000000);
        show.ctx->RenderEffectForModel("A", 0, 1000, false);
        REQUIRE(WaitDone(*show.ctx));
        CHECK(told.size() == 1);
        CHECK(show.ctx->RowsLeftOutOfRender().empty());
        show.Capture();
        CHECK(show.result.rgb(5, 0) == kRed);
    }
    SECTION("the models an edit made dirty") {
        FirstEffect(*show.ctx, "A")->SetPalette("C_BUTTON_Palette1=#0000FF,C_CHECKBOX_Palette1=1");
        eng->RenderDirtyModels(show.ctx->_sequenceElements, sd, false, show.ctx->modelsChangeCount);
        CHECK(show.ctx->IsRenderDone());
        CHECK(told.size() == 1);
        // left out, not waiting
        int st, ed;
        show.ctx->_sequenceElements.GetElement("A")->GetDirtyRange(st, ed);
        CHECK(st == -1);
        CHECK(show.ctx->RowsLeftOutOfRender() == std::vector<std::string>{ "A" });
        show.Capture();
        CHECK(show.result.rgb(5, 0) == Rgb{ 0, 0, 0 });
    }
    SECTION("a short edit of a row that is dirty from end to end") {
        const uint64_t frame = sd.StorageToWrite(5, 5).needed;
        REQUIRE(frame > 0);
        REQUIRE(sd.StorageToWrite(0, 19).needed > frame * 2);
        FirstEffect(*show.ctx, "A")->SetPalette("C_BUTTON_Palette1=#0000FF,C_CHECKBOX_Palette1=1");
        SequenceData::SetFreeStorageForTesting(frame * 2);
        show.ctx->RenderEffectForModel("A", 250, 250, false);
        CHECK(show.ctx->IsRenderDone());
        REQUIRE(told.size() == 1);
        CHECK(told[0].needed > frame * 2);
    }
    SECTION("an edit while other renders have yet to write their frames") {
        // twenty frames; the edit takes 5 to 9
        const uint64_t edit = sd.StorageToWrite(5, 9).needed;
        REQUIRE(edit > 0);
        ResetDirty(*show.ctx);
        auto fits = [&](uint64_t free) {
            SequenceData::SetFreeStorageForTesting((int64_t)free);
            return eng->HasStorageFor(show.ctx->_sequenceElements, sd, {}, nullptr, 5, 9);
        };
        CHECK(fits(edit));
        CHECK_FALSE(fits(edit - 1));

        auto& batches = eng->GetRenderProgressInfo();
        REQUIRE(batches.empty());
        std::list<RenderProgressInfo> others;
        auto start = [&](int first, int last) -> RenderProgressInfo& {
            auto& b = others.emplace_back([](bool) {});
            b.seqData = &sd;
            b.firstWritten = first;
            b.lastWritten = last;
            batches.push_back(&b);
            return b;
        };
        auto& same = start(6, 8);
        CHECK(fits(edit)); // the same frames
        auto& next = start(8, 14);
        CHECK_FALSE(fits(edit * 2 - 1)); // 10 to 14 more
        CHECK(fits(edit * 2));
        auto& again = start(10, 14);
        CHECK(fits(edit * 2)); // counted once
        next.completed.store(true);
        again.abortRequested.store(true);
        CHECK(fits(edit)); // done or stopped
        (void)same;
        batches.clear();
    }
    SECTION("a render keeps the storage for all it will write") {
        FirstEffect(*show.ctx, "A")->SetPalette("C_BUTTON_Palette1=#0000FF,C_CHECKBOX_Palette1=1");
        SequenceData::SetFreeStorageForTesting(100000000);
        show.ctx->RenderEffectForModel("A", 250, 250, false);
        REQUIRE_FALSE(eng->GetRenderProgressInfo().empty());
        const RenderProgressInfo* rpi = eng->GetRenderProgressInfo().back();
        CHECK(rpi->startFrame > 0);
        CHECK(rpi->firstWritten == 0); // dirty from end to end
        CHECK(rpi->lastWritten == 19);
        REQUIRE(WaitDone(*show.ctx));
    }
    SECTION("a headless render") {
        CHECK_FALSE(show.ctx->RenderAndWait(60000));
        CHECK_FALSE(show.ctx->StorageProblem().empty());
        show.Capture();
        CHECK(show.result.rgb(5, 0) == Rgb{ 0, 0, 0 });

        SequenceData::SetFreeStorageForTesting(100000000);
        CHECK(show.ctx->RenderAndWait(60000));
        CHECK(show.ctx->StorageProblem().empty());
        show.Capture();
        CHECK(show.result.rgb(5, 0) == kRed);
    }
}
#endif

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
#ifdef USE_MMAP_BLOCKS
    // too little free storage for the copy
    SequenceData::SetFileBackedForTesting(true);
    SequenceData::SetFreeStorageForTesting(0);
    auto refused = eng->ExportModelData("B", show.ctx->_seqData);
    SequenceData::SetFreeStorageForTesting(-1);
    SequenceData::SetFileBackedForTesting(false);
    CHECK(refused.data == nullptr);
#endif
}

TEST_CASE("ExportModelData exports black for nodes past the end of the data", "[render2][engine]") {
    Show show(TwoModels());
    REQUIRE(show.result.rendered);
    auto* eng = show.ctx->_renderEngine.get();
    // B's first node (channels 6-8) is in the data; its second (9-11) only partly.
    SequenceData source;
    source.init(10, 2, 50, false);
    REQUIRE(source.NumChannels() == 10);
    for (unsigned f = 0; f < 2; ++f) {
        for (unsigned c = 0; c < 10; ++c) {
            source[f][c] = 0x33;
        }
        // the bytes after the frame's channels, which the second node would read
        std::fill_n(&source[f][0] + 10, 2, 0x77);
    }
    auto exp = eng->ExportModelData("B", source);
    REQUIRE(exp.data != nullptr);
    REQUIRE(exp.data->NumChannels() == 6);
    for (unsigned f = 0; f < 2; ++f) {
        INFO(f);
        for (unsigned c = 0; c < 3; ++c) {
            CHECK((*exp.data)[f][c] == 0x33);
        }
        for (unsigned c = 3; c < 6; ++c) {
            CHECK((*exp.data)[f][c] == 0);
        }
    }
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

TEST_CASE("A render batch is stopped when it was aborted or never began, not when rows were left out", "[render2][engine]") {
    RenderProgressInfo pi([](bool) {});
    pi.totalJobs = 3;
    CHECK_FALSE(pi.IsStopped());
    CHECK_FALSE(pi.IsIncomplete());

    // the other rows were rendered
    pi.setupFailed.store(true);
    CHECK_FALSE(pi.IsStopped());
    CHECK(pi.IsIncomplete());

    // the setup failed before it had any job
    pi.totalJobs = 0;
    CHECK(pi.IsStopped());

    pi.setupFailed.store(false);
    CHECK_FALSE(pi.IsStopped());
    pi.totalJobs = 3;
    pi.abortRequested.store(true);
    CHECK(pi.IsStopped());
    CHECK(pi.IsIncomplete());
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

TEST_CASE("A finished batch reports its own abort, not the engine's count", "[render2][engine]") {
    ShowSpec s;
    s.models = Matrix("M", 1, 64, 64);
    s.durationMs = 100;
    s.effects.push_back(Eff("M", 0, "On", 0, 100, Pal("#FF0000")));
    Show show(s);
    REQUIRE(show.result.rendered);
    s.durationMs = 30000;
    s.effects.clear();
    s.effects.push_back(Eff("M", 0, "Plasma", 0, 30000, Pal("#FF0000", "#00FF00"), "B_SLIDER_Blur=8"));
    REQUIRE(show.ctx->OpenSequence(show.dir.Write("long.xsq", BuildXsq(s))));
    auto* eng = show.ctx->_renderEngine.get();
    REQUIRE(eng != nullptr);
    eng->BuildRenderTree(show.ctx->_sequenceElements, show.ctx->modelsChangeCount);
    std::atomic<int> calls{ 0 };
    std::atomic<bool> aborted{ false };
    const bool abort = GENERATE(true, false);
    const int lastFrame = abort ? (int)show.ctx->_seqData.NumFrames() - 1 : 1;
    eng->Render(show.ctx->_sequenceElements, show.ctx->_seqData, eng->GetRenderTree().GetModels(), {}, 0,
                lastFrame, nullptr, true, [&](bool a) { aborted = a; ++calls; });
    if (abort) {
        eng->SignalAbort();
    }
    // Let the batch complete without draining it, as happens while the host is busy.
    bool completed = false;
    for (int i = 0; i < 6000 && !completed; ++i) {
        show.ctx->ForEachRenderProgress([&](RenderProgressInfo* rpi) { completed = rpi->completed.load(); });
        if (!completed) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    REQUIRE(completed);
    // What the next Render() does before this batch is drained.
    eng->ResetAbortedRenderJobs();
    REQUIRE(WaitDone(*show.ctx));
    CHECK(calls == 1);
    CHECK(aborted == abort);
}

TEST_CASE("A finished row gives its buffers back while the rest of its batch renders", "[render2][engine]") {
    // A and B share no channels.  A is big enough to render frames in parallel
    // clones.
    ShowSpec s;
    s.models = Matrix("A", 1, 64, 64) + Matrix("B", 64 * 64 * 3 + 1, 64, 64);
    s.modelElements = { "A", "B" };
    s.effects.push_back(Eff("A", 0, "On", 0, 1000, Pal("#FF0000")));
    s.effects.push_back(Eff("B", 0, "On", 0, 1000, Pal("#00FF00")));
    Show show(s);
    REQUIRE(show.result.rendered);
    const std::vector<std::vector<uint8_t>> expected = show.result.data;
    auto* eng = show.ctx->_renderEngine.get();
    REQUIRE(eng != nullptr);
    auto* b = dynamic_cast<ModelElement*>(show.ctx->_sequenceElements.GetElement("B"));
    REQUIRE(b != nullptr);

    bool finished = false, batchDone = false;
    uint64_t held = 0, heldByB = 0;
    {
        // B can't render a frame until this is released.
        std::unique_lock<std::recursive_timed_mutex> holdB(b->GetRenderLock());
        eng->Render(show.ctx->_sequenceElements, show.ctx->_seqData, eng->GetRenderTree().GetModels(), {}, 0,
                    (int)show.ctx->_seqData.NumFrames() - 1, nullptr, true, [](bool) {});
        for (int i = 0; i < 6000 && !finished; ++i) {
            show.ctx->ForEachRenderProgress([&](RenderProgressInfo* rpi) {
                batchDone = rpi->completed.load();
                for (int r = 0; r < rpi->numRows.load(); ++r) {
                    IRenderJobStatus* job = rpi->jobs[r];
                    if (job == nullptr) {
                        continue;
                    }
                    if (job->GetName() == "A" && job->GetCurrentFrame() == END_OF_RENDER_FRAME) {
                        finished = true;
                        held = job->GetBufferMemoryBytes();
                    } else if (job->GetName() == "B") {
                        heldByB = job->GetBufferMemoryBytes();
                    }
                }
            });
            if (!finished) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    CHECK(finished);
    CHECK_FALSE(batchDone);
    CHECK(held == 0);
    CHECK(heldByB > 0);
    REQUIRE(WaitDone(*show.ctx));
    show.Capture();
    const bool same = show.result.data == expected;
    CHECK(same);
}

TEST_CASE("A full render frees render setup's channel map; an edit render keeps it", "[render2][engine]") {
    ShowSpec s;
    s.models = Matrix("M", 1, 600, 600); // 1,080,000 channels
    s.durationMs = 100;
    s.effects.push_back(Eff("M", 0, "On", 0, 100, Pal("#FF0000")));
    Show show(s);
    REQUIRE(show.result.rendered);
    CHECK(show.result.rgb(0, 0) == kRed);
    auto* eng = show.ctx->_renderEngine.get();
    CHECK(eng->ChannelMapBytes() == 0);

    auto& sd = show.ctx->_seqData;
    std::list<Model*> restrict{ show.ctx->AllModels["M"] };
    REQUIRE(restrict.front() != nullptr);
    eng->Render(show.ctx->_sequenceElements, sd, eng->GetRenderTree().GetModels(), restrict, 0, 1, nullptr, true, [](bool) {});
    REQUIRE(WaitDone(*show.ctx));
    CHECK(eng->ChannelMapBytes() > 1080000ull * sizeof(std::vector<int>));

    eng->Render(show.ctx->_sequenceElements, sd, eng->GetRenderTree().GetModels(), {}, 0, 1, nullptr, true, [](bool) {});
    REQUIRE(WaitDone(*show.ctx));
    CHECK(eng->ChannelMapBytes() == 0);
    show.Capture();
    CHECK(show.result.rgb(1, 0) == kRed);
}

TEST_CASE("Render setup's channel map is freed by a memory warning and by closing the sequence", "[render2][engine]") {
    MemoryLimitOverride highLimit(1024 * 1024);
    Show show(TwoModels());
    REQUIRE(show.result.rendered);
    auto* eng = show.ctx->_renderEngine.get();
    auto& sd = show.ctx->_seqData;
    std::list<Model*> restrict{ show.ctx->AllModels["A"] };
    REQUIRE(restrict.front() != nullptr);
    auto editRender = [&] {
        eng->Render(show.ctx->_sequenceElements, sd, eng->GetRenderTree().GetModels(), restrict, 0, 1, nullptr, true, [](bool) {});
    };
    // The batch can finish before the setup job has left its queue, and a release
    // asked for in that gap is done by the job on its way out.
    auto freed = [&] {
        for (int i = 0; i < 1000 && eng->ChannelMapBytes() != 0; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return eng->ChannelMapBytes() == 0;
    };

    editRender();
    REQUIRE(WaitDone(*show.ctx));
    REQUIRE(eng->ChannelMapBytes() > 0);
    CHECK_FALSE(show.ctx->HandleRenderMemoryWarning());
    CHECK(freed());

    // Still renders, and builds the map again.
    FillAll(sd, 0);
    editRender();
    REQUIRE(WaitDone(*show.ctx));
    show.Capture();
    CHECK(show.result.rgb(0, 0) == kRed);
    REQUIRE(eng->ChannelMapBytes() > 0);

    REQUIRE(show.ctx->CloseSequence());
    CHECK(freed());
}

TEST_CASE("Memory warnings sent while renders are being set up leave the output right", "[render2][engine]") {
    MemoryLimitOverride highLimit(1024 * 1024);
    Show show(TwoModels());
    REQUIRE(show.result.rendered);
    auto* eng = show.ctx->_renderEngine.get();
    auto& sd = show.ctx->_seqData;
    std::list<Model*> restrict{ show.ctx->AllModels["A"] };
    for (int i = 0; i < 200; ++i) {
        eng->Render(show.ctx->_sequenceElements, sd, eng->GetRenderTree().GetModels(), restrict, 0, 1, nullptr, true, [](bool) {});
        show.ctx->HandleRenderMemoryWarning();
        REQUIRE(WaitDone(*show.ctx));
        show.ctx->HandleRenderMemoryWarning();
    }
    show.Capture();
    CHECK(show.result.rgb(0, 0) == kRed);
}

TEST_CASE("Render setup's channel map grows to the size it needs, not double", "[render2][engine]") {
    Show show(TwoModels());
    REQUIRE(show.result.rendered);
    auto* eng = show.ctx->_renderEngine.get();
    auto& sd = show.ctx->_seqData;
    std::list<Model*> restrict{ show.ctx->AllModels["A"] };
    auto editRender = [&](unsigned channels) {
        sd.init(channels, sd.NumFrames(), sd.FrameTime());
        eng->Render(show.ctx->_sequenceElements, sd, eng->GetRenderTree().GetModels(), restrict, 0, 1, nullptr, true, [](bool) {});
        REQUIRE(WaitDone(*show.ctx));
        return eng->ChannelMapBytes();
    };
    const uint64_t before = editRender(100000);
    REQUIRE(before >= 100000 * sizeof(std::vector<int>));
    const uint64_t after = editRender(100010);
    CHECK(after >= 100010 * sizeof(std::vector<int>));
    CHECK(after < before + before / 10);
}

TEST_CASE("A render with no jobs frees what it built for each row", "[render2][engine]") {
    ShowSpec s = TwoModels();
    s.effects.clear();
    Show show(s);
    REQUIRE(show.result.loaded);
    auto* eng = show.ctx->_renderEngine.get();
    REQUIRE(eng != nullptr);
    auto render = [&] {
        eng->Render(show.ctx->_sequenceElements, show.ctx->_seqData, eng->GetRenderTree().GetModels(), {}, 0, 1, nullptr, true, [](bool) {});
        REQUIRE(WaitDone(*show.ctx));
    };
    REQUIRE(eng->GetRenderTree().GetModels().size() == 2);
    const int before = RenderEngine::LiveAggregatorsForTests();
    for (int i = 0; i < 10; ++i) {
        render();
    }
    // The batch is marked complete just before setup returns and frees the rows.
    for (int i = 0; i < 1000 && RenderEngine::LiveAggregatorsForTests() > before; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK(RenderEngine::LiveAggregatorsForTests() <= before);
}

namespace {
// Throws from inside RenderJob's constructor, just after it attaches to its row.
struct ThrowingModelContext : HeadlessRenderContext {
    std::thread::id testThread = std::this_thread::get_id();
    std::atomic<bool> armed{ false };
    mutable std::atomic<int> thrown{ 0 };
    Model* GetModel(const std::string& name) const override {
        if (armed && name == "R0" && std::this_thread::get_id() != testThread) {
            ++thrown;
            throw std::bad_alloc();
        }
        return HeadlessRenderContext::GetModel(name);
    }
};
}

TEST_CASE("A row whose render job can't be built lets go of its element and the other rows render", "[render2][engine]") {
    // Eight rows and up are built in parallel, fewer in order.
    const int rows = GENERATE(2, 12);
    CAPTURE(rows);
    ShowSpec s;
    s.models.clear();
    s.modelElements.clear();
    for (int i = 0; i < rows; ++i) {
        const std::string name = "R" + std::to_string(i);
        s.models += SingleLine(name, 1 + i * 6, 2);
        s.modelElements.push_back(name);
        s.effects.push_back(Eff(name, 0, "On", 0, 1000, Pal("#FF0000")));
    }
    Show show(s);
    REQUIRE(show.result.rendered);

    ThrowingModelContext ctx;
    REQUIRE(ctx.LoadShowFolder(show.dir.path.string()));
    REQUIRE(ctx.OpenSequence(show.xsqPath));
    auto* row = dynamic_cast<ModelElement*>(ctx._sequenceElements.GetElement("R0"));
    REQUIRE(row != nullptr);
    auto lit = [&](int r) { return ctx._seqData[0][r * 6] == 255; };

    ctx.armed = true;
    // Finishes, but is not reported as a complete render.
    CHECK_FALSE(ctx.RenderAndWait(60000));
    REQUIRE(ctx.IsRenderDone());
    // Nor as a stopped one, whose frames are never saved.
    CHECK_FALSE(ctx.RenderStopped());
    CHECK(ctx.thrown == 1);
    CHECK(ctx.RowsLeftOutOfRender() == std::vector<std::string>{ "R0" });
    seqauto_test::TestHost host(ctx);
    nlohmann::json reply = nlohmann::json::object();
    CHECK(SeqAuto::AddRenderCompleteness(host, reply));
    CHECK(reply["incomplete"] == true);
    CHECK(reply["skippedRows"] == nlohmann::json::array({ "R0" }));
    CHECK(row->GetWaitCount() == 0);
    // Still attached, the element's destructor would hang the test here.
    while (row->GetWaitCount() > 0) {
        row->DetachRenderJob();
    }
    CHECK_FALSE(lit(0));
    for (int r = 1; r < rows; ++r) {
        CHECK(lit(r));
    }

    ctx.armed = false;
    REQUIRE(ctx.RenderAndWait(60000));
    CHECK(lit(0));
    CHECK(ctx.RowsLeftOutOfRender().empty());

    ctx.armed = true;
    CHECK_FALSE(ctx.RenderAndWait(60000));
    CHECK_FALSE(ctx.RowsLeftOutOfRender().empty());
    CHECK(ctx.CloseSequence());
    CHECK(ctx.RowsLeftOutOfRender().empty());
}

namespace {
struct ReinitCountingContext : HeadlessRenderContext {
    int reinits = 0;
    void OnSequenceDataReinitialized() override { ++reinits; }
};
}

TEST_CASE("Reallocating the sequence data tells the host its frames are blank", "[render2][engine]") {
    ShowSpec s;
    s.durationMs = 1000;
    s.effects.push_back(Eff("M", 0, "On", 0, 1000, Pal("#FF0000")));
    Show show(s);
    REQUIRE(show.result.loaded);
    ReinitCountingContext ctx;
    REQUIRE(ctx.LoadShowFolder(show.dir.path.string()));
    REQUIRE(ctx.OpenSequence(show.xsqPath));
    const int afterOpen = ctx.reinits;
    CHECK(afterOpen >= 1);
    // Same shape: the frames are kept, so nothing is reported.
    ctx.EnsureSequenceDataSized();
    CHECK(ctx.reinits == afterOpen);
    // A longer sequence reallocates and blanks every frame.
    ctx._sequenceFile->SetSequenceDurationMS(2000);
    ctx.OnSequenceSettingsChanged(true, false);
    CHECK(ctx._seqData.NumFrames() == 40);
    CHECK(ctx.reinits == afterOpen + 1);
}

TEST_CASE("A channel count that isn't a multiple of four doesn't reallocate the sequence data", "[render2][engine]") {
    ShowSpec s;
    s.models = Matrix("M", 1, 1, 50); // 150 channels
    s.durationMs = 1000;
    s.effects.push_back(Eff("M", 0, "On", 0, 1000, Pal("#FF0000")));
    Show show(s);
    REQUIRE(show.result.loaded);
    ReinitCountingContext ctx;
    REQUIRE(ctx.LoadShowFolder(show.dir.path.string()));
    REQUIRE(ctx.OpenSequence(show.xsqPath));
    REQUIRE(ctx._seqData.NumChannels() == 152);
    const int afterOpen = ctx.reinits;
    ctx._seqData[3][5] = 77;
    ctx.EnsureSequenceDataSized();
    CHECK(ctx.reinits == afterOpen);
    CHECK(ctx._seqData[3][5] == 77);
}

TEST_CASE("Stopping renders leaves a batch that already finished alone", "[render2][engine]") {
    ShowSpec s;
    s.durationMs = 1000;
    s.effects.push_back(Eff("M", 0, "On", 0, 1000, Pal("#FF0000")));
    Show show(s);
    REQUIRE(show.result.rendered);
    auto* eng = show.ctx->_renderEngine.get();
    REQUIRE(eng != nullptr);
    eng->BuildRenderTree(show.ctx->_sequenceElements, show.ctx->modelsChangeCount);
    std::atomic<int> calls{ 0 };
    std::atomic<bool> aborted{ false };
    eng->Render(show.ctx->_sequenceElements, show.ctx->_seqData, eng->GetRenderTree().GetModels(), {}, 0,
                (int)show.ctx->_seqData.NumFrames() - 1, nullptr, true, [&](bool a) { aborted = a; ++calls; });
    bool completed = false;
    for (int i = 0; i < 6000 && !completed; ++i) {
        show.ctx->ForEachRenderProgress([&](RenderProgressInfo* rpi) { completed = rpi->completed.load(); });
        if (!completed) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    REQUIRE(completed);
    eng->SignalAbort();
    REQUIRE(WaitDone(*show.ctx));
    CHECK(calls == 1);
    CHECK_FALSE(aborted);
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
size_t CheckOutputMapMatchesNodePath(Show& show, const std::string& model, const ChannelRestriction& restrict, unsigned numChannels,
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
            CheckOutputMapMatchesNodePath(show, model, ChannelRestriction(std::move(restrict)), numChannels);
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
        CheckOutputMapMatchesNodePath(show, group, ChannelRestriction(std::move(restrict)), numChannels);
        // The frame ends inside Plain's 4th node; RedOnly and BGRRed's tail
        // (in Solo, part of BGRRed) fall outside it.
        CheckOutputMapMatchesNodePath(show, group, {}, 130);
        CheckOutputMapMatchesNodePath(show, group, {}, 110);
    }
}

// ---- SetColors skips reloading an all-zero model-blending input ----

namespace {

// A layer's pixels and every node's colour and channel state.
struct LayerState {
    std::vector<uint32_t> pixels;
    std::vector<uint32_t> nodeColors;
    std::vector<uint8_t> nodeChannels;
    bool operator==(const LayerState& o) const {
        return pixels == o.pixels && nodeColors == o.nodeColors && nodeChannels == o.nodeChannels;
    }
};

LayerState StateOf(PixelBufferClass& pb, int layer) {
    LayerState s;
    RenderBuffer& rb = pb.BufferForLayer(layer, -1);
    const xlColor* px = rb.GetPixels();
    for (uint32_t i = 0; i < rb.GetPixelCount(); ++i) {
        s.pixels.push_back(px[i].GetRGBA());
    }
    for (const auto& n : rb.GetNodes()) {
        if (n == nullptr) {
            continue;
        }
        xlColor c;
        n->GetColor(c);
        s.nodeColors.push_back(c.GetRGBA());
        std::vector<uint8_t> ch(n->GetChanCount() + 4, 0);
        n->GetForChannels(ch.data());
        s.nodeChannels.insert(s.nodeChannels.end(), ch.begin(), ch.begin() + n->GetChanCount());
    }
    return s;
}

// M: a 4x4 matrix on channels 1-48. B: a line on 52-63, leaving 49-51 to no
// model; group Rev lists B before M, so its nodes run out of channel order.
// C has a dimming curve; X is a DMX model.
ShowSpec ZeroLoadShow() {
    ShowSpec s;
    s.models = Matrix("M", 1, 4, 4) + SingleLine("B", 52, 4) +
               LineWith("C", 70, 4, "RGB Nodes", R"(<dimmingCurve><all gamma="2.2" brightness="0"/></dimmingCurve>)") +
               "<model name=\"X\" DisplayAs=\"DmxFlame\" StartChannel=\"90\" StringType=\"Single Color White\" EmitterHeads=\"2\" "
               "EmitterAllowPixelFire=\"1\" EmitterArmMode=\"1\" WorldPosX=\"-100\"/>";
    s.groups = R"(<modelGroup name="Rev" models="B,M"/><modelGroup name="Rev2" models="C,M"/>)";
    s.modelElements = { "M" };
    s.effects.push_back(Eff("M", 0, "On", 0, 1000, Pal("#FF0000")));
    return s;
}

struct ZeroLoadFixture {
    Show show;
    unsigned numChannels = 0;
    std::vector<uint8_t> zero;

    ZeroLoadFixture() : show(ZeroLoadShow()) {
        REQUIRE(show.result.rendered);
        numChannels = show.ctx->_seqData.NumChannels();
        REQUIRE(numChannels >= 81); // C ends on channel 81
        zero.assign(numChannels + 16, 0);
    }
    Model& M(const std::string& name) {
        Model* m = show.ctx->GetModel(name);
        REQUIRE(m != nullptr);
        return *m;
    }
    std::unique_ptr<PixelBufferClass> Buffer(const std::string& name, int layers = 2) {
        auto pb = std::make_unique<PixelBufferClass>(show.ctx.get());
        pb->InitBuffer(M(name), layers, show.ctx->_seqData.FrameTime());
        return pb;
    }
    // What one load of `data` leaves in a buffer that never loaded before.
    LayerState FreshLoad(const std::string& name, int layer, const std::vector<uint8_t>& data, unsigned n) {
        auto pb = Buffer(name);
        pb->SetColors(layer, data.data(), n);
        return StateOf(*pb, layer);
    }
};

uint64_t ZeroSkips() {
    return PixelBufferClass::setColorsZeroSkips.load();
}

} // namespace

TEST_CASE("SetColors skips reloading all-zero data into a layer that still holds it", "[render2][engine][zeroload]") {
    ZeroLoadFixture fx;
    for (const char* model : { "M", "Rev", "X" }) {
        INFO(model);
        auto pb = fx.Buffer(model);
        // Something other than a zero load in the layer first.
        std::vector<uint8_t> lit(fx.zero.size(), 0x7F);
        pb->SetColors(2, lit.data(), fx.numChannels);
        CHECK_FALSE(pb->IsLayerZeroLoaded(2));

        const uint64_t before = ZeroSkips();
        pb->SetColors(2, fx.zero.data(), fx.numChannels);
        CHECK(ZeroSkips() == before);
        CHECK(pb->IsLayerZeroLoaded(2));
        const LayerState loaded = StateOf(*pb, 2);
        CHECK((loaded == fx.FreshLoad(model, 2, fx.zero, fx.numChannels)));

        pb->SetColors(2, fx.zero.data(), fx.numChannels);
        CHECK(ZeroSkips() == before + 1);
        CHECK(pb->IsLayerZeroLoaded(2));
        CHECK((StateOf(*pb, 2) == loaded));
    }
}

TEST_CASE("SetColors takes the caller's word that the input is zero", "[render2][engine][zeroload]") {
    ZeroLoadFixture fx;
    for (const char* model : { "M", "Rev", "X", "C" }) {
        INFO(model);
        auto pb = fx.Buffer(model);
        const std::vector<uint8_t> lit(fx.zero.size(), 0x7F);
        pb->SetColors(2, lit.data(), fx.numChannels);
        // a layer that holds something else is still loaded
        CHECK_FALSE(pb->SetColors(2, fx.zero.data(), fx.numChannels, true));
        const LayerState zero = StateOf(*pb, 2);
        CHECK((zero == fx.FreshLoad(model, 2, fx.zero, fx.numChannels)));
        // lit input shows that a skip does not read it
        CHECK(pb->SetColors(2, lit.data(), fx.numChannels, true));
        CHECK((StateOf(*pb, 2) == zero));
    }
    auto pb = fx.Buffer("C");
    pb->SetColors(2, fx.zero.data(), fx.numChannels);
    REQUIRE(pb->IsLayerZeroLoaded(2));
    // a file curve that maps the low inputs to 0 no longer gives black for zero
    TempDir dir;
    std::string body;
    for (int x = 0; x < 256; ++x) {
        body += std::to_string(x <= 200 ? 0 : std::min(255, (x - 200) * 5)) + "\n";
    }
    fx.M("C").SetDimmingInfo({ { "all", { { "filename", dir.Write("curve.txt", body) } } } });
    CHECK_FALSE(pb->SetColors(2, fx.zero.data(), fx.numChannels, true));
}

TEST_CASE("SetColors reports a skip only when it left the layer as it was", "[render2][engine][zeroload]") {
    // The render job counts skips from this result (XL_RENDER_PROFILE), and
    // every load that is not a skip has to return as well.
    ZeroLoadFixture fx;
    for (const char* model : { "M", "Rev", "X", "C" }) {
        INFO(model);
        auto pb = fx.Buffer(model);
        std::vector<uint8_t> lit(fx.zero.size(), 0x7F);
        CHECK_FALSE(pb->SetColors(2, lit.data(), fx.numChannels));
        CHECK_FALSE(pb->SetColors(2, fx.zero.data(), fx.numChannels));
        CHECK(pb->SetColors(2, fx.zero.data(), fx.numChannels));
        CHECK_FALSE(pb->SetColors(2, lit.data(), fx.numChannels));
    }
}

TEST_CASE("SetColors reloads when any channel a node reads is not zero", "[render2][engine][zeroload]") {
    ZeroLoadFixture fx;
    // M's first, middle and last channel; B's first and last (Rev reads B, then M).
    const std::vector<std::pair<std::string, unsigned>> cases = {
        { "M", 0 }, { "M", 23 }, { "M", 47 }, { "Rev", 0 }, { "Rev", 47 }, { "Rev", 51 }, { "Rev", 62 }
    };
    for (const auto& [model, channel] : cases) {
        INFO(model << " channel " << channel);
        auto pb = fx.Buffer(model);
        pb->SetColors(2, fx.zero.data(), fx.numChannels);
        REQUIRE(pb->IsLayerZeroLoaded(2));

        std::vector<uint8_t> data = fx.zero;
        data[channel] = 0x80;
        const uint64_t before = ZeroSkips();
        pb->SetColors(2, data.data(), fx.numChannels);
        CHECK(ZeroSkips() == before);
        CHECK_FALSE(pb->IsLayerZeroLoaded(2));
        CHECK((StateOf(*pb, 2) == fx.FreshLoad(model, 2, data, fx.numChannels)));

        // Back to zero: a full load again, which marks the layer again.
        pb->SetColors(2, fx.zero.data(), fx.numChannels);
        CHECK(ZeroSkips() == before);
        CHECK(pb->IsLayerZeroLoaded(2));
        CHECK((StateOf(*pb, 2) == fx.FreshLoad(model, 2, fx.zero, fx.numChannels)));
    }
}

TEST_CASE("SetColors checks only the channels its nodes read", "[render2][engine][zeroload]") {
    ZeroLoadFixture fx;
    SECTION("a channel between two members of a group") {
        auto pb = fx.Buffer("Rev");
        pb->SetColors(2, fx.zero.data(), fx.numChannels);
        REQUIRE(pb->IsLayerZeroLoaded(2));
        std::vector<uint8_t> data = fx.zero;
        data[48] = data[49] = data[50] = 0xFF; // channels 49-51 belong to no member
        const uint64_t before = ZeroSkips();
        pb->SetColors(2, data.data(), fx.numChannels);
        CHECK(ZeroSkips() == before + 1);
    }
    SECTION("past the end of a frame that ends inside a node") {
        // The frame ends two channels into M's last node, which reads only those two.
        const unsigned n = 47;
        std::vector<uint8_t> data = fx.zero;
        for (size_t c = n; c < data.size(); ++c) {
            data[c] = 0xFF;
        }
        auto pb = fx.Buffer("M");
        pb->SetColors(2, data.data(), n);
        REQUIRE(pb->IsLayerZeroLoaded(2));
        const uint64_t before = ZeroSkips();
        pb->SetColors(2, data.data(), n);
        CHECK(ZeroSkips() == before + 1);
        CHECK((StateOf(*pb, 2) == fx.FreshLoad("M", 2, data, n)));

        // ...but a lit byte the clamped node does read is loaded.
        data[n - 1] = 0x40;
        pb->SetColors(2, data.data(), n);
        CHECK(ZeroSkips() == before + 1);
        CHECK((StateOf(*pb, 2) == fx.FreshLoad("M", 2, data, n)));
    }
    SECTION("a different frame size") {
        auto pb = fx.Buffer("M");
        pb->SetColors(2, fx.zero.data(), fx.numChannels);
        REQUIRE(pb->IsLayerZeroLoaded(2));
        const uint64_t before = ZeroSkips();
        pb->SetColors(2, fx.zero.data(), 40);
        CHECK(ZeroSkips() == before);
        CHECK(pb->IsLayerZeroLoaded(2));
    }
}

TEST_CASE("SetColors skips a zero reload on a dimming-curve buffer while the curve is unchanged", "[render2][engine][zeroload]") {
    ZeroLoadFixture fx;
    for (const char* model : { "C", "Rev2" }) {
        INFO(model);
        auto pb = fx.Buffer(model);
        std::vector<uint8_t> lit(fx.zero.size(), 0x7F);
        pb->SetColors(2, lit.data(), fx.numChannels);
        CHECK_FALSE(pb->IsLayerZeroLoaded(2));
        const uint64_t before = ZeroSkips();
        pb->SetColors(2, fx.zero.data(), fx.numChannels);
        CHECK(ZeroSkips() == before);
        REQUIRE(pb->IsLayerZeroLoaded(2));
        pb->SetColors(2, fx.zero.data(), fx.numChannels);
        CHECK(ZeroSkips() == before + 1);
        CHECK((StateOf(*pb, 2) == fx.FreshLoad(model, 2, fx.zero, fx.numChannels)));
    }
}

TEST_CASE("SetColors skips a zero reload on a group of many curved models", "[render2][engine][zeroload]") {
    // A whole-house group covers far more models than one buffer usually
    // does; every one has a curve here, and the skip must still apply.
    ShowSpec spec;
    std::string members;
    for (int i = 0; i < 70; ++i) {
        const std::string name = "L" + std::to_string(i);
        spec.models += LineWith(name, 1 + i * 6, 2, "RGB Nodes", R"(<dimmingCurve><all brightness="25" gamma="1.0"/></dimmingCurve>)");
        members += (i ? "," : "") + name;
    }
    spec.groups = "<modelGroup name=\"Many\" models=\"" + members + "\"/>";
    spec.modelElements = { "L0" };
    spec.effects.push_back(Eff("L0", 0, "On", 0, 1000, Pal("#FF0000")));
    Show show(spec);
    REQUIRE(show.result.rendered);
    const unsigned n = show.ctx->_seqData.NumChannels();
    std::vector<uint8_t> zero(n + 16, 0);
    Model* g = show.ctx->GetModel("Many");
    REQUIRE(g != nullptr);
    auto pb = std::make_unique<PixelBufferClass>(show.ctx.get());
    pb->InitBuffer(*g, 2, show.ctx->_seqData.FrameTime());
    pb->SetColors(2, zero.data(), n);
    REQUIRE(pb->IsLayerZeroLoaded(2));
    const uint64_t before = ZeroSkips();
    pb->SetColors(2, zero.data(), n);
    CHECK(ZeroSkips() == before + 1);
}

TEST_CASE("SetColors reloads zeros when a model's dimming curve now maps black differently", "[render2][engine][zeroload]") {
    // A model's curve can be replaced while a render job runs; the full load
    // would use the new one, so a skip must not keep the old curve's pixels.
    ZeroLoadFixture fx;
    Model& c = fx.M("C");
    REQUIRE(c.GetDimmingCurve() != nullptr);
    xlColor oldBlack(0, 0, 0);
    c.GetDimmingCurve()->reverse(oldBlack);
    // Brightness/gamma curves keep black black; a file curve that maps the
    // low inputs to 0 reverses black to the last of them (200).
    TempDir dir;
    std::string body;
    for (int x = 0; x < 256; ++x) {
        body += std::to_string(x <= 200 ? 0 : std::min(255, (x - 200) * 5)) + "\n";
    }
    const std::map<std::string, std::map<std::string, std::string>> info = { { "all", { { "filename", dir.Write("curve.txt", body) } } } };
    {
        std::unique_ptr<DimmingCurve> probe(DimmingCurve::createFromInfo(info));
        REQUIRE(probe != nullptr);
        xlColor b(0, 0, 0);
        probe->reverse(b);
        REQUIRE((b.red != oldBlack.red || b.green != oldBlack.green || b.blue != oldBlack.blue));
    }

    auto pb = fx.Buffer("C");
    pb->SetColors(2, fx.zero.data(), fx.numChannels);
    REQUIRE(pb->IsLayerZeroLoaded(2));
    c.SetDimmingInfo(info);
    const uint64_t before = ZeroSkips();
    pb->SetColors(2, fx.zero.data(), fx.numChannels);
    CHECK(ZeroSkips() == before);
    CHECK((StateOf(*pb, 2) == fx.FreshLoad("C", 2, fx.zero, fx.numChannels)));
    // The full load recorded the new curve, so the next zero load skips again
    // and keeps the grey that curve gives black.
    REQUIRE(pb->IsLayerZeroLoaded(2));
    const LayerState grey = StateOf(*pb, 2);
    pb->SetColors(2, fx.zero.data(), fx.numChannels);
    CHECK(ZeroSkips() == before + 1);
    CHECK((StateOf(*pb, 2) == grey));

    // And back: a curve that keeps black black must not keep that grey.
    c.SetDimmingInfo({ { "all", { { "gamma", "2.2" }, { "brightness", "0" } } } });
    pb->SetColors(2, fx.zero.data(), fx.numChannels);
    CHECK(ZeroSkips() == before + 1);
    CHECK((StateOf(*pb, 2) == fx.FreshLoad("C", 2, fx.zero, fx.numChannels)));
    CHECK_FALSE((StateOf(*pb, 2) == grey));
}

TEST_CASE("SetColors checks every channel of a submodel whose nodes run high to low", "[render2][engine][zeroload]") {
    // Descending nodes grow one channel range downward; a lit byte anywhere in
    // it must still force a full load.
    ShowSpec s;
    s.models = R"(<model name="R" DisplayAs="Single Line" StartChannel="1" NumStrings="1" NodesPerString="16" StringType="RGB Nodes">)"
               R"(<subModel name="down" layout="horizontal" type="ranges" bufferstyle="Default" line0="16-1"/>)"
               R"(<subModel name="halves" layout="horizontal" type="ranges" bufferstyle="Default" line0="8-1,16-9"/>)"
               R"(<subModel name="gap" layout="horizontal" type="ranges" bufferstyle="Default" line0="16-12,4-1"/></model>)";
    s.modelElements = { "R" };
    s.effects.push_back(Eff("R", 0, "On", 0, 1000, Pal("#FF0000")));
    Show show(s);
    REQUIRE(show.result.rendered);
    const unsigned n = show.ctx->_seqData.NumChannels();
    REQUIRE(n >= 48);
    Model* r = show.ctx->GetModel("R");
    REQUIRE(r != nullptr);
    const std::vector<uint8_t> zero(n + 16, 0);
    const std::vector<std::pair<std::string, std::vector<unsigned>>> cases = {
        { "down", { 0, 1, 23, 24, 46, 47 } },
        { "halves", { 0, 23, 24, 47 } },
        { "gap", { 0, 11, 33, 47 } },
    };
    for (const auto& [name, channels] : cases) {
        Model* sub = r->GetSubModel(name);
        REQUIRE(sub != nullptr);
        for (unsigned ch : channels) {
            INFO(name << " channel " << ch);
            auto pb = std::make_unique<PixelBufferClass>(show.ctx.get());
            pb->InitBuffer(*sub, 2, show.ctx->_seqData.FrameTime());
            pb->SetColors(2, zero.data(), n);
            REQUIRE(pb->IsLayerZeroLoaded(2));
            const uint64_t before = ZeroSkips();
            pb->SetColors(2, zero.data(), n);
            CHECK(ZeroSkips() == before + 1);

            std::vector<uint8_t> data = zero;
            data[ch] = 0x80;
            pb->SetColors(2, data.data(), n);
            CHECK(ZeroSkips() == before + 1);
            CHECK_FALSE(pb->IsLayerZeroLoaded(2));
        }
    }
    // Channels 13-33 (nodes 5-11) belong to none of "gap"'s nodes.
    auto pb = std::make_unique<PixelBufferClass>(show.ctx.get());
    pb->InitBuffer(*r->GetSubModel("gap"), 2, show.ctx->_seqData.FrameTime());
    pb->SetColors(2, zero.data(), n);
    REQUIRE(pb->IsLayerZeroLoaded(2));
    std::vector<uint8_t> data = zero;
    data[12] = data[20] = data[32] = 0xFF;
    const uint64_t before = ZeroSkips();
    pb->SetColors(2, data.data(), n);
    CHECK(ZeroSkips() == before + 1);
}

TEST_CASE("SetColors reloads zeros after a curve change on nodes it loads one by one", "[render2][engine][zeroload]") {
    // The input map's plain runs record their models' curves from the map;
    // every other node records its own: RGBW nodes, a run the frame ends
    // inside, and the output layer, which never uses the map.
    ShowSpec spec;
    const std::string gamma = R"(<dimmingCurve><all gamma="2.2" brightness="0"/></dimmingCurve>)";
    spec.models = LineWith("C", 1, 4, "RGB Nodes", gamma) + LineWith("W", 13, 4, "RGBW Nodes", gamma);
    spec.modelElements = { "C" };
    spec.effects.push_back(Eff("C", 0, "On", 0, 1000, Pal("#FF0000")));
    Show show(spec);
    REQUIRE(show.result.rendered);
    const unsigned total = show.ctx->_seqData.NumChannels();
    REQUIRE(total >= 28); // W ends on channel 28
    std::vector<uint8_t> zero(total + 16, 0);

    TempDir dir;
    std::string body;
    for (int x = 0; x < 256; ++x) {
        body += std::to_string(x <= 200 ? 0 : std::min(255, (x - 200) * 5)) + "\n";
    }
    const std::map<std::string, std::map<std::string, std::string>> gammaInfo = { { "all", { { "gamma", "2.2" }, { "brightness", "0" } } } };
    const std::map<std::string, std::map<std::string, std::string>> fileInfo = { { "all", { { "filename", dir.Write("curve.txt", body) } } } };

    struct Case {
        const char* model;
        int layer;
        unsigned numChannels;
    };
    // C's last node reads only channel 10 of a 10-channel frame.
    for (const Case& c : { Case{ "W", 2, total }, Case{ "C", 0, total }, Case{ "C", 2, 10 } }) {
        INFO(c.model << " layer " << c.layer << " frame " << c.numChannels);
        Model* m = show.ctx->GetModel(c.model);
        REQUIRE(m != nullptr);
        m->SetDimmingInfo(gammaInfo);
        auto buffer = [&]() {
            auto pb = std::make_unique<PixelBufferClass>(show.ctx.get());
            pb->InitBuffer(*m, 2, show.ctx->_seqData.FrameTime());
            return pb;
        };
        auto pb = buffer();
        pb->SetColors(c.layer, zero.data(), c.numChannels);
        REQUIRE(pb->IsLayerZeroLoaded(c.layer));

        m->SetDimmingInfo(fileInfo);
        const uint64_t before = ZeroSkips();
        pb->SetColors(c.layer, zero.data(), c.numChannels);
        CHECK(ZeroSkips() == before);
        CHECK(pb->IsLayerZeroLoaded(c.layer));
        auto fresh = buffer();
        fresh->SetColors(c.layer, zero.data(), c.numChannels);
        const LayerState want = StateOf(*fresh, c.layer);
        CHECK((StateOf(*pb, c.layer) == want));
        // The new curve does not keep black black, so a skip would show.
        RenderBuffer& rb = fresh->BufferForLayer(c.layer, -1);
        bool lit = false;
        for (uint32_t i = 0; i < rb.GetPixelCount(); ++i) {
            lit = lit || rb.GetPixels()[i].red != 0;
        }
        CHECK(lit);
    }
}

TEST_CASE("Every write to a layer drops its zero-load mark", "[render2][engine][zeroload]") {
    ZeroLoadFixture fx;
    // Zero-load layer `layer`, let `write` touch it, then zero-load it again:
    // the mark must be gone after the write, and the second load must be a
    // full one that leaves what a fresh buffer given the same write would.
    auto check = [&](const std::string& model, int layer, const std::function<void(PixelBufferClass&)>& write) {
        auto pb = fx.Buffer(model);
        pb->SetColors(layer, fx.zero.data(), fx.numChannels);
        REQUIRE(pb->IsLayerZeroLoaded(layer));
        write(*pb);
        CHECK_FALSE(pb->IsLayerZeroLoaded(layer));
        const uint64_t before = ZeroSkips();
        pb->SetColors(layer, fx.zero.data(), fx.numChannels);
        CHECK(ZeroSkips() == before);
        CHECK(pb->IsLayerZeroLoaded(layer));

        auto ref = fx.Buffer(model);
        write(*ref);
        ref->SetColors(layer, fx.zero.data(), fx.numChannels);
        CHECK((StateOf(*pb, layer) == StateOf(*ref, layer)));
    };
    SECTION("Clear") {
        check("M", 2, [](PixelBufferClass& pb) { pb.Clear(2); });
        check("M", 2, [](PixelBufferClass& pb) { pb.Clear(-1); });
    }
    SECTION("SetLayerKnownClear") {
        check("M", 2, [](PixelBufferClass& pb) { pb.SetLayerKnownClear(2, false); });
        check("M", 2, [](PixelBufferClass& pb) { pb.SetLayerKnownClear(2, true); });
    }
    SECTION("SetLayerSettings") {
        // Default rather than the blend layer's Single Line: the nodes are rebuilt.
        check("M", 2, [](PixelBufferClass& pb) { pb.SetLayerSettings(2, SettingsMap(), true); });
    }
    SECTION("PrepareVariableSubBuffer") {
        SettingsMap sm;
        sm["CUSTOM_SubBuffer"] = "0x0xActive=TRUE|Id=ID_VALUECURVE_SubBuffer|Type=Flat|Min=1.00|Max=200.00|P1=50.00|RV=TRUE|x100";
        auto pb = fx.Buffer("M");
        pb->SetLayerSettings(1, sm, true);
        pb->SetTimes(1, 0, 1000);
        REQUIRE(pb->IsVariableSubBuffer(1));
        pb->SetColors(1, fx.zero.data(), fx.numChannels);
        REQUIRE(pb->IsLayerZeroLoaded(1));
        pb->PrepareVariableSubBuffer(5, 1);
        CHECK_FALSE(pb->IsLayerZeroLoaded(1));
    }
    SECTION("Merges of per-model buffers") {
        auto* group = dynamic_cast<ModelGroup*>(&fx.M("Rev"));
        REQUIRE(group != nullptr);
        for (bool merge : { false, true }) {
            INFO((merge ? "merge" : "unmerge"));
            auto pb = fx.Buffer("Rev");
            pb->InitPerModelBuffers(*group, 1, fx.show.ctx->_seqData.FrameTime());
            SettingsMap sm;
            sm["CHOICE_BufferStyle"] = "Per Model Default";
            pb->SetLayerSettings(1, sm, true);
            pb->SetColors(1, fx.zero.data(), fx.numChannels);
            REQUIRE(pb->IsLayerZeroLoaded(1));
            if (merge) {
                pb->MergeBuffersForLayer(1);
            } else {
                pb->UnMergeBuffersForLayer(1);
            }
            CHECK_FALSE(pb->IsLayerZeroLoaded(1));
        }
    }
    SECTION("CalcOutput into the layer") {
        check("M", 1, [](PixelBufferClass& pb) { pb.CalcOutput(0, { false, false, true }, 1, true); });
        check("M", 1, [](PixelBufferClass& pb) { pb.CalcOutput(0, { false, false, true }, 1, false); });
    }
    SECTION("Blur, rotozoom and transitions") {
        check("M", 1, [](PixelBufferClass& pb) { pb.HandleLayerBlurZoom(0, 1); });
        check("M", 1, [](PixelBufferClass& pb) { pb.HandleLayerTransitions(0, 1, 2); });
    }
    SECTION("Layer 0 node writers") {
        auto pb = fx.Buffer("M");
        pb->SetColors(0, fx.zero.data(), fx.numChannels);
        REQUIRE(pb->IsLayerZeroLoaded(0));
        const uint8_t lit[3] = { 1, 2, 3 };
        pb->SetNodeChannelValues(0, lit);
        CHECK_FALSE(pb->IsLayerZeroLoaded(0));

        pb->SetColors(0, fx.zero.data(), fx.numChannels);
        REQUIRE(pb->IsLayerZeroLoaded(0));
        std::vector<uint8_t> out(fx.zero.size(), 0);
        pb->GetColors(out.data(), {}, fx.numChannels);
        CHECK_FALSE(pb->IsLayerZeroLoaded(0));
    }
}

TEST_CASE("A zero load and a known-clear mark exclude each other", "[render2][engine][zeroload]") {
    ZeroLoadFixture fx;
    auto pb = fx.Buffer("M");
    pb->SetLayerKnownClear(1, true);
    pb->SetColors(1, fx.zero.data(), fx.numChannels);
    CHECK(pb->IsLayerZeroLoaded(1));
    CHECK_FALSE(pb->IsLayerKnownClear(1));
    pb->SetLayerKnownClear(1, true);
    CHECK(pb->IsLayerKnownClear(1));
    CHECK_FALSE(pb->IsLayerZeroLoaded(1));
}

TEST_CASE("A variable sub-buffer whose rect has not moved keeps the layer's marks", "[render2][engine][zeroload]") {
    // Only a rebuild writes the layer. A frame-parallel clone keeps an ended
    // effect's sub-buffer on its idle layer, so this runs there every frame;
    // dropping the mark would clear that layer every frame again.
    ZeroLoadFixture fx;
    SettingsMap sm;
    sm["CUSTOM_SubBuffer"] = "0x0xActive=TRUE|Id=ID_VALUECURVE_SubBuffer|Type=Flat|Min=1.00|Max=200.00|P1=50.00|RV=TRUE|x100";
    auto pb = fx.Buffer("M");
    pb->SetLayerSettings(1, sm, true);
    pb->SetTimes(1, 0, 1000);
    REQUIRE(pb->IsVariableSubBuffer(1));
    pb->PrepareVariableSubBuffer(5, 1); // builds the rect

    pb->Clear(1);
    pb->SetLayerKnownClear(1, true);
    pb->PrepareVariableSubBuffer(6, 1);
    CHECK(pb->IsLayerKnownClear(1));

    pb->SetColors(1, fx.zero.data(), fx.numChannels);
    REQUIRE(pb->IsLayerZeroLoaded(1));
    pb->PrepareVariableSubBuffer(7, 1);
    CHECK(pb->IsLayerZeroLoaded(1));
    const uint64_t before = ZeroSkips();
    pb->SetColors(1, fx.zero.data(), fx.numChannels);
    CHECK(ZeroSkips() == before + 1);
}

namespace {

// Renders [start, end] with the engine's own Render and waits for the job.
void RenderRange(Show& show, int start, int end, bool clear) {
    auto* eng = show.ctx->_renderEngine.get();
    REQUIRE(eng != nullptr);
    auto done = std::make_shared<std::atomic<bool>>(false);
    eng->Render(show.ctx->_sequenceElements, show.ctx->_seqData, eng->GetRenderTree().GetModels(), {}, start, end, nullptr, clear,
                [done](bool) { done->store(true); });
    // The completion callback runs from the engine's done-processing, which
    // WaitDone drives; waiting on the flag first would never see it set.
    REQUIRE(WaitDone(*show.ctx));
    REQUIRE(done->load());
}

std::vector<uint8_t> FrameBytes(Show& show, unsigned frame, unsigned count) {
    auto& sd = show.ctx->_seqData;
    std::vector<uint8_t> v(count);
    for (unsigned c = 0; c < count; ++c) {
        v[c] = sd[frame][c];
    }
    return v;
}

// Pre-fills every frame for a clear=false render: model channels hold a
// pattern on `lit` frames and are zero elsewhere.
void Prefill(Show& show, unsigned channels, const std::function<bool(unsigned)>& lit) {
    auto& sd = show.ctx->_seqData;
    for (unsigned f = 0; f < sd.NumFrames(); ++f) {
        for (unsigned c = 0; c < sd.NumChannels(); ++c) {
            sd[f][c] = (lit(f) && c < channels) ? (uint8_t)(0x20 + (c * 7) % 0x90) : 0;
        }
    }
}

// Model blending under a half-transparent constant effect, rendered over
// existing data that is zero except on `lit` frames. Each output frame must
// match a job that rendered only that frame: a fresh buffer, so its load is
// never skipped. The skip counter must move (the zero frames repeat).
// Every GPU stage stays on the CPU; records each PixelBufferClass that blends,
// so a test can tell frames rendered on frame-parallel clones from serial ones.
class BlendingBuffersGPU : public GPURenderUtils {
public:
    size_t Buffers() {
        std::unique_lock<std::mutex> l(lock);
        return buffers.size();
    }
    // A buffer other than the row's own blended a frame, so frames ran on
    // frame-parallel clones. The row's buffer is the first one set up after
    // Reset: the render builds it with the row's job, before any clone.
    bool CloneBlended() {
        std::unique_lock<std::mutex> l(lock);
        return cloneBlended;
    }
    void Reset() {
        std::unique_lock<std::mutex> l(lock);
        buffers.clear();
        rowBuffer = nullptr;
        cloneBlended = false;
    }

protected:
    bool enabled() override { return true; }
    void enable(bool) override {}
    void doCleanUp(PixelBufferClass*) override {}
    void doCleanUp(RenderBuffer*) override {}
    void doSetupRenderBuffer(PixelBufferClass* pb, RenderBuffer*, int) override {
        std::unique_lock<std::mutex> l(lock);
        if (rowBuffer == nullptr) {
            rowBuffer = pb;
        }
    }
    void doCommitRenderBuffer(RenderBuffer*) override {}
    void doWaitForRenderCompletion(RenderBuffer*) override {}
    bool doBlur(RenderBuffer*, int) override { return false; }
    bool doRotoZoom(RenderBuffer*, RotoZoomSettings&) override { return false; }
    bool doTransitions(PixelBufferClass*, int, RenderBuffer*) override { return false; }
    bool doBlendLayers(PixelBufferClass* pb, int, const std::vector<bool>&, int, bool) override {
        std::unique_lock<std::mutex> l(lock);
        buffers.insert(pb);
        cloneBlended |= pb != rowBuffer;
        return false;
    }
    void setPrioritizeGraphics(bool) override {}

private:
    std::mutex lock;
    std::set<const PixelBufferClass*> buffers;
    const PixelBufferClass* rowBuffer = nullptr;
    bool cloneBlended = false;
};

void CheckBlendOverExistingData(const std::string& models, unsigned channels, int durationMs, const std::function<bool(unsigned)>& lit,
                                bool expectClones = false) {
    RestoreGPU restore;
    BlendingBuffersGPU gpu;
    ShowSpec s;
    s.models = models;
    s.durationMs = durationMs;
    s.modelElements = { "M" };
    s.effects.push_back(Eff("M", 0, "On", 0, durationMs, Pal("#0000FF"), "T_SLIDER_EffectLayerMix=50"));
    Show show(s);
    REQUIRE(show.result.rendered);
    const unsigned frames = show.ctx->_seqData.NumFrames();
    int zeroFrame = -1;
    int litFrame = -1;
    for (unsigned f = 0; f < frames; ++f) {
        (lit(f) ? litFrame : zeroFrame) = (int)f;
    }
    REQUIRE(zeroFrame >= 0);
    REQUIRE(litFrame >= 0);

    Prefill(show, channels, lit);
    RenderRange(show, zeroFrame, zeroFrame, false);
    const std::vector<uint8_t> overZero = FrameBytes(show, zeroFrame, channels);
    Prefill(show, channels, lit);
    RenderRange(show, litFrame, litFrame, false);
    const std::vector<uint8_t> overData = FrameBytes(show, litFrame, channels);
    REQUIRE((overZero != overData));

    Prefill(show, channels, lit);
    const uint64_t before = ZeroSkips();
    gpu.Reset();
    RenderRange(show, 0, (int)frames - 1, false);
    CHECK(ZeroSkips() > before);
    INFO("blending buffers " << gpu.Buffers());
    // Not a count of buffers: when no worker joins a window (a busy machine),
    // its owner draws every frame on one clone and the row's buffer blends none.
    CHECK(gpu.CloneBlended() == expectClones);
    for (unsigned f = 0; f < frames; ++f) {
        INFO("frame " << f);
        CHECK((FrameBytes(show, f, channels) == (lit(f) ? overData : overZero)));
    }
}

} // namespace

TEST_CASE("Model blending loads existing data on every frame it is not zero", "[render2][engine][zeroload]") {
    CheckBlendOverExistingData(Matrix("M", 1, 4, 4), 48, 1000, [](unsigned f) { return f >= 5 && f <= 9; });
}

TEST_CASE("Model blending loads existing data on every frame it is not zero in parallel windows", "[render2][engine][zeroload]") {
    // 64x64 is over the frame-parallel model floor, so the frames spread over
    // clone buffers; the zero run at the end is longer than the clone count.
    CheckBlendOverExistingData(Matrix("M", 1, 64, 64), 64 * 64 * 3, 3000,
                               [](unsigned f) { return (f >= 3 && f <= 4) || (f >= 10 && f <= 14); }, true);
}

TEST_CASE("Model blending loads an upstream row's output on the frames it writes", "[render2][engine][zeroload]") {
    ShowSpec s;
    s.models = Matrix("M", 1, 4, 4);
    s.groups = R"(<modelGroup name="G" models="M"/>)";
    s.modelElements = { "G", "M" };
    s.effects.push_back(Eff("G", 0, "On", 250, 500, Pal("#00FF00")));
    s.effects.push_back(Eff("M", 0, "On", 0, 1000, Pal("#0000FF"), "T_SLIDER_EffectLayerMix=50"));
    Show show(s);
    REQUIRE(show.result.rendered);
    auto& sd = show.ctx->_seqData;

    auto frameAlone = [&](unsigned f) {
        for (unsigned x = 0; x < sd.NumFrames(); ++x) {
            sd[x].Zero();
        }
        RenderRange(show, (int)f, (int)f, true);
        return FrameBytes(show, f, 48);
    };
    const std::vector<uint8_t> overBlack = frameAlone(2);
    const std::vector<uint8_t> overGroup = frameAlone(7);
    REQUIRE((overBlack != overGroup));

    const uint64_t before = ZeroSkips();
    REQUIRE(show.ctx->RenderAndWait(60000));
    CHECK(ZeroSkips() > before);
    for (unsigned f = 0; f < sd.NumFrames(); ++f) {
        INFO("frame " << f);
        CHECK((FrameBytes(show, f, 48) == ((f >= 5 && f <= 9) ? overGroup : overBlack)));
    }
}

namespace {

// A channel restriction holding the 0-based channels `in` accepts.
ChannelRestriction RestrictWhere(unsigned numChannels, const std::function<bool(unsigned)>& in) {
    std::vector<bool> r(numChannels, false);
    for (unsigned c = 0; c < numChannels; ++c) {
        r[c] = in(c);
    }
    return ChannelRestriction(std::move(r));
}

// RenderBuffer keeps its nodes private (PixelBufferClass is the only one that
// rebuilds them); a test that has to change them behind PixelBufferClass's
// back reaches them through an explicit instantiation, which may name a
// private member.
std::vector<NodeBaseClassPtr>& NodesOf(RenderBuffer& rb);
template <std::vector<NodeBaseClassPtr> RenderBuffer::*Member>
struct NodesAccess {
    friend std::vector<NodeBaseClassPtr>& NodesOf(RenderBuffer& rb) {
        return rb.*Member;
    }
};
template struct NodesAccess<&RenderBuffer::Nodes>;

template <xlColor* RenderBuffer::*Member>
struct PixelsAccess {
    friend xlColor*& PixelsOf(RenderBuffer& rb) {
        return rb.*Member;
    }
};
xlColor*& PixelsOf(RenderBuffer& rb);
template struct PixelsAccess<&RenderBuffer::pixels>;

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

TEST_CASE("The output map writes a submodel whose nodes run backwards as one run", "[render2][engine][outputmap]") {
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
    CHECK(CheckOutputMapMatchesNodePath(show, "Line/Rev", {}, numChannels) == 1);
    CHECK(CheckOutputMapMatchesNodePath(show, "Line/Fwd", {}, numChannels) == 1);
    for (const char* sub : { "Line/Rev", "Line/Fwd" }) {
        INFO(sub);
        CheckOutputMapMatchesNodePath(show, sub, RestrictWhere(numChannels, [](unsigned c) { return c < 30; }), numChannels);
        // The node at either end of the line alone in or out, and one in the middle out.
        CheckOutputMapMatchesNodePath(show, sub, RestrictWhere(numChannels, [](unsigned c) { return c >= 57; }), numChannels);
        CheckOutputMapMatchesNodePath(show, sub, RestrictWhere(numChannels, [](unsigned c) { return c < 3; }), numChannels);
        CheckOutputMapMatchesNodePath(show, sub, RestrictWhere(numChannels, [](unsigned c) { return c != 0; }), numChannels);
        CheckOutputMapMatchesNodePath(show, sub, RestrictWhere(numChannels, [](unsigned c) { return c != 30; }), numChannels);
        for (unsigned fe = 0; fe <= 61; ++fe) {
            INFO("frame ends at " << fe);
            CheckOutputMapMatchesNodePath(show, sub, {}, fe);
        }
    }
    // Runs that turn: 5-1 goes down, then node 10 starts just above where
    // that run began (it would continue it if the direction were ignored),
    // 10-20 goes up and 9-6 down again.
    s.models = "<model name=\"Line\" DisplayAs=\"Single Line\" StartChannel=\"1\" NumStrings=\"1\" NodesPerString=\"20\" StringType=\"GRB Nodes\">"
               "<subModel name=\"Zig\" layout=\"horizontal\" type=\"ranges\" bufferstyle=\"Default\" line0=\"5-1,10-20,9-6\"/></model>";
    Show zig(s);
    REQUIRE(zig.result.rendered);
    const unsigned zigChannels = zig.ctx->_seqData.NumChannels();
    CHECK(CheckOutputMapMatchesNodePath(zig, "Line/Zig", {}, zigChannels) == 3);
    for (unsigned fe = 0; fe <= 61; ++fe) {
        INFO("frame ends at " << fe);
        CheckOutputMapMatchesNodePath(zig, "Line/Zig", {}, fe);
    }
    CheckOutputMapMatchesNodePath(zig, "Line/Zig", RestrictWhere(zigChannels, [](unsigned c) { return c % 7 != 0; }), zigChannels);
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
    std::vector<uint8_t> frame(numChannels, 0);
    auto writeWith = [&](const ChannelRestriction& r) {
        std::fill(frame.begin(), frame.end(), 0);
        REQUIRE(pb.DeferNodeColors(colors.data(), colors.size()));
        pb.GetColors(frame.data(), r, numChannels);
    };
    auto checkHalf = [&]() {
        for (unsigned c = 30; c < 60; ++c) {
            INFO("channel " << c);
            CHECK(frame[c] == 0);
        }
        CHECK(frame[29] != 0);
    };
    SECTION("a different restriction") {
        const ChannelRestriction all(std::vector<bool>(numChannels, true));
        const ChannelRestriction half = RestrictWhere(numChannels, [](unsigned c) { return c < 30; });
        writeWith(all);
        CHECK(frame[59] != 0);
        writeWith(half);
        checkHalf();
    }
    SECTION("new contents in the same restriction object, the same size") {
        // Same address and size as before: only the contents tell them apart.
        ChannelRestriction r(std::vector<bool>(numChannels, true));
        writeWith(r);
        CHECK(frame[59] != 0);
        r = RestrictWhere(numChannels, [](unsigned c) { return c < 30; });
        writeWith(r);
        checkHalf();
    }
}

TEST_CASE("The output map notices a node count change it was not told about", "[render2][engine][outputmap]") {
    ShowSpec s;
    s.models = Matrix("M", 1, 10, 10) + LineWith("Tail", 301, 12, "RGB Nodes", "");
    s.modelElements = { "M", "Tail" };
    s.effects.push_back(Eff("M", 0, "On", 0, 1000, Pal("#FF0000")));
    Show show(s);
    REQUIRE(show.result.rendered);
    const unsigned numChannels = show.ctx->_seqData.NumChannels();
    REQUIRE(numChannels >= 336);
    Model* m = show.ctx->GetModel("M");
    REQUIRE(m != nullptr);
    PixelBufferClass nodePb(show.ctx.get());
    PixelBufferClass mapPb(show.ctx.get());
    for (PixelBufferClass* pb : { &nodePb, &mapPb }) {
        pb->InitBuffer(*m, 1, show.ctx->_seqData.FrameTime());
    }
    std::vector<uint8_t> frame(numChannels, 0);
    const std::vector<xlColor> first = TestColors(100);
    REQUIRE(mapPb.DeferNodeColors(first.data(), first.size()));
    mapPb.GetColors(frame.data(), {}, numChannels);
    REQUIRE(mapPb.GetOutputMapSegmentCount() == 1);

    // Ten more nodes on Tail's channels, added with no InvalidateOutputMap;
    // the gap at 300 keeps them out of the matrix's run.
    for (PixelBufferClass* pb : { &nodePb, &mapPb }) {
        auto& nodes = NodesOf(pb->BufferForLayer(0, -1));
        REQUIRE(nodes.size() == 100);
        for (unsigned k = 0; k < 10; ++k) {
            nodes.emplace_back(nodes[0]->clone());
            nodes.back()->ActChan = 303 + 3 * k;
        }
    }
    const std::vector<xlColor> colors = TestColors(110);
    std::vector<uint8_t> viaNodes(numChannels, 0);
    std::vector<uint8_t> viaMap(numChannels, 0);
    const auto& nodes = nodePb.BufferForLayer(0, -1).GetNodes();
    for (size_t i = 0; i < nodes.size(); ++i) {
        nodes[i]->SetColor(colors[i]);
    }
    nodePb.GetColors(viaNodes.data(), {}, numChannels);
    REQUIRE(mapPb.DeferNodeColors(colors.data(), colors.size()));
    mapPb.GetColors(viaMap.data(), {}, numChannels);
    CHECK(mapPb.GetOutputMapSegmentCount() == 2);
    CHECK(viaMap == viaNodes);
    for (size_t i = 100; i < 110; ++i) {
        INFO("node " << i);
        CHECK(mapPb.GetNodeColor(i) == nodePb.GetNodeColor(i));
    }
}

TEST_CASE("The memory estimate counts the output map", "[render2][engine][outputmap]") {
    ShowSpec s;
    s.models = LineWith("Plain", 1, 20, "RGB Nodes", "");
    s.modelElements = { "Plain" };
    s.effects.push_back(Eff("Plain", 0, "On", 0, 1000, Pal("#FF0000")));
    Show show(s);
    REQUIRE(show.result.rendered);
    Model* m = show.ctx->GetModel("Plain");
    REQUIRE(m != nullptr);
    // The same frame written through the node path and through the map: only
    // the map buffer holds a map.
    PixelBufferClass nodePb(show.ctx.get());
    PixelBufferClass mapPb(show.ctx.get());
    nodePb.InitBuffer(*m, 1, show.ctx->_seqData.FrameTime());
    mapPb.InitBuffer(*m, 1, show.ctx->_seqData.FrameTime());
    const std::vector<xlColor> colors = TestColors(nodePb.GetNodeCount());
    std::vector<uint8_t> frame(show.ctx->_seqData.NumChannels(), 0);
    const auto& nodes = nodePb.BufferForLayer(0, -1).GetNodes();
    for (size_t i = 0; i < nodes.size(); ++i) {
        nodes[i]->SetColor(colors[i]);
    }
    nodePb.GetColors(frame.data(), {}, (unsigned)frame.size());
    REQUIRE(mapPb.DeferNodeColors(colors.data(), colors.size()));
    mapPb.GetColors(frame.data(), {}, (unsigned)frame.size());
    REQUIRE(nodePb.GetOutputMapSegmentCount() == 0);
    REQUIRE(mapPb.GetOutputMapSegmentCount() == 1);
    // At least the one model's curve slot: three 256-entry tables.
    CHECK(mapPb.GetApproxMemoryBytes() >= nodePb.GetApproxMemoryBytes() + 3 * 256);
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

TEST_CASE("A memory warning only stops a render that is over its own limit", "[render2][engine][memorywarning]") {
    const bool overLimit = GENERATE(false, true);
    ShowSpec s;
    s.models = Matrix("M", 1, 64, 64);
    s.durationMs = 10000;
    s.effects.push_back(Eff("M", 0, "Plasma", 0, 10000, Pal("#FF0000", "#00FF00"), "B_SLIDER_Blur=8"));
    Show show(s);
    REQUIRE(show.result.rendered);
    auto& data = show.ctx->_seqData;
    const int frames = (int)data.NumFrames();
    auto snapshot = [&] {
        std::vector<unsigned char> v;
        for (int f = 0; f < frames; ++f) {
            v.insert(v.end(), &data[f][0], &data[f][0] + data.NumChannels());
        }
        return v;
    };
    const auto undisturbed = snapshot();

    // 1 MB is always exceeded, 1 TB never
    MemoryLimitOverride memoryLimit(overLimit ? 1 : 1024 * 1024);
    auto* eng = show.ctx->_renderEngine.get();
    REQUIRE(eng != nullptr);
    eng->ResetAbortedRenderJobs();
    auto* m = dynamic_cast<ModelElement*>(show.ctx->_sequenceElements.GetElement("M"));
    REQUIRE(m != nullptr);
    std::atomic<int> calls{ 0 };
    std::atomic<bool> aborted{ false };
    {
        // The row can't render a frame, so can't finish, before the warning.
        std::unique_lock<std::recursive_timed_mutex> holdM(m->GetRenderLock());
        eng->Render(show.ctx->_sequenceElements, data, eng->GetRenderTree().GetModels(), {}, 0, frames - 1, nullptr, true,
                    [&](bool a) { aborted = a; ++calls; });
        int rows = 0;
        for (int i = 0; i < 2000 && rows == 0; ++i) {
            show.ctx->ForEachRenderProgress([&](RenderProgressInfo* rpi) { rows = rpi->numRows.load(); });
            if (rows == 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        REQUIRE(rows == 1);
        CHECK(show.ctx->HandleRenderMemoryWarning() == overLimit);
    }
    REQUIRE(WaitDone(*show.ctx));
    CHECK(calls == 1);
    CHECK(aborted == overLimit);
    if (!overLimit) {
        CHECK(snapshot() == undisturbed);
    }
}

TEST_CASE("A host that can swap keeps its render when it is over the limit", "[render2][engine][memorywarning]") {
    ShowSpec s;
    s.models = SingleLine("M", 1, 2);
    s.effects.push_back(Eff("M", 0, "On", 0, 100, Pal("#FF0000")));
    Show show(s);
    REQUIRE(show.result.rendered);
    auto& data = show.ctx->_seqData;
    auto* eng = show.ctx->_renderEngine.get();
    REQUIRE(eng != nullptr);
    auto* m = dynamic_cast<ModelElement*>(show.ctx->_sequenceElements.GetElement("M"));
    REQUIRE(m != nullptr);
    MemoryLimitOverride memoryLimit(1); // always exceeded
    const bool mayAbort = GENERATE(false, true);
    INFO("mayAbort " << mayAbort);
    FillAll(data, 0);
    std::atomic<bool> aborted{ false };
    {
        std::unique_lock<std::recursive_timed_mutex> holdM(m->GetRenderLock());
        eng->Render(show.ctx->_sequenceElements, data, eng->GetRenderTree().GetModels(), {}, 0, (int)data.NumFrames() - 1, nullptr, true,
                    [&](bool a) { aborted = a; });
        int rows = 0;
        for (int i = 0; i < 2000 && rows == 0; ++i) {
            show.ctx->ForEachRenderProgress([&](RenderProgressInfo* rpi) { rows = rpi->numRows.load(); });
            if (rows == 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        REQUIRE(rows == 1);
        CHECK(show.ctx->HandleRenderMemoryWarning(mayAbort) == mayAbort);
        CHECK(RenderEngine::AllowedFrameConcurrency(8, 1) == 1); // it still slows down
    }
    REQUIRE(WaitDone(*show.ctx));
    CHECK(aborted == mayAbort);
    if (!mayAbort) {
        show.Capture();
        CHECK(show.result.rgb(0, 0) == kRed);
    }
    RenderEngine::EndMemoryWarning();
    CHECK(RenderEngine::AllowedFrameConcurrency(8, 1) == 8);
}

TEST_CASE("A memory warning has rows render one frame at a time", "[render2][engine][memorywarning]") {
    constexpr uint64_t perFrame = 10 * 1024 * 1024;
    ShowSpec s;
    s.models = SingleLine("A", 1, 2);
    Show show(s);
    auto* eng = show.ctx->_renderEngine.get();
    REQUIRE(eng != nullptr);
    {
        MemoryLimitOverride memoryLimit(1024 * 1024);
        CHECK(RenderEngine::AllowedFrameConcurrency(8, perFrame) == 8);
        CHECK_FALSE(show.ctx->HandleRenderMemoryWarning());
        CHECK(RenderEngine::AllowedFrameConcurrency(8, perFrame) == 1);
        CHECK(RenderEngine::AllowedFrameConcurrency(8, 1) == 1);
    }
    MemoryLimitOverride memoryLimit(1024 * 1024);
    CHECK(RenderEngine::AllowedFrameConcurrency(8, perFrame) == 8);
}

namespace {
// Counts how many frames blend their layers at once. Rendering and blurring
// an effect holds its layer's lock, so those never overlap.
class CountFramesGPU : public HoldUpstreamGPU {
public:
    std::atomic<int> inside{ 0 };
    std::atomic<int> most{ 0 };
    std::atomic<int> started{ 0 };
    void WaitForFrames(int more) {
        const int target = started + more;
        for (int i = 0; i < 20000 && started < target; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        REQUIRE(started >= target);
    }

protected:
    bool doBlendLayers(PixelBufferClass*, int, const std::vector<bool>&, int, bool) override {
        const int now = ++inside;
        ++started;
        int seen = most;
        while (now > seen && !most.compare_exchange_weak(seen, now)) {}
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
        --inside;
        return false;
    }
};
} // namespace

TEST_CASE("A running row follows a memory warning and recovers from it", "[render2][engine][gpu-fake][memorywarning]") {
    ShowSpec s;
    s.models = Matrix("M", 1, 64, 64); // models under 2048 pixels render one frame at a time
    s.durationMs = 100;
    s.effects.push_back(Eff("M", 0, "On", 0, 100, Pal("#FF0000")));
    RestoreGPU restore;
    CountFramesGPU gpu;
    Show show(s);
    REQUIRE(show.result.rendered);
    s.durationMs = 100000;
    s.effects.clear();
    // one effect for the whole song, so the row renders it as a single window
    s.effects.push_back(Eff("M", 0, "Plasma", 0, 100000, Pal("#FF0000", "#00FF00")));
    REQUIRE(show.ctx->OpenSequence(show.dir.Write("long.xsq", BuildXsq(s))));
    constexpr long unlimited = 1024 * 1024;
    MemoryLimitOverride memoryLimit(unlimited);
    auto* eng = show.ctx->_renderEngine.get();
    REQUIRE(eng != nullptr);
    eng->BuildRenderTree(show.ctx->_sequenceElements, show.ctx->modelsChangeCount);
    std::atomic<bool> aborted{ false };
    eng->Render(show.ctx->_sequenceElements, show.ctx->_seqData, eng->GetRenderTree().GetModels(), {}, 0,
                (int)show.ctx->_seqData.NumFrames() - 1, nullptr, true, [&](bool a) { aborted = a; });
    // Frames overlap only with more than one worker free.
    const bool parallel = std::thread::hardware_concurrency() >= 4;
    gpu.WaitForFrames(100);
    if (parallel) {
        CHECK(gpu.most > 1);
    }

    CHECK_FALSE(show.ctx->HandleRenderMemoryWarning());
    gpu.WaitForFrames(60); // the frames already running finish
    gpu.most = 0;
    gpu.WaitForFrames(60);
    CHECK(gpu.most == 1);

    RenderEngine::EndMemoryWarning(); // the warning wears off
    gpu.WaitForFrames(60);
    gpu.most = 0;
    gpu.WaitForFrames(100);
    if (parallel) {
        CHECK(gpu.most > 1);
    }
    CHECK_FALSE(eng->IsRenderDone());
    CHECK(show.ctx->AbortRender(30000));
}

TEST_CASE("Frames come out the same when memory warnings come and go", "[render2][engine][gpu-fake][memorywarning]") {
    // Pure and Snapshottable effects run in different kinds of window
    const std::string effect = GENERATE("Plasma", "Twinkle");
    INFO(effect);
    ShowSpec s;
    s.models = Matrix("M", 1, 64, 64);
    s.durationMs = 20000;
    s.effects.push_back(Eff("M", 0, effect, 0, 20000, Pal("#FF0000", "#00FF00")));
    RestoreGPU restore;
    CountFramesGPU gpu;
    Show show(s);
    REQUIRE(show.result.rendered);
    auto& data = show.ctx->_seqData;
    const int frames = (int)data.NumFrames();
    const auto expected = show.result.data;
    REQUIRE((int)expected.size() == frames);

    constexpr long unlimited = 1024 * 1024;
    MemoryLimitOverride memoryLimit(unlimited);
    auto* eng = show.ctx->_renderEngine.get();
    REQUIRE(eng != nullptr);
    CHECK_FALSE(show.ctx->HandleRenderMemoryWarning()); // the first window starts under pressure
    std::atomic<bool> aborted{ false };
    eng->Render(show.ctx->_sequenceElements, data, eng->GetRenderTree().GetModels(), {}, 0, frames - 1, nullptr, true,
                [&](bool a) { aborted = a; });
    gpu.WaitForFrames(20);
    CHECK(gpu.most >= 1);
    RenderEngine::EndMemoryWarning(); // the warning wears off
    gpu.WaitForFrames(40);
    gpu.most = 0;
    gpu.WaitForFrames(60);
    if (std::thread::hardware_concurrency() >= 4) {
        CHECK(gpu.most > 2); // more than fit in a window that started under pressure
    }
    CHECK_FALSE(show.ctx->HandleRenderMemoryWarning());
    gpu.WaitForFrames(50);
    gpu.most = 0;
    gpu.WaitForFrames(20);
    CHECK(gpu.most == 1);
    RenderEngine::EndMemoryWarning();
    REQUIRE(WaitDone(*show.ctx));
    CHECK_FALSE(aborted);
    show.Capture();
    int differing = 0;
    for (int f = 0; f < frames; ++f) {
        differing += show.result.data[f] != expected[f];
    }
    CHECK(differing == 0);
}

namespace {

struct LayerDeferral {
    explicit LayerDeferral(bool on) : was(PixelBufferClass::allowLayerDeferral.exchange(on)) {}
    ~LayerDeferral() { PixelBufferClass::allowLayerDeferral = was; }
    const bool was;
};

struct LayerHold {
    explicit LayerHold(int ms) : was(PixelBufferClass::layerHoldMS.exchange(ms)) {}
    ~LayerHold() { PixelBufferClass::layerHoldMS = was; }
    const int was;
};

// Every GPU stage stays on the CPU; checks at each blend that only layers with
// an effect hold storage, and counts the releases of the row's own layers.
class LayerStorageGPU : public GPURenderUtils {
public:
    int blends = 0;
    int cloneBlends = 0;
    int idleBuilt = 0;      // middle layers with no effect but with storage
    int activeUnbuilt = 0;  // layers with an effect or always built, without
    int rowReleases = 0;
    int cloneReleases = 0;
    int freeCloneBuilt = 0; // storage a clone kept for a layer the row has idle

protected:
    bool enabled() override { return true; }
    void enable(bool) override {}
    void doCleanUp(PixelBufferClass*) override {}
    void doCleanUp(RenderBuffer* rb) override {
        std::unique_lock<std::mutex> l(lock);
        bool row = false;
        for (int i = 0; rowBuffer != nullptr && i < rowBuffer->GetLayerCount(); ++i) {
            row |= rb == &rowBuffer->BufferForLayer(i, -1);
        }
        ++(row ? rowReleases : cloneReleases);
    }
    void doSetupRenderBuffer(PixelBufferClass* pb, RenderBuffer*, int) override {
        std::unique_lock<std::mutex> l(lock);
        if (rowBuffer == nullptr) {
            rowBuffer = pb;
        }
    }
    void doCommitRenderBuffer(RenderBuffer*) override {}
    void doWaitForRenderCompletion(RenderBuffer*) override {}
    bool doBlur(RenderBuffer*, int) override { return false; }
    bool doRotoZoom(RenderBuffer*, RotoZoomSettings&) override { return false; }
    bool doTransitions(PixelBufferClass*, int, RenderBuffer*) override { return false; }
    bool doBlendLayers(PixelBufferClass* pb, int, const std::vector<bool>& valid, int, bool) override {
        std::unique_lock<std::mutex> l(lock);
        ++blends;
        cloneBlends += pb != rowBuffer;
        if (pb != rowBuffer) {
            clones.insert(pb);
        }
        const int last = pb->GetLayerCount() - 1;
        for (int i = 0; i <= last; ++i) {
            RenderBuffer& rb = pb->BufferForLayer(i, -1);
            const bool holds = rb.GetNodeCount() > 0 && rb.GetPixelCount() > 0;
            const bool empty = rb.GetNodeCount() == 0 && rb.GetPixelCount() == 0;
            const bool wanted = i == 0 || i == last || valid[i];
            idleBuilt += !wanted && !empty;
            activeUnbuilt += wanted && !holds;
            // No clone renders while the row's own buffer does.
            for (PixelBufferClass* c : clones) {
                freeCloneBuilt += pb == rowBuffer && !wanted && c->BufferForLayer(i, -1).GetPixelCount() > 0;
            }
        }
        return false;
    }
    void setPrioritizeGraphics(bool) override {}

private:
    std::mutex lock;
    PixelBufferClass* rowBuffer = nullptr;
    std::set<PixelBufferClass*> clones;
};

// The same show rendered with idle layers released and with every layer kept
// built must give the same frames.
void CheckSameWithDeferral(const ShowSpec& spec, const std::string& xsq = "") {
    std::vector<std::vector<uint8_t>> kept;
    {
        LayerDeferral off(false);
        Show show(spec, xsq);
        REQUIRE(show.result.rendered);
        kept = show.result.data;
    }
    bool lit = false;
    for (const auto& f : kept) {
        lit |= std::any_of(f.begin(), f.end(), [](uint8_t v) { return v != 0; });
    }
    REQUIRE(lit);
    LayerDeferral on(true);
    for (int holdMS : { 0, (int)PixelBufferClass::layerHoldMS }) {
        LayerHold hold(holdMS);
        Show show(spec, xsq);
        REQUIRE(show.result.rendered);
        REQUIRE(show.result.data.size() == kept.size());
        std::string differ;
        for (size_t f = 0; f < kept.size(); ++f) {
            if (show.result.data[f] != kept[f]) {
                differ += std::to_string(f) + " ";
            }
        }
        INFO("hold " << holdMS << " ms, frames that differ: " << differ);
        CHECK(differ.empty());
    }
}

// 8x8 renders on the CPU, one frame at a time; 64x64 is over the GPU and the
// frame-parallel size floors.
ShowSpec DeferralShow(int side) {
    ShowSpec s;
    s.models = Matrix("M", 1, side, side);
    s.durationMs = 2000;
    return s;
}

const char* const kMarquee = "E_SLIDER_Marquee_Band_Size=2,E_SLIDER_Marquee_Skip_Size=6,E_SLIDER_Marquee_Thickness=1";

} // namespace

TEST_CASE("A layer with no effect holds no nodes or pixels", "[render2][engine][idlelayers]") {
    PromptFreeScope prompt;
    Show show(TwoModels());
    REQUIRE(show.result.rendered);
    Model* m = show.ctx->GetModel("A");
    REQUIRE(m != nullptr);
    PixelBufferClass pb(show.ctx.get());
    pb.SetDeferIdleLayers(true);
    pb.InitBuffer(*m, 3, 50); // and the blend layer
    auto built = [&] {
        std::string s;
        for (int l = 0; l < pb.GetLayerCount(); ++l) {
            RenderBuffer& rb = pb.BufferForLayer(l, -1);
            CHECK((rb.GetNodeCount() > 0) == pb.IsLayerBuilt(l));
            CHECK((rb.GetPixelCount() > 0) == pb.IsLayerBuilt(l));
            s += pb.IsLayerBuilt(l) ? '1' : '0';
        }
        return s;
    };
    CHECK(built() == "1001");
    const uint64_t idleBytes = pb.GetApproxMemoryBytes();

    pb.Clear(1);
    SettingsMap settings;
    pb.SetLayerSettings(1, settings, true);
    CHECK(built() == "1101");
    CHECK(pb.GetApproxMemoryBytes() > idleBytes);
    for (size_t i = 0; i < pb.BufferForLayer(1, -1).GetPixelCount(); ++i) {
        CHECK(pb.BufferForLayer(1, -1).GetPixels()[i] == xlColor(0, 0, 0, 0));
    }

    for (int l = 0; l < 4; ++l) {
        pb.SetLayerSettings(l, SettingsMap(), false);
    }
    CHECK(built() == "1001");
    CHECK(pb.GetApproxMemoryBytes() == idleBytes);

    // Pixels left by the last effect must not come back with the next.
    pb.SetLayerSettings(1, settings, true);
    pb.BufferForLayer(1, -1).Fill(xlRED);
    pb.SetLayerSettings(1, SettingsMap(), false);
    settings["CHECKBOX_OverlayBkg"] = "1";
    settings["CUSTOM_SubBuffer"] = "0x0x200x200";
    pb.SetLayerSettings(1, settings, true);
    REQUIRE(pb.BufferForLayer(1, -1).GetPixelCount() > 0);
    CHECK(pb.BufferForLayer(1, -1).GetPixels()[0] == xlColor(0, 0, 0, 0));

    // Pixels in GPU memory that a later persistent effect could show are kept.
    xlColor*& pixels = PixelsOf(pb.BufferForLayer(1, -1));
    std::vector<xlColor> gpuPixels(pb.BufferForLayer(1, -1).GetPixelCount());
    pixels = gpuPixels.data();
    pb.SetLayerKeepsGpuPixels(1, true);
    pb.SetLayerSettings(1, SettingsMap(), false);
    CHECK(pb.IsLayerBuilt(1));
    pb.SetLayerKeepsGpuPixels(1, false);
    pb.SetLayerSettings(1, SettingsMap(), false);
    CHECK_FALSE(pb.IsLayerBuilt(1));
}

TEST_CASE("The render holds storage only for layers with an effect", "[render2][engine][gpu-fake][idlelayers]") {
    // 64x64 spreads its frames over clones, 8x8 renders them one by one.
    const int side = GENERATE(8, 64);
    const bool persistent = GENERATE(false, true);
    CAPTURE(side, persistent);
    RestoreGPU restore;
    LayerStorageGPU gpu;
    LayerHold hold(0);
    ShowSpec s = DeferralShow(side);
    s.durationMs = 3000;
    s.effects.push_back(Eff("M", 0, "On", 0, 3000, Pal("#000030"), "T_CHOICE_LayerMethod=Additive"));
    s.effects.push_back(Eff("M", 1, "On", 0, 500, Pal("#00FF00"), "T_CHOICE_LayerMethod=Additive"));
    s.effects.push_back(Eff("M", 1, "On", 1500, 2000, Pal("#00FF00"), "T_CHOICE_LayerMethod=Additive"));
    s.effects.push_back(Eff("M", 2, "On", 1000, 1700, Pal("#FF0000"), "T_CHOICE_LayerMethod=Additive"));
    // A persistent effect makes the row's own buffer render its frames.
    s.effects.push_back(Eff("M", 3, "On", 1800, 2500, Pal("#101010"),
                            std::string("T_CHOICE_LayerMethod=Additive") + (persistent ? ",B_CHECKBOX_OverlayBkg=1" : "")));
    Show show(s);
    REQUIRE(show.result.rendered);
    CHECK(gpu.blends >= 60);
    CHECK((gpu.cloneBlends > 0) == (side == 64));
    CHECK(gpu.idleBuilt == 0);
    CHECK(gpu.freeCloneBuilt == 0);
    CHECK(gpu.activeUnbuilt == 0);
    CHECK(gpu.rowReleases > 0);
    CHECK((gpu.cloneReleases > 0) == (side == 64));
}

TEST_CASE("Releasing idle layers does not change effects with gaps between them", "[render2][engine][idlelayers]") {
    const int side = GENERATE(8, 64);
    CAPTURE(side);
    ShowSpec s = DeferralShow(side);
    s.effects.push_back(Eff("M", 0, "Marquee", 0, 400, Pal("#FF0000", "#00FF00"), kMarquee));
    s.effects.push_back(Eff("M", 0, "Marquee", 900, 1600, Pal("#FFFF00"), kMarquee));
    s.effects.push_back(Eff("M", 1, "Bars", 200, 600, Pal("#00FF00", "#0000FF"), "B_CHOICE_BufferStyle=Single Line,T_SLIDER_EffectLayerMix=40"));
    s.effects.push_back(Eff("M", 1, "Bars", 1000, 1300, Pal("#FF00FF", "#0000FF"), "B_CHOICE_BufferTransform=Rotate CC 90,B_SPINCTRL_BufferStagger=2"));
    s.effects.push_back(Eff("M", 1, "Bars", 1600, 1900, Pal("#FF00FF", "#00FF00"), "B_SPINCTRL_BufferStagger=1"));
    s.effects.push_back(Eff("M", 2, "Butterfly", 100, 300, Pal("#FFFFFF", "#0000FF"), "B_SLIDER_Blur=3"));
    s.effects.push_back(Eff("M", 2, "Butterfly", 1200, 1800, Pal("#FFFFFF", "#FF0000"), "B_CUSTOM_SubBuffer=25x25x75x75"));
    s.effects.push_back(Eff("M", 3, "Color Wash", 0, 2000, Pal("#101010", "#404040")));
    CheckSameWithDeferral(s);
}

TEST_CASE("Releasing idle layers does not change a two-buffer transition over one", "[render2][engine][idlelayers]") {
    const int side = GENERATE(8, 64);
    const std::string type = GENERATE("Fold", "Swap", "Doorway", "Dissolve", "Circles", "Wipe");
    const std::string lowerStyle = GENERATE("", "B_CHOICE_BufferStyle=Single Line");
    CAPTURE(side, type, lowerStyle);
    const std::string trans = "T_CHOICE_In_Transition_Type=" + type + ",T_TEXTCTRL_Fadein=0.3,T_CHOICE_Out_Transition_Type=" + type + ",T_TEXTCTRL_Fadeout=0.3";
    ShowSpec s = DeferralShow(side);
    // Over a layer not used yet, one that has been used, and one in use.
    s.effects.push_back(Eff("M", 0, "Bars", 0, 400, Pal("#00FF00", "#FF0000"), trans));
    s.effects.push_back(Eff("M", 0, "Bars", 900, 1600, Pal("#00FF00", "#FF0000"), trans));
    s.effects.push_back(Eff("M", 1, "On", 500, 800, Pal("#FF0000"), lowerStyle));
    s.effects.push_back(Eff("M", 1, "Bars", 1400, 2000, Pal("#FFFF00", "#0000FF"), trans));
    s.effects.push_back(Eff("M", 2, "Color Wash", 700, 1000, Pal("#0000FF")));
    s.effects.push_back(Eff("M", 3, "Color Wash", 0, 2000, Pal("#000040")));
    CheckSameWithDeferral(s);
}

TEST_CASE("Releasing idle layers does not change a persistent effect", "[render2][engine][idlelayers]") {
    const int side = GENERATE(8, 64);
    const std::string buffer = GENERATE("", ",B_CUSTOM_SubBuffer=0x0x200x200", ",B_CHOICE_BufferStyle=Single Line");
    const int firstStart = GENERATE(0, 300);
    const bool usedTwice = GENERATE(false, true);
    CAPTURE(side, buffer, firstStart, usedTwice);
    ShowSpec s = DeferralShow(side);
    // The layer below shows through only where the persistent one starts transparent.
    s.effects.push_back(Eff("M", 0, "Off", 0, 100, Pal("#000000")));
    s.effects.push_back(Eff("M", 1, "Marquee", firstStart, 700, Pal("#FF0000"), std::string(kMarquee) + ",B_CHECKBOX_OverlayBkg=1" + buffer));
    if (usedTwice) {
        // Fills the buffer, so anything of it that outlives the gap shows.
        s.effects.push_back(Eff("M", 1, "Color Wash", 800, 1000, Pal("#FFFF00"), "B_CHECKBOX_OverlayBkg=1" + buffer));
        s.effects.push_back(Eff("M", 1, "Marquee", 1200, 1700, Pal("#00FF00"), std::string(kMarquee) + ",B_CHECKBOX_OverlayBkg=1" + buffer));
    }
    s.effects.push_back(Eff("M", 2, "On", 0, 2000, Pal("#0000FF")));
    CheckSameWithDeferral(s);
}

TEST_CASE("Releasing idle layers does not change frozen and suppressed effects", "[render2][engine][idlelayers]") {
    const int side = GENERATE(8, 64);
    const std::string hold = GENERATE("T_SPINCTRL_FreezeEffectAtFrame=5", "T_SPINCTRL_FreezeEffectAtFrame=0", "T_SPINCTRL_SuppressEffectUntil=4");
    CAPTURE(side, hold);
    ShowSpec s = DeferralShow(side);
    s.effects.push_back(Eff("M", 0, "Off", 0, 100, Pal("#000000")));
    s.effects.push_back(Eff("M", 1, "Marquee", 300, 800, Pal("#FF0000"), std::string(kMarquee) + "," + hold));
    s.effects.push_back(Eff("M", 1, "Marquee", 1300, 1800, Pal("#00FF00"), std::string(kMarquee) + "," + hold));
    s.effects.push_back(Eff("M", 2, "On", 0, 2000, Pal("#0000FF")));
    CheckSameWithDeferral(s);
}

TEST_CASE("Releasing idle layers does not change a canvas over them", "[render2][engine][idlelayers]") {
    const int side = GENERATE(8, 64);
    const int canvasLayer = GENERATE(0, 1);
    CAPTURE(side, canvasLayer);
    const std::string canvas = "E_CHOICE_Off_Style=Transparent,T_CHECKBOX_Canvas=1,B_SLIDER_Blur=3";
    ShowSpec s = DeferralShow(side);
    s.effects.push_back(Eff("M", canvasLayer, "Off", 0, 700, Pal("#000000"), canvas));
    s.effects.push_back(Eff("M", canvasLayer, "Off", 1100, 2000, Pal("#000000"), canvas));
    s.effects.push_back(Eff("M", canvasLayer + 1, "Marquee", 200, 500, Pal("#FF0000"), kMarquee));
    s.effects.push_back(Eff("M", canvasLayer + 1, "Marquee", 1300, 1600, Pal("#00FF00"), kMarquee));
    s.effects.push_back(Eff("M", canvasLayer + 2, "Bars", 400, 1400, Pal("#0000FF", "#FF00FF")));
    s.effects.push_back(Eff("M", canvasLayer + 3, "On", 1800, 2000, Pal("#202020")));
    CheckSameWithDeferral(s);
}

TEST_CASE("Releasing idle layers does not change a variable sub-buffer", "[render2][engine][idlelayers]") {
    const int side = GENERATE(8, 64);
    CAPTURE(side);
    const std::string ramp = "B_CUSTOM_SubBuffer=0x0xActive=TRUE|Id=ID_VALUECURVE_SubBuffer|Type=Ramp|Min=1.00|Max=200.00|P1=25.00|P2=75.00|RV=TRUE|x100";
    ShowSpec s = DeferralShow(side);
    s.effects.push_back(Eff("M", 0, "Marquee", 600, 1000, Pal("#FF0000"), std::string(kMarquee) + ",T_CHOICE_In_Transition_Type=Fold,T_TEXTCTRL_Fadein=0.2"));
    s.effects.push_back(Eff("M", 1, "Bars", 200, 600, Pal("#00FF00", "#FF0000"), ramp));
    s.effects.push_back(Eff("M", 1, "Bars", 1100, 1500, Pal("#FF00FF", "#FFFFFF"), ramp));
    s.effects.push_back(Eff("M", 1, "Bars", 1700, 1900, Pal("#FF00FF", "#FFFF00")));
    s.effects.push_back(Eff("M", 2, "On", 0, 2000, Pal("#000040")));
    CheckSameWithDeferral(s);
}

TEST_CASE("Releasing idle layers does not change a Per Model group", "[render2][engine][idlelayers]") {
    const std::string style = GENERATE("Per Model Default", "Per Model Default Deep", "Horizontal Per Model", "Per Preview");
    CAPTURE(style);
    ShowSpec s;
    s.models = Matrix("A", 1, 8, 8) + Matrix("B", 193, 4, 12);
    s.groups = R"(<modelGroup name="G" models="A,B"/>)";
    s.modelElements = { "G" };
    s.durationMs = 2000;
    const std::string per = "B_CHOICE_BufferStyle=" + style;
    s.effects.push_back(Eff("G", 0, "Bars", 0, 300, Pal("#FF0000", "#00FF00"), per));
    s.effects.push_back(Eff("G", 1, "Bars", 200, 600, Pal("#FFFF00", "#00FF00"), per));
    s.effects.push_back(Eff("G", 1, "Bars", 1000, 1400, Pal("#FFFF00", "#0000FF")));
    s.effects.push_back(Eff("G", 2, "Marquee", 500, 900, Pal("#FF00FF"), std::string(kMarquee) + ",B_CHECKBOX_OverlayBkg=1"));
    s.effects.push_back(Eff("G", 2, "Marquee", 1200, 1700, Pal("#FF00FF"), std::string(kMarquee) + ",B_CHECKBOX_OverlayBkg=1," + per));
    s.effects.push_back(Eff("G", 3, "On", 0, 2000, Pal("#000040")));
    CheckSameWithDeferral(s);
}

TEST_CASE("A change of stagger alone lays the layer out again", "[render2][engine]") {
    // The group's own Default style, which a new layer starts with, and one
    // named on the effect.
    const std::string style = GENERATE(std::string(), std::string("B_CHOICE_BufferStyle=Horizontal Stack,"));
    CAPTURE(style);
    auto render = [&](bool withFirst, int stagger) {
        ShowSpec s;
        s.models = Matrix("A", 1, 4, 8) + Matrix("B", 97, 4, 8);
        s.groups = R"(<modelGroup name="G" models="A,B" layout="Horizontal Stack"/>)";
        s.modelElements = { "G" };
        if (withFirst) {
            s.effects.push_back(Eff("G", 0, "Butterfly", 0, 400, Pal("#FF00FF", "#00FFFF"), style + "B_SPINCTRL_BufferStagger=0"));
        }
        s.effects.push_back(Eff("G", 0, "Butterfly", 500, 1000, Pal("#FF00FF", "#00FFFF"), style + "B_SPINCTRL_BufferStagger=" + std::to_string(stagger)));
        Show show(s);
        REQUIRE(show.result.rendered);
        REQUIRE(show.result.data.size() == 20);
        return std::vector<std::vector<uint8_t>>(show.result.data.begin() + 10, show.result.data.end());
    };
    // On the layer's first effect the stagger shows.
    const auto alone = render(false, 3);
    const bool staggered = alone != render(false, 0);
    CHECK(staggered);
    // After one with the same style, it has to render as it does alone.
    const bool same = render(true, 3) == alone;
    CHECK(same);
}

TEST_CASE("Releasing idle layers does not change a change of stagger", "[render2][engine][idlelayers]") {
    ShowSpec s;
    s.models = Matrix("A", 1, 4, 8) + Matrix("B", 97, 4, 8);
    s.groups = R"(<modelGroup name="G" models="A,B" layout="Horizontal Stack"/>)";
    s.modelElements = { "G" };
    s.durationMs = 2000;
    s.effects.push_back(Eff("G", 0, "Marquee", 1600, 1900, Pal("#FF0000"), kMarquee));
    s.effects.push_back(Eff("G", 1, "Bars", 0, 200, Pal("#FF00FF", "#00FFFF"), "B_CHOICE_BufferTransform=Rotate CC 90"));
    s.effects.push_back(Eff("G", 1, "Butterfly", 200, 500, Pal("#FF00FF", "#00FFFF"), "B_SPINCTRL_BufferStagger=3"));
    s.effects.push_back(Eff("G", 1, "Butterfly", 800, 1400, Pal("#FF00FF", "#00FFFF")));
    s.effects.push_back(Eff("G", 2, "On", 0, 2000, Pal("#000010")));
    CheckSameWithDeferral(s);
}

TEST_CASE("Releasing idle layers does not change a Duplicate with submodels", "[render2][engine][idlelayers]") {
    const std::string sub = "<subModel name=\"s\" layout=\"horizontal\" type=\"ranges\" bufferstyle=\"Default\" line0=\"1-9\"/></model>";
    auto model = [&](const std::string& name, int start) {
        std::string m = Matrix(name, start, 4, 8);
        return m.substr(0, m.size() - 2) + ">" + sub;
    };
    ShowSpec s;
    s.models = model("P", 1) + model("Q", 97);
    s.modelElements = { "P", "Q" };
    s.durationMs = 2000;
    const std::string dup = "E_CHOICE_Duplicate_Model=Q,E_SPINCTRL_Duplicate_Layer=2,E_CHECKBOX_Duplicate_Include_Submodels=1";
    s.effects.push_back(Eff("Q", 0, "On", 0, 100, Pal("#FF0000"))); // settings and palette 0
    s.effects.push_back(Eff("Q", 1, "Bars", 300, 900, Pal("#00FF00", "#0000FF")));
    s.effects.push_back(Eff("Q", 1, "Marquee", 1200, 1800, Pal("#FFFF00"), std::string(kMarquee) + ",B_CHECKBOX_OverlayBkg=1"));
    s.effects.push_back(Eff("Q", 2, "On", 1900, 2000, Pal("#FF0000")));
    s.effects.push_back(Eff("P", 0, "Marquee", 400, 600, Pal("#FFFFFF"), kMarquee));
    s.effects.push_back(Eff("P", 1, "Duplicate", 200, 1000, Pal("#000000"), dup));
    s.effects.push_back(Eff("P", 1, "Duplicate", 1100, 1600, Pal("#000000"), dup));
    s.effects.push_back(Eff("P", 2, "On", 0, 2000, Pal("#000040")));
    std::string xsq = BuildXsq(s);
    const std::string q = "<Element type=\"model\" name=\"Q\">";
    size_t end = xsq.find("</Element>", xsq.find(q));
    REQUIRE(end != std::string::npos);
    auto subLayer = [](int layer, int start, int stop) {
        return "<SubModelEffectLayer name=\"s\" layer=\"" + std::to_string(layer) + "\"><Effect ref=\"0\" name=\"On\" startTime=\"" + std::to_string(start) +
               "\" endTime=\"" + std::to_string(stop) + "\" palette=\"0\"/></SubModelEffectLayer>";
    };
    xsq.insert(end, subLayer(0, 300, 500) + subLayer(1, 700, 1400));
    CheckSameWithDeferral(s, xsq);
}

TEST_CASE("Releasing idle layers does not change frame-parallel windows", "[render2][engine][idlelayers]") {
    // Short effects and gaps inside one run of windows, so clones move between
    // frames where a layer has an effect and frames where it has none.
    ShowSpec s = DeferralShow(64);
    s.durationMs = 5000;
    s.effects.push_back(Eff("M", 0, "Bars", 0, 5000, Pal("#FF0000", "#000000"), "T_CHOICE_LayerMethod=Additive"));
    for (int t = 100; t < 4800; t += 500) {
        s.effects.push_back(Eff("M", 1, "Butterfly", t, t + 250, Pal("#00FF00", "#0000FF"), "T_CHOICE_In_Transition_Type=Fold,T_TEXTCTRL_Fadein=0.1"));
        s.effects.push_back(Eff("M", 2, "Bars", t + 200, t + 350, Pal("#FFFF00", "#0000FF"), (t / 500) % 2 ? "B_CHOICE_BufferStyle=Single Line" : ""));
    }
    s.effects.push_back(Eff("M", 3, "Color Wash", 0, 5000, Pal("#000040", "#400000")));
    CheckSameWithDeferral(s);
}

TEST_CASE("Releasing idle layers does not change a Duplicate of a persistent effect after a window", "[render2][engine][idlelayers]") {
    // The Duplicate starts on the pixels the row's own buffer holds, with no
    // clearing frame before it.
    const bool group = GENERATE(false, true);
    const bool serialStart = GENERATE(false, true);
    CAPTURE(group, serialStart);
    ShowSpec s;
    s.models = Matrix("S", 12289, 8, 8) + (group ? Matrix("A", 1, 8, 8) + Matrix("B", 193, 8, 8) : Matrix("M", 1, 64, 64));
    if (group) {
        s.groups = R"(<modelGroup name="G" models="A,B"/>)";
    }
    const std::string row = group ? "G" : "M";
    s.modelElements = { "S", row };
    s.durationMs = 4000;
    s.effects.push_back(Eff("S", 0, "Marquee", 2500, 4000, Pal("#FF0000"), std::string(kMarquee) + ",B_CHECKBOX_OverlayBkg=1"));
    if (serialStart) {
        // Not frame-parallel, so the row's own buffer draws the first Bars frames.
        s.effects.push_back(Eff(row, 0, "Fire", 0, 300, Pal("#FFFFFF"), "T_CHOICE_LayerMethod=Additive"));
    }
    s.effects.push_back(Eff(row, 1, "Bars", 0, 500, Pal("#00FF00", "#FF00FF")));
    s.effects.push_back(Eff(row, 1, "Duplicate", 3000, 3500, Pal("#000000"), "E_CHOICE_Duplicate_Model=S,E_SPINCTRL_Duplicate_Layer=1"));
    s.effects.push_back(Eff(row, 2, "On", 0, 4000, Pal("#0000FF")));
    CheckSameWithDeferral(s);
}

TEST_CASE("Releasing idle layers in a window keeps the layout the next serial effect finds", "[render2][engine][idlelayers]") {
    // A change of stagger or camera alone does not lay a layer out again.
    const std::string first = GENERATE("B_CHOICE_BufferStyle=Horizontal Stack,B_SPINCTRL_BufferStagger=3",
                                       "B_CHOICE_BufferStyle=Horizontal Stack,B_SPINCTRL_BufferStagger=3,B_CUSTOM_SubBuffer=25x0x75x100");
    const bool serialGap = GENERATE(false, true);
    CAPTURE(first, serialGap);
    std::string second = first;
    second.replace(second.find("Stagger=3"), 9, "Stagger=0");
    ShowSpec s;
    s.models = Matrix("A", 1, 8, 8) + Matrix("B", 193, 8, 8);
    s.groups = R"(<modelGroup name="G" models="A,B"/>)";
    s.modelElements = { "G" };
    s.durationMs = 4000;
    s.effects.push_back(Eff("G", 1, "Bars", 0, 500, Pal("#00FF00", "#FF00FF"), first));
    s.effects.push_back(Eff("G", 1, "Fire", 3000, 3500, Pal("#FFFFFF"), second));
    if (serialGap) {
        s.effects.push_back(Eff("G", 0, "Fire", 1500, 1800, Pal("#FFFFFF"), "T_CHOICE_LayerMethod=Additive"));
    }
    s.effects.push_back(Eff("G", 2, "On", 0, 4000, Pal("#000040")));
    CheckSameWithDeferral(s);
}

namespace {

// The CPU renders everything; subclasses watch the blends and the releases.
class WatchGPU : public GPURenderUtils {
protected:
    bool enabled() override { return true; }
    void enable(bool) override {}
    void doCleanUp(PixelBufferClass*) override {}
    void doCleanUp(RenderBuffer*) override {}
    void doSetupRenderBuffer(PixelBufferClass*, RenderBuffer*, int) override {}
    void doCommitRenderBuffer(RenderBuffer*) override {}
    void doWaitForRenderCompletion(RenderBuffer*) override {}
    bool doBlur(RenderBuffer*, int) override { return false; }
    bool doRotoZoom(RenderBuffer*, RotoZoomSettings&) override { return false; }
    bool doTransitions(PixelBufferClass*, int, RenderBuffer*) override { return false; }
    bool doBlendLayers(PixelBufferClass*, int, const std::vector<bool>&, int, bool) override { return false; }
    void setPrioritizeGraphics(bool) override {}
};

class ReleaseOrderGPU : public WatchGPU {
public:
    std::set<RenderBuffer*> busy;
    RenderBuffer* reader = nullptr; // its GPU work also reads the layer released
    int releases = 0;
    int releasedBusy = 0;
    bool prompt = true;

protected:
    void doWaitForRenderCompletion(RenderBuffer* rb) override { busy.erase(rb); }
    void doCleanUp(RenderBuffer* rb) override {
        ++releases;
        releasedBusy += busy.count(rb) + busy.count(reader);
    }
    bool freesPromptly() override { return prompt; }
};

} // namespace

TEST_CASE("A layer is released only once the GPU work on it has finished", "[render2][engine][gpu-fake][idlelayers]") {
    const bool park = GENERATE(false, true);
    CAPTURE(park);
    RestoreGPU restore;
    ReleaseOrderGPU gpu;
    Show show(TwoModels());
    REQUIRE(show.result.rendered);
    PixelBufferClass pb(show.ctx.get());
    pb.SetDeferIdleLayers(true);
    pb.InitBuffer(*show.ctx->GetModel("A"), 3, 50);
    pb.SetLayerSettings(1, SettingsMap(), true);
    RenderBuffer& rb = pb.BufferForLayer(1, -1);
    auto release = [&] {
        if (park) {
            pb.ParkLayer(1);
        } else {
            pb.SetLayerSettings(1, SettingsMap(), false);
        }
    };

    // Where a release only queues the GPU memory, the layer is kept.
    int gpuData = 0;
    gpu.prompt = false;
    rb.gpuRenderData = &gpuData;
    release();
    CHECK(pb.IsLayerBuilt(1));
    rb.gpuRenderData = nullptr;
    gpu.prompt = true;

    gpu.reader = &pb.BufferForLayer(0, -1);
    gpu.busy = { gpu.reader, &rb };
    gpu.releases = 0;
    release();
    CHECK(gpu.releases == 1);
    CHECK(gpu.releasedBusy == 0);
    CHECK_FALSE(pb.IsLayerBuilt(1));
    CHECK(pb.IsLayerParked(1) == park);
}

TEST_CASE("A parked layer comes back as it was laid out", "[render2][engine][idlelayers]") {
    PromptFreeScope prompt;
    ShowSpec s = DeferralShow(8);
    s.effects.push_back(Eff("M", 0, "On", 0, 100, Pal("#FF0000")));
    Show show(s);
    REQUIRE(show.result.rendered);
    SettingsMap first;
    first["CHOICE_BufferTransform"] = "Rotate CC 90";
    first["CUSTOM_SubBuffer"] = "25x0x75x50";
    SettingsMap second = first;
    second["SPINCTRL_BufferStagger"] = "2";
    auto layout = [&](bool park) {
        PixelBufferClass pb(show.ctx.get());
        pb.SetDeferIdleLayers(true, true);
        pb.InitBuffer(*show.ctx->GetModel("M"), 3, 50);
        pb.SetLayerSettings(1, first, true);
        pb.BufferForLayer(1, -1).GetTempBuf();
        if (park) {
            pb.ParkLayer(1);
            CHECK(pb.IsLayerParked(1));
            CHECK(pb.GetLayerMemoryBytes(1) == 0);
        }
        pb.SetLayerSettings(1, second, true);
        CHECK(pb.IsLayerBuilt(1));
        RenderBuffer& rb = pb.BufferForLayer(1, -1);
        std::vector<int> out{ rb.BufferWi, rb.BufferHt, (int)rb.GetPixelCount() };
        for (const auto& n : NodesOf(rb)) {
            out.push_back(n->Coords[0].bufX);
            out.push_back(n->Coords[0].bufY);
        }
        // Held, it outlives its effect.
        pb.SetLayerHold(1, true);
        pb.SetLayerSettings(1, SettingsMap(), false);
        CHECK(pb.IsLayerBuilt(1));
        pb.ReleaseIdleLayer(1);
        CHECK_FALSE(pb.IsLayerBuilt(1));
        return out;
    };
    CHECK(layout(true) == layout(false));
}

TEST_CASE("A released layer remembers its own size", "[render2][engine][idlelayers]") {
    PromptFreeScope prompt;
    ShowSpec s = DeferralShow(8);
    s.effects.push_back(Eff("M", 0, "On", 0, 100, Pal("#FF0000")));
    Show show(s);
    REQUIRE(show.result.rendered);
    PixelBufferClass pb(show.ctx.get());
    pb.SetDeferIdleLayers(true, true);
    pb.InitBuffer(*show.ctx->GetModel("M"), 3, 50);
    CHECK(pb.GetReleasedLayerMemoryBytes(1) == 0); // never built
    // Not layer 0's size.
    SettingsMap big;
    big["CUSTOM_SubBuffer"] = "0x0x200x200";
    pb.SetLayerSettings(1, big, true);
    pb.BufferForLayer(1, -1).GetTempBuf();
    const uint64_t built = pb.GetLayerMemoryBytes(1);
    REQUIRE(built != pb.GetLayerMemoryBytes(0));
    pb.ParkLayer(1);
    CHECK(pb.GetLayerMemoryBytes(1) == 0);
    CHECK(pb.GetReleasedLayerMemoryBytes(1) == built);
    pb.SetLayerSettings(1, big, true);
    CHECK(pb.IsLayerBuilt(1));
    CHECK(pb.GetReleasedLayerMemoryBytes(1) == 0);
}

namespace {

// Gets several clones of row "M" holding its layer 1, then ties the pool's
// workers up in row "W", so that M goes on with fewer clones in the same window.
class UnusedClonesGPU : public WatchGPU {
public:
    int lastActive = 0;
    int checkFrame = 0; // first frame to look at
    int lastFrame = 0;  // and the last
    size_t holders = 0; // clones that had layer 1 built
    int stillHeld = -1; // of them, once settled or at lastFrame

protected:
    bool doBlendLayers(PixelBufferClass* pb, int frame, const std::vector<bool>&, int, bool) override {
        std::unique_lock<std::mutex> l(lock);
        if (pb->GetModelName() == "W") {
            changed.wait_for(l, std::chrono::milliseconds(5), [this] { return together; });
            if (together) {
                changed.wait_for(l, std::chrono::seconds(10), [this] { return stillHeld >= 0; });
            }
        } else if (frame <= lastActive) {
            held.insert(pb);
            holders = held.size();
            together |= holders >= 3;
            changed.notify_all();
            changed.wait_for(l, std::chrono::seconds(3), [this] { return together; });
        } else if (frame >= checkFrame && stillHeld < 0) {
            int holding = 0;
            for (PixelBufferClass* c : held) {
                holding += c->BufferForLayer(1, -1).GetPixelCount() > 0;
            }
            // A worker can still be finishing one of the first frames, and its
            // clone is only released once it is back on the free list.
            if (holding == 0 || frame >= lastFrame) {
                stillHeld = holding;
                changed.notify_all();
            } else {
                l.unlock();
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }
        return false;
    }

private:
    std::mutex lock;
    std::condition_variable changed;
    bool together = false;
    std::set<PixelBufferClass*> held;
};

// Holds row "U" at `holdFrame` until row "M" has rendered into the window it
// opened on the frames before, so that window grows into U's later frames.
class GrowingWindowGPU : public WatchGPU {
public:
    int holdFrame = 0;
    bool heldUpstream = false;
    std::set<PixelBufferClass*> early; // M's buffers before holdFrame
    std::set<PixelBufferClass*> late;  // and those holding layer 1 after it

protected:
    bool doBlendLayers(PixelBufferClass* pb, int frame, const std::vector<bool>& valid, int, bool) override {
        std::unique_lock<std::mutex> l(lock);
        if (pb->GetModelName() == "U") {
            if (frame == holdFrame) {
                changed.wait_for(l, std::chrono::seconds(10), [this] { return blends >= 4; });
                heldUpstream = blends >= 4;
            }
            return false;
        }
        ++blends;
        if (valid[1]) {
            late.insert(pb);
        } else if (frame < holdFrame) {
            early.insert(pb);
        }
        changed.notify_all();
        if (frame < holdFrame) {
            l.unlock();
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        return false;
    }

private:
    std::mutex lock;
    std::condition_variable changed;
    int blends = 0;
};

} // namespace

TEST_CASE("Clones a window no longer uses give up the layers that have ended", "[render2][engine][gpu-fake][idlelayers]") {
    RestoreGPU restore;
    UnusedClonesGPU gpu;
    gpu.lastActive = 9;
    gpu.checkFrame = 100;
    gpu.lastFrame = 199;
    ShowSpec s;
    s.models = Matrix("M", 1, 64, 64) + Matrix("W", 12289, 64, 64);
    s.modelElements = { "M", "W" };
    s.durationMs = 10000;
    s.effects.push_back(Eff("M", 0, "On", 0, 10000, Pal("#000030"), "T_CHOICE_LayerMethod=Additive"));
    s.effects.push_back(Eff("M", 1, "On", 0, 500, Pal("#00FF00"), "T_CHOICE_LayerMethod=Additive"));
    s.effects.push_back(Eff("M", 2, "On", 0, 10000, Pal("#300000")));
    s.effects.push_back(Eff("W", 0, "On", 0, 10000, Pal("#300000")));
    Show show(s);
    REQUIRE(show.result.rendered);
    REQUIRE(gpu.holders >= 3);
    CHECK(gpu.stillHeld == 0);
}

TEST_CASE("A window does not grow into layers its clones were not priced for", "[render2][engine][gpu-fake][idlelayers]") {
    RestoreGPU restore;
    GrowingWindowGPU gpu;
    gpu.holdFrame = 40;
    ShowSpec s;
    s.models = Matrix("U", 1, 4, 4) + Matrix("M", 1, 256, 256);
    s.modelElements = { "U", "M" };
    s.durationMs = 5000;
    s.effects.push_back(Eff("U", 0, "On", 0, 5000, Pal("#300000")));
    s.effects.push_back(Eff("M", 0, "On", 0, 5000, Pal("#000030"), "T_CHOICE_LayerMethod=Additive"));
    for (int l = 1; l <= 4; ++l) {
        s.effects.push_back(Eff("M", l, "On", 2500, 5000, Pal("#001000"), "T_CHOICE_LayerMethod=Additive"));
    }
    // Room for a clone per worker at two layers each, but not at six.
    MemoryLimitOverride memoryLimit((long)GetProcessMemoryUsageMB() + 700);
    Show show(s);
    REQUIRE(show.result.rendered);
    REQUIRE(gpu.heldUpstream);
    CAPTURE(gpu.early.size());
    CHECK(gpu.late.size() <= 4);
}

namespace {
// Runs out of memory whenever its nodes are copied.
struct NoMemoryLine : SingleLineModel {
    bool fail = false;
    explicit NoMemoryLine(const ModelManager& m) : SingleLineModel(m) {}
    void InitRenderBufferNodes(const std::string& type, const std::string& camera, const std::string& transform,
                               std::vector<NodeBaseClassPtr>& nodes, int& wi, int& ht, int stagger, bool deep = false) const override {
        if (fail) throw std::bad_alloc();
        SingleLineModel::InitRenderBufferNodes(type, camera, transform, nodes, wi, ht, stagger, deep);
    }
};
} // namespace

TEST_CASE("A group whose nodes can't be made leaves the other rows rendering", "[render2][engine]") {
    ShowSpec spec = TwoModels();
    spec.groups = R"(<modelGroup name="G" models="B"/>)";
    spec.modelElements = { "A", "G" };
    spec.disabledElements = { "G" };
    spec.effects = { Eff("A", 0, "On", 0, 1000, Pal("#FF0000")), Eff("G", 0, "On", 0, 1000, Pal("#00FF00")) };
    Show show(spec);
    REQUIRE(show.result.rendered);
    auto& ctx = *show.ctx;
    auto* line = new NoMemoryLine(ctx.AllModels);
    line->SetName("B");
    line->SetDisplayAs(DisplayAsType::SingleLine);
    line->SetStringType("RGB Nodes");
    line->SetNumLines(1);
    line->SetNodesPerLine(2);
    line->SetLightsPerNode(1);
    line->SetStartChannel("7");
    line->Setup();
    ctx.AllModels.AddModel(line);
    auto* group = dynamic_cast<ModelGroup*>(ctx.AllModels["G"]);
    REQUIRE(group != nullptr);
    REQUIRE_FALSE(group->HasNodes());
    REQUIRE(group->GetBuiltNodeCount() == 2);

    auto& sd = ctx._seqData;
    FillAll(sd, 0);
    auto* eng = ctx._renderEngine.get();
    REQUIRE(eng != nullptr);
    ctx._sequenceElements.GetElement("G")->SetRenderDisabled(false);
    std::atomic<bool> incomplete{ false };
    line->fail = true;
    CHECK_NOTHROW(eng->Render(ctx._sequenceElements, sd, { ctx.AllModels["A"], group }, {}, 0, 19, nullptr, true,
                              [&incomplete](bool aborted) { incomplete = aborted; }));
    REQUIRE(WaitDone(ctx));
    line->fail = false;
    CHECK(incomplete);
    CHECK_FALSE(group->HasNodes());
    show.Capture();
    CHECK(show.result.rgb(10, 0) == kRed);
    CHECK(show.result.rgb(10, 2) == kBlack);
}

TEST_CASE("Rendering a group makes the nodes of a group inside it only for styles that use them", "[render2][engine]") {
    auto innerHasNodes = [](const EffectSpec& effect) {
        ShowSpec spec = TwoModels();
        spec.groups = R"(<modelGroup name="Inner" models="A,B"/><modelGroup name="Outer" models="Inner"/>)";
        spec.modelElements = { "Outer" };
        spec.effects = { effect };
        Show show(spec);
        REQUIRE(show.result.rendered);
        CHECK(show.result.rgb(10, 0) == kRed);
        CHECK(show.result.rgb(10, 2) == kRed);
        CHECK(show.ctx->AllModels["Outer"]->HasNodes());
        return show.ctx->AllModels["Inner"]->HasNodes();
    };
    CHECK_FALSE(innerHasNodes(Eff("Outer", 0, "On", 0, 1000, Pal("#FF0000"))));
    CHECK(innerHasNodes(Eff("Outer", 0, "On", 0, 1000, Pal("#FF0000"), "B_CHOICE_BufferStyle=Vertical Stack")));
}
