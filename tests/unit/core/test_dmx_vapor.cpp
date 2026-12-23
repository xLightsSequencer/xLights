// CO2 jets and smoke machines: the vapour puffs they release, how those are
// packed for the procedural vapour program, and the models around them.

#include <algorithm>
#include <cmath>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <pugixml.hpp>

#include "XmlSerializer/XmlSerializer.h"
#include "graphics/xlGraphicsContext.h"

#include <glm/gtc/matrix_transform.hpp>
#include "models/DMX/DmxCO2.h"
#include "models/DMX/DmxSmoke.h"
#include "models/DMX/EmitterPhysics.h"
#include "test_dmx2_support.h"

using Catch::Approx;
using namespace dmx2;
using EmitterPhysics::Vec3;

namespace {

// What the vapour shader reads back out of a packed texture coordinate.
struct Unpacked {
    float u, v;
    int seed;
    float density;
};
Unpacked Unpack(float pu, float pv) {
    const float cu = std::floor(pu * 0.5f);
    const float cv = std::floor(pv * 0.5f);
    return { pu - 2.0f * cu, pv - 2.0f * cv, (int)cu, cv / 255.0f };
}

float Dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
float Dist(const Vec3& a, const Vec3& b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}

std::string Serialize(const Model* m) {
    pugi::xml_document doc;
    XmlSerializingVisitor v(&doc);
    m->Accept(v);
    std::ostringstream os;
    doc.save(os, "", pugi::format_raw);
    return os.str();
}

// Runs frames every 50 ms from `fromMs` to `untilMs` with channel 1 set by
// value(ms), and returns the procedural draws of the last frame.
template <class F>
std::vector<ProcDraw> Run(Model* m, const std::string& name, uint32_t fromMs, uint32_t untilMs, F value, bool procedural = true,
                          int* pointDraws = nullptr) {
    std::vector<ProcDraw> last;
    for (uint32_t ms = fromMs; ms <= untilMs; ms += 50) {
        FakePreview p;
        p.name = name;
        p.ctx.procedural = procedural;
        Chan(m, 1, value(ms));
        p.frameTime = ms;
        DrawEffect(m, p);
        last = p.ctx.procs;
        if (pointDraws) {
            *pointDraws = p.ctx.pointDraws;
        }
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

TEST_CASE("Vapour puffs carry their seed and density in their texture coordinates", "[dmx][vapor]") {
    for (int seed : { 0, 7, 999, 1234 }) {
        for (float dens : { -1.0f, 0.0f, 0.5f, 1.0f, 2.0f }) {
            for (float u : { 0.0f, 1.0f }) {
                for (float v : { 0.0f, 1.0f }) {
                    float pu, pv;
                    xlPackVaporUV(u, v, seed, dens, pu, pv);
                    const Unpacked d = Unpack(pu, pv);
                    INFO(seed << " " << dens << " " << u << " " << v);
                    CHECK(d.seed == seed % 1000);
                    CHECK(d.density == Approx(std::clamp(dens, 0.0f, 1.0f)).margin(0.6f / 255.0f));
                    // The corner stays inside its own cell.
                    CHECK(d.u == Approx(u).margin(0.002f));
                    CHECK(d.v == Approx(v).margin(0.002f));
                    CHECK(d.u < 1.0f);
                    CHECK(d.v < 1.0f);
                }
            }
        }
    }
}

TEST_CASE("A puff's frame is square, with its side level and its up upward", "[dmx][vapor]") {
    for (const Vec3& a : { Vec3{ 0, 1, 0 }, Vec3{ 1, 0, 0 }, Vec3{ 0, 0, -1 }, Vec3{ 0.6f, 0.8f, 0.0f }, Vec3{ -0.48f, 0.6f, 0.64f } }) {
        Vec3 side, up;
        DmxEmitter::VaporPuffFrame(a, side, up);
        INFO(a.x << "," << a.y << "," << a.z);
        CHECK(Dot(side, side) == Approx(1.0f).margin(1e-5));
        CHECK(Dot(up, up) == Approx(1.0f).margin(1e-5));
        CHECK(Dot(side, a) == Approx(0.0f).margin(1e-5));
        CHECK(Dot(up, a) == Approx(0.0f).margin(1e-5));
        CHECK(Dot(side, up) == Approx(0.0f).margin(1e-5));
        CHECK(side.y == 0.0f);
        CHECK(up.y >= 0.0f);
    }
    // An upright puff faces the flat 2D (x/y) view.
    Vec3 side, up;
    DmxEmitter::VaporPuffFrame({ 0, 1, 0 }, side, up);
    CHECK(side.x == Approx(1.0f));
    // A level one stands up, so the shader's lit top is on top.
    DmxEmitter::VaporPuffFrame({ 1, 0, 0 }, side, up);
    CHECK(up.y == Approx(1.0f));
}

TEST_CASE("A CO2 puff shoots out, stalls, billows out and is gone", "[dmx][co2]") {
    const Vec3 upDir{ 0, 1, 0 };
    const float h = 6.0f;
    const float dt = 0.02f;
    auto at = [&](float age) { return DmxCO2::PuffAt(upDir, h, 12.0f, age, dt, 0.5f, 0.5f); };
    // Fast off the nozzle...
    CHECK(at(0.05f).center.y > 1.2f);
    CHECK(at(0.5f).center.y > 0.85f * h);
    // ...then hardly moving.
    CHECK(at(0.7f).center.y - at(0.6f).center.y < 0.15f);
    // Wider and thinner as it goes, and gone at the end of its life.
    float lastR = 0.0f;
    float lastD = 2.0f;
    for (float age = 0.02f; age < DmxCO2::PuffLife(h); age += 0.1f) {
        const auto p = at(age);
        INFO(age);
        CHECK(p.rSide > lastR);
        CHECK(p.density < lastD);
        CHECK(p.density > 0.0f);
        lastR = p.rSide;
        lastD = p.density;
    }
    CHECK(at(DmxCO2::PuffLife(h)).density == 0.0f);
    CHECK(at(-0.1f).density == 0.0f);
    // A short jet's puffs go sooner.
    CHECK(DmxCO2::PuffLife(1.0f) < DmxCO2::PuffLife(h));
    // Neighbouring puffs overlap, so the fast stream near the nozzle is solid.
    for (float age = 0.0f; age < 0.5f; age += dt) {
        const auto a = at(age);
        const auto b = at(age + dt);
        INFO(age);
        CHECK(Dist(a.center, b.center) <= a.rAxis + b.rAxis);
    }
    // The young jet is straight: no drift until it stalls.
    const auto young = DmxCO2::PuffAt(upDir, h, 12.0f, 0.25f, dt, 0.99f, 0.25f);
    CHECK(std::hypot(young.center.x, young.center.z) == Approx(0.0f).margin(1e-5));
    // Dense near the nozzle.
    CHECK(at(0.05f).density > 0.9f);
    // The drift varies it, but never carries it far off the line.
    const auto off = DmxCO2::PuffAt(upDir, h, 12.0f, 1.0f, dt, 0.99f, 0.25f);
    CHECK(std::hypot(off.center.x, off.center.z) > 0.1f);
    CHECK(std::hypot(off.center.x, off.center.z) < 0.5f);
}

TEST_CASE("More smoke output blows further and thicker; low fog lies along the ground", "[dmx][smoke]") {
    using S = DmxSmoke::SmokeStyle;
    const Vec3 level{ 1, 0, 0 };
    const float dt = DmxSmoke::kPuffIntervalMs / 1000.0f;
    const auto weak = DmxSmoke::PuffAt(S::Fog, level, 3.0f, 0.2f, 2.0f, dt, 0.5f, 0.5f);
    const auto full = DmxSmoke::PuffAt(S::Fog, level, 3.0f, 1.0f, 2.0f, dt, 0.5f, 0.5f);
    CHECK(full.center.x > weak.center.x + 1.0f);
    CHECK(full.density > weak.density);
    CHECK(DmxSmoke::PuffAt(S::Fog, level, 3.0f, 0.0f, 2.0f, dt, 0.5f, 0.5f).density == 0.0f);

    // Fog rises and stays round.
    const auto fog = DmxSmoke::PuffAt(S::Fog, level, 3.0f, 1.0f, 4.0f, dt, 0.5f, 0.5f);
    CHECK(fog.center.y > 0.3f);
    CHECK(fog.rUp == Approx(fog.rSide));

    // Low fog blown slightly upward still settles into a flat layer on the
    // ground.
    const Vec3 upish = EmitterPhysics::AimDirection(70.0f, 0.0f);
    for (float age : { 2.0f, 4.0f, 8.0f }) {
        const auto low = DmxSmoke::PuffAt(S::LowFog, upish, 3.0f, 1.0f, age, dt, 0.5f, 0.5f);
        INFO(age);
        CHECK(low.center.y <= low.rUp + 0.01f);
        CHECK(low.rUp <= 0.5f);
        CHECK(low.rSide > 2.0f * low.rUp);
        CHECK(low.axis.y == 0.0f);
        CHECK(low.density > 0.0f);
    }
    CHECK(DmxSmoke::PuffLife(S::LowFog) > DmxSmoke::PuffLife(S::Fog));
    CHECK(DmxSmoke::PuffAt(S::Fog, level, 3.0f, 1.0f, DmxSmoke::PuffLife(S::Fog), dt, 0.5f, 0.5f).density == 0.0f);
}

TEST_CASE("A CO2 jet draws one vapour cloud per open valve, which lingers briefly after it closes", "[dmx][co2][preview]") {
    Show s;
    // 2 m jets: one unit of the box is 2 m.
    auto* c = As<DmxCO2>(s.Add(Dmx("DmxCO2", "EmitterHeads=\"2\" EmitterMaxHeight=\"2\" EmitterResponse=\"0\"")));
    Chan(c, 2, 0); // jet 2 stays shut
    auto openUntil1000 = [](uint32_t ms) -> uint8_t { return ms < 1000 ? 255 : 0; };
    float hx, hz;
    c->GetHeadPosition(0, hx, hz);
    {
        auto d = Run(c, "on", 0, 950, openUntil1000);
        REQUIRE(d.size() == 1);
        CHECK(d[0].kind == xlProceduralKind::Vapor);
        CHECK(d[0].params.time == Approx(0.95f));
        // One quad (two triangles) per puff.
        REQUIRE(!d[0].verts.empty());
        CHECK(d[0].verts.size() % 6 == 0);
        // From the nozzle up past 90% of the jet's height.
        CHECK(MinY(d[0]) < -0.47f + 0.05f);
        CHECK(MaxY(d[0]) > -0.47f + 0.9f);
        std::set<int> seeds;
        float cx = 0.0f;
        for (const auto& v : d[0].verts) {
            const Unpacked u = Unpack(v.u, v.v);
            CHECK(u.density > 0.0f);
            CHECK(u.density <= 1.0f);
            seeds.insert(u.seed);
            cx += v.x;
        }
        CHECK(seeds.size() > 10);
        CHECK(cx / (float)d[0].verts.size() == Approx(hx).margin(0.05f));
    }
    {
        // At a frame that falls exactly on a puff's release, the new puff
        // starts at the nozzle, not below it.
        auto d = Run(c, "release", 0, 900, openUntil1000);
        REQUIRE(d.size() == 1);
        CHECK(MinY(d[0]) >= -0.47f - 1e-4f);
        CHECK(MinY(d[0]) < -0.47f + 0.05f);
        // And no gap above it: the quads that reach the nozzle meet it
        // inside the puff, where the shader draws it dense, rather than with
        // the faint rim at the quad's edge (v = 0).
        int atNozzle = 0;
        for (const auto& v : d[0].verts) {
            if (v.y < -0.47f + 1e-3f) {
                ++atNozzle;
                CHECK(Unpack(v.u, v.v).v > 0.2f);
            }
        }
        CHECK(atNozzle > 0);
    }
    {
        // 250 ms after the valve shut: the plume is still there, but has
        // left the nozzle.
        auto d = Run(c, "after", 0, 1250, openUntil1000);
        REQUIRE(d.size() == 1);
        CHECK(MinY(d[0]) > -0.47f + 0.3f);
    }
    {
        const uint32_t gone = 1000 + (uint32_t)(DmxCO2::PuffLife(2.0f) * 1000.0f) + 100;
        auto d = Run(c, "gone", 0, gone, openUntil1000);
        CHECK(d.empty());
    }
}

TEST_CASE("A smoke machine scrubbed to mid-run shows its whole cloud at once", "[dmx][smoke][preview]") {
    Show s;
    auto* m = As<DmxSmoke>(s.Add(Dmx("DmxSmoke", "EmitterHeads=\"1\"")));
    // One frame, straight to 20 s with the output on.
    auto d = Run(m, "scrub", 20000, 20000, [](uint32_t) -> uint8_t { return 255; });
    REQUIRE(d.size() == 1);
    const size_t puffs = d[0].verts.size() / 6;
    const size_t expected = (size_t)(DmxSmoke::PuffLife(DmxSmoke::SmokeStyle::Fog) * 1000.0f / DmxSmoke::kPuffIntervalMs);
    // All but the last few, which have faded past drawing.
    CHECK(puffs >= expected * 9 / 10);
    CHECK(puffs <= expected + 2);
    // Blown out sideways from the nozzle.
    float hx, hz;
    m->GetHeadPosition(0, hx, hz);
    float maxX = -10.0f;
    for (const auto& v : d[0].verts) maxX = std::max(maxX, v.x);
    CHECK(maxX > hx + 1.0f);

    // Off: nothing.
    auto off = Run(m, "off", 20000, 20000, [](uint32_t) -> uint8_t { return 0; });
    CHECK(off.empty());
}

TEST_CASE("Each puff is one quad facing the camera, lit from the top of the screen", "[dmx][vapor][preview]") {
    Show s;
    auto* c = As<DmxCO2>(s.Add(Dmx("DmxCO2", "EmitterHeads=\"1\" EmitterMaxHeight=\"2\" EmitterResponse=\"0\"")));
    Chan(c, 1, 255);
    // Checks every puff (6 vertices) lies in a plane square to `normal`
    // (in the model's unit box) and that v rises with height.
    auto checkFacing = [](const ProcDraw& d, int normalAxis) {
        REQUIRE(d.verts.size() % 6 == 0);
        for (size_t p = 0; p < d.verts.size(); p += 6) {
            const auto& a = d.verts[p];
            for (size_t i = p; i < p + 6; ++i) {
                const auto& v = d.verts[i];
                const float an = normalAxis == 0 ? a.x : a.z;
                const float vn = normalAxis == 0 ? v.x : v.z;
                CHECK(vn == Approx(an).margin(1e-4));
                const Unpacked ua = Unpack(a.u, a.v);
                const Unpacked uv = Unpack(v.u, v.v);
                if (uv.v > ua.v + 0.5f) {
                    CHECK(v.y > a.y);
                }
            }
        }
    };
    {
        // The flat front view: puffs face +z.
        FakePreview p;
        p.ctx.procedural = true;
        p.frameTime = 2000;
        DrawEffect(c, p);
        REQUIRE(p.ctx.procs.size() == 1);
        checkFacing(p.ctx.procs[0], 2);
    }
    {
        // A 3D camera that has swung round to look along -x: the puffs turn
        // to face +x, still upright.
        FakePreview p;
        p.name = "3d";
        p.is3d = true;
        p.ctx.procedural = true;
        p.frameTime = 2000;
        p.m = glm::rotate(glm::mat4(1.0f), glm::radians(-90.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        c->DisplayModelOnWindow(&p, &p.ctx, &p.solid, &p.transparent, true, nullptr, false);
        p.Run();
        REQUIRE(p.ctx.procs.size() == 1);
        checkFacing(p.ctx.procs[0], 0);
    }
}

TEST_CASE("Puffs stay square to an oblique camera when the model's box is not a cube", "[dmx][vapor][preview]") {
    Show s;
    auto* c = As<DmxCO2>(s.Add(Dmx("DmxCO2", "EmitterHeads=\"1\" EmitterMaxHeight=\"2\" EmitterResponse=\"0\" ScaleX=\"3\" ScaleY=\"1\" ScaleZ=\"0.4\"")));
    Chan(c, 1, 255);
    FakePreview p;
    p.name = "3d";
    p.is3d = true;
    p.ctx.procedural = true;
    p.frameTime = 2000;
    p.m = glm::rotate(glm::mat4(1.0f), glm::radians(25.0f), glm::vec3(1.0f, 0.0f, 0.0f)) *
          glm::rotate(glm::mat4(1.0f), glm::radians(35.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    c->DisplayModelOnWindow(&p, &p.ctx, &p.solid, &p.transparent, true, nullptr, false);
    p.Run();
    REQUIRE(p.ctx.procs.size() == 1);
    const auto& loc = c->GetModelScreenLocation();
    // The same chain the preview draws through: camera, model placement,
    // then the box's own scale.
    const glm::mat4 toView = p.m * loc.GetModelMatrix() *
                             glm::scale(glm::mat4(1.0f), glm::vec3(loc.GetScaleMatrix()));
    const auto& d = p.ctx.procs[0];
    REQUIRE(d.verts.size() >= 6);
    REQUIRE(d.verts.size() % 6 == 0);
    for (size_t q = 0; q < d.verts.size(); q += 6) {
        std::vector<glm::vec3> corners;
        for (size_t i = q; i < q + 6; ++i) {
            const glm::vec3 v = glm::vec3(toView * glm::vec4(d.verts[i].x, d.verts[i].y, d.verts[i].z, 1.0f));
            bool seen = false;
            for (const auto& k : corners) {
                seen = seen || glm::length(k - v) < 1e-4f;
            }
            if (!seen) {
                corners.push_back(v);
            }
        }
        REQUIRE(corners.size() == 4);
        const glm::vec3 mid = (corners[0] + corners[1] + corners[2] + corners[3]) * 0.25f;
        const float r = glm::length(corners[0] - mid);
        for (const auto& k : corners) {
            // Flat to the camera...
            CHECK(k.z == Approx(mid.z).margin(r * 0.01f));
            // ...and a rectangle, not a sheared parallelogram.
            CHECK(glm::length(k - mid) == Approx(r).epsilon(0.01));
        }
    }
}

TEST_CASE("Without the vapour program, CO2 and smoke fall back to points", "[dmx][co2][smoke][preview]") {
    Show s;
    for (const char* type : { "DmxCO2", "DmxSmoke" }) {
        INFO(type);
        Model* m = s.Add(Dmx(type, "EmitterHeads=\"1\""));
        int points = 0;
        auto d = Run(m, type, 2000, 2000, [](uint32_t) -> uint8_t { return 255; }, false, &points);
        CHECK(d.empty());
        CHECK(points == 1);
    }
}

TEST_CASE("Default CO2 jets and smoke machine", "[dmx][co2][smoke]") {
    Show s;
    Model* m = s.mm.CreateDefaultModel("DmxCO2", "1");
    REQUIRE(m != nullptr);
    s.mm.AddModel(m);
    auto* c = As<DmxCO2>(m);
    CHECK(c->GetNumHeads() == 2);
    CHECK(c->GetChanCount() == 2);
    CHECK(c->GetNodeName(0) == "Jet 1 Valve");
    CHECK(c->GetValveChannel(1) == 1);
    CHECK(c->GetRoleChannel(0, DmxEmitter::ChannelRole::Trigger) == 0);
    CHECK(c->GetRoleChannel(0, DmxEmitter::ChannelRole::Height) == -1);
    CHECK(!c->IsBallistic());
    // A valve has no height to make 16 bit.
    c->SetHeight16Bit(true);
    CHECK(c->ComputeChannelCount() == 2);

    Model* m2 = s.mm.CreateDefaultModel("DmxSmoke", "1");
    REQUIRE(m2 != nullptr);
    s.mm.AddModel(m2);
    auto* sm = As<DmxSmoke>(m2);
    CHECK(sm->GetNumHeads() == 1);
    CHECK(sm->GetChanCount() == 1);
    // One machine: no head prefix.
    CHECK(sm->GetNodeName(0) == "Output");
    CHECK(sm->GetSmokeStyle() == DmxSmoke::SmokeStyle::Fog);
    // Blows out sideways.
    CHECK(sm->GetFixedTilt() == Approx(80.0f));
    CHECK(sm->GetRoleChannel(0, DmxEmitter::ChannelRole::Height) == 0);

    auto* wide = As<DmxSmoke>(s.Add(Dmx("DmxSmoke", "EmitterHeads=\"2\" EmitterHeight16Bit=\"1\" EmitterPanChannel=\"1\"")));
    CHECK(wide->GetChanCount() == 6);
    CHECK(wide->GetOutputChannel(1) == 3);
    CHECK(wide->GetOutputFineChannel(1) == 4);
    CHECK(wide->GetNodeName(4) == "-Machine 2 Output Fine");
}

TEST_CASE("CO2 and smoke settings survive a save and load", "[dmx][co2][smoke]") {
    Show s;
    auto* sm = As<DmxSmoke>(s.Add(Dmx("DmxSmoke", "EmitterHeads=\"3\" SmokeStyle=\"1\" EmitterMaxHeight=\"5\" EmitterFixedTilt=\"60\"")));
    CHECK(sm->GetSmokeStyle() == DmxSmoke::SmokeStyle::LowFog);
    const std::string xml = Serialize(sm);
    CHECK(xml.find("SmokeStyle=\"1\"") != std::string::npos);
    Show s2;
    auto* back = As<DmxSmoke>(s2.Add(xml));
    CHECK(back->GetSmokeStyle() == DmxSmoke::SmokeStyle::LowFog);
    CHECK(back->GetNumHeads() == 3);
    CHECK(back->GetMaxHeight() == Approx(5.0f));
    CHECK(back->GetFixedTilt() == Approx(60.0f));
    CHECK(Serialize(back) == xml);

    // A smoke machine saved without a tilt keeps its sideways default, and
    // an unknown style is plain fog.
    auto* bare = As<DmxSmoke>(s.Add(Dmx("DmxSmoke", "SmokeStyle=\"7\"")));
    CHECK(bare->GetFixedTilt() == Approx(80.0f));
    CHECK(bare->GetSmokeStyle() == DmxSmoke::SmokeStyle::Fog);

    auto* c = As<DmxCO2>(s.Add(Dmx("DmxCO2", "EmitterHeads=\"4\" EmitterMaxHeight=\"8\" EmitterTiltChannel=\"1\"")));
    const std::string cx = Serialize(c);
    Show s3;
    auto* cb = As<DmxCO2>(s3.Add(cx));
    CHECK(cb->GetNumHeads() == 4);
    CHECK(cb->GetChanCount() == 8);
    CHECK(cb->GetMaxHeight() == Approx(8.0f));
    CHECK(Serialize(cb) == cx);
}
