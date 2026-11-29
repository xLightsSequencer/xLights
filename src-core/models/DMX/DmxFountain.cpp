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

#include <spdlog/fmt/fmt.h>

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

void DmxFountain::SetMinValveCycleMs(int ms) {
    _minValveCycleMs = std::clamp(ms, 0, 10000);
}

void DmxFountain::FindTimingEvents(int head, const std::vector<HeadState>& states, int frameMs, std::vector<TimingEvent>& out) const {
    // With a valve, its openings; without one, the pump starting.
    const bool valve = _hasValve;
    const int minCycle = valve ? _minValveCycleMs : kMinPumpCycleMs;
    if (minCycle <= 0) {
        return;
    }
    bool was = false;
    int lastOpen = -1;
    for (size_t f = 0; f < states.size(); ++f) {
        const bool on = valve ? states[f].enabled : states[f].target >= 0.002f;
        const int t = (int)f * frameMs;
        if (on && !was) {
            if (lastOpen >= 0 && t - lastOpen < minCycle) {
                out.push_back({ valve ? kValveCycle : kPumpCycle, head, t });
            }
            lastOpen = t;
        }
        was = on;
    }
}

std::string DmxFountain::TimingRuleMessage(int rule) const {
    if (rule == kValveCycle) {
        return fmt::format("the valve opens again less than {} ms after it last opened. Switching a valve this fast causes water hammer and wears it out", _minValveCycleMs);
    }
    return fmt::format("the pump starts again less than {} ms after it last started. Restarting a pump this often wears it out; a valve channel is better for fast on/off", kMinPumpCycleMs);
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
    AppendMotionGroups(g);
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
    ch.height = GetRoleChannel(nozzle, ChannelRole::Height);
    ch.heightFine = GetRoleChannel(nozzle, ChannelRole::HeightFine);
    ch.valve = GetRoleChannel(nozzle, ChannelRole::Gate);
    ch.pan = GetRoleChannel(nozzle, ChannelRole::Pan);
    ch.tilt = GetRoleChannel(nozzle, ChannelRole::Tilt);
    ch.red = GetRoleChannel(nozzle, ChannelRole::Red);
    ch.green = GetRoleChannel(nozzle, ChannelRole::Green);
    ch.blue = GetRoleChannel(nozzle, ChannelRole::Blue);
    ch.white = GetRoleChannel(nozzle, ChannelRole::White);
    return ch;
}

DmxEmitter::HeadState DmxFountain::ReadHeadState(int head, const ChannelSource& value) const {
    NozzleChannels ch = GetNozzleChannels(head);
    HeadState hs;
    hs.target = ReadHeightCommand(ch.height, ch.heightFine, value);
    hs.enabled = !_hasValve || value(ch.valve) >= 128;
    hs.color = xlColor(200, 220, 255);
    if (_colorMode != ColorMode::None) {
        int w = ch.white >= 0 ? value(ch.white) : 0;
        // Unlit water still catches some ambient light.
        hs.color = xlColor((uint8_t)std::min(255, value(ch.red) + w + 25),
                           (uint8_t)std::min(255, value(ch.green) + w + 30),
                           (uint8_t)std::min(255, value(ch.blue) + w + 40));
    }
    return hs;
}

int64_t DmxFountain::GetMaxParticleLifeMs() const {
    return (int64_t)(EmitterPhysics::FlightTime(_maxHeightM) * 1000.0f);
}

void DmxFountain::EmitParticles(const Emission& e, xlVertexColorAccumulator* tvac) const {
    using namespace EmitterPhysics;
    const float h = e.command * _maxHeightM;
    const float v0 = LaunchSpeed(h);
    // The vertical jet stays up longest; a tilted one lands sooner and is
    // dropped by ParticlePosition.
    const float flight = FlightTime(h);
    if (e.ageS > flight * 1.05f) {
        return;
    }
    const float spray = SprayHalfAngle(_sprayAngle);
    const float fade = 1.0f - 0.7f * std::min(1.0f, e.ageS / std::max(flight, 0.001f));
    const xlColor dc(e.color.red, e.color.green, e.color.blue, (uint8_t)(220.0f * fade));
    if (_streamStyle == StreamStyle::Laminar) {
        // One unbroken rod: fill this emission's slice of launch times with
        // points on the jet's centre path, with no spray or speed jitter.
        const float slice = (float)kEmitIntervalMs / 1000.0f;
        Emission s = e;
        for (int d = 0; d < e.particles; ++d) {
            s.ageS = e.ageS - slice * (float)d / (float)e.particles;
            if (s.ageS < 0.0f) {
                break;
            }
            float x, y, z;
            if (ParticlePosition(s, v0, 0.0f, 0.0f, x, y, z)) {
                tvac->AddVertex(x, y, z, dc);
            }
        }
        return;
    }
    for (int d = 0; d < e.particles; ++d) {
        float r1 = Hash01(e.head, e.index, d * 3);
        float r2 = Hash01(e.head, e.index, d * 3 + 1);
        float r3 = Hash01(e.head, e.index, d * 3 + 2);
        float x, y, z;
        if (ParticlePosition(e, v0 * (1.0f - 0.06f * r3), spray * std::sqrt(r1), 2.0f * kPi * r2, x, y, z)) {
            tvac->AddVertex(x, y, z, dc);
        }
    }
}
