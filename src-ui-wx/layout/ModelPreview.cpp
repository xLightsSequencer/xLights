/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <wx/wx.h>
#include <wx/sizer.h>
#include <wx/artprov.h>
#include <wx/config.h>

#include <algorithm>
#include <limits>
#include <unordered_set>

#if defined(__WXMAC__)
    #include "OpenGL/gl.h"
#else
    #include <GL/gl.h>
#endif

#ifdef __WXMSW__
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include "layout/ModelPreview.h"
#include "models/Model.h"
#include "models/ViewObject.h"
#include "models/ControllerObject.h"
#include "layout/PreviewPane.h"
#include "layout/CollabLayoutOverlay.h"
#include "color/ColorManager.h"
#include "layout/LayoutGroup.h"
#include "xLightsMain.h"
#include "xLightsApp.h"
#include "models/ModelGroup.h"
#include "render/LayoutRaster.h"
#include "render/SequenceData.h"
#include "shared/utils/ExternalHooksUI.h"
#include "shared/utils/wxUtilities.h"

#include <log.h>

#include "graphics/xlFontInfo.h"
#include "utils/NodeLabelLayout.h"

#include <chrono>

BEGIN_EVENT_TABLE(ModelPreview, GRAPHICS_BASE_CLASS)
	EVT_MOTION(ModelPreview::mouseMoved)
	EVT_LEFT_DOWN(ModelPreview::mouseLeftDown)
	EVT_LEFT_UP(ModelPreview::mouseLeftUp)
	EVT_LEAVE_WINDOW(ModelPreview::mouseLeftWindow)
	EVT_MOUSE_CAPTURE_LOST(ModelPreview::mouseCaptureLost)
	EVT_RIGHT_DOWN(ModelPreview::rightClick)
	EVT_RIGHT_UP(ModelPreview::mouseRightUp)
	//EVT_KEY_DOWN(ModelPreview::keyPressed)
	//EVT_KEY_UP(ModelPreview::keyReleased)
	EVT_MOUSEWHEEL(ModelPreview::mouseWheelMoved)
	EVT_MIDDLE_DOWN(ModelPreview::mouseMiddleDown)
	EVT_MIDDLE_UP(ModelPreview::mouseMiddleUp)
	EVT_PAINT(ModelPreview::Paint)
    EVT_LEFT_DCLICK(ModelPreview::mouseLeftDClick)
END_EVENT_TABLE()

const long ModelPreview::ID_VIEWPOINT2D = wxNewId();
const long ModelPreview::ID_VIEWPOINT3D = wxNewId();
const long ModelPreview::ID_PREVIEW_VIEWPOINT_DEFAULT_RESTORE = wxNewId();

static constexpr long CAMERA_LOAD_BASE = 18000;

enum {
    ID_PENCIL_SIZE_OFF = 0x4000,
    ID_PENCIL_SIZE_5 = 0x4005,
    ID_PENCIL_SIZE_4 = 0x4004,
    ID_PENCIL_SIZE_3 = 0x4003,
    ID_PENCIL_SIZE_2 = 0x4002,
    ID_PENCIL_SIZE_1 = 0x4001,
};

int ModelPreview::s_pencilSizeIndex = 0; // Default to Off (0)

int ModelPreview::GetPencilSizeIndex() {
    return s_pencilSizeIndex;
}

void ModelPreview::SetPencilSizeIndex(int index) {
    if (index >= 0 && index <= 5) {
        s_pencilSizeIndex = index;
    }
}

void ModelPreview::ResetPencilSize() {
    s_pencilSizeIndex = 0;
}

bool ModelPreview::IsPencilActive() const {
    return _supportsPencil && _pencilEnabled && s_pencilSizeIndex > 0;
}

void ModelPreview::StartPaintPath(std::vector<xlPoint>& path, int x, int y, bool freeform) {
    path.clear();
    if (freeform) {
        path.emplace_back(x, y);
    }
}

void ModelPreview::AddPaintPathPoint(std::vector<xlPoint>& path, int x, int y, bool freeform, int minDistanceSq) {
    if (!freeform) return;
    if (path.empty()) {
        path.emplace_back(x, y);
    } else {
        int dx = x - path.back().x;
        int dy = y - path.back().y;
        if (dx * dx + dy * dy >= minDistanceSq) {
            path.emplace_back(x, y);
        }
    }
}

void ModelPreview::EndPaintPath(std::vector<xlPoint>& path, int x, int y, bool freeform) {
    if (!freeform) return;
    if (path.empty() || path.back().x != x || path.back().y != y) {
        path.emplace_back(x, y);
    }
}

float ModelPreview::GetPencilCatchRadiusMultiplier() const {
    if (!_supportsPencil) return 8.0f;
    switch (s_pencilSizeIndex) {
        case 1: return 2.0f;
        case 2: return 4.0f;
        case 3: return 6.0f;
        case 4: return 8.0f;
        case 5: return 12.0f;
        case 0: default: return 8.0f;
    }
}

std::vector<float> ModelPreview::GetPencilStrokeOffsets() const {
    switch (s_pencilSizeIndex) {
        case 1: // 2px
            return { -0.5f, 0.5f };
        case 2: // 4px
            return { -1.5f, -0.5f, 0.5f, 1.5f };
        case 3: // 6px
            return { -2.5f, -1.5f, -0.5f, 0.5f, 1.5f, 2.5f };
        case 4: // 8px
            return { -3.5f, -2.5f, -1.5f, -0.5f, 0.5f, 1.5f, 2.5f, 3.5f };
        case 5: // 12px
            return { -5.5f, -4.5f, -3.5f, -2.5f, -1.5f, -0.5f, 0.5f, 1.5f, 2.5f, 3.5f, 4.5f, 5.5f };
        case 0: default:
            return { -3.5f, -2.5f, -1.5f, -0.5f, 0.5f, 1.5f, 2.5f, 3.5f };
    }
}

bool ModelPreview::HitTestPencilIcon(int x, int y) const {
    if (!_supportsPencil || !_pencilEnabled) return false;
    int w = mWindowWidth;
    if (w < 60) return false;
    return (x >= w - 44 && x <= w - 4 && y >= 4 && y <= 44);
}

void ModelPreview::ShowPencilSizeMenu() {
    wxMenu pencilMenu;
    pencilMenu.AppendRadioItem(ID_PENCIL_SIZE_OFF, "Off");
    pencilMenu.AppendRadioItem(ID_PENCIL_SIZE_5, "Pencil Size 5 (Extra Large - 12px)");
    pencilMenu.AppendRadioItem(ID_PENCIL_SIZE_4, "Pencil Size 4 (Large - 8px)");
    pencilMenu.AppendRadioItem(ID_PENCIL_SIZE_3, "Pencil Size 3 (Medium - 6px)");
    pencilMenu.AppendRadioItem(ID_PENCIL_SIZE_2, "Pencil Size 2 (Fine - 4px)");
    pencilMenu.AppendRadioItem(ID_PENCIL_SIZE_1, "Pencil Size 1 (Extra Fine - 2px)");

    int checkId = (s_pencilSizeIndex == 0) ? ID_PENCIL_SIZE_OFF : (ID_PENCIL_SIZE_1 + s_pencilSizeIndex - 1);
    if (checkId >= ID_PENCIL_SIZE_OFF && checkId <= ID_PENCIL_SIZE_5) {
        pencilMenu.Check(checkId, true);
    }

    pencilMenu.Connect(wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&ModelPreview::OnPencilMenuSelected, nullptr, this);
    PopupMenu(&pencilMenu, mWindowWidth - 44, 44);
}

void ModelPreview::OnPencilMenuSelected(wxCommandEvent& event) {
    int id = event.GetId();
    if (id == ID_PENCIL_SIZE_OFF) {
        s_pencilSizeIndex = 0;
        Refresh();
    } else if (id >= ID_PENCIL_SIZE_1 && id <= ID_PENCIL_SIZE_5) {
        s_pencilSizeIndex = id - ID_PENCIL_SIZE_1 + 1;
        Refresh();
    }
}

void ModelPreview::AddPencilIconToAccumulator() {
    if (!_supportsPencil || solidProgram == nullptr) return;
    auto acc = solidProgram->getAccumulator();
    int start = acc->getCount();
    const xlColor pencilColor = !_pencilEnabled ? xlColor(90, 90, 90) : (IsPencilActive() ? xlColor(255, 140, 0) : xlColor(170, 170, 170));

    int w = mWindowWidth;
    int h = mWindowHeight;
    if (w < 60 || h < 60) return;

    // Top-right position for borderless pencil icon
    float px1 = (float)(w - 24), py1 = 24.0f; // Body lower-left near tip
    float px2 = (float)(w - 10), py2 = 10.0f; // Body upper-right near eraser

    float nx = 0.7071f * 3.0f;
    float ny = 0.7071f * 3.0f;

    // Pencil barrel lines (3 parallel lines for pencil body)
    acc->AddVertex(px1 - nx, py1 - ny, pencilColor); acc->AddVertex(px2 - nx, py2 - ny, pencilColor);
    acc->AddVertex(px1, py1, pencilColor);           acc->AddVertex(px2, py2, pencilColor);
    acc->AddVertex(px1 + nx, py1 + ny, pencilColor); acc->AddVertex(px2 + nx, py2 + ny, pencilColor);

    // Eraser cap back line at top-right
    acc->AddVertex(px2 - nx, py2 - ny, pencilColor); acc->AddVertex(px2 + nx, py2 + ny, pencilColor);

    // Pencil tip pointing bottom-left
    float tipX = (float)(w - 29), tipY = 29.0f;
    acc->AddVertex(px1 - nx, py1 - ny, pencilColor); acc->AddVertex(tipX, tipY, pencilColor);
    acc->AddVertex(px1 + nx, py1 + ny, pencilColor); acc->AddVertex(tipX, tipY, pencilColor);

    int count = acc->getCount() - start;
    glm::mat4 pvm = ProjViewMatrix;

    solidProgram->addStep([=](xlGraphicsContext *ctx) {
        ctx->PushMatrix();
        glm::mat4 screenOrtho = glm::ortho(0.0f, (float)w, (float)h, 0.0f);
        ctx->ApplyMatrix(glm::inverse(pvm) * screenOrtho);
        ctx->drawLines(acc, start, count);
        ctx->PopMatrix();
    });
}



void ModelPreview::setupCameras()
{
    camera3d = new PreviewCamera(true);
    camera2d = new PreviewCamera(false);
}

void ModelPreview::SetCamera2D(int i)
{
    *camera2d = *(xlights->viewpoint_mgr.GetCamera2D(i));
    mWindowResized = true;
}

void ModelPreview::SetCamera3D(int i)
{
    *camera3d = *(xlights->viewpoint_mgr.GetCamera3D(i));
    SetCameraPos(0,0,false,true);
    SetCameraView(0,0,false,true);
}

void ModelPreview::SaveDefaultCameraPosition()
{
    if (is3d) {
        xlights->viewpoint_mgr.SetDefaultCamera3D(camera3d);
    } else {
        xlights->viewpoint_mgr.SetDefaultCamera2D(camera2d);
    }
    xlights->MarkEffectsFileDirty();
}

void ModelPreview::RestoreDefaultCameraPosition()
{
    if (is3d) {
        auto camera = xlights->viewpoint_mgr.GetDefaultCamera3D();
        if (camera == nullptr) {
            camera3d->SetOrthographic(false);
            Reset();
        } else {
            *camera3d = *camera;
            SetCameraPos(0, 0, false, true);
            SetCameraView(0, 0, false, true);
        }
    } else {
        auto camera = xlights->viewpoint_mgr.GetDefaultCamera2D();
        if (camera == nullptr) {
            Reset();
        } else {
            *camera2d = *camera;
        }
    }
    mWindowResized = true;
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "ModelPreview::RestoreDefaultCameraPosition");
}

void ModelPreview::SaveCurrentCameraPosition()
{
    wxTextEntryDialog dlg(this, "Enter a name for this ViewPoint", "ViewPoint Name", "");
    bool name_ok = false;
    while (!name_ok) {
        if (dlg.ShowModal() == wxID_OK) {
            const std::string name = dlg.GetValue().ToStdString();
            if (name != "" && xlights->viewpoint_mgr.IsNameUnique(name, is3d)) {
                PreviewCamera* current_camera = (is3d ? camera3d : camera2d);
                xlights->viewpoint_mgr.AddCamera( name, current_camera, is3d );
                name_ok = true;
            } else {
                wxMessageDialog msgDlg(this, "Error: ViewPoint name is a duplicate or blank.", "Error", wxOK | wxCENTRE);
                msgDlg.ShowModal();
            }
        } else {
            name_ok = true; // cancelled operation
        }
    }
}

void ModelPreview::OnZoomGesture(wxZoomGestureEvent& event) {
    if (!event.IsGestureStart()) {
        float delta = (m_last_mouse_x - (event.GetZoomFactor() * 1000)) / 1000.0;
        SetZoomDelta(delta);
        if (xlights != nullptr) {
            if (xlights->GetPlayStatus() == PLAY_TYPE_STOPPED || xlights->GetPlayStatus() == PLAY_TYPE_MODEL_PAUSED || xlights->GetPlayStatus() == PLAY_TYPE_EFFECT_PAUSED) {
                Refresh();
                Update();
                if ((xlights->GetPlayStatus() == PLAY_TYPE_MODEL_PAUSED || xlights->GetPlayStatus() == PLAY_TYPE_EFFECT_PAUSED) && currentModel == "&---none---&") {
                    Render(xlights->GetCurrentPlayTime(), xlights->_seqData, xlights->GetCurrentPlayTime() / xlights->_seqData.FrameTime());
                }
            }
        }
    }
    m_last_mouse_x = (event.GetZoomFactor() * 1000);
}

void ModelPreview::OnMotion3DButtonEvent(wxCommandEvent &event) {
    if (event.GetString() == "BUTTON_MENU") {
        ShowContextMenu();
    } else if (event.GetString() == "BUTTON_V1"
               || event.GetString() == "BUTTON_V2"
               || event.GetString() == "BUTTON_V3"
               || event.GetString() == "BUTTON_ISO1"
               || event.GetString() == "BUTTON_ISO2"
               || event.GetString() == "BUTTON_TOP"
               || event.GetString() == "BUTTON_FRONT"
               || event.GetString() == "BUTTON_LEFT"
               || event.GetString() == "BUTTON_BOTTOM"
               || event.GetString() == "BUTTON_RIGHT") {
        std::string name = event.GetString();
        name = name.substr(7);
        if (is3d) {
            for (int x = 0; x < xlights->viewpoint_mgr.GetNum3DCameras(); x++) {
                if (xlights->viewpoint_mgr.GetCamera3D(x)->GetName() == name) {
                    SetCamera3D(x);
                    render();
                    break;
                }
            }
        } else {
            for (int x = 0; x < xlights->viewpoint_mgr.GetNum2DCameras(); x++) {
                if (xlights->viewpoint_mgr.GetCamera2D(x)->GetName() == name) {
                    SetCamera2D(x);
                    render();
                    break;
                }
            }
        }
        render();
    } else if (event.GetString() == "BUTTON_FIT") {
        Reset();
        render();
    //} else {
        //printf("Click: %s\n", (const char *)event.GetString().c_str());
    }
}
void ModelPreview::OnMotion3DEvent(Motion3DEvent &event) {
    /*
    printf("Got event!!!  %s\n", (const char *)GetName().c_str());
    printf("         Translate: %0.3f  %0.3f  %0.3f\n         Rotate: %0.3f  %0.3f  %0.3f\n",
           event.translations.x, event.translations.y, event.translations.z,
           event.rotations.x, event.rotations.y, event.rotations.z);
     */   
    float scale = 10; //10 degrees per full 1.0 aka: max speed

    camera3d->SetAngleX(camera3d->GetAngleX() + event.rotations.x * scale);
    camera3d->SetAngleY(camera3d->GetAngleY() - event.rotations.z * scale); //we have Z going up instead of Y
    camera3d->SetAngleZ(camera3d->GetAngleZ() + event.rotations.y * scale);
    
    scale = translateToBacking(1.0) * 20.0; //20 pixels at max speed
    if (is3d) {
        camera3d->SetPanX(camera3d->GetPanX() + event.translations.x * GetZoom() * scale);
        camera3d->SetPanY(camera3d->GetPanY() - event.translations.z * GetZoom() * scale);
        camera3d->SetPanZ(camera3d->GetPanZ() + event.translations.y * GetZoom() * scale);
    } else {
        camera2d->SetPanX(camera2d->GetPanX() + (event.translations.x * GetZoom() * scale));
        camera2d->SetPanY(camera2d->GetPanY() - (event.translations.z + event.translations.y) * GetZoom() * scale);
    }
    mWindowResized = true;
    
    _cameraView_last_offsetx = 0;
    _cameraView_last_offsety = 0;
    _cameraView_latched_x = camera3d->GetAngleX();
    _cameraView_latched_y = camera3d->GetAngleY();
    render();
}

void ModelPreview::mouseMoved(wxMouseEvent& event) {
    // A button-up can be missed (focus change, resize, lost capture); don't stay stuck panning/rotating
    if (m_wheel_down && !event.MiddleIsDown()) {
        m_wheel_down = false;
    }
    if (m_mouse_down && !event.LeftIsDown()) {
        m_mouse_down = false;
        SetCameraView(0, 0, true);
    }
    if (auto style = GetNavigationStyle(); CameraNavigation::UsesNavigationTracker(style)) {
        auto step = _navTracker.Motion(style, ButtonsFromMouseEvent(event), event.GetX(), event.GetY());
        if (ApplyNavigationStep(step)) {
            RefreshAfterCameraChange();
        }
    } else if (m_mouse_down) {
		int delta_x = event.GetPosition().x - m_last_mouse_x;
		int delta_y = event.GetPosition().y - m_last_mouse_y;
		SetCameraView(delta_x, delta_y, false);
        if (xlights != nullptr) {
            if (xlights->GetPlayStatus() == PLAY_TYPE_STOPPED || xlights->GetPlayStatus() == PLAY_TYPE_MODEL_PAUSED || xlights->GetPlayStatus() == PLAY_TYPE_EFFECT_PAUSED || currentModel != "&---none---&") {
                Refresh();
                Update();
                if ((xlights->GetPlayStatus() == PLAY_TYPE_MODEL_PAUSED || xlights->GetPlayStatus() == PLAY_TYPE_EFFECT_PAUSED) && currentModel == "&---none---&") {
                    Render(xlights->GetCurrentPlayTime(), xlights->_seqData, xlights->GetCurrentPlayTime() / xlights->_seqData.FrameTime());
                }
            }
        }
    } else if (m_wheel_down) {
        float new_x = event.GetX() - m_last_mouse_x;
        float new_y = event.GetY() - m_last_mouse_y;
        if (!is3d) {
            new_y *= -1.0f;
        }
        if (!is3d) {
            SetPan(new_x / GetZoom(), new_y / GetZoom(), 0.0f);
        } else {
            PanByMouseDelta(new_x, new_y);
        }
        m_last_mouse_x = event.GetX();
        m_last_mouse_y = event.GetY();
        if (xlights != nullptr) {
            if (xlights->GetPlayStatus() == PLAY_TYPE_STOPPED || xlights->GetPlayStatus() == PLAY_TYPE_MODEL_PAUSED || xlights->GetPlayStatus() == PLAY_TYPE_EFFECT_PAUSED || currentModel != "&---none---&") {
                Refresh();
                Update();
                if ((xlights->GetPlayStatus() == PLAY_TYPE_MODEL_PAUSED || xlights->GetPlayStatus() == PLAY_TYPE_EFFECT_PAUSED) && currentModel == "&---none---&") {
                    Render(xlights->GetCurrentPlayTime(), xlights->_seqData, xlights->GetCurrentPlayTime() / xlights->_seqData.FrameTime());
                }
            }
        }
    }
    Model *model = xlights ? xlights->GetModel(currentModel) : nullptr;
    if (model != nullptr && !is3d) {
        double x = event.GetPosition().x;
        double y = event.GetPosition().y;

        int w, h;
        GetSize(&w, &h);

        x -= camera2d->GetPanX() * camera2d->GetZoom();
        y += camera2d->GetPanY() * camera2d->GetZoom();

        x -= (double)w / 2.0;
        y -= (double)h / 2.0;

        x /= camera2d->GetZoom();
        y /= camera2d->GetZoom();

        x += (double)w / 2.0;
        y += (double)h / 2.0;

        wxString tip = model->GetNodeNear(this, xlPoint(x, y), true);
        SetToolTip(tip);
    }

    event.ResumePropagation(1);
    event.Skip(); // continue the event
}

void ModelPreview::PanByMouseDelta(float new_x, float new_y)
{
    camera3d->PanByScreenDelta(new_x, new_y);
    mWindowResized = true;
}

void ModelPreview::RefreshAfterCameraChange()
{
    if (xlights != nullptr) {
        if (xlights->GetPlayStatus() == PLAY_TYPE_STOPPED || xlights->GetPlayStatus() == PLAY_TYPE_MODEL_PAUSED || xlights->GetPlayStatus() == PLAY_TYPE_EFFECT_PAUSED || currentModel != "&---none---&") {
            Refresh();
            Update();
            if ((xlights->GetPlayStatus() == PLAY_TYPE_MODEL_PAUSED || xlights->GetPlayStatus() == PLAY_TYPE_EFFECT_PAUSED) && currentModel == "&---none---&") {
                Render(xlights->GetCurrentPlayTime(), xlights->_seqData, xlights->GetCurrentPlayTime() / xlights->_seqData.FrameTime());
            }
        }
    }
}

CameraNavigation::Style ModelPreview::GetNavigationStyle() const
{
    if (!is3d || xlights == nullptr) {
        return CameraNavigation::Style::XLIGHTS;
    }
    return CameraNavigation::StyleFromInt(xlights->Get3DNavigationStyle());
}

CameraNavigation::ButtonState ModelPreview::ButtonsFromMouseEvent(const wxMouseEvent& event)
{
    CameraNavigation::ButtonState b;
    b.left = event.LeftIsDown();
    b.middle = event.MiddleIsDown();
    b.right = event.RightIsDown();
    b.shift = event.ShiftDown();
    b.control = event.ControlDown();
    b.alt = event.AltDown();
    return b;
}

void ModelPreview::EndNavigationAction(CameraNavigation::Action ended)
{
    if (ended == CameraNavigation::Action::ORBIT) {
        SetCameraView(0, 0, true);
    }
}

bool ModelPreview::ApplyNavigationStep(const CameraNavigation::Step& step)
{
    using CameraNavigation::Action;
    bool changed = false;
    if (step.ended != Action::NONE) {
        EndNavigationAction(step.ended);
        changed = true;
    }
    if (step.started) {
        if (step.action == Action::ORBIT) {
            SetCameraView(0, 0, false, true);
        }
        return changed;
    }
    switch (step.action) {
    case Action::ORBIT:
        SetCameraView(step.totalDx, step.totalDy, false);
        return true;
    case Action::PAN:
        if (step.stepDx == 0 && step.stepDy == 0) {
            return changed;
        }
        PanByMouseDelta((float)step.stepDx, (float)step.stepDy);
        return true;
    case Action::ZOOM:
        if (step.stepDy == 0) {
            return changed;
        }
        SetZoomDelta(CameraNavigation::DragZoomDelta(step.stepDy));
        return true;
    case Action::NONE:
    default:
        break;
    }
    return changed;
}

void ModelPreview::EndNavigation()
{
    EndNavigationAction(_navTracker.Stop());
}

void ModelPreview::ZoomToBounds(const glm::vec3& bmin, const glm::vec3& bmax)
{
    if (is3d) {
        float aspect = mWindowHeight > 0 ? (float)mWindowWidth / (float)mWindowHeight : 1.0f;
        glm::vec3 pos(camera3d->GetPosX(), camera3d->GetPosY(), camera3d->GetPosZ());
        auto f = CameraNavigation::FrameBounds3D(bmin, bmax, pos, camera3d->GetDistance(), aspect);
        camera3d->SetPanX(f.pan.x);
        camera3d->SetPanY(f.pan.y);
        camera3d->SetPanZ(f.pan.z);
        camera3d->SetZoom(f.zoom);
        SetCameraView(0, 0, false, true);
    } else {
        auto f = CameraNavigation::FrameBounds2D(bmin.x, bmin.y, bmax.x, bmax.y,
                                                 (float)mWindowWidth, (float)mWindowHeight,
                                                 (float)virtualWidth, (float)virtualHeight, _center2D0);
        camera2d->SetZoom(f.zoom);
        camera2d->SetZoomCorrX(f.zoomCorrX);
        camera2d->SetZoomCorrY(f.zoomCorrY);
        camera2d->SetPanX(f.panX);
        camera2d->SetPanY(f.panY);
    }
    mWindowResized = true;
}

void ModelPreview::mouseLeftDown(wxMouseEvent& event) {
    SetFocus();
    if (HitTestPencilIcon(event.GetX(), event.GetY())) {
        ShowPencilSizeMenu();
        return;
    }
	m_mouse_down = true;
	m_last_mouse_x = event.GetX();
	m_last_mouse_y = event.GetY();

	event.ResumePropagation(1);
	event.Skip(); // continue the event
}

void ModelPreview::mouseLeftDClick(wxMouseEvent& event)
{
    wxTopLevelWindow* tlw = dynamic_cast<wxTopLevelWindow*>(GetParent()->GetParent());

    if (tlw==nullptr) {
        tlw = dynamic_cast<wxTopLevelWindow*>(GetParent());
    }

    if (tlw != nullptr) {
        if (tlw->IsMaximized()) {
            tlw->Restore();
        } else {
            tlw->Maximize();
        }
    }
}

void ModelPreview::mouseLeftUp(wxMouseEvent& event) {
	m_mouse_down = false;
	SetCameraView(0, 0, true);
    EndNavigation();

	event.ResumePropagation(1);
	event.Skip(); // continue the event
}

void ModelPreview::mouseLeftWindow(wxMouseEvent& event) {
    m_mouse_down = false;
    m_wheel_down = false;
    EndNavigation();
    _navRightPending = false;
    event.ResumePropagation(1);
    event.Skip(); // continue the event
}

void ModelPreview::mouseCaptureLost(wxMouseCaptureLostEvent& event) {
    m_mouse_down = false;
    m_wheel_down = false;
    EndNavigation();
    _navRightPending = false;
    EndViewCubePress();
}

void ModelPreview::SetShowViewCube(bool show)
{
    if (_showViewCube == show) {
        return;
    }
    _showViewCube = show;
    if (!show) {
        EndViewCubePress();
        _viewCubeHover.reset();
        _projectionButtonHover = false;
        _projectionButtonPressed = false;
    }
    Refresh();
}

void ModelPreview::SetOrthographic(bool orthographic)
{
    if (camera3d->IsOrthographic() == orthographic) {
        return;
    }
    camera3d->SetOrthographic(orthographic);
    mWindowResized = true;
    Refresh();
}

std::optional<ViewCube::Placement> ModelPreview::GetViewCubePlacement() const
{
    if (!_showViewCube || !is3d) {
        return std::nullopt;
    }
    return ViewCube::Place((float)mWindowWidth, (float)mWindowHeight, (float)FromDIP((int)ViewCube::DEFAULT_HALF_EDGE),
                           ViewCube::Corner::TOP_RIGHT);
}

ViewCube::Angles ModelPreview::GetViewCubeAngles() const
{
    return { camera3d->GetAngleX(), camera3d->GetAngleY(), camera3d->GetAngleZ() };
}

std::optional<ViewCube::Region> ModelPreview::HitTestViewCube(const wxPoint& pt) const
{
    const auto placement = GetViewCubePlacement();
    if (!placement) {
        return std::nullopt;
    }
    return ViewCube::HitTest(GetViewCubeAngles(), *placement, (float)pt.x, (float)pt.y);
}

bool ModelPreview::HitTestProjectionButton(const wxPoint& pt) const
{
    const auto placement = GetViewCubePlacement();
    return placement && ViewCube::ProjectionButton(*placement).Contains((float)pt.x, (float)pt.y);
}

void ModelPreview::DrawViewCube()
{
    const auto placement = GetViewCubePlacement();
    if (!placement || isOffscreenCapture()) {
        return;
    }
    if (_viewCubeFont == nullptr) {
        _viewCubeFont = currentContext->createTextureForFont(xlFontInfo::FindFont(ViewCube::FONT_SIZE));
    }
    ViewCube::Draw(currentContext, ProjViewMatrix, (float)mWindowWidth, (float)mWindowHeight, GetViewCubeAngles(), *placement,
                   _viewCubePressed ? _viewCubePressed : _viewCubeHover, _viewCubeFont);
    ViewCube::DrawProjectionButton(currentContext, ProjViewMatrix, (float)mWindowWidth, (float)mWindowHeight, *placement,
                                   IsOrthographic(), _projectionButtonHover, _viewCubeFont);
}

void ModelPreview::RedrawForViewCube()
{
    if (xlights != nullptr) {
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "ModelPreview::RedrawForViewCube");
    }
}

bool ModelPreview::ViewCubeLeftDown(const wxMouseEvent& event)
{
    if (HitTestProjectionButton(event.GetPosition())) {
        SetFocus();
        _projectionButtonPressed = true;
        return true;
    }
    const auto hit = HitTestViewCube(event.GetPosition());
    if (!hit) {
        return false;
    }
    SetFocus();
    _viewCubePressed = hit;
    _viewCubeDragging = false;
    // Many Linux window managers keep Alt-click for themselves, so Ctrl works too.
    _viewCubePressFrames = event.AltDown() || event.ControlDown();
    _viewCubePressX = event.GetX();
    _viewCubePressY = event.GetY();
    // The cube sits in the corner, so an orbit started on it soon leaves the window.
    if (!HasCapture()) {
        CaptureMouse();
    }
    RedrawForViewCube();
    return true;
}

bool ModelPreview::ViewCubeMotion(const wxMouseEvent& event)
{
    if (_projectionButtonPressed) {
        if (event.LeftIsDown()) {
            return true;
        }
        _projectionButtonPressed = false; // the button-up was missed
    }
    if (_viewCubePressed) {
        if (!event.LeftIsDown()) {
            EndViewCubePress(); // the button-up was missed
            RedrawForViewCube();
            return true;
        }
        const int dx = event.GetX() - _viewCubePressX;
        const int dy = event.GetY() - _viewCubePressY;
        if (!_viewCubeDragging && (std::abs(dx) > CameraNavigation::CLICK_TOLERANCE || std::abs(dy) > CameraNavigation::CLICK_TOLERANCE)) {
            _viewCubeDragging = true;
            _viewCubeTimer.Stop();
            SetCameraView(0, 0, false, true);
        }
        if (_viewCubeDragging) {
            SetCameraView(dx, dy, false);
            RedrawForViewCube();
        }
        return true;
    }

    // A drag that started elsewhere may pass over the cube.
    const bool anyButton = event.LeftIsDown() || event.MiddleIsDown() || event.RightIsDown();
    const auto hit = anyButton ? std::nullopt : HitTestViewCube(event.GetPosition());
    const bool onButton = !anyButton && HitTestProjectionButton(event.GetPosition());
    if (hit != _viewCubeHover || onButton != _projectionButtonHover) {
        _viewCubeHover = hit;
        _projectionButtonHover = onButton;
        RedrawForViewCube();
    }
    return hit.has_value() || onButton;
}

bool ModelPreview::ViewCubeLeftUp(const wxMouseEvent& event, const std::function<std::optional<ViewCube::Bounds>()>& frame)
{
    if (_projectionButtonPressed) {
        _projectionButtonPressed = false;
        if (HitTestProjectionButton(event.GetPosition())) {
            SetOrthographic(!IsOrthographic());
        }
        RedrawForViewCube();
        return true;
    }
    if (!_viewCubePressed) {
        return false;
    }
    const ViewCube::Region region = *_viewCubePressed;
    // Released somewhere else, the click was called off.
    const bool click = !_viewCubeDragging && HitTestViewCube(event.GetPosition()) == _viewCubePressed;
    EndViewCubePress();
    if (click) {
        TurnToViewCubeRegion(region, _viewCubePressFrames ? frame() : std::nullopt);
    }
    _viewCubeHover = HitTestViewCube(event.GetPosition());
    RedrawForViewCube();
    return true;
}

void ModelPreview::ViewCubeLeave()
{
    // While captured, a drag on the cube carries on outside the window.
    if ((_viewCubeHover || _projectionButtonHover) && !_viewCubePressed) {
        _viewCubeHover.reset();
        _projectionButtonHover = false;
        RedrawForViewCube();
    }
}

void ModelPreview::EndViewCubePress()
{
    if (!_viewCubePressed) {
        return;
    }
    if (_viewCubeDragging) {
        SetCameraView(0, 0, true);
    }
    _viewCubePressed.reset();
    _viewCubeDragging = false;
    if (HasCapture()) {
        ReleaseMouse();
    }
}

void ModelPreview::TurnToViewCubeRegion(const ViewCube::Region& region, const std::optional<ViewCube::Bounds>& frame)
{
    const float aspect = mWindowHeight > 0 ? (float)mWindowWidth / (float)mWindowHeight : 1.0f;
    _viewCubeTurn.Start(*camera3d, region, frame, aspect);
    _viewCubeTurnStart = std::chrono::steady_clock::now();
    _viewCubeTimer.Start(15);
}

void ModelPreview::OnViewCubeTimer(wxTimerEvent& event)
{
    const float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - _viewCubeTurnStart).count();
    const auto state = is3d ? _viewCubeTurn.Step(*camera3d, ms) : ViewCube::Turn::State::INTERRUPTED;
    if (state != ViewCube::Turn::State::MOVING) {
        _viewCubeTimer.Stop();
    }
    if (state == ViewCube::Turn::State::INTERRUPTED) {
        return; // the drag that took over is measuring from its own start
    }
    SetCameraView(0, 0, false, true);
    mWindowResized = true;
    if (!_viewCubePressed) {
        // The cube turns under a pointer that has not moved.
        _viewCubeHover = HitTestViewCube(ScreenToClient(wxGetMousePosition()));
    }
    RedrawForViewCube();
}

ModelGroup* ModelPreview::GetSelectedModelGroup()
{
    if (xlights != nullptr) {
        return xlights->GetSelectedModelGroup();
    }
    return nullptr;
}

const std::vector<Model*> &ModelPreview::GetModels() {
    tmpModelList.clear();
    if (xlights) {
        // PreviewModels and the layout-group model lists are cached and only
        // rebuilt by UpdateModelsList, which runs as deferred ASAP work — a
        // model delete bumps the AllModels generation before that rebuild, so
        // a paint or mouse event landing in that window would walk freed
        // Model pointers. When the generation has moved, return a copy
        // filtered down to models that still exist.
        const bool stale = xlights->AllModels.GetModelGeneration() != xlights->PreviewModelsGeneration;
        if (currentLayoutGroup == "Default") {
            if (additionalModel == nullptr && !stale) {
                return xlights->PreviewModels;
            } else {
                tmpModelList = xlights->PreviewModels;
            }
        } else if (currentLayoutGroup == "All Models") {
            for (auto a : xlights->AllModels) {
                if (a.second->GetDisplayAs() != DisplayAsType::ModelGroup) {
                    tmpModelList.push_back(a.second);
                }
            }
        } else if (currentLayoutGroup == "Unassigned") {
            for (auto a : xlights->AllModels) {
                if (a.second->GetLayoutGroup() == "Unassigned") {
                    if (a.second->GetDisplayAs() != DisplayAsType::ModelGroup) {
                        tmpModelList.push_back(a.second);
                    }
                }
            }
        } else {
            bool foundGrp = false;
            for (auto& [gname, grp] : xlights->LayoutGroups) {
                if (currentLayoutGroup == gname) {
                    foundGrp = true;
                    if (additionalModel == nullptr && !stale) {
                        return grp->GetModels();
                    } else {
                        tmpModelList = grp->GetModels();
                    }
                    break;
                }
            }
            if (!foundGrp) {
                tmpModelList = xlights->PreviewModels;
            }
        }

        if (stale && !tmpModelList.empty()) {
            // membership test must not dereference the (possibly freed)
            // cached pointers, so build the live set from AllModels
            std::unordered_set<const Model*> live;
            for (const auto& a : xlights->AllModels) {
                live.insert(a.second);
                for (const auto* sm : a.second->GetSubModels()) {
                    live.insert(sm);
                }
            }
            tmpModelList.erase(std::remove_if(tmpModelList.begin(), tmpModelList.end(),
                                              [&live](const Model* m) { return live.find(m) == live.end(); }),
                               tmpModelList.end());
        }
    }
    if (additionalModel != nullptr) {
        tmpModelList.push_back(additionalModel);
    }

    return tmpModelList;
}

bool ModelPreview::ValidateModels(const std::vector<Model*>models, const ModelManager& mm)
{
    
    for (const auto& it : models) {
        if (it->GetDisplayAs() != DisplayAsType::SubModel) {
            bool found = false;
            for (auto it2 : mm) {
                if (it2.second == it) {
                    found = true;
                    break;
                }
            }
            if (!found) {
                // pointer to a non-existent model found ... not good
                wxASSERT(false);
                spdlog::error("Validating models in model preview {} found model that was not valid. This may crash!!!!", (const char*)GetName().c_str());
                return false;
            }
        }
    }
    //spdlog::debug("Validating models in model preview {} ALL OK", (const char*)GetName().c_str());
    return true;
}

// Checks that all models in the preview are valid
bool ModelPreview::ValidateModels(const ModelManager& mm)
{
    // this will actually double validate in debug builds
    return ValidateModels(GetModels(), mm);
}

void ModelPreview::SetModel(const Model* model, bool wiring, bool highlightFirst) {
    if (model != nullptr) {
        _wiring = wiring;
        _highlightFirst = highlightFirst;
        this->xlights = xLightsApp::GetFrame();
        currentModel = model->GetName();
    } else {
        _wiring = false;
        _highlightFirst = false;
        currentModel = "";
    }
}

void ModelPreview::mouseWheelMoved(wxMouseEvent& event) {
    if (event.GetWheelRotation() == 0) {
        //rotation of 0 is sometimes generated for other gestures (pinch/zoom), ignore
        return;
    }
    if (!m_wheel_down) {
        bool fromTrackPad = IsMouseEventFromTouchpad();
        if (is3d && event.ShiftDown() && !event.ControlDown()) {
            float new_x = event.GetWheelAxis() == wxMOUSE_WHEEL_VERTICAL ? 0 : -event.GetWheelRotation();
            float new_y = event.GetWheelAxis() == wxMOUSE_WHEEL_VERTICAL ? event.GetWheelRotation() : 0;
            if (std::abs(event.GetWheelRotation()) >= event.GetWheelDelta()) {
                new_x /= 4.0f;
                new_y /= 4.0f;
            }

            // account for grid rotation
            float angleX = glm::radians(GetCameraRotationX());
            float angleY = glm::radians(GetCameraRotationY());
            float delta_x = 0.0f;
            float delta_y = 0.0f;
            float delta_z = 0.0f;
            bool top_view = (angleX > glm::radians(45.0f)) && (angleX < glm::radians(135.0f));
            bool bottom_view = (angleX > glm::radians(225.0f)) && (angleX < glm::radians(315.0f));
            bool upside_down_view = (angleX >= glm::radians(135.0f)) && (angleX <= glm::radians(225.0f));
            if (top_view) {
                delta_x = new_x * std::cos(angleY) - new_y * std::sin(angleY);
                delta_z = new_y * std::cos(angleY) + new_x * std::sin(angleY);
            }
            else if (bottom_view) {
                delta_x = -new_x * std::sin(angleY) - new_y * std::cos(angleY);
                delta_z = new_y * std::sin(angleY) - new_x * std::cos(angleY);
            }
            else {
                delta_x = new_x * std::cos(angleY);
                delta_y = new_y;
                delta_z = new_x * std::sin(angleY);
                if (!upside_down_view) {
                    delta_y *= -1.0f;
                }
            }
            delta_x *= GetZoom() * 2.0f;
            delta_y *= GetZoom() * 2.0f;
            delta_z *= GetZoom() * 2.0f;
            SetPan(delta_x, delta_y, delta_z);
        } else if (!fromTrackPad || event.ControlDown()) {
            float delta = event.GetWheelRotation() > 0 ? -0.1f : 0.1f;
            if (fromTrackPad) {
                float f = event.GetWheelRotation();
                delta = -f / 100.0f;
            }
            SetZoomDelta(delta);
        } else {
            float delta_x = event.GetWheelAxis() == wxMOUSE_WHEEL_VERTICAL ? 0 : -event.GetWheelRotation();
            float delta_y = event.GetWheelAxis() == wxMOUSE_WHEEL_VERTICAL ? -event.GetWheelRotation() : 0;
            if (is3d) {
                SetCameraView(delta_x, delta_y, false);
                SetCameraView(0, 0, true);
            } else {
                if (!fromTrackPad) {
                    delta_x *= GetZoom() * 2.0f;
                    delta_y *= GetZoom() * 2.0f;
                }
                SetPan(delta_x, delta_y, 0.0f);
                m_last_mouse_x = event.GetX();
                m_last_mouse_y = event.GetY();
            }
        }
    }
    if (xlights != nullptr) {
        if (xlights->GetPlayStatus() == PLAY_TYPE_STOPPED || xlights->GetPlayStatus() == PLAY_TYPE_MODEL_PAUSED || xlights->GetPlayStatus() == PLAY_TYPE_EFFECT_PAUSED) {
            Refresh();
            Update();
            if ((xlights->GetPlayStatus() == PLAY_TYPE_MODEL_PAUSED || xlights->GetPlayStatus() == PLAY_TYPE_EFFECT_PAUSED) && currentModel == "&---none---&") {
                Render(xlights->GetCurrentPlayTime(), xlights->_seqData, xlights->GetCurrentPlayTime() / xlights->_seqData.FrameTime());
            }
        }
    }
    event.ResumePropagation(1);
    event.Skip(); // continue the event
}

void ModelPreview::mouseMiddleDown(wxMouseEvent& event) {
    m_wheel_down = true;
    m_last_mouse_x = event.GetX();
    m_last_mouse_y = event.GetY();
}

void ModelPreview::mouseMiddleUp(wxMouseEvent& event) {
    m_wheel_down = false;
    EndNavigation();
}

void ModelPreview::mouseRightUp(wxMouseEvent& event) {
    EndNavigation();
    if (_navRightPending) {
        _navRightPending = false;
        if (_navTracker.RightUpIsClick(event.GetX(), event.GetY())) {
            ShowContextMenu();
        }
    }
}

void ModelPreview::Paint(wxPaintEvent& event)
{
    wxPaintDC dc(this);
    render();
}
void ModelPreview::render()
{
    if (mIsDrawing) return;

    if (currentModel == "&---none---&") {
        if (!StartDrawing(mPointSize, true)) return;
        Render();
        EndDrawing();
    } else {
        Model *model = xlights ? xlights->GetModel(currentModel) : nullptr;
        if (model != nullptr) {
            if (is3d) {
                RenderModel(model, _wiring, _highlightFirst);
            } else {
                model->DisplayEffectOnWindow(this, PIXEL_SIZE_ON_DIALOGS);
            }
        } else {
            if (!StartDrawing(mPointSize, true)) return;
            EndDrawing();
        }
    }
}

void ModelPreview::RenderModels(const std::vector<Model*>& models, bool isModelSelected, bool highlightFirst)
{
    float minx = 999999;
    float maxx = -999999;
    float miny = 999999;
    float maxy = -999999;
    const xlColor* defColor = ColorManager::instance()->GetColorPtr(ColorManager::COLOR_MODEL_DEFAULT);
    const xlColor* selColor = ColorManager::instance()->GetColorPtr(ColorManager::COLOR_MODEL_SELECTED);
    const xlColor* overlapColor = ColorManager::instance()->GetColorPtr(ColorManager::COLOR_MODEL_OVERLAP);
    const xlColor* notOnControllerColor = ColorManager::instance()->GetColorPtr(ColorManager::COLOR_MODEL_NOT_ON_CONTROLLER);
    bool controllersTabActive = _controllerObjectContext == ControllerObjectContext::LayoutEditorControllerTab;
    const xlColor* inVisualiserColor = ColorManager::instance()->GetColorPtr(ColorManager::COLOR_MODEL_IN_VISUALISER);
    // The visualiser floats over whichever page is showing, so this highlight is
    // not tied to the Controllers page the way the not-on-controller one is. It
    // still only belongs on the layout editor's own preview.
    bool layoutEditorPreview = _controllerObjectContext != ControllerObjectContext::None;

    // In 3D, walk models back-to-front by camera-space Z of the model centre so that
    // alpha-blended pixels from one model composite correctly over models behind them.
    // This only orders between non-intersecting models; intersecting transparent meshes
    // still need OIT to look perfect.
    std::vector<Model*> sortedModels;
    const std::vector<Model*>* iterModels = &models;
    if (is3d) {
        sortedModels.reserve(models.size());
        std::vector<std::pair<Model*, float>> keyed;
        keyed.reserve(models.size());
        for (auto m : models) {
            float z = 0.0f;
            if (xlights != nullptr && (xlights->AllModels.IsModelValid(m) || xlights->IsNewModel(m))) {
                glm::vec3 c = m->GetModelScreenLocation().GetCenterPosition();
                z = (ViewMatrix * glm::vec4(c, 1.0f)).z;
            }
            keyed.emplace_back(m, z);
        }
        std::stable_sort(keyed.begin(), keyed.end(),
                         [](const std::pair<Model*, float>& a, const std::pair<Model*, float>& b) {
                             return a.second < b.second;
                         });
        for (const auto& kv : keyed) {
            sortedModels.push_back(kv.first);
        }
        iterModels = &sortedModels;
    }

    for (auto m : *iterModels) {
        if (xlights->AllModels.IsModelValid(m) || xlights->IsNewModel(m)) { // this IsModelValid should not be necessary but we are getting crashes due to invalid models

            if (xlights->IsNewModel(m)) {
                xlights->AddTraceMessage("ModelPreview::RenderModels IsNewModel was true.");
            }

            const xlColor* color = defColor;
            if (m->HighlightedInVisualiser && layoutEditorPreview) {
                color = inVisualiserColor;
            }
            else if (m->NotOnController && controllersTabActive) {
                color = notOnControllerColor;
            }
            else if (m->Selected() || m->GroupSelected()) {
                color = selColor;
            }
            else if (const xlColor* other = layoutEditorPreview && CollabLayoutOverlay::Current() != nullptr ? CollabLayoutOverlay::Current()->SelectedColour(m) : nullptr) {
                // Someone else in a collaboration session has it selected.
                color = other;
            }
            else if (m->Overlapping && isModelSelected) {
                color = overlapColor;
            }
            if (!allowSelected) {
                color = ColorManager::instance()->GetColorPtr(ColorManager::COLOR_MODEL_DEFAULT);
            }

            // Port highlight: color only the nodes belonging to the selected port/string.
            auto psh = _portStringHighlight.end();
            auto pch = _portChannelHighlight.end();
            if (!_portStringHighlight.empty() || !_portChannelHighlight.empty()) {
                const std::string& mname = m->GetName();
                psh = _portStringHighlight.find(mname);
                pch = _portChannelHighlight.find(mname);
            }
            const bool hasPortStringHighlight = (psh != _portStringHighlight.end() && psh->second >= 0);
            const bool hasPortChannelHighlight = (pch != _portChannelHighlight.end());
            // The per-node port highlight replaces the base colour outright, so the
            // model picked in the visualiser would never show its blue. Its
            // siblings keep the yellow/dim treatment.
            const bool visualiserPick = m->HighlightedInVisualiser && layoutEditorPreview;
            const bool hasPortHighlight = (hasPortStringHighlight || hasPortChannelHighlight) && !visualiserPick;

            if (m->GetDisplayAs() == DisplayAsType::SubModel && !m->GroupSelected() && !m->Selected()) {
                // we dont display submodels if they are not selected
            } else {
                float bounds[6];
                bounds[0] = bounds[1] = bounds[2] = 999999;
                bounds[3] = bounds[4] = bounds[5] = -999999;

                // Node colors are part of the model's persistent state, so save the originals
                // here and restore them right after drawing to avoid leaking the highlight into
                // other render paths (e.g. playback) that also read per-node colors.
                std::vector<xlColor> savedNodeColors;
                if (hasPortHighlight) {
                    static const xlColor highlightColor = xlYELLOW;
                    static const xlColor dimColor(30, 30, 30);
                    const size_t nodeCount = m->GetNodeCount();
                    savedNodeColors.resize(nodeCount);
                    for (size_t n = 0; n < nodeCount; ++n) {
                        savedNodeColors[n] = m->GetNodeColor(n);
                    }
                    if (hasPortChannelHighlight) {
                        const uint32_t firstChan = pch->second.first;
                        const uint32_t lastChan = pch->second.second;
                        for (size_t n = 0; n < nodeCount; ++n) {
                            const int32_t nodeChan = m->NodeStartChannel(n);
                            if (nodeChan >= (int32_t)firstChan && nodeChan <= (int32_t)lastChan)
                                m->SetNodeColor(n, highlightColor);
                            else
                                m->SetNodeColor(n, dimColor);
                        }
                    } else {
                        const int highlightStr = psh->second;
                        for (size_t n = 0; n < nodeCount; ++n) {
                            if (m->GetNodePhysicalStringIndex(n) == highlightStr)
                                m->SetNodeColor(n, highlightColor);
                            else
                                m->SetNodeColor(n, dimColor);
                        }
                    }
                    color = nullptr; // DisplayModelOnWindow reads per-node colors when c == nullptr
                }

                m->DisplayModelOnWindow(this, currentContext, solidProgram, transparentProgram, is3d,
                                        color, allowSelected, false, highlightFirst, 0, bounds);

                if (!savedNodeColors.empty()) {
                    for (size_t n = 0; n < savedNodeColors.size(); ++n) {
                        m->SetNodeColor(n, savedNodeColors[n]);
                    }
                }

                if (color == selColor && bounds[0] != 999999 && bounds[3] != -999999) {
                    m->GetModelScreenLocation().TranslatePoint(bounds[0], bounds[1], bounds[2]);
                    m->GetModelScreenLocation().TranslatePoint(bounds[3], bounds[4], bounds[5]);
                    minx = std::min(minx, bounds[0]);
                    minx = std::min(minx, bounds[3]);
                    maxx = std::max(maxx, bounds[0]);
                    maxx = std::max(maxx, bounds[3]);

                    miny = std::min(miny, bounds[1]);
                    miny = std::min(miny, bounds[4]);
                    maxy = std::max(maxy, bounds[1]);
                    maxy = std::max(maxy, bounds[4]);
                }
                // Because submodels are not always in the list (but sometimes are) I am going to have to go looking for selected submodels
                if (allowSelected) {
                    color = selColor;
                    for (auto& sm : m->GetSubModels()) {
                        if (sm->GroupSelected() || sm->Selected()) {
                            float bounds[6];
                            bounds[0] = bounds[1] = bounds[2] = 999999;
                            bounds[3] = bounds[4] = bounds[5] = -999999;
                            
                            sm->DisplayModelOnWindow(this, currentContext, solidProgram, transparentProgram, is3d,
                                                     color, allowSelected, false, highlightFirst, 0, bounds);

                            if (color == selColor && bounds[0] != 999999 && bounds[3] != -999999) {
                                m->GetModelScreenLocation().TranslatePoint(bounds[0], bounds[1], bounds[2]);
                                m->GetModelScreenLocation().TranslatePoint(bounds[3], bounds[4], bounds[5]);
                                minx = std::min(minx, bounds[0]);
                                minx = std::min(minx, bounds[3]);
                                maxx = std::max(maxx, bounds[0]);
                                maxx = std::max(maxx, bounds[3]);

                                miny = std::min(miny, bounds[1]);
                                miny = std::min(miny, bounds[4]);
                                maxy = std::max(maxy, bounds[1]);
                                maxy = std::max(maxy, bounds[4]);
                            }
                        }
                    }
                }
            }
        } else {
            xlights->AddTraceMessage("ModelPreview::RenderModels found an invalid model ... skipped.");
            wxASSERT(false); // why did we get here
        }
    }

    auto mg = GetSelectedModelGroup();
    if (minx != 999999 && !Is3D() && mg != nullptr && xlights->AllModels.IsModelValid(mg)) {
        last_minx = minx;
        last_miny = miny;
        last_maxx = maxx;
        last_maxy = maxy;
        if (!mg->GetCentreDefined()) {
            int offx = static_cast<int>(mg->GetXCentreOffset());
            int offy = static_cast<int>(mg->GetYCentreOffset());
            float cx = (minx + maxx) / 2.0f + (offx * (maxx - minx)) / 2000.0f;
            float cy = (miny + maxy) / 2.0f + (offy * (maxy - miny)) / 2000.0f;
            DrawGroupCentre(cx, cy);
            mg->SetCentreX(cx);
            mg->SetCentreY(cy);
            mg->SetCentreDefined(offx != 0 || offy != 0);
            mg->SetCentreMinx(minx);
            mg->SetCentreMiny(miny);
            mg->SetCentreMaxx(maxx);
            mg->SetCentreMaxy(maxy);
        } else {
            DrawGroupCentre( mg->GetCentreX(), mg->GetCentreY());
            // Check whether model group boundaries have changed
            int xminx = mg->GetCentreMinx();
            int xminy = mg->GetCentreMiny();
            int xmaxx = mg->GetCentreMaxx();
            int xmaxy = mg->GetCentreMaxy();
            if (xminx != (int)minx || xminy != (int)miny || xmaxx != (int)maxx || xmaxy != (int)maxy) {
                // need to calc new offsets
                float cx = mg->GetCentreX();
                float cy = mg->GetCentreY();
                float offsetX = ((cx - ((minx + maxx) / 2.0f)) * 2000.0f) / (maxx - minx);
                float offsetY = ((cy - ((miny + maxy) / 2.0f)) * 2000.0f) / (maxy - miny);
                mg->SetXCentreOffset(offsetX);
                mg->SetYCentreOffset(offsetY);
                mg->SetCentreMinx(minx);
                mg->SetCentreMiny(miny);
                mg->SetCentreMaxx(maxx);
                mg->SetCentreMaxy(maxy);
                xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS, "LayoutPanel::RenderModels::DrawGroupCentre", nullptr, nullptr, mg->GetName());
            }
        }
    }
}

void ModelPreview::DrawGroupCentre(float x, float y)
{
    auto acc = solidProgram->getAccumulator();
    int start = acc->getCount();
    int crosshairChoice = xlights->GetCrosshairSize();

    float factor = 1;
    if (!Is3D()) {
        // Mimic Handle Scaling behavior
        float zoom = GetCameraZoomForHandles();
        int scale = GetHandleScale();
        static float CENTER_MARK_WIDTH = 0.5f;
        float rs = scale;
        rs /= 2.0f;
        rs += 1.0f;
        rs *= 12.0f;
        float center_width = std::max(CENTER_MARK_WIDTH, CENTER_MARK_WIDTH * zoom * rs);
        factor = center_width * 0.40f;                   // adjust this for ideal size.
        factor = std::min(std::max(factor, 1.0f), 10.0f); // sanity check
        switch (crosshairChoice) {
        case 0:
            factor *= 1.25f;
            break;
        case 1:
            // No changes needed
            break;
        case 2:
            factor *= 0.5f;
            break;
        case 3:
            factor *= 0.20f;
            break;
        case 4:
            factor = 0.0f;
            break;
        default:
            break;
        }
    }
    if (factor > 0) {
        acc->AddRectAsTriangles(x - 20.5f * factor, y - 1.5f * factor, x + 20.5f * factor, y + 1.5f * factor, xlREDTRANSLUCENT);
        acc->AddRectAsTriangles(x - 1.5f * factor, y - 20.5f * factor, x + 1.5f * factor, y + 20.5f * factor, xlREDTRANSLUCENT);
    }

    int end = acc->getCount();
    solidProgram->addStep([start, end, this, acc](xlGraphicsContext* ctx) {
        ctx->drawTriangles(acc, start, end - start);
    });
}

void ModelPreview::SetCenterOffset(ModelGroup* mg, int x, int y)
{
    float offsetX = ((x - ((last_minx + last_maxx) / 2.0f)) * 2000.0f) / (last_maxx - last_minx);
    float offsetY = ((y - ((last_miny + last_maxy) / 2.0f)) * 2000.0f) / (last_maxy - last_miny);
    mg->SetXCentreOffset(offsetX);
    mg->SetYCentreOffset(offsetY);
    mg->SetCentreX( x );
    mg->SetCentreY( y );
    mg->SetCentreDefined( true );
}

void ModelPreview::DrawNodeNumbers(Model* m, const std::vector<bool>& lit)
{
    if (m == nullptr || !solidProgram || !currentContext || mWindowWidth == 0 || mWindowHeight == 0) {
        return;
    }
    const xlFontInfo& font = xlFontInfo::FindFont(20);
    if (!_fontTexture) {
        _fontTexture = currentContext->createTextureForFont(font);
    }
    if (!_fontTexture) {
        return;
    }
    const float wW = (float)mWindowWidth;
    const float wH = (float)mWindowHeight;

    NodeLabelCache& c = _nodeLabelCache;
    const bool cacheHit = c.labels && c.model == m->GetName() && c.changeCount == m->GetChangeCount() &&
                          c.width == mWindowWidth && c.height == mWindowHeight && c.projView == ProjViewMatrix && c.lit == lit;
    if (!cacheHit) {
        const auto start = std::chrono::steady_clock::now();
        std::vector<std::pair<float, float>> pos;
        m->GetNodePreviewPositions(this, pos);
        // Node index to Y-up window px; false when it has no position or is off screen.
        auto toScreen = [&](size_t i, float& sx, float& sy) {
            if (i >= pos.size() || pos[i].first == Model::NO_PREVIEW_POSITION) return false;
            glm::vec4 ndc = ProjViewMatrix * glm::vec4(pos[i].first, pos[i].second, 0.0f, 1.0f);
            if (ndc.w <= 0.0f) return false;
            ndc /= ndc.w;
            sx = (ndc.x + 1.0f) * wW * 0.5f;
            sy = (ndc.y + 1.0f) * wH * 0.5f;
            return sx >= 0.0f && sx <= wW && sy >= 0.0f && sy <= wH;
        };
        std::vector<xlnodelabels::NodeLabelInput> in;
        in.reserve(pos.size());
        for (size_t i = 0; i < pos.size(); ++i) {
            float sx, sy;
            if (!toScreen(i, sx, sy)) continue;
            in.push_back({ (int)i + 1, sx, sy, i < lit.size() && lit[i] });
        }

        // Keep labels the same apparent size if this canvas ever draws in backing pixels.
        const float pixelScale = drawingUsingLogicalSize() ? 1.0f : std::max(1.0f, (float)getBackingScaleFactor());
        const float height = xlnodelabels::LabelHeight(in, pixelScale);
        const float factor = (float)font.getSize() / height;
        const float charRatio = font.widthOf("0", factor) / height;
        // String starts, marked like the wiring view, sit just below their dot; node numbers sit above it.
        std::vector<int> stringOf(pos.size());
        for (size_t i = 0; i < pos.size(); ++i) {
            stringOf[i] = m->GetNodePhysicalStringIndex(i);
        }
        auto starts = std::make_shared<std::vector<xlnodelabels::NodeLabel>>();
        const std::vector<int> startNodes = xlnodelabels::StringStartNodes(stringOf);
        for (size_t k = 0; k < startNodes.size(); ++k) {
            const size_t i = (size_t)startNodes[k] - 1;
            float sx, sy;
            if (!toScreen(i, sx, sy)) continue;
            const int str = stringOf[i] >= 0 ? stringOf[i] + 1 : (int)k + 1;
            starts->push_back({ str, sx, sy - height / 2.0f - pixelScale });
        }
        // Sit each label just above its dot so the dot stays visible.
        for (auto& p : in) {
            p.y += height / 2.0f + pixelScale;
        }
        auto isLit = std::make_shared<std::vector<bool>>(pos.size() + 1, false);
        for (const auto& p : in) {
            (*isLit)[p.node] = p.lit;
        }

        c.labels = std::make_shared<const std::vector<xlnodelabels::NodeLabel>>(xlnodelabels::PlaceLabels(in, height, charRatio));
        c.isLit = isLit;
        c.starts = starts;
        c.labelHeight = height;
        c.factor = factor;
        c.model = m->GetName();
        c.changeCount = m->GetChangeCount();
        c.width = mWindowWidth;
        c.height = mWindowHeight;
        c.projView = ProjViewMatrix;
        c.lit = lit;
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        spdlog::debug("Node numbers for {}: {} nodes, {} labels, {} string starts placed in {:.2f} ms", m->GetName(), pos.size(), c.labels->size(), c.starts->size(), ms);
    }
    if (c.labels->empty() && c.starts->empty()) return;

    // Screen-space overlay: replace the 2D/3D MVP with a Y-down window-pixel ortho.
    const glm::mat4 target = glm::ortho(0.0f, wW, 0.0f, wH) *
                             glm::scale(glm::mat4(1.0f), glm::vec3(1.0f, -1.0f, 1.0f)) *
                             glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -wH, 0.0f));
    const glm::mat4 screenTransform = glm::inverse(ProjViewMatrix) * target;
    xlTexture* tex = _fontTexture;
    solidProgram->addStep([labels = c.labels, isLit = c.isLit, starts = c.starts, height = c.labelHeight, factor = c.factor, wH, screenTransform, tex](xlGraphicsContext* ctx) {
        const xlFontInfo& font = xlFontInfo::FindFont(20);
        xlVertexTextureAccumulator* litAcc = ctx->createVertexTextureAccumulator();
        xlVertexTextureAccumulator* offAcc = ctx->createVertexTextureAccumulator();
        xlVertexTextureAccumulator* startAcc = ctx->createVertexTextureAccumulator();
        for (const auto& st : *starts) {
            const std::string text = "S" + std::to_string(st.node);
            const float x = st.x - font.widthOf(text, factor) / 2.0f;
            const float yBase = (wH - st.y) + height / 2.0f;
            font.populate(*startAcc, x, yBase, text, factor);
        }
        for (const auto& l : *labels) {
            const std::string text = std::to_string(l.node);
            const float x = l.x - font.widthOf(text, factor) / 2.0f;
            const float yBase = (wH - l.y) + height / 2.0f;
            font.populate((*isLit)[l.node] ? *litAcc : *offAcc, x, yBase, text, factor);
        }
        ctx->PushMatrix();
        ctx->enableBlending();
        ctx->ApplyMatrix(screenTransform);
        if (offAcc->getCount() > 0) ctx->drawTexture(offAcc, tex, xlLIGHT_GREY);
        if (litAcc->getCount() > 0) ctx->drawTexture(litAcc, tex, xlYELLOW);
        if (startAcc->getCount() > 0) ctx->drawTexture(startAcc, tex, xlGREEN);
        ctx->PopMatrix();
        delete litAcc;
        delete offAcc;
        delete startAcc;
    });
}

void ModelPreview::RenderModel(Model* m, bool wiring, bool highlightFirst, int highlightpixel)
{
    const xlColor* defColor = ColorManager::instance()->GetColorPtr(ColorManager::COLOR_MODEL_DEFAULT);

    if (StartDrawing(mPointSize)) {
        m->DisplayModelOnWindow(this, currentContext, solidProgram, transparentProgram, is3d, defColor, false, wiring, highlightFirst, highlightpixel);
        EndDrawing();
    }
}

void ModelPreview::Render()
{
    const std::vector<Model*>& models = GetModels();
    if (!models.empty()) {
        bool isModelSelected = false;
        std::map<int32_t, std::list<Model*>> sortedModels;
        for (auto& m : models) {
            if (xlights->AllModels.IsModelValid(m) || xlights->IsNewModel(m)) { // this IsModelValid should not be necessary but we are getting crashes due to invalid models
                if (m->Selected() || m->GroupSelected()) {
                    isModelSelected = true;
                }
                auto p = ProjViewMatrix * glm::vec4(m->GetHcenterPos(), m->GetVcenterPos(), m->GetDcenterPos(), 1);
                int z = std::round(p.z * 100);
                sortedModels[z].push_back(m);
            } else {
                wxASSERT(false); // why did we get here
            }
        }
        std::vector<Model*> smodels;
        smodels.reserve(models.size());
        for (auto iter = sortedModels.rbegin(); iter != sortedModels.rend(); ++iter) {
            //create a new vector sorted order, drawing from back to front
            for (auto m : iter->second) {
                smodels.push_back(m);
            }
        }
        RenderModels(smodels, isModelSelected, _showFirstPixel);
    }

    // draw all the view objects. Most are 3D-only; those that opt out of
    // GetIs3dOnly (controller boxes) also draw in the 2D preview.
    if (xlights != nullptr && solidViewObjectProgram != nullptr && transparentViewObjectProgram != nullptr) {
        for (const auto& it : xlights->AllObjects) {
            ViewObject* view_object = it.second;
            if (!ShouldDrawViewObject(view_object)) continue;
            view_object->Draw(this, currentContext, solidViewObjectProgram, transparentViewObjectProgram, allowSelected);
        }
    }
}

// Controller objects are the only view objects whose visibility depends on
// which preview is drawing. Everything else always draws.
bool ModelPreview::ShouldDrawViewObject(const ViewObject* view_object) const
{
    if (view_object == nullptr) {
        return false;
    }
    // Terrain, gridlines, meshes and images are 3D-only; only objects that opt
    // out are drawn in a 2D preview.
    if (!is3d && view_object->GetIs3dOnly()) {
        return false;
    }
    const ControllerObject* co = dynamic_cast<const ControllerObject*>(view_object);
    if (co == nullptr) {
        return true;
    }
    if (!co->ShouldDrawIn(_controllerObjectContext)) {
        return false;
    }
    // Orphan (controller gone) - keep the object so its placement survives a
    // later merge, but don't draw a box for a controller that isn't there.
    return xlights != nullptr && xlights->GetOutputManager()->GetController(co->GetControllerName()) != nullptr;
}

void ModelPreview::Render(uint32_t frameTime, const SequenceData& seqData, int frame, bool swapBuffers/*=true*/) {
    const unsigned char* data = seqData[frame][0];
    currentFrameTime = frameTime;
    if (StartDrawing(mPointSize)) {
        const std::vector<Model*> &models = GetModels();
        std::map<int32_t, std::list<Model*>> sortedModels;
        for (auto m : models) {
            ReplayPreviewFrames(*m, *this, seqData, frameTime, [this](uint32_t ms) { currentFrameTime = ms; });
            int NodeCnt = m->GetNodeCount();
            for (int n = 0; n < NodeCnt; ++n) {
                int start = m->NodeStartChannel(n);
                m->SetNodeChannelValues(n, &data[start]);
            }
            auto p = ProjViewMatrix * glm::vec4(m->GetHcenterPos(), m->GetVcenterPos(), m->GetDcenterPos(), 1);
            int z = std::round(p.z * 100);
            sortedModels[z].push_back(m);
        }
        for (auto iter = sortedModels.rbegin(); iter != sortedModels.rend(); ++iter) {
            for (auto m : iter->second) {
                m->DisplayModelOnWindow(this, currentContext, solidProgram, transparentProgram, is3d);
            }
        }
        // draw all the view objects (see the note in the other Render overload)
        if (solidViewObjectProgram != nullptr && transparentViewObjectProgram != nullptr) {
            for (const auto& it : xlights->AllObjects) {
                ViewObject *view_object = it.second;
                if (!ShouldDrawViewObject(view_object)) continue;
                view_object->Draw(this, currentContext, solidViewObjectProgram, transparentViewObjectProgram, allowSelected);
            }
        }
        EndDrawing(swapBuffers);
    }
}

void ModelPreview::rightClick(wxMouseEvent& event) {
    if (!CameraNavigation::ContextMenuOnRightDown(GetNavigationStyle())) {
        // the right button also drags in this style, so the menu waits for the release
        SetFocus();
        auto buttons = ButtonsFromMouseEvent(event);
        buttons.right = true;
        _navTracker.RightDown(buttons, event.GetX(), event.GetY());
        _navRightPending = true;
        return;
    }
    ShowContextMenu();
}

void ModelPreview::ShowContextMenu() {
    if (xlights != nullptr) {
        if (currentLayoutGroup != "") {
            wxMenu mnu;
            if (allowPreviewChange) {
                wxMenuItem* item = mnu.Append(0x1001, "3D", wxEmptyString, wxITEM_CHECK);
                item->Check(is3d);
                if (is3d) {
                    mnu.Append(0x4001, _("Orthographic"), wxEmptyString, wxITEM_CHECK)->Check(IsOrthographic());
                }
                mnu.AppendSeparator();
                mnu.Append(1, "House Preview");
                int index = 2;
                _popupGroupNames.clear();
                for (auto& [gname, a] : xlights->LayoutGroups) {
                    mnu.Append(index++, gname);
                    _popupGroupNames.push_back(gname);
                }
                // ViewPoint menus
                mnu.AppendSeparator();
            }
            mnu.Append(0x2001, "Reset");
            if (allowPreviewChange) {
                mnu.Append(ID_PREVIEW_VIEWPOINT_DEFAULT_RESTORE, _("Restore Default ViewPoint"));
                mnu.AppendSeparator();
                if (is3d) {
                    if (xlights->viewpoint_mgr.GetNum3DCameras() > 0) {
                        wxMenu* mnuViewPoint = new wxMenu();
                        for (int i = 0; i < (int)xlights->viewpoint_mgr.GetNum3DCameras(); ++i) {
                            mnuViewPoint->Append(CAMERA_LOAD_BASE + i, xlights->viewpoint_mgr.GetCamera3D(i)->GetName());
                        }
                        mnuViewPoint->Connect(wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)& ModelPreview::OnPopup, nullptr, this);
                        mnu.Append(ID_VIEWPOINT3D, "Load ViewPoint", mnuViewPoint, "");
                    }
                } else {
                    if (xlights->viewpoint_mgr.GetNum2DCameras() > 0) {
                        wxMenu* mnuViewPoint = new wxMenu();
                        for (int i = 0; i < (int)xlights->viewpoint_mgr.GetNum2DCameras(); ++i) {
                            mnuViewPoint->Append(CAMERA_LOAD_BASE + i, xlights->viewpoint_mgr.GetCamera2D(i)->GetName());
                        }
                        mnuViewPoint->Connect(wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)& ModelPreview::OnPopup, nullptr, this);
                        mnu.Append(ID_VIEWPOINT2D, "Load ViewPoint", mnuViewPoint, "");
                    }
                }
            }
            wxWindow* topLevel = wxGetTopLevelParent(this);
            if (topLevel != xlights) {
                mnu.AppendSeparator();
                wxMenuItem* keepOnTopItem = mnu.Append(0x3001, "Keep on Top", wxEmptyString, wxITEM_CHECK);
                keepOnTopItem->Check(IsKeptOnTop());
            }
            mnu.Connect(wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)& ModelPreview::OnPopup, nullptr, this);
            PopupMenu(&mnu);
        }
    }
}

void ModelPreview::OnPopup(wxCommandEvent& event)
{
    // Menu IDs: 1 = "House Preview", 2..N+1 = layout groups (matching _popupGroupNames[0..N-1])
    int id = event.GetId() - 1; // id=0 → House Preview, id=1..N → layout groups
    if (xlights) {
        if (id == 0) {
            currentLayoutGroup = "Default";
            SetBackgroundBrightness(xlights->GetDefaultPreviewBackgroundBrightness(), xlights->GetDefaultPreviewBackgroundAlpha());
            SetbackgroundImage(xlights->GetDefaultPreviewBackgroundImage());
        } else if (id > 0 && id <= (int)_popupGroupNames.size()) {
            std::string groupName = _popupGroupNames[id - 1];
            auto it = xlights->LayoutGroups.find(groupName);
            if (it != xlights->LayoutGroups.end()) {
                currentLayoutGroup = groupName;
                SetBackgroundBrightness(it->second->GetBackgroundBrightness(), it->second->GetBackgroundAlpha());
                SetbackgroundImage(it->second->GetBackgroundImage());
            }
        }
    } else {
        //if xlights isn't set, just return as there is nothing we can do (shouldn't ever happen)
        return;
    }

    if (id == ID_PREVIEW_VIEWPOINT_DEFAULT_RESTORE - 1) {
        RestoreDefaultCameraPosition();
    } else if (id == 0x2000) {
        Reset();
    } else if (id == 0x1000) {
        is3d = !is3d;
    } else if (id == 0x4000) {
        SetOrthographic(!IsOrthographic());
    } else if (id == 0x3000) {
        bool nowOnTop = !IsKeptOnTop();
        SetKeptOnTop(nowOnTop);
        if (xlights != nullptr && this == xlights->GetHousePreviewModelPreview()) {
            xlights->SetHousePreviewKeepOnTop(nowOnTop);
        }
    } else if (is3d) {
        long camIdx = event.GetId() - CAMERA_LOAD_BASE;
        if (camIdx >= 0 && camIdx < xlights->viewpoint_mgr.GetNum3DCameras()) {
            SetCamera3D(camIdx);
        }
    } else {
        long camIdx = event.GetId() - CAMERA_LOAD_BASE;
        if (camIdx >= 0 && camIdx < xlights->viewpoint_mgr.GetNum2DCameras()) {
            SetCamera2D(camIdx);
        }
    }
    Refresh();
    Update();
}

// reset cameras
void ModelPreview::Reset()
{
    // Reset
    if (is3d) {
        camera3d->Reset();
        SetCameraPos(0, 0, false, true);
        SetCameraView(0, 0, false, true);
    } else {
        camera2d->Reset();
    }
    mWindowResized = true;
}


ModelPreview::ModelPreview(wxPanel* parent, xLightsFrame* xlights_, bool a, int styles, bool apc, bool showFirstPixel)
    : GRAPHICS_BASE_CLASS(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, styles, a ? "Layout" : "Preview", false),
    _showFirstPixel(showFirstPixel),
    virtualWidth(0), virtualHeight(0), _display2DBox(false), _center2D0(false),
    allowSelected(a), allowPreviewChange(apc), mPreviewPane(nullptr),
    xlights(xlights_), currentModel("&---none---&"),  currentLayoutGroup("Default"), additionalModel(nullptr), m_mouse_down(false), m_wheel_down(false),
    m_last_mouse_x(-1), m_last_mouse_y(-1), camera3d(nullptr), camera2d(nullptr)
{
    SetBackgroundStyle(wxBG_STYLE_CUSTOM);
    setupCameras();

    _cameraView_latched_x = camera3d->GetAngleX();
    _cameraView_latched_y = camera3d->GetAngleY();

    _cameraPos_latched_x = camera3d->GetPosX();
    _cameraPos_latched_y = camera3d->GetPosY();

    if (!allowSelected) {
        EnableTouchEvents(wxTOUCH_ZOOM_GESTURE);
        Bind(wxEVT_GESTURE_ZOOM, (wxObjectEventFunction)&ModelPreview::OnZoomGesture, this);
        Bind(EVT_MOTION3D, (wxObjectEventFunction)&ModelPreview::OnMotion3DEvent, this);
        Bind(EVT_MOTION3D_BUTTONCLICKED, (wxObjectEventFunction)&ModelPreview::OnMotion3DButtonEvent, this);
    }
    is3d = false;
    
    Mouse3DManager::INSTANCE.enableMotionEvents(this);
    _viewCubeTimer.Bind(wxEVT_TIMER, &ModelPreview::OnViewCubeTimer, this);
    SetMinSize(wxSize(50, 50));
}

ModelPreview::ModelPreview(wxPanel* parent, xLightsFrame *xl)
    : GRAPHICS_BASE_CLASS(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0, "ModelPreview", false),
    virtualWidth(0), virtualHeight(0), _display2DBox(false), _center2D0(false),
    allowSelected(false), allowPreviewChange(false), mPreviewPane(nullptr),
    xlights(xl), currentModel(""), currentLayoutGroup("Default"), additionalModel(nullptr), m_mouse_down(false), m_wheel_down(false),
    m_last_mouse_x(-1), m_last_mouse_y(-1), camera3d(nullptr), camera2d(nullptr)
{
    SetBackgroundStyle(wxBG_STYLE_CUSTOM);
    setupCameras();

    _cameraView_latched_x = camera3d->GetAngleX();
    _cameraView_latched_y = camera3d->GetAngleY();

    _cameraPos_latched_x = camera3d->GetPosX();
    _cameraPos_latched_y = camera3d->GetPosY();

    EnableTouchEvents(wxTOUCH_ZOOM_GESTURE);
    Bind(wxEVT_GESTURE_ZOOM, (wxObjectEventFunction)&ModelPreview::OnZoomGesture, this);
    Bind(EVT_MOTION3D, (wxObjectEventFunction)&ModelPreview::OnMotion3DEvent, this);
    Bind(EVT_MOTION3D_BUTTONCLICKED, (wxObjectEventFunction)&ModelPreview::OnMotion3DButtonEvent, this);

    is3d = false;
    Mouse3DManager::INSTANCE.enableMotionEvents(this);
    _viewCubeTimer.Bind(wxEVT_TIMER, &ModelPreview::OnViewCubeTimer, this);
    SetMinSize(wxSize(50, 50));
}

bool ModelPreview::IsKeptOnTop() const
{
    wxWindow* topLevel = wxGetTopLevelParent(const_cast<ModelPreview*>(this));
    if (topLevel == nullptr || topLevel == xlights) {
        return false;
    }
#ifdef __WXMSW__
    HWND floatingHwnd = (HWND)topLevel->GetHWND();
    HWND xlightsHwnd = xlights != nullptr ? (HWND)xlights->GetHWND() : nullptr;
    return floatingHwnd != nullptr && (HWND)::GetWindowLongPtr(floatingHwnd, GWLP_HWNDPARENT) == xlightsHwnd;
#else
    return (topLevel->GetWindowStyleFlag() & wxSTAY_ON_TOP) != 0;
#endif
}

void ModelPreview::SetKeptOnTop(bool onTop)
{
    wxWindow* topLevel = wxGetTopLevelParent(this);
    if (topLevel == nullptr || topLevel == xlights) {
        return;
    }
#ifdef __WXMSW__
    // A native owned-window relationship (GWLP_HWNDPARENT) keeps topLevel
    // above xlights only -- not above every other application on the desktop
    // like wxSTAY_ON_TOP does -- and the OS enforces it on its own, so unlike
    // re-Raise()-ing on activate it can't steal the click used to reactivate
    // xlights. xlights' own dialogs are owned windows too, so they still come
    // to the front normally instead of being hidden behind this (#7003).
    HWND floatingHwnd = (HWND)topLevel->GetHWND();
    HWND xlightsHwnd = xlights != nullptr ? (HWND)xlights->GetHWND() : nullptr;
    if (floatingHwnd == nullptr || xlightsHwnd == nullptr) {
        return;
    }
    ::SetWindowLongPtr(floatingHwnd, GWLP_HWNDPARENT, onTop ? (LONG_PTR)xlightsHwnd : 0);
    if (onTop) {
        ::SetWindowPos(floatingHwnd, xlightsHwnd, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
#else
    long style = topLevel->GetWindowStyleFlag();
    topLevel->SetWindowStyleFlag(onTop ? style | wxSTAY_ON_TOP : style & ~wxSTAY_ON_TOP);
#endif
}

ModelPreview::~ModelPreview()
{
    if (camera2d) {
        delete camera2d;
    }
    if (camera3d) {
        delete camera3d;
    }

    if (background) {
        texturesToDelete.push_back(background);
    }
    if (_fontTexture) {
        texturesToDelete.push_back(_fontTexture);
    }
    if (_viewCubeFont) {
        texturesToDelete.push_back(_viewCubeFont);
    }
    for (auto &t : texturesToDelete) {
        delete t;
    }
}

void ModelPreview::SetCanvasSize(int width,int height)
{
    SetVirtualCanvasSize(width, height);
}

void ModelPreview::SetVirtualCanvasSize(int width, int height) {
    virtualWidth = width;
    virtualHeight = height;
    mWindowResized = true;
}

void ModelPreview::InitializePreview(wxString img, int brightness, int alpha, bool center2d0)
{
    _center2D0 = center2d0;
    if (img != mBackgroundImage) {
        if (background) {
            texturesToDelete.push_back(background);
            background = nullptr;
        }
        mBackgroundImage = img;
        mBackgroundImageExists = FileExists(mBackgroundImage) && wxIsReadable(mBackgroundImage) && wxImage::CanRead(mBackgroundImage);
    }
    mBackgroundBrightness = brightness;
    mBackgroundAlpha = alpha;
    mWindowResized = true;
}

void ModelPreview::SetOrigin()
{
}

void ModelPreview::SetScaleBackgroundImage(bool b) {
    scaleImage = b;
    Refresh();
}

void ModelPreview::SetbackgroundImage(wxString img)
{
    if (img != mBackgroundImage) {
        ObtainAccessToURL(img.ToStdString());
        if (background) {
            texturesToDelete.push_back(background);
            background = nullptr;
        }
        mBackgroundImage = img;
        mBackgroundImageExists = FileExists(mBackgroundImage) && wxIsReadable(mBackgroundImage) && wxImage::CanRead(mBackgroundImage);
    }
}

void ModelPreview::SetBackgroundBrightness(int brightness, int alpha)
{
    mBackgroundBrightness = brightness;
    mBackgroundAlpha = alpha;
    if(mBackgroundBrightness < 0 || mBackgroundBrightness > 100) {
        mBackgroundBrightness = 100;
    }
    if(mBackgroundAlpha < 0 || mBackgroundAlpha > 100) {
        mBackgroundAlpha = 100;
    }
}

void ModelPreview::SetPointSize(wxDouble pointSize)
{
    mPointSize = pointSize;
}

double ModelPreview::calcPixelSize(double i) {
    double d = mapLogicalToAbsolute(i * currentPixelScaleFactor);
    if (d < 1.0) {
        d = 1.0;
    }
    return d;
}

double ModelPreview::calcWorldPixelSize(double i) {
    double d = calcPixelSize(i);
    if (currentPixelScaleFactor > 0.0) {
        d /= currentPixelScaleFactor;
    }
    return d;
}

double ModelPreview::getViewScale() const {
    // Return 1.0 so GL_POINTS pixel sizes match the pre-zoom-scaling baseline.
    return 1.0;
}

double ModelPreview::getBackingScaleFactor() const {
    if (!drawingUsingLogicalSize()) {
        return 1.0;
    }
    return translateToBacking(1.0);
}

bool ModelPreview::GetActive() const
{
    return mPreviewPane->GetActive();
}

void ModelPreview::SetPortStringHighlight(const Model* m, int stringIndex) {
    _portStringHighlight[m->GetName()] = stringIndex;
}

void ModelPreview::SetPortChannelHighlight(const Model* m, uint32_t firstChan, uint32_t lastChan) {
    _portChannelHighlight[m->GetName()] = { firstChan, lastChan };
}

void ModelPreview::SetActive(bool show) {
    if (show) {
        mPreviewPane->Show();
    } else {
        mPreviewPane->Hide();
    }
}

void ModelPreview::SetCameraView(int camerax, int cameray, bool latch, bool reset)
{
	if( reset ) {
        _cameraView_last_offsetx = 0;
        _cameraView_last_offsety = 0;
        _cameraView_latched_x = camera3d->GetAngleX();
        _cameraView_latched_y = camera3d->GetAngleY();
	} else {
        if (latch) {
            camera3d->SetAngleX(_cameraView_latched_x + _cameraView_last_offsetx);
            camera3d->SetAngleY(_cameraView_latched_y + _cameraView_last_offsety);
            _cameraView_latched_x = camera3d->GetAngleX();
            _cameraView_latched_y = camera3d->GetAngleY();
            _cameraView_last_offsetx = 0;
            _cameraView_last_offsety = 0;
        } else {
            camera3d->SetAngleX(_cameraView_latched_x + cameray / 2);
            camera3d->SetAngleY(_cameraView_latched_y + camerax / 2);
            _cameraView_last_offsetx = cameray / 2;
            _cameraView_last_offsety = camerax / 2;
        }
	}
}

void ModelPreview::SetCameraPos(int camerax, int cameraz, bool latch, bool reset)
{
	if (reset) {
        _cameraPos_last_offsetx = 0;
        _cameraPos_last_offsety = 0;
        _cameraPos_latched_x = camera3d->GetPosX();
        _cameraPos_latched_y = camera3d->GetPosY();
	} else {
        if (latch) {
            camera3d->SetPosX(_cameraPos_latched_x + _cameraPos_last_offsetx);
            camera3d->SetPosY(_cameraPos_latched_y + _cameraPos_last_offsety);
            _cameraPos_latched_x = camera3d->GetPosX();
            _cameraPos_latched_y = camera3d->GetPosY();
        } else {
            camera3d->SetPosX(_cameraPos_latched_x + camerax);
            camera3d->SetPosY(_cameraPos_latched_y + cameraz);
            _cameraPos_last_offsetx = camerax;
            _cameraPos_last_offsety = cameraz;
        }
	}
}

float ModelPreview::GetCameraZoomForHandles() const
{
    if (is3d) {
        return camera3d->GetZoom();
    }
    return 1.0;
}

int ModelPreview::GetHandleScale() const
{
    return xlights->GetModelHandleSize();
}

void ModelPreview::SetZoomDelta(float delta)
{
    if (is3d) {
        camera3d->SetZoom(camera3d->GetZoom() * (1.0f + delta));
    } else {
        camera2d->SetZoom(camera2d->GetZoom() * (1.0f - delta));
        camera2d->SetZoomCorrX(((mWindowWidth * camera2d->GetZoom()) - mWindowWidth) / 2.0f);
        camera2d->SetZoomCorrY(((mWindowHeight * camera2d->GetZoom()) - mWindowHeight) / 2.0f);
    }
    mWindowResized = true;
}

void ModelPreview::SetPan(float deltax, float deltay, float deltaz)
{
    if (is3d) {
        camera3d->SetPanX(camera3d->GetPanX() + deltax);
        camera3d->SetPanY(camera3d->GetPanY() + deltay);
        camera3d->SetPanZ(camera3d->GetPanZ() + deltaz);
    } else {
        camera2d->SetPanX(camera2d->GetPanX() + deltax);
        camera2d->SetPanY(camera2d->GetPanY() + deltay);
    }
    mWindowResized = true;
}

ModelPreview::View2DOffset ModelPreview::Scaled2DViewOffset(const wxSize& from, const wxSize& to) const
{
    View2DOffset o = Get2DViewOffset();
    if (virtualWidth <= 0 || virtualHeight <= 0 || from.GetWidth() <= 0 || from.GetHeight() <= 0) {
        return o;
    }
    auto fit = [this](const wxSize& s) {
        return std::min((float)s.GetWidth() / virtualWidth, (float)s.GetHeight() / virtualHeight);
    };
    const float k = fit(to) / fit(from);
    return { o.panX * k, o.panY * k, o.zoomCorrX * k, o.zoomCorrY * k };
}

PreviewCamera ModelPreview::GetWholeLayoutCamera(int width, int height)
{
    PreviewCamera camera(is3d);
    // Like Reset: the camera moves, perspective or orthographic stays.
    camera.SetOrthographic(is3d && camera3d->IsOrthographic());
    const auto& models = GetModels();
    if (!is3d || models.empty() || height <= 0) {
        return camera;
    }
    glm::vec3 lo(std::numeric_limits<float>::max());
    glm::vec3 hi(std::numeric_limits<float>::lowest());
    for (const auto& m : models) {
        glm::vec3 a, b;
        if (m->IsDrawnInLayoutPreview() && m->GetWorldBounds(a, b)) {
            lo = glm::min(lo, a);
            hi = glm::max(hi, b);
        }
    }
    if (lo.x > hi.x) {
        return camera;
    }
    const auto f = CameraNavigation::FrameBounds3DFixedAngle(lo, hi, glm::vec3(0.0f), camera.GetDistance(), glm::mat3(camera.GetViewMatrix()),
                                                             camera.IsOrthographic(), (float)width / (float)height);
    camera.SetPanX(f.pan.x);
    camera.SetPanY(f.pan.y);
    camera.SetPanZ(f.pan.z);
    camera.SetZoom(f.zoom);
    return camera;
}

std::vector<glm::vec3> ModelPreview::GetModelRenderSizes()
{
    const auto& models = GetModels();
    std::vector<glm::vec3> sizes;
    sizes.reserve(models.size());
    for (const auto& m : models) {
        const ModelScreenLocation& loc = m->GetModelScreenLocation();
        sizes.emplace_back(loc.GetRenderWi(), loc.GetRenderHt(), loc.GetRenderDp());
    }
    return sizes;
}

bool ModelPreview::StartDrawing(wxDouble pointSize, bool fromPaint)
{
    

    if (!fromPaint && !isOffscreenCapture() && !IsShownOnScreen()) return false;
    if (!mIsInitialized) {
        PrepareCanvas();
        mIsInitialized = true;
    }
    currentContext = PrepareContextForDrawing();
    if (currentContext == nullptr) {
        return false;
    }
    currentContext->setContextualValue("modelPreview", static_cast<IModelPreview*>(this));
    if (grid2d && (!grid2dValid || mWindowResized)) {
        delete grid2d;
        grid2d = nullptr;
    }
    mWindowResized = false;

    currentContext->enableBlending();
    currentContext->pushDebugContext(getName() + " - Prepare");
    solidProgram = currentContext->createGraphicsProgram();
    transparentProgram = currentContext->createGraphicsProgram();
    // Created for both modes. These used to be allocated only in the 3D branch
    // below, which was safe while the view-object draw loop was itself gated on
    // is3d - now that 2D-capable objects exist, a 2D frame would pass a null
    // program straight into ViewObject::Draw.
    solidViewObjectProgram = currentContext->createGraphicsProgram();
    transparentViewObjectProgram = currentContext->createGraphicsProgram();

    mPointSize = pointSize;
    mIsDrawing = true;

    /*****************************   2D   ********************************/
    if (!is3d) {
        float scale2d = 1.0f;
        float scale_corrx = 0.0f;
        float scale_corry = 0.0f;
        if (virtualWidth != 0 && virtualHeight != 0) {
            float scale2dh = (float)mWindowHeight / (float)virtualHeight;
            float scale2dw = (float)mWindowWidth / (float)virtualWidth;
            // maintain aspect ratio.... FIXME: maybe add as an option
            // centers the direction that is smaller
            if (scale2dh < scale2dw) {
                scale2d = scale2dh;
                scale_corrx = ((scale2dw*(float)virtualWidth - (scale2d*(float)virtualWidth)) * camera2d->GetZoom()) / 2.0f;
            } else {
                scale2d = scale2dw;
                scale_corry = ((scale2dh*(float)virtualHeight - (scale2d*(float)virtualHeight)) * camera2d->GetZoom()) / 2.0f;
            }
        }
        glm::mat4 ViewScale = glm::scale(glm::mat4(1.0f), glm::vec3(camera2d->GetZoom() * scale2d, camera2d->GetZoom() * scale2d, 1.0f));
        glm::mat4 ViewTranslate = glm::translate(glm::mat4(1.0f), glm::vec3(camera2d->GetPanX()*camera2d->GetZoom() - camera2d->GetZoomCorrX() + scale_corrx, camera2d->GetPanY()*camera2d->GetZoom() - camera2d->GetZoomCorrY() + scale_corry, 0.0f));
        ViewMatrix = ViewTranslate * ViewScale;
        if (_center2D0) {
            glm::mat4 cTranslate =  glm::translate(glm::mat4(1.0f), glm::vec3(((float)virtualWidth) / 2.0f, 0.0f, 0.0f));
            ViewMatrix = ViewTranslate * ViewScale * cTranslate;
        }
        ProjMatrix = glm::ortho(0.0f, (float)mWindowWidth, 0.0f, (float)mWindowHeight);  // this must match prepare2DViewport call
        ProjViewMatrix = ProjMatrix * ViewMatrix;

        currentContext->SetViewport(0, mWindowHeight, mWindowWidth, 0, false);
        currentContext->SetCamera(ViewMatrix);
        currentContext->PushMatrix();
        currentScale2d = scale2d;
        currentPixelScaleFactor = 1.0;
        if (!allowSelected && virtualWidth > 0 && virtualHeight > 0
            && ((size_t)virtualWidth != mWindowWidth || (size_t)virtualHeight != mWindowHeight)) {
            currentPixelScaleFactor = scale2d;
        }
        if (isOffscreenCapture() && !allowSelected && virtualWidth > 0 && virtualHeight > 0) {
            // Point sizes follow the logical window size on screen; this window
            // is in pixels, so take the display scale out to keep the same look.
            currentPixelScaleFactor = scale2d / GetContentScaleFactor();
        }
        
        AddGridToAccumulator(ViewScale);
        
        if (mBackgroundImageExists) {
            if (background == nullptr) {
                spdlog::debug("Loading background image file {} for preview {}.",
                                  mBackgroundImage.ToStdString(),
                                  GetName().ToStdString());
                wxImage wxImg(mBackgroundImage);
                if (wxImg.IsOk()) {
                    int orientation = GetExifOrientation(mBackgroundImage);
                    if (orientation != 1) {
                        wxImg = ApplyOrientation(wxImg, orientation);
                        spdlog::debug("    Applied EXIF orientation {} to background image.", orientation);
                    }
                    backgroundSize.Set(wxImg.GetWidth(), wxImg.GetHeight());
                    xlImage image = wxImageToXlImage(wxImg);
                    background = currentContext->createTexture(image, mBackgroundImage.ToStdString(), true);
                    spdlog::debug("    Loaded.");
                } else {
                    spdlog::debug("    Failed.");
                }
            }
            if (background != nullptr) {
                float scaleh = 1.0;
                float scalew = 1.0;
                if (!scaleImage) {
                    float nscaleh = 1.0;
                    if (virtualHeight != 0) nscaleh = float(backgroundSize.GetHeight()) / float(virtualHeight);
                    if (nscaleh == 0) nscaleh = 1.0;
                    float nscalew = 1.0;
                    if (virtualWidth != 0) nscalew = float(backgroundSize.GetWidth()) / float(virtualWidth);
                    if (nscalew == 0) nscalew = 1.0;
                    if (nscalew < nscaleh) {
                        scaleh = 1.0;
                        scalew = nscalew / nscaleh;
                    } else {
                        scaleh = nscaleh / nscalew;
                        scalew = 1.0;
                    }
                }
                float x = 0;
                if (_center2D0) {
                    x = -virtualWidth;
                    x /= 2.0f;
                }

                solidProgram->addStep([x, scalew, scaleh, this](xlGraphicsContext* ctx) {
                    float a = mBackgroundAlpha * 255.0f;
                    a /= 100;
                    ctx->drawTexture(background, x, virtualHeight * scaleh, x + virtualWidth * scalew, 0,
                                     0.0, 0.0, 1.0, 1.0, true,
                                     mBackgroundBrightness, (int)a);
                });
            }
        }
    } else {
        /*****************************   3D   ********************************/
        glm::mat4 ViewTranslatePan = glm::translate(glm::mat4(1.0f), glm::vec3(camera3d->GetPosX() + camera3d->GetPanX(), camera3d->GetPosY() + camera3d->GetPanY(), camera3d->GetPosZ() + camera3d->GetPanZ()));
        glm::mat4 ViewTranslateDistance = glm::translate(glm::mat4(1.0f), glm::vec3(1.0f, 1.0f, camera3d->GetDistance() * camera3d->GetZoom()));
        glm::mat4 ViewRotateX = glm::rotate(glm::mat4(1.0f), glm::radians(camera3d->GetAngleX()), glm::vec3(1.0f, 0.0f, 0.0f));
        glm::mat4 ViewRotateY = glm::rotate(glm::mat4(1.0f), glm::radians(camera3d->GetAngleY()), glm::vec3(0.0f, 1.0f, 0.0f));
        glm::mat4 ViewRotateZ = glm::rotate(glm::mat4(1.0f), glm::radians(camera3d->GetAngleZ()), glm::vec3(0.0f, 0.0f, 1.0f));
        ViewMatrix = ViewTranslateDistance * ViewRotateX * ViewRotateY * ViewRotateZ * ViewTranslatePan;
        ProjMatrix = camera3d->GetProjectionMatrix((float)translateToBacking(mWindowWidth) / (float)translateToBacking(mWindowHeight));  // in perspective this must match the context's SetViewport
        ProjViewMatrix = ProjMatrix * ViewMatrix;

        currentContext->SetViewport(0, mWindowHeight, mWindowWidth, 0, true);
        if (camera3d->IsOrthographic()) {
            currentContext->SetProjection(ProjMatrix);
        }
        currentContext->SetCamera(ViewMatrix);
        currentContext->PushMatrix();
        currentPixelScaleFactor = 1.0;
    }

    return true;
}

void ModelPreview::EndDrawing(bool swapBuffers/*=true*/)
{
    if (currentContext == nullptr) {
        mIsDrawing = false;
        return;
    }
    currentContext->popDebugContext();
    currentContext->pushDebugContext(getName() + " - Draw");
    if (is3d) {
        if (_showAlignGrid && !isOffscreenCapture()) {
            LayoutAlign::DrawViewGrid(currentContext, LayoutAlign::ViewGrid(*camera3d, ProjViewMatrix, (float)mWindowWidth, (float)mWindowHeight,
                                                                            (float)_displayGridSpacing));
        }
        if (solidViewObjectProgram) {
            solidViewObjectProgram->runSteps(currentContext);
        }
        if (solidProgram) {
            solidProgram->runSteps(currentContext);
        }
        if (transparentViewObjectProgram) {
            transparentViewObjectProgram->runSteps(currentContext);
        }
        if (transparentProgram) {
            transparentProgram->runSteps(currentContext);
        }
        DrawViewCube();
    } else {
        // 2D runs the view-object programs AFTER the main ones, the opposite of
        // 3D above. In 3D the view objects are the ground/terrain and belong
        // underneath the models; in 2D the first step of solidProgram is the
        // background image, so anything drawn before it is simply painted over.
        AddPencilIconToAccumulator();
        if (solidProgram) {
            solidProgram->runSteps(currentContext);
        }
        if (solidViewObjectProgram) {
            solidViewObjectProgram->runSteps(currentContext);
        }
        if (transparentProgram) {
            transparentProgram->runSteps(currentContext);
        }
        if (transparentViewObjectProgram) {
            transparentViewObjectProgram->runSteps(currentContext);
        }
    }
    if (!isOffscreenCapture()) {
        LayoutAlign::DrawGuides(currentContext, ProjViewMatrix, (float)mWindowWidth, (float)mWindowHeight, is3d, 2.0f, _alignGuides);
    }
    currentContext->PopMatrix();

    delete solidProgram;
    delete transparentProgram;
    solidProgram = nullptr;
    transparentProgram = nullptr;

    delete solidViewObjectProgram;
    solidViewObjectProgram = nullptr;
    delete transparentViewObjectProgram;
    transparentViewObjectProgram = nullptr;

    currentContext->popDebugContext();
    FinishDrawing(currentContext, swapBuffers);
    currentContext = nullptr;
    mIsDrawing = false;
}

void ModelPreview::AddBoundingBoxToAccumulator(int x1, int y1, int x2, int y2) {
    auto acc = solidProgram->getAccumulator();
    int start = acc->getCount();
    acc->AddRectAsDashedLines(x1, y1, x2, y2, mapLogicalToAbsolute(8),
                              ColorManager::instance()->GetColor(ColorManager::COLOR_LAYOUT_DASHES));
    int count = acc->getCount() - start;
    solidProgram->addStep([=](xlGraphicsContext *ctx) {
        ctx->drawLines(acc, start, count);
    });
}

void ModelPreview::AddPathToAccumulator(const std::vector<xlPoint>& path) {
    if (path.empty()) return;
    auto acc = solidProgram->getAccumulator();
    int start = acc->getCount();
    const xlColor& color = ColorManager::instance()->GetColor(ColorManager::COLOR_LAYOUT_DASHES);
    std::vector<float> offsets = GetPencilStrokeOffsets();
    float halfSpan = offsets.empty() ? 3.5f : std::abs(offsets.front());

    if (path.size() == 1) {
        for (float offset : offsets) {
            acc->AddVertex((float)path[0].x - halfSpan, (float)path[0].y + offset, color);
            acc->AddVertex((float)path[0].x + halfSpan, (float)path[0].y + offset, color);
        }
    } else {
        for (size_t i = 0; i + 1 < path.size(); ++i) {
            float dx = (float)(path[i + 1].x - path[i].x);
            float dy = (float)(path[i + 1].y - path[i].y);
            float len = std::hypot(dx, dy);
            if (len > 0.001f) {
                float nx = -dy / len;
                float ny = dx / len;
                for (float offset : offsets) {
                    acc->AddVertex((float)path[i].x + nx * offset, (float)path[i].y + ny * offset, color);
                    acc->AddVertex((float)path[i + 1].x + nx * offset, (float)path[i + 1].y + ny * offset, color);
                }
            } else {
                acc->AddVertex((float)path[i].x, (float)path[i].y, color);
                acc->AddVertex((float)path[i + 1].x, (float)path[i + 1].y, color);
            }
        }
    }
    int count = acc->getCount() - start;
    solidProgram->addStep([=](xlGraphicsContext *ctx) {
        ctx->drawLines(acc, start, count);
    });
}

void ModelPreview::AddScreenSpaceBoundingBoxToAccumulator(int x1, int y1, int x2, int y2) {
    auto acc = solidProgram->getAccumulator();
    int start = acc->getCount();
    acc->AddRectAsDashedLines((float)x1, (float)y1, (float)x2, (float)y2, mapLogicalToAbsolute(8),
                              ColorManager::instance()->GetColor(ColorManager::COLOR_LAYOUT_DASHES));
    int count = acc->getCount() - start;

    int w = mWindowWidth;
    int h = mWindowHeight;
    glm::mat4 pvm = ProjViewMatrix;

    solidProgram->addStep([=](xlGraphicsContext *ctx) {
        ctx->PushMatrix();
        // Replace current perspective MVP with a screen-space ortho so the
        // pixel coordinates of the selection rectangle map directly to the window.
        // glm::ortho(l,r,b,t): (0,0)=top-left, (w,h)=bottom-right for screen pixels.
        glm::mat4 screenOrtho = glm::ortho(0.0f, (float)w, (float)h, 0.0f);
        // ApplyMatrix multiplies MVP = MVP * m.  At execution time MVP == pvm, so
        // m = inverse(pvm) * screenOrtho  gives  MVP_new = pvm * m = screenOrtho.
        ctx->ApplyMatrix(glm::inverse(pvm) * screenOrtho);
        ctx->drawLines(acc, start, count);
        ctx->PopMatrix();
    });
}

void ModelPreview::AddGridToAccumulator(const glm::mat4& ViewScale)
{
    if (grid2d == nullptr) {
        grid2d = currentContext->createVertexAccumulator();

        auto zero = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, 0.0f));
        zero /= ViewScale;

        auto sz = glm::translate(glm::mat4(1.0f), glm::vec3((float)getWidth(), (float)getHeight(), 0.0f));
        sz /= ViewScale;

        auto diff = glm::translate(glm::mat4(1.0f), glm::vec3((float)_displayGridSpacing , (float)_displayGridSpacing, 0.0f));
        diff /= ViewScale;

        // A preview squashed to nothing has a scale of 0, and the spacing can be set to 0.
        // Either makes a step that never reaches the far edge.
        if (_displayGridSpacing > 0 && ViewScale[0].x > 0.0f && ViewScale[1].y > 0.0f) {
            for (float x = zero[3].x * zero[0].x; x < sz[3].x * sz[0].x; x += diff[3].x * diff[0].x) {
                auto pt1 = glm::translate(glm::mat4(1.0f), glm::vec3(x, zero[3].y * zero[1].y, 0.0f));
                pt1 /= ViewMatrix;
                grid2d->AddVertex(pt1[3].x, pt1[3].y);
                auto pt2 = glm::translate(glm::mat4(1.0f), glm::vec3(x, sz[3].y * sz[1].y, 0.0f));
                pt2 /= ViewMatrix;
                grid2d->AddVertex(pt2[3].x, pt2[3].y);
            }
            for (float y = zero[3].y * zero[1].y; y < sz[3].y * sz[1].y; y += diff[3].y * diff[1].y) {
                auto pt = glm::translate(glm::mat4(1.0f), glm::vec3(zero[3].x * zero[0].x, y, 0.0f));
                pt /= ViewMatrix;
                grid2d->AddVertex(pt[3].x, pt[3].y);
                pt = glm::translate(glm::mat4(1.0f), glm::vec3(sz[3].x * sz[0].x, y, 0.0f));
                pt /= ViewMatrix;
                grid2d->AddVertex(pt[3].x, pt[3].y);
            }
        }

        if (_center2D0) {
            float x = -virtualWidth;
            x /= 2.0f;
            grid2d->AddRectAsLines(x, 0, x + virtualWidth - 1, virtualHeight - 1);
        } else {
            grid2d->AddRectAsLines(0, 0, virtualWidth - 1, virtualHeight - 1);
        }
        
        grid2dValid = true;
        grid2d->Finalize(false);
    }

    if (_displayGrid) {
        auto color = ColorManager::instance()->GetColor(ColorManager::COLOR_GRIDLINES);
        
        solidProgram->addStep([this, color](xlGraphicsContext *ctx) {
            ctx->drawLines(grid2d, color, 0, grid2d->getCount() - 8);
        });
    }

    if (allowSelected && _display2DBox) {
        transparentProgram->addStep([this](xlGraphicsContext *ctx) {
            ctx->drawLines(grid2d, xlGREENTRANSLUCENT, grid2d->getCount() - 8, 8);
        });
    }

}

bool ModelPreview::GetEnablePositionZones() const {
    return xlights == nullptr || xlights->GetEnablePositionZones();
}

bool ModelPreview::GetShowZoneIndicator() const {
    return xlights != nullptr && xlights->GetShowZoneIndicator();
}
