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

void DmxFountain::SetMinPumpRestartS(int s) {
    _minPumpRestartS = std::clamp(s, 0, 600);
}

void DmxFountain::FindTimingEvents(int head, const std::vector<HeadState>& states, int frameMs, std::vector<TimingEvent>& out) const {
    // With a valve, the time from one opening to the next; without one,
    // how long the pump was off before it started again.
    const bool valve = _hasValve;
    const int64_t minGap = valve ? _minValveCycleMs : (int64_t)_minPumpRestartS * 1000;
    if (minGap <= 0) {
        return;
    }
    bool was = false;
    int lastOpen = -1;
    int lastStop = -1;
    for (size_t f = 0; f < states.size(); ++f) {
        const bool on = valve ? states[f].enabled : states[f].running;
        const int t = (int)f * frameMs;
        if (on && !was) {
            const int since = valve ? lastOpen : lastStop;
            if (since >= 0 && t - since < minGap) {
                out.push_back({ valve ? kValveCycle : kPumpCycle, head, t });
            }
            lastOpen = t;
        } else if (!on && was) {
            lastStop = t;
        }
        was = on;
    }
}

std::string DmxFountain::TimingRuleMessage(int rule) const {
    if (rule == kValveCycle) {
        return fmt::format("the valve opens again less than {} ms after it last opened. Switching a valve this fast causes water hammer and wears it out", _minValveCycleMs);
    }
    return fmt::format("the pump starts again less than {} s after it stopped. Restarting a pump this often overheats and wears it out; a valve channel is better for fast on/off", _minPumpRestartS);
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
    hs.target = ReadHeightCommand(ch.height, ch.heightFine, value, &hs.running);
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
    return (int64_t)((EmitterPhysics::FlightTime(_maxHeightM) + (_splash ? kSplashS : 0.0f)) * 1000.0f);
}

bool DmxFountain::SplashOffset(const EmitterPhysics::Vec3& impact, float splashAgeS, float strength, float r1, float r2, float r3,
                               EmitterPhysics::Vec3& out) {
    using namespace EmitterPhysics;
    if (splashAgeS < 0.0f || splashAgeS >= kSplashS || strength <= 0.0f) {
        return false;
    }
    const float down = std::max(0.0f, -impact.y);
    const float h = std::sqrt(impact.x * impact.x + impact.z * impact.z);
    const float speed = std::sqrt(down * down + h * h);
    // Thrown back up by a fraction of the fall, and outward: mostly onward
    // for a drop that came in at a slant, all round for one that fell
    // straight down.
    const float up = strength * 0.5f * down * (0.4f + 0.6f * r1);
    const float outSpeed = strength * 0.25f * speed * (0.5f + r2);
    const float slant = speed > 0.0f ? std::min(1.0f, h / speed) : 0.0f;
    const float heading = h > 1e-4f ? std::atan2(impact.z, impact.x) : 0.0f;
    const float psi = heading + (r3 - 0.5f) * 2.0f * kPi * (1.0f - 0.6f * slant);
    const float s = splashAgeS;
    out = { outSpeed * std::cos(psi) * s, up * s - 0.5f * kGravity * s * s, outSpeed * std::sin(psi) * s };
    return out.y >= 0.0f || s == 0.0f;
}

void DmxFountain::EmitParticles(const Emission& e, xlVertexColorAccumulator* tvac) const {
    using namespace EmitterPhysics;
    const float h = e.command * _maxHeightM;
    const float v0 = LaunchSpeed(h);
    // The vertical jet stays up longest; a tilted one lands sooner and is
    // dropped by ParticlePosition.
    const float flight = FlightTime(h);
    if (e.ageS > flight * 1.05f + (_splash ? kSplashS : 0.0f)) {
        return;
    }
    const float spray = SprayHalfAngle(_sprayAngle);
    const float fade = 1.0f - 0.7f * std::min(1.0f, e.ageS / std::max(flight, 0.001f));
    const xlColor dc(e.color.red, e.color.green, e.color.blue, (uint8_t)(220.0f * fade));
    const bool laminar = _streamStyle == StreamStyle::Laminar;
    // A drop launched at `v` and `ageS` old: in the air, or splashing where
    // it landed (water has no drag, so it lands at 2 vy / g).
    auto drop = [&](const Vec3& v, float ageS, float r1, float r2, float r3) {
        if (v.y <= 0.0f) {
            return;
        }
        const float landS = 2.0f * v.y / kGravity;
        float x, y, z;
        if (ageS < landS) {
            Emission s = e;
            s.ageS = ageS;
            const Vec3 p = PositionAt(v, 0.0f, ageS);
            ToUnitBox(s, p, x, y, z);
            tvac->AddVertex(x, y, z, dc);
            return;
        }
        Vec3 off;
        if (!_splash || !SplashOffset({ v.x, -v.y, v.z }, ageS - landS, laminar ? 0.4f : 1.0f, r1, r2, r3, off)) {
            return;
        }
        const Vec3 at{ v.x * landS + off.x, off.y, v.z * landS + off.z };
        ToUnitBox(e, at, x, y, z);
        const float f = 1.0f - (ageS - landS) / kSplashS;
        tvac->AddVertex(x, y, z, xlColor(dc.red, dc.green, dc.blue, (uint8_t)(200.0f * f)));
    };
    if (laminar) {
        // One unbroken rod: fill this emission's slice of launch times with
        // points on the jet's centre path, with no spray or speed jitter.
        const float slice = (float)kEmitIntervalMs / 1000.0f;
        const Vec3 v = ConeVelocity(e.dir, v0, 0.0f, 0.0f);
        for (int d = 0; d < e.particles; ++d) {
            const float age = e.ageS - slice * (float)d / (float)e.particles;
            if (age < 0.0f) {
                break;
            }
            drop(v, age, Hash01(e.head, e.index, d * 3), Hash01(e.head, e.index, d * 3 + 1), Hash01(e.head, e.index, d * 3 + 2));
        }
    } else {
        for (int d = 0; d < e.particles; ++d) {
            float r1 = Hash01(e.head, e.index, d * 3);
            float r2 = Hash01(e.head, e.index, d * 3 + 1);
            float r3 = Hash01(e.head, e.index, d * 3 + 2);
            const Vec3 v = ConeVelocity(e.dir, v0 * (1.0f - 0.06f * r3), spray * std::sqrt(r1), 2.0f * kPi * r2);
            drop(v, e.ageS, Hash01(e.head, e.index, d * 3 + 100), Hash01(e.head, e.index, d * 3 + 101), r3);
        }
    }
    if (!_splash) {
        return;
    }
    // Foam: rings spreading out on the surface where the jet comes down.
    const Vec3 vc = ConeVelocity(e.dir, v0, 0.0f, 0.0f);
    const float landS = vc.y > 0.0f ? 2.0f * vc.y / kGravity : 0.0f;
    const float s = e.ageS - landS;
    if (landS <= 0.0f || s < 0.0f || s >= kSplashS) {
        return;
    }
    const float f = 1.0f - s / kSplashS;
    const float radius = 0.03f * h + (laminar ? 0.2f : 0.5f) * s;
    for (int i = 0; i < 2; ++i) {
        const float a = 2.0f * kPi * Hash01(e.head, e.index, 200 + i);
        const Vec3 at{ vc.x * landS + radius * std::cos(a), 0.005f * h, vc.z * landS + radius * std::sin(a) };
        float x, y, z;
        ToUnitBox(e, at, x, y, z);
        tvac->AddVertex(x, y, z, xlColor(dc.red, dc.green, dc.blue, (uint8_t)(150.0f * f * f)));
    }
}
