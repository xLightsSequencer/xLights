#pragma once

#include <utility>
#include <vector>

// Places node-number and model-name labels so they don't overlap.
namespace xlnodelabels {

struct NodeLabelInput {
    int node;   // 1-based node number
    float x;    // screen px
    float y;    // screen px
    bool lit;
};

struct NodeLabel {
    int node;
    float x;    // label centre, screen px
    float y;
};

// Smallest distance between two distinct positions, clamped to [8, 14] * pixelScale (the display's
// backing scale, so labels keep their size on HiDPI); the upper limit for fewer than two points.
float LabelHeight(const std::vector<NodeLabelInput>& in, float pixelScale = 1.0f);

// Lit labels first, then the rest, each in node order; a label overlapping one already placed is skipped
// unless it is lit. Box = digits * height * charWidthRatio wide by height tall, centred on the point.
std::vector<NodeLabel> PlaceLabels(const std::vector<NodeLabelInput>& in, float height, float charWidthRatio);

// 1-based numbers of the nodes that start a string, given each node's string index in node order
// (Model::GetNodePhysicalStringIndex). The first node always starts one; -1 (unknown) never does.
std::vector<int> StringStartNodes(const std::vector<int>& stringOfNode);

// A model to be named on a printed layout. Coordinates are Y-down image px.
struct ModelLabelInput {
    std::vector<std::pair<float, float>> points; // where the model's lights are drawn
    float width = 0.0f;                          // label size; 0 = keep clear of the model but don't label it
    float height = 0.0f;
};

struct ModelLabelPlacement {
    bool placed = false;
    float x = 0.0f; // label's top left
    float y = 0.0f;
    bool leader = false; // moved away from its model: draw a line from the label to (anchorX, anchorY)
    float anchorX = 0.0f;
    float anchorY = 0.0f;
};

// One result per input. Each label goes just below, above, in or beside its model, else further out in
// the nearest space clear of every light and label; with no such space, where it covers the least.
std::vector<ModelLabelPlacement> PlaceModelLabels(const std::vector<ModelLabelInput>& in, float imageWidth, float imageHeight, float gap);

} // namespace xlnodelabels
