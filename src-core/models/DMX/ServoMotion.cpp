/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "ServoMotion.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <memory>

#include <spdlog/fmt/fmt.h>

#include "DmxChannelNode.h"
#include "Servo.h"
#include "../Model.h"
#include "../../graphics/IModelPreview.h"

float ServoStep(float position, float target, float riseRate, float fallRate, double dtMs) {
    const float rate = target > position ? riseRate : fallRate;
    if (rate <= 0.0f || dtMs <= 0.0) {
        return rate <= 0.0f ? target : position;
    }
    const float step = (float)(rate * dtMs);
    if (target > position) {
        return std::min(target, position + step);
    }
    return std::max(target, position - step);
}

float ServoTravel::Advance(int64_t ms, float target, float riseRate, float fallRate) {
    if (!_started || ms < _ms || ms - _ms > kSeekThresholdMs) {
        _position = target;
    } else {
        _position = ServoStep(_position, target, riseRate, fallRate, (double)(ms - _ms));
    }
    _started = true;
    _ms = ms;
    return _position;
}

namespace {

enum class ByteKind { Coarse, Fine, Extend, Retract };

// A pixel's brightness picks the channel's value through this table (in its
// low byte, or both bytes of a 16 bit position).
std::shared_ptr<const DmxChannelNode::HeightTable> MakeTable(const Servo& s, ByteKind kind) {
    auto table = std::make_shared<DmxChannelNode::HeightTable>();
    auto& t = *table;
    for (int b = 0; b < 256; ++b) {
        switch (kind) {
        case ByteKind::Extend:
            t[b] = b >= 128 ? 255 : 0;
            break;
        case ByteKind::Retract:
            t[b] = b >= 128 ? 0 : 255;
            break;
        case ByteKind::Coarse:
        case ByteKind::Fine: {
            const int top = s.Is16Bit() ? 65535 : 255;
            const int lo = std::clamp(s.GetMinLimit(), 0, top);
            const int hi = std::clamp(s.GetMaxLimit(), lo, top);
            t[b] = (uint16_t)std::lround(lo + (double)(hi - lo) * b / 255.0);
            break;
        }
        }
    }
    return table;
}

// The 1-based channels (up to `channels`) a servo or cylinder uses, and what
// each carries.
std::vector<std::pair<int, ByteKind>> ServoChannels(const Servo* s, int channels) {
    std::vector<std::pair<int, ByteKind>> res;
    if (s == nullptr || s->GetChannel() <= 0) {
        return res;
    }
    auto add = [&](int ch, ByteKind kind) {
        if (ch > 0 && ch <= channels) {
            res.emplace_back(ch, kind);
        }
    };
    if (s->IsPneumatic()) {
        add(s->GetChannel(), ByteKind::Extend);
        if (s->Is16Bit()) {
            add(s->GetChannel() + 1, ByteKind::Extend);
        }
        if (s->GetDrive() == Servo::Drive::PneumaticDouble) {
            add(s->GetRetractChannel(), ByteKind::Retract);
        }
    } else {
        add(s->GetChannel(), ByteKind::Coarse);
        if (s->Is16Bit()) {
            add(s->GetChannel() + 1, ByteKind::Fine);
        }
    }
    return res;
}

DmxChannelNode* MakeNode(const Servo& s, ByteKind kind, const NodeBaseClass& modelNode) {
    // the coarse byte of a 16 bit position is the table's high byte;
    // everything else is its low byte
    const auto part = kind == ByteKind::Coarse && s.Is16Bit() ? DmxChannelNode::Kind::HeightCoarse : DmxChannelNode::Kind::HeightFine;
    return new DmxChannelNode(modelNode, part, 255, MakeTable(s, kind));
}

std::string FormatTime(int ms) {
    return fmt::format("{}:{:02d}.{:03d}", ms / 60000, (ms / 1000) % 60, ms % 1000);
}

std::string Times(size_t n) {
    return fmt::format("{} time{}", n, n == 1 ? "" : "s");
}

} // namespace

namespace ServoSlots {

const std::string PER_SERVO_BUFFER_STYLE = "Per Servo";

const std::vector<std::string>& BufferStyles() {
    static const std::vector<std::string> styles = [] {
        std::vector<std::string> s = Model::DEFAULT_BUFFER_STYLES;
        s.insert(s.begin() + 1, PER_SERVO_BUFFER_STYLE);
        return s;
    }();
    return styles;
}

void AppendNodes(const std::vector<const Servo*>& servos, const std::vector<NodeBaseClassPtr>& modelNodes,
                 std::vector<NodeBaseClassPtr>& out) {
    for (size_t i = 0; i < servos.size(); ++i) {
        for (const auto& [ch, kind] : ServoChannels(servos[i], (int)modelNodes.size())) {
            out.push_back(NodeBaseClassPtr(MakeNode(*servos[i], kind, *modelNodes[(size_t)ch - 1])));
            for (auto& coord : out.back()->Coords) {
                coord.bufX = (int)i;
                coord.bufY = 0;
            }
        }
    }
}

NodeBaseClass* SubModelNode(const std::vector<const Servo*>& servos, const NodeBaseClass& modelNode, size_t idx) {
    for (const Servo* s : servos) {
        for (const auto& [ch, kind] : ServoChannels(s, (int)idx + 1)) {
            if (ch == (int)idx + 1) {
                return MakeNode(*s, kind, modelNode);
            }
        }
    }
    return nullptr;
}

std::vector<int> Channels(const Servo* servo, int channels) {
    std::vector<int> res;
    for (const auto& [ch, kind] : ServoChannels(servo, channels)) {
        res.push_back(ch);
    }
    return res;
}

float SlotX(int index, int count) {
    return count > 1 ? -0.5f + ((float)index + 0.5f) / (float)count : 0.0f;
}

} // namespace ServoSlots

ServoTrack SimulateServo(const Servo& servo, int numFrames, int frameMs, const std::function<int(int frame, int ch)>& channel) {
    ServoTrack t;
    if (numFrames <= 0) {
        return t;
    }
    t.target.resize((size_t)numFrames);
    t.position.resize((size_t)numFrames);
    float target = 0.0f;
    float pos = 0.0f;
    for (int f = 0; f < numFrames; ++f) {
        target = servo.TargetFraction([&channel, f](int ch) { return channel(f, ch); }, target);
        pos = f == 0 ? target : ServoStep(pos, target, servo.GetRiseRate(), servo.GetFallRate(), (double)frameMs);
        t.target[(size_t)f] = target;
        t.position[(size_t)f] = pos;
    }
    return t;
}

std::vector<int> TravelLagTimes(const ServoTrack& track, int frameMs) {
    // Commanded faster than it can move: it falls more than a tenth of its
    // range behind, and has caught up when it is back within a twentieth.
    constexpr float kLagStart = 0.10f;
    constexpr float kLagEnd = 0.05f;
    std::vector<int> times;
    bool lagging = false;
    const size_t n = std::min(track.target.size(), track.position.size());
    for (size_t f = 0; f < n; ++f) {
        const float lag = std::abs(track.target[f] - track.position[f]);
        if (!lagging && lag > kLagStart) {
            lagging = true;
            times.push_back((int)f * frameMs);
        } else if (lagging && lag < kLagEnd) {
            lagging = false;
        }
    }
    return times;
}

std::string TravelLagMessage(int travelMs, const std::vector<int>& times) {
    if (times.empty()) {
        return std::string();
    }
    return fmt::format("asked to move faster than its travel time of {} ms allows ({}, first at {}).", travelMs, Times(times.size()),
                       FormatTime(*std::min_element(times.begin(), times.end())));
}

std::vector<ServoTimingIssue> CheckServoTiming(const std::string& typeLabel, const std::string& modelName,
                                               const std::vector<const Servo*>& servos, int numFrames, int frameMs,
                                               const std::function<int(int frame, int ch)>& channel,
                                               const std::vector<std::string>& servoNames) {
    std::vector<ServoTimingIssue> issues;
    if (numFrames <= 0 || frameMs <= 0) {
        return issues;
    }
    constexpr float kEnd = 0.01f;
    for (size_t i = 0; i < servos.size(); ++i) {
        const Servo* s = servos[i];
        if (s == nullptr || s->GetChannel() <= 0) {
            continue;
        }
        const ServoTrack t = SimulateServo(*s, numFrames, frameMs, channel);
        const std::string who = i < servoNames.size() ? fmt::format("    WARN: {} '{}' {} servo", typeLabel, modelName, servoNames[i])
                                                      : fmt::format("    WARN: {} '{}' servo {}", typeLabel, modelName, i + 1);
        std::vector<int> events;
        if (s->IsPneumatic()) {
            // Sent the other way while still part way through a stroke.
            for (int f = 1; f < numFrames; ++f) {
                const float prev = t.position[(size_t)f - 1];
                if (t.target[(size_t)f] != t.target[(size_t)f - 1] && prev > kEnd && prev < 1.0f - kEnd) {
                    events.push_back(f * frameMs);
                }
            }
            if (!events.empty()) {
                issues.push_back({ fmt::format("{}: the cylinder is sent back before its stroke finishes ({}, first at {}).", who,
                                               Times(events.size()), FormatTime(events.front())),
                                   events.front() });
            }
            if (t.target.back() >= 0.5f) {
                const int end = (numFrames - 1) * frameMs;
                issues.push_back({ fmt::format("{}: the cylinder is left extended when the sequence ends.", who), end });
            }
        } else if (s->GetTravelMs() > 0) {
            events = TravelLagTimes(t, frameMs);
            if (!events.empty()) {
                issues.push_back({ fmt::format("{}: {}", who, TravelLagMessage(s->GetTravelMs(), events)), events.front() });
            }
        }
    }
    return issues;
}

std::vector<ServoTimingIssue> CheckAirSupplies(const std::vector<AirCylinder>& cylinders, int frameMs) {
    std::vector<ServoTimingIssue> issues;
    std::map<std::string, std::vector<const AirCylinder*>> supplies;
    for (const auto& c : cylinders) {
        if (c.servo != nullptr && c.servo->IsPneumatic() && !c.servo->GetAirSupply().empty()) {
            supplies[c.servo->GetAirSupply()].push_back(&c);
        }
    }
    for (const auto& [name, list] : supplies) {
        int limit = 0;
        size_t frames = 0;
        for (const AirCylinder* c : list) {
            const int m = c->servo->GetAirMax();
            if (m > 0 && (limit == 0 || m < limit)) {
                limit = m;
            }
            frames = std::max(frames, c->track.position.size());
        }
        if (limit == 0) {
            continue;
        }
        std::vector<int> events;
        int peak = 0;
        bool over = false;
        for (size_t f = 1; f < frames; ++f) {
            int moving = 0;
            for (const AirCylinder* c : list) {
                const auto& p = c->track.position;
                if (f < p.size() && std::abs(p[f] - p[f - 1]) > 1e-5f) {
                    ++moving;
                }
            }
            peak = std::max(peak, moving);
            if (!over && moving > limit) {
                over = true;
                events.push_back((int)f * frameMs);
            } else if (over && moving <= limit) {
                over = false;
            }
        }
        if (!events.empty()) {
            issues.push_back({ fmt::format("    WARN: Air supply '{}': up to {} cylinders move at once but it can feed {} ({}, first at {}).",
                                           name, peak, limit, Times(events.size()), FormatTime(events.front())),
                               events.front() });
        }
    }
    return issues;
}

std::vector<Model::DefaultSubModel> DmxServoBase::GetDefaultSubModels() const {
    std::vector<SubModelPart> parts;
    const auto servos = GetServoList();
    for (size_t i = 0; servos.size() > 1 && i < servos.size(); ++i) {
        parts.push_back({ fmt::format("Servo {}", i + 1), ServoSlots::Channels(servos[i], (int)Nodes.size()) });
    }
    return PartSubModels(parts);
}

std::list<std::string> DmxServoBase::CheckServoSubModels() const {
    std::vector<SubModelPart> parts;
    const auto servos = GetServoList();
    // past the last servo too, for the submodels of removed ones
    constexpr size_t MAX_SERVOS = 24;
    for (size_t i = 0; i < std::max(servos.size(), MAX_SERVOS); ++i) {
        parts.push_back({ fmt::format("Servo {}", i + 1), ServoSlots::Channels(i < servos.size() ? servos[i] : nullptr, (int)Nodes.size()) });
    }
    return CheckPartSubModels(parts);
}

NodeBaseClass* DmxServoBase::CreateSubModelNode(size_t idx) const {
    NodeBaseClass* n = ServoSlots::SubModelNode(GetServoList(), *Nodes[idx], idx);
    return n != nullptr ? n : DmxModel::CreateSubModelNode(idx);
}

const std::vector<std::string>& DmxServoBase::GetBufferStyles() const {
    return ServoSlots::BufferStyles();
}

bool DmxServoBase::IsDmxBufferStyle(const std::string& style) const {
    return style != ServoSlots::PER_SERVO_BUFFER_STYLE;
}

void DmxServoBase::GetBufferSize(const std::string& type, const std::string& camera, const std::string& transform,
                                 int& BufferWi, int& BufferHi, int stagger) const {
    if (type == ServoSlots::PER_SERVO_BUFFER_STYLE) {
        BufferWi = std::max(1, (int)GetServoList().size());
        BufferHi = 1;
        return;
    }
    DmxModel::GetBufferSize(type, camera, transform, BufferWi, BufferHi, stagger);
}

void DmxServoBase::InitRenderBufferNodes(const std::string& type, const std::string& camera, const std::string& transform,
                                         std::vector<NodeBaseClassPtr>& newNodes, int& BufferWi, int& BufferHi, int stagger, bool deep) const {
    if (type != ServoSlots::PER_SERVO_BUFFER_STYLE) {
        DmxModel::InitRenderBufferNodes(type, camera, transform, newNodes, BufferWi, BufferHi, stagger, deep);
        return;
    }
    const auto servos = GetServoList();
    BufferWi = std::max(1, (int)servos.size());
    BufferHi = 1;
    ServoSlots::AppendNodes(servos, Nodes, newNodes);
}

void DmxServoBase::InitGroupMemberNodes(const std::string& type, const std::string& camera, const std::string& transform,
                                        std::vector<NodeBaseClassPtr>& newNodes, int& BufferWi, int& BufferHi, int stagger) const {
    const int first = (int)newNodes.size();
    const auto servos = GetServoList();
    ServoSlots::AppendNodes(servos, Nodes, newNodes);
    if (type == SFX_CHANNELS_BUFFER_STYLE) {
        // The raw channels, one pixel each: the same channels in the same
        // order as every other style, so the layers of a group line up.
        for (int n = first; n < (int)newNodes.size(); ++n) {
            const auto raw = std::find_if(Nodes.begin(), Nodes.end(), [&](const NodeBaseClassPtr& m) { return m->ActChan == newNodes[n]->ActChan; });
            if (raw != Nodes.end()) {
                newNodes[n] = NodeBaseClassPtr((*raw)->clone());
            }
            // Two servos on one channel share its pixel.
            int at = n;
            for (int k = first; k < n; ++k) {
                if (newNodes[k]->ActChan == newNodes[n]->ActChan) {
                    at = k;
                    break;
                }
            }
            for (auto& coord : newNodes[n]->Coords) {
                coord.bufX = at - first;
                coord.bufY = 0;
            }
        }
        BufferWi = std::max(1, (int)newNodes.size() - first);
        BufferHi = 1;
        return;
    }
    const std::string style = type.starts_with("Per Model ") ? type.substr(10) : type;
    if (style == "Per Preview" || style == "Per Preview No Offset") {
        // A servo's channels all sit on one spot, its slot across the model.
        for (int n = first; n < (int)newNodes.size(); ++n) {
            for (auto& coord : newNodes[n]->Coords) {
                coord.screenX = ServoSlots::SlotX(coord.bufX, (int)servos.size());
                coord.screenY = 0.0f;
                coord.screenZ = 0.0f;
            }
        }
        LayoutRenderBufferNodes(type, camera, transform, newNodes, first, BufferWi, BufferHi, stagger);
        return;
    }
    BufferWi = std::max(1, (int)servos.size());
    BufferHi = 1;
    ApplyTransform(transform, newNodes, BufferWi, BufferHi, first);
}

SfxHeadInfo DmxServoBase::GetSfxHeadInfo(int head) const {
    SfxHeadInfo info;
    const auto servos = GetServoList();
    if (head < 0 || head >= (int)servos.size() || servos[(size_t)head] == nullptr) {
        return info;
    }
    const Servo& s = *servos[(size_t)head];
    info.variable = !s.IsPneumatic();
    if (s.IsPneumatic()) {
        // Out by the time it is wanted, and never sent the other way part
        // way through a stroke.
        info.leadMs = std::max(0, s.GetExtendMs());
        info.output.minOnMs = std::max(0, s.GetExtendMs());
        info.output.minOffMs = std::max(0, s.GetRetractMs());
    }
    // In the order the servos are listed, across the model.
    info.x = screenLocation.GetWorldPos_X() + (float)head;
    info.y = screenLocation.GetWorldPos_Y();
    info.z = screenLocation.GetWorldPos_Z();
    return info;
}

void DmxServoBase::WriteSfxHead(int head, const SfxHeadCommand& cmd, const SfxChannelSetter& set) const {
    const auto servos = GetServoList();
    if (head < 0 || head >= (int)servos.size() || servos[(size_t)head] == nullptr || servos[(size_t)head]->GetChannel() <= 0) {
        return;
    }
    const Servo& s = *servos[(size_t)head];
    const int ch = s.GetChannel() - 1;
    const bool out = cmd.level > 0.0f;
    switch (s.GetDrive()) {
    case Servo::Drive::Pneumatic:
        set(ch, out ? 255 : 0);
        return;
    case Servo::Drive::PneumaticDouble:
        set(ch, out ? 255 : 0);
        if (s.GetRetractChannel() > 0) {
            set(s.GetRetractChannel() - 1, out ? 0 : 255);
        }
        return;
    default:
        break;
    }
    const int lo = s.GetMinLimit();
    const int hi = std::max(lo, s.GetMaxLimit());
    // 0 tells a servo to stay where it is, so the min limit is never sent as 0.
    const int raw = std::max(1, lo + (int)std::lround(std::clamp(cmd.level, 0.0f, 1.0f) * (float)(hi - lo)));
    if (s.Is16Bit()) {
        set(ch, (uint8_t)std::clamp(raw >> 8, 0, 255));
        set(ch + 1, (uint8_t)(raw & 0xFF));
    } else {
        set(ch, (uint8_t)std::clamp(raw, 0, 255));
    }
}

std::vector<ServoTimingIssue> DmxServoBase::CheckOutputTiming(int numFrames, int frameMs,
                                                              const std::function<int(int frame, int ch)>& channel) const {
    return CheckServoTiming("Servo model", GetName(), GetServoList(), numFrames, frameMs,
                            [&channel](int frame, int ch) { return ch <= 0 ? 0 : channel(frame, ch - 1); });
}

ServoPreviewMotion::ChannelValue DmxServoBase::ChannelReader() const {
    return [this](int ch) { return ch > 0 ? GetChannelValue(ch - 1, false) : 0; };
}

float DmxServoBase::PreviewPosition(IModelPreview* preview, int index, const Servo& servo) {
    const std::string name = preview != nullptr ? preview->getName() : std::string();
    const int64_t now = preview != nullptr ? (int64_t)preview->getCurrentFrameTime() : 0;
    return _motion.Advance(name, now, index, servo, ChannelReader());
}

int64_t DmxServoBase::GetPreviewMemoryMs() const {
    return ServoPreviewMotion::MemoryMs(GetServoList());
}

void DmxServoBase::AdvancePreviewState(IModelPreview* preview) {
    const auto servos = GetServoList();
    for (int i = 0; i < (int)servos.size(); ++i) {
        if (servos[i] != nullptr && servos[i]->GetChannel() > 0) {
            PreviewPosition(preview, i, *servos[i]);
        }
    }
}

float DmxServoBase::LastPosition(const std::string& preview, int index, const Servo& servo) const {
    return _motion.Last(preview, index, servo, ChannelReader());
}

float ServoPreviewMotion::Advance(const std::string& preview, int64_t nowMs, int index, const Servo& servo, const ChannelValue& value) {
    PerPreview& p = _previews[preview];
    const size_t n = (size_t)std::max(index, 0) + 1;
    if (p.travel.size() < n) {
        p.travel.resize(n);
        p.target.resize(n, 0.0f);
        p.fraction.resize(n, 0.0f);
    }
    const size_t i = (size_t)std::max(index, 0);
    p.target[i] = servo.TargetFraction(value, p.target[i]);
    p.fraction[i] = p.travel[i].Advance(nowMs, p.target[i], servo.GetRiseRate(), servo.GetFallRate());
    return servo.PositionForFraction(p.fraction[i]);
}

float ServoPreviewMotion::Last(const std::string& preview, int index, const Servo& servo, const ChannelValue& value) const {
    auto it = _previews.find(preview);
    const bool drawn = it != _previews.end() && index >= 0 && (size_t)index < it->second.fraction.size();
    const float last = drawn ? it->second.fraction[(size_t)index] : 0.0f;
    if (drawn && (servo.GetRiseRate() > 0.0f || servo.GetFallRate() > 0.0f)) {
        return servo.PositionForFraction(last);
    }
    // Not drawn in this preview yet (or no travel time): where the channels put it.
    return servo.PositionForFraction(servo.TargetFraction(value, last));
}

int64_t ServoPreviewMotion::MemoryMs(const std::vector<const Servo*>& servos) {
    int64_t ms = 0;
    for (const Servo* s : servos) {
        if (s != nullptr && s->GetChannel() > 0) {
            ms = std::max<int64_t>(ms, s->IsPneumatic() ? std::max(s->GetExtendMs(), s->GetRetractMs()) : s->GetTravelMs());
        }
    }
    return ms;
}
