#pragma once

/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <array>
#include <cstdint>
#include <functional>
#include <deque>
#include <vector>

#include "Color.h"

// Ballistics and per-head command history used to draw emitter models
// (fountains, cold spark machines, ...) in the preview. Nothing here touches
// graphics so it can be unit tested on its own.
namespace EmitterPhysics {

constexpr float kGravity = 9.81f; // m/s^2

// DMX value (0..maxValue) -> command in [0,1], shaped by gamma.
float CommandFromValue(int value, int maxValue, float gamma);

// Moves current toward target at no more than full-range-per-responseMs.
// responseMs <= 0 means the target is reached instantly.
float Slew(float current, float target, double dtMs, float responseMs);

// Launch speed (m/s) that carries a vertical particle to heightM, no drag.
float LaunchSpeed(float heightM);

// Time (s) a vertical particle launched to heightM spends in the air, no drag.
float FlightTime(float heightM);

// Spray setting (full cone width in degrees, as nozzle specs quote it) ->
// the largest angle (radians) a particle leans away from the axis.
float SprayHalfAngle(float coneDeg);

// Height (m) after ageS seconds of a particle launched upward at vy, no drag.
float HeightAt(float vy, float ageS);

// Light particles (sparks) with linear air drag k (1/s): velocity decays as
// e^(-k t) toward the terminal speed g/k. All closed form, so a particle's
// position depends only on its age. k <= 0 falls back to the drag-free forms.
float DragHeightAt(float vy, float k, float ageS);
float DragDistanceAt(float vh, float k, float ageS);
float DragApexHeight(float vy, float k);
// Vertical launch speed whose apex is heightM.
float DragLaunchSpeed(float heightM, float k);
// Time until a particle launched upward at vy is back at launch height.
float DragFlightTime(float vy, float k);

// Water with quadratic air drag k (1/m): the drag force grows with the square
// of the speed, so a jet tops out at a terminal speed sqrt(g/k) on the way
// down and falls slower than it rose. Vertical motion is closed form; the
// horizontal part uses the same law on its own, which is close enough for a
// preview. k <= 0 falls back to the drag-free forms.
float QuadApexHeight(float vy, float k);
float QuadApexTime(float vy, float k);
// Vertical launch speed whose apex is heightM.
float QuadLaunchSpeed(float heightM, float k);
float QuadHeightAt(float vy, float k, float ageS);
// Vertical speed after ageS (negative once falling).
float QuadVelocityAt(float vy, float k, float ageS);
float QuadDistanceAt(float vh, float k, float ageS);
// Time until a particle launched upward at vy is back at launch height.
float QuadFlightTime(float vy, float k);

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

// Unit launch direction for a tilt (degrees from vertical, signed) and a pan
// (degrees about the vertical axis; pan 0 leans toward +x, 90 toward +z).
Vec3 AimDirection(float tiltDeg, float panDeg);

// Velocity of a particle leaving along `dir` at `speed`, pushed `theta`
// radians off the axis at `phi` radians around it (a spray cone).
Vec3 ConeVelocity(const Vec3& dir, float speed, float theta, float phi);

// Position (m) relative to the launch point after ageS seconds, with linear
// drag k (1/s; 0 for none). Uses the closed forms above per axis.
Vec3 PositionAt(const Vec3& velocity, float k, float ageS);
// The same with quadratic drag k (1/m).
Vec3 QuadPositionAt(const Vec3& velocity, float k, float ageS);

// Velocity after ageS of a particle launched at `velocity`, quadratic drag k.
Vec3 QuadVelocity3At(const Vec3& velocity, float k, float ageS);
// Time for a particle moving up at vy (negative: down) to fall dropM below
// where it is now, quadratic drag k.
float QuadDropTime(float vy, float k, float dropM);

// Where water from two jets meets. Jet A leaves (0,0,0) at velocity va, jet
// B leaves `b` (metres from A, same height) at vb. Returns false when their
// paths never come within the width of the two jets (sprays widen with
// `sprayHalf`, radians), meet below the nozzles, or meet too gently to
// matter (closing speed under kMinMeetSpeed, e.g. side by side jets).
// Otherwise `aS` / `bS` are each water's age there and `at` the point (from
// A's nozzle).
constexpr float kMinMeetSpeed = 1.0f;
struct JetMeeting {
    float aS = 0.0f;
    float bS = 0.0f;
    Vec3 at;
    float closing = 0.0f; // how fast they meet, m/s
};
bool FindJetMeeting(const Vec3& va, const Vec3& b, const Vec3& vb, float k, float sprayHalf, JetMeeting& out);

// A jet whose path water launched at some moment crosses, if it keeps
// launching `otherVel`.
struct MeetCandidate {
    int other = 0;
    JetMeeting meeting;
    Vec3 otherVel;
};
// What water that met other jets does from there.
struct MergedMeet {
    float tS = 0.0f;  // its age at the meeting
    Vec3 at;          // where, from its nozzle
    Vec3 vel;         // the merged water's velocity
    float closing = 0.0f;
    Vec3 axis{ 1.0f, 0.0f, 0.0f }; // unit: the line it met the first jet along
};
// Settles the meeting of water launched at `vel` with the jets it would
// cross (`candidates`, earliest first). `otherLaunch(other, offsetS, v)`
// gives what jet `other` launched offsetS after this water left (false: it
// wasn't firing). Every jet that got there at about the same time with the
// water assumed counts; the merged water has their average velocity (equal
// flows). False when none did.
bool SettleMeeting(const Vec3& vel, const std::vector<MeetCandidate>& candidates, float k,
                   const std::function<bool(int, float, Vec3&)>& otherLaunch, MergedMeet& out);

// Deterministic [0,1) value for a (head, emission, particle) triple, so
// particles are drawn in the same place on every redraw of the same frame.
float Hash01(uint32_t a, int64_t b, uint32_t c);

} // namespace EmitterPhysics

// The axes a head's history tracks, each slewing at its own rate.
// kAxisFan: a snow or bubble machine's fan, 0..1 (1 for machines without one).
// kAxisAux: a second output some machines have (a bubble machine's haze), 0..1.
enum EmitterAxis { kAxisHeight = 0, kAxisPan = 1, kAxisTilt = 2, kAxisFan = 3, kAxisAux = 4, kEmitterAxes = 5 };
using EmitterAxes = std::array<float, kEmitterAxes>;

// How fast each axis follows its target. Rising and falling can differ (a
// pump spins up slowly but water drops the moment it slows), and a rise can
// start with a jump: an axis below `jump` snaps straight up to it (or to the
// target, if lower) before ramping, as a pump's first burst of water does.
struct EmitterSlew {
    EmitterAxes rise{}; // ms for the full range upward; <= 0 is instant
    EmitterAxes fall{}; // ms for the full range downward
    EmitterAxes jump{}; // level reached at once on a rise, 0..1
    EmitterSlew() = default;
    EmitterSlew(const EmitterAxes& responsesMs) : rise(responsesMs), fall(responsesMs) {}
};

namespace EmitterPhysics {
// One axis of EmitterSlew.
float SlewAxis(float current, float target, double dtMs, float riseMs, float fallMs, float jump);
} // namespace EmitterPhysics

// What one head was doing from frame time `ms` until the next frame.
struct EmitterSample {
    int64_t ms = 0;
    EmitterAxes target{};  // commands requested by the channel data for this frame, [0,1]
    EmitterAxes command{}; // commands actually reached at `ms` (after slew)
    bool enabled = true;   // valve open / machine armed
    xlColor color;
};

// Per-preview, per-head history of frames. The preview only sees the current
// frame's channel values, but particles in the air were launched up to a few
// seconds ago, so the state they were launched with has to be remembered.
class EmitterHistory {
public:
    // A frame-time jump larger than this (or any jump backwards) is a seek.
    static constexpr int64_t kSeekThresholdMs = 500;

    // Feed the channel state for the frame at `ms`. `keepMs` is how far back
    // emission state is needed (the longest particle life). A seek, or the
    // first frame, rebuilds the history as if the head had been steady at this
    // state for `keepMs`, so a scrubbed-to frame is drawn fully formed.
    // Returns true if the history was reset.
    bool Advance(int64_t ms, const EmitterAxes& targets, bool enabled, const xlColor& color,
                 const EmitterSlew& slew, int64_t keepMs);

    // The state a particle emitted at tMs was launched with.
    bool StateAt(double tMs, const EmitterSlew& slew, EmitterAxes& commands, bool& enabled, xlColor& color) const;

    // Height-only forms: pan and tilt stay centred.
    bool Advance(int64_t ms, float target, bool enabled, const xlColor& color, float responseMs, int64_t keepMs);
    bool StateAt(double tMs, float responseMs, float& command, bool& enabled, xlColor& color) const;

    [[nodiscard]] const std::deque<EmitterSample>& Samples() const { return _samples; }
    void Clear() { _samples.clear(); }

private:
    void Reset(int64_t ms, const EmitterAxes& targets, bool enabled, const xlColor& color, int64_t keepMs);

    std::deque<EmitterSample> _samples;
};

// Mid-air collisions in one jet. Each emission is a parcel of water launched
// straight up at the jet's vertical speed. The parcels a pump keeps feeding
// form one stream whose top rises as fast as the water gets there. When the
// pump drops faster than gravity can bring the water above down, that water
// lets go and falls on its own (as does everything in the air when the pump
// stops). A falling ball that meets the rising stream (or a lower ball still
// going up) bursts there, harder the faster they close; water that meets any
// other way merges quietly.
class JetCollisions {
public:
    struct Burst {
        double tS = 0.0;
        float heightM = 0.0f;
        float closing = 0.0f; // m/s
        int64_t id = 0;
    };
    // Closing speed below this merges without a burst.
    static constexpr float kMinBurstSpeed = 1.0f;

    void Reset();
    // Water leaving the nozzle at tS at vertical speed vy (<= 0: off). Steps
    // must come in time order; k is the drag (QuadHeightAt).
    void Step(double tS, float vy, float k);
    // Bursts since the last call.
    std::vector<Burst> TakeBursts();
    // Balls of water in the air (the fed stream plus the free ones).
    [[nodiscard]] int BallCount() const;

private:
    struct Parcel {
        double t0;
        float vy;
    };
    struct Ball {
        std::vector<Parcel> parcels;
        double released = -1.0e9;
        float y = 0.0f;
        float v = 0.0f;
    };
    float TopAt(const Ball& b, double tS) const;
    float HeightOf(const Parcel& p, double tS) const;

    std::vector<Ball> _balls; // _balls[0] is the fed stream when _fed
    bool _fed = false;
    double _lastT = 0.0;
    float _k = 0.0f;
    std::vector<Burst> _bursts;
    int64_t _nextId = 1;
};
