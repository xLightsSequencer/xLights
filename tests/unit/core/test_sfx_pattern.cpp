// The SFX effect's patterns: the level each position is asked for over time,
// which positions take part, and fitting on/off runs inside a head's limits.

#include <algorithm>
#include <cmath>
#include <set>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "effects/SfxPattern.h"

using Catch::Approx;
using namespace sfx;

namespace {

Params Make(Pattern pattern, int durationMs = 8000) {
    Params p;
    p.pattern = pattern;
    p.durationMs = durationMs;
    return p;
}

// The position asked for the most at `tMs`.
int Highest(const Params& p, int count, double tMs) {
    int best = 0;
    for (int i = 1; i < count; ++i) {
        if (LevelAt(p, i, count, tMs) > LevelAt(p, best, count, tMs)) {
            best = i;
        }
    }
    return best;
}

int OnCount(const Params& p, int count, double tMs) {
    int n = 0;
    for (int i = 0; i < count; ++i) {
        n += LevelAt(p, i, count, tMs) > 0.0f ? 1 : 0;
    }
    return n;
}

} // namespace

TEST_CASE("SFX levels are 0 outside the effect and stay inside the low and high levels", "[sfx][pattern]") {
    for (Pattern pattern : { Pattern::Steady, Pattern::Wave, Pattern::Chase, Pattern::Shot, Pattern::Bloom, Pattern::Dance, Pattern::Finale }) {
        Params p = Make(pattern);
        p.minLevel = 0.2f;
        p.maxLevel = 0.8f;
        p.cycles = 2.0f;
        CHECK(LevelAt(p, 0, 8, -1.0) == 0.0f);
        CHECK(LevelAt(p, 0, 8, 8000.0) == 0.0f);
        CHECK(LevelAt(p, 8, 8, 100.0) == 0.0f);
        float top = 0.0f;
        for (int t = 0; t < 8000; t += 25) {
            for (int i = 0; i < 8; ++i) {
                const float v = LevelAt(p, i, 8, t);
                // Chase and Shot switch off between turns; the rest never go under the low level.
                if (v > 0.0f || (pattern != Pattern::Chase && pattern != Pattern::Shot)) {
                    CHECK(v >= 0.2f - 1e-4f);
                }
                CHECK(v <= 0.8f + 1e-4f);
                top = std::max(top, v);
            }
        }
        CHECK(top > 0.7f);
    }
}

TEST_CASE("SFX Steady holds the high level, or swells when the low level is above 0", "[sfx][pattern]") {
    Params p = Make(Pattern::Steady);
    p.maxLevel = 0.6f;
    CHECK(LevelAt(p, 3, 8, 0.0) == Approx(0.6f));
    CHECK(LevelAt(p, 3, 8, 4000.0) == Approx(0.6f));
    p.minLevel = 0.2f;
    p.cycles = 1.0f;
    CHECK(LevelAt(p, 3, 8, 0.0) == Approx(0.6f));
    CHECK(LevelAt(p, 3, 8, 4000.0) == Approx(0.2f));
    CHECK(LevelAt(p, 0, 8, 4000.0) == LevelAt(p, 7, 8, 4000.0));
}

TEST_CASE("SFX Wave moves its crest along the positions", "[sfx][pattern]") {
    Params p = Make(Pattern::Wave);
    SECTION("forward: one lap over the effect") {
        CHECK(Highest(p, 8, 0.0) == 0);
        CHECK(Highest(p, 8, 2000.0) == 2);
        CHECK(Highest(p, 8, 6000.0) == 6);
        CHECK(LevelAt(p, 2, 8, 2000.0) == Approx(1.0f));
        CHECK(LevelAt(p, 6, 8, 2000.0) == Approx(0.0f).margin(1e-5));
    }
    SECTION("reverse") {
        p.direction = Direction::Reverse;
        CHECK(Highest(p, 8, 2000.0) == 6);
    }
    SECTION("start at") {
        p.startAt = 3;
        CHECK(Highest(p, 8, 0.0) == 3);
        CHECK(Highest(p, 8, 6000.0) == 1);
    }
    SECTION("bounce: out and back in one cycle") {
        p.direction = Direction::Bounce;
        CHECK(Highest(p, 8, 2000.0) == 4);
        CHECK(Highest(p, 8, 6000.0) == 4);
        CHECK(Highest(p, 8, 7000.0) == 2);
    }
    SECTION("from the centre: both sides match") {
        p.direction = Direction::FromCenter;
        for (int t = 0; t < 8000; t += 500) {
            CHECK(LevelAt(p, 0, 8, t) == LevelAt(p, 7, 8, t));
            CHECK(LevelAt(p, 3, 8, t) == LevelAt(p, 4, 8, t));
        }
        CHECK(LevelAt(p, 3, 8, 0.0) > LevelAt(p, 0, 8, 0.0));
    }
    SECTION("two waves across the positions put two crests up") {
        p.waves = 2.0f;
        CHECK(LevelAt(p, 0, 8, 0.0) == Approx(1.0f));
        CHECK(LevelAt(p, 4, 8, 0.0) == Approx(1.0f));
        CHECK(LevelAt(p, 2, 8, 0.0) == Approx(0.0f).margin(1e-5));
    }
    SECTION("no cycles freezes it at the start") {
        p.cycles = 0.0f;
        CHECK(Highest(p, 8, 5000.0) == 0);
    }
}

TEST_CASE("SFX Chase gives each position its turn", "[sfx][pattern]") {
    Params p = Make(Pattern::Chase);
    SECTION("one at a time, in order") {
        for (int i = 0; i < 8; ++i) {
            const double mid = i * 1000.0 + 500.0;
            CHECK(Highest(p, 8, mid) == i);
            CHECK(OnCount(p, 8, mid) == 1);
            CHECK(LevelAt(p, i, 8, mid) == Approx(1.0f));
        }
    }
    SECTION("reverse, and start at") {
        p.direction = Direction::Reverse;
        p.startAt = 2;
        CHECK(Highest(p, 8, 500.0) == 2);
        CHECK(Highest(p, 8, 1500.0) == 1);
        CHECK(Highest(p, 8, 3500.0) == 7);
    }
    SECTION("overlap runs about 1 / (1 - overlap) at once") {
        p.overlap = 0.75f;
        CHECK(OnCount(p, 8, 5000.0 + 1.0) == 4);
        p.overlap = 0.5f;
        CHECK(OnCount(p, 8, 5000.0 + 1.0) == 2);
    }
    SECTION("bounce doesn't fire the ends twice") {
        p.direction = Direction::Bounce;
        // 14 steps in the lap: 0..7 then 6..1.
        const double slot = 8000.0 / 14.0;
        CHECK(Highest(p, 8, slot * 7.5) == 7);
        CHECK(Highest(p, 8, slot * 8.5) == 6);
        CHECK(Highest(p, 8, slot * 13.5) == 1);
    }
    SECTION("from the centre: pairs fire together") {
        p.direction = Direction::FromCenter;
        CHECK(LevelAt(p, 3, 8, 1000.0) == Approx(1.0f));
        CHECK(LevelAt(p, 4, 8, 1000.0) == Approx(1.0f));
        CHECK(OnCount(p, 8, 1000.0) == 2);
        CHECK(LevelAt(p, 0, 8, 7000.0) == Approx(1.0f));
        CHECK(LevelAt(p, 7, 8, 7000.0) == Approx(1.0f));
    }
    SECTION("steps on timing marks when there are any") {
        p.marks = { 1000, 1500, 4000 };
        CHECK(OnCount(p, 8, 500.0) == 0);
        CHECK(Highest(p, 8, 1250.0) == 0);
        CHECK(Highest(p, 8, 2750.0) == 1);
        CHECK(Highest(p, 8, 5000.0) == 2);
        CHECK(OnCount(p, 8, 2750.0) == 1);
    }
    SECTION("the low level is where a turn starts from") {
        p.minLevel = 0.3f;
        CHECK(LevelAt(p, 0, 8, 10.0) > 0.3f);
        CHECK(LevelAt(p, 0, 8, 10.0) < 0.31f);
        CHECK(LevelAt(p, 1, 8, 10.0) == 0.0f);
    }
}

TEST_CASE("SFX Shot fires short bursts", "[sfx][pattern]") {
    Params p = Make(Pattern::Shot);
    p.cycles = 4.0f;
    p.shotMs = 300;
    SECTION("all together, evenly spaced without marks") {
        for (int k = 0; k < 4; ++k) {
            CHECK(OnCount(p, 6, k * 2000.0 + 10.0) == 6);
            CHECK(OnCount(p, 6, k * 2000.0 + 299.0) == 6);
            CHECK(OnCount(p, 6, k * 2000.0 + 301.0) == 0);
        }
        CHECK(LevelAt(p, 0, 6, 10.0) == Approx(1.0f));
    }
    SECTION("on the marks") {
        p.marks = { 500, 700, 5000 };
        CHECK(OnCount(p, 6, 100.0) == 0);
        CHECK(OnCount(p, 6, 600.0) == 6);
        CHECK(OnCount(p, 6, 900.0) == 6);
        CHECK(OnCount(p, 6, 1100.0) == 0);
        CHECK(OnCount(p, 6, 5100.0) == 6);
    }
    SECTION("alternate: odd then even") {
        p.shotOrder = ShotOrder::Alternate;
        CHECK(LevelAt(p, 0, 6, 10.0) > 0.0f);
        CHECK(LevelAt(p, 1, 6, 10.0) == 0.0f);
        CHECK(LevelAt(p, 0, 6, 2010.0) == 0.0f);
        CHECK(LevelAt(p, 1, 6, 2010.0) > 0.0f);
        CHECK(OnCount(p, 6, 10.0) == 3);
    }
    SECTION("in turn: one per shot") {
        p.shotOrder = ShotOrder::InTurn;
        for (int k = 0; k < 4; ++k) {
            CHECK(OnCount(p, 6, k * 2000.0 + 10.0) == 1);
            CHECK(Highest(p, 6, k * 2000.0 + 10.0) == k);
        }
    }
    SECTION("random: one per shot, the same every time, and not always the same one") {
        p.shotOrder = ShotOrder::Random;
        p.cycles = 16.0f;
        std::vector<int> picks;
        for (int k = 0; k < 16; ++k) {
            const double t = k * 500.0 + 10.0;
            CHECK(OnCount(p, 6, t) == 1);
            picks.push_back(Highest(p, 6, t));
            CHECK(Highest(p, 6, t) == picks.back());
        }
        CHECK(*std::max_element(picks.begin(), picks.end()) != *std::min_element(picks.begin(), picks.end()));
        Params q = p;
        q.seed = 99;
        std::vector<int> other;
        for (int k = 0; k < 16; ++k) {
            other.push_back(Highest(q, 6, k * 500.0 + 10.0));
        }
        CHECK(other != picks);
    }
}

TEST_CASE("SFX Bloom opens from the first rank outward and holds", "[sfx][pattern]") {
    Params p = Make(Pattern::Bloom);
    p.direction = Direction::FromCenter;
    CHECK(LevelAt(p, 3, 8, 0.0) == Approx(0.0f));
    // Part way: the middle is up before the edges.
    CHECK(LevelAt(p, 3, 8, 2000.0) > LevelAt(p, 1, 8, 2000.0));
    CHECK(LevelAt(p, 1, 8, 2000.0) >= LevelAt(p, 0, 8, 2000.0));
    CHECK(LevelAt(p, 3, 8, 2000.0) == LevelAt(p, 4, 8, 2000.0));
    // Open by 70% of the way and held to the end.
    for (int i = 0; i < 8; ++i) {
        CHECK(LevelAt(p, i, 8, 5700.0) == Approx(1.0f));
        CHECK(LevelAt(p, i, 8, 7900.0) == Approx(1.0f));
    }
    p.direction = Direction::FromEdges;
    CHECK(LevelAt(p, 0, 8, 2000.0) > LevelAt(p, 3, 8, 2000.0));
}

TEST_CASE("SFX Dance moves each position on its own, smoothly", "[sfx][pattern]") {
    Params p = Make(Pattern::Dance);
    p.cycles = 2.0f;
    bool differ = false;
    for (int t = 0; t < 7975; t += 25) {
        differ = differ || std::abs(LevelAt(p, 0, 8, t) - LevelAt(p, 1, 8, t)) > 0.2f;
        // No jumps from one frame to the next.
        CHECK(std::abs(LevelAt(p, 0, 8, t + 25.0) - LevelAt(p, 0, 8, t)) < 0.06f);
    }
    CHECK(differ);
    Params q = p;
    q.seed = 5;
    CHECK(LevelAt(q, 0, 8, 1000.0) != LevelAt(p, 0, 8, 1000.0));
    CHECK(LevelAt(p, 0, 8, 1000.0) == LevelAt(p, 0, 8, 1000.0));
}

TEST_CASE("SFX Finale rises, holds, and everything matches", "[sfx][pattern]") {
    Params p = Make(Pattern::Finale);
    CHECK(LevelAt(p, 0, 8, 0.0) == Approx(0.0f));
    CHECK(LevelAt(p, 0, 8, 1600.0) == Approx(0.5f));
    CHECK(LevelAt(p, 0, 8, 3200.0) == Approx(1.0f));
    CHECK(LevelAt(p, 5, 8, 7900.0) == Approx(1.0f));
    CHECK(LevelAt(p, 5, 8, 1000.0) == LevelAt(p, 2, 8, 1000.0));
}

TEST_CASE("SFX positions taking part", "[sfx][pattern]") {
    CHECK(SelectPositions(6, Nozzles::All, 0, 0, 0) == std::vector<int>{ 0, 1, 2, 3, 4, 5 });
    CHECK(SelectPositions(6, Nozzles::Odd, 0, 0, 0) == std::vector<int>{ 0, 2, 4 });
    CHECK(SelectPositions(6, Nozzles::Even, 0, 0, 0) == std::vector<int>{ 1, 3, 5 });
    CHECK(SelectPositions(7, Nozzles::EveryNth, 3, 0, 0) == std::vector<int>{ 0, 3, 6 });
    CHECK(SelectPositions(6, Nozzles::EveryNth, 0, 0, 0).size() == 6);
    CHECK(SelectPositions(8, Nozzles::Range, 0, 3, 5) == std::vector<int>{ 2, 3, 4 });
    CHECK(SelectPositions(8, Nozzles::Range, 0, 7, 0) == std::vector<int>{ 6, 7 });
    CHECK(SelectPositions(0, Nozzles::All, 0, 0, 0).empty());
}

TEST_CASE("SFX runs found by sampling", "[sfx][runs]") {
    auto runs = FindRuns(1000, 50, [](int t) { return (t >= 100 && t < 300) || t >= 900; });
    REQUIRE(runs.size() == 2);
    CHECK(runs[0].startMs == 100);
    CHECK(runs[0].endMs == 300);
    CHECK(runs[1].startMs == 900);
    CHECK(runs[1].endMs == 1000);
    CHECK(InRuns(runs, 100));
    CHECK(InRuns(runs, 299));
    CHECK_FALSE(InRuns(runs, 300));
    CHECK_FALSE(InRuns(runs, 50));
    CHECK(InRuns(runs, 950));
    CHECK_FALSE(InRuns({}, 0));
}

TEST_CASE("SFX runs are fitted inside a head's limits", "[sfx][runs]") {
    int skipped = -1;
    int cut = -1;
    SECTION("no limits: unchanged") {
        const std::vector<Run> asked{ { 0, 100 }, { 150, 200 } };
        auto r = FitRuns(asked, {}, 1000, &skipped, &cut);
        REQUIRE(r.size() == 2);
        CHECK(r[1].startMs == 150);
        CHECK(skipped == 0);
        CHECK(cut == 0);
    }
    SECTION("a start too soon after the last start is dropped") {
        RunLimits lim;
        lim.minCycleMs = 250;
        auto r = FitRuns({ { 0, 50 }, { 100, 150 }, { 200, 240 }, { 300, 350 } }, lim, 1000, &skipped, &cut);
        REQUIRE(r.size() == 2);
        CHECK(r[0].startMs == 0);
        CHECK(r[1].startMs == 300);
        CHECK(skipped == 2);
    }
    SECTION("a long hold asked too soon starts late instead") {
        RunLimits lim;
        lim.minOffMs = 500;
        auto r = FitRuns({ { 0, 100 }, { 200, 2000 } }, lim, 5000, &skipped, &cut);
        REQUIRE(r.size() == 2);
        CHECK(r[1].startMs == 600);
        CHECK(r[1].endMs == 2000);
        CHECK(skipped == 0);
    }
    SECTION("a short run is held on") {
        RunLimits lim;
        lim.minOnMs = 200;
        auto r = FitRuns({ { 100, 125 } }, lim, 1000, &skipped, &cut);
        REQUIRE(r.size() == 1);
        CHECK(r[0].endMs == 300);
    }
    SECTION("a hold longer than the longest run gives way to it") {
        RunLimits lim;
        lim.minOnMs = 1500;
        lim.maxOnMs = 500;
        auto r = FitRuns({ { 0, 100 } }, lim, 5000, &skipped, &cut);
        REQUIRE(r.size() == 1);
        CHECK(r[0].endMs == 500);
        r = FitRuns({ { 0, 5000 } }, lim, 5000, &skipped, &cut);
        REQUIRE(r.size() == 5);
        for (const Run& run : r) {
            CHECK(run.endMs - run.startMs <= 500);
        }
    }
    SECTION("the duty limit holds short runs too") {
        // On for no more than half of any second.
        RunLimits lim;
        lim.dutyWindowMs = 1000;
        lim.dutyMaxOnMs = 500;
        auto r = FitRuns({ { 0, 300 }, { 400, 700 }, { 800, 1100 }, { 1200, 1500 }, { 1600, 1900 } }, lim, 5000, &skipped, &cut);
        REQUIRE(r.size() == 4);
        CHECK(r[1].endMs == 600);
        CHECK(r[2].startMs == 1200);
        CHECK(skipped == 1);
        CHECK(cut == 2);
        int worst = 0;
        for (int from = -1000; from < 2000; from += 10) {
            int on = 0;
            for (const Run& run : r) {
                on += std::max(0, std::min(run.endMs, from + 1000) - std::max(run.startMs, from));
            }
            worst = std::max(worst, on);
        }
        CHECK(worst <= 500);
        // Without it they all run.
        CHECK(FitRuns({ { 0, 300 }, { 400, 700 }, { 800, 1100 } }, {}, 5000).size() == 3);
    }
    SECTION("a long run is cut, rests, and starts again") {
        RunLimits lim;
        lim.maxOnMs = 3000;
        lim.minOffMs = 1000;
        auto r = FitRuns({ { 0, 10000 } }, lim, 10000, &skipped, &cut);
        REQUIRE(r.size() == 3);
        CHECK(r[0].startMs == 0);
        CHECK(r[0].endMs == 3000);
        CHECK(r[1].startMs == 4000);
        CHECK(r[1].endMs == 7000);
        CHECK(r[2].startMs == 8000);
        CHECK(r[2].endMs == 10000);
        CHECK(cut == 2);
    }
    SECTION("with no rest set, a cut run rests as long as it ran") {
        RunLimits lim;
        lim.maxOnMs = 2000;
        auto r = FitRuns({ { 0, 7000 } }, lim, 7000, &skipped, &cut);
        REQUIRE(r.size() == 2);
        CHECK(r[1].startMs == 4000);
        CHECK(r[1].endMs == 6000);
    }
    SECTION("a rest after a cut can be set on its own") {
        RunLimits lim;
        lim.maxOnMs = 1000;
        lim.restMs = 3000;
        auto r = FitRuns({ { 0, 9000 } }, lim, 9000, &skipped, &cut);
        REQUIRE(r.size() == 3);
        CHECK(r[1].startMs == 4000);
        CHECK(r[2].startMs == 8000);
    }
    SECTION("nothing runs past the end") {
        RunLimits lim;
        lim.minOnMs = 500;
        auto r = FitRuns({ { 900, 950 } }, lim, 1000, &skipped, &cut);
        REQUIRE(r.size() == 1);
        CHECK(r[0].endMs == 1000);
    }
    SECTION("no run is ever longer than the most, or closer than the least") {
        RunLimits lim;
        lim.minOnMs = 100;
        lim.maxOnMs = 700;
        lim.minCycleMs = 400;
        lim.minOffMs = 150;
        std::vector<Run> asked;
        int t = 0;
        for (int i = 0; i < 60; ++i) {
            const int len = 20 + (int)(Hash01(1, i, 0) * 1500);
            asked.push_back({ t, t + len });
            t += len + 10 + (int)(Hash01(2, i, 0) * 600);
        }
        auto r = FitRuns(asked, lim, t, &skipped, &cut);
        REQUIRE(r.size() > 10);
        for (size_t i = 0; i < r.size(); ++i) {
            CHECK(r[i].endMs - r[i].startMs <= 700);
            if (r[i].endMs < t) {
                CHECK(r[i].endMs - r[i].startMs >= 100);
            }
            if (i > 0) {
                CHECK(r[i].startMs - r[i - 1].startMs >= 400);
                CHECK(r[i].startMs - r[i - 1].endMs >= 150);
            }
        }
    }
}

TEST_CASE("SFX Shape plays a drawn curve, together or in turn", "[sfx][pattern]") {
    Params p;
    p.pattern = Pattern::Shape;
    p.durationMs = 4000;
    p.cycles = 1.0f;
    // A straight rise from the low level to the high one.
    p.shape = { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f };

    SECTION("together: every position follows the curve over each pass") {
        p.shapeInTurn = false;
        for (int pos = 0; pos < 4; ++pos) {
            CHECK(LevelAt(p, pos, 4, 1000) == Catch::Approx(0.25f).margin(0.001));
            CHECK(LevelAt(p, pos, 4, 3000) == Catch::Approx(0.75f).margin(0.001));
        }
        p.cycles = 2.0f;
        CHECK(LevelAt(p, 0, 4, 1000) == Catch::Approx(0.5f).margin(0.001));
        CHECK(LevelAt(p, 0, 4, 3000) == Catch::Approx(0.5f).margin(0.001));
        p.minLevel = 0.2f;
        p.maxLevel = 0.6f;
        CHECK(LevelAt(p, 0, 4, 1000) == Catch::Approx(0.4f).margin(0.001));
        const Turn t = TurnAt(p, 2, 4, 3000);
        CHECK(t.in);
        CHECK(t.progress == Catch::Approx(0.5f).margin(0.001));
    }
    SECTION("in turn: one position at a time plays it, then stops") {
        // 4 turns of 1 s.
        CHECK(LevelAt(p, 1, 4, 1500) == Catch::Approx(0.5f).margin(0.001));
        CHECK(LevelAt(p, 1, 4, 1900) == Catch::Approx(0.9f).margin(0.001));
        CHECK(LevelAt(p, 1, 4, 500) == 0.0f);
        CHECK(LevelAt(p, 1, 4, 2500) == 0.0f);
        const Turn in = TurnAt(p, 1, 4, 1500);
        CHECK(in.in);
        CHECK(in.had);
        CHECK(in.progress == Catch::Approx(0.5f).margin(0.001));
        const Turn before = TurnAt(p, 1, 4, 500);
        CHECK_FALSE(before.in);
        CHECK_FALSE(before.had);
        const Turn after = TurnAt(p, 1, 4, 2500);
        CHECK_FALSE(after.in);
        CHECK(after.had);
    }
    SECTION("in turn, holding: a position stays where its turn ended") {
        p.holdLevel = true;
        p.shape = { 0.0f, 1.0f, 0.5f };
        CHECK(LevelAt(p, 1, 4, 500) == 0.0f); // not yet had a turn
        CHECK(LevelAt(p, 1, 4, 1500) == Catch::Approx(1.0f).margin(0.001));
        CHECK(LevelAt(p, 1, 4, 2500) == Catch::Approx(0.5f).margin(0.001));
        CHECK(LevelAt(p, 1, 4, 3900) == Catch::Approx(0.5f).margin(0.001));
        // A chase has no drawn end to hold.
        p.pattern = Pattern::Chase;
        CHECK(LevelAt(p, 1, 4, 2500) == 0.0f);
    }
    SECTION("the name round-trips and an empty curve is silent") {
        CHECK(PatternFromName("Shape") == Pattern::Shape);
        p.shape.clear();
        p.shapeInTurn = false;
        CHECK(LevelAt(p, 0, 4, 1000) == 0.0f);
    }
}

TEST_CASE("SFX aim motions swing the heads that can be aimed", "[sfx][aim]") {
    using sfx::Aim;
    sfx::AimParams a;
    a.durationMs = 1000;
    a.cycles = 1.0f;
    a.range = 0.5f;
    auto tilt = [&](int pos, double t) { return sfx::AimAt(a, pos, 5, t, true, true).tilt; };
    auto pan = [&](int pos, double t) { return sfx::AimAt(a, pos, 5, t, true, true).pan; };

    // Fixed, and a head that can't be aimed, stay at the model's aim.
    CHECK(tilt(0, 250) == 0.5f);
    a.aim = Aim::Sweep;
    CHECK(sfx::AimAt(a, 0, 5, 250, false, false).tilt == 0.5f);

    // Sweep: together, half the range each way, back where it started.
    CHECK(tilt(0, 250) == Catch::Approx(0.75f));
    CHECK(tilt(4, 250) == Catch::Approx(0.75f));
    CHECK(tilt(2, 750) == Catch::Approx(0.25f));
    CHECK(tilt(2, 0) == Catch::Approx(0.5f));
    CHECK(pan(2, 250) == 0.5f);
    // A head with no tilt swings its pan.
    CHECK(sfx::AimAt(a, 0, 5, 250, true, false).pan == Catch::Approx(0.75f));
    CHECK(sfx::AimAt(a, 0, 5, 250, true, false).tilt == 0.5f);
    // Twice as fast, and a smaller swing.
    a.cycles = 2.0f;
    a.range = 0.2f;
    CHECK(tilt(0, 125) == Catch::Approx(0.6f));
    a.cycles = 1.0f;
    a.range = 0.5f;

    // Fan: closed at the start and end, open in the middle, the ends opposite
    // ways and the middle head still.
    a.aim = Aim::Fan;
    CHECK(tilt(0, 0) == Catch::Approx(0.5f));
    CHECK(tilt(0, 500) == Catch::Approx(0.25f));
    CHECK(tilt(4, 500) == Catch::Approx(0.75f));
    CHECK(tilt(1, 500) == Catch::Approx(0.375f));
    CHECK(tilt(2, 500) == Catch::Approx(0.5f));

    // Scissor: neighbours opposite.
    a.aim = Aim::Scissor;
    CHECK(tilt(0, 250) == Catch::Approx(0.75f));
    CHECK(tilt(1, 250) == Catch::Approx(0.25f));
    CHECK(tilt(2, 250) == Catch::Approx(0.75f));

    // Circle: leaning out all the time, the pan out and back.
    a.aim = Aim::Circle;
    CHECK(tilt(0, 100) == Catch::Approx(0.75f));
    CHECK(tilt(0, 600) == Catch::Approx(0.75f));
    CHECK(pan(0, 0) == Catch::Approx(0.25f));
    CHECK(pan(0, 250) == Catch::Approx(0.5f));
    CHECK(pan(0, 500) == Catch::Approx(0.75f));
    CHECK(pan(0, 750) == Catch::Approx(0.5f));

    CHECK(sfx::AimFromName("Scissor") == Aim::Scissor);
    CHECK(sfx::AimFromName("nope") == Aim::Fixed);
}

TEST_CASE("SFX Cross pulses neighbours in opposite turns and leans them at each other", "[sfx][pattern][cross]") {
    sfx::Params p;
    p.pattern = sfx::Pattern::Cross;
    p.durationMs = 1000;
    p.cycles = 2.0f;
    p.minLevel = 0.2f;
    p.maxLevel = 1.0f;
    // Even positions start at the top, odd ones at the low level; half a
    // pulse later they have swapped.
    CHECK(sfx::LevelAt(p, 0, 4, 0.0) == Catch::Approx(1.0f));
    CHECK(sfx::LevelAt(p, 2, 4, 0.0) == Catch::Approx(1.0f));
    CHECK(sfx::LevelAt(p, 1, 4, 0.0) == Catch::Approx(0.2f));
    CHECK(sfx::LevelAt(p, 3, 4, 0.0) == Catch::Approx(0.2f));
    CHECK(sfx::LevelAt(p, 0, 4, 250.0) == Catch::Approx(0.2f));
    CHECK(sfx::LevelAt(p, 1, 4, 250.0) == Catch::Approx(1.0f));
    CHECK(sfx::LevelAt(p, 0, 4, 500.0) == Catch::Approx(1.0f));
    // Meeting half way.
    CHECK(sfx::LevelAt(p, 0, 4, 125.0) == Catch::Approx(0.6f));
    CHECK(sfx::LevelAt(p, 1, 4, 125.0) == Catch::Approx(0.6f));
    // The low level up at the high one: every head holds.
    p.minLevel = 1.0f;
    CHECK(sfx::LevelAt(p, 0, 4, 300.0) == Catch::Approx(1.0f));
    CHECK(sfx::LevelAt(p, 1, 4, 300.0) == Catch::Approx(1.0f));
    CHECK(sfx::PatternFromName("Cross") == sfx::Pattern::Cross);

    // The lean: neighbours opposite, on the tilt, or the pan with no tilt.
    sfx::AimParams a;
    a.crossLean = 0.5f;
    CHECK(sfx::AimAt(a, 0, 4, 100.0, true, true).tilt == Catch::Approx(0.75f));
    CHECK(sfx::AimAt(a, 1, 4, 100.0, true, true).tilt == Catch::Approx(0.25f));
    CHECK(sfx::AimAt(a, 2, 4, 900.0, true, true).tilt == Catch::Approx(0.75f));
    CHECK(sfx::AimAt(a, 0, 4, 100.0, true, true).pan == Catch::Approx(0.5f));
    CHECK(sfx::AimAt(a, 1, 4, 100.0, true, false).pan == Catch::Approx(0.25f));
    CHECK(sfx::AimAt(a, 1, 4, 100.0, false, false).tilt == Catch::Approx(0.5f));
    CHECK(sfx::AimAt(a, 1, 4, 100.0, false, false).pan == Catch::Approx(0.5f));
    // A moving aim replaces it.
    a.aim = sfx::Aim::Sweep;
    a.range = 1.0f;
    CHECK(sfx::AimAt(a, 0, 4, 250.0, true, true).tilt == Catch::Approx(1.0f));
    CHECK(sfx::AimAt(a, 1, 4, 250.0, true, true).tilt == Catch::Approx(1.0f));
}

TEST_CASE("SFX heads take their places by where they are in the layout", "[sfx][pattern][order]") {
    using sfx::HeadOrder;
    // x, y, z: four heads given right to left, the second one high and the third at the back.
    const std::vector<std::array<float, 3>> row = { { 30.0f, 0.0f, 0.0f }, { 20.0f, 5.0f, 0.0f }, { 10.0f, 0.0f, -8.0f }, { 0.0f, 0.0f, 0.0f } };
    CHECK(sfx::OrderPlaces(row, HeadOrder::Group) == std::vector<int>{ 0, 1, 2, 3 });
    CHECK(sfx::OrderPlaces(row, HeadOrder::LeftToRight) == std::vector<int>{ 3, 2, 1, 0 });
    // Level heads keep the order they came in.
    CHECK(sfx::OrderPlaces(row, HeadOrder::BottomToTop) == std::vector<int>{ 0, 3, 1, 2 });
    CHECK(sfx::OrderPlaces(row, HeadOrder::FrontToBack) == std::vector<int>{ 0, 1, 3, 2 });

    // A ring on the ground given out of order: left, right, back, front.
    const std::vector<std::array<float, 3>> ring = { { -1.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, { 0.0f, 0.0f, 1.0f } };
    // From the left, round by the back, the right and the front.
    CHECK(sfx::OrderPlaces(ring, HeadOrder::Around) == std::vector<int>{ 0, 2, 1, 3 });
    // A ring facing the viewer goes over the top.
    const std::vector<std::array<float, 3>> wheel = { { -1.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f }, { 0.0f, -1.0f, 0.0f }, { 0.0f, 1.0f, 0.0f } };
    CHECK(sfx::OrderPlaces(wheel, HeadOrder::Around) == std::vector<int>{ 0, 2, 3, 1 });

    // A jet in the middle of the ring goes first, wherever it is listed.
    const std::vector<std::array<float, 3>> centred = { { -1.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, { 0.0f, 0.0f, 1.0f } };
    CHECK(sfx::OrderPlaces(centred, HeadOrder::Around) == std::vector<int>{ 1, 3, 0, 2, 4 });

    // Outwards from the middle of a line of five.
    const std::vector<std::array<float, 3>> line = { { 0.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f }, { 2.0f, 0.0f, 0.0f }, { 3.0f, 0.0f, 0.0f }, { 4.5f, 0.0f, 0.0f } };
    const auto out = sfx::OrderPlaces(line, HeadOrder::FromCentre);
    CHECK(out[2] == 0);
    CHECK(out[4] == 4);
    CHECK(out[0] == 3);

    CHECK(sfx::OrderPlaces({}, HeadOrder::Around).empty());
    CHECK(sfx::OrderPlaces({ { 5.0f, 5.0f, 5.0f } }, HeadOrder::Around) == std::vector<int>{ 0 });
    CHECK(sfx::HeadOrderFromName("Left To Right") == HeadOrder::LeftToRight);
    CHECK(sfx::HeadOrderFromName("From Centre") == HeadOrder::FromCentre);
    CHECK(sfx::HeadOrderFromName("nonsense") == HeadOrder::Group);
}

TEST_CASE("SFX heads level with each other can share a place", "[sfx][pattern][order]") {
    using sfx::HeadOrder;
    using Places = std::vector<int>;
    using At = std::vector<std::array<float, 3>>;
    // Eight jets round a ring on the ground, the first at the front, and one
    // in the middle; `off` moves them about as a hand would.
    auto ring = [](float off) {
        At at;
        for (int k = 0; k < 8; ++k) {
            const float a = (float)k * 3.14159265f / 4.0f;
            const float o = k % 2 == 0 ? off : -off;
            at.push_back({ 100.0f * std::sin(a) + o, 0.0f, 100.0f * std::cos(a) - o });
        }
        at.push_back({ off, 0.0f, off });
        return at;
    };
    for (const float off : { 0.0f, 1.0f }) {
        INFO("moved " << off);
        // 1, then 2+8, 3+centre+7, 4+6, 5.
        CHECK(sfx::OrderPlaces(ring(off), HeadOrder::FrontToBack, true) == Places{ 0, 1, 2, 3, 4, 3, 2, 1, 2 });
        // The middle, then the whole ring.
        CHECK(sfx::OrderPlaces(ring(off), HeadOrder::FromCentre, true) == Places{ 1, 1, 1, 1, 1, 1, 1, 1, 0 });
        // Round it, the head at the left is first even when just short of all the way round.
        CHECK(sfx::OrderPlaces(ring(off), HeadOrder::Around, true) == Places{ 7, 6, 5, 4, 3, 2, 1, 8, 0 });
    }
    // Without it every head has its own.
    const Places own = sfx::OrderPlaces(ring(0.0f), HeadOrder::FrontToBack);
    CHECK(std::set<int>(own.begin(), own.end()).size() == 9);

    // A 4x4 grid goes by rows or by columns.
    At grid;
    Places rows;
    Places columns;
    for (int k = 0; k < 16; ++k) {
        grid.push_back({ (float)(k % 4) * 10.0f, 0.0f, (float)(k / 4) * -10.0f });
        rows.push_back(k / 4);
        columns.push_back(k % 4);
    }
    CHECK(sfx::OrderPlaces(grid, HeadOrder::FrontToBack, true) == rows);
    CHECK(sfx::OrderPlaces(grid, HeadOrder::LeftToRight, true) == columns);

    // The tolerance is 5% of the radius (50 here), and does not chain.
    CHECK(sfx::OrderPlaces({ { 0.0f, 0.0f, 0.0f }, { 2.4f, 0.0f, 0.0f }, { 4.8f, 0.0f, 0.0f }, { 97.0f, 0.0f, 0.0f }, { 100.0f, 0.0f, 0.0f } }, HeadOrder::LeftToRight, true) == Places{ 0, 0, 1, 2, 3 });
    // The group's own order has nothing to go by; heads all in one spot are one.
    CHECK(sfx::OrderPlaces(At(3, { 5.0f, 5.0f, 5.0f }), HeadOrder::Group, true) == Places{ 0, 1, 2 });
    CHECK(sfx::OrderPlaces(At(3, { 5.0f, 5.0f, 5.0f }), HeadOrder::LeftToRight, true) == Places{ 0, 0, 0 });
}

TEST_CASE("SFX Leapfrog hands a burst from each position to the next", "[sfx][pattern][leapfrog]") {
    sfx::Params p;
    p.pattern = sfx::Pattern::Leapfrog;
    p.durationMs = 4000;
    p.cycles = 1.0f;
    p.shotMs = 200;
    p.stepMs = 500;
    auto on = [&](int pos, double t) { return sfx::LevelAt(p, pos, 4, t) > 0.0f; };
    for (int k = 0; k < 4; ++k) {
        INFO("position " << k);
        CHECK(on(k, k * 500));
        CHECK(on(k, k * 500 + 199));
        CHECK_FALSE(on(k, k * 500 + 200));
        CHECK_FALSE(on(k, k * 500 - 1));
    }
    CHECK_FALSE(on(0, 2500));

    // Four leaps, a second apart: the first is two positions on as the
    // second sets off.
    p.cycles = 4.0f;
    CHECK(on(0, 1050));
    CHECK(on(2, 1050));
    CHECK_FALSE(on(1, 1050));

    // Back the other way, and out and back.
    p.cycles = 1.0f;
    p.direction = sfx::Direction::Reverse;
    p.startAt = 3;
    CHECK(on(3, 0));
    CHECK(on(2, 500));
    CHECK(on(0, 1500));
    p.direction = sfx::Direction::Bounce;
    p.startAt = 0;
    CHECK(on(3, 1500));
    CHECK(on(2, 2000));
    CHECK(on(1, 2500));
    CHECK_FALSE(on(0, 3000));
    p.direction = sfx::Direction::Forward;

    // A leap sets off on each mark.
    p.marks = { 300, 2000 };
    CHECK_FALSE(on(0, 0));
    CHECK(on(0, 300));
    CHECK(on(1, 800));
    CHECK(on(0, 2000));
    CHECK(on(3, 1800));
    p.marks.clear();

    // With no time in the air, each burst follows the last.
    p.stepMs = 0;
    CHECK(on(1, 200));
    CHECK(on(3, 600));
    CHECK_FALSE(on(1, 500));

    CHECK(sfx::PatternFromName("Leapfrog") == sfx::Pattern::Leapfrog);
}

TEST_CASE("SFX audio levels are smoothed for hardware", "[sfx][audio]") {
    const std::vector<float> raw = { 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    // No smoothing: the level itself, times the gain, held to 0..1.
    const auto plain = sfx::SmoothLevels({ 0.0f, 0.25f, 0.8f }, 50, 2.0f, 0, 0);
    CHECK(plain[0] == 0.0f);
    CHECK(plain[1] == Catch::Approx(0.5f));
    CHECK(plain[2] == 1.0f);
    // Up at once, down slowly.
    const auto slow = sfx::SmoothLevels(raw, 50, 1.0f, 0, 300);
    CHECK(slow[1] == 1.0f);
    CHECK(slow[3] > 0.7f);
    CHECK(slow[3] < 1.0f);
    CHECK(slow[4] < slow[3]);
    CHECK(slow[7] > 0.3f);
    // Up slowly too.
    const auto both = sfx::SmoothLevels(raw, 50, 1.0f, 200, 300);
    CHECK(both[1] > 0.1f);
    CHECK(both[1] < 0.4f);
    CHECK(both[2] > both[1]);
}

TEST_CASE("SFX finds the beats in an audio level", "[sfx][audio]") {
    std::vector<float> level(40, 0.02f);
    for (const int f : { 5, 6, 7, 15, 16, 17, 25, 26, 27 }) {
        level[(size_t)f] = 0.6f;
    }
    CHECK(sfx::FindOnsets(level, 50, 0.5f) == std::vector<int>{ 250, 750, 1250 });
    // A small jump only counts when asked to listen harder.
    std::vector<float> faint(20, 0.0f);
    faint[10] = 0.1f;
    CHECK(sfx::FindOnsets(faint, 50, 0.5f).empty());
    CHECK(sfx::FindOnsets(faint, 50, 1.0f) == std::vector<int>{ 500 });
    // Jumps on consecutive frames are one beat.
    std::vector<float> climb = { 0.0f, 0.5f, 1.0f, 1.0f };
    CHECK(sfx::FindOnsets(climb, 50, 0.9f).size() == 1);
    CHECK(sfx::FindOnsets({}, 50, 0.5f).empty());
}

TEST_CASE("SFX audio levels are spread between the quiet and the loud", "[sfx][audio]") {
    // Music that sits between 0.6 and 0.9 uses the whole range.
    std::vector<float> raw;
    for (int i = 0; i < 100; ++i) {
        raw.push_back(0.6f + 0.3f * (float)(i % 10) / 9.0f);
    }
    const auto out = sfx::StretchLevels(raw);
    CHECK(out[0] == 0.0f);
    CHECK(out[9] == 1.0f);
    CHECK(out[5] > 0.3f);
    CHECK(out[5] < 0.7f);
    // A floor on the loud level keeps a nearly silent band low.
    const auto held = sfx::StretchLevels({ 0.0f, 0.0f, 0.0f, 0.0f, 0.02f, 0.04f }, 0.4f);
    CHECK(held[5] == Catch::Approx(0.1f));
    // Flat: silence is off, a steady sound is on.
    CHECK(sfx::StretchLevels({ 0.0f, 0.0f, 0.0f })[1] == 0.0f);
    CHECK(sfx::StretchLevels({ 0.5f, 0.5f, 0.5f })[1] == 1.0f);
    CHECK(sfx::StretchLevels({}).empty());
    // One short sound in a long silence still counts.
    std::vector<float> sparse(200, 0.0f);
    sparse[50] = 0.8f;
    CHECK(sfx::StretchLevels(sparse)[50] == 1.0f);
    CHECK(sfx::StretchLevels(sparse)[51] == 0.0f);

    CHECK(sfx::Percentile({ 3.0f, 1.0f, 2.0f, 5.0f, 4.0f }, 0.5f) == 3.0f);
    CHECK(sfx::Percentile({ 3.0f, 1.0f, 2.0f }, 1.0f) == 3.0f);
    CHECK(sfx::Percentile({}, 0.5f) == 0.0f);
}

TEST_CASE("SFX onsets pick the peaks out of busy audio", "[sfx][audio]") {
    // A note every 100 ms, with a louder one every 500 ms.
    std::vector<float> level(200, 0.0f);
    for (int f = 0; f < 200; f += 4) {
        level[(size_t)f] = f % 20 == 0 ? 1.0f : 0.5f;
    }
    // At the default the notes between are closer than the gap allows.
    const auto beats = sfx::FindOnsets(level, 25, 0.5f);
    REQUIRE(beats.size() >= 9);
    for (size_t i = 1; i < beats.size(); ++i) {
        CHECK(beats[i] - beats[i - 1] >= 250);
    }
    CHECK(beats[0] == 0);
    // Full sensitivity follows every note.
    CHECK(sfx::FindOnsets(level, 25, 1.0f).size() == 50);
    // The top of a two-frame rise is the onset, not its first frame.
    CHECK(sfx::FindOnsets({ 0.0f, 0.0f, 0.4f, 1.0f, 0.2f, 0.0f, 0.0f }, 25, 0.5f) == std::vector<int>{ 75 });
}

TEST_CASE("SFX spectrum peaks leave out a tone's spill", "[sfx][audio][notes]") {
    // A tone between two analysis bins: its notes hold the top level, and
    // the spill falls away on both sides without standing out anywhere.
    const std::vector<float> between = { 0.63f, 0.63f, 0.73f, 0.89f, 1.0f, 1.0f, 1.0f, 0.79f, 0.71f, 0.66f, 0.62f, 0.59f };
    const std::vector<float> peaks = sfx::SpectrumPeaks(between);
    REQUIRE(peaks.size() == between.size());
    for (size_t n = 0; n < between.size(); ++n) {
        INFO("note " << n);
        CHECK(peaks[n] == (n >= 4 && n <= 6 ? 1.0f : 0.0f));
    }
    // Two tones, and a peak at either end.
    CHECK(sfx::SpectrumPeaks({ 0.5f, 0.2f, 0.4f, 0.9f, 0.3f, 0.6f }) == std::vector<float>{ 0.5f, 0.0f, 0.0f, 0.9f, 0.0f, 0.6f });
    // A flat spectrum is one run with nothing above it; it stands out too.
    CHECK(sfx::SpectrumPeaks({ 0.4f, 0.4f, 0.4f }) == std::vector<float>{ 0.4f, 0.4f, 0.4f });
    // A run that keeps climbing is not a peak.
    CHECK(sfx::SpectrumPeaks({ 0.2f, 0.5f, 0.5f, 0.8f }) == std::vector<float>{ 0.0f, 0.0f, 0.0f, 0.8f });
    CHECK(sfx::SpectrumPeaks({}).empty());
}

TEST_CASE("SFX note rows keep a note's spill out of its neighbours", "[sfx][audio][notes]") {
    // Position 0 sounds for two frames, then position 2, each spilling a
    // third of its level into the others; the last frame is near silence.
    const std::vector<std::vector<float>> raw = {
        { 0.9f, 0.9f, 0.3f, 0.3f, 0.02f },
        { 0.3f, 0.3f, 0.3f, 0.3f, 0.02f },
        { 0.3f, 0.3f, 0.9f, 0.6f, 0.02f },
    };
    const auto rows = sfx::NoteRows(raw, false);
    REQUIRE(rows.size() == 3);
    CHECK(rows[0][0] == 1.0f);
    CHECK(rows[1][0] == 0.0f);
    CHECK(rows[2][0] == 0.0f);
    CHECK(rows[0][2] == 0.0f);
    CHECK(rows[2][2] == 1.0f);
    // The level comes through.
    CHECK(rows[2][3] > 0.5f);
    CHECK(rows[2][3] < 0.8f);
    // Nothing sounds in near silence.
    CHECK(rows[0][4] == 0.0f);
    CHECK(rows[1][4] == 0.0f);
    CHECK(rows[2][4] == 0.0f);

    // Two notes of nearly the same strength both sound, unless only the
    // strongest is wanted.
    const std::vector<std::vector<float>> chord = { { 0.9f }, { 0.8f }, { 0.2f } };
    const auto both = sfx::NoteRows(chord, false);
    CHECK(both[0][0] > 0.0f);
    CHECK(both[1][0] > 0.0f);
    CHECK(both[2][0] == 0.0f);
    const auto one = sfx::NoteRows(chord, true);
    CHECK(one[0][0] > 0.0f);
    CHECK(one[1][0] == 0.0f);
    CHECK(sfx::NoteRows({}, false).empty());
    CHECK(sfx::NoteRows({ { 0.0f, 0.0f } }, false)[0][1] == 0.0f);
}

TEST_CASE("SFX note rows hear a melody over a louder bass", "[sfx][audio][notes]") {
    // The bass is the loudest thing in every frame; the melody plays one
    // frame in five, as loud as it ever gets but still under the bass.
    std::vector<float> bass(50, 0.9f);
    std::vector<float> melody(50, 0.1f);
    for (size_t f = 0; f < melody.size(); f += 5) {
        melody[f] = 0.7f;
        bass[f] = 0.8f;
    }
    const auto one = sfx::NoteRows({ bass, melody }, true);
    CHECK(one[1][5] == 1.0f);
    CHECK(one[0][5] == 0.0f);
    CHECK(one[0][6] > 0.8f);
    CHECK(one[1][6] == 0.0f);
}

TEST_CASE("SFX pitch track places the strongest note in its range", "[sfx][audio][notes]") {
    // No easing: the place itself.
    const auto at = sfx::PitchTrack({ 48, 66, 84, 100, 20 }, 48, 84, 50, 0);
    CHECK(at[0] == 0.0f);
    CHECK(at[1] == Catch::Approx(0.5f));
    CHECK(at[2] == 1.0f);
    CHECK(at[3] == 1.0f);
    CHECK(at[4] == 0.0f);
    // No note holds the last one, and the frames before the first take it.
    const auto held = sfx::PitchTrack({ -1, -1, 84, -1, -1 }, 48, 84, 50, 0);
    CHECK(held[0] == 1.0f);
    CHECK(held[4] == 1.0f);
    // Eased: part of the way each frame.
    const auto eased = sfx::PitchTrack({ 48, 84, 84, 84, 84, 84, 84, 84 }, 48, 84, 50, 200);
    CHECK(eased[1] == Catch::Approx(0.25f));
    CHECK(eased[2] > eased[1]);
    CHECK(eased[7] > 0.8f);
    CHECK(sfx::PitchTrack({}, 48, 84, 50).empty());
    CHECK(sfx::PitchTrack({ -1, -1 }, 48, 84, 50)[1] == 0.0f);
}

TEST_CASE("SFX shots can last as long as their marks", "[sfx][shot]") {
    sfx::Params p;
    p.pattern = sfx::Pattern::Shot;
    p.durationMs = 2000;
    p.shotMs = 100;
    p.marks = { 200, 1000 };
    auto on = [&](double t) { return sfx::LevelAt(p, 0, 2, t) > 0.0f; };
    CHECK(on(250));
    CHECK_FALSE(on(350));
    p.markLens = { 500, 0 };
    CHECK(on(250));
    CHECK(on(650));
    CHECK_FALSE(on(750));
    // A mark with no length keeps the shot length.
    CHECK(on(1050));
    CHECK_FALSE(on(1150));
    // A long mark does not hide a later short one, nor run into it.
    p.markLens = { 900, 50 };
    CHECK(on(1090));
    CHECK(on(1020));
    CHECK_FALSE(on(1150));
}

TEST_CASE("SFX Bounce from a Start At goes out and back, not round", "[sfx][pattern][bounce]") {
    Params p;
    p.pattern = Pattern::Chase;
    p.direction = Direction::Bounce;
    p.cycles = 1.0f;
    p.overlap = 0.0f;
    p.startAt = 2;
    p.durationMs = 8000; // 8 steps of a second for 5 heads
    std::vector<int> order;
    for (int step = 0; step < 8; ++step) {
        int best = -1;
        float top = 0.0f;
        for (int pos = 0; pos < 5; ++pos) {
            const float l = LevelAt(p, pos, 5, step * 1000.0 + 500.0);
            if (l > top) {
                top = l;
                best = pos;
            }
        }
        order.push_back(best);
    }
    CHECK(order == std::vector<int>{ 2, 3, 4, 3, 2, 1, 0, 1 });
}

TEST_CASE("SFX patterns that fire on marks do nothing with none", "[sfx][pattern][marks]") {
    for (const Pattern pattern : { Pattern::Shot, Pattern::Chase, Pattern::Leapfrog }) {
        Params p;
        p.pattern = pattern;
        p.cycles = 4.0f;
        p.durationMs = 4000;
        p.shotMs = 200;
        auto any = [&]() {
            for (int t = 0; t < 4000; t += 25) {
                for (int pos = 0; pos < 3; ++pos) {
                    if (LevelAt(p, pos, 3, t) > 0.0f) {
                        return true;
                    }
                }
            }
            return false;
        };
        // By the cycles, when no marks are asked for.
        CHECK(any());
        p.marksWanted = true;
        CHECK_FALSE(any());
        p.marks = { 1000 };
        CHECK(any());
    }
}

TEST_CASE("SFX Bounce from a Start At counts a head's turn from when it comes", "[sfx][pattern][bounce]") {
    // 5 heads from the third: steps 2,3,4,3,2,1,0,1 of a second each.
    Params p;
    p.pattern = Pattern::Chase;
    p.direction = Direction::Bounce;
    p.cycles = 1.0f;
    p.overlap = 0.0f;
    p.startAt = 2;
    p.durationMs = 8000;
    CHECK_FALSE(TurnAt(p, 0, 5, 500.0).had);
    CHECK(TurnAt(p, 0, 5, 6500.0).had);
    CHECK(TurnAt(p, 4, 5, 3500.0).had);
    CHECK(TurnAt(p, 3, 5, 1500.0).had);
    CHECK_FALSE(TurnAt(p, 1, 5, 4500.0).had);
}

TEST_CASE("SFX Shape in turn bounces from a Start At too", "[sfx][pattern][bounce]") {
    Params p;
    p.pattern = Pattern::Shape;
    p.shapeInTurn = true;
    p.direction = Direction::Bounce;
    p.cycles = 1.0f;
    p.overlap = 0.0f;
    p.startAt = 2;
    p.durationMs = 8000;
    std::vector<int> order;
    for (int step = 0; step < 8; ++step) {
        int best = -1;
        float top = 0.0f;
        for (int pos = 0; pos < 5; ++pos) {
            const float l = LevelAt(p, pos, 5, step * 1000.0 + 500.0);
            if (l > top) {
                top = l;
                best = pos;
            }
        }
        order.push_back(best);
    }
    CHECK(order == std::vector<int>{ 2, 3, 4, 3, 2, 1, 0, 1 });
}

TEST_CASE("SFX alternate shots bouncing from a Start At start with that head's half", "[sfx][pattern][bounce]") {
    Params p;
    p.pattern = Pattern::Shot;
    p.shotOrder = ShotOrder::Alternate;
    p.direction = Direction::Bounce;
    p.cycles = 2.0f;
    p.shotMs = 200;
    p.durationMs = 2000;
    p.startAt = 1;
    // The first shot: the odd heads, from the second.
    CHECK(LevelAt(p, 0, 4, 100.0) == 0.0f);
    CHECK(LevelAt(p, 1, 4, 100.0) > 0.0f);
    CHECK(LevelAt(p, 2, 4, 100.0) == 0.0f);
    CHECK(LevelAt(p, 3, 4, 100.0) > 0.0f);
    // The second: the even ones.
    CHECK(LevelAt(p, 0, 4, 1100.0) > 0.0f);
    CHECK(LevelAt(p, 1, 4, 1100.0) == 0.0f);
}
