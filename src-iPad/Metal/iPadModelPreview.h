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

// iPadModelPreview — IModelPreview implementation for iPad house / model previews.
// Wraps xlStandaloneMetalCanvas and manages the xlMetalGraphicsContext lifecycle
// so that Model::DisplayEffectOnWindow() can draw directly via Metal.
//
// Camera state is held in a pair of PreviewCamera instances (2D and 3D) that
// mirror the desktop ModelPreview setup so zoom/pan/rotate/reset map onto the
// same API desktop uses.

#include "graphics/IModelPreview.h"
#include "render/LayoutAlign.h"
#include "render/ViewCube.h"
#include "render/ViewpointMgr.h"
#include "xlStandaloneMetalCanvas.h"

#include <glm/glm.hpp>
#include <memory>
#include <optional>
#include <string>

#ifdef __OBJC__
#import <Metal/Metal.h>
#endif

class xlMetalGraphicsContext;

class iPadModelPreview : public IModelPreview {
public:
    iPadModelPreview(xlStandaloneMetalCanvas* canvas);
    ~iPadModelPreview() override;

    // IModelPreview
    int getWidth() const override;
    int getHeight() const override;
    std::string getName() const override { return _name; }
    void SetName(const std::string& name) { _name = name; }

    int GetVirtualCanvasWidth() const override;
    int GetVirtualCanvasHeight() const override;
    void GetVirtualCanvasSize(int& w, int& h) const override;

    // Mirrors desktop ModelPreview::GetCameraZoomForHandles
    // (ModelPreview.cpp:1304): 1.0 in 2D so the handle width is a
    // fixed world-unit size and the View matrix's scale handles
    // visual sizing. Returning the actual 2D zoom here would scale
    // the handle math AND the View matrix, making handles
    // quadratically tiny / huge as the user zooms.
    float GetCameraZoomForHandles() const override {
        return _is3d ? _camera3d.GetZoom() : 1.0f;
    }
    // Mirrors desktop ModelPreview::GetHandleScale (a user preference,
    // xLightsFrame::GetModelHandleSize). Touch targets benefit from larger
    // handles, so the iPad lets the user bump this above 1.
    int GetHandleScale() const override { return _handleScale; }
    void SetHandleScale(int s) { _handleScale = (s < 1) ? 1 : (s > 10 ? 10 : s); }

    // Mirrors desktop xLightsFrame::GetShowZoneIndicator (a view
    // preference). DmxMovingHeadAdv draws its position zones in the
    // preview only when this is on.
    bool GetShowZoneIndicator() const override { return _showZoneIndicator; }
    void SetShowZoneIndicator(bool v) { _showZoneIndicator = v; }

    // The clickable orientation cube (core ViewCube), 3D only. Points are in
    // canvas pixels, y down.
    // Spacing of the grid behind square-on orthographic views; 0 for none
    void SetAlignGridSpacing(float spacing) { _alignGridSpacing = spacing; }
    // Lines showing what the current drag lined up with
    void SetAlignGuides(const std::vector<LayoutAlign::Guide>& guides) { _alignGuides = guides; }

    void SetShowViewCube(bool v) { _showViewCube = v; }
    bool GetShowViewCube() const { return _showViewCube; }
    std::optional<ViewCube::Region> HitTestViewCube(float x, float y) const;
    ViewCube::Angles GetViewCubeAngles() const;
    void SetViewCubeHighlight(const std::optional<ViewCube::Region>& r) { _viewCubeHighlight = r; }
    const std::optional<ViewCube::Region>& GetViewCubeHighlight() const { return _viewCubeHighlight; }

    // Mirrors desktop ModelPreview::IsControllerHighlighted: the controller
    // whose row is selected on the Controllers tab, empty for none.
    bool IsControllerHighlighted(const std::string& controllerName) const override {
        return !_highlightedController.empty() && controllerName == _highlightedController;
    }
    void SetHighlightedController(const std::string& name) { _highlightedController = name; }
    float GetCameraRotationX() const override { return ActiveCamera().GetAngleX(); }
    float GetCameraRotationY() const override { return ActiveCamera().GetAngleY(); }
    glm::mat4& GetProjViewMatrix() override { return _projViewMatrix; }
    glm::mat4& GetProjMatrix() override { return _projMatrix; }
    glm::mat4& GetViewMatrix() override { return _viewMatrix; }

    xlGraphicsContext* getCurrentGraphicsContext() override;
    xlGraphicsProgram* getCurrentSolidProgram() override { return _solidProgram; }
    xlGraphicsProgram* getCurrentTransparentProgram() override { return _transparentProgram; }
    xlGraphicsProgram* getCurrentSolidViewObjectProgram() { return _solidViewObjectProgram; }
    xlGraphicsProgram* getCurrentTransparentViewObjectProgram() { return _transparentViewObjectProgram; }

    bool StartDrawing(double pointSize, bool fromPaint = false) override;
    void EndDrawing(bool swapBuffers = true) override;

    /// Reason the most-recent `StartDrawing` returned false. Empty
    /// when nothing has gone wrong yet (or the last call succeeded).
    /// XLMetalBridge surfaces this to SwiftUI when it can't draw.
    const std::string& GetLastStartDrawingFailure() const {
        return _lastStartDrawingFailure;
    }
    /// Public access to the cached preview name — used in log
    /// prefixes ("XLMetalBridge[ModelPreview]: …").
    const std::string& GetName() const { return _name; }

    double calcPixelSize(double i) override { return i; }

    // Camera access — callers drive zoom/pan/rotate via the active camera's
    // PreviewCamera setters (see ViewpointMgr.h).
    PreviewCamera& Get2DCamera() { return _camera2d; }
    // Converts the 2D pan, which is in canvas pixels, if the canvas or layout has changed size.
    void Fit2DViewToCanvas();
    PreviewCamera& Get3DCamera() { return _camera3d; }
    const PreviewCamera& ActiveCamera() const { return _is3d ? _camera3d : _camera2d; }
    PreviewCamera& ActiveCamera() { return _is3d ? _camera3d : _camera2d; }

    bool Is3D() const override { return _is3d; }
    void SetIs3D(bool v) { _is3d = v; }

    void ResetCamera() { ActiveCamera().Reset(); }

    bool IsNoCurrentModel() override { return _currentModel.empty(); }
    const std::string& GetCurrentModel() const { return _currentModel; }
    void SetCurrentModel(const std::string& name) { _currentModel = name; }

    uint32_t getCurrentFrameTime() const override { return _currentFrameTime; }
    void SetCurrentFrameTime(uint32_t ms) { _currentFrameTime = ms; }

    // Set virtual canvas size (model coordinate space)
    void SetVirtualCanvasSize(int w, int h) { _virtualW = w; _virtualH = h; }

    // Mirror desktop's `Display2DCenter0` flag: when true, world X=0 is
    // placed at the horizontal centre of the preview in 2D mode. Shows
    // laid out around a centred origin (e.g. models at X = -600..+600)
    // need this to be on, or they render off-screen.
    void SetCenter2D0(bool v) { _center2D0 = v; }

    // Offscreen render mode (video export). When `tex` is non-null,
    // StartDrawing renders into that MTLTexture instead of a CAMetalLayer
    // drawable (so no layer / on-screen surface is required) and EndDrawing
    // blits the result into `capture` (an MTLBuffer, BGRA8, width*4 bytes/row)
    // via Commit(false, capture). Pass nullptr/nullptr to restore on-screen
    // drawing. Pointers are held without ownership — the caller keeps the
    // texture/buffer alive across the StartDrawing/EndDrawing pair. Typed as
    // void* so the class layout is identical in ObjC and non-ObjC TUs; the
    // .mm __bridge-casts them back to id<MTLTexture> / id<MTLBuffer>.
    void SetOffscreenTarget(void* tex, void* capture) {
        _offscreenTarget = tex;
        _offscreenCapture = capture;
    }

private:
    std::optional<ViewCube::Placement> GetViewCubePlacement() const;

    std::string _name = "iPadPreview";
    xlStandaloneMetalCanvas* _canvas;
    xlMetalGraphicsContext* _ctx = nullptr;
    xlGraphicsProgram* _solidProgram = nullptr;
    xlGraphicsProgram* _transparentProgram = nullptr;
    xlGraphicsProgram* _solidViewObjectProgram = nullptr;
    xlGraphicsProgram* _transparentViewObjectProgram = nullptr;
    glm::mat4 _projViewMatrix{1.0f};
    glm::mat4 _projMatrix{1.0f};
    glm::mat4 _viewMatrix{1.0f};
    uint32_t _currentFrameTime = 0;
    // 0 = no virtual canvas scaling (Model Preview single-model fit-to-window
    // mode). Set explicitly (via SetVirtualCanvasSize) for panes that render
    // models at their world positions in a specific virtual space.
    int _virtualW = 0;
    int _virtualH = 0;
    bool _isDrawing = false;
    bool _is3d = true;
    bool _center2D0 = false;
    int _handleScale = 1;
    bool _showZoneIndicator = false;
    bool _showViewCube = false;
    float _alignGridSpacing = 0.0f;
    std::vector<LayoutAlign::Guide> _alignGuides;
    std::optional<ViewCube::Region> _viewCubeHighlight;
    std::unique_ptr<xlTexture> _viewCubeFont;
    std::string _highlightedController;
    void* _offscreenTarget = nullptr;   // id<MTLTexture>, non-owning
    void* _offscreenCapture = nullptr;  // id<MTLBuffer>, non-owning
    PreviewCamera _camera2d{false};
    PreviewCamera _camera3d{true};
    std::string _currentModel;  // empty = "render everything" (House Preview mode)
    std::string _lastStartDrawingFailure;
};
