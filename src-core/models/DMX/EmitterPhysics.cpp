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
#include <limits>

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

namespace {
// ln(cosh x) without overflow for large x.
float LogCosh(float x) {
    x = std::abs(x);
    return x + std::log(0.5f + 0.5f * std::exp(-2.0f * x));
}
float QuadTerminal(float k) {
    return std::sqrt(kGravity / k);
}
} // namespace

float QuadApexHeight(float vy, float k) {
    if (k <= 0.0f || vy <= 0.0f) {
        return k <= 0.0f ? DragApexHeight(vy, 0.0f) : 0.0f;
    }
    const float r = vy / QuadTerminal(k);
    return std::log1p(r * r) / (2.0f * k);
}

float QuadApexTime(float vy, float k) {
    if (vy <= 0.0f) {
        return 0.0f;
    }
    if (k <= 0.0f) {
        return vy / kGravity;
    }
    const float vt = QuadTerminal(k);
    return vt / kGravity * std::atan(vy / vt);
}

float QuadLaunchSpeed(float heightM, float k) {
    if (heightM <= 0.0f) {
        return 0.0f;
    }
    if (k <= 0.0f) {
        return LaunchSpeed(heightM);
    }
    return QuadTerminal(k) * std::sqrt(std::expm1(2.0f * k * heightM));
}

float QuadHeightAt(float vy, float k, float ageS) {
    if (k <= 0.0f) {
        return HeightAt(vy, ageS);
    }
    const float vt = QuadTerminal(k);
    if (vy <= 0.0f) {
        // Launched level or downward: falling from the start.
        const float phi0 = std::atanh(std::min(-vy / vt, 0.999f));
        return -(LogCosh(phi0 + kGravity * ageS / vt) - LogCosh(phi0)) / k;
    }
    const float th = std::atan(vy / vt);
    const float apexT = vt / kGravity * th;
    if (ageS <= apexT) {
        return std::log(std::cos(th - kGravity * ageS / vt) / std::cos(th)) / k;
    }
    return QuadApexHeight(vy, k) - LogCosh(kGravity * (ageS - apexT) / vt) / k;
}

float QuadVelocityAt(float vy, float k, float ageS) {
    if (k <= 0.0f) {
        return vy - kGravity * ageS;
    }
    const float vt = QuadTerminal(k);
    if (vy <= 0.0f) {
        const float phi0 = std::atanh(std::min(-vy / vt, 0.999f));
        return -vt * std::tanh(phi0 + kGravity * ageS / vt);
    }
    const float th = std::atan(vy / vt);
    const float apexT = vt / kGravity * th;
    if (ageS <= apexT) {
        return vt * std::tan(th - kGravity * ageS / vt);
    }
    return -vt * std::tanh(kGravity * (ageS - apexT) / vt);
}

float QuadDistanceAt(float vh, float k, float ageS) {
    if (k <= 0.0f) {
        return vh * ageS;
    }
    const float d = std::log1p(k * std::abs(vh) * std::max(0.0f, ageS)) / k;
    return vh < 0.0f ? -d : d;
}

float QuadFlightTime(float vy, float k) {
    if (vy <= 0.0f) {
        return 0.0f;
    }
    if (k <= 0.0f) {
        return 2.0f * vy / kGravity;
    }
    const float vt = QuadTerminal(k);
    return QuadApexTime(vy, k) + vt / kGravity * std::acosh(std::exp(k * QuadApexHeight(vy, k)));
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

Vec3 QuadPositionAt(const Vec3& v, float k, float ageS) {
    return { QuadDistanceAt(v.x, k, ageS), QuadHeightAt(v.y, k, ageS), QuadDistanceAt(v.z, k, ageS) };
}

Vec3 QuadVelocity3At(const Vec3& v, float k, float ageS) {
    auto h = [&](float vh) { return k > 0.0f ? vh / (1.0f + k * std::abs(vh) * ageS) : vh; };
    return { h(v.x), QuadVelocityAt(v.y, k, ageS), h(v.z) };
}

float QuadDropTime(float vy, float k, float dropM) {
    dropM = std::max(0.0f, dropM);
    if (k <= 0.0f) {
        return (vy + std::sqrt(vy * vy + 2.0f * kGravity * dropM)) / kGravity;
    }
    const float vt = QuadTerminal(k);
    if (vy > 0.0f) {
        // Up to the apex, then a fall from rest.
        const float fall = QuadApexHeight(vy, k) + dropM;
        return QuadApexTime(vy, k) + vt / kGravity * std::acosh(std::exp(std::min(k * fall, 60.0f)));
    }
    const float phi0 = std::atanh(std::min(-vy / vt, 0.999f));
    return vt / kGravity * (std::acosh(std::cosh(phi0) * std::exp(std::min(k * dropM, 60.0f))) - phi0);
}

bool FindJetMeeting(const Vec3& va, const Vec3& b, const Vec3& vb, float k, float sprayHalf, JetMeeting& out) {
    if (va.y <= 0.0f || vb.y <= 0.0f) {
        return false;
    }
    const float ta = QuadFlightTime(va.y, k);
    const float tb = QuadFlightTime(vb.y, k);
    // Jets that can't reach each other sideways never meet.
    const float reachA = std::hypot(QuadDistanceAt(va.x, k, ta), QuadDistanceAt(va.z, k, ta));
    const float reachB = std::hypot(QuadDistanceAt(vb.x, k, tb), QuadDistanceAt(vb.z, k, tb));
    if (std::hypot(b.x, b.z) > reachA + reachB + 0.5f) {
        return false;
    }
    auto pa = [&](float s) { return QuadPositionAt(va, k, s); };
    auto pb = [&](float s) {
        const Vec3 p = QuadPositionAt(vb, k, s);
        return Vec3{ b.x + p.x, b.y + p.y, b.z + p.z };
    };
    auto dist2 = [](const Vec3& p, const Vec3& q) {
        const float dx = p.x - q.x, dy = p.y - q.y, dz = p.z - q.z;
        return dx * dx + dy * dy + dz * dz;
    };
    // The closest the two paths come: a coarse grid over both ages, then
    // two finer passes around the best cell.
    constexpr int kN = 32;
    float bestA = 0.0f, bestB = 0.0f, best = std::numeric_limits<float>::max();
    float stepA = ta / kN, stepB = tb / kN;
    float loA = 0.0f, loB = 0.0f;
    for (int pass = 0; pass < 3; ++pass) {
        Vec3 qa[kN + 1], qb[kN + 1];
        for (int n = 0; n <= kN; ++n) {
            qa[n] = pa(std::clamp(loA + stepA * n, 0.0f, ta));
            qb[n] = pb(std::clamp(loB + stepB * n, 0.0f, tb));
        }
        for (int i = 0; i <= kN; ++i) {
            for (int j = 0; j <= kN; ++j) {
                const float d = dist2(qa[i], qb[j]);
                if (d < best) {
                    best = d;
                    bestA = std::clamp(loA + stepA * i, 0.0f, ta);
                    bestB = std::clamp(loB + stepB * j, 0.0f, tb);
                }
            }
        }
        loA = bestA - stepA;
        loB = bestB - stepB;
        stepA *= 2.0f / kN;
        stepB *= 2.0f / kN;
    }
    // Not at the nozzles, and above them.
    if (bestA < 0.05f || bestB < 0.05f) {
        return false;
    }
    const Vec3 at = pa(bestA);
    if (at.y <= 0.0f) {
        return false;
    }
    // Each jet is as wide as its spray has spread by then, at least a few
    // centimetres either side.
    auto halfWidth = [&](const Vec3& p) { return std::max(0.06f, std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z) * std::tan(sprayHalf)); };
    const Vec3 atB = QuadPositionAt(vb, k, bestB);
    const float reach = halfWidth(at) + halfWidth(atB);
    if (best > reach * reach) {
        return false;
    }
    const Vec3 wa = QuadVelocity3At(va, k, bestA);
    const Vec3 wb = QuadVelocity3At(vb, k, bestB);
    const float closing = std::sqrt(dist2(wa, wb));
    if (closing < kMinMeetSpeed) {
        return false;
    }
    out = { bestA, bestB, at, closing };
    return true;
}

bool SettleMeeting(const Vec3& vel, const std::vector<MeetCandidate>& candidates, float k,
                   const std::function<bool(int, float, Vec3&)>& otherLaunch, MergedMeet& out) {
    if (candidates.empty()) {
        return false;
    }
    const auto& c0 = candidates.front();
    const float tA = c0.meeting.aS;
    const Vec3 own = QuadVelocity3At(vel, k, tA);
    Vec3 sum = own;
    Vec3 axis{ 0.0f, 0.0f, 0.0f };
    int count = 1;
    float closing = 0.0f;
    for (const auto& c : candidates) {
        if (c.meeting.aS > tA + 0.15f) {
            break;
        }
        // The other jet's water there left it this long after ours.
        Vec3 vj;
        if (!otherLaunch(c.other, c.meeting.aS - c.meeting.bS, vj)) {
            continue;
        }
        const float dx = vj.x - c.otherVel.x, dy = vj.y - c.otherVel.y, dz = vj.z - c.otherVel.z;
        const float speed = std::sqrt(c.otherVel.x * c.otherVel.x + c.otherVel.y * c.otherVel.y + c.otherVel.z * c.otherVel.z);
        if (std::sqrt(dx * dx + dy * dy + dz * dz) > 0.1f * speed + 0.2f) {
            continue;
        }
        const Vec3 w = QuadVelocity3At(vj, k, c.meeting.bS);
        sum = { sum.x + w.x, sum.y + w.y, sum.z + w.z };
        if (count == 1) {
            axis = { own.x - w.x, own.y - w.y, own.z - w.z };
        }
        ++count;
        closing = std::max(closing, c.meeting.closing);
    }
    if (count < 2) {
        return false;
    }
    const float inv = 1.0f / (float)count;
    const float l = std::sqrt(axis.x * axis.x + axis.y * axis.y + axis.z * axis.z);
    out.tS = tA;
    out.at = c0.meeting.at;
    out.vel = { sum.x * inv, sum.y * inv, sum.z * inv };
    out.closing = closing;
    out.axis = l > 1e-4f ? Vec3{ axis.x / l, axis.y / l, axis.z / l } : Vec3{ 1.0f, 0.0f, 0.0f };
    return true;
}

float SlewAxis(float current, float target, double dtMs, float riseMs, float fallMs, float jump) {
    if (target > current) {
        if (jump > current) {
            current = std::min(target, jump);
        }
        return Slew(current, target, dtMs, riseMs);
    }
    return Slew(current, target, dtMs, fallMs);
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
EmitterAxes SlewAxes(const EmitterSample& s, double dtMs, const EmitterSlew& slew) {
    EmitterAxes out;
    for (int a = 0; a < kEmitterAxes; ++a) {
        out[a] = EmitterPhysics::SlewAxis(s.command[a], s.target[a], dtMs, slew.rise[a], slew.fall[a], slew.jump[a]);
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
                             const EmitterSlew& slew, int64_t keepMs) {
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
    EmitterAxes command = SlewAxes(prev, (double)(ms - prev.ms), slew);
    _samples.push_back({ ms, targets, command, enabled, color });

    // Keep one sample at or before the cutoff so StateAt can answer for it.
    int64_t cutoff = ms - std::max<int64_t>(keepMs, 0);
    while (_samples.size() > 2 && _samples[1].ms <= cutoff) {
        _samples.pop_front();
    }
    return false;
}

bool EmitterHistory::StateAt(double tMs, const EmitterSlew& slew, EmitterAxes& commands, bool& enabled, xlColor& color) const {
    if (_samples.empty() || tMs < (double)_samples.front().ms) {
        return false;
    }
    auto it = std::upper_bound(_samples.begin(), _samples.end(), tMs,
                               [](double t, const EmitterSample& s) { return t < (double)s.ms; });
    const EmitterSample& s = *(it - 1);
    commands = SlewAxes(s, tMs - (double)s.ms, slew);
    enabled = s.enabled;
    color = s.color;
    return true;
}

bool EmitterHistory::Advance(int64_t ms, float target, bool enabled, const xlColor& color, float responseMs, int64_t keepMs) {
    return Advance(ms, { target, 0.5f, 0.5f }, enabled, color, EmitterSlew(EmitterAxes{ responseMs, 0.0f, 0.0f }), keepMs);
}

bool EmitterHistory::StateAt(double tMs, float responseMs, float& command, bool& enabled, xlColor& color) const {
    EmitterAxes c;
    if (!StateAt(tMs, EmitterSlew(EmitterAxes{ responseMs, 0.0f, 0.0f }), c, enabled, color)) {
        return false;
    }
    command = c[kAxisHeight];
    return true;
}

namespace {
constexpr float kLetGoM = 0.3f;     // water still this far above a new parcel's peak can't be held up by it
constexpr double kSameFallS = 0.5;  // water letting go this soon after a release joins that ball
constexpr float kOffSpeed = 0.05f;  // launch speed below this is off
} // namespace

void JetCollisions::Reset() {
    _balls.clear();
    _fed = false;
    _lastT = 0.0;
    _bursts.clear();
}

float JetCollisions::HeightOf(const Parcel& p, double tS) const {
    // A parcel stands for everything launched in its emission slot, so its
    // top is the droplet closest to its own apex.
    constexpr float kSlotS = 0.02f;
    const float age = (float)(tS - p.t0);
    if (age + kSlotS * 0.5f < 0.0f) {
        return 0.0f;
    }
    const float a = std::max(0.0f, std::clamp(EmitterPhysics::QuadApexTime(p.vy, _k), age - kSlotS * 0.5f, age + kSlotS * 0.5f));
    return std::max(0.0f, EmitterPhysics::QuadHeightAt(p.vy, _k, a));
}

float JetCollisions::TopAt(const Ball& b, double tS) const {
    float m = 0.0f;
    for (const auto& p : b.parcels) {
        m = std::max(m, HeightOf(p, tS));
    }
    return m;
}

void JetCollisions::Step(double tS, float vy, float k) {
    using namespace EmitterPhysics;
    _k = k;
    const double dt = _balls.empty() ? 0.0 : tS - _lastT;
    if (vy <= kOffSpeed) {
        if (_fed) {
            _balls[0].released = tS; // shut off: the water in the air flies on alone
            _fed = false;
        }
    } else if (!_fed) {
        Ball b;
        b.parcels.push_back({ tS, vy });
        _balls.insert(_balls.begin(), std::move(b));
        _fed = true;
    } else {
        // When this parcel peaks, is water from the stream still well above
        // it? The pump dropped faster than that water can fall: it lets go.
        Ball& head = _balls[0];
        const double peakAt = tS + QuadApexTime(vy, k);
        const float limit = QuadApexHeight(vy, k) + kLetGoM;
        int last = -1;
        for (int i = 0; i < (int)head.parcels.size(); ++i) {
            if (HeightOf(head.parcels[i], peakAt) > limit) {
                last = i;
            }
        }
        if (last >= 0) {
            std::vector<Parcel> peeled(head.parcels.begin(), head.parcels.begin() + last + 1);
            head.parcels.erase(head.parcels.begin(), head.parcels.begin() + last + 1);
            Ball* same = nullptr;
            for (size_t i = 1; i < _balls.size(); ++i) {
                if (tS - _balls[i].released < kSameFallS) {
                    same = &_balls[i];
                    break;
                }
            }
            if (same) {
                same->parcels.insert(same->parcels.end(), peeled.begin(), peeled.end());
                std::stable_sort(same->parcels.begin(), same->parcels.end(), [](const Parcel& a, const Parcel& b) { return a.t0 < b.t0; });
            } else {
                Ball b;
                b.parcels = std::move(peeled);
                b.released = tS;
                b.y = _balls[0].y;
                b.v = _balls[0].v;
                _balls.push_back(std::move(b));
            }
        }
        _balls[0].parcels.push_back({ tS, vy });
    }

    // Each ball's top is its highest water; parcels back in the pool are gone.
    std::vector<float> before(_balls.size());
    for (size_t i = 0; i < _balls.size(); ++i) {
        Ball& b = _balls[i];
        before[i] = b.y;
        auto& p = b.parcels;
        p.erase(std::remove_if(p.begin(), p.end(), [&](const Parcel& x) { return (float)(tS - x.t0) > QuadFlightTime(x.vy, k); }), p.end());
        const float y = TopAt(b, tS);
        b.v = dt > 0.0 ? (float)((y - b.y) / dt) : 0.0f;
        b.y = y;
    }
    // Balls that crossed this step: the one that was above came down onto
    // the one below.
    std::vector<bool> gone(_balls.size(), false);
    for (size_t u = 0; u < _balls.size(); ++u) {
        for (size_t l = 0; l < _balls.size(); ++l) {
            if (u == l || gone[u] || gone[l] || before[u] <= before[l] || _balls[u].y > _balls[l].y) {
                continue;
            }
            const float closing = _balls[l].v - _balls[u].v;
            if (_balls[u].v < 0.0f && _balls[l].v > 0.0f && closing >= kMinBurstSpeed) {
                _bursts.push_back({ tS, 0.5f * (_balls[u].y + _balls[l].y), closing, _nextId++ });
                gone[u] = true; // the falling water is spent in the burst
            } else {
                // Merge quietly into the fed stream, or into the lower ball.
                const bool keepUp = _fed && u == 0;
                const size_t keep = keepUp ? u : l;
                const size_t lose = keepUp ? l : u;
                auto& kp = _balls[keep].parcels;
                kp.insert(kp.end(), _balls[lose].parcels.begin(), _balls[lose].parcels.end());
                std::stable_sort(kp.begin(), kp.end(), [](const Parcel& a, const Parcel& b) { return a.t0 < b.t0; });
                gone[lose] = true;
            }
        }
    }
    std::vector<Ball> kept;
    kept.reserve(_balls.size());
    for (size_t i = 0; i < _balls.size(); ++i) {
        if (gone[i]) {
            if (i == 0 && _fed) {
                _fed = false;
            }
            continue;
        }
        if (_balls[i].parcels.empty() && !(i == 0 && _fed)) {
            continue;
        }
        kept.push_back(std::move(_balls[i]));
    }
    _balls = std::move(kept);
    _lastT = tS;
}

std::vector<JetCollisions::Burst> JetCollisions::TakeBursts() {
    std::vector<Burst> out;
    out.swap(_bursts);
    return out;
}

int JetCollisions::BallCount() const {
    return (int)_balls.size();
}
