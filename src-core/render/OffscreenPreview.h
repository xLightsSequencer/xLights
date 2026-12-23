#pragma once

/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// A model preview with no window: draws models and view objects with the
// same code the house preview uses (Model::DisplayModelOnWindow,
// ViewObject::Draw) into an offscreen GPU surface and reads the picture back.

#include "../graphics/IModelPreview.h"
#include "../utils/Color.h"

#include <glm/glm.hpp>

#include <memory>
#include <mutex>
#include <string>
#include <optional>
#include <vector>

class Model;
class ViewObject;
class xlImage;
class xlOffscreenSurface;

struct OffscreenPreviewView {
    int width = 0, height = 0;
    bool is3d = false;
    // World to camera. The context's own projection follows it: an
    // orthographic one over the picture's pixels (y up) in 2D, a 45 degree
    // perspective in 3D (see Projection).
    glm::mat4 view{ 1.0f };
    std::optional<glm::mat4> projection; // 3D: used instead of that perspective
    float angleX = 0.0f, angleY = 0.0f; // camera rotation, degrees
    // A model's pixel size is multiplied by this (the house preview's 2D
    // layout-to-window scale); pointSize > 0 replaces it.
    double pixelScale = 1.0;
    int pointSize = 0;
    // Picture pixels per world unit in 2D (sizes pointSize for the circle
    // pixel styles, which are drawn in world units).
    double worldScale = 1.0;
    // The layout's size, as the house preview's virtual canvas.
    int virtualWidth = 0, virtualHeight = 0;
};

struct OffscreenPreviewItem {
    Model* model = nullptr;
    const xlColor* colour = nullptr; // draw every light this colour (a layout picture)
};

class OffscreenPreview : public IModelPreview {
public:
    // The process's one offscreen preview, made on first use; nullptr when
    // there's no GPU backend here. One for the process keeps the GPU device
    // and pipelines up, and the models' per-preview caches (keyed by the
    // preview) in use, between pictures. Draw serializes callers.
    static OffscreenPreview* Shared();
    ~OffscreenPreview() override;

    std::string BackendName() const;

    // The projection the context puts after the view.
    static glm::mat4 Projection(int width, int height, bool is3d);

    // Draws the models back to front, then the view objects, with each
    // model's current node colours. Main thread (models aren't locked).
    bool Draw(const OffscreenPreviewView& view, const std::vector<OffscreenPreviewItem>& models, const std::vector<ViewObject*>& objects,
              uint32_t frameTimeMS, xlImage& out);

    // Moves this preview's state for `model` (moving parts, particles) on
    // to `frameTimeMS` from its current node colours, without drawing.
    void Advance(Model& model, uint32_t frameTimeMS);

    // IModelPreview
    int getWidth() const override { return _view.width; }
    int getHeight() const override { return _view.height; }
    std::string getName() const override { return "OffscreenPreview"; }
    int GetVirtualCanvasWidth() const override { return _view.virtualWidth; }
    int GetVirtualCanvasHeight() const override { return _view.virtualHeight; }
    void GetVirtualCanvasSize(int& w, int& h) const override {
        w = _view.virtualWidth;
        h = _view.virtualHeight;
    }
    float GetCameraZoomForHandles() const override { return 1.0f; }
    int GetHandleScale() const override { return 1; }
    float GetCameraRotationX() const override { return _view.angleX; }
    float GetCameraRotationY() const override { return _view.angleY; }
    glm::mat4& GetProjViewMatrix() override { return _projView; }
    glm::mat4& GetProjMatrix() override { return _proj; }
    glm::mat4& GetViewMatrix() override { return _view.view; }
    xlGraphicsContext* getCurrentGraphicsContext() override { return _ctx; }
    xlGraphicsProgram* getCurrentSolidProgram() override { return _solid; }
    xlGraphicsProgram* getCurrentTransparentProgram() override { return _transparent; }
    bool StartDrawing(double pointSize, bool fromPaint = false) override;
    void EndDrawing(bool swapBuffers = true) override;
    double calcPixelSize(double i) override;
    double calcWorldPixelSize(double i) override;
    uint32_t getCurrentFrameTime() const override { return _frameTime; }
    bool Is3D() const override { return _view.is3d; }
    bool IsNoCurrentModel() override { return true; }

private:
    explicit OffscreenPreview(std::unique_ptr<xlOffscreenSurface> surface);

    std::unique_ptr<xlOffscreenSurface> _surface;
    OffscreenPreviewView _view;
    glm::mat4 _proj{ 1.0f };
    glm::mat4 _projView{ 1.0f };
    uint32_t _frameTime = 0;
    xlGraphicsContext* _ctx = nullptr;
    xlGraphicsProgram* _solid = nullptr;
    xlGraphicsProgram* _transparent = nullptr;
    xlGraphicsProgram* _solidObjects = nullptr;
    xlGraphicsProgram* _transparentObjects = nullptr;
    xlImage* _out = nullptr;
    bool _ok = false;
    std::mutex _lock;
};
