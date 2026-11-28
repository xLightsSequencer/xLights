/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "DmxFlame.h"

#include <algorithm>
#include <cmath>

#include "../../graphics/xlGraphicsAccumulators.h"

namespace {
constexpr float kPi = 3.14159265358979f;

xlColor Lerp(const xlColor& a, const xlColor& b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return xlColor((uint8_t)(a.red + (b.red - a.red) * t),
                   (uint8_t)(a.green + (b.green - a.green) * t),
                   (uint8_t)(a.blue + (b.blue - a.blue) * t));
}
} // namespace

DmxFlame::DmxFlame(const ModelManager& manager) :
    DmxEmitter(manager, 1, 3.0f, 60, 20.0f) {
    DisplayAs = DisplayAsType::DmxFlame;
    _dmxChannelCount = ComputeChannelCount();
}

DmxFlame::~DmxFlame() {
}

void DmxFlame::SetFireMode(FireMode m) {
    m = m == FireMode::Variable ? FireMode::Variable : FireMode::OnOff;
    if (m != _fireMode) {
        _fireMode = m;
        // The fire channel's role (and so its Per Head handling) changes.
        ChannelMapChanged();
    }
}

void DmxFlame::SetHasSafety(bool b) {
    if (b != _hasSafety) {
        _hasSafety = b;
        ChannelMapChanged();
    }
}

void DmxFlame::SetSafetyMin(int v) {
    _safetyMin = std::clamp(v, 0, 255);
    _safetyMax = std::max(_safetyMax, _safetyMin);
}

void DmxFlame::SetSafetyMax(int v) {
    _safetyMax = std::clamp(v, 0, 255);
    _safetyMin = std::min(_safetyMin, _safetyMax);
}

std::vector<DmxEmitter::ChannelGroup> DmxFlame::GetChannelGroups() const {
    using R = ChannelRole;
    std::vector<ChannelGroup> g;
    if (_fireMode == FireMode::Variable) {
        g.push_back(_height16Bit ? ChannelGroup{ { "Fire", "-Fire Fine" }, { R::Height, R::HeightFine } }
                                 : ChannelGroup{ { "Fire" }, { R::Height } });
    } else {
        g.push_back({ { "Fire" }, { R::Trigger } });
    }
    if (_hasSafety) {
        g.push_back({ { "Safety" }, { R::Gate } });
    }
    AppendMotionGroups(g);
    return g;
}

int DmxFlame::GetFireChannel(int head) const {
    return _fireMode == FireMode::Variable ? GetRoleChannel(head, ChannelRole::Height) : GetRoleChannel(head, ChannelRole::Trigger);
}

DmxEmitter::HeadState DmxFlame::ReadHeadState(int head) const {
    HeadState hs;
    if (_fireMode == FireMode::Variable) {
        hs.target = ReadHeightCommand(GetRoleChannel(head, ChannelRole::Height), GetRoleChannel(head, ChannelRole::HeightFine));
    } else {
        hs.target = GetChannelValue(GetFireChannel(head), false) >= 128 ? 1.0f : 0.0f;
    }
    if (_hasSafety) {
        int v = GetChannelValue(GetSafetyChannel(head), false);
        hs.enabled = v >= _safetyMin && v <= _safetyMax;
    }
    return hs;
}

float DmxFlame::PuffLife(float heightM) {
    return std::clamp(0.25f + 0.12f * heightM, 0.25f, 1.5f);
}

int64_t DmxFlame::GetMaxParticleLifeMs() const {
    // Also covers the look-back for a flame that is burning off.
    return (int64_t)(std::max(PuffLife(_maxHeightM), kBurnOffS) * 1000.0f) + 1;
}

xlColor DmxFlame::FlameColor(float f) {
    static const xlColor core(255, 245, 200);
    static const xlColor yellow(255, 210, 80);
    static const xlColor orange(255, 140, 30);
    static const xlColor red(215, 55, 10);
    static const xlColor ember(90, 20, 10);
    f = std::clamp(f, 0.0f, 1.0f);
    xlColor c;
    if (f < 0.12f) {
        c = Lerp(core, yellow, f / 0.12f);
    } else if (f < 0.45f) {
        c = Lerp(yellow, orange, (f - 0.12f) / 0.33f);
    } else if (f < 0.8f) {
        c = Lerp(orange, red, (f - 0.45f) / 0.35f);
    } else {
        c = Lerp(red, ember, (f - 0.8f) / 0.2f);
    }
    c.alpha = f < 0.55f ? 230 : (uint8_t)(230.0f * (1.0f - (f - 0.55f) / 0.45f));
    return c;
}

void DmxFlame::EmitParticles(const Emission& e, xlVertexColorAccumulator* tvac) const {
    using namespace EmitterPhysics;
    const float h = e.command * _maxHeightM;
    const float life = PuffLife(h);
    if (e.ageS >= life) {
        return;
    }
    const float spreadTan = std::tan(SprayHalfAngle(_sprayAngle));
    const int64_t flickerStep = (int64_t)(e.ageS * 30.0f);
    for (int d = 0; d < e.particles; ++d) {
        float r1 = Hash01(e.head, e.index, d * 6);
        float r2 = Hash01(e.head, e.index, d * 6 + 1);
        float r3 = Hash01(e.head, e.index, d * 6 + 2);
        float r4 = Hash01(e.head, e.index, d * 6 + 3);
        float r5 = Hash01(e.head, e.index, d * 6 + 4);
        float puffLife = life * (0.6f + 0.4f * r4);
        float u = e.ageS / puffLife;
        if (u >= 1.0f) {
            continue;
        }
        // Rises fast off the nozzle and slows near the top.
        float reach = h * (0.75f + 0.35f * r3);
        float along = reach * (1.0f - (1.0f - u) * (1.0f - u));
        // Widens with height; a little width right at the nozzle.
        float radius = (0.02f * _maxHeightM + along * spreadTan) * std::sqrt(r1);
        float phi = 2.0f * kPi * r2;
        Vec3 side = ConeVelocity(e.dir, 1.0f, 0.5f * kPi, phi);
        Vec3 side2 = ConeVelocity(e.dir, 1.0f, 0.5f * kPi, phi + 0.5f * kPi);
        // Sideways lick that grows toward the top of the flame.
        float wobble = 0.08f * h * u * std::sin(2.0f * kPi * (3.0f + 2.0f * r5) * e.ageS + 2.0f * kPi * r5);
        Vec3 m{ e.dir.x * along + side.x * radius + side2.x * wobble,
                e.dir.y * along + side.y * radius + side2.y * wobble,
                e.dir.z * along + side.z * radius + side2.z * wobble };
        float x, y, z;
        ToUnitBox(e, m, x, y, z);
        xlColor c = FlameColor(u);
        float flicker = 0.65f + 0.35f * Hash01(e.head + 104729u, e.index * 64 + flickerStep, d);
        c.alpha = (uint8_t)((float)c.alpha * flicker);
        tvac->AddVertex(x, y, z, c);
    }
}

void DmxFlame::BuildProceduralQuads(const std::vector<HeadNow>& heads, int64_t nowMs, std::vector<ProceduralQuads>& out) const {
    using namespace EmitterPhysics;
    const float spreadTan = std::tan(SprayHalfAngle(_sprayAngle));
    for (const auto& hn : heads) {
        if (hn.history == nullptr) {
            continue;
        }
        // The latest moment this head was burning, looking back far enough
        // for the flame to burn off.
        float offAge = -1.0f;
        EmitterAxes cmd{};
        for (int64_t back = 0; back <= (int64_t)(kBurnOffS * 1000.0f); back += 10) {
            bool on = false;
            xlColor c;
            EmitterAxes a;
            if (hn.history->StateAt((double)(nowMs - back), hn.responses, a, on, c) && on && a[kAxisHeight] >= 0.002f) {
                offAge = (float)back / 1000.0f;
                cmd = a;
                break;
            }
        }
        if (offAge < 0.0f) {
            continue;
        }
        const float fade = 1.0f - offAge / kBurnOffS;
        if (fade <= 0.0f) {
            continue;
        }
        const float h = std::max(cmd[kAxisHeight] * _maxHeightM, 0.02f);
        const Vec3 dir = GetAimDirection(hn.at.head, cmd[kAxisPan], cmd[kAxisTilt]);
        // The shader's flame fills about 80% of the quad's length and the
        // middle of its width.
        const float len = h * 1.25f;
        const float width = 2.6f * (0.05f * _maxHeightM + h * spreadTan) + 0.25f * h;
        const float lift = offAge * kBurnOffRise;
        const Vec3 base{ dir.x * lift, dir.y * lift, dir.z * lift };
        const Vec3 tip{ base.x + dir.x * len, base.y + dir.y * len, base.z + dir.z * len };
        ProceduralQuads q;
        q.params.time = (float)nowMs / 1000.0f;
        q.params.seed = std::fmod(0.37f + 1.618f * (float)hn.at.head, 1.0f) * 10.0f;
        q.params.intensity = fade;
        q.params.aspect = len / width;
        // Two crossed quads so the flame has body from any 3D view; in the
        // flat 2D view the side-on one has no area.
        for (float phi : { 0.0f, 0.5f * kPi }) {
            const Vec3 side = ConeVelocity(dir, 0.5f * width, 0.5f * kPi, phi);
            const Vec3 corners[4] = {
                { base.x - side.x, base.y - side.y, base.z - side.z },
                { base.x + side.x, base.y + side.y, base.z + side.z },
                { tip.x + side.x, tip.y + side.y, tip.z + side.z },
                { tip.x - side.x, tip.y - side.y, tip.z - side.z },
            };
            const float uv[4][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f }, { 0.0f, 1.0f } };
            for (int idx : { 0, 1, 2, 0, 2, 3 }) {
                float x, y, z;
                ToUnitBox(hn.at, corners[idx], x, y, z);
                q.verts.insert(q.verts.end(), { x, y, z, uv[idx][0], uv[idx][1] });
            }
        }
        out.push_back(std::move(q));
    }
}
