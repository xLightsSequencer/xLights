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

// A row or ring of DMX flame projectors. Each head has a fire channel (on/off
// at 128, or a variable flame height) and an optional safety channel that has
// to sit inside a window of values before the unit will fire. The preview
// draws a rising, widening, flickering column of flame.
class DmxFlame : public DmxEmitter {
public:
    // On/Off: 128 and above fires a full-height flame (most projectors).
    // Variable: the value sets the flame height.
    enum class FireMode { OnOff = 0, Variable = 1 };

    DmxFlame(const ModelManager& manager);
    virtual ~DmxFlame();

    void Accept(BaseObjectVisitor& visitor) const override { return visitor.Visit(*this); }

    [[nodiscard]] FireMode GetFireMode() const { return _fireMode; }
    [[nodiscard]] bool HasSafety() const { return _hasSafety; }
    [[nodiscard]] int GetSafetyMin() const { return _safetyMin; }
    [[nodiscard]] int GetSafetyMax() const { return _safetyMax; }
    void SetFireMode(FireMode m);
    void SetHasSafety(bool b);
    // The safety channel enables the unit while its value is in [min, max].
    void SetSafetyMin(int v);
    void SetSafetyMax(int v);

    [[nodiscard]] int GetFireChannel(int head) const;
    [[nodiscard]] int GetSafetyChannel(int head) const { return GetRoleChannel(head, ChannelRole::Gate); }

    [[nodiscard]] std::string GetHeadLabel() const override { return "Head"; }
    [[nodiscard]] std::string GetTypeLabel() const override { return "Flame"; }
    [[nodiscard]] bool IsBallistic() const override { return false; }
    [[nodiscard]] uint8_t GetGateOnValue() const override { return (uint8_t)_safetyMax; }

    // How long a puff of flame lasts (s) for a flame `heightM` tall.
    static float PuffLife(float heightM);
    // After the fire stops, the flame burns off and rises for this long (s).
    static constexpr float kBurnOffS = 0.35f;
    // Speed (m/s) the burning-off flame lifts away from the nozzle.
    static constexpr float kBurnOffRise = 2.0f;
    // Colour and alpha of flame that has used `lifeFraction` (0..1) of its life.
    static xlColor FlameColor(float lifeFraction);

protected:
    [[nodiscard]] std::vector<ChannelGroup> GetChannelGroups() const override;
    [[nodiscard]] HeadState ReadHeadState(int head) const override;
    [[nodiscard]] int64_t GetMaxParticleLifeMs() const override;
    void EmitParticles(const Emission& e, xlVertexColorAccumulator* tvac) const override;
    [[nodiscard]] float GetPointScale() const override { return 2.5f; }
    [[nodiscard]] std::optional<xlProceduralKind> GetProceduralKind() const override { return xlProceduralKind::Flame; }
    void BuildProceduralQuads(const std::vector<HeadNow>& heads, int64_t nowMs, std::vector<ProceduralQuads>& out) const override;
    [[nodiscard]] xlColor GetGuideColor() const override { return xlColor(255, 120, 40, 90); }

private:
    FireMode _fireMode = FireMode::OnOff;
    bool _hasSafety = true;
    int _safetyMin = 128;
    int _safetyMax = 255;
};
