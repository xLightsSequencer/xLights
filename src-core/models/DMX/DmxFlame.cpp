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

#include <spdlog/fmt/fmt.h>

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

void DmxFlame::SetBurnOffS(float s) {
    _burnOffS = std::clamp(s, 0.2f, 5.0f);
}

void DmxFlame::SetRiseSpeed(float mps) {
    _riseSpeed = std::clamp(mps, 0.0f, 10.0f);
}

void DmxFlame::SetMaxBurnS(float s) {
    _maxBurnS = std::clamp(s, 0.0f, 600.0f);
}

void DmxFlame::SetMaxDutyPct(int pct) {
    _maxDutyPct = std::clamp(pct, 0, 100);
}

void DmxFlame::SetMaxBurnAllS(float s) {
    _maxBurnAllS = std::clamp(s, 0.0f, 600.0f);
}

void DmxFlame::FindModelTimingEvents(const std::vector<std::vector<HeadState>>& states, int frameMs, std::vector<TimingEvent>& out) const {
    const int limitMs = (int)std::lround(_maxBurnAllS * 1000.0f);
    if (limitMs <= 0 || _numHeads < 2 || (int)states.size() < _numHeads) {
        return;
    }
    const size_t frames = states[0].size();
    int runStart = -1;
    bool reported = false;
    for (size_t f = 0; f < frames; ++f) {
        const int t = (int)f * frameMs;
        bool all = true;
        for (int h = 0; h < _numHeads && all; ++h) {
            const HeadState& s = states[(size_t)h][f];
            all = s.target >= 0.002f && s.enabled;
        }
        if (!all) {
            runStart = -1;
            reported = false;
            continue;
        }
        if (runStart < 0) {
            runStart = t;
        }
        if (!reported && t + frameMs - runStart > limitMs) {
            out.push_back({ kLongBurnAll, -1, runStart });
            reported = true;
        }
    }
}

void DmxFlame::FindTimingEvents(int head, const std::vector<HeadState>& states, int frameMs, std::vector<TimingEvent>& out) const {
    const int maxBurnMs = (int)std::lround(_maxBurnS * 1000.0f);
    const bool checkDuty = _maxDutyPct > 0 && _maxDutyPct < 100;
    const size_t window = (size_t)std::max(1, kDutyWindowMs / frameMs);
    // Burning frames in the last minute; frames before the start count as off.
    size_t inWindow = 0;
    bool overDuty = false;
    bool wasBlocked = false;
    int burnStart = -1;
    bool reportedBurn = false;
    bool reportedNoSafety = false;
    for (size_t f = 0; f < states.size(); ++f) {
        const HeadState& s = states[f];
        const int t = (int)f * frameMs;
        const bool fire = s.target >= 0.002f;
        const bool blocked = fire && !s.enabled;
        if (blocked && !wasBlocked) {
            out.push_back({ kNoSafety, head, t });
        }
        wasBlocked = blocked;
        if (fire && !_hasSafety && _requireSafety && !reportedNoSafety) {
            out.push_back({ kNoSafetyChannel, head, t });
            reportedNoSafety = true;
        }

        const bool burning = fire && s.enabled;
        if (!burning) {
            burnStart = -1;
            reportedBurn = false;
        } else if (burnStart < 0) {
            burnStart = t;
        }
        if (burning && maxBurnMs > 0 && !reportedBurn && t + frameMs - burnStart > maxBurnMs) {
            out.push_back({ kLongBurn, head, burnStart });
            reportedBurn = true;
        }

        if (checkDuty) {
            inWindow += burning ? 1 : 0;
            if (f >= window && states[f - window].target >= 0.002f && states[f - window].enabled) {
                --inWindow;
            }
            const bool over = inWindow * 100 > window * (size_t)_maxDutyPct;
            if (over && !overDuty) {
                out.push_back({ kDuty, head, std::max(0, t + frameMs - kDutyWindowMs) });
            }
            overDuty = over;
        }
    }
}

std::string DmxFlame::TimingRuleMessage(int rule) const {
    switch (rule) {
    case kNoSafety:
        return "the fire channel is on while the safety channel is outside its window, so the unit won't fire";
    case kNoSafetyChannel:
        return "it fires, but the model has no safety channel. Most flame units need one to fire, and it is the interlock that stops a stray value from firing them. Turn off Require Safety if this unit has none";
    case kLongBurn:
        return fmt::format("a single burn lasts longer than {:g} s, more than most flame units allow", _maxBurnS);
    case kLongBurnAll:
        return fmt::format("all heads burn together for longer than {:g} s, the limit with every head firing", _maxBurnAllS);
    default:
        return fmt::format("it burns more than {}% of the time in a minute, starting from the time given", _maxDutyPct);
    }
}

void DmxFlame::SetSafetyMin(int v) {
    _safetyMin = std::clamp(v, 0, 255);
    _safetyMax = std::max(_safetyMax, _safetyMin);
}

void DmxFlame::SetSafetyOn(int v) {
    _safetyOn = std::clamp(v, 0, 255);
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
    if (IsArmPerHead()) {
        g.push_back({ { "Safety" }, { R::Gate } });
    }
    AppendMotionGroups(g);
    return g;
}

int DmxFlame::GetFireChannel(int head) const {
    return _fireMode == FireMode::Variable ? GetRoleChannel(head, ChannelRole::Height) : GetRoleChannel(head, ChannelRole::Trigger);
}

DmxEmitter::HeadState DmxFlame::ReadHeadState(int head, const ChannelSource& value) const {
    HeadState hs;
    if (_fireMode == FireMode::Variable) {
        hs.target = ReadHeightCommand(GetRoleChannel(head, ChannelRole::Height), GetRoleChannel(head, ChannelRole::HeightFine), value);
    } else {
        hs.target = value(GetFireChannel(head)) >= 128 ? 1.0f : 0.0f;
    }
    if (_hasSafety) {
        int v = value(GetSafetyChannel(head));
        hs.enabled = v >= _safetyMin && v <= _safetyMax;
    }
    return hs;
}

float DmxFlame::PuffLife(float heightM) {
    return std::clamp(0.25f + 0.12f * heightM, 0.25f, 1.5f);
}

int64_t DmxFlame::GetMaxParticleLifeMs() const {
    // Also covers the look-back for a flame that is burning off, and for a
    // poofer the whole life of a fireball plus the burst that made it.
    float s = std::max(PuffLife(_maxHeightM), kBurnOffS);
    int64_t ms = (int64_t)(s * 1000.0f) + 1;
    if (_style == FlameStyle::Poofer) {
        ms = std::max(ms, (int64_t)(_burnOffS * 1000.0f) + kMaxBurstMs);
    }
    return ms;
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

std::vector<DmxFlame::Burst> DmxFlame::FindBursts(const EmitterHistory& history, int64_t nowMs, int64_t windowMs) {
    std::vector<Burst> out;
    const auto& samples = history.Samples();
    const double from = (double)(nowMs - windowMs);
    bool in = false;
    Burst cur;
    for (size_t i = 0; i < samples.size(); ++i) {
        const auto& sm = samples[i];
        if (sm.ms > nowMs) {
            break;
        }
        // This sample's state holds until the next sample (or now).
        const double until = (i + 1 < samples.size() && samples[i + 1].ms <= nowMs) ? (double)samples[i + 1].ms : (double)nowMs;
        const bool burning = sm.enabled && sm.target[kAxisHeight] >= 0.002f;
        if (burning) {
            if (!in) {
                in = true;
                cur = Burst();
                cur.startMs = std::max((double)sm.ms, (double)nowMs - (double)(windowMs + kMaxBurstMs));
            }
            cur.height01 = std::max(cur.height01, sm.target[kAxisHeight]);
            cur.axes = sm.command;
            cur.endMs = until;
        } else if (in) {
            in = false;
            if (cur.endMs >= from) {
                out.push_back(cur);
            }
        }
    }
    if (in) {
        cur.burning = true;
        cur.endMs = (double)nowMs;
        out.push_back(cur);
    }
    return out;
}

std::optional<DmxFlame::Fireball> DmxFlame::FireballAt(const Burst& burst, const EmitterPhysics::Vec3& dir, float maxHeightM,
                                                       float burnOffS, float riseSpeed, float ageS) {
    if (burst.burning || ageS < 0.0f || burnOffS <= 0.0f || ageS >= burnOffS) {
        return std::nullopt;
    }
    const float u = ageS / burnOffS;
    const float h = std::max(burst.height01 * maxHeightM, 0.05f);
    // More fuel, bigger ball: radius goes with the cube root of the burst length.
    const float durS = (float)std::clamp(burst.endMs - burst.startMs, 20.0, (double)kMaxBurstMs) / 1000.0f;
    const float r0 = 0.22f * h * std::clamp(std::cbrt(durS / 0.15f), 0.6f, 1.8f);
    Fireball fb;
    fb.radius = r0 * (1.0f + 0.9f * u);
    // Rolls off the top of the column, then buoyancy carries it straight up,
    // slowing as it cools.
    const float tc = 0.5f * burnOffS;
    const float lift = riseSpeed * tc * (1.0f - std::exp(-ageS / tc));
    fb.center = { dir.x * 0.75f * h, dir.y * 0.75f * h + lift, dir.z * 0.75f * h };
    fb.heat = std::pow(1.0f - u, 1.3f);
    return fb;
}

std::array<EmitterPhysics::Vec3, 4> DmxFlame::FacingQuad(const EmitterPhysics::Vec3& base, const EmitterPhysics::Vec3& axis, float len, float width,
                                                        const EmitterPhysics::Vec3& viewFwd, const EmitterPhysics::Vec3& viewRight) {
    using EmitterPhysics::Vec3;
    // One card turned about its axis toward the camera. Crossed cards gave
    // the shape body in 3D, but a card seen edge-on squeezes its light into
    // a bright line down the middle.
    Vec3 side{ axis.y * viewFwd.z - axis.z * viewFwd.y, axis.z * viewFwd.x - axis.x * viewFwd.z, axis.x * viewFwd.y - axis.y * viewFwd.x };
    float sl = std::sqrt(side.x * side.x + side.y * side.y + side.z * side.z);
    if (sl < 0.05f) {
        side = viewRight;
        sl = 1.0f;
    }
    const float hw = 0.5f * width / sl;
    side = { side.x * hw, side.y * hw, side.z * hw };
    const Vec3 tip{ base.x + axis.x * len, base.y + axis.y * len, base.z + axis.z * len };
    return { Vec3{ base.x - side.x, base.y - side.y, base.z - side.z }, Vec3{ base.x + side.x, base.y + side.y, base.z + side.z },
             Vec3{ tip.x + side.x, tip.y + side.y, tip.z + side.z }, Vec3{ tip.x - side.x, tip.y - side.y, tip.z - side.z } };
}

void DmxFlame::AddFacingQuad(const HeadNow& hn, const EmitterPhysics::Vec3& base, const EmitterPhysics::Vec3& axis, float len, float width,
                             xlProceduralKind kind, const xlProceduralParams& params, std::vector<ProceduralQuads>& out) const {
    ProceduralQuads q;
    q.kind = kind;
    q.params = params;
    const auto corners = FacingQuad(base, axis, len, width, hn.viewFwd, hn.viewRight);
    const float uv[4][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f }, { 0.0f, 1.0f } };
    for (int idx : { 0, 1, 2, 0, 2, 3 }) {
        float x, y, z;
        ToUnitBox(hn.at, corners[idx], x, y, z);
        q.verts.insert(q.verts.end(), { x, y, z, uv[idx][0], uv[idx][1] });
    }
    out.push_back(std::move(q));
}

void DmxFlame::FlamePath(const EmitterPhysics::Vec3& dir, float len, int segments, std::vector<EmitterPhysics::Vec3>& points,
                         std::vector<float>& along) {
    using EmitterPhysics::Vec3;
    segments = std::max(1, segments);
    // Momentum carries the gas out along the aim; buoyancy lifts it more the
    // further it has gone. Only the part of "up" across the aim bends it.
    const float upAlong = dir.y;
    const Vec3 lift{ -upAlong * dir.x * kFlameCurl, (1.0f - upAlong * dir.y) * kFlameCurl, -upAlong * dir.z * kFlameCurl };
    points.resize((size_t)segments + 1);
    along.resize((size_t)segments + 1);
    float arc = 0.0f;
    for (int i = 0; i <= segments; ++i) {
        const float t = (float)i / (float)segments;
        points[(size_t)i] = { dir.x * t + lift.x * t * t, dir.y * t + lift.y * t * t, dir.z * t + lift.z * t * t };
        if (i > 0) {
            const Vec3& a = points[(size_t)i - 1];
            const Vec3& b = points[(size_t)i];
            arc += std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y) + (b.z - a.z) * (b.z - a.z));
        }
        along[(size_t)i] = arc;
    }
    // As long along the curve as it would be straight.
    const float scale = arc > 1e-6f ? len / arc : len;
    for (int i = 0; i <= segments; ++i) {
        Vec3& p = points[(size_t)i];
        p = { p.x * scale, p.y * scale, p.z * scale };
        along[(size_t)i] = arc > 1e-6f ? along[(size_t)i] / arc : (float)i / (float)segments;
    }
}

void DmxFlame::AddFlameColumn(const HeadNow& hn, const EmitterPhysics::Vec3& base, const EmitterPhysics::Vec3& dir, float len, float width,
                              const xlProceduralParams& params, std::vector<ProceduralQuads>& out) const {
    using EmitterPhysics::Vec3;
    // Aimed (near enough) straight up there is nothing to bend: one card.
    if (dir.y > 0.999f) {
        AddFacingQuad(hn, base, dir, len, width, xlProceduralKind::Flame, params, out);
        return;
    }
    constexpr int kSegments = 8;
    std::vector<Vec3> path;
    std::vector<float> along;
    FlamePath(dir, len, kSegments, path, along);
    // Each point's sideways offset: across its own direction, facing the
    // camera, as FacingQuad does for a straight card.
    std::vector<Vec3> side(path.size());
    for (size_t i = 0; i < path.size(); ++i) {
        const Vec3& a = path[i == 0 ? 0 : i - 1];
        const Vec3& b = path[std::min(i + 1, path.size() - 1)];
        Vec3 t{ b.x - a.x, b.y - a.y, b.z - a.z };
        const float tl = std::max(std::sqrt(t.x * t.x + t.y * t.y + t.z * t.z), 1e-6f);
        t = { t.x / tl, t.y / tl, t.z / tl };
        const auto q = FacingQuad({ 0.0f, 0.0f, 0.0f }, t, 0.0f, width, hn.viewFwd, hn.viewRight);
        side[i] = q[1];
    }
    ProceduralQuads q;
    q.kind = xlProceduralKind::Flame;
    q.params = params;
    auto add = [&](size_t i, float u) {
        const Vec3 p{ base.x + path[i].x + (u * 2.0f - 1.0f) * side[i].x, base.y + path[i].y + (u * 2.0f - 1.0f) * side[i].y,
                      base.z + path[i].z + (u * 2.0f - 1.0f) * side[i].z };
        float x, y, z;
        ToUnitBox(hn.at, p, x, y, z);
        q.verts.insert(q.verts.end(), { x, y, z, u, along[i] });
    };
    for (size_t i = 0; i + 1 < path.size(); ++i) {
        add(i, 0.0f);
        add(i, 1.0f);
        add(i + 1, 1.0f);
        add(i, 0.0f);
        add(i + 1, 1.0f);
        add(i + 1, 0.0f);
    }
    out.push_back(std::move(q));
}

float DmxFlame::ColumnWidth(float heightM, float sprayDeg) {
    // The column is 1.25 x the flame height long, as wide at its widest as
    // the spray cone is at that length, and never thinner than a tenth of it.
    const float len = 1.25f * heightM;
    const float widest = std::max(2.0f * len * std::tan(EmitterPhysics::SprayHalfAngle(sprayDeg)), 0.1f * len);
    return widest / 0.67f;
}

void DmxFlame::BuildProceduralQuads(const std::vector<HeadNow>& heads, int64_t nowMs, std::vector<ProceduralQuads>& out) const {
    using namespace EmitterPhysics;
    const bool poofer = _style == FlameStyle::Poofer;
    const float columnOffS = poofer ? kPooferColumnFadeS : kBurnOffS;
    const float columnRise = poofer ? 0.0f : kBurnOffRise;
    const float time = (float)nowMs / 1000.0f;
    for (const auto& hn : heads) {
        if (hn.history == nullptr) {
            continue;
        }
        // The column: the latest moment this head was burning, looking back
        // far enough for the flame to die away.
        float offAge = -1.0f;
        EmitterAxes cmd{};
        for (int64_t back = 0; back <= (int64_t)(columnOffS * 1000.0f); back += 10) {
            bool on = false;
            xlColor c;
            EmitterAxes a;
            if (hn.history->StateAt((double)(nowMs - back), hn.responses, a, on, c) && on && a[kAxisHeight] >= 0.002f) {
                offAge = (float)back / 1000.0f;
                cmd = a;
                break;
            }
        }
        const std::vector<Burst> bursts = poofer ? FindBursts(*hn.history, nowMs, (int64_t)(_burnOffS * 1000.0f)) : std::vector<Burst>();
        // A poofer's column becomes its fireball the moment the fire stops,
        // without waiting for the flame height to slew down.
        const bool pooferBurning = !bursts.empty() && bursts.back().burning;
        const float fade = offAge < 0.0f || (poofer && (offAge > 0.0f || !pooferBurning)) ? 0.0f : 1.0f - offAge / columnOffS;
        if (fade > 0.0f) {
            const float h = std::max(cmd[kAxisHeight] * _maxHeightM, 0.02f);
            const Vec3 dir = GetAimDirection(hn.at.head, cmd[kAxisPan], cmd[kAxisTilt]);
            const float len = h * 1.25f;
            const float width = ColumnWidth(h, _sprayAngle);
            const float lift = offAge * columnRise;
            xlProceduralParams p;
            p.time = time;
            p.seed = std::fmod(0.37f + 1.618f * (float)hn.at.head, 1.0f) * 10.0f;
            p.intensity = fade;
            p.aspect = len / width;
            AddFlameColumn(hn, { dir.x * lift, dir.y * lift, dir.z * lift }, dir, len, width, p, out);
        }
        if (!poofer) {
            continue;
        }
        // Each finished burst rolled off as a fireball, oldest first so the
        // newer ones draw over them.
        for (const auto& b : bursts) {
            const float age = (float)((double)nowMs - b.endMs) / 1000.0f;
            const Vec3 dir = GetAimDirection(hn.at.head, b.axes[kAxisPan], b.axes[kAxisTilt]);
            auto fb = FireballAt(b, dir, _maxHeightM, _burnOffS, _riseSpeed, age);
            if (!fb) {
                continue;
            }
            xlProceduralParams p;
            p.time = time;
            p.seed = std::fmod((float)hn.at.head * 0.618f + (float)(b.startMs * 0.0137), 1.0f) * 10.0f;
            p.intensity = fb->heat;
            p.aspect = 1.0f;
            // The ball itself, upright on the screen.
            const Vec3& up = hn.viewUp;
            Vec3 base{ fb->center.x - up.x * fb->radius, fb->center.y - up.y * fb->radius, fb->center.z - up.z * fb->radius };
            Vec3 axis = up;
            float len = 2.0f * fb->radius;
            float width = len;
            if (age < kPooferColumnFadeS) {
                // Just released, it is still the column of burning fuel,
                // pulling together into the ball.
                const float s = age / kPooferColumnFadeS;
                const float e = s * s * (3.0f - 2.0f * s);
                const float h = std::max(b.height01 * _maxHeightM, 0.05f);
                const Vec3 colBase{ dir.x * 0.1f * h, dir.y * 0.1f * h, dir.z * 0.1f * h };
                const float colLen = 0.9f * h;
                const float colWidth = 0.5f * ColumnWidth(h, _sprayAngle);
                base = { colBase.x + (base.x - colBase.x) * e, colBase.y + (base.y - colBase.y) * e, colBase.z + (base.z - colBase.z) * e };
                axis = { dir.x + (axis.x - dir.x) * e, dir.y + (axis.y - dir.y) * e, dir.z + (axis.z - dir.z) * e };
                const float al = std::max(std::sqrt(axis.x * axis.x + axis.y * axis.y + axis.z * axis.z), 0.0001f);
                axis = { axis.x / al, axis.y / al, axis.z / al };
                len = colLen + (len - colLen) * e;
                width = colWidth + (width - colWidth) * e;
            }
            p.aspect = len / width;
            AddFacingQuad(hn, base, axis, len, width, xlProceduralKind::Fireball, p, out);
        }
    }
}
