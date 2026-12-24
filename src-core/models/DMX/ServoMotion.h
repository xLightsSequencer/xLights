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

#include <cstdint>
#include <functional>
#include <map>
#include <list>
#include <string>
#include <vector>

#include "../Node.h"
#include "DmxModel.h"

class IModelPreview;
class Servo;

// One step of a servo or cylinder moving toward `target` (a fraction of its
// range) for `dtMs`, at `riseRate` / `fallRate` full ranges per ms toward the
// max / min end (0 = instant).
float ServoStep(float position, float target, float riseRate, float fallRate, double dtMs);

// Where one servo or cylinder is in a preview. It can't jump to the commanded
// position, so it follows it at the servo's travel rates frame by frame.
class ServoTravel {
public:
    // A frame-time jump larger than this (or any jump backwards) is a seek,
    // and a seek puts the servo straight at its target.
    static constexpr int64_t kSeekThresholdMs = 500;

    float Advance(int64_t ms, float target, float riseRate, float fallRate);
    [[nodiscard]] float Position() const { return _position; }

private:
    bool _started = false;
    int64_t _ms = 0;
    float _position = 0.0f;
};

// Where each of a model's servos is in each preview, following its travel
// times frame by frame. `value(ch)` reads 1-based model channel `ch`.
class ServoPreviewMotion {
public:
    using ChannelValue = std::function<int(int ch)>;
    // Servo `index`'s position (as Servo::PositionForFraction) in the preview
    // called `preview` at `nowMs`, moving it on from its last frame there.
    float Advance(const std::string& preview, int64_t nowMs, int index, const Servo& servo, const ChannelValue& value);
    // Where it was last drawn in `preview`; where the channels put it when
    // it hasn't been drawn there (or moves instantly).
    [[nodiscard]] float Last(const std::string& preview, int index, const Servo& servo, const ChannelValue& value) const;
    // The longest full move of any of `servos`.
    [[nodiscard]] static int64_t MemoryMs(const std::vector<const Servo*>& servos);

private:
    struct PerPreview {
        std::vector<ServoTravel> travel;
        std::vector<float> target;
        std::vector<float> fraction;
    };
    std::map<std::string, PerPreview> _previews;
};

// The "Per Servo" buffer style and the group slots of servo models: one
// buffer pixel per servo, whose brightness is the servo's position between
// its limits (or, for a cylinder, extended at half brightness and above).
namespace ServoSlots {
extern const std::string PER_SERVO_BUFFER_STYLE;
const std::vector<std::string>& BufferStyles();
// Appends render nodes for every servo's channels, servo i in buffer column
// i. `modelNodes` are the model's own (one per channel).
void AppendNodes(const std::vector<const Servo*>& servos, const std::vector<NodeBaseClassPtr>& modelNodes,
                 std::vector<NodeBaseClassPtr>& out);
// A submodel's node for 0-based channel `idx` when one of `servos` uses it:
// a pixel's brightness moves the servo between its limits, as above. nullptr
// when none does.
[[nodiscard]] NodeBaseClass* SubModelNode(const std::vector<const Servo*>& servos, const NodeBaseClass& modelNode, size_t idx);
// The 1-based channels a servo uses within the model's `channels`; none for nullptr.
[[nodiscard]] std::vector<int> Channels(const Servo* servo, int channels);
// Unit-box x of servo `index` of `count` in the preview, so a group's Per
// Preview buffer spreads one model's servos across it.
float SlotX(int index, int count);
} // namespace ServoSlots

// A servo's commanded and actual positions over a rendered sequence.
struct ServoTrack {
    std::vector<float> target;
    std::vector<float> position;
};
// `channel(frame, ch)` reads 1-based model channel `ch` at `frame` (0..255).
ServoTrack SimulateServo(const Servo& servo, int numFrames, int frameMs, const std::function<int(int frame, int ch)>& channel);

// When a servo with a travel time falls behind where it is told to be:
// the time (ms) each lag starts.
std::vector<int> TravelLagTimes(const ServoTrack& track, int frameMs);
// "asked to move faster than its travel time of N ms allows (k times, first
// at m:ss.mmm)." for `times` from TravelLagTimes; "" when there are none.
std::string TravelLagMessage(int travelMs, const std::vector<int>& times);

struct ServoTimingIssue {
    std::string message;
    int timeMs = 0; // first time it happens
};
// Check Sequence rules for one model's servos: a cylinder sent back before
// its stroke finished, a servo asked to move faster than its travel time
// allows, and a cylinder left extended when the sequence ends. Servos are
// numbered in the messages unless `servoNames` names them.
std::vector<ServoTimingIssue> CheckServoTiming(const std::string& typeLabel, const std::string& modelName,
                                               const std::vector<const Servo*>& servos, int numFrames, int frameMs,
                                               const std::function<int(int frame, int ch)>& channel,
                                               const std::vector<std::string>& servoNames = {});

// Cylinders across the layout that share an air supply.
struct AirCylinder {
    std::string model;
    const Servo* servo = nullptr;
    ServoTrack track;
};
// Warns, per supply, when more cylinders are moving at once than the
// smallest Air Max set on that supply's cylinders.
std::vector<ServoTimingIssue> CheckAirSupplies(const std::vector<AirCylinder>& cylinders, int frameMs);

// What DmxServo and DmxServo3d share: the "Per Servo" buffer style, one
// group slot per servo, travel time in the preview and the timing checks.
class DmxServoBase : public DmxModel {
public:
    using DmxModel::DmxModel;

    [[nodiscard]] virtual std::vector<const Servo*> GetServoList() const = 0;

    [[nodiscard]] const std::vector<std::string>& GetBufferStyles() const override;
    [[nodiscard]] bool IsDmxBufferStyle(const std::string& style) const override;
    void GetBufferSize(const std::string& type, const std::string& camera, const std::string& transform,
                       int& BufferWi, int& BufferHi, int stagger) const override;
    void InitRenderBufferNodes(const std::string& type, const std::string& camera, const std::string& transform,
                               std::vector<NodeBaseClassPtr>& newNodes, int& BufferWi, int& BufferHi, int stagger, bool deep = false) const override;
    void InitGroupMemberNodes(const std::string& type, const std::string& camera, const std::string& transform,
                              std::vector<NodeBaseClassPtr>& newNodes, int& BufferWi, int& BufferHi, int stagger) const override;
    [[nodiscard]] int GetGroupHeadCount() const override { return (int)GetServoList().size(); }
    // One per servo, when there is more than one.
    [[nodiscard]] std::vector<DefaultSubModel> GetDefaultSubModels() const override;
    [[nodiscard]] NodeBaseClass* CreateSubModelNode(size_t idx) const override;
    // Warns when a servo's submodel is on another servo's channels.
    [[nodiscard]] std::list<std::string> CheckServoSubModels() const;
    // The SFX effect moves each servo and cylinder as a head: a servo's level
    // is how far it is from its min limit to its max, a cylinder is out or back.
    [[nodiscard]] int GetSfxHeadCount() const override { return (int)GetServoList().size(); }
    [[nodiscard]] SfxHeadInfo GetSfxHeadInfo(int head) const override;
    void WriteSfxHead(int head, const SfxHeadCommand& cmd, const SfxChannelSetter& set) const override;
    // The longest full move of any servo or cylinder.
    [[nodiscard]] int64_t GetPreviewMemoryMs() const override;
    void AdvancePreviewState(IModelPreview* preview) override;

    // Check Sequence: `channel(frame, ch)` reads 0-based channel `ch` of
    // this model at `frame`.
    [[nodiscard]] std::vector<ServoTimingIssue> CheckOutputTiming(int numFrames, int frameMs,
                                                                  const std::function<int(int frame, int ch)>& channel) const;

protected:
    // Servo `index`'s position in `preview` for the current frame, after its
    // travel time; GetPartLocalMotion reads the last one drawn in that preview.
    float PreviewPosition(IModelPreview* preview, int index, const Servo& servo);
    [[nodiscard]] float LastPosition(const std::string& preview, int index, const Servo& servo) const;

private:
    [[nodiscard]] ServoPreviewMotion::ChannelValue ChannelReader() const;
    ServoPreviewMotion _motion;
};
