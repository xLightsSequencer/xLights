/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "OffscreenPreview.h"

#include "../graphics/xlGraphicsAccumulators.h"
#include "../graphics/xlGraphicsContext.h"
#include "../graphics/xlOffscreenSurface.h"
#include "../models/ControllerObject.h"
#include "../models/Model.h"
#include "../models/ModelScreenLocation.h"
#include "../models/ViewObject.h"
#include "../utils/xlImage.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <utility>

OffscreenPreview* OffscreenPreview::Shared() {
    // Never destroyed: tearing a GPU context down during static destruction
    // isn't safe on every backend. Until a backend works (OpenGL waits for a
    // window to set its programs up) each call asks again.
    static std::mutex lock;
    static OffscreenPreview* shared = nullptr;
    std::lock_guard<std::mutex> guard(lock);
    if (shared == nullptr) {
        if (auto surface = xlCreateOffscreenSurface()) shared = new OffscreenPreview(std::move(surface));
    }
    return shared;
}

OffscreenPreview::OffscreenPreview(std::unique_ptr<xlOffscreenSurface> surface) :
    _surface(std::move(surface)) {
}

OffscreenPreview::~OffscreenPreview() = default;

std::string OffscreenPreview::BackendName() const {
    return _surface->Name();
}

glm::mat4 OffscreenPreview::Projection(int width, int height, bool is3d) {
    // As the contexts' SetViewport builds it (and the house preview mirrors).
    if (is3d) {
        return glm::perspective(glm::radians(45.0f), (float)width / (float)std::max(1, height), 1.0f, 200000.0f);
    }
    return glm::ortho(0.0f, (float)width, 0.0f, (float)height);
}

double OffscreenPreview::calcPixelSize(double i) {
    if (_view.pointSize > 0) return _view.pointSize;
    return std::max(1.0, i * _view.pixelScale);
}

double OffscreenPreview::calcWorldPixelSize(double i) {
    // As the house preview: the pixel size before its layout-to-window scale,
    // which the view then applies.
    if (_view.pointSize > 0) return _view.worldScale > 0 ? _view.pointSize / _view.worldScale : _view.pointSize;
    return _view.pixelScale > 0 ? calcPixelSize(i) / _view.pixelScale : calcPixelSize(i);
}

bool OffscreenPreview::StartDrawing(double pointSize, bool fromPaint) {
    (void)pointSize;
    (void)fromPaint;
    _ctx = _surface->Begin(_view.width, _view.height, _view.is3d);
    if (_ctx == nullptr) return false;
    _ctx->SetViewport(0, _view.height, _view.width, 0, _view.is3d);
    if (_view.projection) _ctx->SetProjection(*_view.projection);
    _ctx->SetCamera(_view.view);
    _ctx->PushMatrix();
    _ctx->setContextualValue("modelPreview", static_cast<IModelPreview*>(this));
    _ctx->enableBlending();
    _solid = _ctx->createGraphicsProgram();
    _transparent = _ctx->createGraphicsProgram();
    _solidObjects = _ctx->createGraphicsProgram();
    _transparentObjects = _ctx->createGraphicsProgram();
    return true;
}

void OffscreenPreview::EndDrawing(bool swapBuffers) {
    (void)swapBuffers;
    if (_ctx == nullptr) return;
    // Opaque geometry first so its depth is written, then what blends; view
    // objects before models in each, as the house preview does.
    for (xlGraphicsProgram* p : { _solidObjects, _solid, _transparentObjects, _transparent }) {
        p->runSteps(_ctx);
    }
    _ctx->PopMatrix();
    for (xlGraphicsProgram** p : { &_solid, &_transparent, &_solidObjects, &_transparentObjects }) {
        delete *p;
        *p = nullptr;
    }
    _ctx = nullptr;
    _ok = _out != nullptr && _surface->End(*_out);
}

void OffscreenPreview::Advance(Model& model, uint32_t frameTimeMS) {
    std::lock_guard<std::mutex> guard(_lock);
    _frameTime = frameTimeMS;
    model.AdvancePreviewState(this);
}

bool OffscreenPreview::Draw(const OffscreenPreviewView& view, const std::vector<OffscreenPreviewItem>& models,
                            const std::vector<ViewObject*>& objects, uint32_t frameTimeMS, xlImage& out) {
    if (view.width <= 0 || view.height <= 0) return false;
    std::lock_guard<std::mutex> guard(_lock);
    _view = view;
    _frameTime = frameTimeMS;
    _proj = view.projection.value_or(Projection(view.width, view.height, view.is3d));
    _projView = _proj * _view.view;
    _out = &out;
    _ok = false;

    // Back to front by the camera depth of each model's centre.
    std::vector<std::pair<float, const OffscreenPreviewItem*>> order;
    order.reserve(models.size());
    for (const auto& item : models) {
        if (item.model == nullptr) continue;
        const glm::vec3 c = item.model->GetModelScreenLocation().GetCenterPosition();
        order.emplace_back((_view.view * glm::vec4(c, 1.0f)).z, &item);
    }
    std::stable_sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });

    _surface->Run([&]() {
        if (!StartDrawing(1.0)) return;
        for (const auto& [z, item] : order) {
            item->model->DisplayModelOnWindow(this, _ctx, _solid, _transparent, _view.is3d, item->colour, false, false, false, 0, nullptr);
        }
        for (ViewObject* vo : objects) {
            if (vo == nullptr || (!_view.is3d && vo->GetIs3dOnly())) continue;
            // Controller boxes are a layout aid, not part of the show.
            if (dynamic_cast<ControllerObject*>(vo) != nullptr) continue;
            vo->Draw(this, _ctx, _solidObjects, _transparentObjects, false);
        }
        EndDrawing(false);
    });
    _out = nullptr;
    return _ok;
}
