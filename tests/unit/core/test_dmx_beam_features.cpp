// Moving head beam features: channel ranges and linear channels, zoom / iris /
// focus / frost, strobe shutter ranges, how they save and load, and how the
// preview beam draws them.

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <pugixml.hpp>

#include "models/DMX/DmxBeamAbility.h"
#include "models/DMX/DmxBeamRenderer.h"
#include "models/DMX/DmxChannelRange.h"
#include "models/DMX/DmxFloodlight.h"
#include "models/DMX/DmxMovingHead.h"
#include "models/DMX/DmxMovingHeadAdv.h"
#include "models/DMX/DmxOpticsAbility.h"
#include "models/DMX/DmxShutterAbility.h"

#include "support/TempDir.h"
#include "test_dmx2_support.h"
#include "test_roundtrip_common.h"

using Catch::Approx;
using namespace dmx2;

namespace {

using RT = DmxShutterAbility::RangeType;
using F = DmxOpticsAbility::Feature;

DmxChannelRange Range(RT type, int lo, int hi, float from = 0.0f, float to = 0.0f) {
    DmxChannelRange r;
    r.type = (int)type;
    r.dmx_min = lo;
    r.dmx_max = hi;
    r.phys_from = from;
    r.phys_to = to;
    return r;
}

// A typical shutter: closed, open, 1-20 Hz strobe, then open again.
std::vector<DmxChannelRange> TypicalShutter() {
    return { Range(RT::Closed, 0, 9), Range(RT::Open, 10, 19), Range(RT::Strobe, 20, 199, 1.0f, 20.0f), Range(RT::Open, 200, 255) };
}

// Nodes for a model with `count` channels holding `values` (1-based channel -> value).
struct NodeSet {
    Show s;
    Model* m = nullptr;
    explicit NodeSet(int count) {
        m = s.Add(Dmx("DmxGeneral", "DmxChannelCount=\"" + std::to_string(count) + "\""));
    }
    void Set(int channel, uint8_t v) { Chan(m, channel, v); }
    // the model's nodes with their current values, as the abilities read them
    std::vector<NodeBaseClassPtr> Nodes() {
        std::vector<NodeBaseClassPtr> nodes;
        int w = 0, h = 0;
        m->InitRenderBufferNodes("Default", "2D", "None", nodes, w, h, 0);
        return nodes;
    }
};

struct CubeFiles {
    TempDir dir;
    std::string obj;
    CubeFiles() {
        dir.Write("cube.mtl", kCubeMtl);
        obj = dir.Write("cube.obj", kCubeObj);
    }
    std::string Mesh(const std::string& name) const {
        return "<" + name + " ObjFile=\"" + obj + "\"/>";
    }
};

const std::string kMotors =
    "<PanMotor ChannelCoarse=\"1\" ChannelFine=\"2\" RangeOfMotion=\"360\" MinLimit=\"-360\" MaxLimit=\"360\"/>"
    "<TiltMotor ChannelCoarse=\"3\" RangeOfMotion=\"180\"/>";

// A 3D-style basic head: RGB on 4-6, shutter on 7, zoom on 8, frost on 9, focus on 10.
DmxMovingHead* Head3D(Show& s, const std::string& extra = "") {
    return As<DmxMovingHead>(s.Add(Dmx("DmxMovingHead",
        "DmxChannelCount=\"12\" DmxStyle=\"Moving Head 3D\" DmxRedChannel=\"4\" DmxGreenChannel=\"5\" DmxBlueChannel=\"6\" DmxBeamWidth=\"30\" DmxBeamLength=\"4\" " + extra,
        kMotors)));
}

DmxMovingHead* HeadTop(Show& s, const std::string& extra = "") {
    return As<DmxMovingHead>(s.Add(Dmx("DmxMovingHead",
        "DmxChannelCount=\"12\" DmxRedChannel=\"4\" DmxGreenChannel=\"5\" DmxBlueChannel=\"6\" DmxBeamWidth=\"30\" DmxBeamLength=\"4\" " + extra,
        kMotors)));
}

// Distance from the apex to the first cone layer's rim: the beam length shown.
float SlantLength(const RecColorAcc& t) {
    REQUIRE(t.v.size() >= 3);
    const auto& apex = t.v[2];
    const auto& e = t.v[0];
    float dx = e.x - apex.x, dy = e.y - apex.y, dz = e.z - apex.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

// Half-angle in degrees of the first cone layer: angle between the axis
// (apex to ring centre) and the slant to one ring point.
float ConeHalfAngle(const RecColorAcc& t) {
    REQUIRE(t.v.size() >= DmxBeamRenderer::CONE_SEGMENTS * 3);
    glm::vec3 apex(t.v[2].x, t.v[2].y, t.v[2].z);
    glm::vec3 centre(0.0f);
    for (int i = 0; i < DmxBeamRenderer::CONE_SEGMENTS; ++i) {
        centre += glm::vec3(t.v[i * 3].x, t.v[i * 3].y, t.v[i * 3].z);
    }
    centre /= (float)DmxBeamRenderer::CONE_SEGMENTS;
    glm::vec3 axis = glm::normalize(centre - apex);
    glm::vec3 slant = glm::normalize(glm::vec3(t.v[0].x, t.v[0].y, t.v[0].z) - apex);
    return std::acos(std::clamp(glm::dot(axis, slant), -1.0f, 1.0f)) * 180.0f / 3.14159265f;
}

} // namespace

// --- DmxChannelRange / DmxLinearChannel --------------------------------------

TEST_CASE("Channel range maps DMX to physical values and back", "[dmx][beam]") {
    DmxChannelRange r = Range(RT::Strobe, 20, 199, 1.0f, 20.0f);
    CHECK(r.PhysicalAt(20) == Approx(1.0f));
    CHECK(r.PhysicalAt(199) == Approx(20.0f));
    CHECK(r.PhysicalAt(109) == Approx(1.0f + 19.0f * 89.0f / 179.0f));
    // outside the slice the value is clamped to its ends
    CHECK(r.PhysicalAt(5) == Approx(1.0f));
    CHECK(r.DmxFor(1.0f) == 20);
    CHECK(r.DmxFor(20.0f) == 199);
    CHECK(r.DmxFor(100.0f) == 199);
    CHECK(r.DmxFor(10.5f) == 110);
    // a falling rate (fast at the bottom of the slice) maps the same way
    DmxChannelRange down = Range(RT::Strobe, 100, 200, 25.0f, 1.0f);
    CHECK(down.DmxFor(25.0f) == 100);
    CHECK(down.DmxFor(1.0f) == 200);
    // an empty slice only has one value
    DmxChannelRange one = Range(RT::Open, 50, 50);
    CHECK(one.DmxFor(10.0f) == 50);
    CHECK(one.PhysicalAt(50) == Approx(0.0f));
}

TEST_CASE("Channel range lookups by value and type", "[dmx][beam]") {
    auto ranges = TypicalShutter();
    REQUIRE(DmxChannelRange::Find(ranges, 0) != nullptr);
    CHECK(DmxChannelRange::Find(ranges, 0)->type == (int)RT::Closed);
    CHECK(DmxChannelRange::Find(ranges, 15)->type == (int)RT::Open);
    CHECK(DmxChannelRange::Find(ranges, 150)->type == (int)RT::Strobe);
    CHECK(DmxChannelRange::Find(ranges, 255)->type == (int)RT::Open);
    CHECK(DmxChannelRange::FindType(ranges, (int)RT::Open)->dmx_min == 10);
    CHECK(DmxChannelRange::FindType(ranges, (int)RT::Random) == nullptr);
    std::vector<DmxChannelRange> gap = { Range(RT::Closed, 0, 9) };
    CHECK(DmxChannelRange::Find(gap, 10) == nullptr);
}

TEST_CASE("Linear channel reads 8 and 16 bit values across its travel", "[dmx][beam]") {
    NodeSet n(6);
    DmxLinearChannel c;
    CHECK_FALSE(c.IsSet());
    CHECK(c.FractionAt(n.Nodes()) == 0.0f);
    c.coarse = 2;
    c.phys_from = 10.0f;
    c.phys_to = 40.0f;
    n.Set(2, 0);
    CHECK(c.PhysicalAt(n.Nodes()) == Approx(10.0f));
    n.Set(2, 255);
    CHECK(c.PhysicalAt(n.Nodes()) == Approx(40.0f));
    n.Set(2, 51);
    CHECK(c.FractionAt(n.Nodes()) == Approx(0.2f));

    // a travel that stops short of the top of the channel
    c.dmx_min = 10;
    c.dmx_max = 110;
    n.Set(2, 60);
    CHECK(c.FractionAt(n.Nodes()) == Approx(0.5f));
    n.Set(2, 200);
    CHECK(c.FractionAt(n.Nodes()) == Approx(1.0f));
    n.Set(2, 0);
    CHECK(c.FractionAt(n.Nodes()) == Approx(0.0f));

    // 16 bit: the fine channel need not follow the coarse one
    c.dmx_min = 0;
    c.dmx_max = 255;
    c.fine = 5;
    n.Set(2, 0x80);
    n.Set(5, 0x00);
    CHECK(c.FractionAt(n.Nodes()) == Approx(0x8000 / 65535.0f));
    n.Set(5, 0xFF);
    CHECK(c.FractionAt(n.Nodes()) == Approx(0x80FF / 65535.0f));
    CHECK(c.HighestChannel() == 5);
}

TEST_CASE("Linear channel turns a position into a channel value", "[dmx][beam]") {
    DmxLinearChannel c;
    c.coarse = 1;
    CHECK(c.ValueForFraction(0.0f) == 0);
    CHECK(c.ValueForFraction(1.0f) == 255);
    CHECK(c.ValueForFraction(0.5f) == 128);
    CHECK(c.ValueForFraction(2.0f) == 255);
    c.dmx_min = 10;
    c.dmx_max = 110;
    CHECK(c.ValueForFraction(0.5f) == 60);
    c.fine = 2;
    // 16 bit spans dmx_min.0 to dmx_max.255
    CHECK(c.ValueForFraction(0.0f) == (10 << 8));
    CHECK(c.ValueForFraction(1.0f) == ((110 << 8) | 0xFF));
    c.phys_from = 100.0f;
    c.phys_to = 10.0f;
    CHECK(c.FractionFor(100.0f) == Approx(0.0f));
    CHECK(c.FractionFor(10.0f) == Approx(1.0f));
    CHECK(c.FractionFor(55.0f) == Approx(0.5f));
    CHECK(c.FractionFor(500.0f) == Approx(0.0f));
}

// --- DmxOpticsAbility ----------------------------------------------------------

TEST_CASE("Optics turn effect percentages into channel values", "[dmx][beam]") {
    DmxOpticsAbility o;
    CHECK_FALSE(o.HasAny());
    o.Get(F::Zoom).coarse = 1;
    CHECK(o.HasAny());

    // zoom percent runs from the narrowest to the widest angle whichever way the channel goes
    o.Get(F::Zoom).phys_from = 10.0f;
    o.Get(F::Zoom).phys_to = 40.0f;
    CHECK(o.ValueForPercent(F::Zoom, 0.0f) == 0);
    CHECK(o.ValueForPercent(F::Zoom, 100.0f) == 255);
    o.Get(F::Zoom).phys_from = 40.0f;
    o.Get(F::Zoom).phys_to = 10.0f;
    CHECK(o.ValueForPercent(F::Zoom, 0.0f) == 255);
    CHECK(o.ValueForPercent(F::Zoom, 100.0f) == 0);
    CHECK(o.ValueForPercent(F::Zoom, 50.0f) == 128);

    // iris is percent open: 100 -> open end of the channel, clamped at the fixture's smallest
    o.Get(F::Iris).coarse = 2;
    CHECK(o.ValueForPercent(F::Iris, 100.0f) == 0);
    CHECK(o.ValueForPercent(F::Iris, 10.0f) == 255);
    CHECK(o.ValueForPercent(F::Iris, 0.0f) == 255);

    // frost is percent of frost, focus is raw travel
    o.Get(F::Frost).coarse = 3;
    CHECK(o.ValueForPercent(F::Frost, 25.0f) == 64);
    o.Get(F::Focus).coarse = 4;
    o.Get(F::Focus).dmx_max = 100;
    CHECK(o.ValueForPercent(F::Focus, 50.0f) == 50);
}

TEST_CASE("Optics beam shape follows zoom, iris, focus and frost", "[dmx][beam]") {
    NodeSet n(8);
    DmxOpticsAbility o;
    // nothing configured: the model's own beam width, hard edged
    auto shape = o.GetBeamShape(n.Nodes(), 30.0f);
    CHECK(shape.angle == Approx(30.0f));
    CHECK(shape.softness == 0.0f);

    o.Get(F::Zoom).coarse = 1;
    n.Set(1, 255);
    CHECK(o.GetBeamShape(n.Nodes(), 30.0f).angle == Approx(40.0f));
    n.Set(1, 0);
    CHECK(o.GetBeamShape(n.Nodes(), 30.0f).angle == Approx(10.0f));

    // a half-closed iris halves the angle
    o.Get(F::Iris).coarse = 2;
    o.Get(F::Iris).phys_from = 100.0f;
    o.Get(F::Iris).phys_to = 0.0f;
    n.Set(2, 128);
    CHECK(o.GetBeamShape(n.Nodes(), 30.0f).angle == Approx(10.0f * (1.0f - 128.0f / 255.0f)).epsilon(0.01));
    // a closed iris still leaves a sliver of beam
    n.Set(2, 255);
    CHECK(o.GetBeamShape(n.Nodes(), 30.0f).angle == Approx(0.5f));
    n.Set(2, 0);

    // focus: sharp at its sharp point, soft half the travel away
    o.Get(F::Focus).coarse = 3;
    o.SetFocusSharp(50.0f);
    n.Set(3, 128);
    CHECK(o.GetBeamShape(n.Nodes(), 30.0f).softness == Approx(0.0f).margin(0.01));
    n.Set(3, 0);
    CHECK(o.GetBeamShape(n.Nodes(), 30.0f).softness == Approx(1.0f));
    n.Set(3, 128);

    // full frost: fully soft and wider
    o.Get(F::Frost).coarse = 4;
    n.Set(4, 255);
    shape = o.GetBeamShape(n.Nodes(), 30.0f);
    CHECK(shape.softness == Approx(1.0f));
    CHECK(shape.angle == Approx(10.0f * 1.6f));
}

TEST_CASE("Optics channels name nodes and are checked against the channel count", "[dmx][beam]") {
    Show s;
    auto* mh = Head3D(s, "DmxZoomChannel=\"8\" DmxZoomFineChannel=\"11\" DmxFrostChannel=\"9\"");
    auto names = mh->GenerateNodeNames();
    REQUIRE(names.size() == 12);
    CHECK(names[7] == "Zoom");
    CHECK(names[10] == "Zoom Fine");
    CHECK(names[8] == "Frost");

    auto* bad = Head3D(s, "DmxIrisChannel=\"20\"");
    bool found = false;
    for (const auto& line : bad->CheckModelSettings()) {
        if (line.find("Iris is assigned to channel 20") != std::string::npos) found = true;
    }
    CHECK(found);
    // the preview refuses to draw a model with an out of range channel
    FakePreview p;
    p.frameTime = 1000;
    DrawEffect(bad, p);
    CHECK(IsInvalidCross(p.SolidAcc()));
}

// --- DmxShutterAbility ---------------------------------------------------------

TEST_CASE("Shutter threshold opens at or above it, or below a negative one", "[dmx][beam]") {
    DmxShutterAbility s;
    s.SetShutterThreshold(128);
    CHECK(s.GetOpennessForValue(127, 0, 50) == 0.0f);
    CHECK(s.GetOpennessForValue(128, 0, 50) == 1.0f);
    // A negative threshold means "open at or below its magnitude". The old
    // check compared an unsigned channel value against the negative number,
    // so the shutter always read as open.
    s.SetShutterThreshold(-20);
    CHECK(s.GetOpennessForValue(10, 0, 50) == 1.0f);
    CHECK(s.GetOpennessForValue(20, 0, 50) == 1.0f);
    CHECK(s.GetOpennessForValue(21, 0, 50) == 0.0f);
    CHECK(s.GetOpennessForValue(255, 0, 50) == 0.0f);
}

TEST_CASE("Moving head preview honours a negative shutter threshold", "[dmx][beam]") {
    for (int v : { 10, 200 }) {
        INFO(v);
        Show s;
        auto* mh = HeadTop(s, "DmxShutterChannel=\"7\" DmxShutterOpen=\"-20\"");
        Chan(mh, 4, 255);
        Chan(mh, 7, (uint8_t)v);
        FakePreview p;
        p.frameTime = 1000;
        DrawEffect(mh, p);
        CHECK(p.TransAcc().v.size() == (v <= 20 ? 3u : 0u));
    }
}

TEST_CASE("Shutter ranges decide open, closed and strobing", "[dmx][beam]") {
    DmxShutterAbility s;
    s.SetShutterChannel(1);
    s.SetRanges(TypicalShutter());
    CHECK(s.HasStrobe());
    CHECK(s.GetOpennessForValue(5, 0, 50) == 0.0f);
    CHECK(s.GetOpennessForValue(15, 0, 50) == 1.0f);
    CHECK(s.GetOpennessForValue(230, 0, 50) == 1.0f);
    // the threshold is not used once there are ranges
    s.SetShutterThreshold(250);
    CHECK(s.GetOpennessForValue(15, 0, 50) == 1.0f);

    // 2 Hz at 50 ms frames: a 150 ms flash every 500 ms
    int v2 = s.GetStrobeValue(2.0f);
    REQUIRE(v2 >= 20);
    float hz = DmxChannelRange::Find(s.GetRanges(), v2)->PhysicalAt(v2);
    float period = 1000.0f / hz;
    CHECK(s.GetOpennessForValue(v2, 0, 50) == 1.0f);
    CHECK(s.GetOpennessForValue(v2, (uint32_t)(period * 0.5f), 50) == 0.0f);
    CHECK(s.GetOpennessForValue(v2, (uint32_t)(period * 1.05f), 50) == 1.0f);

    NodeSet n(2);
    n.Set(1, 5);
    CHECK_FALSE(s.IsShutterOpen(n.Nodes()));
    n.Set(1, (uint8_t)v2);
    CHECK(s.IsShutterOpen(n.Nodes())); // a strobe counts as open without a time
}

TEST_CASE("Strobe faster than the preview frame rate flashes on alternate frames", "[dmx][beam]") {
    // 20 Hz at 50 ms frames would alias to a steady beam if sampled
    for (uint32_t frame : { 0u, 1u, 2u, 3u, 10u, 11u }) {
        INFO(frame);
        float o = DmxShutterAbility::RangeOpenness(RT::Strobe, 20.0f, frame * 50, 50);
        CHECK(o == ((frame % 2) == 0 ? 1.0f : 0.0f));
    }
    // a strobe slower than two frames shows every flash for at least a frame
    int open = 0;
    for (uint32_t ms = 0; ms < 1000; ms += 50) {
        open += DmxShutterAbility::RangeOpenness(RT::Strobe, 8.0f, ms, 50) > 0.0f ? 1 : 0;
    }
    CHECK(open >= 7);
    CHECK(open <= 12);
}

TEST_CASE("Pulse and ramp shutter ranges fade over each period", "[dmx][beam]") {
    // 1 Hz: period 1000 ms
    CHECK(DmxShutterAbility::RangeOpenness(RT::RampUp, 1.0f, 250, 50) == Approx(0.25f));
    CHECK(DmxShutterAbility::RangeOpenness(RT::RampDown, 1.0f, 250, 50) == Approx(0.75f));
    CHECK(DmxShutterAbility::RangeOpenness(RT::Pulse, 1.0f, 500, 50) == Approx(1.0f));
    CHECK(DmxShutterAbility::RangeOpenness(RT::Pulse, 1.0f, 0, 50) == Approx(0.0f));
    CHECK(DmxShutterAbility::RangeOpenness(RT::Closed, 5.0f, 0, 50) == 0.0f);
    CHECK(DmxShutterAbility::RangeOpenness(RT::Open, 5.0f, 0, 50) == 1.0f);
    // a 0 Hz strobe is simply open
    CHECK(DmxShutterAbility::RangeOpenness(RT::Strobe, 0.0f, 123, 50) == 1.0f);
}

TEST_CASE("Random strobe is the same every time the preview passes a moment", "[dmx][beam]") {
    int on = 0;
    for (uint32_t ms = 0; ms < 10000; ms += 50) {
        float a = DmxShutterAbility::RangeOpenness(RT::Random, 4.0f, ms, 50);
        CHECK(a == DmxShutterAbility::RangeOpenness(RT::Random, 4.0f, ms, 50));
        on += a > 0.0f ? 1 : 0;
    }
    // it skips some flashes a plain 4 Hz strobe would show
    int strobe = 0;
    for (uint32_t ms = 0; ms < 10000; ms += 50) {
        strobe += DmxShutterAbility::RangeOpenness(RT::Strobe, 4.0f, ms, 50) > 0.0f ? 1 : 0;
    }
    CHECK(on > 0);
    CHECK(on < strobe);
}

TEST_CASE("Shutter open and strobe values for the effect", "[dmx][beam]") {
    DmxShutterAbility s;
    CHECK(s.GetStrobeValue(5.0f) == -1);
    CHECK(s.GetOpenValue() == 0);
    s.SetShutterOnValue(200);
    CHECK(s.GetOpenValue() == 200);
    s.SetRanges(TypicalShutter());
    // the On Value wins; without one the start of the first Open range is used
    CHECK(s.GetOpenValue() == 200);
    s.SetShutterOnValue(0);
    CHECK(s.GetOpenValue() == 10);
    CHECK(s.GetStrobeValue(1.0f) == 20);
    CHECK(s.GetStrobeValue(20.0f) == 199);
    CHECK(s.GetStrobeValue(99.0f) == 199);
}

TEST_CASE("Shutter range type names round trip", "[dmx][beam]") {
    for (int i = 0; i < DmxShutterAbility::RANGE_TYPE_COUNT; ++i) {
        INFO(i);
        CHECK(DmxShutterAbility::RangeTypeFromName(DmxShutterAbility::RangeTypeName((RT)i)) == i);
    }
    CHECK(DmxShutterAbility::RangeTypeFromName("Lightning") == -1);
    CHECK_FALSE(DmxShutterAbility::RangeTypeHasRate(RT::Closed));
    CHECK_FALSE(DmxShutterAbility::RangeTypeHasRate(RT::Open));
    CHECK(DmxShutterAbility::RangeTypeHasRate(RT::Strobe));
}

// --- save / load ------------------------------------------------------------------

TEST_CASE("Optics and shutter ranges save and load", "[dmx][beam]") {
    Show s;
    auto* mh = Head3D(s, "DmxShutterChannel=\"7\" DmxZoomChannel=\"8\" DmxZoomFineChannel=\"11\" DmxZoomDmxMin=\"5\" DmxZoomDmxMax=\"250\" DmxZoomFrom=\"7.5\" DmxZoomTo=\"45\" "
                         "DmxFocusChannel=\"10\" DmxFocusSharp=\"30\" "
                         "DmxShutterRangeType0=\"Closed\" DmxShutterRangeMin0=\"0\" DmxShutterRangeMax0=\"9\" "
                         "DmxShutterRangeType1=\"Strobe\" DmxShutterRangeMin1=\"10\" DmxShutterRangeMax1=\"200\" DmxShutterRangeFrom1=\"0.5\" DmxShutterRangeTo1=\"25\"");
    auto* o = mh->GetOpticsAbility();
    REQUIRE(o != nullptr);
    const auto& z = o->Get(F::Zoom);
    CHECK(z.coarse == 8);
    CHECK(z.fine == 11);
    CHECK(z.dmx_min == 5);
    CHECK(z.dmx_max == 250);
    CHECK(z.phys_from == Approx(7.5f));
    CHECK(z.phys_to == Approx(45.0f));
    CHECK(o->Get(F::Focus).coarse == 10);
    CHECK(o->GetFocusSharp() == Approx(30.0f));
    // an unassigned feature keeps its default span
    CHECK_FALSE(o->Get(F::Iris).IsSet());
    CHECK(o->Get(F::Iris).phys_from == Approx(100.0f));

    const auto& ranges = mh->GetShutterAbility()->GetRanges();
    REQUIRE(ranges.size() == 2);
    CHECK(ranges[0].type == (int)RT::Closed);
    CHECK(ranges[1].type == (int)RT::Strobe);
    CHECK(ranges[1].dmx_min == 10);
    CHECK(ranges[1].dmx_max == 200);
    CHECK(ranges[1].phys_from == Approx(0.5f));
    CHECK(ranges[1].phys_to == Approx(25.0f));

    // and back out
    pugi::xml_document doc;
    REQUIRE(doc.load_string(rt::Ser(mh).c_str()));
    auto attrs = rt::AttrMap(doc.first_child());
    CHECK(attrs["DmxZoomChannel"] == "8");
    CHECK(attrs["DmxZoomFineChannel"] == "11");
    CHECK(attrs["DmxZoomDmxMin"] == "5");
    CHECK(std::strtod(attrs["DmxZoomFrom"].c_str(), nullptr) == Approx(7.5));
    CHECK(attrs["DmxFocusChannel"] == "10");
    CHECK(std::strtod(attrs["DmxFocusSharp"].c_str(), nullptr) == Approx(30.0));
    CHECK(attrs.count("DmxIrisChannel") == 0);
    CHECK(attrs["DmxShutterRangeType1"] == "Strobe");
    CHECK(std::strtod(attrs["DmxShutterRangeTo1"].c_str(), nullptr) == Approx(25.0));
    // closed and open ranges have no rate
    CHECK(attrs.count("DmxShutterRangeFrom0") == 0);

    // the written model loads back the same
    Show s2;
    auto* again = As<DmxMovingHead>(s2.Add(rt::Ser(mh)));
    CHECK(again->GetOpticsAbility()->Get(F::Zoom).phys_to == Approx(45.0f));
    CHECK(again->GetShutterAbility()->GetRanges().size() == 2);
}

TEST_CASE("Shutter range attributes that make no sense are dropped or clamped", "[dmx][beam]") {
    Show s;
    auto* mh = Head3D(s, "DmxShutterChannel=\"7\" "
                         "DmxShutterRangeType0=\"Bogus\" DmxShutterRangeMin0=\"0\" DmxShutterRangeMax0=\"9\" "
                         "DmxShutterRangeType1=\"Open\" DmxShutterRangeMin1=\"-50\" DmxShutterRangeMax1=\"900\" "
                         "DmxZoomChannel=\"-3\" DmxZoomDmxMax=\"999\"");
    const auto& ranges = mh->GetShutterAbility()->GetRanges();
    REQUIRE(ranges.size() == 1);
    CHECK(ranges[0].type == (int)RT::Open);
    CHECK(ranges[0].dmx_min == 0);
    CHECK(ranges[0].dmx_max == 255);
    CHECK(mh->GetOpticsAbility()->Get(F::Zoom).coarse == 0);
    CHECK(mh->GetOpticsAbility()->Get(F::Zoom).dmx_max == 255);
}

TEST_CASE("A model with an Open shutter range does not warn about a zero On Value", "[dmx][beam]") {
    auto warns = [](DmxModel* m) {
        for (const auto& line : m->CheckModelSettings()) {
            if (line.find("Shutter On Value is 0") != std::string::npos) return true;
        }
        return false;
    };
    Show s;
    CHECK(warns(Head3D(s, "DmxShutterChannel=\"7\"")));
    CHECK_FALSE(warns(Head3D(s, "DmxShutterChannel=\"7\" DmxShutterRangeType0=\"Open\" DmxShutterRangeMin0=\"0\" DmxShutterRangeMax0=\"255\"")));
}

TEST_CASE("Strobe rates pick the Strobe range that covers them", "[dmx][beam]") {
    DmxShutterAbility s;
    s.SetRanges({ Range(RT::Closed, 0, 9), Range(RT::Strobe, 10, 99, 1.0f, 10.0f), Range(RT::Open, 100, 109), Range(RT::Strobe, 110, 199, 10.0f, 25.0f) });
    CHECK(s.GetStrobeValue(1.0f) == 10);
    CHECK(s.GetStrobeValue(5.5f) == 55);
    CHECK(s.GetStrobeValue(20.0f) == 110 + (int)std::lround(10.0f / 15.0f * 89));
    CHECK(s.GetStrobeValue(25.0f) == 199);
    // past either end: the nearest range's end
    CHECK(s.GetStrobeValue(40.0f) == 199);
    CHECK(s.GetStrobeValue(0.2f) == 10);
}

TEST_CASE("Fixed channels hold the shutter open from an Open range", "[dmx][beam]") {
    Show s;
    // no On Value: the Open range's start is written
    auto* mh = Head3D(s, "DmxShutterChannel=\"7\" DmxShutterRangeType0=\"Closed\" DmxShutterRangeMin0=\"0\" DmxShutterRangeMax0=\"19\" "
                         "DmxShutterRangeType1=\"Open\" DmxShutterRangeMin1=\"20\" DmxShutterRangeMax1=\"29\"");
    xlColorVector px(12, xlBLACK);
    mh->EnableFixedChannels(px);
    CHECK(px[6] == xlColor(20, 20, 20));
    // the On Value still wins
    auto* mh2 = Head3D(s, "DmxShutterChannel=\"7\" DmxShutterOnValue=\"240\" DmxShutterRangeType0=\"Open\" DmxShutterRangeMin0=\"20\" DmxShutterRangeMax0=\"29\"");
    xlColorVector px2(12, xlBLACK);
    mh2->EnableFixedChannels(px2);
    CHECK(px2[6] == xlColor(240, 240, 240));
}

// --- preview ------------------------------------------------------------------------

TEST_CASE("Moving head zoom channel sets the preview beam angle", "[dmx][beam]") {
    for (uint8_t z : { (uint8_t)0, (uint8_t)255 }) {
        INFO((int)z);
        Show s;
        auto* mh = Head3D(s, "DmxZoomChannel=\"8\" DmxZoomFrom=\"10\" DmxZoomTo=\"40\"");
        Chan(mh, 4, 255);
        Chan(mh, 8, z);
        FakePreview p;
        p.frameTime = 1000;
        DrawEffect(mh, p);
        REQUIRE(p.TransAcc().v.size() == DmxBeamRenderer::CONE_SEGMENTS * 3);
        CHECK(ConeHalfAngle(p.TransAcc()) == Approx(z == 0 ? 5.0f : 20.0f).margin(0.1));
    }
    // without a zoom channel the beam uses the model's beam width
    Show s;
    auto* mh = Head3D(s);
    Chan(mh, 4, 255);
    FakePreview p;
    p.frameTime = 1000;
    DrawEffect(mh, p);
    CHECK(ConeHalfAngle(p.TransAcc()) == Approx(15.0f).margin(0.1));
    CHECK(SlantLength(p.TransAcc()) == Approx(2.0f).margin(0.01)); // half the configured length of 4
}

TEST_CASE("Moving head frost draws a soft, layered beam", "[dmx][beam]") {
    Show s;
    auto* mh = Head3D(s, "DmxFrostChannel=\"9\"");
    Chan(mh, 4, 255);
    Chan(mh, 9, 255);
    FakePreview p;
    p.frameTime = 1000;
    DrawEffect(mh, p);
    const size_t layer = DmxBeamRenderer::CONE_SEGMENTS * 3;
    REQUIRE(p.TransAcc().v.size() == layer * DmxBeamRenderer::SOFT_LAYERS);
    // the layers share the light: each is fainter than a hard beam's apex
    Show hs;
    auto* hard = Head3D(hs);
    Chan(hard, 4, 255);
    FakePreview hp;
    hp.frameTime = 1000;
    DrawEffect(hard, hp);
    CHECK(p.TransAcc().v[2].c.alpha < hp.TransAcc().v[2].c.alpha);
    // and the outermost layer is wider than the innermost
    std::vector<RecVertex> outer(p.TransAcc().v.end() - layer, p.TransAcc().v.end());
    RecColorAcc o;
    o.v = outer;
    CHECK(ConeHalfAngle(o) > ConeHalfAngle(p.TransAcc()));
}

TEST_CASE("Moving head top view fan follows zoom", "[dmx][beam]") {
    Show s;
    auto* mh = HeadTop(s, "DmxZoomChannel=\"8\" DmxZoomFrom=\"10\" DmxZoomTo=\"90\"");
    Chan(mh, 4, 255);
    Chan(mh, 8, 255);
    FakePreview p;
    p.frameTime = 1000;
    DrawEffect(mh, p);
    REQUIRE(p.TransAcc().v.size() == 3);
    const auto& t = p.TransAcc().v;
    float a1 = AngleOf(t[1].x - t[0].x, t[1].y - t[0].y);
    float a2 = AngleOf(t[2].x - t[0].x, t[2].y - t[0].y);
    float spread = std::fmod(a2 - a1 + 360.0f, 360.0f);
    CHECK(spread == Approx(90.0f).margin(0.5));
}

TEST_CASE("Moving head strobe flashes the preview beam over time", "[dmx][beam]") {
    Show s;
    auto* mh = Head3D(s, "DmxShutterChannel=\"7\" "
                         "DmxShutterRangeType0=\"Closed\" DmxShutterRangeMin0=\"0\" DmxShutterRangeMax0=\"9\" "
                         "DmxShutterRangeType1=\"Strobe\" DmxShutterRangeMin1=\"10\" DmxShutterRangeMax1=\"255\" DmxShutterRangeFrom1=\"1\" DmxShutterRangeTo1=\"30\"");
    Chan(mh, 4, 255);
    Chan(mh, 7, 255); // 30 Hz, faster than the 50 ms frames
    std::vector<size_t> sizes;
    for (uint32_t t = 1000; t <= 1200; t += 50) {
        FakePreview p;
        p.frameTime = t;
        DrawEffect(mh, p);
        sizes.push_back(p.TransAcc().v.size());
    }
    // alternate frames, so it reads as a strobe rather than a steady beam
    for (size_t i = 1; i < sizes.size(); ++i) {
        CHECK((sizes[i] == 0) != (sizes[i - 1] == 0));
    }
    // a closed value hides it on every frame
    Chan(mh, 7, 5);
    for (uint32_t t = 2000; t <= 2100; t += 50) {
        FakePreview p;
        p.frameTime = t;
        DrawEffect(mh, p);
        CHECK(p.TransAcc().v.empty());
    }
}

TEST_CASE("Advanced moving head zoom and strobe use the shared beam", "[dmx][beam]") {
    CubeFiles cube;
    Show s;
    auto* mh = As<DmxMovingHeadAdv>(s.Add(Dmx("DmxMovingHeadAdv",
        "DmxChannelCount=\"12\" DmxRedChannel=\"5\" DmxGreenChannel=\"6\" DmxBlueChannel=\"7\" DmxBeamWidth=\"4\" DmxBeamLength=\"4\" DmxBeamYOffset=\"0\" "
        "DmxZoomChannel=\"10\" DmxZoomFrom=\"4\" DmxZoomTo=\"40\" DmxShutterChannel=\"8\" "
        "DmxShutterRangeType0=\"Closed\" DmxShutterRangeMin0=\"0\" DmxShutterRangeMax0=\"9\" "
        "DmxShutterRangeType1=\"Open\" DmxShutterRangeMin1=\"10\" DmxShutterRangeMax1=\"255\"",
        "<PanMotor ChannelCoarse=\"1\" ChannelFine=\"2\"/><TiltMotor ChannelCoarse=\"3\"/>" +
            cube.Mesh("BaseMesh") + cube.Mesh("YokeMesh") + cube.Mesh("HeadMesh"))));
    Chan(mh, 5, 255);
    Chan(mh, 8, 100);
    Chan(mh, 10, 255);
    FakePreview p;
    p.frameTime = 1000;
    DrawEffect(mh, p);
    REQUIRE(p.TransAcc().v.size() == DmxBeamRenderer::CONE_SEGMENTS * 3);
    CHECK(ConeHalfAngle(p.TransAcc()) == Approx(20.0f).margin(0.1));
    Chan(mh, 8, 0);
    FakePreview p2;
    p2.frameTime = 1050;
    DrawEffect(mh, p2);
    CHECK(p2.TransAcc().v.empty());
}

TEST_CASE("Floodlight strobe range blinks the preview", "[dmx][beam]") {
    Show s;
    auto* fl = As<DmxFloodlight>(s.Add(Dmx("DmxFloodlight", "DmxChannelCount=\"5\" DmxShutterChannel=\"4\" "
                                                             "DmxShutterRangeType0=\"Strobe\" DmxShutterRangeMin0=\"0\" DmxShutterRangeMax0=\"255\" DmxShutterRangeFrom0=\"25\" DmxShutterRangeTo0=\"25\"")));
    Chan(fl, 1, 255);
    Chan(fl, 4, 128);
    int shown = 0;
    for (uint32_t t = 0; t < 400; t += 50) {
        FakePreview p;
        p.frameTime = t;
        DrawEffect(fl, p);
        shown += p.TransAcc().v.empty() ? 0 : 1;
    }
    CHECK(shown == 4);
}

TEST_CASE("Moving head beams draw as additive light and bodies do not", "[dmx][beam]") {
    // Each additive draw must cover exactly the beam's vertices in the transparent
    // accumulator, so overlapping beams add up instead of hiding each other.
    auto checkBeamOnly = [](FakePreview& p) {
        REQUIRE(!p.TransAcc().v.empty());
        size_t covered = 0;
        for (const auto& d : p.ctx.additive) {
            CHECK(d.acc == &p.TransAcc());
            covered += (size_t)d.count;
        }
        CHECK(covered == p.TransAcc().v.size());
        for (const auto& d : p.ctx.additive) {
            CHECK(d.acc != &p.SolidAcc());
        }
    };
    SECTION("3D basic head") {
        Show s;
        auto* mh = Head3D(s, "DmxFrostChannel=\"9\"");
        Chan(mh, 4, 255);
        Chan(mh, 9, 128);
        FakePreview p;
        p.frameTime = 1000;
        DrawEffect(mh, p);
        checkBeamOnly(p);
        CHECK(!p.SolidAcc().v.empty());
    }
    SECTION("top view fan") {
        Show s;
        auto* mh = HeadTop(s, "DmxFrostChannel=\"9\"");
        Chan(mh, 4, 255);
        Chan(mh, 9, 255);
        FakePreview p;
        p.frameTime = 1000;
        DrawEffect(mh, p);
        checkBeamOnly(p);
    }
    SECTION("advanced head") {
        CubeFiles cube;
        Show s;
        auto* mh = As<DmxMovingHeadAdv>(s.Add(Dmx("DmxMovingHeadAdv",
            "DmxChannelCount=\"8\" DmxRedChannel=\"5\" DmxGreenChannel=\"6\" DmxBlueChannel=\"7\" DmxBeamWidth=\"4\" DmxBeamLength=\"4\" DmxBeamYOffset=\"0\"",
            "<PanMotor ChannelCoarse=\"1\" ChannelFine=\"2\"/><TiltMotor ChannelCoarse=\"3\"/>" +
                cube.Mesh("BaseMesh") + cube.Mesh("YokeMesh") + cube.Mesh("HeadMesh"))));
        Chan(mh, 5, 255);
        FakePreview p;
        p.frameTime = 1000;
        DrawEffect(mh, p);
        checkBeamOnly(p);
    }
}
