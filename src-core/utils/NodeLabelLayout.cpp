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

namespace {
struct LabelBox {
    float l, t, r, b;
};

// Summed-area table of which parts of the image have lights in them, so
// counting the lights under a candidate box costs the same at any size.
class LightCoverage {
public:
    LightCoverage(float width, float height, float cell) :
        _cell(cell), _w((int)std::ceil(width / cell) + 1), _h((int)std::ceil(height / cell) + 1), _sum((size_t)(_w + 1) * (_h + 1), 0) {}

    void Add(float x, float y)
    {
        const int cx = (int)std::floor(x / _cell);
        const int cy = (int)std::floor(y / _cell);
        if (cx >= 0 && cy >= 0 && cx < _w && cy < _h) At(cx + 1, cy + 1) = 1;
    }
    void Finish()
    {
        for (int y = 1; y <= _h; ++y) {
            for (int x = 1; x <= _w; ++x) {
                At(x, y) += At(x - 1, y) + At(x, y - 1) - At(x - 1, y - 1);
            }
        }
    }
    int Count(const LabelBox& box)
    {
        const int x0 = std::clamp((int)std::floor(box.l / _cell), 0, _w);
        const int y0 = std::clamp((int)std::floor(box.t / _cell), 0, _h);
        const int x1 = std::clamp((int)std::floor(box.r / _cell) + 1, x0, _w);
        const int y1 = std::clamp((int)std::floor(box.b / _cell) + 1, y0, _h);
        return At(x1, y1) - At(x0, y1) - At(x1, y0) + At(x0, y0);
    }

private:
    int& At(int x, int y) { return _sum[(size_t)y * (_w + 1) + x]; }

    float _cell;
    int _w, _h;
    std::vector<int> _sum;
};
}

std::vector<ModelLabelPlacement> PlaceModelLabels(const std::vector<ModelLabelInput>& in, float imageWidth, float imageHeight, float gap)
{
    std::vector<ModelLabelPlacement> res(in.size());
    if (imageWidth <= 0.0f || imageHeight <= 0.0f) return res;

    static constexpr float BIG = std::numeric_limits<float>::max();
    float minHeight = BIG;
    for (const auto& m : in) {
        if (m.height > 0.0f) minHeight = std::min(minHeight, m.height);
    }
    if (minHeight == BIG) return res;

    auto onPage = [&](float x, float y) { return x >= 0.0f && y >= 0.0f && x <= imageWidth && y <= imageHeight; };

    // No coarser than the gap kept around a label, or a model's own edge counts as under it.
    LightCoverage lights(imageWidth, imageHeight, std::max(1.0f, std::min(minHeight / 8.0f, gap / 2.0f)));
    std::vector<LabelBox> extent(in.size());
    std::vector<size_t> order;
    for (size_t i = 0; i < in.size(); ++i) {
        LabelBox e{ BIG, BIG, -BIG, -BIG };
        for (const auto& [x, y] : in[i].points) {
            if (!onPage(x, y)) continue;
            lights.Add(x, y);
            e = { std::min(e.l, x), std::min(e.t, y), std::max(e.r, x), std::max(e.b, y) };
        }
        extent[i] = e;
        if (in[i].width > 0.0f && in[i].height > 0.0f && e.l <= e.r) order.push_back(i);
    }
    lights.Finish();

    // Small models first: a big one has more room around it to go elsewhere.
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        const LabelBox &p = extent[a], &q = extent[b];
        return (p.r - p.l) * (p.b - p.t) < (q.r - q.l) * (q.b - q.t);
    });

    static constexpr int RINGS = 16;
    static constexpr int DIRECTIONS = 16;
    std::vector<LabelBox> taken;
    for (size_t i : order) {
        const LabelBox& e = extent[i];
        const float w = in[i].width, h = in[i].height;
        const float cx = (e.l + e.r) / 2.0f, cy = (e.t + e.b) / 2.0f;
        const float reachX = (e.r - e.l + w) / 2.0f + gap, reachY = (e.b - e.t + h) / 2.0f + gap;

        LabelBox best{};
        float bestCost = BIG;
        bool bestLeader = false;
        // True once a spot that covers nothing is found.
        auto tryAt = [&](float x, float y, bool leader) {
            const float l = std::clamp(x - w / 2.0f, 0.0f, std::max(0.0f, imageWidth - w));
            const float t = std::clamp(y - h / 2.0f, 0.0f, std::max(0.0f, imageHeight - h));
            const float pad = gap / 2.0f;
            const LabelBox padded{ l - pad, t - pad, l + w + pad, t + h + pad };
            float covered = 0.0f;
            for (const auto& o : taken) {
                const float ox = std::min(padded.r, o.r) - std::max(padded.l, o.l);
                const float oy = std::min(padded.b, o.b) - std::max(padded.t, o.t);
                if (ox > 0.0f && oy > 0.0f) covered += ox * oy;
            }
            // Text over text is far worse than text over lights.
            const float cost = covered / (h * h) * 1000.0f + (float)lights.Count(padded);
            if (cost < bestCost) {
                bestCost = cost;
                best = { l, t, l + w, t + h };
                bestLeader = leader;
            }
            return cost <= 0.0f;
        };

        bool clear = tryAt(cx, cy + reachY, false) || tryAt(cx, cy - reachY, false) || tryAt(cx, cy, false) ||
                     tryAt(cx + reachX, cy, false) || tryAt(cx - reachX, cy, false);
        for (int ring = 1; ring <= RINGS && !clear; ++ring) {
            const float out = h * 0.75f * (float)ring;
            for (int d = 0; d < DIRECTIONS && !clear; ++d) {
                const float angle = 6.2831853f * (float)d / (float)DIRECTIONS;
                clear = tryAt(cx + std::sin(angle) * (reachX + out), cy + std::cos(angle) * (reachY + out), true);
            }
        }
        taken.push_back(best);

        ModelLabelPlacement& p = res[i];
        p.placed = true;
        p.x = best.l;
        p.y = best.t;
        p.leader = bestLeader;
        float nearest = BIG;
        for (const auto& [x, y] : in[i].points) {
            if (!onPage(x, y)) continue;
            const float dx = x - std::clamp(x, best.l, best.r);
            const float dy = y - std::clamp(y, best.t, best.b);
            const float d = dx * dx + dy * dy;
            if (d < nearest) {
                nearest = d;
                p.anchorX = x;
                p.anchorY = y;
            }
        }
    }
    return res;
}

} // namespace xlnodelabels
