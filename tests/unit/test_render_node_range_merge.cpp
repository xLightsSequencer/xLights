#include <catch2/catch_test_macros.hpp>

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
