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

#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>

#include <wx/timer.h>
#include <wx/wx.h>

#include "graphics/xlGraphicsBase.h"
#include "graphics/xlGraphicsAccumulators.h"
#include "graphics/IModelPreview.h"
#include "utils/xlPoint.h"

#include "Color.h"
#include "render/ViewpointMgr.h"
#include "models/ModelManager.h"
#include "models/ControllerObject.h"

#include "layout/Mouse3DManager.h"
#include "render/CameraNavigation.h"
#include "render/LayoutAlign.h"
#include "render/ViewCube.h"

#include <glm/mat4x4.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "utils/NodeLabelLayout.h"

// This does not actually fix the pixel size on dialog problem but consolidating this value into one location makes sense
// This is the default size pixels render in things like submodel, faces etc dialogs
#define PIXEL_SIZE_ON_DIALOGS 2

class Model;
class ModelGroup;
class ViewObject;
class PreviewPane;
class SequenceData;
class LayoutGroup;
class xLightsFrame;
class xlVertex3Accumulator;

class ModelPreview : public GRAPHICS_BASE_CLASS, public IModelPreview
{
    int _cameraView_last_offsetx = 0;
    int _cameraView_last_offsety = 0;
    int _cameraView_latched_x = 0;
    int _cameraView_latched_y = 0;

    int _cameraPos_last_offsetx = 0;
    int _cameraPos_last_offsety = 0;
    int _cameraPos_latched_x = 0;
    int _cameraPos_latched_y = 0;
    bool _showFirstPixel = false;
    bool _hasClearColor = false;
    xlColor _clearColor = xlBLACK;
    xlTexture* _fontTexture = nullptr;
    // DrawNodeNumbers result, reused while the model, view and lit set are unchanged (e.g. during a drag-select).
    struct NodeLabelCache {
        std::string model;
        unsigned long changeCount = 0;
        size_t width = 0, height = 0;
        glm::mat4 projView{ 0.0f };
        std::vector<bool> lit;
        std::shared_ptr<const std::vector<xlnodelabels::NodeLabel>> labels;
        std::shared_ptr<const std::vector<bool>> isLit;
        std::shared_ptr<const std::vector<xlnodelabels::NodeLabel>> starts; // node = 1-based string number
        float labelHeight = 0.0f;
        float factor = 1.0f;
    } _nodeLabelCache;
    // Keyed by model name, not Model*: the highlight outlives model list
    // rebuilds, and a recycled allocation would otherwise highlight the wrong
    // model.
    std::map<std::string, int> _portStringHighlight;
    std::map<std::string, std::pair<uint32_t, uint32_t>> _portChannelHighlight;
    std::set<std::string> _controllerHighlight;

public:
    ModelPreview(wxPanel* parent, xLightsFrame* xlights = nullptr);
	ModelPreview(wxPanel* parent,
                 xLightsFrame* xlights,
                 bool allowSelected,
                 int style = 0,
                 bool allowPreviewChange = false,
                 bool showFirstPixel = false);
	virtual ~ModelPreview();

    // IModelPreview overrides — resolve ambiguity with GRAPHICS_BASE_CLASS base methods
    int getWidth() const override { return GRAPHICS_BASE_CLASS::getWidth(); }
    int getHeight() const override { return GRAPHICS_BASE_CLASS::getHeight(); }
    std::string getName() const override { return wxWindow::GetName().ToStdString(); }

    // Public Methods
	void InitializePreview(wxString img,int brightness,int alpha, bool center2d0);
    bool StartDrawing(double pointSize, bool fromPaint = false) override;
    void SetPointSize(wxDouble pointSize);
    void Reset();
    // "Keep on Top" for this preview when undocked. Only meaningful once
    // undocked (i.e. wxGetTopLevelParent(this) != xlights); no-ops otherwise.
    bool IsKeptOnTop() const;
    void SetKeptOnTop(bool onTop);
    void EndDrawing(bool swapBuffers=true) override;
	void SetCanvasSize(int width,int height);
    void SetVirtualCanvasSize(int width, int height);
    void GetVirtualCanvasSize(int &w, int& h) const override { w = virtualWidth; h = virtualHeight; }
    int GetVirtualCanvasHeight() const override { return virtualHeight; }
    int GetVirtualCanvasWidth() const override { return virtualWidth; }
	void SetbackgroundImage(wxString image);
    const wxString &GetBackgroundImage() const { return mBackgroundImage;}
	void SetBackgroundBrightness(int brightness, int alpha);
    int GetBackgroundBrightness() const { return mBackgroundBrightness; }
    int GetBackgroundAlpha() const { return mBackgroundAlpha; }
    bool HasBackgroundImage() const { return mBackgroundImageExists; }
    // Time of the last sequence frame drawn on the pane itself, -1 if none.
    int GetShownFrameMS() const { return mShownFrameMS; }
    // Sizes of points (calcPixelSize, not calcWorldPixelSize) in a video export,
    // so they keep their on-screen size at another resolution; circle styles are
    // sized in world units and scale already.
    struct ExportPointScale {
        double display = 1.0; // the pane's display scale, which offscreen drawing leaves out
        double size = 1.0;    // video size / pane size
        double light = 1.0;   // the user's light size: Square/Smooth lights only
    };
    void SetExportPointScale(const ExportPointScale& s) { mExportPointScale = s; }
    const ExportPointScale& GetExportPointScale() const { return mExportPointScale; }
    void SetScaleBackgroundImage(bool b);
    bool GetScaleBackgroundImage() const { return scaleImage; }

	void SetCameraView(int camerax, int cameray, bool latch, bool reset = false);
	void SetCameraPos(int camerax, int cameray, bool latch, bool reset = false);
    // Under 1 zooms in. Holds still what is cursorDx, cursorDy pixels (y down) from the window's centre.
    void ZoomBy(float factor, float cursorDx = 0.0f, float cursorDy = 0.0f);
    float GetCameraZoomForHandles() const override;

    void ZoomToBounds(const glm::vec3& bmin, const glm::vec3& bmax);
    CameraNavigation::Style GetNavigationStyle() const;
    static CameraNavigation::ButtonState ButtonsFromMouseEvent(const wxMouseEvent& event);
    // Returns true if the camera changed.
    bool ApplyNavigationStep(const CameraNavigation::Step& step);
    // 3D only
    void PanByMouseDelta(float new_x, float new_y);
    void EndNavigationAction(CameraNavigation::Action ended);

    // The clickable orientation cube, drawn in 3D only. The owner offers it each
    // mouse event first; true means the cube took the event.
    void SetShowViewCube(bool show);
    bool GetShowViewCube() const { return _showViewCube; }
    // The grid behind square-on orthographic views, at the 2D grid's spacing
    void SetShowAlignGrid(bool show) { _showAlignGrid = show; }
    bool GetShowAlignGrid() const { return _showAlignGrid; }
    // Lines showing what the current drag lined up with
    void SetAlignGuides(const std::vector<LayoutAlign::Guide>& guides) { _alignGuides = guides; }
    // The 3D view's projection. Part of the camera, so viewpoints carry it.
    void SetOrthographic(bool orthographic);
    bool IsOrthographic() const { return camera3d->IsOrthographic(); }
    bool ViewCubeLeftDown(const wxMouseEvent& event);
    bool ViewCubeMotion(const wxMouseEvent& event);
    // frame gives what an Alt-click (or Ctrl/Cmd-click) should centre and fit.
    bool ViewCubeLeftUp(const wxMouseEvent& event, const std::function<std::optional<ViewCube::Bounds>()>& frame);
    void ViewCubeLeave();
    int GetHandleScale() const override;

    void DrawGroupCentre(float x, float y);
    void SetCenterOffset(ModelGroup* mg, int x, int y);
    void Render();
    // Draws the models as they are at `frameTime`, in frame `frame` of `data`.
    void Render(uint32_t frameTime, const SequenceData& data, int frame, bool swapBuffers = true);
    void RenderModels(const std::vector<Model*>& models, bool selected, bool showFirstPixel);
    void RenderModel(Model* m, bool wiring = false, bool highlightFirst = false, int highlightpixel = 0);
    // Also the authority for whether a controller box can be picked - see
    // LayoutPanel::IsObjectEditable.
    bool ShouldDrawViewObject(const ViewObject* view_object) const;
    void SetClearBackgroundColor(const xlColor& c) { _hasClearColor = true; _clearColor = c; }
    xlColor ClearBackgroundColor() const override { return _hasClearColor ? _clearColor : GRAPHICS_BASE_CLASS::ClearBackgroundColor(); }

    double calcPixelSize(double i) override;
    double calcParticlePixelSize(double i) override;
    double calcWorldPixelSize(double i) override;
    double getViewScale() const override;
    double getBackingScaleFactor() const override;

    void SetModel(const Model* model, bool wiring = false, bool highlightFirst = false);
    // Between StartDrawing and EndDrawing: node numbers over the model's dots, lit nodes always labelled,
    // and S1, S2... under the first node of each string.
    void DrawNodeNumbers(Model* m, const std::vector<bool>& lit);
    void SetActiveLayoutGroup(const std::string &grp = "Default") {
        currentLayoutGroup = grp;
        Refresh();
    }
    const std::vector<Model*> &GetModels();
    ModelGroup* GetSelectedModelGroup();
    bool ValidateModels(const ModelManager& mm);
    bool ValidateModels(const std::vector<Model*>models, const ModelManager& mm);
    void SetAdditionalModel(Model *m) {
        additionalModel = m;
        Refresh();
    }
    Model* GetAdditionalModel() const { return additionalModel; }

    void SetPortStringHighlight(const Model* m, int stringIndex);
    void SetPortChannelHighlight(const Model* m, uint32_t firstChan, uint32_t lastChan);
    void SetControllerHighlights(std::set<std::string> controllerNames) { _controllerHighlight = std::move(controllerNames); }
    void ClearPortStringHighlights() { _portStringHighlight.clear(); _portChannelHighlight.clear(); _controllerHighlight.clear(); }
    bool IsControllerHighlighted(const std::string& controllerName) const override { return _controllerHighlight.count(controllerName) != 0; }

    void SetPreviewPane(PreviewPane* pane) {mPreviewPane = pane;}
    void SetActive(bool show);
    bool GetActive() const;
    float GetZoom() const { return (is3d ? camera3d->GetZoom() : camera2d->GetZoom()); }
    double GetCurrentScaleFactor() const { return std::max((float)virtualWidth / (float)mWindowWidth, (float)virtualHeight / (float)mWindowHeight); }
    float GetCameraRotationX() const override { return (is3d ? camera3d->GetAngleX() : camera2d->GetAngleX()); }
    float GetCameraRotationY() const override { return (is3d ? camera3d->GetAngleY() : camera2d->GetAngleY()); }
    void SetPan(float deltax, float deltay, float deltaz);
    // The 2D view's pan is in window pixels. Drawing keeps it right when the window changes size; call this
    // before drawing at another size than the window's, so that a loaded viewpoint is taken to be for the window.
    void Fit2DViewToWindow();
    // The camera of the current mode, 2D or 3D.
    PreviewCamera GetActiveCamera() const { return is3d ? *camera3d : *camera2d; }
    void SetActiveCamera(const PreviewCamera& camera) { *(is3d ? camera3d : camera2d) = camera; }
    // A camera that shows everything in a window of this size, whatever the user's
    // zoom and pan: Reset's view, and in 3D also moved to fit all the models drawn.
    PreviewCamera GetWholeLayoutCamera(int width, int height);
    // Whether a model drawn here is still waiting for a file to download. It only knows its
    // size once a later draw has loaded it, so GetWholeLayoutCamera's answer can still change.
    bool IsWaitingForModelFiles();
    void Set3D(bool value) { is3d = value; }
    bool Is3D() const override { return is3d; }
    void SetControllerObjectContext(ControllerObjectContext c) { _controllerObjectContext = c; }
    ControllerObjectContext GetControllerObjectContext() const { return _controllerObjectContext; }
    glm::mat4& GetProjViewMatrix() override { return ProjViewMatrix; }
    glm::mat4& GetProjMatrix() override { return ProjMatrix; }
    glm::mat4& GetViewMatrix() override { return ViewMatrix; }


    void SaveCurrentCameraPosition();
    void SaveDefaultCameraPosition();
    void RestoreDefaultCameraPosition();
    void SetCamera2D(int i);
    void SetCamera3D(int i);
    void SetDisplay2DBoundingBox(bool bb) {
        _display2DBox = bb; 
    }
    void SetDisplay2DGrid(bool grid, long gridSpacing) { _displayGrid = grid; _displayGridSpacing = gridSpacing; grid2dValid=false; }
    void SetDisplay2DCenter0(bool bb) { _center2D0 = bb; grid2dValid=false; }

    bool IsNoCurrentModel() override { return currentModel == "&---none---&"; }
    bool GetShowZoneIndicator() const override;
    bool GetEnablePositionZones() const override;

    void AddBoundingBoxToAccumulator(int x1, int y1, int x2, int y2);
    void AddPathToAccumulator(const std::vector<xlPoint>& path);
    void AddScreenSpaceBoundingBoxToAccumulator(int x1, int y1, int x2, int y2);
    void AddPencilIconToAccumulator();

    static void StartPaintPath(std::vector<xlPoint>& path, int x, int y, bool freeform);
    static void AddPaintPathPoint(std::vector<xlPoint>& path, int x, int y, bool freeform, int minDistanceSq = 4);
    static void EndPaintPath(std::vector<xlPoint>& path, int x, int y, bool freeform);

    static int GetPencilSizeIndex();
    static void SetPencilSizeIndex(int index);
    static void ResetPencilSize();
    // Only previews used for freeform node painting (faces/states/submodels) show the pencil
    void SetSupportsPencil(bool b) { _supportsPencil = b; }
    // Whether the pencil can be used right now (e.g. a submodel is selected and
    // it isn't in SubBuffer mode) -- distinct from _supportsPencil, which just
    // says this preview hosts the feature at all.
    void SetPencilEnabled(bool b) { _pencilEnabled = b; }
    bool IsPencilActive() const;
    float GetPencilCatchRadiusMultiplier() const override;
    std::vector<float> GetPencilStrokeOffsets() const;
    bool HitTestPencilIcon(int x, int y) const;
    void ShowPencilSizeMenu();
    void OnPencilMenuSelected(wxCommandEvent& event);


    void render() override;
    
    bool drawingUsingLogicalSize() const override { return !isOffscreenCapture(); }
    virtual bool RequiresDepthBuffer() const override { return true; }

    void setCurrentFrameTime(uint32_t ft) { currentFrameTime = ft; }
    uint32_t getCurrentFrameTime() const override { return currentFrameTime; }
    xlGraphicsContext *getCurrentGraphicsContext() override { return currentContext; }
    xlGraphicsProgram *getCurrentSolidProgram() override { return solidProgram; }
    xlGraphicsProgram *getCurrentTransparentProgram() override { return transparentProgram; }
    
    
    void OnMotion3DEvent(Motion3DEvent &event);
    void OnMotion3DButtonEvent(wxCommandEvent &event);

protected:
    void AddGridToAccumulator(const glm::mat4& ViewScale);

private:
    void setupCameras();
	void Paint(wxPaintEvent& event);
	void SetOrigin();
	void mouseMoved(wxMouseEvent& event);
	void mouseLeftDown(wxMouseEvent& event);
	void mouseLeftDClick(wxMouseEvent& event);
	void mouseLeftUp(wxMouseEvent& event);
	void mouseWheelMoved(wxMouseEvent& event);
    void mouseMiddleDown(wxMouseEvent& event);
    void mouseMiddleUp(wxMouseEvent& event);
    //void mouseReleased(wxMouseEvent& event);
	void rightClick(wxMouseEvent& event);
    void mouseRightUp(wxMouseEvent& event);
    void ShowContextMenu();
	void mouseLeftWindow(wxMouseEvent& event);
    void RefreshAfterCameraChange();
    void EndNavigation();
    void mouseCaptureLost(wxMouseCaptureLostEvent& event);

    std::optional<ViewCube::Placement> GetViewCubePlacement() const;
    ViewCube::Angles GetViewCubeAngles() const;
    std::optional<ViewCube::Region> HitTestViewCube(const wxPoint& pt) const;
    bool HitTestProjectionButton(const wxPoint& pt) const;
    void DrawViewCube();
    void EndViewCubePress();
    void TurnToViewCubeRegion(const ViewCube::Region& region, const std::optional<ViewCube::Bounds>& frame);
    void OnViewCubeTimer(wxTimerEvent& event);
    void RedrawForViewCube();

    void OnZoomGesture(wxZoomGestureEvent& event);

    void OnPopup(wxCommandEvent& event);

    bool mIsDrawing = false;
    bool mBackgroundImageExists = false;
    wxString mBackgroundImage;
    int mBackgroundBrightness = 100;
    int mBackgroundAlpha = 100;
    wxDouble mPointSize = 2.0;
    int virtualWidth = 0;
    int virtualHeight = 0;

    bool _display2DBox =  false;
    bool _displayGrid = false;
    long _displayGridSpacing = 100;
    bool _center2D0 = false;
    bool scaleImage = false;
    bool _supportsPencil = false;
    bool _pencilEnabled = true;
    bool allowSelected;
    bool allowPreviewChange;
    ControllerObjectContext _controllerObjectContext = ControllerObjectContext::None;
    PreviewPane* mPreviewPane;

    xLightsFrame* xlights = nullptr;
    std::string currentModel;
    std::string currentLayoutGroup;
    std::vector<std::string> _popupGroupNames; // layout group names in popup menu order
    std::vector<Model*> tmpModelList;
    Model *additionalModel = nullptr;
    static int s_pencilSizeIndex;
    uint32_t currentFrameTime = 0;

    xlGraphicsProgram *solidProgram = nullptr;
    xlGraphicsProgram *transparentProgram = nullptr;
    xlGraphicsProgram *solidViewObjectProgram = nullptr;
    xlGraphicsProgram *transparentViewObjectProgram = nullptr;
    xlTexture *background = nullptr;
    wxSize backgroundSize;
    
    xlVertexAccumulator *grid2d = nullptr;
    bool grid2dValid = false;

    bool _wiring = false;
    bool _highlightFirst = false;
    bool m_mouse_down = false;
    bool m_wheel_down = false;
    int m_last_mouse_x = 0;
    double _lastGestureZoom = 1.0;
    int m_last_mouse_y = 0;
    CameraNavigation::NavigationTracker _navTracker;
    bool _navRightPending = false;

    bool _showViewCube = false;
    std::optional<ViewCube::Region> _viewCubeHover;
    std::optional<ViewCube::Region> _viewCubePressed;
    bool _viewCubeDragging = false;
    bool _showAlignGrid = false;
    std::vector<LayoutAlign::Guide> _alignGuides;
    bool _projectionButtonHover = false;
    bool _projectionButtonPressed = false;
    bool _viewCubePressFrames = false;
    int _viewCubePressX = 0;
    int _viewCubePressY = 0;
    xlTexture* _viewCubeFont = nullptr;
    wxTimer _viewCubeTimer;
    std::chrono::steady_clock::time_point _viewCubeTurnStart;
    ViewCube::Turn _viewCubeTurn;
    
    float last_minx = 0.0f;
    float last_miny = 0.0f;
    float last_maxx = 0.0f;
    float last_maxy = 0.0f;

    glm::mat4 ViewMatrix;
    glm::mat4 ProjMatrix;
    glm::mat4 ProjViewMatrix;

    PreviewCamera* camera3d;
    PreviewCamera* camera2d;
    static const long ID_VIEWPOINT2D;
    static const long ID_VIEWPOINT3D;
    static const long ID_PREVIEW_VIEWPOINT_DEFAULT_RESTORE;
    double currentPixelScaleFactor = 1.0;
    double exportPixelSize(double i, double scale) const;
    ExportPointScale mExportPointScale;
    int mShownFrameMS = -1;
    float currentScale2d = 1.0f;


    xlGraphicsContext *currentContext = nullptr;
    std::list<xlTexture *> texturesToDelete;


	DECLARE_EVENT_TABLE()
};
