/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "EmitterPhysics.h"

#include <algorithm>
#include <cmath>

namespace EmitterPhysics {

float CommandFromValue(int value, int maxValue, float gamma) {
    if (maxValue <= 0 || value <= 0) {
        return 0.0f;
    }
    float x = std::min(1.0f, (float)value / (float)maxValue);
    if (gamma <= 0.0f) {
        gamma = 1.0f;
    }
    return std::pow(x, gamma);
}

float Slew(float current, float target, double dtMs, float responseMs) {
    if (responseMs <= 0.0f) {
        return target;
    }
    float maxStep = (float)(std::max(0.0, dtMs) / responseMs);
    float delta = target - current;
    if (delta > maxStep) {
        return current + maxStep;
    }
    if (delta < -maxStep) {
        return current - maxStep;
    }
    return target;
}

float LaunchSpeed(float heightM) {
    if (heightM <= 0.0f) {
        return 0.0f;
    }
    return std::sqrt(2.0f * kGravity * heightM);
}

float FlightTime(float heightM) {
    if (heightM <= 0.0f) {
        return 0.0f;
    }
    return 2.0f * std::sqrt(2.0f * heightM / kGravity);
}

float SprayHalfAngle(float coneDeg) {
    constexpr float kMinConeDeg = 0.5f;
    return std::max(coneDeg, kMinConeDeg) * 0.5f * 3.14159265358979f / 180.0f;
}

float HeightAt(float vy, float ageS) {
    return vy * ageS - 0.5f * kGravity * ageS * ageS;
}

float DragHeightAt(float vy, float k, float ageS) {
    if (k <= 0.0f) {
        return HeightAt(vy, ageS);
    }
    const float vt = kGravity / k;
    return (vy + vt) * (1.0f - std::exp(-k * ageS)) / k - vt * ageS;
}

float DragDistanceAt(float vh, float k, float ageS) {
    if (k <= 0.0f) {
        return vh * ageS;
    }
    return vh * (1.0f - std::exp(-k * ageS)) / k;
}

float DragApexHeight(float vy, float k) {
    if (vy <= 0.0f) {
        return 0.0f;
    }
    if (k <= 0.0f) {
        return vy * vy / (2.0f * kGravity);
    }
    const float vt = kGravity / k;
    return vy / k - vt / k * std::log1p(vy / vt);
}

float DragLaunchSpeed(float heightM, float k) {
    if (heightM <= 0.0f) {
        return 0.0f;
    }
    if (k <= 0.0f) {
        return LaunchSpeed(heightM);
    }
    // Drag only ever lowers the apex, so the drag-free speed is a lower bound.
    float lo = LaunchSpeed(heightM);
    float hi = lo * 2.0f;
    while (DragApexHeight(hi, k) < heightM && hi < 1.0e4f) {
        hi *= 2.0f;
    }
    for (int i = 0; i < 40; ++i) {
        float mid = 0.5f * (lo + hi);
        if (DragApexHeight(mid, k) < heightM) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    return 0.5f * (lo + hi);
}

float DragFlightTime(float vy, float k) {
    if (vy <= 0.0f) {
        return 0.0f;
    }
    if (k <= 0.0f) {
        return 2.0f * vy / kGravity;
    }
    const float vt = kGravity / k;
    // Falling takes longer than rising: search past the apex.
    float lo = std::log1p(vy / vt) / k;
    float hi = lo * 2.0f + 0.01f;
    while (DragHeightAt(vy, k, hi) > 0.0f && hi < 1.0e4f) {
        hi *= 2.0f;
    }
    for (int i = 0; i < 40; ++i) {
        float mid = 0.5f * (lo + hi);
        if (DragHeightAt(vy, k, mid) > 0.0f) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    return 0.5f * (lo + hi);
}

Vec3 AimDirection(float tiltDeg, float panDeg) {
    constexpr float kDeg = 3.14159265358979f / 180.0f;
    const float t = tiltDeg * kDeg;
    const float p = panDeg * kDeg;
    return { std::sin(t) * std::cos(p), std::cos(t), std::sin(t) * std::sin(p) };
}

Vec3 ConeVelocity(const Vec3& dir, float speed, float theta, float phi) {
    // Two unit vectors perpendicular to dir.
    Vec3 a = std::abs(dir.y) < 0.99f ? Vec3{ 0.0f, 1.0f, 0.0f } : Vec3{ 1.0f, 0.0f, 0.0f };
    Vec3 u{ dir.y * a.z - dir.z * a.y, dir.z * a.x - dir.x * a.z, dir.x * a.y - dir.y * a.x };
    float ul = std::sqrt(u.x * u.x + u.y * u.y + u.z * u.z);
    u = { u.x / ul, u.y / ul, u.z / ul };
    Vec3 w{ dir.y * u.z - dir.z * u.y, dir.z * u.x - dir.x * u.z, dir.x * u.y - dir.y * u.x };
    const float ca = std::cos(theta);
    const float sa = std::sin(theta);
    const float cp = std::cos(phi);
    const float sp = std::sin(phi);
    return { speed * (ca * dir.x + sa * (cp * u.x + sp * w.x)),
             speed * (ca * dir.y + sa * (cp * u.y + sp * w.y)),
             speed * (ca * dir.z + sa * (cp * u.z + sp * w.z)) };
}

Vec3 PositionAt(const Vec3& v, float k, float ageS) {
    return { DragDistanceAt(v.x, k, ageS), DragHeightAt(v.y, k, ageS), DragDistanceAt(v.z, k, ageS) };
}

float Hash01(uint32_t a, int64_t b, uint32_t c) {
    uint64_t x = ((uint64_t)a << 40) ^ (uint64_t)b ^ ((uint64_t)c << 52) ^ 0x9E3779B97F4A7C15ull;
    x ^= x >> 30;
    x *= 0xBF58476D1CE4E5B9ull;
    x ^= x >> 27;
    x *= 0x94D049BB133111EBull;
    x ^= x >> 31;
    return (float)(x >> 40) / (float)(1ull << 24);
}

} // namespace EmitterPhysics

namespace {
EmitterAxes SlewAxes(const EmitterSample& s, double dtMs, const EmitterAxes& responsesMs) {
    EmitterAxes out;
    for (int a = 0; a < kEmitterAxes; ++a) {
        out[a] = EmitterPhysics::Slew(s.command[a], s.target[a], dtMs, responsesMs[a]);
    }
    return out;
}
} // namespace

void EmitterHistory::Reset(int64_t ms, const EmitterAxes& targets, bool enabled, const xlColor& color, int64_t keepMs) {
    _samples.clear();
    _samples.push_back({ ms - std::max<int64_t>(keepMs, 0), targets, targets, enabled, color });
    _samples.push_back({ ms, targets, targets, enabled, color });
}

bool EmitterHistory::Advance(int64_t ms, const EmitterAxes& targets, bool enabled, const xlColor& color,
                             const EmitterAxes& responsesMs, int64_t keepMs) {
    if (_samples.empty() || ms < _samples.back().ms || ms - _samples.back().ms > kSeekThresholdMs) {
        Reset(ms, targets, enabled, color, keepMs);
        return true;
    }
    if (ms == _samples.back().ms) {
        // Redraw of the same frame. The channel values may have been edited, so
        // replace this frame's sample rather than keeping the stale one.
        if (_samples.size() < 2) {
            Reset(ms, targets, enabled, color, keepMs);
            return false;
        }
        _samples.pop_back();
    }
    const EmitterSample& prev = _samples.back();
    EmitterAxes command = SlewAxes(prev, (double)(ms - prev.ms), responsesMs);
    _samples.push_back({ ms, targets, command, enabled, color });

    // Keep one sample at or before the cutoff so StateAt can answer for it.
    int64_t cutoff = ms - std::max<int64_t>(keepMs, 0);
    while (_samples.size() > 2 && _samples[1].ms <= cutoff) {
        _samples.pop_front();
    }
    return false;
}

bool EmitterHistory::StateAt(double tMs, const EmitterAxes& responsesMs, EmitterAxes& commands, bool& enabled, xlColor& color) const {
    if (_samples.empty() || tMs < (double)_samples.front().ms) {
        return false;
    }
    auto it = std::upper_bound(_samples.begin(), _samples.end(), tMs,
                               [](double t, const EmitterSample& s) { return t < (double)s.ms; });
    const EmitterSample& s = *(it - 1);
    commands = SlewAxes(s, tMs - (double)s.ms, responsesMs);
    enabled = s.enabled;
    color = s.color;
    return true;
}

bool EmitterHistory::Advance(int64_t ms, float target, bool enabled, const xlColor& color, float responseMs, int64_t keepMs) {
    return Advance(ms, { target, 0.5f, 0.5f }, enabled, color, { responseMs, 0.0f, 0.0f }, keepMs);
}

bool EmitterHistory::StateAt(double tMs, float responseMs, float& command, bool& enabled, xlColor& color) const {
    EmitterAxes c;
    if (!StateAt(tMs, { responseMs, 0.0f, 0.0f }, c, enabled, color)) {
        return false;
    }
    command = c[kAxisHeight];
    return true;
}
