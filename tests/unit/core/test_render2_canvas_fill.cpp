#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "models/Model.h"
#include "models/ModelGroup.h"
#include "render/GPURenderUtils.h"
#include "render/PixelBuffer.h"
#include "render/RenderBuffer.h"
#include "utils/UtilClasses.h"

#include "test_render_common.h"

using namespace renderhelp;

// The canvas pre-load: the cached list of pixels no node covers, the skipped
// clear of a layer the pre-load overwrites whole, and the node colours a
// pre-load of a layer other than 0 no longer writes.

namespace {

using Rgb = Rendered::Rgb;

// A Custom model `w` x `h`; node(x, y) is the node number in that cell, 0 for none.
std::string Custom(const std::string& name, int startChannel, int w, int h, const std::function<int(int, int)>& node) {
    std::string cells;
    for (int y = 0; y < h; ++y) {
        if (y) cells += ";";
        for (int x = 0; x < w; ++x) {
            if (x) cells += ",";
            int n = node(x, y);
            if (n > 0) cells += std::to_string(n);
        }
    }
    return "<model name=\"" + name + "\" DisplayAs=\"Custom\" StartChannel=\"" + std::to_string(startChannel) + "\" CustomWidth=\"" + std::to_string(w) +
           "\" CustomHeight=\"" + std::to_string(h) + "\" StringType=\"RGB Nodes\" CustomModel=\"" + cells + "\"/>";
}

// every other cell
std::string Checker(const std::string& name, int startChannel, int w, int h) {
    return Custom(name, startChannel, w, h, [w](int x, int y) { return (x + y) % 2 == 0 ? (y * w + x) / 2 + 1 : 0; });
}

// each node covers two cells side by side; every third column is empty
std::string Pairs(const std::string& name, int startChannel, int w, int h) {
    return Custom(name, startChannel, w, h, [w](int x, int y) { return x % 3 == 2 ? 0 : y * (w / 3) + x / 3 + 1; });
}

int Nodes(int w, int h, bool checker) {
    return checker ? (w * h + 1) / 2 : (w / 3) * h;
}

std::string Ramp(const std::string& id, double min, double max, double p1, double p2) {
    char buf[256];
    snprintf(buf, sizeof(buf), "Active=TRUE|Id=ID_VALUECURVE_%s|Type=Ramp|Min=%.2f|Max=%.2f|P1=%.2f|P2=%.2f|RV=TRUE|", id.c_str(), min, max, p1, p2);
    return buf;
}

SettingsMap Settings(std::initializer_list<std::pair<const char*, std::string>> kv) {
    SettingsMap sm;
    for (const auto& [k, v] : kv) {
        sm[k] = v;
    }
    return sm;
}

// What the canvas pre-load used to compute every frame: a pixel is a gap
// unless some node coord lands on it.
std::vector<uint8_t> GapsFromCoords(RenderBuffer& rb) {
    const int w = rb.BufferWi;
    const int h = rb.BufferHt;
    std::vector<uint8_t> gap(rb.GetPixelCount(), 1);
    for (const auto& n : rb.GetNodes()) {
        for (const auto& a : n->Coords) {
            if (a.bufX >= 0 && a.bufX < w && a.bufY >= 0 && a.bufY < h && a.bufY * w + a.bufX < (int)rb.GetPixelCount()) {
                gap[a.bufY * w + a.bufX] = 0;
            }
        }
    }
    return gap;
}

std::vector<uint8_t> GapsFromRuns(RenderBuffer& rb) {
    const uint32_t w = (uint32_t)rb.BufferWi;
    std::vector<uint8_t> gap(rb.GetPixelCount(), 0);
    uint32_t prevEnd = 0;
    for (const auto& r : rb.GetUncoveredPixelRuns()) {
        REQUIRE(r.len > 0);
        REQUIRE(r.start >= prevEnd);
        REQUIRE(r.start + r.len <= gap.size());
        // a run never crosses a row
        REQUIRE(r.start / w == (r.start + r.len - 1) / w);
        for (uint32_t i = r.start; i < r.start + r.len; ++i) {
            gap[i] = 1;
        }
        prevEnd = r.start + r.len;
    }
    return gap;
}

void CheckRunsMatchCoords(RenderBuffer& rb) {
    std::vector<uint8_t> expected = GapsFromCoords(rb);
    std::vector<uint8_t> actual = GapsFromRuns(rb);
    int first = -1;
    for (size_t i = 0; i < expected.size() && first < 0; ++i) {
        if (expected[i] != actual[i]) first = (int)i;
    }
    INFO(rb.BufferWi << "x" << rb.BufferHt << ", first mismatch at pixel " << first);
    CHECK(first == -1);
}

size_t GapCount(RenderBuffer& rb) {
    size_t n = 0;
    for (const auto& r : rb.GetUncoveredPixelRuns()) n += r.len;
    return n;
}

const std::string kModels = Matrix("M", 1, 20, 10) + Checker("C", 601, 10, 10) + Pairs("P", 751, 12, 5) +
                            "<model name=\"FL\" DisplayAs=\"DmxFloodlight\" StartChannel=\"811\" StringType=\"Single Color White\" DmxChannelCount=\"4\" "
                            "DmxRedChannel=\"1\" DmxGreenChannel=\"2\" DmxBlueChannel=\"3\" WorldPosX=\"100\"/>";

ShowSpec ModelsOnly() {
    ShowSpec s;
    s.models = kModels;
    s.groups = R"(<modelGroup name="G" models="M,C"/>)";
    s.modelElements = { "M" };
    return s;
}

struct Layered {
    std::unique_ptr<PixelBufferClass> pb;
    RenderBuffer* rb = nullptr;
};

// A buffer for `model` with three layers plus the model-blend layer; layer 1
// gets `settings`.
Layered Make(Show& show, const std::string& model, const SettingsMap& settings) {
    Model* m = show.ctx->GetModel(model);
    REQUIRE(m != nullptr);
    Layered l;
    l.pb = std::make_unique<PixelBufferClass>(show.ctx.get());
    l.pb->InitBuffer(*m, 3, show.ctx->_seqData.FrameTime());
    l.pb->SetLayerSettings(1, settings, true);
    l.rb = &l.pb->BufferForLayer(1, -1);
    return l;
}

} // namespace

TEST_CASE("Uncovered pixel runs match the pixels no node coord lands on", "[render2][canvas][canvasfill]") {
    Show show(ModelsOnly());
    REQUIRE(show.result.loaded);
    enum Gaps { kNone, kSome, kAny };
    struct Case {
        const char* model;
        SettingsMap settings;
        Gaps gaps;
    };
    std::vector<Case> cases = {
        { "M", {}, kNone },
        { "C", {}, kSome },
        { "P", {}, kSome },
        { "M", Settings({ { "CHOICE_BufferTransform", "Rotate CC 90" } }), kNone },
        { "C", Settings({ { "CHOICE_BufferTransform", "Rotate CC 90" } }), kSome },
        // the nodes outside the sub-buffer get coords outside the buffer
        { "C", Settings({ { "CUSTOM_SubBuffer", "20x20x70x70" } }), kSome },
        { "M", Settings({ { "CHOICE_BufferStyle", "Overlay - Scaled" } }), kAny },
        { "G", Settings({ { "CHOICE_BufferStyle", "Per Preview" } }), kAny },
        { "G", Settings({ { "CHOICE_BufferStyle", "Default" } }), kAny },
    };
    for (auto& c : cases) {
        INFO(c.model << " " << c.settings.Get("CHOICE_BufferStyle", "") << c.settings.Get("CHOICE_BufferTransform", "") << c.settings.Get("CUSTOM_SubBuffer", ""));
        Layered l = Make(show, c.model, c.settings);
        CheckRunsMatchCoords(*l.rb);
        if (c.gaps != kAny) {
            CHECK((GapCount(*l.rb) > 0) == (c.gaps == kSome));
        }
        // a second call returns the same list
        CheckRunsMatchCoords(*l.rb);
    }
}

TEST_CASE("Uncovered pixel runs on a matrix are empty", "[render2][canvas][canvasfill]") {
    Show show(ModelsOnly());
    REQUIRE(show.result.loaded);
    Layered l = Make(show, "M", {});
    CHECK(l.rb->GetUncoveredPixelRuns().empty());
}

TEST_CASE("Uncovered pixel runs follow a layer settings change", "[render2][canvas][canvasfill]") {
    Show show(ModelsOnly());
    REQUIRE(show.result.loaded);
    const std::vector<SettingsMap> steps = {
        {},
        Settings({ { "CHOICE_BufferTransform", "Rotate CC 90" } }),
        Settings({ { "CUSTOM_SubBuffer", "10x0x60x80" } }),
        Settings({ { "CHOICE_BufferStyle", "Per Preview" } }),
        {},
    };
    for (const char* model : { "C", "P" }) {
        INFO(model);
        Layered l = Make(show, model, steps[0]);
        std::vector<uint8_t> previous = GapsFromCoords(*l.rb);
        CheckRunsMatchCoords(*l.rb);
        int moved = 0;
        for (size_t i = 1; i < steps.size(); ++i) {
            INFO("step " << i);
            l.pb->SetLayerSettings(1, steps[i], true);
            std::vector<uint8_t> now = GapsFromCoords(*l.rb);
            moved += now != previous;
            CheckRunsMatchCoords(*l.rb);
            previous = now;
        }
        // the gaps really moved, so a list kept from an earlier step would
        // not match (the sub-buffer step alone changes the buffer size)
        REQUIRE(moved >= 2);
    }
}

TEST_CASE("Uncovered pixel runs follow a moving variable sub buffer", "[render2][canvas][canvasfill][subbuffer]") {
    Show show(ModelsOnly());
    REQUIRE(show.result.loaded);
    Layered l = Make(show, "C", Settings({ { "CUSTOM_SubBuffer", "0x0x" + Ramp("SubBuffer", 1, 200, 25, 100) + "x100" } }));
    REQUIRE(l.pb->IsVariableSubBuffer(1));
    l.rb->SetEffectDuration(0, 1000);
    std::set<int> widths;
    for (int frame = 0; frame <= 20; ++frame) {
        INFO("frame " << frame);
        l.pb->PrepareVariableSubBuffer(frame, 1);
        widths.insert(l.rb->BufferWi);
        CheckRunsMatchCoords(*l.rb);
    }
    REQUIRE(widths.size() >= 2);
}

TEST_CASE("A copy of a render buffer lists every pixel as uncovered", "[render2][canvas][canvasfill]") {
    Show show(ModelsOnly());
    REQUIRE(show.result.loaded);
    Layered l = Make(show, "M", {});
    REQUIRE(l.rb->GetUncoveredPixelRuns().empty());
    RenderBuffer copy(*l.rb);
    CHECK(GapCount(copy) == copy.GetPixelCount());
    CHECK(GapCount(copy) == (size_t)(20 * 10));
}

TEST_CASE("The uncovered pixel list counts toward the buffer's memory", "[render2][canvas][canvasfill]") {
    Show show(ModelsOnly());
    REQUIRE(show.result.loaded);
    Layered l = Make(show, "C", {});
    const uint64_t before = l.rb->GetApproxMemoryBytes();
    REQUIRE(!l.rb->GetUncoveredPixelRuns().empty());
    CHECK(l.rb->GetApproxMemoryBytes() >= before + l.rb->GetUncoveredPixelRuns().size() * sizeof(RenderBuffer::PixelRun));
}

namespace {

const xlColor kSentinel(0xA5, 0xA5, 0xA5, 0xA5);

// Every channel under 0x80, so no source pixel can look like the sentinel.
xlColor Pattern(int x, int y) {
    return xlColor((uint8_t)((x * 7 + y) & 0x7F), (uint8_t)((y * 13 + 5) & 0x7F), (uint8_t)((x * y + 3) & 0x7F), 255);
}

struct PreloadOptions {
    SettingsMap canvas;
    bool sentinel = false;
    bool sourceLayer = true;
    bool blendLayer = false;
};

// Runs a canvas pre-load of layer 1 the way ProduceFrame does - CalcOutput
// writes the covered pixels, FillCanvasGaps the rest - after either clearing
// the layer or filling it with a sentinel. Returns the layer's pixels.
std::vector<xlColor> Preload(Show& show, const std::string& model, const PreloadOptions& o, uint64_t* gpuBlends = nullptr) {
    Layered l = Make(show, model, o.canvas);
    PixelBufferClass& pb = *l.pb;
    RenderBuffer& src = pb.BufferForLayer(2, -1);
    for (int y = 0; y < src.BufferHt; ++y) {
        for (int x = 0; x < src.BufferWi; ++x) {
            src.SetPixel(x, y, Pattern(x, y));
        }
    }
    RenderBuffer& rb = *l.rb;
    if (o.sentinel) {
        std::fill(rb.GetPixels(), rb.GetPixels() + rb.GetPixelCount(), kSentinel);
    } else {
        pb.Clear(1);
    }
    std::vector<bool> vl(4, false);
    vl[2] = o.sourceLayer;
    if (o.blendLayer) {
        std::vector<uint8_t> data(show.ctx->_seqData.NumChannels());
        for (size_t i = 0; i < data.size(); ++i) data[i] = (uint8_t)(i * 29 + 11);
        pb.SetColors(3, data.data(), (unsigned)data.size());
        vl[3] = true;
    }
    const uint64_t blends = GPURenderUtils::stats.blend.load();
    pb.CalcOutput(0, vl, 1, true);
    if (gpuBlends != nullptr) *gpuBlends = GPURenderUtils::stats.blend.load() - blends;
    pb.FillCanvasGaps(1, vl, 0);
    return std::vector<xlColor>(rb.GetPixels(), rb.GetPixels() + rb.GetPixelCount());
}

void CheckPreloadOverwritesEveryPixel(Show& show, const std::string& model, PreloadOptions o, bool expectGpu = false) {
    REQUIRE(Make(show, model, o.canvas).pb->CanvasPreloadWritesWholeLayer(1));
    o.sentinel = false;
    uint64_t gpuA = 0, gpuB = 0;
    std::vector<xlColor> cleared = Preload(show, model, o, &gpuA);
    o.sentinel = true;
    std::vector<xlColor> dirty = Preload(show, model, o, &gpuB);
    if (expectGpu) {
        INFO("the GPU blend did not run");
        CHECK(gpuA > 0);
        CHECK(gpuB > 0);
    }
    REQUIRE(cleared.size() == dirty.size());
    REQUIRE(!cleared.empty());
    int survivor = -1;
    int differs = -1;
    // xlColor's == ignores alpha; these compare all four bytes
    for (size_t i = 0; i < dirty.size(); ++i) {
        if (survivor < 0 && std::memcmp(&dirty[i], &kSentinel, sizeof(xlColor)) == 0) survivor = (int)i;
        if (differs < 0 && std::memcmp(&dirty[i], &cleared[i], sizeof(xlColor)) != 0) differs = (int)i;
    }
    CHECK(survivor == -1);
    CHECK(differs == -1);
}

} // namespace

TEST_CASE("A canvas pre-load writes every pixel of its layer", "[render2][canvas][canvasfill]") {
    Show show(ModelsOnly());
    REQUIRE(show.result.loaded);
    const SettingsMap canvas = Settings({ { "CHECKBOX_Canvas", "1" } });
    struct Case {
        const char* model;
        SettingsMap settings;
    };
    std::vector<Case> cases = {
        { "M", canvas },
        { "C", canvas },
        { "P", canvas },
        { "C", Settings({ { "CHECKBOX_Canvas", "1" }, { "CUSTOM_SubBuffer", "20x20x70x70" } }) },
        { "P", Settings({ { "CHECKBOX_Canvas", "1" }, { "CHOICE_BufferTransform", "Rotate CC 90" } }) },
        { "G", Settings({ { "CHECKBOX_Canvas", "1" }, { "CHOICE_BufferStyle", "Per Preview" } }) },
    };
    for (auto& c : cases) {
        INFO(c.model << " " << c.settings.Get("CHOICE_BufferStyle", "") << c.settings.Get("CHOICE_BufferTransform", "") << c.settings.Get("CUSTOM_SubBuffer", ""));
        PreloadOptions o;
        o.canvas = c.settings;
        {
            INFO("from the layer below");
            CheckPreloadOverwritesEveryPixel(show, c.model, o);
        }
        {
            INFO("with nothing below");
            o.sourceLayer = false;
            CheckPreloadOverwritesEveryPixel(show, c.model, o);
            o.sourceLayer = true;
        }
        {
            INFO("with the model blend layer");
            o.blendLayer = true;
            CheckPreloadOverwritesEveryPixel(show, c.model, o);
        }
    }
}

TEST_CASE("A canvas pre-load does not replace the clear of a DMX or Per Model layer", "[render2][canvas][canvasfill][dmx][group]") {
    Show show(ModelsOnly());
    REQUIRE(show.result.loaded);
    const SettingsMap canvas = Settings({ { "CHECKBOX_Canvas", "1" } });

    Layered dmx = Make(show, "FL", canvas);
    REQUIRE(dmx.rb->IsDmxBuffer());
    CHECK_FALSE(dmx.pb->CanvasPreloadWritesWholeLayer(1));

    ModelGroup* g = dynamic_cast<ModelGroup*>(show.ctx->GetModel("G"));
    REQUIRE(g != nullptr);
    Layered group = Make(show, "G", canvas);
    CHECK(group.pb->CanvasPreloadWritesWholeLayer(1));
    group.pb->InitPerModelBuffers(*g, 1, show.ctx->_seqData.FrameTime());
    group.pb->SetLayerSettings(1, Settings({ { "CHECKBOX_Canvas", "1" }, { "CHOICE_BufferStyle", "Per Model Default" } }), true);
    REQUIRE(group.pb->BufferCountForLayer(1) > 0);
    CHECK_FALSE(group.pb->CanvasPreloadWritesWholeLayer(1));
    // back to a plain buffer, the pre-load covers the layer again
    group.pb->SetLayerSettings(1, canvas, true);
    CHECK(group.pb->CanvasPreloadWritesWholeLayer(1));
}

TEST_CASE("Canvas on a DMX fixture keeps the layer below", "[render2][canvas][dmx]") {
    auto render = [](bool canvas) {
        ShowSpec s;
        s.models = "<model name=\"FL\" DisplayAs=\"DmxFloodlight\" StartChannel=\"1\" StringType=\"Single Color White\" DmxChannelCount=\"4\" "
                   "DmxRedChannel=\"1\" DmxGreenChannel=\"2\" DmxBlueChannel=\"3\"/>";
        s.modelElements = { "FL" };
        if (canvas) {
            s.effects.push_back(Eff("FL", 0, "Off", 0, 1000, Pal("#000000"), "E_CHOICE_Off_Style=Transparent,T_CHECKBOX_Canvas=1"));
        }
        s.effects.push_back(Eff("FL", canvas ? 1 : 0, "On", 0, 1000, Pal("#00FF00")));
        Rendered r = Render(s);
        REQUIRE(r.rendered);
        return r;
    };
    Rendered plain = render(false);
    REQUIRE(plain.at(5, 1) == 255);
    // the layer below is part of the canvas, so only the pre-load carries it
    // to the output
    Rendered canvas = render(true);
    CHECK(canvas.data[5] == plain.data[5]);
}

TEST_CASE("Canvas on a lower layer feeds the blend above it", "[render2][canvas]") {
    ShowSpec s;
    s.models = Checker("M", 1, 4, 3);
    s.effects.push_back(Eff("M", 0, "On", 0, 1000, Pal("#0000FF"), "T_CHOICE_LayerMethod=Additive"));
    s.effects.push_back(Eff("M", 1, "Off", 0, 1000, Pal("#000000"), "E_CHOICE_Off_Style=Transparent,T_CHECKBOX_Canvas=1"));
    s.effects.push_back(Eff("M", 2, "On", 0, 1000, Pal("#FF0000")));
    Rendered r = Render(s);
    REQUIRE(r.rendered);
    for (unsigned n = 0; n < 6; ++n) {
        INFO("node " << n);
        CHECK(r.rgb(5, n) == Rgb{ 255, 0, 255 });
    }
}

TEST_CASE("A canvas pre-load of layer 0 leaves the blended colours in the nodes", "[render2][canvas][canvasfill]") {
    Show show(ModelsOnly());
    REQUIRE(show.result.loaded);
    Model* m = show.ctx->GetModel("C");
    REQUIRE(m != nullptr);
    PixelBufferClass pb(show.ctx.get());
    pb.InitBuffer(*m, 2, show.ctx->_seqData.FrameTime());
    RenderBuffer& src = pb.BufferForLayer(1, -1);
    for (int y = 0; y < src.BufferHt; ++y) {
        for (int x = 0; x < src.BufferWi; ++x) {
            src.SetPixel(x, y, Pattern(x, y));
        }
    }
    std::vector<bool> vl(3, false);
    vl[1] = true;
    pb.CalcOutput(0, vl, 0, true);
    RenderBuffer& rb = pb.BufferForLayer(0, -1);
    const auto& nodes = rb.GetNodes();
    REQUIRE(nodes.size() == (size_t)Nodes(10, 10, true));
    for (size_t i = 0; i < nodes.size(); ++i) {
        const auto& coord = nodes[i]->Coords[0];
        const xlColor& px = rb.GetPixel(coord.bufX, coord.bufY);
        const xlColor nc = pb.GetNodeColor(i);
        INFO("node " << i);
        CHECK(Rgb{ nc.red, nc.green, nc.blue } == Rgb{ px.red, px.green, px.blue });
        CHECK(Rgb{ px.red, px.green, px.blue } == Rgb{ Pattern(coord.bufX, coord.bufY).red, Pattern(coord.bufX, coord.bufY).green, Pattern(coord.bufX, coord.bufY).blue });
    }
}

TEST_CASE("A canvas pre-load of a lower layer writes its pixels but not its nodes", "[render2][canvas][canvasfill]") {
    Show show(ModelsOnly());
    REQUIRE(show.result.loaded);
    Layered l = Make(show, "C", Settings({ { "CHECKBOX_Canvas", "1" } }));
    PixelBufferClass& pb = *l.pb;
    RenderBuffer& src = pb.BufferForLayer(2, -1);
    for (int y = 0; y < src.BufferHt; ++y) {
        for (int x = 0; x < src.BufferWi; ++x) {
            src.SetPixel(x, y, Pattern(x, y));
        }
    }
    const xlColor marker(1, 2, 3);
    const auto& nodes = l.rb->GetNodes();
    REQUIRE(!nodes.empty());
    for (const auto& n : nodes) {
        n->SetColor(marker);
    }
    std::vector<bool> vl(4, false);
    vl[2] = true;
    pb.CalcOutput(0, vl, 1, true);
    for (size_t i = 0; i < nodes.size(); ++i) {
        INFO("node " << i);
        const auto& coord = nodes[i]->Coords[0];
        const xlColor& px = l.rb->GetPixel(coord.bufX, coord.bufY);
        const xlColor want = Pattern(coord.bufX, coord.bufY);
        CHECK(Rgb{ px.red, px.green, px.blue } == Rgb{ want.red, want.green, want.blue });
        // Only layer 0 and the model-blend layer carry node colours (see
        // RenderBuffer::Nodes), so the pre-load leaves these alone.
        xlColor nc;
        nodes[i]->GetColor(nc);
        CHECK(Rgb{ nc.red, nc.green, nc.blue } == Rgb{ 1, 2, 3 });
    }
}

TEST_CASE("GPU canvas pre-load writes every pixel of its layer", "[gpu][canvas]") {
    if (!GPURenderUtils::IsEnabled()) SKIP("no GPU compute: " << GPURenderUtils::Status());
    struct KeepPreference {
        bool saved = GPURenderUtils::IsPreferenceEnabled();
        ~KeepPreference() { GPURenderUtils::SetEnabled(saved); }
    } keep;
    GPURenderUtils::SetEnabled(true);
    // over both backends' node thresholds for a GPU blend
    ShowSpec s;
    s.models = Matrix("M", 1, 100, 100) + Checker("C", 30001, 130, 130) + Pairs("P", 60001, 420, 60);
    s.modelElements = { "M" };
    Show show(s);
    REQUIRE(show.result.loaded);
    const SettingsMap canvas = Settings({ { "CHECKBOX_Canvas", "1" } });
    for (const char* model : { "M", "C", "P" }) {
        INFO(model);
        PreloadOptions o;
        o.canvas = canvas;
        CheckPreloadOverwritesEveryPixel(show, model, o, true);
        o.blendLayer = true;
        CheckPreloadOverwritesEveryPixel(show, model, o, true);
    }
}
