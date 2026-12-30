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

#include "DmxModel.h"
#include "EmitterPhysics.h"
#include "../../graphics/xlGraphicsContext.h"

#include <algorithm>
#include <array>
#include <functional>
#include <list>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <vector>

class xlVertexColorAccumulator;

// Base for DMX props that throw something into the air from a line or ring of
// identical heads: water jets, cold spark machines, and later flame, CO2 or
// confetti units. Each head repeats the same block of channels. The base owns
// the head layout, the channel map, node names and the per-preview command
// history; a subclass says which channels a head has, how to read them, and
// how to draw what one emission throws.
class DmxEmitter : public DmxModel {
public:
    enum class ChannelLayout { PerHead = 0, Grouped = 1 };
    // RingCenter: a ring with one more head in the middle (the last one).
    // Square: round the edge of a square, starting at the middle of the
    // front edge. Grid: rows from front to back, left to right, with a short
    // last row centred.
    enum class Arrangement { Line = 0, Ring = 1, RingCenter = 2, Square = 3, Grid = 4 };
    static constexpr int kArrangementCount = 5;
    // What a channel does, which decides how a pixel colour drives it in the
    // "Per Head" buffer style.
    // Trigger: an on/off output channel (e.g. a flame unit's fire channel);
    // in Per Head any lit pixel turns it fully on. Fan: a snow or bubble
    // machine's fan speed, driven by the model's Fan Mode in Per Head.
    enum class ChannelRole { Height, HeightFine, Gate, Red, Green, Blue, White, Pan, Tilt, Trigger, Fan, Haze };
    // How each head's fixed pan is chosen: all the same way, away from or
    // toward the middle of the line/ring, or alternating (crossing jets).
    enum class AimPattern { Same = 0, Outward = 1, Inward = 2, Alternate = 3 };
    // How a machine that fires (flame, cold spark) drives its arm / safety
    // channel. Held: on for the whole sequence, written into every rendered
    // frame (machines that lose pressure or heat when it drops between
    // shots). FollowsFire: on while a pixel effect fires the head (needs
    // Allow pixel effects to fire). DmxOnly: only the DMX effect sets it.
    enum class ArmMode { Held = 0, FollowsFire = 1, DmxOnly = 2 };
    // Where the arm / safety channel is: one per head, or one channel for the
    // whole model before or after the heads' channels (units with several
    // fire outputs and a single safety channel).
    // AtAddress: one channel shared by every head, at its own address
    // (anywhere on any controller) rather than among the model's channels.
    enum class ArmLayout { PerHead = 0, SharedFirst = 1, SharedLast = 2, AtAddress = 3 };
    // How pixel effects (Per Head and groups) drive a fan channel. Held: at
    // Fan Level in every frame of every sequence. FollowsOutput: at Fan Level
    // while the head's output is on. DmxOnly: only the DMX effect sets it.
    enum class FanMode { Held = 0, FollowsOutput = 1, DmxOnly = 2 };

    // Buffer style where each buffer pixel is one head: its brightness is the
    // height, its colour the lights, and any lit pixel opens the valve / arms
    // the machine. Lets ordinary pixel effects choreograph the heads.
    static const std::string PER_HEAD_BUFFER_STYLE;

    static constexpr int kMaxHeads = 128;

    DmxEmitter(const ModelManager& manager, int defaultHeads, float defaultMaxHeight,
               int defaultResponseMs, float defaultSprayAngle);
    virtual ~DmxEmitter();

    [[nodiscard]] int GetNumHeads() const { return _numHeads; }
    [[nodiscard]] bool IsHeight16Bit() const { return _height16Bit; }
    [[nodiscard]] ChannelLayout GetChannelLayout() const { return _channelLayout; }
    [[nodiscard]] Arrangement GetArrangement() const { return _arrangement; }
    [[nodiscard]] float GetMaxHeight() const { return _maxHeightM; }
    [[nodiscard]] float GetHeightGamma() const { return _heightGamma; }
    // Calibration of the height (output) channel, as 8 bit DMX values (a 16
    // bit channel scales them): the value where water (output) first appears,
    // and the value that gives Max Height. Lets pumps that differ reach the
    // same heights. The DMX effect still writes raw values.
    [[nodiscard]] int GetHeightStart() const { return _heightStart; }
    [[nodiscard]] int GetHeightMax() const { return _heightMax; }
    [[nodiscard]] int GetResponseMs() const { return _responseMs; }
    [[nodiscard]] float GetSprayAngle() const { return _sprayAngle; }
    [[nodiscard]] float GetFixedTilt() const { return _fixedTilt; }
    [[nodiscard]] float GetFixedPan() const { return _fixedPan; }
    [[nodiscard]] AimPattern GetAimPattern() const { return _aimPattern; }
    [[nodiscard]] bool HasPanChannel() const { return _hasPan; }
    [[nodiscard]] bool HasTiltChannel() const { return _hasTilt; }
    [[nodiscard]] float GetPanRange() const { return _panRange; }
    [[nodiscard]] float GetTiltRange() const { return _tiltRange; }
    [[nodiscard]] int GetMotionResponseMs() const { return _motionResponseMs; }

    // Setters that change the channel map also refresh the channel count and
    // regenerate the default node names on the next InitModel.
    void SetNumHeads(int n);
    void SetHeight16Bit(bool b);
    void SetChannelLayout(ChannelLayout l);
    void SetArrangement(Arrangement a);
    // Rings and squares number clockwise seen from above, lines and grids
    // left to right; reversed numbers the other way.
    [[nodiscard]] bool GetReverseNumbering() const { return _reverseNumbering; }
    void SetReverseNumbering(bool b) { _reverseNumbering = b; }
    // Draw the basin the heads stand in.
    [[nodiscard]] bool GetDrawPool() const { return _drawPool; }
    void SetDrawPool(bool b) { _drawPool = b; }
    // The middle head of a Ring With Center arrangement.
    [[nodiscard]] bool IsCenterHead(int head) const;
    void SetMaxHeight(float m);
    void SetHeightGamma(float g);
    void SetHeightStart(int v);
    void SetHeightMax(int v);
    // The raw channel value (0..255, or 0..65535 for 16 bit) a pixel of
    // brightness 0..255 writes through the calibration.
    [[nodiscard]] int HeightValueForLevel(int level, bool sixteenBit) const;
    void SetResponseMs(int ms);
    void SetSprayAngle(float deg);
    void SetFixedTilt(float deg);
    void SetFixedPan(float deg);
    void SetAimPattern(AimPattern p);
    void SetHasPanChannel(bool b);
    void SetHasTiltChannel(bool b);
    void SetPanRange(float deg);
    void SetTiltRange(float deg);
    void SetMotionResponseMs(int ms);
    // Loading a saved model must keep its saved node names.
    void SetUpdateNodeNames(bool b) { _updateNodeNames = b; }

    // Flame, cold spark and CO2 machines: pixel effects (Per Head and model
    // groups) only fire them when Allow pixel effects to fire is on; the DMX
    // effect always can.
    [[nodiscard]] virtual bool IsFireMachine() const { return false; }
    // The machine has an arm / safety channel (the Gate role).
    [[nodiscard]] virtual bool HasArmChannel() const { return false; }
    [[nodiscard]] bool GetAllowPixelFire() const { return _allowPixelFire; }
    void SetAllowPixelFire(bool b) { _allowPixelFire = b; }
    [[nodiscard]] ArmMode GetArmMode() const { return _armMode; }
    void SetArmMode(ArmMode m);
    [[nodiscard]] ArmLayout GetArmLayout() const { return _armLayout; }
    void SetArmLayout(ArmLayout l);
    // The arm channel is shared by every head.
    [[nodiscard]] bool IsArmShared() const { return HasArmChannel() && _armLayout != ArmLayout::PerHead; }
    // Each head has its own arm channel.
    [[nodiscard]] bool IsArmPerHead() const { return HasArmChannel() && _armLayout == ArmLayout::PerHead; }
    // 0-based channel of the shared arm channel within the model; -1 when
    // per head, at its own address, or none.
    [[nodiscard]] int GetSharedArmChannel() const;
    // The shared arm channel is at its own address.
    [[nodiscard]] bool IsArmAtAddress() const { return HasArmChannel() && _armLayout == ArmLayout::AtAddress; }
    // Its address, in start channel form ("1201", "#2:17", ">Controller:5",
    // "@Model:1"), and the 0-based absolute channel that comes to (-1 when
    // it doesn't resolve).
    [[nodiscard]] const std::string& GetArmAddress() const { return _armAddress; }
    void SetArmAddress(const std::string& a) { _armAddress = a; }
    [[nodiscard]] int GetArmAddressChannel() const;
    // The arm is held on for the whole sequence. A shared arm channel can't
    // follow one head's fire, so Follows fire holds it too.
    [[nodiscard]] bool IsArmHeld() const;
    // "Safety", "Arm": names the shared channel.
    [[nodiscard]] virtual std::string GetArmLabel() const { return "Arm"; }
    // Channels written with a fixed value into every rendered frame (0-based
    // absolute channel, value): the held arm and fan channels.
    void GetHeldChannels(std::vector<std::pair<uint32_t, uint8_t>>& out) const override;
    void GetPixelBlockedChannels(std::vector<uint32_t>& out) const override;

    // Snow and bubble machines can have a fan channel per head.
    [[nodiscard]] virtual bool SupportsFan() const { return false; }
    [[nodiscard]] bool HasFanChannel() const { return SupportsFan() && _hasFan; }
    [[nodiscard]] bool GetHasFanSetting() const { return _hasFan; }
    void SetHasFanChannel(bool b);
    [[nodiscard]] FanMode GetFanMode() const { return _fanMode; }
    void SetFanMode(FanMode m);
    // The value pixel effects write to the fan (Held, Follows Output).
    [[nodiscard]] int GetFanLevel() const { return _fanLevel; }
    void SetFanLevel(int v) { _fanLevel = std::clamp(v, 0, 255); }
    // Check Sequence warns when the output runs with the fan below this.
    [[nodiscard]] int GetFanMin() const { return _fanMin; }
    void SetFanMin(int v) { _fanMin = std::clamp(v, 0, 255); }
    // Snow and bubbles fall below the machine: how far down the ground is (m).
    [[nodiscard]] virtual bool UsesDropHeight() const { return false; }
    [[nodiscard]] float GetDropHeight() const { return _dropM; }
    void SetDropHeight(float m) { _dropM = std::clamp(m, 0.0f, 100.0f); }

    // "Nozzle", "Head", ...: used in channel names.
    [[nodiscard]] virtual std::string GetHeadLabel() const = 0;
    // "Fountain", "Cold spark", ...: used in check-sequence messages.
    [[nodiscard]] virtual std::string GetTypeLabel() const = 0;

    [[nodiscard]] int GetChannelsPerHead() const;
    [[nodiscard]] int ComputeChannelCount() const { return _numHeads * GetChannelsPerHead() + (IsArmShared() && !IsArmAtAddress() ? 1 : 0); }

    // Heads in a full row of the Grid arrangement.
    [[nodiscard]] int GetGridColumns() const;
    // Head base position in the model's unit box (x, z), base at y = -0.5.
    void GetHeadPosition(int head, float& x, float& z) const;
    // The same in metres from the model's centre, as the preview draws the
    // water (the box's proportions kept physical).
    [[nodiscard]] EmitterPhysics::Vec3 GetHeadPositionMetres(int head) const;
    // Full-output height of one head (m), and the height the model's box
    // stands for (the tallest head).
    [[nodiscard]] virtual float GetHeadMaxHeight(int head) const { return _maxHeightM; }
    [[nodiscard]] virtual float GetBoxHeight() const { return _maxHeightM; }
    // The head's fixed pan (degrees) from the aim pattern, before Fixed Pan.
    [[nodiscard]] float GetHeadPatternPan(int head) const;
    // Launch direction of `head` with its pan and tilt channels at pan01 and
    // tilt01 (0..1; 0.5 is the middle of the range, i.e. the fixed aim).
    [[nodiscard]] EmitterPhysics::Vec3 GetAimDirection(int head, float pan01, float tilt01) const;
    // 0-based channel with `role` on `head`, -1 when the head has none.
    [[nodiscard]] int GetRoleChannel(int head, ChannelRole role) const;
    // Linear air drag on the particles (1/s); 0 for none.
    [[nodiscard]] virtual float GetDrag() const { return 0.0f; }
    // The path a particle launched at `velocity` follows (m from the head),
    // the vertical launch speed that reaches heightM, and the time a particle
    // launched upward at vy takes to come back to the head's height. Linear
    // drag (GetDrag) unless an emitter flies differently (water).
    [[nodiscard]] virtual EmitterPhysics::Vec3 TrajectoryAt(const EmitterPhysics::Vec3& velocity, float ageS) const;
    [[nodiscard]] virtual float LaunchSpeedFor(float heightM) const;
    [[nodiscard]] virtual float FlightTimeFor(float vy) const;
    // False for emitters whose particles do not fly ballistically (flames).
    [[nodiscard]] virtual bool IsBallistic() const { return true; }
    // Value a lit pixel writes to the valve / arm / safety channel in the
    // Per Head style; must be one the head treats as "on".
    [[nodiscard]] virtual uint8_t GetGateOnValue() const { return 255; }

    [[nodiscard]] std::vector<std::string> GenerateNodeNames() const override;
    virtual std::list<std::string> CheckModelSettings() override;

    // Head and role of each channel, indexed by 0-based channel.
    struct ChannelInfo {
        int head = -1;
        ChannelRole role = ChannelRole::Height;
    };
    [[nodiscard]] std::vector<ChannelInfo> GetChannelInfo() const;
    // Height of a nozzle in its model's unit box (the box runs -0.5..0.5).
    static constexpr float kNozzleY = -0.47f;

    [[nodiscard]] const std::vector<std::string>& GetBufferStyles() const override;
    [[nodiscard]] bool IsDmxBufferStyle(const std::string& style) const override;
    void GetBufferSize(const std::string& type, const std::string& camera, const std::string& transform,
                       int& BufferWi, int& BufferHi, int stagger) const override;
    void InitRenderBufferNodes(const std::string& type, const std::string& camera, const std::string& transform,
                               std::vector<NodeBaseClassPtr>& newNodes, int& BufferWi, int& BufferHi, int stagger, bool deep = false) const override;
    // In a model group (and in a group's Per Model buffers) the heads are
    // always pixels, as in "Per Head": one slot per head, placed at the head
    // for the Per Preview styles.
    void InitGroupMemberNodes(const std::string& type, const std::string& camera, const std::string& transform,
                              std::vector<NodeBaseClassPtr>& newNodes, int& BufferWi, int& BufferHi, int stagger) const override;
    [[nodiscard]] int GetGroupHeadCount() const override { return _numHeads; }

    [[nodiscard]] int GetSfxHeadCount() const override { return _numHeads; }
    [[nodiscard]] SfxHeadInfo GetSfxHeadInfo(int head) const override;
    void WriteSfxHead(int head, const SfxHeadCommand& cmd, const SfxChannelSetter& set) const override;
    [[nodiscard]] float GetSfxLevelForReach(int head, float metres, int& flightMs) const override;
    // The raw height channel value (0..255, or 0..65535 for 16 bit) for a
    // command of 0..1, through the calibration.
    [[nodiscard]] int HeightValueForCommand(float command, bool sixteenBit) const;

    virtual void DisplayModelOnWindow(IModelPreview* preview, xlGraphicsContext* ctx,
                                      xlGraphicsProgram* solidProgram, xlGraphicsProgram* transparentProgram, bool is_3d = false,
                                      const xlColor* color = nullptr, bool allowSelected = false, bool wiring = false,
                                      bool highlightFirst = false, int highlightpixel = 0,
                                      float* boundingBox = nullptr) override;
    virtual void DisplayEffectOnWindow(IModelPreview* preview, double pointSize) override;
    [[nodiscard]] int64_t GetPreviewMemoryMs() const override;
    void AdvancePreviewState(IModelPreview* preview) override;

    // Reads 0-based channel `ch` of this model (0..255).
    using ChannelSource = std::function<int(int ch)>;
    // Command from a height channel pair (fine is -1 for 8 bit), through the
    // calibration. `running` (optional) is set when the raw value is above 0.
    [[nodiscard]] float ReadHeightCommand(int coarse, int fine, const ChannelSource& ch, bool* running = nullptr) const;
    // A rendered run of this model's output that the hardware can't do or
    // shouldn't be asked to (valve chatter, firing before warm-up, ...),
    // for Check Sequence. `channel(frame, ch)` reads 0-based channel `ch`
    // at `frame`; frames are `frameMs` apart.
    struct TimingIssue {
        std::string message;
        int timeMs = 0; // first time it happens
    };
    [[nodiscard]] std::vector<TimingIssue> CheckOutputTiming(int numFrames, int frameMs,
                                                             const std::function<int(int frame, int ch)>& channel) const;

    // One soft, roughly ellipsoidal puff of smoke or vapour, in metres from
    // its head. `axis` is a unit vector; `rAxis` is the radius along it,
    // `rSide` the radius across it (level where possible) and `rUp` the
    // radius along the third axis.
    struct VaporPuff {
        EmitterPhysics::Vec3 center;
        EmitterPhysics::Vec3 axis{ 0.0f, 1.0f, 0.0f };
        float rAxis = 0.1f;
        float rSide = 0.1f;
        float rUp = 0.1f;
        float density = 0.0f; // 0..1
        // Cut off where it would reach back past the nozzle (the origin),
        // for a jet that leaves the nozzle as a solid stream.
        bool clipAtNozzle = false;
    };
    // The two unit axes square to `axis` that a puff's other radii lie
    // along: `side` level where possible, `up` = axis x side.
    static void VaporPuffFrame(const EmitterPhysics::Vec3& axis, EmitterPhysics::Vec3& side, EmitterPhysics::Vec3& up);

protected:
    [[nodiscard]] std::vector<DmxChannelNode::Kind> GetSubModelChannelKinds() const override;
    // A submodel where pixel n is heads[n] and drives its channels with `roles`
    // together; no lines when the heads have none of them.
    [[nodiscard]] DefaultSubModel HeadSubModel(const std::string& name, const std::vector<ChannelRole>& roles, const std::vector<int>& heads) const;
    // The render nodes for every channel: pixel kinds (gates, centred aim)
    // when `perHead`, raw levels otherwise. bufX is the head (perHead) or the
    // channel.
    void AppendChannelNodes(std::vector<NodeBaseClassPtr>& newNodes, bool perHead) const;

    // One function of a head (height, valve, lights, ...) and the names of its
    // channels. A name starting with '-' (a fine channel) keeps the '-' in
    // front of the head prefix.
    struct ChannelGroup {
        std::vector<std::string> names;
        std::vector<ChannelRole> roles; // one per name
    };
    // The groups every head has, in channel order. In the grouped layout all
    // heads' first group comes first, then all heads' second group, and so on.
    [[nodiscard]] virtual std::vector<ChannelGroup> GetChannelGroups() const = 0;
    // 0-based channel of sub-channel `sub` of group `group` on `head`; -1 when absent.
    [[nodiscard]] int GroupChannel(int head, int group, int sub = 0) const;
    // Adds the optional Pan and Tilt groups; subclasses call it where those
    // channels sit in their head's block.
    void AppendMotionGroups(std::vector<ChannelGroup>& groups) const;

    // The head's state for the current frame, read from its channels.
    struct HeadState {
        float target = 0.0f; // [0,1] height command
        // The height channel is above 0: a pump idling below its start
        // value is running though it gives no height.
        bool running = false;
        bool enabled = true;
        xlColor color = xlWHITE;
        float fan = 1.0f;  // [0,1] fan speed
        int fanRaw = -1;   // the fan channel's value; -1 without one
        float aux = 0.0f;  // [0,1] a second output (a bubble machine's haze)
    };
    [[nodiscard]] virtual HeadState ReadHeadState(int head, const ChannelSource& ch) const = 0;
    // From the model's current channel values.
    [[nodiscard]] HeadState ReadCurrentHeadState(int head) const;
    // Head `head`'s arm / safety channel value; an arm at its own address is
    // held by xLights, so it reads as on.
    [[nodiscard]] int ArmValue(int head, const ChannelSource& value) const;

    // One rule broken by one head at one time, found by FindTimingEvents.
    struct TimingEvent {
        int rule = 0; // subclass-defined
        int head = 0;
        int timeMs = 0;
    };
    // Rule breaks in one head's states, one per frame, `frameMs` apart.
    virtual void FindTimingEvents(int head, const std::vector<HeadState>& states, int frameMs, std::vector<TimingEvent>& out) const {}
    // Rule breaks that need every head at once; `states[head][frame]`.
    // Reported against head 0.
    virtual void FindModelTimingEvents(const std::vector<std::vector<HeadState>>& states, int frameMs, std::vector<TimingEvent>& out) const {}
    // How long after its output channel comes on a head really starts
    // emitting (ms); the preview draws it that late.
    [[nodiscard]] virtual int GetIgnitionDelayMs() const { return 0; }
    // In "Per Head", a lit pixel turns the second output (haze) fully on;
    // otherwise only the DMX effect drives it.
    [[nodiscard]] virtual bool AuxFollowsPixels() const { return false; }
    // Rule `rule` at each start of a run of `states` that is longer than
    // `maxRunMs` (0 = no limit).
    static void FindLongRuns(int head, const std::vector<HeadState>& states, int frameMs, int maxRunMs, int rule, std::vector<TimingEvent>& out);
    // Rule `rule` where the output starts, or the fan drops, with the fan
    // below Fan Min; once per run.
    void FindLowFan(int head, const std::vector<HeadState>& states, int frameMs, int rule, std::vector<TimingEvent>& out) const;
    // The fan group, when the model has a fan channel.
    void AppendFanGroup(std::vector<ChannelGroup>& groups) const;
    // Reads the fan channel of `head` into `hs`.
    void ReadFan(int head, const ChannelSource& value, HeadState& hs) const;
    // The output channel is only on or off (a valve, an on/off fire channel).
    [[nodiscard]] virtual bool IsOnOffOutput() const { return false; }
    // The value that turns an on/off output on.
    [[nodiscard]] virtual uint8_t GetOutputOnValue() const { return 255; }
    // The model's limits for the SFX effect; `info` has the common fields.
    virtual void FillSfxHeadInfo(SfxHeadInfo& info) const {}
    // What breaking `rule` means, for the check message.
    [[nodiscard]] virtual std::string TimingRuleMessage(int rule) const { return {}; }

    // How far back emissions can still be in the air at full height (ms).
    [[nodiscard]] virtual int64_t GetMaxParticleLifeMs() const = 0;

    // One emission instant of one head that is still worth drawing.
    // Fountains: where an emission's water met another jet's, and what the
    // merged water does from there.
    struct JetMeet {
        float tS = 0.0f;           // seconds after leaving the nozzle
        EmitterPhysics::Vec3 at;   // metres from this head's nozzle
        EmitterPhysics::Vec3 vel;  // the merged water's velocity
        float closing = 0.0f;      // how hard they met, m/s
        EmitterPhysics::Vec3 axis{ 1.0f, 0.0f, 0.0f }; // the line they met along (unit)
    };
    struct Emission {
        int head = 0;
        int64_t index = 0;  // emission number, for the particle hash
        float x = 0.0f;     // head position in the unit box
        float z = 0.0f;
        float ageS = 0.0f;  // seconds since emission
        float command = 0.0f;
        xlColor color;
        float aspectX = 1.0f; // horizontal metres -> unit box, per axis, relative to height
        float aspectZ = 1.0f;
        int particles = 1;  // particles to draw for this emission
        float fan = 1.0f;   // fan speed it left with, 0..1
        EmitterPhysics::Vec3 dir{ 0.0f, 1.0f, 0.0f }; // launch direction
        const JetMeet* meet = nullptr; // where its water met another jet's
    };
    // Adds the particles of one emission to `tvac` as points.
    virtual void EmitParticles(const Emission& e, xlVertexColorAccumulator* tvac) const = 0;
    // Where a particle launched at v0 m/s, `theta` off the emission's axis at
    // `phi` around it, is now, in the unit box. False once it is below the
    // launch height (landed).
    bool ParticlePosition(const Emission& e, float v0, float theta, float phi, float& x, float& y, float& z) const;
    // A point `m` metres from the emission's head, in the unit box.
    void ToUnitBox(const Emission& e, const EmitterPhysics::Vec3& m, float& x, float& y, float& z) const;
    // Emitters whose look is better drawn by procedural programs (flames)
    // list them here; the particle points are then only the fallback for
    // contexts that lack any of them.
    [[nodiscard]] virtual std::vector<xlProceduralKind> GetProceduralKinds() const { return {}; }
    struct HeadNow {
        Emission at;                 // head position and box aspect (age/command unused)
        const EmitterHistory* history = nullptr;
        EmitterSlew responses{};
        // The camera's right, up and toward-the-viewer directions in the
        // head's metre space; the flat front view unless drawn in 3D.
        EmitterPhysics::Vec3 viewRight{ 1.0f, 0.0f, 0.0f };
        EmitterPhysics::Vec3 viewUp{ 0.0f, 1.0f, 0.0f };
        EmitterPhysics::Vec3 viewFwd{ 0.0f, 0.0f, 1.0f };
    };
    // One procedurally shaded quad set: vertices as x,y,z,u,v (unit box),
    // drawn as triangles with `params`.
    struct ProceduralQuads {
        xlProceduralKind kind = xlProceduralKind::Flame;
        std::vector<float> verts;
        xlProceduralParams params;
    };
    // Builds this frame's quads from the heads' histories at time `nowMs`.
    virtual void BuildProceduralQuads(const std::vector<HeadNow>& heads, int64_t nowMs, std::vector<ProceduralQuads>& out) const {}
    // Adds `puff` to a Vapor quad set as one quad facing the camera, sized to
    // the puff's outline from there. `seed` (0..999) varies its pattern.
    void AddVaporPuff(const HeadNow& hn, const VaporPuff& puff, int seed, std::vector<float>& verts) const;
    // Emitters drawn as camera-facing shapes in the transparent program
    // (bubbles) add their triangles here; heads as for BuildProceduralQuads.
    [[nodiscard]] virtual bool DrawsShapes() const { return false; }
    virtual void BuildShapes(const std::vector<HeadNow>& heads, int64_t nowMs, xlVertexColorAccumulator* tvac) const {}
    [[nodiscard]] virtual float GetPointScale() const { return 1.0f; }
    [[nodiscard]] virtual xlColor GetGuideColor() const { return xlColor(120, 170, 255, 80); }

    virtual void InitModel() override;
    void DrawModel(IModelPreview* preview, xlGraphicsProgram* sprogram, xlGraphicsProgram* tprogram, bool active, bool is3d = false);
    void ChannelMapChanged();

    // Upper bound on particles drawn per frame for the whole model.
    static constexpr int kParticleBudget = 40000;
    static constexpr int kMaxParticlesPerEmission = 8;
    // Spacing of emission instants in sequence time. A fixed grid (not the
    // frame times) keeps the pattern stable between redraws and frame rates.
    static constexpr int kEmitIntervalMs = 20;

    int _numHeads = 1;
    bool _height16Bit = false;
    ChannelLayout _channelLayout = ChannelLayout::PerHead;
    Arrangement _arrangement = Arrangement::Line;
    bool _reverseNumbering = false;
    bool _drawPool = false;
    float _maxHeightM = 3.0f;
    float _heightGamma = 1.0f;
    int _heightStart = 0;
    int _heightMax = 255;
    int _responseMs = 1000;
    float _sprayAngle = 4.0f;
    float _fixedTilt = 0.0f;
    float _fixedPan = 0.0f;
    AimPattern _aimPattern = AimPattern::Same;
    bool _hasPan = false;
    bool _hasTilt = false;
    float _panRange = 180.0f;
    float _tiltRange = 60.0f;
    int _motionResponseMs = 1000;
    bool _allowPixelFire = false;
    ArmMode _armMode = ArmMode::Held;
    ArmLayout _armLayout = ArmLayout::PerHead;
    std::string _armAddress;
    bool _hasFan = false;
    FanMode _fanMode = FanMode::FollowsOutput;
    int _fanLevel = 255;
    int _fanMin = 64;
    float _dropM = 3.0f;
    bool _updateNodeNames = false;

protected:
    // A burst of spray where falling water met a rising jet (fountains).
    struct HeadBurst {
        JetCollisions::Burst burst;
        xlColor color;
        EmitterPhysics::Vec3 dir{ 0.0f, 1.0f, 0.0f }; // the jet's aim when it burst
    };
    struct PreviewState {
        std::vector<EmitterHistory> heads;
        // Fountains: each jet's collision tracker, the bursts still in the
        // air, and the last emission index stepped into the trackers.
        std::vector<JetCollisions> collisions;
        std::vector<std::vector<HeadBurst>> bursts;
        int64_t collisionsTo = std::numeric_limits<int64_t>::min();
        // Fountains: water from two jets meeting. A head's emission whose
        // path crosses other jets waits in `pendingMeets` until its water
        // gets there, then is settled into `meets` (by emission index) if
        // the other jet was really firing; `crossings` caches the path
        // geometry for repeated commands.
        struct PendingMeet {
            int64_t index = 0;
            EmitterPhysics::Vec3 vel; // this emission's launch velocity
            std::vector<EmitterPhysics::MeetCandidate> candidates; // earliest first
        };
        std::vector<std::map<int64_t, JetMeet>> meets;
        std::vector<std::vector<PendingMeet>> pendingMeets;
        std::map<std::array<int32_t, 8>, std::optional<EmitterPhysics::JetMeeting>> crossings;
    };
    // Called after each frame is fed into the histories; `reset` when any
    // head's history was rebuilt (a seek).
    virtual void AfterHistoriesAdvanced(PreviewState& st, int64_t now, bool reset) {}
    // Draws anything a head adds beyond its emissions (fountain bursts);
    // `base` has the head's position and box aspect.
    virtual void EmitHeadExtras(const PreviewState& st, const Emission& base, int64_t now, xlVertexColorAccumulator* tvac) const {}
    // How each head's axes follow their targets in the preview.
    [[nodiscard]] virtual EmitterSlew HistoryResponses() const;

private:
    // Feeds the current channel values into `preview`'s head histories at
    // its current frame time.
    PreviewState& AdvanceHistories(IModelPreview* preview);
    std::map<std::string, PreviewState> _previewStates;
};
