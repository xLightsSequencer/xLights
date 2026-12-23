/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "render/ViewCube.h"

#include <algorithm>
#include <cmath>
#include <memory>

#include <glm/gtc/matrix_transform.hpp>

#include "graphics/xlFontInfo.h"
#include "graphics/xlGraphicsAccumulators.h"
#include "graphics/xlGraphicsContext.h"
#include "render/CameraNavigation.h"
#include "render/ViewpointMgr.h"

namespace ViewCube {

namespace {

// Half width of a flat face on a cube of half width 1; the rest is the bevel.
constexpr float FACE = 0.68f;
constexpr float VISIBLE_EPSILON = 0.01f;

constexpr float AXIS_ORIGIN = -1.15f;
constexpr float AXIS_TIP = 1.45f;
constexpr float AXIS_LABEL = 1.75f;
// Half edges from the centre to the furthest thing drawn, an axis label.
constexpr float EXTENT = 2.6f;

constexpr float FACE_TEXT_HEIGHT = 0.62f;
constexpr float FACE_TEXT_MAX_WIDTH = 1.2f;
constexpr float AXIS_TEXT_HEIGHT = 0.6f;

// Drawn back to front. The scene matrix is only cancelled to within rounding,
// so each layer is a clear step nearer instead of relying on equal depths.
constexpr float LAYER_BACK_AXES = 0.0f;
constexpr float LAYER_CUBE = 1.0f;
constexpr float LAYER_TEXT = 2.0f;
constexpr float LAYER_FRONT_AXES = 3.0f;

const xlColor HIGHLIGHT(92, 108, 255);
const xlColor FACE_COLOR(72, 72, 76);
const xlColor EDGE_COLOR(112, 112, 118);
const xlColor CORNER_COLOR(92, 92, 98);
const xlColor TEXT_COLOR(235, 235, 235);

int NonZero(const Region& r) {
    return (r.x != 0) + (r.y != 0) + (r.z != 0);
}

glm::mat3 Rotation(const Angles& a) {
    glm::mat4 m = glm::rotate(glm::mat4(1.0f), glm::radians(a.x), glm::vec3(1.0f, 0.0f, 0.0f));
    m = glm::rotate(m, glm::radians(a.y), glm::vec3(0.0f, 1.0f, 0.0f));
    m = glm::rotate(m, glm::radians(a.z), glm::vec3(0.0f, 0.0f, 1.0f));
    return glm::mat3(m);
}

glm::vec2 ToWindow(const glm::mat3& rot, const Placement& p, const glm::vec3& v) {
    const glm::vec3 r = rot * v;
    return { p.centerX + r.x * p.halfEdge, p.centerY - r.y * p.halfEdge };
}

// Corners of a side in order round its outline, on the cube of half width 1.
std::vector<glm::vec3> Outline(const Region& r) {
    const glm::ivec3 d(r.x, r.y, r.z);
    std::vector<glm::vec3> pts;
    switch (NonZero(r)) {
    case 1: {
        const int n = d.x ? 0 : (d.y ? 1 : 2);
        const int u = (n + 1) % 3;
        const int v = (n + 2) % 3;
        const float su[] = { -FACE, FACE, FACE, -FACE };
        const float sv[] = { -FACE, -FACE, FACE, FACE };
        for (int i = 0; i < 4; i++) {
            glm::vec3 pt(0.0f);
            pt[n] = (float)d[n];
            pt[u] = su[i];
            pt[v] = sv[i];
            pts.push_back(pt);
        }
        break;
    }
    case 2: {
        const int along = !d.x ? 0 : (!d.y ? 1 : 2);
        const int a = (along + 1) % 3;
        const int b = (along + 2) % 3;
        const float sl[] = { -FACE, FACE, FACE, -FACE };
        for (int i = 0; i < 4; i++) {
            glm::vec3 pt(0.0f);
            pt[along] = sl[i];
            pt[a] = d[a] * (i < 2 ? 1.0f : FACE);
            pt[b] = d[b] * (i < 2 ? FACE : 1.0f);
            pts.push_back(pt);
        }
        break;
    }
    case 3:
        for (int i = 0; i < 3; i++) {
            glm::vec3 pt(d.x * FACE, d.y * FACE, d.z * FACE);
            pt[i] = (float)d[i];
            pts.push_back(pt);
        }
        break;
    default:
        break;
    }
    return pts;
}

// The directions a face's label reads along and stands up along.
void LabelAxes(const Region& face, glm::vec3& right, glm::vec3& up) {
    if (face.y != 0) {
        right = { 1.0f, 0.0f, 0.0f };
        up = { 0.0f, 0.0f, face.y > 0 ? -1.0f : 1.0f };
    } else {
        up = { 0.0f, 1.0f, 0.0f };
        right = glm::cross(up, glm::vec3(face.x, face.y, face.z));
    }
}

// Collects the quads of a string so they can be laid on a face of the cube.
class TextQuads : public xlVertexTextureAccumulator {
public:
    struct Vertex {
        float x, y, tx, ty;
    };

    TextQuads(const xlFontInfo& font, const std::string& text) {
        font.populate(*this, 0.0f, 0.0f, text);
        if (vertices.empty()) {
            return;
        }
        glm::vec2 lo(vertices[0].x, vertices[0].y);
        glm::vec2 hi = lo;
        for (const auto& v : vertices) {
            lo = glm::min(lo, glm::vec2(v.x, v.y));
            hi = glm::max(hi, glm::vec2(v.x, v.y));
        }
        size = hi - lo;
        const glm::vec2 mid = (lo + hi) * 0.5f;
        for (auto& v : vertices) {
            v.x -= mid.x;
            v.y -= mid.y;
        }
    }

    using xlVertexTextureAccumulator::AddVertex;
    void AddVertex(float x, float y, float, float tx, float ty) override { vertices.push_back({ x, y, tx, ty }); }
    uint32_t getCount() override { return (uint32_t)vertices.size(); }

    std::vector<Vertex> vertices; // centred on 0,0 with y down
    glm::vec2 size{ 0.0f };
};

// The same size for every face, so the longest name decides it.
float FaceTextScale(const xlFontInfo& font) {
    float scale = 0.0f;
    for (const auto& r : Regions()) {
        const std::string name = FaceName(r);
        if (name.empty()) {
            continue;
        }
        const TextQuads q(font, name);
        if (q.size.x <= 0.0f || q.size.y <= 0.0f) {
            continue;
        }
        const float s = std::min(FACE_TEXT_HEIGHT / q.size.y, FACE_TEXT_MAX_WIDTH / q.size.x);
        scale = scale == 0.0f ? s : std::min(scale, s);
    }
    return scale;
}

xlColor Shade(const xlColor& c, float facing) {
    const float f = 0.7f + 0.3f * std::clamp(facing, 0.0f, 1.0f);
    return xlColor((uint8_t)(c.red * f), (uint8_t)(c.green * f), (uint8_t)(c.blue * f));
}

struct Axis {
    glm::vec3 from;
    glm::vec3 to;
    glm::vec3 label;
    xlColor color;
    const char* name;
    bool inFront;
};

std::vector<Axis> Axes(const glm::mat3& rot) {
    // Same hues as the move/rotate handles, lightened to read on black.
    const xlColor colors[] = { xlColor(232, 92, 76), xlColor(88, 200, 96), xlColor(92, 132, 255) };
    const char* names[] = { "X", "Y", "Z" };
    std::vector<Axis> axes;
    for (int i = 0; i < 3; i++) {
        Axis a;
        a.from = glm::vec3(AXIS_ORIGIN);
        a.to = a.from;
        a.to[i] = AXIS_TIP;
        a.label = a.from;
        a.label[i] = AXIS_LABEL;
        a.color = colors[i];
        a.name = names[i];
        // The line runs just outside two of the cube's faces, so it is in front
        // of the cube exactly when the viewer can see one of those.
        a.inFront = false;
        for (int j = 0; j < 3; j++) {
            if (j != i && -rot[j].z > 0.0f) {
                a.inFront = true;
            }
        }
        axes.push_back(a);
    }
    return axes;
}

void AddLine(xlVertexColorAccumulator& acc, const glm::vec2& a, const glm::vec2& b, float width, float layer, const xlColor& c) {
    const glm::vec2 d = b - a;
    const float len = glm::length(d);
    if (len < 0.01f) {
        return;
    }
    const glm::vec2 n = glm::vec2(-d.y, d.x) * (width * 0.5f / len);
    const glm::vec2 q[] = { a + n, b + n, b - n, a - n };
    for (int i : { 0, 1, 2, 0, 2, 3 }) {
        acc.AddVertex(q[i].x, q[i].y, layer, c);
    }
}

// Window units (y down) to what ctx's current scene matrix, projView, expects.
glm::mat4 WindowOverlay(const glm::mat4& projView, float windowW, float windowH) {
    // In double: the scene matrix carries the camera distance, which would
    // otherwise swamp the few digits that place a pixel.
    const glm::dmat4 toWindow = glm::translate(glm::dmat4(1.0), glm::dvec3(0.0, 0.0, 0.06)) *
                                glm::ortho(0.0, (double)windowW, (double)windowH, 0.0, -100.0, 100.0);
    return glm::mat4(glm::inverse(glm::dmat4(projView)) * toWindow);
}

} // namespace

const std::vector<Region>& Regions() {
    static const std::vector<Region> regions = [] {
        std::vector<Region> v;
        for (int kind = 1; kind <= 3; kind++) {
            for (int x = -1; x <= 1; x++) {
                for (int y = -1; y <= 1; y++) {
                    for (int z = -1; z <= 1; z++) {
                        const Region r{ x, y, z };
                        if (NonZero(r) == kind) {
                            v.push_back(r);
                        }
                    }
                }
            }
        }
        return v;
    }();
    return regions;
}

int RegionIndex(const Region& r) {
    const auto& all = Regions();
    const auto it = std::find(all.begin(), all.end(), r);
    return it == all.end() ? -1 : (int)(it - all.begin());
}

std::string FaceName(const Region& r) {
    if (NonZero(r) != 1) {
        return "";
    }
    if (r.x != 0) {
        return r.x > 0 ? "Right" : "Left";
    }
    if (r.y != 0) {
        return r.y > 0 ? "Top" : "Bottom";
    }
    return r.z > 0 ? "Front" : "Back";
}

std::optional<Placement> Place(float windowW, float windowH, float halfEdge, Corner corner) {
    const float extent = halfEdge * EXTENT;
    if (halfEdge <= 0.0f || windowW < extent * 4.0f || windowH < extent * 3.0f) {
        return std::nullopt;
    }
    Placement p;
    p.halfEdge = halfEdge;
    p.centerX = corner == Corner::TOP_RIGHT ? windowW - extent : extent;
    p.centerY = corner == Corner::TOP_RIGHT ? extent : windowH - extent;
    return p;
}

Rect ProjectionButton(const Placement& p) {
    const float w = p.halfEdge * 3.8f;
    return { p.centerX - w * 0.5f, p.centerY + p.halfEdge * EXTENT, w, p.halfEdge * 0.75f };
}

std::vector<Polygon> VisiblePolygons(const Angles& camera, const Placement& p) {
    const glm::mat3 rot = Rotation(camera);
    std::vector<Polygon> out;
    for (const auto& r : Regions()) {
        const float facing = (rot * glm::normalize(glm::vec3(r.x, r.y, r.z))).z;
        if (facing <= VISIBLE_EPSILON) {
            continue;
        }
        Polygon poly;
        poly.region = r;
        poly.facing = facing;
        for (const auto& v : Outline(r)) {
            poly.points.push_back(ToWindow(rot, p, v));
        }
        out.push_back(std::move(poly));
    }
    return out;
}

std::optional<Region> HitTest(const Angles& camera, const Placement& p, float x, float y) {
    // Nothing on the cube is further out than this, so most mouse moves stop here.
    const float reach = p.halfEdge * 1.75f;
    if (std::fabs(x - p.centerX) > reach || std::fabs(y - p.centerY) > reach) {
        return std::nullopt;
    }
    for (const auto& poly : VisiblePolygons(camera, p)) {
        bool pos = false;
        bool neg = false;
        for (size_t i = 0; i < poly.points.size(); i++) {
            const glm::vec2& a = poly.points[i];
            const glm::vec2& b = poly.points[(i + 1) % poly.points.size()];
            const float side = (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x);
            pos |= side > 0.0f;
            neg |= side < 0.0f;
        }
        if (!(pos && neg)) {
            return poly.region;
        }
    }
    return std::nullopt;
}

Angles AnglesFor(const Region& r) {
    const float x = (float)r.x;
    const float y = (float)r.y;
    const float z = (float)r.z;
    const float level = std::sqrt(x * x + z * z);
    Angles a;
    a.x = std::round(glm::degrees(std::atan2(y, level)));
    // Straight up or down has no heading of its own; put the front at the bottom.
    a.y = level > 0.0f ? std::round(glm::degrees(std::atan2(-x, z))) : 0.0f;
    if (a.x < 0.0f) {
        a.x += 360.0f;
    }
    if (a.y < 0.0f) {
        a.y += 360.0f;
    }
    return a;
}

Angles Interpolate(const Angles& from, const Angles& to, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    const float e = t * t * (3.0f - 2.0f * t);
    auto turn = [e](float a, float b) {
        float d = std::fmod(b - a, 360.0f);
        if (d > 180.0f) {
            d -= 360.0f;
        } else if (d < -180.0f) {
            d += 360.0f;
        }
        const float v = std::fmod(a + d * e, 360.0f);
        return v < 0.0f ? v + 360.0f : v;
    };
    if (t >= 1.0f) {
        return to;
    }
    return { turn(from.x, to.x), turn(from.y, to.y), turn(from.z, to.z) };
}

Turn::View Turn::Read(const PreviewCamera& camera) {
    return { { camera.GetAngleX(), camera.GetAngleY(), camera.GetAngleZ() },
             { camera.GetPanX(), camera.GetPanY(), camera.GetPanZ() },
             camera.GetZoom() };
}

void Turn::Start(const PreviewCamera& camera, const Region& region, const std::optional<Bounds>& frame, float aspect) {
    _from = Read(camera);
    _last = _from;
    _to = _from;
    _to.angles = AnglesFor(region);
    _frame = frame.has_value();
    if (_frame) {
        const auto f = CameraNavigation::FrameBounds3D(frame->lo, frame->hi,
                                                       glm::vec3(camera.GetPosX(), camera.GetPosY(), camera.GetPosZ()),
                                                       camera.GetDistance(), aspect);
        _to.pan = f.pan;
        _to.zoom = f.zoom;
    }
}

Turn::State Turn::Step(PreviewCamera& camera, float ms) {
    const View now = Read(camera);
    if (now.angles.x != _last.angles.x || now.angles.y != _last.angles.y || now.angles.z != _last.angles.z) {
        return State::INTERRUPTED;
    }
    if (_frame && (now.pan != _last.pan || now.zoom != _last.zoom)) {
        return State::INTERRUPTED;
    }
    const float t = std::clamp(ms / (float)ANIMATION_MS, 0.0f, 1.0f);
    const Angles a = Interpolate(_from.angles, _to.angles, t);
    camera.SetAngleX(a.x);
    camera.SetAngleY(a.y);
    camera.SetAngleZ(a.z);
    if (_frame) {
        const float e = t * t * (3.0f - 2.0f * t);
        const glm::vec3 pan = t >= 1.0f ? _to.pan : _from.pan + (_to.pan - _from.pan) * e;
        // By ratio, so zooming in and out look equally quick all the way.
        const bool byRatio = t < 1.0f && _from.zoom > 0.0f;
        camera.SetPanX(pan.x);
        camera.SetPanY(pan.y);
        camera.SetPanZ(pan.z);
        camera.SetZoom(byRatio ? _from.zoom * std::pow(_to.zoom / _from.zoom, e) : _to.zoom);
    }
    _last = Read(camera);
    return t < 1.0f ? State::MOVING : State::ARRIVED;
}

void Draw(xlGraphicsContext* ctx, const glm::mat4& projView, float windowW, float windowH,
          const Angles& camera, const Placement& p, const std::optional<Region>& highlight,
          xlTexture* fontTexture) {
    if (ctx == nullptr || windowW <= 0.0f || windowH <= 0.0f) {
        return;
    }
    const glm::mat3 rot = Rotation(camera);
    const float lineWidth = std::max(1.5f, p.halfEdge * 0.075f);
    const auto axes = Axes(rot);

    std::unique_ptr<xlVertexColorAccumulator> solids(ctx->createVertexColorAccumulator());
    auto addAxes = [&](bool inFront, float layer) {
        for (const auto& a : axes) {
            if (a.inFront == inFront) {
                AddLine(*solids, ToWindow(rot, p, a.from), ToWindow(rot, p, a.to), lineWidth, layer, a.color);
            }
        }
    };
    addAxes(false, LAYER_BACK_AXES);
    for (const auto& poly : VisiblePolygons(camera, p)) {
        const int kind = NonZero(poly.region);
        const xlColor c = highlight && *highlight == poly.region
                              ? HIGHLIGHT
                              : Shade(kind == 1 ? FACE_COLOR : (kind == 2 ? EDGE_COLOR : CORNER_COLOR), poly.facing);
        for (size_t i = 2; i < poly.points.size(); i++) {
            for (size_t k : { (size_t)0, i - 1, i }) {
                solids->AddVertex(poly.points[k].x, poly.points[k].y, LAYER_CUBE, c);
            }
        }
    }
    addAxes(true, LAYER_FRONT_AXES);

    ctx->PushMatrix();
    ctx->ApplyMatrix(WindowOverlay(projView, windowW, windowH));
    ctx->enableBlending();
    ctx->drawTriangles(solids.get());

    if (fontTexture != nullptr) {
        const xlFontInfo& font = xlFontInfo::FindFont(FONT_SIZE);
        std::unique_ptr<xlVertexTextureAccumulator> names(ctx->createVertexTextureAccumulator());
        const float scale = FaceTextScale(font);
        for (const auto& r : Regions()) {
            const std::string name = FaceName(r);
            const glm::vec3 normal(r.x, r.y, r.z);
            // Nearly edge-on, a name is only a smear.
            if (name.empty() || (rot * normal).z < 0.15f) {
                continue;
            }
            glm::vec3 right, up;
            LabelAxes(r, right, up);
            for (const auto& v : TextQuads(font, name).vertices) {
                const glm::vec2 w = ToWindow(rot, p, normal + right * (v.x * scale) - up * (v.y * scale));
                names->AddVertex(w.x, w.y, LAYER_TEXT, v.tx, v.ty);
            }
        }
        if (names->getCount() > 0) {
            ctx->drawTexture(names.get(), fontTexture, TEXT_COLOR);
        }
        for (const auto& a : axes) {
            const TextQuads q(font, a.name);
            if (q.size.y <= 0.0f) {
                continue;
            }
            const float s = AXIS_TEXT_HEIGHT * p.halfEdge / q.size.y;
            const glm::vec2 c = ToWindow(rot, p, a.label);
            std::unique_ptr<xlVertexTextureAccumulator> letter(ctx->createVertexTextureAccumulator());
            for (const auto& v : q.vertices) {
                letter->AddVertex(c.x + v.x * s, c.y + v.y * s, a.inFront ? LAYER_FRONT_AXES : LAYER_BACK_AXES, v.tx, v.ty);
            }
            ctx->drawTexture(letter.get(), fontTexture, a.color);
        }
    }
    ctx->PopMatrix();
}

void DrawProjectionButton(xlGraphicsContext* ctx, const glm::mat4& projView, float windowW, float windowH,
                          const Placement& p, bool orthographic, bool highlight, xlTexture* fontTexture) {
    if (ctx == nullptr || fontTexture == nullptr || windowW <= 0.0f || windowH <= 0.0f) {
        return;
    }
    const TextQuads text(xlFontInfo::FindFont(FONT_SIZE), orthographic ? "Orthographic" : "Perspective");
    if (text.size.x <= 0.0f || text.size.y <= 0.0f) {
        return;
    }
    const Rect r = ProjectionButton(p);
    std::unique_ptr<xlVertexColorAccumulator> back(ctx->createVertexColorAccumulator());
    const glm::vec2 q[] = { { r.x, r.y }, { r.x + r.w, r.y }, { r.x + r.w, r.y + r.h }, { r.x, r.y + r.h } };
    for (int i : { 0, 1, 2, 0, 2, 3 }) {
        back->AddVertex(q[i].x, q[i].y, LAYER_CUBE, highlight ? HIGHLIGHT : FACE_COLOR);
    }
    const float s = std::min(r.h * 0.8f / text.size.y, r.w * 0.9f / text.size.x);
    std::unique_ptr<xlVertexTextureAccumulator> name(ctx->createVertexTextureAccumulator());
    for (const auto& v : text.vertices) {
        name->AddVertex(r.x + r.w * 0.5f + v.x * s, r.y + r.h * 0.5f + v.y * s, LAYER_TEXT, v.tx, v.ty);
    }
    ctx->PushMatrix();
    ctx->ApplyMatrix(WindowOverlay(projView, windowW, windowH));
    ctx->enableBlending();
    ctx->drawTriangles(back.get());
    ctx->drawTexture(name.get(), fontTexture, TEXT_COLOR);
    ctx->PopMatrix();
}

} // namespace ViewCube
