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
    // Without a valve the pump does the switching; Check Sequence warns when
    // it restarts sooner than this after it last started (ms).
    // Without a valve: the shortest time a pump should stay off before it is
    // started again (s). 0 turns the check off.
    [[nodiscard]] int GetMinPumpRestartS() const { return _minPumpRestartS; }
    void SetMinPumpRestartS(int s);

    [[nodiscard]] std::string GetHeadLabel() const override { return "Nozzle"; }
    [[nodiscard]] std::string GetTypeLabel() const override { return "Fountain"; }

protected:
    [[nodiscard]] std::vector<ChannelGroup> GetChannelGroups() const override;
    [[nodiscard]] HeadState ReadHeadState(int head, const ChannelSource& value) const override;
    [[nodiscard]] int64_t GetMaxParticleLifeMs() const override;
    void EmitParticles(const Emission& e, xlVertexColorAccumulator* tvac) const override;
    enum TimingRule { kValveCycle = 0, kPumpCycle = 1 };
    void FindTimingEvents(int head, const std::vector<HeadState>& states, int frameMs, std::vector<TimingEvent>& out) const override;
    [[nodiscard]] std::string TimingRuleMessage(int rule) const override;

private:
    int _minValveCycleMs = 250;
    int _minPumpRestartS = 10;
    bool _hasValve = false;
    ColorMode _colorMode = ColorMode::RGB;
    StreamStyle _streamStyle = StreamStyle::Spray;
    bool _splash = true;
};
