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

#include "DmxEmitter.h"

// A row or ring of cold spark machines. Each head has an output/height channel
// (8 or 16 bit) and an optional arm channel (the heat or safety channel most
// machines need before they fire). The preview draws sparks that slow in the
// air, drift down and burn out.
class DmxColdSpark : public DmxEmitter {
public:
    // Air drag on a spark (1/s). Terminal fall speed is g / k, about 6 m/s.
    static constexpr float kSparkDrag = 1.6f;

    DmxColdSpark(const ModelManager& manager);
    virtual ~DmxColdSpark();

    void Accept(BaseObjectVisitor& visitor) const override { return visitor.Visit(*this); }

    [[nodiscard]] bool HasArm() const { return _hasArm; }
    [[nodiscard]] int GetBurnTimeMs() const { return _burnTimeMs; }
    void SetHasArm(bool b);
    void SetBurnTimeMs(int ms);
    // How long the machine needs after its arm (heat) channel comes on
    // before it fires properly (s); Check Sequence warns about firing
    // sooner. 0 turns the check off.
    [[nodiscard]] int GetWarmUpS() const { return _warmUpS; }
    void SetWarmUpS(int s);
    // The arm channel enables the machine while its value is in [min, max];
    // a lit head writes the on value, kept inside the window. Makers
    // disagree on the window, and some treat 255 as an emergency stop.
    [[nodiscard]] int GetArmMin() const { return _armMin; }
    [[nodiscard]] int GetArmMax() const { return _armMax; }
    [[nodiscard]] int GetArmOn() const { return _armOn; }
    void SetArmMin(int v);
    void SetArmMax(int v);
    void SetArmOn(int v);
    [[nodiscard]] uint8_t GetGateOnValue() const override { return (uint8_t)std::clamp(_armOn, _armMin, _armMax); }

    [[nodiscard]] int GetHeightChannel(int head) const { return GroupChannel(head, 0, 0); }
    [[nodiscard]] int GetHeightFineChannel(int head) const { return GroupChannel(head, 0, 1); }
    [[nodiscard]] int GetArmChannel(int head) const { return GetRoleChannel(head, ChannelRole::Gate); }

    [[nodiscard]] std::string GetHeadLabel() const override { return "Head"; }
    [[nodiscard]] std::string GetTypeLabel() const override { return "Cold spark"; }
    [[nodiscard]] float GetDrag() const override { return kSparkDrag; }

    // Spark colour and alpha for a spark that has used `lifeFraction` (0..1) of its burn time.
    static xlColor SparkColor(float lifeFraction);

protected:
    [[nodiscard]] std::vector<ChannelGroup> GetChannelGroups() const override;
    [[nodiscard]] HeadState ReadHeadState(int head, const ChannelSource& value) const override;
    [[nodiscard]] int64_t GetMaxParticleLifeMs() const override;
    void EmitParticles(const Emission& e, xlVertexColorAccumulator* tvac) const override;
    [[nodiscard]] float GetPointScale() const override { return 0.8f; }
    [[nodiscard]] xlColor GetGuideColor() const override { return xlColor(255, 170, 60, 80); }
    enum TimingRule { kNotArmed = 0, kWarmUp = 1 };
    void FindTimingEvents(int head, const std::vector<HeadState>& states, int frameMs, std::vector<TimingEvent>& out) const override;
    [[nodiscard]] std::string TimingRuleMessage(int rule) const override;

private:
    bool _hasArm = true;
    int _burnTimeMs = 1500;
    int _warmUpS = 300;
    int _armMin = 240;
    int _armMax = 255;
    int _armOn = 250;
};
