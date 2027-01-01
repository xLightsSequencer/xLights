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

// The math behind MovingHeadImport: what a DMX effect sends over its length,
// and which pan and tilt of another head point the same way.

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "MovingHeadImport.h"

#include "../utils/Color.h"

class Effect;
class EffectLayer;
class ValueCurve;

namespace MovingHeadImport {

// Value curves hold their points on this grid, so nothing finer gets through.
constexpr int SAMPLES = 201;

// One channel over the length of an effect, 0..255.
struct Signal {
    std::vector<double> values{ 0.0 }; // one value, or SAMPLES of them
    // Set when the values are this curve as the effect has it, so its type can be kept.
    std::shared_ptr<ValueCurve> curve;
    bool inverted = false;

    [[nodiscard]] bool IsFixed() const { return values.size() == 1; }
    [[nodiscard]] double At(size_t sample) const { return IsFixed() ? values[0] : values[sample]; }
};

// The layers of one row of the source sequence, top first.
using LayerStack = std::vector<EffectLayer*>;

// What the renderer sends on a channel for the DMX effect at stack[layer]: its
// slider or curve, times the color panel's brightness, with fades and additive
// layers mixed with what is underneath. nullopt when a curve follows the music
// or a timing track, which can't be read outside its own sequence.
std::optional<Signal> ReadSignal(const LayerStack& stack, size_t layer, Effect* effect, int channel, int frameMS);
// The same for a part of an effect. On rows of one channel each, On, Off,
// Color Wash and Adjust are read as well; nullopt for others.
std::optional<Signal> ReadSpan(const ChannelStack& stack, size_t layer, Effect* effect, int startMS, int endMS, int frameMS);
// How far through its run a repeating effect is, at x (0..1) of its length.
double RunPosition(double x, int frames, double cycles);
// Something other than the plain values decides what is sent (brightness, a fade, an additive layer).
bool IsMixed(Effect* effect, int frameMS);

// One way to aim a head like another: degrees = scale * DMX + offset. Turning
// half way round and tilting over the top gives the same beam, as do full
// turns, so there are several.
struct Aim {
    int solution = 1;
    double panScale = 0.0;
    double panOffset = 0.0;
    double tiltScale = 0.0;
    double tiltOffset = 0.0;
};

struct Move {
    Signal pan;
    Signal tilt;
};

// `source` aimed like `head`: a source tilt of half DMX is straight up.
std::vector<Aim> FindAims(const Head& source, const Head& head);
// The head can follow the whole move without swinging a full turn part way.
bool Fits(const Move& move, const Aim& aim, const Head& head);
// The most degrees the move goes past what the head can do.
double Overshoot(const Move& move, const Aim& aim, const Head& head);

// "Pan: 12.0" or "Pan VC: ..." for one axis. clamp holds the head at its limit.
std::string AxisCommand(const char* name, const Signal& signal, double scale, double offset, const Axis& axis, bool clamp);

// Where that command starts, in degrees.
double StartDegrees(const Signal& signal, double scale, double offset, const Axis& axis, bool clamp);

// A value 0..1 over the effect as "x,y,x,y..." points.
std::string PointList(const std::vector<double>& values);

struct Direction {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};
Direction BeamDirection(double panDegrees, double tiltDegrees);

constexpr double FRONT = -90.0;   // pan angle of a beam towards the audience
constexpr double FRONT_UP = 45.0; // how far up a head looks when it has nothing left to do

struct Position {
    double pan = 0.0;
    double tilt = 0.0;
};
// The Moving Head effect position that aims a head at an angle and that far
// up, by the way it needs to turn least for.
Position Facing(const Head& head, double angle, double up);

// What a node of a single color String Type sends for a color.
double NodeLevel(const xlColor& color, const std::string& stringType);

}
