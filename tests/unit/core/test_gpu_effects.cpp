// The GPU effects and pipeline stages (Metal and Vulkan) against the CPU render
// of the same show. Skips without a GPU compute backend; see test_gpu_common.h.

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "test_gpu_common.h"

using namespace gpuhelp;

namespace {

struct GpuEffect {
    const char* name;
    // Settings that select the variant with a GPU kernel (the defaults of
    // several of these take the CPU path).
    const char* settings;
    // Kaleidoscope and Warp transform the layer below them.
    bool canvas;
    Budget budget = {};
};

const std::vector<GpuEffect>& GpuEffects() {
    static const std::vector<GpuEffect> v = {
        { "Bars", "E_CHOICE_Bars_Direction=up", false },
        { "Butterfly", "", false },
        { "Candle", "E_CHECKBOX_PerNode=1", false },
        { "Circles", "", false },
        { "Color Wash", "", false },
        { "Fan", "", false },
        { "Fill", "", false },
        { "Fire", "E_CHOICE_Fire_Style=New Render Method", false },
        { "Galaxy", "", false },
        { "Garlands", "", false },
        // Samples the folded source position; a handful of pixels on the fold
        // edges land on the neighbouring source pixel.
        { "Kaleidoscope", "E_CHOICE_Kaleidoscope_Type=6-Fold", true, { 0.003, 255 } },
        { "Life", "", false },
        { "Meteors", "", false },
        { "Pinwheel", "E_CHOICE_Pinwheel_Style=New Render Method", false },
        { "Plasma", "", false },
        { "Shimmer", "", false },
        { "Shockwave", "", false },
        // A few pixels on the spiral edges round the other way.
        { "Spirals", "", false, { 0.0002, 255 } },
        { "Tree", "", false },
        { "Twinkle", "", false },
        // The ripple displacement goes through GPU sin(); ~2% of pixels sample
        // a neighbour.
        { "Warp", "E_CHOICE_Warp_Type=ripple", true, { 0.04, 255 } },
        { "Wave", "", false },
    };
    return v;
}

std::vector<EffectSpec> EffectOnly(const GpuEffect& e) {
    std::string settings = e.settings;
    if (!e.canvas) {
        return { Eff("M", 0, e.name, 0, 500, Pal("#FF0000", "#00FF00"), settings) };
    }
    if (!settings.empty()) settings += ",";
    settings += "T_CHECKBOX_Canvas=1";
    return { Eff("M", 0, e.name, 0, 500, Pal("#FF0000", "#00FF00"), settings),
             Eff("M", 1, "Bars", 0, 500, Pal("#FF0000", "#0000FF"), "E_CHOICE_Bars_Direction=Left") };
}

// XL_TEST_GPU_HASH=1 prints a hash of each GPU render, for checking that a
// backend refactor leaves the GPU output unchanged.
void MaybePrintHash(const char* name, const Rendered& r) {
    if (getenv("XL_TEST_GPU_HASH") == nullptr) return;
    uint64_t h = 1469598103934665603ull;
    for (const auto& f : r.data) {
        for (uint8_t v : f) h = (h ^ v) * 1099511628211ull;
    }
    printf("GPUHASH %s %016llx\n", name, (unsigned long long)h);
}

} // namespace

TEST_CASE("GPU effects match their CPU render", "[gpu][effects]") {
    XL_REQUIRE_GPU();
    for (const auto& e : GpuEffects()) {
        INFO(e.name);
        Pair p = RenderBoth(MatrixShow(EffectOnly(e)), [] { return GPURenderUtils::stats.effect.load(); });
        MaybePrintHash(e.name, p.gpu);
        CheckWithin(p, e.budget);
    }
}

TEST_CASE("GPU pipeline stages match their CPU render", "[gpu][stages]") {
    XL_REQUIRE_GPU();
    auto& st = GPURenderUtils::stats;
    const std::string bars = "E_CHOICE_Bars_Direction=Left";
    struct Stage {
        const char* name;
        std::atomic<uint64_t>* counter;
        std::vector<EffectSpec> effects;
        Budget budget = {};
    };
    // The GPU blur is a separable tent, faster than the CPU's three box passes
    // and kept on purpose; its budget pins today's difference so a broken
    // kernel still fails.
    std::vector<Stage> stages = {
        { "blur", &st.blur, { Eff("M", 0, "Bars", 0, 500, Pal("#FF0000", "#0000FF"), bars + ",B_SLIDER_Blur=8") }, { 0.25, 16 } },
        { "box blur", &st.boxBlur, { Eff("M", 0, "Bars", 0, 500, Pal("#FF0000", "#0000FF"), bars + ",B_SLIDER_Blur=2") } },
        { "blend", &st.blend, { Eff("M", 0, "Bars", 0, 500, Pal("#FF0000", "#0000FF"), bars + ",T_CHOICE_LayerMethod=Additive"),
                                Eff("M", 1, "Fill", 0, 500, Pal("#00FF00")) } },
        { "normalized additive", &st.blend, { Eff("M", 0, "On", 0, 500, Pal("#FF0000"), "T_CHOICE_LayerMethod=Additive (Normalized)"),
                                              Eff("M", 1, "On", 0, 500, Pal("#FFFF01")) }, { 0.0, 0 } },
        { "transition", &st.transition, { Eff("M", 0, "Bars", 0, 500, Pal("#FF0000", "#0000FF"),
                                              bars + ",T_CHOICE_In_Transition_Type=Wipe,T_TEXTCTRL_Fadein=0.4,T_CHOICE_LayerMethod=Normal") }, { 0.002, 255 } },
    };
    for (auto& s : stages) {
        INFO(s.name);
        std::atomic<uint64_t>* counter = s.counter;
        Pair p = RenderBoth(MatrixShow(s.effects), [counter] { return counter->load(); });
        MaybePrintHash(s.name, p.gpu);
        CheckWithin(p, s.budget);
    }
}

// An Average layer fading out over a lit layer: the GPU blend must ease into the
// layer below like the CPU one, with no full-brightness flash on the last frame
// (fade factor 0).
TEST_CASE("GPU Average blend fade-out matches the CPU and has no last-frame flash", "[gpu][stages]") {
    XL_REQUIRE_GPU();
    ShowSpec s = MatrixShow({ Eff("M", 0, "On", 0, 500, Pal("#404040"), "T_CHOICE_LayerMethod=Average,T_TEXTCTRL_Fadeout=0.2"),
                              Eff("M", 1, "On", 0, 500, Pal("#FF0000")) });
    auto& st = GPURenderUtils::stats;
    Pair p = RenderBoth(s, [&st] { return st.blend.load(); });
    CheckWithin(p, {});
    // 0.2 s at 50 ms frames: frames 6-9, the factor is 0 on frame 9
    std::vector<int> path;
    for (unsigned f = 5; f <= 9; ++f) path.push_back(p.gpu.rgb(f, 0).r);
    for (size_t i = 1; i < path.size(); ++i) {
        INFO("frame " << (5 + i) << ": red " << path[i - 1] << " -> " << path[i]);
        CHECK(path[i] >= path[i - 1]);
        CHECK(path[i] - path[i - 1] <= 40);
    }
}

// Weights 0.375, 0.25, 0.125 are exact, so the GPU must round to the same bytes
// as the CPU: red 255 + (65 - 255) * w = 183.75, 207.5, 231.25.
TEST_CASE("GPU Average blend fade rounds the mix to the nearest level", "[gpu][stages]") {
    XL_REQUIRE_GPU();
    ShowSpec s = MatrixShow({ Eff("M", 0, "On", 0, 500, Pal("#414141"), "T_CHOICE_LayerMethod=Average,T_TEXTCTRL_Fadeout=0.2"),
                              Eff("M", 1, "On", 0, 500, Pal("#FF0000")) });
    auto& st = GPURenderUtils::stats;
    Pair p = RenderBoth(s, [&st] { return st.blend.load(); });
    REQUIRE(p.gpu.rendered);
    CHECK(p.gpu.rgb(6, 0) == Rendered::Rgb{ 184, 24, 24 });
    CHECK(p.gpu.rgb(7, 0) == Rendered::Rgb{ 208, 16, 16 });
    CHECK(p.gpu.rgb(8, 0) == Rendered::Rgb{ 231, 8, 8 });
}

// Each style and colour mode of the two effects with more than one GPU kernel.
TEST_CASE("GPU Butterfly and Plasma variants match their CPU render", "[gpu][effects]") {
    XL_REQUIRE_GPU();
    std::vector<std::pair<std::string, std::string>> variants;
    for (int style = 1; style <= 10; ++style) {
        for (const char* colors : { "Rainbow", "Palette" }) {
            variants.push_back({ "Butterfly", "E_SLIDER_Butterfly_Style=" + std::to_string(style) + ",E_CHOICE_Butterfly_Colors=" + colors });
        }
    }
    variants.push_back({ "Butterfly", "E_SLIDER_Butterfly_Style=1,E_SLIDER_Butterfly_Chunks=4,E_SLIDER_Butterfly_Skip=3" });
    for (const char* color : { "Normal", "Preset Colors 1", "Preset Colors 2", "Preset Colors 3", "Preset Colors 4" }) {
        variants.push_back({ "Plasma", std::string("E_CHOICE_Plasma_Color=") + color + ",E_SLIDER_Plasma_Style=3,E_SLIDER_Plasma_Line_Density=2" });
    }
    for (const auto& [name, settings] : variants) {
        INFO(name << " " << settings);
        Pair p = RenderBoth(MatrixShow({ Eff("M", 0, name, 0, 500, Pal("#FF0000", "#00FF00", "C_BUTTON_Palette3=#0000FF,C_CHECKBOX_Palette3=1"), settings) }),
                            [] { return GPURenderUtils::stats.effect.load(); });
        Budget budget = {};
        bool wraps = settings.find("Style=4,") != std::string::npos && settings.find("Palette") != std::string::npos;
        bool chunks = settings.find("Chunks") != std::string::npos;
        if (wraps || chunks) {
            // Both jump a whole step where CPU and GPU sin() differ by an ulp at a
            // threshold (seen on a paravirtual Metal device, one or two pixels each):
            // style 4 wraps the hue with h - floor(h) and the palette blend is not
            // circular, so a pixel takes the last colour on one and the first on the
            // other; with chunks, a pixel on a chunk edge is drawn on one and skipped
            // on the other.
            budget.seams = 6;
        }
        CheckWithin(p, budget);
    }
}

// Every per-layer adjust pass of the GPU layer blend: HSV, sparkles,
// brightness and contrast, brightness level, and an Average mix with its fade
// (the non-alpha fade has its own case below).  The blend keeps its scratch and
// accumulator in device memory and reads the result back, so a missing copy or
// barrier shows here as a difference from the CPU blend.
TEST_CASE("GPU layer blend adjust passes match the CPU blend", "[gpu][stages]") {
    XL_REQUIRE_GPU();
    auto& st = GPURenderUtils::stats;
    ShowSpec s = MatrixShow({
        Eff("M", 0, "Bars", 0, 500, Pal("#FF0000", "#0000FF", "C_SLIDER_Color_HueAdjust=20,C_SLIDER_Brightness=80,C_SLIDER_Contrast=20,C_SLIDER_SparkleFrequency=60"),
            "E_CHOICE_Bars_Direction=Left,T_CHOICE_LayerMethod=Normal,T_TEXTCTRL_Fadein=0.2"),
        Eff("M", 1, "Fill", 0, 500, Pal("#00FF00", "", "C_CHECKBOXBRIGHTNESSLEVEL=1"),
            "E_SLIDER_Fill_Position=60,T_CHOICE_LayerMethod=Average,T_TEXTCTRL_Fadeout=0.2"),
        Eff("M", 2, "Bars", 0, 500, Pal("#FFFF00", "#00FFFF", "C_SLIDER_Color_SaturationAdjust=-30,C_SLIDER_Color_ValueAdjust=-10"),
            "E_CHOICE_Bars_Direction=up"),
    });
    Pair p = RenderBoth(s, [&st] { return st.blend.load(); });
    MaybePrintHash("blend-adjust", p.gpu);
    CheckWithin(p, {});
}

// The non-alpha fade pass runs only for a fading upper layer whose mix ignores
// alpha: Normal handles alpha itself and Average folds the fade into its
// weight.  The kernel fades in float HSV where the CPU uses double, so about 1%
// of the channels land one level apart, which the budget allows; a missing copy
// or barrier would differ by far more than one level.
TEST_CASE("GPU layer blend non-alpha fade matches the CPU blend", "[gpu][stages]") {
    XL_REQUIRE_GPU();
    auto& st = GPURenderUtils::stats;
    ShowSpec s = MatrixShow({
        Eff("M", 0, "Bars", 0, 500, Pal("#FF0000", "#0000FF"),
            "E_CHOICE_Bars_Direction=Left,T_CHOICE_LayerMethod=Additive,T_TEXTCTRL_Fadein=0.2"),
        Eff("M", 1, "Fill", 0, 500, Pal("#00FF00"), "E_SLIDER_Fill_Position=60"),
    });
    Pair p = RenderBoth(s, [&st] { return st.blend.load(); });
    MaybePrintHash("blend-nonalphafade", p.gpu);
    CheckWithin(p, { .fraction = 0.02, .maxDelta = 1 });
}

// A canvas layer preloads the blend of the layers below it into its own pixels
// (the saveToPixels blend, ending in PutColors).  On frames where the layer
// below has no effect the canvas blend has no valid input layers and publishes
// the accumulator as it stands: zero on the first blend, which the GPU has to
// write into a new device-local accumulator itself.
TEST_CASE("GPU canvas blend with and without layers below matches the CPU blend", "[gpu][stages]") {
    XL_REQUIRE_GPU();
    auto& st = GPURenderUtils::stats;
    ShowSpec s = MatrixShow({
        Eff("M", 0, "Fill", 0, 500, Pal("#FFFFFF"), "E_SLIDER_Fill_Position=50,T_CHECKBOX_Canvas=1"),
        Eff("M", 1, "Bars", 250, 500, Pal("#FF0000", "#0000FF"), "E_CHOICE_Bars_Direction=Left"),
    });
    Pair p = RenderBoth(s, [&st] { return st.blend.load(); });
    MaybePrintHash("blend-canvas", p.gpu);
    CheckWithin(p, {});
    // Again on the GPU: the new accumulator now tends to land on memory the
    // first render's blends left non-zero, so an accumulator that was never
    // zeroed shows on the first frame.
    GpuPreference keep;
    GPURenderUtils::SetEnabled(true);
    uint64_t before = st.blend.load();
    Pair again{ p.cpu, Render(s) };
    {
        INFO("the GPU blend did not run on the second render");
        CHECK(st.blend.load() > before);
    }
    CheckWithin(again, {});
}

// The GPU reads a device copy of each layer's node -> pixel index table (and of
// the save layer's pixel owner table), uploaded when the table is rebuilt.
// Switching the buffer transform or sub-buffer between effects on a layer
// rebuilds the tables in place, at the same size, between two blends; an upload
// that went missing would blend with the previous effect's mapping.  The layout
// changes every frame, in no fixed period, so that a frame-parallel clone slot
// rendering several frames (in any order) also crosses a switch.
TEST_CASE("GPU blend follows index tables rebuilt between blends", "[gpu][stages]") {
    XL_REQUIRE_GPU();
    auto& st = GPURenderUtils::stats;
    const std::vector<std::string> layouts = { "", "B_CHOICE_BufferTransform=Rotate CC 90", "B_CUSTOM_SubBuffer=0x0x50x100", "B_CHOICE_BufferTransform=Flip Horizontal" };
    constexpr int kFrames = 40;
    constexpr int kFrameMs = 50;
    for (bool canvas : { false, true }) {
        INFO((canvas ? "canvas" : "blend"));
        std::vector<EffectSpec> effects;
        for (int i = 0; i < kFrames; ++i) {
            std::string settings = canvas ? "E_SLIDER_Fill_Position=50,T_CHECKBOX_Canvas=1" : "E_CHOICE_Bars_Direction=Left,T_CHOICE_LayerMethod=Additive";
            const std::string& layout = layouts[(i * i + i / 4) % layouts.size()];
            if (!layout.empty()) settings += "," + layout;
            effects.push_back(Eff("M", 0, canvas ? "Fill" : "Bars", i * kFrameMs, (i + 1) * kFrameMs,
                                  canvas ? Pal("#FFFFFF") : Pal("#FF0000", "#0000FF"), settings));
        }
        effects.push_back(Eff("M", 1, canvas ? "Bars" : "Fill", 0, kFrames * kFrameMs, canvas ? Pal("#FF0000", "#0000FF") : Pal("#00FF00"),
                              canvas ? "E_CHOICE_Bars_Direction=Left" : "E_SLIDER_Fill_Position=50"));
        ShowSpec s = MatrixShow(effects);
        s.durationMs = kFrames * kFrameMs;
        Pair p = RenderBoth(s, [&st] { return st.blend.load(); });
        MaybePrintHash(canvas ? "blend-retable-canvas" : "blend-retable", p.gpu);
        CheckWithin(p, {});
    }
}
