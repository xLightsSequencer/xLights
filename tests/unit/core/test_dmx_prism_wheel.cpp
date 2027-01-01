// Moving head prisms and colour wheel extras: shared rotation ranges, prism
// slots and rotation, how a prism fans the preview beam, colour wheel split
// colours and scrolling, and how they save and load.

#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <glm/glm.hpp>
#include <pugixml.hpp>

#include "models/DMX/DmxBeamRenderer.h"
#include "models/DMX/DmxColorAbilityWheel.h"
#include "models/DMX/DmxMovingHead.h"
#include "models/DMX/DmxMovingHeadAdv.h"
#include "models/DMX/DmxPrismAbility.h"

#include "support/TempDir.h"
#include "test_dmx2_support.h"
#include "test_roundtrip_common.h"

using Catch::Approx;
using namespace dmx2;

namespace {

DmxChannelRange Rot(DmxRotationType type, int lo, int hi, float from = 0.0f, float to = 0.0f) {
    DmxChannelRange r;
    r.type = (int)type;
    r.dmx_min = lo;
    r.dmx_max = hi;
    r.phys_from = from;
    r.phys_to = to;
    return r;
}

const std::string kMotors =
    "<PanMotor ChannelCoarse=\"1\" ChannelFine=\"2\" RangeOfMotion=\"360\" MinLimit=\"-360\" MaxLimit=\"360\"/>"
    "<TiltMotor ChannelCoarse=\"3\" RangeOfMotion=\"180\"/>";

// Prism on 11 (off 0-9, 3-facet 10-19, 4-facet linear 20-29), rotation on 12
// (index 0-127 over 0-360 degrees, 1-60 rpm at 130-191).
const std::string kPrismAttrs =
    "DmxPrismChannel=\"11\" "
    "DmxPrismSlot0Name=\"Off\" DmxPrismSlot0Facets=\"0\" DmxPrismSlot0Min=\"0\" DmxPrismSlot0Max=\"9\" "
    "DmxPrismSlot1Name=\"3 Facet\" DmxPrismSlot1Facets=\"3\" DmxPrismSlot1Min=\"10\" DmxPrismSlot1Max=\"19\" "
    "DmxPrismSlot2Name=\"Linear\" DmxPrismSlot2Facets=\"4\" DmxPrismSlot2Linear=\"1\" DmxPrismSlot2Min=\"20\" DmxPrismSlot2Max=\"29\" "
    "DmxPrismRotationChannel=\"12\" "
    "DmxPrismRotation0Type=\"Index\" DmxPrismRotation0Min=\"0\" DmxPrismRotation0Max=\"127\" DmxPrismRotation0From=\"0\" DmxPrismRotation0To=\"360\" "
    "DmxPrismRotation1Type=\"Spin\" DmxPrismRotation1Min=\"130\" DmxPrismRotation1Max=\"191\" DmxPrismRotation1From=\"1\" DmxPrismRotation1To=\"60\" ";

DmxMovingHead* PrismHead(Show& s, const std::string& extra = "") {
    return As<DmxMovingHead>(s.Add(Dmx("DmxMovingHead",
        "DmxChannelCount=\"12\" DmxStyle=\"Moving Head 3D\" DmxRedChannel=\"4\" DmxGreenChannel=\"5\" DmxBlueChannel=\"6\" DmxBeamWidth=\"30\" DmxBeamLength=\"4\" " +
            kPrismAttrs + extra,
        kMotors)));
}

// A colour wheel head: wheel on 4 with white 10, red 30, green 50, blue 70.
const std::string kWheelAttrs =
    "DmxColorType=\"1\" DmxColorWheelChannel=\"4\" "
    "DmxColorWheelDMX0=\"10\" DmxColorWheelColor0=\"#FFFFFF\" DmxColorWheelDMX1=\"30\" DmxColorWheelColor1=\"#FF0000\" "
    "DmxColorWheelDMX2=\"50\" DmxColorWheelColor2=\"#00FF00\" DmxColorWheelDMX3=\"70\" DmxColorWheelColor3=\"#0000FF\" ";

DmxMovingHead* WheelHead(Show& s, const std::string& extra = "") {
    return As<DmxMovingHead>(s.Add(Dmx("DmxMovingHead",
        "DmxChannelCount=\"12\" DmxStyle=\"Moving Head 3D\" DmxBeamWidth=\"30\" DmxBeamLength=\"4\" " + kWheelAttrs + extra,
        kMotors)));
}

DmxColorAbilityWheel* WheelOf(Model* m) {
    auto* w = dynamic_cast<DmxColorAbilityWheel*>(dynamic_cast<DmxModel*>(m)->GetColorAbility());
    REQUIRE(w != nullptr);
    return w;
}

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

// Axis (apex to far-ring centre) of each plain cone in a run of CONE_SEGMENTS*3 vertex blocks.
std::vector<glm::vec3> ConeAxes(const RecColorAcc& t) {
    std::vector<glm::vec3> axes;
    const size_t block = (size_t)DmxBeamRenderer::CONE_SEGMENTS * 3;
    for (size_t start = 0; start + block <= t.v.size(); start += block) {
        glm::vec3 apex(t.v[start + 2].x, t.v[start + 2].y, t.v[start + 2].z);
        glm::vec3 centre(0.0f);
        for (int i = 0; i < DmxBeamRenderer::CONE_SEGMENTS; ++i) {
            const auto& v = t.v[start + (size_t)i * 3];
            centre += glm::vec3(v.x, v.y, v.z);
        }
        centre /= (float)DmxBeamRenderer::CONE_SEGMENTS;
        axes.push_back(glm::normalize(centre - apex));
    }
    return axes;
}

float AngleDeg(const glm::vec3& a, const glm::vec3& b) {
    return std::acos(std::clamp(glm::dot(a, b), -1.0f, 1.0f)) * 180.0f / 3.14159265f;
}

// Colours (rgb, ignoring alpha) of the vertices that carry light.
std::set<uint32_t> LitColours(const RecColorAcc& t) {
    std::set<uint32_t> out;
    for (const auto& v : t.v) {
        if (v.c.alpha > 0) {
            out.insert((uint32_t)v.c.red << 16 | (uint32_t)v.c.green << 8 | v.c.blue);
        }
    }
    return out;
}

} // namespace

// --- shared rotation ranges --------------------------------------------------

TEST_CASE("Rotation ranges index, spin and stop", "[dmx][prism]") {
    std::vector<DmxChannelRange> r = { Rot(DmxRotationType::Index, 0, 127, 0.0f, 360.0f), Rot(DmxRotationType::Stop, 128, 129),
                                       Rot(DmxRotationType::Spin, 130, 191, 1.0f, 60.0f), Rot(DmxRotationType::Spin, 192, 255, -1.0f, -60.0f) };
    auto idx = DmxRotationStateFor(r, 127);
    CHECK_FALSE(idx.spinning);
    CHECK(idx.index_deg == Approx(360.0f));
    CHECK_FALSE(DmxRotationStateFor(r, 128).spinning);
    auto spin = DmxRotationStateFor(r, 191);
    CHECK(spin.spinning);
    CHECK(spin.spin_rpm == Approx(60.0f));
    CHECK(DmxRotationStateFor(r, 255).spin_rpm == Approx(-60.0f));

    // 60 rpm turns 360 degrees a second, a 50 ms frame at a time
    float a = 0.0f;
    DmxAdvanceRotation(a, spin, 50);
    CHECK(a == Approx(18.0f));
    // a seek doesn't jump it, and an index sets it
    DmxAdvanceRotation(a, spin, 5000);
    CHECK(a == Approx(18.0f));
    DmxAdvanceRotation(a, DmxRotationStateFor(r, 64), 50);
    CHECK(a == Approx(64.0f / 127.0f * 360.0f).margin(0.01));

    CHECK(DmxRotationValue(r, 0.0f) == 0);
    CHECK(DmxRotationValue(r, 60.0f) == 191);
    CHECK(DmxRotationValue(r, -1.0f) == 192);
    CHECK(DmxRotationValue(r, 200.0f) == 191); // closest one turning that way
    CHECK(DmxRotationValue({ Rot(DmxRotationType::Spin, 0, 255, 1.0f, 60.0f) }, -5.0f) == -1);

    for (int t = 0; t < DMX_ROTATION_TYPE_COUNT; ++t) {
        CHECK(DmxRotationTypeFromName(DmxRotationTypeName((DmxRotationType)t)) == t);
    }
    CHECK(DmxRotationTypeFromName("Wobble") == -1);
}

// --- prism ability -----------------------------------------------------------

TEST_CASE("Prism slots are found by name, number or off", "[dmx][prism]") {
    Show s;
    auto* pa = PrismHead(s)->GetPrismAbility();
    REQUIRE(pa != nullptr);
    CHECK(pa->FindSlot("3 facet") == 1);
    CHECK(pa->FindSlot("3") == 2);
    CHECK(pa->FindSlot("Open") == 0);
    CHECK(pa->FindSlot("none") == 0);
    CHECK(pa->FindSlot("Moon") == -1);
    CHECK(pa->FindSlot("") == -1);
    CHECK(pa->SlotValue(1) == 14);
    CHECK(pa->SlotValue(7) == -1);
    CHECK(pa->RotationValue(30.0f) == 160);
    CHECK(pa->RotationValue(0.0f) == 0);
    CHECK(pa->SlotForValue(25) == 2);
    CHECK(pa->SlotForValue(100) == -1);
}

TEST_CASE("Prism state follows the channels and turns over time", "[dmx][prism]") {
    Show s;
    auto* mh = PrismHead(s);
    const auto* pa = mh->GetPrismAbility();
    NodeSet n;
    n.Set(11, 15);
    n.Set(12, 160); // 30 rpm
    float angle = 0.0f;
    auto st = pa->GetState(n.Nodes(), angle, 0);
    CHECK(st.facets == 3);
    CHECK(st.Active());
    CHECK_FALSE(st.linear);
    st = pa->GetState(n.Nodes(), angle, 100);
    CHECK(st.angle == Approx(18.0f).margin(0.5)); // 30 rpm = 180 degrees a second

    n.Set(11, 25);
    n.Set(12, 32); // index ~90 degrees
    st = pa->GetState(n.Nodes(), angle, 50);
    CHECK(st.facets == 4);
    CHECK(st.linear);
    CHECK(st.angle == Approx(32.0f / 127.0f * 360.0f).margin(0.01));

    n.Set(11, 5);
    CHECK_FALSE(pa->GetState(n.Nodes(), angle, 50).Active());
}

TEST_CASE("Prism channels name nodes and are checked", "[dmx][prism]") {
    Show s;
    auto* mh = PrismHead(s, "DmxPrismSlot3Name=\"Odd\" DmxPrismSlot3Facets=\"1\" DmxPrismSlot3Min=\"15\" DmxPrismSlot3Max=\"40\"");
    std::vector<std::string> names(12);
    mh->GetPrismAbility()->SetNodeNames(names);
    CHECK(names[10] == "Prism");
    CHECK(names[11] == "Prism Rotation");
    auto warn = mh->GetPrismAbility()->CheckModelSettings(mh, 12);
    auto has = [&](const std::string& what) {
        return std::any_of(warn.begin(), warn.end(), [&](const std::string& w) { return w.find(what) != std::string::npos; });
    };
    CHECK(has("has 1 facets"));
    CHECK(has("overlap"));
    CHECK(mh->GetPrismAbility()->IsValidModelSettings(12));
    CHECK_FALSE(mh->GetPrismAbility()->IsValidModelSettings(11));
    warn = mh->GetPrismAbility()->CheckModelSettings(mh, 11);
    CHECK(has("uses channel 12"));

    DmxPrismAbility none;
    none.Get().rotations.push_back(Rot(DmxRotationType::Spin, 0, 255, 1.0f, 2.0f));
    CHECK(none.CheckModelSettings(mh, 12).empty()); // not set up at all
    none.Get().channel = 3;
    warn = none.CheckModelSettings(mh, 12);
    CHECK(has("no slots"));
    CHECK(has("no rotation channel"));
}

TEST_CASE("Prisms save and load", "[dmx][prism]") {
    Show s;
    auto* mh = PrismHead(s);
    const auto& p = mh->GetPrismAbility()->Get();
    CHECK(p.channel == 11);
    REQUIRE(p.slots.size() == 3);
    CHECK(p.slots[1].facets == 3);
    CHECK(p.slots[2].linear);
    CHECK(p.rotation_channel == 12);
    REQUIRE(p.rotations.size() == 2);
    CHECK(p.rotations[1].type == (int)DmxRotationType::Spin);

    pugi::xml_document doc;
    REQUIRE(doc.load_string(rt::Ser(mh).c_str()));
    auto attrs = rt::AttrMap(doc.first_child());
    CHECK(attrs["DmxPrismChannel"] == "11");
    CHECK(attrs["DmxPrismSlot1Facets"] == "3");
    CHECK(attrs["DmxPrismSlot2Linear"] == "1");
    CHECK(attrs.count("DmxPrismSlot1Linear") == 0);
    CHECK(attrs["DmxPrismRotation1Type"] == "Spin");
    CHECK(attrs.count("DmxPrismRotationFineChannel") == 0);

    Show s2;
    auto* again = As<DmxMovingHeadAdv>(s2.Add(Dmx("DmxMovingHeadAdv", "DmxChannelCount=\"12\" " + kPrismAttrs, "")));
    const auto& p2 = again->GetPrismAbility()->Get();
    CHECK(p2.slots.size() == 3);
    CHECK(p2.rotations.size() == 2);
    CHECK(p2.rotations[0].phys_to == Approx(360.0f));

    // a head without a prism writes no prism attributes
    Show s3;
    auto* plain = As<DmxMovingHead>(s3.Add(Dmx("DmxMovingHead", "DmxChannelCount=\"12\"", kMotors)));
    REQUIRE(doc.load_string(rt::Ser(plain).c_str()));
    for (const auto& [k, v] : rt::AttrMap(doc.first_child())) {
        CHECK(k.rfind("DmxPrism", 0) != 0);
    }
}

// --- prism preview -----------------------------------------------------------

TEST_CASE("Moving head prism fans the beam into facets", "[dmx][prism]") {
    Show s;
    auto* mh = PrismHead(s);
    Chan(mh, 4, 255);
    Chan(mh, 11, 5); // no prism
    FakePreview p0;
    p0.frameTime = 1000;
    DrawEffect(mh, p0);
    auto plain = ConeAxes(p0.TransAcc());
    REQUIRE(plain.size() == 1);

    Chan(mh, 11, 15); // 3 facets
    FakePreview p;
    p.frameTime = 1050;
    DrawEffect(mh, p);
    auto axes = ConeAxes(p.TransAcc());
    REQUIRE(axes.size() == 3);
    const float spread = DmxBeamRenderer::PrismSpread(30.0f);
    for (const auto& a : axes) {
        CHECK(AngleDeg(a, plain[0]) == Approx(spread).margin(0.2));
    }
    // evenly round the ring: each pair is the same angle apart
    CHECK(AngleDeg(axes[0], axes[1]) == Approx(AngleDeg(axes[1], axes[2])).margin(0.2));
    // the facets share the light
    CHECK(p.TransAcc().v[2].c.alpha < p0.TransAcc().v[2].c.alpha);
    // and it is all light
    REQUIRE(p.ctx.additive.size() == 1);
    CHECK(p.ctx.additive[0].count == (int)p.TransAcc().v.size());

    // a linear prism lines them up on either side of the axis
    Chan(mh, 11, 25);
    FakePreview pl;
    pl.frameTime = 1100;
    DrawEffect(mh, pl);
    auto row = ConeAxes(pl.TransAcc());
    REQUIRE(row.size() == 4);
    CHECK(AngleDeg(row[0], plain[0]) == Approx(spread).margin(0.2));
    CHECK(AngleDeg(row[3], plain[0]) == Approx(spread).margin(0.2));
    CHECK(AngleDeg(row[0], row[3]) == Approx(2.0f * spread).margin(0.3));
    CHECK(AngleDeg(row[1], plain[0]) == Approx(spread / 3.0f).margin(0.2));
}

TEST_CASE("Moving head prism rotation turns the facets", "[dmx][prism]") {
    Show s;
    auto* mh = PrismHead(s);
    Chan(mh, 4, 255);
    Chan(mh, 11, 15);
    Chan(mh, 12, 160); // 30 rpm
    std::vector<glm::vec3> first;
    for (uint32_t t = 1000; t <= 1100; t += 50) {
        FakePreview p;
        p.frameTime = t;
        DrawEffect(mh, p);
        auto axes = ConeAxes(p.TransAcc());
        REQUIRE(axes.size() == 3);
        if (first.empty()) {
            first = axes;
        } else {
            // 100 ms at 30 rpm is 18 degrees round the axis: the facets moved
            CHECK(AngleDeg(axes[0], first[0]) > 1.0f);
        }
    }
}

TEST_CASE("Advanced moving head draws its prism too", "[dmx][prism]") {
    TempDir dir;
    dir.Write("cube.mtl", kCubeMtl);
    std::string obj = dir.Write("cube.obj", kCubeObj);
    auto mesh = [&](const std::string& n) { return "<" + n + " ObjFile=\"" + obj + "\"/>"; };
    Show s;
    auto* mh = As<DmxMovingHeadAdv>(s.Add(Dmx("DmxMovingHeadAdv",
        "DmxChannelCount=\"12\" DmxRedChannel=\"5\" DmxGreenChannel=\"6\" DmxBlueChannel=\"7\" DmxBeamWidth=\"10\" DmxBeamLength=\"4\" DmxBeamYOffset=\"0\" " + kPrismAttrs,
        "<PanMotor ChannelCoarse=\"1\" ChannelFine=\"2\"/><TiltMotor ChannelCoarse=\"3\"/>" + mesh("BaseMesh") + mesh("YokeMesh") + mesh("HeadMesh"))));
    Chan(mh, 5, 255);
    Chan(mh, 11, 15);
    FakePreview p;
    p.frameTime = 1000;
    DrawEffect(mh, p);
    CHECK(ConeAxes(p.TransAcc()).size() == 3);
}

// --- colour wheel extras -----------------------------------------------------

TEST_CASE("Colour wheel slot lookup keeps its three modes", "[dmx][colorwheel]") {
    DmxColorAbilityWheel w;
    w.ClearColors();
    // closest colour (no colour at 0 or 255)
    w.AddWheelColor(xlWHITE, 10);
    w.AddWheelColor(xlRED, 30);
    w.AddWheelColor(xlBLUE, 70);
    CHECK(w.SlotIndexForValue(0) == 0);
    CHECK(w.SlotIndexForValue(20) == 0);
    CHECK(w.SlotIndexForValue(21) == 1);
    CHECK(w.SlotIndexForValue(200) == 2);
    // a colour at 0: each runs up from its value (out of order on purpose)
    DmxColorAbilityWheel z;
    z.ClearColors();
    z.AddWheelColor(xlRED, 40);
    z.AddWheelColor(xlWHITE, 0);
    CHECK(z.SlotIndexForValue(39) == 1);
    CHECK(z.SlotIndexForValue(40) == 0);
    // a colour at 255: each runs down to its value
    DmxColorAbilityWheel t;
    t.ClearColors();
    t.AddWheelColor(xlRED, 100);
    t.AddWheelColor(xlBLUE, 255);
    CHECK(t.SlotIndexForValue(100) == 0);
    CHECK(t.SlotIndexForValue(101) == 1);
    DmxColorAbilityWheel e;
    e.ClearColors();
    CHECK(e.SlotIndexForValue(10) == -1);
}

TEST_CASE("Colour wheel position and look, with and without split colours", "[dmx][colorwheel]") {
    Show s;
    auto* w = WheelOf(WheelHead(s));
    CHECK(w->PositionForValue(10) == 0.0f);
    CHECK(w->PositionForValue(41) == 2.0f); // closest is green
    w->SetSplit(true);
    CHECK(w->PositionForValue(0) == 0.0f);
    CHECK(w->PositionForValue(40) == Approx(1.5f));
    CHECK(w->PositionForValue(70) == Approx(3.0f));
    CHECK(w->PositionForValue(255) == Approx(3.0f));

    auto look = w->LookAt(1.25f);
    CHECK(look.color == xlRED);
    CHECK(look.split_color == xlGREEN);
    CHECK(look.split == Approx(0.25f));
    look = w->LookAt(2.0f);
    CHECK(look.color == xlGREEN);
    CHECK(look.split == 0.0f);
    // past the last colour the wheel comes round to the first
    look = w->LookAt(3.5f);
    CHECK(look.color == xlBLUE);
    CHECK(look.split_color == xlWHITE);
    CHECK(w->LookAt(-0.5f).color == xlBLUE);
}

TEST_CASE("Colour wheel scroll ranges spin the wheel over time", "[dmx][colorwheel]") {
    Show s;
    auto* mh = WheelHead(s, "DmxColorWheelScroll0Min=\"128\" DmxColorWheelScroll0Max=\"191\" DmxColorWheelScroll0From=\"1\" DmxColorWheelScroll0To=\"60\" "
                            "DmxColorWheelScroll1Min=\"192\" DmxColorWheelScroll1Max=\"255\" DmxColorWheelScroll1From=\"-1\" DmxColorWheelScroll1To=\"-60\"");
    auto* w = WheelOf(mh);
    REQUIRE(w->GetScrolls().size() == 2);
    CHECK(w->ScrollValue(60.0f) == 191);
    CHECK(w->ScrollValue(-60.0f) == 255);
    CHECK(w->ScrollValue(0.0f) == -1);

    NodeSet n;
    n.Set(4, 191); // 60 turns a minute: a whole wheel (4 slots) a second
    float pos = 0.0f;
    auto look = w->GetLook(n.Nodes(), pos, 125);
    CHECK(pos == Approx(0.5f));
    CHECK(look.color == xlWHITE);
    CHECK(look.split_color == xlRED);
    CHECK(look.split == Approx(0.5f));
    (void)w->GetLook(n.Nodes(), pos, 200);
    CHECK(pos == Approx(1.3f));
    (void)w->GetLook(n.Nodes(), pos, 5000); // a seek doesn't jump it
    CHECK(pos == Approx(1.3f));
    n.Set(4, 255); // backwards past the first colour comes round to the last
    for (int i = 0; i < 3; ++i) {
        (void)w->GetLook(n.Nodes(), pos, 200);
    }
    CHECK(pos == Approx(2.9f).margin(0.01)); // 1.3 - 2.4 = -1.1
    // a slot value puts the wheel back on its colour
    n.Set(4, 50);
    look = w->GetLook(n.Nodes(), pos, 50);
    CHECK(pos == 2.0f);
    CHECK(look.color == xlGREEN);
    CHECK(look.split == 0.0f);
}

TEST_CASE("Colour wheel split and scroll ranges save and load", "[dmx][colorwheel]") {
    Show s;
    auto* mh = WheelHead(s, "DmxColorWheelSplit=\"1\" DmxColorWheelScroll0Min=\"128\" DmxColorWheelScroll0Max=\"255\" DmxColorWheelScroll0From=\"1\" DmxColorWheelScroll0To=\"30\"");
    auto* w = WheelOf(mh);
    CHECK(w->IsSplit());
    REQUIRE(w->GetScrolls().size() == 1);
    CHECK(w->GetScrolls()[0].type == (int)DmxRotationType::Spin);
    CHECK(w->GetScrolls()[0].phys_to == Approx(30.0f));
    pugi::xml_document doc;
    REQUIRE(doc.load_string(rt::Ser(mh).c_str()));
    auto attrs = rt::AttrMap(doc.first_child());
    CHECK(attrs["DmxColorWheelSplit"] == "1");
    CHECK(attrs["DmxColorWheelScroll0Min"] == "128");
    CHECK(attrs["DmxColorWheelScroll0To"] == "30");

    Show s2;
    auto* again = WheelOf(s2.Add(rt::Ser(mh)));
    CHECK(again->IsSplit());
    CHECK(again->GetScrolls().size() == 1);

    // an ordinary wheel writes neither
    Show s3;
    REQUIRE(doc.load_string(rt::Ser(WheelHead(s3)).c_str()));
    attrs = rt::AttrMap(doc.first_child());
    CHECK(attrs.count("DmxColorWheelSplit") == 0);
    CHECK(attrs.count("DmxColorWheelScroll0Min") == 0);
}

TEST_CASE("Colour wheel moving heads dim the preview beam once", "[dmx][colorwheel]") {
    TempDir dir;
    dir.Write("cube.mtl", kCubeMtl);
    std::string obj = dir.Write("cube.obj", kCubeObj);
    auto mesh = [&](const std::string& n) { return "<" + n + " ObjFile=\"" + obj + "\"/>"; };
    auto beam = [&](const std::string& type, const std::string& dimmers, int wheelValue) {
        Show s;
        auto* mh = s.Add(Dmx(type, "DmxChannelCount=\"12\" DmxStyle=\"Moving Head 3D\" DmxBeamWidth=\"30\" DmxBeamLength=\"4\" " + kWheelAttrs + dimmers,
                             kMotors + (type == "DmxMovingHeadAdv" ? mesh("BaseMesh") + mesh("YokeMesh") + mesh("HeadMesh") : "")));
        Chan(mh, 4, wheelValue);
        Chan(mh, 9, 128);
        FakePreview p;
        p.frameTime = 1000;
        DrawEffect(mh, p);
        REQUIRE(p.TransAcc().v.size() == (size_t)DmxBeamRenderer::CONE_SEGMENTS * 3);
        return p.TransAcc().v[2].c;
    };
    for (const std::string type : { "DmxMovingHead", "DmxMovingHeadAdv" }) {
        INFO(type);
        // the wheel and the head can each name the dimmer channel; naming it in both must not dim twice
        for (const std::string dimmers : { "DmxDimmerChannel=\"9\" MhDimmerChannel=\"9\"", "DmxDimmerChannel=\"9\"", "MhDimmerChannel=\"9\"" }) {
            INFO(dimmers);
            CHECK((int)beam(type, dimmers, 10).green == Approx(128).margin(1));
            CHECK((int)beam(type, dimmers, 30).red == Approx(128).margin(1));
        }
        CHECK(beam(type, "", 10) == xlWHITE);
    }
}

TEST_CASE("Moving head preview splits the beam between two wheel colours", "[dmx][colorwheel]") {
    Show s;
    auto* mh = WheelHead(s, "DmxColorWheelSplit=\"1\"");
    Chan(mh, 4, 30); // on red
    FakePreview p;
    p.frameTime = 1000;
    DrawEffect(mh, p);
    CHECK(p.TransAcc().v.size() == (size_t)DmxBeamRenderer::CONE_SEGMENTS * 3);
    CHECK(LitColours(p.TransAcc()) == std::set<uint32_t>{ 0xFF0000u });

    Chan(mh, 4, 40); // half red, half green
    FakePreview ps;
    ps.frameTime = 1050;
    DrawEffect(mh, ps);
    // two halves, drawn as rays only: a split with no gobo projects no hard-edged disc
    CHECK(ps.TransAcc().v.size() == 2u * (size_t)DmxBeamRenderer::RAY_VERTICES);
    CHECK(LitColours(ps.TransAcc()) == std::set<uint32_t>{ 0xFF0000u, 0x00FF00u });

    // without split colours the same value is simply the closest colour
    Show s2;
    auto* plain = WheelHead(s2);
    Chan(plain, 4, 41);
    FakePreview pp;
    pp.frameTime = 1000;
    DrawEffect(plain, pp);
    CHECK(LitColours(pp.TransAcc()) == std::set<uint32_t>{ 0x00FF00u });
}

TEST_CASE("Moving head preview scrolls the colour wheel", "[dmx][colorwheel]") {
    Show s;
    auto* mh = WheelHead(s, "DmxColorWheelScroll0Min=\"128\" DmxColorWheelScroll0Max=\"255\" DmxColorWheelScroll0From=\"60\" DmxColorWheelScroll0To=\"60\"");
    Chan(mh, 4, 200);
    std::set<uint32_t> seen;
    for (uint32_t t = 1000; t <= 2000; t += 50) {
        FakePreview p;
        p.frameTime = t;
        DrawEffect(mh, p);
        auto lit = LitColours(p.TransAcc());
        seen.insert(lit.begin(), lit.end());
    }
    // a whole turn in a second passes every colour
    CHECK(seen.count(0xFFFFFFu) == 1);
    CHECK(seen.count(0xFF0000u) == 1);
    CHECK(seen.count(0x00FF00u) == 1);
    CHECK(seen.count(0x0000FFu) == 1);
}

// --- 16 bit rotation ---------------------------------------------------------

TEST_CASE("Rotation ranges read and write 16 bits with a fine channel", "[dmx][prism]") {
    std::vector<DmxChannelRange> r = { Rot(DmxRotationType::Index, 0, 127, 0.0f, 360.0f), Rot(DmxRotationType::Stop, 128, 129),
                                       Rot(DmxRotationType::Spin, 130, 191, 1.0f, 60.0f) };
    // the fine channel moves within one coarse step
    CHECK(DmxRotationStateFor(r, 64, 255).index_deg > DmxRotationStateFor(r, 64, 0).index_deg);
    CHECK(DmxRotationStateFor(r, 64, 255).index_deg - DmxRotationStateFor(r, 64, 0).index_deg ==
          Approx(255.0f / (128.0f * 256.0f - 1.0f) * 360.0f).margin(0.01));
    // the range runs from its min.0 to its max.255
    CHECK(DmxRotationStateFor(r, 127, 255).index_deg == Approx(360.0f));
    CHECK(DmxRotationStateFor(r, 130, 0).spin_rpm == Approx(1.0f));
    CHECK(DmxRotationStateFor(r, 191, 255).spin_rpm == Approx(60.0f));
    // without one, the same as before
    CHECK(DmxRotationStateFor(r, 64).index_deg == Approx(64.0f / 127.0f * 360.0f));

    for (float rpm : { 1.0f, 7.5f, 30.0f, 59.9f }) {
        int v = DmxRotationValue16(r, rpm);
        REQUIRE(v >= 0);
        CHECK(DmxRotationStateFor(r, v >> 8, v & 0xFF).spin_rpm == Approx(rpm).margin(0.005));
        // the coarse byte is within a step of the 8 bit value
        CHECK(std::abs((v >> 8) - DmxRotationValue(r, rpm)) <= 1);
    }
    CHECK(DmxRotationValue16(r, 0.0f) == 0);                     // stopped at index 0
    CHECK(DmxRotationValue16({ Rot(DmxRotationType::Stop, 128, 129), Rot(DmxRotationType::Spin, 130, 191, 1.0f, 60.0f) }, 0.0f) == 128 * 256);
    CHECK(DmxRotationValue16({ Rot(DmxRotationType::Spin, 0, 255, 1.0f, 60.0f) }, -5.0f) == -1);
}

TEST_CASE("Prism rotation reads its fine channel", "[dmx][prism]") {
    Show s;
    auto* mh = PrismHead(s, "DmxPrismRotationFineChannel=\"10\" ");
    const auto* pa = mh->GetPrismAbility();
    CHECK(pa->RotationValue16(30.0f) >> 8 == 160);
    NodeSet n;
    n.Set(11, 15);
    n.Set(12, 64);
    float angle = 0.0f;
    float a0 = pa->GetState(n.Nodes(), angle, 0).angle;
    n.Set(10, 255);
    float a1 = pa->GetState(n.Nodes(), angle, 0).angle;
    CHECK(a1 - a0 == Approx(255.0f / (128.0f * 256.0f - 1.0f) * 360.0f).margin(0.01));
}

// --- flat (2D) views ---------------------------------------------------------

namespace {

DmxMovingHead* FlatHead(Show& s, const std::string& extra) {
    return As<DmxMovingHead>(s.Add(Dmx("DmxMovingHead",
        "DmxChannelCount=\"12\" DmxStyle=\"Moving Head Top\" DmxBeamWidth=\"30\" DmxBeamLength=\"4\" " + extra,
        kMotors)));
}

const std::string kRgb = "DmxRedChannel=\"4\" DmxGreenChannel=\"5\" DmxBlueChannel=\"6\" ";

// Direction (degrees) of each slice of a flat beam, from its apex to the middle of its far edge.
std::vector<float> SliceDirections(const RecColorAcc& t) {
    std::vector<float> out;
    for (size_t i = 0; i + 2 < t.v.size(); i += 3) {
        out.push_back(AngleOf((t.v[i + 1].x + t.v[i + 2].x) / 2.0f, (t.v[i + 1].y + t.v[i + 2].y) / 2.0f));
    }
    return out;
}

} // namespace

TEST_CASE("Flat moving head views fan a prism's facets across the plane", "[dmx][prism]") {
    Show s;
    auto* mh = FlatHead(s, kRgb + kPrismAttrs);
    Chan(mh, 4, 255);
    Chan(mh, 11, 5);
    FakePreview p0;
    p0.frameTime = 1000;
    DrawEffect(mh, p0);
    REQUIRE(p0.TransAcc().v.size() == 3); // a plain fan
    const float dir = SliceDirections(p0.TransAcc())[0];

    Chan(mh, 11, 15); // 3 facets, index 0
    FakePreview p;
    p.frameTime = 1050;
    DrawEffect(mh, p);
    REQUIRE(p.TransAcc().v.size() == 3u * DmxBeamRenderer::FLAT_SLICES * 3u);
    auto d = SliceDirections(p.TransAcc());
    const float spread = DmxBeamRenderer::PrismSpread(30.0f);
    // each facet's middle slice: the first leans the full spread, the other two
    // (120 degrees round the ring) half of it the other way
    auto mid = [&](int k) { return (d[(size_t)k * DmxBeamRenderer::FLAT_SLICES + DmxBeamRenderer::FLAT_SLICES / 2] +
                                    d[(size_t)k * DmxBeamRenderer::FLAT_SLICES + DmxBeamRenderer::FLAT_SLICES / 2 - 1]) / 2.0f; };
    auto off = [&](float a) { float x = std::fmod(a - dir + 540.0f, 360.0f) - 180.0f; return x; };
    CHECK(off(mid(0)) == Approx(spread).margin(0.2));
    CHECK(off(mid(1)) == Approx(-spread / 2.0f).margin(0.2));
    CHECK(off(mid(2)) == Approx(-spread / 2.0f).margin(0.2));
    // sharing the light
    CHECK(p.TransAcc().v[0].c.alpha < p0.TransAcc().v[0].c.alpha);
}

TEST_CASE("Flat moving head views show a gobo and a split", "[dmx][gobo][colorwheel]") {
    Show s;
    auto* mh = FlatHead(s, kRgb + "DmxGobo1Channel=\"7\" DmxGobo1Slot0Name=\"Open\" DmxGobo1Slot0Image=\"builtin:Open\" DmxGobo1Slot0Min=\"0\" DmxGobo1Slot0Max=\"9\" "
                                  "DmxGobo1Slot1Name=\"Dots\" DmxGobo1Slot1Image=\"builtin:Dots\" DmxGobo1Slot1Min=\"10\" DmxGobo1Slot1Max=\"19\" ");
    Chan(mh, 4, 255);
    Chan(mh, 5, 255);
    Chan(mh, 6, 255);
    Chan(mh, 7, 15);
    FakePreview p;
    p.frameTime = 1000;
    DrawEffect(mh, p);
    const auto& v = p.TransAcc().v;
    REQUIRE_FALSE(v.empty());
    REQUIRE(v.size() <= 3u * DmxBeamRenderer::FLAT_SLICES);
    // the dots let different amounts through along different lines
    std::set<int> alphas;
    for (size_t i = 0; i < v.size(); i += 3) {
        alphas.insert(v[i].c.alpha);
    }
    CHECK(alphas.size() > 2);
    Chan(mh, 7, 5); // open: a plain fan again
    FakePreview po;
    po.frameTime = 1050;
    DrawEffect(mh, po);
    CHECK(po.TransAcc().v.size() == 3);

    // a split shows both colours, side by side
    Show s2;
    auto* wh = FlatHead(s2, kWheelAttrs + "DmxColorWheelSplit=\"1\" ");
    Chan(wh, 4, 40); // half red, half green
    FakePreview ps;
    ps.frameTime = 1000;
    DrawEffect(wh, ps);
    CHECK(LitColours(ps.TransAcc()) == std::set<uint32_t>{ 0xFF0000u, 0x00FF00u });
    // each colour keeps to its own side of the beam
    auto d = SliceDirections(ps.TransAcc());
    int full = 0;
    for (size_t i = 0; i < d.size(); ++i) {
        full = std::max(full, (int)ps.TransAcc().v[i * 3].c.alpha);
    }
    float red_max = -1000.0f, green_min = 1000.0f;
    for (size_t i = 0; i < d.size(); ++i) {
        const auto& c = ps.TransAcc().v[i * 3].c;
        if (c.alpha * 2 <= full) {
            continue; // the soft edge between them
        }
        float a = std::fmod(d[i] - d[0] + 540.0f, 360.0f) - 180.0f;
        if (c.red == 255) {
            red_max = std::max(red_max, a);
        } else {
            green_min = std::min(green_min, a);
        }
    }
    CHECK(red_max < green_min);
}

