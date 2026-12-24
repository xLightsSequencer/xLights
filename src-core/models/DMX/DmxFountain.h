#pragma once

/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "DmxEmitter.h"

#include <memory>

// A row or ring of water jets. Each nozzle has a variable-height pump channel
// (8 or 16 bit), an optional on/off valve and optional RGB(W) lights, and the
// preview draws the water as ballistic drops coloured by the lights.
class DmxFountain : public DmxEmitter {
public:
    enum class ColorMode { None = 0, RGB = 1, RGBW = 2 };
    // Spray: a jet of separate drops. Laminar: one smooth, unbroken rod of
    // water (leaping-jet nozzles).
    enum class StreamStyle { Spray = 0, Laminar = 1 };

    // 0-based channel (node) indexes for one nozzle; -1 when not present.
    struct NozzleChannels {
        int height = -1;
        int heightFine = -1;
        int valve = -1;
        int pan = -1;
        int tilt = -1;
        int red = -1;
        int green = -1;
        int blue = -1;
        int white = -1;
    };

    DmxFountain(const ModelManager& manager);
    virtual ~DmxFountain();

    void Accept(BaseObjectVisitor& visitor) const override { return visitor.Visit(*this); }

    [[nodiscard]] bool HasValve() const { return _hasValve; }
    [[nodiscard]] ColorMode GetColorMode() const { return _colorMode; }
    void SetHasValve(bool b);
    void SetColorMode(ColorMode m);
    [[nodiscard]] StreamStyle GetStreamStyle() const { return _streamStyle; }
    void SetStreamStyle(StreamStyle s) { _streamStyle = s == StreamStyle::Laminar ? StreamStyle::Laminar : StreamStyle::Spray; }

    [[nodiscard]] NozzleChannels GetNozzleChannels(int nozzle) const;

    // Splash: water that lands at the jet's launch height (the basin)
    // splashes back up and spreads out in rings of foam.
    [[nodiscard]] bool HasSplash() const { return _splash; }
    void SetSplash(bool b) { _splash = b; }
    // How long a landed drop's splash lasts (s).
    static constexpr float kSplashS = 0.45f;
    // Where a splash droplet thrown up by a drop that hit the surface at
    // `impact` (m/s, pointing down) is `splashAgeS` after it hit, relative to
    // where it hit (m). `strength` scales the splash (a laminar stream enters
    // the water cleanly); r1..r3 in [0, 1) vary it. False once it has
    // fallen back or the splash is over.
    static bool SplashOffset(const EmitterPhysics::Vec3& impact, float splashAgeS, float strength, float r1, float r2, float r3,
                             EmitterPhysics::Vec3& out);

    // Check Sequence warns when a valve opens again sooner than this after
    // it last opened (ms); 0 turns the check off.
    [[nodiscard]] int GetMinValveCycleMs() const { return _minValveCycleMs; }
    void SetMinValveCycleMs(int ms);
    // Without a valve the pump does the switching. This is the shortest time a pump should stay off before it is
    // started again (s). 0 turns the check off.
    [[nodiscard]] int GetMinPumpRestartS() const { return _minPumpRestartS; }
    void SetMinPumpRestartS(int s);

    // Pump behaviour in the preview. The existing Response is the rise time
    // (off to Max Height). Fall Response is the time to drop the whole range
    // (0: at once; water leaves a slowing pump straight away). Instant Rise
    // is the share of Max Height a pump reaches the moment it speeds up,
    // before the ramp. Pump Delay is the time from a new value to water
    // leaving at the new speed.
    [[nodiscard]] int GetFallResponseMs() const { return _fallResponseMs; }
    void SetFallResponseMs(int ms);
    [[nodiscard]] float GetInstantRise() const { return _instantRise; }
    void SetInstantRise(float f);
    [[nodiscard]] int GetPumpDelayMs() const { return _pumpDelayMs; }
    void SetPumpDelayMs(int ms);
    // Quadratic air drag on the water (1/m): a spray of drops slows far more
    // than a laminar rod.
    [[nodiscard]] float GetWaterDrag() const { return _streamStyle == StreamStyle::Laminar ? kLaminarDrag : kSprayDrag; }
    static constexpr float kSprayDrag = 0.12f;
    static constexpr float kLaminarDrag = 0.02f;
    // How long the spray of a mid-air burst lasts (s).
    static constexpr float kBurstS = 0.8f;
    // Where droplet `d` of a burst `ageS` old is, relative to the point it
    // burst (m), or false once it has fallen back to the water.
    static bool BurstDropOffset(const JetCollisions::Burst& b, int d, float ageS, float drag, EmitterPhysics::Vec3& out);
    [[nodiscard]] static int BurstDrops(float closing);
    // When the last water of an emission that met another jet lands, and
    // where its middle lands (metres from the nozzle).
    struct MeetFall {
        float landS = 0.0f;
        EmitterPhysics::Vec3 at;
    };
    [[nodiscard]] static MeetFall MeetFallFor(const JetMeet* meet, float k);
    // How fast the sheet two meeting jets make spreads, per m/s they met at.
    static constexpr float kMeetSheet = 0.25f;
    // A merged drop's velocity: the merged water's, plus a push across the
    // line the jets met along (r1: which way round, r2: how hard).
    [[nodiscard]] static EmitterPhysics::Vec3 MeetKick(const JetMeet& m, float r1, float r2);

    // Ring With Center: the middle nozzle's full height (m); 0 follows Max
    // Height.
    [[nodiscard]] float GetCenterMaxHeight() const { return _centerMaxHeightM; }
    void SetCenterMaxHeight(float m);
    [[nodiscard]] float GetHeadMaxHeight(int head) const override;
    [[nodiscard]] float GetBoxHeight() const override;

    [[nodiscard]] std::string GetHeadLabel() const override { return "Nozzle"; }
    void FillSfxHeadInfo(SfxHeadInfo& info) const override {
        info.hasValve = _hasValve;
        info.valve.minCycleMs = _minValveCycleMs;
        info.minRestartMs = _hasValve ? 0 : _minPumpRestartS * 1000;
        info.leadMs = std::max(0, _pumpDelayMs) + (int)((float)std::max(0, _responseMs) * (1.0f - _instantRise));
    }
    [[nodiscard]] std::string GetTypeLabel() const override { return "Fountain"; }

    // Pumps, Valves, Lights and White, for every nozzle and again for each
    // part of the arrangement: Perimeter and Center (Ring With Center, a Grid
    // with inner nozzles), or Front, Back, Left and Right (Square). One pixel
    // is one nozzle.
    [[nodiscard]] std::vector<DefaultSubModel> GetDefaultSubModels() const override;
    std::list<std::string> CheckModelSettings() override;

protected:
    [[nodiscard]] std::vector<ChannelGroup> GetChannelGroups() const override;
    [[nodiscard]] HeadState ReadHeadState(int head, const ChannelSource& value) const override;
    [[nodiscard]] int64_t GetMaxParticleLifeMs() const override;
    void EmitParticles(const Emission& e, xlVertexColorAccumulator* tvac) const override;
    [[nodiscard]] EmitterPhysics::Vec3 TrajectoryAt(const EmitterPhysics::Vec3& velocity, float ageS) const override;
    [[nodiscard]] float LaunchSpeedFor(float heightM) const override;
    [[nodiscard]] float FlightTimeFor(float vy) const override;
    [[nodiscard]] int GetIgnitionDelayMs() const override { return _pumpDelayMs; }
    [[nodiscard]] EmitterSlew HistoryResponses() const override;
    void AfterHistoriesAdvanced(PreviewState& st, int64_t now, bool reset) override;
    void EmitHeadExtras(const PreviewState& st, const Emission& base, int64_t now, xlVertexColorAccumulator* tvac) const override;
    enum TimingRule { kValveCycle = 0, kPumpCycle = 1 };
    // In a submodel a pixel's brightness is a nozzle's height through the
    // Start Value and Max Value, as in Per Head.
    [[nodiscard]] std::vector<DmxChannelNode::Kind> GetSubModelChannelKinds() const override;
    [[nodiscard]] NodeBaseClass* CreateSubModelNode(size_t idx) const override;
    void PrepareSubModels() override;
    void FindTimingEvents(int head, const std::vector<HeadState>& states, int frameMs, std::vector<TimingEvent>& out) const override;
    [[nodiscard]] std::string TimingRuleMessage(int rule) const override;

private:
    // Named parts of the arrangement and their nozzles, in buffer order.
    struct Region {
        std::string name;
        std::vector<int> heads;
    };
    [[nodiscard]] std::vector<Region> GetRegions() const;

    // Channel value for each brightness, as of the last Setup.
    std::shared_ptr<const DmxChannelNode::HeightTable> _subModelHeights;
    int _minValveCycleMs = 250;
    int _minPumpRestartS = 10;
    bool _hasValve = false;
    ColorMode _colorMode = ColorMode::RGB;
    StreamStyle _streamStyle = StreamStyle::Spray;
    bool _splash = true;
    int _fallResponseMs = 0;
    float _instantRise = 0.0f;
    int _pumpDelayMs = 0;
    float _centerMaxHeightM = 0.0f;
};
