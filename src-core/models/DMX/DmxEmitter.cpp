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

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <memory>
#include <set>

#include <glm/gtc/matrix_transform.hpp>
#include <spdlog/fmt/fmt.h>

#include "../ModelScreenLocation.h"
#include "../../graphics/IModelPreview.h"
#include "../../graphics/xlGraphicsContext.h"
#include "../../graphics/xlGraphicsAccumulators.h"

namespace {
constexpr float kPi = 3.14159265358979f;

// Render-buffer node for one emitter channel. A buffer pixel's colour becomes
// this channel's single value according to the channel's job, so in the
// "Per Head" style one pixel per head drives height, lights and valve
// together. A grey pixel (what the DMX effect writes) passes through every
// level kind unchanged.
class EmitterChannelNode : public NodeBaseClass {
public:
    // Height: brightness through the model's height calibration (`heights`,
    // indexed by brightness); HeightFine: the low byte of a 16 bit height.
    // Zero: always 0 (a fire or arm channel pixel effects may not drive);
    // Constant: always the gate's on value (a held arm channel).
    enum class Kind { Level, Red, Green, Blue, White, Gate, Center, Height, HeightCoarse, HeightFine, Zero, Constant };
    using HeightTable = std::array<uint16_t, 256>;

    EmitterChannelNode(const NodeBaseClass& src, Kind kind, uint8_t gateOn = 255,
                       std::shared_ptr<const HeightTable> heights = nullptr) :
        NodeBaseClass(src), _kind(kind), _gateOn(gateOn), _heights(std::move(heights)) {
        chanCnt = NODE_SINGLE_COLOR_CHAN_CNT;
    }

    void SetColor(const xlColor& color) override {
        uint8_t v = 0;
        switch (_kind) {
        case Kind::Level:
            v = std::max(color.red, std::max(color.green, color.blue));
            break;
        case Kind::Red:
            v = color.red;
            break;
        case Kind::Green:
            v = color.green;
            break;
        case Kind::Blue:
            v = color.blue;
            break;
        case Kind::White:
            v = std::min(color.red, std::min(color.green, color.blue));
            break;
        case Kind::Gate:
            v = (color.red | color.green | color.blue) ? _gateOn : 0;
            break;
        case Kind::Center:
            v = 128;
            break;
        case Kind::Zero:
            v = 0;
            break;
        case Kind::Constant:
            v = _gateOn;
            break;
        case Kind::Height:
        case Kind::HeightCoarse:
        case Kind::HeightFine: {
            const uint16_t h = (*_heights)[std::max(color.red, std::max(color.green, color.blue))];
            v = _kind == Kind::HeightCoarse ? (uint8_t)(h >> 8) : (uint8_t)(h & 0xFF);
            break;
        }
        }
        c[0] = c[1] = c[2] = v;
    }
    void SetFromChannels(const unsigned char* buf) override {
        c[0] = c[1] = c[2] = buf[0];
    }
    void GetForChannels(unsigned char* buf) const override {
        buf[0] = c[0];
    }
    void GetColor(xlColor& color) const override {
        color.Set(c[0], c[0], c[0]);
    }
    const std::string& GetNodeType() const override {
        return WHITE;
    }
    NodeBaseClass* clone() const override {
        return new EmitterChannelNode(*this);
    }

private:
    Kind _kind;
    uint8_t _gateOn;
    std::shared_ptr<const HeightTable> _heights;
};
} // namespace

const std::string DmxEmitter::PER_HEAD_BUFFER_STYLE = "Per Head";

DmxEmitter::DmxEmitter(const ModelManager& manager, int defaultHeads, float defaultMaxHeight,
                       int defaultResponseMs, float defaultSprayAngle) :
    DmxModel(manager),
    _numHeads(std::clamp(defaultHeads, 1, kMaxHeads)),
    _maxHeightM(defaultMaxHeight),
    _responseMs(defaultResponseMs),
    _sprayAngle(defaultSprayAngle) {
}

DmxEmitter::~DmxEmitter() {
}

void DmxEmitter::ChannelMapChanged() {
    _updateNodeNames = true;
    _dmxChannelCount = ComputeChannelCount();
}

void DmxEmitter::SetNumHeads(int n) {
    n = std::clamp(n, 1, kMaxHeads);
    if (n != _numHeads) {
        _numHeads = n;
        ChannelMapChanged();
    }
}

void DmxEmitter::SetHeight16Bit(bool b) {
    if (b != _height16Bit) {
        _height16Bit = b;
        ChannelMapChanged();
    }
}

void DmxEmitter::SetChannelLayout(ChannelLayout l) {
    if (l != ChannelLayout::PerHead && l != ChannelLayout::Grouped) {
        l = ChannelLayout::PerHead;
    }
    if (l != _channelLayout) {
        _channelLayout = l;
        ChannelMapChanged();
    }
}

void DmxEmitter::SetMaxHeight(float m) {
    _maxHeightM = std::clamp(m, 0.1f, 200.0f);
}

void DmxEmitter::SetHeightGamma(float g) {
    _heightGamma = std::clamp(g, 0.1f, 5.0f);
}

void DmxEmitter::SetHeightStart(int v) {
    _heightStart = std::clamp(v, 0, 254);
    _heightMax = std::max(_heightMax, _heightStart + 1);
}

void DmxEmitter::SetHeightMax(int v) {
    _heightMax = std::clamp(v, 1, 255);
    _heightStart = std::min(_heightStart, _heightMax - 1);
}

void DmxEmitter::SetResponseMs(int ms) {
    _responseMs = std::clamp(ms, 0, 30000);
}

void DmxEmitter::SetSprayAngle(float deg) {
    _sprayAngle = std::clamp(deg, 0.0f, 90.0f);
}

void DmxEmitter::SetFixedTilt(float deg) {
    _fixedTilt = std::clamp(deg, -85.0f, 85.0f);
}

void DmxEmitter::SetFixedPan(float deg) {
    _fixedPan = std::clamp(deg, -360.0f, 360.0f);
}

void DmxEmitter::SetAimPattern(AimPattern p) {
    if (p != AimPattern::Same && p != AimPattern::Outward && p != AimPattern::Inward && p != AimPattern::Alternate) {
        p = AimPattern::Same;
    }
    _aimPattern = p;
}

void DmxEmitter::SetHasPanChannel(bool b) {
    if (b != _hasPan) {
        _hasPan = b;
        ChannelMapChanged();
    }
}

void DmxEmitter::SetHasTiltChannel(bool b) {
    if (b != _hasTilt) {
        _hasTilt = b;
        ChannelMapChanged();
    }
}

void DmxEmitter::SetPanRange(float deg) {
    _panRange = std::clamp(deg, 0.0f, 720.0f);
}

void DmxEmitter::SetTiltRange(float deg) {
    _tiltRange = std::clamp(deg, 0.0f, 170.0f);
}

void DmxEmitter::SetMotionResponseMs(int ms) {
    _motionResponseMs = std::clamp(ms, 0, 30000);
}

void DmxEmitter::SetArmMode(ArmMode m) {
    switch (m) {
    case ArmMode::FollowsFire:
    case ArmMode::DmxOnly:
        _armMode = m;
        break;
    default:
        _armMode = ArmMode::Held;
        break;
    }
}

void DmxEmitter::SetArmLayout(ArmLayout l) {
    const ArmLayout n = (l == ArmLayout::SharedFirst || l == ArmLayout::SharedLast) ? l : ArmLayout::PerHead;
    if (n != _armLayout) {
        _armLayout = n;
        ChannelMapChanged();
    }
}

int DmxEmitter::GetSharedArmChannel() const {
    if (!IsArmShared()) {
        return -1;
    }
    return _armLayout == ArmLayout::SharedFirst ? 0 : _numHeads * GetChannelsPerHead();
}

bool DmxEmitter::IsArmHeld() const {
    if (!HasArmChannel()) {
        return false;
    }
    return _armMode == ArmMode::Held || (_armMode == ArmMode::FollowsFire && IsArmShared());
}

void DmxEmitter::GetHeldChannels(std::vector<std::pair<uint32_t, uint8_t>>& out) const {
    const uint32_t first = GetFirstChannel();
    const int count = ComputeChannelCount();
    auto add = [&](int ch, uint8_t v) {
        if (ch >= 0 && ch < count) {
            out.emplace_back(first + (uint32_t)ch, v);
        }
    };
    if (HasFanChannel() && _fanMode == FanMode::Held) {
        for (int h = 0; h < _numHeads; ++h) {
            add(GetRoleChannel(h, ChannelRole::Fan), (uint8_t)_fanLevel);
        }
    }
    if (!IsFireMachine() || !IsArmHeld()) {
        return;
    }
    const uint8_t v = GetGateOnValue();
    if (IsArmShared()) {
        add(GetSharedArmChannel(), v);
        return;
    }
    for (int h = 0; h < _numHeads; ++h) {
        add(GetRoleChannel(h, ChannelRole::Gate), v);
    }
}

void DmxEmitter::SetHasFanChannel(bool b) {
    if (b != _hasFan) {
        _hasFan = b;
        ChannelMapChanged();
    }
}

void DmxEmitter::SetFanMode(FanMode m) {
    _fanMode = (m == FanMode::Held || m == FanMode::DmxOnly) ? m : FanMode::FollowsOutput;
}

void DmxEmitter::AppendFanGroup(std::vector<ChannelGroup>& groups) const {
    if (HasFanChannel()) {
        groups.push_back({ { "Fan" }, { ChannelRole::Fan } });
    }
}

void DmxEmitter::ReadFan(int head, const ChannelSource& value, HeadState& hs) const {
    const int ch = HasFanChannel() ? GetRoleChannel(head, ChannelRole::Fan) : -1;
    if (ch < 0) {
        hs.fan = 1.0f;
        hs.fanRaw = -1;
        return;
    }
    hs.fanRaw = value(ch);
    hs.fan = (float)hs.fanRaw / 255.0f;
}

void DmxEmitter::AppendMotionGroups(std::vector<ChannelGroup>& groups) const {
    if (_hasPan) {
        groups.push_back({ { "Pan" }, { ChannelRole::Pan } });
    }
    if (_hasTilt) {
        groups.push_back({ { "Tilt" }, { ChannelRole::Tilt } });
    }
}

int DmxEmitter::GetRoleChannel(int head, ChannelRole role) const {
    if (role == ChannelRole::Gate && IsArmShared()) {
        return head >= 0 && head < _numHeads ? GetSharedArmChannel() : -1;
    }
    const auto groups = GetChannelGroups();
    for (int g = 0; g < (int)groups.size(); ++g) {
        for (int s = 0; s < (int)groups[g].roles.size(); ++s) {
            if (groups[g].roles[s] == role) {
                return GroupChannel(head, g, s);
            }
        }
    }
    return -1;
}

float DmxEmitter::GetHeadPatternPan(int head) const {
    switch (_aimPattern) {
    case AimPattern::Alternate:
        return (head % 2) ? 180.0f : 0.0f;
    case AimPattern::Outward:
    case AimPattern::Inward: {
        float x, z;
        GetHeadPosition(head, x, z);
        float out = 0.0f;
        if (_arrangement == Arrangement::Ring && _numHeads > 1) {
            out = std::atan2(z, x) * 180.0f / kPi;
        } else {
            out = x < 0.0f ? 180.0f : 0.0f;
        }
        return _aimPattern == AimPattern::Outward ? out : out + 180.0f;
    }
    default:
        return 0.0f;
    }
}

EmitterPhysics::Vec3 DmxEmitter::GetAimDirection(int head, float pan01, float tilt01) const {
    const float pan = GetHeadPatternPan(head) + _fixedPan + (_hasPan ? (pan01 - 0.5f) * _panRange : 0.0f);
    const float tilt = std::clamp(_fixedTilt + (_hasTilt ? (tilt01 - 0.5f) * _tiltRange : 0.0f), -90.0f, 90.0f);
    return EmitterPhysics::AimDirection(tilt, pan);
}

bool DmxEmitter::ParticlePosition(const Emission& e, float v0, float theta, float phi, float& x, float& y, float& z) const {
    const auto p = EmitterPhysics::PositionAt(EmitterPhysics::ConeVelocity(e.dir, v0, theta, phi), GetDrag(), e.ageS);
    if (p.y < 0.0f) {
        return false;
    }
    ToUnitBox(e, p, x, y, z);
    return true;
}

void DmxEmitter::ToUnitBox(const Emission& e, const EmitterPhysics::Vec3& m, float& x, float& y, float& z) const {
    x = e.x + m.x / _maxHeightM * e.aspectX;
    y = kNozzleY + m.y / _maxHeightM;
    z = e.z + m.z / _maxHeightM * e.aspectZ;
}

int DmxEmitter::GetChannelsPerHead() const {
    int c = 0;
    for (const auto& g : GetChannelGroups()) {
        c += (int)g.names.size();
    }
    return c;
}

int DmxEmitter::GroupChannel(int head, int group, int sub) const {
    if (head < 0 || head >= _numHeads || group < 0) {
        return -1;
    }
    const auto groups = GetChannelGroups();
    if (group >= (int)groups.size() || sub < 0 || sub >= (int)groups[group].names.size()) {
        return -1;
    }
    int before = 0;
    int perHead = 0;
    for (int g = 0; g < (int)groups.size(); ++g) {
        if (g < group) {
            before += (int)groups[g].names.size();
        }
        perHead += (int)groups[g].names.size();
    }
    const int width = (int)groups[group].names.size();
    // A shared arm channel in front of the heads moves them all up one.
    const int base = (IsArmShared() && _armLayout == ArmLayout::SharedFirst) ? 1 : 0;
    if (_channelLayout == ChannelLayout::PerHead) {
        return base + head * perHead + before + sub;
    }
    // Grouped: every head's first function, then every head's second, ...
    // Matches installs where pumps and lights are on separate DMX decoders.
    return base + before * _numHeads + head * width + sub;
}

std::vector<DmxEmitter::ChannelInfo> DmxEmitter::GetChannelInfo() const {
    std::vector<ChannelInfo> info(ComputeChannelCount());
    const auto groups = GetChannelGroups();
    for (int h = 0; h < _numHeads; ++h) {
        for (int g = 0; g < (int)groups.size(); ++g) {
            for (int s = 0; s < (int)groups[g].names.size(); ++s) {
                int idx = GroupChannel(h, g, s);
                if (idx >= 0 && idx < (int)info.size()) {
                    info[idx].head = h;
                    info[idx].role = s < (int)groups[g].roles.size() ? groups[g].roles[s] : ChannelRole::Height;
                }
            }
        }
    }
    const int shared = GetSharedArmChannel();
    if (shared >= 0 && shared < (int)info.size()) {
        info[shared].head = -1;
        info[shared].role = ChannelRole::Gate;
    }
    return info;
}

const std::vector<std::string>& DmxEmitter::GetBufferStyles() const {
    static const std::vector<std::string> styles = [] {
        std::vector<std::string> s = Model::DEFAULT_BUFFER_STYLES;
        s.insert(s.begin() + 1, PER_HEAD_BUFFER_STYLE);
        return s;
    }();
    return styles;
}

bool DmxEmitter::IsDmxBufferStyle(const std::string& style) const {
    return style != PER_HEAD_BUFFER_STYLE;
}

void DmxEmitter::GetBufferSize(const std::string& type, const std::string& camera, const std::string& transform,
                               int& BufferWi, int& BufferHi, int stagger) const {
    if (type == PER_HEAD_BUFFER_STYLE) {
        BufferHi = 1;
        BufferWi = _numHeads;
        return;
    }
    DmxModel::GetBufferSize(type, camera, transform, BufferWi, BufferHi, stagger);
}

void DmxEmitter::InitRenderBufferNodes(const std::string& type, const std::string& camera, const std::string& transform,
                                       std::vector<NodeBaseClassPtr>& newNodes, int& BufferWi, int& BufferHi, int stagger, bool deep) const {
    const bool perHead = type == PER_HEAD_BUFFER_STYLE;
    BufferHi = 1;
    BufferWi = perHead ? _numHeads : (int)Nodes.size();
    AppendChannelNodes(newNodes, perHead);
}

void DmxEmitter::InitGroupMemberNodes(const std::string& type, const std::string& camera, const std::string& transform,
                                      std::vector<NodeBaseClassPtr>& newNodes, int& BufferWi, int& BufferHi, int stagger) const {
    const int first = (int)newNodes.size();
    AppendChannelNodes(newNodes, true);
    const std::string style = type.starts_with("Per Model ") ? type.substr(10) : type;
    if (style == "Per Preview" || style == "Per Preview No Offset") {
        // Every channel of a head sits on the head's nozzle, so the head
        // lands on one spot of the preview.
        const auto info = GetChannelInfo();
        for (int n = first; n < (int)newNodes.size(); ++n) {
            const size_t cur = (size_t)(n - first);
            float x = 0.0f, z = 0.0f;
            GetHeadPosition(cur < info.size() ? std::max(0, info[cur].head) : 0, x, z);
            for (auto& coord : newNodes[n]->Coords) {
                coord.screenX = x;
                coord.screenY = kNozzleY;
                coord.screenZ = z;
            }
        }
        LayoutRenderBufferNodes(type, camera, transform, newNodes, first, BufferWi, BufferHi, stagger);
        return;
    }
    BufferWi = _numHeads;
    BufferHi = 1;
    ApplyTransform(transform, newNodes, BufferWi, BufferHi, first);
}

void DmxEmitter::AppendChannelNodes(std::vector<NodeBaseClassPtr>& newNodes, bool perHead) const {
    using Kind = EmitterChannelNode::Kind;
    const auto info = GetChannelInfo();
    std::shared_ptr<EmitterChannelNode::HeightTable> heights;
    if (perHead) {
        heights = std::make_shared<EmitterChannelNode::HeightTable>();
        for (int b = 0; b < 256; ++b) {
            (*heights)[b] = (uint16_t)HeightValueForLevel(b, _height16Bit);
        }
    }
    // Pixel effects drive a fire machine's output and arm only when the
    // model allows it; the DMX effect (the raw levels) always can.
    const bool pixelFires = !IsFireMachine() || _allowPixelFire;
    Kind armKind = Kind::Gate;
    if (IsFireMachine()) {
        armKind = IsArmHeld() ? Kind::Constant : (_armMode == ArmMode::FollowsFire && _allowPixelFire) ? Kind::Gate : Kind::Zero;
    }
    for (size_t cur = 0; cur < Nodes.size(); ++cur) {
        const ChannelInfo ci = cur < info.size() ? info[cur] : ChannelInfo();
        Kind kind = Kind::Level;
        switch (ci.role) {
        // A pixel's brightness is the height, through the calibration.
        case ChannelRole::Height: kind = !perHead ? Kind::Level : !pixelFires ? Kind::Zero : _height16Bit ? Kind::HeightCoarse : Kind::Height; break;
        case ChannelRole::HeightFine: kind = !perHead ? Kind::Level : pixelFires ? Kind::HeightFine : Kind::Zero; break;
        case ChannelRole::Red: kind = Kind::Red; break;
        case ChannelRole::Green: kind = Kind::Green; break;
        case ChannelRole::Blue: kind = Kind::Blue; break;
        case ChannelRole::White: kind = Kind::White; break;
        // Outside "Per Head" the valve/arm keeps the raw level, so a value
        // set with the DMX effect reaches the controller unchanged.
        case ChannelRole::Gate: kind = perHead ? armKind : Kind::Level; break;
        case ChannelRole::Trigger: kind = !perHead ? Kind::Level : pixelFires ? Kind::Gate : Kind::Zero; break;
        // A pixel says nothing about aim, so Per Head holds pan and tilt at
        // the middle of their range: the fixed aim.
        case ChannelRole::Pan:
        case ChannelRole::Tilt: kind = perHead ? Kind::Center : Kind::Level; break;
        default: break;
        }
        if (ci.role == ChannelRole::Fan) {
            kind = !perHead ? Kind::Level : _fanMode == FanMode::Held ? Kind::Constant : _fanMode == FanMode::FollowsOutput ? Kind::Gate : Kind::Zero;
        }
        const uint8_t gateOn = ci.role == ChannelRole::Trigger ? 255 : ci.role == ChannelRole::Fan ? (uint8_t)_fanLevel : GetGateOnValue();
        newNodes.push_back(NodeBaseClassPtr(new EmitterChannelNode(*Nodes[cur], kind, gateOn, heights)));
        for (auto& coord : newNodes.back()->Coords) {
            coord.bufX = perHead ? std::max(0, ci.head) : (int)cur;
            coord.bufY = 0;
        }
    }
}

float DmxEmitter::ReadHeightCommand(int coarse, int fine, const ChannelSource& value, bool* running) const {
    if (running != nullptr) {
        *running = false;
    }
    if (coarse < 0) {
        return 0.0f;
    }
    const bool wide = fine >= 0;
    const int raw = wide ? (value(coarse) << 8) | value(fine) : value(coarse);
    if (running != nullptr) {
        *running = raw > 0;
    }
    const int scale = wide ? 257 : 1;
    return EmitterPhysics::CommandFromValue(raw - _heightStart * scale, (_heightMax - _heightStart) * scale, _heightGamma);
}

int DmxEmitter::HeightValueForLevel(int level, bool sixteenBit) const {
    if (level <= 0) {
        return 0;
    }
    const float v = (float)_heightStart + (float)(_heightMax - _heightStart) * (float)std::min(level, 255) / 255.0f;
    return (int)std::lround(sixteenBit ? v * 257.0f : v);
}

DmxEmitter::HeadState DmxEmitter::ReadCurrentHeadState(int head) const {
    return ReadHeadState(head, [this](int ch) { return ch < 0 ? 0 : GetChannelValue(ch, false); });
}

std::vector<DmxEmitter::TimingIssue> DmxEmitter::CheckOutputTiming(int numFrames, int frameMs,
                                                                   const std::function<int(int frame, int ch)>& channel) const {
    std::vector<TimingIssue> issues;
    if (numFrames <= 0 || frameMs <= 0) {
        return issues;
    }
    std::vector<TimingEvent> events;
    std::vector<std::vector<HeadState>> states((size_t)_numHeads, std::vector<HeadState>((size_t)numFrames));
    for (int h = 0; h < _numHeads; ++h) {
        for (int f = 0; f < numFrames; ++f) {
            states[(size_t)h][(size_t)f] = ReadHeadState(h, [&channel, f](int ch) { return ch < 0 ? 0 : channel(f, ch); });
        }
        FindTimingEvents(h, states[(size_t)h], frameMs, events);
    }
    FindModelTimingEvents(states, frameMs, events);
    // One issue per rule: which heads, how often, and the first time.
    std::map<int, std::vector<TimingEvent>> byRule;
    for (const auto& e : events) {
        byRule[e.rule].push_back(e);
    }
    for (auto& [rule, list] : byRule) {
        std::sort(list.begin(), list.end(), [](const TimingEvent& a, const TimingEvent& b) {
            return a.timeMs != b.timeMs ? a.timeMs < b.timeMs : a.head < b.head;
        });
        std::set<int> heads;
        for (const auto& e : list) {
            if (e.head >= 0) {
                heads.insert(e.head + 1);
            }
        }
        std::string headList;
        for (int h : heads) {
            headList += (headList.empty() ? "" : ", ") + std::to_string(h);
        }
        const int first = list.front().timeMs;
        TimingIssue issue;
        issue.timeMs = first;
        std::string label = GetHeadLabel();
        std::transform(label.begin(), label.end(), label.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        // Model-wide rules (head -1) name no heads.
        const std::string who = heads.empty() ? "" : fmt::format(" {}{} {}", label, heads.size() == 1 ? "" : "s", headList);
        issue.message = fmt::format("    WARN: {} '{}'{}: {} ({} time{}, first at {}:{:02d}.{:03d}).",
                                    GetTypeLabel(), GetName(), who,
                                    TimingRuleMessage(rule), list.size(), list.size() == 1 ? "" : "s",
                                    first / 60000, (first / 1000) % 60, first % 1000);
        issues.push_back(std::move(issue));
    }
    return issues;
}

void DmxEmitter::FindLongRuns(int head, const std::vector<HeadState>& states, int frameMs, int maxRunMs, int rule, std::vector<TimingEvent>& out) {
    if (maxRunMs <= 0) {
        return;
    }
    int runStart = -1;
    bool reported = false;
    for (size_t f = 0; f < states.size(); ++f) {
        const int t = (int)f * frameMs;
        if (!states[f].running) {
            runStart = -1;
            reported = false;
            continue;
        }
        if (runStart < 0) {
            runStart = t;
        }
        if (!reported && t + frameMs - runStart > maxRunMs) {
            out.push_back({ rule, head, runStart });
            reported = true;
        }
    }
}

void DmxEmitter::FindLowFan(int head, const std::vector<HeadState>& states, int frameMs, int rule, std::vector<TimingEvent>& out) const {
    bool low = false;
    for (size_t f = 0; f < states.size(); ++f) {
        const HeadState& hs = states[f];
        const bool now = hs.running && hs.fanRaw >= 0 && hs.fanRaw < _fanMin;
        if (now && !low) {
            out.push_back({ rule, head, (int)f * frameMs });
        }
        low = now;
    }
}

void DmxEmitter::GetHeadPosition(int head, float& x, float& z) const {
    x = 0.0f;
    z = 0.0f;
    if (_numHeads <= 1) {
        return;
    }
    if (_arrangement == Arrangement::Ring) {
        float a = 2.0f * kPi * (float)head / (float)_numHeads;
        x = 0.45f * std::cos(a);
        z = 0.45f * std::sin(a);
    } else {
        x = -0.5f + ((float)head + 0.5f) / (float)_numHeads;
    }
}

std::vector<std::string> DmxEmitter::GenerateNodeNames() const {
    std::vector<std::string> names = DmxModel::GenerateNodeNames();
    const auto groups = GetChannelGroups();
    for (int i = 0; i < _numHeads; ++i) {
        std::string pfx = _numHeads == 1 ? "" : fmt::format("{} {} ", GetHeadLabel(), i + 1);
        for (int g = 0; g < (int)groups.size(); ++g) {
            for (int s = 0; s < (int)groups[g].names.size(); ++s) {
                int idx = GroupChannel(i, g, s);
                if (idx < 0 || idx >= (int)names.size() || !names[idx].empty()) {
                    continue;
                }
                const std::string& n = groups[g].names[s];
                names[idx] = (!n.empty() && n[0] == '-') ? "-" + pfx + n.substr(1) : pfx + n;
            }
        }
    }
    const int shared = GetSharedArmChannel();
    if (shared >= 0 && shared < (int)names.size() && names[shared].empty()) {
        names[shared] = GetArmLabel();
    }
    return names;
}

std::list<std::string> DmxEmitter::CheckModelSettings() {
    std::list<std::string> res;
    if (ComputeChannelCount() > 512) {
        res.push_back(fmt::format("    WARN: {} '{}' uses {} channels, more than one DMX universe. Make sure the controller output it is on can carry them all.", GetTypeLabel(), GetName(), ComputeChannelCount()));
    }
    if (IsFireMachine() && _allowPixelFire) {
        res.push_back(fmt::format("    WARN: {} '{}' lets pixel effects fire it. Any lit pixel from an effect on the model or a group it is in (Per Head) fires it.", GetTypeLabel(), GetName()));
    }
    if (HasFanChannel() && _fanMode != FanMode::DmxOnly && _fanLevel < _fanMin) {
        res.push_back(fmt::format("    WARN: {} '{}' has its Fan Level ({}) below its Min Fan ({}), so pixel effects run it with too little air.", GetTypeLabel(), GetName(), _fanLevel, _fanMin));
    }
    if (IsFireMachine() && HasArmChannel() && _armMode == ArmMode::FollowsFire && !IsArmShared() && !_allowPixelFire) {
        res.push_back(fmt::format("    WARN: {} '{}' has its arm set to follow fire, but pixel effects can't fire it, so only the DMX effect sets the arm.", GetTypeLabel(), GetName()));
    }
    res.splice(res.end(), DmxModel::CheckModelSettings());
    return res;
}

void DmxEmitter::InitModel() {
    _dmxChannelCount = ComputeChannelCount();
    // Reinitialize() reaches here without UpdateChannels() clearing the old
    // nodes first, and a head-count change resizes the node list.
    Nodes.clear();
    DmxModel::InitModel();
    screenLocation.SetRenderSize(1, 1, 1);

    std::string names;
    for (const auto& n : GenerateNodeNames()) {
        if (!names.empty()) {
            names += ",";
        }
        names += n;
    }
    // Preserve user-edited names unless the channel map itself changed.
    SetNodeNames(names, _updateNodeNames);
    _updateNodeNames = false;
}

void DmxEmitter::DrawModel(IModelPreview* preview, xlGraphicsProgram* sprogram, xlGraphicsProgram* tprogram, bool active, bool is3d) {
    auto vac = sprogram->getAccumulator();
    auto tvac = tprogram->getAccumulator();

    xlColor baseColor(110, 110, 120);
    xlColor headColor(60, 60, 60);
    ApplyTransparency(baseColor, transparency, transparency);
    ApplyTransparency(headColor, transparency, transparency);

    // Base outline: a line for a row of heads, a circle for a ring.
    int lineStart = vac->getCount();
    if (_arrangement == Arrangement::Ring && _numHeads > 1) {
        constexpr int segs = 48;
        for (int s = 0; s < segs; ++s) {
            float a0 = 2.0f * kPi * (float)s / (float)segs;
            float a1 = 2.0f * kPi * (float)(s + 1) / (float)segs;
            vac->AddVertex(0.5f * std::cos(a0), -0.5f, 0.5f * std::sin(a0), baseColor);
            vac->AddVertex(0.5f * std::cos(a1), -0.5f, 0.5f * std::sin(a1), baseColor);
        }
    } else {
        vac->AddVertex(-0.5f, -0.5f, 0.0f, baseColor);
        vac->AddVertex(0.5f, -0.5f, 0.0f, baseColor);
    }
    int lineEnd = vac->getCount();

    int triStart = vac->getCount();
    const float headHalf = std::min(0.02f, 0.3f / (float)_numHeads);
    for (int i = 0; i < _numHeads; ++i) {
        float x, z;
        GetHeadPosition(i, x, z);
        vac->AddRectAsTriangles(x - headHalf, -0.5f, x + headHalf, -0.47f, z, headColor);
    }
    int triEnd = vac->getCount();
    sprogram->addStep([=](xlGraphicsContext* ctx) {
        ctx->drawLines(vac, lineStart, lineEnd - lineStart);
        ctx->drawTriangles(vac, triStart, triEnd - triStart);
    });

    // Keep the spray's proportions physical when the box is not square.
    const float sy = std::abs(screenLocation.GetScaleY());
    const float sx = std::abs(screenLocation.GetScaleX());
    const float sz = std::abs(screenLocation.GetScaleZ());
    const float aspectX = sx > 0.0001f ? sy / sx : 1.0f;
    const float aspectZ = sz > 0.0001f ? sy / sz : 1.0f;

    if (!active) {
        // Layout editing: draw the path each head throws along at full output
        // with its fixed aim, so jets can be aimed at a target.
        xlColor guide = GetGuideColor();
        const float k = GetDrag();
        const float v0 = EmitterPhysics::DragLaunchSpeed(_maxHeightM, k);
        int gStart = tvac->getCount();
        for (int i = 0; i < _numHeads; ++i) {
            Emission e;
            e.aspectX = aspectX;
            e.aspectZ = aspectZ;
            GetHeadPosition(i, e.x, e.z);
            e.dir = GetAimDirection(i, 0.5f, 0.5f);
            float px = e.x, py = -0.47f, pz = e.z;
            if (!IsBallistic()) {
                // A straight reach along the aim, full height long.
                float qx, qy, qz;
                ToUnitBox(e, { e.dir.x * _maxHeightM, e.dir.y * _maxHeightM, e.dir.z * _maxHeightM }, qx, qy, qz);
                tvac->AddVertex(px, py, pz, guide);
                tvac->AddVertex(qx, qy, qz, guide);
                continue;
            }
            const float flight = EmitterPhysics::DragFlightTime(v0 * e.dir.y, k);
            constexpr int segs = 32;
            for (int s = 1; s <= segs; ++s) {
                e.ageS = flight * (float)s / (float)segs * 0.999f;
                float qx, qy, qz;
                if (!ParticlePosition(e, v0, 0.0f, 0.0f, qx, qy, qz)) {
                    break;
                }
                tvac->AddVertex(px, py, pz, guide);
                tvac->AddVertex(qx, qy, qz, guide);
                px = qx;
                py = qy;
                pz = qz;
            }
        }
        int gEnd = tvac->getCount();
        if (gEnd > gStart) {
            tprogram->addStep([=](xlGraphicsContext* ctx) {
                ctx->drawLines(tvac, gStart, gEnd - gStart);
            });
        }
        return;
    }

    const EmitterAxes responses = HistoryResponses();
    const int64_t now = preview->getCurrentFrameTime();
    const int64_t ignitionMs = std::max(0, GetIgnitionDelayMs());
    const int64_t keepMs = GetPreviewMemoryMs();
    PreviewState& st = AdvanceHistories(preview);

    const int64_t emissionsPerHead = keepMs / kEmitIntervalMs + 1;
    const int particles = std::clamp((int)(kParticleBudget / std::max<int64_t>(1, emissionsPerHead * _numHeads)), 1, kMaxParticlesPerEmission);

    const auto procKinds = GetProceduralKinds();
    const bool procedural = !procKinds.empty();
    const bool shapes = DrawsShapes();
    // Where the camera looks from, in the heads' metre space. Metres map to
    // the unit box scaled by (aspectX, 1, aspectZ) / max height, the box is
    // drawn scaled by the location's scale and then placed by the model
    // matrix (which holds no scale), and the view matrix takes it to the
    // camera. That chain is a rotation and one overall scale, so the rows of
    // the normalised result are the camera's axes.
    EmitterPhysics::Vec3 viewAxes[3] = { { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } };
    if ((procedural || shapes) && is3d) {
        const glm::vec3 boxScale = GetModelScreenLocation().GetScaleMatrix();
        const glm::mat4 vm = preview->GetViewMatrix() * GetModelScreenLocation().GetModelMatrix() *
                             glm::scale(glm::mat4(1.0f), glm::vec3(boxScale.x * aspectX, boxScale.y, boxScale.z * aspectZ));
        for (int r = 0; r < 3; ++r) {
            EmitterPhysics::Vec3 v{ vm[0][r], vm[1][r], vm[2][r] };
            const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
            if (l > 1e-6f) {
                viewAxes[r] = { v.x / l, v.y / l, v.z / l };
            }
        }
    }
    std::vector<HeadNow> heads;
    int pStart = tvac->getCount();
    for (int i = 0; i < _numHeads; ++i) {
        EmitterHistory& hist = st.heads[i];
        if (procedural || shapes) {
            HeadNow hn;
            hn.at.head = i;
            hn.at.aspectX = aspectX;
            hn.at.aspectZ = aspectZ;
            GetHeadPosition(i, hn.at.x, hn.at.z);
            hn.history = &hist;
            hn.responses = responses;
            hn.viewRight = viewAxes[0];
            hn.viewUp = viewAxes[1];
            hn.viewFwd = viewAxes[2];
            heads.push_back(hn);
        }

        if (shapes) {
            continue;
        }
        Emission e;
        e.head = i;
        e.aspectX = aspectX;
        e.aspectZ = aspectZ;
        e.particles = particles;
        GetHeadPosition(i, e.x, e.z);
        int64_t k0 = (int64_t)std::ceil((double)(now - keepMs) / kEmitIntervalMs);
        int64_t k1 = (int64_t)std::floor((double)now / kEmitIntervalMs);
        for (int64_t k = k0; k <= k1; ++k) {
            double t = (double)(k * kEmitIntervalMs);
            bool enabled;
            EmitterAxes cmd;
            // What leaves the head at t was commanded an ignition delay earlier.
            if (!hist.StateAt(t - (double)ignitionMs, responses, cmd, enabled, e.color) || !enabled || cmd[kAxisHeight] < 0.002f) {
                continue;
            }
            e.command = cmd[kAxisHeight];
            e.fan = cmd[kAxisFan];
            e.dir = GetAimDirection(i, cmd[kAxisPan], cmd[kAxisTilt]);
            e.index = k;
            e.ageS = (float)(((double)now - t) / 1000.0);
            EmitParticles(e, tvac);
        }
    }
    int pEnd = tvac->getCount();
    if (shapes) {
        const int sStart = tvac->getCount();
        BuildShapes(heads, now, tvac);
        const int sEnd = tvac->getCount();
        if (sEnd > sStart) {
            tprogram->addStep([=](xlGraphicsContext* ctx) {
                ctx->drawTriangles(tvac, sStart, sEnd - sStart);
            });
        }
        return;
    }
    std::vector<ProceduralQuads> quads;
    if (procedural) {
        BuildProceduralQuads(heads, now, quads);
    }
    const float pointSize = std::max(1.5f, (float)(preview->calcPixelSize(pixelSize) * preview->getViewScale()) * GetPointScale());
    if (pEnd > pStart || !quads.empty()) {
        tprogram->addStep([=](xlGraphicsContext* ctx) {
            bool supported = procedural;
            for (auto k : procKinds) {
                supported = supported && ctx->supportsProcedural(k);
            }
            if (supported) {
                if (quads.empty()) {
                    return;
                }
                xlVertexTextureAccumulator* va = ctx->createVertexTextureAccumulator();
                for (const auto& q : quads) {
                    for (size_t v = 0; v + 4 < q.verts.size(); v += 5) {
                        va->AddVertex(q.verts[v], q.verts[v + 1], q.verts[v + 2], q.verts[v + 3], q.verts[v + 4]);
                    }
                }
                int start = 0;
                for (const auto& q : quads) {
                    int n = (int)(q.verts.size() / 5);
                    ctx->drawProcedural(q.kind, va, q.params, start, n);
                    start += n;
                }
                delete va;
            } else if (pEnd > pStart) {
                ctx->drawPoints(tvac, pointSize, true, pStart, pEnd - pStart);
            }
        });
    }
}

EmitterAxes DmxEmitter::HistoryResponses() const {
    const float response = (float)_responseMs;
    return { response, (float)_motionResponseMs, (float)_motionResponseMs, response };
}

int64_t DmxEmitter::GetPreviewMemoryMs() const {
    return GetMaxParticleLifeMs() + std::max(0, GetIgnitionDelayMs()) + 2 * kEmitIntervalMs;
}

DmxEmitter::PreviewState& DmxEmitter::AdvanceHistories(IModelPreview* preview) {
    PreviewState& st = _previewStates[preview->getName()];
    if ((int)st.heads.size() != _numHeads) {
        st.heads.assign(_numHeads, EmitterHistory());
    }
    const EmitterAxes responses = HistoryResponses();
    const int64_t now = preview->getCurrentFrameTime();
    const int64_t keepMs = GetPreviewMemoryMs();
    for (int i = 0; i < _numHeads; ++i) {
        HeadState hs = ReadCurrentHeadState(i);
        const int panCh = _hasPan ? GetRoleChannel(i, ChannelRole::Pan) : -1;
        const int tiltCh = _hasTilt ? GetRoleChannel(i, ChannelRole::Tilt) : -1;
        const EmitterAxes targets{ hs.target,
                                   panCh >= 0 ? (float)GetChannelValue(panCh, false) / 255.0f : 0.5f,
                                   tiltCh >= 0 ? (float)GetChannelValue(tiltCh, false) / 255.0f : 0.5f,
                                   hs.fan };
        st.heads[i].Advance(now, targets, hs.enabled, hs.color, responses, keepMs);
    }
    return st;
}

void DmxEmitter::AdvancePreviewState(IModelPreview* preview) {
    AdvanceHistories(preview);
}

void DmxEmitter::DisplayModelOnWindow(IModelPreview* preview, xlGraphicsContext* ctx,
                                      xlGraphicsProgram* sprogram, xlGraphicsProgram* tprogram, bool is_3d,
                                      const xlColor* c, bool allowSelected, bool wiring,
                                      bool highlightFirst, int highlightpixel,
                                      float* boundingBox) {
    if (!IsActive()) {
        return;
    }

    screenLocation.PrepareToDraw(is_3d, allowSelected);
    screenLocation.UpdateBoundingBox(Nodes);
    if (boundingBox) {
        boundingBox[0] = -0.5;
        boundingBox[1] = -0.5;
        boundingBox[2] = -0.5;
        boundingBox[3] = 0.5;
        boundingBox[4] = 0.5;
        boundingBox[5] = 0.5;
    }

    auto pushModelMatrix = [=, this](xlGraphicsContext* ctx) {
        ctx->PushMatrix();
        if (!is_3d) {
            // not 3d, flatten to the 0.5 plane
            ctx->Translate(0, 0, 0.5f);
            ctx->ScaleViewMatrix(1.0f, 1.0f, 0.001f);
        }
        GetModelScreenLocation().ApplyModelViewMatrices(ctx);
    };
    sprogram->addStep(pushModelMatrix);
    tprogram->addStep(pushModelMatrix);
    DrawModel(preview, sprogram, tprogram, !allowSelected, is_3d);
    sprogram->addStep([](xlGraphicsContext* ctx) { ctx->PopMatrix(); });
    tprogram->addStep([](xlGraphicsContext* ctx) { ctx->PopMatrix(); });

    if ((Selected() || (Highlighted() && is_3d)) && c != nullptr && allowSelected) {
        if (is_3d) {
            GetModelScreenLocation().DrawHandles(tprogram, preview->GetCameraZoomForHandles(), preview->GetHandleScale(), Highlighted(), IsFromBase());
        } else {
            GetModelScreenLocation().DrawHandles(tprogram, preview->GetCameraZoomForHandles(), preview->GetHandleScale(), IsFromBase());
        }
    }
}

void DmxEmitter::DisplayEffectOnWindow(IModelPreview* preview, double pointSize) {
    if (!IsActive() && preview->IsNoCurrentModel()) {
        return;
    }

    bool mustEnd = false;
    xlGraphicsContext* ctx = preview->getCurrentGraphicsContext();
    if (ctx == nullptr) {
        if (preview->StartDrawing(pointSize)) {
            ctx = preview->getCurrentGraphicsContext();
            mustEnd = true;
        }
    }
    if (ctx) {
        int w = preview->getWidth();
        int h = preview->getHeight();
        float scaleX = float(w) * 0.95f / float(GetModelScreenLocation().RenderWi);
        float scaleY = float(h) * 0.95f / float(GetModelScreenLocation().RenderHt);

        float aspect = screenLocation.GetScaleX();
        aspect /= screenLocation.GetScaleY();
        if (scaleY < scaleX) {
            scaleX = scaleY * aspect;
        } else {
            scaleY = scaleX / aspect;
        }

        auto push = [=](xlGraphicsContext* ctx) {
            ctx->PushMatrix();
            ctx->Translate(w / 2.0f, h / 2.0f, 0.5f);
            ctx->Scale(scaleX, scaleY, 0.001f);
        };
        preview->getCurrentTransparentProgram()->addStep(push);
        preview->getCurrentSolidProgram()->addStep(push);
        DrawModel(preview, preview->getCurrentSolidProgram(), preview->getCurrentTransparentProgram(), true);
        preview->getCurrentTransparentProgram()->addStep([](xlGraphicsContext* ctx) { ctx->PopMatrix(); });
        preview->getCurrentSolidProgram()->addStep([](xlGraphicsContext* ctx) { ctx->PopMatrix(); });
    }
    if (mustEnd) {
        preview->EndDrawing();
    }
}

void DmxEmitter::VaporPuffFrame(const EmitterPhysics::Vec3& a, EmitterPhysics::Vec3& side, EmitterPhysics::Vec3& up) {
    // side = (0, 1, 0) x a, level, so that up = a x side points upward for a
    // level axis; for an upright axis, +x so the puff faces the flat 2D view.
    EmitterPhysics::Vec3 s{ a.z, 0.0f, -a.x };
    float sl = std::sqrt(s.x * s.x + s.z * s.z);
    if (sl < 0.001f) {
        s = { 1.0f, 0.0f, 0.0f };
        sl = 1.0f;
    }
    side = { s.x / sl, 0.0f, s.z / sl };
    up = { a.y * side.z - a.z * side.y, a.z * side.x - a.x * side.z, a.x * side.y - a.y * side.x };
}

void DmxEmitter::AddVaporPuff(const HeadNow& hn, const VaporPuff& puff, int seed, std::vector<float>& verts) const {
    using EmitterPhysics::Vec3;
    // Too faint to survive packing (xlPackVaporUV): nothing to draw.
    if (puff.density < 0.5f / 255.0f) {
        return;
    }
    auto dot = [](const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
    const Vec3& right = hn.viewRight;
    const Vec3& upView = hn.viewUp;
    const Vec3& fwd = hn.viewFwd;
    Vec3 side, up;
    VaporPuffFrame(puff.axis, side, up);
    // Lay the quad along the puff's axis as the camera sees it (so a long
    // puff stays long), or upright when the axis points at the camera.
    const float ar = dot(puff.axis, right);
    const float au = dot(puff.axis, upView);
    const float al = std::sqrt(ar * ar + au * au);
    Vec3 w1 = al > 0.05f ? Vec3{ (right.x * ar + upView.x * au) / al, (right.y * ar + upView.y * au) / al, (right.z * ar + upView.z * au) / al }
                         : upView;
    Vec3 w2{ fwd.y * w1.z - fwd.z * w1.y, fwd.z * w1.x - fwd.x * w1.z, fwd.x * w1.y - fwd.y * w1.x };
    // The shader lights the puff from v = 1: run v up the screen.
    if (std::abs(dot(w2, upView)) > std::abs(dot(w1, upView))) {
        std::swap(w1, w2);
    }
    if (dot(w1, upView) < 0.0f) {
        w1 = { -w1.x, -w1.y, -w1.z };
    }
    // Half the ellipsoid's width across the screen direction w.
    auto extent = [&](const Vec3& w) {
        const float a = puff.rAxis * dot(puff.axis, w);
        const float b = puff.rSide * dot(side, w);
        const float c = puff.rUp * dot(up, w);
        return std::sqrt(a * a + b * b + c * c);
    };
    const float ev = extent(w1);
    const float eu = extent(w2);
    const Vec3 along{ w1.x * ev, w1.y * ev, w1.z * ev };
    const Vec3 across{ w2.x * eu, w2.y * eu, w2.z * eu };
    // The quad runs from sv = lo to hi (in half-extents along w1). A puff
    // clipped at the nozzle loses the end that points back at it, when the
    // camera sees the jet side-on enough for that end to be the nozzle's.
    float lo = -1.0f;
    float hi = 1.0f;
    const float aw = dot(puff.axis, w1);
    if (puff.clipAtNozzle && ev > 1e-6f && std::abs(aw) > 0.3f) {
        const float sn = -dot(puff.center, w1) / ev;
        if (aw > 0.0f) {
            lo = std::max(lo, sn);
        } else {
            hi = std::min(hi, sn);
        }
        if (hi - lo < 1e-3f) {
            return;
        }
    }
    const float corner[4][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f }, { 0.0f, 1.0f } };
    for (int idx : { 0, 1, 2, 0, 2, 3 }) {
        const float su = corner[idx][0] * 2.0f - 1.0f;
        const float sv = corner[idx][1] > 0.5f ? hi : lo;
        const float tv = (sv + 1.0f) * 0.5f;
        const Vec3 m{ puff.center.x + across.x * su + along.x * sv,
                      puff.center.y + across.y * su + along.y * sv,
                      puff.center.z + across.z * su + along.z * sv };
        float x, y, z, pu, pv;
        ToUnitBox(hn.at, m, x, y, z);
        xlPackVaporUV(corner[idx][0], tv, seed, puff.density, pu, pv);
        verts.insert(verts.end(), { x, y, z, pu, pv });
    }
}
