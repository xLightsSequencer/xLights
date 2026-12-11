// Moving head gobo wheels: the builtin and file gobo images, what the wheel
// channels mean, the values the effect writes, how wheels save and load,
// GDTF wheel import, and how the preview draws a gobo into the beam.

#include <algorithm>
#include <filesystem>
#include <cmath>
#include <set>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <pugixml.hpp>

#include "utils/FileUtils.h"
#include "render/HeadlessRenderContext.h"
#include "models/DMX/DmxBeamRenderer.h"
#include "models/DMX/DmxGoboAbility.h"
#include "models/DMX/DmxGoboImages.h"
#include "models/DMX/DmxMovingHead.h"
#include "models/DMX/DmxMovingHeadAdv.h"
#include "utils/xlImage.h"

#include "support/TempDir.h"
#include "test_dmx2_support.h"
#include "test_roundtrip_common.h"

using Catch::Approx;
using namespace dmx2;

namespace {

using RotT = DmxGoboWheel::RotationType;

DmxChannelRange Rot(RotT type, int lo, int hi, float from = 0.0f, float to = 0.0f) {
    DmxChannelRange r;
    r.type = (int)type;
    r.dmx_min = lo;
    r.dmx_max = hi;
    r.phys_from = from;
    r.phys_to = to;
    return r;
}

DmxChannelRange Shake(int slot, int lo, int hi, float from, float to) {
    DmxChannelRange r;
    r.index = slot;
    r.dmx_min = lo;
    r.dmx_max = hi;
    r.phys_from = from;
    r.phys_to = to;
    return r;
}

// Open 0-9, Dots 10-19, Star 20-29, Spiral 30-39; Dots and Star shake 1-10 Hz
// at 100-139 / 140-179. Rotation: index 0-127 (0-360 deg), stop 128-129,
// clockwise 130-191 (1-60 rpm), counter-clockwise 192-255 (-1 to -60 rpm).
DmxGoboWheel TypicalWheel() {
    DmxGoboWheel w;
    w.channel = 11;
    w.slots = { { "Open", DmxGoboImages::BuiltinKey("Open"), 0, 9 },
                { "Dots", DmxGoboImages::BuiltinKey("Dots"), 10, 19 },
                { "Star", DmxGoboImages::BuiltinKey("Star"), 20, 29 },
                { "Spiral", DmxGoboImages::BuiltinKey("Spiral"), 30, 39 } };
    w.shakes = { Shake(1, 100, 139, 1.0f, 10.0f), Shake(2, 140, 179, 1.0f, 10.0f) };
    w.rotation_channel = 12;
    w.rotations = { Rot(RotT::Index, 0, 127, 0.0f, 360.0f), Rot(RotT::Stop, 128, 129),
                    Rot(RotT::Spin, 130, 191, 1.0f, 60.0f), Rot(RotT::Spin, 192, 255, -1.0f, -60.0f) };
    return w;
}

const std::string kMotors =
    "<PanMotor ChannelCoarse=\"1\" ChannelFine=\"2\" RangeOfMotion=\"360\" MinLimit=\"-360\" MaxLimit=\"360\"/>"
    "<TiltMotor ChannelCoarse=\"3\" RangeOfMotion=\"180\"/>";

// The TypicalWheel as model attributes: gobo on 11, rotation on 12.
const std::string kGoboAttrs =
    "DmxGobo1Channel=\"11\" "
    "DmxGobo1Slot0Name=\"Open\" DmxGobo1Slot0Image=\"builtin:Open\" DmxGobo1Slot0Min=\"0\" DmxGobo1Slot0Max=\"9\" "
    "DmxGobo1Slot1Name=\"Dots\" DmxGobo1Slot1Image=\"builtin:Dots\" DmxGobo1Slot1Min=\"10\" DmxGobo1Slot1Max=\"19\" "
    "DmxGobo1Slot2Name=\"Star\" DmxGobo1Slot2Image=\"builtin:Star\" DmxGobo1Slot2Min=\"20\" DmxGobo1Slot2Max=\"29\" "
    "DmxGobo1Shake0Slot=\"2\" DmxGobo1Shake0Min=\"100\" DmxGobo1Shake0Max=\"139\" DmxGobo1Shake0From=\"1\" DmxGobo1Shake0To=\"10\" "
    "DmxGobo1RotationChannel=\"12\" "
    "DmxGobo1Rotation0Type=\"Index\" DmxGobo1Rotation0Min=\"0\" DmxGobo1Rotation0Max=\"127\" DmxGobo1Rotation0From=\"0\" DmxGobo1Rotation0To=\"360\" "
    "DmxGobo1Rotation1Type=\"Spin\" DmxGobo1Rotation1Min=\"130\" DmxGobo1Rotation1Max=\"191\" DmxGobo1Rotation1From=\"1\" DmxGobo1Rotation1To=\"60\" ";

DmxMovingHead* GoboHead(Show& s, const std::string& extra = "") {
    return As<DmxMovingHead>(s.Add(Dmx("DmxMovingHead",
        "DmxChannelCount=\"12\" DmxStyle=\"Moving Head 3D\" DmxRedChannel=\"4\" DmxGreenChannel=\"5\" DmxBlueChannel=\"6\" DmxBeamWidth=\"30\" DmxBeamLength=\"4\" " +
            kGoboAttrs + extra,
        kMotors)));
}

// Nodes of a 12 channel model with the given channel values.
struct NodeSet {
    Show s;
    Model* m = nullptr;
    NodeSet() { m = s.Add(Dmx("DmxGeneral", "DmxChannelCount=\"12\"")); }
    void Set(int channel, uint8_t v) { Chan(m, channel, v); }
    std::vector<NodeBaseClassPtr> Nodes() {
        std::vector<NodeBaseClassPtr> nodes;
        int w = 0, h = 0;
        m->InitRenderBufferNodes("Default", "2D", "None", nodes, w, h, 0);
        return nodes;
    }
};

DmxGoboAbility TypicalAbility() {
    DmxGoboAbility g;
    g.GetWheel(0) = TypicalWheel();
    return g;
}

// The projected disc's vertices of a gobo cone: everything after the rays.
std::vector<uint8_t> DiscAlphas(const RecColorAcc& t, size_t start = 0) {
    std::vector<uint8_t> a;
    const size_t rays = (size_t)DmxBeamRenderer::RAY_RINGS * DmxBeamRenderer::RAY_SECTORS * 3;
    for (size_t i = start + rays; i < start + DmxBeamRenderer::GOBO_VERTICES && i < t.v.size(); ++i) {
        a.push_back(t.v[i].c.alpha);
    }
    return a;
}

} // namespace

// --- gobo images -----------------------------------------------------------

TEST_CASE("Builtin gobo names and keys", "[dmx][gobo]") {
    const auto& names = DmxGoboImages::BuiltinNames();
    REQUIRE(names.size() >= 6);
    CHECK(names.front() == "Open");
    CHECK(DmxGoboImages::BuiltinKey("Dots") == "builtin:Dots");
    CHECK(DmxGoboImages::BuiltinName("builtin:Dots") == "Dots");
    CHECK(DmxGoboImages::BuiltinName("/show/gobos/dots.png").empty());
    CHECK(DmxGoboImages::IsOpen(""));
    CHECK(DmxGoboImages::IsOpen("builtin:Open"));
    CHECK_FALSE(DmxGoboImages::IsOpen("builtin:Dots"));
    CHECK(DmxGoboImages::Get("") == nullptr);
    CHECK(DmxGoboImages::Get("builtin:Open") == nullptr);
    CHECK(DmxGoboImages::Get("builtin:NoSuchGobo") == nullptr);
    // every other builtin draws something, with dark and light parts
    for (size_t i = 1; i < names.size(); ++i) {
        INFO(names[i]);
        auto img = DmxGoboImages::Get(DmxGoboImages::BuiltinKey(names[i]));
        REQUIRE(img != nullptr);
        CHECK(img->GetWidth() == DmxGoboImages::BUILTIN_SIZE);
        int lit = 0, dark = 0;
        for (int y = 0; y < img->GetHeight(); ++y) {
            for (int x = 0; x < img->GetWidth(); ++x) {
                (img->GetAlpha(x, y) > 128 ? lit : dark)++;
            }
        }
        CHECK(lit > 100);
        CHECK(dark > 100);
        // the corners are outside the round aperture
        CHECK(img->GetAlpha(0, 0) == 0);
    }
    // Get caches: the same image comes back
    CHECK(DmxGoboImages::Get("builtin:Dots") == DmxGoboImages::Get("builtin:Dots"));
    // every builtin is its own picture
    for (size_t i = 1; i < names.size(); ++i) {
        for (size_t j = i + 1; j < names.size(); ++j) {
            auto a = DmxGoboImages::MakeBuiltin(names[i]);
            auto b = DmxGoboImages::MakeBuiltin(names[j]);
            int differ = 0;
            for (int y = 0; y < a->GetHeight(); ++y) {
                for (int x = 0; x < a->GetWidth(); ++x) {
                    differ += (a->GetAlpha(x, y) > 128) != (b->GetAlpha(x, y) > 128);
                }
            }
            INFO(names[i] << " vs " << names[j]);
            CHECK(differ > 500);
        }
    }
}

TEST_CASE("Builtin gobo shapes from common fixtures", "[dmx][gobo]") {
    auto at = [](const std::string& name, float x, float y) {
        auto img = DmxGoboImages::MakeBuiltin(name);
        REQUIRE(img != nullptr);
        // x, y in -1..1 with y up
        return DmxGoboImages::SampleAlpha(*img, (x + 1.0f) / 2.0f, (1.0f - y) / 2.0f);
    };
    // a reducer is a small hole
    CHECK(at("Reducer", 0.0f, 0.0f) == Approx(1.0f));
    CHECK(at("Reducer", 0.6f, 0.0f) == Approx(0.0f));
    // a cross: its arms, not the corners between them
    CHECK(at("Cross", 0.0f, 0.7f) == Approx(1.0f));
    CHECK(at("Cross", 0.7f, 0.0f) == Approx(1.0f));
    CHECK(at("Cross", 0.5f, 0.5f) == Approx(0.0f));
    // a tunnel: rings in and out from the middle
    CHECK(at("Tunnel", 0.0f, 0.05f) == Approx(1.0f));
    CHECK(at("Tunnel", 0.0f, 0.17f) == Approx(0.0f));
    CHECK(at("Tunnel", 0.0f, 0.25f) == Approx(1.0f));
    // rays: the sun's disc, and dark between two rays near the rim
    CHECK(at("Rays", 0.0f, 0.0f) == Approx(1.0f));
    CHECK(at("Rays", 0.8f, 0.0f) == Approx(0.0f));
    // flames rise from the bottom and never reach the top
    CHECK(at("Flames", -0.07f, -0.8f) == Approx(1.0f));
    CHECK(at("Flames", 0.0f, 0.95f) == Approx(0.0f));
}

TEST_CASE("Builtin Dots gobo lets light through its dots only", "[dmx][gobo]") {
    auto img = DmxGoboImages::MakeBuiltin("Dots");
    REQUIRE(img != nullptr);
    // centre dot and one of the six around it (at 0.6 radius, 0 degrees)
    CHECK(DmxGoboImages::SampleAlpha(*img, 0.5f, 0.5f) == Approx(1.0f));
    CHECK(DmxGoboImages::SampleAlpha(*img, 0.8f, 0.5f) == Approx(1.0f));
    // between the centre and that dot is metal
    CHECK(DmxGoboImages::SampleAlpha(*img, 0.65f, 0.5f) == Approx(0.0f));
    // outside the image reads as blocked
    CHECK(DmxGoboImages::SampleAlpha(*img, -0.1f, 0.5f) == 0.0f);
    CHECK(DmxGoboImages::SampleAlpha(*img, 0.5f, 1.0f) == 0.0f);
}

TEST_CASE("A gobo image file's brightness is how much light passes", "[dmx][gobo]") {
    TempDir dir;
    xlImage src(4, 4);
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            // left half white, right half black, bottom right quarter red
            uint8_t v = x < 2 ? 255 : 0;
            src.SetRGBA(x, y, v, v, v, 255);
        }
    }
    src.SetRGBA(3, 3, 255, 0, 0, 255);
    std::vector<uint8_t> png;
    REQUIRE(src.SaveAsPNG(png));
    std::string path = dir.Write("gobo.png", std::string(png.begin(), png.end()));
    DmxGoboImages::ClearCache();
    auto img = DmxGoboImages::Get(path);
    REQUIRE(img != nullptr);
    CHECK(DmxGoboImages::SampleAlpha(*img, 0.1f, 0.1f) == Approx(1.0f));
    CHECK(DmxGoboImages::SampleAlpha(*img, 0.6f, 0.1f) == Approx(0.0f));
    // red counts by its luminance
    CHECK(DmxGoboImages::SampleAlpha(*img, 0.9f, 0.9f) == Approx(76.0f / 255.0f).margin(0.01));
    // a file that can't be read gives no image (and isn't retried as a crash)
    CHECK(DmxGoboImages::Get(dir.File("missing.png")) == nullptr);
    CHECK(DmxGoboImages::Get(dir.File("missing.png")) == nullptr);
}

TEST_CASE("An SVG gobo is drawn into a square mask", "[dmx][gobo]") {
    TempDir dir;
    // a wide drawing: a white circle and a black square, centred in the mask
    std::string path = dir.Write("logo.svg",
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"100\" height=\"50\">"
        "<circle cx=\"30\" cy=\"25\" r=\"15\" fill=\"#FFFFFF\"/>"
        "<rect x=\"60\" y=\"15\" width=\"20\" height=\"20\" fill=\"#000000\"/></svg>");
    DmxGoboImages::ClearCache();
    auto img = DmxGoboImages::Get(path);
    REQUIRE(img != nullptr);
    CHECK(img->GetWidth() == img->GetHeight());
    // the circle (u 0.15-0.45) lets light through; the black square doesn't
    CHECK(DmxGoboImages::SampleAlpha(*img, 0.3f, 0.5f) == Approx(1.0f));
    CHECK(DmxGoboImages::SampleAlpha(*img, 0.7f, 0.5f) == Approx(0.0f));
    // outside the drawing (it fills only the middle half top to bottom) is dark
    CHECK(DmxGoboImages::SampleAlpha(*img, 0.3f, 0.1f) == Approx(0.0f));
    CHECK(DmxGoboImages::SampleAlpha(*img, 0.3f, 0.9f) == Approx(0.0f));
    // the extension is matched without regard to case
    std::string upper = dir.Write("LOGO2.SVG", "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"10\" height=\"10\">"
                                               "<rect width=\"10\" height=\"10\" fill=\"#FFFFFF\"/></svg>");
    auto all = DmxGoboImages::Get(upper);
    REQUIRE(all != nullptr);
    CHECK(DmxGoboImages::SampleAlpha(*all, 0.5f, 0.5f) == Approx(1.0f));
    // not an SVG at all
    CHECK(DmxGoboImages::Get(dir.Write("bad.svg", "not svg")) == nullptr);
}

TEST_CASE("A gobo image file is loaded once and looked up again after the cache is cleared", "[dmx][gobo]") {
    TempDir dir;
    const std::string white = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"10\" height=\"10\"><rect width=\"10\" height=\"10\" fill=\"#FFFFFF\"/></svg>";
    const std::string black = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"10\" height=\"10\"><rect width=\"10\" height=\"10\" fill=\"#000000\"/></svg>";
    const std::string path = (dir.path / "late.svg").string();
    // with no show folder yet (a fresh process), as the first lookup sets one
    const std::string before = FileUtils::GetFixFileShowDir();
    FileUtils::SetFixFileShowDir("");
    DmxGoboImages::ClearCache();
    // a missing file is remembered as missing, not looked for every frame
    CHECK(DmxGoboImages::Get(path) == nullptr);
    dir.Write("late.svg", white);
    CHECK(DmxGoboImages::Get(path) == nullptr);
    DmxGoboImages::ClearCache();
    auto img = DmxGoboImages::Get(path);
    REQUIRE(img != nullptr);
    CHECK(DmxGoboImages::SampleAlpha(*img, 0.5f, 0.5f) == Approx(1.0f));
    // loaded once: a rewrite isn't seen until the cache is cleared
    dir.Write("late.svg", black);
    CHECK(DmxGoboImages::Get(path) == img);
    DmxGoboImages::ClearCache();
    auto img2 = DmxGoboImages::Get(path);
    REQUIRE(img2 != nullptr);
    CHECK(DmxGoboImages::SampleAlpha(*img2, 0.5f, 0.5f) == Approx(0.0f));
    FileUtils::SetFixFileShowDir(before);
    DmxGoboImages::ClearCache();
}

TEST_CASE("A gobo image file is found again in a new show folder", "[dmx][gobo]") {
    TempDir a, b;
    std::filesystem::create_directories(a.path / "gobos");
    std::filesystem::create_directories(b.path / "gobos");
    a.Write("gobos/g.svg", "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"10\" height=\"10\"><rect width=\"10\" height=\"10\" fill=\"#FFFFFF\"/></svg>");
    b.Write("gobos/g.svg", "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"10\" height=\"10\"><rect width=\"10\" height=\"10\" fill=\"#000000\"/></svg>");
    const std::string before = FileUtils::GetFixFileShowDir();
    DmxGoboImages::ClearCache();
    FileUtils::SetFixFileShowDir(a.path.string());
    auto img = DmxGoboImages::Get("gobos/g.svg");
    REQUIRE(img != nullptr);
    CHECK(DmxGoboImages::SampleAlpha(*img, 0.5f, 0.5f) == Approx(1.0f));
    // switching shows looks the relative path up again
    FileUtils::SetFixFileShowDir(b.path.string());
    auto img2 = DmxGoboImages::Get("gobos/g.svg");
    REQUIRE(img2 != nullptr);
    CHECK(DmxGoboImages::SampleAlpha(*img2, 0.5f, 0.5f) == Approx(0.0f));
    FileUtils::SetFixFileShowDir(before);
    DmxGoboImages::ClearCache();
}

namespace {
// Copies the way the desktop and iPad do; the headless base moves nothing.
struct CopyingContext : HeadlessRenderContext {
    std::vector<std::string> subdirs;
    std::string MoveToShowFolder(const std::string& file, const std::string& sub, bool) override {
        subdirs.push_back(sub);
        std::filesystem::path dest = std::filesystem::path(GetShowDirectory() + sub) / std::filesystem::path(file).filename();
        std::filesystem::create_directories(dest.parent_path());
        std::filesystem::copy_file(file, dest, std::filesystem::copy_options::overwrite_existing);
        return dest.string();
    }
};

struct GoboShow {
    TempDir show, media, outside;
    CopyingContext ctx;
    std::string before = FileUtils::GetFixFileShowDir();
    GoboShow() {
        show.Write("xlights_networks.xml", "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xrgb version=\"2\"/>\n");
        show.Write("xlights_rgbeffects.xml", "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xrgb><models/><modelGroups/></xrgb>\n");
        REQUIRE(ctx.LoadShowFolder(show.path.string(), { media.path.string() }));
    }
    ~GoboShow() {
        FileUtils::SetFixFileShowDir(before);
        FileUtils::SetFixFileDirectories({});
    }
};
} // namespace

TEST_CASE("A picked gobo image outside the show is copied into its gobos folder", "[dmx][gobo]") {
    GoboShow g;
    const std::string out = g.outside.Write("logo.png", "png bytes");
    const std::string copied = DmxGoboImages::ImportFile(g.ctx, out);
    CHECK(copied == (std::filesystem::path(g.ctx.GetShowDirectory() + std::string(1, std::filesystem::path::preferred_separator) + "gobos") / "logo.png").string());
    CHECK(std::filesystem::exists(copied));
    REQUIRE(g.ctx.subdirs.size() == 1);
    // files already in the show or a media folder stay where they are
    const std::string inShow = g.show.Write("mine.png", "x");
    const std::string inMedia = g.media.Write("lib.png", "x");
    CHECK(DmxGoboImages::ImportFile(g.ctx, inShow) == inShow);
    CHECK(DmxGoboImages::ImportFile(g.ctx, inMedia) == inMedia);
    // as do builtins, show-relative paths and files that aren't there
    CHECK(DmxGoboImages::ImportFile(g.ctx, "builtin:Star") == "builtin:Star");
    CHECK(DmxGoboImages::ImportFile(g.ctx, "gobos/x.png") == "gobos/x.png");
    CHECK(DmxGoboImages::ImportFile(g.ctx, g.outside.File("missing.png")) == g.outside.File("missing.png"));
    CHECK(g.ctx.subdirs.size() == 1);
}

TEST_CASE("DMX models list their gobo files and move outside ones into the show", "[dmx][gobo]") {
    GoboShow g;
    const std::string out = g.outside.Write("logo.png", "png bytes");
    Show s;
    auto* mh = GoboHead(s, "DmxGobo2Channel=\"10\" DmxGobo2Slot0Name=\"Logo\" DmxGobo2Slot0Image=\"" + out + "\" DmxGobo2Slot0Min=\"0\" DmxGobo2Slot0Max=\"255\" ");
    // the file slot is referenced (packaging, collaboration, Check Sequence); builtins aren't
    auto refs = mh->GetFileReferences();
    CHECK(std::find(refs.begin(), refs.end(), out) != refs.end());
    CHECK(std::none_of(refs.begin(), refs.end(), [](const std::string& r) { return r.rfind("builtin:", 0) == 0; }));
    CHECK(mh->CleanupFileLocations(&g.ctx));
    const std::string& moved = mh->GetGoboAbility()->GetWheel(1).slots[0].image;
    CHECK(moved != out);
    CHECK(g.ctx.IsInShowFolder(moved));
    CHECK(mh->GetGoboAbility()->GetWheel(0).slots[1].image == "builtin:Dots");
    CHECK_FALSE(mh->CleanupFileLocations(&g.ctx));
}

// --- wheel state -------------------------------------------------------------

TEST_CASE("Gobo wheel channel values select slots and shakes", "[dmx][gobo]") {
    DmxGoboWheel w = TypicalWheel();
    CHECK(DmxGoboAbility::StateForValues(w, 0, 0).slot == 0);
    CHECK(DmxGoboAbility::StateForValues(w, 15, 0).slot == 1);
    CHECK(DmxGoboAbility::StateForValues(w, 39, 0).slot == 3);
    // a gap between slots is treated as open
    CHECK(DmxGoboAbility::StateForValues(w, 50, 0).slot == -1);
    auto shake = DmxGoboAbility::StateForValues(w, 139, 0);
    CHECK(shake.slot == 1);
    CHECK(shake.shake_hz == Approx(10.0f));
    shake = DmxGoboAbility::StateForValues(w, 140, 0);
    CHECK(shake.slot == 2);
    CHECK(shake.shake_hz == Approx(1.0f));
    CHECK(DmxGoboAbility::StateForValues(w, 15, 0).shake_hz == 0.0f);
}

TEST_CASE("Gobo rotation channel indexes, spins and stops", "[dmx][gobo]") {
    DmxGoboWheel w = TypicalWheel();
    auto idx = DmxGoboAbility::StateForValues(w, 15, 127);
    CHECK_FALSE(idx.spinning);
    CHECK(idx.index_deg == Approx(360.0f));
    CHECK(DmxGoboAbility::StateForValues(w, 15, 0).index_deg == Approx(0.0f));
    auto cw = DmxGoboAbility::StateForValues(w, 15, 191);
    CHECK(cw.spinning);
    CHECK(cw.spin_rpm == Approx(60.0f));
    auto ccw = DmxGoboAbility::StateForValues(w, 15, 192);
    CHECK(ccw.spinning);
    CHECK(ccw.spin_rpm == Approx(-1.0f));
    auto stop = DmxGoboAbility::StateForValues(w, 15, 128);
    CHECK_FALSE(stop.spinning);
    CHECK(stop.index_deg == 0.0f);
    // without a rotation channel nothing turns
    w.rotation_channel = 0;
    CHECK_FALSE(DmxGoboAbility::StateForValues(w, 15, 191).spinning);
}

TEST_CASE("Gobo wheel state is read from the model's channels", "[dmx][gobo]") {
    NodeSet n;
    n.Set(11, 25);
    n.Set(12, 160);
    DmxGoboAbility g = TypicalAbility();
    auto st = g.GetWheelState(n.Nodes(), 0);
    CHECK(st.slot == 2);
    CHECK(st.spinning);
    CHECK(st.spin_rpm == Approx(1.0f + 59.0f * 30.0f / 61.0f));
    // an unset wheel is open and still
    auto none = g.GetWheelState(n.Nodes(), 1);
    CHECK(none.slot == -1);
    CHECK_FALSE(none.spinning);
}

TEST_CASE("Gobo angle spins with time, jumps to an index, and shakes", "[dmx][gobo]") {
    DmxGoboWheelState spin;
    spin.spinning = true;
    spin.spin_rpm = 60.0f; // one turn a second
    float angle = 0.0f;
    CHECK(DmxGoboAbility::AdvanceAngle(angle, spin, 50, 1050) == Approx(18.0f));
    CHECK(DmxGoboAbility::AdvanceAngle(angle, spin, 50, 1100) == Approx(36.0f));
    // a seek (long gap) doesn't jump the gobo
    CHECK(DmxGoboAbility::AdvanceAngle(angle, spin, 5000, 6100) == Approx(36.0f));
    spin.spin_rpm = -30.0f;
    CHECK(DmxGoboAbility::AdvanceAngle(angle, spin, 100, 6200) == Approx(18.0f));

    DmxGoboWheelState index;
    index.index_deg = 90.0f;
    CHECK(DmxGoboAbility::AdvanceAngle(angle, index, 50, 6250) == Approx(90.0f));
    CHECK(angle == Approx(90.0f));

    // a shake swings either side of the gobo's angle, within the shake limit
    DmxGoboWheelState shake;
    shake.index_deg = 45.0f;
    shake.shake_hz = 2.0f;
    float lo = 1000.0f, hi = -1000.0f;
    for (uint32_t ms = 0; ms < 1000; ms += 25) {
        float a = DmxGoboAbility::AdvanceAngle(angle, shake, 25, ms);
        lo = std::min(lo, a);
        hi = std::max(hi, a);
    }
    CHECK(lo == Approx(45.0f - DmxGoboAbility::SHAKE_DEGREES).margin(0.5));
    CHECK(hi == Approx(45.0f + DmxGoboAbility::SHAKE_DEGREES).margin(0.5));
    // a quarter period in at 2 Hz is the full swing
    CHECK(DmxGoboAbility::AdvanceAngle(angle, shake, 25, 125) == Approx(45.0f + DmxGoboAbility::SHAKE_DEGREES));
}

// --- values the effect writes ------------------------------------------------

TEST_CASE("Gobo slots are found by name or number", "[dmx][gobo]") {
    DmxGoboAbility g = TypicalAbility();
    CHECK(g.FindSlot(0, "Star") == 2);
    CHECK(g.FindSlot(0, "star") == 2);
    CHECK(g.FindSlot(0, "4") == 3);
    CHECK(g.FindSlot(0, "1") == 0);
    CHECK(g.FindSlot(0, "5") == -1);
    CHECK(g.FindSlot(0, "4x") == -1);
    CHECK(g.FindSlot(0, "Moon") == -1);
    CHECK(g.FindSlot(0, "") == -1);
    CHECK(g.FindSlot(1, "Star") == -1);
}

TEST_CASE("Gobo slot and shake values for the effect", "[dmx][gobo]") {
    DmxGoboAbility g = TypicalAbility();
    CHECK(g.SlotValue(0, 1, 0.0f) == 14);
    CHECK(g.SlotValue(0, 3, 0.0f) == 34);
    CHECK(g.SlotValue(0, 4, 0.0f) == -1);
    CHECK(g.SlotValue(0, -1, 0.0f) == -1);
    // shaking picks the slot's shake range
    CHECK(g.SlotValue(0, 1, 1.0f) == 100);
    CHECK(g.SlotValue(0, 1, 10.0f) == 139);
    CHECK(g.SlotValue(0, 2, 5.5f) == 160);
    // a slot that can't shake is just selected
    CHECK(g.SlotValue(0, 3, 5.0f) == 34);
    // and every value written reads back as that slot
    for (int slot = 0; slot < 4; ++slot) {
        CHECK(DmxGoboAbility::StateForValues(g.GetWheel(0), g.SlotValue(0, slot, 0.0f), 0).slot == slot);
    }
}

TEST_CASE("Gobo rotation values for the effect", "[dmx][gobo]") {
    DmxGoboAbility g = TypicalAbility();
    CHECK(g.RotationValue(0, 1.0f) == 130);
    CHECK(g.RotationValue(0, 60.0f) == 191);
    CHECK(g.RotationValue(0, -1.0f) == 192);
    CHECK(g.RotationValue(0, -60.0f) == 255);
    // faster than the fixture goes: its fastest that way
    CHECK(g.RotationValue(0, 100.0f) == 191);
    CHECK(g.RotationValue(0, -100.0f) == 255);
    // slower than its slowest: its slowest
    CHECK(g.RotationValue(0, 0.5f) == 130);
    // 0 rpm indexes to 0 degrees
    CHECK(g.RotationValue(0, 0.0f) == 0);
    // and each spin value reads back at about that speed
    for (float rpm : { 5.0f, 30.0f, -12.0f }) {
        auto st = DmxGoboAbility::StateForValues(g.GetWheel(0), 15, g.RotationValue(0, rpm));
        CHECK(st.spin_rpm == Approx(rpm).margin(1.0));
    }
    // without an index range, 0 rpm is the stop range
    g.GetWheel(0).rotations.erase(g.GetWheel(0).rotations.begin());
    CHECK(g.RotationValue(0, 0.0f) == 128);
    // a wheel that only spins one way can't go the other
    g.GetWheel(0).rotations = { Rot(RotT::Spin, 10, 255, 1.0f, 30.0f) };
    CHECK(g.RotationValue(0, -10.0f) == -1);
    // no rotation channel
    g.GetWheel(0).rotation_channel = 0;
    CHECK(g.RotationValue(0, 10.0f) == -1);
}

// --- projection --------------------------------------------------------------

TEST_CASE("Gobo projection turns with the gobo and multiplies two wheels", "[dmx][gobo]") {
    DmxGoboProjection p;
    p.images[0] = DmxGoboImages::Get("builtin:Dots");
    // the dot on the +x axis at 0.6 radius
    CHECK(p.Sample(0.6f, 0.0f) == Approx(1.0f));
    CHECK(p.Sample(0.0f, 0.6f) == Approx(0.0f));
    // turned 90 degrees counter-clockwise it is on the +y axis... and since
    // Dots has six-fold symmetry, a 90 degree turn moves it off the x axis
    p.angles[0] = 90.0f;
    CHECK(p.Sample(0.0f, 0.6f) == Approx(1.0f));
    CHECK(p.Sample(0.6f, 0.0f) == Approx(0.0f));
    // outside the beam nothing
    CHECK(p.Sample(0.9f, 0.9f) == 0.0f);
    // a second wheel's gobo blocks what it covers
    p.angles[0] = 0.0f;
    p.images[1] = DmxGoboImages::Get("builtin:Ring");
    CHECK(p.Sample(0.0f, 0.0f) == Approx(0.0f)); // dots lets it through, the ring blocks it
    CHECK(p.Sample(0.6f, 0.0f) == Approx(1.0f)); // both let it through
    CHECK(p.Any());
    CHECK_FALSE(DmxGoboProjection().Any());
}

TEST_CASE("Gobo projection of the model follows the channels", "[dmx][gobo]") {
    NodeSet n;
    DmxGoboAbility g = TypicalAbility();
    float angles[2] = { 0.0f, 0.0f };
    n.Set(11, 5); // Open
    CHECK_FALSE(g.GetProjection(n.Nodes(), angles, 50, 1000).Any());
    n.Set(11, 15); // Dots
    n.Set(12, 32); // indexed about 90 degrees
    auto p = g.GetProjection(n.Nodes(), angles, 50, 1050);
    REQUIRE(p.Any());
    CHECK(p.angles[0] == Approx(32.0f * 360.0f / 127.0f));
    CHECK(p.images[1] == nullptr);
}

// --- drawing -----------------------------------------------------------------

TEST_CASE("Gobo cone draws rays and a projected pattern", "[dmx][gobo]") {
    auto xform = [](const glm::vec3& p) { return p; };
    RecColorAcc open;
    DmxBeamRenderer::AddGoboCone(&open, xlColor(255, 0, 0, 200), 4.0f, 30.0f, 0.0f, [](float, float) { return 1.0f; }, xform);
    REQUIRE(open.v.size() == (size_t)DmxBeamRenderer::GOBO_VERTICES);
    // every ray's apex carries light, its far end none
    CHECK(open.v[2].c.alpha > 0);
    CHECK(open.v[0].c.alpha == 0);
    auto disc = DiscAlphas(open);
    CHECK(std::all_of(disc.begin(), disc.end(), [](uint8_t a) { return a == 100; })); // 200 x PROJECTION_ALPHA
    // the disc sits at the end of the beam: same distance along +x for all of it
    CHECK(open.v.back().x == Approx(4.0f * std::cos(15.0f * 3.14159265f / 180.0f)));

    RecColorAcc blocked;
    DmxBeamRenderer::AddGoboCone(&blocked, xlColor(255, 0, 0, 200), 4.0f, 30.0f, 0.0f, [](float, float) { return 0.0f; }, xform);
    REQUIRE(blocked.v.size() == open.v.size());
    for (const auto& v : blocked.v) {
        CHECK(v.c.alpha == 0);
    }

    // half the gobo blocked: the disc is lit on one side only
    RecColorAcc half;
    DmxBeamRenderer::AddGoboCone(&half, xlColor(255, 0, 0, 200), 4.0f, 30.0f, 0.0f, [](float, float y) { return y > 0.05f ? 1.0f : 0.0f; }, xform);
    const size_t rays = (size_t)DmxBeamRenderer::RAY_RINGS * DmxBeamRenderer::RAY_SECTORS * 3;
    int litUp = 0, litDown = 0;
    for (size_t i = rays; i < half.v.size(); ++i) {
        if (half.v[i].c.alpha > 0) {
            // the cone runs along +x: the gobo's x and y are the disc's y and z
            (half.v[i].z > 0 ? litUp : litDown)++;
        }
    }
    CHECK(litUp > 100);
    CHECK(litDown == 0);

    // soft focus blurs the pattern: the blocked side gets some light, the open side less
    RecColorAcc soft;
    DmxBeamRenderer::AddGoboCone(&soft, xlColor(255, 0, 0, 200), 4.0f, 30.0f, 1.0f, [](float, float y) { return y > 0.05f ? 1.0f : 0.0f; }, xform);
    uint8_t softMin = 255, softMax = 0, hardMax = 0;
    for (size_t i = rays; i < soft.v.size(); ++i) {
        softMin = std::min(softMin, soft.v[i].c.alpha);
        softMax = std::max(softMax, soft.v[i].c.alpha);
        hardMax = std::max(hardMax, half.v[i].c.alpha);
    }
    CHECK(softMin > 0);
    CHECK(softMax < hardMax);
}

TEST_CASE("Moving head preview projects the selected gobo", "[dmx][gobo]") {
    Show s;
    auto* mh = GoboHead(s);
    Chan(mh, 4, 255);
    Chan(mh, 11, 15); // Dots
    FakePreview p;
    p.frameTime = 1000;
    DrawEffect(mh, p);
    REQUIRE(p.TransAcc().v.size() == (size_t)DmxBeamRenderer::GOBO_VERTICES);
    auto disc = DiscAlphas(p.TransAcc());
    int lit = (int)std::count_if(disc.begin(), disc.end(), [](uint8_t a) { return a > 0; });
    CHECK(lit > 0);
    CHECK(lit < (int)disc.size()); // the metal between the dots is dark

    // the Open slot draws the plain cone
    Chan(mh, 11, 5);
    FakePreview po;
    po.frameTime = 1050;
    DrawEffect(mh, po);
    CHECK(po.TransAcc().v.size() == (size_t)DmxBeamRenderer::CONE_SEGMENTS * 3);

    // and so does a model without gobo wheels
    Show s2;
    auto* plain = As<DmxMovingHead>(s2.Add(Dmx("DmxMovingHead",
        "DmxChannelCount=\"12\" DmxStyle=\"Moving Head 3D\" DmxRedChannel=\"4\" DmxBeamWidth=\"30\" DmxBeamLength=\"4\"", kMotors)));
    Chan(plain, 4, 255);
    Chan(plain, 11, 15);
    FakePreview pp;
    pp.frameTime = 1000;
    DrawEffect(plain, pp);
    CHECK(pp.TransAcc().v.size() == (size_t)DmxBeamRenderer::CONE_SEGMENTS * 3);
}

TEST_CASE("Moving head preview spins and indexes the gobo", "[dmx][gobo]") {
    Show s;
    auto* mh = GoboHead(s);
    Chan(mh, 4, 255);
    Chan(mh, 11, 25); // Star
    Chan(mh, 12, 191); // 60 rpm
    std::vector<std::vector<uint8_t>> frames;
    for (uint32_t t = 1000; t <= 1100; t += 50) {
        FakePreview p;
        p.frameTime = t;
        DrawEffect(mh, p);
        frames.push_back(DiscAlphas(p.TransAcc()));
    }
    // 18 degrees a frame turns the star's pattern
    CHECK(frames[1] != frames[2]);

    // indexed, it holds still frame to frame
    Chan(mh, 12, 32);
    std::vector<std::vector<uint8_t>> still;
    for (uint32_t t = 2000; t <= 2100; t += 50) {
        FakePreview p;
        p.frameTime = t;
        DrawEffect(mh, p);
        still.push_back(DiscAlphas(p.TransAcc()));
    }
    CHECK(still[1] == still[2]);
    // and a different index shows the star turned
    Chan(mh, 12, 0);
    FakePreview p0;
    p0.frameTime = 2150;
    DrawEffect(mh, p0);
    CHECK(DiscAlphas(p0.TransAcc()) != still[2]);
}

TEST_CASE("Advanced moving head projects its gobo too", "[dmx][gobo]") {
    TempDir dir;
    dir.Write("cube.mtl", kCubeMtl);
    std::string obj = dir.Write("cube.obj", kCubeObj);
    auto mesh = [&](const std::string& n) { return "<" + n + " ObjFile=\"" + obj + "\"/>"; };
    Show s;
    auto* mh = As<DmxMovingHeadAdv>(s.Add(Dmx("DmxMovingHeadAdv",
        "DmxChannelCount=\"12\" DmxRedChannel=\"5\" DmxGreenChannel=\"6\" DmxBlueChannel=\"7\" DmxBeamWidth=\"4\" DmxBeamLength=\"4\" DmxBeamYOffset=\"0\" " + kGoboAttrs,
        "<PanMotor ChannelCoarse=\"1\" ChannelFine=\"2\"/><TiltMotor ChannelCoarse=\"3\"/>" + mesh("BaseMesh") + mesh("YokeMesh") + mesh("HeadMesh"))));
    Chan(mh, 5, 255);
    Chan(mh, 11, 15);
    FakePreview p;
    p.frameTime = 1000;
    DrawEffect(mh, p);
    CHECK(p.TransAcc().v.size() == (size_t)DmxBeamRenderer::GOBO_VERTICES);
}

// --- model settings ----------------------------------------------------------

TEST_CASE("Gobo wheels save and load", "[dmx][gobo]") {
    TempDir dir;
    std::string file = dir.Write("my gobo.png", "not really a png");
    Show s;
    auto* mh = GoboHead(s, "DmxGobo2Channel=\"10\" DmxGobo2Slot0Name=\"Logo\" DmxGobo2Slot0Image=\"" + file + "\" DmxGobo2Slot0Min=\"0\" DmxGobo2Slot0Max=\"255\" ");
    auto* g = mh->GetGoboAbility();
    REQUIRE(g != nullptr);
    const auto& w = g->GetWheel(0);
    CHECK(w.channel == 11);
    REQUIRE(w.slots.size() == 3);
    CHECK(w.slots[1].name == "Dots");
    CHECK(w.slots[1].image == "builtin:Dots");
    CHECK(w.slots[2].dmx_min == 20);
    CHECK(w.slots[2].dmx_max == 29);
    REQUIRE(w.shakes.size() == 1);
    CHECK(w.shakes[0].index == 1);
    CHECK(w.shakes[0].phys_to == Approx(10.0f));
    CHECK(w.rotation_channel == 12);
    REQUIRE(w.rotations.size() == 2);
    CHECK(w.rotations[0].type == (int)RotT::Index);
    CHECK(w.rotations[1].type == (int)RotT::Spin);
    CHECK(w.rotations[1].phys_to == Approx(60.0f));
    REQUIRE(g->GetWheel(1).slots.size() == 1);
    CHECK(g->GetWheel(1).slots[0].image == file);

    pugi::xml_document doc;
    REQUIRE(doc.load_string(rt::Ser(mh).c_str()));
    auto attrs = rt::AttrMap(doc.first_child());
    CHECK(attrs["DmxGobo1Channel"] == "11");
    CHECK(attrs["DmxGobo1Slot1Name"] == "Dots");
    CHECK(attrs["DmxGobo1Slot1Image"] == "builtin:Dots");
    CHECK(attrs["DmxGobo1Shake0Slot"] == "2");
    CHECK(attrs["DmxGobo1Rotation1Type"] == "Spin");
    CHECK(attrs["DmxGobo1RotationChannel"] == "12");
    CHECK(attrs.count("DmxGobo1RotationFineChannel") == 0);
    CHECK(attrs.count("DmxGobo2Rotation0Type") == 0);
    CHECK_FALSE(attrs["DmxGobo2Slot0Image"].empty());

    Show s2;
    auto* again = As<DmxMovingHead>(s2.Add(rt::Ser(mh)));
    const auto& w2 = again->GetGoboAbility()->GetWheel(0);
    CHECK(w2.slots.size() == 3);
    CHECK(w2.shakes.size() == 1);
    CHECK(w2.rotations.size() == 2);
    CHECK(w2.rotations[0].phys_to == Approx(360.0f));
    CHECK(again->GetGoboAbility()->GetWheel(1).slots[0].image == file);

    // a model with no gobo writes no gobo attributes
    Show s3;
    auto* plain = As<DmxMovingHead>(s3.Add(Dmx("DmxMovingHead", "DmxChannelCount=\"12\"", kMotors)));
    REQUIRE(doc.load_string(rt::Ser(plain).c_str()));
    for (const auto& [k, v] : rt::AttrMap(doc.first_child())) {
        CHECK(k.rfind("DmxGobo", 0) != 0);
    }
}

TEST_CASE("Gobo rotation ranges with an unknown type are dropped", "[dmx][gobo]") {
    Show s;
    auto* mh = GoboHead(s, "DmxGobo1Rotation2Type=\"Wobble\" DmxGobo1Rotation2Min=\"200\" DmxGobo1Rotation2Max=\"300\" "
                           "DmxGobo1Rotation3Type=\"Stop\" DmxGobo1Rotation3Min=\"200\" DmxGobo1Rotation3Max=\"300\"");
    const auto& rots = mh->GetGoboAbility()->GetWheel(0).rotations;
    REQUIRE(rots.size() == 3);
    CHECK(rots[2].type == (int)RotT::Stop);
    CHECK(rots[2].dmx_max == 255);
}

TEST_CASE("Gobo channels name nodes and are checked", "[dmx][gobo]") {
    Show s;
    auto* mh = GoboHead(s);
    auto names = mh->GenerateNodeNames();
    REQUIRE(names.size() >= 12);
    CHECK(names[10] == "Gobo 1");
    CHECK(names[11] == "Gobo 1 Rotation");

    auto has = [](const std::list<std::string>& l, const std::string& what) {
        return std::any_of(l.begin(), l.end(), [&](const std::string& s) { return s.find(what) != std::string::npos; });
    };
    CHECK_FALSE(has(mh->CheckModelSettings(), "gobo"));

    DmxGoboAbility g = TypicalAbility();
    auto& w = g.GetWheel(0);
    w.slots[2].dmx_min = 15; // overlaps Dots
    w.shakes.push_back(Shake(9, 200, 210, 1.0f, 5.0f));
    w.rotation_channel = 20;
    g.GetWheel(1).channel = 5;
    g.GetWheel(1).rotations = { Rot(RotT::Spin, 0, 255, 1.0f, 10.0f) };
    auto res = g.CheckModelSettings(mh, 12);
    CHECK(has(res, "slots 'Dots' and 'Star' overlap"));
    CHECK(has(res, "shake range 200-210 for slot 10"));
    CHECK(has(res, "uses channel 20 but the model only has 12"));
    CHECK(has(res, "wheel 2 has a channel but no slots"));
    CHECK(has(res, "wheel 2 has rotation ranges but no rotation channel"));
    CHECK_FALSE(g.IsValidModelSettings(12));
    CHECK(g.IsValidModelSettings(20));
}

TEST_CASE("Gobo rotation type names round trip", "[dmx][gobo]") {
    for (int t = 0; t < DmxGoboWheel::ROTATION_TYPE_COUNT; ++t) {
        CHECK(DmxGoboAbility::RotationTypeFromName(DmxGoboAbility::RotationTypeName((RotT)t)) == t);
    }
    CHECK(DmxGoboAbility::RotationTypeFromName("Wobble") == -1);
    CHECK(DmxGoboAbility::AttrPrefix(1) == "DmxGobo2");
}
