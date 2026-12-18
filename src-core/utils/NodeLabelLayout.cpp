#include "NodeLabelLayout.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <unordered_map>

namespace xlnodelabels {

static constexpr float MIN_LABEL_HEIGHT = 8.0f;
static constexpr float MAX_LABEL_HEIGHT = 14.0f;

namespace {
// Uniform grid so neighbour/overlap lookups stay near-linear on dense models.
struct Grid {
    float cell;
    std::unordered_map<int64_t, std::vector<int>> cells;
    explicit Grid(float c) : cell(c) {}
    int Coord(float v) const { return (int)std::floor(v / cell); }
    static int64_t Key(int cx, int cy) { return ((int64_t)cx << 32) ^ (uint32_t)cy; }
};
}

float LabelHeight(const std::vector<NodeLabelInput>& in, float pixelScale)
{
    const float lo = MIN_LABEL_HEIGHT * pixelScale;
    const float hi = MAX_LABEL_HEIGHT * pixelScale;
    if (in.size() < 2) return hi;

    // Any pair closer than `hi` lies in the same or an adjacent cell.
    Grid grid(hi);
    for (int i = 0; i < (int)in.size(); ++i) {
        grid.cells[Grid::Key(grid.Coord(in[i].x), grid.Coord(in[i].y))].push_back(i);
    }
    float best = hi;
    for (int i = 0; i < (int)in.size(); ++i) {
        const int cx = grid.Coord(in[i].x);
        const int cy = grid.Coord(in[i].y);
        for (int dx = -1; dx <= 1; ++dx) {
            for (int dy = -1; dy <= 1; ++dy) {
                auto it = grid.cells.find(Grid::Key(cx + dx, cy + dy));
                if (it == grid.cells.end()) continue;
                for (int j : it->second) {
                    if (j <= i) continue;
                    const float ddx = in[j].x - in[i].x;
                    const float ddy = in[j].y - in[i].y;
                    const float d = std::sqrt(ddx * ddx + ddy * ddy);
                    if (d > 0.0f && d < best) {
                        best = d;
                        if (best <= lo) return lo;
                    }
                }
            }
        }
    }
    return std::clamp(best, lo, hi);
}

std::vector<NodeLabel> PlaceLabels(const std::vector<NodeLabelInput>& in, float height, float charWidthRatio)
{
    std::vector<const NodeLabelInput*> order;
    order.reserve(in.size());
    for (const auto& p : in) order.push_back(&p);
    std::stable_sort(order.begin(), order.end(), [](const NodeLabelInput* a, const NodeLabelInput* b) {
        if (a->lit != b->lit) return a->lit;
        return a->node < b->node;
    });

    struct Box { float l, r, t, b; };
    std::vector<Box> boxes;
    std::vector<NodeLabel> placed;
    boxes.reserve(in.size());
    placed.reserve(in.size());
    Grid grid(std::max(height, 1.0f));
    for (const auto* p : order) {
        const float w = (float)std::to_string(p->node).size() * height * charWidthRatio;
        const Box box{ p->x - w / 2.0f, p->x + w / 2.0f, p->y - height / 2.0f, p->y + height / 2.0f };
        const int x0 = grid.Coord(box.l), x1 = grid.Coord(box.r);
        const int y0 = grid.Coord(box.t), y1 = grid.Coord(box.b);
        if (!p->lit) {
            bool overlaps = false;
            for (int cx = x0; cx <= x1 && !overlaps; ++cx) {
                for (int cy = y0; cy <= y1 && !overlaps; ++cy) {
                    auto it = grid.cells.find(Grid::Key(cx, cy));
                    if (it == grid.cells.end()) continue;
                    for (int k : it->second) {
                        const Box& o = boxes[k];
                        if (box.l < o.r && o.l < box.r && box.t < o.b && o.t < box.b) {
                            overlaps = true;
                            break;
                        }
                    }
                }
            }
            if (overlaps) continue;
        }
        const int idx = (int)boxes.size();
        boxes.push_back(box);
        for (int cx = x0; cx <= x1; ++cx) {
            for (int cy = y0; cy <= y1; ++cy) {
                grid.cells[Grid::Key(cx, cy)].push_back(idx);
            }
        }
        placed.push_back({ p->node, p->x, p->y });
    }
    std::sort(placed.begin(), placed.end(), [](const NodeLabel& a, const NodeLabel& b) { return a.node < b.node; });
    return placed;
}

std::vector<int> StringStartNodes(const std::vector<int>& stringOfNode)
{
    std::vector<int> starts;
    bool havePrev = false;
    int prev = 0;
    for (size_t i = 0; i < stringOfNode.size(); ++i) {
        const int s = stringOfNode[i];
        if (i == 0 || (s != -1 && havePrev && s != prev)) {
            starts.push_back((int)i + 1);
        }
        if (s != -1) {
            prev = s;
            havePrev = true;
        }
    }
    return starts;
}

} // namespace xlnodelabels
