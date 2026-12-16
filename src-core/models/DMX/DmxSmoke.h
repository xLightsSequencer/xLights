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

// A row or ring of smoke (fog) machines. Each head has an output channel
// (8 or 16 bit): more output throws the smoke further and makes it thicker.
// The preview draws smoke that blows out of the nozzle and spreads into a
// drifting cloud, or for low fog settles into a layer along the ground.
class DmxSmoke : public DmxEmitter {
public:
    // Fog: drifts and slowly rises. Low Fog: chilled, so it sinks and spreads
    // along the ground.
    enum class SmokeStyle { Fog = 0, LowFog = 1 };

    DmxSmoke(const ModelManager& manager);
    virtual ~DmxSmoke();

    void Accept(BaseObjectVisitor& visitor) const override { return visitor.Visit(*this); }

    [[nodiscard]] SmokeStyle GetSmokeStyle() const { return _style; }
    void SetSmokeStyle(SmokeStyle s) { _style = s == SmokeStyle::LowFog ? SmokeStyle::LowFog : SmokeStyle::Fog; }

    [[nodiscard]] int GetOutputChannel(int head) const { return GroupChannel(head, 0, 0); }
    [[nodiscard]] int GetOutputFineChannel(int head) const { return GroupChannel(head, 0, 1); }

    [[nodiscard]] std::string GetHeadLabel() const override { return "Machine"; }
    void FillSfxHeadInfo(SfxHeadInfo& info) const override { info.output.maxOnMs = (int)(_maxRunS * 1000.0f); }
    [[nodiscard]] std::string GetTypeLabel() const override { return "Smoke machine"; }
    [[nodiscard]] bool IsBallistic() const override { return false; }

    // Check Sequence limit: the longest a machine may run without a break
    // (s). 0 turns the check off.
    [[nodiscard]] float GetMaxRunS() const { return _maxRunS; }
    void SetMaxRunS(float s);

    // Spacing of the puffs a machine releases (ms).
    static constexpr int kPuffIntervalMs = 80;
    // How long a puff of smoke lasts (s).
    static float PuffLife(SmokeStyle style);
    // The puff a machine with a `throwM` reach at full output, aimed along
    // `dir` and running at `output` (0..1), released `ageS` ago; the next
    // older puff left `intervalS` before it. r1 and r2 in [0, 1) vary its
    // drift. Its density is 0 once it has gone.
    static VaporPuff PuffAt(SmokeStyle style, const EmitterPhysics::Vec3& dir, float throwM, float output, float ageS, float intervalS,
                            float r1, float r2);

protected:
    [[nodiscard]] std::vector<ChannelGroup> GetChannelGroups() const override;
    [[nodiscard]] HeadState ReadHeadState(int head, const ChannelSource& value) const override;
    [[nodiscard]] int64_t GetMaxParticleLifeMs() const override;
    void EmitParticles(const Emission& e, xlVertexColorAccumulator* tvac) const override;
    [[nodiscard]] float GetPointScale() const override { return 3.0f; }
    [[nodiscard]] std::vector<xlProceduralKind> GetProceduralKinds() const override { return { xlProceduralKind::Vapor }; }
    void BuildProceduralQuads(const std::vector<HeadNow>& heads, int64_t nowMs, std::vector<ProceduralQuads>& out) const override;
    [[nodiscard]] xlColor GetGuideColor() const override { return xlColor(200, 200, 210, 90); }
    enum TimingRule { kLongRun = 0 };
    void FindTimingEvents(int head, const std::vector<HeadState>& states, int frameMs, std::vector<TimingEvent>& out) const override;
    [[nodiscard]] std::string TimingRuleMessage(int rule) const override;

private:
    SmokeStyle _style = SmokeStyle::Fog;
    float _maxRunS = 30.0f;
};
