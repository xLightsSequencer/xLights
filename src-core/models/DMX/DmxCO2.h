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

// A row or ring of CO2 jets. Each head has an on/off valve channel. The
// preview draws a white jet of vapour that shoots up, billows out at the top
// and is gone within a second or so of the valve closing.
class DmxCO2 : public DmxEmitter {
public:
    DmxCO2(const ModelManager& manager);
    virtual ~DmxCO2();

    void Accept(BaseObjectVisitor& visitor) const override { return visitor.Visit(*this); }

    [[nodiscard]] int GetValveChannel(int head) const { return GetRoleChannel(head, ChannelRole::Trigger); }

    [[nodiscard]] std::string GetHeadLabel() const override { return "Jet"; }
    [[nodiscard]] std::string GetTypeLabel() const override { return "CO2 jet"; }
    [[nodiscard]] bool IsBallistic() const override { return false; }

    // How long a puff of vapour from a jet `heightM` tall lasts (s).
    static float PuffLife(float heightM);
    // The puff a jet `heightM` tall aimed along `dir` released `ageS` ago;
    // the next older puff left `intervalS` before it. r1 and r2 in [0, 1)
    // vary its drift. Its density is 0 once it has gone.
    static VaporPuff PuffAt(const EmitterPhysics::Vec3& dir, float heightM, float sprayDeg, float ageS, float intervalS, float r1, float r2);

protected:
    [[nodiscard]] std::vector<ChannelGroup> GetChannelGroups() const override;
    [[nodiscard]] HeadState ReadHeadState(int head, const ChannelSource& value) const override;
    [[nodiscard]] int64_t GetMaxParticleLifeMs() const override;
    void EmitParticles(const Emission& e, xlVertexColorAccumulator* tvac) const override;
    [[nodiscard]] float GetPointScale() const override { return 3.0f; }
    [[nodiscard]] std::vector<xlProceduralKind> GetProceduralKinds() const override { return { xlProceduralKind::Vapor }; }
    void BuildProceduralQuads(const std::vector<HeadNow>& heads, int64_t nowMs, std::vector<ProceduralQuads>& out) const override;
    [[nodiscard]] xlColor GetGuideColor() const override { return xlColor(200, 225, 255, 90); }
};
