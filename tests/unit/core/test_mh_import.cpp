#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "test_render_common.h"
#include "test_seq_automation_common.h"

#include "import_export/MovingHeadImport.h"
#include "import_export/MovingHeadImportAim.h"
#include "import_export/MovingHeadImportLight.h"
#include "import_export/XsqImport.h"
#include "models/ModelManager.h"
#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "render/SequenceElements.h"
#include "render/SequencePackage.h"

#include <algorithm>
#include <cmath>
#include <numbers>

// Converting DMX moves of another show's moving heads to Moving Head effects
// (import_export/MovingHeadImport*). Every show here is made up.

using namespace MovingHeadImport;

namespace {

struct HeadSpec {
    std::string name;
    int start = 1;
    int x = 0;
    int fixture = 1;
    double panRange = 540;
    double tiltRange = 270;
    int panZero = 0;
    int panHome = 270;
    int tiltHome = 135;
    bool panReverse = false;
    bool tiltReverse = false;
    int panChannel = 1;
    int tiltChannel = 3;
    int shutterChannel = 6;
    bool older = false;
    std::string names = "Pan,Pan Fine,Tilt,Tilt Fine,Dimmer,Shutter,Color,Spare";
    int channels = 8;
};

// Half tilt is straight up. Pan 1/2, tilt 3/4, dimmer 5, shutter 6, color wheel 7.
std::string HeadXml(const HeadSpec& h) {
    auto motor = [](const char* tag, int channel, double range, int zero, int home, bool reverse) {
        return std::string("<") + tag + " ChannelCoarse=\"" + std::to_string(channel) + "\" ChannelFine=\"" + std::to_string(channel > 0 ? channel + 1 : 0) +
               "\" RangeOfMotion=\"" + std::to_string(range) + "\" OrientZero=\"" + std::to_string(zero) + "\" OrientHome=\"" + std::to_string(home) +
               "\" Reverse=\"" + (reverse ? "1" : "0") + "\" MinLimit=\"-180\" MaxLimit=\"180\"/>";
    };
    return "<model name=\"" + h.name + "\" DisplayAs=\"" + (h.older ? "DmxMovingHead" : "DmxMovingHeadAdv") + "\" StartChannel=\"" + std::to_string(h.start) +
           "\" StringType=\"Single Color White\" DmxChannelCount=\"" + std::to_string(h.channels) + "\" DmxFixture=\"MH" + std::to_string(h.fixture) +
           "\" WorldPosX=\"" + std::to_string(h.x) + "\" DmxColorType=\"1\" DmxColorWheelChannel=\"7\" MhDimmerChannel=\"5\" DmxDimmerChannel=\"5\"" +
           " DmxShutterChannel=\"" + std::to_string(h.shutterChannel) + "\" DmxShutterOpen=\"1\" DmxShutterOnValue=\"255\" NodeNames=\"" + h.names + "\">" +
           motor("PanMotor", h.panChannel, h.panRange, h.panZero, h.panHome, h.panReverse) +
           motor("TiltMotor", h.tiltChannel, h.tiltRange, (int)((h.tiltReverse ? -h.tiltRange : h.tiltRange) / 2.0) - 90, h.tiltHome, h.tiltReverse) + "</model>\n";
}

std::string Dmx(int pan, int tilt, int dimmer = 255, const std::string& extra = "") {
    return "E_SLIDER_DMX1=" + std::to_string(pan) + ",E_SLIDER_DMX3=" + std::to_string(tilt) + ",E_SLIDER_DMX5=" + std::to_string(dimmer) +
           ",E_SLIDER_DMX6=255" + (extra.empty() ? "" : "," + extra);
}

std::string Curve(int channel, const std::string& type, const std::string& parameters) {
    return "E_VALUECURVE_DMX" + std::to_string(channel) + "=Active=TRUE|Id=ID_VALUECURVE_DMX" + std::to_string(channel) + "|Type=" + type +
           "|Min=0.00|Max=255.00|" + parameters + "RV=TRUE|";
}

renderhelp::EffectSpec DmxMove(const std::string& model, int layer, int start, int end, const std::string& settings, const std::string& palette = "") {
    return renderhelp::Eff(model, layer, "DMX", start, end, palette.empty() ? renderhelp::Pal("#FFFFFF") : palette, settings);
}

renderhelp::ShowSpec Spec(const std::vector<HeadSpec>& heads) {
    renderhelp::ShowSpec s;
    s.models.clear();
    s.modelElements.clear();
    for (const HeadSpec& h : heads) {
        s.models += HeadXml(h);
        s.modelElements.push_back(h.name);
    }
    s.durationMs = 4000;
    s.frameMs = 25;
    return s;
}

std::vector<HeadSpec> HeadRow(const std::string& prefix, int count, const HeadSpec& like = {}) {
    std::vector<HeadSpec> heads;
    for (int i = 0; i < count; ++i) {
        HeadSpec h = like;
        h.name = prefix + std::to_string(i + 1);
        h.start = 1 + i * std::max(8, like.channels);
        h.x = i * 100;
        h.fixture = i + 1;
        heads.push_back(h);
    }
    return heads;
}

// The other show, rendered, and the user's show with the other one opened for import.
struct Import {
    renderhelp::Show theirs;
    renderhelp::Show mine;
    XsqImportSource source;
    ScanResult scan;

    Import(const renderhelp::ShowSpec& other, const renderhelp::ShowSpec& user) :
        theirs(other), mine(user) {
        REQUIRE(theirs.result.rendered);
        REQUIRE(mine.result.rendered);
        REQUIRE(source.Load(theirs.xsqPath, *mine.ctx) == "");
        scan = Scan(*source.elements, *source.pkg, *mine.ctx);
    }

    Conversion Run() {
        Conversion c = Convert(scan, scan.suggested);
        const Applied applied = Apply(c, *mine.ctx, false, false);
        CHECK(applied.skipped == 0);
        REQUIRE(mine.ctx->RenderAndWait(60000));
        mine.Capture();
        return c;
    }

    // Degrees between the two beams, both seen with half tilt as straight up.
    double Apart(int frame, size_t head) const {
        const Head& to = scan.heads[head];
        const Head& from = scan.sourceHeads[scan.suggested[head]];
        const Direction a = Beam(theirs.result, frame, from, theirs.ctx->AllModels);
        const Direction b = Beam(mine.result, frame, to, mine.ctx->AllModels);
        return std::acos(std::clamp(a.x * b.x + a.y * b.y + a.z * b.z, -1.0, 1.0)) * 180.0 / std::numbers::pi;
    }

    static double Level(const renderhelp::Rendered& r, int frame, const Head& h, const ModelManager& models, int channel) {
        return r.at(frame, models.GetModel(h.name)->GetFirstChannel() + channel - 1);
    }

    static Direction Beam(const renderhelp::Rendered& r, int frame, const Head& h, const ModelManager& models) {
        auto fraction = [&](const Axis& a) {
            const double coarse = Level(r, frame, h, models, a.channel);
            const double fine = Level(r, frame, h, models, a.fine);
            return fine == 0.0 ? coarse / 255.0 : (coarse * 256.0 + fine) / 65535.0; // the other show sends 8 bits
        };
        return BeamDirection(h.panLine.At(fraction(h.pan)), 90.0 + h.tiltLine.slope * (fraction(h.tilt) - 0.5));
    }
};

double Between(const Direction& a, const Direction& b) {
    return std::acos(std::clamp(a.x * b.x + a.y * b.y + a.z * b.z, -1.0, 1.0)) * 180.0 / std::numbers::pi;
}

} // namespace

TEST_CASE("Moving head import: head patterns", "[mhimport]") {
    using V = std::vector<int>;
    CHECK(FillPattern(4, 6, Fill::Spread) == V{ 0, 0, 1, 2, 3, 3 });
    CHECK(FillPattern(3, 6, Fill::Mirror) == V{ 0, 1, 2, 2, 1, 0 });
    CHECK(FillPattern(3, 6, Fill::Repeat) == V{ 0, 1, 2, 0, 1, 2 });
    CHECK(FillPattern(8, 4, Fill::Spread) == V{ 0, 2, 5, 7 });
    CHECK(FillPattern(8, 4, Fill::Ends) == V{ 0, 1, 6, 7 });
    CHECK(FillPattern(8, 4, Fill::Center) == V{ 2, 3, 4, 5 });
    CHECK(FillPattern(8, 3, Fill::Ends) == V{ 0, 3, 7 });
    CHECK(FillPattern(6, 1, Fill::Spread) == V{ 0 });
    CHECK(FillPattern(4, 4, Fill::Spread) == V{ 0, 1, 2, 3 });
    CHECK(FillPattern(0, 4, Fill::Spread).empty());

    // The note has to fit what the pattern does with these numbers of heads.
    CHECK(FillNote(Fill::Spread, 4, 4).find("same place") != std::string::npos);
    CHECK(FillNote(Fill::Spread, 4, 6).find("share one") != std::string::npos);
    CHECK(FillNote(Fill::Spread, 8, 4).find("skips some") != std::string::npos);
    CHECK(FillNote(Fill::Mirror, 3, 6).find("reverse order") != std::string::npos);
    CHECK(FillNote(Fill::Repeat, 3, 6).find("same order") != std::string::npos);
    CHECK(FillNote(Fill::Ends, 8, 4).find("leaves out the middle") != std::string::npos);
    CHECK(FillNote(Fill::Center, 8, 4).find("leaves out the outer") != std::string::npos);
    for (int n = 1; n <= 10; ++n) {
        for (int m = 1; m <= 10; ++m) {
            for (Fill f : { Fill::Spread, Fill::Mirror, Fill::Repeat, Fill::Ends, Fill::Center }) {
                const V v = FillPattern(n, m, f);
                INFO(n << " on " << m);
                CHECK((int)v.size() == m);
                CHECK(std::all_of(v.begin(), v.end(), [n](int i) { return i >= 0 && i < n; }));
            }
        }
    }
    CHECK(FillApplies(Fill::Mirror, 4, 6));
    CHECK_FALSE(FillApplies(Fill::Mirror, 6, 4));
    CHECK(FillApplies(Fill::Center, 6, 4));
}

TEST_CASE("Moving head import: every aim gives the source's beam", "[mhimport]") {
    auto head = [](double panRange, double tiltRange, double panZero, int panReverse, int tiltReverse, double home) {
        Head h;
        h.pan.range = panRange;
        h.pan.zero = panZero;
        h.pan.reverse = panReverse;
        h.pan.home = home;
        h.tilt.range = tiltRange;
        h.tilt.reverse = tiltReverse;
        h.tilt.zero = tiltReverse * tiltRange / 2.0 - 90.0; // half DMX straight up
        h.panLine = { panZero, -panReverse * panRange };
        h.tiltLine = { -h.tilt.zero, tiltReverse * tiltRange };
        return h;
    };
    const std::vector<Head> heads{ head(540, 270, 0, 1, 1, 270), head(630, 210, 90, -1, 1, 0), head(360, 180, -45, 1, -1, 180), head(540, 270, 270, -1, -1, 90) };
    for (const Head& from : heads) {
        for (const Head& to : heads) {
            const std::vector<Aim> aims = FindAims(from, to);
            REQUIRE(aims.size() == 30);
            for (const Aim& a : aims) {
                for (double pan : { 0.0, 60.0, 127.5, 255.0 }) {
                    for (double tilt : { 0.0, 90.0, 200.0 }) {
                        const Direction want = BeamDirection(from.panLine.At(pan / 255.0), 90.0 + from.tiltLine.slope * (tilt / 255.0 - 0.5));
                        const double panAt = to.pan.FractionAt(a.panScale * pan + a.panOffset);
                        const double tiltAt = to.tilt.FractionAt(a.tiltScale * tilt + a.tiltOffset);
                        const Direction got = BeamDirection(to.panLine.At(panAt), 90.0 + to.tiltLine.slope * (tiltAt - 0.5));
                        CHECK(Between(want, got) < 0.01);
                    }
                }
            }
        }
    }
}

TEST_CASE("Moving head import: still and moving effects aim the same way", "[mhimport]") {
    HeadSpec theirs;
    theirs.panZero = 0;
    HeadSpec mine;
    std::string kind;
    SECTION("same heads") { kind = "same"; }
    SECTION("other ranges, reversed pan") {
        mine.panRange = 630;
        mine.tiltRange = 210;
        mine.panReverse = true;
        mine.panZero = 45;
        mine.panHome = 315;
        mine.tiltHome = 105;
    }
    SECTION("reversed tilt") { mine.tiltReverse = true; }
    SECTION("the older head model") { mine.older = true; }
    auto other = Spec(HeadRow("Theirs ", 2, theirs));
    other.effects = {
        DmxMove("Theirs 1", 0, 0, 1000, Dmx(100, 100)),
        DmxMove("Theirs 1", 0, 1000, 2000, Dmx(0, 90, 255, Curve(1, "Ramp", "P1=100.00|P2=150.00|"))),
        DmxMove("Theirs 1", 0, 2000, 3000, Dmx(110, 0, 255, Curve(3, "Sine", "P2=60.00|P3=20.00|P4=127.00|"))),
        DmxMove("Theirs 1", 0, 3000, 4000, Dmx(0, 100, 255, Curve(1, "Custom", "Values=0.00:0.40;0.30:0.55;1.00:0.45|"))),
        DmxMove("Theirs 2", 0, 0, 2000, Dmx(140, 170)),
        DmxMove("Theirs 2", 0, 2000, 4000, Dmx(150, 160, 255, Curve(1, "Parabolic Up", "P1=10.00|P2=100.00|"))),
    };
    Import f(other, Spec(HeadRow("Mine ", 2, mine)));
    INFO(f.scan.problem);
    REQUIRE(f.scan.CanConvert());
    CHECK(f.scan.moves == 6);
    const Conversion c = f.Run();
    CHECK(c.moves == 6);
    CHECK(c.heads == 2);
    CHECK(std::none_of(c.notes.begin(), c.notes.end(), [](const std::string& n) { return n.find("a row for each head") == std::string::npos; }));
    for (size_t h = 0; h < 2; ++h) {
        double worst = 0.0;
        int at = 0;
        for (int frame = 0; frame < (int)f.mine.result.frames; ++frame) {
            if (const double d = f.Apart(frame, h); d > worst) {
                worst = d;
                at = frame;
            }
        }
        INFO("head " << h << " frame " << at);
        CHECK(worst < 3.0); // a step of the other show's 8 bit pan is 2.1 degrees
        CHECK(f.Apart(10, h) < 0.3);
    }
}

TEST_CASE("Moving head import: a curve keeps its type when it can", "[mhimport]") {
    auto other = Spec(HeadRow("Theirs ", 1));
    other.effects = {
        DmxMove("Theirs 1", 0, 0, 1000, Dmx(0, 90, 255, Curve(1, "Ramp", "P1=100.00|P2=150.00|"))),
        DmxMove("Theirs 1", 0, 1000, 2000, Dmx(100, 90, 255, Curve(3, "Sine", "P2=60.00|P3=20.00|P4=127.00|"))),
    };
    Import f(other, Spec(HeadRow("Mine ", 1)));
    REQUIRE(f.scan.CanConvert());
    const Conversion c = Convert(f.scan, f.scan.suggested);
    REQUIRE(c.rows.size() == 1);
    REQUIRE(c.rows[0].layers.size() == 1);
    REQUIRE(c.rows[0].layers[0].size() == 2);
    CHECK(c.rows[0].layers[0][0].settings.find("Pan VC: Active=TRUE|Id=ID_VALUECURVE_MHPan|Type=Ramp|") != std::string::npos);
    CHECK(c.rows[0].layers[0][1].settings.find("Tilt VC: Active=TRUE|Id=ID_VALUECURVE_MHTilt|Type=Sine|") != std::string::npos);
}

TEST_CASE("Moving head import: light follows the dimmer, fades and shutter", "[mhimport]") {
    auto other = Spec(HeadRow("Theirs ", 1));
    std::string closed = Dmx(100, 100, 255);
    closed.replace(closed.find("DMX6=255"), 8, "DMX6=0");
    other.effects = {
        DmxMove("Theirs 1", 0, 0, 1000, Dmx(100, 100, 128)),
        DmxMove("Theirs 1", 0, 1000, 2000, Dmx(100, 100, 0, Curve(5, "Ramp", "P1=0.00|P2=255.00|"))),
        DmxMove("Theirs 1", 0, 2000, 3000, closed),
        DmxMove("Theirs 1", 0, 3000, 4000, Dmx(100, 100, 200)),
    };
    Import f(other, Spec(HeadRow("Mine ", 1)));
    REQUIRE(f.scan.CanConvert());
    f.Run();
    auto dimmer = [&](int frame) { return Import::Level(f.mine.result, frame, f.scan.heads[0], f.mine.ctx->AllModels, 5); };
    CHECK(dimmer(20) == Catch::Approx(128).margin(1));
    CHECK(dimmer(60) == Catch::Approx(127).margin(6));
    CHECK(dimmer(100) == 0); // the shutter was closed
    CHECK(dimmer(140) == Catch::Approx(200).margin(1));
    CHECK(Import::Level(f.mine.result, 20, f.scan.heads[0], f.mine.ctx->AllModels, 6) == 255);
}

TEST_CASE("Moving head import: a fade in the source fades the aim and the light", "[mhimport]") {
    auto other = Spec(HeadRow("Theirs ", 1));
    other.effects = {
        DmxMove("Theirs 1", 0, 0, 2000, Dmx(150, 90, 255, "T_TEXTCTRL_Fadein=1.00")),
        DmxMove("Theirs 1", 1, 0, 4000, Dmx(100, 150, 0)),
    };
    Import f(other, Spec(HeadRow("Mine ", 1)));
    REQUIRE(f.scan.CanConvert());
    const Conversion c = f.Run();
    CHECK(c.rows[0].layers.size() == 1);
    for (int frame : { 5, 10, 20, 30, 50, 70, 100, 150 }) {
        INFO("frame " << frame);
        CHECK(f.Apart(frame, 0) < 3.0);
        const double want = Import::Level(f.theirs.result, frame, f.scan.sourceHeads[0], f.theirs.ctx->AllModels, 5);
        const double got = Import::Level(f.mine.result, frame, f.scan.heads[0], f.mine.ctx->AllModels, 5);
        CHECK(std::abs(want - got) <= 8);
    }
}

TEST_CASE("Moving head import: a move wider than the head can go waits at the limit", "[mhimport]") {
    auto other = Spec(HeadRow("Theirs ", 1));
    other.effects = { DmxMove("Theirs 1", 0, 0, 4000, Dmx(0, 100, 255, Curve(1, "Ramp", "P1=0.00|P2=255.00|"))) };
    Import f(other, Spec(HeadRow("Mine ", 1)));
    REQUIRE(f.scan.CanConvert());
    const Conversion c = f.Run();
    REQUIRE(c.notes.size() == 1);
    CHECK(c.notes[0].find("Mine 1 at 0:00.00") != std::string::npos);
    CHECK(c.notes[0].find("waits at the limit") != std::string::npos);
    CHECK(f.Apart(80, 0) < 3.0); // the middle is in reach
}

TEST_CASE("Moving head import: a head waits where a move that is too wide starts", "[mhimport]") {
    auto other = Spec(HeadRow("Theirs ", 1));
    for (int i = 0; i < 6; ++i) {
        const int from = i * 51;
        other.effects.push_back(DmxMove("Theirs 1", 0, 300 + i * 600, 600 + i * 600,
                                        Dmx(0, 100, 255, Curve(1, "Ramp", "P1=" + std::to_string(from) + ".00|P2=" + std::to_string(255 - from) + ".00|"))));
    }
    HeadSpec narrow;
    narrow.panRange = GENERATE(200.0, 230.0, 270.0, 300.0);
    narrow.panHome = GENERATE(0, 90, 135);
    Import f(other, Spec(HeadRow("Mine ", 1, narrow)));
    f.Run();
    for (int i = 0; i < 6; ++i) {
        const int frame = (300 + i * 600) / 25;
        INFO("range " << narrow.panRange << " home " << narrow.panHome << " move " << i);
        const double waiting = Import::Level(f.mine.result, frame - 1, f.scan.heads[0], f.mine.ctx->AllModels, 1);
        CHECK(std::abs(waiting - Import::Level(f.mine.result, frame, f.scan.heads[0], f.mine.ctx->AllModels, 1)) <= 1.0);
    }
}

TEST_CASE("Moving head import: which heads take part", "[mhimport]") {
    auto other = Spec(HeadRow("Theirs ", 4));
    other.groups = R"(<modelGroup name="Their Heads" models="Theirs 3,Theirs 4" layout="minimalGrid" GridSize="400"/>)";
    other.modelElements.push_back("Their Heads");
    other.effects = {
        DmxMove("Theirs 1", 0, 0, 1000, Dmx(100, 100)),
        DmxMove("Theirs 1", 0, 1000, 2000, Dmx(110, 100)),
        DmxMove("Theirs 2", 0, 0, 4000, Dmx(10, 10)), // parked
        DmxMove("Their Heads", 0, 0, 1000, Dmx(90, 100)),
        DmxMove("Their Heads", 0, 1000, 2000, Dmx(100, 100)),
    };
    Import f(other, Spec(HeadRow("Mine ", 3)));
    REQUIRE(f.scan.CanConvert());
    REQUIRE(f.scan.sourceHeads.size() == 3);
    CHECK(f.scan.sourceHeads[0].name == "Theirs 1");
    CHECK(f.scan.sourceHeads[1].name == "Theirs 3");
    CHECK(f.scan.suggested == std::vector<int>{ 0, 1, 2 });
    const Conversion c = Convert(f.scan, { 0, -1, 2 });
    CHECK(c.heads == 2);
    CHECK(c.sourceRows == std::set<std::string>{ "Theirs 1", "Their Heads" }); // the rows with DMX effects of their own
    CHECK(IsCovered(c, "Theirs 1", "Mine 1", *f.mine.ctx));
    CHECK_FALSE(IsCovered(c, "Theirs 1", "Mine 2", *f.mine.ctx));
    CHECK_FALSE(IsCovered(c, "Something Else", "Mine 1", *f.mine.ctx));
    CHECK(NeedsNoMapping(c, "", "Mine 1", *f.mine.ctx));
    CHECK(NeedsNoMapping(c, "Theirs 1", "Mine 1", *f.mine.ctx));
    CHECK_FALSE(NeedsNoMapping(c, "", "Mine 2", *f.mine.ctx));
    CHECK_FALSE(NeedsNoMapping(c, "Theirs 1", "Mine 2", *f.mine.ctx));
    CHECK(NeedsNoMapping(c, "Something Else", "Mine 1", *f.mine.ctx));
    CHECK_FALSE(NeedsNoMapping(c, "Something Else", "Mine 2", *f.mine.ctx)); // this one is imported
    CHECK_FALSE(NeedsNoMapping(Conversion(), "", "", *f.mine.ctx));
    CHECK_FALSE(CanMap(c, "Theirs 1", "Mine 1", true, *f.mine.ctx));
    CHECK_FALSE(CanMap(c, "Something Else", "Mine 1", true, *f.mine.ctx));
    CHECK_FALSE(CanMap(c, "Theirs 1", "Mine 1", false, *f.mine.ctx));
    CHECK(CanMap(c, "Something Else", "Mine 1", false, *f.mine.ctx));
    CHECK(CanMap(c, "Theirs 1", "Mine 2", true, *f.mine.ctx));
    CHECK(CanMap(Conversion(), "Theirs 1", "Mine 1", true, *f.mine.ctx));
    CHECK_FALSE(CanAutoMap(c, "Something Else", "Mine 1", true, *f.mine.ctx));
    CHECK_FALSE(CanAutoMap(c, "Something Else/Strand 1", "Mine 1", false, *f.mine.ctx));
    CHECK(CanAutoMap(c, "Theirs 1/Lights", "Mine 1", false, *f.mine.ctx));
    CHECK(CanAutoMap(c, "Something Else", "Mine 2", true, *f.mine.ctx));
    CHECK(CanAutoMap(c, "Something Else/Strand 1", "Mine 2", false, *f.mine.ctx));
    CHECK(CanAutoMap(Conversion(), "Something Else", "Mine 1", true, *f.mine.ctx));
}

TEST_CASE("Moving head import: a group as large as the user's set is preferred", "[mhimport]") {
    auto other = Spec(HeadRow("Theirs ", 4));
    other.groups = R"(<modelGroup name="Two Heads" models="Theirs 2,Theirs 3" layout="minimalGrid" GridSize="400"/>)";
    other.modelElements.push_back("Two Heads");
    for (int i = 1; i <= 4; ++i) {
        other.effects.push_back(DmxMove("Theirs " + std::to_string(i), 0, 0, 1000, Dmx(100, 100)));
        other.effects.push_back(DmxMove("Theirs " + std::to_string(i), 0, 1000, 2000, Dmx(110, 100)));
    }
    Import f(other, Spec(HeadRow("Mine ", 2)));
    REQUIRE(f.scan.CanConvert());
    CHECK(f.scan.suggestedFromGroup);
    CHECK(f.scan.suggested == std::vector<int>{ 1, 2 });
}

TEST_CASE("Moving head import: heads set up facing the back or side are turned to the front", "[mhimport]") {
    // Pan 127 points the beam at -270 + zero; zero 180 faces the audience.
    auto run = [](int zero) {
        HeadSpec h;
        h.panZero = zero;
        auto other = Spec(HeadRow("Theirs ", 1, h));
        other.effects = {
            DmxMove("Theirs 1", 0, 0, 1000, Dmx(127, 90)),
            DmxMove("Theirs 1", 0, 1000, 2000, Dmx(130, 90)),
        };
        Import f(other, Spec(HeadRow("Mine ", 1)));
        REQUIRE(f.scan.CanConvert());
        const Direction d = BeamDirection(f.scan.sourceHeads[0].panLine.At(0.5), 45.0);
        CHECK(d.z > 0.6);
        return f.scan.notes.size();
    };
    int noted = 0;
    for (int zero : { 0, 90, 180, 270 }) {
        INFO("zero " << zero);
        noted += (int)run(zero);
    }
    CHECK(noted == 3); // all but the one that already faced the front
}

TEST_CASE("Moving head import: a leftover second motor in the source is ignored", "[mhimport]") {
    auto other = Spec(HeadRow("Theirs ", 1));
    const std::string end = "</model>";
    other.models.replace(other.models.find(end), end.size(), "<PanMotor ChannelCoarse=\"1\" RangeOfMotion=\"540\"/><TiltMotor ChannelCoarse=\"1\" RangeOfMotion=\"180\"/>" + end);
    other.effects = { DmxMove("Theirs 1", 0, 0, 1000, Dmx(100, 100)), DmxMove("Theirs 1", 0, 1000, 2000, Dmx(110, 120)) };
    Import f(other, Spec(HeadRow("Mine ", 1)));
    INFO(f.scan.problem);
    REQUIRE(f.scan.CanConvert());
    CHECK(f.scan.sourceHeads[0].tilt.channel == 3);
    CHECK(f.scan.sourceHeads[0].tilt.range == 270.0);
}

TEST_CASE("Moving head import: what stops or warns", "[mhimport]") {
    auto scanOf = [](std::vector<HeadSpec> heads) {
        ScanResult s;
        for (const HeadSpec& h : heads) {
            Head out;
            out.name = h.name;
            out.channels = h.channels;
            out.pan.channel = h.panChannel;
            out.tilt.channel = h.tiltChannel;
            out.pan.reverse = h.panReverse ? -1 : 1;
            s.heads.push_back(out);
        }
        s.sourceHeads.resize(1);
        return s;
    };
    const std::vector<int> all{ 0, 0, 0 };
    auto heads = HeadRow("MH", 3);
    CHECK(CheckSetup(scanOf(heads), all).stops.empty());
    CHECK(CheckSetup(scanOf(heads), all).warnings.empty());

    auto odd = heads;
    odd[2].panReverse = true;
    REQUIRE(CheckSetup(scanOf(odd), all).warnings.size() == 1);
    CHECK(CheckSetup(scanOf(odd), all).warnings[0].find("Check MH3 before you convert.") == 0);
    CHECK(CheckSetup(scanOf(odd), all).stops.empty());
    CHECK(CheckSetup(scanOf(odd), { 0, 0, -1 }).warnings.empty()); // it takes no part

    auto none = heads;
    none[0].panChannel = 0;
    none[1].tiltChannel = 1;
    none[2].tiltChannel = 9;
    const SetupCheck c = CheckSetup(scanOf(none), all);
    REQUIRE(c.stops.size() == 3);
    CHECK(c.stops[0] == "MH1's pan has no channel.");
    CHECK(c.stops[1] == "MH2's pan and tilt are both on channel 1.");
    CHECK(c.stops[2] == "MH3's tilt is on channel 9, but the head has only 8 channels.");
}

TEST_CASE("Moving head import: shows it can't convert say why", "[mhimport]") {
    auto other = Spec(HeadRow("Theirs ", 1));
    other.effects = { DmxMove("Theirs 1", 0, 0, 1000, Dmx(100, 100)), DmxMove("Theirs 1", 0, 1000, 2000, Dmx(110, 100)) };

    renderhelp::ShowSpec noHeads;
    Import a(other, noHeads);
    CHECK_FALSE(a.scan.CanConvert());
    CHECK(a.scan.layoutProblem);
    CHECK(Convert(a.scan, {}).rows.empty());

    Import b(noHeads, Spec(HeadRow("Mine ", 1)));
    CHECK_FALSE(b.scan.CanConvert());
    CHECK_FALSE(b.scan.layoutProblem);

    auto still = Spec(HeadRow("Theirs ", 1));
    still.effects = { renderhelp::Eff("Theirs 1", 0, "On", 0, 1000, renderhelp::Pal("#FFFFFF")) };
    Import c(still, Spec(HeadRow("Mine ", 1)));
    CHECK_FALSE(c.scan.CanConvert());
}

namespace {

// Two heads with their pan on one row and their tilt on another, a node each.
renderhelp::ShowSpec AxisRowSpec() {
    auto spec = Spec(HeadRow("Theirs ", 2));
    for (const auto& [name, channel] : { std::pair{ "Their Pan", 1 }, std::pair{ "Their Tilt", 3 } }) {
        const std::string c = std::to_string(channel);
        spec.models += "<model name=\"" + std::string(name) + "\" DisplayAs=\"Single Line\" StringType=\"Single Color Intensity\" parm1=\"2\" parm2=\"1\" parm3=\"1\" " +
                       "Advanced=\"1\" StartChannel=\"@Theirs 1:" + c + "\" String1=\"@Theirs 1:" + c + "\" String2=\"@Theirs 2:" + c + "\"/>";
        spec.modelElements.push_back(name);
    }
    return spec;
}

std::string Channels(int first, int second) {
    return "E_SLIDER_DMX1=" + std::to_string(first) + ",E_SLIDER_DMX2=" + std::to_string(second);
}

}

TEST_CASE("Moving head import: pan and tilt on rows of their own", "[mhimport]") {
    auto other = AxisRowSpec();
    other.effects = {
        DmxMove("Theirs 1", 0, 0, 4000, Dmx(0, 0)),
        DmxMove("Theirs 2", 0, 0, 4000, Dmx(0, 0)),
        DmxMove("Their Pan", 0, 0, 2000, Channels(100, 150)),
        DmxMove("Their Pan", 0, 2000, 4000, Curve(1, "Ramp", "P1=100.00|P2=140.00|") + ",E_SLIDER_DMX2=150"),
        DmxMove("Their Tilt", 0, 0, 1000, Channels(90, 160)),
        renderhelp::Eff("Their Tilt", 0, "On", 1000, 3000, renderhelp::Pal("#808080"), "E_TEXTCTRL_Eff_On_Start=80,E_TEXTCTRL_Eff_On_End=100"),
        DmxMove("Their Tilt", 0, 3000, 4000, Channels(110, 140)),
    };
    Import f(other, Spec(HeadRow("Mine ", 2)));
    INFO(f.scan.problem);
    REQUIRE(f.scan.CanConvert());
    const Conversion c = f.Run();
    CHECK(c.heads == 2);
    for (int frame = 0; frame < 160; ++frame) {
        for (size_t head = 0; head < 2; ++head) {
            INFO("frame " << frame << " head " << head);
            CHECK(f.Apart(frame, head) < 2.5);
        }
    }
    CHECK(IsCovered(c, "Their Pan", "Mine 1", *f.mine.ctx));
    CHECK_FALSE(IsCovered(c, "Their Pan", "Something Else", *f.mine.ctx));
}

TEST_CASE("Moving head import: Adjust, Color Wash and a held axis on separate rows", "[mhimport]") {
    auto other = AxisRowSpec();
    other.effects = {
        DmxMove("Theirs 1", 0, 0, 4000, Dmx(100, 0)),
        DmxMove("Theirs 2", 0, 0, 4000, Dmx(140, 0)),
        renderhelp::Eff("Their Tilt", 0, "Adjust", 0, 2000, renderhelp::Pal("#FFFFFF"), "E_CHOICE_Action=Set Range,E_SPINCTRL_Value1=100,E_SPINCTRL_Value2=150,T_CHECKBOX_Canvas=1"),
        DmxMove("Their Tilt", 1, 0, 2000, Curve(1, "Ramp", "P1=60.00|P2=140.00|") + ",E_SLIDER_DMX2=200"),
        renderhelp::Eff("Their Tilt", 1, "Color Wash", 2000, 4000, renderhelp::Pal("#5A5A5A", "#8C8C8C"),
                        "E_TEXTCTRL_ColorWash_Cycles=2.0,E_CHECKBOX_ColorWash_CircularPalette=1"),
    };
    Import f(other, Spec(HeadRow("Mine ", 2)));
    INFO(f.scan.problem);
    REQUIRE(f.scan.CanConvert());
    const Conversion c = f.Run();
    for (int frame = 0; frame < 160; ++frame) {
        for (size_t head = 0; head < 2; ++head) {
            INFO("frame " << frame << " head " << head);
            CHECK(f.Apart(frame, head) < 4.0);
        }
    }
}

TEST_CASE("Moving head import: heads the dimmer row never lights are left out", "[mhimport]") {
    auto other = AxisRowSpec();
    other.models += R"(<model name="Their Dimmer" DisplayAs="Single Line" StringType="Single Color Intensity" parm1="1" parm2="1" parm3="1" StartChannel="@Theirs 1:5"/>)";
    other.modelElements.push_back("Their Dimmer");
    other.effects = { DmxMove("Their Pan", 0, 0, 4000, Channels(100, 150)), DmxMove("Their Tilt", 0, 0, 4000, Channels(90, 160)) };
    SECTION("no light at all: both heads take part") {
        Import f(other, Spec(HeadRow("Mine ", 2)));
        CHECK(f.scan.sourceHeads.size() == 2);
    }
    SECTION("only the first head is lit") {
        other.effects.push_back(renderhelp::Eff("Their Dimmer", 0, "On", 0, 4000, renderhelp::Pal("#FFFFFF")));
        Import f(other, Spec(HeadRow("Mine ", 2)));
        REQUIRE(f.scan.sourceHeads.size() == 1);
        CHECK(f.scan.sourceHeads[0].name == "Theirs 1");
        CHECK(f.scan.suggested == std::vector<int>{ 0, 0 });
    }
}

TEST_CASE("Moving head import: a row effect that can't be read leaves the move out", "[mhimport]") {
    auto other = AxisRowSpec();
    other.effects = {
        DmxMove("Their Pan", 0, 0, 4000, Channels(100, 150)),
        DmxMove("Their Tilt", 0, 0, 2000, Channels(90, 160)),
        renderhelp::Eff("Their Tilt", 0, "Bars", 2000, 4000, renderhelp::Pal("#808080")),
    };
    Import f(other, Spec(HeadRow("Mine ", 2)));
    REQUIRE(f.scan.CanConvert());
    const Conversion c = Convert(f.scan, f.scan.suggested);
    REQUIRE(c.rows.size() == 2);
    REQUIRE(c.rows[0].layers.size() == 1);
    CHECK(c.rows[0].layers[0].size() == 1);
    CHECK(c.rows[0].layers[0][0].endMS == 2000);
    CHECK(std::any_of(c.notes.begin(), c.notes.end(), [](const std::string& n) { return n.find("left out") != std::string::npos; }));
}

TEST_CASE("Moving head import: the other show's pan row stays off the user's pan row", "[mhimport]") {
    auto other = AxisRowSpec();
    other.effects = { DmxMove("Their Pan", 0, 0, 4000, Channels(100, 150)), DmxMove("Their Tilt", 0, 0, 4000, Channels(90, 160)) };
    auto user = Spec(HeadRow("Mine ", 1));
    user.models += R"(<model name="My Pan" DisplayAs="Single Line" StringType="Single Color Intensity" parm1="1" parm2="1" parm3="1" StartChannel="@Mine 1:1"/>)";
    user.modelElements.push_back("My Pan");
    Import f(other, user);
    const Conversion c = Convert(f.scan, f.scan.suggested);
    CHECK(IsCovered(c, "Their Pan", "My Pan", *f.mine.ctx));
    CHECK(NeedsNoMapping(c, "", "My Pan", *f.mine.ctx));
    CHECK(IsCovered(c, "Their Pan/Strand 1/Node 1", "My Pan", *f.mine.ctx));
    CHECK_FALSE(IsCovered(c, "Theirs 1/Lights", "Mine 1", *f.mine.ctx));
}

TEST_CASE("Moving head import: existing effects are kept unless erased", "[mhimport]") {
    auto other = Spec(HeadRow("Theirs ", 1));
    other.effects = { DmxMove("Theirs 1", 0, 0, 1000, Dmx(100, 100)), DmxMove("Theirs 1", 0, 1000, 2000, Dmx(110, 100)) };
    auto user = Spec(HeadRow("Mine ", 1));
    user.effects = { renderhelp::Eff("Mine 1", 0, "On", 500, 900, renderhelp::Pal("#FFFFFF")) };
    Import f(other, user);
    const Conversion c = Convert(f.scan, f.scan.suggested);
    Applied kept = Apply(c, *f.mine.ctx, false, false);
    CHECK(kept.added == 1);
    CHECK(kept.skipped == 1);
    Element* row = f.mine.ctx->GetSequenceElements().GetElement("Mine 1");
    CHECK(row->GetEffectLayer(0)->GetEffectCount() == 2);
    Applied erased = Apply(c, *f.mine.ctx, true, true);
    CHECK(erased.added == 2);
    REQUIRE(row->GetEffectLayer(0)->GetEffectCount() == 2);
    CHECK(row->GetEffectLayer(0)->GetEffect(0)->IsLocked());
    CHECK(Apply(c, *f.mine.ctx, true, false).skipped == 2); // erasing leaves locked effects alone
}

TEST_CASE("Moving head import: moves after the end of a shorter sequence", "[mhimport]") {
    auto other = Spec(HeadRow("Theirs ", 1));
    other.effects = { DmxMove("Theirs 1", 0, 0, 3000, Dmx(100, 100)), DmxMove("Theirs 1", 0, 3000, 4000, Dmx(110, 100)) };
    auto user = Spec(HeadRow("Mine ", 1));
    user.durationMs = 2000;
    Import f(other, user);
    f.mine.ctx->GetSequenceElements().SetSequenceEnd(2000); // as the app does on opening
    const Applied applied = Apply(Convert(f.scan, f.scan.suggested), *f.mine.ctx, false, false);
    CHECK(applied.added == 1);
    CHECK(applied.skipped == 0);
    CHECK(applied.beyondEnd == 1);
    EffectLayer* layer = f.mine.ctx->GetSequenceElements().GetElement("Mine 1")->GetEffectLayer(0);
    REQUIRE(layer->GetEffectCount() == 1);
    CHECK(layer->GetEffect(0)->GetEndTimeMS() == 2000);
}

namespace {

// A row with a node on the same channel of each head.
void AddHeadRow(renderhelp::ShowSpec& spec, const std::string& name, const std::string& prefix, int heads, int channel, const std::string& stringType) {
    std::string strings;
    for (int i = 1; i <= heads; ++i) {
        strings += " String" + std::to_string(i) + "=\"@" + prefix + std::to_string(i) + ":" + std::to_string(channel) + "\"";
    }
    spec.models += "<model name=\"" + name + "\" DisplayAs=\"Single Line\" StringType=\"" + stringType + "\" CustomColor=\"#FFFFFF\" parm1=\"" + std::to_string(heads) +
                   "\" parm2=\"1\" parm3=\"1\" Advanced=\"1\" StartChannel=\"@" + prefix + "1:" + std::to_string(channel) + "\"" + strings + "/>";
    spec.modelElements.push_back(name);
}

Head WheelHead(const std::vector<WheelSlot>& wheel) {
    Head h;
    h.wheel = wheel;
    return h;
}

}

TEST_CASE("Moving head import: a color wheel value becomes the same color on another wheel", "[mhimport]") {
    const Head theirs = WheelHead({ { 0, { 255, 255, 255 } }, { 10, { 255, 0, 0 } }, { 20, { 0, 0, 255 } }, { 30, { 0, 255, 0 } }, { 40, { 255, 60, 0 } } });
    const Head mine = WheelHead({ { 5, { 255, 255, 255 } }, { 50, { 0, 255, 0 } }, { 90, { 255, 0, 0 } }, { 130, { 255, 128, 0 } }, { 170, { 0, 0, 255 } }, { 210, { 0, 255, 255 } } });
    CHECK(TranslateWheel(theirs, mine, 0) == 0); // nothing asked for
    CHECK(TranslateWheel(theirs, mine, 3) == 5);
    CHECK(TranslateWheel(theirs, mine, 10) == 90);
    CHECK(TranslateWheel(theirs, mine, 14) == 90);
    CHECK(TranslateWheel(theirs, mine, 25) == 170);
    CHECK(TranslateWheel(theirs, mine, 30) == 50);
    CHECK(TranslateWheel(theirs, mine, 40) == 130); // red-orange is orange
    CHECK(TranslateWheel(theirs, mine, 200) == 5);  // spinning
    CHECK(TranslateWheel(Head(), mine, 77) == 5);
    CHECK(TranslateWheel(theirs, Head(), 77) == 77);
}

TEST_CASE("Moving head import: dimmer and shutter rows follow the heads", "[mhimport]") {
    auto other = AxisRowSpec();
    const std::string theirType = GENERATE(as<std::string>(), "Single Color Red", "Single Color Intensity");
    AddHeadRow(other, "Their Dimmer", "Theirs ", 2, 5, theirType);
    AddHeadRow(other, "Their Shutter", "Theirs ", 2, 6, theirType);
    auto pal = [](const std::string& c) { return renderhelp::Pal(c); };
    other.effects = {
        DmxMove("Their Pan", 0, 0, 4000, Channels(100, 150)),
        DmxMove("Their Tilt", 0, 0, 4000, Channels(90, 160)),
        renderhelp::Eff("Their Shutter", 0, "On", 0, 4000, pal("#FF0000"), "T_TEXTCTRL_Fadein=0.50"),
        DmxMove("Their Dimmer", 0, 0, 1000, Channels(200, 60)),
        renderhelp::Eff("Their Dimmer", 0, "On", 1000, 2000, pal("#FF0000"), "E_TEXTCTRL_Eff_On_Start=0,E_TEXTCTRL_Eff_On_End=100"),
        renderhelp::Eff("Their Dimmer", 0, "On", 2000, 3000, pal("#80FF40")),
        renderhelp::Eff("Their Dimmer", 0, "Color Wash", 3000, 4000, pal("#C00000")),
    };
    const std::string myType = GENERATE(as<std::string>(), "Single Color White", "Single Color Intensity", "Single Color Green", "Single Color Custom");
    auto user = Spec(HeadRow("Mine ", 4));
    AddHeadRow(user, "My Dimmer", "Mine ", 4, 5, myType);
    AddHeadRow(user, "My Shutter", "Mine ", 4, 6, myType);
    Import f(other, user);
    REQUIRE(f.scan.CanConvert());
    const Conversion c = f.Run();
    CHECK(c.lightTargets == std::set<std::string>{ "My Dimmer", "My Shutter" });
    CHECK(IsCovered(c, "Their Dimmer/Strand 1/Node 2", "My Dimmer", *f.mine.ctx));
    CHECK_FALSE(IsCovered(c, "Their Dimmer", "Something Else", *f.mine.ctx));
    CHECK(NeedsNoMapping(c, "", "My Dimmer", *f.mine.ctx));
    CHECK_FALSE(NeedsNoMapping(c, "", "Something Else", *f.mine.ctx));
    CHECK(f.scan.suggested == std::vector<int>{ 0, 0, 1, 1 });
    for (int frame = 0; frame < 160; frame += 3) {
        for (size_t h = 0; h < 4; ++h) {
            for (int channel : { 5, 6 }) {
                INFO(theirType << " to " << myType << ", frame " << frame << " head " << h << " channel " << channel);
                // The shutter is open at once, though it fades in there.
                const double want = channel == 6 ? 255.0 : Import::Level(f.theirs.result, frame, f.scan.sourceHeads[f.scan.suggested[h]], f.theirs.ctx->AllModels, channel);
                CHECK(std::abs(Import::Level(f.mine.result, frame, f.scan.heads[h], f.mine.ctx->AllModels, channel) - want) <= 1.0);
            }
        }
    }
}

TEST_CASE("Moving head import: a shutter row on a channel that only has the name", "[mhimport]") {
    HeadSpec unset;
    unset.shutterChannel = 0;
    auto other = Spec(HeadRow("Theirs ", 2, unset));
    AddHeadRow(other, "Their Shutter", "Theirs ", 2, 6, "Single Color White");
    other.effects = {
        DmxMove("Theirs 1", 0, 0, 4000, Dmx(100, 90)),
        DmxMove("Theirs 1", 1, 0, 1000, Dmx(110, 90)),
        DmxMove("Theirs 2", 0, 0, 4000, Dmx(120, 90)),
        DmxMove("Theirs 2", 1, 0, 1000, Dmx(130, 90)),
        renderhelp::Eff("Their Shutter", 0, "On", 1000, 2000, renderhelp::Pal("#FFFFFF")),
    };
    auto user = Spec(HeadRow("Mine ", 2));
    AddHeadRow(user, "My Shutter", "Mine ", 2, 6, "Single Color White");
    Import f(other, user);
    REQUIRE(f.scan.CanConvert());
    const Conversion c = Convert(f.scan, f.scan.suggested);
    CHECK(c.lightTargets == std::set<std::string>{ "My Shutter" });
    CHECK(c.lightRows.count("Their Shutter") == 1);
}

TEST_CASE("Moving head import: a shutter row of its own wins over a shutter set to another channel", "[mhimport]") {
    struct Setup {
        int shutterChannel; // 5 is the dimmer, 1 pan, 3 tilt
        bool ownRow;
        bool strobe;        // what channel 6 is called
        bool follows;       // whether the shutter follows the row, or else the dimmer
    };
    const Setup setup = GENERATE(Setup{ 5, true, false, true }, Setup{ 1, true, false, true }, Setup{ 3, true, false, true }, Setup{ 5, false, false, false },
                                 Setup{ 5, true, true, false });
    HeadSpec theirs;
    theirs.shutterChannel = setup.shutterChannel;
    if (setup.strobe) {
        Replace(theirs.names, "Shutter", "Strobe");
    }
    auto other = Spec(HeadRow("Theirs ", 2, theirs));
    AddHeadRow(other, "Their Dimmer", "Theirs ", 2, 5, "Single Color White");
    AddHeadRow(other, "Their Shutter", "Theirs ", 2, 6, "Single Color White");
    const std::string white = renderhelp::Pal("#FFFFFF");
    other.effects = {
        DmxMove("Theirs 1", 0, 0, 4000, Dmx(100, 90)),
        DmxMove("Theirs 2", 0, 0, 4000, Dmx(120, 90)),
        renderhelp::Eff("Their Dimmer", 0, "On", 500, 1000, white),
        renderhelp::Eff("Their Dimmer", 0, "On", 2000, 3000, white),
    };
    if (setup.ownRow) {
        other.effects.push_back(renderhelp::Eff("Their Shutter", 0, "On", 0, 4000, white));
    }
    auto user = Spec(HeadRow("Mine ", 2));
    AddHeadRow(user, "My Dimmer", "Mine ", 2, 5, "Single Color White");
    AddHeadRow(user, "My Shutter", "Mine ", 2, 6, "Single Color White");
    Import f(other, user);
    REQUIRE(f.scan.CanConvert());
    const Conversion c = Convert(f.scan, f.scan.suggested);
    auto times = [&](const std::string& model) {
        std::vector<std::pair<int, int>> result;
        for (const Row& row : c.rows) {
            for (const auto& layer : row.layers) {
                for (const NewEffect& e : layer) {
                    if (row.model == model) {
                        result.emplace_back(e.startMS, e.endMS);
                    }
                }
            }
        }
        return result;
    };
    const std::vector<std::pair<int, int>> lit{ { 500, 1000 }, { 2000, 3000 } };
    const std::vector<std::pair<int, int>> song{ { 0, 4000 } };
    INFO("shutter set to channel " << setup.shutterChannel << ", a row of its own: " << setup.ownRow << ", called strobe: " << setup.strobe);
    CHECK(times("My Dimmer") == lit);
    CHECK(times("My Shutter") == (setup.follows ? song : lit));
    CHECK(c.lightRows.count("Their Shutter") == (setup.follows ? 1 : 0));
}

TEST_CASE("Moving head import: effects on single nodes go to the heads that follow them", "[mhimport]") {
    auto other = AxisRowSpec();
    AddHeadRow(other, "Their Dimmer", "Theirs ", 2, 5, "Single Color Intensity");
    other.effects = { DmxMove("Their Pan", 0, 0, 4000, Channels(100, 150)), DmxMove("Their Tilt", 0, 0, 4000, Channels(90, 160)) };
    auto user = Spec(HeadRow("Mine ", 3));
    AddHeadRow(user, "My Dimmer", "Mine ", 3, 5, "Single Color Intensity");
    Import f(other, user);
    auto* theirs = dynamic_cast<ModelElement*>(f.source.elements->GetElement("Their Dimmer"));
    REQUIRE(theirs != nullptr);
    StrandElement* strand = theirs->GetStrand(0, true);
    strand->GetNodeLayer(0, true)->AddEffect(0, "On", "", renderhelp::Pal("#FFFFFF"), 0, 500, 0, false);
    strand->GetNodeLayer(1, true)->AddEffect(0, "On", "", renderhelp::Pal("#FFFFFF"), 1000, 1500, 0, false);
    f.scan = Scan(*f.source.elements, *f.source.pkg, *f.mine.ctx);
    REQUIRE(f.scan.sourceHeads.size() == 2);
    const std::vector<int> mapping{ 1, 0, 1 };
    const Conversion c = Convert(f.scan, mapping);
    CHECK(Apply(c, *f.mine.ctx, false, false).skipped == 0);
    auto* mine = dynamic_cast<ModelElement*>(f.mine.ctx->GetSequenceElements().GetElement("My Dimmer"));
    REQUIRE(mine != nullptr);
    for (int n = 0; n < 3; ++n) {
        INFO("node " << n);
        EffectLayer* layer = mine->GetStrand(0)->GetNodeLayer(n);
        REQUIRE(layer->GetEffectCount() == 1);
        CHECK(layer->GetEffect(0)->GetStartTimeMS() == (mapping[n] == 1 ? 1000 : 0));
    }
    CHECK(Apply(c, *f.mine.ctx, true, false).skipped == 0); // erased first, nodes included
}

TEST_CASE("Moving head import: a color in a head's own effect goes to the color row, or into the move", "[mhimport]") {
    auto withWheel = [](renderhelp::ShowSpec spec, const std::vector<std::pair<std::string, int>>& slots) {
        std::string wheel = "DmxColorWheelChannel=\"7\"";
        for (size_t i = 0; i < slots.size(); ++i) {
            wheel += " DmxColorWheelColor" + std::to_string(i) + "=\"" + slots[i].first + "\" DmxColorWheelDMX" + std::to_string(i) + "=\"" + std::to_string(slots[i].second) + "\"";
        }
        Replace(spec.models, "DmxColorWheelChannel=\"7\"", wheel);
        return spec;
    };
    const std::vector<std::pair<std::string, int>> theirWheel{ { "#FFFFFF", 0 }, { "#FF0000", 10 }, { "#0000FF", 20 } };
    const std::vector<std::pair<std::string, int>> myWheel{ { "#0000FF", 40 }, { "#FFFFFF", 80 }, { "#FF0000", 120 } };
    auto other = withWheel(Spec(HeadRow("Theirs ", 1)), theirWheel);
    auto color = [](std::map<int, int> channels) {
        std::string s;
        for (const auto& [c, v] : channels) {
            s += (s.empty() ? "" : ",") + ("E_SLIDER_DMX" + std::to_string(c)) + "=" + std::to_string(v);
        }
        return s;
    };
    other.effects = {
        renderhelp::Eff("Theirs 1", 0, "DMX", 0, 1000, "", color({ { 1, 100 }, { 3, 90 }, { 5, 200 }, { 6, 255 }, { 7, 10 } })),
        renderhelp::Eff("Theirs 1", 0, "DMX", 1000, 2000, "", color({ { 1, 120 }, { 3, 90 }, { 5, 200 }, { 6, 255 }, { 7, 10 } })),
        renderhelp::Eff("Theirs 1", 0, "DMX", 2000, 3000, "", color({ { 1, 130 }, { 3, 90 }, { 5, 200 }, { 6, 255 }, { 7, 20 } })),
        renderhelp::Eff("Theirs 1", 0, "DMX", 3000, 4000, "", color({ { 1, 140 }, { 3, 90 }, { 5, 100 }, { 6, 255 } })),
    };
    const bool row = GENERATE(true, false);
    auto user = withWheel(Spec(HeadRow("Mine ", 1)), myWheel);
    if (row) {
        AddHeadRow(user, "My Color", "Mine ", 1, 7, "Single Color Intensity");
    }
    Import f(other, user);
    REQUIRE(f.scan.heads[0].wheel.size() == 3);
    const Conversion c = f.Run();
    CHECK(c.lightTargets.count("My Color") == (row ? 1 : 0));
    if (row) {
        REQUIRE(c.rows.back().model == "My Color");
        CHECK(c.rows.back().layers[0].size() == 2); // the red one runs on through two moves
    }
    for (int frame = 1; frame < 160; frame += 3) {
        INFO((row ? "color row" : "in the move") << ", frame " << frame);
        const int want = frame < 80 ? 120 : frame < 120 ? 40 : 0;
        auto level = [&](int channel) { return (int)Import::Level(f.mine.result, frame, f.scan.heads[0], f.mine.ctx->AllModels, channel); };
        CHECK(level(7) == want);
        CHECK(std::abs(level(5) - (frame < 120 ? 200 : 100)) <= 1);
    }
}

TEST_CASE("Moving head import: light rows need a row to go to", "[mhimport]") {
    auto other = AxisRowSpec();
    AddHeadRow(other, "Their Dimmer", "Theirs ", 2, 5, "Single Color Intensity");
    other.effects = {
        DmxMove("Their Pan", 0, 0, 4000, Channels(100, 150)),
        DmxMove("Their Tilt", 0, 0, 4000, Channels(90, 160)),
        DmxMove("Their Dimmer", 0, 0, 4000, Channels(200, 60)),
    };
    const std::string type = GENERATE(as<std::string>(), "", "Single Color Intensity", "RGB Nodes", "Strobes", "Node Single Color");
    auto user = Spec(HeadRow("Mine ", 2));
    if (!type.empty()) {
        AddHeadRow(user, "My Dimmer", "Mine ", 2, 5, type);
    }
    Import f(other, user);
    const SetupCheck check = CheckSetup(f.scan, f.scan.suggested);
    INFO(type);
    CHECK(check.stops.size() == (type.empty() ? 2 : type == "RGB Nodes" || type == "Strobes" ? 1 : 0));
    CHECK(check.warnings.size() == (type == "Node Single Color" ? 1 : 0));

    // Nothing is needed for light the moves carry themselves.
    auto own = Spec(HeadRow("Theirs ", 2));
    own.effects = { renderhelp::Eff("Theirs 1", 0, "DMX", 0, 1000, "", Dmx(100, 90)), renderhelp::Eff("Theirs 2", 0, "DMX", 0, 1000, "", Dmx(120, 80)) };
    Import g(own, user);
    CHECK(CheckSetup(g.scan, g.scan.suggested).stops.empty());
}

TEST_CASE("Moving head import: a color row gives each head its own wheel's value", "[mhimport]") {
    auto withWheel = [](renderhelp::ShowSpec spec, const std::string& slots) {
        Replace(spec.models, "DmxColorWheelChannel=\"7\"", "DmxColorWheelChannel=\"7\" " + slots);
        return spec;
    };
    auto other = withWheel(AxisRowSpec(), "DmxColorWheelColor0=\"#FF0000\" DmxColorWheelDMX0=\"0\" DmxColorWheelColor1=\"#0000FF\" DmxColorWheelDMX1=\"55\"");
    AddHeadRow(other, "Their Color", "Theirs ", 2, 7, "Single Color Intensity");
    other.effects = {
        DmxMove("Their Pan", 0, 0, 4000, Channels(100, 150)),
        DmxMove("Their Tilt", 0, 0, 4000, Channels(90, 160)),
        DmxMove("Their Color", 0, 0, 2000, Channels(55, 20)),
        DmxMove("Their Color", 0, 2000, 4000, Channels(200, 20) + ",E_CHECKBOX_INVDMX1=1"),
    };
    auto user = withWheel(Spec(HeadRow("Mine ", 2)), "DmxColorWheelColor0=\"#0000FF\" DmxColorWheelDMX0=\"30\" DmxColorWheelColor1=\"#FF0000\" DmxColorWheelDMX1=\"60\"");
    AddHeadRow(user, "My Color", "Mine ", 2, 7, "Single Color Intensity");
    Import f(other, user);
    f.Run();
    for (int frame = 1; frame < 160; frame += 7) {
        INFO("frame " << frame);
        CHECK(Import::Level(f.mine.result, frame, f.scan.heads[0], f.mine.ctx->AllModels, 7) == 30.0); // 255 - 200 is blue too
        CHECK(Import::Level(f.mine.result, frame, f.scan.heads[1], f.mine.ctx->AllModels, 7) == 60.0);
    }
}

TEST_CASE("Moving head import: white is left out where a wheel rests on it", "[mhimport]") {
    auto withWheel = [](renderhelp::ShowSpec spec, const std::string& slots) {
        Replace(spec.models, "DmxColorWheelChannel=\"7\"", "DmxColorWheelChannel=\"7\" " + slots);
        return spec;
    };
    auto slot = [](int i, const std::string& color, int dmx) {
        const std::string n = std::to_string(i);
        return "DmxColorWheelColor" + n + "=\"" + color + "\" DmxColorWheelDMX" + n + "=\"" + std::to_string(dmx) + "\" ";
    };
    auto other = withWheel(AxisRowSpec(), slot(0, "#FFFFFF", 1) + slot(1, "#FF0000", 50));
    AddHeadRow(other, "Their Color", "Theirs ", 2, 7, "Single Color Intensity");
    other.effects = {
        DmxMove("Their Pan", 0, 0, 4000, Channels(100, 150)),
        DmxMove("Their Tilt", 0, 0, 4000, Channels(90, 160)),
        DmxMove("Their Color", 0, 0, 1000, Channels(1, 1)),
        DmxMove("Their Color", 0, 1000, 2000, Channels(50, 1)),
        DmxMove("Their Color", 0, 3000, 4000, Channels(1, 1)), // over a red one
        DmxMove("Their Color", 1, 2500, 4000, Channels(50, 50)),
    };
    const bool rests = GENERATE(true, false); // on white, or on red
    INFO((rests ? "rests on white" : "rests on red"));
    auto user = withWheel(Spec(HeadRow("Mine ", 2)), rests ? slot(0, "#FFFFFF", 3) + slot(1, "#FF0000", 9) : slot(0, "#FF0000", 3) + slot(1, "#FFFFFF", 9));
    AddHeadRow(user, "My Color", "Mine ", 2, 7, "Single Color Intensity");
    const int white = rests ? 3 : 9;
    const int red = rests ? 9 : 3;
    Import f(other, user);
    const Conversion c = f.Run();
    int effects = 0;
    for (const Row& row : c.rows) {
        for (const auto& layer : row.layers) {
            effects += row.model == "My Color" ? (int)layer.size() : 0;
        }
    }
    CHECK(effects == (rests ? 3 : 4));
    auto level = [&](int frame, int head) { return (int)Import::Level(f.mine.result, frame, f.scan.heads[head], f.mine.ctx->AllModels, 7); };
    CHECK(level(20, 0) == (rests ? 0 : white));
    CHECK(level(60, 0) == red);
    CHECK(level(60, 1) == white);
    CHECK(level(110, 0) == red);
    CHECK(level(150, 0) == white);
}

TEST_CASE("Moving head import: a color row with nothing new on it is still erased", "[mhimport]") {
    auto withWheel = [](renderhelp::ShowSpec spec) {
        Replace(spec.models, "DmxColorWheelChannel=\"7\"", "DmxColorWheelChannel=\"7\" DmxColorWheelColor0=\"#FFFFFF\" DmxColorWheelDMX0=\"2\" DmxColorWheelColor1=\"#FF0000\" DmxColorWheelDMX1=\"9\"");
        return spec;
    };
    auto other = withWheel(Spec(HeadRow("Theirs ", 1)));
    other.effects = { renderhelp::Eff("Theirs 1", 0, "DMX", 0, 1000, "", Dmx(100, 90) + ",E_SLIDER_DMX7=2") };
    auto user = withWheel(Spec(HeadRow("Mine ", 1)));
    AddHeadRow(user, "My Color", "Mine ", 1, 7, "Single Color Intensity");
    user.effects = { DmxMove("My Color", 0, 0, 1000, "E_SLIDER_DMX1=9") };
    Import f(other, user);
    const Conversion c = Convert(f.scan, f.scan.suggested);
    Element* row = f.mine.ctx->GetSequenceElements().GetElement("My Color");
    REQUIRE(row->GetEffectLayer(0)->GetEffectCount() == 1);
    Apply(c, *f.mine.ctx, true, false);
    CHECK(row->GetEffectLayer(0)->GetEffectCount() == 0);
}

namespace {

// Red, green and blue on 5, 7 and 8, or on 8, 9 and 10 with a dimmer on 5.
renderhelp::ShowSpec MixingHeads(const std::string& prefix, bool dimmer) {
    HeadSpec like;
    like.channels = dimmer ? 10 : 8;
    like.names = dimmer ? "Pan,Pan Fine,Tilt,Tilt Fine,Dimmer,Shutter,Spare,Red,Green,Blue" : "Pan,Pan Fine,Tilt,Tilt Fine,Red,Shutter,Green,Blue";
    auto spec = Spec(HeadRow(prefix, 2, like));
    Replace(spec.models, "DmxColorType=\"1\" DmxColorWheelChannel=\"7\" MhDimmerChannel=\"5\" DmxDimmerChannel=\"5\"",
            dimmer ? "DmxColorType=\"0\" DmxRedChannel=\"8\" DmxGreenChannel=\"9\" DmxBlueChannel=\"10\" MhDimmerChannel=\"5\" DmxDimmerChannel=\"5\""
                   : "DmxColorType=\"0\" DmxRedChannel=\"5\" DmxGreenChannel=\"7\" DmxBlueChannel=\"8\"");
    return spec;
}

renderhelp::ShowSpec WheelSource() {
    auto other = AxisRowSpec();
    Replace(other.models, "DmxColorWheelChannel=\"7\"",
            "DmxColorWheelChannel=\"7\" DmxColorWheelColor0=\"#FF0000\" DmxColorWheelDMX0=\"20\" DmxColorWheelColor1=\"#0000FF\" DmxColorWheelDMX1=\"60\"");
    AddHeadRow(other, "Their Dimmer", "Theirs ", 2, 5, "Single Color Intensity");
    AddHeadRow(other, "Their Color", "Theirs ", 2, 7, "Single Color Intensity");
    other.effects = {
        DmxMove("Their Pan", 0, 0, 4000, Channels(100, 150)),
        DmxMove("Their Tilt", 0, 0, 4000, Channels(90, 160)),
        DmxMove("Theirs 1", 0, 0, 4000, "E_SLIDER_DMX6=255"),
        DmxMove("Theirs 2", 0, 0, 4000, "E_SLIDER_DMX6=255"),
        DmxMove("Their Dimmer", 0, 0, 1000, Channels(200, 60)),
        renderhelp::Eff("Their Dimmer", 0, "On", 1500, 3000, renderhelp::Pal("#FFFFFF"), "E_TEXTCTRL_Eff_On_Start=0,E_TEXTCTRL_Eff_On_End=100"),
        renderhelp::Eff("Their Dimmer", 0, "On", 3000, 4000, renderhelp::Pal("#FFFFFF"), "E_TEXTCTRL_Eff_On_Start=100,E_TEXTCTRL_Eff_On_End=0,E_TEXTCTRL_On_Cycles=4"),
        DmxMove("Their Color", 0, 0, 2000, Channels(20, 60)),
        DmxMove("Their Color", 0, 2000, 4000, Channels(60, 20)),
    };
    return other;
}

}

TEST_CASE("Moving head import: a head that mixes its color and has no dimmer is lit through its color", "[mhimport]") {
    Import f(WheelSource(), MixingHeads("Mine ", false));
    REQUIRE(f.scan.CanConvert());
    REQUIRE(f.scan.heads[0].MixesColor());
    REQUIRE(f.scan.heads[0].dimmer == 0);
    const Conversion c = f.Run();
    for (int frame = 0; frame < 160; ++frame) {
        for (size_t head = 0; head < 2; ++head) {
            INFO("frame " << frame << " head " << head);
            const double light = Import::Level(f.theirs.result, frame, f.scan.sourceHeads[head], f.theirs.ctx->AllModels, 5);
            const bool red = (frame < 80) == (head == 0);
            auto level = [&](int channel) { return Import::Level(f.mine.result, frame, f.scan.heads[head], f.mine.ctx->AllModels, channel); };
            CHECK(std::abs(level(5) - (red ? light : 0.0)) <= 3.0);
            CHECK(level(7) == 0.0);
            CHECK(std::abs(level(8) - (red ? 0.0 : light)) <= 3.0);
            CHECK(f.Apart(frame, head) < 1.0);
        }
    }
    CHECK(c.rows[0].layers[0].size() <= 12);
}

TEST_CASE("Moving head import: a head with a dimmer that mixes its color gets the color at full", "[mhimport]") {
    auto user = MixingHeads("Mine ", true);
    AddHeadRow(user, "My Dimmer", "Mine ", 2, 5, "Single Color Intensity");
    Import f(WheelSource(), user);
    REQUIRE(f.scan.CanConvert());
    f.Run();
    for (int frame = 0; frame < 120; ++frame) {
        INFO("frame " << frame);
        auto level = [&](int channel) { return Import::Level(f.mine.result, frame, f.scan.heads[0], f.mine.ctx->AllModels, channel); };
        CHECK(std::abs(level(5) - Import::Level(f.theirs.result, frame, f.scan.sourceHeads[0], f.theirs.ctx->AllModels, 5)) <= 2.0);
        if (frame < 40 || frame > 61) {
            CHECK(level(8) == (frame < 80 ? 255.0 : 0.0));
            CHECK(level(10) == (frame < 80 ? 0.0 : 255.0));
        }
    }
}

TEST_CASE("Moving head import: heads that mix their color are followed by other kinds of head", "[mhimport]") {
    auto other = MixingHeads("Theirs ", false);
    auto rgb = [](int r, int g, int b) { return "E_SLIDER_DMX1=100,E_SLIDER_DMX3=90,E_SLIDER_DMX6=255,E_SLIDER_DMX5=" + std::to_string(r) + ",E_SLIDER_DMX7=" + std::to_string(g) + ",E_SLIDER_DMX8=" + std::to_string(b); };
    other.effects = {
        DmxMove("Theirs 1", 0, 0, 2000, rgb(200, 0, 0)),
        DmxMove("Theirs 1", 0, 2000, 3000, rgb(0, 0, 0)),
        DmxMove("Theirs 1", 0, 3000, 4000, rgb(0, 0, 100)),
        DmxMove("Theirs 2", 0, 0, 2000, rgb(0, 120, 60)),
        DmxMove("Theirs 2", 0, 2000, 4000, rgb(90, 0, 90)),
    };
    SECTION("a color wheel") {
        auto user = Spec(HeadRow("Mine ", 2));
        Replace(user.models, "DmxColorWheelChannel=\"7\"",
                "DmxColorWheelChannel=\"7\" DmxColorWheelColor0=\"#0000FF\" DmxColorWheelDMX0=\"30\" DmxColorWheelColor1=\"#FF0000\" DmxColorWheelDMX1=\"60\"");
        AddHeadRow(user, "My Color", "Mine ", 2, 7, "Single Color Intensity");
        Import f(other, user);
        REQUIRE(f.scan.CanConvert());
        f.Run();
        auto level = [&](int frame, int channel) { return Import::Level(f.mine.result, frame, f.scan.heads[0], f.mine.ctx->AllModels, channel); };
        CHECK(std::abs(level(20, 5) - 200.0) <= 1.0);
        CHECK(level(20, 7) == 60.0);
        CHECK(level(100, 5) == 0.0);
        CHECK(level(100, 7) == 30.0); // already the next color
        CHECK(std::abs(level(140, 5) - 100.0) <= 1.0);
        CHECK(level(140, 7) == 30.0);
    }
    SECTION("the same kind") {
        Import f(other, MixingHeads("Mine ", false));
        REQUIRE(f.scan.CanConvert());
        REQUIRE(f.scan.sourceHeads.size() == 2);
        f.Run();
        for (int frame : { 5, 60, 100, 140 }) {
            for (size_t head = 0; head < 2; ++head) {
                for (int channel : { 5, 7, 8 }) {
                    INFO("frame " << frame << " head " << head << " channel " << channel);
                    CHECK(std::abs(Import::Level(f.mine.result, frame, f.scan.heads[head], f.mine.ctx->AllModels, channel) -
                                   Import::Level(f.theirs.result, frame, f.scan.sourceHeads[head], f.theirs.ctx->AllModels, channel)) <= 1.0);
                }
            }
        }
    }
}

namespace {

std::string GroupXml(const std::string& name, const std::string& prefix, int heads) {
    std::string members;
    for (int i = 1; i <= heads; ++i) {
        members += (i > 1 ? "," : "") + prefix + std::to_string(i);
    }
    return "<modelGroup name=\"" + name + "\" models=\"" + members + "\" layout=\"minimalGrid\" GridSize=\"400\"/>\n";
}

// The user's heads with a group of them, which comes last in the sequence.
renderhelp::ShowSpec Grouped(const renderhelp::ShowSpec& heads, int count) {
    auto user = heads;
    user.groups = GroupXml("My Heads", "Mine ", count);
    user.modelElements.push_back("My Heads");
    user.modelBlending = false;
    return user;
}

bool Noted(const Conversion& c, const std::string& text) {
    return std::any_of(c.notes.begin(), c.notes.end(), [&](const std::string& n) { return n.find(text) != std::string::npos; });
}

size_t CountEffects(const Row& row) {
    size_t n = 0;
    for (const auto& layer : row.layers) {
        n += layer.size();
    }
    return n;
}

// Every head at one time.
void MoveAll(renderhelp::ShowSpec& spec, int start, int end, const std::vector<std::string>& settings) {
    for (size_t i = 0; i < settings.size(); ++i) {
        spec.effects.push_back(DmxMove("Theirs " + std::to_string(i + 1), 0, start, end, settings[i]));
    }
}

}

TEST_CASE("Moving head import: one channel for red, green and blue is the dimmer", "[mhimport]") {
    HeadSpec like;
    like.names = "Pan,Pan Fine,Tilt,Tilt Fine,Lamp,Shutter,Color,Spare";
    SECTION("with a shutter of its own") {}
    SECTION("which is the shutter as well") { like.shutterChannel = 5; }
    auto other = Spec(HeadRow("Theirs ", 2, like));
    Replace(other.models, "DmxColorType=\"1\" DmxColorWheelChannel=\"7\" MhDimmerChannel=\"5\" DmxDimmerChannel=\"5\"",
            "DmxColorType=\"0\" DmxRedChannel=\"5\" DmxGreenChannel=\"5\" DmxBlueChannel=\"5\"");
    AddHeadRow(other, "Their Lamps", "Theirs ", 2, 5, "Single Color Intensity");
    other.effects = {
        DmxMove("Theirs 1", 0, 0, 4000, Dmx(100, 90, 0)),
        DmxMove("Theirs 2", 0, 0, 4000, Dmx(150, 120, 0)),
        DmxMove("Their Lamps", 0, 0, 1000, Channels(200, 60)),
        renderhelp::Eff("Their Lamps", 0, "On", 2000, 4000, renderhelp::Pal("#FFFFFF"), "E_TEXTCTRL_Eff_On_Start=100,E_TEXTCTRL_Eff_On_End=0"),
    };
    auto user = Spec(HeadRow("Mine ", 2));
    AddHeadRow(user, "My Dimmer", "Mine ", 2, 5, "Single Color Intensity");
    Import f(other, user);
    REQUIRE(f.scan.CanConvert());
    REQUIRE(f.scan.sourceHeads.size() == 2);
    CHECK(f.scan.sourceHeads[0].dimmer == 5);
    const Conversion c = f.Run();
    CHECK(c.lightTargets.count("My Dimmer") == 1);
    for (int frame = 0; frame < 160; ++frame) {
        for (size_t head = 0; head < 2; ++head) {
            INFO("frame " << frame << " head " << head);
            CHECK(std::abs(Import::Level(f.mine.result, frame, f.scan.heads[head], f.mine.ctx->AllModels, 5) -
                           Import::Level(f.theirs.result, frame, f.scan.sourceHeads[head], f.theirs.ctx->AllModels, 5)) <= 1.0);
        }
    }
}

TEST_CASE("Moving head import: the color of Moving Head effects over a DMX effect with the light", "[mhimport]") {
    auto other = MixingHeads("Theirs ", true);
    auto colored = [](int fixture, const std::string& color) {
        return "B_CHOICE_BufferStyle=Per Model Default,E_TEXTCTRL_MH" + std::to_string(fixture) + "_Settings=Pan: 20.0;Tilt: 30.0;PanOffset: 0.0;TiltOffset: 0.0;Groupings: 1.0;Cycles: 1.0;Heads: " +
               std::to_string(fixture) + ";Color: " + color;
    };
    const std::string red = "0.000000&comma;1.000000&comma;1.000000";
    const std::string blue = "0.666667&comma;1.000000&comma;1.000000";
    for (int i = 1; i <= 2; ++i) {
        const std::string name = "Theirs " + std::to_string(i);
        other.effects.push_back(renderhelp::Eff(name, 0, "Moving Head", 0, 1000, renderhelp::Pal("#FFFFFF"), colored(i, red)));
        other.effects.push_back(renderhelp::Eff(name, 0, "Moving Head", 1000, 2000, renderhelp::Pal("#FFFFFF"), colored(i, red + "&comma;" + blue)));
        other.effects.push_back(renderhelp::Eff(name, 0, "Moving Head", 3000, 4000, renderhelp::Pal("#FFFFFF"), colored(i, blue)));
        other.effects.push_back(DmxMove(name, 1, 0, 4000, Dmx(100, 90, 200)));
    }
    auto source = [](const Import& f, int frame, int channel) { return Import::Level(f.theirs.result, frame, f.scan.sourceHeads[0], f.theirs.ctx->AllModels, channel); };
    auto level = [](const Import& f, int frame, int channel) { return Import::Level(f.mine.result, frame, f.scan.heads[0], f.mine.ctx->AllModels, channel); };
    SECTION("heads that mix their color") {
        Import f(other, MixingHeads("Mine ", true));
        REQUIRE(f.scan.CanConvert());
        REQUIRE(source(f, 20, 5) == 200.0);
        REQUIRE(source(f, 20, 8) == 255.0);
        f.Run();
        for (int frame : { 5, 20, 45, 125, 150 }) {
            for (int channel : { 8, 9, 10 }) {
                INFO("frame " << frame << " channel " << channel);
                // The color is kept at full and the dimmer makes up for it, so only the two together compare.
                CHECK(std::abs(level(f, frame, channel) * level(f, frame, 5) - source(f, frame, channel) * source(f, frame, 5)) / 255.0 <= 4.0);
            }
        }
        CHECK(level(f, 100, 5) == 0.0); // no color, so no light
    }
    SECTION("heads with a color wheel") {
        auto user = Spec(HeadRow("Mine ", 2));
        Replace(user.models, "DmxColorWheelChannel=\"7\"",
                "DmxColorWheelChannel=\"7\" DmxColorWheelColor0=\"#0000FF\" DmxColorWheelDMX0=\"30\" DmxColorWheelColor1=\"#FF0000\" DmxColorWheelDMX1=\"60\"");
        AddHeadRow(user, "My Color", "Mine ", 2, 7, "Single Color Intensity");
        Import f(other, user);
        REQUIRE(f.scan.CanConvert());
        f.Run();
        CHECK(std::abs(level(f, 20, 5) - 200.0) <= 1.0);
        CHECK(level(f, 20, 7) == 60.0);
        CHECK(std::abs(level(f, 140, 5) - 200.0) <= 1.0);
        CHECK(level(f, 140, 7) == 30.0);
    }
}

TEST_CASE("Moving head import: all heads share one row and the light rows stay on top", "[mhimport]") {
    auto other = Spec(HeadRow("Theirs ", 4));
    AddHeadRow(other, "Their Dimmer", "Theirs ", 4, 5, "Single Color White");
    MoveAll(other, 0, 2000, { Dmx(100, 90), Dmx(100, 90), Dmx(100, 90), Dmx(100, 90) });
    MoveAll(other, 2000, 4000, { Dmx(90, 80), Dmx(130, 100), Dmx(120, 90), Dmx(105, 60) });
    other.effects.push_back(renderhelp::Eff("Their Dimmer", 0, "On", 0, 4000, renderhelp::Pal("#FFFFFF")));
    auto user = Spec(HeadRow("Mine ", 4));
    AddHeadRow(user, "My Dimmer", "Mine ", 4, 5, "Single Color White");
    Import f(other, Grouped(user, 4));
    REQUIRE(f.scan.CanConvert());
    const Conversion c = Convert(f.scan, f.scan.suggested);
    CHECK(c.group == "My Heads");
    REQUIRE(c.rows.size() == 2);
    CHECK(c.rows[0].model == "My Heads");
    REQUIRE(c.rows[0].layers.size() == 1);
    CHECK(c.rows[0].layers[0].size() == 2);
    CHECK(c.rows[0].layers[0][0].settings.find("Heads: 1") != std::string::npos);
    CHECK(c.rows[0].layers[0][0].settings.find("Heads: 2") == std::string::npos);
    CHECK(IsCovered(c, "Theirs 1", "My Heads", *f.mine.ctx));
    CHECK(IsCovered(c, "Theirs 1", "Mine 1", *f.mine.ctx));
    CHECK_FALSE(IsCovered(c, "Theirs 1", "My Dimmer", *f.mine.ctx));
    CHECK(NeedsNoMapping(c, "", "My Heads", *f.mine.ctx));

    const Applied applied = Apply(c, *f.mine.ctx, false, false);
    CHECK(applied.moved == std::vector<std::string>{ "My Heads" });
    SequenceElements& elements = f.mine.ctx->GetSequenceElements();
    CHECK(elements.GetElementIndex("My Heads") < elements.GetElementIndex("My Dimmer"));
    CHECK(Apply(c, *f.mine.ctx, true, false).moved.empty());
    REQUIRE(f.mine.ctx->RenderAndWait(60000));
    f.mine.Capture();
    for (int frame = 0; frame < 160; frame += 7) {
        for (size_t h = 0; h < 4; ++h) {
            INFO("frame " << frame << " head " << h);
            CHECK(f.Apart(frame, h) < 0.3);
            CHECK(Import::Level(f.mine.result, frame, f.scan.heads[h], f.mine.ctx->AllModels, 5) == 255.0);
        }
    }

    const Conversion rows = Convert(f.scan, f.scan.suggested, { .groupRow = false });
    CHECK(rows.group.empty());
    CHECK(rows.rows.size() == 5);
    CHECK_FALSE(Noted(rows, "a row for each head"));
}

TEST_CASE("Moving head import: an even spread becomes a fan", "[mhimport]") {
    auto other = Spec(HeadRow("Theirs ", 4));
    MoveAll(other, 0, 1000, { Dmx(100, 90), Dmx(110, 90), Dmx(120, 90), Dmx(130, 90) });   // over all four
    MoveAll(other, 1000, 2000, { Dmx(100, 90), Dmx(120, 90), Dmx(100, 90), Dmx(120, 90) }); // over each pair
    MoveAll(other, 2000, 3000, { Dmx(110, 70), Dmx(110, 80), Dmx(110, 90), Dmx(110, 100) }); // tilt
    MoveAll(other, 3000, 4000, { Dmx(100, 90), Dmx(110, 90), Dmx(125, 90), Dmx(130, 90) });  // uneven
    Import f(other, Grouped(Spec(HeadRow("Mine ", 4)), 4));
    REQUIRE(f.scan.CanConvert());
    const Conversion c = f.Run();
    REQUIRE(c.rows.size() == 1);
    REQUIRE(c.rows[0].layers.size() == 1);
    REQUIRE(c.rows[0].layers[0].size() == 4);
    for (const NewEffect& e : c.rows[0].layers[0]) {
        UNSCOPED_INFO(e.settings);
    }
    auto has = [&](size_t effect, const std::string& text) { return c.rows[0].layers[0][effect].settings.find(text) != std::string::npos; };
    CHECK_FALSE(has(0, "PanOffset: 0.0"));
    CHECK(has(0, "TiltOffset: 0.0;Groupings: 1.0"));
    CHECK_FALSE(has(1, "PanOffset: 0.0"));
    CHECK(has(1, "Groupings: 2.0"));
    CHECK(has(2, "PanOffset: 0.0"));
    CHECK_FALSE(has(2, "TiltOffset: 0.0"));
    CHECK(has(3, "PanOffset: 0.0"));
    CHECK(has(3, "Heads: 3;"));
    for (int frame = 0; frame < 160; frame += 5) {
        for (size_t h = 0; h < 4; ++h) {
            INFO("frame " << frame << " head " << h);
            CHECK(f.Apart(frame, h) < 0.6);
        }
    }
}

TEST_CASE("Moving head import: heads that move at different times still share a layer", "[mhimport]") {
    auto other = Spec(HeadRow("Theirs ", 3));
    for (int i = 0; i < 3; ++i) {
        const std::string head = "Theirs " + std::to_string(i + 1);
        other.effects.push_back(DmxMove(head, 0, 0, 1000 + i * 500, Dmx(100, 90, 255, Curve(1, "Ramp", "P1=100.00|P2=130.00|"))));
        other.effects.push_back(DmxMove(head, 0, 1000 + i * 500, 4000, Dmx(130, 0, 255, Curve(3, "Sine", "P2=60.00|P3=20.00|P4=100.00|"))));
    }
    // Not in the order they stand in.
    auto heads = HeadRow("Mine ", 3);
    heads[0].fixture = 5;
    heads[1].fixture = 2;
    heads[2].fixture = 8;
    Import f(other, Grouped(Spec(heads), 3));
    REQUIRE(f.scan.CanConvert());
    const Conversion c = f.Run();
    CHECK(c.group == "My Heads");
    REQUIRE(c.rows.size() == 1);
    CHECK(c.rows[0].layers.size() == 1);
    for (int frame = 0; frame < 160; ++frame) {
        for (size_t h = 0; h < 3; ++h) {
            INFO("frame " << frame << " head " << h);
            CHECK(f.Apart(frame, h) < 3.0); // a step of the other show's 8 bit pan is 2.1 degrees
        }
    }
}

TEST_CASE("Moving head import: a position held under the moves needs no layer of its own", "[mhimport]") {
    const bool group = GENERATE(true, false);
    const bool fades = GENERATE(true, false);
    auto other = Spec(HeadRow("Theirs ", 3));
    const std::string fade = fades ? "T_TEXTCTRL_Fadein=0.50" : "";
    other.effects = {
        DmxMove("Theirs 1", 0, 500, 1500, Dmx(100, 90, 255, Curve(1, "Ramp", "P1=100.00|P2=130.00|"))),
        DmxMove("Theirs 1", 0, 2500, 3000, Dmx(110, 70)),
        DmxMove("Theirs 1", 1, 0, 4000, Dmx(90, 100, 40)),
        DmxMove("Theirs 2", 0, 1000, 2000, Dmx(120, 60, 200, fade)),
        DmxMove("Theirs 2", 1, 0, 4000, Dmx(140, 100, 60)),
        DmxMove("Theirs 3", 0, 0, 4000, Dmx(125, 80, 255, Curve(3, "Ramp", "P1=80.00|P2=100.00|"))),
    };
    auto user = Spec(HeadRow("Mine ", 3));
    Import f(other, group ? Grouped(user, 3) : user);
    REQUIRE(f.scan.CanConvert());
    const Conversion c = f.Run();
    for (const Row& row : c.rows) {
        INFO(row.model << (fades ? " with a fade" : ""));
        CHECK(row.layers.size() == 1);
    }
    for (int frame = 0; frame < 160; ++frame) {
        for (size_t h = 0; h < 3; ++h) {
            INFO("frame " << frame << " head " << h << " group " << group << " fades " << fades);
            CHECK(f.Apart(frame, h) < 3.0);
            const double want = Import::Level(f.theirs.result, frame, f.scan.sourceHeads[f.scan.suggested[h]], f.theirs.ctx->AllModels, 5);
            CHECK(std::abs(Import::Level(f.mine.result, frame, f.scan.heads[h], f.mine.ctx->AllModels, 5) - want) <= 1.0);
        }
    }
}

TEST_CASE("Moving head import: heads get in place in the dark and face the front at the end", "[mhimport]") {
    const bool group = GENERATE(true, false);
    auto other = Spec(HeadRow("Theirs ", 2));
    other.effects = {
        DmxMove("Theirs 1", 0, 1000, 1500, Dmx(100, 90)),
        DmxMove("Theirs 1", 0, 1500, 2000, Dmx(105, 90)),
        DmxMove("Theirs 2", 0, 500, 1500, Dmx(140, 60)),
        DmxMove("Theirs 2", 0, 2000, 2500, Dmx(0, 80, 255, Curve(1, "Ramp", "P1=100.00|P2=120.00|"))),
    };
    Import f(other, Grouped(Spec(HeadRow("Mine ", 2)), 2));
    REQUIRE(f.scan.CanConvert());
    const Conversion none = Convert(f.scan, f.scan.suggested, { .groupRow = group, .waits = false });
    int first = 4000;
    int last = 0;
    for (const Row& row : none.rows) {
        for (const NewEffect& e : row.layers[0]) {
            first = std::min(first, e.startMS);
            last = std::max(last, e.endMS);
        }
    }
    CHECK(first == 500);
    CHECK(last == 2500);

    const Conversion c = Convert(f.scan, f.scan.suggested, { .groupRow = group });
    CHECK(c.moves == 4);
    Apply(c, *f.mine.ctx, false, false);
    REQUIRE(f.mine.ctx->RenderAndWait(60000));
    f.mine.Capture();
    auto beam = [&](int ms, size_t head) { return Import::Beam(f.mine.result, ms / 25, f.scan.heads[head], f.mine.ctx->AllModels); };
    auto lit = [&](int ms, size_t head) { return Import::Level(f.mine.result, ms / 25, f.scan.heads[head], f.mine.ctx->AllModels, 5); };
    CHECK(Between(beam(0, 0), beam(1100, 0)) < 0.1);
    CHECK(Between(beam(0, 1), beam(600, 1)) < 0.1);
    CHECK(Between(beam(1600, 1), beam(2000, 1)) < 0.1);
    CHECK(Between(beam(1000, 0), beam(3000, 0)) > 10.0);
    CHECK(Between(beam(2600, 0), beam(2600, 1)) < 0.2);
    CHECK(Between(beam(2600, 0), beam(3900, 0)) < 0.1);
    for (size_t head : { 0, 1 }) {
        CHECK(lit(1200, head) == 255.0);
        CHECK(lit(100, head) == 0.0);
        CHECK(lit(3500, head) == 0.0);
    }
    CHECK(lit(1700, 0) == 255.0);
    CHECK(lit(1700, 1) == 0.0);
}

TEST_CASE("Moving head import: a row for each head when no group will do", "[mhimport]") {
    auto other = Spec(HeadRow("Theirs ", 2));
    MoveAll(other, 0, 2000, { Dmx(100, 90), Dmx(120, 90) });
    MoveAll(other, 2000, 4000, { Dmx(90, 90), Dmx(110, 90) });
    auto heads = HeadRow("Mine ", 2);
    std::string why;
    int members = 2;
    SECTION("no group") {
        members = 0;
        why = "no group of just your moving heads";
    }
    SECTION("a head is missing from it") {
        members = 1;
        why = "'My Heads' doesn't have all of them";
    }
    SECTION("two heads with one fixture number") {
        heads[1].fixture = 1;
        why = "have the same fixture number";
    }
    Import f(other, members > 0 ? Grouped(Spec(heads), members) : Spec(heads));
    REQUIRE(f.scan.CanConvert());
    const Conversion c = f.Run();
    CHECK(c.group.empty());
    CHECK(c.rows.size() == 2);
    CHECK(Noted(c, why));
    CHECK(f.Apart(20, 0) < 0.3);
    CHECK(f.Apart(20, 1) < 0.3);
}

TEST_CASE("Moving head import: the smallest group with all the heads is used", "[mhimport]") {
    auto other = Spec(HeadRow("Theirs ", 2));
    MoveAll(other, 0, 2000, { Dmx(100, 90), Dmx(120, 90) });
    MoveAll(other, 2000, 4000, { Dmx(90, 90), Dmx(110, 90) });
    auto user = Spec(HeadRow("Mine ", 3));
    user.groups = GroupXml("All of them", "Mine ", 3) + GroupXml("Pair", "Mine ", 2);
    Import f(other, user);
    CHECK(Convert(f.scan, { 0, 1, -1 }).group == "Pair");
    CHECK(Convert(f.scan, { 0, 1, 1 }).group == "All of them");
}

TEST_CASE("Moving head import: erasing for a group row clears the heads' own rows too", "[mhimport]") {
    auto other = Spec(HeadRow("Theirs ", 2));
    MoveAll(other, 0, 2000, { Dmx(100, 90), Dmx(120, 90) });
    MoveAll(other, 2000, 4000, { Dmx(90, 90), Dmx(110, 90) });
    auto user = Grouped(Spec(HeadRow("Mine ", 2)), 2);
    user.effects = { DmxMove("Mine 1", 0, 0, 4000, Dmx(30, 30)) };
    Import f(other, user);
    const Conversion c = Convert(f.scan, f.scan.suggested);
    REQUIRE(c.group == "My Heads");
    EffectLayer* own = f.mine.ctx->GetSequenceElements().GetElement("Mine 1")->GetEffectLayer(0);
    Apply(c, *f.mine.ctx, false, false);
    CHECK(own->GetEffectCount() == 1);
    Apply(c, *f.mine.ctx, true, false);
    CHECK(own->GetEffectCount() == 0);
}

TEST_CASE("Moving head import: heads that mix their color share the group row", "[mhimport]") {
    Import f(WheelSource(), Grouped(MixingHeads("Mine ", false), 2));
    REQUIRE(f.scan.CanConvert());
    const Conversion c = f.Run();
    CHECK(c.group == "My Heads");
    CHECK(c.rows.size() == 1);
    CHECK(CountEffects(c.rows[0]) > 0);
    for (int frame = 0; frame < 160; ++frame) {
        for (size_t head = 0; head < 2; ++head) {
            INFO("frame " << frame << " head " << head);
            const double light = Import::Level(f.theirs.result, frame, f.scan.sourceHeads[head], f.theirs.ctx->AllModels, 5);
            const bool red = (frame < 80) == (head == 0);
            auto level = [&](int channel) { return Import::Level(f.mine.result, frame, f.scan.heads[head], f.mine.ctx->AllModels, channel); };
            CHECK(std::abs(level(5) - (red ? light : 0.0)) <= 3.0);
            CHECK(std::abs(level(8) - (red ? 0.0 : light)) <= 3.0);
            CHECK(f.Apart(frame, head) < 1.0);
        }
    }
}

TEST_CASE("Moving head import: Moving Head effects among the other show's moves are aimed as well", "[mhimport]") {
    auto other = Spec(HeadRow("Theirs ", 2));
    other.groups = GroupXml("Their Heads", "Theirs ", 2);
    other.modelElements.push_back("Their Heads");
    other.modelBlending = false;
    MoveAll(other, 0, 4000, { Dmx(100, 90), Dmx(120, 90) });
    auto move = [](const std::string& commands) {
        std::string settings;
        for (int i = 1; i <= 2; ++i) {
            settings += (i > 1 ? "," : "B_CHOICE_BufferStyle=Per Model Default,") + std::string("E_TEXTCTRL_MH") + std::to_string(i) + "_Settings=" + commands + ";Groupings: 1.0;Heads: 1&comma;2";
        }
        return settings;
    };
    const std::string ramp = "Active=TRUE|Id=ID_VALUECURVE_MHPan|Type=Ramp|Min=-1800.00|Max=1800.00|P1=100.00|P2=600.00|RV=TRUE|";
    other.effects.push_back(renderhelp::Eff("Their Heads", 0, "Moving Head", 500, 1500, renderhelp::Pal("#FFFFFF"), move("Pan: 20.0;Tilt: 30.0;PanOffset: 15.0;TiltOffset: 0.0;Cycles: 1.0")));
    other.effects.push_back(renderhelp::Eff("Their Heads", 0, "Moving Head", 1500, 2500, renderhelp::Pal("#FFFFFF"), move("Pan VC: " + ramp + ";Tilt: 40.0;PanOffset: 0.0;TiltOffset: 10.0;Cycles: 2.0")));
    other.effects.push_back(renderhelp::Eff("Their Heads", 0, "Moving Head", 2500, 3000, renderhelp::Pal("#FFFFFF"), move("Pan: 0.0;Tilt VC: Active=TRUE|Id=ID_VALUECURVE_MHTilt|Type=Music|Min=-1800.00|Max=1800.00|RV=TRUE|;Cycles: 1.0")));
    HeadSpec mine;
    mine.panReverse = true;
    mine.panZero = 45;
    mine.panHome = 315;
    Import f(other, Grouped(Spec(HeadRow("Mine ", 2, mine)), 2));
    REQUIRE(f.scan.CanConvert());
    const Conversion c = f.Run();
    CHECK(c.sourceRows.count("Their Heads") == 1);
    CHECK(c.rows[0].layers.size() == 2); // the light is only set underneath
    CHECK(Noted(c, "can't be read"));
    for (int frame = 0; frame < 160; ++frame) {
        for (size_t head = 0; head < 2; ++head) {
            INFO("frame " << frame << " head " << head);
            if (frame < 100 || frame >= 120) {
                CHECK(f.Apart(frame, head) < 1.0);
            }
            CHECK(Import::Level(f.mine.result, frame, f.scan.heads[head], f.mine.ctx->AllModels, 5) == 255.0);
        }
    }
}

TEST_CASE("Moving head import: a layout can be chosen for a sequence that came without one", "[mhimport]") {
    auto other = Spec(HeadRow("Theirs ", 1));
    other.effects = { DmxMove("Theirs 1", 0, 0, 1000, Dmx(100, 100)), DmxMove("Theirs 1", 0, 1000, 2000, Dmx(110, 100)) };
    Import f(other, Spec(HeadRow("Mine ", 1)));
    REQUIRE(f.scan.CanConvert());
    pugi::xml_document layout;
    REQUIRE(layout.load_string(("<xrgb><models>" + other.models + "</models></xrgb>").c_str()));

    SequencePackage bare(f.theirs.xsqPath, "", "", nullptr);
    REQUIRE_FALSE(bare.HasRGBEffects());
    const ScanResult none = Scan(*f.source.elements, bare, *f.mine.ctx);
    CHECK_FALSE(none.CanConvert());
    CHECK(none.needsLayout);
    const ScanResult chosen = Scan(*f.source.elements, layout.document_element(), *f.mine.ctx);
    CHECK(chosen.CanConvert());
    CHECK(chosen.moves == f.scan.moves);
    TempDir dir;
    CHECK(ScanWithLayoutFile(*f.source.elements, dir.Write("layout.xml", "<xrgb><models>" + other.models + "</models></xrgb>"), *f.mine.ctx).moves == f.scan.moves);
    const ScanResult wrong = ScanWithLayoutFile(*f.source.elements, dir.Write("other.xml", "<show/>"), *f.mine.ctx);
    CHECK_FALSE(wrong.CanConvert());
    CHECK(wrong.needsLayout);

    renderhelp::ShowSpec noHeads;
    Import g(other, noHeads);
    CHECK_FALSE(Scan(*g.source.elements, bare, *g.mine.ctx).needsLayout); // nothing to convert to
}

TEST_CASE("Moving head import: moves that are too wide are counted in one note", "[mhimport]") {
    auto other = Spec(HeadRow("Theirs ", 1));
    for (int i = 0; i < 4; ++i) {
        other.effects.push_back(DmxMove("Theirs 1", 0, i * 1000, i * 1000 + 1000, Dmx(0, 100, 255, Curve(1, "Ramp", i % 2 ? "P1=0.00|P2=255.00|" : "P1=255.00|P2=0.00|"))));
    }
    Import f(other, Spec(HeadRow("Mine ", 1)));
    const Conversion c = Convert(f.scan, f.scan.suggested);
    REQUIRE(c.notes.size() == 1);
    CHECK(c.notes[0].find("Mine 1: 4 moves are up to ") == 0);
    CHECK(c.notes[0].find("The first is at 0:00.00.") != std::string::npos);
}

namespace {

// Two heads with a dimmer row, and a user with four heads, a group and a dimmer row.
renderhelp::ShowSpec TwoHeadsAndDimmer() {
    auto other = Spec(HeadRow("Theirs ", 2));
    AddHeadRow(other, "Their Dimmer", "Theirs ", 2, 5, "Single Color White");
    MoveAll(other, 0, 2000, { Dmx(100, 90), Dmx(120, 90) });
    MoveAll(other, 2000, 4000, { Dmx(90, 80), Dmx(130, 100) });
    other.effects.push_back(renderhelp::Eff("Their Dimmer", 0, "On", 0, 4000, renderhelp::Pal("#FFFFFF")));
    return other;
}

renderhelp::ShowSpec FourHeadsAndDimmer() {
    auto user = Spec(HeadRow("Mine ", 4));
    AddHeadRow(user, "My Dimmer", "Mine ", 4, 5, "Single Color White");
    return Grouped(user, 4);
}

int CountOn(SequenceElements& elements, const std::string& row, const std::string& effect) {
    int n = 0;
    Element* const element = elements.GetElement(row);
    for (size_t l = 0; element != nullptr && l < element->GetEffectLayerCount(); ++l) {
        for (const Effect* e : element->GetEffectLayer((int)l)->GetAllEffects()) {
            n += e->GetEffectName() == effect;
        }
    }
    return n;
}

}

TEST_CASE("Moving head import: a mapped import leaves converted rows to the conversion", "[mhimport][import]") {
    Import f(TwoHeadsAndDimmer(), FourHeadsAndDimmer());
    SequenceElements& elements = f.mine.ctx->GetSequenceElements();
    auto targets = BuildXsqImportTargets(*f.mine.ctx);
    for (auto& t : targets) {
        if (t->_model == "Mine 1" || t->_model == "My Heads") {
            t->Map("Theirs 1", "Model");
        } else if (t->_model == "My Dimmer") {
            t->Map("Their Dimmer", "Model");
        }
    }
    const Conversion c = Convert(f.scan, f.scan.suggested);
    XsqImportOptions options;
    options.eraseExisting = GENERATE(false, true);
    options.movingHeads = &c;
    const Applied applied = ApplyXsqImport(f.source, targets, options, *f.mine.ctx);
    CHECK(applied.added > 0);
    CHECK(CountOn(elements, "My Heads", "Moving Head") == 2);
    CHECK(CountOn(elements, "My Heads", "DMX") == 0);
    CHECK(CountOn(elements, "Mine 1", "DMX") == 0);

    options.movingHeads = nullptr;
    CHECK(ApplyXsqImport(f.source, targets, options, *f.mine.ctx).added == 0);
    CHECK(CountOn(elements, "Mine 1", "DMX") == 2);
}

TEST_CASE("Moving head import: nothing else gets onto a converted row", "[mhimport][import]") {
    auto other = TwoHeadsAndDimmer();
    AddHeadRow(other, "Spinner", "Theirs ", 2, 8, "Single Color White");
    other.effects.push_back(renderhelp::Eff("Spinner", 0, "On", 0, 4000, renderhelp::Pal("#FFFFFF")));
    other.effects.push_back(renderhelp::Eff("Spinner/Strand 1", 0, "On", 0, 4000, renderhelp::Pal("#FFFFFF")));
    auto user = FourHeadsAndDimmer();
    AddHeadRow(user, "Star", "Mine ", 4, 8, "Single Color White");
    Import f(other, user);
    REQUIRE(f.source.Find("Spinner") != nullptr);
    SequenceElements& elements = f.mine.ctx->GetSequenceElements();
    for (const char* name : { "Mine 1", "My Heads", "My Dimmer", "Star" }) {
        f.mine.ctx->GetModel(name)->AddAlias("Spinner");
    }
    f.mine.ctx->GetModel("Mine 2")->AddAlias("Theirs 1");
    const Conversion c = Convert(f.scan, f.scan.suggested);
    REQUIRE(c.group == "My Heads");
    auto targets = BuildXsqImportTargets(*f.mine.ctx);
    auto target = [&](const std::string& name) {
        return std::find_if(targets.begin(), targets.end(), [&](const auto& t) { return t->_model == name; })->get();
    };

    SECTION("Auto Map with old aliases") {
        RunXsqImportAutoMap(targets, f.source.available, *f.mine.ctx, &c);
        CHECK(target("Star")->_mapping == "Spinner");
        for (const char* name : { "Mine 1", "Mine 2", "My Heads", "My Dimmer" }) {
            INFO(name);
            CHECK_FALSE(target(name)->HasMapping());
        }
        auto unconverted = BuildXsqImportTargets(*f.mine.ctx);
        RunXsqImportAutoMap(unconverted, f.source.available, *f.mine.ctx);
        for (const auto& t : unconverted) {
            if (t->_model == "Mine 1" || t->_model == "My Heads" || t->_model == "My Dimmer") {
                CHECK(t->_mapping == "Spinner");
            }
        }
    }
    SECTION("mapped before the heads were converted") {
        for (const char* name : { "Mine 1", "My Heads", "My Dimmer", "Star" }) {
            target(name)->Map("Spinner", "Model");
            target(name)->AddStackedMapping("Spinner", "Model");
        }
        XsqImportOptions options;
        options.eraseExisting = GENERATE(false, true);
        options.movingHeads = &c;
        ApplyXsqImport(f.source, targets, options, *f.mine.ctx);
        CHECK(CountOn(elements, "Star", "On") == 2);
        CHECK(CountOn(elements, "Mine 1", "On") == 0);
        CHECK(CountOn(elements, "My Heads", "On") == 0);
        CHECK(CountOn(elements, "My Heads", "Moving Head") == 2);
        const int dimmer = CountOn(elements, "My Dimmer", "On");
        options.movingHeads = nullptr;
        options.eraseExisting = false;
        ApplyXsqImport(f.source, targets, options, *f.mine.ctx);
        CHECK(CountOn(elements, "Mine 1", "On") == 2);
        CHECK(CountOn(elements, "My Dimmer", "On") > dimmer);
    }
    SECTION("the automation import says what it mapped") {
        seqauto_test::TestHost host(*f.mine.ctx);
        elements.SetViewsManager(&f.mine.ctx->_sequenceViewManager);
        TempDir dir;
        const std::string layout = dir.Write("layout.xml", "<xrgb><models>" + other.models + "</models></xrgb>");
        const auto r = RunSeqAutomation(host, "importSequence", { { "file", f.theirs.xsqPath }, { "layout", layout }, { "movingHeads", true }, { "auto", true }, { "mapping", { { "Mine 1", "Spinner" } } } });
        REQUIRE(r.has_value());
        INFO(r->body.dump());
        REQUIRE(r->code == 200);
        CHECK(r->body["mapping"]["Star"] == "Spinner");
        CHECK_FALSE(r->body["mapping"].contains("Mine 1"));
        CHECK_FALSE(r->body["mapping"].contains("My Heads"));
        CHECK(CountOn(elements, "Mine 1", "On") == 0);
    }
}

TEST_CASE("Moving head import: the automation import converts heads", "[mhimport][automation][import]") {
    Import f(TwoHeadsAndDimmer(), FourHeadsAndDimmer());
    seqauto_test::TestHost host(*f.mine.ctx);
    SequenceElements& elements = f.mine.ctx->GetSequenceElements();
    elements.SetViewsManager(&f.mine.ctx->_sequenceViewManager);
    const std::string before = DescribeSequence(elements, false);
    using nlohmann::json;
    auto run = [&](const std::string& command, json args) {
        args["file"] = f.theirs.xsqPath;
        const auto r = RunSeqAutomation(host, command, args);
        REQUIRE(r.has_value());
        INFO(r->body.dump());
        return *r;
    };

    TempDir dir;
    const std::string layout = dir.Write("layout.xml", "<xrgb><models>" + TwoHeadsAndDimmer().models + "</models></xrgb>");
    CHECK(run("previewImport", json::object()).body["movingHeads"]["sourceHeads"].size() == 2); // the layout next to the sequence

    const auto preview = run("previewImport", { { "layout", layout } });
    REQUIRE(preview.code == 200);
    CHECK(preview.body["movingHeads"]["sourceHeads"].size() == 2);
    CHECK(preview.body["movingHeads"]["heads"].size() == 4);
    CHECK(preview.body["movingHeads"]["suggested"].size() == 4);
    CHECK(preview.body["movingHeads"]["stops"].empty());
    CHECK(run("previewImport", { { "layout", "/no/such/file.xml" } }).code == 404);

    SECTION("as suggested") {
        const auto r = run("importSequence", { { "movingHeads", true }, { "layout", layout } });
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        CHECK(r.body["movingHeads"]["row"] == "My Heads");
        CHECK(r.body["movingHeads"]["heads"].size() == 4);
        CHECK_FALSE(r.body["movingHeads"]["summary"].empty());
        CHECK(CountOn(elements, "My Heads", "Moving Head") == 2);
        CHECK(RunSeqAutomation(host, "undo", json::object())->code == 200);
        CHECK(DescribeSequence(elements, false) == before);
    }
    SECTION("chosen heads, a row for each") {
        const auto r = run("importSequence", { { "layout", layout }, { "movingHeads", { { "heads", { { "Mine 3", "Theirs 2" } } }, { "oneRow", false }, { "waits", false } } } });
        INFO(r.body.dump());
        REQUIRE(r.code == 200);
        CHECK(r.body["movingHeads"]["row"] == "");
        CHECK(r.body["movingHeads"]["heads"] == json{ { "Mine 3", "Theirs 2" } });
        CHECK(CountOn(elements, "Mine 3", "Moving Head") == 2);
        CHECK(CountOn(elements, "Mine 1", "Moving Head") == 0);
    }
    SECTION("bad arguments change nothing") {
        CHECK(run("importSequence", { { "layout", layout }, { "movingHeads", "yes" } }).code == 400);
        CHECK(run("importSequence", { { "layout", layout }, { "movingHeads", { { "heads", { { "Nope", "Theirs 1" } } } } } }).code == 404);
        CHECK(run("importSequence", { { "layout", layout }, { "movingHeads", { { "heads", { { "Mine 1", "Nope" } } } } } }).code == 404);
        CHECK(run("importSequence", { { "layout", layout }, { "movingHeads", { { "heads", json::object() } } } }).code == 400);
        CHECK(DescribeSequence(elements, false) == before);
    }
    SECTION("locked effects on a head stop an erasing import") {
        elements.GetElement("Mine 2")->GetEffectLayer(0)->AddEffect(0, "On", "", "", 0, 500, 0, false)->SetLocked(true);
        const auto r = run("importSequence", { { "layout", layout }, { "movingHeads", true }, { "eraseExisting", true } });
        CHECK(r.code == 409);
        CHECK(CountOn(elements, "Mine 2", "On") == 1);
        CHECK(CountOn(elements, "My Heads", "Moving Head") == 0);
    }
}
