/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "LayoutRaster.h"

#include "../models/Model.h"
#include "../models/ModelGroup.h"
#include "../models/ModelManager.h"
#include "../models/ModelScreenLocation.h"
#include "OffscreenPreview.h"
#include "SequenceData.h"
#include "ViewpointMgr.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <set>
#include <utility>

namespace {

constexpr int kMaxSide = 4096;
constexpr float kBig = 1e30f;

// One light: its place in the picture (after projection and fitting).
struct Spot {
    float x, y;
    uint32_t node;
};

struct ModelSpots {
    Model* model = nullptr;
    std::vector<Spot> spots;
    xlColor colour;
    int diameter = 1;
};

// Distinct, bright colours for a plain layout picture (golden-ratio hues).
xlColor ModelColour(size_t index) {
    float h = std::fmod(0.13f + 0.61803398875f * (float)index, 1.0f);
    HSVValue hsv(h, 0.75, 1.0);
    return xlColor(hsv);
}

std::vector<Model*> ChosenModels(ModelManager& mm, const LayoutRasterOptions& o) {
    std::vector<Model*> out;
    std::set<Model*> seen;
    auto add = [&](Model* m) {
        if (m != nullptr && m->GetDisplayAs() != DisplayAsType::ModelGroup && seen.insert(m).second) out.push_back(m);
    };
    if (!o.models.empty()) {
        for (const auto& name : o.models) {
            Model* m = mm[name];
            if (m == nullptr) continue;
            if (ModelGroup* g = dynamic_cast<ModelGroup*>(m)) {
                for (Model* member : g->ActiveModels()) {
                    if (ModelGroup* inner = dynamic_cast<ModelGroup*>(member)) {
                        for (Model* x : inner->ActiveModels()) add(x);
                    } else {
                        add(member);
                    }
                }
            } else {
                add(m);
            }
        }
        return out;
    }
    for (auto it = mm.begin(); it != mm.end(); ++it) {
        Model* m = it->second;
        // Groups, and inactive models the preview leaves out, as a group asked for by name does.
        if (m == nullptr || m->GetDisplayAs() == DisplayAsType::ModelGroup || !m->IsDrawnInLayoutPreview()) continue;
        // "All Previews" models show in every preview.
        if (o.layoutGroup == "All Models" || m->GetLayoutGroup() == o.layoutGroup || m->GetLayoutGroup() == "All Previews") add(m);
    }
    return out;
}

const xlColor kOffColour(48, 48, 48);

// Lit lights mix by taking the brighter channel; a lit light covers the dim
// grey of an unlit one rather than mixing with it.
void Blend(xlImage& img, int x, int y, const xlColor& c) {
    if (x < 0 || y < 0 || x >= img.GetWidth() || y >= img.GetHeight()) return;
    uint8_t* p = img.GetData() + ((size_t)y * img.GetWidth() + x) * 4;
    if (p[0] == kOffColour.red && p[1] == kOffColour.green && p[2] == kOffColour.blue) {
        p[0] = p[1] = p[2] = 0;
    }
    p[0] = std::max(p[0], c.red);
    p[1] = std::max(p[1], c.green);
    p[2] = std::max(p[2], c.blue);
    p[3] = 255;
}

void DrawDot(xlImage& img, float cx, float cy, int diameter, const xlColor& c) {
    if (diameter <= 1) {
        Blend(img, (int)std::lround(cx), (int)std::lround(cy), c);
        return;
    }
    const float r = diameter / 2.0f;
    // Clip to the image before converting, so a huge dot can't overflow the
    // loop bounds or walk far outside the picture.
    const float w = (float)img.GetWidth(), h = (float)img.GetHeight();
    const int x0 = (int)std::max(0.0f, std::floor(cx - r)), x1 = (int)std::min(w - 1.0f, std::ceil(cx + r));
    const int y0 = (int)std::max(0.0f, std::floor(cy - r)), y1 = (int)std::min(h - 1.0f, std::ceil(cy + r));
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
            if (dx * dx + dy * dy <= r * r) Blend(img, x, y, c);
        }
    }
}

// A light's place before fitting: world (front view), buffer, or projected.
struct RawSpot {
    float x, y; // y up
    uint32_t node;
    bool visible;
};

} // namespace

struct LayoutRasterizer::Impl {
    std::vector<ModelSpots> models;
    bool showOff = true;

    // For the GPU: the view that puts each light where the dots go.
    LayoutRasterRenderer renderer = LayoutRasterRenderer::Auto;
    OffscreenPreviewView view;
    std::vector<ViewObject*> objects;

    OffscreenPreview* Gpu() { return OffscreenPreview::Shared(); }
    // The frame the GPU drew last; -1 before the first.
    int lastGpuFrame = -1;
};

std::vector<xlColor> ModelFrameColours(Model& model, const SequenceData& data, int frame) {
    std::vector<xlColor> out;
    const uint32_t count = model.GetNodeCount();
    out.reserve(count);
    if (!data.IsValidData() || frame < 0 || (unsigned int)frame >= data.NumFrames()) {
        out.assign(count, xlBLACK);
        return out;
    }
    model.SetNodeColorsFromFrame(data[frame][0], data.NumChannels());
    for (uint32_t n = 0; n < count; ++n) {
        out.push_back(model.GetNodeColor(n));
    }
    return out;
}

namespace {

using Pt = std::pair<float, float>;

// An implicit 2D k-d tree: each range's middle element splits it on x (even
// depths) or y (odd).
void BuildKd(std::vector<Pt>& pts, size_t lo, size_t hi, int depth) {
    if (hi - lo < 2) return;
    const size_t mid = lo + (hi - lo) / 2;
    std::nth_element(pts.begin() + lo, pts.begin() + mid, pts.begin() + hi, [depth](const Pt& a, const Pt& b) {
        return (depth & 1) ? a.second < b.second : a.first < b.first;
    });
    BuildKd(pts, lo, mid, depth + 1);
    BuildKd(pts, mid + 1, hi, depth + 1);
}

// Smallest squared distance from q to a point other than q itself.
void NearestKd(const std::vector<Pt>& pts, size_t lo, size_t hi, int depth, const Pt& q, double& best) {
    if (lo >= hi) return;
    const size_t mid = lo + (hi - lo) / 2;
    const Pt& p = pts[mid];
    const double dx = p.first - q.first, dy = p.second - q.second;
    const double d2 = dx * dx + dy * dy;
    if (d2 > 0 && d2 < best) best = d2;
    const double split = (depth & 1) ? q.second - p.second : q.first - p.first;
    if (split < 0) {
        NearestKd(pts, lo, mid, depth + 1, q, best);
        if (split * split < best) NearestKd(pts, mid + 1, hi, depth + 1, q, best);
    } else {
        NearestKd(pts, mid + 1, hi, depth + 1, q, best);
        if (split * split < best) NearestKd(pts, lo, mid, depth + 1, q, best);
    }
}

} // namespace

int LayoutDotDiameter(std::vector<std::pair<float, float>> pts) {
    // Lights sharing one spot (several per node, or stacked nodes) aren't spacing.
    std::sort(pts.begin(), pts.end());
    pts.erase(std::unique(pts.begin(), pts.end()), pts.end());
    const size_t n = pts.size();
    if (n < 2) return 1;

    // The median distance to the nearest neighbour, over a sample of the lights.
    constexpr size_t kSamples = 2048;
    const size_t stride = std::max<size_t>(1, n / kSamples);
    std::vector<Pt> queries;
    for (size_t i = 0; i < n; i += stride) queries.push_back(pts[i]);
    BuildKd(pts, 0, n, 0);
    std::vector<double> nearest;
    nearest.reserve(queries.size());
    for (const Pt& q : queries) {
        double best = std::numeric_limits<double>::max();
        NearestKd(pts, 0, n, 0, q, best);
        nearest.push_back(std::sqrt(best));
    }
    auto mid = nearest.begin() + nearest.size() / 2;
    std::nth_element(nearest.begin(), mid, nearest.end());
    return std::clamp((int)std::lround(*mid * 0.7), 1, 12);
}

LayoutRasterizer::LayoutRasterizer(ModelManager& mm, const LayoutRasterOptions& o) :
    _impl(std::make_unique<Impl>()) {
    std::vector<Model*> chosen = ChosenModels(mm, o);
    if (chosen.empty()) {
        _error = o.models.empty() ? "No models in the layout group '" + o.layoutGroup + "'." : "None of those models exist.";
        return;
    }
    if (o.bufferView && chosen.size() != 1) {
        _error = "The buffer view shows one model.";
        return;
    }
    const bool is3d = o.camera != nullptr || o.orbit;

    // World positions (and the front-view bounds) first.
    struct WorldModel {
        Model* model;
        std::vector<std::tuple<float, float, float, uint32_t>> pts; // x, y, z, node
    };
    std::vector<WorldModel> world;
    // What the models draw beyond their lights (text and pictures, and in 3D
    // bodies and beams) is framed too, but isn't part of their light boxes. The
    // CPU's dots show no text or pictures, so only the GPU's drawing makes room
    // for those.
    const bool drawsArtwork = !o.bufferView && o.renderer != LayoutRasterRenderer::Cpu && _impl->Gpu() != nullptr;
    std::vector<glm::vec3> extent;
    float minX = kBig, minY = kBig, minZ = kBig, maxX = -kBig, maxY = -kBig, maxZ = -kBig;
    for (Model* m : chosen) {
        WorldModel wm{ m, {} };
        const uint32_t count = m->GetNodeCount();
        if (o.bufferView) {
            for (uint32_t n = 0; n < count; ++n) {
                std::vector<xlPoint> pts;
                m->GetNodeCoords((int)n, pts);
                for (const auto& p : pts) wm.pts.emplace_back((float)p.x, (float)p.y, 0.0f, n);
            }
        } else {
            // Two- and three-point locations (lines, arches...) build the
            // transform TranslatePoint uses here, as the preview does.
            m->GetModelScreenLocation().PrepareToDraw(is3d, false);
            for (uint32_t n = 0; n < count; ++n) {
                std::vector<std::tuple<float, float, float>> pts;
                m->GetNode3DScreenCoords((int)n, pts);
                for (auto [sx, sy, sz] : pts) {
                    m->GetModelScreenLocation().TranslatePoint(sx, sy, sz);
                    wm.pts.emplace_back(sx, sy, sz, n);
                }
            }
            if (!wm.pts.empty()) {
                if (is3d && (drawsArtwork || m->IsDMXModel())) {
                    m->GetPreviewExtent(extent);
                } else if (drawsArtwork) {
                    m->GetArtworkExtent(extent);
                }
            }
        }
        for (const auto& [x, y, z, n] : wm.pts) {
            minX = std::min(minX, x); maxX = std::max(maxX, x);
            minY = std::min(minY, y); maxY = std::max(maxY, y);
            minZ = std::min(minZ, z); maxZ = std::max(maxZ, z);
        }
        world.push_back(std::move(wm));
    }
    if (minX > maxX) {
        _error = "The models have no lights to draw.";
        return;
    }
    _minX = minX; _minY = minY; _maxX = maxX; _maxY = maxY;
    for (const glm::vec3& p : extent) {
        minX = std::min(minX, p.x); maxX = std::max(maxX, p.x);
        minY = std::min(minY, p.y); maxY = std::max(maxY, p.y);
        minZ = std::min(minZ, p.z); maxZ = std::max(maxZ, p.z);
    }

    // Project.
    glm::mat4 viewProj(1.0f);
    bool keepFraming = false;
    std::optional<PreviewCamera> camera; // a copy: the projection asked for isn't the saved camera's
    std::optional<glm::mat4> orthoProj;
    if (o.camera != nullptr) {
        camera.emplace(*o.camera);
        if (o.orthographic) camera->SetOrthographic(*o.orthographic);
        const float aspect = (float)std::max(1, o.cameraAspectW) / (float)std::max(1, o.cameraAspectH);
        viewProj = camera->GetProjectionMatrix(aspect) * camera->GetViewMatrix();
        keepFraming = true;
        _impl->view.angleX = o.camera->GetAngleX();
        _impl->view.angleY = o.camera->GetAngleY();
    } else if (o.orbit) {
        const glm::vec3 centre((minX + maxX) / 2, (minY + maxY) / 2, (minZ + maxZ) / 2);
        const float radius = std::max(1.0f, glm::length(glm::vec3(maxX - minX, maxY - minY, maxZ - minZ)) / 2);
        const float yaw = glm::radians(o.yaw), pitch = glm::radians(std::clamp(o.pitch, -90.0f, 90.0f));
        const glm::vec3 dir(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch));
        // Square to dir, so straight up and straight down work too.
        const glm::vec3 up(-std::sin(yaw) * std::sin(pitch), std::cos(pitch), -std::cos(yaw) * std::sin(pitch));
        const glm::vec3 eye = centre + dir * (radius * 3.0f);
        const glm::mat4 look = glm::lookAt(eye, centre, up);
        // The near and far planes the preview's contexts use, so the GPU view
        // below stays an affine one.
        if (o.orthographic.value_or(false)) {
            // Depth 0..1, as PreviewCamera's; deep enough for terrain and meshes past the lights.
            const float depth = std::max(50000.0f, radius * 4.0f);
            orthoProj = glm::orthoRH_ZO(-radius, radius, -radius, radius, radius * 3.0f - depth, radius * 3.0f + depth);
            viewProj = *orthoProj * look;
        } else {
            viewProj = glm::perspective(glm::radians(45.0f), 1.0f, 1.0f, 200000.0f) * look;
        }
        _impl->view.angleX = o.pitch;
        _impl->view.angleY = o.yaw;
    }
    std::vector<std::vector<RawSpot>> raw(world.size());
    float rx0 = kBig, ry0 = kBig, rx1 = -kBig, ry1 = -kBig;
    for (size_t i = 0; i < world.size(); ++i) {
        for (const auto& [x, y, z, n] : world[i].pts) {
            RawSpot s{ x, y, n, true };
            if (is3d) {
                const glm::vec4 clip = viewProj * glm::vec4(x, y, z, 1.0f);
                if (clip.w <= 0.0f) {
                    s.visible = false; // behind the camera
                } else {
                    s.x = clip.x / clip.w;
                    s.y = clip.y / clip.w;
                    if (keepFraming && (std::abs(s.x) > 1.0f || std::abs(s.y) > 1.0f)) s.visible = false;
                }
            }
            if (s.visible) {
                rx0 = std::min(rx0, s.x); rx1 = std::max(rx1, s.x);
                ry0 = std::min(ry0, s.y); ry1 = std::max(ry1, s.y);
            }
            raw[i].push_back(s);
        }
    }
    for (const glm::vec3& p : extent) {
        const glm::vec4 clip = viewProj * glm::vec4(p, 1.0f);
        if (clip.w <= 0.0f) {
            continue;
        }
        const float x = clip.x / clip.w;
        const float y = clip.y / clip.w;
        rx0 = std::min(rx0, x); rx1 = std::max(rx1, x);
        ry0 = std::min(ry0, y); ry1 = std::max(ry1, y);
    }
    if (keepFraming) {
        rx0 = -1; rx1 = 1; ry0 = -1; ry1 = 1;
    } else if (rx0 > rx1) {
        _error = "No lights are in view.";
        return;
    }
    const float spanX = std::max(rx1 - rx0, keepFraming ? 2.0f : (is3d ? 1e-4f : 1.0f));
    const float spanY = std::max(ry1 - ry0, keepFraming ? 2.0f : (is3d ? 1e-4f : 1.0f));

    _width = std::clamp(o.width > 0 ? o.width : 800, 16, kMaxSide);
    const int margin = keepFraming ? 0 : std::max(8, o.pointSize / 2 + 2); // room for the largest dot
    // With no height asked for, the width sets the scale and the height
    // follows, margins included: a long, flat layout (a row of lights seen
    // from the front) is a thin picture, not a squashed one.
    bool heightFromWidth = false;
    if (o.height > 0) {
        _height = o.height;
    } else if (keepFraming) {
        _height = (int)std::lround(_width * (float)std::max(1, o.cameraAspectH) / (float)std::max(1, o.cameraAspectW));
    } else {
        _height = (int)std::ceil((_width - 2.0f * margin) * (spanY / spanX)) + 2 * margin;
        heightFromWidth = _height <= kMaxSide;
    }
    _height = std::clamp(_height, 16, kMaxSide);

    float scaleX, scaleY;
    if (keepFraming) {
        scaleX = _width / spanX;  // the camera's framing fills the picture
        scaleY = _height / spanY;
    } else if (heightFromWidth) {
        scaleX = scaleY = (_width - 2.0f * margin) / spanX;
    } else {
        scaleX = scaleY = std::min((_width - 2.0f * margin) / spanX, (_height - 2.0f * margin) / spanY);
    }
    const float offX = (_width - spanX * scaleX) / 2.0f;
    const float offY = (_height - spanY * scaleY) / 2.0f;

    // The same placing as a view for the GPU, whose context then applies its
    // own projection: in 2D, picture pixels with y up; in 3D, the fit above
    // done on the clip coordinates, moved back through that projection.
    OffscreenPreviewView& gv = _impl->view;
    gv.width = _width;
    gv.height = _height;
    gv.is3d = is3d && !o.bufferView;
    gv.pointSize = o.pointSize;
    gv.virtualWidth = std::max(1, o.virtualWidth);
    gv.virtualHeight = std::max(1, o.virtualHeight);
    if (!gv.is3d) {
        gv.view = glm::translate(glm::mat4(1.0f), glm::vec3(offX - rx0 * scaleX, _height - offY - ry1 * scaleY, 0.0f)) *
                  glm::scale(glm::mat4(1.0f), glm::vec3(scaleX, scaleY, 1.0f));
        gv.pixelScale = std::min((double)_width / gv.virtualWidth, (double)_height / gv.virtualHeight);
        gv.worldScale = scaleX;
    } else {
        glm::mat4 fit(1.0f); // column-major: fit[col][row]
        fit[0][0] = 2.0f * scaleX / _width;
        fit[3][0] = 2.0f * (offX - rx0 * scaleX) / _width - 1.0f;
        fit[1][1] = 2.0f * scaleY / _height;
        fit[3][1] = 1.0f - 2.0f * (offY + ry1 * scaleY) / _height;
        if (camera && camera->IsOrthographic()) {
            gv.projection = camera->GetProjectionMatrix((float)_width / (float)_height);
        } else if (orthoProj) {
            gv.projection = orthoProj;
        }
        const glm::mat4 proj = gv.projection.value_or(OffscreenPreview::Projection(_width, _height, true));
        gv.view = glm::inverse(proj) * fit * viewProj;
        gv.pixelScale = 1.0;
        // Picture pixels per world unit at the layout's centre (it varies with
        // depth), so pointSize sizes the circle pixel styles, which are drawn
        // in world units: the most a unit step along any axis moves there.
        const glm::mat4 toClip = proj * gv.view;
        const glm::vec3 centre((minX + maxX) / 2, (minY + maxY) / 2, (minZ + maxZ) / 2);
        auto toPixels = [&](const glm::vec3& p) {
            const glm::vec4 c = toClip * glm::vec4(p, 1.0f);
            return glm::vec2(c.x / c.w * _width / 2.0f, c.y / c.w * _height / 2.0f);
        };
        double perUnit = 0.0;
        if ((toClip * glm::vec4(centre, 1.0f)).w > 0.0f) {
            for (int axis = 0; axis < 3; ++axis) {
                glm::vec3 step(0.0f);
                step[axis] = 0.5f;
                perUnit = std::max(perUnit, (double)glm::length(toPixels(centre + step) - toPixels(centre - step)));
            }
        }
        gv.worldScale = perUnit > 0.0 ? perUnit : 1.0;
    }
    _impl->renderer = o.bufferView ? LayoutRasterRenderer::Cpu : o.renderer;
    _impl->objects = o.viewObjects;
    if (_impl->renderer == LayoutRasterRenderer::Gpu && _impl->Gpu() == nullptr) {
        _error = "There is no GPU drawing here; use renderer \"cpu\".";
        _gpuMissing = true;
        return;
    }

    for (size_t i = 0; i < world.size(); ++i) {
        ModelSpots ms;
        ms.model = world[i].model;
        ms.colour = ModelColour(i);
        for (const RawSpot& s : raw[i]) {
            if (!s.visible) continue;
            const float px = offX + (s.x - rx0) * scaleX;
            const float py = offY + (ry1 - s.y) * scaleY; // y up
            ms.spots.push_back({ px, py, s.node });
        }
        if (o.pointSize > 0) {
            ms.diameter = o.pointSize;
        } else {
            std::vector<std::pair<float, float>> pts;
            pts.reserve(ms.spots.size());
            for (const Spot& s : ms.spots) pts.emplace_back(s.x, s.y);
            ms.diameter = LayoutDotDiameter(std::move(pts));
        }
        _impl->models.push_back(std::move(ms));
    }
    _impl->showOff = o.showOff;
}

LayoutRasterizer::~LayoutRasterizer() = default;

bool LayoutRasterizer::Is3D() const {
    return _impl && _impl->view.is3d;
}

double LayoutRasterizer::FrameCost() const {
    if (!_error.empty() || !_impl) return 0;
    const double area = (double)_width * _height;
    double cost = area;
    for (const ModelSpots& ms : _impl->models) {
        const double box = std::min(((double)ms.diameter + 1) * ((double)ms.diameter + 1), area);
        cost += (double)ms.spots.size() * (box + 4) + (double)ms.model->GetNodeCount();
    }
    return cost;
}

void LayoutRasterizer::DrawDots(xlImage& img, bool frameColours, const std::vector<std::vector<xlColor>>& colours) {
    // Unlit first, so lit lights always land on top.
    for (int pass = 0; pass < 2; ++pass) {
        for (size_t i = 0; i < _impl->models.size(); ++i) {
            const ModelSpots& ms = _impl->models[i];
            const int offDiameter = std::max(1, ms.diameter / 2);
            for (const Spot& s : ms.spots) {
                const xlColor c = frameColours ? (s.node < colours[i].size() ? colours[i][s.node] : xlBLACK) : ms.colour;
                const bool on = c.red || c.green || c.blue;
                if (pass == 0 && !on && _impl->showOff) DrawDot(img, s.x, s.y, offDiameter, kOffColour);
                if (pass == 1 && on) DrawDot(img, s.x, s.y, ms.diameter, c);
            }
        }
    }
}

bool LayoutRasterizer::DrawGpu(OffscreenPreview& gpu, const SequenceData* data, int frame, const std::vector<std::vector<xlColor>>& colours,
                               xlImage& img) {
    const bool frameColours = data != nullptr && frame >= 0;
    if (frameColours) {
        for (ModelSpots& ms : _impl->models) {
            StepPreviewFrames(*ms.model, *data, frame, _impl->lastGpuFrame,
                              [&](uint32_t frameTimeMS) { gpu.Advance(*ms.model, frameTimeMS); });
        }
        _impl->lastGpuFrame = frame;
    }
    std::vector<OffscreenPreviewItem> items;
    items.reserve(_impl->models.size());
    for (size_t i = 0; i < _impl->models.size(); ++i) {
        ModelSpots& ms = _impl->models[i];
        items.push_back({ ms.model, frameColours ? nullptr : &ms.colour });
        // ModelFrameColours left the frame's colours on the nodes; unlit ones
        // show dim grey so the layout's shape shows (not on DMX models, whose
        // look follows their channels).
        if (frameColours && _impl->showOff && !ms.model->IsDMXModel()) {
            for (size_t n = 0; n < colours[i].size(); ++n) {
                const xlColor& c = colours[i][n];
                if (!c.red && !c.green && !c.blue) ms.model->SetNodeColor(n, kOffColour);
            }
        }
    }
    const uint32_t frameTime = frameColours ? (uint32_t)frame * std::max(1u, data->FrameTime()) : 0;
    xlImage out;
    const bool ok = gpu.Draw(_impl->view, items, _impl->objects, frameTime, out);
    if (frameColours && _impl->showOff) {
        for (size_t i = 0; i < _impl->models.size(); ++i) {
            ModelSpots& ms = _impl->models[i];
            if (ms.model->IsDMXModel()) continue;
            for (size_t n = 0; n < colours[i].size(); ++n) ms.model->SetNodeColor(n, colours[i][n]);
        }
    }
    if (!ok || out.GetWidth() != img.GetWidth() || out.GetHeight() != img.GetHeight()) return false;
    img = std::move(out);
    if (_impl->view.pointSize == 0) {
        // The size OffscreenPreview::calcPixelSize gives each model's lights.
        size_t small = 0, total = 0;
        for (const ModelSpots& ms : _impl->models) {
            total += ms.spots.size();
            if (ms.model->GetPixelSize() * _impl->view.pixelScale < 1.5) small += ms.spots.size();
        }
        _smallLights = total > 0 && small * 2 > total;
    }
    return true;
}

xlImage LayoutRasterizer::Draw(const SequenceData* data, int frame, std::vector<LayoutRasterModel>* infos) {
    xlImage img(_width, _height);
    if (!_error.empty() || _width <= 0) return img;
    uint8_t* p = img.GetData();
    for (size_t i = 0; i < (size_t)_width * _height; ++i) {
        p[i * 4 + 3] = 255; // opaque black
    }
    const bool frameColours = data != nullptr && frame >= 0;
    std::vector<std::vector<xlColor>> colours(_impl->models.size());
    std::vector<int> lit(_impl->models.size(), 0);
    for (size_t i = 0; i < _impl->models.size(); ++i) {
        if (frameColours) {
            colours[i] = ModelFrameColours(*_impl->models[i].model, *data, frame);
            for (const xlColor& c : colours[i]) {
                if (c.red || c.green || c.blue) ++lit[i];
            }
        }
    }
    _smallLights = false;
    OffscreenPreview* gpu = _impl->renderer == LayoutRasterRenderer::Cpu ? nullptr : _impl->Gpu();
    if (gpu != nullptr && DrawGpu(*gpu, data, frame, colours, img)) {
        _renderer = gpu->BackendName();
    } else {
        // The backend can exist and still not draw (OpenGL with no preview
        // window on screen).
        if (_impl->renderer == LayoutRasterRenderer::Gpu) _gpuFailed = true;
        _renderer = "CPU";
        DrawDots(img, frameColours, colours);
    }
    if (infos != nullptr) {
        infos->clear();
        for (size_t i = 0; i < _impl->models.size(); ++i) {
            const ModelSpots& ms = _impl->models[i];
            LayoutRasterModel info;
            info.name = ms.model->GetName();
            info.colour = ms.colour;
            info.nodes = (int)ms.model->GetNodeCount();
            info.lit = lit[i];
            if (!ms.spots.empty()) {
                float x0 = kBig, y0 = kBig, x1 = -kBig, y1 = -kBig;
                for (const Spot& s : ms.spots) {
                    x0 = std::min(x0, s.x); x1 = std::max(x1, s.x);
                    y0 = std::min(y0, s.y); y1 = std::max(y1, s.y);
                }
                info.x = (int)std::floor(x0);
                info.y = (int)std::floor(y0);
                info.w = (int)std::ceil(x1) - info.x + 1;
                info.h = (int)std::ceil(y1) - info.y + 1;
            }
            infos->push_back(info);
        }
    }
    return img;
}

int StepPreviewFrames(Model& model, const SequenceData& data, int frame, int lastFrame,
                      const std::function<void(uint32_t frameTimeMS)>& advance) {
    const int64_t memoryMs = model.GetPreviewMemoryMs();
    if (memoryMs <= 0) return 0;
    const int frameMs = (int)std::max(1u, data.FrameTime());
    // One frame more than it remembers, so the first is a fresh start.
    int from = frame - (int)((memoryMs + frameMs - 1) / frameMs) - 1;
    if (lastFrame >= 0 && lastFrame < frame) from = std::max(from, lastFrame + 1);
    from = std::max(from, 0);
    for (int f = from; f < frame; ++f) {
        ModelFrameColours(model, data, f);
        advance((uint32_t)f * (uint32_t)frameMs);
    }
    ModelFrameColours(model, data, frame);
    return std::max(0, frame - from);
}

int ReplayPreviewFrames(Model& model, IModelPreview& preview, const SequenceData& data, uint32_t frameTimeMS,
                        const std::function<void(uint32_t frameTimeMS)>& setFrameTime) {
    if (model.GetPreviewMemoryMs() <= 0 || !data.IsValidData()) return 0;
    const uint32_t frameMs = std::max(1u, (uint32_t)data.FrameTime());
    const uint32_t frame = frameTimeMS / frameMs;
    if (frame >= data.NumFrames()) return 0;
    const std::string name = preview.getName();
    const std::optional<Model::PreviewReplay> last = model.GetPreviewReplay(name);
    const uint64_t version = data.Version();
    model.SetPreviewReplay(name, { frameTimeMS, version });
    int lastFrame = -1;
    // Any step back, even inside a frame, makes the model forget, and after a
    // render the frames it remembers may not be what is there now.
    if (last && last->ms <= frameTimeMS && last->dataVersion == version) {
        lastFrame = (int)(last->ms / frameMs);
        if (lastFrame == (int)frame) return 0;
    }
    const int steps = StepPreviewFrames(model, data, (int)frame, lastFrame, [&](uint32_t ms) {
        setFrameTime(ms);
        model.AdvancePreviewState(&preview);
    });
    setFrameTime(frameTimeMS);
    return steps;
}

LayoutRasterResult RasterizeLayout(ModelManager& mm, const LayoutRasterOptions& o, const SequenceData* data, int frame) {
    LayoutRasterResult res;
    LayoutRasterizer r(mm, o);
    if (!r.Error().empty()) {
        res.error = r.Error();
        return res;
    }
    res.image = r.Draw(data, frame, &res.models);
    res.renderer = r.Renderer();
    res.minX = r.MinX();
    res.minY = r.MinY();
    res.maxX = r.MaxX();
    res.maxY = r.MaxY();
    return res;
}
