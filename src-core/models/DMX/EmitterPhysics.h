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
#include <deque>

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

// Deterministic [0,1) value for a (head, emission, particle) triple, so
// particles are drawn in the same place on every redraw of the same frame.
float Hash01(uint32_t a, int64_t b, uint32_t c);

} // namespace EmitterPhysics

// The axes a head's history tracks, each slewing at its own rate.
// kAxisFan: a snow or bubble machine's fan, 0..1 (1 for machines without one).
// kAxisAux: a second output some machines have (a bubble machine's haze), 0..1.
enum EmitterAxis { kAxisHeight = 0, kAxisPan = 1, kAxisTilt = 2, kAxisFan = 3, kAxisAux = 4, kEmitterAxes = 5 };
using EmitterAxes = std::array<float, kEmitterAxes>;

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
                 const EmitterAxes& responsesMs, int64_t keepMs);

    // The state a particle emitted at tMs was launched with.
    bool StateAt(double tMs, const EmitterAxes& responsesMs, EmitterAxes& commands, bool& enabled, xlColor& color) const;

    // Height-only forms: pan and tilt stay centred.
    bool Advance(int64_t ms, float target, bool enabled, const xlColor& color, float responseMs, int64_t keepMs);
    bool StateAt(double tMs, float responseMs, float& command, bool& enabled, xlColor& color) const;

    [[nodiscard]] const std::deque<EmitterSample>& Samples() const { return _samples; }
    void Clear() { _samples.clear(); }

private:
    void Reset(int64_t ms, const EmitterAxes& targets, bool enabled, const xlColor& color, int64_t keepMs);

    std::deque<EmitterSample> _samples;
};
