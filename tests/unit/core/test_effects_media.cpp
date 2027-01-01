#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <functional>
#include <list>
#include <map>
#include <set>
#include <tuple>
#include <memory>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

#include <pugixml.hpp>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "effects/DMXEffect.h"
#include "effects/EffectManager.h"
#include "effects/GlediatorEffect.h"
#include "effects/MovingHeadEffect.h"
#include "effects/MovingHeadSongGenerator.h"
#include "effects/PicturesEffect.h"
#include "effects/RenderableEffect.h"
#include "effects/ServoEffect.h"
#include "effects/VideoEffect.h"
#include "media/FFmpegVideoReader.h"
#include "media/MediaCompatibility.h"
#include "media/VideoDecodeSizeRegistry.h"
#include "media/VideoReader.h"
#include "media/VideoReaderImpl.h"
#include "utils/Base64.h"
#include "models/DMX/DmxMotor.h"
#include "models/DMX/DmxMovingHead.h"
#include "models/DMX/DmxMovingHeadAdv.h"
#include "models/DMX/DmxShutterAbility.h"
#include "models/DMX/DmxServo.h"
#include "models/DMX/DmxServo3D.h"
#include "models/DMX/DmxSkull.h"
#include "models/DMX/Servo.h"
#include "models/Model.h"
#include "models/ModelManager.h"
#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "render/HeadlessRenderContext.h"
#include "render/RenderBuffer.h"
#include "render/ValueCurve.h"
#include "support/TempDir.h"
#include "utils/FileUtils.h"
#include "utils/UtilClasses.h"
#include "utils/xlImage.h"

namespace {

using Pixels = std::vector<xlColor>;

struct Frames {
    int w = 0;
    int h = 0;
    std::vector<Pixels> f;

    const xlColor& at(size_t frame, int x, int y) const { return f[frame][(size_t)y * w + x]; }
    int lit(size_t frame) const {
        int n = 0;
        for (const auto& c : f[frame]) {
            if (c.red || c.green || c.blue) ++n;
        }
        return n;
    }
    double centroidX(size_t frame) const {
        double sx = 0;
        int n = 0;
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const auto& c = at(frame, x, y);
                if (c.red || c.green || c.blue) {
                    sx += x;
                    ++n;
                }
            }
        }
        return n ? sx / n : -1;
    }
    double centroidY(size_t frame) const {
        double sy = 0;
        int n = 0;
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const auto& c = at(frame, x, y);
                if (c.red || c.green || c.blue) {
                    sy += y;
                    ++n;
                }
            }
        }
        return n ? sy / n : -1;
    }
    // DMX buffers are one row of channels; channel is 1-based.
    int ch(size_t frame, int channel) const { return f[frame][channel - 1].red; }
};

bool Rgb(const xlColor& c, int r, int g, int b) { return c.red == r && c.green == g && c.blue == b; }

std::vector<int> Range(int from, int to) {
    std::vector<int> r;
    for (int i = from; i <= to; ++i) r.push_back(i);
    return r;
}

void EnsureLoggers() {
    for (const char* n : { "render", "job", "work", "curl", "opengl" }) {
        if (!spdlog::get(n)) {
            spdlog::register_logger(std::make_shared<spdlog::logger>(n, std::make_shared<spdlog::sinks::null_sink_mt>()));
        }
    }
}

struct FixFileReset {
    ~FixFileReset() {
        FileUtils::SetFixFileShowDir("");
        FileUtils::SetFixFileDirectories({});
        FileUtils::ClearNonExistentFiles();
    }
};

std::string Dmx(const std::string& name, const std::string& type, const std::string& attrs, const std::string& children = "") {
    return "<model name=\"" + name + "\" DisplayAs=\"" + type + "\" StartChannel=\"1\" StringType=\"Single Color White\" " + attrs + ">" + children + "</model>";
}

std::string Line(const std::string& name, int nodes, const std::string& type = "RGB Nodes") {
    return "<model name=\"" + name + "\" DisplayAs=\"Single Line\" StartChannel=\"1\" NumStrings=\"1\" NodesPerString=\"" + std::to_string(nodes) + "\" StringType=\"" + type + "\"/>";
}

// One model in a windowless show. The buffer is driven directly (Clear, SetState, Render)
// the way RenderEngine drives it, with no layering or GPU work.
struct Fx {
    FixFileReset reset;
    HeadlessRenderContext ctx;
    Model* model = nullptr;
    Element* element = nullptr;
    EffectLayer* layer = nullptr;

    // `others` are added first (e.g. the members of a group passed as modelXml).
    explicit Fx(const std::string& modelXml, const std::vector<std::string>& others = {}) {
        EnsureLoggers();
        for (const auto& x : others) {
            pugi::xml_document od;
            REQUIRE(od.load_string(x.c_str()));
            REQUIRE(ctx.AllModels.createAndAddModel(od.first_child(), 100, 100) != nullptr);
        }
        pugi::xml_document doc;
        REQUIRE(doc.load_string(modelXml.c_str()));
        model = ctx.AllModels.createAndAddModel(doc.first_child(), 100, 100);
        REQUIRE(model != nullptr);
        ctx.AllModels.RecalcStartChannels();
        element = ctx._sequenceElements.AddElement(model->GetName(), "model", true, false, true, false, false);
        layer = element->AddEffectLayer();
    }

    Effect* Add(const std::string& name, const std::string& settings, const std::map<std::string, std::string>& extra = {},
                int startMs = 0, int endMs = 1000, const std::string& palette = "") {
        Effect* e = layer->AddEffect(0, name, settings, palette, startMs, endMs, 0, false);
        REQUIRE(e != nullptr);
        for (const auto& [k, v] : extra) {
            e->GetSettings()[k] = v;
        }
        return e;
    }

    RenderableEffect* Get(const std::string& name) {
        RenderableEffect* fx = ctx.effectManager.GetEffect(name);
        REQUIRE(fx != nullptr);
        return fx;
    }

    Frames Run(Effect* e, int w, int h, const std::vector<int>& periods, const xlColor* prefill = nullptr, bool allowAlpha = false) {
        RenderableEffect* fx = Get(e->GetEffectName());
        RenderBuffer rb(&ctx, nullptr, model);
        rb.InitBuffer(h, w, "None");
        xlColorVector colors;
        xlColorCurveVector curves;
        e->CopyPalette(colors, curves);
        if (colors.empty()) {
            colors.push_back(xlWHITE);
            curves.push_back(ColorCurve());
        }
        rb.SetPalette(colors, curves);
        rb.SetFrameTimeInMs(50);
        rb.SetEffectDuration(e->GetStartTimeMS(), e->GetEndTimeMS());
        rb.SetAllowAlphaChannel(allowAlpha);

        SettingsMap settings;
        e->CopySettingsMap(settings, true);

        Frames out;
        out.w = w;
        out.h = h;
        bool first = true;
        for (int p : periods) {
            rb.Clear();
            if (prefill != nullptr) {
                std::fill(rb.GetPixels(), rb.GetPixels() + (size_t)w * h, *prefill);
            }
            rb.SetState(p, first);
            first = false;
            fx->Render(e, settings, rb);
            out.f.emplace_back(rb.GetPixels(), rb.GetPixels() + (size_t)w * h);
        }
        return out;
    }

    // DMX buffer: one row, one pixel per channel.
    Frames RunDmx(Effect* e, const std::vector<int>& periods) {
        return Run(e, (int)model->GetNodeCount(), 1, periods);
    }
};

// ---------------------------------------------------------------- image files

void WriteBytes(const std::string& path, const std::string& bytes) {
    std::ofstream(path, std::ios::binary).write(bytes.data(), (std::streamsize)bytes.size());
}

std::string WritePng(const TempDir& d, const std::string& name, const xlImage& img) {
    std::vector<uint8_t> png;
    REQUIRE(img.SaveAsPNG(png));
    WriteBytes(d.File(name), std::string(png.begin(), png.end()));
    return d.File(name);
}

// Four solid quadrants: top-left red, top-right green, bottom-left blue, bottom-right white.
xlImage Quadrants(int w, int h) {
    xlImage img(w, h);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            bool left = x < w / 2;
            bool top = y < h / 2;
            if (top && left) img.SetRGBA(x, y, 255, 0, 0, 255);
            else if (top) img.SetRGBA(x, y, 0, 255, 0, 255);
            else if (left) img.SetRGBA(x, y, 0, 0, 255, 255);
            else img.SetRGBA(x, y, 255, 255, 255, 255);
        }
    }
    return img;
}

xlImage Solid(int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    xlImage img(w, h);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            img.SetRGBA(x, y, r, g, b, a);
        }
    }
    return img;
}

void Put16(std::string& s, int v) {
    s += (char)(v & 0xFF);
    s += (char)((v >> 8) & 0xFF);
}

// Uncompressed-style GIF: a clear code before every literal keeps the code width at 3 bits.
std::string Gif(int w, int h, const std::vector<xlColor>& palette, const std::vector<std::vector<int>>& frames, int delayCs) {
    std::string g = "GIF89a";
    Put16(g, w);
    Put16(g, h);
    g += (char)0x81; // global colour table, 4 entries
    g += '\0';
    g += '\0';
    for (int i = 0; i < 4; ++i) {
        xlColor c = i < (int)palette.size() ? palette[i] : xlBLACK;
        g += (char)c.red;
        g += (char)c.green;
        g += (char)c.blue;
    }
    for (const auto& idx : frames) {
        g += std::string("\x21\xF9\x04\x00", 4);
        Put16(g, delayCs);
        g += std::string("\x00\x00", 2);
        g += '\x2C';
        Put16(g, 0);
        Put16(g, 0);
        Put16(g, w);
        Put16(g, h);
        g += '\0';
        g += '\x02';
        std::vector<int> codes;
        for (int v : idx) {
            codes.push_back(4);
            codes.push_back(v);
        }
        codes.push_back(5);
        std::string data;
        uint32_t acc = 0;
        int bits = 0;
        for (int c : codes) {
            acc |= (uint32_t)c << bits;
            bits += 3;
            while (bits >= 8) {
                data += (char)(acc & 0xFF);
                acc >>= 8;
                bits -= 8;
            }
        }
        if (bits > 0) data += (char)(acc & 0xFF);
        for (size_t p = 0; p < data.size(); p += 255) {
            size_t n = std::min<size_t>(255, data.size() - p);
            g += (char)n;
            g += data.substr(p, n);
        }
        g += '\0';
    }
    g += '\x3B';
    return g;
}

int CountColour(const Frames& fr, size_t frame, int r, int g, int b) {
    int n = 0;
    for (const auto& c : fr.f[frame]) {
        if (Rgb(c, r, g, b)) ++n;
    }
    return n;
}

bool AllColour(const Frames& fr, size_t frame, int r, int g, int b) {
    return CountColour(fr, frame, r, g, b) == fr.w * fr.h;
}

} // namespace

// ================================================================== Pictures

TEST_CASE("Pictures with no movement centres the image without scaling", "[effects][media]") {
    TempDir d;
    std::string png = WritePng(d, "q.png", Quadrants(4, 4));
    Fx f(Line("L", 64));
    Effect* e = f.Add("Pictures", "E_CHOICE_Pictures_Direction=none,E_CHOICE_Scaling=No Scaling", { { "E_TEXTCTRL_Pictures_Filename", png } });
    Frames fr = f.Run(e, 8, 8, { 0, 10 });
    for (size_t i = 0; i < fr.f.size(); ++i) {
        CHECK(fr.lit(i) == 16);
        // Image pixel (x, y) lands at buffer (x + 2, 5 - y); buffer y = 0 is the bottom row.
        CHECK(Rgb(fr.at(i, 2, 5), 255, 0, 0));
        CHECK(Rgb(fr.at(i, 5, 5), 0, 255, 0));
        CHECK(Rgb(fr.at(i, 2, 2), 0, 0, 255));
        CHECK(Rgb(fr.at(i, 5, 2), 255, 255, 255));
        CHECK(Rgb(fr.at(i, 1, 5), 0, 0, 0));
        CHECK(Rgb(fr.at(i, 2, 6), 0, 0, 0));
    }
}

TEST_CASE("Pictures paints the buffer red when the image is missing", "[effects][media]") {
    TempDir d;
    Fx f(Line("L", 64));
    Effect* missing = f.Add("Pictures", "", { { "E_TEXTCTRL_Pictures_Filename", d.File("nope.png") } });
    Frames fr = f.Run(missing, 5, 3, { 0, 1 });
    CHECK(AllColour(fr, 0, 255, 0, 0));
    CHECK(AllColour(fr, 1, 255, 0, 0));

    Effect* none = f.Add("Pictures", "");
    Frames fr2 = f.Run(none, 5, 3, { 0 });
    CHECK(AllColour(fr2, 0, 255, 0, 0));

    // A file that exists but does not decode is replaced by a blank 5x5 placeholder, not red.
    std::string junk = d.Write("junk.png", "this is not a png");
    Effect* bad = f.Add("Pictures", "", { { "E_TEXTCTRL_Pictures_Filename", junk } });
    Frames fr3 = f.Run(bad, 5, 3, { 0 });
    CHECK(CountColour(fr3, 0, 255, 0, 0) == 0);
}

TEST_CASE("Pictures scale to fit fills the buffer keeping the quadrants", "[effects][media]") {
    TempDir d;
    std::string png = WritePng(d, "q.png", Quadrants(4, 4));
    Fx f(Line("L", 64));
    Effect* e = f.Add("Pictures", "E_CHOICE_Scaling=Scale To Fit", { { "E_TEXTCTRL_Pictures_Filename", png } });
    Frames fr = f.Run(e, 8, 8, { 0 });
    CHECK(fr.lit(0) == 64);
    // Corners come from the matching quadrant (top of the image is the top of the buffer).
    CHECK(fr.at(0, 0, 7).red > 200);
    CHECK(fr.at(0, 0, 7).green < 50);
    CHECK(fr.at(0, 7, 7).green > 200);
    CHECK(fr.at(0, 7, 7).red < 50);
    CHECK(fr.at(0, 0, 0).blue > 200);
    CHECK(fr.at(0, 0, 0).red < 50);
    CHECK(fr.at(0, 7, 0).red > 200);
    CHECK(fr.at(0, 7, 0).green > 200);
}

TEST_CASE("Pictures keep aspect ratio letterboxes and crop fills", "[effects][media]") {
    TempDir d;
    std::string png = WritePng(d, "wide.png", Solid(4, 2, 0, 200, 0));
    Fx f(Line("L", 64));
    Effect* keep = f.Add("Pictures", "E_CHOICE_Scaling=Scale Keep Aspect Ratio", { { "E_TEXTCTRL_Pictures_Filename", png } });
    Frames fk = f.Run(keep, 8, 8, { 0 });
    CHECK(fk.lit(0) == 32);
    for (int x = 0; x < 8; ++x) {
        CHECK(fk.at(0, x, 0).green == 0);
        CHECK(fk.at(0, x, 7).green == 0);
        CHECK(fk.at(0, x, 4).green > 150);
    }
    Effect* crop = f.Add("Pictures", "E_CHOICE_Scaling=Scale Keep Aspect Ratio Crop", { { "E_TEXTCTRL_Pictures_Filename", png } });
    Frames fc = f.Run(crop, 8, 8, { 0 });
    CHECK(fc.lit(0) == 64);
}

TEST_CASE("Pictures movement directions move the image the right way", "[effects][media]") {
    TempDir d;
    std::string png = WritePng(d, "s.png", Solid(2, 2, 255, 128, 0));
    Fx f(Line("L", 64));
    auto run = [&](const std::string& dir) {
        Effect* e = f.Add("Pictures", "E_CHOICE_Pictures_Direction=" + dir, { { "E_TEXTCTRL_Pictures_Filename", png } });
        return f.Run(e, 10, 10, { 6, 8, 10, 12 });
    };
    Frames left = run("left");
    Frames right = run("right");
    Frames up = run("up");
    Frames down = run("down");
    for (size_t i = 1; i < 4; ++i) {
        INFO("frame " << i);
        CHECK(left.centroidX(i) < left.centroidX(i - 1));
        CHECK(right.centroidX(i) > right.centroidX(i - 1));
        CHECK(up.centroidY(i) > up.centroidY(i - 1));
        CHECK(down.centroidY(i) < down.centroidY(i - 1));
        // horizontal moves keep the row, vertical moves keep the column
        CHECK(left.centroidY(i) == left.centroidY(0));
        CHECK(up.centroidX(i) == up.centroidX(0));
    }
    Frames ul = run("up-left");
    Frames dr = run("down-right");
    Frames ur = run("up-right");
    Frames dl = run("down-left");
    CHECK(ul.centroidX(3) < ul.centroidX(0));
    CHECK(ul.centroidY(3) > ul.centroidY(0));
    CHECK(dr.centroidX(3) > dr.centroidX(0));
    CHECK(dr.centroidY(3) < dr.centroidY(0));
    CHECK(ur.centroidX(3) > ur.centroidX(0));
    CHECK(ur.centroidY(3) > ur.centroidY(0));
    CHECK(dl.centroidX(3) < dl.centroidX(0));
    CHECK(dl.centroidY(3) < dl.centroidY(0));
}

TEST_CASE("Pictures offsets shift the image by percent or by pixel", "[effects][media]") {
    TempDir d;
    std::string png = WritePng(d, "s.png", Solid(2, 2, 0, 0, 255));
    Fx f(Line("L", 64));
    Effect* base = f.Add("Pictures", "", { { "E_TEXTCTRL_Pictures_Filename", png } });
    Frames b = f.Run(base, 8, 8, { 0 });
    REQUIRE(b.lit(0) == 4);
    Effect* pct = f.Add("Pictures", "E_SLIDER_PicturesXC=25,E_SLIDER_PicturesYC=-25", { { "E_TEXTCTRL_Pictures_Filename", png } });
    Frames p = f.Run(pct, 8, 8, { 0 });
    CHECK(p.centroidX(0) == b.centroidX(0) + 2);
    CHECK(p.centroidY(0) == b.centroidY(0) - 2);
    Effect* px = f.Add("Pictures", "E_SLIDER_PicturesXC=1,E_CHECKBOX_Pictures_PixelOffsets=1", { { "E_TEXTCTRL_Pictures_Filename", png } });
    Frames x = f.Run(px, 8, 8, { 0 });
    CHECK(x.centroidX(0) == b.centroidX(0) + 1);
}

TEST_CASE("Pictures wrap X brings pixels pushed off the right edge back on the left", "[effects][media]") {
    TempDir d;
    std::string png = WritePng(d, "s.png", Solid(4, 2, 255, 0, 0));
    Fx f(Line("L", 64));
    // 4 wide image centred on 8 wide buffer covers x = 2..5; +4 pixels puts it at 6..9.
    Effect* nowrap = f.Add("Pictures", "E_SLIDER_PicturesXC=4,E_CHECKBOX_Pictures_PixelOffsets=1", { { "E_TEXTCTRL_Pictures_Filename", png } });
    Effect* wrap = f.Add("Pictures", "E_SLIDER_PicturesXC=4,E_CHECKBOX_Pictures_PixelOffsets=1,E_CHECKBOX_Pictures_WrapX=1", { { "E_TEXTCTRL_Pictures_Filename", png } });
    Frames a = f.Run(nowrap, 8, 8, { 0 });
    Frames b = f.Run(wrap, 8, 8, { 0 });
    CHECK(a.lit(0) == 4);
    CHECK(b.lit(0) == 8);
    CHECK(a.at(0, 0, 4).red == 0);
    CHECK(b.at(0, 0, 4).red == 255);
    CHECK(b.at(0, 1, 4).red == 255);
    CHECK(b.at(0, 2, 4).red == 0);
}

TEST_CASE("Pictures transparent black skips dark pixels", "[effects][media]") {
    TempDir d;
    xlImage img = Solid(2, 2, 0, 0, 0);
    img.SetRGBA(0, 0, 255, 255, 255, 255);
    img.SetRGBA(1, 0, 10, 10, 10, 255);
    std::string png = WritePng(d, "dark.png", img);
    Fx f(Line("L", 64));
    const xlColor fill(0, 40, 0);
    Effect* off = f.Add("Pictures", "", { { "E_TEXTCTRL_Pictures_Filename", png } });
    Effect* on = f.Add("Pictures", "E_CHECKBOX_Pictures_TransparentBlack=1,E_TEXTCTRL_Pictures_TransparentBlack=50", { { "E_TEXTCTRL_Pictures_Filename", png } });
    Frames a = f.Run(off, 4, 4, { 0 }, &fill);
    Frames b = f.Run(on, 4, 4, { 0 }, &fill);
    // Image covers x 1..2, y 1..2; image row 0 is buffer row 2.
    CHECK(Rgb(a.at(0, 1, 2), 255, 255, 255));
    CHECK(Rgb(a.at(0, 2, 2), 10, 10, 10));
    CHECK(Rgb(a.at(0, 1, 1), 0, 0, 0));
    CHECK(Rgb(b.at(0, 1, 2), 255, 255, 255));
    CHECK(Rgb(b.at(0, 2, 2), 0, 40, 0)); // level 30 <= 50
    CHECK(Rgb(b.at(0, 1, 1), 0, 40, 0));
}

TEST_CASE("Pictures transparent pixels keep what was underneath", "[effects][media]") {
    TempDir d;
    xlImage img = Solid(2, 2, 255, 0, 0);
    img.SetRGBA(0, 0, 0, 0, 255, 0);  // fully transparent
    img.SetRGBA(1, 0, 0, 255, 0, 30); // mostly transparent
    std::string png = WritePng(d, "alpha.png", img);
    Fx f(Line("L", 64));
    const xlColor fill(0, 0, 77);
    Effect* e = f.Add("Pictures", "", { { "E_TEXTCTRL_Pictures_Filename", png } });
    Frames fr = f.Run(e, 4, 4, { 0 }, &fill);
    CHECK(Rgb(fr.at(0, 1, 2), 0, 0, 77)); // skipped
    CHECK(Rgb(fr.at(0, 2, 2), 0, 0, 0));  // alpha < 64 without alpha support draws black
    CHECK(Rgb(fr.at(0, 1, 1), 255, 0, 0));
}

TEST_CASE("Pictures shimmer turns off some lit pixels", "[effects][media]") {
    TempDir d;
    std::string png = WritePng(d, "s.png", Solid(8, 8, 255, 255, 0));
    Fx f(Line("L", 64));
    Effect* plain = f.Add("Pictures", "", { { "E_TEXTCTRL_Pictures_Filename", png } });
    Effect* sh = f.Add("Pictures", "E_CHECKBOX_Pictures_Shimmer=1", { { "E_TEXTCTRL_Pictures_Filename", png } });
    Frames a = f.Run(plain, 8, 8, { 0, 1, 2 });
    Frames b = f.Run(sh, 8, 8, { 0, 1, 2 });
    for (size_t i = 0; i < 3; ++i) {
        CHECK(a.lit(i) == 64);
        CHECK(b.lit(i) > 5);
        CHECK(b.lit(i) < 59);
        for (const auto& c : b.f[i]) {
            CHECK((Rgb(c, 255, 255, 0) || Rgb(c, 0, 0, 0)));
        }
    }
    Frames b2 = f.Run(sh, 8, 8, { 0, 1, 2 });
    CHECK(b.f == b2.f);
}

TEST_CASE("Pictures vector movement interpolates between start and end offsets", "[effects][media]") {
    TempDir d;
    std::string png = WritePng(d, "s.png", Solid(2, 2, 0, 255, 255));
    Fx f(Line("L", 64));
    Effect* e = f.Add("Pictures", "E_CHOICE_Pictures_Direction=vector,E_SLIDER_PicturesXC=-50,E_SLIDER_PicturesEndXC=50,E_SLIDER_PicturesYC=0,E_SLIDER_PicturesEndYC=0",
                      { { "E_TEXTCTRL_Pictures_Filename", png } });
    Frames fr = f.Run(e, 20, 4, { 0, 10, 19 });
    CHECK(fr.centroidX(0) < fr.centroidX(1));
    CHECK(fr.centroidX(1) < fr.centroidX(2));
    // -50% of 20 pixels pushes the centred image (x 9..10) to x -1..0: one column shows.
    CHECK(fr.lit(0) == 2);
    CHECK(fr.centroidX(0) == 0.0);
    CHECK(fr.lit(1) == 4);
    CHECK(fr.centroidX(1) == Catch::Approx(9.5).margin(1.0));
    CHECK(fr.centroidY(0) == fr.centroidY(2));
}

TEST_CASE("Pictures start and end scale grow the image over the effect", "[effects][media]") {
    TempDir d;
    std::string png = WritePng(d, "s.png", Solid(4, 4, 255, 0, 255));
    Fx f(Line("L", 64));
    Effect* e = f.Add("Pictures", "E_SLIDER_Pictures_StartScale=50,E_SLIDER_Pictures_EndScale=200", { { "E_TEXTCTRL_Pictures_Filename", png } });
    Frames fr = f.Run(e, 12, 12, { 0, 10, 19 });
    CHECK(fr.lit(0) == 4);
    CHECK(fr.lit(1) > fr.lit(0));
    CHECK(fr.lit(2) > fr.lit(1));
    CHECK(fr.lit(2) <= 64);
}

TEST_CASE("Pictures exotic movements draw only image colours", "[effects][media]") {
    TempDir d;
    std::string png = WritePng(d, "q.png", Quadrants(4, 4));
    Fx f(Line("L", 64));
    for (const char* dir : { "peekaboo", "peekaboo 90", "peekaboo 180", "peekaboo 270", "wiggle", "zoom in", "flag wave", "up once", "down once",
                             "tile-left", "tile-right", "tile-up", "tile-down", "bogus" }) {
        INFO(dir);
        Effect* e = f.Add("Pictures", std::string("E_CHOICE_Pictures_Direction=") + dir + ",E_TEXTCTRL_Pictures_Speed=2", { { "E_TEXTCTRL_Pictures_Filename", png } });
        Frames fr = f.Run(e, 8, 8, { 0, 5, 10, 15, 19 });
        int total = 0;
        for (size_t i = 0; i < fr.f.size(); ++i) {
            total += fr.lit(i);
            for (const auto& c : fr.f[i]) {
                bool ok = Rgb(c, 0, 0, 0) || Rgb(c, 255, 0, 0) || Rgb(c, 0, 255, 0) || Rgb(c, 0, 0, 255) || Rgb(c, 255, 255, 255);
                CHECK(ok);
            }
        }
        CHECK(total > 0);
    }
}

TEST_CASE("Pictures tiles fill the buffer and scroll with time", "[effects][media]") {
    TempDir d;
    std::string png = WritePng(d, "q.png", Quadrants(2, 2));
    Fx f(Line("L", 64));
    Effect* e = f.Add("Pictures", "E_CHOICE_Pictures_Direction=tile-left,E_TEXTCTRL_Pictures_Speed=1", { { "E_TEXTCTRL_Pictures_Filename", png } });
    Frames fr = f.Run(e, 6, 6, { 0, 1, 2 });
    CHECK(fr.lit(0) == 36);
    CHECK(fr.f[0] != fr.f[1]);
    CHECK(fr.f[0] == fr.f[2]); // tile period is the image width
}

TEST_CASE("Pictures once movements stop at the end", "[effects][media]") {
    TempDir d;
    std::string png = WritePng(d, "s.png", Solid(2, 2, 255, 255, 255));
    Fx f(Line("L", 64));
    Effect* e = f.Add("Pictures", "E_CHOICE_Pictures_Direction=up once,E_TEXTCTRL_Pictures_Speed=2", { { "E_TEXTCTRL_Pictures_Filename", png } });
    Frames fr = f.Run(e, 6, 6, { 2, 4, 10, 15, 19 });
    CHECK(fr.centroidY(1) > fr.centroidY(0));
    CHECK(fr.f[2] == fr.f[3]);
    CHECK(fr.f[3] == fr.f[4]);
}

TEST_CASE("Pictures animated GIF steps frames by time or across the effect", "[effects][media]") {
    TempDir d;
    std::string gif = d.File("anim.gif");
    WriteBytes(gif, Gif(2, 2, { xlRED, xlBLUE }, { { 0, 0, 0, 0 }, { 1, 1, 1, 1 } }, 10));
    Fx f(Line("L", 64));
    Effect* loop = f.Add("Pictures", "E_CHECKBOX_LoopGIF=1,E_CHOICE_Scaling=Scale To Fit", { { "E_TEXTCTRL_Pictures_Filename", gif } });
    Frames l = f.Run(loop, 2, 2, { 0, 1, 2, 3, 4, 6 });
    CHECK(AllColour(l, 0, 255, 0, 0));
    CHECK(AllColour(l, 1, 255, 0, 0));
    CHECK(AllColour(l, 2, 0, 0, 255));
    CHECK(AllColour(l, 3, 0, 0, 255));
    CHECK(AllColour(l, 4, 255, 0, 0));
    CHECK(AllColour(l, 5, 0, 0, 255));

    Effect* fit = f.Add("Pictures", "", { { "E_TEXTCTRL_Pictures_Filename", gif } });
    Frames s = f.Run(fit, 2, 2, { 0, 5, 9, 10, 15, 19 });
    CHECK(AllColour(s, 0, 255, 0, 0));
    CHECK(AllColour(s, 1, 255, 0, 0));
    CHECK(AllColour(s, 2, 255, 0, 0));
    CHECK(AllColour(s, 3, 0, 0, 255));
    CHECK(AllColour(s, 5, 0, 0, 255));

    // Frame rate adjust doubles how fast the frames step across the effect.
    Effect* fast = f.Add("Pictures", "E_TEXTCTRL_Pictures_FrameRateAdj=2", { { "E_TEXTCTRL_Pictures_Filename", gif } });
    Frames q = f.Run(fast, 2, 2, { 0, 6 });
    CHECK(AllColour(q, 0, 255, 0, 0));
    CHECK(AllColour(q, 1, 0, 0, 255));
}

TEST_CASE("Pictures settings helpers", "[effects][media]") {
    CHECK(PicturesEffect::IsPictureFile("a.PNG"));
    CHECK(PicturesEffect::IsPictureFile("/x/y.jpeg"));
    CHECK(PicturesEffect::IsPictureFile("b.gif"));
    CHECK(PicturesEffect::IsPictureFile("b.svg"));
    CHECK_FALSE(PicturesEffect::IsPictureFile("b.mp4"));
    CHECK_FALSE(PicturesEffect::IsPictureFile("noext"));

    Fx f(Line("L", 64));
    auto* pe = f.Get("Pictures");
    Effect* e = f.Add("Pictures", "E_CHECKBOX_Pictures_ScaleToFit=1,E_CHECKBOX_Pictures_ForceGIFOverlay=1");
    CHECK(pe->needToAdjustSettings("2016.1"));
    pe->adjustSettings("2016.1", e, false);
    CHECK(e->GetSettings().Get("E_CHOICE_Scaling", "") == "Scale To Fit");
    CHECK_FALSE(e->GetSettings().Contains("E_CHECKBOX_Pictures_ScaleToFit"));
    CHECK_FALSE(e->GetSettings().Contains("E_CHECKBOX_Pictures_ForceGIFOverlay"));
    Effect* e2 = f.Add("Pictures", "E_CHECKBOX_Pictures_ScaleToFit=0");
    pe->adjustSettings("2016.1", e2, false);
    CHECK(e2->GetSettings().Get("E_CHOICE_Scaling", "") == "No Scaling");

    SettingsMap sm;
    CHECK(pe->GetFileReferences(&f.ctx, f.model, sm).empty());
    sm["E_TEXTCTRL_Pictures_Filename"] = "pic.png";
    CHECK(pe->GetFileReferences(&f.ctx, f.model, sm).size() == 1);
}

TEST_CASE("Pictures check settings reports missing, invalid and oversized images", "[effects][media]") {
    TempDir d;
    std::string big = WritePng(d, "big.png", Solid(64, 64, 1, 2, 3));
    std::string junk = d.Write("junk.png", "nope");
    Fx f(Line("L", 4));
    auto* pe = f.Get("Pictures");
    auto has = [](const std::list<std::string>& l, const std::string& s) {
        return std::any_of(l.begin(), l.end(), [&](const std::string& x) { return x.find(s) != std::string::npos; });
    };
    Effect* e = f.Add("Pictures", "");
    auto r = pe->CheckEffectSettings(e->GetSettings(), nullptr, f.model, e, false);
    CHECK(has(r, "cant find image file"));

    // An undecodable file loads as a placeholder, so it is only flagged as outside the show.
    e->GetSettings()["E_TEXTCTRL_Pictures_Filename"] = junk;
    r = pe->CheckEffectSettings(e->GetSettings(), nullptr, f.model, e, false);
    CHECK_FALSE(has(r, "cant find image file"));
    CHECK(has(r, "not under show directory"));

    e->GetSettings()["E_TEXTCTRL_Pictures_Filename"] = big;
    r = pe->CheckEffectSettings(e->GetSettings(), nullptr, f.model, e, false);
    CHECK(has(r, "not under show directory"));
    CHECK(has(r, "times the height or width"));
    r = pe->CheckEffectSettings(e->GetSettings(), nullptr, f.model, e, true);
    CHECK_FALSE(has(r, "times the height or width"));
}

TEST_CASE("Pictures numbered image sequences play as frames", "[effects][media]") {
    TempDir d;
    std::string first = WritePng(d, "seq-1.png", Solid(2, 2, 255, 0, 0));
    WritePng(d, "seq-2.png", Solid(2, 2, 0, 255, 0));
    WritePng(d, "seq-3.png", Solid(2, 2, 0, 0, 255));
    Fx f(Line("L", 64));
    Effect* e = f.Add("Pictures", "", { { "E_TEXTCTRL_Pictures_Filename", first } });
    f.Get("Pictures")->loadFiles(e);
    Frames fr = f.Run(e, 2, 2, { 0, 1, 2, 3, 19 });
    CHECK(AllColour(fr, 0, 255, 0, 0));
    CHECK(AllColour(fr, 1, 0, 255, 0));
    CHECK(AllColour(fr, 2, 0, 0, 255));
    CHECK(AllColour(fr, 4, 0, 0, 255));
}

// ================================================================== Check Sequence: Morph, Liquid

namespace {
bool HasWarning(const std::list<std::string>& l, const std::string& s) {
    return std::any_of(l.begin(), l.end(), [&](const std::string& x) { return x.find(s) != std::string::npos; });
}

// A horizontal matrix: each string is a row, so NumStrings is the height.
std::string MatrixXml(int wi, int ht) {
    return "<model name=\"M\" DisplayAs=\"Matrix\" StartChannel=\"1\" NumStrings=\"" + std::to_string(ht) +
           "\" NodesPerString=\"" + std::to_string(wi) + "\" StringType=\"RGB Nodes\"/>";
}

// A horizontal line from X 0..width at Y 0 that morphs straight down to Y 100,
// so Render() repeats it along X.
std::string FallingLine(int width, int count, int skip) {
    auto v = [](int n) { return std::to_string(n); };
    return "E_SLIDER_Morph_Start_X1=0,E_SLIDER_Morph_Start_X2=" + v(width) +
           ",E_SLIDER_Morph_Start_Y1=0,E_SLIDER_Morph_Start_Y2=0" +
           ",E_SLIDER_Morph_End_X1=0,E_SLIDER_Morph_End_X2=" + v(width) +
           ",E_SLIDER_Morph_End_Y1=100,E_SLIDER_Morph_End_Y2=100" +
           ",E_SLIDER_Morph_Repeat_Count=" + v(count) +
           ",E_SLIDER_Morph_Repeat_Skip=" + v(skip);
}

// The same line turned on its side: a vertical line from Y 0..height at X 0
// that morphs right to X 100, so Render() repeats it along Y.
std::string SlidingLine(int height, int count, int skip) {
    auto v = [](int n) { return std::to_string(n); };
    return "E_SLIDER_Morph_Start_X1=0,E_SLIDER_Morph_Start_X2=0" +
           std::string(",E_SLIDER_Morph_Start_Y1=0,E_SLIDER_Morph_Start_Y2=") + v(height) +
           ",E_SLIDER_Morph_End_X1=100,E_SLIDER_Morph_End_X2=100" +
           ",E_SLIDER_Morph_End_Y1=0,E_SLIDER_Morph_End_Y2=" + v(height) +
           ",E_SLIDER_Morph_Repeat_Count=" + v(count) +
           ",E_SLIDER_Morph_Repeat_Skip=" + v(skip);
}

bool MorphWarns(int wi, int ht, const std::string& settings) {
    Fx f(MatrixXml(wi, ht));
    REQUIRE(f.model->GetDefaultBufferWi() == wi);
    REQUIRE(f.model->GetDefaultBufferHt() == ht);
    Effect* e = f.Add("Morph", settings);
    return HasWarning(f.Get("Morph")->CheckEffectSettings(e->GetSettings(), nullptr, f.model, e, false),
                      "repeat count and skip");
}
} // namespace

TEST_CASE("Morph check measures repeated copies by their real span", "[effects][media]") {
    // 32 wide: a 25% line is 8 px + 1. Copies span 9 + count * skip; the limit is 2 * 32.
    CHECK_FALSE(MorphWarns(32, 32, FallingLine(25, 20, 2)));  // 49
    CHECK_FALSE(MorphWarns(32, 32, FallingLine(25, 27, 2)));  // 63
    CHECK(MorphWarns(32, 32, FallingLine(25, 28, 2)));        // 65
    CHECK_FALSE(MorphWarns(32, 32, FallingLine(25, 0, 50)));  // no repeats
}

TEST_CASE("Morph check uses the axis the copies are repeated along", "[effects][media]") {
    // Narrow and tall: a falling line repeats across the 16 px width, so 20 copies
    // 2 px apart (5 + 40 = 45 > 32) overshoot even though the model is 64 tall.
    CHECK(MorphWarns(16, 64, FallingLine(25, 20, 2)));
    // The same settings sliding sideways repeat down the 64 px height: fine.
    CHECK_FALSE(MorphWarns(16, 64, SlidingLine(25, 20, 2)));
    // And on the wide-and-short model the two swap.
    CHECK_FALSE(MorphWarns(64, 16, FallingLine(25, 20, 2)));
    CHECK(MorphWarns(64, 16, SlidingLine(25, 20, 2)));
}

TEST_CASE("Morph check skips Auto Repeat and value-curve repeats", "[effects][media]") {
    // Auto Repeat replaces the Repeat Count slider with its own count.
    CHECK_FALSE(MorphWarns(16, 16, FallingLine(25, 200, 5) + ",E_CHECKBOX_Morph_AutoRepeat=1"));
    CHECK_FALSE(MorphWarns(16, 16, FallingLine(25, 200, 5) +
                           ",E_VALUECURVE_Morph_Repeat_Count=Active=TRUE|Id=ID_VALUECURVE_Morph_Repeat_Count|Type=Flat|Min=0.00|Max=250.00|P1=10.00|"));
    CHECK(MorphWarns(16, 16, FallingLine(25, 200, 5)));
}

namespace {
bool LiquidWarns(const std::string& settings, int endMs) {
    Fx f(MatrixXml(16, 16));
    Effect* e = f.Add("Liquid", settings, {}, 0, endMs);
    return HasWarning(f.Get("Liquid")->CheckEffectSettings(e->GetSettings(), nullptr, f.model, e, false),
                      "Particle count will be limited");
}
} // namespace

TEST_CASE("Liquid check estimates particles from Life Time, not effect length", "[effects][media]") {
    // Flow 500 = 2000/s from one emitter; Life Time 300 = 3 s, about 3.3 s with
    // the renderer's random spread: about 6600 live particles however long the effect.
    CHECK_FALSE(LiquidWarns("E_SLIDER_LifeTime=300,E_SLIDER_Flow1=500", 600000));

    // Flow 1000 = 20000/s. 10 s Life Time lives about 11 s: 220000, over the cap.
    CHECK(LiquidWarns("E_SLIDER_LifeTime=1000,E_SLIDER_Flow1=1000", 30000));

    // 4.8 s of Life Time is 96000 nominal but about 105600 on average.
    CHECK(LiquidWarns("E_SLIDER_LifeTime=480,E_SLIDER_Flow1=1000", 30000));
    CHECK_FALSE(LiquidWarns("E_SLIDER_LifeTime=430,E_SLIDER_Flow1=1000", 30000)); // ~94600
}

TEST_CASE("Liquid check counts Warm Up Time toward reaching the steady state", "[effects][media]") {
    // A 1 s effect only builds up 20000 particles...
    CHECK_FALSE(LiquidWarns("E_SLIDER_LifeTime=1000,E_SLIDER_Flow1=1000", 1000));
    // ...unless 10 s of warm-up has already filled the model.
    CHECK(LiquidWarns("E_SLIDER_LifeTime=1000,E_SLIDER_Flow1=1000,E_TEXTCTRL_WarmUpTime=1000", 1000));
    // Life Time 0 never ages particles out, so the run length is the limit.
    CHECK_FALSE(LiquidWarns("E_SLIDER_LifeTime=0,E_SLIDER_Flow1=1000", 4000));
    CHECK(LiquidWarns("E_SLIDER_LifeTime=0,E_SLIDER_Flow1=1000", 6000));
}

// ================================================================== Glediator

namespace {
// Frame k: pixel (x, row) = (10*k + x, 100 + row, 200 + k) with row 0 the top of the model.
std::string GledFrames(int w, int h, int frames) {
    std::string s;
    for (int k = 0; k < frames; ++k) {
        for (int row = 0; row < h; ++row) {
            for (int x = 0; x < w; ++x) {
                s += (char)(10 * k + x);
                s += (char)(100 + row);
                s += (char)(200 + k);
            }
        }
    }
    return s;
}

bool IsGledFrame(const Frames& fr, size_t i, int k) {
    for (int row = 0; row < fr.h; ++row) {
        for (int x = 0; x < fr.w; ++x) {
            if (!Rgb(fr.at(i, x, fr.h - 1 - row), 10 * k + x, 100 + row, 200 + k)) return false;
        }
    }
    return true;
}
} // namespace

TEST_CASE("Glediator plays frames top row first and blanks after the end", "[effects][media]") {
    TempDir d;
    std::string file = d.Write("a.gled", GledFrames(3, 2, 3));
    Fx f(Line("L", 64));
    Effect* e = f.Add("Glediator", "E_CHOICE_Glediator_DurationTreatment=Normal", { { "E_FILEPICKERCTRL_Glediator_Filename", file } });
    const xlColor fill(9, 9, 9);
    Frames fr = f.Run(e, 3, 2, { 0, 1, 2, 3, 5 }, &fill);
    CHECK(IsGledFrame(fr, 0, 0));
    CHECK(IsGledFrame(fr, 1, 1));
    CHECK(IsGledFrame(fr, 2, 2));
    CHECK(AllColour(fr, 3, 0, 0, 0));
    CHECK(AllColour(fr, 4, 0, 0, 0));
}

TEST_CASE("Glediator loop restarts the file", "[effects][media]") {
    TempDir d;
    std::string file = d.Write("a.gled", GledFrames(3, 2, 3));
    Fx f(Line("L", 64));
    Effect* e = f.Add("Glediator", "E_CHOICE_Glediator_DurationTreatment=Loop", { { "E_FILEPICKERCTRL_Glediator_Filename", file } });
    Frames fr = f.Run(e, 3, 2, Range(0, 7));
    for (int p = 0; p <= 7; ++p) {
        INFO("period " << p);
        CHECK(IsGledFrame(fr, p, p % 3));
    }
}

TEST_CASE("Glediator slow/accelerate stretches the file over the effect", "[effects][media]") {
    TempDir d;
    std::string file = d.Write("a.gled", GledFrames(3, 2, 5));
    Fx f(Line("L", 64));
    // 10 frame effect, 5 frame file: each file frame shows twice.
    Effect* slow = f.Add("Glediator", "E_CHOICE_Glediator_DurationTreatment=Slow/Accelerate", { { "E_FILEPICKERCTRL_Glediator_Filename", file } }, 0, 500);
    Frames fr = f.Run(slow, 3, 2, Range(0, 9));
    for (int p = 0; p <= 9; ++p) {
        INFO("period " << p);
        CHECK(IsGledFrame(fr, p, p / 2));
    }
    // 2 frame effect, 5 frame file: frames are skipped to fit.
    Effect* fast = f.Add("Glediator", "E_CHOICE_Glediator_DurationTreatment=Slow/Accelerate", { { "E_FILEPICKERCTRL_Glediator_Filename", file } }, 0, 100);
    Frames fq = f.Run(fast, 3, 2, { 0, 1 });
    CHECK(IsGledFrame(fq, 0, 0));
    CHECK(IsGledFrame(fq, 1, 2));
}

TEST_CASE("Glediator CSV files are one grey channel per pixel", "[effects][media]") {
    TempDir d;
    std::string file = d.Write("a.csv", "10,20,30,40,50,60\n70,80,90,100,110,120\n");
    Fx f(Line("L", 64));
    Effect* e = f.Add("Glediator", "E_CHOICE_Glediator_DurationTreatment=Loop", { { "E_FILEPICKERCTRL_Glediator_Filename", file } });
    Frames fr = f.Run(e, 3, 2, { 0, 1, 2 });
    CHECK(Rgb(fr.at(0, 0, 1), 10, 10, 10));
    CHECK(Rgb(fr.at(0, 2, 1), 30, 30, 30));
    CHECK(Rgb(fr.at(0, 0, 0), 40, 40, 40));
    CHECK(Rgb(fr.at(0, 2, 0), 60, 60, 60));
    CHECK(Rgb(fr.at(1, 1, 0), 110, 110, 110));
    CHECK(fr.f[2] == fr.f[0]);

    Effect* normal = f.Add("Glediator", "E_CHOICE_Glediator_DurationTreatment=Normal", { { "E_FILEPICKERCTRL_Glediator_Filename", file } });
    const xlColor fill(1, 2, 3);
    Frames fn = f.Run(normal, 3, 2, { 0, 2 }, &fill);
    CHECK(Rgb(fn.at(0, 0, 1), 10, 10, 10));
    CHECK(AllColour(fn, 1, 1, 2, 3)); // past the end the CSV reader leaves the buffer alone

    Effect* slow = f.Add("Glediator", "E_CHOICE_Glediator_DurationTreatment=Slow/Accelerate", { { "E_FILEPICKERCTRL_Glediator_Filename", file } }, 0, 200);
    Frames fs = f.Run(slow, 3, 2, { 0, 1, 2, 3 });
    CHECK(fs.f[0] == fs.f[1]);
    CHECK(fs.f[2] == fs.f[3]);
    CHECK(fs.f[0] != fs.f[2]);
}

TEST_CASE("Glediator draws nothing for a missing file", "[effects][media]") {
    TempDir d;
    Fx f(Line("L", 64));
    Effect* e = f.Add("Glediator", "", { { "E_FILEPICKERCTRL_Glediator_Filename", d.File("missing.gled") } });
    const xlColor fill(5, 6, 7);
    Frames fr = f.Run(e, 3, 2, { 0, 1 }, &fill);
    CHECK(AllColour(fr, 0, 5, 6, 7));
    Effect* none = f.Add("Glediator", "");
    Frames fn = f.Run(none, 3, 2, { 0 }, &fill);
    CHECK(AllColour(fn, 0, 5, 6, 7));
}

TEST_CASE("Glediator file reader handles odd sizes and bad frames", "[effects][media]") {
    TempDir d;
    std::string file = d.Write("odd.gled", GledFrames(2, 1, 2) + "xy");
    GlediatorReader r(file, xlSize(2, 1));
    CHECK(r.GetFrameCount() == 2);
    char buf[6];
    r.GetFrame(1, buf, 6);
    CHECK((uint8_t)buf[0] == 10);
    CHECK((uint8_t)buf[5] == 201);
    // Out of range frames and wrong sized buffers are filled with red.
    char bad[6] = {};
    r.GetFrame(5, bad, 6);
    CHECK((uint8_t)bad[0] == 0xFF);
    CHECK(bad[1] == 0);
    CHECK((uint8_t)bad[3] == 0xFF);
    char small[3] = {};
    r.GetFrame(0, small, 3);
    CHECK((uint8_t)small[0] == 0xFF);

    GlediatorReader missing(d.File("none.gled"), xlSize(2, 1));
    CHECK(missing.GetFrameCount() == 0);
    CSVReader csvMissing(d.File("none.csv"));
    CHECK(csvMissing.GetFrameCount() == 0);
    char cb[2] = { 7, 7 };
    csvMissing.GetFrame(0, cb, 2);
    CHECK(cb[0] == 7);
}

TEST_CASE("Glediator settings helpers", "[effects][media]") {
    CHECK(GlediatorEffect::IsGlediatorFile("a.gled"));
    CHECK(GlediatorEffect::IsGlediatorFile("a.CSV"));
    CHECK(GlediatorEffect::IsGlediatorFile("a.out"));
    CHECK_FALSE(GlediatorEffect::IsGlediatorFile("a.png"));

    TempDir d;
    std::string file = d.Write("x.gled", GledFrames(2, 2, 1));
    Fx f(Line("L", 4));
    auto* ge = f.Get("Glediator");
    Effect* e = f.Add("Glediator", "E_TEXTCTRL_Glediator_Filename=old.gled");
    CHECK(ge->needToAdjustSettings("2017.1"));
    ge->adjustSettings("2017.1", e, false);
    CHECK(e->GetSettings().Get("E_FILEPICKERCTRL_Glediator_Filename", "") == "old.gled");
    CHECK_FALSE(e->GetSettings().Contains("E_TEXTCTRL_Glediator_Filename"));
    CHECK(ge->GetFileReferences(&f.ctx, f.model, e->GetSettings()).size() == 1);

    auto has = [](const std::list<std::string>& l, const std::string& s) {
        return std::any_of(l.begin(), l.end(), [&](const std::string& x) { return x.find(s) != std::string::npos; });
    };
    Effect* empty = f.Add("Glediator", "");
    CHECK(has(ge->CheckEffectSettings(empty->GetSettings(), nullptr, f.model, empty, false), "cant find file"));
    CHECK(ge->GetFileReferences(&f.ctx, f.model, empty->GetSettings()).empty());
    Effect* missing = f.Add("Glediator", "", { { "E_FILEPICKERCTRL_Glediator_Filename", d.File("gone.gled") } });
    CHECK(has(ge->CheckEffectSettings(missing->GetSettings(), nullptr, f.model, missing, false), "cant find file"));
    Effect* present = f.Add("Glediator", "", { { "E_FILEPICKERCTRL_Glediator_Filename", file } });
    auto r = ge->CheckEffectSettings(present->GetSettings(), nullptr, f.model, present, false);
    CHECK_FALSE(has(r, "cant find file"));
    CHECK(has(r, "not under show directory"));
    ge->loadFiles(present);
    CHECK_FALSE(present->GetSettings().Get("E_FILEPICKERCTRL_Glediator_Filename", "").empty());
}

// ================================================================== Video

TEST_CASE("Video with a missing or unusable file paints the buffer red", "[effects][media]") {
    TempDir d;
    Fx f(Line("L", 64));
    const xlColor fill(3, 4, 5);
    for (const std::string& treatment : { "Normal", "Loop", "Slow/Accelerate", "Manual", "Manual and Loop" }) {
        INFO(treatment);
        Effect* e = f.Add("Video", "E_CHOICE_Video_DurationTreatment=" + treatment + ",E_SLIDER_Video_CropLeft=40,E_SLIDER_Video_CropRight=40,E_SLIDER_Video_CropTop=0,E_SLIDER_Video_CropBottom=0",
                          { { "E_FILEPICKERCTRL_Video_Filename", d.File("missing.mp4") } });
        Frames fr = f.Run(e, 4, 4, { 0, 1 }, &fill);
        CHECK(AllColour(fr, 0, 255, 0, 0));
        CHECK(AllColour(fr, 1, 255, 0, 0));
    }
    Effect* none = f.Add("Video", "");
    Frames fn = f.Run(none, 4, 4, { 0 }, &fill);
    CHECK(AllColour(fn, 0, 255, 0, 0));
    // A one pixel high buffer is refused before any file is touched.
    Effect* tall = f.Add("Video", "", { { "E_FILEPICKERCTRL_Video_Filename", d.File("missing.mp4") } });
    Frames ft = f.Run(tall, 4, 1, { 0 }, &fill);
    CHECK(AllColour(ft, 0, 255, 0, 0));
    // Sync to audio with no sequence media falls back to the (missing) file.
    Effect* sync = f.Add("Video", "E_CHECKBOX_SynchroniseWithAudio=1", { { "E_FILEPICKERCTRL_Video_Filename", d.File("missing.mp4") } });
    Frames fs = f.Run(sync, 4, 4, { 0 }, &fill);
    CHECK(AllColour(fs, 0, 255, 0, 0));
}

TEST_CASE("Video adjust settings migrates the old loop checkbox", "[effects][media]") {
    Fx f(Line("L", 4));
    auto* ve = f.Get("Video");
    CHECK(ve->needToAdjustSettings("2025.1"));
    CHECK_FALSE(ve->needToAdjustSettings("2099.1"));
    Effect* e = f.Add("Video", "E_CHECKBOX_Video_Loop=1,E_SLIDER_Video_Starttime=5");
    ve->adjustSettings("2025.1", e, false);
    CHECK(e->GetSettings().Get("E_CHOICE_Video_DurationTreatment", "") == "Loop");
    CHECK_FALSE(e->GetSettings().Contains("E_CHECKBOX_Video_Loop"));
    CHECK_FALSE(e->GetSettings().Contains("E_SLIDER_Video_Starttime"));
    Effect* e2 = f.Add("Video", "E_CHECKBOX_Video_Loop=0");
    ve->adjustSettings("2025.1", e2, false);
    CHECK_FALSE(e2->GetSettings().Contains("E_CHOICE_Video_DurationTreatment"));

    CHECK(VideoEffect::IsVideoFile("clip.mp4"));
    CHECK(VideoEffect::IsVideoFile("clip.MOV"));
    CHECK_FALSE(VideoEffect::IsVideoFile("clip.png"));

    SettingsMap sm;
    CHECK(ve->GetFileReferences(&f.ctx, f.model, sm).empty());
    sm["E_FILEPICKERCTRL_Video_Filename"] = "clip.mp4";
    CHECK(ve->GetFileReferences(&f.ctx, f.model, sm).size() == 1);
    // Without the opt-in, video is always rendered serially.
    CHECK(ve->GetFrameParallelism(sm) == RenderableEffect::FrameParallelism::Stateful);
}

TEST_CASE("Video check settings flags missing files and tiny models", "[effects][media]") {
    TempDir d;
    auto has = [](const std::list<std::string>& l, const std::string& s) {
        return std::any_of(l.begin(), l.end(), [&](const std::string& x) { return x.find(s) != std::string::npos; });
    };
    Fx f(Line("L", 4));
    auto* ve = f.Get("Video");
    Effect* e = f.Add("Video", "");
    auto r = ve->CheckEffectSettings(e->GetSettings(), nullptr, f.model, e, false);
    CHECK(has(r, "does not exist"));
    CHECK(has(r, "not high or wide enough"));

    Fx m("<model name=\"M\" DisplayAs=\"Matrix\" StartChannel=\"1\" NumStrings=\"1\" NodesPerString=\"64\" StrandsPerString=\"8\" StringType=\"RGB Nodes\"/>");
    Effect* e2 = m.Add("Video", "");
    CHECK_FALSE(has(m.Get("Video")->CheckEffectSettings(e2->GetSettings(), nullptr, m.model, e2, false), "not high or wide enough"));
}

TEST_CASE("Video decode sizes follow the buffer and the crop", "[effects][media]") {
    Fx f("<model name=\"M\" DisplayAs=\"Matrix\" StartChannel=\"1\" NumStrings=\"1\" NodesPerString=\"60\" StrandsPerString=\"6\" StringType=\"RGB Nodes\"/>");
    int bw = 0, bh = 0;
    f.model->GetBufferSize("Default", "2D", "None", bw, bh, 0);
    REQUIRE(bw >= 2);
    REQUIRE(bh >= 2);
    const std::string file = "/no/such/dir/clip.mp4";
    Effect* e = f.Add("Video", "E_SLIDER_Video_CropLeft=0,E_SLIDER_Video_CropRight=50,E_SLIDER_Video_CropBottom=0,E_SLIDER_Video_CropTop=25",
                      { { "E_FILEPICKERCTRL_Video_Filename", file } });
    std::list<Model*> models{ f.model };
    VideoEffect::PrepareDecodeSizes(f.ctx._sequenceElements, models);
    int w = 0, h = 0;
    REQUIRE(VideoDecodeSizeRegistry::GetMaxDecodeSize(file, w, h));
    CHECK(w == bw * 2);
    CHECK(h == bh * 4);

    // An animated crop uses the tightest span reached during the effect.
    e->GetSettings().erase("E_SLIDER_Video_CropRight");
    e->GetSettings()["E_VALUECURVE_Video_CropRight"] = "Active=TRUE|Id=ID_VALUECURVE_Video_CropRight|Type=Ramp|Min=0.00|Max=100.00|P1=100.00|P2=10.00|RV=TRUE|";
    VideoEffect::PrepareDecodeSizes(f.ctx._sequenceElements, models);
    REQUIRE(VideoDecodeSizeRegistry::GetMaxDecodeSize(file, w, h));
    CHECK(w == bw * 10);

    // Sample spacing forces native decode.
    e->GetSettings()["E_TEXTCTRL_SampleSpacing"] = "2";
    VideoEffect::PrepareDecodeSizes(f.ctx._sequenceElements, models);
    REQUIRE(VideoDecodeSizeRegistry::GetMaxDecodeSize(file, w, h));
    CHECK(w > 100000);

    // Sync to audio and empty filenames are not recorded.
    e->GetSettings()["E_CHECKBOX_SynchroniseWithAudio"] = "1";
    VideoEffect::PrepareDecodeSizes(f.ctx._sequenceElements, models);
    CHECK_FALSE(VideoDecodeSizeRegistry::GetMaxDecodeSize(file, w, h));
    VideoDecodeSizeRegistry::Clear();
}

// ================================================================== DMX

TEST_CASE("DMX effect writes slider values to single colour channels", "[effects][media]") {
    Fx f(Dmx("G", "DmxGeneral", "DmxChannelCount=\"6\""));
    Effect* e = f.Add("DMX", "E_SLIDER_DMX1=10,E_SLIDER_DMX2=200,E_SLIDER_DMX3=0,E_CHECKBOX_INVDMX3=1,E_SLIDER_DMX4=77,E_CHECKBOX_INVDMX4=1");
    Frames fr = f.RunDmx(e, { 0, 10 });
    for (size_t i = 0; i < 2; ++i) {
        CHECK(fr.ch(i, 1) == 10);
        CHECK(fr.ch(i, 2) == 200);
        CHECK(fr.ch(i, 3) == 255);
        CHECK(fr.ch(i, 4) == 178);
        CHECK(fr.ch(i, 5) == 0);
        CHECK(Rgb(fr.f[i][1], 200, 200, 200));
    }
}

TEST_CASE("DMX effect value curves ramp a channel", "[effects][media]") {
    Fx f(Dmx("G", "DmxGeneral", "DmxChannelCount=\"3\""));
    Effect* e = f.Add("DMX", "E_VALUECURVE_DMX2=Active=TRUE|Id=ID_VALUECURVE_DMX2|Type=Ramp|Min=0.00|Max=255.00|P1=0.00|P2=255.00|RV=TRUE|,E_SLIDER_DMX3=40");
    Frames fr = f.RunDmx(e, Range(0, 19));
    int prev = -1;
    for (size_t i = 0; i < fr.f.size(); ++i) {
        CHECK(fr.ch(i, 2) >= prev);
        prev = fr.ch(i, 2);
        CHECK(fr.ch(i, 3) == 40);
    }
    CHECK(fr.ch(0, 2) <= 5);
    CHECK(fr.ch(19, 2) >= 240);
}

TEST_CASE("DMX effect on RGB nodes packs three channels per node in string order", "[effects][media]") {
    Fx rgb(Line("L", 2, "RGB Nodes"));
    Effect* e = rgb.Add("DMX", "E_SLIDER_DMX1=1,E_SLIDER_DMX2=2,E_SLIDER_DMX3=3,E_SLIDER_DMX4=4,E_SLIDER_DMX5=5,E_SLIDER_DMX6=6,E_CHECKBOX_INVDMX6=1");
    Frames fr = rgb.Run(e, 2, 1, { 0 });
    CHECK(Rgb(fr.f[0][0], 1, 2, 3));
    CHECK(Rgb(fr.f[0][1], 4, 5, 249));

    Fx grb(Line("L", 1, "GRB Nodes"));
    Effect* e2 = grb.Add("DMX", "E_SLIDER_DMX1=1,E_SLIDER_DMX2=2,E_SLIDER_DMX3=3,E_CHECKBOX_INVDMX1=1,E_CHECKBOX_INVDMX2=1");
    Frames fg = grb.Run(e2, 1, 1, { 0 });
    CHECK(Rgb(fg.f[0][0], 253, 254, 3));
}

TEST_CASE("DMX effect stops at the model's channel count", "[effects][media]") {
    Fx f(Dmx("G", "DmxGeneral", "DmxChannelCount=\"2\""));
    Effect* e = f.Add("DMX", "E_SLIDER_DMX1=9,E_SLIDER_DMX2=8,E_SLIDER_DMX3=7");
    Frames fr = f.Run(e, 3, 1, { 0 });
    CHECK(fr.ch(0, 1) == 9);
    CHECK(fr.ch(0, 2) == 8);
    CHECK(fr.ch(0, 3) == 0);
}

TEST_CASE("DMX remap moves, scales and inverts channel settings", "[effects][media]") {
    Fx f(Dmx("G", "DmxGeneral", "DmxChannelCount=\"6\""));
    auto* de = dynamic_cast<DMXEffect*>(f.Get("DMX"));
    REQUIRE(de != nullptr);
    Effect* e = f.Add("DMX", "E_SLIDER_DMX1=100,E_CHECKBOX_INVDMX1=0,E_VALUECURVE_DMX3=Active=TRUE|Id=ID_VALUECURVE_DMX3|Type=Flat|Min=0.00|Max=255.00|P1=100.00|RV=TRUE|,E_SLIDER_DMX5=11,E_CHECKBOX_INVDMX5=1");
    std::vector<std::tuple<int, int, float, int, std::string>> maps = {
        { 1, 2, 0.5f, 10, "Check" },
        { 3, 4, 0.5f, 10, "" },
        { 6, 5, 1.0f, 0, "Uncheck" },
    };
    de->RemapSelectedDMXEffectValues(e, maps);
    const SettingsMap& s = e->GetSettings();
    CHECK(s.Get("E_SLIDER_DMX2", "") == "60");
    CHECK(s.Get("E_CHECKBOX_INVDMX2", "") == "1");
    CHECK(s.Contains("E_VALUECURVE_DMX4"));
    CHECK_FALSE(s.Contains("E_SLIDER_DMX4"));
    CHECK_FALSE(s.Contains("E_SLIDER_DMX5"));
    CHECK(s.Get("E_CHECKBOX_INVDMX5", "") == "0");
    CHECK_FALSE(s.Contains("E_VALUECURVE_DMX5"));
    CHECK_FALSE(s.Contains("E_CHECKBOX_INVDMX4"));

    // The remapped values render: channel 2 inverted, channel 4 carries the scaled curve.
    Frames fr = f.RunDmx(e, { 0, 10 });
    CHECK(fr.ch(0, 2) == 255 - 60);
    CHECK(std::abs(fr.ch(0, 4) - 60) <= 1);
    CHECK(fr.ch(1, 4) == fr.ch(0, 4));
}

// ================================================================== Servo

TEST_CASE("Servo writes a 16 bit position scaled into the servo limits", "[effects][media]") {
    Fx f(Dmx("S", "DmxServo", "NumServos=\"1\" DmxChannelCount=\"2\" Bits16=\"1\"", "<Servo1 Channel=\"1\" MinLimit=\"0\" MaxLimit=\"1000\"/>"));
    const std::string chan = f.model->GetNodeName(0);
    Effect* e = f.Add("Servo", "E_TEXTCTRL_Servo=50.0,E_TEXTCTRL_EndValue=50.0", { { "E_CHOICE_Channel", chan } });
    Frames fr = f.RunDmx(e, { 0, 10 });
    for (size_t i = 0; i < 2; ++i) {
        CHECK(fr.ch(i, 1) == 1);   // 500 >> 8
        CHECK(fr.ch(i, 2) == 244); // 500 & 0xFF
    }
}

TEST_CASE("Servo ramps from start to end value", "[effects][media]") {
    Fx f(Dmx("S", "DmxServo", "NumServos=\"1\" DmxChannelCount=\"2\" Bits16=\"1\"", "<Servo1 Channel=\"1\" MinLimit=\"0\" MaxLimit=\"1000\"/>"));
    const std::string chan = f.model->GetNodeName(0);
    Effect* e = f.Add("Servo", "E_TEXTCTRL_Servo=0.0,E_TEXTCTRL_EndValue=100.0", { { "E_CHOICE_Channel", chan } });
    Frames fr = f.RunDmx(e, Range(0, 19));
    int prev = -1;
    for (size_t i = 0; i < fr.f.size(); ++i) {
        int v = fr.ch(i, 1) * 256 + fr.ch(i, 2);
        CHECK(v >= prev);
        prev = v;
    }
    CHECK(fr.ch(0, 1) * 256 + fr.ch(0, 2) == 0);
    CHECK(prev > 900);
    CHECK(prev <= 1000);

    // A value curve takes over from the start/end interpolation.
    Effect* vc = f.Add("Servo", "E_VALUECURVE_Servo=Active=TRUE|Id=ID_VALUECURVE_Servo|Type=Flat|Min=0.00|Max=1000.00|P1=250.00|RV=TRUE|,E_TEXTCTRL_EndValue=100.0",
                       { { "E_CHOICE_Channel", chan } });
    Frames fv = f.RunDmx(vc, { 0, 19 });
    CHECK(fv.ch(0, 1) * 256 + fv.ch(0, 2) == 250);
    CHECK(fv.ch(1, 1) * 256 + fv.ch(1, 2) == 250);
}

TEST_CASE("Servo 8 bit writes one channel", "[effects][media]") {
    Fx f(Dmx("S", "DmxServo", "NumServos=\"2\" DmxChannelCount=\"2\" Bits16=\"0\"", "<Servo1 Channel=\"1\" MinLimit=\"0\" MaxLimit=\"200\"/><Servo2 Channel=\"2\" MinLimit=\"0\" MaxLimit=\"200\"/>"));
    const std::string chan = f.model->GetNodeName(1);
    Effect* e = f.Add("Servo", "E_TEXTCTRL_Servo=25.0,E_TEXTCTRL_EndValue=25.0,E_CHECKBOX_16bit=0", { { "E_CHOICE_Channel", chan } });
    Frames fr = f.RunDmx(e, { 0 });
    CHECK(fr.ch(0, 1) == 0);
    CHECK(fr.ch(0, 2) == 50);
}

TEST_CASE("Servo on a plain DMX model uses 0 to 100 and an unknown channel writes nothing", "[effects][media]") {
    Fx f(Dmx("G", "DmxGeneral", "DmxChannelCount=\"6\" NodeNames=\"a,b,c,d,e,f\""));
    REQUIRE(f.model->GetNodeName(4) == "e");
    Effect* e = f.Add("Servo", "E_TEXTCTRL_Servo=40.0,E_TEXTCTRL_EndValue=40.0,E_CHECKBOX_16bit=0", { { "E_CHOICE_Channel", "e" } });
    Frames fr = f.RunDmx(e, { 0 });
    CHECK(fr.ch(0, 5) == 40);
    CHECK(fr.lit(0) == 1);
    // fractions truncate
    Effect* frac = f.Add("Servo", "E_TEXTCTRL_Servo=40.6,E_TEXTCTRL_EndValue=40.6,E_CHECKBOX_16bit=0", { { "E_CHOICE_Channel", "e" } });
    CHECK(f.RunDmx(frac, { 0 }).ch(0, 5) == 40);
    // every whole percentage lands on itself, however the build evaluates position / 100
    for (int pct = 0; pct <= 100; ++pct) {
        INFO("percent " << pct);
        Effect* w = f.Add("Servo", "E_TEXTCTRL_Servo=" + std::to_string(pct) + ".0,E_TEXTCTRL_EndValue=" + std::to_string(pct) + ".0,E_CHECKBOX_16bit=0", { { "E_CHOICE_Channel", "e" } });
        CHECK(f.RunDmx(w, { 0 }).ch(0, 5) == pct);
    }
    Effect* none = f.Add("Servo", "E_TEXTCTRL_Servo=40.0", { { "E_CHOICE_Channel", "No Such Channel" } });
    Frames fn = f.RunDmx(none, { 0 });
    CHECK(fn.lit(0) == 0);

    // Colour channels are full range 0..255.
    Fx fl(Dmx("F", "DmxFloodlight", "DmxChannelCount=\"4\" DmxRedChannel=\"1\" DmxGreenChannel=\"2\" DmxBlueChannel=\"3\" NodeNames=\"r,g,b,x\""));
    Effect* c = fl.Add("Servo", "E_TEXTCTRL_Servo=60.0,E_TEXTCTRL_EndValue=60.0,E_CHECKBOX_16bit=0", { { "E_CHOICE_Channel", "g" } });
    Frames fc = fl.RunDmx(c, { 0 });
    CHECK(fc.ch(0, 2) == 153);
    Effect* x = fl.Add("Servo", "E_TEXTCTRL_Servo=60.0,E_TEXTCTRL_EndValue=60.0,E_CHECKBOX_16bit=0", { { "E_CHOICE_Channel", "x" } });
    Frames fx = fl.RunDmx(x, { 0 });
    CHECK(fx.ch(0, 4) == 60);
}

TEST_CASE("Servo uses skull and advanced moving head limits", "[effects][media]") {
    Fx f(Dmx("S", "DmxSkull", "DmxChannelCount=\"26\" Bits16=\"1\" HasJaw=\"1\" HasPan=\"1\" HasTilt=\"1\" HasNod=\"1\" HasEyeUD=\"1\" HasEyeLR=\"1\" HasColor=\"1\" "
                              "DmxRedChannel=\"24\" DmxGreenChannel=\"25\" DmxBlueChannel=\"26\" DmxEyeBrtChannel=\"23\""));
    auto* sk = dynamic_cast<DmxSkull*>(f.model);
    REQUIRE(sk != nullptr);
    struct Axis {
        int channel;
        int lo;
        int hi;
    };
    const Axis axes[] = {
        { sk->GetJawChannel(), sk->GetJawMinLimit(), sk->GetJawMaxLimit() },
        { sk->GetPanChannel(), sk->GetPanMinLimit(), sk->GetPanMaxLimit() },
        { sk->GetTiltChannel(), sk->GetTiltMinLimit(), sk->GetTiltMaxLimit() },
        { sk->GetNodChannel(), sk->GetNodMinLimit(), sk->GetNodMaxLimit() },
        { sk->GetEyeUDChannel(), sk->GetEyeUDMinLimit(), sk->GetEyeUDMaxLimit() },
        { sk->GetEyeLRChannel(), sk->GetEyeLRMinLimit(), sk->GetEyeLRMaxLimit() },
    };
    for (const auto& a : axes) {
        INFO("channel " << a.channel);
        REQUIRE(a.channel >= 1);
        Effect* e = f.Add("Servo", "E_TEXTCTRL_Servo=50.0,E_TEXTCTRL_EndValue=50.0", { { "E_CHOICE_Channel", f.model->GetNodeName(a.channel - 1) } });
        Frames fr = f.RunDmx(e, { 0 });
        int expect = (int)(uint16_t)(a.lo + (a.hi - a.lo) * 0.5f);
        CHECK(fr.ch(0, a.channel) * 256 + fr.ch(0, a.channel + 1) == expect);
    }

    Fx m(Dmx("MH", "DmxMovingHeadAdv", "DmxChannelCount=\"8\"", "<PanMotor ChannelCoarse=\"1\" ChannelFine=\"2\"/><TiltMotor ChannelCoarse=\"3\" ChannelFine=\"4\"/>"));
    auto* adv = dynamic_cast<DmxMovingHeadAdv*>(m.model);
    REQUIRE(adv != nullptr);
    Effect* e = m.Add("Servo", "E_TEXTCTRL_Servo=50.0,E_TEXTCTRL_EndValue=50.0,E_CHECKBOX_16bit=0", { { "E_CHOICE_Channel", m.model->GetNodeName(2) } });
    Frames fr = m.RunDmx(e, { 0 });
    DmxMotor* tilt = adv->GetTiltMotor();
    int expect = (int)(uint16_t)(tilt->GetMinValue() + (tilt->GetMaxValue() - tilt->GetMinValue()) * 0.5f);
    // Motor axes are always written as 16 bit to their coarse and fine channels.
    CHECK(fr.ch(0, 3) == (expect >> 8));
    CHECK(fr.ch(0, 4) == (expect & 0xFF));
}

TEST_CASE("Servo follows phonemes on a lyric timing track", "[effects][media]") {
    Fx f(Dmx("S", "DmxServo", "NumServos=\"1\" DmxChannelCount=\"1\" Bits16=\"0\"", "<Servo1 Channel=\"1\" MinLimit=\"0\" MaxLimit=\"100\"/>"));
    Element* t = f.ctx._sequenceElements.AddElement("Lyrics", "timing", true, false, true, false, false);
    while (t->GetEffectLayerCount() < 3) t->AddEffectLayer();
    EffectLayer* ph = t->GetEffectLayer(2);
    ph->AddEffect(0, "AI", "", "", 0, 300, 0, false);
    ph->AddEffect(0, "O-shimmer", "", "", 300, 600, 0, false);
    ph->AddEffect(0, "nonsense", "", "", 600, 800, 0, false);
    Effect* e = f.Add("Servo", "E_CHECKBOX_Timing_Track=1,E_CHOICE_Servo_TimingTrack=Lyrics,E_CHECKBOX_16bit=0", { { "E_CHOICE_Channel", f.model->GetNodeName(0) } });
    Frames fr = f.RunDmx(e, { 0, 7, 13, 17 });
    CHECK(fr.ch(0, 1) == 90);
    CHECK(fr.ch(1, 1) == 50);
    CHECK(fr.ch(2, 1) == 0);
    CHECK(fr.ch(3, 1) == 0);

    Effect* wrong = f.Add("Servo", "E_CHECKBOX_Timing_Track=1,E_CHOICE_Servo_TimingTrack=Nope,E_CHECKBOX_16bit=0", { { "E_CHOICE_Channel", f.model->GetNodeName(0) } });
    Frames fw = f.RunDmx(wrong, { 0 });
    CHECK(fw.ch(0, 1) == 0);

    auto* se = f.Get("Servo");
    auto has = [](const std::list<std::string>& l, const std::string& s) {
        return std::any_of(l.begin(), l.end(), [&](const std::string& x) { return x.find(s) != std::string::npos; });
    };
    CHECK_FALSE(has(se->CheckEffectSettings(e->GetSettings(), nullptr, f.model, e, false), "ERR"));
    CHECK(has(se->CheckEffectSettings(wrong->GetSettings(), nullptr, f.model, wrong, false), "unknown timing"));
    Effect* noTrack = f.Add("Servo", "E_CHECKBOX_Timing_Track=1");
    CHECK(has(se->CheckEffectSettings(noTrack->GetSettings(), nullptr, f.model, noTrack, false), "no timing selected"));

    se->RenameTimingTrack("Lyrics", "Words", e);
    CHECK(e->GetSettings().Get("E_CHOICE_Servo_TimingTrack", "") == "Words");
    se->RenameTimingTrack("Other", "X", e);
    CHECK(e->GetSettings().Get("E_CHOICE_Servo_TimingTrack", "") == "Words");
}

TEST_CASE("Servo adjust settings converts old value curves", "[effects][media]") {
    Fx f(Dmx("G", "DmxGeneral", "DmxChannelCount=\"2\""));
    auto* se = f.Get("Servo");
    CHECK(se->needToAdjustSettings("2024.1"));
    Effect* flat = f.Add("Servo", "E_VALUECURVE_Servo=Active=TRUE|Id=ID_VALUECURVE_Servo|Type=Flat|Min=0.00|Max=1000.00|P1=250.00|RV=TRUE|");
    se->adjustSettings("2024.1", flat, false);
    CHECK_FALSE(flat->GetSettings().Contains("E_VALUECURVE_Servo"));
    CHECK(flat->GetSettings().Get("E_TEXTCTRL_Servo", "") == "25.0");
    CHECK(flat->GetSettings().Get("E_TEXTCTRL_EndValue", "") == "25.0");

    Effect* ramp = f.Add("Servo", "E_VALUECURVE_Servo=Active=TRUE|Id=ID_VALUECURVE_Servo|Type=Ramp|Min=0.00|Max=1000.00|P1=100.00|P2=900.00|RV=TRUE|");
    se->adjustSettings("2024.1", ramp, false);
    CHECK(ramp->GetSettings().Get("E_TEXTCTRL_Servo", "") == "10.0");
    CHECK(ramp->GetSettings().Get("E_TEXTCTRL_EndValue", "") == "90.0");

    Effect* sine = f.Add("Servo", "E_VALUECURVE_Servo=Active=TRUE|Id=ID_VALUECURVE_Servo|Type=Sine|Min=0.00|Max=1000.00|P1=100.00|P2=900.00|RV=TRUE|");
    se->adjustSettings("2024.1", sine, false);
    CHECK(sine->GetSettings().Contains("E_VALUECURVE_Servo"));

    Effect* startOnly = f.Add("Servo", "E_TEXTCTRL_Servo=33.0");
    se->adjustSettings("2024.1", startOnly, false);
    CHECK(startOnly->GetSettings().Get("E_TEXTCTRL_EndValue", "") == "33.0");
    Effect* neither = f.Add("Servo", "");
    se->adjustSettings("2024.1", neither, false);
    CHECK(neither->GetSettings().Get("E_TEXTCTRL_EndValue", "") == "0");
}

TEST_CASE("Servo split hands the midpoint to both halves", "[effects][media]") {
    Fx f(Dmx("G", "DmxGeneral", "DmxChannelCount=\"2\""));
    auto* se = f.Get("Servo");
    Effect* a = f.Add("Servo", "E_TEXTCTRL_Servo=0.0,E_TEXTCTRL_EndValue=100.0", {}, 0, 250);
    Effect* b = f.Add("Servo", "E_TEXTCTRL_Servo=0.0,E_TEXTCTRL_EndValue=100.0", {}, 250, 1000);
    se->AdjustSettingsAfterSplit(a, b);
    CHECK(std::strtod(a->GetSettings().Get("E_TEXTCTRL_EndValue", "").c_str(), nullptr) == Catch::Approx(25.0));
    CHECK(std::strtod(b->GetSettings().Get("E_TEXTCTRL_Servo", "").c_str(), nullptr) == Catch::Approx(25.0));
    CHECK(a->GetSettings().Get("E_TOGGLEBUTTON_End", "") == "1");
    CHECK(b->GetSettings().Get("E_TOGGLEBUTTON_Start", "") == "1");
}

TEST_CASE("Servo draws its position into the background display list", "[effects][media]") {
    Fx f(Dmx("G", "DmxGeneral", "DmxChannelCount=\"2\""));
    Effect* e = f.Add("Servo", "E_TEXTCTRL_Servo=50.0,E_TEXTCTRL_EndValue=50.0", { { "E_CHOICE_Channel", f.model->GetNodeName(0) } });
    const bool was = Effect::AreBackgroundDisplayListsEnabled();
    Effect::EnableBackgroundDisplayLists(true);
    f.RunDmx(e, Range(0, 19));
    Effect::EnableBackgroundDisplayLists(was);
    CHECK(e->GetBackgroundDisplayList().size() == 20 * 6);
}

// ================================================================== Moving Head

namespace {
// Home is mid travel so both positive and negative angles map inside the motor range.
const char* kMhChildren = "<PanMotor ChannelCoarse=\"1\" ChannelFine=\"2\" RangeOfMotion=\"540\" OrientHome=\"270\"/><TiltMotor ChannelCoarse=\"3\" ChannelFine=\"4\" RangeOfMotion=\"270\" OrientHome=\"135\"/>";

std::string MovingHead(const std::string& fixture = "MH1") {
    return Dmx("MH", "DmxMovingHead",
               "DmxChannelCount=\"12\" DmxFixture=\"" + fixture + "\" DmxColorType=\"0\" DmxRedChannel=\"5\" DmxGreenChannel=\"6\" DmxBlueChannel=\"7\" MhDimmerChannel=\"8\" DmxShutterChannel=\"9\" DmxShutterOnValue=\"200\"",
               kMhChildren);
}

int Cmd16(const Frames& fr, size_t i, int coarse) { return fr.ch(i, coarse) * 256 + fr.ch(i, coarse + 1); }
} // namespace

TEST_CASE("Moving head pan and tilt become motor commands", "[effects][media]") {
    Fx f(MovingHead());
    auto* mh = dynamic_cast<DmxMovingHead*>(f.model);
    REQUIRE(mh != nullptr);
    Effect* e = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Pan: 45.0;Tilt: -20.0;Heads: 1" } });
    Frames fr = f.RunDmx(e, { 0, 10 });
    const int pan = mh->GetPanMotor()->ConvertPostoCmd(-45.0f);
    const int tilt = mh->GetTiltMotor()->ConvertPostoCmd(20.0f);
    for (size_t i = 0; i < 2; ++i) {
        CHECK(Cmd16(fr, i, 1) == pan);
        CHECK(Cmd16(fr, i, 3) == tilt);
        CHECK(fr.ch(i, 5) == 0); // no colour command
    }
    Effect* neg = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Pan: -45.0;Tilt: 0.0;Heads: 1" } });
    Frames fn = f.RunDmx(neg, { 0 });
    CHECK(Cmd16(fn, 0, 1) == mh->GetPanMotor()->ConvertPostoCmd(45.0f));
    CHECK(Cmd16(fn, 0, 1) != Cmd16(fr, 0, 1));
    // Opposite pans land symmetrically either side of home.
    const int home = mh->GetPanMotor()->ConvertPostoCmd(0.0f);
    CHECK(home > 30000);
    CHECK(home < 35000);
    CHECK(std::abs((Cmd16(fn, 0, 1) - home) + (Cmd16(fr, 0, 1) - home)) <= 2);
    CHECK(Cmd16(fn, 0, 3) == mh->GetTiltMotor()->ConvertPostoCmd(0.0f));

    // Settings for another fixture slot are ignored by this head.
    Effect* other = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH2_Settings", "Pan: 45.0;Tilt: 10.0;Heads: 2" } });
    Frames fo = f.RunDmx(other, { 0 });
    CHECK(fo.lit(0) == 0);
}

TEST_CASE("Moving head colour, dimmer and shutter channels", "[effects][media]") {
    Fx f(MovingHead());
    Effect* e = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Color: 0.0,1.0,1.0;Dimmer: 0.0,0.0,1.0,1.0;Shutter: On;Heads: 1" } });
    Frames fr = f.RunDmx(e, Range(0, 19));
    for (size_t i = 0; i < fr.f.size(); ++i) {
        CHECK(fr.ch(i, 5) == 255);
        CHECK(fr.ch(i, 6) == 0);
        CHECK(fr.ch(i, 7) == 0);
        CHECK(fr.ch(i, 9) == 200);
        if (i > 0) CHECK(fr.ch(i, 8) >= fr.ch(i - 1, 8));
    }
    CHECK(fr.ch(0, 8) <= 5);
    CHECK(fr.ch(19, 8) >= 240);
    // No pan or tilt command means the motor channels are left alone.
    CHECK(Cmd16(fr, 0, 1) == 0);

    // Two colours blend from the first to the second across the effect.
    Effect* blend = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Color: 0.0,1.0,1.0,0.6666667,1.0,1.0;Heads: 1" } });
    Frames fb = f.RunDmx(blend, { 0, 10, 19 });
    CHECK(fb.ch(0, 5) == 255);
    CHECK(fb.ch(0, 7) == 0);
    CHECK(fb.ch(1, 5) > 50);
    CHECK(fb.ch(1, 7) > 50);
    CHECK(fb.ch(2, 5) < 30);
    CHECK(fb.ch(2, 7) > 225);
}

TEST_CASE("Moving head colour wheel picks wheel slots and pulses the shutter", "[effects][media]") {
    Fx f(Dmx("MH", "DmxMovingHeadAdv",
             "DmxChannelCount=\"20\" DmxFixture=\"MH1\" DmxColorType=\"1\" DmxColorWheelChannel=\"9\" DmxDimmerChannel=\"10\" DmxColorWheelDelay=\"100\" "
             "DmxColorWheelDMX0=\"5\" DmxColorWheelColor0=\"#FF0000\" DmxColorWheelDMX1=\"15\" DmxColorWheelColor1=\"#00FF00\" DmxColorWheelDMX2=\"25\" DmxColorWheelColor2=\"#0000FF\" "
             "DmxShutterChannel=\"11\" DmxShutterOnValue=\"255\"",
             kMhChildren));
    REQUIRE(f.model->GetNodeCount() == 20);
    Effect* e = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Wheel: 0.3333333,1.0,1.0,0.6666667,1.0,1.0;AutoShutter: On;Heads: 1" } });
    Frames fr = f.RunDmx(e, Range(0, 19));
    // First half green, second half blue.
    CHECK(fr.ch(2, 9) == 15);
    CHECK(fr.ch(8, 9) == 15);
    CHECK(fr.ch(12, 9) == 25);
    CHECK(fr.ch(19, 9) == 25);
    CHECK(fr.ch(5, 10) == 255);
    // Shutter starts closed, opens, closes while the wheel turns, and ends open.
    CHECK(fr.ch(0, 11) == 0);
    CHECK(fr.ch(5, 11) == 255);
    CHECK(fr.ch(10, 11) < 128);
    CHECK(fr.ch(19, 11) == 255);

    // Without Auto Shutter the shutter channel is left alone.
    Effect* plain = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Wheel: 0.0,1.0,1.0;Heads: 1" } });
    Frames fp = f.RunDmx(plain, { 0, 10 });
    CHECK(fp.ch(0, 9) == 5);
    CHECK(fp.ch(1, 9) == 5);
    CHECK(fp.ch(0, 11) == 0);
}

namespace {
// Pan/tilt on 1-4, RGB 5-7, dimmer 8, shutter 9 (closed 0-9, open 10-19, 1-20 Hz strobe 20-199),
// zoom 10 + fine 11, iris 12, focus 13, frost 14.
std::string BeamHead(const std::string& extra = "") {
    return Dmx("MH", "DmxMovingHead",
               "DmxChannelCount=\"16\" DmxFixture=\"MH1\" DmxColorType=\"0\" DmxRedChannel=\"5\" DmxGreenChannel=\"6\" DmxBlueChannel=\"7\" MhDimmerChannel=\"8\" "
               "DmxShutterChannel=\"9\" "
               "DmxShutterRangeType0=\"Closed\" DmxShutterRangeMin0=\"0\" DmxShutterRangeMax0=\"9\" "
               "DmxShutterRangeType1=\"Open\" DmxShutterRangeMin1=\"10\" DmxShutterRangeMax1=\"19\" "
               "DmxShutterRangeType2=\"Strobe\" DmxShutterRangeMin2=\"20\" DmxShutterRangeMax2=\"199\" DmxShutterRangeFrom2=\"1\" DmxShutterRangeTo2=\"20\" "
               "DmxZoomChannel=\"10\" DmxZoomFineChannel=\"11\" DmxIrisChannel=\"12\" DmxFocusChannel=\"13\" DmxFrostChannel=\"14\" " + extra,
               kMhChildren);
}
} // namespace

TEST_CASE("Moving head zoom, iris, focus and frost write their channels", "[effects][media]") {
    Fx f(BeamHead());
    Effect* e = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Zoom: 100;Iris: 50;Focus: 25;Frost: 0;Heads: 1" } });
    Frames fr = f.RunDmx(e, { 0, 10 });
    for (size_t i = 0; i < 2; ++i) {
        CHECK(fr.ch(i, 10) == 255); // widest zoom, 16 bit
        CHECK(fr.ch(i, 11) == 255);
        CHECK(fr.ch(i, 12) == 142); // 50% open on a 100 -> 10 iris
        CHECK(fr.ch(i, 13) == 64);
        CHECK(fr.ch(i, 14) == 0);
    }
    // a feature the effect doesn't set is left alone
    Effect* only = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Zoom: 0;Heads: 1" } });
    Frames fo = f.RunDmx(only, { 0 });
    CHECK(fo.ch(0, 10) == 0);
    CHECK(fo.ch(0, 11) == 0);
    CHECK(fo.ch(0, 12) == 0);
    // only the shutter, held at the start of its Open range
    CHECK(fo.ch(0, 9) == 10);
    CHECK(fo.lit(0) == 1);
}

TEST_CASE("Moving head zoom value curve sweeps the beam", "[effects][media]") {
    Fx f(BeamHead());
    Effect* e = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings",
        "Zoom VC: Active=TRUE|Id=ID_VALUECURVE_MHZoom|Type=Ramp|Min=0.00|Max=100.00|P1=0.00|P2=100.00|;Heads: 1" } });
    Frames fr = f.RunDmx(e, Range(0, 19));
    CHECK(fr.ch(0, 10) <= 10);
    CHECK(fr.ch(19, 10) >= 240);
    for (size_t i = 1; i < fr.f.size(); ++i) {
        CHECK(fr.ch(i, 10) * 256 + fr.ch(i, 11) >= fr.ch(i - 1, 10) * 256 + fr.ch(i - 1, 11));
    }
}

TEST_CASE("Moving head strobe rate picks a value in the strobe range", "[effects][media]") {
    Fx f(BeamHead());
    auto* mh = dynamic_cast<DmxMovingHead*>(f.model);
    REQUIRE(mh != nullptr);
    Effect* e = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Strobe: 10.0;Heads: 1" } });
    Frames fr = f.RunDmx(e, { 0, 10 });
    CHECK(fr.ch(0, 9) == mh->GetShutterAbility()->GetStrobeValue(10.0f));
    CHECK(fr.ch(0, 9) == 105);
    CHECK(fr.ch(1, 9) == 105);
    // 0 Hz holds the shutter open
    Effect* open = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Strobe: 0.0;Heads: 1" } });
    CHECK(f.RunDmx(open, { 0 }).ch(0, 9) == 10);
    // a strobe value curve can ramp from open into a strobe
    Effect* vc = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings",
        "Strobe VC: Active=TRUE|Id=ID_VALUECURVE_MHStrobe|Type=Ramp|Min=0.00|Max=500.00|P1=0.00|P2=500.00|;Heads: 1" } });
    Frames fv = f.RunDmx(vc, { 0, 4, 19 }); // 0 Hz, about 10 Hz, past the fixture's 20 Hz
    CHECK(fv.ch(0, 9) == 10);
    CHECK(fv.ch(1, 9) >= 20);
    CHECK(fv.ch(1, 9) < 199);
    CHECK(fv.ch(2, 9) == 199); // faster than the fixture goes: its fastest
    // Strobe wins over Shutter: On
    Effect* both = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Shutter: On;Strobe: 20.0;Heads: 1" } });
    CHECK(f.RunDmx(both, { 0 }).ch(0, 9) == 199);
}

TEST_CASE("Moving head colour does not undo the effect's beam settings", "[effects][media]") {
    // a fixed iris value and an On Value the shutter would otherwise be held at
    Fx f(BeamHead("DmxShutterOnValue=\"15\" DmxPresetChannel0=\"12\" DmxPresetValue0=\"33\" DmxPresetDesc0=\"Iris\""));
    for (const std::string color : { "Color: 0.0,1.0,1.0;", "Wheel: 0.0,1.0,1.0;", "" }) {
        Effect* e = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", color + "Strobe: 10.0;Iris: 50;Heads: 1" } });
        Frames fr = f.RunDmx(e, { 0, 10 });
        for (size_t i = 0; i < 2; ++i) {
            INFO(color << " frame " << i);
            CHECK(fr.ch(i, 9) == 105);
            CHECK(fr.ch(i, 12) == 142);
        }
    }
    // what the effect doesn't set keeps the model's fixed values
    Effect* plain = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Color: 0.0,1.0,1.0;Heads: 1" } });
    Frames fp = f.RunDmx(plain, { 0 });
    CHECK(fp.ch(0, 9) == 15);
    CHECK(fp.ch(0, 12) == 33);
    CHECK(fp.ch(0, 5) == 255);
}

TEST_CASE("Moving head Shutter On uses the first Open range without an On Value", "[effects][media]") {
    Fx f(BeamHead());
    Effect* e = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Shutter: On;Heads: 1" } });
    CHECK(f.RunDmx(e, { 0 }).ch(0, 9) == 10);
}

TEST_CASE("Moving head strobe on a model without strobe ranges does nothing", "[effects][media]") {
    Fx f(MovingHead());
    Effect* e = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Shutter: On;Strobe: 10.0;Heads: 1" } });
    // Shutter: On is still honoured
    CHECK(f.RunDmx(e, { 0 }).ch(0, 9) == 200);
    auto warnings = f.Get("Moving Head")->CheckEffectSettings(e->GetSettings(), nullptr, f.model, e, false);
    bool found = false;
    for (const auto& w : warnings) {
        if (w.find("no Strobe shutter range") != std::string::npos) found = true;
    }
    CHECK(found);
}

TEST_CASE("Moving head check flags beam features the model lacks", "[effects][media]") {
    Fx f(MovingHead());
    Effect* e = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Zoom: 50;Frost VC: Active=TRUE|Id=ID_VALUECURVE_MHFrost|Type=Flat|Min=0.00|Max=100.00|P1=20.00|;Heads: 1" } });
    auto warnings = f.Get("Moving Head")->CheckEffectSettings(e->GetSettings(), nullptr, f.model, e, false);
    int zoom = 0, frost = 0, iris = 0;
    for (const auto& w : warnings) {
        if (w.find("sets Zoom") != std::string::npos) ++zoom;
        if (w.find("sets Frost") != std::string::npos) ++frost;
        if (w.find("sets Iris") != std::string::npos) ++iris;
    }
    CHECK(zoom == 1);
    CHECK(frost == 1);
    CHECK(iris == 0);

    // a model that has them gets no warning
    Fx g(BeamHead());
    Effect* ok = g.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Zoom: 50;Strobe: 5;Heads: 1" } });
    CHECK(g.Get("Moving Head")->CheckEffectSettings(ok->GetSettings(), nullptr, g.model, ok, false).empty());
}

TEST_CASE("Moving head effect settings override the model's fixed channel values", "[effects][media]") {
    Fx f(BeamHead("DmxPresetChannel0=\"12\" DmxPresetValue0=\"33\""));
    Effect* none = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Pan: 0.0;Heads: 1" } });
    CHECK(f.RunDmx(none, { 0 }).ch(0, 12) == 33);
    Effect* iris = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Iris: 100;Heads: 1" } });
    CHECK(f.RunDmx(iris, { 0 }).ch(0, 12) == 0);
}

// The basic moving head's fixed Shutter On Value used to be applied after the
// effect, so it overwrote Auto Shutter's pulse (and would overwrite a strobe).
TEST_CASE("Basic moving head auto shutter is not overwritten by the On Value", "[effects][media]") {
    Fx f(Dmx("MH", "DmxMovingHead",
             "DmxChannelCount=\"20\" DmxFixture=\"MH1\" DmxColorType=\"1\" DmxColorWheelChannel=\"9\" DmxDimmerChannel=\"10\" DmxColorWheelDelay=\"100\" "
             "DmxColorWheelDMX0=\"5\" DmxColorWheelColor0=\"#FF0000\" DmxColorWheelDMX1=\"15\" DmxColorWheelColor1=\"#00FF00\" DmxColorWheelDMX2=\"25\" DmxColorWheelColor2=\"#0000FF\" "
             "DmxShutterChannel=\"11\" DmxShutterOnValue=\"255\"",
             kMhChildren));
    Effect* e = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Wheel: 0.3333333,1.0,1.0,0.6666667,1.0,1.0;AutoShutter: On;Heads: 1" } });
    Frames fr = f.RunDmx(e, Range(0, 19));
    CHECK(fr.ch(0, 11) == 0);
    CHECK(fr.ch(10, 11) < 128);
    CHECK(fr.ch(19, 11) == 255);
}

TEST_CASE("Moving head pattern moves the head and repeats per cycle", "[effects][media]") {
    Fx f(MovingHead());
    Effect* e = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Pattern: Circle;PatternWidth: 30;PatternHeight: 20;Cycles: 2;Heads: 1" } });
    Frames fr = f.RunDmx(e, Range(0, 19));
    std::set<int> pans;
    for (size_t i = 0; i < fr.f.size(); ++i) pans.insert(Cmd16(fr, i, 1));
    CHECK(pans.size() > 5);
    CHECK(fr.f[0] == fr.f[10]); // two cycles over 20 frames
    CHECK(fr.f[3] == fr.f[13]);

    // Ignoring tilt keeps the tilt motor still while the pattern pans.
    Effect* ig = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Pattern: Circle;Tilt: 5.0;IgnoreTilt: 1;Heads: 1" } });
    Frames fi = f.RunDmx(ig, { 0, 5, 10, 15 });
    CHECK(Cmd16(fi, 0, 3) == Cmd16(fi, 1, 3));
    CHECK(Cmd16(fi, 0, 3) == Cmd16(fi, 3, 3));
    CHECK(Cmd16(fi, 0, 1) != Cmd16(fi, 1, 1));
}

TEST_CASE("Moving head accepts every command type", "[effects][media]") {
    Fx f(MovingHead());
    const std::string ramp = "Active=TRUE|Id=ID_VALUECURVE_MHPan|Type=Ramp|Min=-1800.00|Max=1800.00|P1=-450.00|P2=450.00|RV=TRUE|";
    const std::string flat = "Active=TRUE|Id=ID_X|Type=Flat|Min=0.00|Max=100.00|P1=10.00|RV=TRUE|";
    const std::vector<std::string> cmds = {
        "Pan VC: " + ramp + ";Tilt VC: " + ramp + ";Heads: 1",
        "Pan: 10;PanOffset VC: " + ramp + ";TiltOffset VC: " + ramp + ";Heads: 1,2,3",
        "Pan: 10;Tilt: 5;PanOffset: 10;TiltOffset: 5;Groupings: 2;Heads: 1,2,3,4",
        "Pan: 10;Groupings VC: Active=TRUE|Id=ID_G|Type=Flat|Min=1.00|Max=6.00|P1=2.00|RV=TRUE|;Heads: 1,2",
        "Path: 0.5,0.5@L1.0,0.5;TimeOffset: 10;PathScale: 1;Heads: 1",
        "Path: 0.5,0.5@L1.0,0.5;TimeOffset VC: " + flat + ";PathScale VC: " + flat + ";IgnorePan: 1;Heads: 1",
        "Pattern: Lissajous;PatternXFreq: 3;PatternYFreq: 2;PatternXPhase: 45;PatternYPhase: 10;PatternRotation: 30;PatternXOffset: 5;PatternYOffset: 5;PatternStartOffset: 90;PatternPhaseOffset: 45;Heads: 1",
        "Pattern: Square;PatternRotation VC: Active=TRUE|Id=ID_R|Type=Ramp|Min=0.00|Max=360.00|P1=0.00|P2=360.00|RV=TRUE|;Heads: 1",
    };
    for (const auto& c : cmds) {
        INFO(c);
        Effect* e = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", c } });
        Frames fr = f.RunDmx(e, { 0, 7, 19 });
        CHECK(fr.lit(0) + fr.lit(1) + fr.lit(2) > 0);
        Frames again = f.RunDmx(e, { 0, 7, 19 });
        CHECK(fr.f == again.f);
    }
    // A pan value curve sweeps across the effect.
    Effect* sweep = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", cmds[0] } });
    Frames fs = f.RunDmx(sweep, { 0, 19 });
    CHECK(Cmd16(fs, 0, 1) != Cmd16(fs, 1, 1));
}

TEST_CASE("Moving head effect only renders on moving head models", "[effects][media]") {
    Fx f(Dmx("G", "DmxGeneral", "DmxChannelCount=\"8\""));
    Effect* e = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Pan: 45.0;Tilt: 10.0;Heads: 1" } });
    Frames fr = f.RunDmx(e, { 0 });
    CHECK(fr.lit(0) == 0);
}

TEST_CASE("Moving head commands without a value do not throw", "[effects][media]") {
    auto split = [](const std::string& cmd) {
        std::string type = "old", value = "old";
        MovingHeadEffect::SplitCommand(cmd, type, value);
        return std::make_pair(type, value);
    };
    using P = std::pair<std::string, std::string>;
    CHECK(split("Pan: 10.0") == P("Pan", "10.0"));
    CHECK(split("Pan:10.0") == P("Pan", "10.0"));
    CHECK(split("Gobo1: a: b") == P("Gobo1", "a: b"));
    CHECK(split("Pan: ") == P("Pan", ""));
    CHECK(split("Pan:") == P("Pan", ""));
    CHECK(split("Pan") == P("Pan", ""));
    CHECK(split("") == P("", ""));

    float pan = 0, tilt = 0;
    REQUIRE(MovingHeadEffect::GetHeadStartPosition("Pan:;Tilt: 20;Heads: 1", 1, 0, 1000, pan, tilt));
    CHECK(pan == Catch::Approx(0.0f));
    CHECK(tilt == Catch::Approx(20.0f));

    Fx f(MovingHead());
    Effect* e = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Cycles:;Pan: 45.0;Tilt:;Heads: 1" } });
    CHECK_NOTHROW(f.RunDmx(e, { 0 }));
}

TEST_CASE("Moving head head position spreads heads around the centre", "[effects][media]") {
    float pan = 0, tilt = 0;
    REQUIRE(MovingHeadEffect::GetHeadStartPosition("Pan: 10;Tilt: 20;PanOffset: 6;TiltOffset: 2;Heads: 1,2,3", 1, 0, 1000, pan, tilt));
    // Three heads centre on slot 2: slot 1 is one step left.
    CHECK(pan == Catch::Approx(4.0f));
    CHECK(tilt == Catch::Approx(18.0f));
    REQUIRE(MovingHeadEffect::GetHeadStartPosition("Pan: 10;Tilt: 20;PanOffset: 6;TiltOffset: 2;Heads: 1,2,3", 3, 0, 1000, pan, tilt));
    CHECK(pan == Catch::Approx(16.0f));
    CHECK(tilt == Catch::Approx(22.0f));
    // Groupings of two: heads 1 and 3 are both slot 1.
    REQUIRE(MovingHeadEffect::GetHeadStartPosition("Pan: 0;PanOffset: 10;Groupings: 2;Heads: 1,2,3,4", 3, 0, 1000, pan, tilt));
    CHECK(pan == Catch::Approx(-5.0f));
    REQUIRE(MovingHeadEffect::GetHeadStartPosition("Pan: 0;PanOffset: 10;Groupings: 2;Heads: 1,2,3,4", 4, 0, 1000, pan, tilt));
    CHECK(pan == Catch::Approx(5.0f));

    CHECK_FALSE(MovingHeadEffect::GetHeadStartPosition("Color: 0,1,1;Heads: 1", 1, 0, 1000, pan, tilt));
    REQUIRE(MovingHeadEffect::GetHeadStartPosition("Pattern: Circle;PatternWidth: 30;PatternHeight: 20;Heads: 1", 1, 0, 1000, pan, tilt));
    // Circle starts at the top: x = cos(pi/2) = 0, y = cos(0) = 1.
    CHECK(pan == Catch::Approx(0.0f).margin(0.01));
    CHECK(tilt == Catch::Approx(20.0f));
    REQUIRE(MovingHeadEffect::GetHeadStartPosition("Path: 0.5,0.5;L1.0,0.5;Heads: 1", 1, 0, 1000, pan, tilt) == false);
    // The '@' separator stands in for ';' inside a path.
    REQUIRE(MovingHeadEffect::GetHeadStartPosition("Pan: 0;Path: 1.0,0.5@L0.5,0.5;Heads: 1", 1, 0, 1000, pan, tilt));
    CHECK(pan == Catch::Approx(90.0f).margin(0.01));
    CHECK(tilt == Catch::Approx(45.0f).margin(0.01));
    const std::string ramp = "Active=TRUE|Id=ID_X|Type=Ramp|Min=-1800.00|Max=1800.00|P1=-300.00|P2=300.00|RV=TRUE|";
    REQUIRE(MovingHeadEffect::GetHeadStartPosition("Pan VC: " + ramp + ";Tilt VC: " + ramp + ";PanOffset VC: " + ramp + ";TiltOffset VC: " + ramp +
                                                       ";Groupings VC: Active=TRUE|Id=ID_G|Type=Flat|Min=1.00|Max=6.00|P1=1.00|RV=TRUE|;TimeOffset VC: " + ramp +
                                                       ";PathScale VC: " + ramp + ";PatternRotation VC: " + ramp + ";Heads: 1",
                                                   1, 0, 1000, pan, tilt));
    CHECK(pan == Catch::Approx(-30.0f));
    CHECK(tilt == Catch::Approx(-30.0f));
    REQUIRE(MovingHeadEffect::GetHeadStartPosition("Pattern: Eight;PatternWidth: 10;PatternHeight: 10;PatternXOffset: 1;PatternYOffset: 2;PatternRotation: 90;"
                                                   "PatternStartOffset: 0;PatternPhaseOffset: 0;PatternXFreq: 1;PatternYFreq: 1;PatternXPhase: 0;PatternYPhase: 0;"
                                                   "IgnorePan: 1;IgnoreTilt: 1;TimeOffset: 0;PathScale: 0;Pan: 3;Tilt: 4;Heads: 1",
                                                   1, 0, 1000, pan, tilt));
    CHECK(pan == Catch::Approx(3.0f));
    CHECK(tilt == Catch::Approx(4.0f));
}

TEST_CASE("Moving head pattern shapes", "[effects][media]") {
    const float pi = 3.14159265f;
    float x = 0, y = 0;
    MovingHeadEffect::CalculatePatternPoint("Square", 0.0f, 0, 0, 0, 0, x, y);
    CHECK(x == Catch::Approx(-1.0f));
    CHECK(y == Catch::Approx(1.0f));
    MovingHeadEffect::CalculatePatternPoint("Square", pi * 0.75f, 0, 0, 0, 0, x, y);
    CHECK(x == Catch::Approx(1.0f));
    CHECK(y == Catch::Approx(0.0f).margin(1e-4));
    MovingHeadEffect::CalculatePatternPoint("Square", pi * 1.25f, 0, 0, 0, 0, x, y);
    CHECK(x == Catch::Approx(0.0f).margin(1e-4));
    CHECK(y == Catch::Approx(-1.0f));
    MovingHeadEffect::CalculatePatternPoint("Square", pi * 1.75f, 0, 0, 0, 0, x, y);
    CHECK(x == Catch::Approx(-1.0f));
    CHECK(y == Catch::Approx(0.0f).margin(1e-4));
    const float quads[4] = { 0.25f, 0.75f, 1.25f, 1.75f };
    const float tx[4] = { 1, 1, -1, -1 };
    const float ty[4] = { 1, -1, -1, 1 };
    for (int i = 0; i < 4; ++i) {
        MovingHeadEffect::CalculatePatternPoint("SquareTrue", pi * quads[i], 0, 0, 0, 0, x, y);
        CHECK(x == tx[i]);
        CHECK(y == ty[i]);
    }
    MovingHeadEffect::CalculatePatternPoint("SquareChoppy", 0.1f, 0, 0, 0, 0, x, y);
    CHECK(x == 1.0f);
    CHECK(y == 0.0f);
    MovingHeadEffect::CalculatePatternPoint("Line2", pi, 0, 0, 0, 0, x, y);
    CHECK(x == Catch::Approx(0.0f).margin(1e-5));
    CHECK(y == x);
    MovingHeadEffect::CalculatePatternPoint("Line", 0.5f, 0, 0, 0, 0, x, y);
    CHECK(x == y);
    MovingHeadEffect::CalculatePatternPoint("Diamond", 0.0f, 0, 0, 0, 0, x, y);
    CHECK(x == Catch::Approx(0.0f).margin(1e-5));
    CHECK(y == Catch::Approx(1.0f));
    MovingHeadEffect::CalculatePatternPoint("Leaf", 0.0f, 0, 0, 0, 0, x, y);
    CHECK(x == Catch::Approx(0.0f).margin(1e-5));
    CHECK(y == Catch::Approx(1.0f));
    MovingHeadEffect::CalculatePatternPoint("Eight", 0.0f, 0, 0, 0, 0, x, y);
    CHECK(x == Catch::Approx(0.0f).margin(1e-5));
    CHECK(y == Catch::Approx(1.0f));
    MovingHeadEffect::CalculatePatternPoint("Lissajous", 0.0f, 2, 3, pi / 2, 0, x, y);
    CHECK(x == Catch::Approx(0.0f).margin(1e-5));
    CHECK(y == Catch::Approx(1.0f));
    MovingHeadEffect::CalculatePatternPoint("Circle", pi / 2, 0, 0, 0, 0, x, y);
    CHECK(x == Catch::Approx(-1.0f));
    CHECK(y == Catch::Approx(0.0f).margin(1e-5));
}

TEST_CASE("Moving head path positions aim at the sketch", "[effects][media]") {
    float pan = 0, tilt = 0;
    MovingHeadEffect::CalculatePathPositions(true, true, pan, tilt, 0, 0, 0, 1.0, "0.5,0.5;L1.0,0.5");
    CHECK(pan == Catch::Approx(90.0f).margin(0.01));
    CHECK(tilt == Catch::Approx(45.0f).margin(0.01));
    pan = 0;
    tilt = 0;
    MovingHeadEffect::CalculatePathPositions(true, true, pan, tilt, 0, 0, 0, 1.0, "0.5,0.5;L0.0,0.5");
    CHECK(pan == Catch::Approx(-90.0f).margin(0.01));
    CHECK(tilt == Catch::Approx(45.0f).margin(0.01));
    pan = 0;
    tilt = 0;
    MovingHeadEffect::CalculatePathPositions(true, true, pan, tilt, 0, 0, 0, 1.0, "0.5,0.5;L0.5,0.0");
    CHECK(pan == Catch::Approx(0.0f).margin(0.01));
    CHECK(tilt == Catch::Approx(45.0f).margin(0.01));
    // Pointing behind the fixture folds the pan back to the front and flips the tilt.
    pan = 0;
    tilt = 0;
    MovingHeadEffect::CalculatePathPositions(true, true, pan, tilt, 0, 0, 0, 1.0, "0.5,0.5;L0.75,1.0");
    CHECK(pan < 90.0f);
    CHECK(pan > -90.0f);
    CHECK(tilt < 0.0f);
    // A negative scale shrinks the path; ignoring both axes leaves the inputs alone.
    float p2 = 0, t2 = 0;
    MovingHeadEffect::CalculatePathPositions(true, true, p2, t2, 0, -2, 0, 1.0, "0.5,0.5;L1.0,0.5");
    CHECK(t2 < 45.0f);
    CHECK(t2 > 0.0f);
    float p3 = 7, t3 = 8;
    MovingHeadEffect::CalculatePathPositions(false, false, p3, t3, 50, 0, 3, 0.5, "0.5,0.5;L1.0,0.5");
    CHECK(p3 == 7.0f);
    CHECK(t3 == 8.0f);
    float p4 = 7, t4 = 8;
    MovingHeadEffect::CalculatePathPositions(true, true, p4, t4, 0, 0, 0, 0.5, "");
    CHECK(p4 == 7.0f);
    CHECK(t4 == 8.0f);
}

TEST_CASE("Moving head remap moves settings to the model's own fixture slot", "[effects][media]") {
    Fx f(MovingHead("MH3"));
    SettingsMap s;
    s["E_TEXTCTRL_MH1_Settings"] = "Pan: 10.0;Heads: 1;Tilt: 5.0";
    s["E_TEXTCTRL_MH6_Settings"] = "Pan: 99.0;Heads: 6";
    MovingHeadEffect::RemapSingleFixtureSettings(s, f.model);
    CHECK(s.Get("E_TEXTCTRL_MH3_Settings", "") == "Pan: 10.0;Heads: 3;Tilt: 5.0");
    CHECK(s.Get("E_TEXTCTRL_MH1_Settings", "x") == "");
    CHECK(s.Get("E_TEXTCTRL_MH6_Settings", "x") == "");

    SettingsMap ok;
    ok["E_TEXTCTRL_MH3_Settings"] = "Pan: 1.0;Heads: 3";
    ok["E_TEXTCTRL_MH5_Settings"] = "Pan: 2.0;Heads: 5";
    MovingHeadEffect::RemapSingleFixtureSettings(ok, f.model);
    CHECK(ok.Get("E_TEXTCTRL_MH3_Settings", "") == "Pan: 1.0;Heads: 3");
    CHECK(ok.Get("E_TEXTCTRL_MH5_Settings", "x") == "");
    CHECK_FALSE(ok.Contains("E_TEXTCTRL_MH2_Settings"));

    SettingsMap untouched;
    untouched["E_TEXTCTRL_MH1_Settings"] = "Pan: 1.0;Heads: 1";
    MovingHeadEffect::RemapSingleFixtureSettings(untouched, nullptr);
    Fx g(Dmx("G", "DmxGeneral", "DmxChannelCount=\"4\""));
    MovingHeadEffect::RemapSingleFixtureSettings(untouched, g.model);
    CHECK(untouched.Get("E_TEXTCTRL_MH1_Settings", "") == "Pan: 1.0;Heads: 1");

    // Loading an old file runs the remap through adjustSettings.
    auto* me = f.Get("Moving Head");
    CHECK(me->needToAdjustSettings("2026.1"));
    Effect* e = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Pan: 10.0;Heads: 1" } });
    me->adjustSettings("2026.1", e, false);
    CHECK(e->GetSettings().Get("E_TEXTCTRL_MH3_Settings", "") == "Pan: 10.0;Heads: 3");
    Frames fr = f.RunDmx(e, { 0 });
    auto* mh = dynamic_cast<DmxMovingHead*>(f.model);
    CHECK(Cmd16(fr, 0, 1) == mh->GetPanMotor()->ConvertPostoCmd(-10.0f));

    CHECK(me->CheckEffectSettings(e->GetSettings(), nullptr, f.model, e, false).empty());
    e->GetSettings()["E_CHOICE_Servo_TimingTrack"] = "T1";
    me->RenameTimingTrack("T1", "T2", e);
    CHECK(e->GetSettings().Get("E_CHOICE_Servo_TimingTrack", "") == "T2");
    auto* mhe = dynamic_cast<MovingHeadEffect*>(me);
    REQUIRE(mhe != nullptr);
    CHECK(mhe->GetSettingVCMin("E_VALUECURVE_MHPan") == MOVING_HEAD_MIN);
    CHECK(mhe->GetSettingVCMin("E_VALUECURVE_MHGroupings") == MOVING_HEAD_GROUP_MIN);
    CHECK(mhe->GetSettingVCMax("E_VALUECURVE_MHGroupings") == MOVING_HEAD_GROUP_MAX);
    CHECK(mhe->GetSettingVCMax("E_VALUECURVE_MHPathScale") == MOVING_HEAD_SCALE_MAX);
    CHECK(mhe->GetSettingVCDivisor("E_VALUECURVE_MHTimeOffset") == MOVING_HEAD_DIVISOR);
}

TEST_CASE("Moving head effect renders through the engine on each head", "[effects][media]") {
    TempDir dir;
    FixFileReset reset;
    EnsureLoggers();
    auto head = [](const std::string& name, int start, const std::string& fixture) {
        return "<model name=\"" + name + "\" DisplayAs=\"DmxMovingHead\" StartChannel=\"" + std::to_string(start) +
               "\" StringType=\"Single Color White\" DmxChannelCount=\"8\" DmxFixture=\"" + fixture + "\" DmxRedChannel=\"5\" DmxGreenChannel=\"6\" DmxBlueChannel=\"7\">" +
               kMhChildren + "</model>";
    };
    dir.Write("xlights_networks.xml", "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xrgb version=\"2\"/>\n");
    dir.Write("xlights_rgbeffects.xml", "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xrgb>\n<models>\n" + head("A", 1, "MH1") + head("B", 9, "MH2") +
                                            "\n</models>\n<modelGroups>\n<modelGroup name=\"Heads\" models=\"A,B\" layout=\"minimalGrid\" GridSize=\"400\"/>\n</modelGroups>\n</xrgb>\n");
    // Commas inside a setting value are stored escaped in the EffectDB.
    const std::string mh = "Pan: 20.0;Tilt: 0.0;Color: 0.0&comma;1.0&comma;1.0;Heads: 1&comma;2";
    const std::string settings = "B_CHOICE_BufferStyle=Per Model Default,E_TEXTCTRL_MH1_Settings=" + mh + ",E_TEXTCTRL_MH2_Settings=" +
                           "Pan: -20.0;Tilt: 0.0;Color: 0.6666667&comma;1.0&comma;1.0;Heads: 2";
    std::string xsq = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xsequence BaseChannel=\"0\" ChanCtrlBasic=\"0\" ChanCtrlColor=\"0\" FixedPointTiming=\"1\" ModelBlending=\"true\">"
                      "<head><version>2026.20</version><mediaFile></mediaFile><sequenceTiming>50 ms</sequenceTiming><sequenceType>Animation</sequenceType><sequenceDuration>0.500</sequenceDuration></head>"
                      "<DisplayElements><Element collapsed=\"0\" type=\"model\" name=\"Heads\" visible=\"1\"/></DisplayElements>"
                      "<EffectDB><Effect>" + settings + "</Effect></EffectDB><ColorPalettes><ColorPalette>C_BUTTON_Palette1=#FFFFFF,C_CHECKBOX_Palette1=1</ColorPalette></ColorPalettes>"
                      "<ElementEffects><Element type=\"model\" name=\"Heads\"><EffectLayer><Effect ref=\"0\" name=\"Moving Head\" startTime=\"0\" endTime=\"500\" palette=\"0\"/></EffectLayer></Element></ElementEffects></xsequence>";
    std::string path = dir.Write("seq.xsq", xsq);
    HeadlessRenderContext ctx;
    REQUIRE(ctx.LoadShowFolder(dir.path.string()));
    REQUIRE(ctx.OpenSequence(path));
    REQUIRE(ctx.RenderAndWait(60000));
    auto* a = dynamic_cast<DmxMovingHead*>(ctx.AllModels["A"]);
    auto* b = dynamic_cast<DmxMovingHead*>(ctx.AllModels["B"]);
    REQUIRE(a != nullptr);
    REQUIRE(b != nullptr);
    auto& sd = ctx._seqData;
    REQUIRE(sd.NumFrames() >= 5);
    REQUIRE(sd.NumChannels() >= 16);
    const int panB = b->GetPanMotor()->ConvertPostoCmd(20.0f);
    for (unsigned int fidx = 0; fidx < 5; ++fidx) {
        INFO("frame " << fidx);
        // Each head renders its own fixture slot: A red at pan 20, B blue at pan -20.
        CHECK(sd[fidx][0] * 256 + sd[fidx][1] == a->GetPanMotor()->ConvertPostoCmd(-20.0f));
        CHECK(sd[fidx][4] == 255);
        CHECK(sd[fidx][6] == 0);
        CHECK(sd[fidx][8] * 256 + sd[fidx][9] == panB);
        CHECK(sd[fidx][12] == 0);
        CHECK(sd[fidx][14] == 255);
    }
}

TEST_CASE("Media effects move files from outside the show folder", "[effects][media]") {
    TempDir show;
    TempDir outside;
    FixFileReset reset;
    EnsureLoggers();
    show.Write("xlights_networks.xml", "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xrgb version=\"2\"/>\n");
    show.Write("xlights_rgbeffects.xml", "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xrgb><models/><modelGroups/></xrgb>\n");
    HeadlessRenderContext ctx;
    REQUIRE(ctx.LoadShowFolder(show.path.string()));
    const std::string out = outside.Write("f.bin", "x");
    const std::string in = show.Write("g.bin", "x");
    struct Case {
        const char* effect;
        const char* key;
    };
    for (const Case& c : { Case{ "Pictures", "E_TEXTCTRL_Pictures_Filename" }, Case{ "Glediator", "E_FILEPICKERCTRL_Glediator_Filename" }, Case{ "Video", "E_FILEPICKERCTRL_Video_Filename" } }) {
        INFO(c.effect);
        RenderableEffect* fx = ctx.effectManager.GetEffect(c.effect);
        REQUIRE(fx != nullptr);
        SettingsMap a;
        a[c.key] = out;
        CHECK(fx->CleanupFileLocations(&ctx, a));
        CHECK_FALSE(a[c.key].empty());
        SettingsMap b;
        b[c.key] = in;
        CHECK_FALSE(fx->CleanupFileLocations(&ctx, b));
        CHECK(b[c.key] == in);
        SettingsMap m;
        m[c.key] = outside.File("missing.bin");
        CHECK_FALSE(fx->CleanupFileLocations(&ctx, m));
    }
}

TEST_CASE("Servo uses Servo3d axis limits", "[effects][media]") {
    Fx f(Dmx("S", "DmxServo3d", "NumServos=\"2\" NumStatic=\"1\" NumMotion=\"2\" DmxChannelCount=\"4\" Bits16=\"1\"",
             "<Servo1 Channel=\"1\" MinLimit=\"100\" MaxLimit=\"300\"/><Servo2 Channel=\"3\" MinLimit=\"0\" MaxLimit=\"1000\"/>"));
    auto* sv = dynamic_cast<DmxServo3d*>(f.model);
    REQUIRE(sv != nullptr);
    Effect* e = f.Add("Servo", "E_TEXTCTRL_Servo=50.0,E_TEXTCTRL_EndValue=50.0", { { "E_CHOICE_Channel", f.model->GetNodeName(2) } });
    Frames fr = f.RunDmx(e, { 0 });
    const int lo = sv->GetAxis(1)->GetMinLimit();
    const int hi = sv->GetAxis(1)->GetMaxLimit();
    CHECK(Cmd16(fr, 0, 3) == (int)(uint16_t)(lo + (hi - lo) * 0.5f));
    CHECK(Cmd16(fr, 0, 1) == 0);
}

TEST_CASE("Video with an undecodable file reports it and paints red", "[effects][media]") {
    TempDir d;
    const std::string bad = d.Write("bad.mp4", std::string(4096, 'z'));
    auto has = [](const std::list<std::string>& l, const std::string& s) {
        return std::any_of(l.begin(), l.end(), [&](const std::string& x) { return x.find(s) != std::string::npos; });
    };
    Fx f("<model name=\"M\" DisplayAs=\"Matrix\" StartChannel=\"1\" NumStrings=\"1\" NodesPerString=\"64\" StrandsPerString=\"8\" StringType=\"RGB Nodes\"/>");
    auto* ve = f.Get("Video");
    Effect* e = f.Add("Video", "E_CHOICE_Video_DurationTreatment=Slow/Accelerate,E_TEXTCTRL_Video_Starttime=0.5", { { "E_FILEPICKERCTRL_Video_Filename", bad } });
    auto r = ve->CheckEffectSettings(e->GetSettings(), nullptr, f.model, e, false);
    CHECK(has(r, "could not be understood"));
    CHECK(has(r, "not under show directory"));
    Frames fr = f.Run(e, 4, 4, { 0, 1 });
    CHECK(AllColour(fr, 0, 255, 0, 0));
    CHECK(AllColour(fr, 1, 255, 0, 0));
    // Equal crops are widened by one percent rather than collapsing to nothing.
    Effect* crop = f.Add("Video", "E_SLIDER_Video_CropLeft=0,E_SLIDER_Video_CropRight=0,E_SLIDER_Video_CropTop=50,E_SLIDER_Video_CropBottom=50,E_TEXTCTRL_SampleSpacing=2",
                         { { "E_FILEPICKERCTRL_Video_Filename", bad } });
    Frames fc = f.Run(crop, 4, 4, { 0 });
    CHECK(AllColour(fc, 0, 255, 0, 0));

    ve->loadFiles(e);
    CHECK_FALSE(e->GetSettings().Get("E_FILEPICKERCTRL_Video_Filename", "").empty());
}

TEST_CASE("Video decode sizes skip models that cannot take video", "[effects][media]") {
    Fx f(Line("L", 10));
    const std::string file = "/no/such/dir/thin.mp4";
    f.Add("Video", "E_TEXTCTRL_Video_CropLeft=10", { { "E_FILEPICKERCTRL_Video_Filename", file } });
    f.Add("On", "");
    Fx other(Line("Other", 10));
    std::list<Model*> models{ nullptr, f.model, other.model };
    VideoDecodeSizeRegistry::Clear();
    VideoEffect::PrepareDecodeSizes(f.ctx._sequenceElements, models);
    int w = 0, h = 0;
    CHECK_FALSE(VideoDecodeSizeRegistry::GetMaxDecodeSize(file, w, h));
    VideoDecodeSizeRegistry::Clear();
}

// ================================================================== Moving Head song generator

TEST_CASE("Song generator needs bars and heads", "[effects][media]") {
    CHECK(MovingHeadSong::Generate({}, {}, 4).empty());
    CHECK(MovingHeadSong::Generate({ 0 }, {}, 4).empty());
    CHECK(MovingHeadSong::Generate({ 0, 1000 }, {}, 0).empty());
}

TEST_CASE("Song generator pools quiet bars into fanned beams with dark links", "[effects][media]") {
    MovingHeadSong::Params p;
    p.poolBars = 2;
    std::vector<long> bars = { 0, 2000, 4000, 6000, 8000 };
    auto out = MovingHeadSong::Generate(bars, {}, 3, p);
    // Four bars < minBarsForOutro: two pooled beams per head, each preceded by a dark link.
    std::vector<MovingHeadSong::HeadEffect> head0, head2;
    for (const auto& e : out) {
        if (e.head == 0) head0.push_back(e);
        if (e.head == 2) head2.push_back(e);
    }
    REQUIRE(head0.size() == 2);
    // The first beam starts at 0 so no link is needed; the second touches the first with the same pose.
    CHECK_FALSE(head0[0].linked);
    CHECK(head0[0].startMS == 0);
    CHECK(head0[0].endMS == 4000);
    CHECK(head0[1].startMS == 4000);
    CHECK(head0[1].endMS == 8000);
    CHECK(head0[0].tilt0 == Catch::Approx(-p.poolTilt));
    CHECK(head2[0].tilt0 == Catch::Approx(p.poolTilt));
    CHECK(head0[0].dimmer.size() == 6);

    // Only the requested heads are emitted.
    auto some = MovingHeadSong::Generate(bars, {}, 3, p, { 1 });
    CHECK(!some.empty());
    for (const auto& e : some) CHECK(e.head == 1);
    for (const auto& e : some) CHECK(e.tilt0 == Catch::Approx(0.0f));
}

TEST_CASE("Song generator alternates chorus banks and sweeps section starts", "[effects][media]") {
    std::vector<long> bars;
    for (int i = 0; i <= 8; ++i) bars.push_back(i * 2000);
    MovingHeadSong::Section verse{ 0, 4000, false, false };
    MovingHeadSong::Section chorus{ 4000, 12000, true, false };
    MovingHeadSong::Params p;
    auto out = MovingHeadSong::Generate(bars, { chorus, verse }, 4, p);
    REQUIRE(!out.empty());
    // Bar 2 is the first bar of the second section: a sweep on every head. Heads that must
    // move before the next beam have the sweep's tail trimmed for travel time.
    int sweeps = 0;
    for (const auto& e : out) {
        if (!e.linked && e.startMS == 4000 && e.dimmer.size() == 8) {
            ++sweeps;
            CHECK(e.endMS <= 6000);
            CHECK(e.endMS >= 4000 + (long)(2000 * p.minBeamFraction));
            CHECK(std::fabs(e.tilt0) > std::fabs(e.tilt1));
        }
    }
    CHECK(sweeps == 4);
    // Chorus bar 3 (6000..8000) flashes on half bars: even heads first, odd heads second.
    int bank0 = 0, bank1 = 0;
    for (const auto& e : out) {
        if (e.linked || e.startMS < 6000 || e.endMS > 8000) continue;
        if (e.head % 2 == 0) {
            CHECK(e.startMS == 6000);
            ++bank0;
        } else {
            CHECK(e.startMS == 7000);
            ++bank1;
        }
        CHECK(std::fabs(e.tilt1 - e.tilt0) == Catch::Approx(2 * p.chorusSwing));
    }
    CHECK(bank0 == 2);
    CHECK(bank1 == 2);
    // The last two bars are the outro, one long beam per head ending at the last bar.
    int outro = 0;
    for (const auto& e : out) {
        if (!e.linked && e.startMS == 12000 && e.endMS == 16000) {
            ++outro;
            CHECK(e.tilt1 == 0.0f);
        }
    }
    CHECK(outro == 4);

    // Left/right pairing groups the halves instead.
    p.chorusPairing = MovingHeadSong::ChorusPairing::LeftRight;
    p.chorusBeats = 1;
    auto lr = MovingHeadSong::Generate(bars, { chorus, verse }, 4, p);
    int lrBeams = 0;
    for (const auto& e : lr) {
        if (e.linked || e.startMS < 6000 || e.endMS > 8000) continue;
        long beat = (e.startMS - 6000) / 500;
        int bank = e.head < 2 ? 0 : 1;
        CHECK((beat % 2) == bank);
        ++lrBeams;
    }
    CHECK(lrBeams == 8); // four one-beat flashes, two heads each
}

TEST_CASE("Song generator bursts on peak sections and trims beams for travel", "[effects][media]") {
    std::vector<long> bars;
    for (int i = 0; i <= 4; ++i) bars.push_back(i * 2000);
    MovingHeadSong::Section peak{ 0, 8000, true, true };
    MovingHeadSong::Params p;
    p.burstEveryBars = 1;
    p.minBarsForOutro = 100;
    p.tiltSlewDegPerSec = { 10.0f, 10.0f };
    auto out = MovingHeadSong::Generate(bars, { peak }, 2, p);
    int bursts = 0;
    for (const auto& e : out) {
        if (!e.linked && e.dimmer.size() == 16) {
            ++bursts;
            CHECK(e.startMS % 2000 == 0);
            CHECK(e.endMS - e.startMS <= p.burstMS);
            CHECK(e.endMS - e.startMS >= 100);
            CHECK(e.tilt0 == 0.0f);
        }
    }
    CHECK(bursts == 2 * 4);
    // Effects for one head never overlap and links are dark.
    for (int h = 0; h < 2; ++h) {
        long cursor = -1;
        for (const auto& e : out) {
            if (e.head != h) continue;
            CHECK(e.startMS >= cursor);
            CHECK(e.endMS > e.startMS);
            cursor = e.endMS;
            if (e.linked) CHECK(e.dimmer.empty());
        }
    }
    // A slow head needs travel time, so some beam ends before the next one starts.
    bool trimmed = false;
    for (size_t i = 0; i + 1 < out.size(); ++i) {
        if (out[i].head == out[i + 1].head && out[i + 1].linked && out[i + 1].startMS > 0) trimmed = true;
    }
    CHECK(trimmed);
}

TEST_CASE("Song generator settings strings drive the moving head effect", "[effects][media]") {
    MovingHeadSong::HeadEffect beam;
    beam.head = 0;
    beam.startMS = 0;
    beam.endMS = 1000;
    beam.tilt0 = 10.0f;
    beam.tilt1 = 30.0f;
    beam.dimmer = { 0, 0, 0.5f, 1, 1, 0 };
    const std::string s = MovingHeadSong::BuildSettings(beam, 2);
    CHECK(s.find("E_TEXTCTRL_MH2_Settings=Color: 0.000000&comma;0.000000&comma;1.000000;Dimmer: 0&comma;0&comma;0.5&comma;1&comma;1&comma;0;Pan: 90.0;Tilt VC: ") != std::string::npos);
    CHECK(s.find("P1=100.00|P2=300.00") != std::string::npos);
    CHECK(s.find("E_CHECKBOX_MHLinkToNext=0") != std::string::npos);
    CHECK(s.find("E_SLIDER_MHTilt=0") != std::string::npos);
    CHECK(s.find("E_TEXTCTRL_MH1_Settings=,") != std::string::npos);
    CHECK(MovingHeadSong::BuildPalette() == "C_BUTTON_Palette1=#FFFFFF,C_CHECKBOX_Palette1=1");

    MovingHeadSong::HeadEffect link;
    link.linked = true;
    link.tilt0 = link.tilt1 = -12.5f;
    const std::string l = MovingHeadSong::BuildSettings(link, 1);
    CHECK(l.find("E_TEXTCTRL_MH1_Settings=Pan: 90.0;Tilt: -12.5;Dimmer: 0.0&comma;0.0&comma;1.0&comma;0.0;") != std::string::npos);
    CHECK(l.find("E_CHECKBOX_MHLinkToNext=1") != std::string::npos);
    CHECK(l.find("E_SLIDER_MHTilt=-125") != std::string::npos);

    MovingHeadSong::HeadEffect still = beam;
    still.tilt1 = still.tilt0;
    const std::string st = MovingHeadSong::BuildSettings(still, 1);
    CHECK(st.find("Tilt: 10.0;PanOffset") != std::string::npos);
    CHECK(st.find("E_SLIDER_MHTilt=100") != std::string::npos);

    // The generated beam renders: white, dimmer up then down, tilt ramping.
    Fx f(Dmx("MH", "DmxMovingHead",
             "DmxChannelCount=\"12\" DmxFixture=\"MH2\" DmxRedChannel=\"5\" DmxGreenChannel=\"6\" DmxBlueChannel=\"7\" MhDimmerChannel=\"8\" DmxShutterChannel=\"9\" DmxShutterOnValue=\"200\"",
             kMhChildren));
    Effect* e = f.Add("Moving Head", s, {}, 0, 1000, MovingHeadSong::BuildPalette());
    Frames fr = f.RunDmx(e, { 0, 10, 19 });
    CHECK(fr.ch(1, 5) == 255);
    CHECK(fr.ch(1, 6) == 255);
    CHECK(fr.ch(1, 7) == 255);
    CHECK(fr.ch(1, 8) > 200);
    CHECK(fr.ch(0, 8) < 30);
    CHECK(fr.ch(1, 9) == 200);
    auto* mh = dynamic_cast<DmxMovingHead*>(f.model);
    REQUIRE(mh != nullptr);
    CHECK(std::abs(Cmd16(fr, 0, 3) - mh->GetTiltMotor()->ConvertPostoCmd(-10.0f)) <= 2);
    CHECK(std::abs(Cmd16(fr, 2, 3) - mh->GetTiltMotor()->ConvertPostoCmd(-30.0f)) <= 2);
    CHECK(Cmd16(fr, 0, 1) == mh->GetPanMotor()->ConvertPostoCmd(-90.0f));
}

namespace {
// BeamHead plus a gobo wheel: slots on 15 (Open 0-9, Dots 10-19, Star 20-29;
// Star shakes 1-10 Hz at 100-139), rotation on 16 (index 0-127 over 0-360
// degrees, 1-60 rpm clockwise at 130-191, counter-clockwise at 192-255).
std::string GoboHead() {
    return BeamHead(
        "DmxGobo1Channel=\"15\" "
        "DmxGobo1Slot0Name=\"Open\" DmxGobo1Slot0Image=\"builtin:Open\" DmxGobo1Slot0Min=\"0\" DmxGobo1Slot0Max=\"9\" "
        "DmxGobo1Slot1Name=\"Dots\" DmxGobo1Slot1Image=\"builtin:Dots\" DmxGobo1Slot1Min=\"10\" DmxGobo1Slot1Max=\"19\" "
        "DmxGobo1Slot2Name=\"Star\" DmxGobo1Slot2Image=\"builtin:Star\" DmxGobo1Slot2Min=\"20\" DmxGobo1Slot2Max=\"29\" "
        "DmxGobo1Shake0Slot=\"3\" DmxGobo1Shake0Min=\"100\" DmxGobo1Shake0Max=\"139\" DmxGobo1Shake0From=\"1\" DmxGobo1Shake0To=\"10\" "
        "DmxGobo1RotationChannel=\"16\" "
        "DmxGobo1Rotation0Type=\"Index\" DmxGobo1Rotation0Min=\"0\" DmxGobo1Rotation0Max=\"127\" DmxGobo1Rotation0From=\"0\" DmxGobo1Rotation0To=\"360\" "
        "DmxGobo1Rotation1Type=\"Spin\" DmxGobo1Rotation1Min=\"130\" DmxGobo1Rotation1Max=\"191\" DmxGobo1Rotation1From=\"1\" DmxGobo1Rotation1To=\"60\" "
        "DmxGobo1Rotation2Type=\"Spin\" DmxGobo1Rotation2Min=\"192\" DmxGobo1Rotation2Max=\"255\" DmxGobo1Rotation2From=\"-1\" DmxGobo1Rotation2To=\"-60\" ");
}

int CountWarnings(const std::list<std::string>& l, const std::string& what) {
    return (int)std::count_if(l.begin(), l.end(), [&](const std::string& s) { return s.find(what) != std::string::npos; });
}
} // namespace

TEST_CASE("Moving head gobo commands select, shake and rotate the gobo", "[effects][media]") {
    Fx f(GoboHead());
    Effect* e = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Gobo1: Dots;Gobo1Rotate: 30.0;Heads: 1" } });
    Frames fr = f.RunDmx(e, { 0, 10 });
    for (size_t i = 0; i < 2; ++i) {
        CHECK(fr.ch(i, 15) == 14);
        CHECK(fr.ch(i, 16) == 160); // 30 rpm in the 1-60 rpm slice
    }
    // by number, shaking, turning the other way
    Effect* s = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Gobo1: 3;Gobo1Shake: 10.0;Gobo1Rotate: -60.0;Heads: 1" } });
    Frames fs = f.RunDmx(s, { 0 });
    CHECK(fs.ch(0, 15) == 139);
    CHECK(fs.ch(0, 16) == 255);
    // 0 rpm indexes to 0 degrees
    Effect* z = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Gobo1: Star;Gobo1Rotate: 0.0;Heads: 1" } });
    Frames fz = f.RunDmx(z, { 0 });
    CHECK(fz.ch(0, 15) == 24);
    CHECK(fz.ch(0, 16) == 0);
    // a slot the model doesn't have, or no gobo command, leaves the wheel alone
    Effect* none = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Gobo1: Moon;Gobo2: Dots;Zoom: 0;Heads: 1" } });
    Frames fn = f.RunDmx(none, { 0 });
    CHECK(fn.ch(0, 15) == 0);
    CHECK(fn.ch(0, 16) == 0);
}

TEST_CASE("Moving head gobo rotation value curve ramps the spin", "[effects][media]") {
    Fx f(GoboHead());
    Effect* e = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings",
        "Gobo1: Dots;Gobo1Rotate VC: Active=TRUE|Id=ID_VALUECURVE_MHGobo1Rotate|Type=Ramp|Min=-1200.00|Max=1200.00|P1=10.00|P2=600.00|;Heads: 1" } });
    Frames fr = f.RunDmx(e, Range(0, 19));
    // 10 rpm up to 600 tenths = 60 rpm, always in the clockwise slice and rising
    CHECK(fr.ch(0, 16) >= 130);
    CHECK(fr.ch(0, 16) <= 140);
    CHECK(fr.ch(19, 16) >= 185);
    for (size_t i = 1; i < fr.f.size(); ++i) {
        CHECK(fr.ch(i, 16) >= fr.ch(i - 1, 16));
        CHECK(fr.ch(i, 16) <= 191);
    }
}

TEST_CASE("Moving head check flags gobo commands the model can't follow", "[effects][media]") {
    Fx f(GoboHead());
    Effect* e = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Gobo1: Moon;Gobo2: Dots;Gobo2Rotate: 10.0;Heads: 1" } });
    auto w = f.Get("Moving Head")->CheckEffectSettings(e->GetSettings(), nullptr, f.model, e, false);
    CHECK(CountWarnings(w, "selects gobo 'Moon'") == 1);
    // one warning covers everything asked of a wheel the model doesn't have
    CHECK(CountWarnings(w, "has no gobo wheel 2") == 1);
    CHECK(CountWarnings(w, "rotates gobo wheel 2") == 0);
    // Dots has no shake range
    Effect* shake = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Gobo1: Dots;Gobo1Shake: 4.0;Heads: 1" } });
    w = f.Get("Moving Head")->CheckEffectSettings(shake->GetSettings(), nullptr, f.model, shake, false);
    CHECK(CountWarnings(w, "no shake range") == 1);
    // what it can do gets no warning
    Effect* ok = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Gobo1: star;Gobo1Shake: 4.0;Gobo1Rotate: 10.0;Heads: 1" } });
    w = f.Get("Moving Head")->CheckEffectSettings(ok->GetSettings(), nullptr, f.model, ok, false);
    CHECK(CountWarnings(w, "gobo") == 0);

    // a wheel that can't turn
    Fx g(BeamHead("DmxGobo1Channel=\"15\" DmxGobo1Slot0Name=\"Dots\" DmxGobo1Slot0Image=\"builtin:Dots\" DmxGobo1Slot0Min=\"0\" DmxGobo1Slot0Max=\"255\" "));
    Effect* rot = g.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Gobo1: Dots;Gobo1Rotate: 10.0;Heads: 1" } });
    w = g.Get("Moving Head")->CheckEffectSettings(rot->GetSettings(), nullptr, g.model, rot, false);
    CHECK(CountWarnings(w, "rotates gobo wheel 1") == 1);
    CHECK(CountWarnings(w, "selects gobo") == 0);
    // and the rotation is simply not written
    CHECK(g.RunDmx(rot, { 0 }).ch(0, 15) == 127);
}

TEST_CASE("Moving head gobo slot names come from the heads", "[effects][media]") {
    Fx f(GoboHead());
    auto names = MovingHeadEffect::GoboSlotNames(f.model, 0);
    REQUIRE(names.size() == 3);
    CHECK(names[0] == "Open");
    CHECK(names[2] == "Star");
    CHECK(MovingHeadEffect::GoboSlotNames(f.model, 1).empty());
    CHECK(MovingHeadEffect::GoboSlotNames(f.model, 2).empty());
    CHECK(MovingHeadEffect::GoboSlotNames(nullptr, 0).empty());
}

namespace {
// BeamHead plus a prism on 15 (Off 0-9, 3 Facet 10-19), rotation on 16
// (index 0-127 over 0-360 degrees, 1-60 rpm at 130-191).
std::string PrismHeadXml() {
    return BeamHead(
        "DmxPrismChannel=\"15\" "
        "DmxPrismSlot0Name=\"Off\" DmxPrismSlot0Facets=\"0\" DmxPrismSlot0Min=\"0\" DmxPrismSlot0Max=\"9\" "
        "DmxPrismSlot1Name=\"3 Facet\" DmxPrismSlot1Facets=\"3\" DmxPrismSlot1Min=\"10\" DmxPrismSlot1Max=\"19\" "
        "DmxPrismRotationChannel=\"16\" "
        "DmxPrismRotation0Type=\"Index\" DmxPrismRotation0Min=\"0\" DmxPrismRotation0Max=\"127\" DmxPrismRotation0From=\"0\" DmxPrismRotation0To=\"360\" "
        "DmxPrismRotation1Type=\"Spin\" DmxPrismRotation1Min=\"130\" DmxPrismRotation1Max=\"191\" DmxPrismRotation1From=\"1\" DmxPrismRotation1To=\"60\" ");
}

// A colour wheel head (red 5, green 15, blue 25 on 9) that scrolls 1-60 turns a minute at 128-191.
std::string ScrollWheelHead(const std::string& extra = "DmxColorWheelScroll0Min=\"128\" DmxColorWheelScroll0Max=\"191\" DmxColorWheelScroll0From=\"1\" DmxColorWheelScroll0To=\"60\" ") {
    return Dmx("MH", "DmxMovingHeadAdv",
               "DmxChannelCount=\"20\" DmxFixture=\"MH1\" DmxColorType=\"1\" DmxColorWheelChannel=\"9\" "
               "DmxColorWheelDMX0=\"5\" DmxColorWheelColor0=\"#FF0000\" DmxColorWheelDMX1=\"15\" DmxColorWheelColor1=\"#00FF00\" DmxColorWheelDMX2=\"25\" DmxColorWheelColor2=\"#0000FF\" " + extra,
               kMhChildren);
}
// Prism (15) and gobo (18) rotation with fine channels: prism rotation 16+17,
// gobo rotation 19+20, both 1-60 rpm at 130-191.
std::string FineRotationHead() {
    return Dmx("MH", "DmxMovingHeadAdv",
               "DmxChannelCount=\"20\" DmxFixture=\"MH1\" DmxColorType=\"0\" DmxRedChannel=\"5\" DmxGreenChannel=\"6\" DmxBlueChannel=\"7\" "
               "DmxPrismChannel=\"15\" DmxPrismSlot0Name=\"3 Facet\" DmxPrismSlot0Facets=\"3\" DmxPrismSlot0Min=\"0\" DmxPrismSlot0Max=\"255\" "
               "DmxPrismRotationChannel=\"16\" DmxPrismRotationFineChannel=\"17\" "
               "DmxPrismRotation0Type=\"Spin\" DmxPrismRotation0Min=\"130\" DmxPrismRotation0Max=\"191\" DmxPrismRotation0From=\"1\" DmxPrismRotation0To=\"60\" "
               "DmxGobo1Channel=\"18\" DmxGobo1Slot0Name=\"Dots\" DmxGobo1Slot0Image=\"builtin:Dots\" DmxGobo1Slot0Min=\"0\" DmxGobo1Slot0Max=\"255\" "
               "DmxGobo1RotationChannel=\"19\" DmxGobo1RotationFineChannel=\"20\" "
               "DmxGobo1Rotation0Type=\"Spin\" DmxGobo1Rotation0Min=\"130\" DmxGobo1Rotation0Max=\"191\" DmxGobo1Rotation0From=\"1\" DmxGobo1Rotation0To=\"60\" ",
               kMhChildren);
}
} // namespace

TEST_CASE("Moving head rotation commands use fine rotation channels", "[effects][media]") {
    Fx f(FineRotationHead());
    Effect* e = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Prism: 3 Facet;PrismRotate: 30.0;Gobo1: Dots;Gobo1Rotate: 30.0;Heads: 1" } });
    Frames fr = f.RunDmx(e, { 0 });
    // 30 rpm is 29/59 of the way through 130.0-191.255
    const int want = 130 * 256 + (int)std::lround(29.0 / 59.0 * (62 * 256 - 1));
    CHECK(fr.ch(0, 16) == want >> 8);
    CHECK(fr.ch(0, 17) == (want & 0xFF));
    CHECK(fr.ch(0, 17) != 0);
    CHECK(fr.ch(0, 19) == want >> 8);
    CHECK(fr.ch(0, 20) == (want & 0xFF));
}

TEST_CASE("Moving head prism commands select and rotate the prism", "[effects][media]") {
    Fx f(PrismHeadXml());
    Effect* e = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Prism: 3 Facet;PrismRotate: 30.0;Heads: 1" } });
    Frames fr = f.RunDmx(e, { 0, 10 });
    for (size_t i = 0; i < 2; ++i) {
        CHECK(fr.ch(i, 15) == 14);
        CHECK(fr.ch(i, 16) == 160);
    }
    Effect* off = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Prism: Off;PrismRotate: 0.0;Heads: 1" } });
    Frames fo = f.RunDmx(off, { 0 });
    CHECK(fo.ch(0, 15) == 4);
    CHECK(fo.ch(0, 16) == 0);
    // a value curve ramps the rotation
    Effect* vc = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings",
        "Prism: 2;PrismRotate VC: Active=TRUE|Id=ID_VALUECURVE_MHPrismRotate|Type=Ramp|Min=-1200.00|Max=1200.00|P1=10.00|P2=600.00|;Heads: 1" } });
    Frames fv = f.RunDmx(vc, Range(0, 19));
    CHECK(fv.ch(0, 15) == 14);
    CHECK(fv.ch(0, 16) <= 140);
    CHECK(fv.ch(19, 16) >= 185);
    // an unknown slot leaves the prism alone
    Effect* none = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Prism: Moon;Heads: 1" } });
    CHECK(f.RunDmx(none, { 0 }).ch(0, 15) == 0);
}

TEST_CASE("Moving head check flags prism commands the model can't follow", "[effects][media]") {
    Fx f(PrismHeadXml());
    Effect* e = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Prism: Moon;Heads: 1" } });
    auto w = f.Get("Moving Head")->CheckEffectSettings(e->GetSettings(), nullptr, f.model, e, false);
    CHECK(CountWarnings(w, "selects prism 'Moon'") == 1);
    Effect* ok = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Prism: 3 facet;PrismRotate: 5.0;Heads: 1" } });
    w = f.Get("Moving Head")->CheckEffectSettings(ok->GetSettings(), nullptr, f.model, ok, false);
    CHECK(CountWarnings(w, "prism") == 0);

    Fx g(BeamHead());
    Effect* np = g.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Prism: 3 Facet;PrismRotate: 5.0;Heads: 1" } });
    w = g.Get("Moving Head")->CheckEffectSettings(np->GetSettings(), nullptr, g.model, np, false);
    CHECK(CountWarnings(w, "has no prism channel") == 1);
    CHECK(CountWarnings(w, "rotates the prism") == 0);

    Fx h(BeamHead("DmxPrismChannel=\"15\" DmxPrismSlot0Name=\"P\" DmxPrismSlot0Facets=\"3\" DmxPrismSlot0Min=\"0\" DmxPrismSlot0Max=\"255\" "));
    Effect* nr = h.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Prism: P;PrismRotate: 5.0;Heads: 1" } });
    w = h.Get("Moving Head")->CheckEffectSettings(nr->GetSettings(), nullptr, h.model, nr, false);
    CHECK(CountWarnings(w, "no prism rotation channel") == 1);
}

TEST_CASE("Moving head prism slot names come from the heads", "[effects][media]") {
    Fx f(PrismHeadXml());
    auto names = MovingHeadEffect::PrismSlotNames(f.model);
    REQUIRE(names.size() == 2);
    CHECK(names[1] == "3 Facet");
    Fx g(BeamHead());
    CHECK(MovingHeadEffect::PrismSlotNames(g.model).empty());
    CHECK(MovingHeadEffect::PrismSlotNames(nullptr).empty());
}

TEST_CASE("Moving head colour scroll overrides the wheel colour", "[effects][media]") {
    Fx f(ScrollWheelHead());
    Effect* e = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Wheel: 0.3333333,1.0,1.0;ColorScroll: 60.0;Heads: 1" } });
    Frames fr = f.RunDmx(e, { 0, 10 });
    CHECK(fr.ch(0, 9) == 191);
    CHECK(fr.ch(1, 9) == 191);
    // 0 turns a minute leaves the colour
    Effect* still = f.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Wheel: 0.3333333,1.0,1.0;ColorScroll: 0.0;Heads: 1" } });
    CHECK(f.RunDmx(still, { 0 }).ch(0, 9) == 15);
    auto w = f.Get("Moving Head")->CheckEffectSettings(e->GetSettings(), nullptr, f.model, e, false);
    CHECK(CountWarnings(w, "scrolls the colour wheel") == 0);

    // a wheel without scroll ranges can't
    Fx g(ScrollWheelHead(""));
    Effect* ns = g.Add("Moving Head", "", { { "E_TEXTCTRL_MH1_Settings", "Wheel: 0.3333333,1.0,1.0;ColorScroll: 60.0;Heads: 1" } });
    CHECK(g.RunDmx(ns, { 0 }).ch(0, 9) == 15);
    w = g.Get("Moving Head")->CheckEffectSettings(ns->GetSettings(), nullptr, g.model, ns, false);
    CHECK(CountWarnings(w, "scrolls the colour wheel") == 1);
}

TEST_CASE("Moving head gobo command names parse", "[effects][media]") {
    int w = -1;
    bool vc = false;
    CHECK(MovingHeadEffect::ParseGoboCommand("Gobo1", w, vc) == MovingHeadEffect::GOBO_SLOT);
    CHECK(w == 0);
    CHECK_FALSE(vc);
    CHECK(MovingHeadEffect::ParseGoboCommand("Gobo2Rotate VC", w, vc) == MovingHeadEffect::GOBO_ROTATE);
    CHECK(w == 1);
    CHECK(vc);
    CHECK(MovingHeadEffect::ParseGoboCommand("Gobo1Shake", w, vc) == MovingHeadEffect::GOBO_SHAKE);
    CHECK(MovingHeadEffect::ParseGoboCommand("Gobo3", w, vc) == MovingHeadEffect::GOBO_NONE);
    CHECK(MovingHeadEffect::ParseGoboCommand("Gobo1 VC", w, vc) == MovingHeadEffect::GOBO_NONE);
    CHECK(MovingHeadEffect::ParseGoboCommand("Gobo1Wobble", w, vc) == MovingHeadEffect::GOBO_NONE);
    CHECK(MovingHeadEffect::ParseGoboCommand("Zoom", w, vc) == MovingHeadEffect::GOBO_NONE);
}

// ------------------------------------------------- Video: the clip's last frame

namespace {

// 128x96 H.264 at 25 fps, ten solid grey frames of level 20 + 23 * i, with 600 ms
// of silence: the last frame starts at 360 ms and the audio outlasts the video.
const char* kTenGreysMp4 =
    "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"
    "ARggBw==";

// 32 frames at 30 fps, level 20 + 7 * i, no audio: the last starts at 1033 ms, and
// a 1050 ms request is nearer to the end than to it.
const char* kThirtyFpsMp4 =
    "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";

// 4 frames at 30 fps, level 20 + 23 * i, every one a sync sample: the last gap is
// 34 ms, a millisecond more than the frame time.
const char* kIntraMp4 =
    "AAAAIGZ0eXBpc29tAAACAGlzb21pc28yYXZjMW1wNDEAAALsbW9vdgAAAGxtdmhkAAAAAAAAAAAAAAAAAAAD6AAAAIYAAQAAAQAAAAAAAAAAAA"
    "AAAAEAAAAAAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAgAAAjt0cmFrAAAAXHRraGQA"
    "AAADAAAAAAAAAAAAAAABAAAAAAAAAIYAAAAAAAAAAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAABAAAAAAIAAAABgAA"
    "AAAAAkZWR0cwAAABxlbHN0AAAAAAAAAAEAAACGAAAAAAABAAAAAAGzbWRpYQAAACBtZGhkAAAAAAAAAAAAAAAAAAA8AAAACABVxAAAAAAALWhk"
    "bHIAAAAAAAAAAHZpZGUAAAAAAAAAAAAAAABWaWRlb0hhbmRsZXIAAAABXm1pbmYAAAAUdm1oZAAAAAEAAAAAAAAAAAAAACRkaW5mAAAAHGRyZW"
    "YAAAAAAAAAAQAAAAx1cmwgAAAAAQAAAR5zdGJsAAAAunN0c2QAAAAAAAAAAQAAAKphdmMxAAAAAAAAAAEAAAAAAAAAAAAAAAAAAAAAAIAAYABI"
    "AAAASAAAAAAAAAABDExhdmMgbGlieDI2NAAAAAAAAAAAAAAAAAAAAAAAAAAAGP//AAAAMGF2Y0MBZBAK/+EAFGdkEAqsuEG2AiAAAAMAIAAAB4"
    "CAAQAFaO4PLIv9+PgAAAAAEHBhc3AAAAABAAAAAQAAABRidHJ0AAAAAAAALQAAAAAAAAAAGHN0dHMAAAAAAAAAAQAAAAQAAAIAAAAAHHN0c2MA"
    "AAAAAAAAAQAAAAEAAAAEAAAAAQAAABRzdHN6AAAAAAAAADAAAAAEAAAAFHN0Y28AAAAAAAAAAQAAAxwAAAA9dWR0YQAAADVtZXRhAAAAAAAAAC"
    "FoZGxyAAAAAAAAAABtZGlyYXBwbAAAAAAAAAAAAAAAAAhpbHN0AAAACGZyZWUAAADIbWRhdAAAACxliIQEv/73rd+BTblNVWu6Vzi0y6uUND4e"
    "Q+liITGfLb/PQV7RoAAjgC2NOQAAACxliIIBL/73rd+BTa25FWu6Vzi0y6uUND4eQ+liITGfLb/PQV7RoAAjgC2NOAAAACxliIQEv/73rd+BTY"
    "Lpla7pXOLTLq5Q0Ph5D6WIhMZ8tv89BXtGgACOALY04QAAACxliIIBL/73rd+BTVCEVrulc4tMurlDQ+HkPpYiExny2/z0Fe0aAAI4AtjTgA==";

// The ten greys with B-frames in an AVI, which gives its last frames no times.
const char* kBFramesAvi =
    "UklGRmIYAABBVkkgTElTVDgSAABoZHJsYXZpaDgAAABAnAAAAAAAAAAAAAAQCQAACgAAAAAAAAABAAAAAAAQAIAAAABgAAAAAAAAAAAAAAAAAA"
    "AAAAAAAExJU1TgEAAAc3RybHN0cmg4AAAAdmlkc0gyNjQAAAAAAAAAAAAAAAABAAAAGQAAAAAAAAAKAAAAVAAAAP////8AAAAAAAAAAIAAYABz"
    "dHJmKAAAACgAAACAAAAAYAAAAAEAGABIMjY0AJAAAAAAAAAAAAAAAAAAAAAAAABKVU5LGBAAAAQAAAAAAAAAMDBkYwAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAB2cHJwRAAAAAAAAAAAAAAAGQAAAIAAAABgAAAAAwAEAI"
    "AAAABgAAAAAQAAAGAAAACAAAAAYAAAAIAAAAAAAAAAAAAAAAAAAAAAAAAASlVOSwQBAABvZG1sZG1saPgAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAEpVTkv4AwAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAABMSVNUbgEAAG1vdmkwMGRjVAAAAAAAAAFnZAAKrNlCDbARAAADAAEAAAMAMg8SJZYAAAABaOvjyyLAAAABZYiEADP/"
    "/vbsvgU1xoBQlxEsxdpKcD4su6c5qSQjrMqgsIM2gABIQIg7YTAwZGMTAAAAAAAAAUGaI2PgfgPBDP/+nhANiAAwMGRjOgAAAAAAAAFBnkF4hX"
    "/6AnB1sR8YFO/aySMRyIwC0ELkNIkETOg8BDXqvDNEDvgZ0q1Z8B6kTAIjeA47aZEwMGRjDAAAAAAAAAEBnmJqQr8ByTAwZGMcAAAAAAAAAUGa"
    "ZkuoQhBaIfA/AekD8B4AIZ/+nhANiTAwZGMOAAAAAAAAAUGehEURLCv/AckwMGRjDAAAAAAAAAEBnqVqQr8ByTAwZGMcAAAAAAAAAUGaqUuoQh"
    "BbIfA/AekD8B4AIV/+OEAyYTAwZGMOAAAAAAAAAUGex0UVLCv/AckwMGRjDAAAAAAAAAEBnuhqQr8ByWlkeDGgAAAAMDBkYxAAAAAEAAAAVAAA"
    "ADAwZGMAAAAAYAAAABMAAAAwMGRjAAAAAHwAAAA6AAAAMDBkYwAAAAC+AAAADAAAADAwZGMAAAAA0gAAABwAAAAwMGRjAAAAAPYAAAAOAAAAMD"
    "BkYwAAAAAMAQAADAAAADAwZGMAAAAAIAEAABwAAAAwMGRjAAAAAEQBAAAOAAAAMDBkYwAAAABaAQAADAAAAA==";

// Like the first without audio, but with B-frames and no edit list: the frames
// are at 80 to 440 ms in a clip that says it is 390 ms long.
const char* kLateFramesMp4 =
    "AAAAIGZ0eXBpc29tAAACAGlzb21pc28yYXZjMW1wNDEAAAAIZnJlZQAAAOJtZGF0AAAAK2WIgQAN//728P4FNf1MUJcRzeidMx+/FsRJd+8p5rerC+"
    "QN1MQABbwJzGUAAAAPQZoI2Ng+A8EM//6eEA2IAAAACEGeEE4hXwHJAAAACAGeGJqQrwHJAAAAGUGaGVLqBAgQFohsHwFRB8BSAIZ//p4QDYkAAAAI"
    "AZ4hC5CvAckAAAAaQZoiE3gQIECloh8D8B8QPwHoAIX//oywDZkAAAAJQZ4piSIV/wHJAAAACQGeMdlkK/8ByQAAABtBmjJRGoECBAWqWiGwfAyQfA"
    "wAAIV//jhAMmAAAANbbW9vdgAAAGxtdmhkAAAAAAAAAAAAAAAAAAAD6AAAAZAAAQAAAQAAAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAAAAAABAAAAAAAA"
    "AAAAAAAAAABAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAgAAAqp0cmFrAAAAXHRraGQAAAADAAAAAAAAAAAAAAABAAAAAAAAAZAAAAAAAA"
    "AAAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAABAAAAAAIAAAABgAAAAAAJGbWRpYQAAACBtZGhkAAAAAAAAAAAAAAAAAAA+"
    "gAAAGGBVxAAAAAAALWhkbHIAAAAAAAAAAHZpZGUAAAAAAAAAAAAAAABWaWRlb0hhbmRsZXIAAAAB8W1pbmYAAAAUdm1oZAAAAAEAAAAAAAAAAAAAAC"
    "RkaW5mAAAAHGRyZWYAAAAAAAAAAQAAAAx1cmwgAAAAAQAAAbFzdGJsAAAAwXN0c2QAAAAAAAAAAQAAALFhdmMxAAAAAAAAAAEAAAAAAAAAAAAAAAAA"
    "AAAAAIAAYABIAAAASAAAAAAAAAABFUxhdmM2My4yNC4xMDAgbGlieDI2NAAAAAAAAAAAAAAAGP//AAAAN2F2Y0MBZAAL/+EAGmdkAAusdhEINsBEAA"
    "ADAAQAAAMAyDxQphGAAQAGaOhDjyyL/fj4AAAAABBwYXNwAAAAAQAAAAEAAAAUYnRydAAAAAAAAEcEAAARCAAAABhzdHRzAAAAAAAAAAEAAAAKAAAC"
    "gAAAABRzdHNzAAAAAAAAAAEAAAABAAAAUGN0dHMAAAAAAAAACAAAAAEAAAUAAAAAAQAACgAAAAACAAACgAAAAAEAAAeAAAAAAQAAAoAAAAABAAAKAA"
    "AAAAIAAAKAAAAAAQAABQAAAAAcc3RzYwAAAAAAAAABAAAAAQAAAAoAAAABAAAAPHN0c3oAAAAAAAAAAAAAAAoAAAAvAAAAEwAAAAwAAAAMAAAAHQAA"
    "AAwAAAAeAAAADQAAAA0AAAAfAAAAFHN0Y28AAAAAAAAAAQAAADAAAAA9dWR0YQAAADVtZXRhAAAAAAAAACFoZGxyAAAAAAAAAABtZGlyYXBwbAAAAA"
    "AAAAAAAAAAAAhpbHN0";

// The first ten frames alone, in a Matroska file that says it is 3000 ms long.
const char* kLongTailMkv =
    "GkXfo6NChoEBQveBAULygQRC84EIQoKIbWF0cm9za2FCh4EEQoWBAhhTgGcBAAAAAAADXBFNm3TAv4QvNG1hTbuLU6uEFUmpZlOsgaFNu4tTq4QWVK"
    "5rU6yBzE27jFOrhBJUw2dTrIIBck27jFOrhBxTu2tTrIIDQOwBAAAAAAAAUwAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAFUmpZqa/hNWPkj0q17GDD0JATYCETGF2ZldBhExhdmZEiYhAp3AAAAAAAB"
    "ZUrmtAoL+EAgEZAK4BAAAAAAAAkdeBAXPFiAAAAAAAAAABnIEAIrWcg3VuZIiBAIaPVl9NUEVHNC9JU08vQVZDg4EBI+ODhAJiWgDgmLCBgLqBYJqB"
    "AlWwjFW5gQFVt4EBVbiBAlXugQDsAQAAAAAAAAIAAGOirgFkAAv/4QAZZ2QAC6xMIhBtgIgAAAMACAAAAwGQeKFQjAEABmjoQw8si/34+AASVMNn4L"
    "+ESepjCXNz12PAi2PFiAAAAAAAAAABZ8iiRaOHRU5DT0RFUkSHlUxhdmM2My4yNC4xMDAgbGlieDI2NGfIoUWjiERVUkFUSU9ORIeTMDA6MDA6MDAu"
    "NDAwMDAwMDAwAB9DtnVBY7+EXnwBROeBAKOygQAAgAAAACpliIIF//72rvzLKtwQlS4dWXuzUfLoTaFF8LcB6fF3OlfDEAAAc4DGzsGjloEAKAAAAA"
    "AOQZocbB8Cghf//oywDZijnoEAUAAAAAAWQZopPBBBBkNg+BYg+BUBC//+jLANmaOegQB4AAAAABZBmjl8EEEHkNg+BYg+BUAQv/6MsA2Yo5+BAKAA"
    "AAAAF0GaSbwQQQfkNg+Bcg+BYAEL//6MsA2Zo5+BAMgAAAAAF0GaWfwQQQf5DYPgWIPgVAAQv/6MsA2Zo6CBAPAAAAAAGEGaaI8EEEH/kNg+Bgg+Bc"
    "AAQv/+jLANmaOhgQEYAAAAABlBmnifBBBB/+Q2D4GSD4GAAAQv//6MsA2Zo6GBAUAAAAAAGUGaiK8EEEH/+Q2D4GSD4GAAAEL//oywDZijooEBaAAA"
    "AAAaQZqYvwQQQf/+Q2D4GSD4GAAABCv//jhAMmAcU7trl7+E0yoTg7uPs4EAt4r3gQHxggHX8IEJ";

// Three frames with B-frames in an AVI: the decoder hands over all of them after
// the file has ended, without times.
const char* kThreeFramesAvi =
    "UklGRmwXAABBVkkgTElTVGASAABoZHJsYXZpaDgAAABAnAAAAAAAAAAAAAAQCQAAAwAAAAAAAAABAAAAAAAQAIAAAABgAAAAAAAAAAAAAAAAAAAAAA"
    "AAAExJU1QIEQAAc3RybHN0cmg4AAAAdmlkc0gyNjQAAAAAAAAAAAAAAAABAAAAGQAAAAAAAAADAAAAVgAAAP////8AAAAAAAAAAIAAYABzdHJmUAAA"
    "AFAAAACAAAAAYAAAAAEAGABIMjY0AJAAAAAAAAAAAAAAAAAAAAAAAAAAAAABZ2QAC6x2EQg2wEQAAAMABAAAAwDIPFCmEYAAAAABaOhDjyyLSlVOSx"
    "gQAAAEAAAAAAAAADAwZGMAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAdnBycEQAAAAAAAAAAAAAABkAAACAAAAAYAAAAAMABACAAAAAYAAAAAEAAABgAAAAgAAAAGAAAACAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAEpVTksEAQAAb2RtbGRtbGj4AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAABKVU5L+AMAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAATElTVMAAAABtb3ZpMDBkY1YAAAAAAAABZ2QAC6x2EQg2wEQAAAMABAAAAwDIPFCmEYAAAAABaOhDjyyLAAABZYiB"
    "AAv//vau/Msq3BCVLh1Ze7NR8uhNoUXwtwHp8Xc6V8MQAABzgMbOwTAwZGMTAAAAAAAAAUGaCJjYPgKBCv/+OEAyYAAwMGRjOgAAAAAAAAEBnhBOQr"
    "/6VqyKBnCUYPNTdBMpoKZ3nETIOQYEVw6VhigR8FJH/SZIWB1Ja3qhXICx48wJSJFpZHgxMAAAADAwZGMQAAAABAAAAFYAAAAwMGRjAAAAAGIAAAAT"
    "AAAAMDBkYwAAAAB+AAAAOgAAAA==";

// The ten greys at 25 fps with B-frames and no audio. The encoder stores them two
// frames late and an edit list takes that off.
const char* kBFramesMp4 =
    "AAAAIGZ0eXBpc29tAAACAGlzb21pc28yYXZjMW1wNDEAAAN1bW9vdgAAAGxtdmhkAAAAAAAAAAAAAAAAAAAD6AAAAZAAAQAAAQAAAAAAAAAAAAAAAAEA"
    "AAAAAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAgAAAsR0cmFrAAAAXHRraGQAAAADAAAAAAAA"
    "AAAAAAABAAAAAAAAAZAAAAAAAAAAAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAABAAAAAAIAAAABgAAAAAAAkZWR0cwAAABxl"
    "bHN0AAAAAAAAAAEAAAGQAAAEAAABAAAAAAI8bWRpYQAAACBtZGhkAAAAAAAAAAAAAAAAAAAyAAAAFgBVxAAAAAAALWhkbHIAAAAAAAAAAHZpZGUAAAAA"
    "AAAAAAAAAABWaWRlb0hhbmRsZXIAAAAB521pbmYAAAAUdm1oZAAAAAEAAAAAAAAAAAAAACRkaW5mAAAAHGRyZWYAAAAAAAAAAQAAAAx1cmwgAAAAAQAA"
    "AadzdGJsAAAAv3N0c2QAAAAAAAAAAQAAAK9hdmMxAAAAAAAAAAEAAAAAAAAAAAAAAAAAAAAAAIAAYABIAAAASAAAAAAAAAABDExhdmMgbGlieDI2NAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAGP//AAAANWF2Y0MBZAAK/+EAGGdkAAqs2UINsBEAAAMAAQAAAwAyDxIllgEABmjr48siwP34+AAAAAAQcGFzcAAAAAEA"
    "AAABAAAAFGJ0cnQAAAAAAAATEAAAAAAAAAAYc3R0cwAAAAAAAAABAAAACgAAAgAAAAAUc3RzcwAAAAAAAAABAAAAAQAAAEhjdHRzAAAAAAAAAAcAAAAB"
    "AAAEAAAAAAEAAAgAAAAAAgAAAgAAAAABAAAIAAAAAAIAAAIAAAAAAQAACAAAAAACAAACAAAAABxzdHNjAAAAAAAAAAEAAAABAAAACgAAAAEAAAA8c3Rz"
    "egAAAAAAAAAAAAAACgAAAC8AAAATAAAAOgAAAAwAAAAcAAAADgAAAAwAAAAcAAAADgAAAAwAAAAUc3RjbwAAAAAAAAABAAADpQAAAD11ZHRhAAAANW1l"
    "dGEAAAAAAAAAIWhkbHIAAAAAAAAAAG1kaXJhcHBsAAAAAAAAAAAAAAAACGlsc3QAAAAIZnJlZQAAAPxtZGF0AAAAK2WIhAAz//727L4FNcaAUJcRLMXa"
    "SnA+LLunOakkI6zKoLCDNoAASECIO2EAAAAPQZojY+B+A8EM//6eEA2IAAAANkGeQXiFf/oCcHWxHxgU79rJIxHIjALQQuQ0iQRM6DwENeq8M0QO+BnS"
    "rVnwHqRMAiN4DjtpkQAAAAgBnmJqQr8ByQAAABhBmmZLqEIQWiHwPwHpA/AeACGf/p4QDYkAAAAKQZ6ERREsK/8ByQAAAAgBnqVqQr8ByQAAABhBmqlL"
    "qEIQWyHwPwHpA/AeACFf/jhAMmEAAAAKQZ7HRRUsK/8ByQAAAAgBnuhqQr8ByQ==";

// The same with an empty edit first: the video starts at 200 ms.
const char* kDelayedMp4 =
    "AAAAIGZ0eXBpc29tAAACAGlzb21pc28yYXZjMW1wNDEAAAOBbW9vdgAAAGxtdmhkAAAAAAAAAAAAAAAAAAAD6AAAAlgAAQAAAQAAAAAAAAAAAAAAAAEA"
    "AAAAAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAgAAAtB0cmFrAAAAXHRraGQAAAADAAAAAAAA"
    "AAAAAAABAAAAAAAAAlgAAAAAAAAAAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAABAAAAAAIAAAABgAAAAAAAwZWR0cwAAAChl"
    "bHN0AAAAAAAAAAIAAADI/////wABAAAAAAGQAAAEAAABAAAAAAI8bWRpYQAAACBtZGhkAAAAAAAAAAAAAAAAAAAyAAAAFABVxAAAAAAALWhkbHIAAAAA"
    "AAAAAHZpZGUAAAAAAAAAAAAAAABWaWRlb0hhbmRsZXIAAAAB521pbmYAAAAUdm1oZAAAAAEAAAAAAAAAAAAAACRkaW5mAAAAHGRyZWYAAAAAAAAAAQAA"
    "AAx1cmwgAAAAAQAAAadzdGJsAAAAv3N0c2QAAAAAAAAAAQAAAK9hdmMxAAAAAAAAAAEAAAAAAAAAAAAAAAAAAAAAAIAAYABIAAAASAAAAAAAAAABDExh"
    "dmMgbGlieDI2NAAAAAAAAAAAAAAAAAAAAAAAAAAAGP//AAAANWF2Y0MBZAAK/+EAGGdkAAqs2UINsBEAAAMAAQAAAwAyDxIllgEABmjr48siwP34+AAA"
    "AAAQcGFzcAAAAAEAAAABAAAAFGJ0cnQAAAAAAAATEAAAAAAAAAAYc3R0cwAAAAAAAAABAAAACgAAAgAAAAAUc3RzcwAAAAAAAAABAAAAAQAAAEhjdHRz"
    "AAAAAAAAAAcAAAABAAAEAAAAAAEAAAgAAAAAAgAAAgAAAAABAAAIAAAAAAIAAAIAAAAAAQAACAAAAAACAAACAAAAABxzdHNjAAAAAAAAAAEAAAABAAAA"
    "CgAAAAEAAAA8c3RzegAAAAAAAAAAAAAACgAAAC8AAAATAAAAOgAAAAwAAAAcAAAADgAAAAwAAAAcAAAADgAAAAwAAAAUc3RjbwAAAAAAAAABAAADsQAA"
    "AD11ZHRhAAAANW1ldGEAAAAAAAAAIWhkbHIAAAAAAAAAAG1kaXJhcHBsAAAAAAAAAAAAAAAACGlsc3QAAAAIZnJlZQAAAPxtZGF0AAAAK2WIhAAz//72"
    "7L4FNcaAUJcRLMXaSnA+LLunOakkI6zKoLCDNoAASECIO2EAAAAPQZojY+B+A8EM//6eEA2IAAAANkGeQXiFf/oCcHWxHxgU79rJIxHIjALQQuQ0iQRM"
    "6DwENeq8M0QO+BnSrVnwHqRMAiN4DjtpkQAAAAgBnmJqQr8ByQAAABhBmmZLqEIQWiHwPwHpA/AeACGf/p4QDYkAAAAKQZ6ERREsK/8ByQAAAAgBnqVq"
    "Qr8ByQAAABhBmqlLqEIQWyHwPwHpA/AeACFf/jhAMmEAAAAKQZ7HRRUsK/8ByQAAAAgBnuhqQr8ByQ==";

std::string Mp4(const char* base64) {
    const auto bytes = Base64::Decode(base64);
    return std::string(bytes.begin(), bytes.end());
}

// kTenGreysMp4 with its video starting at `delayMS`, and `trimmed` frames off its start.
std::string GreysStartingAt(int delayMS, int trimmed = 0) {
    std::string b = Mp4(kTenGreysMp4);
    const auto get = [&](size_t at) {
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            v = v << 8 | (uint8_t)b[at + i];
        }
        return v;
    };
    const auto put = [&](size_t at, uint32_t v) {
        for (int i = 0; i < 4; ++i) {
            b[at + i] = (char)(v >> (24 - 8 * i));
        }
    };
    const int videoMS = 400 - 40 * trimmed;
    const size_t elst = b.find("elst"); // the video's: its track is first
    REQUIRE(elst != std::string::npos);
    REQUIRE(get(elst + 8) == 1);
    put(elst + 12, videoMS);
    put(elst + 16, 512 * trimmed); // 512 to a frame
    put(b.find("mvhd") + 20, std::max<uint32_t>(get(b.find("mvhd") + 20), delayMS + videoMS));
    put(b.find("tkhd") + 24, delayMS + videoMS);
    if (delayMS > 0) {
        // An empty edit in front, which moves everything after it.
        constexpr int ENTRY = 12;
        for (size_t at = b.find("stco"); at != std::string::npos; at = b.find("stco", at + 4)) {
            for (uint32_t i = 0; i < get(at + 8); ++i) {
                put(at + 12 + 4 * i, get(at + 12 + 4 * i) + ENTRY);
            }
        }
        for (const char* box : { "moov", "trak", "edts", "elst" }) {
            const size_t size = b.find(box) - 4;
            put(size, get(size) + ENTRY);
        }
        put(elst + 8, 2);
        b.insert(elst + 12, ENTRY, '\0');
        put(elst + 12, delayMS);
        put(elst + 16, 0xFFFFFFFF); // no media
        put(elst + 20, 0x00010000);
    }
    return b;
}

int GreyAt(const VideoFrame& f) {
    const int bpp = (f.format == VideoPixelFormat::RGBA || f.format == VideoPixelFormat::BGRA) ? 4 : 3;
    return f.data[(f.height / 2) * f.linesize + (f.width / 2) * bpp + 1];
}

// Render workers are not the main thread, and the AVFoundation reader uses a
// different decoder there.
void OnWorker(const std::function<void()>& fn) {
    std::exception_ptr error;
    std::thread worker([&] {
        try {
            fn();
        } catch (...) {
            error = std::current_exception();
        }
    });
    worker.join();
    if (error) {
        std::rethrow_exception(error);
    }
}

struct HardwareVideoScope {
    bool was = VideoReader::IsHardwareAcceleratedVideo();
    explicit HardwareVideoScope(bool on) { VideoReader::SetHardwareAcceleratedVideo(on); }
    ~HardwareVideoScope() { VideoReader::SetHardwareAcceleratedVideo(was); }
};

// Ten 40 ms frames in a clip that says it is 600 ms long. It reports the end
// after the tenth, as a reader does when it can't tell the video ends before
// the clip. Frame i is solid with red = 10 + 20 * i.
class EndsEarlyReader : public VideoReaderImpl {
public:
    EndsEarlyReader(int w, int h) : _w(std::max(w, 1)), _h(std::max(h, 1)), _pixels((size_t)_w * _h * 4) {}
    int GetLengthMS() const override { return 600; }
    void Seek(int, bool) override { _atEnd = false; }
    VideoFrame* GetNextFrame(int t, int) override {
        const int i = (std::max(t, 0) + 20) / 40;
        if (i >= 10) {
            _atEnd = true;
            return nullptr;
        }
        for (size_t p = 0; p < _pixels.size(); p += 4) {
            _pixels[p] = (uint8_t)(10 + 20 * i);
            _pixels[p + 1] = 0;
            _pixels[p + 2] = 100;
            _pixels[p + 3] = 255;
        }
        _pos = i * 40;
        _frame.data = _pixels.data();
        _frame.linesize = _w * 4;
        _frame.width = _w;
        _frame.height = _h;
        _frame.format = VideoPixelFormat::RGBA;
        return &_frame;
    }
    bool IsValid() const override { return true; }
    int GetWidth() const override { return _w; }
    int GetHeight() const override { return _h; }
    bool AtEnd() const override { return _atEnd; }
    int GetPos() override { return _pos; }
    std::string GetFilename() const override { return "ends early"; }
    int GetPixelChannels() const override { return 4; }

private:
    int _w, _h;
    std::vector<uint8_t> _pixels;
    VideoFrame _frame;
    bool _atEnd = false;
    int _pos = 0;
};

struct EndsEarlyReaderScope {
    EndsEarlyReaderScope() {
        VideoReader::SetImplFactoryForTests([](const std::string&, int w, int h) { return new EndsEarlyReader(w, h); });
    }
    ~EndsEarlyReaderScope() { VideoReader::SetImplFactoryForTests(nullptr); }
};

// Records the times it is asked for. Pixels show where they came from: red is the
// column and green the row, counted up from the bottom of the image.
class PositionReader : public VideoReaderImpl {
public:
    static constexpr int W = 200, H = 100, LENGTH = 2000;
    explicit PositionReader(std::vector<int>& asked) : _asked(asked), _pixels((size_t)W * H * 4) {
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                uint8_t* p = &_pixels[((size_t)(H - 1 - y) * W + x) * 4];
                p[0] = (uint8_t)x;
                p[1] = (uint8_t)y;
                p[2] = 0;
                p[3] = 255;
            }
        }
        _frame.data = _pixels.data();
        _frame.linesize = W * 4;
        _frame.width = W;
        _frame.height = H;
        _frame.format = VideoPixelFormat::RGBA;
    }
    int GetLengthMS() const override { return LENGTH; }
    void Seek(int, bool) override { _atEnd = false; }
    VideoFrame* GetNextFrame(int t, int) override {
        _asked.push_back(t);
        _atEnd = t > LENGTH;
        return _atEnd ? nullptr : &_frame;
    }
    bool IsValid() const override { return true; }
    int GetWidth() const override { return W; }
    int GetHeight() const override { return H; }
    bool AtEnd() const override { return _atEnd; }
    int GetPos() override { return _asked.empty() ? 0 : _asked.back(); }
    std::string GetFilename() const override { return "positions"; }
    int GetPixelChannels() const override { return 4; }

private:
    std::vector<int>& _asked;
    std::vector<uint8_t> _pixels;
    VideoFrame _frame;
    bool _atEnd = false;
};

struct PositionReaderScope {
    std::vector<int> asked;
    PositionReaderScope() {
        VideoReader::SetImplFactoryForTests([this](const std::string&, int, int) { return new PositionReader(asked); });
    }
    ~PositionReaderScope() { VideoReader::SetImplFactoryForTests(nullptr); }
};

} // namespace

TEST_CASE("Video Slow/Accelerate reaches the end of the clip", "[effects][media]") {
    PositionReaderScope readers;
    TempDir d;
    WriteBytes(d.File("clip.mp4"), "not decoded: the test reader stands in");
    // A 2 s clip over 3.45 s, where the step is not a whole number of ms, and
    // over 120 s, where it is less than one.
    const int effectMS = GENERATE(3450, 120000);
    INFO("effect of " << effectMS << " ms");
    const int last = effectMS / 50 - 1;
    Fx f(Line("L", 16));
    Effect* e = f.Add("Video", "E_CHOICE_Video_DurationTreatment=Slow/Accelerate", { { "E_FILEPICKERCTRL_Video_Filename", d.File("clip.mp4") } }, 0, effectMS);
    f.Run(e, 4, 4, { 0, last / 2, last });
    REQUIRE(readers.asked.size() >= 3);
    const double step = (double)PositionReader::LENGTH / (last + 1);
    CHECK(std::abs(readers.asked.back() - step * last) <= 1);
    CHECK(std::abs(readers.asked[readers.asked.size() - 2] - step * (last / 2)) <= 1);
}

TEST_CASE("Video Manual keeps fractions of a millisecond", "[effects][media]") {
    PositionReaderScope readers;
    TempDir d;
    WriteBytes(d.File("clip.mp4"), "not decoded: the test reader stands in");
    const std::string treatment = GENERATE("Manual", "Manual and Loop");
    INFO(treatment);
    Fx f(Line("L", 16));
    // 0.01 * 50 ms is half a millisecond a frame.
    Effect* e = f.Add("Video", "E_CHOICE_Video_DurationTreatment=" + treatment + ",E_TEXTCTRL_Video_Speed=0.01",
                      { { "E_FILEPICKERCTRL_Video_Filename", d.File("clip.mp4") } }, 0, 5050);
    f.Run(e, 4, 4, Range(0, 100));
    REQUIRE_FALSE(readers.asked.empty());
    CHECK(std::abs(readers.asked.back() - 50) <= 1);
}

TEST_CASE("Video sample spacing is centred on the crop", "[effects][media]") {
    PositionReaderScope readers;
    TempDir d;
    WriteBytes(d.File("clip.mp4"), "not decoded: the test reader stands in");
    struct Crop {
        int left, right, bottom, top;
    };
    const Crop c = GENERATE(Crop{ 0, 100, 0, 100 }, Crop{ 50, 100, 0, 100 }, Crop{ 0, 100, 0, 40 }, Crop{ 20, 60, 50, 90 });
    INFO("crop " << c.left << "-" << c.right << ", " << c.bottom << "-" << c.top);
    Fx f(Line("L", 100));
    Effect* e = f.Add("Video",
                      "E_TEXTCTRL_SampleSpacing=2,E_SLIDER_Video_CropLeft=" + std::to_string(c.left) + ",E_SLIDER_Video_CropRight=" + std::to_string(c.right) +
                          ",E_SLIDER_Video_CropBottom=" + std::to_string(c.bottom) + ",E_SLIDER_Video_CropTop=" + std::to_string(c.top),
                      { { "E_FILEPICKERCTRL_Video_Filename", d.File("clip.mp4") } });
    const xlColor fill(3, 4, 5);
    Frames fr = f.Run(e, 10, 10, { 0 }, &fill);
    // The buffer takes every second pixel of a 20 x 20 block.
    const int x = PositionReader::W * (c.left + c.right) / 200;
    const int y = PositionReader::H * (c.bottom + c.top) / 200;
    CHECK(Rgb(fr.at(0, 0, 0), x - 10, y - 10, 0));
    CHECK(Rgb(fr.at(0, 5, 5), x, y, 0));
    CHECK(Rgb(fr.at(0, 9, 9), x + 8, y + 8, 0));
}

TEST_CASE("The FFmpeg reader plays a video that starts late to its end", "[effects][media]") {
    const int delayMS = GENERATE(200, 6000);
    const int trimmed = GENERATE(0, 2);
    const int lengthMS = delayMS + 400 - 40 * trimmed;
    INFO("delay " << delayMS << ", trimmed " << trimmed);
    TempDir d;
    const std::string file = d.File("greys.mp4");
    WriteBytes(file, GreysStartingAt(delayMS, trimmed));
    HardwareVideoScope scope(false);
    std::vector<int> times{ 0, 0, 40, delayMS / 2 };
    for (int t = delayMS; t < lengthMS; t += 40) {
        times.push_back(t);
    }
    times.insert(times.end(), { 0, lengthMS - 40, delayMS, delayMS + 200 }); // a loop, and jumps
    std::vector<int> greys;
    int length = 0;
    OnWorker([&] {
        VideoReader r(file, 128, 96, false, true);
        length = r.GetLengthMS();
        for (int t : times) {
            if (!greys.empty() && t < times[greys.size() - 1]) {
                r.Seek(t);
            }
            VideoFrame* f = r.GetNextFrame(t, 0);
            greys.push_back(f ? GreyAt(*f) : -1);
        }
    });
    CHECK(length == lengthMS);
    REQUIRE(greys.size() == times.size());
    for (size_t i = 0; i < times.size(); ++i) {
        INFO("request " << i << " at " << times[i] << " ms");
        CHECK(std::abs(greys[i] - (20 + 23 * (trimmed + std::max(times[i] - delayMS, 0) / 40))) <= 4);
    }
}

// Ten frames at 25 fps in a Matroska file, which has no frame count.
const char* kTenFramesMkv =
    "GkXfo6NChoEBQveBAULygQRC84EIQoKIbWF0cm9za2FCh4EEQoWBAhhTgGcBAAAAAAACgxFNm3TAv4RpOpMSTbuLU6uEFUmpZlOsgaFNu4tTq4QWVK5r"
    "U6yBzE27jFOrhBJUw2dTrIIBYU27jFOrhBxTu2tTrIICZ+wBAAAAAAAAUwAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAFUmpZqa/hNWPkj0q17GDD0JATYCETGF2ZldBhExhdmZEiYhAeQAAAAAAABZUrmtA"
    "j7+EjsdwjK4BAAAAAAAAgNeBAXPFiAAAAAAAAAABnIEAIrWcg3VuZIiBAIaPVl9NUEVHNC9JU08vQVZDg4EBI+ODhAJiWgDgkLCBILqBIJqBAlWwhFW5"
    "gQFV7oEA7AEAAAAAAAACAABjoqUBQsAK/+EAFmdCwAraJbARAAADAAEAAAMAMg8SJqABAARozg/IElTDZ9e/hO+2Ijtzc85jwItjxYgAAAAAAAAAAWfI"
    "mUWjh0VOQ09ERVJEh4xMYXZjIGxpYngyNjRnyKFFo4hEVVJBVElPTkSHkzAwOjAwOjAwLjQwMDAwMDAwMAAfQ7Z1QKS/hJpHLFrngQCjkoEAAIAAAAAK"
    "ZYiEOiYoDJ114KONgQAoAAAAAAVBmiAmi6ONgQBQAAAAAAVBmkAqi6ONgQB4AAAAAAVBmmAqi6ONgQCgAAAAAAVBmoAqi6ONgQDIAAAAAAVBmqAqi6ON"
    "gQDwAAAAAAVBmsAqi6ONgQEYAAAAAAVBmuAqi6ONgQFAAAAAAAVBmwAqi6ONgQFoAAAAAAVBmyAqixxTu2uXv4S0PYjXu4+zgQC3iveBAfGCAb3wgQk=";

TEST_CASE("The FFmpeg length of a video follows its edit list", "[effects][media]") {
    TempDir d;
    const auto length = [&](const char* name, const std::string& bytes) {
        const std::string file = d.File(name);
        WriteBytes(file, bytes);
        const long fromFile = FFmpegVideoReader::GetVideoLengthStatic(file);
        HardwareVideoScope scope(false);
        long read = 0;
        OnWorker([&] { read = VideoReader(file, 128, 96, false, true).GetLengthMS(); });
        CHECK(read == fromFile);
        return fromFile;
    };
    CHECK(length("plain.mp4", Mp4(kTenGreysMp4)) == 400);
    CHECK(length("late.mp4", GreysStartingAt(200)) == 600);
    CHECK(length("trimmed.mp4", GreysStartingAt(0, 2)) == 320);
    CHECK(length("both.mp4", GreysStartingAt(200, 2)) == 520);
    CHECK(length("within.mp4", GreysStartingAt(100, 5)) == 300);
    CHECK(length("ten.mkv", Mp4(kTenFramesMkv)) == 400);

    // With its Duration element blanked, as in a recording that was cut off.
    std::string unknown = Mp4(kTenFramesMkv);
    const size_t duration = unknown.find("\x44\x89\x88");
    REQUIRE(duration != std::string::npos);
    unknown.replace(duration, 2, "\xEC\x89");
    CHECK(length("unknown.mkv", unknown) >= 0);
}

TEST_CASE("A video reader opened for its length and size alone gives the same ones", "[effects][media]") {
    const bool hardware = GENERATE(false, true);
    // The second and third have an edit list, for which a hardware reader reads a frame.
    const char* data = GENERATE(kTenGreysMp4, kBFramesMp4, kDelayedMp4);
    INFO("hardware " << hardware);
    TempDir d;
    const std::string file = d.File("clip.mp4");
    WriteBytes(file, Mp4(data));
    HardwareVideoScope scope(hardware);
    const auto info = [&](bool infoOnly) {
        std::tuple<int, int, int> found;
        OnWorker([&] {
            VideoReader r(file, 100, 100, false, true, true, false, false, infoOnly);
            found = { r.GetLengthMS(), r.GetWidth(), r.GetHeight() };
        });
        return found;
    };
    CHECK(std::get<0>(info(true)) > 0);
    CHECK(info(true) == info(false));
}

TEST_CASE("The compatibility of a video is looked at again when the file changes", "[effects][media][compat]") {
    TempDir d;
    const std::string file = d.File("clip.mp4");
    WriteBytes(file, Mp4(kTenGreysMp4));
    CHECK(MediaCompatibility::CheckVideoFile(file).empty());
    CHECK(MediaCompatibility::CheckVideoFile(file).empty());
    WriteBytes(file, std::string(4096, 'z'));
    CHECK_FALSE(MediaCompatibility::CheckVideoFile(file).empty());
    WriteBytes(file, Mp4(kTenGreysMp4));
    CHECK(MediaCompatibility::CheckVideoFile(file).empty());

    // with the time and size it had
    const auto time = std::filesystem::last_write_time(file);
    WriteBytes(file, std::string(Mp4(kTenGreysMp4).size(), 'z'));
    std::filesystem::last_write_time(file, time);
    CHECK_FALSE(MediaCompatibility::CheckVideoFile(file).empty());
}

TEST_CASE("Video check settings takes the start time off the clip's length", "[effects][media]") {
    PositionReaderScope readers; // a clip of 2 s
    TempDir d;
    WriteBytes(d.File("clip.mp4"), "not decoded: the test reader stands in");
    Fx f(Line("L", 16));
    Effect* e = f.Add("Video", "E_CHOICE_Video_DurationTreatment=Normal", { { "E_FILEPICKERCTRL_Video_Filename", d.File("clip.mp4") } });
    const auto isShort = [&](const char* start) {
        e->GetSettings()["E_TEXTCTRL_Video_Starttime"] = start;
        const auto r = f.Get("Video")->CheckEffectSettings(e->GetSettings(), nullptr, f.model, e, true);
        return std::any_of(r.begin(), r.end(), [](const std::string& x) { return x.find("is shorter") != std::string::npos; });
    };
    CHECK_FALSE(isShort("0"));
    CHECK_FALSE(isShort("1.0"));
    CHECK(isShort("1.5"));
}

TEST_CASE("A video reader serves the last frame until the clip's length", "[effects][media]") {
    TempDir d;
    const std::string file = d.File("greys.mp4");
    struct Clip {
        const char* data;
        int lastMS;
        int lastGrey;
    };
    const Clip clip = GENERATE(Clip{ kTenGreysMp4, 360, 227 }, Clip{ kThirtyFpsMp4, 1034, 237 });
    WriteBytes(file, Mp4(clip.data));
    const bool hardware = GENERATE(false, true);
    // 25 ms requests land in the second half of a frame, and 100 ms ones can pass
    // the last frame without asking for it.
    const int step = GENERATE(25, 50, 100);
    INFO("last frame at " << clip.lastMS << ", hardware " << hardware << ", step " << step);
    HardwareVideoScope scope(hardware);

    struct Served {
        int pass, t;
        int grey; // -1: no frame
        bool atEnd;
    };
    std::vector<Served> served;
    int length = 0;
    OnWorker([&] {
        VideoReader r(file, 128, 96, false, true);
        if (!r.IsValid()) {
            return;
        }
        length = r.GetLengthMS();
        for (int pass = 0; pass < 2; ++pass) {
            r.Seek(0);
            for (int t = 0; t <= length + step; t += step) {
                VideoFrame* f = r.GetNextFrame(t, 0);
                served.push_back({ pass, t, f ? GreyAt(*f) : -1, r.AtEnd() });
            }
        }
    });
    REQUIRE(length > clip.lastMS);
    for (const Served& s : served) {
        INFO("pass " << s.pass << " at " << s.t << " of " << length << " ms");
        CHECK(s.atEnd == (s.t > length));
        CHECK((s.grey == -1) == (s.t > length));
        if (s.t >= clip.lastMS && s.t <= length) {
            CHECK(std::abs(s.grey - clip.lastGrey) <= 4);
        }
    }
}

namespace {

// The same ten greys with a second keyframe at the sixth, and stored times that
// start at 0 (ffmpeg -movflags negative_cts_offsets).
const char* kTwoKeysMp4 =
    "AAAAJGZ0eXBpc280AAACAGlzbzRpc29taXNvMmF2YzFtcDQxAAADeW1vb3YAAABsbXZoZAAAAAAAAAAAAAAAAAAAA+gAAAGQAAEAAAEAAAAAAAAAAAAA"
    "AAABAAAAAAAAAAAAAAAAAAAAAQAAAAAAAAAAAAAAAAAAQAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAIAAALIdHJhawAAAFx0a2hkAAAAAwAA"
    "AAAAAAAAAAAAAQAAAAAAAAGQAAAAAAAAAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAAAAAQAAAAAAAAAAAAAAAAAAQAAAAACAAAAAYAAAAAAAJGVkdHMA"
    "AAAcZWxzdAAAAAAAAAABAAABkAAAAAAAAQAAAAACQG1kaWEAAAAgbWRoZAAAAAAAAAAAAAAAAAAAMgAAABQAVcQAAAAAAC1oZGxyAAAAAAAAAAB2aWRl"
    "AAAAAAAAAAAAAAAAVmlkZW9IYW5kbGVyAAAAAettaW5mAAAAFHZtaGQAAAABAAAAAAAAAAAAAAAkZGluZgAAABxkcmVmAAAAAAAAAAEAAAAMdXJsIAAA"
    "AAEAAAGrc3RibAAAAL9zdHNkAAAAAAAAAAEAAACvYXZjMQAAAAAAAAABAAAAAAAAAAAAAAAAAAAAAACAAGAASAAAAEgAAAAAAAAAAQxMYXZjIGxpYngy"
    "NjQAAAAAAAAAAAAAAAAAAAAAAAAAABj//wAAADVhdmNDAWQACv/hABhnZAAKrNlCDbARAAADAAEAAAMAMg8SJZYBAAZo6+PLIsD9+PgAAAAAEHBhc3AA"
    "AAABAAAAAQAAABRidHJ0AAAAAAAAHSQAAAAAAAAAGHN0dHMAAAAAAAAAAQAAAAoAAAIAAAAAGHN0c3MAAAAAAAAAAgAAAAEAAAAGAAAASGN0dHMBAAAA"
    "AAAABwAAAAEAAAAAAAAAAQAABAAAAAAC///+AAAAAAIAAAAAAAAAAQAABAAAAAAC///+AAAAAAEAAAAAAAAAHHN0c2MAAAAAAAAAAQAAAAEAAAAKAAAA"
    "AQAAADxzdHN6AAAAAAAAAAAAAAAKAAAALwAAABMAAAA6AAAADAAAABwAAAAuAAAAEwAAADoAAAA6AAAAHAAAABRzdGNvAAAAAAAAAAEAAAOtAAAAPXVk"
    "dGEAAAA1bWV0YQAAAAAAAAAhaGRscgAAAAAAAAAAbWRpcmFwcGwAAAAAAAAAAAAAAAAIaWxzdAAAAAhmcmVlAAABfW1kYXQAAAArZYiEADP//vbsvgU1"
    "xoBQlxEsxdpKcD4su6c5qSQjrMqgsIM2gABIQIg7YQAAAA9BmiNj4H4DwQr//jhAMmAAAAA2QZ5BeIV/+gJwdbEfGBTv2skjEciMAtBC5DSJBEzoPAQ1"
    "6rwzRA74GdKtWfAepEwCI3gOO2mRAAAACAGeYmpCvwHJAAAAGEGaZEuoQhBaIfA/AqQPwKACFf/+OEAyYQAAACpliIIADv/+906/Anq5qA5JXCvbKpCZ"
    "Z/dKOHZ6SqCcObWqi6AAA+AFgg8AAAAPQZojY+B+A9EL//6MsA2ZAAAANkGeQXiFf/oCcHWxHxgU79rJIxHIjALQQuQ0iQRM6DwENeq8M0QO+BnSrVnw"
    "HqRMAiN4DjtpkQAAADYBnmJqQr/6AnhuzIxrlO/aySMRyIwC0ELkNIkETOg8BDXqvDNEDvgZ0q1Z8B6kTAIjeA47aZAAAAAYQZpkS6hCEFoh8D8C5A/A"
    "sAIV//44QDJg";

// That clip cut at the third grey and stored as a fragmented file, where FFmpeg
// marks no frames as cut.
const char* kFragmentedTrimMp4 =
    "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"
    "AQEAAAAQbWZybwAAAAAAAABW";

void PutBE32(std::string& bytes, size_t at, uint32_t v) {
    REQUIRE(at + 4 <= bytes.size());
    for (int i = 0; i < 4; ++i) {
        bytes[at + i] = (char)(v >> (24 - 8 * i));
    }
}

// A clip with an edit list that trims `frames` off the start. `first` is the
// stored time of its first frame.
std::string TrimmedMp4(int frames, const char* clip = kBFramesMp4, int first = 1024) {
    std::string bytes = Mp4(clip);
    const size_t elst = bytes.find("elst");
    REQUIRE(elst != std::string::npos);
    const size_t mvhd = bytes.find("mvhd");
    REQUIRE(mvhd != std::string::npos);
    PutBE32(bytes, mvhd + 20, 400 - 40 * frames);   // the movie's length, in ms
    PutBE32(bytes, elst + 12, 400 - 40 * frames);   // duration, in ms
    PutBE32(bytes, elst + 16, first + 512 * frames); // where it starts, 512 to a frame
    return bytes;
}

// The delayed clip starting at `ms` instead.
std::string DelayedMp4(int ms) {
    std::string bytes = Mp4(kDelayedMp4);
    PutBE32(bytes, bytes.find("mvhd") + 20, ms + 400);
    PutBE32(bytes, bytes.find("elst") + 12, ms); // the empty edit
    return bytes;
}

// The delayed clip with two frames trimmed off as well.
std::string DelayedTrimmedMp4() {
    std::string bytes = Mp4(kDelayedMp4);
    PutBE32(bytes, bytes.find("mvhd") + 20, 600 - 80);
    PutBE32(bytes, bytes.find("elst") + 24, 400 - 80); // the second entry's duration
    PutBE32(bytes, bytes.find("elst") + 28, 1024 + 512 * 2);
    return bytes;
}

} // namespace

TEST_CASE("A video reader follows the file's edit list", "[effects][media]") {
    struct Clip {
        const char* name;
        std::string bytes;
        int startMS;  // when the first frame shows
        int firstGrey; // which of the ten greys that is
    };
    const int which = GENERATE(0, 1, 2, 3, 4, 5);
    const Clip clip = which == 0   ? Clip{ "B-frames", Mp4(kBFramesMp4), 0, 0 }
                      : which == 1 ? Clip{ "delayed", Mp4(kDelayedMp4), 200, 0 }
                      : which == 2 ? Clip{ "trimmed", TrimmedMp4(2), 0, 2 }
                      : which == 5 ? Clip{ "delayed by the reordering", DelayedMp4(80), 80, 0 }
                      : which == 3 ? Clip{ "delayed and trimmed", DelayedTrimmedMp4(), 200, 2 }
                                   : Clip{ "trimmed, two keyframes", TrimmedMp4(2, kTwoKeysMp4, 0), 0, 2 };
    const bool hardware = GENERATE(false, true);
    INFO(clip.name << ", hardware " << hardware);
    TempDir d;
    const std::string file = d.File("edits.mp4");
    WriteBytes(file, clip.bytes);
    HardwareVideoScope scope(hardware);

    struct Served {
        int t;
        int grey; // -1: no frame
    };
    std::vector<Served> served;
    int length = 0;
    OnWorker([&] {
        VideoReader r(file, 128, 96, false, true);
        if (!r.IsValid()) {
            return;
        }
        length = r.GetLengthMS();
        std::vector<int> forwards;
        for (int t = 0; t < length; t += 40) {
            forwards.push_back(t);
        }
        // The Video effect asks for its first frame twice.
        std::vector<int> times{ 0 };
        times.insert(times.end(), forwards.begin(), forwards.end());
#ifdef __APPLE__
        // Only here is `hardware` sure not to fall back to the FFmpeg reader,
        // which needs a seek to step back in a clip this short.
        if (hardware) {
            times.insert(times.end(), forwards.rbegin(), forwards.rend());
        }
#endif
        for (int t : times) {
            VideoFrame* f = r.GetNextFrame(t, 0);
            served.push_back({ t, f ? GreyAt(*f) : -1 });
        }
        // Seeking backwards first, so a seek near the start finds a later frame loaded.
        std::vector<int> seeks(forwards.rbegin(), forwards.rend());
        seeks.insert(seeks.end(), forwards.begin(), forwards.end());
        for (int t : seeks) {
            r.Seek(t);
            VideoFrame* f = r.GetNextFrame(t, 0);
            served.push_back({ t, f ? GreyAt(*f) : -1 });
        }
    });
    REQUIRE(length >= 320);
    for (const Served& s : served) {
        INFO("at " << s.t << " of " << length << " ms");
        const int frame = std::min(clip.firstGrey + std::max(s.t - clip.startMS, 0) / 40, 9);
        CHECK(std::abs(s.grey - (20 + 23 * frame)) <= 4);
    }
}

TEST_CASE("A video that starts long after its file shows its first frame until then", "[effects][media]") {
    const bool hardware = GENERATE(false, true);
    INFO("hardware " << hardware);
    TempDir d;
    const std::string file = d.File("late.mp4");
    WriteBytes(file, DelayedMp4(6000));
    HardwareVideoScope scope(hardware);
    const std::vector<std::pair<int, int>> expected{ { 0, 0 }, { 0, 0 }, { 40, 0 }, { 3000, 0 }, { 5960, 0 }, { 6000, 0 }, { 6040, 1 }, { 6200, 5 } };
    std::vector<int> greys;
    int length = 0;
    OnWorker([&] {
        VideoReader r(file, 128, 96, false, true);
        length = r.IsValid() ? r.GetLengthMS() : 0;
        for (const auto& [t, frame] : expected) {
            VideoFrame* f = r.IsValid() ? r.GetNextFrame(t, 0) : nullptr;
            greys.push_back(f ? GreyAt(*f) : -1);
        }
    });
    REQUIRE(length >= 400);
    for (size_t i = 0; i < expected.size(); ++i) {
        if (expected[i].first >= length) {
            break; // a reader may leave the delay out of the length
        }
        INFO("at " << expected[i].first << " of " << length << " ms");
        CHECK(std::abs(greys[i] - (20 + 23 * expected[i].second)) <= 4);
    }
}

TEST_CASE("The edit list shift of a video file", "[effects][media]") {
    TempDir d;
    int clips = 0;
    const auto shift = [&](const std::string& bytes) {
        // The answer is kept by file name, size and time, and most of these are one size.
        const std::string file = d.File("edits" + std::to_string(clips++) + ".mp4");
        WriteBytes(file, bytes);
        return FFmpegVideoReader::GetEditListShift(file);
    };
    const auto moves = [&](const std::string& bytes, int shiftMS, int firstShownMS) {
        const EditListShift s = shift(bytes);
        CHECK_FALSE(s.NeedsFFmpeg());
        CHECK(s.shift == shiftMS * 10000);
        CHECK(s.firstShown == firstShownMS * 10000);
    };
    moves(Mp4(kTenGreysMp4), 0, 0);
    moves(Mp4(kBFramesMp4), 80, 0);
    moves(Mp4(kDelayedMp4), -120, 200);
    moves(DelayedMp4(80), 0, 80);
    moves(Mp4(kTwoKeysMp4), 0, 0);

    // The first frame stored shown after the third, as at an open GOP, with a list
    // that starts at `start`.
    const auto leading = [](uint32_t start) {
        std::string bytes = Mp4(kBFramesMp4);
        PutBE32(bytes, bytes.find("ctts") + 16, 2048);
        PutBE32(bytes, bytes.find("elst") + 16, start);
        return bytes;
    };
    CHECK(shift(leading(1536)).NeedsFFmpeg());
    CHECK_FALSE(shift(leading(1536)).trimmed);
    CHECK(shift(leading(2048)).trimmed);

    // A list of no length cuts every frame, but not off the start.
    std::string noLength = Mp4(kBFramesMp4);
    PutBE32(noLength, noLength.find("elst") + 12, 0);
    CHECK_FALSE(shift(noLength).trimmed);

    // Two frames with negative offsets in the delayed clip.
    std::string negative = Mp4(kDelayedMp4);
    negative[negative.find("ctts") + 4] = 1; // version 1: signed offsets
    PutBE32(negative, negative.find("ctts") + 32, (uint32_t)-512);
    PutBE32(negative, negative.find("elst") + 28, 512);
    CHECK_FALSE(shift(negative).trimmed);
    CHECK(shift(negative).NeedsFFmpeg());

    CHECK(shift(Mp4(kBFramesAvi)).shift == 0);

    CHECK_FALSE(shift(TrimmedMp4(0)).trimmed);
    CHECK(shift(TrimmedMp4(1)).trimmed);
    CHECK(shift(TrimmedMp4(2)).trimmed);
    CHECK(shift(DelayedTrimmedMp4()).trimmed);
    CHECK(shift(Mp4(kFragmentedTrimMp4)).trimmed);

    // The fragmented clip with a list that moves nothing: its times are left alone.
    std::string fragmented = Mp4(kFragmentedTrimMp4);
    PutBE32(fragmented, fragmented.find("elst") + 16, 0);
    moves(fragmented, 0, 0);
    CHECK(shift(TrimmedMp4(2, kTwoKeysMp4, 0)).trimmed);
    CHECK(shift(TrimmedMp4(6, kTwoKeysMp4, 0)).trimmed); // FFmpeg starts at the second keyframe

    // A file that can't be read yet is looked at again.
    const std::string late = d.File("late.mp4");
    const std::string good = Mp4(kBFramesMp4);
    WriteBytes(late, std::string(good.size(), 'x'));
    const auto written = std::filesystem::last_write_time(late);
    CHECK(FFmpegVideoReader::GetEditListShift(late).shift == 0);
    WriteBytes(late, good);
    std::filesystem::last_write_time(late, written);
    CHECK(FFmpegVideoReader::GetEditListShift(late).shift == 800000);
}

// Forty greys from 20 up in steps of 5, at 25 fps with a keyframe every eight.
const char* kFortyGreysMp4 =
    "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";

struct VideoEdit {
    int ms;            // on the timeline
    int fromMS;        // into the video, or -1 for none
    double speed = 1.0;
};

// A clip with these edits, and optionally with 10 ms between its first
// twenty frames and 70 ms between the rest.
static std::string FortyGreysEdited(const std::vector<VideoEdit>& edits, bool uneven = false, const char* clip = kFortyGreysMp4) {
    std::string b = Mp4(clip);
    const auto be32 = [](uint32_t v) {
        return std::string{ (char)(v >> 24), (char)(v >> 16), (char)(v >> 8), (char)v };
    };
    const auto get = [&](size_t at) {
        return (uint32_t)(uint8_t)b[at] << 24 | (uint32_t)(uint8_t)b[at + 1] << 16 | (uint32_t)(uint8_t)b[at + 2] << 8 | (uint8_t)b[at + 3];
    };
    // Replaces a table's entries, and moves everything after it.
    const auto setEntries = [&](const char* table, size_t entrySize, uint32_t count, const std::string& entries,
                                std::initializer_list<const char*> parents) {
        const size_t at = b.find(table);
        REQUIRE(at != std::string::npos);
        const uint32_t grown = (uint32_t)(entries.size() - get(at + 8) * entrySize);
        for (const char* box : parents) {
            const size_t size = b.find(box) - 4;
            b.replace(size, 4, be32(get(size) + grown));
        }
        b.replace(at + 12, get(at + 8) * entrySize, entries);
        b.replace(at + 8, 4, be32(count));
        for (size_t stco = b.find("stco"); stco != std::string::npos; stco = b.find("stco", stco + 4)) {
            for (uint32_t i = 0; i < get(stco + 8); ++i) {
                b.replace(stco + 12 + 4 * i, 4, be32(get(stco + 12 + 4 * i) + grown));
            }
        }
    };
    constexpr int UNITS_PER_40MS = 512;
    std::string entries;
    int lengthMS = 0;
    for (const auto& e : edits) {
        entries += be32(e.ms) + be32(e.fromMS < 0 ? 0xFFFFFFFF : e.fromMS * UNITS_PER_40MS / 40) + be32((uint32_t)(e.speed * 0x10000));
        lengthMS += e.ms;
    }
    setEntries("elst", 12, (uint32_t)edits.size(), entries, { "moov", "trak", "edts", "elst" });
    if (uneven) {
        setEntries("stts", 8, 2, be32(20) + be32(UNITS_PER_40MS / 4) + be32(20) + be32(UNITS_PER_40MS * 7 / 4),
                   { "moov", "trak", "mdia", "minf", "stbl", "stts" });
    }
    b.replace(b.find("mvhd") + 20, 4, be32(lengthMS));
    b.replace(b.find("tkhd") + 24, 4, be32(lengthMS));
    return b;
}

// The frame of kFortyGreysMp4 that a reader serves at each time, or -1. `step` is
// for a clip whose greys are further apart.
static std::vector<int> FramesServed(const std::string& file, const std::vector<int>& times, int step = 5) {
    std::vector<int> frames;
    OnWorker([&] {
        VideoReader r(file, 32, 32, false, true);
        for (size_t i = 0; i < times.size(); ++i) {
            if (i > 0 && times[i] < times[i - 1]) {
                r.Seek(times[i]);
            }
            VideoFrame* f = r.GetNextFrame(times[i], 0);
            const int grey = f ? GreyAt(*f) : -1;
            frames.push_back(grey < 0 ? -1 : (grey - 20 + step / 2) / step);
        }
    });
    return frames;
}

TEST_CASE("A video that joins several parts is left to FFmpeg", "[effects][media]") {
    TempDir d;
    int clips = 0;
    const auto shift = [&](const std::vector<VideoEdit>& edits) {
        const std::string file = d.File("joined" + std::to_string(clips++) + ".mp4");
        WriteBytes(file, FortyGreysEdited(edits));
        return FFmpegVideoReader::GetEditListShift(file);
    };
    CHECK(shift({ { 400, 0 }, { 400, 800 } }).NeedsFFmpeg());
    CHECK(shift({ { 400, 0 }, { 400, -1 }, { 400, 400 } }).NeedsFFmpeg()); // a gap
    CHECK(shift({ { 1600, 0 }, { 800, 0 } }).NeedsFFmpeg());               // a repeat
    CHECK_FALSE(shift({ { 400, 0 }, { 400, 400 } }).NeedsFFmpeg());        // cut, but nothing taken out
    CHECK_FALSE(shift({ { 200, -1 }, { 1600, 0 } }).NeedsFFmpeg());
    CHECK_FALSE(shift({ { 800, 0 } }).NeedsFFmpeg()); // only the end
}

TEST_CASE("Every reader plays the parts of a joined video", "[effects][media]") {
    const bool hardware = GENERATE(false, true);
    INFO("hardware " << hardware);
    TempDir d;
    const std::string file = d.File("greys.mp4");
    // The second part has no keyframe of its own, so all before it are decoded and
    // cut. Not the forty greys: some GPUs decode no picture as small as 32x32. Nor
    // a clip with B-frames, whose second part FFmpeg shows a frame late.
    HardwareVideoScope scope(hardware);
    const std::vector<int> times{ 0, 80, 120, 160, 240, 40, 200, 0, 120, 0, 240, 160, 80 };
    WriteBytes(file, FortyGreysEdited({ { 160, 0 }, { 120, 280 } }, false, kTenGreysMp4));
    CHECK(FramesServed(file, times, 23) == std::vector<int>{ 0, 2, 3, 7, 9, 1, 8, 0, 3, 0, 9, 7, 2 });
    const std::string swapped = d.File("swapped.mp4");
    WriteBytes(swapped, FortyGreysEdited({ { 120, 280 }, { 160, 0 } }, false, kTenGreysMp4));
    CHECK(FramesServed(swapped, times, 23) == std::vector<int>{ 7, 9, 0, 1, 3, 8, 2, 7, 0, 7, 3, 1, 9 });
}

TEST_CASE("The FFmpeg reader goes back to before the first frame it was asked for", "[effects][media]") {
    TempDir d;
    const std::string file = d.File("greys.mp4");
    const int delay = GENERATE(0, 200);
    INFO("delay " << delay);
    WriteBytes(file, delay == 0 ? Mp4(kFortyGreysMp4) : FortyGreysEdited({ { delay, -1 }, { 1600, 0 } }));
    HardwareVideoScope scope(false);
    std::vector<int> times;
    for (int t : { 1000, 0, 1040, 400, 40, 0 }) {
        times.push_back(t + delay);
    }
    std::vector<int> frames{ 25, 0, 26, 10, 1, 0 };
    if (delay > 0) {
        times.insert(times.end(), { 1200, 100, 60, 0 }); // before the video starts
        frames.insert(frames.end(), { 25, 0, 0, 0 });
    }
    CHECK(FramesServed(file, times) == frames);
    if (delay > 0) {
        CHECK(FramesServed(file, { 1200, 100, 60, 200 }) == std::vector<int>{ 25, 0, 0, 0 });
    }
}

TEST_CASE("The FFmpeg reader seeks to the right part of a joined video", "[effects][media]") {
    TempDir d;
    const std::string file = d.File("greys.mp4");
    // Backwards through three parts, with cut frames before two of them, and a repeat.
    WriteBytes(file, FortyGreysEdited({ { 400, 200 }, { 200, 1200 }, { 400, 200 } }));
    HardwareVideoScope scope(false);
    CHECK(FramesServed(file, { 960, 600, 560, 400, 360, 200, 0, 440, 40, 640, 0 }) ==
          std::vector<int>{ 14, 5, 34, 30, 14, 10, 5, 31, 6, 6, 5 });
}

TEST_CASE("The FFmpeg length of a video is where its edit list ends", "[effects][media]") {
    struct Clip {
        const char* name;
        std::vector<VideoEdit> edits;
        int lengthMS;
        bool uneven = false;
    };
    const Clip clip = GENERATE(Clip{ "all", { { 1600, 0 } }, 1600 },
                               Clip{ "late, cut to one frame", { { 200, -1 }, { 40, 1560 } }, 240 },
                               Clip{ "late, cut to frames of different lengths", { { 200, -1 }, { 85, 200 } }, 285, true },
                               Clip{ "very late, cut to one frame", { { 6000, -1 }, { 40, 1560 } }, 6040 },
                               Clip{ "played, then its first half again", { { 1600, 0 }, { 800, 0 } }, 2400 },
                               Clip{ "two parts", { { 400, 0 }, { 400, 800 } }, 800 });
    INFO(clip.name);
    TempDir d;
    const std::string file = d.File("greys.mp4");
    WriteBytes(file, FortyGreysEdited(clip.edits, clip.uneven));
    HardwareVideoScope scope(false);
    int read = 0;
    OnWorker([&] { read = VideoReader(file, 32, 32, false, true).GetLengthMS(); });
    CHECK(FFmpegVideoReader::GetVideoLengthStatic(file) == clip.lengthMS);
    CHECK(read == clip.lengthMS);
}

TEST_CASE("The FFmpeg reader goes back to the first frame of a trimmed video", "[effects][media]") {
    TempDir d;
    const std::string file = d.File("greys.mp4");
    const int first = GENERATE(5, 8, 12); // 8 is a keyframe
    INFO("trimmed to frame " << first);
    WriteBytes(file, FortyGreysEdited({ { 1000, first * 40 } }));
    HardwareVideoScope scope(false);
    CHECK(FramesServed(file, { 0, 40, 600, 0, 40 }) == std::vector<int>{ first, first + 1, first + 15, first, first + 1 });
}

#ifdef __APPLE__
TEST_CASE("A video reader serves the last frame that decodes when the last one is damaged", "[effects][media]") {
    struct Clip {
        const char* data;
        size_t offset, size; // the last video sample
        int lastMS, grey;
        int damaged = 1; // that one and those before it
    };
    const Clip clip = GENERATE(Clip{ kTenGreysMp4, 1785, 26, 360, 204 }, Clip{ kIntraMp4, 940, 48, 100, 66 },
                               Clip{ kTenGreysMp4, 1785, 26, 320, 181, 2 }, Clip{ kIntraMp4, 940, 48, 66, 43, 2 });
    INFO("last frame at " << clip.lastMS << ", " << clip.damaged << " damaged");
    TempDir d;
    const std::string file = d.File("damaged.mp4");
    std::string bytes = Mp4(clip.data);
    for (int i = 0; i < clip.damaged; ++i) {
        bytes.replace(clip.offset - i * clip.size + 4, clip.size - 4, clip.size - 4, '\xff');
    }
    WriteBytes(file, bytes);
    HardwareVideoScope scope(true);
    std::vector<std::pair<int, int>> greys;
    int length = 0;
    OnWorker([&] {
        VideoReader r(file, 128, 96, false, true);
        length = r.GetLengthMS();
        for (int t = 0; t <= length; t += 10) {
            VideoFrame* f = r.GetNextFrame(t, 0);
            greys.push_back({ t, f && !r.AtEnd() ? GreyAt(*f) : -1 });
        }
    });
    REQUIRE(length >= clip.lastMS + 30);
    for (const auto& [t, grey] : greys) {
        INFO("at " << t << " ms");
        CHECK(grey != -1);
        if (t >= clip.lastMS) {
            CHECK(std::abs(grey - clip.grey) <= 4);
        }
    }
}

TEST_CASE("The AVFoundation reader plays a video that starts late to its end", "[effects][media]") {
    const int delayMS = GENERATE(200, 6000);
    const int trimmed = GENERATE(0, 2);
    const int lengthMS = delayMS + 400 - 40 * trimmed;
    INFO("delay " << delayMS << ", trimmed " << trimmed);
    TempDir d;
    const std::string file = d.File("greys.mp4");
    WriteBytes(file, GreysStartingAt(delayMS, trimmed));
    HardwareVideoScope scope(true);
    std::vector<int> times{ 0, 0, 40, delayMS / 2 };
    for (int t = delayMS; t < lengthMS; t += 40) {
        times.push_back(t);
    }
    times.insert(times.end(), { 0, lengthMS - 40, delayMS, delayMS + 200 }); // a loop, and jumps
    std::vector<int> greys;
    int length = 0;
    OnWorker([&] {
        VideoReader r(file, 128, 96, false, true);
        length = r.GetLengthMS();
        for (int t : times) {
            if (!greys.empty() && t < times[greys.size() - 1]) {
                r.Seek(t);
            }
            VideoFrame* f = r.GetNextFrame(t, 0);
            greys.push_back(f ? GreyAt(*f) : -1);
        }
    });
    CHECK(length == lengthMS);
    REQUIRE(greys.size() == times.size());
    for (size_t i = 0; i < times.size(); ++i) {
        INFO("request " << i << " at " << times[i] << " ms");
        CHECK(std::abs(greys[i] - (20 + 23 * (trimmed + std::max(times[i] - delayMS, 0) / 40))) <= 4);
    }
}

TEST_CASE("A trimmed video first read partway in still shows its start", "[effects][media]") {
    TempDir d;
    const std::string file = d.File("greys.mp4");
    std::string bytes = Mp4(kFortyGreysMp4);
    const size_t elst = bytes.find("elst");
    REQUIRE(elst != std::string::npos);
    bytes[elst + 14] = (char)(1400 >> 8); // five frames off the start: the length in ms,
    bytes[elst + 15] = (char)(1400 & 0xFF);
    bytes[elst + 18] = (char)(512 * 5 >> 8); // and where it begins, 512 to a frame
    WriteBytes(file, bytes);
    HardwareVideoScope scope(true);
    std::vector<int> times{ 1000, 1040, 1080, 0, 40, 200, 400, 800, 1200, 600, 120, 0 };
    std::vector<int> greys;
    OnWorker([&] {
        VideoReader r(file, 32, 32, false, true);
        for (int t : times) {
            if (!greys.empty() && t < times[greys.size() - 1]) {
                r.Seek(t);
            }
            VideoFrame* f = r.GetNextFrame(t, 0);
            greys.push_back(f ? GreyAt(*f) : -1);
        }
    });
    REQUIRE(greys.size() == times.size());
    for (size_t i = 0; i < times.size(); ++i) {
        INFO("request " << i << " at " << times[i] << " ms");
        CHECK(std::abs(greys[i] - (20 + 5 * (5 + times[i] / 40))) <= 2);
    }
}

TEST_CASE("A video cut partway through a frame starts with that frame", "[effects][media]") {
    TempDir d;
    const std::string file = d.File("greys.mp4");
    std::string bytes = Mp4(kFortyGreysMp4);
    const size_t elst = bytes.find("elst");
    REQUIRE(elst != std::string::npos);
    const int frame = GENERATE(0, 7, 8); // 8 is a keyframe
    const int cutMS = GENERATE(10, 30);
    INFO("cut " << cutMS << " ms into frame " << frame);
    const int from = 512 * frame + 512 * cutMS / 40;
    bytes[elst + 18] = (char)(from >> 8);
    bytes[elst + 19] = (char)(from & 0xFF);
    WriteBytes(file, bytes);
    HardwareVideoScope scope(true);
    const std::vector<int> times{ 0, 0, 5, 20, 30, 70, 600, 0, 30 };
    std::vector<int> greys;
    OnWorker([&] {
        VideoReader r(file, 32, 32, false, true);
        for (int t : times) {
            if (!greys.empty() && t < times[greys.size() - 1]) {
                r.Seek(t);
            }
            VideoFrame* f = r.GetNextFrame(t, 0);
            greys.push_back(f ? GreyAt(*f) : -1);
        }
    });
    REQUIRE(greys.size() == times.size());
    for (size_t i = 0; i < times.size(); ++i) {
        INFO("request " << i << " at " << times[i] << " ms");
        // The cut frame is on screen at 0; after that the nearest one is served.
        const int nearest = times[i] == 0 ? 0 : (times[i] + cutMS + 19) / 40;
        CHECK(std::abs(greys[i] - (20 + 5 * (frame + nearest))) <= 2);
    }
}

TEST_CASE("A trimmed video with uneven frame times starts with its first frame", "[effects][media]") {
    TempDir d;
    const std::string file = d.File("greys.mp4");
    WriteBytes(file, FortyGreysEdited({ { 1500, 100 } }, true));
    HardwareVideoScope scope(true);
    // Frames 10 to 19 are 10 ms apart, and the nearest within half of the average 40 is served.
    const std::vector<int> times{ 0, 0, 25, 50, 100, 170, 240, 0, 1430, 0 };
    const std::vector<int> frames{ 10, 10, 11, 13, 18, 21, 22, 10, 39, 10 };
    CHECK(FramesServed(file, times) == frames);
}

TEST_CASE("A video edited in several parts plays each of them", "[effects][media]") {
    struct Clip {
        const char* name;
        std::vector<VideoEdit> edits;
        std::vector<std::pair<int, int>> served; // time, frame
    };
    const Clip clip = GENERATE(
        Clip{ "two parts", { { 400, 0 }, { 400, 800 } }, { { 0, 0 }, { 360, 9 }, { 400, 20 }, { 600, 25 }, { 760, 29 }, { 790, 29 }, { 40, 1 }, { 440, 21 } } },
        Clip{ "later part first", { { 400, 800 }, { 400, 0 } }, { { 0, 20 }, { 360, 29 }, { 400, 0 }, { 760, 9 }, { 790, 9 }, { 40, 21 } } },
        Clip{ "parts cut in a frame", { { 385, 15 }, { 400, 830 } }, { { 0, 0 }, { 25, 1 }, { 345, 9 }, { 385, 20 }, { 415, 21 }, { 735, 29 }, { 780, 30 }, { 0, 0 } } },
        Clip{ "a gap between", { { 400, 0 }, { 400, -1 }, { 400, 800 } }, { { 0, 0 }, { 360, 9 }, { 800, 20 }, { 1160, 29 }, { 1190, 29 }, { 800, 20 } } },
        Clip{ "slowed", { { 1600, 160, 0.5 } }, { { 0, 4 }, { 80, 5 }, { 800, 14 }, { 1520, 23 }, { 1590, 23 }, { 0, 4 } } },
        Clip{ "sped up", { { 400, 0, 2.0 } }, { { 0, 0 }, { 30, 1 }, { 210, 10 }, { 390, 19 }, { 0, 0 } } },
        Clip{ "end trimmed", { { 390, 200 } }, { { 0, 5 }, { 360, 14 }, { 385, 14 }, { 0, 5 } } },
        Clip{ "late and slowed", { { 1000, -1 }, { 1600, 0, 0.5 } }, { { 0, 0 }, { 500, 0 }, { 1000, 0 }, { 1080, 1 }, { 1800, 10 }, { 2520, 19 }, { 2590, 19 }, { 0, 0 }, { 1400, 5 } } });
    INFO(clip.name);
    TempDir d;
    const std::string file = d.File("greys.mp4");
    WriteBytes(file, FortyGreysEdited(clip.edits));
    HardwareVideoScope scope(true);
    std::vector<int> times, frames;
    for (const auto& [t, frame] : clip.served) {
        times.push_back(t);
        frames.push_back(frame);
    }
    CHECK(FramesServed(file, times) == frames);
}

// Forty frames of one 64x64 picture, a checkerboard of 200 and 220, only the
// first a keyframe: the others are nothing without it.
const char* kStillMp4 =
    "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"
    "AAAAAAAAAAAAAAhpbHN0";

TEST_CASE("A video replaced by another of the same name is read afresh", "[effects][media]") {
    TempDir d;
    const std::string file = d.File("video.mp4");
    HardwareVideoScope scope(true);
    WriteBytes(file, Mp4(kFortyGreysMp4)); // keyframes every eight
    CHECK(FramesServed(file, { 1400 }) == std::vector<int>{ 35 });
    WriteBytes(file, Mp4(kStillMp4));
    std::vector<int> greys;
    OnWorker([&] {
        VideoReader r(file, 64, 64, false, true);
        for (int t : { 0, 1400 }) { // far enough on not to decode all the way there
            VideoFrame* f = r.GetNextFrame(t, 0);
            greys.push_back(f ? GreyAt(*f) : -1);
        }
    });
    REQUIRE(greys.size() == 2);
    CHECK(greys[0] > 190);
    CHECK(std::abs(greys[1] - greys[0]) <= 4);
}

TEST_CASE("The video preview shows the first frame until a late video starts", "[effects][media]") {
    TempDir d;
    const std::string file = d.File("greys.mp4");
    WriteBytes(file, GreysStartingAt(1001));
    HardwareVideoScope scope(true);
    VideoReader r(file, 128, 96, false, true); // on the main thread, as the preview is
    REQUIRE(r.IsValid());
    for (const auto& [t, grey] : { std::pair{ 200, 20 }, { 1221, 135 }, { 200, 20 }, { 0, 20 } }) {
        int got = -1;
        for (int tries = 0; tries < 100 && std::abs(got - grey) > 4; ++tries) {
            VideoFrame* f = r.GetNextFrame(t, 0);
            got = f ? GreyAt(*f) : -1;
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.02, false);
        }
        INFO("at " << t << " ms");
        CHECK(std::abs(got - grey) <= 4);
    }
}

TEST_CASE("A video reader holds the last frame of a file without sample cursors", "[effects][media]") {
    struct NoCursors {
        NoCursors() { setenv("XL_VIDEO_NO_SAMPLE_CURSORS", "1", 1); }
        ~NoCursors() { unsetenv("XL_VIDEO_NO_SAMPLE_CURSORS"); }
    } noCursors;
    TempDir d;
    const std::string file = d.File("greys.mp4");
    WriteBytes(file, Mp4(kTenGreysMp4));
    HardwareVideoScope scope(true);
    // Up to the end, or straight into it.
    const int from = GENERATE(0, 390, 440);
    INFO("from " << from);
    std::vector<std::pair<int, int>> greys;
    int length = 0;
    OnWorker([&] {
        VideoReader r(file, 128, 96, false, true);
        length = r.GetLengthMS();
        for (int t = from; t <= length; t += 10) {
            VideoFrame* f = r.GetNextFrame(t, 0);
            greys.push_back({ t, f && !r.AtEnd() ? GreyAt(*f) : -1 });
        }
        for (int t : { 200, 360, 440 }) { // and the clip is not cut short by it
            VideoFrame* f = r.GetNextFrame(t, 0);
            greys.push_back({ t, f ? GreyAt(*f) : -1 });
        }
    });
    REQUIRE(length >= 450); // the audio decides it, less its priming
    for (const auto& [t, grey] : greys) {
        INFO("at " << t << " ms");
        CHECK(std::abs(grey - (20 + 23 * std::min((t + 20) / 40, 9))) <= 27);
        if (t >= 360) {
            CHECK(std::abs(grey - 227) <= 4);
        }
    }
}
#endif

TEST_CASE("A video reader serves the first frame to every request for it", "[effects][media]") {
    TempDir d;
    const std::string file = d.File("greys.mp4");
    WriteBytes(file, Mp4(kTenGreysMp4));
    const bool hardware = GENERATE(false, true);
    INFO("hardware " << hardware);
    HardwareVideoScope scope(hardware);
    std::vector<int> greys;
    OnWorker([&] {
        VideoReader r(file, 128, 96, false, true);
        for (int i = 0; i < 3; ++i) { // the Video effect reads it once before it draws
            VideoFrame* f = r.GetNextFrame(0, 0);
            greys.push_back(f ? GreyAt(*f) : -1);
        }
        r.GetNextFrame(200, 0);
        r.Seek(0);
        VideoFrame* f = r.GetNextFrame(0, 0);
        greys.push_back(f ? GreyAt(*f) : -1);
    });
    for (int grey : greys) {
        CHECK(std::abs(grey - 20) <= 4);
    }
}

// A hardware reader on Windows takes over the graphics device of one that closed.
TEST_CASE("Videos that open while others close show their own frames", "[effects][media]") {
    TempDir d;
    struct Clip {
        std::string file;
        int width, height;
        int firstGrey;
    };
    // 40 and 200 ms are the second and the sixth frame of ten, 23 grey levels apart.
    const std::vector<Clip> clips{ { d.File("greys.mp4"), 128, 96, 20 }, { d.File("bframes.mp4"), 64, 48, 20 }, { d.File("trimmed.mp4"), 100, 100, 66 } };
    WriteBytes(clips[0].file, Mp4(kTenGreysMp4));
    WriteBytes(clips[1].file, Mp4(kBFramesMp4));
    WriteBytes(clips[2].file, GreysStartingAt(0, 2));
    const bool hardware = GENERATE(false, true);
    INFO("hardware " << hardware);
    HardwareVideoScope scope(hardware);

    constexpr int ROWS = 4;
    std::vector<int> off(ROWS, 0);
    OnWorker([&] {
        VideoReader open(clips[0].file, 128, 96, false, false); // the whole time
        open.GetNextFrame(0, 0);
        std::vector<std::thread> rows;
        for (int row = 0; row < ROWS; ++row) {
            rows.emplace_back([&, row] {
                for (int i = 0; i < 6; ++i) {
                    const Clip& c = clips[(row + i) % clips.size()];
                    VideoReader r(c.file, c.width, c.height, false, false);
                    for (int t : { 0, 40, 200 }) {
                        VideoFrame* f = r.GetNextFrame(t, 0);
                        const int grey = f ? GreyAt(*f) : -1000;
                        off[row] = std::max(off[row], std::abs(grey - (c.firstGrey + 23 * t / 40)));
                    }
                }
            });
        }
        for (std::thread& row : rows) {
            row.join();
        }
        VideoFrame* f = open.GetNextFrame(200, 0);
        off[0] = std::max(off[0], std::abs((f ? GreyAt(*f) : -1000) - (20 + 23 * 5)));
    });
    for (int row = 0; row < ROWS; ++row) {
        INFO("row " << row);
        CHECK(off[row] <= 4);
    }
}

TEST_CASE("A video reader seeks past the last frame of a clip with longer audio", "[effects][media]") {
    TempDir d;
    const std::string file = d.File("greys.mp4");
    WriteBytes(file, Mp4(kTenGreysMp4));
    HardwareVideoScope scope(true);
    std::vector<std::pair<int, int>> greys;
    int length = 0, lengthAfter = 0;
    OnWorker([&] {
        VideoReader r(file, 128, 96, false, true);
        length = r.GetLengthMS();
        r.GetNextFrame(0, 0);
        const int target = length - 20;
        r.Seek(target);
        for (int t : { target, target + 10, length, 120, target }) {
            VideoFrame* f = r.GetNextFrame(t, 0);
            greys.push_back({ t, f ? GreyAt(*f) : -1 });
        }
        lengthAfter = r.GetLengthMS();
    });
#if defined(__APPLE__) || defined(_WIN32)
    REQUIRE(length >= 450); // past the video, which ends at 400 ms
#endif
    CHECK(lengthAfter == length); // a fallback to software decode would shorten it
    for (const auto& [t, grey] : greys) {
        INFO("at " << t << " ms");
        CHECK(std::abs(grey - (t == 120 ? 89 : 227)) <= (t == 120 ? 27 : 4));
    }
}

TEST_CASE("FFmpeg holds the last frame of a file much longer than its video", "[effects][media]") {
    TempDir d;
    const std::string file = d.File("tail.mkv");
    WriteBytes(file, Mp4(kLongTailMkv));
    HardwareVideoScope scope(false);
    VideoReader r(file, 128, 96, false, true);
    REQUIRE(r.IsValid());
    REQUIRE(r.GetLengthMS() == 3000);
    for (int pass = 0; pass < 2; ++pass) {
        for (int t : { 0, 200, 400, 1000, 1500, 3000, 2900, 160, 3000 }) {
            INFO("pass " << pass << " at " << t << " ms");
            VideoFrame* f = r.GetNextFrame(t, 0);
            REQUIRE(f != nullptr);
            CHECK_FALSE(r.AtEnd());
            CHECK(std::abs(GreyAt(*f) - (20 + 23 * std::min(t / 40, 9))) <= 4);
        }
        r.Seek(0);
    }
}

TEST_CASE("FFmpeg places frames that have no times from the start of the clip", "[effects][media]") {
    TempDir d;
    const std::string file = d.File("three.avi");
    WriteBytes(file, Mp4(kThreeFramesAvi));
    HardwareVideoScope scope(false);
    VideoReader r(file, 128, 96, false, true);
    REQUIRE(r.IsValid());
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < 3; ++i) {
            INFO("pass " << pass << " frame " << i);
            VideoFrame* f = r.GetNextFrame(40 * i, 0);
            REQUIRE(f != nullptr);
            CHECK(std::abs(GreyAt(*f) - (20 + 23 * i)) <= 4);
        }
        r.Seek(0);
    }
}

TEST_CASE("FFmpeg reads a clip again after its last frames had no times or were damaged", "[effects][media]") {
    TempDir d;
    HardwareVideoScope scope(false);
    std::string file, bytes;
    int lastGrey = 227;
    SECTION("B-frames in an AVI") {
        file = d.File("greys.avi");
        bytes = Mp4(kBFramesAvi);
    }
    SECTION("the last packet cut short") {
        file = d.File("cut.mp4");
        bytes = Mp4(kTenGreysMp4);
        bytes.resize(1798);
        lastGrey = 204;
    }
    WriteBytes(file, bytes);
    VideoReader r(file, 128, 96, false, true);
    REQUIRE(r.IsValid());
    for (int pass = 0; pass < 2; ++pass) {
        INFO("pass " << pass);
        // The first pass is followed by a request for the start with no Seek.
        VideoFrame* first = r.GetNextFrame(0, 0);
        REQUIRE(first != nullptr);
        CHECK(std::abs(GreyAt(*first) - 20) <= 4);
        int grey = -1;
        for (int t = 40; t <= r.GetLengthMS(); t += 40) {
            VideoFrame* f = r.GetNextFrame(t, 0);
            REQUIRE(f != nullptr);
            grey = GreyAt(*f);
        }
        CHECK(std::abs(grey - lastGrey) <= 4);
    }
}

TEST_CASE("FFmpeg serves a frame up to the clip's length when the positions run past it", "[effects][media]") {
    TempDir d;
    const std::string file = d.File("late.mp4");
    WriteBytes(file, Mp4(kLateFramesMp4));
    HardwareVideoScope scope(false);
    const int step = GENERATE(10, 30, 50, 130);
    INFO("step " << step);
    VideoReader r(file, 128, 96, false, true);
    REQUIRE(r.IsValid());
    REQUIRE(r.GetLengthMS() == 390);
    for (int t = 0; t <= 390; t += step) {
        INFO("at " << t << " ms");
        VideoFrame* f = r.GetNextFrame(t, 0);
        REQUIRE(f != nullptr);
        CHECK_FALSE(r.AtEnd());
        // The frame at 80 + 40 * i has level 20 + 23 * i.
        const double shown = 80 + 40 * (GreyAt(*f) - 20) / 23.0;
        CHECK(std::abs(shown - std::max(t, 80)) <= 45);
        if (t <= 80) {
            CHECK(std::abs(GreyAt(*f) - 20) <= 4);
        }
    }
}

TEST_CASE("Video shows the clip's last frame until the clip ends", "[effects][media]") {
    TempDir d;
    const std::string clip = d.File("greys.mp4");
    WriteBytes(clip, Mp4(kTenGreysMp4));
    HardwareVideoScope scope(true);
    Fx f(Line("L", 20));
    const xlColor fill(3, 4, 5);
    // FFmpeg reports the video's length, 400 ms, and the others one that includes the audio.
    // Opened scaled, as the effect opens it: on Windows a native size reader can get
    // Media Foundation where a scaled one falls back to FFmpeg.
    int length = 0;
    OnWorker([&] { length = VideoReader(clip, 4, 4, false, false, true).GetLengthMS(); });
    REQUIRE(length >= 400);
    const int last = length / 50;
    Frames fr;

    SECTION("Loop holds the last frame, then restarts") {
        Effect* e = f.Add("Video", "E_CHOICE_Video_DurationTreatment=Loop", { { "E_FILEPICKERCTRL_Video_Filename", clip } });
        OnWorker([&] { fr = f.Run(e, 4, 4, Range(0, last + 4), &fill); });
        for (int p = 8; p <= last; ++p) {
            INFO("period " << p);
            CHECK(std::abs(fr.at(p, 0, 0).red - 227) <= 4);
        }
        CHECK(std::abs(fr.at(last + 1, 0, 0).red - 20) <= 4);
        CHECK(fr.at(last + 3, 0, 0).red > fr.at(last + 1, 0, 0).red);
    }
    SECTION("Normal holds the last frame up to the clip's length, not past it") {
        Effect* e = f.Add("Video", "E_CHOICE_Video_DurationTreatment=Normal", { { "E_FILEPICKERCTRL_Video_Filename", clip } });
        OnWorker([&] { fr = f.Run(e, 4, 4, Range(0, last + 2), &fill); });
        CHECK(std::abs(fr.at(last, 0, 0).red - 227) <= 4);
        CHECK(Rgb(fr.at(last + 1, 0, 0), 0, 0, 255));
    }
}

TEST_CASE("Video Loop draws every frame when the reader ends before the clip's length", "[effects][media]") {
    EndsEarlyReaderScope readers;
    TempDir d;
    WriteBytes(d.File("clip.mp4"), "not decoded: the test reader stands in");
    Fx f(Line("L", 16));
    const xlColor fill(3, 4, 5);
    Effect* e = f.Add("Video", "E_CHOICE_Video_DurationTreatment=Loop", { { "E_FILEPICKERCTRL_Video_Filename", d.File("clip.mp4") } });
    Frames fr = f.Run(e, 4, 4, Range(0, 15), &fill);
    // The end comes at 400 ms (period 8). The next pass is due at 650 ms.
    for (int p = 8; p <= 13; ++p) {
        INFO("period " << p);
        CHECK(fr.at(p, 0, 0).red == 10);
    }
    CHECK(fr.at(14, 0, 0).red == 30);
}
