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

// A bubble machine: Output turns the wand wheel (and the fan on units with
// one motor), an optional Fan channel, and optional RGB lights that tint the
// bubbles. Bubbles are blown out, then sink slowly, wander, and pop.
class DmxBubble : public DmxEmitter {
public:
    enum class ColorMode { None = 0, RGB = 1 };

    DmxBubble(const ModelManager& manager);
    virtual ~DmxBubble();

    void Accept(BaseObjectVisitor& visitor) const override { return visitor.Visit(*this); }

    [[nodiscard]] ColorMode GetColorMode() const { return _colorMode; }
    void SetColorMode(ColorMode m);
    // Average bubble diameter (cm).
    [[nodiscard]] float GetBubbleSizeCm() const { return _sizeCm; }
    void SetBubbleSizeCm(float cm);
    [[nodiscard]] float GetMaxRunS() const { return _maxRunS; }
    void SetMaxRunS(float s);
    // A haze output per machine (bubble-haze machines fill the bubbles with
    // fog). In "Per Head" it follows the output only when HazeFromPixels.
    [[nodiscard]] bool HasHaze() const { return _hasHaze; }
    void SetHasHaze(bool b);
    [[nodiscard]] bool GetHazeFromPixels() const { return _hazeFromPixels; }
    void SetHazeFromPixels(bool b);
    // Check Sequence: the fog heater needs this long after the machine is
    // switched on; haze sooner than this into the sequence is warned about
    // (0 = not checked, for a machine left on all evening).
    [[nodiscard]] int GetHazeWarmUpS() const { return _hazeWarmUpS; }
    void SetHazeWarmUpS(int s);
    [[nodiscard]] int GetHazeChannel(int head) const { return GetRoleChannel(head, ChannelRole::Haze); }

    [[nodiscard]] int GetOutputChannel(int head) const { return GroupChannel(head, 0, 0); }
    [[nodiscard]] int GetOutputFineChannel(int head) const { return GroupChannel(head, 0, 1); }

    [[nodiscard]] std::string GetHeadLabel() const override { return "Machine"; }
    void FillSfxHeadInfo(SfxHeadInfo& info) const override { info.output.maxOnMs = (int)(_maxRunS * 1000.0f); }
    [[nodiscard]] std::string GetTypeLabel() const override { return "Bubble machine"; }
    // Lights only: a submodel of the output would run it without its fan.
    [[nodiscard]] std::vector<DefaultSubModel> GetDefaultSubModels() const override;
    std::list<std::string> CheckModelSettings() override;
    [[nodiscard]] bool IsBallistic() const override { return false; }
    [[nodiscard]] bool SupportsFan() const override { return true; }
    [[nodiscard]] bool UsesDropHeight() const override { return true; }

    // One bubble `ageS` after it left a machine aimed along `dir`, in metres
    // from the machine. `pop` runs 0..1 over its last moment.
    struct Bubble {
        EmitterPhysics::Vec3 center;
        float radius = 0.0f;
        float pop = 0.0f;
        bool alive = false;
    };
    static constexpr float kMaxLifeS = 10.0f;
    static constexpr float kPopS = 0.08f;
    // How long the fog a hazy bubble lets out when it pops hangs about (s).
    static constexpr float kWispS = 0.8f;
    // `r` are the bubble's own random numbers in [0,1).
    static Bubble BubbleAt(const EmitterPhysics::Vec3& dir, float throwM, float sprayDeg, float dropM, float sizeCm,
                           float fan, float ageS, const std::array<float, 7>& r);
    // The corners of one bubble's rim and highlight as triangles (x, y, z
    // in metres, then alpha 0..1, then a rim position 0..1 for its sheen),
    // facing the camera along `viewRight` / `viewUp`.
    static void BubbleTriangles(const Bubble& b, const EmitterPhysics::Vec3& viewRight, const EmitterPhysics::Vec3& viewUp,
                                std::vector<std::array<float, 5>>& out);
    // The fog a hazy bubble lets out where it popped (at the end of its life,
    // not on the ground), spreading and fading over kWispS.
    struct Wisp {
        EmitterPhysics::Vec3 center;
        float radius = 0.0f;
        float fade = 0.0f; // 1 as it pops, 0 when gone
        bool alive = false;
    };
    static Wisp WispAt(const EmitterPhysics::Vec3& dir, float throwM, float sprayDeg, float dropM, float sizeCm,
                       float fan, float ageS, const std::array<float, 7>& r);
    // A soft disc facing the camera: `centreAlpha` in the middle, clear at
    // the edge. Vertices as BubbleTriangles, marked as fog (last value -2).
    static void FogDisc(const EmitterPhysics::Vec3& center, float radius, float centreAlpha, const EmitterPhysics::Vec3& viewRight,
                        const EmitterPhysics::Vec3& viewUp, std::vector<std::array<float, 5>>& out);

protected:
    [[nodiscard]] std::vector<ChannelGroup> GetChannelGroups() const override;
    [[nodiscard]] bool AuxFollowsPixels() const override { return _hasHaze && _hazeFromPixels; }
    [[nodiscard]] HeadState ReadHeadState(int head, const ChannelSource& value) const override;
    [[nodiscard]] int64_t GetMaxParticleLifeMs() const override;
    void EmitParticles(const Emission& e, xlVertexColorAccumulator* tvac) const override {}
    [[nodiscard]] bool DrawsShapes() const override { return true; }
    void BuildShapes(const std::vector<HeadNow>& heads, int64_t nowMs, xlVertexColorAccumulator* tvac) const override;
    [[nodiscard]] xlColor GetGuideColor() const override { return xlColor(200, 230, 255, 90); }

    enum TimingRule { kLowFan = 0, kLongRun = 1, kHazeWarmUp = 2 };
    void FindTimingEvents(int head, const std::vector<HeadState>& states, int frameMs, std::vector<TimingEvent>& out) const override;
    [[nodiscard]] std::string TimingRuleMessage(int rule) const override;

    // Spacing of the bubble slots in sequence time, and the most bubbles a
    // slot can hold.
    static constexpr int kSlotMs = 25;
    static constexpr int kMaxPerSlot = 4;
    // Upper bound on bubbles drawn for the whole model.
    static constexpr int kBubbleBudget = 1500;

private:
    ColorMode _colorMode = ColorMode::None;
    float _sizeCm = 4.0f;
    float _maxRunS = 0.0f;
    bool _hasHaze = false;
    bool _hazeFromPixels = false;
    int _hazeWarmUpS = 0;
};
