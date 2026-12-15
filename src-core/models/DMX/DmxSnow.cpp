/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "DmxSnow.h"

#include <algorithm>
#include <cmath>

#include <spdlog/fmt/fmt.h>

#include "../../graphics/xlGraphicsAccumulators.h"

namespace {
constexpr float kTwoPi = 6.28318530718f;
// How quickly the air carrying the foam slows (s).
constexpr float kCarryS = 0.7f;
// Slowest and fastest fall once the air has let go (m/s).
constexpr float kFallMin = 0.45f;
constexpr float kFallRange = 0.45f;
} // namespace

DmxSnow::DmxSnow(const ModelManager& manager) :
    DmxEmitter(manager, 1, 6.0f, 500, 35.0f) {
    DisplayAs = DisplayAsType::DmxSnow;
    // Most machines blow up and out.
    _fixedTilt = 40.0f;
    _hasFan = true;
    _dropM = 4.0f;
    _dmxChannelCount = ComputeChannelCount();
}

DmxSnow::~DmxSnow() {
}

std::vector<DmxEmitter::ChannelGroup> DmxSnow::GetChannelGroups() const {
    using R = ChannelRole;
    std::vector<ChannelGroup> g;
    g.push_back(_height16Bit ? ChannelGroup{ { "Output", "-Output Fine" }, { R::Height, R::HeightFine } }
                             : ChannelGroup{ { "Output" }, { R::Height } });
    AppendFanGroup(g);
    AppendMotionGroups(g);
    return g;
}

DmxEmitter::HeadState DmxSnow::ReadHeadState(int head, const ChannelSource& value) const {
    HeadState hs;
    hs.target = ReadHeightCommand(GetOutputChannel(head), GetOutputFineChannel(head), value, &hs.running);
    ReadFan(head, value, hs);
    return hs;
}

void DmxSnow::SetMaxRunS(float s) {
    _maxRunS = std::clamp(s, 0.0f, 3600.0f);
}

void DmxSnow::FindTimingEvents(int head, const std::vector<HeadState>& states, int frameMs, std::vector<TimingEvent>& out) const {
    FindLowFan(head, states, frameMs, kLowFan, out);
    FindLongRuns(head, states, frameMs, (int)std::lround(_maxRunS * 1000.0f), kLongRun, out);
}

std::string DmxSnow::TimingRuleMessage(int rule) const {
    if (rule == kLowFan) {
        return fmt::format("its fluid pump runs with the fan below {} (Min Fan), so the fluid drips instead of blowing out", _fanMin);
    }
    return fmt::format("it runs for more than {:g} s without a break (Max Run)", _maxRunS);
}

float DmxSnow::FlakeLife(float throwM, float dropM) {
    // Landing takes longest for the slowest flake from the highest point.
    return std::min(60.0f, (1.25f * std::max(throwM, 0.0f) + std::max(dropM, 0.0f)) / kFallMin + kCarryS + 0.2f);
}

int64_t DmxSnow::GetMaxParticleLifeMs() const {
    return (int64_t)(FlakeLife(_maxHeightM, _dropM) * 1000.0f);
}

bool DmxSnow::FlakeAt(const EmitterPhysics::Vec3& dir, float throwM, float sprayDeg, float dropM, float fan, float ageS,
                      const std::array<float, 5>& r, EmitterPhysics::Vec3& pos) {
    using namespace EmitterPhysics;
    if (ageS < 0.0f) {
        return false;
    }
    // The fan throws it; with no air it only dribbles out.
    const float reach = std::max(throwM, 0.0f) * (0.1f + 0.9f * std::clamp(fan, 0.0f, 1.0f)) * (0.75f + 0.5f * r[0]);
    const Vec3 d = ConeVelocity(dir, 1.0f, SprayHalfAngle(sprayDeg) * std::sqrt(r[1]), kTwoPi * r[2]);
    const float carried = 1.0f - std::exp(-ageS / kCarryS);
    // It starts to fall as the air slows: the integral of vFall * carried.
    const float vFall = kFallMin + kFallRange * r[3];
    const float fallen = vFall * (ageS - kCarryS * carried);
    // Flutter from side to side, more once it is drifting.
    float sx = -d.z;
    float sz = d.x;
    const float sl = std::sqrt(sx * sx + sz * sz);
    if (sl > 0.05f) {
        sx /= sl;
        sz /= sl;
    } else {
        sx = 1.0f;
        sz = 0.0f;
    }
    const float w = kTwoPi * (0.4f + 0.4f * r[4]);
    const float amp = 0.12f * carried * (0.5f + r[4]);
    const float sway = amp * std::sin(w * ageS + kTwoPi * r[1]);
    const float bob = 0.5f * amp * std::cos(1.3f * w * ageS + kTwoPi * r[0]);
    pos = { d.x * reach * carried + sx * sway - sz * bob,
            d.y * reach * carried - fallen,
            d.z * reach * carried + sz * sway + sx * bob };
    return pos.y > -dropM;
}

void DmxSnow::EmitParticles(const Emission& e, xlVertexColorAccumulator* tvac) const {
    xlColor col(245, 248, 255, 225);
    for (int i = 0; i < e.particles; ++i) {
        // More output, more flakes.
        if (EmitterPhysics::Hash01(e.head, e.index, 40 + i) >= e.command) {
            continue;
        }
        std::array<float, 5> r;
        for (int k = 0; k < 5; ++k) {
            r[k] = EmitterPhysics::Hash01(e.head, e.index, 100 + i * 8 + k);
        }
        EmitterPhysics::Vec3 m;
        if (!FlakeAt(e.dir, _maxHeightM, _sprayAngle, _dropM, e.fan, e.ageS, r, m)) {
            continue;
        }
        float x, y, z;
        ToUnitBox(e, m, x, y, z);
        tvac->AddVertex(x, y, z, col);
    }
}
