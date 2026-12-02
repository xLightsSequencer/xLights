/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "DmxColdSpark.h"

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

DmxColdSpark::DmxColdSpark(const ModelManager& manager) :
    DmxEmitter(manager, 1, 3.0f, 300, 15.0f) {
    DisplayAs = DisplayAsType::DmxColdSpark;
    _dmxChannelCount = ComputeChannelCount();
}

DmxColdSpark::~DmxColdSpark() {
}

void DmxColdSpark::SetHasArm(bool b) {
    if (b != _hasArm) {
        _hasArm = b;
        ChannelMapChanged();
    }
}

void DmxColdSpark::SetBurnTimeMs(int ms) {
    _burnTimeMs = std::clamp(ms, 100, 10000);
}

void DmxColdSpark::SetWarmUpS(int s) {
    _warmUpS = std::clamp(s, 0, 1800);
}

void DmxColdSpark::SetArmMin(int v) {
    _armMin = std::clamp(v, 0, 255);
    _armMax = std::max(_armMax, _armMin);
}

void DmxColdSpark::SetArmMax(int v) {
    _armMax = std::clamp(v, 0, 255);
    _armMin = std::min(_armMin, _armMax);
}

void DmxColdSpark::SetArmOn(int v) {
    _armOn = std::clamp(v, 0, 255);
}

void DmxColdSpark::FindTimingEvents(int head, const std::vector<HeadState>& states, int frameMs, std::vector<TimingEvent>& out) const {
    if (!_hasArm || states.empty()) {
        return;
    }
    // When the arm came on during the sequence; -1 when armed from the
    // first frame, since it may have been warmed up before the sequence.
    int armedAt = -1;
    bool wasArmed = states[0].enabled;
    bool wasDisarmedOutput = false;
    bool wasFiring = false;
    for (size_t f = 0; f < states.size(); ++f) {
        const HeadState& s = states[f];
        const int t = (int)f * frameMs;
        if (s.enabled && !wasArmed) {
            armedAt = t;
        }
        wasArmed = s.enabled;
        const bool output = s.target >= 0.002f;
        const bool disarmedOutput = output && !s.enabled;
        if (disarmedOutput && !wasDisarmedOutput) {
            out.push_back({ kNotArmed, head, t });
        }
        wasDisarmedOutput = disarmedOutput;
        const bool firing = output && s.enabled;
        if (firing && !wasFiring && _warmUpS > 0 && armedAt >= 0 &&
            (int64_t)t - armedAt < (int64_t)_warmUpS * 1000) {
            out.push_back({ kWarmUp, head, t });
        }
        wasFiring = firing;
    }
}

std::string DmxColdSpark::TimingRuleMessage(int rule) const {
    if (rule == kNotArmed) {
        return "the output is on while the arm channel is outside its window, so the machine won't fire";
    }
    return fmt::format("it fires less than {} s after its arm channel came on. Most machines have to warm up first: arm it earlier, "
                       "or from the start of the sequence if the show warms the machines up beforehand", _warmUpS);
}

std::vector<DmxEmitter::ChannelGroup> DmxColdSpark::GetChannelGroups() const {
    std::vector<ChannelGroup> g;
    using R = ChannelRole;
    g.push_back(_height16Bit ? ChannelGroup{ { "Height", "-Height Fine" }, { R::Height, R::HeightFine } }
                             : ChannelGroup{ { "Height" }, { R::Height } });
    if (_hasArm) {
        g.push_back({ { "Arm" }, { R::Gate } });
    }
    AppendMotionGroups(g);
    return g;
}

DmxEmitter::HeadState DmxColdSpark::ReadHeadState(int head, const ChannelSource& value) const {
    HeadState hs;
    hs.target = ReadHeightCommand(GetHeightChannel(head), GetHeightFineChannel(head), value);
    if (_hasArm) {
        const int v = value(GetArmChannel(head));
        hs.enabled = v >= _armMin && v <= _armMax;
    }
    return hs;
}

int64_t DmxColdSpark::GetMaxParticleLifeMs() const {
    using namespace EmitterPhysics;
    float flight = DragFlightTime(DragLaunchSpeed(_maxHeightM, kSparkDrag), kSparkDrag);
    return std::min<int64_t>(_burnTimeMs, (int64_t)(flight * 1000.0f) + 1);
}

xlColor DmxColdSpark::SparkColor(float f) {
    static const xlColor hot(255, 250, 225);
    static const xlColor gold(255, 210, 110);
    static const xlColor orange(255, 140, 40);
    static const xlColor ember(190, 55, 10);
    f = std::clamp(f, 0.0f, 1.0f);
    xlColor c;
    if (f < 0.2f) {
        c = Lerp(hot, gold, f / 0.2f);
    } else if (f < 0.65f) {
        c = Lerp(gold, orange, (f - 0.2f) / 0.45f);
    } else {
        c = Lerp(orange, ember, (f - 0.65f) / 0.35f);
    }
    // Full brightness for most of the burn, then die away.
    c.alpha = f < 0.6f ? 255 : (uint8_t)(255.0f * (1.0f - (f - 0.6f) / 0.4f));
    return c;
}

void DmxColdSpark::EmitParticles(const Emission& e, xlVertexColorAccumulator* tvac) const {
    using namespace EmitterPhysics;
    const float h = e.command * _maxHeightM;
    const float v0 = DragLaunchSpeed(h, kSparkDrag);
    const float spray = SprayHalfAngle(_sprayAngle);
    const float burnS = (float)_burnTimeMs / 1000.0f;
    // A different flicker pattern every 40 ms of the spark's life.
    const int64_t flickerStep = (int64_t)(e.ageS * 25.0f);
    for (int d = 0; d < e.particles; ++d) {
        float r1 = Hash01(e.head, e.index, d * 5);
        float r2 = Hash01(e.head, e.index, d * 5 + 1);
        float r3 = Hash01(e.head, e.index, d * 5 + 2);
        float r4 = Hash01(e.head, e.index, d * 5 + 3);
        float life = burnS * (0.45f + 0.55f * r4);
        if (e.ageS >= life) {
            continue;
        }
        float x, y, z;
        if (!ParticlePosition(e, v0 * (1.0f - 0.15f * r3), spray * std::sqrt(r1), 2.0f * kPi * r2, x, y, z)) {
            continue;
        }
        xlColor c = SparkColor(e.ageS / life);
        float flicker = 0.6f + 0.4f * Hash01(e.head + 7919u, e.index * 64 + flickerStep, d);
        c.alpha = (uint8_t)((float)c.alpha * flicker);
        tvac->AddVertex(x, y, z, c);
    }
}
