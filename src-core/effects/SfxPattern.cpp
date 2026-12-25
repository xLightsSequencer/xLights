/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "SfxPattern.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <iterator>
#include <limits>

namespace sfx {

namespace {

constexpr double kPi = 3.14159265358979323846;

// The share of a Bloom's cycle over which it opens; it holds for the rest.
constexpr double kBloomOpens = 0.7;
// How much of the way a Bloom's edge is soft.
constexpr double kBloomSoft = 0.35;
// The share of a Finale spent rising.
constexpr double kFinaleRise = 0.4;
// Heads this share of the layout's radius apart count as level.
constexpr double kLevelShare = 0.05;
// Dance moves per cycle.
constexpr double kDanceMoves = 4.0;

double Frac(double v) {
    return v - std::floor(v);
}

double SmoothStep(double x) {
    x = std::clamp(x, 0.0, 1.0);
    return x * x * (3.0 - 2.0 * x);
}

int Mod(int a, int n) {
    const int r = a % n;
    return r < 0 ? r + n : r;
}

// The position's place in the pattern's order, 0..ranks-1. From the centre
// or the edges, positions the same distance out share a rank.
// Heads that take turns one step at a time (see RankOfStep).
bool Turns(const Params& p) {
    return p.pattern == Pattern::Chase || p.pattern == Pattern::Shot || p.pattern == Pattern::Leapfrog ||
           (p.pattern == Pattern::Shape && p.shapeInTurn);
}

int Rank(const Params& p, int pos, int count, int& ranks) {
    switch (p.direction) {
    case Direction::FromCenter:
    case Direction::FromEdges: {
        ranks = (count + 1) / 2;
        const int out = std::abs(2 * pos - (count - 1)) / 2;
        return p.direction == Direction::FromCenter ? out : ranks - 1 - out;
    }
    case Direction::Reverse:
        ranks = count;
        return Mod(p.startAt - pos, count);
    case Direction::Bounce:
        ranks = count;
        // Heads taking turns go out and back over the heads as they are:
        // Start At is where the bounce begins (see RankOfStep), not a turn
        // of the order, which would wrap at the ends.
        if (Turns(p)) {
            return pos;
        }
        return Mod(pos - p.startAt, count);
    default:
        ranks = count;
        return Mod(pos - p.startAt, count);
    }
}

// A chase or in-turn shot visits one rank per step. A bounce goes there and
// back without firing the end ranks twice.
int StepsPerLap(const Params& p, int ranks) {
    return p.direction == Direction::Bounce ? std::max(1, 2 * ranks - 2) : ranks;
}

int RankOfStep(const Params& p, int64_t step, int ranks) {
    const int steps = StepsPerLap(p, ranks);
    const int first = Turns(p) && p.direction == Direction::Bounce ? Mod(p.startAt, ranks) : 0;
    const int j = (int)((step + first) % steps);
    return j < ranks ? j : 2 * ranks - 2 - j;
}

// Has `rank` had a turn by step `upTo`?
bool HadTurn(const Params& p, int64_t upTo, int rank, int ranks) {
    const int64_t steps = std::min<int64_t>(upTo, StepsPerLap(p, ranks) - 1);
    for (int64_t j = 0; j <= steps; ++j) {
        if (RankOfStep(p, j, ranks) == rank) {
            return true;
        }
    }
    return false;
}

double Span(const Params& p) {
    return (double)(p.maxLevel - p.minLevel);
}

// The shape curve at x (0..1).
double Curve(const Params& p, double x) {
    if (p.shape.empty()) {
        return 0.0;
    }
    const double at = std::clamp(x, 0.0, 1.0) * (double)(p.shape.size() - 1);
    const size_t i = std::min((size_t)at, p.shape.size() - 1);
    const size_t j = std::min(i + 1, p.shape.size() - 1);
    return p.shape[i] + (p.shape[j] - p.shape[i]) * (at - (double)i);
}

bool DrawnTurn(const Params& p) {
    return p.pattern == Pattern::Shape && !p.shape.empty();
}

// One position's turn: the drawn curve, or up and back down.
double TurnShape(const Params& p, double x) {
    if (x < 0.0 || x >= 1.0) {
        return 0.0;
    }
    if (DrawnTurn(p)) {
        return Curve(p, x);
    }
    const double s = std::sin(kPi * x);
    return s * s;
}

// The turns of `rank` running at tMs: the highest level among them, and the
// latest one's progress. A position between turns holds its last turn's end
// when asked to.
double ChaseLevel(const Params& p, int rank, int ranks, double tMs, Turn* turn = nullptr) {
    const double stretch = 1.0 / (1.0 - std::clamp((double)p.overlap, 0.0, 0.95));
    double best = 0.0;
    Turn at;
    auto run = [&](double x) {
        if (x >= 0.0 && x < 1.0) {
            best = std::max(best, TurnShape(p, x));
            if (!at.in || x < at.progress) {
                at.progress = (float)x;
            }
            at.in = true;
        }
    };
    auto done = [&]() {
        if (turn != nullptr) {
            *turn = at;
        }
        if (!at.in && at.had && p.holdLevel && DrawnTurn(p)) {
            return Curve(p, 1.0);
        }
        return best;
    };
    if (p.marks.empty() && p.marksWanted) {
        return done();
    }
    if (!p.marks.empty()) {
        // The last mark at or before t, then back over the turns still running.
        auto it = std::upper_bound(p.marks.begin(), p.marks.end(), (int)std::floor(tMs));
        int64_t g = (int64_t)(it - p.marks.begin()) - 1;
        at.had = HadTurn(p, g, rank, ranks);
        for (int back = 0; g >= 0 && back < 24; --g, ++back) {
            const double start = p.marks[g];
            const double slot = g + 1 < (int64_t)p.marks.size() ? p.marks[g + 1] - start
                                : g > 0                       ? start - p.marks[g - 1]
                                                              : p.durationMs - start;
            if (slot <= 0.0) {
                continue;
            }
            if (RankOfStep(p, g, ranks) == rank) {
                run((tMs - start) / (slot * stretch));
            }
        }
        return done();
    }
    if (p.cycles <= 0.0f) {
        return rank == 0 ? 1.0 : 0.0;
    }
    const double slot = p.durationMs / ((double)p.cycles * StepsPerLap(p, ranks));
    const double turnMs = slot * stretch;
    const int64_t last = (int64_t)std::floor(tMs / slot);
    const int64_t first = std::max<int64_t>(0, (int64_t)std::floor((tMs - turnMs) / slot));
    at.had = HadTurn(p, last, rank, ranks);
    for (int64_t g = first; g <= last; ++g) {
        if (RankOfStep(p, g, ranks) == rank) {
            run((tMs - g * slot) / turnMs);
        }
    }
    return done();
}

bool InShot(const Params& p, int64_t shot, int rank, int ranks) {
    switch (p.shotOrder) {
    case ShotOrder::Alternate: {
        // A bounce ranks the heads as they are; Start At still picks which
        // half goes first.
        const int from = Turns(p) && p.direction == Direction::Bounce ? p.startAt : 0;
        return Mod((int)((rank - from + shot) % 2), 2) == 0;
    }
    case ShotOrder::InTurn:
        return RankOfStep(p, shot, ranks) == rank;
    case ShotOrder::Random:
        return std::min(ranks - 1, (int)(Hash01(p.seed, (uint32_t)shot, 17) * ranks)) == rank;
    default:
        return true;
    }
}

double ShotLevel(const Params& p, int rank, int ranks, double tMs) {
    const double len = std::max(1, p.shotMs);
    if (p.marks.empty() && p.marksWanted) {
        return 0.0;
    }
    if (!p.marks.empty()) {
        auto lenOf = [&](int64_t g) {
            return g < (int64_t)p.markLens.size() && p.markLens[(size_t)g] > 0 ? (double)p.markLens[(size_t)g] : len;
        };
        double longest = std::max(len, (double)p.longestMarkLen);
        if (p.longestMarkLen <= 0) {
            for (const int l : p.markLens) {
                longest = std::max(longest, (double)l);
            }
        }
        auto it = std::upper_bound(p.marks.begin(), p.marks.end(), (int)std::floor(tMs));
        for (int64_t g = (int64_t)(it - p.marks.begin()) - 1; g >= 0 && p.marks[g] + longest > tMs; --g) {
            if (p.marks[g] + lenOf(g) > tMs && InShot(p, g, rank, ranks)) {
                return 1.0;
            }
        }
        return 0.0;
    }
    const int shots = std::max(1, (int)std::lround(p.cycles));
    const double gap = (double)p.durationMs / shots;
    for (int64_t g = std::min<int64_t>(shots - 1, (int64_t)std::floor(tMs / gap)); g >= 0 && g * gap + len > tMs; --g) {
        if (InShot(p, g, rank, ranks)) {
            return 1.0;
        }
    }
    return 0.0;
}

// Leaps set off on the marks, or `cycles` of them spread over the effect.
// In a leap each rank fires a burst a step after the one before, so several
// leaps can be on their way at once.
double LeapLevel(const Params& p, int rank, int ranks, double tMs) {
    const double len = std::max(1, p.shotMs);
    const double step = p.stepMs > 0 ? p.stepMs : len;
    const int steps = StepsPerLap(p, ranks);
    const double whole = (steps - 1) * step + len;
    auto in = [&](double launch) {
        for (int j = 0; j < steps; ++j) {
            const double at = launch + j * step;
            if (tMs >= at && tMs < at + len && RankOfStep(p, j, ranks) == rank) {
                return true;
            }
        }
        return false;
    };
    if (p.marks.empty() && p.marksWanted) {
        return 0.0;
    }
    if (!p.marks.empty()) {
        auto it = std::upper_bound(p.marks.begin(), p.marks.end(), (int)std::floor(tMs));
        for (int64_t g = (int64_t)(it - p.marks.begin()) - 1; g >= 0 && p.marks[g] + whole > tMs; --g) {
            if (in(p.marks[g])) {
                return 1.0;
            }
        }
        return 0.0;
    }
    const int leaps = std::max(1, (int)std::lround(p.cycles));
    const double gap = (double)p.durationMs / leaps;
    for (int64_t g = std::min<int64_t>(leaps - 1, (int64_t)std::floor(tMs / gap)); g >= 0 && g * gap + whole > tMs; --g) {
        if (in(g * gap)) {
            return 1.0;
        }
    }
    return 0.0;
}

} // namespace

float Hash01(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA6Bu ^ (c + 0x165667B1u) * 0xC2B2AE35u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return (float)(h >> 8) / 16777216.0f;
}

Pattern PatternFromName(const std::string& s) {
    static const char* const names[] = { "Steady", "Wave", "Chase", "Shot", "Bloom", "Dance", "Finale", "Shape", "Leapfrog", "Cross" };
    for (int i = 0; i < 10; ++i) {
        if (s == names[i]) {
            return (Pattern)i;
        }
    }
    return Pattern::Steady;
}

Direction DirectionFromName(const std::string& s) {
    static const char* const names[] = { "Forward", "Reverse", "Bounce", "From Center", "From Edges" };
    for (int i = 0; i < 5; ++i) {
        if (s == names[i]) {
            return (Direction)i;
        }
    }
    return Direction::Forward;
}

Aim AimFromName(const std::string& s) {
    static const char* const names[] = { "Fixed", "Sweep", "Fan", "Scissor", "Circle" };
    for (int i = 0; i < 5; ++i) {
        if (s == names[i]) {
            return (Aim)i;
        }
    }
    return Aim::Fixed;
}

AimAtResult AimAt(const AimParams& a, int pos, int count, double tMs, bool hasPan, bool hasTilt) {
    AimAtResult out;
    if (a.aim == Aim::Fixed && a.crossLean > 0.0f && (hasPan || hasTilt)) {
        // Along a row every head then leans at one of its neighbours,
        // whichever way the model counts its tilt.
        (hasTilt ? out.tilt : out.pan) = 0.5f + (pos % 2 == 0 ? 0.5f : -0.5f) * std::min(a.crossLean, 1.0f);
        return out;
    }
    if (a.aim == Aim::Fixed || (!hasPan && !hasTilt) || a.durationMs <= 0 || tMs < 0) {
        return out;
    }
    const double turns = (double)a.cycles * tMs / (double)a.durationMs;
    const float phase = (float)((turns - std::floor(turns)) * 2.0 * 3.14159265358979323846);
    const float half = 0.5f * std::clamp(a.range, 0.0f, 1.0f);
    float swing = 0.0f;
    switch (a.aim) {
    case Aim::Sweep:
        swing = std::sin(phase);
        break;
    case Aim::Fan:
        swing = (count > 1 ? 2.0f * (float)pos / (float)(count - 1) - 1.0f : 0.0f) * 0.5f * (1.0f - std::cos(phase));
        break;
    case Aim::Scissor:
        swing = (pos % 2 == 0 ? 1.0f : -1.0f) * std::sin(phase);
        break;
    case Aim::Circle: {
        // Out and back across the pan range, the tilt held out.
        const float frac = (float)(turns - std::floor(turns));
        const float tri = frac < 0.5f ? 4.0f * frac - 1.0f : 3.0f - 4.0f * frac;
        if (hasPan) {
            out.pan = 0.5f + half * tri;
        }
        if (hasTilt) {
            out.tilt = 0.5f + half * (hasPan ? 1.0f : std::sin(phase));
        }
        return out;
    }
    default:
        break;
    }
    (hasTilt ? out.tilt : out.pan) = 0.5f + half * swing;
    return out;
}

std::vector<float> SmoothLevels(const std::vector<float>& raw, int frameMs, float gain, int riseMs, int fallMs) {
    std::vector<float> out(raw.size());
    const float step = (float)std::max(1, frameMs);
    const float up = riseMs > 0 ? 1.0f - std::exp(-step / (float)riseMs) : 1.0f;
    const float down = fallMs > 0 ? 1.0f - std::exp(-step / (float)fallMs) : 1.0f;
    float y = 0.0f;
    for (size_t i = 0; i < raw.size(); ++i) {
        const float x = std::clamp(raw[i] * gain, 0.0f, 1.0f);
        y += (x - y) * (x > y ? up : down);
        out[i] = y;
    }
    return out;
}

float Percentile(std::vector<float> v, float q) {
    if (v.empty()) {
        return 0.0f;
    }
    const size_t at = std::min(v.size() - 1, (size_t)(std::clamp(q, 0.0f, 1.0f) * (float)(v.size() - 1) + 0.5f));
    std::nth_element(v.begin(), v.begin() + (std::ptrdiff_t)at, v.end());
    return v[at];
}

std::vector<float> StretchLevels(const std::vector<float>& raw, float floorHi) {
    std::vector<float> out(raw.size(), 0.0f);
    const float lo = Percentile(raw, 0.2f);
    // Half the peak as well, or a few short sounds in a long silence (under
    // 2% of the frames) would leave nothing to measure against.
    const float peak = raw.empty() ? 0.0f : *std::max_element(raw.begin(), raw.end());
    const float hi = std::max({ Percentile(raw, 0.98f), 0.5f * peak, floorHi });
    if (hi - lo < 1e-4f) {
        // Flat: silence stays off, a steady sound stays on.
        std::fill(out.begin(), out.end(), hi > 0.01f ? 1.0f : 0.0f);
        return out;
    }
    for (size_t i = 0; i < raw.size(); ++i) {
        out[i] = std::clamp((raw[i] - lo) / (hi - lo), 0.0f, 1.0f);
    }
    return out;
}

std::vector<float> SpectrumPeaks(const std::vector<float>& vu) {
    std::vector<float> out(vu.size(), 0.0f);
    for (size_t a = 0; a < vu.size();) {
        size_t b = a;
        while (b + 1 < vu.size() && vu[b + 1] == vu[a]) {
            ++b;
        }
        if ((a == 0 || vu[a - 1] < vu[a]) && (b + 1 == vu.size() || vu[b + 1] < vu[a])) {
            std::fill(out.begin() + (std::ptrdiff_t)a, out.begin() + (std::ptrdiff_t)b + 1, vu[a]);
        }
        a = b + 1;
    }
    return out;
}

std::vector<std::vector<float>> NoteRows(const std::vector<std::vector<float>>& raw, bool strongestOnly, float keep) {
    std::vector<std::vector<float>> out(raw.size());
    std::vector<float> all;
    size_t frames = 0;
    for (const auto& row : raw) {
        all.insert(all.end(), row.begin(), row.end());
        frames = std::max(frames, row.size());
    }
    for (auto& row : out) {
        row.assign(frames, 0.0f);
    }
    const float peak = all.empty() ? 0.0f : *std::max_element(all.begin(), all.end());
    const float loud = std::max(Percentile(all, 0.98f), 0.5f * peak);
    if (loud < 1e-4f) {
        return out;
    }
    // Each position against its own loud level: in a full mix the bass is
    // the loudest part all the time, and would be the only note heard. Not
    // below most of the overall loud level, though, or a position holding
    // only another note's spill would count as sounding.
    constexpr float kOwnFloor = 0.6f;
    std::vector<float> hi(raw.size(), loud);
    for (size_t k = 0; k < raw.size(); ++k) {
        hi[k] = std::max(Percentile(raw[k], 0.98f), kOwnFloor * loud);
    }
    // Below this a frame holds no note at all.
    constexpr float kQuiet = 0.15f;
    for (size_t f = 0; f < frames; ++f) {
        float top = 0.0f;
        size_t best = 0;
        for (size_t k = 0; k < raw.size(); ++k) {
            const float v = f < raw[k].size() ? raw[k][f] / hi[k] : 0.0f;
            if (v > top) {
                top = v;
                best = k;
            }
        }
        if (top < kQuiet) {
            continue;
        }
        for (size_t k = 0; k < raw.size(); ++k) {
            const float v = f < raw[k].size() ? raw[k][f] / hi[k] : 0.0f;
            if (strongestOnly ? k == best : v >= keep * top) {
                out[k][f] = std::min(1.0f, v);
            }
        }
    }
    return out;
}

std::vector<float> PitchTrack(const std::vector<int>& note, int low, int high, int frameMs, int easeMs) {
    std::vector<float> out(note.size(), 0.0f);
    const float span = (float)std::max(1, high - low);
    const float step = easeMs > 0 ? std::min(1.0f, (float)std::max(1, frameMs) / (float)easeMs) : 1.0f;
    float at = 0.0f;
    bool any = false;
    for (size_t f = 0; f < note.size(); ++f) {
        if (note[f] >= 0) {
            const float want = std::clamp((float)(note[f] - low) / span, 0.0f, 1.0f);
            at = any ? at + (want - at) * step : want;
            any = true;
        }
        out[f] = at;
    }
    // Before the first note: where it will be.
    const auto first = std::find_if(note.begin(), note.end(), [](int n) { return n >= 0; });
    if (first != note.end()) {
        std::fill(out.begin(), out.begin() + (first - note.begin()), out[(size_t)(first - note.begin())]);
    }
    return out;
}

std::vector<int> FindOnsets(const std::vector<float>& level, int frameMs, float sensitivity) {
    std::vector<int> out;
    // A jump over the average of the last few frames.
    constexpr int kBack = 4;
    const float need = 0.5f - 0.48f * std::clamp(sensitivity, 0.0f, 1.0f);
    // Busy music has a note every few frames; the beats are the peaks among
    // them, and a machine can't follow every note anyway.
    const int apartMs = 400 - (int)(300.0f * std::clamp(sensitivity, 0.0f, 1.0f));
    const int apart = std::max(1, (apartMs + frameMs - 1) / std::max(1, frameMs));
    constexpr int kAhead = 2;
    int last = -apart;
    for (int f = 0; f < (int)level.size(); ++f) {
        float before = 0.0f;
        int n = 0;
        for (int b = std::max(0, f - kBack); b < f; ++b, ++n) {
            before += level[(size_t)b];
        }
        before = n > 0 ? before / (float)n : 0.0f;
        bool rising = f == 0 || level[(size_t)f] > level[(size_t)f - 1];
        for (int a = f + 1; rising && a <= f + kAhead && a < (int)level.size(); ++a) {
            rising = level[(size_t)a] <= level[(size_t)f];
        }
        if (rising && level[(size_t)f] - before > need && f - last >= apart) {
            out.push_back(f * frameMs);
            last = f;
        }
    }
    return out;
}

ShotOrder ShotOrderFromName(const std::string& s) {
    static const char* const names[] = { "All", "Alternate", "In Turn", "Random" };
    for (int i = 0; i < 4; ++i) {
        if (s == names[i]) {
            return (ShotOrder)i;
        }
    }
    return ShotOrder::All;
}

HeadOrder HeadOrderFromName(const std::string& s) {
    static const char* const names[] = { "Group Order", "Left To Right", "Bottom To Top", "Front To Back", "Around", "From Centre" };
    for (int i = 0; i < 6; ++i) {
        if (s == names[i]) {
            return (HeadOrder)i;
        }
    }
    return HeadOrder::Group;
}

std::vector<int> OrderPlaces(const std::vector<std::array<float, 3>>& at, HeadOrder order, bool together) {
    const size_t n = at.size();
    std::vector<int> place(n);
    std::iota(place.begin(), place.end(), 0);
    if (order == HeadOrder::Group || n < 2) {
        return place;
    }
    std::array<float, 3> lo = at[0];
    std::array<float, 3> hi = at[0];
    std::array<double, 3> mid = { 0.0, 0.0, 0.0 };
    for (const auto& a : at) {
        for (int k = 0; k < 3; ++k) {
            lo[k] = std::min(lo[k], a[k]);
            hi[k] = std::max(hi[k], a[k]);
            mid[k] += a[k] / (double)n;
        }
    }
    // Round the ground plane, or the front view when the heads are spread
    // up and down more than front to back.
    const int v = hi[2] - lo[2] > hi[1] - lo[1] ? 2 : 1;
    const double reach = std::max({ hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2] });
    // Models placed by hand never line up exactly.
    const double levelWithin = kLevelShare * reach / 2.0;
    std::vector<double> key(n);
    for (size_t i = 0; i < n; ++i) {
        switch (order) {
        case HeadOrder::LeftToRight:
            key[i] = at[i][0];
            break;
        case HeadOrder::BottomToTop:
            key[i] = at[i][1];
            break;
        case HeadOrder::FrontToBack:
            key[i] = -at[i][2];
            break;
        case HeadOrder::Around: {
            // From the left, over the top (or round by the back; z comes
            // towards the viewer).
            const double up = v == 2 ? -(at[i][2] - mid[2]) : at[i][1] - mid[1];
            const double across = at[i][0] - mid[0];
            // A head in the middle (a ring's centre jet) has no place round
            // it, and goes first.
            if (std::hypot(up, across) <= (together ? levelWithin : 0.01 * reach)) {
                key[i] = -1.0;
                break;
            }
            const double a = std::atan2(up, -across);
            // Heads just short of all the way round are level with the left.
            key[i] = a < (together ? -kLevelShare : -1e-9) ? a + 2.0 * kPi : std::max(0.0, a);
            break;
        }
        default:
            key[i] = std::hypot(at[i][0] - mid[0], at[i][1] - mid[1], at[i][2] - mid[2]);
            break;
        }
    }
    std::vector<int> byKey(n);
    std::iota(byKey.begin(), byKey.end(), 0);
    std::stable_sort(byKey.begin(), byKey.end(), [&](int a, int b) { return key[(size_t)a] < key[(size_t)b]; });
    if (together) {
        // Measured from the first head of each place, so a long run of
        // closely spaced heads does not chain into one.
        const double within = order == HeadOrder::Around ? kLevelShare : levelWithin;
        double from = key[(size_t)byKey[0]];
        int step = 0;
        for (const int i : byKey) {
            if (key[(size_t)i] - from > within) {
                from = key[(size_t)i];
                ++step;
            }
            place[(size_t)i] = step;
        }
        return place;
    }
    for (size_t r = 0; r < n; ++r) {
        place[(size_t)byKey[r]] = (int)r;
    }
    return place;
}

Nozzles NozzlesFromName(const std::string& s) {
    static const char* const names[] = { "All", "Odd", "Even", "Every Nth", "Range" };
    for (int i = 0; i < 5; ++i) {
        if (s == names[i]) {
            return (Nozzles)i;
        }
    }
    return Nozzles::All;
}

float LevelAt(const Params& p, int pos, int count, double tMs) {
    if (count <= 0 || pos < 0 || pos >= count || p.durationMs <= 0 || tMs < 0.0 || tMs >= p.durationMs) {
        return 0.0f;
    }
    int ranks = 1;
    const int rank = Rank(p, pos, count, ranks);
    const double laps = (double)p.cycles * tMs / p.durationMs;
    const double lo = p.minLevel;
    double v = 0.0;
    switch (p.pattern) {
    case Pattern::Steady:
        // Swells between the low and high levels; with the low level at 0 it
        // holds the high one rather than switching off once a cycle.
        v = p.minLevel > 0.0f ? lo + Span(p) * (0.5 + 0.5 * std::cos(2.0 * kPi * laps)) : p.maxLevel;
        break;
    case Pattern::Wave: {
        // A bounce carries the crest one lap out and back each cycle.
        const double moved = p.direction == Direction::Bounce ? 1.0 - std::abs(2.0 * Frac(laps) - 1.0) : laps;
        v = lo + Span(p) * (0.5 + 0.5 * std::cos(2.0 * kPi * (moved - (double)rank / ranks * p.waves)));
        break;
    }
    case Pattern::Chase: {
        const double c = ChaseLevel(p, rank, ranks, tMs);
        v = c > 0.0 ? lo + Span(p) * c : 0.0;
        break;
    }
    case Pattern::Shot:
        v = ShotLevel(p, rank, ranks, tMs) > 0.0 ? p.maxLevel : 0.0;
        break;
    case Pattern::Leapfrog:
        v = LeapLevel(p, rank, ranks, tMs) > 0.0 ? p.maxLevel : 0.0;
        break;
    case Pattern::Cross:
        // Neighbours pulse in opposite turns; with the low level up at the
        // high one they hold.
        v = lo + Span(p) * (0.5 + 0.5 * std::cos(2.0 * kPi * (laps - (pos % 2 == 0 ? 0.0 : 0.5))));
        break;
    case Pattern::Bloom: {
        const double x = std::min(1.0, Frac(p.cycles <= 0.0f ? 0.0 : laps) / kBloomOpens);
        const double out = ranks > 1 ? (double)rank / (ranks - 1) : 0.0;
        v = lo + Span(p) * SmoothStep((x * (1.0 + kBloomSoft) - out) / kBloomSoft);
        break;
    }
    case Pattern::Dance: {
        const double at = std::max(0.0, laps) * kDanceMoves;
        const auto knot = (uint32_t)std::floor(at);
        const double a = Hash01(p.seed, (uint32_t)pos, knot);
        const double b = Hash01(p.seed, (uint32_t)pos, knot + 1);
        const double f = 0.5 - 0.5 * std::cos(kPi * Frac(at));
        v = lo + Span(p) * (a + (b - a) * f);
        break;
    }
    case Pattern::Finale:
        v = lo + Span(p) * SmoothStep(tMs / (p.durationMs * kFinaleRise));
        break;
    case Pattern::Shape:
        if (p.shapeInTurn) {
            Turn turn;
            const double c = ChaseLevel(p, rank, ranks, tMs, &turn);
            // Off outside a turn, unless it holds where the turn ended.
            v = turn.in || (turn.had && p.holdLevel) ? lo + Span(p) * c : 0.0;
        } else {
            v = lo + Span(p) * Curve(p, Frac(laps));
        }
        break;
    }
    return (float)std::clamp(v, 0.0, 1.0);
}

Turn TurnAt(const Params& p, int pos, int count, double tMs) {
    Turn turn;
    if (count <= 0 || pos < 0 || pos >= count || p.durationMs <= 0 || tMs < 0.0 || tMs >= p.durationMs) {
        return turn;
    }
    if (p.pattern == Pattern::Chase || (p.pattern == Pattern::Shape && p.shapeInTurn)) {
        int ranks = 1;
        const int rank = Rank(p, pos, count, ranks);
        ChaseLevel(p, rank, ranks, tMs, &turn);
        return turn;
    }
    turn.in = true;
    turn.had = true;
    turn.progress = (float)(p.pattern == Pattern::Shape ? Frac((double)p.cycles * tMs / p.durationMs) : tMs / p.durationMs);
    return turn;
}

std::vector<int> SelectPositions(int count, Nozzles which, int nth, int first, int last) {
    std::vector<int> r;
    for (int i = 0; i < count; ++i) {
        bool in = true;
        switch (which) {
        case Nozzles::Odd: in = i % 2 == 0; break; // counted from 1
        case Nozzles::Even: in = i % 2 == 1; break;
        case Nozzles::EveryNth: in = i % std::max(1, nth) == 0; break;
        case Nozzles::Range: in = i + 1 >= first && (last <= 0 || i + 1 <= last); break;
        default: break;
        }
        if (in) {
            r.push_back(i);
        }
    }
    return r;
}

std::vector<Run> FitRuns(const std::vector<Run>& asked, const RunLimits& limits, int durationMs, int* skipped, int* cut) {
    std::vector<Run> out;
    int nSkipped = 0;
    int nCut = 0;
    // A run can't be held on longer than it is allowed to last.
    const int64_t minOn = limits.maxOnMs > 0 ? std::min(limits.minOnMs, limits.maxOnMs) : limits.minOnMs;
    const bool duty = limits.dutyWindowMs > 0 && limits.dutyMaxOnMs > 0;
    // The earliest the head may start again.
    int64_t allowed = std::numeric_limits<int>::min();
    auto ran = [&](int64_t s, int64_t e) {
        if (s < durationMs && s < e) {
            out.push_back({ (int)s, (int)std::min<int64_t>(e, durationMs) });
        }
        allowed = std::max(s + limits.minCycleMs, e + limits.minOffMs);
    };
    // How long a run starting at `s` may last inside the duty limit: what
    // the window ending there has left. Runs leaving the window while this
    // one lasts are not counted back in, which only errs towards less.
    auto left = [&](int64_t s) {
        int64_t used = 0;
        for (auto it = out.rbegin(); it != out.rend() && it->endMs > s - limits.dutyWindowMs; ++it) {
            used += it->endMs - std::max<int64_t>(it->startMs, s - limits.dutyWindowMs);
        }
        return (int64_t)limits.dutyMaxOnMs - used;
    };
    for (const Run& run : asked) {
        int64_t s = run.startMs;
        int64_t e = run.endMs;
        if (s < allowed) {
            if (e <= allowed) {
                ++nSkipped;
                continue;
            }
            s = allowed;
        }
        e = std::max(e, s + minOn);
        bool first = true;
        while (s < e && s < durationMs) {
            int64_t len = e - s;
            bool shortened = false;
            if (limits.maxOnMs > 0 && len > limits.maxOnMs) {
                len = limits.maxOnMs;
                shortened = true;
            }
            bool spent = false;
            if (duty) {
                const int64_t room = left(s);
                if (room < std::max<int64_t>(1, minOn)) {
                    nSkipped += first ? 1 : 0;
                    break;
                }
                if (len > room) {
                    len = room;
                    shortened = true;
                    spent = true;
                }
            }
            first = false;
            ran(s, s + len);
            if (!shortened) {
                break;
            }
            ++nCut;
            if (spent) {
                break;
            }
            // With no rest set, rest as long as it ran.
            const int rest = limits.restMs > 0 ? limits.restMs : limits.minOffMs > 0 ? limits.minOffMs : limits.maxOnMs;
            s = std::max(allowed, s + len + rest);
            if (s >= e) {
                break;
            }
            e = std::max(e, s + minOn);
        }
    }
    if (skipped != nullptr) {
        *skipped = nSkipped;
    }
    if (cut != nullptr) {
        *cut = nCut;
    }
    return out;
}

bool InRuns(const std::vector<Run>& runs, int tMs) {
    auto it = std::upper_bound(runs.begin(), runs.end(), tMs, [](int t, const Run& r) { return t < r.startMs; });
    return it != runs.begin() && tMs < std::prev(it)->endMs;
}

bool TakesTurns(const Params& p) {
    return Turns(p);
}

} // namespace sfx
