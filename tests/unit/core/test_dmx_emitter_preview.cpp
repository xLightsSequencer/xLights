// The emitter preview drawn through recording fakes: where the particles of a
// jet end up, checked against the ideal ballistic path.

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "models/DMX/DmxFlame.h"
#include "models/DMX/DmxFountain.h"
#include "models/DMX/EmitterPhysics.h"
#include "test_dmx2_support.h"

using Catch::Approx;
using namespace dmx2;

namespace {

// One nozzle 1 m high at full pump, leaning 45 degrees toward +x, pump full.
// Splash is off unless asked for, so only the flight is drawn.
DmxFountain* LeapingJet(Show& s, const std::string& stream, bool splash = false) {
    auto* f = As<DmxFountain>(s.Add(Dmx("DmxFountain", "EmitterHeads=\"1\" FountainColor=\"0\" EmitterFixedTilt=\"45\" "
                                                       "EmitterMaxHeight=\"1\" EmitterResponse=\"0\" EmitterSprayAngle=\"1\" FountainStream=\"" +
                                                           stream + "\" FountainSplash=\"" + (splash ? "1" : "0") + "\"")));
    Chan(f, 1, 255);
    return f;
}

// Height (m) of the ideal 45 degree jet at horizontal distance x (m) for a
// 1 m vertical jet: y = x tan a - g x^2 / (2 v0^2 cos^2 a) = x - x^2 / 2.
float IdealHeight(float x) {
    return x - x * x / 2.0f;
}

} // namespace

TEST_CASE("A laminar jet is a dense line on the ideal arc", "[dmx][emitter][preview]") {
    Show s;
    auto* f = LeapingJet(s, "1");
    REQUIRE(f->GetStreamStyle() == DmxFountain::StreamStyle::Laminar);
    FakePreview p;
    p.frameTime = 5000;
    DrawEffect(f, p);

    // The box is square, so unit-box x and y are metres / max height (1 m).
    std::vector<std::pair<float, float>> pts;
    for (const auto& v : p.TransAcc().v) {
        pts.emplace_back(v.x, v.y + 0.47f);
        CHECK(v.z == Approx(0.0f).margin(1e-6));
    }
    REQUIRE(pts.size() > 200);
    float worst = 0.0f;
    for (const auto& [x, y] : pts) {
        CHECK(y >= 0.0f);
        worst = std::max(worst, std::abs(y - IdealHeight(x)));
    }
    CHECK(worst < 1e-3f);

    // No holes along the stream: neighbouring points along x are close.
    std::sort(pts.begin(), pts.end());
    float maxGap = 0.0f;
    for (size_t i = 1; i < pts.size(); ++i) {
        maxGap = std::max(maxGap, std::hypot(pts[i].first - pts[i - 1].first, pts[i].second - pts[i - 1].second));
    }
    CHECK(maxGap < 0.02f);
    // The arc lands about 2 m out (twice the vertical height at 45 degrees).
    CHECK(pts.back().first > 1.9f);
    CHECK(pts.back().first < 2.01f);
}

TEST_CASE("A spray jet scatters drops off the ideal arc", "[dmx][emitter][preview]") {
    Show s;
    auto* f = LeapingJet(s, "0");
    FakePreview p;
    p.frameTime = 5000;
    DrawEffect(f, p);
    REQUIRE(!p.TransAcc().v.empty());
    float worst = 0.0f;
    for (const auto& v : p.TransAcc().v) {
        worst = std::max(worst, std::abs((v.y + 0.47f) - IdealHeight(v.x)));
    }
    CHECK(worst > 0.01f);
}

TEST_CASE("A landed drop splashes back up and out, then is gone", "[dmx][fountain][splash]") {
    using EmitterPhysics::Vec3;
    const Vec3 straightDown{ 0.0f, -4.4f, 0.0f };
    const Vec3 slanted{ 3.1f, -3.1f, 0.0f }; // a 45 degree jet coming down toward +x
    Vec3 o;
    REQUIRE(DmxFountain::SplashOffset(slanted, 0.0f, 1.0f, 0.5f, 0.5f, 0.5f, o));
    CHECK(o.x == 0.0f);
    CHECK(o.y == 0.0f);
    // Up, then back down into the water.
    float peak = 0.0f;
    bool landed = false;
    for (float t = 0.01f; t < DmxFountain::kSplashS; t += 0.01f) {
        if (!DmxFountain::SplashOffset(slanted, t, 1.0f, 0.9f, 0.5f, 0.5f, o)) {
            landed = true;
            break;
        }
        CHECK(o.y >= 0.0f);
        peak = std::max(peak, o.y);
    }
    CHECK(landed);
    CHECK(peak > 0.02f);
    CHECK(peak < 0.3f);
    CHECK_FALSE(DmxFountain::SplashOffset(slanted, DmxFountain::kSplashS, 1.0f, 0.1f, 0.5f, 0.5f, o));
    CHECK_FALSE(DmxFountain::SplashOffset(slanted, 0.05f, 0.0f, 0.5f, 0.5f, 0.5f, o));
    // Mostly onward for a slanted drop; all round for one falling straight down.
    int onward = 0, right = 0;
    const int n = 200;
    for (int i = 0; i < n; ++i) {
        const float r3 = (i + 0.5f) / (float)n;
        REQUIRE(DmxFountain::SplashOffset(slanted, 0.05f, 1.0f, 0.5f, 0.5f, r3, o));
        onward += o.x > 0.0f ? 1 : 0;
        REQUIRE(DmxFountain::SplashOffset(straightDown, 0.05f, 1.0f, 0.5f, 0.5f, r3, o));
        right += o.x > 0.0f ? 1 : 0;
    }
    CHECK(onward > n * 8 / 10);
    CHECK(right > n * 4 / 10);
    CHECK(right < n * 6 / 10);
    // A laminar stream splashes less.
    Vec3 full, soft;
    REQUIRE(DmxFountain::SplashOffset(slanted, 0.05f, 1.0f, 0.9f, 0.9f, 0.5f, full));
    REQUIRE(DmxFountain::SplashOffset(slanted, 0.05f, 0.4f, 0.9f, 0.9f, 0.5f, soft));
    CHECK(soft.x < full.x);
    CHECK(soft.y < full.y);
}

TEST_CASE("A jet splashes where it lands, and not when splash is off", "[dmx][fountain][splash][preview]") {
    // Unit-box x and y are metres here; the 45 degree, 1 m jet lands 2 m out.
    auto beyond = [](DmxFountain* f) {
        FakePreview p;
        p.frameTime = 5000;
        DrawEffect(f, p);
        // Past where the jet lands: droplets thrown up off the water, and
        // foam on its surface.
        struct Seen {
            int droplets = 0;
            int foam = 0;
            float maxX = 0.0f;
        } seen;
        for (const auto& v : p.TransAcc().v) {
            const float y = v.y + 0.47f;
            if (v.x > 2.01f) {
                // Low over the water, never below it.
                CHECK(y >= -1e-4f);
                CHECK(y < 0.3f);
                if (y > 0.02f) {
                    ++seen.droplets;
                } else if (y < 0.01f) {
                    ++seen.foam;
                }
            }
            seen.maxX = std::max(seen.maxX, v.x);
        }
        return seen;
    };
    Show s;
    const auto spray = beyond(LeapingJet(s, "0", true));
    const auto laminar = beyond(LeapingJet(s, "1", true));
    const auto off = beyond(LeapingJet(s, "0", false));
    CHECK(spray.droplets > 10);
    CHECK(spray.foam > 10);
    CHECK(laminar.foam > 0);
    CHECK(laminar.maxX < spray.maxX);
    CHECK(off.droplets == 0);
    CHECK(off.foam == 0);
}

TEST_CASE("A closed valve cuts a laminar jet into a flying slug", "[dmx][emitter][preview]") {
    Show s;
    auto* f = As<DmxFountain>(s.Add(Dmx("DmxFountain", "EmitterHeads=\"1\" FountainColor=\"0\" FountainValve=\"1\" EmitterFixedTilt=\"45\" "
                                                       "EmitterMaxHeight=\"1\" EmitterResponse=\"0\" FountainStream=\"1\"")));
    FakePreview p;
    // Valve shut, open from 1000 to 1200 ms, then shut again; look at 1500 ms.
    Chan(f, 1, 255);
    for (uint32_t ms = 0; ms <= 1500; ms += 50) {
        Chan(f, 2, ms >= 1000 && ms < 1200 ? 255 : 0);
        p.frameTime = ms;
        p.TransAcc().Reset();
        DrawEffect(f, p);
    }
    const auto& v = p.TransAcc().v;
    REQUIRE(!v.empty());
    // Everything in the air left between 1000 and 1200 ms (plus the 20 ms
    // emission slice): no water near the nozzle, and no water past where a
    // 500 ms old drop would be.
    const float v0 = EmitterPhysics::LaunchSpeed(1.0f);
    const float vx = v0 * std::sqrt(0.5f);
    float minX = 10.0f, maxX = 0.0f;
    for (const auto& q : v) {
        minX = std::min(minX, q.x);
        maxX = std::max(maxX, q.x);
    }
    CHECK(minX > vx * 0.28f);
    CHECK(maxX <= vx * 0.5f + 1e-3f);
}

// --- flame -------------------------------------------------------------------

namespace {
// Each call uses its own preview, so it starts from a steady state at these
// channel values instead of continuing the previous call's history.
std::vector<RecVertex> DrawFlameAt(DmxFlame* f, uint8_t fire, uint8_t safety, uint32_t ms = 3000) {
    static int calls = 0;
    FakePreview p;
    p.name = "Preview" + std::to_string(++calls);
    Chan(f, 1, fire);
    Chan(f, 2, safety);
    p.frameTime = ms;
    DrawEffect(f, p);
    return p.TransAcc().v;
}
} // namespace

TEST_CASE("Flame fires only with the safety inside its window", "[dmx][flame][preview]") {
    Show s;
    auto* f = As<DmxFlame>(s.Add(Dmx("DmxFlame", "EmitterHeads=\"1\" FlameSafetyMin=\"100\" FlameSafetyMax=\"200\"")));
    CHECK(f->GetFireChannel(0) == 0);
    CHECK(f->GetSafetyChannel(0) == 1);
    CHECK(!DrawFlameAt(f, 255, 150).empty());
    CHECK(DrawFlameAt(f, 255, 99).empty());
    CHECK(DrawFlameAt(f, 255, 201).empty());
    CHECK(DrawFlameAt(f, 255, 100).size() > 0);
    CHECK(DrawFlameAt(f, 255, 200).size() > 0);
    // On/Off fire channel: 128 and above.
    CHECK(DrawFlameAt(f, 127, 150).empty());
    CHECK(!DrawFlameAt(f, 128, 150).empty());
}

TEST_CASE("A flame rises to its height inside its cone", "[dmx][flame][preview]") {
    Show s;
    // 2 m flame, 20 degree spread, square box so unit-box units are metres / 2.
    auto* f = As<DmxFlame>(s.Add(Dmx("DmxFlame", "EmitterHeads=\"1\" FlameSafety=\"0\" EmitterMaxHeight=\"2\"")));
    FakePreview p;
    Chan(f, 1, 255);
    p.frameTime = 3000;
    DrawEffect(f, p);
    const auto& v = p.TransAcc().v;
    REQUIRE(v.size() > 50);
    const float maxH = 2.0f;
    float top = 0.0f;
    for (const auto& q : v) {
        float y = (q.y + 0.47f) * maxH;
        float r = std::hypot(q.x, q.z) * maxH;
        CHECK(y >= -1e-4f);
        CHECK(y <= maxH * 1.1f + 1e-3f);
        // Within the spray cone plus the nozzle width and the sideways lick.
        CHECK(r <= 0.02f * maxH + y * std::tan(10.0f * 3.14159265f / 180.0f) + 0.08f * maxH + 1e-3f);
        top = std::max(top, y);
    }
    CHECK(top > 0.7f * maxH);

    // Variable height: a half value gives a clearly lower flame.
    Show s2;
    auto* g = As<DmxFlame>(s2.Add(Dmx("DmxFlame", "EmitterHeads=\"1\" FlameSafety=\"0\" FlameFireMode=\"1\" EmitterMaxHeight=\"2\"")));
    FakePreview p2;
    Chan(g, 1, 100);
    p2.frameTime = 3000;
    DrawEffect(g, p2);
    float top2 = 0.0f;
    for (const auto& q : p2.TransAcc().v) {
        top2 = std::max(top2, (q.y + 0.47f) * maxH);
    }
    REQUIRE(!p2.TransAcc().v.empty());
    CHECK(top2 <= (100.0f / 255.0f) * maxH * 1.1f + 1e-3f);
    CHECK(top2 > 0.5f * (100.0f / 255.0f) * maxH);
}

TEST_CASE("A flame's layout guide is a straight reach along its aim", "[dmx][flame][preview]") {
    Show s;
    auto* f = As<DmxFlame>(s.Add(Dmx("DmxFlame", "EmitterHeads=\"1\" EmitterFixedTilt=\"30\"")));
    FakePreview p;
    DrawLayout(f, p);
    const auto& v = p.TransAcc().v;
    REQUIRE(v.size() >= 2);
    const auto& end = v[1];
    CHECK(end.x == Approx(std::sin(30.0f * 3.14159265f / 180.0f)).epsilon(1e-4));
    CHECK(end.y == Approx(-0.47f + std::cos(30.0f * 3.14159265f / 180.0f)).epsilon(1e-4));
}

// --- flame drawn by the procedural program -----------------------------------

namespace {
// Runs frames every 50 ms from 0 to `untilMs`, with the fire channel on while
// fireOn(ms) is true, and returns the procedural draws of the last frame.
// Like the real preview, each frame gets fresh draw programs; the shared
// preview name carries the model's history from frame to frame.
template <class F>
std::vector<ProcDraw> RunFlame(DmxFlame* f, const std::string& name, uint32_t untilMs, F fireOn) {
    std::vector<ProcDraw> last;
    for (uint32_t ms = 0; ms <= untilMs; ms += 50) {
        FakePreview p;
        p.name = name;
        p.ctx.procedural = true;
        Chan(f, 1, fireOn(ms) ? 255 : 0);
        p.frameTime = ms;
        DrawEffect(f, p);
        last = p.ctx.procs;
    }
    return last;
}

float MinY(const ProcDraw& d) {
    float m = 10.0f;
    for (const auto& v : d.verts) m = std::min(m, v.y);
    return m;
}
float MaxY(const ProcDraw& d) {
    float m = -10.0f;
    for (const auto& v : d.verts) m = std::max(m, v.y);
    return m;
}
} // namespace

TEST_CASE("Without a flame program the flame falls back to points", "[dmx][flame][preview]") {
    Show s;
    auto* f = As<DmxFlame>(s.Add(Dmx("DmxFlame", "EmitterHeads=\"1\" FlameSafety=\"0\"")));
    FakePreview p;
    Chan(f, 1, 255);
    p.frameTime = 2000;
    DrawEffect(f, p);
    CHECK(p.ctx.procs.empty());
    CHECK(p.ctx.pointDraws == 1);
}

TEST_CASE("With a flame program each burning head is one flame on its nozzle", "[dmx][flame][preview]") {
    Show s;
    // 2 m flames; square box so unit-box height is metres / 2.
    auto* f = As<DmxFlame>(s.Add(Dmx("DmxFlame", "EmitterHeads=\"3\" FlameSafety=\"0\" EmitterMaxHeight=\"2\"")));
    FakePreview p;
    p.ctx.procedural = true;
    Chan(f, 1, 255);
    Chan(f, 2, 0);   // head 2 off
    Chan(f, 3, 255);
    p.frameTime = 2000;
    DrawEffect(f, p);
    CHECK(p.ctx.pointDraws == 0);
    REQUIRE(p.ctx.procs.size() == 2);
    float hx[3], hz[3];
    for (int i = 0; i < 3; ++i) {
        f->GetHeadPosition(i, hx[i], hz[i]);
    }
    for (size_t k = 0; k < 2; ++k) {
        const auto& d = p.ctx.procs[k];
        INFO("draw " << k);
        CHECK(d.kind == xlProceduralKind::Flame);
        // One card facing the camera (crossed cards showed a bright line
        // where one was seen edge-on): two triangles, all at the head's depth.
        CHECK(d.verts.size() == 6);
        for (const auto& v : d.verts) CHECK(v.z == Approx(d.verts[0].z).margin(1e-6));
        CHECK(d.params.time == Approx(2.0f));
        CHECK(d.params.intensity == Approx(1.0f));
        CHECK(d.params.aspect > 1.0f);
        // Sits on its nozzle and reaches 1.25 x the flame height.
        CHECK(MinY(d) == Approx(-0.47f).margin(1e-4));
        CHECK(MaxY(d) == Approx(-0.47f + 1.25f).margin(1e-3));
        float cx = 0.0f;
        for (const auto& v : d.verts) cx += v.x;
        cx /= (float)d.verts.size();
        CHECK(cx == Approx(hx[k == 0 ? 0 : 2]).margin(1e-4));
        // u runs across and v from the nozzle to the tip.
        for (const auto& v : d.verts) {
            CHECK((v.u == 0.0f || v.u == 1.0f));
            CHECK((v.v == 0.0f || v.v == 1.0f));
            CHECK((v.v == 0.0f) == (v.y < -0.4f));
        }
    }
    CHECK(p.ctx.procs[0].params.seed != p.ctx.procs[1].params.seed);
}

TEST_CASE("A stopped flame burns off, lifting and fading, then is gone", "[dmx][flame][preview]") {
    Show s;
    auto* f = As<DmxFlame>(s.Add(Dmx("DmxFlame", "EmitterHeads=\"1\" FlameSafety=\"0\" EmitterMaxHeight=\"2\" EmitterResponse=\"0\"")));
    auto onUntil1000 = [](uint32_t ms) { return ms < 1000; };
    {
        auto d = RunFlame(f, "burning", 950, onUntil1000);
        REQUIRE(d.size() == 1);
        CHECK(d[0].params.intensity == Approx(1.0f));
        CHECK(MinY(d[0]) == Approx(-0.47f).margin(1e-4));
    }
    {
        auto d = RunFlame(f, "burnoff", 1100, onUntil1000);
        REQUIRE(d.size() == 1);
        // Last burning at 950-1000 ms: 100-150 ms ago.
        CHECK(d[0].params.intensity < 1.0f - 0.09f / DmxFlame::kBurnOffS);
        CHECK(d[0].params.intensity > 1.0f - 0.16f / DmxFlame::kBurnOffS);
        CHECK(MinY(d[0]) > -0.47f + 0.09f * DmxFlame::kBurnOffRise / 2.0f);
    }
    {
        auto d = RunFlame(f, "gone", 1400, onUntil1000);
        CHECK(d.empty());
    }
}

TEST_CASE("No flame without the safety, and an aimed flame leans", "[dmx][flame][preview]") {
    Show s;
    auto* f = As<DmxFlame>(s.Add(Dmx("DmxFlame", "EmitterHeads=\"1\" EmitterFixedTilt=\"30\"")));
    FakePreview p;
    p.ctx.procedural = true;
    Chan(f, 1, 255);
    Chan(f, 2, 0);
    p.frameTime = 2000;
    DrawEffect(f, p);
    CHECK(p.ctx.procs.empty());

    // 255 is above the default window (the emergency stop on many units).
    FakePreview p3;
    p3.name = "full";
    p3.ctx.procedural = true;
    Chan(f, 2, 255);
    p3.frameTime = 2000;
    DrawEffect(f, p3);
    CHECK(p3.ctx.procs.empty());

    FakePreview p2;
    p2.name = "armed";
    p2.ctx.procedural = true;
    Chan(f, 2, 153); // inside the default 102-204 window
    p2.frameTime = 2000;
    DrawEffect(f, p2);
    REQUIRE(p2.ctx.procs.size() == 1);
    // The tip end leans toward +x by tan(30) of its height. Triangles repeat
    // corners, so average the distinct tip corners.
    std::vector<RecTexVertex> tips;
    for (const auto& v : p2.ctx.procs[0].verts) {
        if (v.v == 1.0f && std::none_of(tips.begin(), tips.end(), [&](const auto& t) { return t.x == v.x && t.y == v.y && t.z == v.z; })) {
            tips.push_back(v);
        }
    }
    REQUIRE(tips.size() == 2);
    float tipX = 0.0f, tipY = 0.0f;
    for (const auto& t : tips) {
        tipX += t.x / 2.0f;
        tipY += t.y / 2.0f;
    }
    CHECK(tipX / (tipY + 0.47f) == Approx(std::tan(30.0f * 3.14159265f / 180.0f)).epsilon(1e-3));
}

TEST_CASE("Quick poofs leave a train of rising fireballs", "[dmx][flame][poofer][preview]") {
    Show s;
    auto* f = As<DmxFlame>(s.Add(Dmx("DmxFlame", "EmitterHeads=\"1\" FlameSafety=\"0\" EmitterMaxHeight=\"2\" EmitterResponse=\"0\" "
                                                 "FlameStyle=\"1\" FlameBurnOff=\"1.2\" FlameRise=\"3\"")));
    // A 50 ms poof every 300 ms.
    auto poofs = [](uint32_t ms) { return ms % 300 == 0; };
    auto d = RunFlame(f, "poofs", 2000 - 50, poofs);
    std::vector<ProcDraw> balls;
    for (const auto& q : d) {
        if (q.kind == xlProceduralKind::Fireball) {
            balls.push_back(q);
        }
    }
    // Poofs within the last 1.2 s burn-off: 900, 1200, 1500, 1800.
    REQUIRE(balls.size() == 4);
    // Oldest first: each is higher, bigger and cooler than the next.
    for (size_t i = 1; i < balls.size(); ++i) {
        INFO(i);
        CHECK(MinY(balls[i - 1]) > MinY(balls[i]));
        CHECK(MaxY(balls[i - 1]) - MinY(balls[i - 1]) > MaxY(balls[i]) - MinY(balls[i]));
        CHECK(balls[i - 1].params.intensity < balls[i].params.intensity);
        CHECK(balls[i - 1].params.seed != balls[i].params.seed);
    }
    // Settled balls are round; the newest, 100 ms old, is still pulling
    // together from its column.
    for (size_t i = 0; i + 1 < balls.size(); ++i) {
        CHECK(balls[i].params.aspect == Approx(1.0f));
    }
    CHECK(balls.back().params.aspect > 1.0f);

    // The same poofs on a projector: just the dying column, no fireballs.
    Show s2;
    auto* g = As<DmxFlame>(s2.Add(Dmx("DmxFlame", "EmitterHeads=\"1\" FlameSafety=\"0\" EmitterMaxHeight=\"2\" EmitterResponse=\"0\"")));
    auto d2 = RunFlame(g, "projector", 2000 - 50, poofs);
    for (const auto& q : d2) {
        CHECK(q.kind == xlProceduralKind::Flame);
    }
}

TEST_CASE("A poofer's column pulls together into its fireball when the fire stops", "[dmx][flame][poofer][preview]") {
    Show s;
    // 2 m flames; square box so unit-box height is metres / 2 and the nozzle
    // is at -0.47. A slow 100 ms height response, which the column must not
    // wait for once the fire stops.
    auto* f = As<DmxFlame>(s.Add(Dmx("DmxFlame", "EmitterHeads=\"1\" FlameSafety=\"0\" EmitterMaxHeight=\"2\" EmitterResponse=\"100\" "
                                                 "FlameStyle=\"1\"")));
    // A 100 ms poof.
    auto poof = [](uint32_t ms) { return ms >= 900 && ms < 1000; };
    auto count = [](const std::vector<ProcDraw>& d, xlProceduralKind k) {
        return std::count_if(d.begin(), d.end(), [k](const ProcDraw& q) { return q.kind == k; });
    };
    auto burning = RunFlame(f, "poof-burning", 950, poof);
    REQUIRE(burning.size() == 1);
    CHECK(burning[0].kind == xlProceduralKind::Flame);

    // 50 ms after the fire stopped: no column, and the fireball still
    // stretches along where the column was.
    auto pulling = RunFlame(f, "poof-pulling", 1050, poof);
    REQUIRE(pulling.size() == 1);
    REQUIRE(pulling[0].kind == xlProceduralKind::Fireball);
    const float pullHeight = MaxY(pulling[0]) - MinY(pulling[0]);
    CHECK(pulling[0].params.aspect > 1.2f);
    CHECK(MinY(pulling[0]) < -0.47f + 0.5f);

    // Then it is a round ball, gathered up from the column.
    auto ball = RunFlame(f, "poof-ball", 1200, poof);
    CHECK(count(ball, xlProceduralKind::Flame) == 0);
    REQUIRE(count(ball, xlProceduralKind::Fireball) == 1);
    CHECK(ball[0].params.aspect == Approx(1.0f));
    const float ballHeight = MaxY(ball[0]) - MinY(ball[0]);
    CHECK(ballHeight < pullHeight);
    CHECK(MinY(ball[0]) > MinY(pulling[0]));
}

TEST_CASE("A context without the fireball program falls back to points", "[dmx][flame][poofer][preview]") {
    struct FlameOnly : FakeContext {
        bool supportsProcedural(xlProceduralKind k) const override { return k == xlProceduralKind::Flame; }
    };
    Show s;
    auto* f = As<DmxFlame>(s.Add(Dmx("DmxFlame", "EmitterHeads=\"1\" FlameSafety=\"0\" FlameStyle=\"1\"")));
    Chan(f, 1, 255);
    FakePreview p;
    p.frameTime = 1000;
    f->DisplayEffectOnWindow(&p, 2.0);
    FlameOnly ctx;
    p.solid.runSteps(&ctx);
    p.transparent.runSteps(&ctx);
    CHECK(ctx.procs.empty());
    CHECK(ctx.pointDraws == 1);
}
