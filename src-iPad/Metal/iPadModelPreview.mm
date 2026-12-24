/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "iPadModelPreview.h"
#include "graphics/metal/xlMetalGraphicsContext.h"
#include "graphics/xlFontInfo.h"
#include "graphics/xlGraphicsAccumulators.h"

#include <glm/gtc/matrix_transform.hpp>

iPadModelPreview::iPadModelPreview(xlStandaloneMetalCanvas* canvas)
    : _canvas(canvas) {
}

iPadModelPreview::~iPadModelPreview() {
    // _ctx is stack-managed in StartDrawing/EndDrawing, never owned here
}

int iPadModelPreview::getWidth() const {
    return _canvas->getWidth();
}

int iPadModelPreview::getHeight() const {
    return _canvas->getHeight();
}

int iPadModelPreview::GetVirtualCanvasWidth() const {
    return _virtualW;
}

int iPadModelPreview::GetVirtualCanvasHeight() const {
    return _virtualH;
}

void iPadModelPreview::GetVirtualCanvasSize(int& w, int& h) const {
    w = _virtualW;
    h = _virtualH;
}

xlGraphicsContext* iPadModelPreview::getCurrentGraphicsContext() {
    return _ctx;
}

std::optional<ViewCube::Placement> iPadModelPreview::GetViewCubePlacement() const {
    if (!_showViewCube || !_is3d || _offscreenTarget != nullptr) {
        return std::nullopt;
    }
    // Larger than the desktop's so an edge can be hit with a finger. Bottom left
    // is the corner the editor's own controls leave free.
    const float half = ViewCube::DEFAULT_HALF_EDGE * 1.15f * (float)_canvas->getScaleFactor();
    return ViewCube::Place((float)_canvas->getWidth(), (float)_canvas->getHeight(), half, ViewCube::Corner::BOTTOM_LEFT);
}

ViewCube::Angles iPadModelPreview::GetViewCubeAngles() const {
    return { _camera3d.GetAngleX(), _camera3d.GetAngleY(), _camera3d.GetAngleZ() };
}

std::optional<ViewCube::Region> iPadModelPreview::HitTestViewCube(float x, float y) const {
    const auto placement = GetViewCubePlacement();
    if (!placement) {
        return std::nullopt;
    }
    return ViewCube::HitTest(GetViewCubeAngles(), *placement, x, y);
}

void iPadModelPreview::Fit2DViewToCanvas() {
    _camera2d.SetWindow2D((float)_canvas->getWidth(), (float)_canvas->getHeight(),
                          (float)_virtualW, (float)_virtualH, _center2D0);
}

bool iPadModelPreview::StartDrawing(double pointSize, bool fromPaint) {
    _lastStartDrawingFailure.clear();
    if (_isDrawing) {
        _lastStartDrawingFailure = "Draw already in progress (re-entrant call)";
        return false;
    }
    const bool offscreen = (_offscreenTarget != nullptr);
    if (!offscreen && _canvas->getMetalLayer() == nil) {
        _lastStartDrawingFailure = "No CAMetalLayer attached to canvas";
        return false;
    }

    int w = _canvas->getWidth();
    int h = _canvas->getHeight();
    if (w == 0 || h == 0) {
        _lastStartDrawingFailure = "Canvas has zero size (waiting for layout)";
        return false;
    }

    // Create the Metal graphics context. On-screen passes nil so the context
    // acquires a CAMetalLayer drawable; offscreen export passes the export
    // texture so it renders with no on-screen surface. Failure usually means
    // `nextDrawable` returned nil (layer not ready) or the pipeline-state
    // cache couldn't compile shaders for this device's MTLGPUFamily.
    _ctx = new xlMetalGraphicsContext(_canvas,
                                      offscreen ? (__bridge id<MTLTexture>)_offscreenTarget : nil,
                                      false);
    if (!_ctx->isValid()) {
        delete _ctx;
        _ctx = nullptr;
        _lastStartDrawingFailure = "Metal graphics context invalid (no drawable or pipeline-state failure — see MetalDeviceManager log)";
        return false;
    }

    _isDrawing = true;

    // SetViewport builds the context's projection matrix internally: perspective
    // for is3D, ortho(0, w, 0, h, 1, 0) for 2D. Passing the wrong flag makes
    // vertices clip out of NDC — Model Preview's 2D geometry disappears under
    // a perspective projection.
    _ctx->SetViewport(0, h, w, 0, _is3d);

    // Mirror desktop ModelPreview::StartDrawing matrix construction
    // (src-ui-wx/layout/ModelPreview.cpp). 2D uses an orthographic
    // projection driven by zoom + panx/pany/zoom_corr; 3D uses perspective
    // with the camera's view matrix from PreviewCamera::GetViewMatrix().
    PreviewCamera& cam = ActiveCamera();
    if (_is3d) {
        float aspect = (h > 0) ? (float)w / (float)h : 1.0f;
        _projMatrix = cam.GetProjectionMatrix(aspect);
        if (cam.IsOrthographic()) {
            _ctx->SetProjection(_projMatrix);
        }
        _viewMatrix = cam.GetViewMatrix();
    } else {
        // 2D ortho mirroring desktop ModelPreview::StartDrawing (ModelPreview.cpp:1241).
        // Projection is in WINDOW pixel space; ViewMatrix carries the
        // virtual→window scale and camera pan/zoom. When _virtualW/_virtualH
        // are 0 (default), scale2d stays 1 and the model is drawn directly in
        // pixel space — that's the Model Preview single-model fit-to-window
        // case, where Model::DisplayEffectOnWindow already produces geometry
        // in the (0..w, 0..h) range via its ctx->Translate/Scale steps.
        Fit2DViewToCanvas();
        float scale2d = 1.0f;
        float scale_corrx = 0.0f;
        float scale_corry = 0.0f;
        if (_virtualW != 0 && _virtualH != 0) {
            float scale2dh = (float)h / (float)_virtualH;
            float scale2dw = (float)w / (float)_virtualW;
            if (scale2dh < scale2dw) {
                scale2d = scale2dh;
                scale_corrx = ((scale2dw*(float)_virtualW - (scale2d*(float)_virtualW)) * cam.GetZoom()) / 2.0f;
            } else {
                scale2d = scale2dw;
                scale_corry = ((scale2dh*(float)_virtualH - (scale2d*(float)_virtualH)) * cam.GetZoom()) / 2.0f;
            }
        }
        glm::mat4 ViewScale = glm::scale(glm::mat4(1.0f),
            glm::vec3(cam.GetZoom() * scale2d, cam.GetZoom() * scale2d, 1.0f));
        glm::mat4 ViewTranslate = glm::translate(glm::mat4(1.0f),
            glm::vec3(cam.GetPanX()*cam.GetZoom() - cam.GetZoomCorrX() + scale_corrx,
                      cam.GetPanY()*cam.GetZoom() - cam.GetZoomCorrY() + scale_corry,
                      0.0f));
        _viewMatrix = ViewTranslate * ViewScale;
        // Mirror desktop ModelPreview.cpp:1392 — when the show uses a
        // horizontally-centred origin (Display2DCenter0 in rgbeffects),
        // prepend a half-width translate so world X=0 lands at the
        // preview's horizontal centre. Without this, centre-origin layouts
        // render with everything shifted left and most models off-screen.
        if (_center2D0 && _virtualW != 0) {
            glm::mat4 cTranslate = glm::translate(glm::mat4(1.0f),
                glm::vec3(((float)_virtualW) / 2.0f, 0.0f, 0.0f));
            _viewMatrix = ViewTranslate * ViewScale * cTranslate;
        }
        _projMatrix = glm::ortho(0.0f, (float)w, 0.0f, (float)h);
    }
    _projViewMatrix = _projMatrix * _viewMatrix;

    _ctx->SetCamera(_viewMatrix);
    _ctx->PushMatrix();

    // Set this preview as contextual value so models can retrieve it
    _ctx->setContextualValue("modelPreview", static_cast<IModelPreview*>(this));
    _ctx->enableBlending();

    // Create programs for model and view-object rendering.
    // Mirrors desktop ModelPreview which keeps separate solid/transparent
    // programs for models and view objects so draws can be ordered
    // solid-VO → solid-models → transparent-VO → transparent-models
    // (see ModelPreview::EndDrawing in src-ui-wx/layout/ModelPreview.cpp).
    _solidProgram = _ctx->createGraphicsProgram();
    _transparentProgram = _ctx->createGraphicsProgram();
    _solidViewObjectProgram = _ctx->createGraphicsProgram();
    _transparentViewObjectProgram = _ctx->createGraphicsProgram();

    return true;
}

void iPadModelPreview::EndDrawing(bool swapBuffers) {
    if (!_isDrawing || !_ctx) return;

    // Run accumulated drawing steps in the same order desktop uses in 3D mode:
    // solid view objects → solid models → transparent view objects → transparent models.
    // This ensures opaque geometry writes depth first and transparent pieces
    // (semi-transparent meshes, image alpha) blend correctly on top.
    const float windowW = (float)_canvas->getWidth();
    const float windowH = (float)_canvas->getHeight();
    if (_is3d) {
        LayoutAlign::DrawViewGrid(_ctx, LayoutAlign::ViewGrid(_camera3d, _projViewMatrix, windowW, windowH, _alignGridSpacing));
    }
    if (_solidViewObjectProgram) {
        _solidViewObjectProgram->runSteps(_ctx);
    }
    if (_solidProgram) {
        _solidProgram->runSteps(_ctx);
    }
    if (_transparentViewObjectProgram) {
        _transparentViewObjectProgram->runSteps(_ctx);
    }
    if (_transparentProgram) {
        _transparentProgram->runSteps(_ctx);
    }

    LayoutAlign::DrawGuides(_ctx, _projViewMatrix, windowW, windowH, _is3d, 2.0f * (float)_canvas->getScaleFactor(), _alignGuides);

    if (const auto placement = GetViewCubePlacement()) {
        if (!_viewCubeFont) {
            _viewCubeFont.reset(_ctx->createTextureForFont(xlFontInfo::FindFont(ViewCube::FONT_SIZE)));
        }
        ViewCube::Draw(_ctx, _projViewMatrix, (float)_canvas->getWidth(), (float)_canvas->getHeight(), GetViewCubeAngles(),
                       *placement, _viewCubeHighlight, _viewCubeFont.get());
    }

    _ctx->PopMatrix();

    delete _solidProgram;
    delete _transparentProgram;
    delete _solidViewObjectProgram;
    delete _transparentViewObjectProgram;
    _solidProgram = nullptr;
    _transparentProgram = nullptr;
    _solidViewObjectProgram = nullptr;
    _transparentViewObjectProgram = nullptr;

    if (_offscreenTarget != nullptr) {
        // Offscreen export: blit the rendered target into the capture buffer
        // (Commit handles the texture->buffer copy + waitUntilCompleted when
        // displayOnScreen is false).
        _ctx->Commit(false, (__bridge id<MTLBuffer>)_offscreenCapture);
    } else {
        _ctx->Commit(swapBuffers, nil);
    }
    delete _ctx;
    _ctx = nullptr;
    _isDrawing = false;
}
