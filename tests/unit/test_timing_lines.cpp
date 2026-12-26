#include <catch2/catch_test_macros.hpp>

#include "utils/TimingLines.h"

#include <cmath>

using Times = std::vector<int>;

TEST_CASE("Timing lines: neighbouring marks share one line", "[timing_lines]") {
    CHECK(TimingLinesToDraw({ 0, 500, 500, 1000, 1000, 1500 }, 100) == Times{ 0, 500, 1000, 1500 });
    CHECK(TimingLinesToDraw({ 0, 500, 500, 1000 }, 0.5) == Times{ 0, 500, 1000 });
}

TEST_CASE("Timing lines: every line is drawn when there is room", "[timing_lines]") {
    CHECK(TimingLinesToDraw({ 0, 400, 450, 900 }, 50) == Times{ 0, 400, 450, 900 });
    CHECK(TimingLinesToDraw({}, 50).empty());
}

TEST_CASE("Timing lines: a dense track keeps evenly spaced lines", "[timing_lines]") {
    Times marks;
    for (int i = 0; i < 1408; ++i) {
        marks.push_back(i * 171);
        marks.push_back((i + 1) * 171);
    }
    const Times lines = TimingLinesToDraw(marks, 400);
    REQUIRE(lines.size() == 470);
    for (size_t i = 0; i < lines.size(); ++i) {
        CHECK(lines[i] == (int)i * 3 * 171);
    }
}

TEST_CASE("Timing lines: a steady beat rounded to frames has no gaps", "[timing_lines]") {
    Times marks;
    for (int i = 0; i < 600; ++i) {
        marks.push_back((int)std::lround(i * 397.35 / 25) * 25); // 400 or 375 ms apart
    }
    CHECK(TimingLinesToDraw(marks, 400) == marks);
}

TEST_CASE("Timing lines: a lone mark after a dense part keeps its line", "[timing_lines]") {
    CHECK(TimingLinesToDraw({ 0, 10, 20, 30, 5000, 5010, 9000 }, 100) == Times{ 0, 5000, 9000 });
}

TEST_CASE("Timing lines: marks that are out of order keep their lines", "[timing_lines]") {
    CHECK(TimingLinesToDraw({ 0, 1000, 5000, 6000, 2000, 3000 }, 100) == Times{ 0, 1000, 2000, 3000, 5000, 6000 });
    CHECK(TimingLinesToDraw({ 1000, 2000, 0, 1000 }, 100) == Times{ 0, 1000, 2000 });
}
