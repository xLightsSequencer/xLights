// The emitter preview drawn through recording fakes: where the particles of a
// jet end up, checked against the ideal ballistic path.

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "models/DMX/DmxFountain.h"
#include "models/DMX/EmitterPhysics.h"
#include "test_dmx2_support.h"

using Catch::Approx;
using namespace dmx2;

namespace {

// One nozzle 1 m high at full pump, leaning 45 degrees toward +x, pump full.
DmxFountain* LeapingJet(Show& s, const std::string& stream) {
    auto* f = As<DmxFountain>(s.Add(Dmx("DmxFountain", "EmitterHeads=\"1\" FountainColor=\"0\" EmitterFixedTilt=\"45\" "
                                                       "EmitterMaxHeight=\"1\" EmitterResponse=\"0\" EmitterSprayAngle=\"1\" FountainStream=\"" +
                                                           stream + "\"")));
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
