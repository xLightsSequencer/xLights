#include <cmath>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <pugixml.hpp>

#include "XmlSerializer/XmlSerializer.h"
#include "models/DMX/DmxColdSpark.h"
#include "models/DMX/DmxFlame.h"
#include "models/DMX/DmxFountain.h"
#include "models/DMX/EmitterPhysics.h"
#include "models/Model.h"
#include "models/ModelManager.h"
#include "outputs/OutputManager.h"

using Catch::Approx;

namespace {

struct ShowFixture {
    OutputManager om;
    ModelManager mm{ &om };

    Model* Add(const std::string& xml) {
        pugi::xml_document doc;
        REQUIRE(doc.load_string(xml.c_str()));
        Model* m = mm.createAndAddModel(doc.first_child(), 100, 100);
        mm.RecalcStartChannels();
        return m;
    }
};

std::string Serialize(const Model* m) {
    pugi::xml_document doc;
    XmlSerializingVisitor v(&doc);
    m->Accept(v);
    std::ostringstream os;
    doc.save(os, "", pugi::format_raw);
    return os.str();
}

std::string Fountain(const std::string& attrs) {
    return "<model name=\"F\" DisplayAs=\"DmxFountain\" StartChannel=\"1\" StringType=\"Single Color White\" " + attrs + "/>";
}

DmxFountain* AsFountain(Model* m) {
    auto* f = dynamic_cast<DmxFountain*>(m);
    REQUIRE(f != nullptr);
    return f;
}

std::string ColdSpark(const std::string& attrs) {
    return "<model name=\"S\" DisplayAs=\"DmxColdSpark\" StartChannel=\"1\" StringType=\"Single Color White\" " + attrs + "/>";
}

DmxColdSpark* AsColdSpark(Model* m) {
    auto* s = dynamic_cast<DmxColdSpark*>(m);
    REQUIRE(s != nullptr);
    return s;
}

} // namespace

// --- physics ---------------------------------------------------------------

TEST_CASE("Fountain command follows the height curve", "[dmx][fountain]") {
    using namespace EmitterPhysics;
    CHECK(CommandFromValue(0, 255, 1.0f) == 0.0f);
    CHECK(CommandFromValue(255, 255, 1.0f) == Approx(1.0f));
    CHECK(CommandFromValue(300, 255, 1.0f) == Approx(1.0f));
    CHECK(CommandFromValue(-4, 255, 1.0f) == 0.0f);
    CHECK(CommandFromValue(51, 255, 1.0f) == Approx(0.2f));
    CHECK(CommandFromValue(32768, 65535, 2.0f) == Approx(0.25f).epsilon(0.001));
    // A bad curve falls back to linear rather than producing NaN.
    CHECK(CommandFromValue(51, 255, 0.0f) == Approx(0.2f));
}

TEST_CASE("Fountain pump slews at the response rate", "[dmx][fountain]") {
    using namespace EmitterPhysics;
    CHECK(Slew(0.0f, 1.0f, 250.0, 1000.0f) == Approx(0.25f));
    CHECK(Slew(1.0f, 0.0f, 250.0, 1000.0f) == Approx(0.75f));
    CHECK(Slew(0.0f, 0.1f, 250.0, 1000.0f) == Approx(0.1f)); // no overshoot
    CHECK(Slew(0.3f, 0.9f, 10.0, 0.0f) == Approx(0.9f));     // instant pump
    CHECK(Slew(0.3f, 0.9f, -50.0, 1000.0f) == Approx(0.3f)); // time never runs backwards
}

TEST_CASE("Fountain ballistics reach the requested height", "[dmx][fountain]") {
    using namespace EmitterPhysics;
    for (float h : { 0.5f, 3.0f, 10.0f, 40.0f }) {
        INFO(h);
        float v0 = LaunchSpeed(h);
        float t = FlightTime(h);
        CHECK(HeightAt(v0, t / 2.0f) == Approx(h).epsilon(0.001));
        CHECK(HeightAt(v0, t) == Approx(0.0f).margin(0.001));
    }
    CHECK(LaunchSpeed(0.0f) == 0.0f);
    CHECK(FlightTime(-1.0f) == 0.0f);
    // A 10 m jet stays up for about 2.86 s.
    CHECK(FlightTime(10.0f) == Approx(2.856f).epsilon(0.01));
}

TEST_CASE("Fountain spray angle is the full cone width", "[dmx][fountain]") {
    using namespace EmitterPhysics;
    constexpr float kDeg = 3.14159265f / 180.0f;
    CHECK(SprayHalfAngle(4.0f) == Approx(2.0f * kDeg));
    CHECK(SprayHalfAngle(30.0f) == Approx(15.0f * kDeg));
    // Zero still gives the drops a little spread so the jet is visible.
    CHECK(SprayHalfAngle(0.0f) == Approx(0.25f * kDeg));
    // The edge drop of a 4 degree cone on a 3 m jet lands about 0.42 m out.
    float v0 = LaunchSpeed(3.0f);
    float landing = v0 * std::sin(SprayHalfAngle(4.0f)) * FlightTime(3.0f);
    CHECK(landing == Approx(0.42f).epsilon(0.02));
}

TEST_CASE("Fountain drop hash is deterministic and in range", "[dmx][fountain]") {
    using namespace EmitterPhysics;
    std::set<float> seen;
    for (uint32_t a = 0; a < 4; ++a) {
        for (int64_t b = -50; b < 50; ++b) {
            for (uint32_t c = 0; c < 6; ++c) {
                float v = Hash01(a, b, c);
                CHECK(v >= 0.0f);
                CHECK(v < 1.0f);
                CHECK(v == Hash01(a, b, c));
                seen.insert(v);
            }
        }
    }
    CHECK(seen.size() > 2000); // 2400 inputs, essentially no collisions
}

// --- jet history -------------------------------------------------------------

TEST_CASE("Fountain history starts steady so a scrubbed-to jet is fully formed", "[dmx][fountain]") {
    EmitterHistory h;
    CHECK(h.Advance(10000, 0.8f, true, xlRED, 1000.0f, 3000));
    float cmd = 0;
    bool open = false;
    xlColor c;
    REQUIRE(h.StateAt(7000.0, 1000.0f, cmd, open, c));
    CHECK(cmd == Approx(0.8f));
    CHECK(open);
    CHECK(c == xlRED);
    REQUIRE(h.StateAt(10000.0, 1000.0f, cmd, open, c));
    CHECK(cmd == Approx(0.8f));
    CHECK_FALSE(h.StateAt(6999.0, 1000.0f, cmd, open, c));
}

TEST_CASE("Fountain history ramps the pump between frames", "[dmx][fountain]") {
    EmitterHistory h;
    h.Advance(0, 0.0f, true, xlBLUE, 1000.0f, 3000);
    // Frame at 50 ms asks for full height; the pump needs 1 s to get there.
    for (int64_t ms = 50; ms <= 1500; ms += 50) {
        CHECK_FALSE(h.Advance(ms, 1.0f, true, xlBLUE, 1000.0f, 3000));
    }
    float cmd = 0;
    bool open = false;
    xlColor c;
    REQUIRE(h.StateAt(50.0, 1000.0f, cmd, open, c));
    CHECK(cmd == Approx(0.0f));
    REQUIRE(h.StateAt(550.0, 1000.0f, cmd, open, c));
    CHECK(cmd == Approx(0.5f));
    REQUIRE(h.StateAt(575.0, 1000.0f, cmd, open, c)); // between frames
    CHECK(cmd == Approx(0.525f));
    REQUIRE(h.StateAt(1200.0, 1000.0f, cmd, open, c));
    CHECK(cmd == Approx(1.0f));
}

TEST_CASE("Fountain history treats jumps as seeks", "[dmx][fountain]") {
    EmitterHistory h;
    h.Advance(1000, 0.0f, true, xlBLUE, 1000.0f, 3000);
    CHECK_FALSE(h.Advance(1050, 1.0f, true, xlBLUE, 1000.0f, 3000));
    CHECK(h.Advance(900, 1.0f, true, xlBLUE, 1000.0f, 3000));  // backwards
    CHECK(h.Advance(1500, 0.5f, true, xlBLUE, 1000.0f, 3000)); // > 500 ms forward
    float cmd = 0;
    bool open = false;
    xlColor c;
    REQUIRE(h.StateAt(1000.0, 1000.0f, cmd, open, c));
    CHECK(cmd == Approx(0.5f));
}

TEST_CASE("Fountain history redraw of the same frame picks up edited values", "[dmx][fountain]") {
    EmitterHistory h;
    h.Advance(0, 1.0f, true, xlBLUE, 0.0f, 3000);
    h.Advance(50, 1.0f, true, xlBLUE, 0.0f, 3000);
    size_t n = h.Samples().size();
    h.Advance(50, 0.2f, false, xlGREEN, 0.0f, 3000);
    CHECK(h.Samples().size() == n);
    float cmd = 0;
    bool open = true;
    xlColor c;
    REQUIRE(h.StateAt(50.0, 0.0f, cmd, open, c));
    CHECK(cmd == Approx(0.2f));
    CHECK_FALSE(open);
    CHECK(c == xlGREEN);
    REQUIRE(h.StateAt(25.0, 0.0f, cmd, open, c));
    CHECK(cmd == Approx(1.0f));
    CHECK(open);
}

TEST_CASE("Fountain history prunes old frames but keeps the cutoff covered", "[dmx][fountain]") {
    EmitterHistory h;
    h.Advance(0, 0.5f, true, xlBLUE, 0.0f, 1000);
    for (int64_t ms = 50; ms <= 20000; ms += 50) {
        h.Advance(ms, (ms / 50) % 2 ? 1.0f : 0.0f, true, xlBLUE, 0.0f, 1000);
    }
    CHECK(h.Samples().size() <= 1000 / 50 + 3);
    float cmd = 0;
    bool open = false;
    xlColor c;
    CHECK(h.StateAt(19000.0, 0.0f, cmd, open, c));
    CHECK_FALSE(h.StateAt(18000.0, 0.0f, cmd, open, c));
}

// --- model -----------------------------------------------------------------

TEST_CASE("Default fountain is five RGB nozzles", "[dmx][fountain]") {
    ShowFixture f;
    Model* m = f.mm.CreateDefaultModel("DmxFountain", "1");
    REQUIRE(m != nullptr);
    f.mm.AddModel(m);
    auto* fn = AsFountain(m);
    CHECK(fn->GetNumHeads() == 5);
    CHECK(fn->GetChannelsPerHead() == 4);
    CHECK(m->GetChanCount() == 20);
    CHECK(m->IsDMXModel());
    CHECK(m->GetNodeCount() == 20);
}

TEST_CASE("Fountain per-nozzle channel map", "[dmx][fountain]") {
    ShowFixture f;
    auto* fn = AsFountain(f.Add(Fountain("EmitterHeads=\"3\" EmitterHeight16Bit=\"1\" FountainValve=\"1\" FountainColor=\"2\"")));
    CHECK(fn->GetChannelsPerHead() == 7);
    CHECK(fn->GetChanCount() == 21);
    auto ch = fn->GetNozzleChannels(1);
    CHECK(ch.height == 7);
    CHECK(ch.heightFine == 8);
    CHECK(ch.valve == 9);
    CHECK(ch.red == 10);
    CHECK(ch.green == 11);
    CHECK(ch.blue == 12);
    CHECK(ch.white == 13);
    auto bad = fn->GetNozzleChannels(3);
    CHECK(bad.height == -1);
}

TEST_CASE("Fountain grouped channel map", "[dmx][fountain]") {
    ShowFixture f;
    auto* fn = AsFountain(f.Add(Fountain("EmitterHeads=\"4\" FountainValve=\"1\" FountainColor=\"1\" EmitterChannelLayout=\"1\"")));
    CHECK(fn->GetChanCount() == 20);
    auto ch = fn->GetNozzleChannels(2);
    CHECK(ch.height == 2);
    CHECK(ch.heightFine == -1);
    CHECK(ch.valve == 6);
    CHECK(ch.red == 8 + 2 * 3);
    CHECK(ch.blue == 8 + 2 * 3 + 2);
    CHECK(ch.white == -1);

    // Every channel belongs to exactly one nozzle function.
    std::set<int> used;
    for (int i = 0; i < fn->GetNumHeads(); ++i) {
        auto c = fn->GetNozzleChannels(i);
        for (int idx : { c.height, c.valve, c.red, c.green, c.blue }) {
            CHECK(used.insert(idx).second);
        }
    }
    CHECK(used.size() == 20);
    CHECK(*used.rbegin() == 19);
}

TEST_CASE("Fountain with no lights is just heights", "[dmx][fountain]") {
    ShowFixture f;
    auto* fn = AsFountain(f.Add(Fountain("EmitterHeads=\"6\" FountainColor=\"0\"")));
    CHECK(fn->GetChanCount() == 6);
    CHECK(fn->GetNozzleChannels(5).height == 5);
    CHECK(fn->GetNozzleChannels(5).red == -1);
}

TEST_CASE("Fountain names its channels", "[dmx][fountain]") {
    ShowFixture f;
    auto* fn = AsFountain(f.Add(Fountain("EmitterHeads=\"2\" EmitterHeight16Bit=\"1\" FountainColor=\"0\"")));
    auto names = fn->GenerateNodeNames();
    REQUIRE(names.size() == 4);
    CHECK(names[0] == "Nozzle 1 Height");
    CHECK(names[1] == "-Nozzle 1 Height Fine");
    CHECK(names[2] == "Nozzle 2 Height");
    CHECK(fn->GetNodeName(2) == "Nozzle 2 Height");

    ShowFixture f2;
    auto* one = AsFountain(f2.Add(Fountain("EmitterHeads=\"1\" FountainValve=\"1\" FountainColor=\"1\"")));
    auto n1 = one->GenerateNodeNames();
    REQUIRE(n1.size() == 5);
    CHECK(n1[0] == "Height");
    CHECK(n1[1] == "Valve");
    CHECK(n1[2] == "Red");
}

TEST_CASE("Fountain settings and edited node names survive a save and load", "[dmx][fountain]") {
    ShowFixture f;
    auto* fn = AsFountain(f.Add(Fountain("EmitterHeads=\"3\" FountainValve=\"1\" FountainColor=\"0\" EmitterChannelLayout=\"1\" "
                                         "EmitterArrangement=\"1\" EmitterMaxHeight=\"7.5\" EmitterHeightGamma=\"2\" "
                                         "EmitterResponse=\"600\" EmitterSprayAngle=\"12\" NodeNames=\"Left,Middle,Right,LV,MV,RV\"")));
    CHECK(fn->GetNodeName(0) == "Left");
    std::string xml = Serialize(fn);

    ShowFixture f2;
    auto* back = AsFountain(f2.Add(xml));
    CHECK(back->GetNumHeads() == 3);
    CHECK(back->HasValve());
    CHECK(back->GetColorMode() == DmxFountain::ColorMode::None);
    CHECK(back->GetChannelLayout() == DmxFountain::ChannelLayout::Grouped);
    CHECK(back->GetArrangement() == DmxFountain::Arrangement::Ring);
    CHECK(back->GetMaxHeight() == Approx(7.5f));
    CHECK(back->GetHeightGamma() == Approx(2.0f));
    CHECK(back->GetResponseMs() == 600);
    CHECK(back->GetSprayAngle() == Approx(12.0f));
    CHECK(back->GetChanCount() == 6);
    CHECK(back->GetNodeName(0) == "Left");
    CHECK(back->GetNodeName(5) == "RV");
    CHECK(Serialize(back) == xml);
}

TEST_CASE("Fountain channel count follows nozzle changes", "[dmx][fountain]") {
    ShowFixture f;
    auto* fn = AsFountain(f.Add(Fountain("EmitterHeads=\"2\" FountainColor=\"1\"")));
    CHECK(fn->GetNodeCount() == 8);
    fn->SetNumHeads(5);
    fn->Reinitialize();
    CHECK(fn->GetDmxChannelCount() == 20);
    CHECK(fn->GetNodeCount() == 20);
    // Changing the channel map regenerates names instead of keeping stale ones.
    CHECK(fn->GetNodeName(16) == "Nozzle 5 Height");

    fn->SetNumHeads(0);
    CHECK(fn->GetNumHeads() == 1);
    fn->SetNumHeads(100000);
    CHECK(fn->GetNumHeads() == DmxFountain::kMaxHeads);
}

TEST_CASE("Fountain ignores out-of-range enum values from a file", "[dmx][fountain]") {
    ShowFixture f;
    auto* fn = AsFountain(f.Add(Fountain("EmitterHeads=\"2\" FountainColor=\"9\" EmitterChannelLayout=\"-3\" EmitterMaxHeight=\"-4\"")));
    CHECK(fn->GetColorMode() == DmxFountain::ColorMode::None);
    CHECK(fn->GetChannelLayout() == DmxFountain::ChannelLayout::PerHead);
    CHECK(fn->GetMaxHeight() > 0.0f);
    CHECK(fn->GetChanCount() == 2);
}

TEST_CASE("Fountain nozzles sit inside the model box", "[dmx][fountain]") {
    ShowFixture f;
    for (const char* arr : { "0", "1" }) {
        auto* fn = AsFountain(f.Add(Fountain(std::string("EmitterHeads=\"7\" EmitterArrangement=\"") + arr + "\"")));
        float lastX = -1.0f;
        for (int i = 0; i < 7; ++i) {
            float x = 0, z = 0;
            fn->GetHeadPosition(i, x, z);
            CHECK(x > -0.5f);
            CHECK(x < 0.5f);
            CHECK(z > -0.5f);
            CHECK(z < 0.5f);
            if (std::string(arr) == "0") {
                CHECK(x > lastX);
                CHECK(z == 0.0f);
                lastX = x;
            }
        }
    }
}

// --- cold spark --------------------------------------------------------------

// Independent check of the closed-form drag ballistics: step the equations of
// motion (dv/dt = -g - k v) numerically.
static void IntegrateDrag(float vy, float vh, float k, float t, float& y, float& x) {
    double vY = vy, vX = vh, Y = 0, X = 0;
    const double dt = 1e-5;
    for (double s = 0; s < t; s += dt) {
        Y += vY * dt;
        X += vX * dt;
        vY += (-EmitterPhysics::kGravity - k * vY) * dt;
        vX += (-k * vX) * dt;
    }
    y = (float)Y;
    x = (float)X;
}

TEST_CASE("Spark drag ballistics match a numerical integration", "[dmx][coldspark]") {
    using namespace EmitterPhysics;
    const float k = DmxColdSpark::kSparkDrag;
    for (float t : { 0.1f, 0.5f, 1.0f, 2.0f }) {
        INFO(t);
        float y, x;
        IntegrateDrag(9.0f, 2.0f, k, t, y, x);
        CHECK(DragHeightAt(9.0f, k, t) == Approx(y).margin(0.002));
        CHECK(DragDistanceAt(2.0f, k, t) == Approx(x).margin(0.002));
    }
    // No drag falls back to the plain forms.
    CHECK(DragHeightAt(5.0f, 0.0f, 0.4f) == Approx(HeightAt(5.0f, 0.4f)));
    CHECK(DragLaunchSpeed(3.0f, 0.0f) == Approx(LaunchSpeed(3.0f)));
}

TEST_CASE("Spark launch speed reaches the requested height", "[dmx][coldspark]") {
    using namespace EmitterPhysics;
    const float k = DmxColdSpark::kSparkDrag;
    for (float h : { 0.5f, 3.0f, 6.0f }) {
        INFO(h);
        float v0 = DragLaunchSpeed(h, k);
        CHECK(v0 > LaunchSpeed(h)); // drag needs a harder launch
        CHECK(DragApexHeight(v0, k) == Approx(h).epsilon(0.001));
        float flight = DragFlightTime(v0, k);
        CHECK(DragHeightAt(v0, k, flight) == Approx(0.0f).margin(0.001));
        // Sparks hang: the trip takes longer than a drag-free one to the same height.
        CHECK(flight > FlightTime(h));
    }
    CHECK(DragLaunchSpeed(0.0f, k) == 0.0f);
    CHECK(DragFlightTime(0.0f, k) == 0.0f);
}

TEST_CASE("Spark colour cools and fades as it burns", "[dmx][coldspark]") {
    xlColor start = DmxColdSpark::SparkColor(0.0f);
    xlColor mid = DmxColdSpark::SparkColor(0.5f);
    xlColor end = DmxColdSpark::SparkColor(1.0f);
    CHECK(start.alpha == 255);
    CHECK(start.blue > 180); // white-hot
    CHECK(mid.alpha == 255);
    CHECK(mid.blue < start.blue);
    CHECK(end.alpha == 0);
    CHECK(end.red > end.green);
    CHECK(end.green > end.blue);
    CHECK(DmxColdSpark::SparkColor(-1.0f) == start);
}

TEST_CASE("Default cold spark is two armed heads", "[dmx][coldspark]") {
    ShowFixture f;
    Model* m = f.mm.CreateDefaultModel("DmxColdSpark", "1");
    REQUIRE(m != nullptr);
    f.mm.AddModel(m);
    auto* s = AsColdSpark(m);
    CHECK(s->GetNumHeads() == 2);
    CHECK(s->HasArm());
    CHECK(m->GetChanCount() == 4);
    CHECK(m->IsDMXModel());
    CHECK(m->GetNodeName(0) == "Head 1 Height");
    CHECK(m->GetNodeName(1) == "Head 1 Arm");
    CHECK(m->GetNodeName(3) == "Head 2 Arm");
}

TEST_CASE("Cold spark channel maps", "[dmx][coldspark]") {
    ShowFixture f;
    auto* g = AsColdSpark(f.Add(ColdSpark("EmitterHeads=\"3\" EmitterChannelLayout=\"1\"")));
    CHECK(g->GetChanCount() == 6);
    CHECK(g->GetHeightChannel(2) == 2);
    CHECK(g->GetArmChannel(0) == 3);
    CHECK(g->GetArmChannel(2) == 5);
    CHECK(g->GetHeightFineChannel(1) == -1);

    ShowFixture f2;
    auto* p = AsColdSpark(f2.Add(ColdSpark("EmitterHeads=\"2\" EmitterHeight16Bit=\"1\" ColdSparkArm=\"0\"")));
    CHECK(p->GetChanCount() == 4);
    CHECK(p->GetHeightChannel(1) == 2);
    CHECK(p->GetHeightFineChannel(1) == 3);
    CHECK(p->GetArmChannel(1) == -1);
    CHECK(p->GetNodeName(1) == "-Head 1 Height Fine");
    CHECK(p->GetHeightChannel(2) == -1);
}

TEST_CASE("Cold spark settings survive a save and load", "[dmx][coldspark]") {
    ShowFixture f;
    auto* s = AsColdSpark(f.Add(ColdSpark("EmitterHeads=\"4\" EmitterArrangement=\"1\" EmitterMaxHeight=\"5\" "
                                          "EmitterResponse=\"250\" EmitterSprayAngle=\"25\" ColdSparkBurnTime=\"2200\"")));
    std::string xml = Serialize(s);

    ShowFixture f2;
    auto* back = AsColdSpark(f2.Add(xml));
    CHECK(back->GetNumHeads() == 4);
    CHECK(back->HasArm());
    CHECK(back->GetArmMin() == 240);
    CHECK(back->GetArmMax() == 255);
    CHECK(back->GetGateOnValue() == 250);
    CHECK(back->GetArrangement() == DmxEmitter::Arrangement::Ring);
    CHECK(back->GetMaxHeight() == Approx(5.0f));
    CHECK(back->GetResponseMs() == 250);
    CHECK(back->GetSprayAngle() == Approx(25.0f));
    CHECK(back->GetBurnTimeMs() == 2200);
    CHECK(back->GetChanCount() == 8);
    CHECK(Serialize(back) == xml);

    back->SetBurnTimeMs(5);
    CHECK(back->GetBurnTimeMs() == 100);

    // A machine armed by 50-200, writing 120.
    ShowFixture f3;
    auto* w = AsColdSpark(f3.Add(ColdSpark("EmitterHeads=\"1\" ColdSparkArmMin=\"50\" ColdSparkArmMax=\"200\" ColdSparkArmOn=\"120\"")));
    ShowFixture f4;
    auto* wb = AsColdSpark(f4.Add(Serialize(w)));
    CHECK(wb->GetArmMin() == 50);
    CHECK(wb->GetArmMax() == 200);
    CHECK(wb->GetArmOn() == 120);
    CHECK(wb->GetGateOnValue() == 120);
    // The on value is written inside the window, and the window never inverts.
    wb->SetArmOn(255);
    CHECK(wb->GetGateOnValue() == 200);
    wb->SetArmMin(230);
    CHECK(wb->GetArmMax() == 230);
}

TEST_CASE("Emitter types keep their own defaults when attributes are missing", "[dmx][coldspark][fountain]") {
    ShowFixture f;
    auto* s = AsColdSpark(f.Add(ColdSpark("")));
    auto* fn = AsFountain(f.Add(Fountain("")));
    CHECK(s->GetSprayAngle() == Approx(15.0f));
    CHECK(fn->GetSprayAngle() == Approx(4.0f));
    CHECK(s->GetResponseMs() == 300);
    CHECK(fn->GetResponseMs() == 1000);
}

// --- aim, pan and tilt -------------------------------------------------------

TEST_CASE("Aim direction follows tilt from vertical and pan around it", "[dmx][emitter][aim]") {
    using namespace EmitterPhysics;
    auto nearly = [](const Vec3& v, float x, float y, float z) {
        return std::abs(v.x - x) < 1e-4f && std::abs(v.y - y) < 1e-4f && std::abs(v.z - z) < 1e-4f;
    };
    CHECK(nearly(AimDirection(0.0f, 123.0f), 0.0f, 1.0f, 0.0f));
    CHECK(nearly(AimDirection(90.0f, 0.0f), 1.0f, 0.0f, 0.0f));
    CHECK(nearly(AimDirection(90.0f, 90.0f), 0.0f, 0.0f, 1.0f));
    CHECK(nearly(AimDirection(-30.0f, 0.0f), AimDirection(30.0f, 180.0f).x, AimDirection(30.0f, 180.0f).y, AimDirection(30.0f, 180.0f).z));
    const float r = std::sqrt(0.5f);
    CHECK(nearly(AimDirection(45.0f, 90.0f), 0.0f, r, r));
}

TEST_CASE("A spray cone keeps the speed and leans by the cone angle", "[dmx][emitter][aim]") {
    using namespace EmitterPhysics;
    for (auto dir : { AimDirection(0.0f, 0.0f), AimDirection(40.0f, 30.0f), AimDirection(80.0f, -120.0f) }) {
        for (float theta : { 0.0f, 0.05f, 0.4f }) {
            for (float phi : { 0.0f, 1.0f, 4.0f }) {
                Vec3 v = ConeVelocity(dir, 7.0f, theta, phi);
                float len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
                CHECK(len == Approx(7.0f).epsilon(1e-4));
                float cosOff = (v.x * dir.x + v.y * dir.y + v.z * dir.z) / len;
                CHECK(cosOff == Approx(std::cos(theta)).epsilon(1e-4));
            }
        }
    }
}

TEST_CASE("A 45 degree jet lands twice its vertical height away", "[dmx][emitter][aim]") {
    // Range formula: R = v0^2 sin(2a) / g, and v0^2 = 2 g h for a jet that
    // reaches h straight up, so at 45 degrees R = 2h.
    using namespace EmitterPhysics;
    const float h = 3.0f;
    Vec3 v = ConeVelocity(AimDirection(45.0f, 0.0f), LaunchSpeed(h), 0.0f, 0.0f);
    float flight = 2.0f * v.y / kGravity;
    Vec3 p = PositionAt(v, 0.0f, flight);
    CHECK(p.x == Approx(2.0f * h).epsilon(1e-3));
    CHECK(p.y == Approx(0.0f).margin(1e-3));
    CHECK(p.z == Approx(0.0f).margin(1e-4));
    // Apex of the tilted jet is half the vertical height.
    CHECK(PositionAt(v, 0.0f, flight / 2.0f).y == Approx(h / 2.0f).epsilon(1e-3));
}

TEST_CASE("Pan and tilt slew at the motion response, separately from height", "[dmx][emitter][aim]") {
    EmitterHistory h;
    const EmitterAxes resp{ 0.0f, 1000.0f, 1000.0f };
    h.Advance(0, { 1.0f, 0.0f, 0.5f }, true, xlBLUE, resp, 3000);
    h.Advance(50, { 1.0f, 1.0f, 0.5f }, true, xlBLUE, resp, 3000);
    for (int64_t ms = 100; ms <= 1500; ms += 50) {
        h.Advance(ms, { 1.0f, 1.0f, 0.5f }, true, xlBLUE, resp, 3000);
    }
    EmitterAxes c;
    bool on = false;
    xlColor col;
    REQUIRE(h.StateAt(550.0, resp, c, on, col));
    CHECK(c[kAxisHeight] == Approx(1.0f));
    CHECK(c[kAxisPan] == Approx(0.5f));
    CHECK(c[kAxisTilt] == Approx(0.5f));
    REQUIRE(h.StateAt(1200.0, resp, c, on, col));
    CHECK(c[kAxisPan] == Approx(1.0f));
}

TEST_CASE("Pan and tilt channels join each head's block", "[dmx][emitter][aim]") {
    ShowFixture f;
    auto* fn = AsFountain(f.Add(Fountain("EmitterHeads=\"2\" FountainValve=\"1\" FountainColor=\"1\" EmitterPanChannel=\"1\" EmitterTiltChannel=\"1\"")));
    CHECK(fn->GetChannelsPerHead() == 7);
    CHECK(fn->GetChanCount() == 14);
    auto ch = fn->GetNozzleChannels(1);
    CHECK(ch.height == 7);
    CHECK(ch.valve == 8);
    CHECK(ch.pan == 9);
    CHECK(ch.tilt == 10);
    CHECK(ch.red == 11);
    CHECK(fn->GetNodeName(9) == "Nozzle 2 Pan");
    CHECK(fn->GetNodeName(10) == "Nozzle 2 Tilt");

    ShowFixture f2;
    auto* g = AsFountain(f2.Add(Fountain("EmitterHeads=\"3\" FountainColor=\"0\" EmitterTiltChannel=\"1\" EmitterChannelLayout=\"1\"")));
    CHECK(g->GetChanCount() == 6);
    CHECK(g->GetNozzleChannels(2).height == 2);
    CHECK(g->GetNozzleChannels(0).tilt == 3);
    CHECK(g->GetNozzleChannels(2).tilt == 5);
    CHECK(g->GetNozzleChannels(2).pan == -1);

    ShowFixture f3;
    auto* s = AsColdSpark(f3.Add(ColdSpark("EmitterHeads=\"2\" EmitterPanChannel=\"1\"")));
    CHECK(s->GetChanCount() == 6);
    CHECK(s->GetArmChannel(1) == 4);
    CHECK(s->GetRoleChannel(1, DmxEmitter::ChannelRole::Pan) == 5);
}

TEST_CASE("Fixed aim and aim patterns point each head", "[dmx][emitter][aim]") {
    auto nearly = [](const EmitterPhysics::Vec3& a, const EmitterPhysics::Vec3& b) {
        return std::abs(a.x - b.x) < 1e-4f && std::abs(a.y - b.y) < 1e-4f && std::abs(a.z - b.z) < 1e-4f;
    };
    using EmitterPhysics::AimDirection;
    ShowFixture f;
    auto* fn = AsFountain(f.Add(Fountain("EmitterHeads=\"4\" EmitterFixedTilt=\"45\"")));
    for (int i = 0; i < 4; ++i) {
        CHECK(nearly(fn->GetAimDirection(i, 0.5f, 0.5f), AimDirection(45.0f, 0.0f)));
    }
    // Without the channels, pan/tilt positions are ignored.
    CHECK(nearly(fn->GetAimDirection(0, 1.0f, 0.0f), AimDirection(45.0f, 0.0f)));

    fn->SetAimPattern(DmxEmitter::AimPattern::Outward);
    CHECK(nearly(fn->GetAimDirection(0, 0.5f, 0.5f), AimDirection(45.0f, 180.0f)));
    CHECK(nearly(fn->GetAimDirection(1, 0.5f, 0.5f), AimDirection(45.0f, 180.0f)));
    CHECK(nearly(fn->GetAimDirection(3, 0.5f, 0.5f), AimDirection(45.0f, 0.0f)));
    fn->SetAimPattern(DmxEmitter::AimPattern::Inward);
    CHECK(nearly(fn->GetAimDirection(0, 0.5f, 0.5f), AimDirection(45.0f, 0.0f)));
    CHECK(nearly(fn->GetAimDirection(3, 0.5f, 0.5f), AimDirection(45.0f, 180.0f)));
    fn->SetAimPattern(DmxEmitter::AimPattern::Alternate);
    CHECK(nearly(fn->GetAimDirection(2, 0.5f, 0.5f), AimDirection(45.0f, 0.0f)));
    CHECK(nearly(fn->GetAimDirection(3, 0.5f, 0.5f), AimDirection(45.0f, 180.0f)));

    // A ring aimed inward leans every jet toward the middle.
    fn->SetArrangement(DmxEmitter::Arrangement::Ring);
    fn->SetAimPattern(DmxEmitter::AimPattern::Inward);
    for (int i = 0; i < 4; ++i) {
        float x, z;
        fn->GetHeadPosition(i, x, z);
        auto d = fn->GetAimDirection(i, 0.5f, 0.5f);
        CHECK(d.x * x + d.z * z < 0.0f);
        CHECK(std::abs(d.x * z - d.z * x) < 1e-4f); // along the radius
    }

    // Channels add their range around the fixed aim.
    ShowFixture f2;
    auto* m = AsFountain(f2.Add(Fountain("EmitterHeads=\"1\" EmitterFixedTilt=\"45\" EmitterFixedPan=\"90\" "
                                         "EmitterTiltChannel=\"1\" EmitterTiltRange=\"60\" EmitterPanChannel=\"1\" EmitterPanRange=\"180\"")));
    CHECK(nearly(m->GetAimDirection(0, 0.5f, 0.5f), AimDirection(45.0f, 90.0f)));
    CHECK(nearly(m->GetAimDirection(0, 0.5f, 1.0f), AimDirection(75.0f, 90.0f)));
    CHECK(nearly(m->GetAimDirection(0, 0.5f, 0.0f), AimDirection(15.0f, 90.0f)));
    CHECK(nearly(m->GetAimDirection(0, 1.0f, 0.5f), AimDirection(45.0f, 180.0f)));
    CHECK(nearly(m->GetAimDirection(0, 0.0f, 0.5f), AimDirection(45.0f, 0.0f)));
}

TEST_CASE("Aim and motion settings survive a save and load", "[dmx][emitter][aim]") {
    ShowFixture f;
    auto* s = AsColdSpark(f.Add(ColdSpark("EmitterHeads=\"3\" EmitterFixedTilt=\"-20\" EmitterFixedPan=\"30\" EmitterAimPattern=\"3\" "
                                          "EmitterPanChannel=\"1\" EmitterTiltChannel=\"1\" EmitterPanRange=\"270\" EmitterTiltRange=\"90\" "
                                          "EmitterMotionResponse=\"450\"")));
    std::string xml = Serialize(s);
    ShowFixture f2;
    auto* back = AsColdSpark(f2.Add(xml));
    CHECK(back->GetFixedTilt() == Approx(-20.0f));
    CHECK(back->GetFixedPan() == Approx(30.0f));
    CHECK(back->GetAimPattern() == DmxEmitter::AimPattern::Alternate);
    CHECK(back->HasPanChannel());
    CHECK(back->HasTiltChannel());
    CHECK(back->GetPanRange() == Approx(270.0f));
    CHECK(back->GetTiltRange() == Approx(90.0f));
    CHECK(back->GetMotionResponseMs() == 450);
    CHECK(back->GetChanCount() == 12);
    CHECK(Serialize(back) == xml);

    ShowFixture f3;
    auto* bad = AsFountain(f3.Add(Fountain("EmitterAimPattern=\"17\" EmitterFixedTilt=\"500\"")));
    CHECK(bad->GetAimPattern() == DmxEmitter::AimPattern::Same);
    CHECK(bad->GetFixedTilt() == Approx(85.0f));
}

TEST_CASE("Fountain stream style survives a save and load", "[dmx][fountain]") {
    ShowFixture f;
    auto* fn = AsFountain(f.Add(Fountain("FountainStream=\"1\"")));
    CHECK(fn->GetStreamStyle() == DmxFountain::StreamStyle::Laminar);
    ShowFixture f2;
    auto* back = AsFountain(f2.Add(Serialize(fn)));
    CHECK(back->GetStreamStyle() == DmxFountain::StreamStyle::Laminar);
    ShowFixture f3;
    CHECK(AsFountain(f3.Add(Fountain("FountainStream=\"9\"")))->GetStreamStyle() == DmxFountain::StreamStyle::Spray);
    CHECK(AsFountain(f3.Add(Fountain("")))->GetStreamStyle() == DmxFountain::StreamStyle::Spray);
}

TEST_CASE("Fountain splash is on unless turned off, and survives a save and load", "[dmx][fountain][splash]") {
    ShowFixture f;
    CHECK(AsFountain(f.Add(Fountain("")))->HasSplash());
    ShowFixture f2;
    auto* off = AsFountain(f2.Add(Fountain("FountainSplash=\"0\"")));
    CHECK(!off->HasSplash());
    ShowFixture f3;
    CHECK(!AsFountain(f3.Add(Serialize(off)))->HasSplash());
}

// --- flame -------------------------------------------------------------------

namespace {
DmxFlame* AsFlame(Model* m) {
    auto* f = dynamic_cast<DmxFlame*>(m);
    REQUIRE(f != nullptr);
    return f;
}
std::string Flame(const std::string& attrs) {
    return "<model name=\"L\" DisplayAs=\"DmxFlame\" StartChannel=\"1\" StringType=\"Single Color White\" " + attrs + "/>";
}
} // namespace

TEST_CASE("Default flame is two heads with fire and safety", "[dmx][flame]") {
    ShowFixture f;
    Model* m = f.mm.CreateDefaultModel("DmxFlame", "1");
    REQUIRE(m != nullptr);
    f.mm.AddModel(m);
    auto* fl = AsFlame(m);
    CHECK(fl->GetNumHeads() == 2);
    CHECK(fl->GetFireMode() == DmxFlame::FireMode::OnOff);
    CHECK(fl->HasSafety());
    CHECK(m->GetChanCount() == 4);
    CHECK(m->GetNodeName(0) == "Head 1 Fire");
    CHECK(m->GetNodeName(1) == "Head 1 Safety");
    CHECK(!fl->IsBallistic());
}

TEST_CASE("Flame channel maps for each fire mode", "[dmx][flame]") {
    ShowFixture f;
    auto* v = AsFlame(f.Add(Flame("EmitterHeads=\"2\" FlameFireMode=\"1\" EmitterHeight16Bit=\"1\" EmitterTiltChannel=\"1\"")));
    CHECK(v->GetChanCount() == 8);
    CHECK(v->GetFireChannel(1) == 4);
    CHECK(v->GetNodeName(5) == "-Head 2 Fire Fine");
    CHECK(v->GetSafetyChannel(1) == 6);
    CHECK(v->GetRoleChannel(1, DmxEmitter::ChannelRole::Tilt) == 7);

    ShowFixture f2;
    auto* g = AsFlame(f2.Add(Flame("EmitterHeads=\"3\" FlameSafety=\"0\" EmitterHeight16Bit=\"1\"")));
    // 16 bit only applies to a variable-height fire channel.
    CHECK(g->GetChanCount() == 3);
    CHECK(g->GetSafetyChannel(0) == -1);
}

TEST_CASE("Flame settings survive a save and load", "[dmx][flame]") {
    ShowFixture f;
    auto* fl = AsFlame(f.Add(Flame("EmitterHeads=\"5\" FlameFireMode=\"1\" FlameSafetyMin=\"60\" FlameSafetyMax=\"90\" EmitterMaxHeight=\"6\"")));
    std::string xml = Serialize(fl);
    ShowFixture f2;
    auto* back = AsFlame(f2.Add(xml));
    CHECK(back->GetFireMode() == DmxFlame::FireMode::Variable);
    CHECK(back->GetSafetyMin() == 60);
    CHECK(back->GetSafetyMax() == 90);
    CHECK(back->GetGateOnValue() == 90);
    CHECK(back->GetMaxHeight() == Approx(6.0f));
    CHECK(Serialize(back) == xml);

    // The on value is written inside the window.
    CHECK(back->GetSafetyOn() == 153);
    back->SetSafetyOn(70);
    CHECK(back->GetGateOnValue() == 70);
    back->SetSafetyOn(300);
    CHECK(back->GetSafetyOn() == 255);
    CHECK(back->GetGateOnValue() == 90);

    // The window never inverts.
    back->SetSafetyMin(200);
    CHECK(back->GetSafetyMax() == 200);
    back->SetSafetyMax(10);
    CHECK(back->GetSafetyMin() == 10);
}

TEST_CASE("Flame safety defaults arm the common units without hitting their emergency stop", "[dmx][flame]") {
    ShowFixture f;
    auto* fl = AsFlame(f.Add(Flame("EmitterHeads=\"1\"")));
    CHECK(fl->GetSafetyMin() == 102);
    CHECK(fl->GetSafetyMax() == 204);
    CHECK(fl->GetSafetyOn() == 153);
    // 153 is inside every published arm range found: 102-153, 153-204,
    // 50-200 and 128-255.
    CHECK(fl->GetGateOnValue() == 153);
    fl->SetSafetyOn(180);
    std::string xml = Serialize(fl);
    ShowFixture f2;
    CHECK(AsFlame(f2.Add(xml))->GetSafetyOn() == 180);
}

TEST_CASE("Flame colour runs from a bright core to fading embers", "[dmx][flame]") {
    xlColor core = DmxFlame::FlameColor(0.0f);
    xlColor mid = DmxFlame::FlameColor(0.5f);
    xlColor end = DmxFlame::FlameColor(1.0f);
    CHECK(core.blue > 150);
    CHECK(mid.green < core.green);
    CHECK(mid.alpha > 200);
    CHECK(end.alpha == 0);
    CHECK(end.red > end.green);
    CHECK(DmxFlame::PuffLife(3.0f) > DmxFlame::PuffLife(0.5f));
}

// --- poofer fireballs --------------------------------------------------------

TEST_CASE("Flame bursts are found in the head's history", "[dmx][flame][poofer]") {
    EmitterHistory h;
    // 50 ms frames: on 100-200, on 500-550, on again from 900 and still on at 1000.
    for (int64_t ms = 0; ms <= 1000; ms += 50) {
        bool on = (ms >= 100 && ms < 200) || (ms >= 500 && ms < 550) || ms >= 900;
        h.Advance(ms, on ? 1.0f : 0.0f, true, xlWHITE, 0.0f, 3000);
    }
    auto b = DmxFlame::FindBursts(h, 1000, 2000);
    REQUIRE(b.size() == 3);
    CHECK(b[0].startMs == 100);
    CHECK(b[0].endMs == 200);
    CHECK_FALSE(b[0].burning);
    CHECK(b[1].startMs == 500);
    CHECK(b[1].endMs == 550);
    CHECK(b[2].startMs == 900);
    CHECK(b[2].burning);
    CHECK(b[0].height01 == Approx(1.0f));
    // A short window drops bursts that ended before it.
    auto recent = DmxFlame::FindBursts(h, 1000, 300);
    REQUIRE(recent.size() == 1);
    CHECK(recent[0].burning);
    // A disabled (valve closed / unarmed) head is not burning.
    EmitterHistory off;
    for (int64_t ms = 0; ms <= 500; ms += 50) {
        off.Advance(ms, 1.0f, false, xlWHITE, 0.0f, 3000);
    }
    CHECK(DmxFlame::FindBursts(off, 500, 1000).empty());
}

TEST_CASE("A released fireball floats up, grows, cools and burns out", "[dmx][flame][poofer]") {
    using EmitterPhysics::Vec3;
    DmxFlame::Burst b;
    b.startMs = 0;
    b.endMs = 100;
    b.height01 = 1.0f;
    const Vec3 up{ 0.0f, 1.0f, 0.0f };
    const float maxH = 2.0f, burnOff = 1.2f, rise = 3.0f;
    float lastY = -1.0f, lastR = 0.0f, lastHeat = 2.0f, lastStep = 1e9f;
    for (float age = 0.0f; age < burnOff; age += 0.1f) {
        INFO(age);
        auto fb = DmxFlame::FireballAt(b, up, maxH, burnOff, rise, age);
        REQUIRE(fb);
        CHECK(fb->center.y > lastY);
        if (lastY >= 0.0f) {
            float step = fb->center.y - lastY;
            CHECK(step < lastStep + 1e-6f); // slows as it rises
            lastStep = step;
        }
        CHECK(fb->radius > lastR);
        CHECK(fb->heat < lastHeat);
        lastY = fb->center.y;
        lastR = fb->radius;
        lastHeat = fb->heat;
    }
    // Starts where the column's top rolls off, at full heat.
    auto first = DmxFlame::FireballAt(b, up, maxH, burnOff, rise, 0.0f);
    CHECK(first->center.y == Approx(0.75f * maxH));
    CHECK(first->heat == Approx(1.0f));
    CHECK_FALSE(DmxFlame::FireballAt(b, up, maxH, burnOff, rise, burnOff));
    // Still burning: no fireball yet.
    DmxFlame::Burst live = b;
    live.burning = true;
    CHECK_FALSE(DmxFlame::FireballAt(live, up, maxH, burnOff, rise, 0.1f));
    // A longer burst releases more fuel: a bigger ball.
    DmxFlame::Burst big = b;
    big.endMs = 400;
    CHECK(DmxFlame::FireballAt(big, up, maxH, burnOff, rise, 0.2f)->radius > DmxFlame::FireballAt(b, up, maxH, burnOff, rise, 0.2f)->radius);
    // An aimed nozzle releases it along its aim, then it rises straight up.
    const Vec3 lean = EmitterPhysics::AimDirection(30.0f, 0.0f);
    auto a0 = DmxFlame::FireballAt(b, lean, maxH, burnOff, rise, 0.0f);
    auto a1 = DmxFlame::FireballAt(b, lean, maxH, burnOff, rise, 0.5f);
    CHECK(a0->center.x > 0.0f);
    CHECK(a1->center.x == Approx(a0->center.x));
    CHECK(a1->center.y > a0->center.y);
}

TEST_CASE("Flame style settings survive a save and load", "[dmx][flame][poofer]") {
    ShowFixture f;
    auto* fl = AsFlame(f.Add(Flame("FlameStyle=\"1\" FlameBurnOff=\"1.6\" FlameRise=\"4.5\"")));
    CHECK(fl->GetFlameStyle() == DmxFlame::FlameStyle::Poofer);
    std::string xml = Serialize(fl);
    ShowFixture f2;
    auto* back = AsFlame(f2.Add(xml));
    CHECK(back->GetFlameStyle() == DmxFlame::FlameStyle::Poofer);
    CHECK(back->GetBurnOffS() == Approx(1.6f));
    CHECK(back->GetRiseSpeed() == Approx(4.5f));
    CHECK(Serialize(back) == xml);
    back->SetBurnOffS(99.0f);
    CHECK(back->GetBurnOffS() == Approx(5.0f));
    back->SetFlameStyle(static_cast<DmxFlame::FlameStyle>(7));
    CHECK(back->GetFlameStyle() == DmxFlame::FlameStyle::Projector);
}

TEST_CASE("Height calibration defaults leave the written values unchanged", "[dmx][emitter][calibration]") {
    ShowFixture f;
    auto* fo = AsFountain(f.Add(Fountain("EmitterHeads=\"1\"")));
    CHECK(fo->GetHeightStart() == 0);
    CHECK(fo->GetHeightMax() == 255);
    for (int b = 0; b < 256; ++b) {
        INFO("level " << b);
        CHECK(fo->HeightValueForLevel(b, false) == b);
        CHECK(fo->HeightValueForLevel(b, true) == b * 257); // coarse and fine both b
    }
}

TEST_CASE("Height calibration maps pixels between the start and max values", "[dmx][emitter][calibration]") {
    ShowFixture f;
    auto* fo = AsFountain(f.Add(Fountain("EmitterHeads=\"1\" EmitterHeightStart=\"40\" EmitterHeightMax=\"200\"")));
    CHECK(fo->HeightValueForLevel(0, false) == 0);   // off stays off
    CHECK(fo->HeightValueForLevel(1, false) == 41);  // the dimmest pixel is a real (low) jet
    CHECK(fo->HeightValueForLevel(128, false) == 120);
    CHECK(fo->HeightValueForLevel(255, false) == 200);
    CHECK(fo->HeightValueForLevel(255, true) == 200 * 257);

    // Reading back: at or below the start value there is no height, but the
    // pump is running; the max value is full height.
    const int h = fo->GetRoleChannel(0, DmxEmitter::ChannelRole::Height);
    auto read = [&](int v) {
        bool running = false;
        float t = fo->ReadHeightCommand(h, -1, [&](int ch) { return ch == h ? v : 0; }, &running);
        return std::make_pair(t, running);
    };
    CHECK(read(0) == std::make_pair(0.0f, false));
    CHECK(read(20) == std::make_pair(0.0f, true));
    CHECK(read(40) == std::make_pair(0.0f, true));
    CHECK(read(200).first == 1.0f);
    CHECK(read(255).first == 1.0f);
    CHECK(std::abs(read(120).first - 0.5f) < 0.001f);

    // Saved with the model, and kept in order.
    ShowFixture f2;
    auto* back = AsFountain(f2.Add(Serialize(fo)));
    CHECK(back->GetHeightStart() == 40);
    CHECK(back->GetHeightMax() == 200);
    back->SetHeightStart(250);
    CHECK(back->GetHeightStart() == 250);
    CHECK(back->GetHeightMax() == 251);
    back->SetHeightMax(10);
    CHECK(back->GetHeightMax() == 10);
    CHECK(back->GetHeightStart() == 9);
    back->SetHeightMax(0);
    CHECK(back->GetHeightMax() == 1);
    CHECK(back->GetHeightStart() == 0);
}

TEST_CASE("Flame quads turn about their axis to face the camera", "[dmx][emitter]") {
    using EmitterPhysics::Vec3;
    auto sub = [](const Vec3& a, const Vec3& b) { return Vec3{ a.x - b.x, a.y - b.y, a.z - b.z }; };
    auto dot = [](const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
    auto len = [&](const Vec3& a) { return std::sqrt(dot(a, a)); };
    const Vec3 base{ 0.1f, 0.2f, 0.3f };
    const float L = 3.0f, W = 0.8f;

    struct Cam { Vec3 fwd, right; };
    const Cam cams[] = {
        { { 0.0f, 0.0f, 1.0f }, { 1.0f, 0.0f, 0.0f } },   // front view
        { { 1.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, -1.0f } },  // from the side
        { { 0.6f, 0.48f, 0.64f }, { 0.73f, 0.0f, -0.69f } },
    };
    const Vec3 axes[] = { { 0.0f, 1.0f, 0.0f }, EmitterPhysics::AimDirection(35.0f, 0.0f), EmitterPhysics::AimDirection(-40.0f, 60.0f) };
    for (const auto& cam : cams) {
        for (const auto& axis : axes) {
            auto q = DmxFlame::FacingQuad(base, axis, L, W, cam.fwd, cam.right);
            const Vec3 across = sub(q[1], q[0]);
            const Vec3 along = sub(q[3], q[0]);
            // Full width across, full length along the axis, from the base.
            CHECK(len(across) == Approx(W).margin(1e-4));
            CHECK(along.x == Approx(axis.x * L).margin(1e-4));
            CHECK(along.y == Approx(axis.y * L).margin(1e-4));
            CHECK(along.z == Approx(axis.z * L).margin(1e-4));
            CHECK((q[0].x + q[1].x) * 0.5f == Approx(base.x).margin(1e-4));
            CHECK((q[0].y + q[1].y) * 0.5f == Approx(base.y).margin(1e-4));
            // Its width lies across the camera's view, never toward it, so
            // the card is never seen edge-on.
            CHECK(dot(across, cam.fwd) == Approx(0.0f).margin(1e-4));
            CHECK(dot(across, axis) == Approx(0.0f).margin(1e-4));
        }
    }
    // A flame aimed straight at the camera lies across the view.
    auto q = DmxFlame::FacingQuad(base, { 0.0f, 0.0f, 1.0f }, L, W, { 0.0f, 0.0f, 1.0f }, { 1.0f, 0.0f, 0.0f });
    CHECK(q[1].x - q[0].x == Approx(W));
    CHECK(q[1].y - q[0].y == Approx(0.0f).margin(1e-6));
}

TEST_CASE("Flame column width follows the spray angle", "[dmx][emitter]") {
    // The flame fills about two thirds of the quad at its widest; that width
    // is the spray cone's at the column's length (1.25 x the height).
    for (float spray : { 10.0f, 20.0f, 30.0f }) {
        INFO(spray);
        const float h = 2.5f;
        const float widest = 0.67f * DmxFlame::ColumnWidth(h, spray);
        CHECK(widest == Approx(2.0f * 1.25f * h * std::tan(spray * 0.5f * 3.14159265f / 180.0f)).epsilon(1e-3));
        // Scales with the flame: a shorter flame is narrower in proportion.
        CHECK(DmxFlame::ColumnWidth(1.0f, spray) == Approx(DmxFlame::ColumnWidth(2.0f, spray) * 0.5f).epsilon(1e-4));
    }
    CHECK(DmxFlame::ColumnWidth(2.0f, 10.0f) < DmxFlame::ColumnWidth(2.0f, 20.0f));
    // A pencil-thin cone still draws a flame a tenth as wide as it is long.
    CHECK(0.67f * DmxFlame::ColumnWidth(2.0f, 0.5f) == Approx(0.1f * 1.25f * 2.0f).epsilon(1e-3));
}
