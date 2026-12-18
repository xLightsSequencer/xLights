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

TEST_CASE("The time to fall a given drop matches a numerical integration", "[dmx][fountain][water]") {
    for (float vy : { 4.0f, 0.0f, -3.0f }) {
        for (float drop : { 0.0f, 0.5f, 2.0f }) {
            INFO("vy " << vy << " drop " << drop);
            const float t = QuadDropTime(vy, kDrag, drop);
            if (vy <= 0.0f && drop == 0.0f) {
                CHECK(t == Approx(0.0f).margin(1e-4));
                continue;
            }
            CHECK(Integrate(vy, kDrag, t).y == Approx(-drop).margin(0.01));
            CHECK(QuadHeightAt(vy, kDrag, t) == Approx(-drop).margin(0.005));
        }
    }
    // Drag free: the plain kinematics.
    CHECK(QuadDropTime(0.0f, 0.0f, 4.905f) == Approx(1.0f).margin(1e-4));
}

TEST_CASE("Two jets aimed at each other meet half way", "[dmx][fountain][water]") {
    // Two nozzles 2 m apart, each leaning 30 degrees toward the other.
    const float v0 = QuadLaunchSpeed(2.0f, kDrag) / std::cos(30.0f * 3.14159265f / 180.0f);
    const Vec3 va = ConeVelocity(AimDirection(30.0f, 0.0f), v0, 0.0f, 0.0f);
    const Vec3 vb = ConeVelocity(AimDirection(30.0f, 180.0f), v0, 0.0f, 0.0f);
    JetMeeting m;
    REQUIRE(FindJetMeeting(va, { 2.0f, 0.0f, 0.0f }, vb, kDrag, SprayHalfAngle(3.0f), m));
    CHECK(m.at.x == Approx(1.0f).margin(0.08));
    CHECK(m.at.y > 0.5f);
    CHECK(m.aS == Approx(m.bS).margin(0.03));
    // Head on: they close at about twice the sideways speed there.
    CHECK(m.closing > 2.0f * QuadVelocity3At(va, kDrag, m.aS).x * 0.9f);

    // Further apart than they can reach: no meeting.
    CHECK_FALSE(FindJetMeeting(va, { 12.0f, 0.0f, 0.0f }, vb, kDrag, SprayHalfAngle(3.0f), m));
    // Leaning away from each other: none.
    CHECK_FALSE(FindJetMeeting(vb, { 2.0f, 0.0f, 0.0f }, va, kDrag, SprayHalfAngle(3.0f), m));
    // Jets that cross at a shallow angle, close together: their paths touch
    // but they hardly close on each other, so they mingle rather than meet.
    const Vec3 up{ 0.0f, v0, 0.0f };
    const Vec3 slight = ConeVelocity(AimDirection(4.0f, 180.0f), v0, 0.0f, 0.0f);
    CHECK_FALSE(FindJetMeeting(up, { 0.15f, 0.0f, 0.0f }, slight, kDrag, SprayHalfAngle(3.0f), m));
    // At a steeper angle the same pair does meet.
    const Vec3 steep = ConeVelocity(AimDirection(25.0f, 180.0f), v0, 0.0f, 0.0f);
    CHECK(FindJetMeeting(up, { 0.6f, 0.0f, 0.0f }, steep, kDrag, SprayHalfAngle(3.0f), m));
    // One straight up, one leaning across it: they meet over the upright one.
    REQUIRE(FindJetMeeting(up, { 1.0f, 0.0f, 0.0f }, vb, kDrag, SprayHalfAngle(3.0f), m));
    CHECK(std::abs(m.at.x) < 0.15f);
}

namespace {
// Two nozzles in a line leaning toward each other, run steady from 0 to
// untilMs with the given levels each 50 ms frame. Returns the water drawn
// in the last frame, in metres from the model's centre, and each nozzle's x.
struct Pair {
    std::vector<Vec3> points;
    float nozzle[2] = { 0.0f, 0.0f };
};
Pair RunPair(uint32_t untilMs, const std::function<std::pair<uint8_t, uint8_t>(uint32_t)>& value, bool splash = false) {
    Show s;
    auto* f = As<DmxFountain>(s.Add(Dmx("DmxFountain", std::string("EmitterHeads=\"2\" FountainColor=\"0\" EmitterAimPattern=\"2\" EmitterFixedTilt=\"30\" "
                                                                   "EmitterMaxHeight=\"2\" EmitterSprayAngle=\"3\" EmitterResponse=\"0\" FountainSplash=\"") +
                                                           (splash ? "1" : "0") + "\" ScaleX=\"150\" ScaleY=\"100\" ScaleZ=\"100\"")));
    Pair out;
    float ux[2];
    for (int h = 0; h < 2; ++h) {
        float z;
        f->GetHeadPosition(h, ux[h], z);
        out.nozzle[h] = f->GetHeadPositionMetres(h).x;
    }
    const float perUnit = out.nozzle[1] / ux[1];
    for (uint32_t ms = 0; ms <= untilMs; ms += 50) {
        const auto [a, b] = value(ms);
        Chan(f, 1, a);
        Chan(f, 2, b);
        FakePreview p;
        p.frameTime = ms;
        DrawEffect(f, p);
        if (ms == untilMs) {
            const float box = f->GetBoxHeight();
            for (const auto& v : p.TransAcc().v) {
                out.points.push_back({ v.x * perUnit, (v.y + 0.47f) * box, v.z * perUnit });
            }
        }
    }
    return out;
}
// Water past the far nozzle from the one that sent it: on the far side of
// both nozzles, near the ground.
int FarSide(const Pair& p) {
    const float edge = std::max(std::abs(p.nozzle[0]), std::abs(p.nozzle[1])) + 0.3f;
    int n = 0;
    for (const auto& v : p.points) {
        n += std::abs(v.x) > edge && v.y < 1.0f ? 1 : 0;
    }
    return n;
}
} // namespace

TEST_CASE("Jets aimed at each other meet in the middle and fall there", "[dmx][fountain][water][preview]") {
    // One jet alone crosses the middle and comes down past the other nozzle.
    const Pair one = RunPair(3000, [](uint32_t) { return std::pair<uint8_t, uint8_t>{ 255, 0 }; });
    INFO("nozzles " << one.nozzle[0] << " " << one.nozzle[1]);
    REQUIRE(FarSide(one) > 30);
    // Both: they meet in the middle and the water falls there.
    const Pair both = RunPair(3000, [](uint32_t) { return std::pair<uint8_t, uint8_t>{ 255, 255 }; });
    CHECK(FarSide(both) * 10 < FarSide(one));
    int middle = 0;
    for (const auto& v : both.points) {
        middle += std::abs(v.x) < 0.5f && v.y < 0.8f ? 1 : 0;
    }
    CHECK(middle > 30);
    // Jets that hit head on spread into a sheet across the line they met
    // along (here x), not along it.
    double sx = 0.0, sz = 0.0;
    int n = 0;
    for (const auto& v : both.points) {
        if (v.y > 0.1f && v.y < 0.8f && std::abs(v.x) < 1.0f) {
            sx += v.x * v.x;
            sz += v.z * v.z;
            ++n;
        }
    }
    REQUIRE(n > 30);
    CHECK(sz > 2.0 * sx);
}

TEST_CASE("Uneven jets meet and the water drifts toward the weaker one", "[dmx][fountain][water][preview]") {
    // The left jet (nozzle 1) at full, the right one at half: they still
    // meet, so the full jet's water no longer lands past the right nozzle,
    // and the merged water goes the way the stronger jet was going.
    const Pair alone = RunPair(3000, [](uint32_t) { return std::pair<uint8_t, uint8_t>{ 255, 0 }; });
    const Pair p = RunPair(3000, [](uint32_t) { return std::pair<uint8_t, uint8_t>{ 255, 128 }; });
    REQUIRE(p.nozzle[0] < p.nozzle[1]);
    CHECK(FarSide(p) * 4 < FarSide(alone));
    double sum = 0.0;
    int n = 0;
    for (const auto& v : p.points) {
        if (v.y < 0.4f && std::abs(v.x) < p.nozzle[1] + 0.3f && std::abs(v.x - p.nozzle[0]) > 0.2f && std::abs(v.x - p.nozzle[1]) > 0.2f) {
            sum += v.x;
            ++n;
        }
    }
    REQUIRE(n > 20);
    CHECK(sum / n > 0.1);
}

TEST_CASE("Jets that fire at different times don't meet", "[dmx][fountain][water][preview]") {
    // The right jet only fired for the first half second; long after, the
    // left jet's water crosses over as if it were alone.
    const Pair one = RunPair(3000, [](uint32_t) { return std::pair<uint8_t, uint8_t>{ 255, 0 }; });
    const Pair early = RunPair(3000, [](uint32_t ms) { return std::pair<uint8_t, uint8_t>{ 255, (uint8_t)(ms < 500 ? 255 : 0) }; });
    CHECK(FarSide(early) == FarSide(one));
}

TEST_CASE("Water only meets jets that were firing when their water had to leave", "[dmx][fountain][water]") {
    // Water launched at `va` would cross jet 1 (launching vb) at 0.6 s; jet
    // 1's water there left it 0.4 s after ours.
    const Vec3 va{ 3.0f, 6.0f, 0.0f };
    const Vec3 vb{ -1.5f, 3.0f, 0.0f };
    MeetCandidate c;
    c.other = 1;
    c.meeting = { 0.6f, 0.2f, { 1.2f, 1.5f, 0.0f }, 4.0f };
    c.otherVel = vb;
    const std::vector<MeetCandidate> one{ c };
    MergedMeet m;
    float askedS = -1.0f;
    // Still firing as assumed: they merge, with the average of the two
    // velocities there.
    REQUIRE(SettleMeeting(va, one, kDrag, [&](int other, float offsetS, Vec3& v) {
        CHECK(other == 1);
        askedS = offsetS;
        v = vb;
        return true;
    }, m));
    CHECK(askedS == Approx(0.4f));
    const Vec3 wa = QuadVelocity3At(va, kDrag, 0.6f);
    const Vec3 wb = QuadVelocity3At(vb, kDrag, 0.2f);
    CHECK(m.tS == Approx(0.6f));
    CHECK(m.at.x == Approx(1.2f));
    CHECK(m.vel.x == Approx((wa.x + wb.x) / 2.0f));
    CHECK(m.vel.y == Approx((wa.y + wb.y) / 2.0f));
    // The stronger jet wins: the merged water goes its way.
    CHECK(m.vel.x > 0.0f);
    CHECK(m.axis.x > 0.9f);
    // Stopped by then: no meeting.
    CHECK_FALSE(SettleMeeting(va, one, kDrag, [](int, float, Vec3&) { return false; }, m));
    // Aimed or running differently by then: its water goes elsewhere.
    CHECK_FALSE(SettleMeeting(va, one, kDrag, [&](int, float, Vec3& v) {
        v = { vb.x, vb.y * 1.5f, vb.z };
        return true;
    }, m));

    // Three jets meeting together: the average of all three. Two meeting
    // from opposite sides of a third cancel sideways.
    MeetCandidate c2 = c;
    c2.other = 2;
    c2.otherVel = { 1.5f, 3.0f, 0.0f };
    c2.meeting.aS = 0.65f;
    MeetCandidate late = c;
    late.other = 3;
    late.meeting.aS = 0.9f; // well after: a different meeting
    const Vec3 ua{ 0.0f, 6.0f, 0.0f };
    REQUIRE(SettleMeeting(ua, { c, c2, late }, kDrag, [&](int other, float, Vec3& v) {
        CHECK(other != 3);
        v = other == 1 ? vb : c2.otherVel;
        return true;
    }, m));
    const Vec3 wu = QuadVelocity3At(ua, kDrag, 0.6f);
    const Vec3 w1 = QuadVelocity3At(vb, kDrag, 0.2f);
    const Vec3 w2 = QuadVelocity3At(c2.otherVel, kDrag, 0.2f);
    CHECK(m.vel.x == Approx((wu.x + w1.x + w2.x) / 3.0f).margin(1e-5));
    CHECK(std::abs(m.vel.x) < 1e-4f);
    CHECK(m.vel.y == Approx((wu.y + w1.y + w2.y) / 3.0f));
}
