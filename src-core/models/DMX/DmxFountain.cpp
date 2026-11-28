/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "DmxFountain.h"

#include <algorithm>
#include <cmath>

#include "../../graphics/xlGraphicsAccumulators.h"

namespace {
constexpr float kPi = 3.14159265358979f;
} // namespace

DmxFountain::DmxFountain(const ModelManager& manager) :
    DmxEmitter(manager, 1, 3.0f, 1000, 4.0f) {
    DisplayAs = DisplayAsType::DmxFountain;
    _dmxChannelCount = ComputeChannelCount();
}

DmxFountain::~DmxFountain() {
}

void DmxFountain::SetHasValve(bool b) {
    if (b != _hasValve) {
        _hasValve = b;
        ChannelMapChanged();
    }
}

void DmxFountain::SetColorMode(ColorMode m) {
    if (m != ColorMode::None && m != ColorMode::RGB && m != ColorMode::RGBW) {
        m = ColorMode::None;
    }
    if (m != _colorMode) {
        _colorMode = m;
        ChannelMapChanged();
    }
}

std::vector<DmxEmitter::ChannelGroup> DmxFountain::GetChannelGroups() const {
    std::vector<ChannelGroup> g;
    using R = ChannelRole;
    g.push_back(_height16Bit ? ChannelGroup{ { "Height", "-Height Fine" }, { R::Height, R::HeightFine } }
                             : ChannelGroup{ { "Height" }, { R::Height } });
    if (_hasValve) {
        g.push_back({ { "Valve" }, { R::Gate } });
    }
    if (_colorMode == ColorMode::RGB) {
        g.push_back({ { "Red", "Green", "Blue" }, { R::Red, R::Green, R::Blue } });
    } else if (_colorMode == ColorMode::RGBW) {
        g.push_back({ { "Red", "Green", "Blue", "White" }, { R::Red, R::Green, R::Blue, R::White } });
    }
    return g;
}

DmxFountain::NozzleChannels DmxFountain::GetNozzleChannels(int nozzle) const {
    NozzleChannels ch;
    if (nozzle < 0 || nozzle >= _numHeads) {
        return ch;
    }
    int g = 0;
    ch.height = GroupChannel(nozzle, g, 0);
    ch.heightFine = GroupChannel(nozzle, g, 1);
    ++g;
    if (_hasValve) {
        ch.valve = GroupChannel(nozzle, g++, 0);
    }
    if (_colorMode != ColorMode::None) {
        ch.red = GroupChannel(nozzle, g, 0);
        ch.green = GroupChannel(nozzle, g, 1);
        ch.blue = GroupChannel(nozzle, g, 2);
        ch.white = GroupChannel(nozzle, g, 3);
    }
    return ch;
}

DmxEmitter::HeadState DmxFountain::ReadHeadState(int head) const {
    NozzleChannels ch = GetNozzleChannels(head);
    HeadState hs;
    hs.target = ReadHeightCommand(ch.height, ch.heightFine);
    hs.enabled = !_hasValve || GetChannelValue(ch.valve, false) >= 128;
    hs.color = xlColor(200, 220, 255);
    if (_colorMode != ColorMode::None) {
        int w = ch.white >= 0 ? GetChannelValue(ch.white, false) : 0;
        // Unlit water still catches some ambient light.
        hs.color = xlColor((uint8_t)std::min(255, GetChannelValue(ch.red, false) + w + 25),
                           (uint8_t)std::min(255, GetChannelValue(ch.green, false) + w + 30),
                           (uint8_t)std::min(255, GetChannelValue(ch.blue, false) + w + 40));
    }
    return hs;
}

int64_t DmxFountain::GetMaxParticleLifeMs() const {
    return (int64_t)(EmitterPhysics::FlightTime(_maxHeightM) * 1000.0f);
}

void DmxFountain::EmitParticles(const Emission& e, xlVertexColorAccumulator* tvac) const {
    using namespace EmitterPhysics;
    const float maxH = _maxHeightM;
    const float h = e.command * maxH;
    const float v0 = LaunchSpeed(h);
    const float flight = FlightTime(h);
    if (e.ageS > flight * 1.05f) {
        return;
    }
    const float spray = SprayHalfAngle(_sprayAngle);
    const float fade = 1.0f - 0.7f * std::min(1.0f, e.ageS / std::max(flight, 0.001f));
    const xlColor dc(e.color.red, e.color.green, e.color.blue, (uint8_t)(220.0f * fade));
    for (int d = 0; d < e.particles; ++d) {
        float r1 = Hash01(e.head, e.index, d * 3);
        float r2 = Hash01(e.head, e.index, d * 3 + 1);
        float r3 = Hash01(e.head, e.index, d * 3 + 2);
        float theta = spray * std::sqrt(r1);
        float phi = 2.0f * kPi * r2;
        float speed = v0 * (1.0f - 0.06f * r3);
        float vy = speed * std::cos(theta);
        float vh = speed * std::sin(theta);
        float y = HeightAt(vy, e.ageS);
        if (y < 0.0f) {
            continue;
        }
        float lx = e.x + vh * std::cos(phi) * e.ageS / maxH * e.aspectX;
        float lz = e.z + vh * std::sin(phi) * e.ageS / maxH * e.aspectZ;
        tvac->AddVertex(lx, -0.47f + y / maxH, lz, dc);
    }
}
