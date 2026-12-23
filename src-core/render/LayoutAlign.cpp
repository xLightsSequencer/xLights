/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/
#include "render/LayoutAlign.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <tuple>
#include <utility>

#include "graphics/xlGraphicsAccumulators.h"
#include "graphics/xlGraphicsContext.h"
#include "models/BaseObject.h"
#include "models/DMX/DmxModel.h"
#include "models/Model.h"
#include "models/ModelScreenLocation.h"
#include "render/ViewCube.h"
#include "render/ViewpointMgr.h"

namespace LayoutAlign {

namespace {
const xlColor GUIDE_COLOR(255, 0, 200);
const xlColor GRID_MINOR(110, 110, 110, 90);
const xlColor GRID_MAJOR(130, 130, 130, 150);
const xlColor GRID_ORIGIN(190, 190, 190, 210);

constexpr float MIN_GRID_PIXELS = 14.0f;

// In a big layout some model lines up with almost any spot, so only the
// closest few can catch a drag.
constexpr size_t MAX_SNAP_MODELS = 8;

// Edges line up with edges and centres with centres.
struct Match {
    float moving;
    float other;
};
std::array<Match, 5> Matches(const Box& m, const Box& o, int axis) {
    return { { { m.lo[axis], o.lo[axis] },
               { m.hi[axis], o.hi[axis] },
               { (m.lo[axis] + m.hi[axis]) * 0.5f, (o.lo[axis] + o.hi[axis]) * 0.5f },
               { m.lo[axis], o.hi[axis] },
               { m.hi[axis], o.lo[axis] } } };
}

float Gap(const Box& a, const Box& b) {
    return glm::length(glm::max(glm::max(a.lo - b.hi, b.lo - a.hi), glm::vec3(0.0f)));
}
} // namespace

Box BoxOf(BaseObject& object) {
    Box box;
    auto* m = dynamic_cast<Model*>(&object);
    auto& loc = object.GetBaseObjectScreenLocation();
    if (m != nullptr && dynamic_cast<DmxModel*>(m) == nullptr) {
        std::vector<std::tuple<float, float, float>> pts;
        const int count = (int)m->GetNodeCount();
        for (int n = 0; n < count; n++) {
            pts.clear();
            m->GetNode3DScreenCoords(n, pts);
            for (auto [x, y, z] : pts) {
                loc.TranslatePoint(x, y, z);
                box.Add(glm::vec3(x, y, z));
            }
        }
        if (box.Valid() && box.lo != box.hi) {
            return box;
        }
    }
    box = Box();
    box.Add(glm::vec3(loc.GetLeft(), loc.GetBottom(), loc.GetFront()));
    box.Add(glm::vec3(loc.GetRight(), loc.GetTop(), loc.GetBack()));
    return box;
}

float WorldPerPixel(const glm::mat4& projView, const glm::vec3& at, float windowH) {
    const float w = (projView * glm::vec4(at, 1.0f)).w;
    const float perUnit = glm::length(glm::vec3(projView[0][1], projView[1][1], projView[2][1])) * windowH * 0.5f;
    return w > 0.0f && perUnit > 0.0f ? w / perUnit : 0.0f;
}

glm::vec3 ViewDirection(const glm::mat4& projView) {
    const glm::mat4 inv = glm::inverse(projView);
    const glm::vec4 a = inv * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
    const glm::vec4 b = inv * glm::vec4(0.0f, 0.0f, 0.5f, 1.0f);
    const glm::vec3 d = glm::vec3(b) / b.w - glm::vec3(a) / a.w;
    const float len = glm::length(d);
    return len > 0.0f ? d / len : glm::vec3(0.0f, 0.0f, -1.0f);
}

void Snapper::Begin(const Box& moving, std::vector<Box> others, const glm::vec3& anchor) {
    End();
    _active = true;
    _moving = moving;
    _others = std::move(others);
    _anchor = anchor;
}

void Snapper::End() {
    _active = false;
    _others.clear();
    _near.clear();
    _guides.clear();
    _raw = glm::vec3(0.0f);
    _applied = glm::vec3(0.0f);
}

glm::vec3 Snapper::Find(const glm::vec3& moved, const Options& o) {
    _guides.clear();
    glm::vec3 offset(0.0f);
    if (!_active) {
        return offset;
    }
    Box at = _moving;
    at.lo += moved;
    at.hi += moved;
    _near.clear();
    if (o.toModels && _moving.Valid()) {
        for (const auto& other : _others) {
            _near.push_back({ Gap(at, other), &other });
        }
        const size_t keep = std::min(_near.size(), MAX_SNAP_MODELS);
        std::partial_sort(_near.begin(), _near.begin() + keep, _near.end(),
                          [](const Near& a, const Near& b) { return a.gap < b.gap; });
        _near.resize(keep);
    }
    glm::bvec3 onModel(false);
    for (int axis = 0; axis < 3; axis++) {
        if (!o.axes[axis]) {
            continue;
        }
        // The closest model that lines up wins, by whichever edge is nearest
        float gap = 0.0f;
        for (const auto& n : _near) {
            if (onModel[axis] && n.gap > gap) {
                break;
            }
            for (const auto& m : Matches(at, *n.box, axis)) {
                const float d = m.other - m.moving;
                if (std::fabs(d) < (onModel[axis] ? std::fabs(offset[axis]) : o.tolerance)) {
                    offset[axis] = d;
                    onModel[axis] = true;
                    gap = n.gap;
                }
            }
        }
        if (!onModel[axis] && o.gridSpacing > 0.0f) {
            const float to = _anchor[axis] + moved[axis];
            offset[axis] = std::round(to / o.gridSpacing) * o.gridSpacing - to;
        }
    }
    at.lo += offset;
    at.hi += offset;
    for (int axis = 0; axis < 3; axis++) {
        if (onModel[axis]) {
            AddGuides(at, axis, o);
        }
    }
    return offset;
}

void Snapper::AddGuides(const Box& at, int axis, const Options& o) {
    // Along the axis that shows best, then across to a box at another depth
    int along = (axis + 1) % 3;
    int across = (axis + 2) % 3;
    if (std::fabs(o.viewDirection[along]) > std::fabs(o.viewDirection[across])) {
        std::swap(along, across);
    }
    const float same = o.tolerance * 0.02f;
    std::vector<float> done;
    for (int pass = 0; pass < 3; pass++) {
        const float mine = pass == 0 ? at.lo[axis] : (pass == 1 ? at.hi[axis] : at.Center()[axis]);
        const Box* nearest = nullptr;
        for (const auto& n : _near) {
            for (const auto& m : Matches(at, *n.box, axis)) {
                if (nearest == nullptr && m.moving == mine && std::fabs(m.other - m.moving) <= same) {
                    nearest = n.box;
                }
            }
        }
        if (nearest == nullptr || std::any_of(done.begin(), done.end(), [&](float d) { return std::fabs(d - mine) <= same; })) {
            continue;
        }
        done.push_back(mine);
        Guide g;
        g.from[axis] = g.to[axis] = mine;
        g.from[across] = g.to[across] = at.Center()[across];
        g.from[along] = std::min(at.lo[along], nearest->lo[along]);
        g.to[along] = std::max(at.hi[along], nearest->hi[along]);
        _guides.push_back(g);
        const float depth = nearest->Center()[across];
        if (std::fabs(o.viewDirection[across]) < 0.999f && std::fabs(depth - g.from[across]) > same) {
            Guide c;
            c.from[axis] = c.to[axis] = mine;
            c.from[along] = c.to[along] = nearest->Center()[along];
            c.from[across] = g.from[across];
            c.to[across] = depth;
            _guides.push_back(c);
        }
    }
}

glm::vec3 Snapper::Step(const glm::vec3& delta, const Options& o) {
    if (!_active) {
        return delta;
    }
    _raw += delta;
    const glm::vec3 target = _raw + Find(_raw, o);
    const glm::vec3 step = target - _applied;
    _applied = target;
    return step;
}

handles::UpdateResult UpdateSnapped(handles::DragSession& session, const handles::WorldRay& ray, handles::Modifier mods,
                                    Snapper& snapper, Options o,
                                    const std::function<void(const handles::SnapSubject&)>& begin) {
    const auto subject = session.GetSnapSubject();
    if (!subject || !o.Enabled()) {
        snapper.ClearGuides();
        return session.Update(ray, mods);
    }
    if (!snapper.Active()) {
        begin(*subject);
    }
    const auto unsnapped = session.Update(ray, mods);
    const glm::vec3 at = session.GetSnapSubject()->point;
    for (int i = 0; i < 3; i++) {
        o.axes[i] = o.axes[i] && subject->axes[i];
    }
    const glm::vec3 offset = snapper.Find(at - snapper.Anchor(), o);
    if (offset == glm::vec3(0.0f)) {
        return unsnapped;
    }
    // The drag plane holds the drag axis, so the ray moved along that axis
    // moves the result by exactly as much.
    handles::WorldRay shifted = ray;
    shifted.origin += offset;
    const auto snapped = session.Update(shifted, mods);
    if (glm::length(session.GetSnapSubject()->point - (at + offset)) > std::max(o.tolerance, o.gridSpacing) * 0.02f + 0.01f) {
        snapper.ClearGuides(); // the session limited the move
    }
    return std::max(unsnapped, snapped);
}

void DrawGuides(xlGraphicsContext* ctx, const glm::mat4& projView, float windowW, float windowH, bool is3d,
                float lineWidth, const std::vector<Guide>& guides) {
    if (ctx == nullptr || guides.empty() || windowW <= 0.0f || windowH <= 0.0f) {
        return;
    }
    std::unique_ptr<xlVertexColorAccumulator> va(ctx->createVertexColorAccumulator());
    auto line = [&](const glm::vec2& a, const glm::vec2& b, float width) {
        const glm::vec2 d = b - a;
        const float len = glm::length(d);
        if (!(len > 0.0f)) {
            return;
        }
        const glm::vec2 side = glm::vec2(-d.y, d.x) * (width * 0.5f / len);
        const glm::vec2 q[] = { a + side, b + side, b - side, a - side };
        for (int i : { 0, 1, 2, 0, 2, 3 }) {
            va->AddVertex(q[i].x, q[i].y, 0.0f, GUIDE_COLOR);
        }
    };
    if (!is3d) {
        for (const auto& g : guides) {
            line(glm::vec2(g.from), glm::vec2(g.to), lineWidth * WorldPerPixel(projView, g.from, windowH));
        }
        if (va->getCount() > 0) {
            ctx->drawTriangles(va.get());
        }
        return;
    }
    for (const auto& g : guides) {
        const glm::vec4 a = projView * glm::vec4(g.from, 1.0f);
        const glm::vec4 b = projView * glm::vec4(g.to, 1.0f);
        if (a.w <= 0.0f || b.w <= 0.0f) {
            continue; // behind the camera
        }
        auto window = [&](const glm::vec4& c) {
            return glm::vec2((c.x / c.w * 0.5f + 0.5f) * windowW, (0.5f - c.y / c.w * 0.5f) * windowH);
        };
        line(window(a), window(b), lineWidth);
    }
    if (va->getCount() == 0) {
        return;
    }
    ctx->PushMatrix();
    ctx->ApplyMatrix(ViewCube::WindowOverlay(projView, windowW, windowH));
    ctx->drawTriangles(va.get());
    ctx->PopMatrix();
}

std::vector<GridLine> ViewGrid(const PreviewCamera& camera, const glm::mat4& projView, float windowW, float windowH,
                               float spacing) {
    std::vector<GridLine> lines;
    if (!camera.GetIs3D() || !camera.IsOrthographic() || !(spacing > 0.0f) || windowW <= 0.0f || windowH <= 0.0f) {
        return lines;
    }
    const glm::vec3 dir = ViewDirection(projView);
    int facing = -1;
    for (int i = 0; i < 3; i++) {
        if (std::fabs(dir[i]) > 0.9999f) {
            facing = i;
        }
    }
    if (facing < 0) {
        return lines;
    }
    const float perPixel = WorldPerPixel(projView, glm::vec3(0.0f), windowH);
    if (!(perPixel > 0.0f)) {
        return lines;
    }
    float step = spacing;
    for (int i = 0; step / perPixel < MIN_GRID_PIXELS && i < 30; i++) {
        step *= i % 3 == 1 ? 2.5f : 2.0f; // 1, 2, 5, 10...
    }

    // Almost at the far plane, so everything in the scene covers it
    const glm::mat4 inv = glm::inverse(projView);
    Box seen;
    for (const glm::vec2 c : { glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1) }) {
        const glm::vec4 p = inv * glm::vec4(c, 0.98f, 1.0f);
        seen.Add(glm::vec3(p) / p.w);
    }
    const float depth = seen.Center()[facing];
    for (int axis = 0; axis < 3; axis++) {
        if (axis == facing) {
            continue;
        }
        const int along = 3 - facing - axis;
        const float first = std::ceil(seen.lo[axis] / step);
        const float last = std::floor(seen.hi[axis] / step);
        if (!(last - first < 10000.0f)) {
            continue;
        }
        for (float i = first; i <= last; i += 1.0f) {
            GridLine l;
            l.from[facing] = l.to[facing] = depth;
            l.from[axis] = l.to[axis] = i * step;
            l.from[along] = seen.lo[along];
            l.to[along] = seen.hi[along];
            l.origin = i == 0.0f;
            l.major = std::fmod(i, 5.0f) == 0.0f;
            lines.push_back(l);
        }
    }
    return lines;
}

void DrawViewGrid(xlGraphicsContext* ctx, const std::vector<GridLine>& lines) {
    if (ctx == nullptr || lines.empty()) {
        return;
    }
    std::unique_ptr<xlVertexColorAccumulator> va(ctx->createVertexColorAccumulator());
    va->PreAlloc((unsigned int)lines.size() * 2);
    for (const auto& l : lines) {
        const xlColor& c = l.origin ? GRID_ORIGIN : (l.major ? GRID_MAJOR : GRID_MINOR);
        va->AddVertex(l.from.x, l.from.y, l.from.z, c);
        va->AddVertex(l.to.x, l.to.y, l.to.z, c);
    }
    ctx->enableBlending();
    ctx->drawLines(va.get());
}

} // namespace LayoutAlign
