/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "DmxSmoke.h"

#include <algorithm>
#include <cmath>

#include <spdlog/fmt/fmt.h>

#include "../../graphics/xlGraphicsAccumulators.h"

namespace {
// How far (m) a puff has blown `ageS` after leaving a nozzle that throws it
// `reachM`: fast at first, then carried on by the air it pushed.
float Travel(float reachM, float ageS) {
    constexpr float kSlowS = 0.5f;
    constexpr float kDrift = 0.25f; // m/s
    return reachM * (1.0f - std::exp(-ageS / kSlowS)) + kDrift * ageS;
}

const xlColor kSmoke(215, 218, 225);
} // namespace

DmxSmoke::DmxSmoke(const ModelManager& manager) :
    DmxEmitter(manager, 1, 3.0f, 300, 30.0f) {
    DisplayAs = DisplayAsType::DmxSmoke;
    // Most machines blow out sideways.
    _fixedTilt = 80.0f;
    _dmxChannelCount = ComputeChannelCount();
}

DmxSmoke::~DmxSmoke() {
}

std::vector<DmxEmitter::ChannelGroup> DmxSmoke::GetChannelGroups() const {
    using R = ChannelRole;
    std::vector<ChannelGroup> g;
    g.push_back(_height16Bit ? ChannelGroup{ { "Output", "-Output Fine" }, { R::Height, R::HeightFine } }
                             : ChannelGroup{ { "Output" }, { R::Height } });
    AppendMotionGroups(g);
    return g;
}

DmxEmitter::HeadState DmxSmoke::ReadHeadState(int head, const ChannelSource& value) const {
    HeadState hs;
    hs.target = ReadHeightCommand(GetOutputChannel(head), GetOutputFineChannel(head), value, &hs.running);
    return hs;
}

void DmxSmoke::SetMaxRunS(float s) {
    _maxRunS = std::clamp(s, 0.0f, 3600.0f);
}

void DmxSmoke::FindTimingEvents(int head, const std::vector<HeadState>& states, int frameMs, std::vector<TimingEvent>& out) const {
    const int maxRunMs = (int)std::lround(_maxRunS * 1000.0f);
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
            out.push_back({ kLongRun, head, runStart });
            reported = true;
        }
    }
}

std::string DmxSmoke::TimingRuleMessage(int rule) const {
    return fmt::format("it runs for more than {:g} s without a break. Most machines can't keep their heater up that long and start to sputter", _maxRunS);
}

float DmxSmoke::PuffLife(SmokeStyle style) {
    return style == SmokeStyle::LowFog ? 9.0f : 7.0f;
}

int64_t DmxSmoke::GetMaxParticleLifeMs() const {
    return (int64_t)(PuffLife(_style) * 1000.0f) + kPuffIntervalMs;
}

DmxEmitter::VaporPuff DmxSmoke::PuffAt(SmokeStyle style, const EmitterPhysics::Vec3& dir, float throwM, float output, float ageS,
                                       float intervalS, float r1, float r2) {
    using namespace EmitterPhysics;
    VaporPuff p;
    p.axis = dir;
    const float life = PuffLife(style);
    if (ageS < 0.0f || ageS >= life || output <= 0.0f || throwM <= 0.0f) {
        return p;
    }
    // More output throws it further.
    const float reach = throwM * (0.4f + 0.6f * std::min(output, 1.0f));
    // Stretched forward to meet the next puff out, so the fast part near the
    // nozzle is a solid stream.
    const float half = 0.5f * std::max(0.0f, Travel(reach, ageS + intervalS) - Travel(reach, ageS));
    const float d = Travel(reach, ageS) + half;
    const float r0 = 0.03f * throwM;
    Vec3 side, up;
    VaporPuffFrame(dir, side, up);
    const float spread = (2.0f * r1 - 1.0f) * (style == SmokeStyle::LowFog ? 0.45f : 0.25f) * ageS;
    float rh;
    if (style == SmokeStyle::LowFog) {
        // Chilled: it sinks out of the jet and spreads into a layer along
        // the ground, a little thicker as it ages.
        const float settle = std::exp(-ageS / 0.6f);
        rh = r0 + 0.2f * d / reach + 0.35f * ageS;
        const float rv = std::min({ 0.12f + 0.08f * ageS, 0.5f, rh });
        p.center = { dir.x * d + side.x * spread, rv * 0.8f * (1.0f - settle) + dir.y * d * settle, dir.z * d + side.z * spread };
        // Lies flat, stretched along the way it is blowing.
        const float lv = std::sqrt(dir.x * dir.x + dir.z * dir.z);
        p.axis = lv > 0.05f ? Vec3{ dir.x / lv, 0.0f, dir.z / lv } : Vec3{ 1.0f, 0.0f, 0.0f };
        p.rUp = rv;
    } else {
        // Warm: drifts, slowly rising and wandering.
        rh = r0 + 0.2f * d / reach + 0.28f * ageS;
        const float rise = 0.1f * ageS + (r2 - 0.5f) * 0.25f * ageS;
        p.center = { dir.x * d + side.x * spread, dir.y * d + rise, dir.z * d + side.z * spread };
        p.rUp = rh;
    }
    p.rAxis = rh + half;
    p.rSide = rh;
    // Thins as it spreads; a low-fog layer stays thicker.
    const float k = style == SmokeStyle::LowFog ? 0.8f : 0.55f;
    p.density = std::min(output, 1.0f) * std::min(1.0f, k * (r0 + 0.15f) / (rh + 0.15f)) * std::pow(1.0f - ageS / life, 1.2f);
    return p;
}

void DmxSmoke::EmitParticles(const Emission& e, xlVertexColorAccumulator* tvac) const {
    using namespace EmitterPhysics;
    VaporPuff p = PuffAt(_style, e.dir, _maxHeightM, e.command, e.ageS, (float)kEmitIntervalMs / 1000.0f,
                         Hash01(e.head, e.index, 1), Hash01(e.head, e.index, 2));
    if (p.density <= 0.0f) {
        return;
    }
    Vec3 side, up;
    VaporPuffFrame(p.axis, side, up);
    for (int i = 0; i < e.particles; ++i) {
        const float a = 2.0f * Hash01(e.head, e.index, 10 + i) - 1.0f;
        const float b = 2.0f * Hash01(e.head, e.index, 20 + i) - 1.0f;
        const float c = 2.0f * Hash01(e.head, e.index, 30 + i) - 1.0f;
        const Vec3 m{ p.center.x + p.axis.x * a * p.rAxis + side.x * b * p.rSide + up.x * c * p.rUp,
                      p.center.y + p.axis.y * a * p.rAxis + side.y * b * p.rSide + up.y * c * p.rUp,
                      p.center.z + p.axis.z * a * p.rAxis + side.z * b * p.rSide + up.z * c * p.rUp };
        float x, y, z;
        ToUnitBox(e, m, x, y, z);
        xlColor col = kSmoke;
        col.alpha = (uint8_t)std::clamp(p.density * 120.0f, 0.0f, 255.0f);
        tvac->AddVertex(x, y, z, col);
    }
}

void DmxSmoke::BuildProceduralQuads(const std::vector<HeadNow>& heads, int64_t nowMs, std::vector<ProceduralQuads>& out) const {
    using namespace EmitterPhysics;
    // Fewer, longer-spaced puffs when there are many machines.
    const int intervalMs = kPuffIntervalMs * std::max(1, (_numHeads + 15) / 16);
    const float intervalS = (float)intervalMs / 1000.0f;
    const int64_t lifeMs = (int64_t)(PuffLife(_style) * 1000.0f);
    const int64_t k0 = (int64_t)std::ceil((double)(nowMs - lifeMs) / intervalMs);
    const int64_t k1 = (int64_t)std::floor((double)nowMs / intervalMs);
    for (const auto& hn : heads) {
        if (hn.history == nullptr) {
            continue;
        }
        ProceduralQuads q;
        q.kind = xlProceduralKind::Vapor;
        q.params.time = (float)nowMs / 1000.0f;
        q.params.seed = std::fmod(0.61f + 1.618f * (float)hn.at.head, 1.0f) * 10.0f;
        q.params.tint = kSmoke;
        for (int64_t k = k0; k <= k1; ++k) {
            const double t = (double)(k * intervalMs);
            EmitterAxes cmd;
            bool on = false;
            xlColor c;
            if (!hn.history->StateAt(t, hn.responses, cmd, on, c) || !on || cmd[kAxisHeight] < 0.002f) {
                continue;
            }
            const float age = (float)(((double)nowMs - t) / 1000.0);
            const Vec3 dir = GetAimDirection(hn.at.head, cmd[kAxisPan], cmd[kAxisTilt]);
            const VaporPuff p = PuffAt(_style, dir, _maxHeightM, cmd[kAxisHeight], age, intervalS,
                                       Hash01(hn.at.head, k, 1), Hash01(hn.at.head, k, 2));
            AddVaporPuff(hn, p, (int)(Hash01(hn.at.head, k, 3) * 1000.0f), q.verts);
        }
        if (!q.verts.empty()) {
            out.push_back(std::move(q));
        }
    }
}
