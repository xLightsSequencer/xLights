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
#include <string>
#include <vector>

#include "../models/SfxHead.h"

// The SFX effect's patterns as pure functions of time: what level (0..1 of a
// head's full output) each position along a group of heads is asked for.
// Nothing here knows about models or channels.
namespace sfx {

enum class Pattern { Steady = 0, Wave, Chase, Shot, Bloom, Dance, Finale, Shape, Leapfrog, Cross };
enum class Direction { Forward = 0, Reverse, Bounce, FromCenter, FromEdges };
enum class ShotOrder { All = 0, Alternate, InTurn, Random };
enum class Nozzles { All = 0, Odd, Even, EveryNth, Range };

// The order the heads take their positions in: the order of the group, or
// by where they are in the layout.
enum class HeadOrder { Group = 0, LeftToRight, BottomToTop, FrontToBack, Around, FromCentre };
[[nodiscard]] HeadOrder HeadOrderFromName(const std::string& s);
// Each head's place in `order`, given where it is (x, y up, z towards the
// viewer). Heads level with each other keep the order they came in. Around
// goes round the middle of the heads, in the ground plane when they are
// spread front to back more than up and down, starting at the left, with a
// head in the middle first;
// FromCentre goes outwards from that middle.
// `together`: heads level with each other, to within a twentieth of the
// layout's radius (of a radian for Around), share a place instead, so places
// run from 0 without gaps but there can be fewer than heads. Group order has
// no positions to go by and ignores it.
[[nodiscard]] std::vector<int> OrderPlaces(const std::vector<std::array<float, 3>>& at, HeadOrder order, bool together = false);

[[nodiscard]] Pattern PatternFromName(const std::string& s);
[[nodiscard]] Direction DirectionFromName(const std::string& s);
[[nodiscard]] ShotOrder ShotOrderFromName(const std::string& s);
[[nodiscard]] Nozzles NozzlesFromName(const std::string& s);
struct Params;
// Do the heads take turns one step at a time (Chase, Shot, Leapfrog, Shape
// in turn)?
[[nodiscard]] bool TakesTurns(const Params& p);

struct Params {
    Pattern pattern = Pattern::Steady;
    Direction direction = Direction::Forward;
    // The low and high levels, 0..1.
    float minLevel = 0.0f;
    float maxLevel = 1.0f;
    // Passes over the effect: laps of a wave or chase, swells of Steady,
    // blooms; for Shot without marks, the number of shots.
    float cycles = 1.0f;
    // Wave: whole waves across the positions at once.
    float waves = 1.0f;
    // Chase: how much each position's turn runs into the next, 0..0.95.
    float overlap = 0.0f;
    // The position a chase, wave or in-turn shot starts from.
    int startAt = 0;
    ShotOrder shotOrder = ShotOrder::All;
    // How long a shot lasts.
    int shotMs = 300;
    // Leapfrog: from one position's burst to the next one's, the time the
    // water is in the air; 0: a burst's length.
    int stepMs = 0;
    // Shot and Chase step on these (ms from the effect's start, ascending)
    // when there are any.
    std::vector<int> marks;
    // The pattern is to fire on marks (a timing track, beats found in the
    // audio): with none it does nothing, in place of running by `cycles`.
    bool marksWanted = false;
    // Shot: how long the shot on each mark lasts, ms; empty or 0: shotMs.
    std::vector<int> markLens;
    // The longest of markLens; 0: work it out from them.
    int longestMarkLen = 0;
    // Shape: the level (0..1 between the low and high levels) over one pass
    // or one turn, evenly spaced samples. Empty: a turn rises and falls.
    std::vector<float> shape;
    // Shape: every position plays the curve as its turn of a chase;
    // otherwise all play it together, once per cycle.
    bool shapeInTurn = true;
    // After its turn a position holds the level the turn ended on.
    bool holdLevel = false;
    uint32_t seed = 0;
    // The effect's length.
    int durationMs = 1000;
};

// The level position `pos` of `count` is asked for `tMs` after the effect
// starts. 0 before the effect starts and from its end.
[[nodiscard]] float LevelAt(const Params& p, int pos, int count, double tMs);

// Where position `pos` is in its turn of a chase or an in-turn shape; for a
// shape played together, in the pass.
struct Turn {
    // In a turn now, and how far through it (0..1).
    bool in = false;
    float progress = 0.0f;
    // Has had (or is in) a turn.
    bool had = false;
};
[[nodiscard]] Turn TurnAt(const Params& p, int pos, int count, double tMs);

// Motion of the heads that can be aimed, on top of the pattern.
enum class Aim { Fixed, Sweep, Fan, Scissor, Circle };
[[nodiscard]] Aim AimFromName(const std::string& s);
struct AimParams {
    Aim aim = Aim::Fixed;
    // Swings over the effect.
    float cycles = 1.0f;
    // How much of the head's pan / tilt range a swing covers, 0..1.
    float range = 0.5f;
    int durationMs = 1000;
    // Cross, with a fixed aim: neighbours lean at each other by this much
    // of the head's range, 0..1, so their arcs cross.
    float crossLean = 0.0f;
};
// 0..1 across the head's pan and tilt ranges; 0.5 is its fixed aim.
struct AimAtResult {
    float pan = 0.5f;
    float tilt = 0.5f;
};
// Sweep: every head swings together. Fan: they spread open from the middle
// and close again. Scissor: neighbours swing opposite ways. Circle: every
// head leans out and its pan turns round and back. A swing is on the tilt,
// or on the pan of a head with no tilt.
[[nodiscard]] AimAtResult AimAt(const AimParams& a, int pos, int count, double tMs, bool hasPan, bool hasTilt);

// A per-frame audio level made fit for hardware: times `gain`, held to 0..1,
// then following it up over about `riseMs` and down over about `fallMs`
// (0: at once), because a pump cannot jump the way a level meter does.
[[nodiscard]] std::vector<float> SmoothLevels(const std::vector<float>& raw, int frameMs, float gain, int riseMs, int fallMs);
// The value a share `q` (0..1) of `v` is at or below; 0 for none.
[[nodiscard]] float Percentile(std::vector<float> v, float q);
// Spreads a per-frame audio level over 0..1: its quiet level (the 20th
// percentile) becomes 0 and its loud level (the 98th, or half the peak or
// `floorHi` if those are higher) becomes 1. Music sits near the top of the raw scale, and heads
// driven by that barely move.
[[nodiscard]] std::vector<float> StretchLevels(const std::vector<float>& raw, float floorHi = 0.0f);
// The notes of a spectrum (one level per MIDI note) that stand above the
// notes on both sides, a run of equal levels counting as one; every other
// note is 0. A tone between two analysis bins spills into the notes around
// it, falling away on both sides, so its spill never stands out like that.
[[nodiscard]] std::vector<float> SpectrumPeaks(const std::vector<float>& vu);
// Notes played across the positions. `raw[k][f]` is the level of position
// k's notes at frame f. A position sounds only while its notes are among the
// strongest of that frame (within `keep` of the strongest, or the strongest
// alone for `strongestOnly`), which keeps a note's spill out of its
// neighbours. Each position is measured against its own loud level, so the
// bass of a full mix does not drown the rest.
[[nodiscard]] std::vector<std::vector<float>> NoteRows(const std::vector<std::vector<float>>& raw, bool strongestOnly, float keep = 0.85f);
// Where the strongest note sits in a range, 0..1, at each frame: `note[f]`
// is the strongest note there or -1 for none, which holds the last. Eased
// over `easeMs` so a jittering analysis does not flicker.
[[nodiscard]] std::vector<float> PitchTrack(const std::vector<int>& note, int low, int high, int frameMs, int easeMs = 150);
// Where a per-frame audio level jumps (beats, transients), ms from the first
// frame, ascending. Only the peak of a jump counts. `sensitivity` 0..1:
// higher finds smaller jumps and lets them come closer together (400 ms apart
// at 0, 100 ms at 1).
[[nodiscard]] std::vector<int> FindOnsets(const std::vector<float>& level, int frameMs, float sensitivity);

// Which of `count` positions take part, in order.
[[nodiscard]] std::vector<int> SelectPositions(int count, Nozzles which, int nth, int first, int last);

// The hardware's limits on the runs of an output or a valve.
using RunLimits = SfxRunLimits;
struct Run {
    int startMs = 0;
    int endMs = 0;
};
// Fits the runs a pattern asks for (ascending, not overlapping) inside
// `limits`: a start too soon after the last start or end is dropped (a held
// level starts late instead), a short run is held on (never past the longest
// it may last), a long one cut and, if the pattern still asks for it, started
// again once the head has rested. A run the duty limit has no room for is
// dropped, and one it has less room for is cut there.
// Nothing runs past `durationMs`. `skipped` (optional) counts the starts
// dropped, `cut` the runs shortened.
[[nodiscard]] std::vector<Run> FitRuns(const std::vector<Run>& asked, const RunLimits& limits, int durationMs,
                                       int* skipped = nullptr, int* cut = nullptr);
// The runs where `on(tMs)` holds, sampled every `stepMs` over the effect.
template <typename F>
[[nodiscard]] std::vector<Run> FindRuns(int durationMs, int stepMs, F&& on) {
    std::vector<Run> runs;
    bool was = false;
    for (int t = 0; t < durationMs; t += stepMs) {
        const bool now = on(t);
        if (now && !was) {
            runs.push_back({ t, durationMs });
        } else if (!now && was) {
            runs.back().endMs = t;
        }
        was = now;
    }
    return runs;
}
// Is `tMs` inside one of `runs` (ascending)?
[[nodiscard]] bool InRuns(const std::vector<Run>& runs, int tMs);

// A repeatable value in [0, 1) from three numbers.
[[nodiscard]] float Hash01(uint32_t a, uint32_t b, uint32_t c);

} // namespace sfx
