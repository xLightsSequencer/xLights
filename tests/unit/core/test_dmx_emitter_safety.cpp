// Safeguards on the DMX machines that fire (flame, cold spark, CO2): pixel
// effects can't fire them unless the model allows it, the arm / safety
// channel is held for the whole sequence, can be shared by every head, and
// the cold spark and flame limits Check Sequence enforces.

#include <algorithm>
#include <list>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <pugixml.hpp>

#include "XmlSerializer/XmlSerializer.h"
#include "models/DMX/DmxCO2.h"
#include "models/DMX/DmxColdSpark.h"
#include "models/DMX/DmxFlame.h"
#include "models/DMX/DmxFountain.h"
#include "render/RenderEngine.h"
#include "render/SequenceData.h"
#include "test_dmx2_support.h"
#include "test_render_common.h"

using Catch::Approx;

namespace {

constexpr int kFrame = 10; // 500 ms, inside a 0-1000 ms effect

std::string Mdl(const std::string& name, const std::string& type, int start, const std::string& attrs) {
    return "<model name=\"" + name + "\" DisplayAs=\"" + type + "\" StartChannel=\"" + std::to_string(start) +
           "\" StringType=\"Single Color White\" " + attrs + "/>";
}

// Flame L (2 heads: fire, safety) on 1-4, cold spark S (2 heads: height,
// arm) on 5-8, CO2 C (2 jets: valve) on 9-10, all in group G.
std::string Machines(const std::string& extra) {
    return Mdl("L", "DmxFlame", 1, "EmitterHeads=\"2\" WorldPosX=\"-100\" " + extra) +
           Mdl("S", "DmxColdSpark", 5, "EmitterHeads=\"2\" " + extra) +
           Mdl("C", "DmxCO2", 9, "EmitterHeads=\"2\" WorldPosX=\"100\" " + extra);
}

renderhelp::ShowSpec OnGroup(const std::string& extra, const std::string& settings = "") {
    renderhelp::ShowSpec s;
    s.models = Machines(extra);
    s.groups = R"(<modelGroup name="G" models="L,S,C" layout="minimalGrid" GridSize="400"/>)";
    s.modelElements = { "G" };
    s.durationMs = 1500;
    s.effects = { renderhelp::Eff("G", 0, "On", 0, 1000, renderhelp::Pal("#FFFFFF"), settings) };
    return s;
}

std::string Serialize(const Model* m) {
    pugi::xml_document doc;
    XmlSerializingVisitor v(&doc);
    m->Accept(v);
    std::ostringstream os;
    doc.save(os, "", pugi::format_raw);
    return os.str();
}

// A model's channels over time, 20 ms apart, for the timing checks.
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

bool Has(const std::vector<DmxEmitter::TimingIssue>& issues, const std::string& text) {
    for (const auto& i : issues) {
        if (i.message.find(text) != std::string::npos) {
            return true;
        }
    }
    return false;
}

} // namespace

TEST_CASE("Pixel effects on a group don't fire flame, spark or CO2 machines by default", "[dmx][emitter][safety][render]") {
    for (const char* style : { "Default", "Per Preview", "Horizontal Per Model", "Per Model Default", "Single Line" }) {
        auto r = renderhelp::Render(OnGroup("", std::string("B_CHOICE_BufferStyle=") + style));
        REQUIRE(r.rendered);
        for (int k = 0; k < 2; ++k) {
            INFO(style << " head " << k);
            CHECK(r.at(kFrame, k * 2) == 0);     // flame fire
            CHECK(r.at(kFrame, 4 + k * 2) == 0); // spark output
            CHECK(r.at(kFrame, 8 + k) == 0);     // CO2 valve
            // The safety and arm are held on, during the effect and after it.
            CHECK(r.at(kFrame, k * 2 + 1) == 153);
            CHECK(r.at(kFrame, 4 + k * 2 + 1) == 250);
            CHECK(r.at(r.frames - 1, k * 2 + 1) == 153);
            CHECK(r.at(r.frames - 1, 4 + k * 2 + 1) == 250);
        }
    }
}

TEST_CASE("Per Head on a fire machine doesn't fire it by default", "[dmx][emitter][safety][render]") {
    renderhelp::ShowSpec s;
    s.models = Mdl("S", "DmxColdSpark", 1, "EmitterHeads=\"3\"");
    s.modelElements = { "S" };
    s.effects = { renderhelp::Eff("S", 0, "On", 0, 1000, renderhelp::Pal("#FFFFFF"), "B_CHOICE_BufferStyle=Per Head") };
    auto r = renderhelp::Render(s);
    REQUIRE(r.rendered);
    for (int k = 0; k < 3; ++k) {
        INFO("head " << k);
        CHECK(r.at(kFrame, k * 2) == 0);
        CHECK(r.at(kFrame, k * 2 + 1) == 250);
    }
}

TEST_CASE("Allowing pixel effects to fire fires the machines, with the arm held", "[dmx][emitter][safety][render]") {
    auto r = renderhelp::Render(OnGroup("EmitterAllowPixelFire=\"1\""));
    REQUIRE(r.rendered);
    for (int k = 0; k < 2; ++k) {
        INFO("head " << k);
        CHECK(r.at(kFrame, k * 2) == 255);
        CHECK(r.at(kFrame, 4 + k * 2) == 255);
        CHECK(r.at(kFrame, 8 + k) == 255);
        // Off after the effect, still armed.
        CHECK(r.at(r.frames - 1, k * 2) == 0);
        CHECK(r.at(r.frames - 1, 4 + k * 2) == 0);
        CHECK(r.at(r.frames - 1, k * 2 + 1) == 153);
        CHECK(r.at(r.frames - 1, 4 + k * 2 + 1) == 250);
    }
}

TEST_CASE("A held arm is on in every frame, even with no effect on the model", "[dmx][emitter][safety][render]") {
    renderhelp::ShowSpec s;
    s.models = Mdl("S", "DmxColdSpark", 1, "EmitterHeads=\"2\" ColdSparkArmOn=\"245\"") +
               R"(<model name="M" DisplayAs="Single Line" StartChannel="5" NumStrings="1" NodesPerString="2" StringType="RGB Nodes"/>)";
    s.modelElements = { "S", "M" };
    s.durationMs = 2000;
    s.effects = { renderhelp::Eff("M", 0, "On", 500, 1000, renderhelp::Pal("#FF0000")) };
    auto r = renderhelp::Render(s);
    REQUIRE(r.rendered);
    for (unsigned f = 0; f < r.frames; ++f) {
        INFO("frame " << f);
        CHECK(r.at(f, 0) == 0);
        CHECK(r.at(f, 1) == 245);
        CHECK(r.at(f, 2) == 0);
        CHECK(r.at(f, 3) == 245);
    }
}

TEST_CASE("The DMX effect fires a machine pixel effects can't, and a held arm overrides it", "[dmx][emitter][safety][render]") {
    renderhelp::ShowSpec s;
    s.models = Mdl("L", "DmxFlame", 1, "EmitterHeads=\"1\"");
    s.modelElements = { "L" };
    s.effects = { renderhelp::Eff("L", 0, "DMX", 0, 1000, renderhelp::Pal("#FFFFFF"), "E_SLIDER_DMX1=255,E_SLIDER_DMX2=0") };
    auto r = renderhelp::Render(s);
    REQUIRE(r.rendered);
    CHECK(r.at(kFrame, 0) == 255);
    CHECK(r.at(kFrame, 1) == 153); // held, not the 0 the DMX effect wrote

    // DMX effect only: the DMX effect's value stands, and nothing arms it otherwise.
    s.models = Mdl("L", "DmxFlame", 1, "EmitterHeads=\"1\" EmitterArmMode=\"2\"");
    s.effects = { renderhelp::Eff("L", 0, "DMX", 0, 1000, renderhelp::Pal("#FFFFFF"), "E_SLIDER_DMX1=255,E_SLIDER_DMX2=140") };
    s.durationMs = 1500;
    r = renderhelp::Render(s);
    REQUIRE(r.rendered);
    CHECK(r.at(kFrame, 1) == 140);
    CHECK(r.at(r.frames - 1, 1) == 0);
}

TEST_CASE("Arm modes on Per Head buffers", "[dmx][emitter][safety][render]") {
    auto run = [](const std::string& attrs) {
        renderhelp::ShowSpec s;
        s.models = Mdl("S", "DmxColdSpark", 1, "EmitterHeads=\"1\" " + attrs);
        s.modelElements = { "S" };
        s.durationMs = 1500;
        s.effects = { renderhelp::Eff("S", 0, "On", 0, 1000, renderhelp::Pal("#808080"), "B_CHOICE_BufferStyle=Per Head") };
        return renderhelp::Render(s);
    };
    // Follows fire: armed only while a pixel fires it.
    auto r = run("EmitterAllowPixelFire=\"1\" EmitterArmMode=\"1\"");
    REQUIRE(r.rendered);
    CHECK(r.at(kFrame, 0) == 0x80);
    CHECK(r.at(kFrame, 1) == 250);
    CHECK(r.at(r.frames - 1, 1) == 0);
    // DMX effect only: pixels never arm it.
    r = run("EmitterAllowPixelFire=\"1\" EmitterArmMode=\"2\"");
    REQUIRE(r.rendered);
    CHECK(r.at(kFrame, 0) == 0x80);
    CHECK(r.at(kFrame, 1) == 0);
}

TEST_CASE("A shared safety channel serves every head", "[dmx][flame][safety]") {
    dmx2::Show show;
    auto* f = dmx2::As<DmxFlame>(show.Add(dmx2::Dmx("DmxFlame", "EmitterHeads=\"5\"")));
    REQUIRE(f->ComputeChannelCount() == 10);
    f->SetArmLayout(DmxEmitter::ArmLayout::SharedLast);
    CHECK(f->ComputeChannelCount() == 6);
    for (int h = 0; h < 5; ++h) {
        CHECK(f->GetFireChannel(h) == h);
        CHECK(f->GetSafetyChannel(h) == 5);
    }
    CHECK(f->GetSharedArmChannel() == 5);
    auto names = f->GenerateNodeNames();
    REQUIRE(names.size() == 6);
    CHECK(names[0] == "Head 1 Fire");
    CHECK(names[5] == "Safety");

    f->SetArmLayout(DmxEmitter::ArmLayout::SharedFirst);
    CHECK(f->ComputeChannelCount() == 6);
    CHECK(f->GetSafetyChannel(2) == 0);
    for (int h = 0; h < 5; ++h) {
        CHECK(f->GetFireChannel(h) == h + 1);
    }
    names = f->GenerateNodeNames();
    CHECK(names[0] == "Safety");
    CHECK(names[1] == "Head 1 Fire");

    // The grouped channel layout keeps the shared channel in front too.
    f->SetChannelLayout(DmxEmitter::ChannelLayout::Grouped);
    CHECK(f->GetFireChannel(0) == 1);
    CHECK(f->GetFireChannel(4) == 5);

    // Without a safety channel there is nothing to share.
    f->SetHasSafety(false);
    CHECK(f->ComputeChannelCount() == 5);
    CHECK(f->GetSafetyChannel(0) == -1);
    CHECK(f->GetSharedArmChannel() == -1);
}

TEST_CASE("A shared safety channel is held, and its heads fire from pixels when allowed", "[dmx][flame][safety][render]") {
    renderhelp::ShowSpec s;
    s.models = Mdl("L", "DmxFlame", 1, "EmitterHeads=\"5\" EmitterArmLayout=\"2\" EmitterAllowPixelFire=\"1\" EmitterArmMode=\"1\"");
    s.modelElements = { "L" };
    s.durationMs = 1500;
    s.effects = { renderhelp::Eff("L", 0, "On", 0, 1000, renderhelp::Pal("#FFFFFF"), "B_CHOICE_BufferStyle=Per Head") };
    auto r = renderhelp::Render(s);
    REQUIRE(r.rendered);
    for (int h = 0; h < 5; ++h) {
        INFO("head " << h);
        CHECK(r.at(kFrame, h) == 255);
        CHECK(r.at(r.frames - 1, h) == 0);
    }
    // Follows fire can't follow one head on a shared channel, so it is held.
    CHECK(r.at(kFrame, 5) == 153);
    CHECK(r.at(r.frames - 1, 5) == 153);
}

TEST_CASE("Held channels come from models and the members of groups", "[dmx][emitter][safety]") {
    dmx2::Show show;
    auto* f = dmx2::As<DmxFlame>(show.Add(dmx2::Dmx("DmxFlame", "EmitterHeads=\"2\"")));
    std::vector<std::pair<uint32_t, uint8_t>> held;
    f->GetHeldChannels(held);
    const uint32_t first = f->GetFirstChannel();
    REQUIRE(held.size() == 2);
    CHECK(held[0] == std::make_pair(first + 1, (uint8_t)153));
    CHECK(held[1] == std::make_pair(first + 3, (uint8_t)153));
    // Only a held arm is written.
    for (auto mode : { DmxEmitter::ArmMode::FollowsFire, DmxEmitter::ArmMode::DmxOnly }) {
        f->SetArmMode(mode);
        held.clear();
        f->GetHeldChannels(held);
        CHECK(held.empty());
    }
    // A fountain's valve is never held.
    auto* fo = dmx2::As<DmxFountain>(show.Add(dmx2::Dmx("DmxFountain", "EmitterHeads=\"2\" FountainValve=\"1\"")));
    held.clear();
    fo->GetHeldChannels(held);
    CHECK(held.empty());

    f->SetArmMode(DmxEmitter::ArmMode::Held);
    std::list<Model*> models{ f, fo, f };
    auto all = RenderEngine::CollectHeldChannels(models);
    CHECK(all.size() == 2); // the flame once

    SequenceData sd;
    sd.init(first + 8, 5, 50, false);
    RenderEngine::ApplyHeldChannels(sd, all, 1, 3);
    CHECK(sd[0][first + 1] == 0);
    CHECK(sd[1][first + 1] == 153);
    CHECK(sd[3][first + 3] == 153);
    CHECK(sd[4][first + 3] == 0);
    CHECK(sd[2][first] == 0);
}

TEST_CASE("Fire machine settings save and load", "[dmx][emitter][safety][xml]") {
    dmx2::Show show;
    auto* s = dmx2::As<DmxColdSpark>(show.Add(dmx2::Dmx("DmxColdSpark", "EmitterHeads=\"2\"")));
    CHECK_FALSE(s->GetAllowPixelFire());
    CHECK(s->GetArmMode() == DmxEmitter::ArmMode::Held);
    CHECK(s->GetArmLayout() == DmxEmitter::ArmLayout::PerHead);
    CHECK(s->GetFireMode() == DmxColdSpark::FireMode::Variable);
    CHECK(s->GetMaxFireS() == Approx(30.0f));
    s->SetAllowPixelFire(true);
    s->SetArmMode(DmxEmitter::ArmMode::DmxOnly);
    s->SetArmLayout(DmxEmitter::ArmLayout::SharedFirst);
    s->SetFireMode(DmxColdSpark::FireMode::OnOff);
    s->SetMinTriggerMs(250);
    s->SetMaxFireS(12.5f);
    s->SetMinGapS(4.0f);
    s->SetIgnitionDelayMs(800);
    const std::string xml = Serialize(s);
    INFO(xml);
    auto* back = dmx2::As<DmxColdSpark>(show.Add(xml));
    CHECK(back->GetAllowPixelFire());
    CHECK(back->GetArmMode() == DmxEmitter::ArmMode::DmxOnly);
    CHECK(back->GetArmLayout() == DmxEmitter::ArmLayout::SharedFirst);
    CHECK(back->GetFireMode() == DmxColdSpark::FireMode::OnOff);
    CHECK(back->GetMinTriggerMs() == 250);
    CHECK(back->GetMaxFireS() == Approx(12.5f));
    CHECK(back->GetMinGapS() == Approx(4.0f));
    CHECK(back->GetIgnitionDelayMs() == 800);
    CHECK(back->ComputeChannelCount() == 3);

    auto* f = dmx2::As<DmxFlame>(show.Add(dmx2::Dmx("DmxFlame", "EmitterHeads=\"5\"")));
    CHECK(f->GetMaxBurnAllS() == Approx(0.0f));
    f->SetMaxBurnAllS(2.0f);
    f->SetArmLayout(DmxEmitter::ArmLayout::SharedLast);
    auto* fb = dmx2::As<DmxFlame>(show.Add(Serialize(f)));
    CHECK(fb->GetMaxBurnAllS() == Approx(2.0f));
    CHECK(fb->GetArmLayout() == DmxEmitter::ArmLayout::SharedLast);
    CHECK(fb->ComputeChannelCount() == 6);

    // Fountains have nothing to fire, so none of this is written for them.
    auto* fo = show.Add(dmx2::Dmx("DmxFountain", "EmitterHeads=\"1\""));
    const std::string fx = Serialize(fo);
    CHECK(fx.find("EmitterAllowPixelFire") == std::string::npos);
    CHECK(fx.find("EmitterArmMode") == std::string::npos);
}

TEST_CASE("An on/off cold spark fires at its Output Start, and pixels write full", "[dmx][coldspark][safety]") {
    dmx2::Show show;
    auto* s = dmx2::As<DmxColdSpark>(show.Add(dmx2::Dmx("DmxColdSpark", "EmitterHeads=\"1\" ColdSparkFireMode=\"1\" EmitterHeightStart=\"112\" EmitterHeight16Bit=\"1\"")));
    // On/off has one fire channel even when the height would be 16 bit.
    CHECK(s->ComputeChannelCount() == 2);
    CHECK(s->GetFireThreshold() == 112);
    Channels c(4, 2);
    c.Set(1, 250, 0, 4000);
    c.Set(0, 111, 0, 1000);
    c.Set(0, 112, 2000, 3000);
    // A 1 s shot at 112 is found as a shot (too short here); 111 is no shot.
    s->SetMinTriggerMs(1500);
    auto issues = c.Check(s);
    INFO(All(issues));
    REQUIRE(issues.size() == 1);
    CHECK(Has(issues, "first at 0:02.000"));
    s->SetFireMode(DmxColdSpark::FireMode::Variable);
    s->SetHeightStart(0);
    CHECK(s->GetFireThreshold() == 128);

    renderhelp::ShowSpec spec;
    spec.models = Mdl("S", "DmxColdSpark", 1, "EmitterHeads=\"1\" ColdSparkFireMode=\"1\" EmitterHeightStart=\"112\" EmitterAllowPixelFire=\"1\"");
    spec.modelElements = { "S" };
    spec.effects = { renderhelp::Eff("S", 0, "On", 0, 1000, renderhelp::Pal("#202020"), "B_CHOICE_BufferStyle=Per Head") };
    auto r = renderhelp::Render(spec);
    REQUIRE(r.rendered);
    CHECK(r.at(kFrame, 0) == 255);
}

TEST_CASE("Cold spark: short triggers, long firing and quick re-firing are reported", "[dmx][coldspark][check]") {
    dmx2::Show show;
    auto* s = dmx2::As<DmxColdSpark>(show.Add(dmx2::Dmx("DmxColdSpark", "EmitterHeads=\"2\" ColdSparkWarmUp=\"0\"")));
    s->SetMinTriggerMs(250);
    s->SetMaxFireS(5.0f);
    s->SetMinGapS(3.0f);
    Channels c(60, s->ComputeChannelCount());
    c.Set(s->GetArmChannel(0), 250, 0, 60000);
    c.Set(s->GetArmChannel(1), 250, 0, 60000);
    // Head 1: a 100 ms blip at 1 s, a 2 s shot at 10 s, another 1 s later.
    c.Set(s->GetHeightChannel(0), 255, 1000, 1100);
    c.Set(s->GetHeightChannel(0), 255, 10000, 12000);
    c.Set(s->GetHeightChannel(0), 255, 13000, 14000);
    // Head 2: 8 s without a break from 20 s.
    c.Set(s->GetHeightChannel(1), 200, 20000, 28000);
    auto issues = c.Check(s);
    INFO(All(issues));
    REQUIRE(issues.size() == 3);
    CHECK(Has(issues, "head 1: a trigger is shorter than 250 ms, too short for the machine to respond to (1 time, first at 0:01.000)."));
    CHECK(Has(issues, "head 1: it fires again less than 3 s after the last shot ended. Firing too often can lock the machine out (1 time, first at 0:13.000)."));
    CHECK(Has(issues, "head 2: it fires for longer than 5 s without a break, more than the machine allows (1 time, first at 0:20.000)."));

    // Each limit off at 0.
    s->SetMinTriggerMs(0);
    s->SetMaxFireS(0.0f);
    s->SetMinGapS(0.0f);
    CHECK(c.Check(s).empty());

    // A shot still firing when the sequence ends isn't a short trigger.
    s->SetMinTriggerMs(5000);
    Channels e(2, s->ComputeChannelCount());
    e.Set(s->GetArmChannel(0), 250, 0, 2000);
    e.Set(s->GetHeightChannel(0), 255, 1500, 2000);
    CHECK(e.Check(s).empty());
}

TEST_CASE("Flame: every head burning together past its limit is reported once per run", "[dmx][flame][check]") {
    dmx2::Show show;
    auto* f = dmx2::As<DmxFlame>(show.Add(dmx2::Dmx("DmxFlame", "EmitterHeads=\"3\" EmitterArmLayout=\"2\" FlameMaxDuty=\"0\"")));
    f->SetMaxBurnAllS(2.0f);
    f->SetMaxBurnS(0.0f); // only the all-heads limit
    Channels c(30, f->ComputeChannelCount());
    c.Set(f->GetSafetyChannel(0), 153, 0, 30000);
    // All three for 3 s from 5 s; two of three for 6 s from 15 s.
    for (int h = 0; h < 3; ++h) {
        c.Set(f->GetFireChannel(h), 255, 5000, 8000);
    }
    c.Set(f->GetFireChannel(0), 255, 15000, 21000);
    c.Set(f->GetFireChannel(1), 255, 15000, 21000);
    auto issues = c.Check(f);
    INFO(All(issues));
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].message == "    WARN: Flame '" + f->GetName() + "': all heads burn together for longer than 2 s, the limit with every head firing (1 time, first at 0:05.000).");
    CHECK(issues[0].timeMs == 5000);

    f->SetMaxBurnAllS(0.0f);
    CHECK(c.Check(f).empty());
    // A single head can't trip it.
    f->SetMaxBurnAllS(2.0f);
    f->SetNumHeads(1);
    Channels one(30, f->ComputeChannelCount());
    one.Set(f->GetSafetyChannel(0), 153, 0, 30000);
    one.Set(f->GetFireChannel(0), 255, 5000, 9000);
    CHECK(one.Check(f).empty());
}

TEST_CASE("Check Sequence warns about risky fire machine settings", "[dmx][emitter][safety][check]") {
    dmx2::Show show;
    auto* f = dmx2::As<DmxFlame>(show.Add(dmx2::Dmx("DmxFlame", "EmitterHeads=\"1\"")));
    auto has = [](const std::list<std::string>& l, const std::string& t) {
        for (const auto& s : l) {
            if (s.find(t) != std::string::npos) {
                return true;
            }
        }
        return false;
    };
    CHECK_FALSE(has(f->CheckModelSettings(), "lets pixel effects fire it"));
    f->SetAllowPixelFire(true);
    CHECK(has(f->CheckModelSettings(), "lets pixel effects fire it"));
    f->SetAllowPixelFire(false);
    f->SetArmMode(DmxEmitter::ArmMode::FollowsFire);
    CHECK(has(f->CheckModelSettings(), "only the DMX and SFX effects set the arm"));
    // A fountain is never warned about firing.
    auto* fo = show.Add(dmx2::Dmx("DmxFountain", "EmitterHeads=\"1\" EmitterAllowPixelFire=\"1\""));
    CHECK_FALSE(has(fo->CheckModelSettings(), "lets pixel effects fire it"));
}

TEST_CASE("The preview draws sparks an ignition delay after the trigger", "[dmx][coldspark][preview]") {
    dmx2::Show show;
    auto* s = dmx2::As<DmxColdSpark>(show.Add(dmx2::Dmx("DmxColdSpark", "EmitterHeads=\"1\" ColdSparkArm=\"0\" EmitterResponse=\"0\"")));
    auto drawAt = [&](uint32_t ms, uint8_t out) {
        dmx2::Chan(s, 1, out);
        dmx2::FakePreview p;
        p.frameTime = ms;
        dmx2::DrawEffect(s, p);
        return p.TransAcc().v.size();
    };
    // No delay: sparks within a frame or two of the output coming on.
    CHECK(drawAt(1000, 0) == 0);
    drawAt(1100, 255);
    CHECK(drawAt(1300, 255) > 0);
    // 800 ms delay: still none 200 and 400 ms after the trigger, then sparks.
    s->SetIgnitionDelayMs(800);
    CHECK(drawAt(5000, 0) == 0);
    drawAt(5100, 255);
    CHECK(drawAt(5300, 255) == 0);
    CHECK(drawAt(5500, 255) == 0);
    CHECK(drawAt(6000, 255) > 0);
}

TEST_CASE("SFX output blocks every fire machine's channels until it is enabled", "[dmx][emitter][safety][sfx]") {
    renderhelp::ShowSpec spec;
    spec.models = Machines("") + Mdl("F", "DmxFountain", 11, "EmitterHeads=\"2\"");
    spec.modelElements = { "L" };
    renderhelp::Show show(spec);
    REQUIRE(show.result.loaded);
    auto* ctx = show.ctx.get();
    auto blocked = ctx->SFXOutputBlockedChannels();
    std::sort(blocked.begin(), blocked.end());
    // Flame 0-3, cold spark 4-7, CO2 8-9; the fountain isn't a fire machine.
    CHECK(blocked == OutputManager::ChannelRanges{ { 0, 4 }, { 4, 4 }, { 8, 2 } });
    // Worked out when the context was built (no models yet); a frame sent
    // after the models load picks them up.
    CHECK(ctx->GetOutputManager()->GetBlockedChannels().empty());
    ctx->RefreshSFXOutputBlockIfModelsChanged();
    CHECK(ctx->GetOutputManager()->GetBlockedChannels().size() == 3);
    ctx->SetEnableSFXOutput(true);
    CHECK(ctx->SFXOutputBlockedChannels().empty());
    CHECK(ctx->GetOutputManager()->GetBlockedChannels().empty());
    ctx->SetEnableSFXOutput(false);
    CHECK(ctx->GetOutputManager()->GetBlockedChannels().size() == 3);
}

TEST_CASE("A shared safety channel at its own address", "[dmx][flame][safety]") {
    dmx2::Show show;
    // A safety box elsewhere on the network, and a 5-head flame bar.
    show.Add(dmx2::Dmx("DmxGeneral", "DmxChannelCount=\"4\""));
    auto* f = dmx2::As<DmxFlame>(show.Add(dmx2::Dmx("DmxFlame", "EmitterHeads=\"5\" EmitterArmLayout=\"3\" EmitterArmAddress=\"201\"")));
    REQUIRE(f->IsArmAtAddress());
    // Only the fire channels are the model's own.
    CHECK(f->ComputeChannelCount() == 5);
    CHECK(f->GetSharedArmChannel() == -1);
    for (int h = 0; h < 5; ++h) {
        CHECK(f->GetFireChannel(h) == h);
        CHECK(f->GetSafetyChannel(h) == -1);
    }
    const auto names = f->GenerateNodeNames();
    CHECK(std::find(names.begin(), names.end(), "Safety") == names.end());
    CHECK(f->GetArmAddressChannel() == 200);
    // Held there in every frame.
    std::vector<std::pair<uint32_t, uint8_t>> held;
    f->GetHeldChannels(held);
    REQUIRE(held.size() == 1);
    CHECK(held[0] == std::make_pair(200u, (uint8_t)153));
    // The preview takes the held safety as on: it fires.
    dmx2::FakePreview p;
    p.ctx.procedural = true;
    p.frameTime = 2000;
    dmx2::Chan(f, 1, 255);
    dmx2::DrawEffect(f, p);
    CHECK(p.ctx.procs.size() == 1);

    auto has = [](const std::list<std::string>& l, const std::string& t) {
        return std::any_of(l.begin(), l.end(), [&](const std::string& s) { return s.find(t) != std::string::npos; });
    };
    CHECK_FALSE(has(f->CheckModelSettings(), "Safety channel"));
    // One that can't be found is never armed: an error.
    f->SetArmAddress("");
    CHECK(f->GetArmAddressChannel() == -1);
    held.clear();
    f->GetHeldChannels(held);
    CHECK(held.empty());
    CHECK(has(f->CheckModelSettings(), "isn't a channel xLights can find"));
    f->SetArmAddress("@NoSuchModel:1");
    CHECK(f->GetArmAddressChannel() == -1);
    // One of its own channels.
    f->SetArmAddress("@" + f->GetName() + ":2");
    CHECK(f->GetArmAddressChannel() == (int)f->GetFirstChannel() + 1);
    CHECK(has(f->CheckModelSettings(), "one of its own channels"));

    // Saved and loaded.
    f->SetArmAddress("#2:17");
    auto* back = dmx2::As<DmxFlame>(show.Add(Serialize(f)));
    CHECK(back->GetArmLayout() == DmxEmitter::ArmLayout::AtAddress);
    CHECK(back->GetArmAddress() == "#2:17");
}

TEST_CASE("A safety channel at its own address is held there, and blocked with SFX output off", "[dmx][flame][safety][render][sfx]") {
    renderhelp::ShowSpec s;
    // The flame's safety is channel 2 of a box on 11-14.
    s.models = Mdl("L", "DmxFlame", 1, "EmitterHeads=\"2\" EmitterArmLayout=\"3\" EmitterArmAddress=\"@Box:2\" EmitterAllowPixelFire=\"1\"") +
               Mdl("Box", "DmxGeneral", 11, "DmxChannelCount=\"4\"");
    s.modelElements = { "L" };
    s.durationMs = 1500;
    s.effects = { renderhelp::Eff("L", 0, "On", 0, 1000, renderhelp::Pal("#FFFFFF"), "B_CHOICE_BufferStyle=Per Head") };
    auto r = renderhelp::Render(s);
    REQUIRE(r.rendered);
    CHECK(r.at(kFrame, 0) == 255);
    CHECK(r.at(kFrame, 1) == 255);
    CHECK(r.at(kFrame, 2) == 0);
    CHECK(r.at(kFrame, 11) == 153);
    CHECK(r.at(r.frames - 1, 0) == 0);
    CHECK(r.at(r.frames - 1, 11) == 153);
    CHECK(r.at(kFrame, 10) == 0);

    renderhelp::Show show(s);
    REQUIRE(show.result.loaded);
    auto blocked = show.ctx->SFXOutputBlockedChannels();
    std::sort(blocked.begin(), blocked.end());
    CHECK(blocked == OutputManager::ChannelRanges{ { 0, 2 }, { 11, 1 } });
}
