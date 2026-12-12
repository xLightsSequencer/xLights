// Servo and pneumatic drives: travel time in the preview, the "Per Servo"
// buffer nodes, saving the settings and the Check Sequence rules.

#include <algorithm>
#include <sstream>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "XmlSerializer/XmlSerializer.h"
#include "diagnostics/CheckSequenceReport.h"
#include "diagnostics/SequenceChecker.h"
#include "models/DMX/DmxServo.h"
#include "models/DMX/DmxServo3D.h"
#include "models/DMX/Servo.h"
#include "models/DMX/ServoMotion.h"
#include "render/LayoutRaster.h"
#include "render/SequenceData.h"
#include "render/SequenceElements.h"
#include "support/TempDir.h"
#include "test_dmx2_support.h"
#include "utils/xlImage.h"

using Catch::Approx;
using namespace dmx2;

namespace {

// A small image for the servo's static and motion parts.
struct ImageFiles {
    TempDir dir;
    std::string png;
    ImageFiles() {
        xlImage img(4, 2);
        std::vector<uint8_t> bytes;
        REQUIRE(img.SaveAsPNG(bytes));
        std::string body(bytes.begin(), bytes.end());
        png = dir.Write("img.png", body);
    }
    std::string Img(const std::string& name) const {
        return "<" + name + " Image=\"" + png + "\"/>";
    }
};

std::string ServoXml(const std::string& servoAttrs, int channels = 1, const std::string& modelAttrs = "") {
    static ImageFiles img;
    return Dmx("DmxServo", "DmxChannelCount=\"" + std::to_string(channels) + "\" NumServos=\"1\" Bits16=\"0\" " + modelAttrs,
               "<Servo1 Channel=\"1\" MinLimit=\"0\" MaxLimit=\"255\" RangeOfMotion=\"100\" ServoStyle=\"Translate X\" " + servoAttrs + "/>" +
                   img.Img("StaticImage1") + img.Img("MotionImage1"));
}

std::string Serialize(const Model* m) {
    pugi::xml_document doc;
    XmlSerializingVisitor v(&doc);
    m->Accept(v);
    std::ostringstream os;
    doc.save(os, "", pugi::format_raw);
    return os.str();
}

// Fraction of full travel the motion image has moved in this preview frame.
// Each call is a new draw in the preview called `name`.
float DrawnFraction(Model* m, const std::string& name, uint32_t ms) {
    FakePreview p;
    p.name = name;
    p.frameTime = ms;
    DrawEffect(m, p);
    REQUIRE(p.ctx.textures.size() == 2);
    const float sx = m->GetBaseObjectScreenLocation().GetScaleMatrix().x;
    const glm::vec3 mv = glm::vec3(p.ctx.textures[1].matrix * glm::vec4(0, 0, 0, 1));
    return mv.x * sx / 100.0f;
}

// Model channels (1-based) over time, frames 20 ms apart.
struct Frames {
    static constexpr int kFrameMs = 20;
    std::vector<std::vector<int>> v;
    Frames(int frames, int channels) : v((size_t)frames, std::vector<int>((size_t)channels + 1, 0)) {}
    void Set(int fromMs, int toMs, int ch, int value) {
        for (int f = fromMs / kFrameMs; f < toMs / kFrameMs && f < (int)v.size(); ++f) {
            v[(size_t)f][(size_t)ch] = value;
        }
    }
    [[nodiscard]] std::function<int(int, int)> Fn() const {
        return [this](int f, int ch) { return ch > 0 && ch < (int)v[(size_t)f].size() ? v[(size_t)f][(size_t)ch] : 0; };
    }
};

} // namespace

TEST_CASE("A servo steps toward its target at its rise and fall rates", "[dmx][servo]") {
    CHECK(ServoStep(0.0f, 1.0f, 0.001f, 0.002f, 100.0) == Approx(0.1f));
    CHECK(ServoStep(1.0f, 0.0f, 0.001f, 0.002f, 100.0) == Approx(0.8f));
    CHECK(ServoStep(0.95f, 1.0f, 0.001f, 0.002f, 100.0) == Approx(1.0f)); // never overshoots
    CHECK(ServoStep(0.2f, 1.0f, 0.0f, 0.002f, 100.0) == Approx(1.0f));   // rate 0 = instant
    CHECK(ServoStep(0.6f, 0.0f, 0.001f, 0.0f, 100.0) == Approx(0.0f));

    ServoTravel t;
    CHECK(t.Advance(1000, 1.0f, 0.001f, 0.001f) == Approx(1.0f)); // the first frame is where it is
    CHECK(t.Advance(1100, 0.0f, 0.001f, 0.001f) == Approx(0.9f));
    CHECK(t.Advance(1300, 0.0f, 0.001f, 0.001f) == Approx(0.7f));
    CHECK(t.Advance(5000, 0.0f, 0.001f, 0.001f) == Approx(0.0f)); // a seek forward lands on target
    CHECK(t.Advance(5100, 1.0f, 0.001f, 0.001f) == Approx(0.1f));
    CHECK(t.Advance(4000, 1.0f, 0.001f, 0.001f) == Approx(1.0f)); // so does a seek back
}

TEST_CASE("Servo channel values become a target between the limits", "[dmx][servo]") {
    Servo s("Servo1", true);
    s.SetChannel(2);
    s.Set16Bit(false);
    s.SetMinLimit(55);
    s.SetMaxLimit(255);
    int v[4] = { 0, 0, 0, 0 };
    auto value = [&v](int ch) { return v[ch]; };

    v[2] = 155;
    CHECK(s.TargetFraction(value, 0.3f) == Approx(0.5f));
    v[2] = 10; // below the min limit
    CHECK(s.TargetFraction(value, 0.3f) == Approx(0.0f));
    v[2] = 0; // 0 holds
    CHECK(s.TargetFraction(value, 0.3f) == Approx(0.3f));
    CHECK(s.PositionForFraction(0.5f) == Approx(-90.0f)); // half of 180 degrees

    s.Set16Bit(true);
    s.SetMinLimit(0);
    s.SetMaxLimit(65535);
    v[2] = 0x80;
    v[3] = 0x00;
    CHECK(s.TargetFraction(value, 0.0f) == Approx(32768.0f / 65535.0f));

    s.SetDrive(Servo::Drive::Pneumatic);
    v[2] = 127;
    CHECK(s.TargetFraction(value, 1.0f) == 0.0f); // spring return
    v[2] = 128;
    CHECK(s.TargetFraction(value, 0.0f) == 1.0f);

    s.SetDrive(Servo::Drive::PneumaticDouble);
    s.SetRetractChannel(3);
    v[2] = 255;
    v[3] = 0;
    CHECK(s.TargetFraction(value, 0.0f) == 1.0f);
    v[2] = 0;
    v[3] = 255;
    CHECK(s.TargetFraction(value, 1.0f) == 0.0f);
    v[3] = 0; // neither valve: it stays put
    CHECK(s.TargetFraction(value, 0.4f) == Approx(0.4f));
    v[2] = v[3] = 255; // both: also stays put
    CHECK(s.TargetFraction(value, 0.6f) == Approx(0.6f));
}

TEST_CASE("The servo preview moves no faster than the travel time", "[dmx][servo][preview]") {
    Show s;
    auto* m = As<DmxServo>(s.Add(ServoXml("TravelTime=\"1000\"")));
    CHECK(DrawnFraction(m, "p", 0) == Approx(0.0f).margin(1e-4));
    Chan(m, 1, 255);
    CHECK(DrawnFraction(m, "p", 100) == Approx(0.1f).margin(1e-4));
    CHECK(DrawnFraction(m, "p", 400) == Approx(0.4f).margin(1e-4));
    // Each preview keeps its own place.
    CHECK(DrawnFraction(m, "other", 400) == Approx(1.0f).margin(1e-4));
    // Scrubbing lands on the target.
    CHECK(DrawnFraction(m, "p", 3000) == Approx(1.0f).margin(1e-4));

    // Without a travel time it jumps straight there, as before.
    auto* fast = As<DmxServo>(s.Add(ServoXml("")));
    CHECK(DrawnFraction(fast, "q", 0) == Approx(0.0f).margin(1e-4));
    Chan(fast, 1, 255);
    CHECK(DrawnFraction(fast, "q", 100) == Approx(1.0f).margin(1e-4));
}

TEST_CASE("Models riding a servo follow it in the preview being drawn", "[dmx][servo][preview][motion]") {
    Show s;
    auto* m = As<DmxServo>(s.Add(ServoXml("TravelTime=\"1000\"")));
    REQUIRE(m->GetMotionParts().size() == 1);
    const std::string part = m->GetMotionParts()[0];
    DrawnFraction(m, "slow", 0);
    Chan(m, 1, 255);
    REQUIRE(DrawnFraction(m, "slow", 100) == Approx(0.1f).margin(1e-4));
    // Another preview that has just been opened shows it already there; it
    // is drawn last, and the first preview's riders must not jump with it.
    REQUIRE(DrawnFraction(m, "fresh", 100) == Approx(1.0f).margin(1e-4));

    auto moved = [&](const std::string& preview) {
        glm::mat4 motion(1.0f);
        REQUIRE(m->GetPartMotion(part, false, preview, motion));
        return glm::vec3(motion * glm::vec4(0, 0, 0, 1));
    };
    const glm::vec3 slow = moved("slow");
    const glm::vec3 fresh = moved("fresh");
    REQUIRE(std::abs(fresh.x) > 1.0f);
    CHECK(slow.x == Approx(0.1f * fresh.x).margin(1e-3));
    // A preview that hasn't drawn the servo yet puts riders where the
    // channels put the servo.
    CHECK(moved("never").x == Approx(fresh.x).margin(1e-3));
}

TEST_CASE("Pictures far apart show a servo where playing would", "[dmx][servo][preview]") {
    Show s;
    auto* m = As<DmxServo>(s.Add(ServoXml("TravelTime=\"1000\"")));
    REQUIRE(m->GetPreviewMemoryMs() == 1000);
    SequenceData data;
    data.init(8, 100, 20); // 2 s
    for (unsigned int f = 50; f < 100; ++f) { // full travel from 1 s
        data[f][0] = 255;
    }
    // A picture at 0 and one 300 ms into the move: too far apart for the
    // preview to follow, so on its own it lands on the target.
    auto picture = [&](const std::string& name, int frame, int lastFrame, bool step) {
        if (step) {
            StepPreviewFrames(*m, data, frame, lastFrame, [&](uint32_t ms) {
                FakePreview q;
                q.name = name;
                q.frameTime = ms;
                m->AdvancePreviewState(&q);
            });
        } else {
            ModelFrameColours(*m, data, frame);
        }
        return DrawnFraction(m, name, (uint32_t)frame * 20);
    };
    picture("jump", 0, -1, false);
    CHECK(picture("jump", 65, 0, false) == Approx(1.0f).margin(1e-4));
    // Playing every frame, it is about 30% of the way there.
    float played = 0.0f;
    for (int f = 0; f <= 65; ++f) {
        played = picture("played", f, f - 1, false);
    }
    CHECK(played == Approx(0.32f).margin(1e-4));
    picture("stepped", 0, -1, true);
    CHECK(picture("stepped", 65, 0, true) == Approx(played).margin(1e-4));
}

TEST_CASE("A pneumatic cylinder strokes out and back at its own times", "[dmx][servo][preview]") {
    Show s;
    auto* m = As<DmxServo>(s.Add(ServoXml("Drive=\"Pneumatic\" ExtendTime=\"400\" RetractTime=\"200\"")));
    CHECK(DrawnFraction(m, "p", 0) == Approx(0.0f).margin(1e-4));
    Chan(m, 1, 100); // below half: still in
    CHECK(DrawnFraction(m, "p", 100) == Approx(0.0f).margin(1e-4));
    Chan(m, 1, 200);
    CHECK(DrawnFraction(m, "p", 200) == Approx(0.25f).margin(1e-4));
    CHECK(DrawnFraction(m, "p", 500) == Approx(1.0f).margin(1e-4));
    Chan(m, 1, 0);
    CHECK(DrawnFraction(m, "p", 600) == Approx(0.5f).margin(1e-4));
}

TEST_CASE("Servo drive settings are saved and loaded", "[dmx][servo][xml]") {
    Show s;
    auto* plain = As<DmxServo>(s.Add(ServoXml("")));
    const std::string px = Serialize(plain);
    CHECK(px.find("Drive=") == std::string::npos); // nothing new for an ordinary servo
    CHECK(px.find("TravelTime=") == std::string::npos);
    CHECK(px.find("AirSupply=") == std::string::npos);

    auto* m = As<DmxServo>(s.Add(ServoXml("Drive=\"Pneumatic Double\" ExtendTime=\"350\" RetractTime=\"450\" RetractChannel=\"2\" "
                                          "AirSupply=\"Shed\" AirMax=\"3\"",
                                          2)));
    const Servo* sv = m->GetServo(0);
    CHECK(sv->GetDrive() == Servo::Drive::PneumaticDouble);
    CHECK(sv->GetExtendMs() == 350);
    CHECK(sv->GetRetractMs() == 450);
    CHECK(sv->GetRetractChannel() == 2);
    CHECK(sv->GetAirSupply() == "Shed");
    CHECK(sv->GetAirMax() == 3);

    std::string xml = Serialize(m);
    const std::string name = "name=\"" + m->GetName() + "\"";
    xml.replace(xml.find(name), name.size(), "name=\"Copy\"");
    auto* back = As<DmxServo>(s.Add(xml));
    const Servo* bs = back->GetServo(0);
    CHECK(bs->GetDrive() == Servo::Drive::PneumaticDouble);
    CHECK(bs->GetExtendMs() == 350);
    CHECK(bs->GetRetractMs() == 450);
    CHECK(bs->GetRetractChannel() == 2);
    CHECK(bs->GetAirSupply() == "Shed");
    CHECK(bs->GetAirMax() == 3);

    auto* timed = As<DmxServo>(s.Add(ServoXml("TravelTime=\"750\"")));
    xml = Serialize(timed);
    CHECK(xml.find("TravelTime=\"750\"") != std::string::npos);
}

TEST_CASE("Per Servo buffer nodes write each servo's channels from one pixel", "[dmx][servo][buffer]") {
    Show s;
    auto* m = As<DmxServo>(s.Add(Dmx("DmxServo", "DmxChannelCount=\"5\" NumServos=\"3\" Bits16=\"0\"",
                                     "<Servo1 Channel=\"1\" MinLimit=\"10\" MaxLimit=\"250\"/>"
                                     "<Servo2 Channel=\"2\" Drive=\"Pneumatic\"/>"
                                     "<Servo3 Channel=\"3\" Drive=\"Pneumatic Double\" RetractChannel=\"5\"/>")));
    const auto& styles = m->GetBufferStyles();
    CHECK(std::find(styles.begin(), styles.end(), ServoSlots::PER_SERVO_BUFFER_STYLE) != styles.end());
    CHECK_FALSE(m->IsDmxBufferStyle("Per Servo"));
    CHECK(m->IsDmxBufferStyle("Default"));
    CHECK(m->GetGroupHeadCount() == 3);

    int w = 0, h = 0;
    m->GetBufferSize("Per Servo", "2D", "None", w, h, 0);
    CHECK(w == 3);
    CHECK(h == 1);
    std::vector<NodeBaseClassPtr> nodes;
    m->InitRenderBufferNodes("Per Servo", "2D", "None", nodes, w, h, 0);
    REQUIRE(nodes.size() == 4); // servo, cylinder, extend + retract
    CHECK(nodes[0]->Coords[0].bufX == 0);
    CHECK(nodes[1]->Coords[0].bufX == 1);
    CHECK(nodes[2]->Coords[0].bufX == 2);
    CHECK(nodes[3]->Coords[0].bufX == 2);
    CHECK(nodes[0]->ActChan == m->GetFirstChannel());
    CHECK(nodes[3]->ActChan == m->GetFirstChannel() + 4);

    auto out = [&](int n, const xlColor& c) {
        nodes[(size_t)n]->SetColor(c);
        unsigned char b = 0;
        nodes[(size_t)n]->GetForChannels(&b);
        return (int)b;
    };
    CHECK(out(0, xlColor(0, 0, 0)) == 10);
    CHECK(out(0, xlColor(255, 0, 0)) == 250);
    CHECK(out(0, xlColor(0, 128, 0)) == 130); // 10 + 240 * 128 / 255
    CHECK(out(1, xlColor(127, 0, 0)) == 0);
    CHECK(out(1, xlColor(0, 0, 128)) == 255);
    CHECK(out(2, xlColor(200, 200, 200)) == 255);
    CHECK(out(3, xlColor(200, 200, 200)) == 0);
    CHECK(out(2, xlColor(20, 20, 20)) == 0);
    CHECK(out(3, xlColor(20, 20, 20)) == 255);

    // 16 bit: coarse and fine from one pixel.
    auto* wide = As<DmxServo>(s.Add(Dmx("DmxServo", "DmxChannelCount=\"2\" NumServos=\"1\" Bits16=\"1\"",
                                        "<Servo1 Channel=\"1\" MinLimit=\"0\" MaxLimit=\"65535\"/>")));
    std::vector<NodeBaseClassPtr> wn;
    wide->InitRenderBufferNodes("Per Servo", "2D", "None", wn, w, h, 0);
    REQUIRE(wn.size() == 2);
    unsigned char hi = 0, lo = 0;
    wn[0]->SetColor(xlColor(255, 255, 255));
    wn[1]->SetColor(xlColor(255, 255, 255));
    wn[0]->GetForChannels(&hi);
    wn[1]->GetForChannels(&lo);
    CHECK(hi == 255);
    CHECK(lo == 255);
}

TEST_CASE("Check Sequence rules for servos and cylinders", "[dmx][servo][check]") {
    Servo cyl("Servo1", true);
    cyl.SetChannel(1);
    cyl.Set16Bit(false);
    cyl.SetDrive(Servo::Drive::Pneumatic);
    cyl.SetExtendMs(400);
    cyl.SetRetractMs(400);

    SECTION("a full stroke out and back is fine") {
        Frames f(200, 1);
        f.Set(1000, 2000, 1, 255);
        CHECK(CheckServoTiming("Servo model", "Pop", { &cyl }, 200, Frames::kFrameMs, f.Fn()).empty());
    }
    SECTION("sent back mid-stroke") {
        Frames f(200, 1);
        f.Set(1000, 1200, 1, 255); // only 200 of 400 ms out
        f.Set(2000, 2100, 1, 255);
        auto issues = CheckServoTiming("Servo model", "Pop", { &cyl }, 200, Frames::kFrameMs, f.Fn());
        REQUIRE(issues.size() == 1);
        CHECK(issues[0].timeMs == 1200);
        CHECK(issues[0].message.find("servo 1: the cylinder is sent back before its stroke finishes (2 times, first at 0:01.200)") != std::string::npos);
    }
    SECTION("left extended") {
        Frames f(200, 1);
        f.Set(3000, 4000, 1, 255);
        auto issues = CheckServoTiming("Servo model", "Pop", { &cyl }, 200, Frames::kFrameMs, f.Fn());
        REQUIRE(issues.size() == 1);
        CHECK(issues[0].message.find("left extended") != std::string::npos);
    }

    Servo arm("Servo2", true);
    arm.SetChannel(1);
    arm.Set16Bit(false);
    arm.SetMinLimit(0);
    arm.SetMaxLimit(255);
    SECTION("a servo with no travel time is never too fast") {
        Frames f(100, 1);
        f.Set(0, 1000, 1, 1);
        f.Set(1000, 2000, 1, 255);
        CHECK(CheckServoTiming("Servo model", "Arm", { &arm }, 100, Frames::kFrameMs, f.Fn()).empty());
    }
    SECTION("a servo asked to move faster than its travel time") {
        arm.SetTravelMs(1000);
        Frames f(150, 1);
        f.Set(0, 1000, 1, 1);
        f.Set(1000, 3000, 1, 255); // a full swing in one frame
        auto issues = CheckServoTiming("Servo model", "Arm", { &arm }, 150, Frames::kFrameMs, f.Fn());
        REQUIRE(issues.size() == 1);
        CHECK(issues[0].timeMs == 1000);
        CHECK(issues[0].message.find("faster than its travel time of 1000 ms") != std::string::npos);
        // A slow ramp it can follow is fine.
        Frames ramp(150, 1);
        for (int ms = 0; ms < 3000; ms += Frames::kFrameMs) {
            ramp.Set(ms, ms + Frames::kFrameMs, 1, std::max(1, std::min(255, ms * 255 / 2500)));
        }
        CHECK(CheckServoTiming("Servo model", "Arm", { &arm }, 150, Frames::kFrameMs, ramp.Fn()).empty());
    }
}

TEST_CASE("Cylinders on one air supply are counted together", "[dmx][servo][check]") {
    std::vector<Servo> cyl;
    for (int i = 0; i < 4; ++i) {
        cyl.emplace_back("Servo" + std::to_string(i + 1), true);
        cyl.back().SetChannel(1);
        cyl.back().Set16Bit(false);
        cyl.back().SetDrive(Servo::Drive::Pneumatic);
        cyl.back().SetExtendMs(400);
        cyl.back().SetAirSupply("Shed");
    }
    cyl[2].SetAirMax(2);
    // All four pop together at 1 s, then one at a time from 3 s.
    std::vector<AirCylinder> all;
    for (int i = 0; i < 4; ++i) {
        Frames f(300, 1);
        f.Set(1000, 2000, 1, 255);
        f.Set(3000 + i * 500, 3000 + i * 500 + 450, 1, 255);
        all.push_back({ "Pop" + std::to_string(i), &cyl[(size_t)i], SimulateServo(cyl[(size_t)i], 300, Frames::kFrameMs, f.Fn()) });
    }
    auto issues = CheckAirSupplies(all, Frames::kFrameMs);
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].timeMs == 1000);
    CHECK(issues[0].message.find("Air supply 'Shed': up to 4 cylinders move at once but it can feed 2 (2 times, first at 0:01.000)") !=
          std::string::npos);

    // Different supply names aren't added up, and no limit means no check.
    cyl[0].SetAirSupply("House");
    cyl[1].SetAirSupply("House");
    CHECK(CheckAirSupplies(all, Frames::kFrameMs).empty());
    cyl[2].SetAirMax(0);
    cyl[0].SetAirSupply("Shed");
    cyl[1].SetAirSupply("Shed");
    CHECK(CheckAirSupplies(all, Frames::kFrameMs).empty());
}

TEST_CASE("Check Sequence reports servo timing from the rendered output", "[dmx][servo][check][sequencechecker]") {
    Show show;
    show.Add("<model name=\"Lead\" DisplayAs=\"DmxServo\" StartChannel=\"1\" StringType=\"Single Color White\" DmxChannelCount=\"10\" "
             "NumServos=\"1\" Bits16=\"0\"><Servo1 Channel=\"1\"/></model>");
    auto* a = As<DmxServo>(show.Add("<model name=\"PopA\" DisplayAs=\"DmxServo\" StartChannel=\"11\" StringType=\"Single Color White\" "
                                    "DmxChannelCount=\"1\" NumServos=\"1\" Bits16=\"0\"><Servo1 Channel=\"1\" Drive=\"Pneumatic\" "
                                    "ExtendTime=\"400\" AirSupply=\"Shed\" AirMax=\"1\"/></model>"));
    auto* b = As<DmxServo3d>(show.Add("<model name=\"PopB\" DisplayAs=\"DmxServo3d\" StartChannel=\"12\" StringType=\"Single Color White\" "
                                      "DmxChannelCount=\"1\" NumServos=\"1\" Bits16=\"0\"><Servo1 Channel=\"1\" Drive=\"Pneumatic\" "
                                      "ExtendTime=\"400\" AirSupply=\"Shed\"/></model>"));
    // A skull whose jaw is a cylinder.
    show.Add("<model name=\"Bones\" DisplayAs=\"DmxSkull\" StartChannel=\"13\" StringType=\"Single Color White\" DmxChannelCount=\"1\" "
             "Bits16=\"0\" HasJaw=\"1\" HasPan=\"0\" HasTilt=\"0\" HasNod=\"0\" HasEyeUD=\"0\" HasEyeLR=\"0\" HasColor=\"0\">"
             "<JawServo Channel=\"1\" Drive=\"Pneumatic\" ExtendTime=\"400\"/></model>");
    REQUIRE(a->GetFirstChannel() == 10);
    REQUIRE(b->GetFirstChannel() == 11);

    SequenceElements elements(nullptr);
    SequenceData data;
    data.init(64, 250, 20); // 5 s
    for (unsigned int f = 50; f < 100; ++f) { // both out together for 1 s
        data[f][10] = 255;
        data[f][11] = 255;
    }
    for (unsigned int f = 200; f < 250; ++f) { // A and the jaw out at the end
        data[f][10] = 255;
        data[f][12] = 255;
    }
    CheckSequenceReport report;
    for (const auto& sec : CheckSequenceReport::REPORT_SECTIONS) {
        report.AddSection(sec);
    }
    SequenceChecker checker(elements, show.mm, show.om, nullptr, "");
    checker.SetSequenceData(&data);
    checker.RunSequenceChecks(report);
    std::vector<std::string> msgs;
    for (const auto& sec : report.GetSections()) {
        for (const auto& i : sec.issues) {
            if (i.category == "sfx") {
                msgs.push_back(i.message);
            }
        }
    }
    REQUIRE(msgs.size() == 3);
    CHECK(std::count_if(msgs.begin(), msgs.end(), [](const std::string& m) { return m.find("'PopA' servo 1: the cylinder is left extended") != std::string::npos; }) == 1);
    CHECK(std::count_if(msgs.begin(), msgs.end(), [](const std::string& m) { return m.find("Skull model 'Bones' jaw servo: the cylinder is left extended") != std::string::npos; }) == 1);
    CHECK(std::count_if(msgs.begin(), msgs.end(), [](const std::string& m) { return m.find("Air supply 'Shed': up to 2 cylinders move at once but it can feed 1") != std::string::npos; }) == 1);
}
