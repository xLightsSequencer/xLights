#pragma once

#include <vector>

// Places node-number labels on a model preview so they don't overlap.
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

} // namespace xlnodelabels
