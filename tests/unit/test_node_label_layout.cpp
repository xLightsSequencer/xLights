#include <catch2/catch_test_macros.hpp>

#include "utils/NodeLabelLayout.h"

#include <vector>

using namespace xlnodelabels;

static std::vector<int> NodesOf(const std::vector<NodeLabel>& labels)
{
    std::vector<int> res;
    for (const auto& l : labels) res.push_back(l.node);
    return res;
}

TEST_CASE("LabelHeight clamps the smallest spacing to 8-14", "[nodelabels]") {
    CHECK(LabelHeight({ { 1, 0, 0, false }, { 2, 3, 0, false } }) == 8.0f);
    CHECK(LabelHeight({ { 1, 0, 0, false }, { 2, 30, 0, false } }) == 14.0f);
    CHECK(LabelHeight({ { 1, 0, 0, false }, { 2, 11, 0, false } }) == 11.0f);
    CHECK(LabelHeight({ { 1, 0, 0, false } }) == 14.0f);
}

TEST_CASE("Far-apart labels are all placed in node order", "[nodelabels]") {
    auto placed = PlaceLabels({ { 3, 200, 0, false }, { 1, 0, 0, false }, { 2, 100, 0, false } }, 10.0f, 0.6f);
    CHECK(NodesOf(placed) == std::vector<int>{ 1, 2, 3 });
}

TEST_CASE("Overlapping unlit labels keep only the first", "[nodelabels]") {
    auto placed = PlaceLabels({ { 1, 0, 0, false }, { 2, 0, 0, false } }, 10.0f, 0.6f);
    CHECK(NodesOf(placed) == std::vector<int>{ 1 });
}

TEST_CASE("A lit label wins over an unlit one", "[nodelabels]") {
    auto placed = PlaceLabels({ { 1, 0, 0, false }, { 2, 0, 0, true } }, 10.0f, 0.6f);
    CHECK(NodesOf(placed) == std::vector<int>{ 2 });
}

TEST_CASE("Lit labels are never skipped", "[nodelabels]") {
    auto placed = PlaceLabels({ { 1, 0, 0, true }, { 2, 0, 0, true } }, 10.0f, 0.6f);
    CHECK(NodesOf(placed) == std::vector<int>{ 1, 2 });
}

TEST_CASE("Label width follows the digit count", "[nodelabels]") {
    const float h = 10.0f;
    // "1000" is 24 px wide (-12..12 at x=0); "5" is 6 px wide (11..17 at x=14): overlaps only because of 1000's width.
    auto placed = PlaceLabels({ { 1000, 0, 0, false }, { 5, 14, 0, false } }, h, 0.6f);
    CHECK(NodesOf(placed) == std::vector<int>{ 5 });
    // At x=16 "5" spans 13..19, clear of 1000.
    placed = PlaceLabels({ { 1000, 0, 0, false }, { 5, 16, 0, false } }, h, 0.6f);
    CHECK(NodesOf(placed) == std::vector<int>{ 5, 1000 });
}

TEST_CASE("LabelHeight scales its limits for HiDPI", "[nodelabels]") {
    CHECK(LabelHeight({ { 1, 0, 0, false }, { 2, 3, 0, false } }, 2.0f) == 16.0f);
    CHECK(LabelHeight({ { 1, 0, 0, false }, { 2, 60, 0, false } }, 2.0f) == 28.0f);
    CHECK(LabelHeight({ { 1, 0, 0, false }, { 2, 20, 0, false } }, 2.0f) == 20.0f);
    CHECK(LabelHeight({ { 1, 0, 0, false } }, 2.0f) == 28.0f);
}

TEST_CASE("Spacing is found between points sharing a column", "[nodelabels]") {
    std::vector<NodeLabelInput> in;
    for (int i = 0; i < 50; ++i) in.push_back({ i + 1, 100, (float)i * 10.0f, false });
    CHECK(LabelHeight(in) == 10.0f);
}

TEST_CASE("A large well-spaced grid places every label", "[nodelabels]") {
    std::vector<NodeLabelInput> in;
    int node = 1;
    for (int y = 0; y < 60; ++y) {
        for (int x = 0; x < 60; ++x) in.push_back({ node++, x * 40.0f, y * 20.0f, false });
    }
    CHECK(PlaceLabels(in, 10.0f, 0.6f).size() == in.size());
}

TEST_CASE("A dense grid keeps only non-overlapping labels", "[nodelabels]") {
    std::vector<NodeLabelInput> in;
    int node = 1;
    for (int y = 0; y < 40; ++y) {
        for (int x = 0; x < 40; ++x) in.push_back({ node++, x * 4.0f, y * 4.0f, false });
    }
    auto placed = PlaceLabels(in, 8.0f, 0.6f);
    REQUIRE(!placed.empty());
    CHECK(placed.size() < in.size());
    CHECK(placed.front().node == 1);
}

TEST_CASE("StringStartNodes marks the first node of each string", "[nodelabels]") {
    CHECK(StringStartNodes({}).empty());
    CHECK(StringStartNodes({ 0, 0, 0 }) == std::vector<int>{ 1 });
    CHECK(StringStartNodes({ 0, 0, 1, 1, 2 }) == std::vector<int>{ 1, 3, 5 });
    // Strings need not run in order (custom models can be wired any way)
    CHECK(StringStartNodes({ 2, 2, 0, 0, 1 }) == std::vector<int>{ 1, 3, 5 });
}

TEST_CASE("StringStartNodes ignores nodes with an unknown string", "[nodelabels]") {
    CHECK(StringStartNodes({ -1, -1 }) == std::vector<int>{ 1 });
    CHECK(StringStartNodes({ 0, -1, 0, 1 }) == std::vector<int>{ 1, 4 });
    CHECK(StringStartNodes({ -1, 0, 0, -1, 1 }) == std::vector<int>{ 1, 5 });
}
