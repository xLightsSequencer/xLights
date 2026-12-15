// Snow and bubble machines: their channels, how pixel effects drive the fan,
// the Check Sequence rules, saving, and where the preview puts the flakes and
// bubbles.

#include <algorithm>
#include <array>
#include <cmath>
#include <list>
#include <memory>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <pugixml.hpp>

#include "XmlSerializer/XmlSerializer.h"
#include "models/DMX/DmxBubble.h"
#include "models/DMX/DmxSnow.h"
#include "models/DMX/EmitterPhysics.h"
#include "render/RenderEngine.h"
#include "test_dmx2_support.h"
#include "test_render_common.h"

using Catch::Approx;
using EmitterPhysics::Vec3;

namespace {

constexpr int kFrame = 10; // 500 ms, inside a 0-1000 ms effect

std::string Mdl(const std::string& name, const std::string& type, int start, const std::string& attrs) {
    return "<model name=\"" + name + "\" DisplayAs=\"" + type + "\" StartChannel=\"" + std::to_string(start) +
           "\" StringType=\"Single Color White\" " + attrs + "/>";
}

std::string Serialize(const Model* m) {
    pugi::xml_document doc;
    XmlSerializingVisitor v(&doc);
    m->Accept(v);
    std::ostringstream os;
    doc.save(os, "", pugi::format_raw);
    return os.str();
}

struct Channels {
    static constexpr int kFrameMs = 20;
    std::vector<std::vector<int>> frames;
    Channels(int seconds, int channels) : frames((size_t)(seconds * 1000 / kFrameMs), std::vector<int>((size_t)channels, 0)) {}
    void Set(int ch, int v, int fromMs, int toMs) {
        for (int f = fromMs / kFrameMs; f < toMs / kFrameMs && f < (int)frames.size(); ++f) {
            frames[(size_t)f][(size_t)ch] = v;
        }
    }
    std::vector<DmxEmitter::TimingIssue> Check(const DmxEmitter* e) const {
        return e->CheckOutputTiming((int)frames.size(), kFrameMs, [this](int f, int ch) {
            return ch < (int)frames[(size_t)f].size() ? frames[(size_t)f][(size_t)ch] : 0;
        });
    }
};

std::string All(const std::vector<DmxEmitter::TimingIssue>& issues) {
    std::string s;
    for (const auto& i : issues) {
        s += i.message + "\n";
    }
    return s;
}

std::array<float, 5> R5(float a, float b, float c, float d, float e) {
    return { a, b, c, d, e };
}

std::array<float, 7> R7(float v) {
    std::array<float, 7> r;
    r.fill(v);
    return r;
}

float Dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

} // namespace

TEST_CASE("Snow and bubble machine channels", "[dmx][snow][bubble]") {
    dmx2::Show show;
    auto* sn = dmx2::As<DmxSnow>(show.Add(dmx2::Dmx("DmxSnow", "EmitterHeads=\"2\"")));
    // A fan per machine by default, after the output.
    CHECK(sn->HasFanChannel());
    CHECK(sn->ComputeChannelCount() == 4);
    CHECK(sn->GetRoleChannel(0, DmxEmitter::ChannelRole::Height) == 0);
    CHECK(sn->GetRoleChannel(0, DmxEmitter::ChannelRole::Fan) == 1);
    CHECK(sn->GetRoleChannel(1, DmxEmitter::ChannelRole::Fan) == 3);
    const auto names = sn->GenerateNodeNames();
    REQUIRE(names.size() >= 4);
    CHECK(names[0] == "Machine 1 Output");
    CHECK(names[1] == "Machine 1 Fan");
    sn->SetHasFanChannel(false);
    CHECK(sn->ComputeChannelCount() == 2);
    CHECK(sn->GetRoleChannel(0, DmxEmitter::ChannelRole::Fan) == -1);

    auto* b = dmx2::As<DmxBubble>(show.Add(dmx2::Dmx("DmxBubble", "EmitterHeads=\"1\"")));
    // Output only by default.
    CHECK_FALSE(b->HasFanChannel());
    CHECK(b->ComputeChannelCount() == 1);
    b->SetHasFanChannel(true);
    b->SetColorMode(DmxBubble::ColorMode::RGB);
    CHECK(b->ComputeChannelCount() == 5);
    CHECK(b->GetRoleChannel(0, DmxEmitter::ChannelRole::Fan) == 1);
    CHECK(b->GetRoleChannel(0, DmxEmitter::ChannelRole::Red) == 2);
    CHECK(b->GetRoleChannel(0, DmxEmitter::ChannelRole::Blue) == 4);

    // Other emitters have no fan.
    auto* sm = dmx2::As<DmxEmitter>(show.Add(dmx2::Dmx("DmxSmoke", "EmitterHeads=\"1\" EmitterFan=\"1\"")));
    CHECK_FALSE(sm->HasFanChannel());
    CHECK(sm->ComputeChannelCount() == 1);

    // Neither is a fire machine, so Enable SFX Output leaves them alone.
    CHECK_FALSE(sn->IsFireMachine());
    CHECK_FALSE(b->IsFireMachine());
}

TEST_CASE("Fan modes on Per Head buffers", "[dmx][snow][render]") {
    auto run = [](const std::string& attrs) {
        renderhelp::ShowSpec s;
        s.models = Mdl("S", "DmxSnow", 1, "EmitterHeads=\"2\" " + attrs);
        s.modelElements = { "S" };
        s.durationMs = 1500;
        s.effects = { renderhelp::Eff("S", 0, "On", 0, 1000, renderhelp::Pal("#808080"), "B_CHOICE_BufferStyle=Per Head") };
        return renderhelp::Render(s);
    };
    // Follows Output (the default): the fan runs at Fan Level while the pump does.
    auto r = run("");
    REQUIRE(r.rendered);
    for (int k = 0; k < 2; ++k) {
        INFO("machine " << k);
        CHECK(r.at(kFrame, k * 2) == 128);
        CHECK(r.at(kFrame, k * 2 + 1) == 255);
        CHECK(r.at(r.frames - 1, k * 2) == 0);
        CHECK(r.at(r.frames - 1, k * 2 + 1) == 0);
    }
    r = run("EmitterFanLevel=\"180\"");
    REQUIRE(r.rendered);
    CHECK(r.at(kFrame, 1) == 180);

    // Held: at Fan Level in every frame, after the effect too.
    r = run("EmitterFanMode=\"0\" EmitterFanLevel=\"200\"");
    REQUIRE(r.rendered);
    CHECK(r.at(kFrame, 0) == 128);
    CHECK(r.at(kFrame, 1) == 200);
    CHECK(r.at(r.frames - 1, 0) == 0);
    CHECK(r.at(r.frames - 1, 1) == 200);
    CHECK(r.at(r.frames - 1, 3) == 200);

    // DMX effect only: pixel effects leave the fan off.
    r = run("EmitterFanMode=\"2\"");
    REQUIRE(r.rendered);
    CHECK(r.at(kFrame, 0) == 128);
    CHECK(r.at(kFrame, 1) == 0);
}

TEST_CASE("A held fan is written into every frame; other fan modes aren't", "[dmx][snow][bubble]") {
    dmx2::Show show;
    auto* sn = dmx2::As<DmxSnow>(show.Add(dmx2::Dmx("DmxSnow", "EmitterHeads=\"2\" EmitterFanMode=\"0\" EmitterFanLevel=\"150\"")));
    std::vector<std::pair<uint32_t, uint8_t>> held;
    sn->GetHeldChannels(held);
    const uint32_t first = sn->GetFirstChannel();
    REQUIRE(held.size() == 2);
    CHECK(held[0] == std::make_pair(first + 1, (uint8_t)150));
    CHECK(held[1] == std::make_pair(first + 3, (uint8_t)150));
    for (auto mode : { DmxEmitter::FanMode::FollowsOutput, DmxEmitter::FanMode::DmxOnly }) {
        sn->SetFanMode(mode);
        held.clear();
        sn->GetHeldChannels(held);
        CHECK(held.empty());
    }
    // A held mode with no fan channel holds nothing.
    sn->SetFanMode(DmxEmitter::FanMode::Held);
    sn->SetHasFanChannel(false);
    held.clear();
    sn->GetHeldChannels(held);
    CHECK(held.empty());
}

TEST_CASE("Snow and bubbles: running with too little fan is reported", "[dmx][snow][bubble][check]") {
    dmx2::Show show;
    auto* sn = dmx2::As<DmxSnow>(show.Add(dmx2::Dmx("DmxSnow", "EmitterHeads=\"2\"")));
    REQUIRE(sn->GetName().size() > 0);
    CHECK(sn->GetFanMin() == 64);
    Channels c(10, sn->GetDmxChannelCount());
    // Machine 1: pump with full fan, then a second run with the fan at 30.
    c.Set(0, 200, 1000, 3000);
    c.Set(1, 255, 1000, 3000);
    c.Set(0, 200, 5000, 6000);
    c.Set(1, 30, 5000, 6000);
    // Machine 2: fan low but the pump is off, which is fine.
    c.Set(3, 10, 0, 10000);
    auto issues = c.Check(sn);
    INFO(All(issues));
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].message.find("Snow machine '" + sn->GetName() + "' machine 1: its fluid pump runs with the fan below 64 (Min Fan)") != std::string::npos);
    CHECK(issues[0].timeMs == 5000);
    // The limit is the model's.
    sn->SetFanMin(20);
    CHECK(c.Check(sn).empty());

    // A bubble machine without a fan channel has nothing to check.
    auto* b = dmx2::As<DmxBubble>(show.Add(dmx2::Dmx("DmxBubble", "EmitterHeads=\"1\"")));
    Channels cb(5, b->GetDmxChannelCount());
    cb.Set(0, 255, 0, 5000);
    CHECK(cb.Check(b).empty());
    b->SetHasFanChannel(true);
    Channels cf(5, b->GetDmxChannelCount());
    cf.Set(0, 255, 1000, 2000);
    auto bi = cf.Check(b);
    INFO(All(bi));
    REQUIRE(bi.size() == 1);
    CHECK(bi[0].message.find("Bubble machine") != std::string::npos);
    CHECK(bi[0].timeMs == 1000);
}

TEST_CASE("Snow and bubbles: a long run is reported only with Max Run set", "[dmx][snow][bubble][check]") {
    dmx2::Show show;
    auto* sn = dmx2::As<DmxSnow>(show.Add(dmx2::Dmx("DmxSnow", "EmitterHeads=\"1\" EmitterFan=\"0\"")));
    CHECK(sn->GetMaxRunS() == Approx(0.0f));
    Channels c(30, sn->GetDmxChannelCount());
    c.Set(0, 255, 2000, 22000);
    CHECK(c.Check(sn).empty());
    sn->SetMaxRunS(15.0f);
    auto issues = c.Check(sn);
    INFO(All(issues));
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].message.find("it runs for more than 15 s without a break (Max Run)") != std::string::npos);
    CHECK(issues[0].timeMs == 2000);

    auto* b = dmx2::As<DmxBubble>(show.Add(dmx2::Dmx("DmxBubble", "EmitterHeads=\"1\" BubbleMaxRun=\"10\"")));
    Channels cb(30, b->GetDmxChannelCount());
    cb.Set(0, 255, 2000, 22000);
    REQUIRE(cb.Check(b).size() == 1);
}

TEST_CASE("A fan level below the minimum is flagged in the model's settings", "[dmx][snow]") {
    dmx2::Show show;
    auto* sn = dmx2::As<DmxSnow>(show.Add(dmx2::Dmx("DmxSnow", "EmitterHeads=\"1\" EmitterFanLevel=\"40\"")));
    auto has = [&] {
        for (const auto& s : sn->CheckModelSettings()) {
            if (s.find("Fan Level (40) below its Min Fan (64)") != std::string::npos) {
                return true;
            }
        }
        return false;
    };
    CHECK(has());
    sn->SetFanMode(DmxEmitter::FanMode::DmxOnly);
    CHECK_FALSE(has());
}

TEST_CASE("Snow and bubble settings save and load", "[dmx][snow][bubble][xml]") {
    dmx2::Show show;
    auto* sn = dmx2::As<DmxSnow>(show.Add(dmx2::Dmx("DmxSnow", "EmitterHeads=\"3\"")));
    CHECK(sn->GetDropHeight() == Approx(4.0f));
    CHECK(sn->GetFanMode() == DmxEmitter::FanMode::FollowsOutput);
    sn->SetHasFanChannel(false);
    sn->SetFanMode(DmxEmitter::FanMode::Held);
    sn->SetFanLevel(170);
    sn->SetFanMin(90);
    sn->SetDropHeight(6.5f);
    sn->SetMaxRunS(45.0f);
    const std::string xml = Serialize(sn);
    INFO(xml);
    auto* back = dmx2::As<DmxSnow>(show.Add(xml));
    CHECK_FALSE(back->HasFanChannel());
    CHECK(back->GetFanMode() == DmxEmitter::FanMode::Held);
    CHECK(back->GetFanLevel() == 170);
    CHECK(back->GetFanMin() == 90);
    CHECK(back->GetDropHeight() == Approx(6.5f));
    CHECK(back->GetMaxRunS() == Approx(45.0f));
    CHECK(back->ComputeChannelCount() == 3);

    auto* b = dmx2::As<DmxBubble>(show.Add(dmx2::Dmx("DmxBubble", "EmitterHeads=\"2\"")));
    b->SetHasFanChannel(true);
    b->SetColorMode(DmxBubble::ColorMode::RGB);
    b->SetBubbleSizeCm(7.5f);
    b->SetMaxRunS(20.0f);
    auto* bb = dmx2::As<DmxBubble>(show.Add(Serialize(b)));
    CHECK(bb->HasFanChannel());
    CHECK(bb->GetColorMode() == DmxBubble::ColorMode::RGB);
    CHECK(bb->GetBubbleSizeCm() == Approx(7.5f));
    CHECK(bb->GetMaxRunS() == Approx(20.0f));
    CHECK(bb->ComputeChannelCount() == 10);

    // Fan and drop settings are only written for machines that have them.
    const std::string sx = Serialize(show.Add(dmx2::Dmx("DmxSmoke", "EmitterHeads=\"1\"")));
    CHECK(sx.find("EmitterFan") == std::string::npos);
    CHECK(sx.find("EmitterDropHeight") == std::string::npos);
}

TEST_CASE("A flake is blown out on the air, then drifts down", "[dmx][snow][preview]") {
    const Vec3 dir = EmitterPhysics::AimDirection(40.0f, 0.0f);
    const auto r = R5(0.5f, 0.0f, 0.0f, 0.5f, 0.5f);
    Vec3 p;
    REQUIRE(DmxSnow::FlakeAt(dir, 6.0f, 0.0f, 4.0f, 1.0f, 0.0f, r, p));
    CHECK(std::hypot(p.x, p.y) == Approx(0.0f).margin(1e-5));
    // Blown out toward +x and up at first.
    REQUIRE(DmxSnow::FlakeAt(dir, 6.0f, 0.0f, 4.0f, 1.0f, 1.0f, r, p));
    CHECK(p.x > 2.0f);
    CHECK(p.y > 1.5f);
    // Then the air lets go and it falls steadily at its own speed (0.675 m/s).
    Vec3 a, b;
    REQUIRE(DmxSnow::FlakeAt(dir, 6.0f, 0.0f, 4.0f, 1.0f, 5.0f, r, a));
    REQUIRE(DmxSnow::FlakeAt(dir, 6.0f, 0.0f, 4.0f, 1.0f, 6.0f, r, b));
    CHECK(a.y - b.y == Approx(0.675f).margin(0.02f));
    CHECK(std::abs(b.x - a.x) < 0.1f);
    // Gone once it has fallen the drop height below the machine.
    float landed = -1.0f;
    for (float t = 0.0f; t < 60.0f; t += 0.05f) {
        if (!DmxSnow::FlakeAt(dir, 6.0f, 0.0f, 4.0f, 1.0f, t, r, p)) {
            landed = t;
            break;
        }
        CHECK(p.y > -4.0f);
    }
    CHECK(landed > 5.0f);
    CHECK(landed < DmxSnow::FlakeLife(6.0f, 4.0f));
    // Less fan, less throw; with none it only dribbles.
    Vec3 full, low, none;
    REQUIRE(DmxSnow::FlakeAt(dir, 6.0f, 0.0f, 4.0f, 1.0f, 3.0f, r, full));
    REQUIRE(DmxSnow::FlakeAt(dir, 6.0f, 0.0f, 4.0f, 0.3f, 3.0f, r, low));
    REQUIRE(DmxSnow::FlakeAt(dir, 6.0f, 0.0f, 4.0f, 0.0f, 3.0f, r, none));
    CHECK(low.x < full.x * 0.5f);
    CHECK(none.x < full.x * 0.15f);
}

TEST_CASE("Every flake lands within the model's particle life", "[dmx][snow][preview]") {
    const float life = DmxSnow::FlakeLife(6.0f, 4.0f);
    for (float tilt : { 0.0f, 40.0f, 85.0f }) {
        const Vec3 dir = EmitterPhysics::AimDirection(tilt, 0.0f);
        for (int i = 0; i < 50; ++i) {
            std::array<float, 5> r;
            for (int k = 0; k < 5; ++k) {
                r[k] = EmitterPhysics::Hash01(i, k, 3);
            }
            // The slowest, highest-thrown flakes take longest.
            r[0] = 0.999f;
            r[3] = 0.0f;
            Vec3 p;
            INFO("tilt " << tilt << " flake " << i);
            CHECK_FALSE(DmxSnow::FlakeAt(dir, 6.0f, 35.0f, 4.0f, 1.0f, life, r, p));
        }
    }
}

TEST_CASE("A bubble forms, is blown out, sinks slowly, wanders and pops", "[dmx][bubble][preview]") {
    const Vec3 dir = EmitterPhysics::AimDirection(55.0f, 0.0f);
    const auto r = R7(0.5f);
    // Life with r5 = 0.5 is 2 + 8 * 0.5^1.5 s.
    const float life = 2.0f + 8.0f * std::pow(0.5f, 1.5f);
    auto at = [&](float t) { return DmxBubble::BubbleAt(dir, 3.0f, 0.0f, 2.5f, 4.0f, 1.0f, t, r); };
    // Grows as it leaves the wand, to about its size.
    CHECK(at(0.0f).alive);
    CHECK(at(0.0f).radius == Approx(0.02f * 0.4f));
    CHECK(at(0.5f).radius == Approx(0.02f));
    // Blown out, then drifting slowly.
    const auto b1 = at(1.0f);
    const auto b2 = at(life - 0.2f);
    CHECK(b1.center.x > 1.0f);
    CHECK(b2.center.y < b1.center.y + 0.3f);
    CHECK(b2.center.y > b1.center.y - 1.0f);
    // Pops at the end of its life, flying apart as it goes.
    const auto popping = at(life - DmxBubble::kPopS * 0.5f);
    CHECK(popping.alive);
    CHECK(popping.pop == Approx(0.5f).margin(0.01f));
    CHECK(popping.radius > 0.02f);
    CHECK_FALSE(at(life + 0.01f).alive);
    // Bigger bubbles for a bigger size.
    CHECK(DmxBubble::BubbleAt(dir, 3.0f, 0.0f, 2.5f, 8.0f, 1.0f, 0.5f, r).radius == Approx(0.04f));
    // Every bubble is gone by the longest life.
    for (int i = 0; i < 40; ++i) {
        std::array<float, 7> rr;
        for (int k = 0; k < 7; ++k) {
            rr[k] = EmitterPhysics::Hash01(i, k, 9);
        }
        CHECK_FALSE(DmxBubble::BubbleAt(dir, 3.0f, 40.0f, 2.5f, 4.0f, 1.0f, DmxBubble::kMaxLifeS, rr).alive);
    }
    // One that sinks to the ground pops there.
    const auto low = DmxBubble::BubbleAt(EmitterPhysics::AimDirection(85.0f, 0.0f), 3.0f, 0.0f, 0.05f, 4.0f, 1.0f, 3.0f, R7(0.99f));
    CHECK_FALSE(low.alive);
}

TEST_CASE("A bubble is drawn as a ring facing the camera", "[dmx][bubble][preview]") {
    DmxBubble::Bubble b;
    b.alive = true;
    b.center = { 1.0f, 2.0f, 3.0f };
    b.radius = 0.1f;
    const Vec3 right{ 0.0f, 0.0f, -1.0f };
    const Vec3 up{ 0.0f, 1.0f, 0.0f };
    std::vector<std::array<float, 5>> tris;
    DmxBubble::BubbleTriangles(b, right, up, tris);
    REQUIRE(!tris.empty());
    CHECK(tris.size() % 3 == 0);
    const Vec3 fwd{ 1.0f, 0.0f, 0.0f }; // toward the viewer for this right/up
    float maxR = 0.0f;
    for (const auto& v : tris) {
        const Vec3 d{ v[0] - b.center.x, v[1] - b.center.y, v[2] - b.center.z };
        CHECK(Dot(d, fwd) == Approx(0.0f).margin(1e-6));
        maxR = std::max(maxR, std::sqrt(Dot(d, d)));
        if (v[4] >= 0.0f) {
            // The rim is bright; the middle of the film is clear.
            const float rr = std::sqrt(Dot(d, d));
            if (rr > 0.099f) {
                CHECK(v[3] == Approx(1.0f));
            } else {
                CHECK(v[3] == Approx(0.0f));
            }
        }
    }
    CHECK(maxR == Approx(0.1f).margin(1e-4));
    // A popping bubble loses its glint and fades.
    b.pop = 0.5f;
    tris.clear();
    DmxBubble::BubbleTriangles(b, right, up, tris);
    for (const auto& v : tris) {
        CHECK(v[4] >= 0.0f);
        CHECK(v[3] <= 0.5f);
    }
}

TEST_CASE("The snow preview: more output, more flakes; less fan, a shorter throw", "[dmx][snow][preview]") {
    dmx2::Show show;
    auto* sn = dmx2::As<DmxSnow>(show.Add(dmx2::Dmx("DmxSnow", "EmitterHeads=\"1\" EmitterResponse=\"0\" EmitterFixedTilt=\"60\"")));
    auto draw = [&](uint8_t output, uint8_t fan) {
        dmx2::ClearChans(sn);
        dmx2::Chan(sn, 1, output);
        dmx2::Chan(sn, 2, fan);
        // A fresh preview each time, so it starts from this state.
        static int n = 0;
        dmx2::FakePreview p;
        p.name = "Snow " + std::to_string(++n);
        p.frameTime = 20000;
        dmx2::DrawEffect(sn, p);
        float maxX = -10.0f;
        for (const auto& v : p.TransAcc().v) {
            maxX = std::max(maxX, v.x);
        }
        return std::make_pair(p.TransAcc().v.size(), maxX);
    };
    const auto full = draw(255, 255);
    const auto light = draw(64, 255);
    const auto calm = draw(255, 40);
    const auto off = draw(0, 255);
    CHECK(full.first > 1000);
    CHECK(light.first < full.first / 2);
    CHECK(light.first > full.first / 8);
    CHECK(calm.second < full.second);
    CHECK(off.first == 0);
}

TEST_CASE("The bubble preview draws rings, tinted by the lights", "[dmx][bubble][preview]") {
    dmx2::Show show;
    auto* b = dmx2::As<DmxBubble>(show.Add(dmx2::Dmx("DmxBubble", "EmitterHeads=\"1\" EmitterResponse=\"0\" BubbleLights=\"1\"")));
    auto draw = [&](uint8_t output, uint8_t red) {
        dmx2::ClearChans(b);
        dmx2::Chan(b, 1, output);
        dmx2::Chan(b, 2, red);
        static int n = 0;
        auto p = std::make_unique<dmx2::FakePreview>();
        p->name = "Bubbles " + std::to_string(++n);
        p->frameTime = 20000;
        dmx2::DrawEffect(b, *p);
        return p;
    };
    auto p = draw(255, 255);
    const auto& v = p->TransAcc().v;
    REQUIRE(v.size() > 3000);
    // Drawn as triangles, not points.
    CHECK(p->ctx.pointDraws == 0);
    int triVerts = 0;
    for (const auto& t : p->ctx.triangles) {
        if (t.acc == &p->TransAcc()) {
            triVerts += t.count;
        }
    }
    CHECK(triVerts == (int)v.size());
    long red = 0, blue = 0;
    for (const auto& x : v) {
        red += x.c.red;
        blue += x.c.blue;
    }
    CHECK(red > blue * 3 / 2);
    auto off = draw(0, 255);
    CHECK(off->TransAcc().v.empty());
}

TEST_CASE("Bubble-haze machines: the haze channel", "[dmx][bubble][render]") {
    dmx2::Show show;
    auto* b = dmx2::As<DmxBubble>(show.Add(dmx2::Dmx("DmxBubble", "EmitterHeads=\"2\" EmitterFan=\"1\" BubbleHaze=\"1\"")));
    // Output, fan, haze per machine.
    CHECK(b->ComputeChannelCount() == 6);
    CHECK(b->GetHazeChannel(0) == 2);
    CHECK(b->GetHazeChannel(1) == 5);
    const auto names = b->GenerateNodeNames();
    REQUIRE(names.size() >= 3);
    CHECK(names[2] == "Machine 1 Haze");
    b->SetHasHaze(false);
    CHECK(b->ComputeChannelCount() == 4);
    CHECK(b->GetHazeChannel(0) == -1);

    // Per Head: the haze is left to the DMX effect unless pixel effects may drive it.
    auto run = [](const std::string& attrs) {
        renderhelp::ShowSpec s;
        s.models = Mdl("B", "DmxBubble", 1, "EmitterHeads=\"2\" BubbleHaze=\"1\" " + attrs);
        s.modelElements = { "B" };
        s.durationMs = 1500;
        s.effects = { renderhelp::Eff("B", 0, "On", 0, 1000, renderhelp::Pal("#808080"), "B_CHOICE_BufferStyle=Per Head") };
        return renderhelp::Render(s);
    };
    auto r = run("");
    REQUIRE(r.rendered);
    CHECK(r.at(kFrame, 0) == 128);
    CHECK(r.at(kFrame, 1) == 0);
    CHECK(r.at(kFrame, 3) == 0);
    r = run("BubbleHazePixels=\"1\"");
    REQUIRE(r.rendered);
    CHECK(r.at(kFrame, 0) == 128);
    CHECK(r.at(kFrame, 1) == 255);
    CHECK(r.at(kFrame, 3) == 255);
    CHECK(r.at(r.frames - 1, 1) == 0);
}

TEST_CASE("Bubble-haze machines: haze before the heater has warmed up is reported", "[dmx][bubble][check]") {
    dmx2::Show show;
    auto* b = dmx2::As<DmxBubble>(show.Add(dmx2::Dmx("DmxBubble", "EmitterHeads=\"1\" BubbleHaze=\"1\" BubbleHazeWarmUp=\"60\"")));
    REQUIRE(b->GetHazeChannel(0) == 1);
    Channels early(120, 2);
    early.Set(0, 255, 0, 120000);
    early.Set(1, 200, 10000, 20000);
    early.Set(1, 200, 30000, 40000);
    auto issues = early.Check(b);
    INFO(All(issues));
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].message.find("Haze Warm-Up") != std::string::npos);
    CHECK(issues[0].timeMs == 10000);
    // Haze only after the warm-up is fine.
    Channels late(120, 2);
    late.Set(0, 255, 0, 120000);
    late.Set(1, 200, 70000, 80000);
    CHECK(late.Check(b).empty());
    // 0 turns the check off.
    b->SetHazeWarmUpS(0);
    CHECK(early.Check(b).empty());
}

TEST_CASE("Bubble-haze settings save and load", "[dmx][bubble][xml]") {
    dmx2::Show show;
    auto* b = dmx2::As<DmxBubble>(show.Add(dmx2::Dmx("DmxBubble", "EmitterHeads=\"1\"")));
    CHECK(Serialize(b).find("BubbleHaze") == std::string::npos);
    b->SetHasHaze(true);
    b->SetHazeFromPixels(true);
    b->SetHazeWarmUpS(90);
    auto* back = dmx2::As<DmxBubble>(show.Add(Serialize(b)));
    CHECK(back->HasHaze());
    CHECK(back->GetHazeFromPixels());
    CHECK(back->GetHazeWarmUpS() == 90);
    CHECK(back->ComputeChannelCount() == 2);
}

TEST_CASE("A hazy bubble lets its fog out where it pops", "[dmx][bubble][preview]") {
    const Vec3 dir = EmitterPhysics::AimDirection(55.0f, 0.0f);
    const auto r = R7(0.5f);
    const float life = 2.0f + 8.0f * std::pow(0.5f, 1.5f);
    auto wisp = [&](float t) { return DmxBubble::WispAt(dir, 3.0f, 0.0f, 100.0f, 4.0f, 1.0f, t, r); };
    CHECK_FALSE(wisp(life - 0.1f).alive);
    const auto popped = DmxBubble::BubbleAt(dir, 3.0f, 0.0f, 100.0f, 4.0f, 1.0f, life - 0.001f, r);
    const auto w0 = wisp(life + 0.001f);
    REQUIRE(w0.alive);
    CHECK(w0.fade == Approx(1.0f).margin(0.01f));
    CHECK(w0.center.x == Approx(popped.center.x).margin(1e-3));
    CHECK(w0.center.y == Approx(popped.center.y).margin(1e-2));
    const auto w1 = wisp(life + DmxBubble::kWispS * 0.5f);
    REQUIRE(w1.alive);
    CHECK(w1.fade == Approx(0.5f).margin(0.01f));
    CHECK(w1.radius > w0.radius * 1.5f);
    CHECK(w1.center.y > w0.center.y);
    CHECK_FALSE(wisp(life + DmxBubble::kWispS).alive);
    // One that popped on the ground lets nothing out in the air.
    CHECK_FALSE(DmxBubble::WispAt(EmitterPhysics::AimDirection(85.0f, 0.0f), 3.0f, 0.0f, 0.05f, 4.0f, 1.0f, 3.0f, R7(0.99f)).alive);
}

TEST_CASE("The bubble preview fills hazy bubbles with fog", "[dmx][bubble][preview]") {
    dmx2::Show show;
    auto* b = dmx2::As<DmxBubble>(show.Add(dmx2::Dmx("DmxBubble", "EmitterHeads=\"1\" EmitterResponse=\"0\" BubbleHaze=\"1\"")));
    auto fogVerts = [&](uint8_t haze) {
        dmx2::ClearChans(b);
        dmx2::Chan(b, 1, 255);
        dmx2::Chan(b, 2, haze);
        static int n = 0;
        dmx2::FakePreview p;
        p.name = "Haze " + std::to_string(++n);
        p.frameTime = 20000;
        dmx2::DrawEffect(b, p);
        // Fog is the unlit bubble colour lifted toward white, with no rainbow.
        // Inside a bubble it is thicker in the middle (alpha 0.55 of full)
        // than any wisp a popped one leaves (0.4 at most).
        int fog = 0, filled = 0;
        for (const auto& v : p.TransAcc().v) {
            if (v.c.red == 208 && v.c.green == 210 && v.c.blue == 215) {
                ++fog;
                if (v.c.alpha >= 130) ++filled;
            }
        }
        return std::make_tuple(fog, filled, (int)p.TransAcc().v.size());
    };
    const auto clear = fogVerts(0);
    const auto hazy = fogVerts(255);
    CHECK(std::get<0>(clear) == 0);
    CHECK(std::get<0>(hazy) > 1000);
    CHECK(std::get<1>(hazy) > 100);
    CHECK(std::get<2>(hazy) > std::get<2>(clear));
}
