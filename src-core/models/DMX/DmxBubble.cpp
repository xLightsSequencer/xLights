/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "DmxBubble.h"

#include <algorithm>
#include <cmath>

#include <spdlog/fmt/fmt.h>

#include "../../graphics/xlGraphicsAccumulators.h"

namespace {
constexpr float kTwoPi = 6.28318530718f;
// How quickly the air that blows a bubble out slows (s).
constexpr float kCarryS = 0.5f;
// Bubbles grow to full size as they leave the wand (s).
constexpr float kFormS = 0.15f;
constexpr int kRimSegments = 10;
constexpr int kGlintSegments = 6;

xlColor Rainbow(float h) {
    h = (h - std::floor(h)) * 6.0f;
    const float f = h - std::floor(h);
    const uint8_t hi = 255;
    const uint8_t lo = 110;
    const auto mid = [&](float t) { return (uint8_t)std::lround(lo + (hi - lo) * t); };
    switch ((int)h % 6) {
    case 0: return xlColor(hi, mid(f), lo);
    case 1: return xlColor(mid(1.0f - f), hi, lo);
    case 2: return xlColor(lo, hi, mid(f));
    case 3: return xlColor(lo, mid(1.0f - f), hi);
    case 4: return xlColor(mid(f), lo, hi);
    default: return xlColor(hi, lo, mid(1.0f - f));
    }
}
} // namespace

DmxBubble::DmxBubble(const ModelManager& manager) :
    DmxEmitter(manager, 1, 3.0f, 400, 40.0f) {
    DisplayAs = DisplayAsType::DmxBubble;
    _fixedTilt = 55.0f;
    _dropM = 2.5f;
    _dmxChannelCount = ComputeChannelCount();
}

DmxBubble::~DmxBubble() {
}

void DmxBubble::SetColorMode(ColorMode m) {
    m = m == ColorMode::RGB ? m : ColorMode::None;
    if (m != _colorMode) {
        _colorMode = m;
        ChannelMapChanged();
    }
}

void DmxBubble::SetBubbleSizeCm(float cm) {
    _sizeCm = std::clamp(cm, 0.5f, 50.0f);
}

void DmxBubble::SetMaxRunS(float s) {
    _maxRunS = std::clamp(s, 0.0f, 3600.0f);
}

std::vector<DmxEmitter::ChannelGroup> DmxBubble::GetChannelGroups() const {
    using R = ChannelRole;
    std::vector<ChannelGroup> g;
    g.push_back(_height16Bit ? ChannelGroup{ { "Output", "-Output Fine" }, { R::Height, R::HeightFine } }
                             : ChannelGroup{ { "Output" }, { R::Height } });
    AppendFanGroup(g);
    AppendMotionGroups(g);
    if (_colorMode == ColorMode::RGB) {
        g.push_back({ { "Red", "Green", "Blue" }, { R::Red, R::Green, R::Blue } });
    }
    return g;
}

DmxEmitter::HeadState DmxBubble::ReadHeadState(int head, const ChannelSource& value) const {
    HeadState hs;
    hs.target = ReadHeightCommand(GetOutputChannel(head), GetOutputFineChannel(head), value, &hs.running);
    ReadFan(head, value, hs);
    hs.color = xlColor(225, 232, 245);
    if (_colorMode == ColorMode::RGB) {
        // Lit by the lights; unlit bubbles still catch a little light.
        const auto ch = [&](ChannelRole role) { return value(GetRoleChannel(head, role)); };
        hs.color = xlColor((uint8_t)std::min(255, 50 + ch(ChannelRole::Red)),
                           (uint8_t)std::min(255, 50 + ch(ChannelRole::Green)),
                           (uint8_t)std::min(255, 55 + ch(ChannelRole::Blue)));
    }
    return hs;
}

int64_t DmxBubble::GetMaxParticleLifeMs() const {
    return (int64_t)(kMaxLifeS * 1000.0f) + kSlotMs;
}

void DmxBubble::FindTimingEvents(int head, const std::vector<HeadState>& states, int frameMs, std::vector<TimingEvent>& out) const {
    FindLowFan(head, states, frameMs, kLowFan, out);
    FindLongRuns(head, states, frameMs, (int)std::lround(_maxRunS * 1000.0f), kLongRun, out);
}

std::string DmxBubble::TimingRuleMessage(int rule) const {
    if (rule == kLowFan) {
        return fmt::format("it runs with the fan below {} (Min Fan), so the film breaks on the wands instead of blowing into bubbles", _fanMin);
    }
    return fmt::format("it runs for more than {:g} s without a break (Max Run)", _maxRunS);
}

DmxBubble::Bubble DmxBubble::BubbleAt(const EmitterPhysics::Vec3& dir, float throwM, float sprayDeg, float dropM, float sizeCm,
                                      float fan, float ageS, const std::array<float, 7>& r) {
    using namespace EmitterPhysics;
    Bubble b;
    // Most pop within a few seconds; a few last much longer.
    const float life = 2.0f + (kMaxLifeS - 2.0f) * std::pow(r[5], 1.5f);
    if (ageS < 0.0f || ageS >= life) {
        return b;
    }
    const float reach = std::max(throwM, 0.0f) * (0.15f + 0.85f * std::clamp(fan, 0.0f, 1.0f)) * (0.6f + 0.8f * r[0]);
    const Vec3 d = ConeVelocity(dir, 1.0f, SprayHalfAngle(sprayDeg) * std::sqrt(r[1]), kTwoPi * r[2]);
    const float carried = 1.0f - std::exp(-ageS / kCarryS);
    // Most sink slowly; a few rise on warm air at first.
    const float vSink = -0.05f + 0.25f * r[3];
    const float sink = vSink * (ageS - kCarryS * carried);
    // Wander on the breeze.
    const float amp = 0.25f * carried * (0.4f + r[4]);
    const float w1 = kTwoPi * (0.15f + 0.25f * r[4]);
    const float w2 = kTwoPi * (0.12f + 0.2f * r[6]);
    b.center = { d.x * reach * carried + amp * std::sin(w1 * ageS + kTwoPi * r[2]),
                 d.y * reach * carried - sink + 0.2f * amp * std::sin(2.3f * w2 * ageS + kTwoPi * r[0]),
                 d.z * reach * carried + amp * std::cos(w2 * ageS + kTwoPi * r[6]) };
    if (b.center.y <= -dropM) {
        return b;
    }
    b.alive = true;
    b.radius = 0.005f * std::max(sizeCm, 0.0f) * (0.6f + 0.8f * r[6]) * (0.4f + 0.6f * std::min(1.0f, ageS / kFormS));
    b.pop = std::clamp((ageS - (life - kPopS)) / kPopS, 0.0f, 1.0f);
    // A popping film flies apart.
    b.radius *= 1.0f + 0.4f * b.pop;
    return b;
}

void DmxBubble::BubbleTriangles(const Bubble& b, const EmitterPhysics::Vec3& R, const EmitterPhysics::Vec3& U,
                                std::vector<std::array<float, 5>>& out) {
    if (!b.alive || b.radius <= 0.0f) {
        return;
    }
    const float fade = 1.0f - b.pop;
    const auto at = [&](float cx, float cy, float rad, float a, float alpha, float rim) {
        const float c = std::cos(a) * rad;
        const float s = std::sin(a) * rad;
        return std::array<float, 5>{ b.center.x + R.x * (cx + c) + U.x * (cy + s),
                                     b.center.y + R.y * (cx + c) + U.y * (cy + s),
                                     b.center.z + R.z * (cx + c) + U.z * (cy + s), alpha, rim };
    };
    // A thin film: clear in the middle, bright at the rim.
    const float inner = b.pop > 0.0f ? 0.85f : 0.62f;
    for (int i = 0; i < kRimSegments; ++i) {
        const float a0 = kTwoPi * (float)i / (float)kRimSegments;
        const float a1 = kTwoPi * (float)(i + 1) / (float)kRimSegments;
        const float t0 = (float)i / (float)kRimSegments;
        const float t1 = (float)(i + 1) / (float)kRimSegments;
        const auto i0 = at(0.0f, 0.0f, b.radius * inner, a0, 0.0f, t0);
        const auto i1 = at(0.0f, 0.0f, b.radius * inner, a1, 0.0f, t1);
        const auto o0 = at(0.0f, 0.0f, b.radius, a0, fade, t0);
        const auto o1 = at(0.0f, 0.0f, b.radius, a1, fade, t1);
        out.insert(out.end(), { i0, o0, o1, i0, o1, i1 });
    }
    if (b.pop > 0.0f) {
        return;
    }
    // The window glint, upper left.
    const float gx = -0.38f * b.radius;
    const float gy = 0.42f * b.radius;
    const float gr = 0.2f * b.radius;
    const auto centre = at(gx, gy, 0.0f, 0.0f, 1.0f, -1.0f);
    for (int i = 0; i < kGlintSegments; ++i) {
        const float a0 = kTwoPi * (float)i / (float)kGlintSegments;
        const float a1 = kTwoPi * (float)(i + 1) / (float)kGlintSegments;
        out.insert(out.end(), { centre, at(gx, gy, gr, a0, 0.4f, -1.0f), at(gx, gy, gr, a1, 0.4f, -1.0f) });
    }
}

void DmxBubble::BuildShapes(const std::vector<HeadNow>& heads, int64_t nowMs, xlVertexColorAccumulator* tvac) const {
    using namespace EmitterPhysics;
    if (heads.empty()) {
        return;
    }
    // A bubble lives about 4.6 s on average.
    const int perHeadAlive = (int)(4.6f * 1000.0f / (float)kSlotMs);
    const int perSlot = std::clamp(kBubbleBudget / std::max(1, perHeadAlive * (int)heads.size()), 1, kMaxPerSlot);
    const int64_t lifeMs = (int64_t)(kMaxLifeS * 1000.0f);
    const int64_t k0 = (int64_t)std::ceil((double)(nowMs - lifeMs) / kSlotMs);
    const int64_t k1 = (int64_t)std::floor((double)nowMs / kSlotMs);
    std::vector<std::array<float, 5>> tris;
    for (const auto& hn : heads) {
        if (hn.history == nullptr) {
            continue;
        }
        const uint32_t h = (uint32_t)hn.at.head;
        const float hue = Hash01(h, 0, 7);
        for (int64_t k = k0; k <= k1; ++k) {
            const double t = (double)(k * kSlotMs);
            EmitterAxes cmd;
            bool on = false;
            xlColor tint;
            if (!hn.history->StateAt(t, hn.responses, cmd, on, tint) || !on || cmd[kAxisHeight] < 0.002f) {
                continue;
            }
            const float age = (float)(((double)nowMs - t) / 1000.0);
            const Vec3 dir = GetAimDirection(hn.at.head, cmd[kAxisPan], cmd[kAxisTilt]);
            for (int j = 0; j < perSlot; ++j) {
                // More output, more bubbles.
                if (Hash01(h, k, 50 + j) >= cmd[kAxisHeight]) {
                    continue;
                }
                std::array<float, 7> r;
                for (int m = 0; m < 7; ++m) {
                    r[m] = Hash01(h, k, 60 + j * 8 + m);
                }
                const Bubble b = BubbleAt(dir, _maxHeightM, _sprayAngle, _dropM, _sizeCm, cmd[kAxisFan], age, r);
                tris.clear();
                BubbleTriangles(b, hn.viewRight, hn.viewUp, tris);
                const float sheen = hue + r[2];
                for (const auto& v : tris) {
                    float x, y, z;
                    ToUnitBox(hn.at, { v[0], v[1], v[2] }, x, y, z);
                    xlColor c = v[4] < 0.0f ? xlColor(255, 255, 255) : tint;
                    if (v[4] >= 0.0f) {
                        // A thin film's colours run round the rim.
                        const xlColor rb = Rainbow(sheen + 0.7f * v[4]);
                        c = xlColor((uint8_t)((c.red * 2 + rb.red) / 3), (uint8_t)((c.green * 2 + rb.green) / 3), (uint8_t)((c.blue * 2 + rb.blue) / 3));
                    }
                    c.alpha = (uint8_t)std::lround(std::clamp(v[3], 0.0f, 1.0f) * (v[4] < 0.0f ? 235.0f : 200.0f));
                    tvac->AddVertex(x, y, z, c);
                }
            }
        }
    }
}
