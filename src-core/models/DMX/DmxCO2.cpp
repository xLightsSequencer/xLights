/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "DmxCO2.h"

#include <algorithm>
#include <cmath>

#include <spdlog/fmt/fmt.h>

#include "../../graphics/xlGraphicsAccumulators.h"

namespace {
constexpr float kPi = 3.14159265358979f;

float Smooth(float a, float b, float x) {
    float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// How far along the jet (m) a puff is `ageS` after release: it leaves the
// nozzle fast, stalls near the top and drifts on slowly as it billows.
float Reach(float heightM, float ageS) {
    constexpr float kStallS = 0.16f;
    constexpr float kDrift = 0.6f; // m/s
    return 0.9f * heightM * (1.0f - std::exp(-ageS / kStallS)) + kDrift * ageS;
}

const xlColor kVapor(240, 245, 255);
} // namespace

DmxCO2::DmxCO2(const ModelManager& manager) :
    DmxEmitter(manager, 1, 6.0f, 30, 12.0f) {
    DisplayAs = DisplayAsType::DmxCO2;
    _dmxChannelCount = ComputeChannelCount();
}

DmxCO2::~DmxCO2() {
}

std::vector<DmxEmitter::ChannelGroup> DmxCO2::GetChannelGroups() const {
    std::vector<ChannelGroup> g;
    g.push_back({ { "Valve" }, { ChannelRole::Trigger } });
    AppendMotionGroups(g);
    return g;
}

DmxEmitter::HeadState DmxCO2::ReadHeadState(int head, const ChannelSource& value) const {
    HeadState hs;
    hs.target = value(GetValveChannel(head)) >= 128 ? 1.0f : 0.0f;
    return hs;
}

void DmxCO2::SetMinValveCycleMs(int ms) {
    _minValveCycleMs = std::clamp(ms, 0, 10000);
}

void DmxCO2::SetMaxBlastS(float s) {
    _maxBlastS = std::clamp(s, 0.0f, 600.0f);
}

void DmxCO2::FindTimingEvents(int head, const std::vector<HeadState>& states, int frameMs, std::vector<TimingEvent>& out) const {
    const int maxBlastMs = (int)std::lround(_maxBlastS * 1000.0f);
    bool was = false;
    int lastOpen = -1;
    bool reported = false;
    for (size_t f = 0; f < states.size(); ++f) {
        const bool open = states[f].target >= 0.5f;
        const int t = (int)f * frameMs;
        if (open && !was) {
            if (_minValveCycleMs > 0 && lastOpen >= 0 && t - lastOpen < _minValveCycleMs) {
                out.push_back({ kValveCycle, head, t });
            }
            lastOpen = t;
            reported = false;
        }
        if (open && maxBlastMs > 0 && !reported && t + frameMs - lastOpen > maxBlastMs) {
            out.push_back({ kLongBlast, head, lastOpen });
            reported = true;
        }
        was = open;
    }
}

std::string DmxCO2::TimingRuleMessage(int rule) const {
    if (rule == kValveCycle) {
        return fmt::format("the valve opens again less than {} ms after it last opened, too soon for a separate shot", _minValveCycleMs);
    }
    return fmt::format("a single blast lasts longer than {:g} s. Long blasts can freeze the valve and hose, and empty the tank fast", _maxBlastS);
}

float DmxCO2::PuffLife(float heightM) {
    return std::clamp(0.7f + 0.08f * heightM, 0.7f, 2.5f);
}

int64_t DmxCO2::GetMaxParticleLifeMs() const {
    return (int64_t)(PuffLife(_maxHeightM) * 1000.0f) + kEmitIntervalMs;
}

DmxEmitter::VaporPuff DmxCO2::PuffAt(const EmitterPhysics::Vec3& dir, float heightM, float sprayDeg, float ageS, float intervalS,
                                     float r1, float r2) {
    using namespace EmitterPhysics;
    VaporPuff p;
    p.axis = dir;
    const float life = PuffLife(heightM);
    if (ageS < 0.0f || ageS >= life || heightM <= 0.0f) {
        return p;
    }
    const float d = Reach(heightM, ageS);
    const float r0 = 0.03f * heightM;
    // Widens with the spray cone, then billows out once it stalls.
    const float r = r0 + d * std::tan(SprayHalfAngle(sprayDeg)) + 0.9f * ageS * ageS + 0.08f * heightM * Smooth(0.5f, 1.0f, d / heightM);
    // Straight while it is a jet; drifts a little off the line once it
    // stalls and billows.
    const Vec3 off = ConeVelocity(dir, (r1 - 0.5f) * 0.6f * std::max(0.0f, ageS - 0.3f), 0.5f * kPi, 2.0f * kPi * r2);
    // Stretched forward past the next puff out, so the fast part near the
    // nozzle is one solid stream rather than a row of beads. The shader's
    // puff fades out well inside its quad, so a young puff sits low enough
    // for its dense middle to reach the nozzle; the drawing cuts off what
    // would poke out behind it.
    const float step = std::max(0.0f, Reach(heightM, ageS + intervalS) - d);
    p.rAxis = r + step;
    const float c = std::max(d + 0.5f * step, 0.45f * p.rAxis);
    p.clipAtNozzle = true;
    p.center = { dir.x * c + off.x, dir.y * c + off.y, dir.z * c + off.z };
    p.rSide = r;
    p.rUp = r;
    // Dense white near the nozzle, thinning as it spreads, gone by the end
    // of its life.
    p.density = std::min(1.0f, 1.6f * std::pow(r0 / r, 0.6f)) * std::pow(1.0f - ageS / life, 1.2f);
    return p;
}

void DmxCO2::EmitParticles(const Emission& e, xlVertexColorAccumulator* tvac) const {
    using namespace EmitterPhysics;
    const float h = e.command * _maxHeightM;
    VaporPuff p = PuffAt(e.dir, h, _sprayAngle, e.ageS, (float)kEmitIntervalMs / 1000.0f,
                         Hash01(e.head, e.index, 1), Hash01(e.head, e.index, 2));
    if (p.density <= 0.0f) {
        return;
    }
    for (int i = 0; i < e.particles; ++i) {
        const Vec3 o = ConeVelocity(e.dir, p.rSide * Hash01(e.head, e.index, 10 + i), 0.5f * kPi, 2.0f * kPi * Hash01(e.head, e.index, 20 + i));
        float x, y, z;
        ToUnitBox(e, { p.center.x + o.x, p.center.y + o.y, p.center.z + o.z }, x, y, z);
        xlColor c = kVapor;
        c.alpha = (uint8_t)std::clamp(p.density * 200.0f, 0.0f, 255.0f);
        tvac->AddVertex(x, y, z, c);
    }
}

void DmxCO2::BuildProceduralQuads(const std::vector<HeadNow>& heads, int64_t nowMs, std::vector<ProceduralQuads>& out) const {
    using namespace EmitterPhysics;
    const float intervalS = (float)kEmitIntervalMs / 1000.0f;
    const int64_t lifeMs = (int64_t)(PuffLife(_maxHeightM) * 1000.0f);
    const int64_t k0 = (int64_t)std::ceil((double)(nowMs - lifeMs) / kEmitIntervalMs);
    const int64_t k1 = (int64_t)std::floor((double)nowMs / kEmitIntervalMs);
    for (const auto& hn : heads) {
        if (hn.history == nullptr) {
            continue;
        }
        ProceduralQuads q;
        q.kind = xlProceduralKind::Vapor;
        q.params.time = (float)nowMs / 1000.0f;
        q.params.seed = std::fmod(0.37f + 1.618f * (float)hn.at.head, 1.0f) * 10.0f;
        q.params.tint = kVapor;
        // Oldest first, so the dense young stream covers the fading plume.
        for (int64_t k = k0; k <= k1; ++k) {
            const double t = (double)(k * kEmitIntervalMs);
            EmitterAxes cmd;
            bool on = false;
            xlColor c;
            if (!hn.history->StateAt(t, hn.responses, cmd, on, c) || !on || cmd[kAxisHeight] < 0.002f) {
                continue;
            }
            const float age = (float)(((double)nowMs - t) / 1000.0);
            const Vec3 dir = GetAimDirection(hn.at.head, cmd[kAxisPan], cmd[kAxisTilt]);
            const VaporPuff p = PuffAt(dir, cmd[kAxisHeight] * _maxHeightM, _sprayAngle, age, intervalS,
                                       Hash01(hn.at.head, k, 1), Hash01(hn.at.head, k, 2));
            AddVaporPuff(hn, p, (int)(Hash01(hn.at.head, k, 3) * 1000.0f), q.verts);
        }
        if (!q.verts.empty()) {
            out.push_back(std::move(q));
        }
    }
}
