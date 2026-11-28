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

std::vector<DmxEmitter::ChannelGroup> DmxColdSpark::GetChannelGroups() const {
    std::vector<ChannelGroup> g;
    using R = ChannelRole;
    g.push_back(_height16Bit ? ChannelGroup{ { "Height", "-Height Fine" }, { R::Height, R::HeightFine } }
                             : ChannelGroup{ { "Height" }, { R::Height } });
    if (_hasArm) {
        g.push_back({ { "Arm" }, { R::Gate } });
    }
    return g;
}

DmxEmitter::HeadState DmxColdSpark::ReadHeadState(int head) const {
    HeadState hs;
    hs.target = ReadHeightCommand(GetHeightChannel(head), GetHeightFineChannel(head));
    hs.enabled = !_hasArm || GetChannelValue(GetArmChannel(head), false) >= 128;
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
    const float maxH = _maxHeightM;
    const float h = e.command * maxH;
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
        float theta = spray * std::sqrt(r1);
        float phi = 2.0f * kPi * r2;
        float speed = v0 * (1.0f - 0.15f * r3);
        float vy = speed * std::cos(theta);
        float vh = speed * std::sin(theta);
        float y = DragHeightAt(vy, kSparkDrag, e.ageS);
        if (y < 0.0f) {
            continue;
        }
        float dist = DragDistanceAt(vh, kSparkDrag, e.ageS);
        float lx = e.x + dist * std::cos(phi) / maxH * e.aspectX;
        float lz = e.z + dist * std::sin(phi) / maxH * e.aspectZ;
        xlColor c = SparkColor(e.ageS / life);
        float flicker = 0.6f + 0.4f * Hash01(e.head + 7919u, e.index * 64 + flickerStep, d);
        c.alpha = (uint8_t)((float)c.alpha * flicker);
        tvac->AddVertex(lx, -0.47f + y / maxH, lz, c);
    }
}
