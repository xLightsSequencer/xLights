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

#include <array>

// A snow machine: a fluid pump (Output) and usually a fan that blows the foam
// out. The flakes are carried out on the air, then drift down, swaying.
class DmxSnow : public DmxEmitter {
public:
    DmxSnow(const ModelManager& manager);
    virtual ~DmxSnow();

    void Accept(BaseObjectVisitor& visitor) const override { return visitor.Visit(*this); }

    [[nodiscard]] int GetOutputChannel(int head) const { return GroupChannel(head, 0, 0); }
    [[nodiscard]] int GetOutputFineChannel(int head) const { return GroupChannel(head, 0, 1); }

    [[nodiscard]] std::string GetHeadLabel() const override { return "Machine"; }
    void FillSfxHeadInfo(SfxHeadInfo& info) const override { info.output.maxOnMs = (int)(_maxRunS * 1000.0f); }
    [[nodiscard]] std::string GetTypeLabel() const override { return "Snow machine"; }
    [[nodiscard]] bool IsBallistic() const override { return false; }
    [[nodiscard]] bool SupportsFan() const override { return true; }
    [[nodiscard]] bool UsesDropHeight() const override { return true; }

    [[nodiscard]] float GetMaxRunS() const { return _maxRunS; }
    void SetMaxRunS(float s);

    // Where a flake is `ageS` after leaving a machine aimed along `dir` that
    // throws `throwM` at full fan, in metres from the machine. `r` are the
    // flake's own random numbers in [0,1). False once it has fallen
    // `dropM` below the machine.
    static bool FlakeAt(const EmitterPhysics::Vec3& dir, float throwM, float sprayDeg, float dropM, float fan, float ageS,
                        const std::array<float, 5>& r, EmitterPhysics::Vec3& pos);
    // The longest a flake can be in the air (s).
    static float FlakeLife(float throwM, float dropM);

protected:
    [[nodiscard]] std::vector<ChannelGroup> GetChannelGroups() const override;
    [[nodiscard]] HeadState ReadHeadState(int head, const ChannelSource& value) const override;
    [[nodiscard]] int64_t GetMaxParticleLifeMs() const override;
    void EmitParticles(const Emission& e, xlVertexColorAccumulator* tvac) const override;
    [[nodiscard]] float GetPointScale() const override { return 1.3f; }
    [[nodiscard]] xlColor GetGuideColor() const override { return xlColor(220, 230, 255, 90); }

    enum TimingRule { kLowFan = 0, kLongRun = 1 };
    void FindTimingEvents(int head, const std::vector<HeadState>& states, int frameMs, std::vector<TimingEvent>& out) const override;
    [[nodiscard]] std::string TimingRuleMessage(int rule) const override;

private:
    float _maxRunS = 0.0f;
};
