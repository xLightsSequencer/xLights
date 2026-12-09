#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

#include <pugixml.hpp>
#include <spdlog/fmt/fmt.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "effects/DMXEffect.h"
#include "effects/MovingHeadEffect.h"
#include "import_export/DmxMovingHeadConverter.h"
#include "models/DMX/DmxColorAbility.h"
#include "models/DMX/DmxColorAbilityRGB.h"
#include "models/DMX/DmxDimmerAbility.h"
#include "models/DMX/DmxModel.h"
#include "models/DMX/DmxMotor.h"
#include "models/DMX/DmxMovingHead.h"
#include "models/DMX/DmxMovingHeadComm.h"
#include "models/DMX/DmxShutterAbility.h"
#include "models/Model.h"
#include "models/ModelManager.h"
#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "render/HeadlessRenderContext.h"
#include "render/ValueCurve.h"
#include "utils/Color.h"
#include "utils/UtilClasses.h"

namespace {

void EnsureLoggers() {
    for (const char* n : { "render", "job", "work", "curl", "opengl" }) {
        if (!spdlog::get(n)) {
            spdlog::register_logger(std::make_shared<spdlog::logger>(n, std::make_shared<spdlog::sinks::null_sink_mt>()));
        }
    }
}

std::string Dmx(const std::string& name, const std::string& type, const std::string& attrs) {
    return "<model name=\"" + name + "\" DisplayAs=\"" + type + "\" StartChannel=\"1\" StringType=\"Single Color White\" " + attrs + "/>";
}

// One DmxMovingHead donor model + one DMX-effect layer, with pan/tilt/color/shutter
// reassigned to non-overlapping channels (the model's own defaults overlap pan/color,
// which is fine for rendering a bare model but useless for exercising independent
// channels here).
struct MhFx {
    HeadlessRenderContext ctx;
    Model* model = nullptr;
    DmxMovingHeadComm* comm = nullptr;
    Element* element = nullptr;
    EffectLayer* layer = nullptr;

    MhFx() {
        EnsureLoggers();
        pugi::xml_document doc;
        REQUIRE(doc.load_string(Dmx("MH", "DmxMovingHead", "DmxChannelCount=\"8\"").c_str()));
        model = ctx.AllModels.createAndAddModel(doc.first_child(), 100, 100);
        REQUIRE(model != nullptr);
        ctx.AllModels.RecalcStartChannels();
        comm = dynamic_cast<DmxMovingHeadComm*>(model);
        REQUIRE(comm != nullptr);

        comm->GetPanMotor()->SetChannelCoarse(1);
        comm->GetPanMotor()->SetChannelFine(0);
        comm->GetTiltMotor()->SetChannelCoarse(2);
        comm->GetTiltMotor()->SetChannelFine(0);
        auto* rgb = dynamic_cast<DmxColorAbilityRGB*>(comm->GetColorAbility());
        REQUIRE(rgb != nullptr);
        rgb->SetRedChannel(3);
        rgb->SetGreenChannel(4);
        rgb->SetBlueChannel(5);
        comm->GetShutterAbility()->SetShutterChannel(6);

        element = ctx._sequenceElements.AddElement(model->GetName(), "model", true, false, true, false, false);
        layer = element->AddEffectLayer();
    }

    Effect* Add(const std::string& settings, int startMs = 0, int endMs = 1000) {
        Effect* e = layer->AddEffect(0, "DMX", settings, "", startMs, endMs, 0, false);
        REQUIRE(e != nullptr);
        return e;
    }
};

bool Contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

} // namespace

// ------------------------------------------------- DMXEffect::GetChannelValueAt

TEST_CASE("GetChannelValueAt reads a plain slider value", "[dmxmh]") {
    DMXEffect probe(-1);
    SettingsMap sm;
    sm["SLIDER_DMX1"] = "200";
    CHECK(probe.GetChannelValueAt(sm, 1, 0.0f, 0, 1000) == 200);
}

TEST_CASE("GetChannelValueAt inverts when the checkbox is set", "[dmxmh]") {
    DMXEffect probe(-1);
    SettingsMap sm;
    sm["SLIDER_DMX2"] = "10";
    sm["CHECKBOX_INVDMX2"] = "1";
    CHECK(probe.GetChannelValueAt(sm, 2, 0.0f, 0, 1000) == 245);
}

TEST_CASE("GetChannelValueAt follows a value curve across the effect", "[dmxmh]") {
    DMXEffect probe(-1);
    SettingsMap sm;
    sm["VALUECURVE_DMX3"] = "Active=TRUE|Id=ID_VALUECURVE_DMX3|Type=Ramp|Min=0.00|Max=255.00|P1=0.00|P2=255.00|RV=TRUE|";
    int const start = probe.GetChannelValueAt(sm, 3, 0.0f, 0, 1000);
    int const end = probe.GetChannelValueAt(sm, 3, 1.0f, 0, 1000);
    CHECK(start <= 5);
    CHECK(end >= 250);
}

TEST_CASE("GetChannelValueAt defaults to 0 when the channel has no setting", "[dmxmh]") {
    DMXEffect probe(-1);
    SettingsMap sm;
    CHECK(probe.GetChannelValueAt(sm, 9, 0.0f, 0, 1000) == 0);
}

// ------------------------------------------------- ConvertDmxEffectToMovingHead

// Regression control for the bug this test file was written to catch: the converter
// must read the donor Effect's REAL, "E_"-prefixed settings (as AddEffect/Effect::Parse
// store them), not the raw map directly - DMXEffect::GetChannelValueAt only ever looks
// up unprefixed keys, the same prefix-stripped view the render engine itself builds via
// Effect::CopySettingsMap(..., true) before calling any effect's Render(). Passing the
// raw "E_..." map straight through would silently decode every channel as 0.
TEST_CASE("ConvertDmxEffectToMovingHead decodes a donor effect's real E_-prefixed settings", "[dmxmh]") {
    MhFx f;
    Effect* e = f.Add("E_SLIDER_DMX1=200,E_SLIDER_DMX2=50");

    DmxMhConversionResult result = DmxMovingHeadConverter::ConvertDmxEffectToMovingHead(e, f.comm);

    float const expectedPan = -1.0f * f.comm->GetPanMotor()->GetPosition(200 << 8);
    float const expectedTilt = -1.0f * f.comm->GetTiltMotor()->GetPosition(50 << 8);
    CHECK(Contains(result.mhSettings, fmt::format("Pan: {:.1f}", expectedPan)));
    CHECK(Contains(result.mhSettings, fmt::format("Tilt: {:.1f}", expectedTilt)));
}

TEST_CASE("ConvertDmxEffectToMovingHead builds a Pan VC when the donor channel ramps", "[dmxmh]") {
    MhFx f;
    Effect* e = f.Add("E_VALUECURVE_DMX1=Active=TRUE|Id=ID_VALUECURVE_DMX1|Type=Ramp|Min=0.00|Max=255.00|P1=0.00|P2=255.00|RV=TRUE|");

    DmxMhConversionResult result = DmxMovingHeadConverter::ConvertDmxEffectToMovingHead(e, f.comm);
    REQUIRE(Contains(result.mhSettings, "Pan VC: "));

    // Pull the "Pan VC: <curve>" token out, undo the ';'->'@' escape used so the
    // curve's own ';'-separated points don't collide with the mh_settings token
    // list, and parse it the same way MovingHeadEffect::RenderMovingHead does.
    std::string const marker = "Pan VC: ";
    size_t const pos = result.mhSettings.find(marker);
    std::string vcText = result.mhSettings.substr(pos + marker.length());
    std::replace(vcText.begin(), vcText.end(), '@', ';');

    ValueCurve vc;
    vc.SetDivisor(MOVING_HEAD_DIVISOR);
    vc.SetLimits(MOVING_HEAD_MIN, MOVING_HEAD_MAX);
    vc.Deserialise(vcText);
    REQUIRE(vc.IsActive());

    float const expectedStart = -1.0f * f.comm->GetPanMotor()->GetPosition(0);
    float const expectedEnd = -1.0f * f.comm->GetPanMotor()->GetPosition(255 << 8);
    CHECK(vc.GetOutputValueAtDivided(0.0f, 0, 1000) == Catch::Approx(expectedStart).margin(1.0));
    CHECK(vc.GetOutputValueAtDivided(1.0f, 0, 1000) == Catch::Approx(expectedEnd).margin(1.0));
}

TEST_CASE("ConvertDmxEffectToMovingHead decodes a constant donor color to one HSV triple", "[dmxmh]") {
    MhFx f;
    Effect* e = f.Add("E_SLIDER_DMX3=255,E_SLIDER_DMX4=0,E_SLIDER_DMX5=0");

    DmxMhConversionResult result = DmxMovingHeadConverter::ConvertDmxEffectToMovingHead(e, f.comm);

    HSVValue const expected = xlColor(255, 0, 0).asHSV();
    std::string const expectedToken = fmt::format("Color: {:.4f},{:.4f},{:.4f}", expected.hue, expected.saturation, expected.value);
    CHECK(Contains(result.mhSettings, expectedToken));
}

TEST_CASE("ConvertDmxEffectToMovingHead flags a shutter channel that changes mid-effect", "[dmxmh]") {
    MhFx f;
    f.comm->GetShutterAbility()->SetShutterThreshold(128);
    Effect* e = f.Add("E_VALUECURVE_DMX6=Active=TRUE|Id=ID_VALUECURVE_DMX6|Type=Ramp|Min=0.00|Max=255.00|P1=0.00|P2=255.00|RV=TRUE|");

    DmxMhConversionResult result = DmxMovingHeadConverter::ConvertDmxEffectToMovingHead(e, f.comm);

    CHECK(Contains(result.mhSettings, "Shutter: 1"));
    bool const warned = std::any_of(result.warnings.begin(), result.warnings.end(),
                                     [](const std::string& w) { return Contains(w, "shutter"); });
    CHECK(warned);
}

TEST_CASE("ConvertDmxEffectToMovingHead flags a donor dimmer channel without decoding it", "[dmxmh]") {
    MhFx f;
    f.comm->GetDimmerAbility()->SetDimmerChannel(7);
    Effect* e = f.Add("E_SLIDER_DMX1=100,E_SLIDER_DMX7=200");

    DmxMhConversionResult result = DmxMovingHeadConverter::ConvertDmxEffectToMovingHead(e, f.comm);

    bool const warned = std::any_of(result.warnings.begin(), result.warnings.end(),
                                     [](const std::string& w) { return Contains(w, "Dimmer"); });
    CHECK(warned);
}

TEST_CASE("ConvertDmxEffectToMovingHead warns and produces nothing when the donor has no abilities", "[dmxmh]") {
    MhFx f;
    f.comm->GetPanMotor()->SetChannelCoarse(0);
    f.comm->GetTiltMotor()->SetChannelCoarse(0);
    Effect* e = f.Add("E_SLIDER_DMX1=0");

    DmxMhConversionResult result = DmxMovingHeadConverter::ConvertDmxEffectToMovingHead(e, f.comm);

    bool const warnedNoPanTilt = std::any_of(result.warnings.begin(), result.warnings.end(),
                                              [](const std::string& w) { return Contains(w, "pan/tilt"); });
    CHECK(warnedNoPanTilt);
}

// ------------------------------------------------- ParseChannelAlias

// Vendor-conversion-tool shows wire a small per-ability "control" model's
// StringN values with this convention instead of placing a DMX effect
// directly on the real head model - see xLightsSequencer/xLights#7XXX.
TEST_CASE("ParseChannelAlias accepts the @ wiring form", "[dmxmh]") {
    auto a = DmxMovingHeadConverter::ParseChannelAlias("@MH-1:10");
    REQUIRE(a.has_value());
    CHECK(a->first == "MH-1");
    CHECK(a->second == 10);
}

// "<Name:N"/">Name:N" chain off Name's LAST channel (a different computation,
// for sequencing whole models' start channels) - N there isn't an
// ability-channel index, so these must NOT be parsed the same way as "@".
TEST_CASE("ParseChannelAlias rejects the </> chaining forms, non-alias and malformed strings", "[dmxmh]") {
    CHECK_FALSE(DmxMovingHeadConverter::ParseChannelAlias("<MH-1:10").has_value());
    CHECK_FALSE(DmxMovingHeadConverter::ParseChannelAlias(">MH-1:10").has_value());
    CHECK_FALSE(DmxMovingHeadConverter::ParseChannelAlias("").has_value());
    CHECK_FALSE(DmxMovingHeadConverter::ParseChannelAlias("RGB Nodes: 50").has_value());
    CHECK_FALSE(DmxMovingHeadConverter::ParseChannelAlias("@:10").has_value());
    CHECK_FALSE(DmxMovingHeadConverter::ParseChannelAlias("@MH-1:").has_value());
    CHECK_FALSE(DmxMovingHeadConverter::ParseChannelAlias("@MH-1:abc").has_value());
    CHECK_FALSE(DmxMovingHeadConverter::ParseChannelAlias("@MH-1:0").has_value());
    CHECK_FALSE(DmxMovingHeadConverter::ParseChannelAlias("@MH-1:-5").has_value());
}

// ------------------------------------------------- ConvertProxyChannelsToMovingHead

namespace {

// A standalone NodeLayer (one physical head's pixel on a per-ability "control"
// model) that DMX effects can be added to directly, the same way the donor
// sequence's own per-node layers carry them.
struct ProxyTrackFixture {
    HeadlessRenderContext ctx;
    ModelElement* controlModel = nullptr;
    StrandElement* strand = nullptr;

    ProxyTrackFixture() {
        EnsureLoggers();
        SequenceElements& se = ctx.GetSequenceElements();
        controlModel = dynamic_cast<ModelElement*>(se.AddElement("MH Pan", "model", true, false, true, false, false));
        REQUIRE(controlModel != nullptr);
        strand = controlModel->GetStrand(0, true);
        REQUIRE(strand != nullptr);
    }

    NodeLayer* Track(int nodeIndex) { return strand->GetNodeLayer(nodeIndex, true); }
};

} // namespace

TEST_CASE("ConvertProxyChannelsToMovingHead decodes a constant pan/tilt pair spanning the whole range", "[dmxmh]") {
    MhFx f;
    ProxyTrackFixture p;

    NodeLayer* panTrack = p.Track(0);
    panTrack->AddEffect(0, "DMX", "E_SLIDER_DMX1=200", "", 0, 1000, 0, false);
    NodeLayer* tiltTrack = p.Track(1);
    tiltTrack->AddEffect(0, "DMX", "E_SLIDER_DMX1=50", "", 0, 1000, 0, false);

    std::vector<DmxProxyChannelTrack> tracks = {
        { 1 /* donor Pan channel */, panTrack },
        { 2 /* donor Tilt channel */, tiltTrack },
    };
    auto windows = DmxMovingHeadConverter::ConvertProxyChannelsToMovingHead(tracks, f.comm);

    REQUIRE(windows.size() == 1);
    CHECK(windows[0].startMS == 0);
    CHECK(windows[0].endMS == 1000);

    float const expectedPan = -1.0f * f.comm->GetPanMotor()->GetPosition(200 << 8);
    float const expectedTilt = -1.0f * f.comm->GetTiltMotor()->GetPosition(50 << 8);
    CHECK(Contains(windows[0].result.mhSettings, fmt::format("Pan: {:.1f}", expectedPan)));
    CHECK(Contains(windows[0].result.mhSettings, fmt::format("Tilt: {:.1f}", expectedTilt)));
}

TEST_CASE("ConvertProxyChannelsToMovingHead splits into windows at a track's own effect boundaries", "[dmxmh]") {
    MhFx f;
    ProxyTrackFixture p;

    NodeLayer* panTrack = p.Track(0);
    panTrack->AddEffect(0, "DMX", "E_SLIDER_DMX1=200", "", 0, 500, 0, false);
    panTrack->AddEffect(1, "DMX", "E_SLIDER_DMX1=100", "", 500, 1000, 0, false);

    std::vector<DmxProxyChannelTrack> tracks = { { 1, panTrack } };
    auto windows = DmxMovingHeadConverter::ConvertProxyChannelsToMovingHead(tracks, f.comm);

    REQUIRE(windows.size() == 2);
    CHECK(windows[0].startMS == 0);
    CHECK(windows[0].endMS == 500);
    CHECK(windows[1].startMS == 500);
    CHECK(windows[1].endMS == 1000);

    float const expectedPan0 = -1.0f * f.comm->GetPanMotor()->GetPosition(200 << 8);
    float const expectedPan1 = -1.0f * f.comm->GetPanMotor()->GetPosition(100 << 8);
    CHECK(Contains(windows[0].result.mhSettings, fmt::format("Pan: {:.1f}", expectedPan0)));
    CHECK(Contains(windows[1].result.mhSettings, fmt::format("Pan: {:.1f}", expectedPan1)));
}

TEST_CASE("ConvertProxyChannelsToMovingHead holds a channel's last value where its track has no active effect", "[dmxmh]") {
    MhFx f;
    ProxyTrackFixture p;

    // Tilt's track covers the whole range; Pan's track only the first half - the
    // second window should hold Pan at its last commanded value (200), not reset to
    // 0, matching a real fixture that holds its last DMX value rather than snapping
    // back when the donor stops animating that channel.
    NodeLayer* panTrack = p.Track(0);
    panTrack->AddEffect(0, "DMX", "E_SLIDER_DMX1=200", "", 0, 500, 0, false);
    NodeLayer* tiltTrack = p.Track(1);
    tiltTrack->AddEffect(0, "DMX", "E_SLIDER_DMX1=50", "", 0, 1000, 0, false);

    std::vector<DmxProxyChannelTrack> tracks = {
        { 1, panTrack },
        { 2, tiltTrack },
    };
    auto windows = DmxMovingHeadConverter::ConvertProxyChannelsToMovingHead(tracks, f.comm);

    REQUIRE(windows.size() == 2);
    CHECK(windows[1].startMS == 500);
    CHECK(windows[1].endMS == 1000);

    float const expectedPanHeld = -1.0f * f.comm->GetPanMotor()->GetPosition(200 << 8);
    CHECK(Contains(windows[1].result.mhSettings, fmt::format("Pan: {:.1f}", expectedPanHeld)));
}

TEST_CASE("ConvertProxyChannelsToMovingHead reads a channel as 0 before its first effect", "[dmxmh]") {
    MhFx f;
    ProxyTrackFixture p;

    // Pan's track doesn't start until the second half; the first window should still
    // see Pan as the untouched default (0), not whatever its later effect sets it to.
    NodeLayer* panTrack = p.Track(0);
    panTrack->AddEffect(0, "DMX", "E_SLIDER_DMX1=200", "", 500, 1000, 0, false);
    NodeLayer* tiltTrack = p.Track(1);
    tiltTrack->AddEffect(0, "DMX", "E_SLIDER_DMX1=50", "", 0, 1000, 0, false);

    std::vector<DmxProxyChannelTrack> tracks = {
        { 1, panTrack },
        { 2, tiltTrack },
    };
    auto windows = DmxMovingHeadConverter::ConvertProxyChannelsToMovingHead(tracks, f.comm);

    REQUIRE(windows.size() == 2);
    CHECK(windows[0].startMS == 0);
    CHECK(windows[0].endMS == 500);

    float const expectedPanZero = -1.0f * f.comm->GetPanMotor()->GetPosition(0);
    CHECK(Contains(windows[0].result.mhSettings, fmt::format("Pan: {:.1f}", expectedPanZero)));
}

TEST_CASE("ConvertProxyChannelsToMovingHead holds a value-curve channel's last sampled value after it stops", "[dmxmh]") {
    MhFx f;
    ProxyTrackFixture p;

    // Pan ramps from 0 to 255 across its one effect (0-1000ms); Tilt's own effect
    // boundary at 900ms forces a window split inside Pan's ramp, so the window right
    // before Pan's effect ends samples the ramp near its high end. After Pan's
    // effect ends at 1000ms, the gap window should hold that high-end sample, not
    // reset to the curve's own starting value - which happens to be near 0 here, so
    // a silent reset to the untouched-slider default would otherwise be easy to miss.
    NodeLayer* panTrack = p.Track(0);
    panTrack->AddEffect(0, "DMX",
                         "E_VALUECURVE_DMX1=Active=TRUE|Id=ID_VALUECURVE_DMX1|Type=Ramp|Min=0.00|Max=255.00|P1=0.00|P2=255.00|RV=TRUE|",
                         "", 0, 1000, 0, false);
    NodeLayer* tiltTrack = p.Track(1);
    tiltTrack->AddEffect(0, "DMX", "E_SLIDER_DMX1=50", "", 0, 900, 0, false);
    tiltTrack->AddEffect(1, "DMX", "E_SLIDER_DMX1=50", "", 900, 1200, 0, false);

    std::vector<DmxProxyChannelTrack> tracks = {
        { 1, panTrack },
        { 2, tiltTrack },
    };
    auto windows = DmxMovingHeadConverter::ConvertProxyChannelsToMovingHead(tracks, f.comm);

    REQUIRE(windows.size() == 3);
    CHECK(windows[0].startMS == 0);
    CHECK(windows[0].endMS == 900);
    CHECK(windows[1].startMS == 900);
    CHECK(windows[1].endMS == 1000);
    CHECK(windows[2].startMS == 1000);
    CHECK(windows[2].endMS == 1200);

    // Pull the "Pan: <value>" token out of window 1 (the ramp's near-end sample) and
    // confirm the gap window (2) repeats it exactly, rather than falling back to the
    // curve's own starting value.
    auto panToken = [](const std::string& settings) -> std::string {
        size_t const pos = settings.find("Pan: ");
        REQUIRE(pos != std::string::npos);
        size_t const end = settings.find(';', pos);
        return settings.substr(pos, (end == std::string::npos) ? std::string::npos : end - pos);
    };
    std::string const heldToken = panToken(windows[1].result.mhSettings);
    CHECK(Contains(windows[2].result.mhSettings, heldToken));

    float const zeroPan = -1.0f * f.comm->GetPanMotor()->GetPosition(0);
    CHECK_FALSE(Contains(windows[2].result.mhSettings, fmt::format("Pan: {:.1f}", zeroPan)));
}

TEST_CASE("ConvertProxyChannelsToMovingHead produces nothing for an empty track list", "[dmxmh]") {
    MhFx f;
    std::vector<DmxProxyChannelTrack> tracks;
    auto windows = DmxMovingHeadConverter::ConvertProxyChannelsToMovingHead(tracks, f.comm);
    CHECK(windows.empty());
}
