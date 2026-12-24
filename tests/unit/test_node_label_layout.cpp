#include <catch2/catch_test_macros.hpp>

#include "utils/NodeLabelLayout.h"

#include <algorithm>
#include <utility>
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

namespace {
// A filled square of lights, 4 px apart.
ModelLabelInput Block(float x, float y, float size, float labelW, float labelH)
{
    ModelLabelInput m;
    for (float dx = 0; dx <= size; dx += 4) {
        for (float dy = 0; dy <= size; dy += 4) m.points.emplace_back(x + dx, y + dy);
    }
    m.width = labelW;
    m.height = labelH;
    return m;
}

int LightsUnder(const std::vector<ModelLabelInput>& in, size_t label, const ModelLabelPlacement& p)
{
    int n = 0;
    for (const auto& m : in) {
        for (const auto& [x, y] : m.points) {
            if (x > p.x && x < p.x + in[label].width && y > p.y && y < p.y + in[label].height) ++n;
        }
    }
    return n;
}

bool AnyLabelsOverlap(const std::vector<ModelLabelInput>& in, const std::vector<ModelLabelPlacement>& out)
{
    for (size_t a = 0; a < in.size(); ++a) {
        for (size_t b = a + 1; b < in.size(); ++b) {
            if (!out[a].placed || !out[b].placed) continue;
            if (out[a].x < out[b].x + in[b].width && out[b].x < out[a].x + in[a].width &&
                out[a].y < out[b].y + in[b].height && out[b].y < out[a].y + in[a].height) return true;
        }
    }
    return false;
}
}

TEST_CASE("A lone model is named just below it, centred, with no leader", "[modellabels]") {
    std::vector<ModelLabelInput> in{ Block(400, 400, 100, 60, 20) };
    auto out = PlaceModelLabels(in, 1000, 1000, 4);
    REQUIRE(out.size() == 1);
    CHECK(out[0].placed);
    CHECK_FALSE(out[0].leader);
    CHECK(out[0].x == 420.0f);
    CHECK(out[0].y == 504.0f);
}

TEST_CASE("Names cover neither lights nor each other in a crowded block", "[modellabels]") {
    // Names far wider than their models, with more models directly above and below.
    std::vector<ModelLabelInput> in;
    for (int row = 0; row < 3; ++row) {
        for (int i = 0; i < 8; ++i) in.push_back(Block(300.0f + i * 50, 300.0f + row * 45, 40, 120, 16));
    }
    auto out = PlaceModelLabels(in, 1000, 800, 4);
    CHECK_FALSE(AnyLabelsOverlap(in, out));
    int leaders = 0;
    for (size_t i = 0; i < in.size(); ++i) {
        REQUIRE(out[i].placed);
        CHECK(LightsUnder(in, i, out[i]) == 0);
        if (out[i].leader) ++leaders;
        // A leader ends on the label's own model.
        const auto& pts = in[i].points;
        CHECK(std::find(pts.begin(), pts.end(), std::make_pair(out[i].anchorX, out[i].anchorY)) != pts.end());
    }
    CHECK(leaders > 0);
}

TEST_CASE("Names stay on the page", "[modellabels]") {
    std::vector<ModelLabelInput> in{ Block(0, 0, 20, 100, 20), Block(480, 480, 20, 100, 20) };
    auto out = PlaceModelLabels(in, 500, 500, 4);
    for (size_t i = 0; i < in.size(); ++i) {
        CHECK(out[i].x >= 0.0f);
        CHECK(out[i].y >= 0.0f);
        CHECK(out[i].x + in[i].width <= 500.0f);
        CHECK(out[i].y + in[i].height <= 500.0f);
        CHECK(LightsUnder(in, i, out[i]) == 0);
    }
}

TEST_CASE("Unlabelled models are avoided; off-page models are not named", "[modellabels]") {
    std::vector<ModelLabelInput> in{ Block(400, 400, 40, 60, 20), Block(380, 444, 80, 0, 0), Block(5000, 400, 40, 60, 20) };
    auto out = PlaceModelLabels(in, 1000, 1000, 4);
    CHECK(out[0].y < 400.0f);
    CHECK_FALSE(out[1].placed);
    CHECK_FALSE(out[2].placed);
}

TEST_CASE("A page with no free space still gets a name", "[modellabels]") {
    auto out = PlaceModelLabels({ Block(0, 0, 200, 60, 20) }, 200, 200, 4);
    CHECK(out[0].placed);
    CHECK(PlaceModelLabels({}, 200, 200, 4).empty());
}
