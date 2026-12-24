// Check Sequence timing rules for the DMX fountain, cold spark, flame, CO2
// and smoke models: what the rendered channels ask the hardware to do over time.

#include <functional>
#include <sstream>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <pugixml.hpp>

#include "XmlSerializer/XmlSerializer.h"
#include "diagnostics/CheckSequenceReport.h"
#include "diagnostics/SequenceChecker.h"
#include "models/DMX/DmxCO2.h"
#include "models/DMX/DmxColdSpark.h"
#include "models/DMX/DmxFlame.h"
#include "models/DMX/DmxFountain.h"
#include "models/DMX/DmxSmoke.h"
#include "models/ModelManager.h"
#include "outputs/OutputManager.h"
#include "render/SequenceData.h"
#include "render/SequenceElements.h"

using Catch::Approx;

namespace {

struct ShowFixture {
    OutputManager om;
    ModelManager mm{ &om };

    template <class T>
    T* Add(const std::string& displayAs, const std::string& name, const std::string& attrs, const std::string& start = "1") {
        std::string xml = "<model name=\"" + name + "\" DisplayAs=\"" + displayAs + "\" StartChannel=\"" + start +
                          "\" StringType=\"Single Color White\" " + attrs + "/>";
        pugi::xml_document doc;
        REQUIRE(doc.load_string(xml.c_str()));
        Model* m = mm.createAndAddModel(doc.first_child(), 100, 100);
        mm.RecalcStartChannels();
        auto* t = dynamic_cast<T*>(m);
        REQUIRE(t != nullptr);
        return t;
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

// A model's channels over time: frames[f][ch], 20 ms apart.
struct Channels {
    static constexpr int kFrameMs = 20;
    std::vector<std::vector<int>> frames;
    Channels(int seconds, int channels) : frames((size_t)(seconds * 1000 / kFrameMs), std::vector<int>((size_t)channels, 0)) {}
    // Sets `ch` to `v` from `fromMs` up to (not including) `toMs`.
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

bool Has(const std::vector<DmxEmitter::TimingIssue>& issues, const std::string& text) {
    for (const auto& i : issues) {
        if (i.message.find(text) != std::string::npos) {
            return true;
        }
    }
    return false;
}

std::string All(const std::vector<DmxEmitter::TimingIssue>& issues) {
    std::string s;
    for (const auto& i : issues) {
        s += i.message + "\n";
    }
    return s;
}

} // namespace

TEST_CASE("Fountain: a valve switched faster than its cycle is reported", "[dmx][fountain][check]") {
    ShowFixture show;
    auto* f = show.Add<DmxFountain>("DmxFountain", "Jets", "EmitterHeads=\"3\" FountainValve=\"1\" FountainColor=\"0\"");
    CHECK(f->GetMinValveCycleMs() == 250);
    Channels c(10, f->GetDmxChannelCount());
    for (int h = 0; h < 3; ++h) {
        c.Set(f->GetRoleChannel(h, DmxEmitter::ChannelRole::Height), 255, 0, 10000);
    }
    const int v0 = f->GetRoleChannel(0, DmxEmitter::ChannelRole::Gate);
    const int v2 = f->GetRoleChannel(2, DmxEmitter::ChannelRole::Gate);
    // Nozzle 1 opens every 100 ms from 1 s to 2 s; nozzle 3 every 500 ms.
    for (int t = 1000; t < 2000; t += 100) {
        c.Set(v0, 255, t, t + 50);
    }
    for (int t = 0; t < 10000; t += 500) {
        c.Set(v2, 255, t, t + 200);
    }
    auto issues = c.Check(f);
    INFO(All(issues));
    REQUIRE(issues.size() == 1);
    CHECK(Has(issues, "Fountain 'Jets' nozzle 1: the valve opens again less than 250 ms"));
    CHECK(Has(issues, "(9 times, first at 0:01.100)"));
    CHECK(issues[0].timeMs == 1100);

    // A longer limit catches nozzle 3 too; 0 turns the check off.
    f->SetMinValveCycleMs(600);
    issues = c.Check(f);
    INFO(All(issues));
    REQUIRE(issues.size() == 1);
    CHECK(Has(issues, "nozzles 1, 3:"));
    f->SetMinValveCycleMs(0);
    CHECK(c.Check(f).empty());
}

TEST_CASE("Fountain: without a valve, a pump restarted too soon after it stopped is reported", "[dmx][fountain][check]") {
    ShowFixture show;
    auto* f = show.Add<DmxFountain>("DmxFountain", "Pumps", "EmitterHeads=\"2\" FountainColor=\"0\"");
    CHECK(f->GetMinPumpRestartS() == 10);
    Channels c(60, f->GetDmxChannelCount());
    const int p0 = f->GetRoleChannel(0, DmxEmitter::ChannelRole::Height);
    const int p1 = f->GetRoleChannel(1, DmxEmitter::ChannelRole::Height);
    // Pump 1: runs 0-8 s, off 6 s, runs again at 14 s (too soon).
    c.Set(p0, 200, 0, 8000);
    c.Set(p0, 200, 14000, 20000);
    // Pump 2: runs 0-20 s, off 12 s, runs again at 32 s (rested long
    // enough, though it is only 32 s after its first start). Its height
    // changes while running are not restarts.
    c.Set(p1, 200, 0, 10000);
    c.Set(p1, 90, 10000, 20000);
    c.Set(p1, 200, 32000, 40000);
    auto issues = c.Check(f);
    INFO(All(issues));
    REQUIRE(issues.size() == 1);
    CHECK(Has(issues, "nozzle 1: the pump starts again less than 10 s after it stopped"));
    CHECK(issues[0].timeMs == 14000);

    // A setting; 0 turns it off.
    f->SetMinPumpRestartS(5);
    CHECK(c.Check(f).empty());
    f->SetMinPumpRestartS(15);
    issues = c.Check(f);
    INFO(All(issues));
    REQUIRE(issues.size() == 1);
    CHECK(Has(issues, "nozzles 1, 2: the pump starts again less than 15 s"));
    f->SetMinPumpRestartS(0);
    CHECK(c.Check(f).empty());
}

TEST_CASE("Cold spark: firing before warm-up or while disarmed is reported", "[dmx][coldspark][check]") {
    ShowFixture show;
    auto* s = show.Add<DmxColdSpark>("DmxColdSpark", "Sparks", "EmitterHeads=\"3\"");
    CHECK(s->GetWarmUpS() == 300);
    Channels c(360, s->GetDmxChannelCount());
    // Head 1: armed from the start, fires at 10 s: may have been warmed
    // before the sequence, so fine.
    c.Set(s->GetArmChannel(0), 255, 0, 360000);
    c.Set(s->GetHeightChannel(0), 255, 10000, 12000);
    // Head 2: armed at 20 s, fires at 30 s (too soon) and 330 s (warm).
    c.Set(s->GetArmChannel(1), 250, 20000, 360000);
    c.Set(s->GetHeightChannel(1), 255, 30000, 31000);
    c.Set(s->GetHeightChannel(1), 255, 330000, 331000);
    // Head 3: never armed, output at 5 s.
    c.Set(s->GetHeightChannel(2), 255, 5000, 6000);
    auto issues = c.Check(s);
    INFO(All(issues));
    REQUIRE(issues.size() == 2);
    CHECK(Has(issues, "head 3: the output is on while the arm channel is outside its window"));
    CHECK(Has(issues, "head 2: it fires less than 300 s after its arm channel came on."));
    CHECK(Has(issues, "beforehand (1 time, first at 0:30.000)."));

    s->SetWarmUpS(0);
    issues = c.Check(s);
    INFO(All(issues));
    CHECK(issues.size() == 1);
    // No arm channel: nothing to hold it to. (The channels shift down, so
    // head 2's output now reads the 6 minute arm level; skip the fire limit.)
    s->SetHasArm(false);
    s->SetMaxFireS(0.0f);
    CHECK(c.Check(s).empty());
}

TEST_CASE("Flame: fire without the safety, long burns and high duty are reported", "[dmx][flame][check]") {
    ShowFixture show;
    auto* fl = show.Add<DmxFlame>("DmxFlame", "Fire", "EmitterHeads=\"4\"");
    CHECK(fl->GetMaxBurnS() == Approx(5.0f));
    CHECK(fl->GetMaxDutyPct() == 50);
    Channels c(180, fl->GetDmxChannelCount());
    for (int h = 0; h < 3; ++h) {
        c.Set(fl->GetSafetyChannel(h), 200, 0, 180000);
    }
    // Head 1: a 4 s burn (fine) and a 6 s burn (too long).
    c.Set(fl->GetFireChannel(0), 255, 1000, 5000);
    c.Set(fl->GetFireChannel(0), 255, 10000, 16000);
    // Head 2: 3 s on, 2 s off for a while: 60% of each minute.
    for (int t = 60000; t < 180000; t += 5000) {
        c.Set(fl->GetFireChannel(1), 255, t, t + 3000);
    }
    // Head 3: 2 s on, 3 s off: 40%, fine.
    for (int t = 0; t < 180000; t += 5000) {
        c.Set(fl->GetFireChannel(2), 255, t, t + 2000);
    }
    // Head 4: fire with the safety never set.
    c.Set(fl->GetFireChannel(3), 255, 3000, 3500);
    auto issues = c.Check(fl);
    INFO(All(issues));
    REQUIRE(issues.size() == 3);
    CHECK(Has(issues, "head 4: the fire channel is on while the safety channel is outside its window"));
    CHECK(Has(issues, "head 1: a single burn lasts longer than 5 s, more than most flame units allow (1 time, first at 0:10.000)"));
    CHECK(Has(issues, "head 2: it burns more than 50% of the time in a minute"));

    // The limits are settings.
    fl->SetMaxBurnS(10.0f);
    fl->SetMaxDutyPct(70);
    issues = c.Check(fl);
    INFO(All(issues));
    CHECK(issues.size() == 1);
    fl->SetMaxDutyPct(35);
    issues = c.Check(fl);
    INFO(All(issues));
    CHECK(Has(issues, "heads 2, 3: it burns more than 35%"));
}

TEST_CASE("Cold spark: the arm channel arms only inside its window", "[dmx][coldspark][check]") {
    ShowFixture show;
    auto* s = show.Add<DmxColdSpark>("DmxColdSpark", "Sparks", "EmitterHeads=\"1\"");
    CHECK(s->GetArmMin() == 240);
    CHECK(s->GetArmMax() == 255);
    CHECK(s->GetArmOn() == 250);
    s->SetWarmUpS(0);
    // Arm held at 200 (a mid-range value some machines use) while firing.
    Channels c(10, s->GetDmxChannelCount());
    c.Set(s->GetArmChannel(0), 200, 0, 10000);
    c.Set(s->GetHeightChannel(0), 255, 2000, 3000);
    auto issues = c.Check(s);
    INFO(All(issues));
    REQUIRE(issues.size() == 1);
    CHECK(Has(issues, "the arm channel is outside its window"));
    // A machine armed by 50-200, where 255 is an emergency stop.
    s->SetArmMin(50);
    s->SetArmMax(200);
    CHECK(c.Check(s).empty());
    Channels top(10, s->GetDmxChannelCount());
    top.Set(s->GetArmChannel(0), 255, 0, 10000);
    top.Set(s->GetHeightChannel(0), 255, 2000, 3000);
    CHECK(top.Check(s).size() == 1);
}

TEST_CASE("Flame: a model with no safety channel is reported when it fires", "[dmx][flame][check]") {
    ShowFixture show;
    auto* fl = show.Add<DmxFlame>("DmxFlame", "Bare", "EmitterHeads=\"3\" FlameSafety=\"0\"");
    REQUIRE_FALSE(fl->HasSafety());
    CHECK(fl->GetRequireSafety());
    Channels c(20, fl->GetDmxChannelCount());
    // Heads 1 and 2 fire (head 1 twice); head 3 never does.
    c.Set(fl->GetFireChannel(0), 255, 2000, 2500);
    c.Set(fl->GetFireChannel(0), 255, 6000, 6500);
    c.Set(fl->GetFireChannel(1), 255, 4000, 4500);
    auto issues = c.Check(fl);
    INFO(All(issues));
    REQUIRE(issues.size() == 1);
    // Once per head, at its first burn.
    CHECK(Has(issues, "heads 1, 2: it fires, but the model has no safety channel"));
    CHECK(Has(issues, "(2 times, first at 0:02.000)"));

    // Turned off for a unit that has none.
    fl->SetRequireSafety(false);
    CHECK(c.Check(fl).empty());

    // A model with a safety channel is held to its window instead.
    fl->SetRequireSafety(true);
    fl->SetHasSafety(true);
    Channels c2(20, fl->GetDmxChannelCount());
    for (int h = 0; h < 3; ++h) {
        c2.Set(fl->GetSafetyChannel(h), 200, 0, 20000);
    }
    c2.Set(fl->GetFireChannel(0), 255, 2000, 2500);
    CHECK(c2.Check(fl).empty());
}

TEST_CASE("CO2: valve chatter and long blasts are reported", "[dmx][co2][check]") {
    ShowFixture show;
    auto* c = show.Add<DmxCO2>("DmxCO2", "Jets", "EmitterHeads=\"3\"");
    CHECK(c->GetMinValveCycleMs() == 100);
    CHECK(c->GetMaxBlastS() == Approx(3.0f));
    Channels ch(30, c->GetDmxChannelCount());
    // Jet 1: shots 60 ms apart from 1 s (too fast), then 250 ms apart (fine).
    for (int t = 1000; t < 2000; t += 60) {
        ch.Set(c->GetValveChannel(0), 255, t, t + 20);
    }
    for (int t = 3000; t < 5000; t += 250) {
        ch.Set(c->GetValveChannel(0), 255, t, t + 100);
    }
    // Jet 2: a 2.5 s blast (fine) and a 7 s blast (too long).
    ch.Set(c->GetValveChannel(1), 255, 1000, 3500);
    ch.Set(c->GetValveChannel(1), 255, 10000, 17000);
    // Jet 3: half-open values below 128 don't fire the valve.
    ch.Set(c->GetValveChannel(2), 100, 0, 30000);
    auto issues = ch.Check(c);
    INFO(All(issues));
    REQUIRE(issues.size() == 2);
    CHECK(Has(issues, "CO2 jet 'Jets' jet 1: the valve opens again less than 100 ms after it last opened"));
    CHECK(Has(issues, "jet 2: a single blast lasts longer than 3 s"));
    CHECK(Has(issues, "(1 time, first at 0:10.000)"));

    // The limits are settings; 0 turns them off.
    c->SetMaxBlastS(8.0f);
    c->SetMinValveCycleMs(300);
    issues = ch.Check(c);
    INFO(All(issues));
    REQUIRE(issues.size() == 1);
    CHECK(Has(issues, "jet 1: the valve opens again less than 300 ms"));
    c->SetMinValveCycleMs(0);
    c->SetMaxBlastS(0.0f);
    CHECK(ch.Check(c).empty());
}

TEST_CASE("Smoke: a machine run too long without a break is reported", "[dmx][smoke][check]") {
    ShowFixture show;
    auto* m = show.Add<DmxSmoke>("DmxSmoke", "Fog", "EmitterHeads=\"2\"");
    CHECK(m->GetMaxRunS() == Approx(30.0f));
    Channels ch(120, m->GetDmxChannelCount());
    // Machine 1: 20 s on, 10 s off, 40 s on at a low level (too long).
    ch.Set(m->GetOutputChannel(0), 255, 0, 20000);
    ch.Set(m->GetOutputChannel(0), 30, 30000, 70000);
    // Machine 2: 25 s bursts with breaks.
    for (int t = 0; t < 120000; t += 30000) {
        ch.Set(m->GetOutputChannel(1), 200, t, t + 25000);
    }
    auto issues = ch.Check(m);
    INFO(All(issues));
    REQUIRE(issues.size() == 1);
    CHECK(Has(issues, "Smoke machine 'Fog' machine 1: it runs for more than 30 s without a break"));
    CHECK(issues[0].timeMs == 30000);

    m->SetMaxRunS(20.0f);
    issues = ch.Check(m);
    INFO(All(issues));
    CHECK(Has(issues, "machines 1, 2:"));
    m->SetMaxRunS(0.0f);
    CHECK(ch.Check(m).empty());
}

TEST_CASE("Emitter check limits survive a save and load", "[dmx][check]") {
    ShowFixture show;
    auto* f = show.Add<DmxFountain>("DmxFountain", "F", "FountainValve=\"1\" FountainMinValveCycle=\"400\" FountainMinPumpRestart=\"25\"");
    auto* s = show.Add<DmxColdSpark>("DmxColdSpark", "S", "ColdSparkWarmUp=\"90\"", "100");
    auto* fl = show.Add<DmxFlame>("DmxFlame", "L", "FlameMaxBurn=\"2.5\" FlameMaxDuty=\"30\" FlameRequireSafety=\"0\"", "200");
    CHECK(f->GetMinValveCycleMs() == 400);
    CHECK(f->GetMinPumpRestartS() == 25);
    CHECK_FALSE(fl->GetRequireSafety());
    CHECK(s->GetWarmUpS() == 90);
    CHECK(fl->GetMaxBurnS() == Approx(2.5f));
    CHECK(fl->GetMaxDutyPct() == 30);
    ShowFixture back;
    auto* f2 = back.Add<DmxFountain>("DmxFountain", "F", "");
    auto* s2 = back.Add<DmxColdSpark>("DmxColdSpark", "S", "", "100");
    auto* fl2 = back.Add<DmxFlame>("DmxFlame", "L", "", "200");
    // Defaults when the attributes are missing.
    CHECK(f2->GetMinValveCycleMs() == 250);
    CHECK(f2->GetMinPumpRestartS() == 10);
    CHECK(s2->GetWarmUpS() == 300);
    CHECK(fl2->GetMaxBurnS() == Approx(5.0f));
    CHECK(fl2->GetMaxDutyPct() == 50);
    CHECK(fl2->GetRequireSafety());
    for (const Model* m : { (const Model*)f, (const Model*)s, (const Model*)fl }) {
        pugi::xml_document doc;
        REQUIRE(doc.load_string(Serialize(m).c_str()));
        ShowFixture again;
        Model* r = again.mm.createAndAddModel(doc.first_child(), 100, 100);
        REQUIRE(r != nullptr);
        CHECK(Serialize(r) == Serialize(m));
    }
    f->SetMinValveCycleMs(-5);
    CHECK(f->GetMinValveCycleMs() == 0);
    f->SetMinPumpRestartS(9999);
    CHECK(f->GetMinPumpRestartS() == 600);
    s->SetWarmUpS(99999);
    CHECK(s->GetWarmUpS() == 1800);
    fl->SetMaxDutyPct(150);
    CHECK(fl->GetMaxDutyPct() == 100);
    fl->SetMaxBurnS(-1.0f);
    CHECK(fl->GetMaxBurnS() == 0.0f);

    auto* c = show.Add<DmxCO2>("DmxCO2", "C", "CO2MinValveCycle=\"200\" CO2MaxBlast=\"2.5\"", "300");
    auto* sm = show.Add<DmxSmoke>("DmxSmoke", "M", "SmokeMaxRun=\"45\"", "400");
    CHECK(c->GetMinValveCycleMs() == 200);
    CHECK(c->GetMaxBlastS() == Approx(2.5f));
    CHECK(sm->GetMaxRunS() == Approx(45.0f));
    for (const Model* m : { (const Model*)c, (const Model*)sm }) {
        pugi::xml_document doc;
        REQUIRE(doc.load_string(Serialize(m).c_str()));
        ShowFixture again;
        Model* r = again.mm.createAndAddModel(doc.first_child(), 100, 100);
        REQUIRE(r != nullptr);
        CHECK(Serialize(r) == Serialize(m));
    }
    c->SetMinValveCycleMs(20000);
    CHECK(c->GetMinValveCycleMs() == 10000);
    c->SetMaxBlastS(-1.0f);
    CHECK(c->GetMaxBlastS() == 0.0f);
    sm->SetMaxRunS(99999.0f);
    CHECK(sm->GetMaxRunS() == Approx(3600.0f));
}

TEST_CASE("Check Sequence reports emitter timing from the rendered output", "[dmx][check][sequencechecker]") {
    ShowFixture show;
    // Another model first so the flame does not start at channel 1.
    show.Add<DmxFountain>("DmxFountain", "Jets", "EmitterHeads=\"2\"");
    auto* fl = show.Add<DmxFlame>("DmxFlame", "Fire", "EmitterHeads=\"1\" FlameSafety=\"0\" FlameRequireSafety=\"0\"", "50");
    const uint32_t first = fl->GetFirstChannel();
    REQUIRE(first == 49);

    SequenceElements elements(nullptr);
    auto run = [&](const SequenceData* data) {
        CheckSequenceReport report;
        for (const auto& sec : CheckSequenceReport::REPORT_SECTIONS) {
            report.AddSection(sec);
        }
        SequenceChecker checker(elements, show.mm, show.om, nullptr, "");
        checker.SetSequenceData(data);
        checker.RunSequenceChecks(report);
        std::vector<CheckSequenceReport::ReportIssue> out;
        for (const auto& sec : report.GetSections()) {
            for (const auto& i : sec.issues) {
                if (i.category == "sfx") {
                    out.push_back(i);
                }
            }
        }
        return out;
    };

    // Not rendered: a note, not a warning.
    auto none = run(nullptr);
    REQUIRE(none.size() == 1);
    CHECK(none[0].type == CheckSequenceReport::ReportIssue::INFO);

    SequenceData data;
    data.init(128, 500, 20); // 10 s
    // An 8 s burn from 1 s on the flame's fire channel.
    for (unsigned int f = 50; f < 450; ++f) {
        data[f][first + (uint32_t)fl->GetFireChannel(0)] = 255;
    }
    auto issues = run(&data);
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].type == CheckSequenceReport::ReportIssue::WARNING);
    CHECK(issues[0].modelName == "Fire");
    CHECK(issues[0].startTimeMS == 1000);
    CHECK(issues[0].message.find("longer than 5 s") != std::string::npos);

    // The same values on the channel before the flame are not the flame's.
    SequenceData shifted;
    shifted.init(128, 500, 20);
    for (unsigned int f = 50; f < 450; ++f) {
        shifted[f][first - 1] = 255;
    }
    CHECK(run(&shifted).empty());
}

TEST_CASE("Fountain: a pump idling below its start value is not restarted", "[dmx][fountain][check][calibration]") {
    ShowFixture show;
    auto* f = show.Add<DmxFountain>("DmxFountain", "Idle", "EmitterHeads=\"1\" FountainColor=\"0\" EmitterHeightStart=\"40\"");
    Channels c(30, f->GetDmxChannelCount());
    const int p0 = f->GetRoleChannel(0, DmxEmitter::ChannelRole::Height);
    // Jet, idle at 20 (no water, pump running), jet again after 6 s.
    c.Set(p0, 200, 0, 8000);
    c.Set(p0, 20, 8000, 14000);
    c.Set(p0, 200, 14000, 20000);
    CHECK(c.Check(f).empty());
    // Stopped instead of idling, the same restart is too soon.
    c.Set(p0, 0, 8000, 14000);
    auto issues = c.Check(f);
    INFO(All(issues));
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].timeMs == 14000);
}
