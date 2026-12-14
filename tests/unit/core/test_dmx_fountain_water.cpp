/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// Fountain water: quadratic air drag, pump rise/fall/jump, mid-air bursts
// where falling water meets a rising jet, and the head arrangements.

#include <algorithm>
#include <cmath>
#include <functional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "XmlSerializer/XmlSerializer.h"
#include "models/DMX/DmxFountain.h"
#include "models/DMX/EmitterPhysics.h"

#include "test_dmx2_support.h"

using Catch::Approx;
using namespace dmx2;
using namespace EmitterPhysics;

namespace {

constexpr float kDrag = DmxFountain::kSprayDrag;

// Straight-up flight with quadratic drag, integrated in small steps.
struct Numeric {
    float y = 0.0f;
    float v = 0.0f;
};
Numeric Integrate(float vy, float k, float t) {
    Numeric s{ 0.0f, vy };
    constexpr double dt = 1e-5;
    for (double a = 0.0; a < t; a += dt) {
        const double drag = k * s.v * std::abs(s.v);
        s.v += (float)((-kGravity - drag) * dt);
        s.y += (float)(s.v * dt);
    }
    return s;
}

// Feeds a jet that leaves the nozzle at vy(t) into a tracker every 20 ms and
// returns the bursts.
std::vector<JetCollisions::Burst> RunJet(double untilS, const std::function<float(double)>& vy) {
    JetCollisions jc;
    std::vector<JetCollisions::Burst> out;
    for (int k = 0; k * 0.02 <= untilS; ++k) {
        const double t = k * 0.02;
        jc.Step(t, vy(t), kDrag);
        for (const auto& b : jc.TakeBursts()) {
            out.push_back(b);
        }
    }
    return out;
}

std::string Serialize(const Model* m) {
    pugi::xml_document doc;
    XmlSerializingVisitor v(&doc);
    m->Accept(v);
    std::ostringstream os;
    doc.save(os, "", pugi::format_raw);
    return os.str();
}

} // namespace

TEST_CASE("Water with drag reaches the requested height and falls slower than it rose", "[dmx][fountain][water]") {
    for (float h : { 0.5f, 3.0f, 10.0f }) {
        const float v = QuadLaunchSpeed(h, kDrag);
        CHECK(v > LaunchSpeed(h)); // drag needs a faster launch
        CHECK(QuadApexHeight(v, kDrag) == Approx(h).epsilon(1e-4));
        const float apexT = QuadApexTime(v, kDrag);
        CHECK(QuadHeightAt(v, kDrag, apexT) == Approx(h).epsilon(1e-4));
        CHECK(QuadVelocityAt(v, kDrag, apexT) == Approx(0.0f).margin(1e-3));
        const float flight = QuadFlightTime(v, kDrag);
        CHECK(flight > 2.0f * apexT); // the fall is the slower half
        CHECK(QuadHeightAt(v, kDrag, flight) == Approx(0.0f).margin(1e-3 * h));
        // Continuous across the apex.
        CHECK(QuadHeightAt(v, kDrag, apexT - 1e-3f) == Approx(QuadHeightAt(v, kDrag, apexT + 1e-3f)).margin(1e-4));
    }
}

TEST_CASE("Water drag closed forms match a numerical integration", "[dmx][fountain][water]") {
    const float v = QuadLaunchSpeed(4.0f, kDrag);
    for (float t : { 0.2f, 0.6f, 1.0f, 1.6f, 2.0f }) {
        const Numeric n = Integrate(v, kDrag, t);
        CHECK(QuadHeightAt(v, kDrag, t) == Approx(n.y).margin(2e-3));
        CHECK(QuadVelocityAt(v, kDrag, t) == Approx(n.v).margin(2e-3));
    }
    // Launched downward it only falls.
    CHECK(QuadHeightAt(-2.0f, kDrag, 0.5f) == Approx(Integrate(-2.0f, kDrag, 0.5f).y).margin(2e-3));
}

TEST_CASE("Without drag the water forms are the drag-free ones", "[dmx][fountain][water]") {
    const float v = LaunchSpeed(2.0f);
    CHECK(QuadLaunchSpeed(2.0f, 0.0f) == Approx(v));
    CHECK(QuadFlightTime(v, 0.0f) == Approx(FlightTime(2.0f)));
    CHECK(QuadHeightAt(v, 0.0f, 0.3f) == Approx(HeightAt(v, 0.3f)));
    CHECK(QuadDistanceAt(3.0f, 0.0f, 0.5f) == Approx(1.5f));
}

TEST_CASE("Sideways drag slows water without turning it back", "[dmx][fountain][water]") {
    const float d1 = QuadDistanceAt(5.0f, kDrag, 1.0f);
    const float d2 = QuadDistanceAt(5.0f, kDrag, 2.0f);
    CHECK(d1 < 5.0f);
    CHECK(d2 > d1);
    CHECK(d2 - d1 < d1);
    CHECK(QuadDistanceAt(-5.0f, kDrag, 1.0f) == Approx(-d1));
}

TEST_CASE("A pump can drop at once, rise slowly and jump before ramping", "[dmx][fountain][water]") {
    // Rising over 1000 ms for the full range, falling at once.
    CHECK(SlewAxis(1.0f, 0.2f, 20.0, 1000.0f, 0.0f, 0.0f) == Approx(0.2f));
    CHECK(SlewAxis(0.2f, 1.0f, 100.0, 1000.0f, 0.0f, 0.0f) == Approx(0.3f));
    // A 60% jump: straight to 0.6, then the ramp.
    CHECK(SlewAxis(0.0f, 1.0f, 0.0, 1000.0f, 0.0f, 0.6f) == Approx(0.6f));
    CHECK(SlewAxis(0.0f, 1.0f, 100.0, 1000.0f, 0.0f, 0.6f) == Approx(0.7f));
    // ... but never past the target, and not when already above it.
    CHECK(SlewAxis(0.0f, 0.4f, 0.0, 1000.0f, 0.0f, 0.6f) == Approx(0.4f));
    CHECK(SlewAxis(0.7f, 1.0f, 100.0, 1000.0f, 0.0f, 0.6f) == Approx(0.8f));
    // A slow fall when asked for.
    CHECK(SlewAxis(1.0f, 0.0f, 250.0, 1000.0f, 500.0f, 0.6f) == Approx(0.5f));

    // Through a head's history: the jump and the instant fall show between
    // frames.
    EmitterSlew slew(EmitterAxes{ 1000.0f, 0.0f, 0.0f, 0.0f, 0.0f });
    slew.fall[kAxisHeight] = 0.0f;
    slew.jump[kAxisHeight] = 0.5f;
    EmitterHistory h;
    const xlColor c(255, 255, 255);
    h.Advance(0, EmitterAxes{ 0.0f, 0.5f, 0.5f, 1.0f, 0.0f }, true, c, slew, 3000);
    h.Advance(50, EmitterAxes{ 1.0f, 0.5f, 0.5f, 1.0f, 0.0f }, true, c, slew, 3000);
    h.Advance(100, EmitterAxes{ 0.0f, 0.5f, 0.5f, 1.0f, 0.0f }, true, c, slew, 3000);
    EmitterAxes cmd;
    bool on = false;
    xlColor col;
    REQUIRE(h.StateAt(60.0, slew, cmd, on, col));
    CHECK(cmd[kAxisHeight] == Approx(0.51f));
    REQUIRE(h.StateAt(101.0, slew, cmd, on, col));
    CHECK(cmd[kAxisHeight] == Approx(0.0f));
}

TEST_CASE("A steady jet never bursts", "[dmx][fountain][water]") {
    const float v = QuadLaunchSpeed(3.0f, kDrag);
    CHECK(RunJet(6.0, [&](double) { return v; }).empty());
}

TEST_CASE("Water falling onto a jet that rises again bursts", "[dmx][fountain][water]") {
    const float high = QuadLaunchSpeed(3.0f, kDrag);
    const float low = QuadLaunchSpeed(0.3f, kDrag);
    // Full for 2 s, a quick dip, then full again: the new water rises into
    // the water still falling from the first jet.
    const auto bursts = RunJet(5.0, [&](double t) { return t < 2.0 || t >= 2.3 ? high : low; });
    REQUIRE(bursts.size() == 1);
    CHECK(bursts[0].tS > 2.3);
    CHECK(bursts[0].tS < 3.5);
    CHECK(bursts[0].heightM > 0.1f);
    CHECK(bursts[0].heightM < 3.0f);
    CHECK(bursts[0].closing >= JetCollisions::kMinBurstSpeed);

    // The same dip with the pump left low afterwards: the falling water
    // just lands on the small jet, which isn't rising, so it merges.
    CHECK(RunJet(5.0, [&](double t) { return t < 2.0 ? high : low; }).empty());
    // A pump turned off and left off: nothing for the water to meet.
    CHECK(RunJet(5.0, [&](double t) { return t < 2.0 ? high : 0.0f; }).empty());
}

TEST_CASE("A jet restarted under its own falling water meets it higher the stronger it comes back", "[dmx][fountain][water]") {
    const float high = QuadLaunchSpeed(3.0f, kDrag);
    const float mid = QuadLaunchSpeed(1.0f, kDrag);
    const auto hard = RunJet(5.0, [&](double t) { return t < 2.0 || t >= 2.4 ? high : 0.0f; });
    const auto soft = RunJet(5.0, [&](double t) { return t < 2.0 || t >= 2.4 ? mid : 0.0f; });
    REQUIRE(hard.size() == 1);
    REQUIRE(soft.size() == 1);
    CHECK(hard[0].heightM > soft[0].heightM + 1.0f);
    CHECK(hard[0].heightM < 3.0f);
    CHECK(soft[0].heightM < 1.0f);
}

TEST_CASE("Burst spray flies out round the burst and comes down", "[dmx][fountain][water]") {
    JetCollisions::Burst b;
    b.heightM = 1.0f;
    b.closing = 6.0f;
    b.id = 7;
    float maxR = 0.0f;
    std::set<int> quarters;
    for (int d = 0; d < DmxFountain::BurstDrops(b.closing); ++d) {
        Vec3 o;
        REQUIRE(DmxFountain::BurstDropOffset(b, d, 0.2f, kDrag, o));
        maxR = std::max(maxR, std::hypot(o.x, o.z));
        quarters.insert((o.x >= 0 ? 1 : 0) + (o.z >= 0 ? 2 : 0));
        Vec3 again;
        REQUIRE(DmxFountain::BurstDropOffset(b, d, 0.2f, kDrag, again));
        CHECK(again.x == o.x); // the same drop in the same place on a redraw
    }
    CHECK(quarters.size() == 4);
    CHECK(maxR > 0.2f);
    Vec3 o;
    CHECK_FALSE(DmxFountain::BurstDropOffset(b, 0, DmxFountain::kBurstS, kDrag, o));
    CHECK(DmxFountain::BurstDrops(20.0f) > DmxFountain::BurstDrops(2.0f));
}

TEST_CASE("The fountain preview shows a burst when a jet comes back up into its falling water", "[dmx][fountain][water][preview]") {
    // Points off the jet's axis high up can only be burst spray: the jet is
    // a 1 degree spray, and the basin splash stays well below 1.6 m.
    auto offAxis = [](bool dip) {
        Show s;
        auto* f = As<DmxFountain>(s.Add(Dmx("DmxFountain", "EmitterHeads=\"1\" FountainColor=\"0\" EmitterMaxHeight=\"3\" "
                                                           "EmitterResponse=\"0\" EmitterSprayAngle=\"1\" FountainSplash=\"1\"")));
        int most = 0;
        for (uint32_t ms = 0; ms <= 3500; ms += 25) {
            Chan(f, 1, dip && ms >= 2000 && ms < 2300 ? 20 : 255);
            FakePreview p;
            p.frameTime = ms;
            DrawEffect(f, p);
            int n = 0;
            for (const auto& v : p.TransAcc().v) {
                // The box is square: unit-box units are metres / 3.
                if (std::abs(v.x) * 3.0f > 0.2f && (v.y + 0.47f) * 3.0f > 1.6f) {
                    ++n;
                }
            }
            most = std::max(most, n);
        }
        return most;
    };
    CHECK(offAxis(false) == 0);
    CHECK(offAxis(true) > 5);
}

TEST_CASE("Fountain pump settings survive a save and load", "[dmx][fountain][water]") {
    Show s;
    auto* f = As<DmxFountain>(s.Add(Dmx("DmxFountain", "EmitterHeads=\"5\" EmitterArrangement=\"2\" FountainFallResponse=\"300\" "
                                                       "FountainInstantRise=\"0.4\" FountainPumpDelay=\"40\" FountainCenterHeight=\"6\" "
                                                       "EmitterReverseNumbering=\"1\" EmitterPool=\"1\"")));
    CHECK(f->GetFallResponseMs() == 300);
    CHECK(f->GetInstantRise() == Approx(0.4f));
    CHECK(f->GetPumpDelayMs() == 40);
    CHECK(f->GetCenterMaxHeight() == Approx(6.0f));
    CHECK(f->GetArrangement() == DmxEmitter::Arrangement::RingCenter);
    CHECK(f->GetReverseNumbering());
    CHECK(f->GetDrawPool());

    const std::string xml = Serialize(f);
    Show s2;
    auto* back = As<DmxFountain>(s2.Add(xml));
    CHECK(back->GetFallResponseMs() == 300);
    CHECK(back->GetInstantRise() == Approx(0.4f));
    CHECK(back->GetPumpDelayMs() == 40);
    CHECK(back->GetCenterMaxHeight() == Approx(6.0f));
    CHECK(back->GetArrangement() == DmxEmitter::Arrangement::RingCenter);
    CHECK(back->GetReverseNumbering());
    CHECK(back->GetDrawPool());

    // Older files: instant fall, no jump or delay, no centre height, the
    // first arrangements only; unknown arrangements fall back to a line.
    auto* old = As<DmxFountain>(s.Add(Dmx("DmxFountain", "EmitterHeads=\"3\" EmitterArrangement=\"9\"")));
    CHECK(old->GetFallResponseMs() == 0);
    CHECK(old->GetInstantRise() == 0.0f);
    CHECK(old->GetPumpDelayMs() == 0);
    CHECK(old->GetCenterMaxHeight() == 0.0f);
    CHECK(old->GetArrangement() == DmxEmitter::Arrangement::Line);
    CHECK_FALSE(old->GetReverseNumbering());
    CHECK_FALSE(old->GetDrawPool());
}

TEST_CASE("Ring with center puts the last nozzle in the middle with its own height", "[dmx][fountain][arrangement]") {
    Show s;
    auto* f = As<DmxFountain>(s.Add(Dmx("DmxFountain", "EmitterHeads=\"5\" EmitterArrangement=\"2\" EmitterMaxHeight=\"2\" FountainCenterHeight=\"5\"")));
    float x, z;
    for (int i = 0; i < 4; ++i) {
        f->GetHeadPosition(i, x, z);
        CHECK(std::hypot(x, z) == Approx(0.45f));
        CHECK_FALSE(f->IsCenterHead(i));
        CHECK(f->GetHeadMaxHeight(i) == Approx(2.0f));
    }
    // Four on the ring, a quarter turn apart.
    f->GetHeadPosition(1, x, z);
    CHECK(x == Approx(0.0f).margin(1e-5));
    CHECK(z == Approx(0.45f));
    f->GetHeadPosition(4, x, z);
    CHECK(x == 0.0f);
    CHECK(z == 0.0f);
    CHECK(f->IsCenterHead(4));
    CHECK(f->GetHeadMaxHeight(4) == Approx(5.0f));
    CHECK(f->GetBoxHeight() == Approx(5.0f));

    // 0 follows Max Height; other arrangements have no middle nozzle.
    f->SetCenterMaxHeight(0.0f);
    CHECK(f->GetHeadMaxHeight(4) == Approx(2.0f));
    CHECK(f->GetBoxHeight() == Approx(2.0f));
    f->SetCenterMaxHeight(5.0f);
    f->SetArrangement(DmxEmitter::Arrangement::Ring);
    CHECK_FALSE(f->IsCenterHead(4));
    CHECK(f->GetHeadMaxHeight(4) == Approx(2.0f));
    CHECK(f->GetBoxHeight() == Approx(2.0f));
}

TEST_CASE("Square nozzles go round the edge from the middle of the front", "[dmx][fountain][arrangement]") {
    Show s;
    auto* f = As<DmxFountain>(s.Add(Dmx("DmxFountain", "EmitterHeads=\"8\" EmitterArrangement=\"3\"")));
    std::vector<std::pair<float, float>> want = { { 0.0f, 0.45f }, { -0.45f, 0.45f }, { -0.45f, 0.0f }, { -0.45f, -0.45f },
                                                  { 0.0f, -0.45f }, { 0.45f, -0.45f }, { 0.45f, 0.0f }, { 0.45f, 0.45f } };
    for (int i = 0; i < 8; ++i) {
        float x, z;
        f->GetHeadPosition(i, x, z);
        CHECK(x == Approx(want[i].first).margin(1e-5));
        CHECK(z == Approx(want[i].second).margin(1e-5));
    }
    // Reversed: the same places, mirrored left to right.
    f->SetReverseNumbering(true);
    float x, z;
    f->GetHeadPosition(1, x, z);
    CHECK(x == Approx(0.45f));
    CHECK(z == Approx(0.45f));
}

TEST_CASE("Grid nozzles fill rows front to back with a short last row centred", "[dmx][fountain][arrangement]") {
    Show s;
    auto* f = As<DmxFountain>(s.Add(Dmx("DmxFountain", "EmitterHeads=\"5\" EmitterArrangement=\"4\"")));
    // 5 heads: 3 columns, 2 rows; the back row has 2, centred.
    std::vector<std::pair<float, float>> got;
    for (int i = 0; i < 5; ++i) {
        float x, z;
        f->GetHeadPosition(i, x, z);
        got.emplace_back(x, z);
    }
    CHECK(got[0].second == Approx(0.25f));
    CHECK(got[2].second == Approx(0.25f));
    CHECK(got[3].second == Approx(-0.25f));
    CHECK(got[0].first == Approx(-1.0f / 3.0f));
    CHECK(got[1].first == Approx(0.0f).margin(1e-6));
    CHECK(got[2].first == Approx(1.0f / 3.0f));
    CHECK(got[3].first == Approx(-1.0f / 6.0f));
    CHECK(got[4].first == Approx(1.0f / 6.0f));
}

TEST_CASE("Rings number clockwise from above unless reversed", "[dmx][fountain][arrangement]") {
    Show s;
    auto* f = As<DmxFountain>(s.Add(Dmx("DmxFountain", "EmitterHeads=\"4\" EmitterArrangement=\"1\"")));
    float x, z;
    f->GetHeadPosition(1, x, z);
    CHECK(z == Approx(0.45f)); // second head toward the front
    f->SetReverseNumbering(true);
    f->GetHeadPosition(1, x, z);
    CHECK(z == Approx(-0.45f));
    // A line reversed runs right to left.
    f->SetArrangement(DmxEmitter::Arrangement::Line);
    f->GetHeadPosition(0, x, z);
    CHECK(x > 0.0f);
}

TEST_CASE("Aimed outward, a ring's middle nozzle stays upright", "[dmx][fountain][arrangement]") {
    Show s;
    auto* f = As<DmxFountain>(s.Add(Dmx("DmxFountain", "EmitterHeads=\"5\" EmitterArrangement=\"2\" EmitterAimPattern=\"1\" EmitterFixedTilt=\"30\"")));
    REQUIRE(f->GetAimPattern() == DmxEmitter::AimPattern::Outward);
    const Vec3 mid = f->GetAimDirection(4, 0.5f, 0.5f);
    CHECK(mid.y == Approx(1.0f));
    const Vec3 edge = f->GetAimDirection(0, 0.5f, 0.5f);
    CHECK(edge.y == Approx(std::cos(30.0f * 3.14159265f / 180.0f)));
    CHECK(edge.x > 0.0f); // head 0 sits at +x and leans out
}

TEST_CASE("The pool is drawn under the nozzles only when asked for", "[dmx][fountain][arrangement]") {
    auto poolTris = [](const std::string& attrs) {
        Show s;
        Model* m = s.Add(Dmx("DmxFountain", "EmitterHeads=\"4\" " + attrs));
        FakePreview p;
        DrawLayout(m, p);
        int n = 0;
        for (const auto& v : p.TransAcc().v) {
            n += std::abs(v.y + 0.505f) < 1e-4f ? 1 : 0;
        }
        return n;
    };
    CHECK(poolTris("EmitterArrangement=\"1\"") == 0);
    CHECK(poolTris("EmitterArrangement=\"1\" EmitterPool=\"1\"") > 3);
    CHECK(poolTris("EmitterArrangement=\"4\" EmitterPool=\"1\"") == 6);
}

TEST_CASE("The fountain preview follows its pump fall, instant rise and delay", "[dmx][fountain][water][preview]") {
    // A 45 degree jet, 2 m at full, no splash: water near the nozzle is water
    // that has just left it (falling water lands about 2 m out).
    auto run = [](const std::string& attrs, uint32_t untilMs, const std::function<uint8_t(uint32_t)>& value) {
        Show s;
        auto* f = As<DmxFountain>(s.Add(Dmx("DmxFountain", "EmitterHeads=\"1\" FountainColor=\"0\" EmitterFixedTilt=\"45\" EmitterMaxHeight=\"2\" "
                                                           "EmitterSprayAngle=\"1\" FountainSplash=\"0\" " + attrs)));
        FakePreview last;
        for (uint32_t ms = 0; ms <= untilMs; ms += 50) {
            Chan(f, 1, value(ms));
            FakePreview p;
            p.frameTime = ms;
            DrawEffect(f, p);
            if (ms == untilMs) {
                last.TransAcc().v = p.TransAcc().v;
            }
        }
        struct Seen {
            int nearNozzle = 0;
            float top = -1.0f;
        } seen;
        for (const auto& v : last.TransAcc().v) {
            const float x = v.x * 2.0f, y = (v.y + 0.47f) * 2.0f; // metres
            seen.nearNozzle += x < 0.3f && y < 0.3f ? 1 : 0;
            seen.top = std::max(seen.top, y);
        }
        return seen;
    };
    // Full for 2 s, then off: 300 ms later a pump that drops at once has
    // stopped feeding the nozzle; one that takes 1 s to fall still is.
    auto cut = [](uint32_t ms) -> uint8_t { return ms < 2000 ? 255 : 0; };
    CHECK(run("EmitterResponse=\"0\" FountainFallResponse=\"0\"", 2300, cut).nearNozzle == 0);
    CHECK(run("EmitterResponse=\"0\" FountainFallResponse=\"1000\"", 2300, cut).nearNozzle > 10);

    // Off, then full from 1 s: with a very slow rise the water is still low
    // 500 ms later, unless half the height comes at once.
    auto start = [](uint32_t ms) -> uint8_t { return ms < 1000 ? 0 : 255; };
    const float slow = run("EmitterResponse=\"30000\"", 1500, start).top;
    const float jump = run("EmitterResponse=\"30000\" FountainInstantRise=\"0.5\"", 1500, start).top;
    CHECK(slow < 0.2f);
    CHECK(jump > 0.3f);

    // A 400 ms pump delay: 300 ms after the start no water has left yet.
    CHECK(run("EmitterResponse=\"0\"", 1300, start).top > 0.0f);
    CHECK(run("EmitterResponse=\"0\" FountainPumpDelay=\"400\"", 1300, start).top < 0.0f);
}
