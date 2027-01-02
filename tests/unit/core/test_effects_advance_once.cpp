// Twinkle and Candle carry state from frame to frame. The engine advances it
// once per frame (AdvanceState) and draws from the returned snapshot, on the
// same buffer or, in a frame-parallel window, later and on another one. These
// tests hold every way of driving a frame to the same pixels.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include <pugixml.hpp>

#include "test_render_common.h"

#include "effects/EffectManager.h"
#include "effects/RenderableEffect.h"
#include "models/Model.h"
#include "models/ModelManager.h"
#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "render/GPURenderUtils.h"
#include "render/HeadlessRenderContext.h"
#include "render/PixelBuffer.h"
#include "render/RenderBuffer.h"
#include "render/SequenceElements.h"

using namespace renderhelp;

namespace {

constexpr int kFrameMs = 50;

using Picture = std::vector<xlColor>;
using Pictures = std::vector<Picture>;

bool Same(const Pictures& a, const Pictures& b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const Picture& x, const Picture& y) {
        // xlColor's own == ignores alpha
        return std::equal(x.begin(), x.end(), y.begin(), y.end(), [](const xlColor& p, const xlColor& q) {
            return p.red == q.red && p.green == q.green && p.blue == q.blue && p.alpha == q.alpha;
        });
    });
}

size_t LitPixels(const Pictures& p) {
    size_t n = 0;
    for (const auto& f : p) {
        n += std::count_if(f.begin(), f.end(), [](const xlColor& c) { return c.red || c.green || c.blue; });
    }
    return n;
}

// One effect on one model, without the render engine.
struct Scene {
    HeadlessRenderContext ctx;
    Model* model = nullptr;
    Effect* effect = nullptr;
    RenderableEffect* fx = nullptr;
    SettingsMap settings;
    int startMs;
    int endMs;
    bool allowAlpha = false;
    // Called before each frame is drawn or advanced; may Resize the layer.
    std::function<void(PixelBufferClass&, int)> beforeFrame = [](PixelBufferClass&, int) {};

    Scene(const std::string& modelXml, const std::string& name, const std::string& effectSettings, const std::string& palette,
          int startMs_ = 0, int endMs_ = 2000) :
        startMs(startMs_), endMs(endMs_) {
        EnsureLoggers();
        pugi::xml_document doc;
        REQUIRE(doc.load_string(modelXml.c_str()));
        model = ctx.AllModels.createAndAddModel(doc.first_child(), 100, 100);
        REQUIRE(model != nullptr);
        Element* element = ctx._sequenceElements.AddElement(model->GetName(), "model", true, false, true, false, false);
        effect = element->AddEffectLayer()->AddEffect(0, name, effectSettings, palette, startMs, endMs, 0, false);
        REQUIRE(effect != nullptr);
        effect->CopySettingsMap(settings, true);
        fx = ctx.effectManager.GetEffect(name);
        REQUIRE(fx != nullptr);
    }

    int FirstFrame() const { return startMs / kFrameMs; }

    // A layer of the model as a row, or a frame-parallel clone of it, has.
    std::unique_ptr<PixelBufferClass> NewLayer() {
        auto pb = std::make_unique<PixelBufferClass>(&ctx);
        pb->InitBuffer(*model, 2, kFrameMs);
        pb->SetTimes(0, startMs, endMs);
        xlColorVector colors;
        xlColorCurveVector curves;
        effect->CopyPalette(colors, curves);
        pb->SetPalette(0, colors, curves);
        pb->BufferForLayer(0, -1).SetAllowAlphaChannel(allowAlpha);
        return pb;
    }

    // As a sub-buffer value curve does it. The GPU has to hear of the new size: the
    // pixels may be in its memory, which InitBuffer alone leaves at the old one.
    static void Resize(PixelBufferClass& layer, int height, int width) {
        RenderBuffer& rb = layer.BufferForLayer(0, -1);
        rb.InitBuffer(height, width, "None");
        GPURenderUtils::setupRenderBuffer(&layer, &rb, 0);
    }

    void Begin(PixelBufferClass& layer, int frame, bool reset) {
        RenderBuffer& rb = layer.BufferForLayer(0, -1);
        rb.SetState(frame, reset);
        rb.Clear();
        beforeFrame(layer, frame);
    }

    void Draw(RenderBuffer& rb, const EffectFrameState* snapshot) {
        rb.pendingSnapshot = snapshot;
        fx->Render(effect, settings, rb);
        rb.pendingSnapshot = nullptr;
    }

    static Picture Pixels(RenderBuffer& rb) { return Picture(rb.GetPixels(), rb.GetPixels() + rb.GetPixelCount()); }
};

// Render alone: it advances the state and draws in one go.
Pictures DrawDirect(Scene& s, int frames) {
    auto layer = s.NewLayer();
    RenderBuffer& rb = layer->BufferForLayer(0, -1);
    Pictures out;
    for (int i = 0; i < frames; ++i) {
        s.Begin(*layer, s.FirstFrame() + i, i == 0);
        s.Draw(rb, nullptr);
        out.push_back(Scene::Pixels(rb));
    }
    return out;
}

// The engine's serial frame: advance, then draw the snapshot on the same buffer.
Pictures DrawSerial(Scene& s, int frames) {
    auto layer = s.NewLayer();
    RenderBuffer& rb = layer->BufferForLayer(0, -1);
    Pictures out;
    for (int i = 0; i < frames; ++i) {
        s.Begin(*layer, s.FirstFrame() + i, i == 0);
        auto snap = s.fx->AdvanceState(s.effect, s.settings, rb);
        REQUIRE(snap != nullptr);
        s.Draw(rb, snap.get());
        out.push_back(Scene::Pixels(rb));
    }
    return out;
}

// Serial frames around a frame-parallel window, frames [winA, winE]: all of its
// frames are captured first and then drawn last to first, each on a new buffer.
Pictures DrawWithWindow(Scene& s, int frames, int winA, int winE) {
    auto layer = s.NewLayer();
    RenderBuffer& rb = layer->BufferForLayer(0, -1);
    Pictures out(frames);
    std::vector<std::unique_ptr<EffectFrameState>> snaps(frames);
    for (int i = 0; i < frames; ++i) {
        s.Begin(*layer, s.FirstFrame() + i, i == 0);
        snaps[i] = s.fx->AdvanceState(s.effect, s.settings, rb);
        REQUIRE(snaps[i] != nullptr);
        if (i < winA || i > winE) {
            s.Draw(rb, snaps[i].get());
            out[i] = Scene::Pixels(rb);
        }
    }
    for (int i = winE; i >= winA; --i) {
        auto clone = s.NewLayer();
        RenderBuffer& crb = clone->BufferForLayer(0, -1);
        s.Begin(*clone, s.FirstFrame() + i, true);
        s.Draw(crb, snaps[i].get());
        out[i] = Scene::Pixels(crb);
    }
    return out;
}

// AdvanceState leaves the buffer alone, and drawing a snapshot, even an old one, does
// not touch the live state.
void CheckSnapshotIsReadOnly(Scene& s, const Pictures& expected) {
    auto layer = s.NewLayer();
    RenderBuffer& rb = layer->BufferForLayer(0, -1);
    std::unique_ptr<EffectFrameState> first;
    int undrawn = 0;
    int same = 0;
    for (size_t i = 0; i < expected.size(); ++i) {
        const int frame = s.FirstFrame() + (int)i;
        s.Begin(*layer, frame, i == 0);
        const Picture before = Scene::Pixels(rb);
        auto snap = s.fx->AdvanceState(s.effect, s.settings, rb);
        undrawn += Same({ before }, { Scene::Pixels(rb) });
        s.Draw(rb, snap.get());
        same += Same({ expected[i] }, { Scene::Pixels(rb) });
        if (first == nullptr) first = std::move(snap);
        // The first frame's snapshot again, between two frames.
        s.Begin(*layer, s.FirstFrame(), false);
        s.Draw(rb, first.get());
        same += Same({ expected[0] }, { Scene::Pixels(rb) });
    }
    CHECK(undrawn == (int)expected.size());
    CHECK(same == 2 * (int)expected.size());
}

// Keeps every GPU stage on the CPU while it exists, and sees whether a row was
// drawn on more than its own buffer: only a frame-parallel window makes clones.
class CloneWatchGPU : public GPURenderUtils {
public:
    static GPURenderUtils* Current() { return INSTANCE; }
    static void Restore(GPURenderUtils* gpu) { INSTANCE = gpu; }
    bool SawClone() {
        std::unique_lock<std::mutex> l(lock);
        return clone;
    }

protected:
    bool enabled() override { return true; }
    void enable(bool) override {}
    void doCleanUp(PixelBufferClass*) override {}
    void doCleanUp(RenderBuffer*) override {}
    void doSetupRenderBuffer(PixelBufferClass* pb, RenderBuffer*, int) override {
        std::unique_lock<std::mutex> l(lock);
        if (row == nullptr) row = pb;
        clone |= pb != row;
    }
    void doCommitRenderBuffer(RenderBuffer*) override {}
    void doWaitForRenderCompletion(RenderBuffer*) override {}
    bool doBlur(RenderBuffer*, int) override { return false; }
    bool doRotoZoom(RenderBuffer*, RotoZoomSettings&) override { return false; }
    bool doTransitions(PixelBufferClass*, int, RenderBuffer*) override { return false; }
    bool doBlendLayers(PixelBufferClass*, int, const std::vector<bool>&, int, bool) override { return false; }
    void setPrioritizeGraphics(bool) override {}

private:
    std::mutex lock;
    const PixelBufferClass* row = nullptr;
    bool clone = false;
};

// Whether the engine drew the show's row in frame-parallel windows.
bool RendersInWindows(const ShowSpec& spec) {
    // Puts the real backend back once the fake's destructor has cleared it.
    struct RestoreGPU {
        GPURenderUtils* saved = CloneWatchGPU::Current();
        ~RestoreGPU() { CloneWatchGPU::Restore(saved); }
    } restore;
    CloneWatchGPU gpu;
    REQUIRE(Render(spec).rendered);
    return gpu.SawClone();
}

// The same row rendered by the engine in frame-parallel windows and serially: a
// canvas effect anywhere on a row keeps all of it serial.
void CheckEngineSerialAndParallel(const std::string& models, const std::string& effect, const std::string& settings, const std::string& palette) {
    ShowSpec spec;
    spec.models = models;
    spec.durationMs = 3000;
    spec.effects = { Eff("M", 0, effect, 0, 2000, palette, settings) };
    CHECK(RendersInWindows(spec));
    const Rendered windows = Render(spec);
    spec.effects.push_back(Eff("M", 0, "Kaleidoscope", 2500, 3000, palette, "T_CHECKBOX_Canvas=1"));
    CHECK_FALSE(RendersInWindows(spec));
    const Rendered serial = Render(spec);
    REQUIRE(windows.rendered);
    REQUIRE(serial.rendered);
    REQUIRE(windows.frames == serial.frames);
    size_t lit = 0;
    int differing = 0;
    for (unsigned f = 0; f < 2000 / kFrameMs; ++f) {
        differing += windows.data[f] != serial.data[f];
        lit += std::count_if(serial.data[f].begin(), serial.data[f].end(), [](uint8_t v) { return v != 0; });
    }
    CHECK(differing == 0);
    CHECK(lit > 0);
}

const std::string kThreeColors = Pal("#FF0000", "#00FF00", "C_BUTTON_Palette3=#3050FF,C_CHECKBOX_Palette3=1");

// Three nodes in a square buffer: under 20% of it has lights, so Twinkle works by node.
std::string Sparse(int size) {
    std::string cells;
    for (int y = 0; y < size; ++y) {
        if (y > 0) cells += ";";
        for (int x = 0; x < size; ++x) {
            if (x > 0) cells += ",";
            if (x == y && x == 0) cells += "1";
            if (x == y && x == size / 2) cells += "2";
            if (x == y && x == size - 1) cells += "3";
        }
    }
    const std::string n = std::to_string(size);
    return "<model name=\"M\" DisplayAs=\"Custom\" StartChannel=\"1\" StringType=\"RGB Nodes\" CustomWidth=\"" + n + "\" CustomHeight=\"" + n +
           "\" CustomModel=\"" + cells + "\"/>";
}

const std::string kMovingHead = "<model name=\"M\" DisplayAs=\"DmxMovingHead\" StartChannel=\"1\" StringType=\"Single Color White\" "
                                "DmxChannelCount=\"12\" DmxRedChannel=\"9\" DmxGreenChannel=\"10\" DmxBlueChannel=\"11\" MhDimmerChannel=\"12\"/>";

std::vector<std::string> TwinkleSettings() {
    std::vector<std::string> v;
    for (const char* style : { "New Render Method", "Old Render Method" }) {
        for (const char* lights : { "E_SLIDER_Twinkle_Count=20,E_SLIDER_Twinkle_Steps=7", "E_SLIDER_Twinkle_Count=100,E_SLIDER_Twinkle_Steps=4" }) {
            for (const char* options : { "", ",E_CHECKBOX_Twinkle_ReRandom=1", ",E_CHECKBOX_Twinkle_Strobe=1,E_CHECKBOX_Twinkle_ReRandom=1" }) {
                v.push_back(std::string("E_CHOICE_Twinkle_Style=") + style + "," + lights + options);
            }
        }
        // The number of lights grows, so lights are placed (new method) or all start over (old) in mid-effect.
        v.push_back(std::string("E_CHOICE_Twinkle_Style=") + style + ",E_SLIDER_Twinkle_Steps=6,"
                    "E_VALUECURVE_Twinkle_Count=Active=TRUE|Id=ID_VALUECURVE_Twinkle_Count|Type=Ramp|Min=2.00|Max=100.00|P1=2.00|P2=80.00|RV=TRUE|");
    }
    return v;
}

// Candle as it was before its kernel, with one plain loop over the pixels: the
// output every path has to match, including where rows share flames.
struct CandleParams {
    int agility = 2;
    int calmness = 2;
    int variability = 5;
    int baseline = 30;
    bool perNode = true;
    bool usePalette = false;

    std::string Settings() const {
        return "E_SLIDER_Candle_FlameAgility=" + std::to_string(agility) + ",E_SLIDER_Candle_WindCalmness=" + std::to_string(calmness) +
               ",E_SLIDER_Candle_WindVariability=" + std::to_string(variability) + ",E_SLIDER_Candle_WindBaseline=" + std::to_string(baseline) +
               ",E_CHECKBOX_PerNode=" + (perNode ? "1" : "0") + ",E_CHECKBOX_UsePalette=" + (usePalette ? "1" : "0");
    }
};

struct Flame {
    uint8_t redPrime, red, wind, greenPrime, green;
};

void UpdateFlame(const RenderBuffer& rb, uint32_t seed, uint8_t& prime, uint8_t& flame, uint8_t& wind, size_t variability, size_t agility,
                 size_t calmness, size_t baseline) {
    if (uint8_t(rb.hashRand01(seed) * 255.0) < variability) wind = uint8_t(rb.hashRand01(seed + 1u) * 255.0);
    if (wind > baseline) wind--;
    if (flame < 255) flame++;
    if (uint8_t(rb.hashRand01(seed + 2u) * 255) < (wind >> calmness)) flame = uint8_t(rb.hashRand01(seed + 3u) * 255);
    if (flame > prime) {
        if (prime < (255 - agility)) prime += agility;
    } else if (prime > agility) {
        prime -= agility;
    }
}

Pictures CandleReference(Scene& s, const CandleParams& p, int frames) {
    auto layer = s.NewLayer();
    RenderBuffer& rb = layer->BufferForLayer(0, -1);
    // The flames are laid out for the largest buffer a sub-buffer can ask for, not for this one.
    const xlSize largest = rb.GetMaxBuffer(s.settings);
    const int rowOfFlames = largest.width == -1 ? rb.BufferWi : largest.width;
    const int rowsOfFlames = largest.height == -1 ? rb.BufferHt : largest.height;
    std::vector<Flame> flames(p.perNode ? rowOfFlames * rowsOfFlames : 1);
    size_t variability = p.variability, agility = p.agility, calmness = p.calmness, baseline = p.baseline;
    if (p.perNode) {
        variability = std::clamp(p.variability, 0, 255);
        agility = std::clamp(p.agility, 0, 254);
        calmness = std::clamp(p.calmness, 0, 31);
        baseline = std::clamp(p.baseline, 0, 255);
    }
    const auto& pal = s.effect->GetPalette();
    const xlColor c1 = pal.empty() ? xlWHITE : pal[0];
    const xlColor c2 = pal.size() > 1 ? pal[1] : xlBLACK;

    Pictures out;
    for (int i = 0; i < frames; ++i) {
        s.Begin(*layer, s.FirstFrame() + i, i == 0);
        if (i == 0) {
            for (Flame& f : flames) {
                f.red = rb.rand01() * 255;
                f.redPrime = rb.rand01() * 255;
                f.green = rb.rand01() * f.red;
                f.greenPrime = rb.rand01() * f.redPrime;
                f.wind = rb.rand01() * 255;
            }
        }
        auto advance = [&](Flame& f, uint32_t seed) {
            UpdateFlame(rb, seed, f.redPrime, f.red, f.wind, variability, agility, calmness, baseline);
            UpdateFlame(rb, seed + 4u, f.greenPrime, f.green, f.wind, variability, agility, calmness, baseline);
            if (f.greenPrime > f.redPrime || f.green > f.red) f.greenPrime = f.redPrime;
        };
        if (!p.perNode) advance(flames[0], 0u);
        for (int y = 0; y < rb.BufferHt; ++y) {
            for (int x = 0; x < rb.BufferWi; ++x) {
                xlColor c;
                if (p.perNode) {
                    const uint32_t idx = (uint32_t)(y * rowOfFlames + x);
                    if (idx >= flames.size()) continue;
                    advance(flames[idx], idx * 131101u);
                    const int t = flames[idx].redPrime;
                    auto mix = [t](int a, int b) { return uint8_t((a * (255 - t) + b * t) / 255); };
                    c = p.usePalette ? xlColor(mix(c1.red, c2.red), mix(c1.green, c2.green), mix(c1.blue, c2.blue))
                                     : xlColor(flames[idx].redPrime, flames[idx].greenPrime / 2, 0);
                } else {
                    const float t = float(flames[0].redPrime) / 255.0f;
                    auto mix = [t](int a, int b) { return uint8_t(a * (1.0f - t) + b * t); };
                    c = p.usePalette ? xlColor(mix(c1.red, c2.red), mix(c1.green, c2.green), mix(c1.blue, c2.blue))
                                     : xlColor(flames[0].redPrime, flames[0].greenPrime / 2, 0);
                }
                // A per node flame on a DMX fixture is its first one.
                if (!p.perNode || !rb.IsDmxBuffer() || (x == 0 && y == 0)) rb.SetPixel(x, y, c);
            }
        }
        out.push_back(Scene::Pixels(rb));
    }
    return out;
}

void CheckCandlePaths(Scene& s, const CandleParams& p, int frames) {
    const Pictures expected = CandleReference(s, p, frames);
    CHECK(LitPixels(expected) > 0);
    CHECK(Same(DrawDirect(s, frames), expected));
    CHECK(Same(DrawSerial(s, frames), expected));
    CHECK(Same(DrawWithWindow(s, frames, 0, frames - 1), expected));
    CHECK(Same(DrawWithWindow(s, frames, 3, frames - 3), expected));
}

// In a buffer wider than a row of flames, the end of a row uses the flames of the
// next, and the pixels past the last flame stay as they were.
void CheckCandleSharedFlames(int size) {
    for (bool usePalette : { false, true }) {
        INFO(size << " " << usePalette);
        CandleParams p;
        p.usePalette = usePalette;
        Scene s(Matrix("M", 1, size, size), "Candle", p.Settings(), kThreeColors);
        const xlSize flames = s.NewLayer()->BufferForLayer(0, -1).GetMaxBuffer(s.settings);
        REQUIRE(flames.width >= size);
        REQUIRE(flames.height >= size);
        s.beforeFrame = [flames](PixelBufferClass& layer, int frame) {
            if (frame >= 4) Scene::Resize(layer, flames.height + 2, flames.width + 10);
            RenderBuffer& rb = layer.BufferForLayer(0, -1);
            std::fill_n(rb.GetPixels(), rb.GetPixelCount(), xlColor(1, 2, 3, 4));
        };
        CheckCandlePaths(s, p, 12);
    }
}

std::vector<CandleParams> CandleSettings() {
    std::vector<CandleParams> v;
    for (bool perNode : { true, false }) {
        for (bool usePalette : { false, true }) {
            v.push_back({ 2, 2, 5, 30, perNode, usePalette });
            v.push_back({ 10, 0, 10, 255, perNode, usePalette });
            v.push_back({ 1, 7, 0, 0, perNode, usePalette });
        }
        // Outside the sliders, as a value curve or an edited sequence can ask for.
        v.push_back({ 300, perNode ? 40 : 31, 300, 300, perNode, false });
    }
    return v;
}

} // namespace

TEST_CASE("Twinkle draws the same frames directly, from a snapshot and in a parallel window", "[effects][advanceonce]") {
    // 70x70 is enough lights to split the kernel into parallel blocks.
    for (const std::string& model : { Matrix("M", 1, 6, 9), Matrix("M", 1, 70, 70), Sparse(10) }) {
        for (const std::string& settings : TwinkleSettings()) {
            // The start time and the alpha channel change the seed and the colours.
            for (int variant : { 0, 1 }) {
                INFO(model.substr(0, 160) << " " << settings << " variant " << variant);
                Scene s(model, "Twinkle", settings, kThreeColors, variant * 1500, variant * 1500 + 2000);
                s.allowAlpha = variant == 1;
                const int frames = 24;
                const Pictures direct = DrawDirect(s, frames);
                CHECK(LitPixels(direct) > 0);
                CHECK(Same(DrawSerial(s, frames), direct));
                CHECK(Same(DrawWithWindow(s, frames, 0, frames - 1), direct));
                CHECK(Same(DrawWithWindow(s, frames, 5, 14), direct));
            }
        }
    }
}

TEST_CASE("Twinkle draws the same frames when the buffer changes size in mid-effect", "[effects][advanceonce]") {
    // A sub-buffer value curve does this. At 30x30 the model's 144 nodes are under 20% of
    // the buffer, so the lights also change from pixels to nodes and back.
    for (const std::string& settings : TwinkleSettings()) {
        INFO(settings);
        Scene s(Matrix("M", 1, 12, 12), "Twinkle", settings, kThreeColors);
        s.beforeFrame = [](PixelBufferClass& layer, int frame) {
            const int size = frame < 4 ? 12 : frame < 9 ? 16 : frame < 15 ? 30 : 9;
            Scene::Resize(layer, size, size);
            layer.BufferForLayer(0, -1).Clear();
        };
        const int frames = 20;
        const Pictures direct = DrawDirect(s, frames);
        CHECK(LitPixels(direct) > 0);
        CHECK(Same(DrawSerial(s, frames), direct));
        CHECK(Same(DrawWithWindow(s, frames, 0, frames - 1), direct));
        CHECK(Same(DrawWithWindow(s, frames, 3, 12), direct));
    }
}

TEST_CASE("Twinkle moves every light by one step a frame", "[effects][advanceonce]") {
    // With every light lit and four steps, a light is off, half lit, full and half lit
    // again, from its own starting point: any four frames in a row show each of them.
    const std::string settings = "E_CHOICE_Twinkle_Style=Old Render Method,E_SLIDER_Twinkle_Count=100,E_SLIDER_Twinkle_Steps=4";
    for (const auto& [model, lights] : { std::pair<std::string, int>{ Matrix("M", 1, 6, 9), 54 }, { Sparse(10), 3 } }) {
        INFO(model.substr(0, 160));
        Scene s(model, "Twinkle", settings, Pal("#FF0000"));
        const int frames = 12;
        for (const Pictures& drawn : { DrawDirect(s, frames), DrawSerial(s, frames), DrawWithWindow(s, frames, 3, 8) }) {
            int moving = 0;
            for (size_t p = 0; p < drawn[0].size(); ++p) {
                bool steps = true;
                for (int f = 0; f + 4 <= frames; ++f) {
                    int off = 0;
                    int full = 0;
                    for (int i = f; i < f + 4; ++i) {
                        off += drawn[i][p].red == 0;
                        full += drawn[i][p].red == 255;
                    }
                    steps = steps && off == 1 && full == 1;
                }
                moving += steps;
            }
            CHECK(moving == lights);
        }
    }
}

TEST_CASE("Twinkle takes a colour curve's colour of the frame it draws", "[effects][advanceonce]") {
    const std::string curve = "C_BUTTON_Palette1=Active=TRUE|Id=ID_BUTTON_Palette1|Timecurve=0|Values=x=0.000^c=#FF0000;x=1.000^c=#0000FF;|,C_CHECKBOX_Palette1=1";
    for (const std::string& model : { Matrix("M", 1, 6, 9), Sparse(10) }) {
        for (const char* style : { "New Render Method", "Old Render Method" }) {
            INFO(model.substr(0, 160) << " " << style);
            Scene s(model, "Twinkle", std::string("E_CHOICE_Twinkle_Style=") + style + ",E_SLIDER_Twinkle_Count=100,E_SLIDER_Twinkle_Steps=4", curve);
            const int frames = 40;
            const Pictures direct = DrawDirect(s, frames);
            // Red at the start, blue at the end.
            size_t red = 0;
            size_t blue = 0;
            for (int i = 0; i < 4; ++i) {
                for (const xlColor& c : direct[i]) red += c.red > c.blue;
                for (const xlColor& c : direct[frames - 1 - i]) blue += c.blue > c.red;
            }
            CHECK(red > 0);
            CHECK(blue > 0);
            CHECK(Same(DrawSerial(s, frames), direct));
            CHECK(Same(DrawWithWindow(s, frames, 0, frames - 1), direct));
            CHECK(Same(DrawWithWindow(s, frames, 5, 30), direct));
        }
    }
}

TEST_CASE("Twinkle draws a DMX fixture the same directly, from a snapshot and in a parallel window", "[effects][advanceonce]") {
    for (const char* style : { "New Render Method", "Old Render Method" }) {
        for (const char* options : { "", ",E_CHECKBOX_Twinkle_ReRandom=1", ",E_CHECKBOX_Twinkle_Strobe=1" }) {
            INFO(style << options);
            Scene s(kMovingHead, "Twinkle", std::string("E_CHOICE_Twinkle_Style=") + style + ",E_SLIDER_Twinkle_Count=100,E_SLIDER_Twinkle_Steps=5" + options, kThreeColors);
            REQUIRE(s.NewLayer()->BufferForLayer(0, -1).IsDmxBuffer());
            const int frames = 24;
            const Pictures direct = DrawDirect(s, frames);
            CHECK(LitPixels(direct) > 0);
            CHECK(Same(DrawSerial(s, frames), direct));
            CHECK(Same(DrawWithWindow(s, frames, 0, frames - 1), direct));
            CHECK(Same(DrawWithWindow(s, frames, 5, 14), direct));
        }
    }
}

TEST_CASE("Twinkle renders the same serially and in frame-parallel windows", "[effects][advanceonce]") {
    for (const char* style : { "New Render Method", "Old Render Method" }) {
        // By pixel, and by node. A row gets parallel windows from 2048 pixels on.
        for (const auto& [model, count] : { std::pair<std::string, int>{ Matrix("M", 1, 100, 100), 10 }, { Sparse(50), 100 } }) {
            INFO(style << " count " << count);
            CheckEngineSerialAndParallel(model, "Twinkle",
                                         std::string("E_CHOICE_Twinkle_Style=") + style + ",E_SLIDER_Twinkle_Count=" + std::to_string(count) +
                                             ",E_SLIDER_Twinkle_Steps=6,E_CHECKBOX_Twinkle_ReRandom=1",
                                         kThreeColors);
        }
    }
}

TEST_CASE("Twinkle draws only from the snapshot and leaves the live lights alone", "[effects][advanceonce]") {
    for (const std::string& model : { Matrix("M", 1, 12, 12), Matrix("M", 1, 70, 70), Sparse(10), kMovingHead }) {
        for (const std::string& settings : TwinkleSettings()) {
            INFO(model.substr(0, 160) << " " << settings);
            Scene s(model, "Twinkle", settings, kThreeColors);
            CheckSnapshotIsReadOnly(s, DrawDirect(s, 12));
        }
    }
}

TEST_CASE("Candle draws the plain loop's frames directly, from a snapshot and in a parallel window", "[effects][advanceonce]") {
    // From 20000 pixels on, the rows are advanced in parallel.
    const std::string large = Matrix("M", 1, 160, 140);
    for (const std::string& model : { Matrix("M", 1, 7, 5), Matrix("M", 1, 40, 30), large }) {
        for (const CandleParams& p : CandleSettings()) {
            for (const std::string& palette : { std::string(), Pal("#FF8000", ""), kThreeColors }) {
                if ((!p.usePalette || model == large) && palette != kThreeColors) continue;
                for (int startMs : { 0, 1500 }) {
                    if (model == large && startMs == 0) continue;
                    INFO(model.substr(0, 160) << " " << p.Settings() << " palette " << palette << " start " << startMs);
                    Scene s(model, "Candle", p.Settings(), palette, startMs, startMs + 2000);
                    CheckCandlePaths(s, p, 12);
                }
            }
        }
    }
}

TEST_CASE("Candle shares flames between rows in order when the buffer outgrows them", "[effects][advanceonce]") {
    CheckCandleSharedFlames(8);
}

TEST_CASE("Candle shares flames between rows in order in a large buffer too", "[effects][advanceonce]") {
    // 92 rows of 100 pixels: enough for a graphics card, which must not run them at once.
    CheckCandleSharedFlames(30);
    // 212 rows of 220 pixels: from 20000 pixels on, rows that do not share flames run in parallel.
    CheckCandleSharedFlames(70);
}

TEST_CASE("Candle follows value curves the same directly, from a snapshot and in a parallel window", "[effects][advanceonce]") {
    bool curveShows = false;
    for (const char* perNode : { "1", "0" }) {
        INFO(perNode);
        const std::string settings = std::string("E_SLIDER_Candle_FlameAgility=1,E_CHECKBOX_PerNode=") + perNode;
        const std::string curve = ",E_VALUECURVE_Candle_FlameAgility=Active=TRUE|Id=ID_VALUECURVE_Candle_FlameAgility|Type=Ramp|Min=1.00|Max=10.00|P1=1.00|P2=10.00|RV=TRUE|";
        const int frames = 24;
        Scene flat(Matrix("M", 1, 7, 5), "Candle", settings, kThreeColors);
        Scene s(Matrix("M", 1, 7, 5), "Candle", settings + curve, kThreeColors);
        const Pictures direct = DrawDirect(s, frames);
        curveShows = curveShows || !Same(DrawDirect(flat, frames), direct);
        CHECK(Same(DrawSerial(s, frames), direct));
        CHECK(Same(DrawWithWindow(s, frames, 0, frames - 1), direct));
        CHECK(Same(DrawWithWindow(s, frames, 5, 14), direct));
    }
    CHECK(curveShows);
}

TEST_CASE("Candle draws a DMX fixture through its colour channels", "[effects][advanceonce]") {
    for (bool perNode : { true, false }) {
        INFO(perNode);
        CandleParams p;
        p.perNode = perNode;
        Scene s(kMovingHead, "Candle", p.Settings(), kThreeColors);
        REQUIRE(s.NewLayer()->BufferForLayer(0, -1).IsDmxBuffer());
        CheckCandlePaths(s, p, 12);
    }
}

TEST_CASE("Candle draws only from the snapshot and leaves the live flames alone", "[effects][advanceonce]") {
    for (const CandleParams& p : CandleSettings()) {
        INFO(p.Settings());
        Scene s(Matrix("M", 1, 150, 150), "Candle", p.Settings(), kThreeColors);
        CheckSnapshotIsReadOnly(s, CandleReference(s, p, 10));
    }
}

TEST_CASE("Candle renders the same serially and in frame-parallel windows", "[effects][advanceonce]") {
    for (bool perNode : { true, false }) {
        INFO(perNode);
        CandleParams p;
        p.perNode = perNode;
        CheckEngineSerialAndParallel(Matrix("M", 1, 150, 150), "Candle", p.Settings(), kThreeColors);
    }
}
