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

#include <algorithm>
#include <array>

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
    // Projector: a column of flame that dies away when the fire stops.
    // Poofer: each burst of fire rolls off as a fireball that floats up and
    // burns out, so quick poofs leave a train of rising fireballs.
    enum class FlameStyle { Projector = 0, Poofer = 1 };

    DmxFlame(const ModelManager& manager);
    virtual ~DmxFlame();

    void Accept(BaseObjectVisitor& visitor) const override { return visitor.Visit(*this); }

    [[nodiscard]] FireMode GetFireMode() const { return _fireMode; }
    [[nodiscard]] bool HasSafety() const { return _hasSafety; }
    [[nodiscard]] int GetSafetyMin() const { return _safetyMin; }
    [[nodiscard]] int GetSafetyMax() const { return _safetyMax; }
    void SetFireMode(FireMode m);
    [[nodiscard]] FlameStyle GetFlameStyle() const { return _style; }
    [[nodiscard]] float GetBurnOffS() const { return _burnOffS; }
    [[nodiscard]] float GetRiseSpeed() const { return _riseSpeed; }
    void SetFlameStyle(FlameStyle s) { _style = s == FlameStyle::Poofer ? FlameStyle::Poofer : FlameStyle::Projector; }
    // How long a released fireball burns (s), and how fast it starts rising (m/s).
    void SetBurnOffS(float s);
    void SetRiseSpeed(float mps);
    void SetHasSafety(bool b);
    // Check Sequence limits: the longest single burn (s) and the most of
    // any minute a head may burn (%). 0 turns a check off.
    [[nodiscard]] float GetMaxBurnS() const { return _maxBurnS; }
    [[nodiscard]] int GetMaxDutyPct() const { return _maxDutyPct; }
    void SetMaxBurnS(float s);
    void SetMaxDutyPct(int pct);
    // Longest burn (s) with every head firing at once; units with several
    // outputs often allow much less than one head alone. 0 turns it off.
    [[nodiscard]] float GetMaxBurnAllS() const { return _maxBurnAllS; }
    void SetMaxBurnAllS(float s);
    // Check Sequence warns when a model with no safety channel fires.
    [[nodiscard]] bool GetRequireSafety() const { return _requireSafety; }
    void SetRequireSafety(bool b) { _requireSafety = b; }
    static constexpr int kDutyWindowMs = 60000;
    // The safety channel enables the unit while its value is in [min, max].
    // Makers disagree on the window (and some treat 255 as an emergency
    // stop), so a lit head writes the on value, kept inside the window.
    void SetSafetyMin(int v);
    void SetSafetyMax(int v);
    [[nodiscard]] int GetSafetyOn() const { return _safetyOn; }
    void SetSafetyOn(int v);

    [[nodiscard]] int GetFireChannel(int head) const;
    [[nodiscard]] int GetSafetyChannel(int head) const { return GetRoleChannel(head, ChannelRole::Gate); }

    [[nodiscard]] std::string GetHeadLabel() const override { return "Head"; }
    [[nodiscard]] bool IsOnOffOutput() const override { return _fireMode == FireMode::OnOff; }
    void FillSfxHeadInfo(SfxHeadInfo& info) const override {
        info.output.maxOnMs = (int)(_maxBurnS * 1000.0f);
        info.allOnMaxMs = (int)(_maxBurnAllS * 1000.0f);
        // Rest long enough after a full burn to stay inside the duty limit.
        if (_maxDutyPct > 0 && _maxDutyPct < 100) {
            info.output.restMs = std::max(1, info.output.maxOnMs * (100 - _maxDutyPct) / _maxDutyPct);
            info.output.dutyWindowMs = kDutyWindowMs;
            info.output.dutyMaxOnMs = kDutyWindowMs / 100 * _maxDutyPct;
        } else {
            info.output.restMs = 1;
        }
    }
    [[nodiscard]] std::string GetTypeLabel() const override { return "Flame"; }
    [[nodiscard]] bool IsBallistic() const override { return false; }
    [[nodiscard]] bool IsFireMachine() const override { return true; }
    [[nodiscard]] bool HasArmChannel() const override { return _hasSafety; }
    [[nodiscard]] std::string GetArmLabel() const override { return "Safety"; }
    [[nodiscard]] uint8_t GetGateOnValue() const override { return (uint8_t)std::clamp(_safetyOn, _safetyMin, _safetyMax); }

    // How long a puff of flame lasts (s) for a flame `heightM` tall.
    static float PuffLife(float heightM);
    // Projector style: after the fire stops, the column burns off and lifts
    // away for this long (s) at this speed (m/s).
    static constexpr float kBurnOffS = 0.35f;
    static constexpr float kBurnOffRise = 2.0f;
    // Poofer style: once the fire stops, the column of burning fuel pulls
    // together into its fireball over this long (s).
    static constexpr float kPooferColumnFadeS = 0.12f;
    // Longest burst whose start is looked for (ms); longer ones count from here.
    static constexpr int64_t kMaxBurstMs = 1000;

    // One stretch of time a head was burning.
    struct Burst {
        double startMs = 0;
        double endMs = 0;      // when it stopped; the current time if still burning
        bool burning = false;  // still burning now
        float height01 = 0;    // fire command (flame height) during the burst
        EmitterAxes axes{};    // commands (height, pan, tilt) as it ended
    };
    // Bursts that ended within the last `windowMs` (or are still burning),
    // oldest first.
    static std::vector<Burst> FindBursts(const EmitterHistory& history, int64_t nowMs, int64_t windowMs);

    // A released fireball, in metres from the nozzle.
    struct Fireball {
        EmitterPhysics::Vec3 center;
        float radius = 0;
        float heat = 0; // 1 when released, falling to 0 as it burns out
    };
    // The fireball a finished burst became, `ageS` after it was released by a
    // nozzle aimed along `dir`; nothing once it has burned out.
    static std::optional<Fireball> FireballAt(const Burst& burst, const EmitterPhysics::Vec3& dir, float maxHeightM,
                                              float burnOffS, float riseSpeed, float ageS);
    // Colour and alpha of flame that has used `lifeFraction` (0..1) of its life.
    static xlColor FlameColor(float lifeFraction);
    // Quad width (m) for a column of flame `heightM` tall from a nozzle with
    // a `sprayDeg` cone: the shader's flame fills about two thirds of it at
    // its widest.
    static float ColumnWidth(float heightM, float sprayDeg);
    // Corners (base left, base right, tip right, tip left; metres) of a quad
    // from `base` along `axis` (unit), `len` long and `width` wide, turned
    // about its axis to face a camera looking along -`viewFwd`. Looking
    // straight down the axis, it lies across `viewRight`.
    static std::array<EmitterPhysics::Vec3, 4> FacingQuad(const EmitterPhysics::Vec3& base, const EmitterPhysics::Vec3& axis, float len, float width,
                                                          const EmitterPhysics::Vec3& viewFwd, const EmitterPhysics::Vec3& viewRight);
    // How far the hot gas lifts the tip of a flame fired level, as a
    // fraction of its length; aimed flames bend up toward their tips.
    static constexpr float kFlameCurl = 0.35f;
    // The centre line of a flame aimed along `dir` (unit), `len` long
    // (metres along the curve), from the nozzle: `segments` + 1 points, and
    // how far along it (0..1) each is. A flame aimed straight up is straight.
    static void FlamePath(const EmitterPhysics::Vec3& dir, float len, int segments, std::vector<EmitterPhysics::Vec3>& points,
                          std::vector<float>& along);

protected:
    [[nodiscard]] std::vector<ChannelGroup> GetChannelGroups() const override;
    [[nodiscard]] HeadState ReadHeadState(int head, const ChannelSource& value) const override;
    [[nodiscard]] int64_t GetMaxParticleLifeMs() const override;
    void EmitParticles(const Emission& e, xlVertexColorAccumulator* tvac) const override;
    [[nodiscard]] float GetPointScale() const override { return 2.5f; }
    [[nodiscard]] std::vector<xlProceduralKind> GetProceduralKinds() const override {
        return { xlProceduralKind::Flame, xlProceduralKind::Fireball };
    }
    void BuildProceduralQuads(const std::vector<HeadNow>& heads, int64_t nowMs, std::vector<ProceduralQuads>& out) const override;
    [[nodiscard]] xlColor GetGuideColor() const override { return xlColor(255, 120, 40, 90); }
    enum TimingRule { kNoSafety = 0, kLongBurn = 1, kDuty = 2, kNoSafetyChannel = 3, kLongBurnAll = 4 };
    void FindTimingEvents(int head, const std::vector<HeadState>& states, int frameMs, std::vector<TimingEvent>& out) const override;
    void FindModelTimingEvents(const std::vector<std::vector<HeadState>>& states, int frameMs, std::vector<TimingEvent>& out) const override;
    [[nodiscard]] std::string TimingRuleMessage(int rule) const override;

private:
    // A FacingQuad for `hn`'s camera, in metres from the head.
    void AddFacingQuad(const HeadNow& hn, const EmitterPhysics::Vec3& base, const EmitterPhysics::Vec3& axis, float len, float width,
                       xlProceduralKind kind, const xlProceduralParams& params, std::vector<ProceduralQuads>& out) const;
    // A flame column from `base` aimed along `dir`, bending up as FlamePath
    // does: a strip of camera-facing quads, v running along the curve.
    void AddFlameColumn(const HeadNow& hn, const EmitterPhysics::Vec3& base, const EmitterPhysics::Vec3& dir, float len, float width,
                        const xlProceduralParams& params, std::vector<ProceduralQuads>& out) const;

    FireMode _fireMode = FireMode::OnOff;
    FlameStyle _style = FlameStyle::Projector;
    float _burnOffS = 1.2f;
    float _riseSpeed = 3.0f;
    float _maxBurnS = 5.0f;
    int _maxDutyPct = 50;
    float _maxBurnAllS = 0.0f;
    bool _hasSafety = true;
    bool _requireSafety = true;
    int _safetyMin = 102;
    int _safetyMax = 204;
    int _safetyOn = 153;
};
