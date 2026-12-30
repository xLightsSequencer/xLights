#include <catch2/catch_test_macros.hpp>

#include <climits>
#include <list>
#include <utility>
#include <vector>

#include "render/RenderUtils.h"

namespace {
std::vector<std::pair<unsigned int, unsigned int>> Merge(std::list<NodeRange> ranges) {
    SortAndMergeNodeRanges(ranges);
    std::vector<std::pair<unsigned int, unsigned int>> out;
    for (const auto& r : ranges) {
        out.emplace_back(r.start, r.end);
    }
    return out;
}
}

TEST_CASE("Node ranges starting at channel 0 merge into one range", "[render]") {
    std::list<NodeRange> ranges{ NodeRange(0, 2), NodeRange(0, 149), NodeRange(150, 200) };
    std::vector<std::pair<unsigned int, unsigned int>> expected{ { 0, 200 } };
    CHECK(Merge(ranges) == expected);
}

TEST_CASE("Node ranges merge adjacent, overlapping and contained ranges", "[render]") {
    std::list<NodeRange> ranges{ NodeRange(50, 60), NodeRange(10, 19), NodeRange(20, 30),
                                 NodeRange(25, 40), NodeRange(32, 35), NodeRange(100, 110) };
    std::vector<std::pair<unsigned int, unsigned int>> expected{ { 10, 40 }, { 50, 60 }, { 100, 110 } };
    CHECK(Merge(ranges) == expected);
}

namespace {
// The lists in both orders, which must agree.
bool Overlap(const std::list<NodeRange>& a, const std::list<NodeRange>& b) {
    const bool overlap = NodeRangesOverlap(a, b);
    REQUIRE(NodeRangesOverlap(b, a) == overlap);
    return overlap;
}
}

TEST_CASE("Empty node range lists overlap nothing", "[render]") {
    CHECK_FALSE(Overlap({}, {}));
    CHECK_FALSE(Overlap({}, { NodeRange(0, 5) }));
    CHECK_FALSE(Overlap({}, { NodeRange(0, 0), NodeRange(4, UINT_MAX) }));
}

TEST_CASE("Node range lists overlap when they share a channel, not when they only touch", "[render]") {
    CHECK_FALSE(Overlap({ NodeRange(0, 5) }, { NodeRange(6, 9) }));
    CHECK(Overlap({ NodeRange(0, 5) }, { NodeRange(5, 9) }));
    CHECK_FALSE(Overlap({ NodeRange(0, 2), NodeRange(6, 8) }, { NodeRange(3, 5), NodeRange(9, 11) }));
    CHECK(Overlap({ NodeRange(0, 2), NodeRange(6, 8) }, { NodeRange(3, 5), NodeRange(8, 11) }));
    CHECK_FALSE(Overlap({ NodeRange(0, UINT_MAX - 1) }, { NodeRange(UINT_MAX, UINT_MAX) }));
    CHECK(Overlap({ NodeRange(0, UINT_MAX) }, { NodeRange(UINT_MAX, UINT_MAX) }));
}

TEST_CASE("One long node range against many short ones", "[render]") {
    std::list<NodeRange> many;
    for (unsigned int start = 1000; start < 2000; start += 10) {
        many.push_back(NodeRange(start, start + 2));
    }
    CHECK(Overlap({ NodeRange(0, 5000) }, many));
    CHECK(Overlap({ NodeRange(1992, 5000) }, many));
    CHECK(Overlap({ NodeRange(0, 1000) }, many));
    CHECK_FALSE(Overlap({ NodeRange(0, 999) }, many));
    CHECK_FALSE(Overlap({ NodeRange(1993, 5000) }, many));
    CHECK_FALSE(Overlap({ NodeRange(1503, 1509) }, many));
    for (const auto& r : many) {
        CHECK(Overlap({ NodeRange(0, 5000) }, { r }));
    }
}

TEST_CASE("Node range lists overlap exactly when one of their ranges does", "[render]") {
    unsigned int seed = 7;
    auto next = [&seed](unsigned int below) {
        seed = seed * 1664525u + 1013904223u;
        return (seed >> 16) % below;
    };
    auto make = [&next]() {
        std::list<NodeRange> ranges;
        for (unsigned int n = next(6); n > 0; --n) {
            const unsigned int start = next(60);
            ranges.push_back(NodeRange(start, start + next(5)));
        }
        SortAndMergeNodeRanges(ranges);
        return ranges;
    };
    int overlapping = 0;
    for (int i = 0; i < 2000; ++i) {
        const auto a = make();
        const auto b = make();
        bool expected = false;
        for (const auto& x : a) {
            for (const auto& y : b) {
                expected = expected || (x.start <= y.end && y.start <= x.end);
            }
        }
        overlapping += expected;
        REQUIRE(Overlap(a, b) == expected);
    }
    CHECK(overlapping > 200);
    CHECK(overlapping < 1800);
}
