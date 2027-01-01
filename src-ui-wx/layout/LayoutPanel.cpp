/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

 //(*InternalHeaders(LayoutPanel)
 #include <wx/button.h>
 #include <wx/checkbox.h>
 #include <wx/choice.h>
 #include <wx/font.h>
 #include <wx/intl.h>
 #include <wx/notebook.h>
 #include <wx/scrolbar.h>
 #include <wx/settings.h>
 #include <wx/sizer.h>
 #include <wx/splitter.h>
 #include <wx/stattext.h>
 #include <wx/string.h>
 //*)

#include <wx/bmpbuttn.h>
#include <wx/display.h>
#include <wx/stopwatch.h>
#include <wx/clipbrd.h>
#include <wx/progdlg.h>
#include <wx/propgrid/propgrid.h>
#include <wx/propgrid/advprops.h>
#include <wx/tglbtn.h>
#include <wx/srchctrl.h>
#include <wx/tokenzr.h>
#include <wx/checklst.h>
#include <pugixml.hpp>
#include <cmath>
#include <fstream>
#include <functional>
#include <limits>
#include <numeric>
#include <spdlog/fmt/fmt.h>
#include <regex>
#include <sstream>
#include <wx/artprov.h>
#include <wx/dataview.h>
#include <wx/treebase.h>
#include <wx/colordlg.h>
#include <wx/numdlg.h>
#include <wx/statline.h>
#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>
#include <wx/hyperlink.h>
#include <wx/scrolwin.h>

#include "layout/LayoutPanel.h"
#include "layout/ModelPreview.h"
#include "xLightsMain.h"
#include "shared/dialogs/CheckboxSelectDialog.h"
#include "xLightsApp.h"
#include "settings/XLightsConfigAdapter.h"
#include "model/ChannelLayoutDialog.h"
#include "setup/ControllerConnectionDialog.h"
#include "layout/ModelGroupPanel.h"
#include "model/EditAliasesDialog.h"
#include "layout/ViewObjectPanel.h"
#include "layout/LayoutGroup.h"
#include "layout/LayoutPrintPreviewDialog.h"
#include "models/BoxedScreenLocation.h"
#include "models/ModelImages.h"
#include "models/SubModel.h"
#include "models/PolyLineModel.h"
#include "models/MatrixModel.h"
#include "models/ModelGroup.h"
#include "models/ViewObject.h"
#include "models/RulerObject.h"
#include "models/CustomModel.h"
#include "models/ControllerObject.h"
#include "models/handles/HitTest.h"

#include "XmlSerializer/FileSerializingVisitor.h"
#include "XmlSerializer/StringSerializingVisitor.h"
#include "XmlSerializer/XmlNodeKeys.h"
#include "XmlSerializer/XmlSerializer.h"
#include "model/WiringDialog.h"
#include "model/ModelDimmingCurveDialog.h"
#include "UtilFunctions.h"
#include "shared/dialogs/CheckboxSelectDialog.h"
#include "shared/utils/ExternalHooksUI.h"
#include "color/ColorManager.h"
#include "utils/VectorMath.h"
#include "utils/FloatChecks.h"
#include "../app-shell/KeyBindings.h"
#include "sequencer/MainSequencer.h"
#include "model/ImportPreviewsModelsDialog.h"
#include "layout/ViewsModelsPanel.h"
#include "outputs/OutputManager.h"
#include "outputs/Output.h"
#include "outputs/Controller.h"
#include "controllers/ControllerCaps.h"
#include "controllers/ControllerUploadData.h"
#include "cad/ModelToCAD.h"
#include "layout/LORPreview.h"
#include "model/ModelDefinitionsDialog.h"
#include "model/CustomModelDialog.h"
#include "color/xlColourData.h"
#include "shared/utils/xlPropertyGrid.h"
#include "modelproperties/ModelPropertyManager.h"
#include "modelproperties/BulkEditModelPropertiesDialog.h"
#include "modelproperties/ViewObjectPropertyManager.h"
#include "modelproperties/ViewObjectPropertyAdapter.h"
#include "modelproperties/ModelPropertyAdapter.h"

#include "layout/LayoutUtils.h"
#include "layout/ReplaceModelDialog.h"
#include "layout/NewMatrixDialog.h"
#include "layout/ControllerListPanel.h"
#include "shared/utils/TreeListColumnVisibility.h"
#include "shared/utils/BitmapCache.h"
#include "shared/utils/wxUtilities.h"
#include "import_export/VendorModelDialog.h"
#include "CachedFileDownloader.h"
#include "XmlSerializer/GdtfParser.h"

#include <wx/zipstrm.h>
#include <wx/wfstream.h>
#include <wx/mstream.h>
#include <wx/uri.h>

#include <log.h>

#include <wx/cursor.h>
#include <wx/aui/floatpane.h>
#include <wx/aui/dockart.h>
#include "utils/CursorType.h"
#include "layout/CollabLayoutOverlay.h"
#include "collab/CollabLayout.h"
#include "render/SeqAutomation.h"
#include "app-shell/Collaboration.h"

inline wxCursor CursorTypeToWx(CursorType ct) {
    switch (ct) {
        case CursorType::Hand: return wxCursor(wxCURSOR_HAND);
        case CursorType::Sizing: return wxCursor(wxCURSOR_SIZING);
        case CursorType::SizeWE: return wxCursor(wxCURSOR_SIZEWE);
        case CursorType::SizeNS: return wxCursor(wxCURSOR_SIZENS);
        case CursorType::SizeNWSE: return wxCursor(wxCURSOR_SIZENWSE);
        case CursorType::SizeNESW: return wxCursor(wxCURSOR_SIZENESW);
        case CursorType::Bullseye: return wxCursor(wxCURSOR_BULLSEYE);
        case CursorType::Wait: return wxCursor(wxCURSOR_WAIT);
        default: return wxCursor(wxCURSOR_DEFAULT);
    }
}

#include <set>
#include <unordered_map>
#include <unordered_set>

// Layout sizing constants (DIP)
static constexpr int kPaneMinHeight        = 50;  // absolute floor: prevents panes from being fully hidden
static constexpr int kListPaneMinHeight    = kPaneMinHeight + 50;
static constexpr int kFloatingFrameMinHeight = 200; // minimum height for floating panel windows
static constexpr int kListHeightFallback   = 200; // list height on a first launch and after a reset, and the least after docking
static constexpr int kMinPaneWidth         = 150; // absolute floor for left-panel sash drag
static constexpr int kDefaultLeftPanelWidth = 400; // left panel until the user moves the sash
static constexpr const char* kListPaneCaption = "Models and Controllers";
// Vertical sash minimum is enforced dynamically in LayoutAuiManager::OnMotion as 10% of
// container height (floor kPaneMinHeight), so it scales with screen resolution.

static inline handles::Modifier ModsFromEvent(const wxKeyboardState& event) {
    handles::Modifier mods = handles::Modifier::None;
    if (event.ShiftDown())   mods = mods | handles::Modifier::Shift;
    if (event.ControlDown()) mods = mods | handles::Modifier::Control;
    return mods;
}

// Custom AUI dock art to draw a modern, clean, subtle gripper instead of cluttered dots.
class LayoutDockArt : public PaneDockArt {
public:
    void DrawGripper(wxDC& dc, wxWindow* window, const wxRect& rect, wxAuiPaneInfo& pane) override {
        // Draw background using the standard 3D face color
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.SetBrush(wxBrush(wxSystemSettings::GetColour(wxSYS_COLOUR_3DFACE)));
        dc.DrawRectangle(rect.x, rect.y, rect.width, rect.height);

        // Draw a modern, clean handle line in the center
        dc.SetPen(wxPen(wxSystemSettings::GetColour(wxSYS_COLOUR_BTNSHADOW), 2));
        int x_center = rect.x + rect.width / 2;
        int y_center = rect.y + rect.height / 2;
        if (rect.width > rect.height) {
            // Horizontal gripper
            dc.DrawLine(x_center - 25, y_center, x_center + 25, y_center);
        } else {
            // Vertical gripper
            dc.DrawLine(x_center, y_center - 25, x_center, y_center + 25);
        }
    }
};

// Custom AUI manager with two enhancements:
// 1. Floating frames always have wxCLOSE_BOX, regardless of pane CloseButton flag
//    (lets us suppress the AUI caption close button while keeping the OS X button).
// 2. Center-docked panes can be dragged to float — wxAUI hardcodes an early return
//    for center panes in OnLeftDown, which we work around by tracking the drag
//    ourselves and calling StartPaneDrag once the threshold is exceeded.
class LayoutAuiManager : public wxAuiManager {
public:
    // Called (via CallAfter) after a drag-initiated float or dock completes.
    std::function<void()> m_onPaneStateChanged;

    LayoutAuiManager(wxWindow* managed_wnd, unsigned int flags)
        : wxAuiManager(managed_wnd, flags) {
        SetArtProvider(new LayoutDockArt());
        // wxAuiManager::SetManagedWindow (called from the base ctor above) now Bind()s the
        // base mouse handlers on managed_wnd instead of PushEventHandler()ing the manager,
        // so our overrides are no longer reached via the class event table. Bind them here:
        // these are added after the base bindings, so they run first (dynamic handlers are
        // LIFO), and each ends in event.Skip() so the base wxAuiManager handler still runs.
        managed_wnd->Bind(wxEVT_LEFT_DOWN, &LayoutAuiManager::OnLeftDown, this);
        managed_wnd->Bind(wxEVT_MOTION, &LayoutAuiManager::OnMotion, this);
        managed_wnd->Bind(wxEVT_LEFT_UP, &LayoutAuiManager::OnLeftUp, this);
    }

    wxAuiFloatingFrame* CreateFloatingFrame(wxWindow* parent, const wxAuiPaneInfo& p) override {
        wxAuiFloatingFrame* frame = new wxAuiFloatingFrame(parent, this, p, wxID_ANY,
            wxRESIZE_BORDER | wxSYSTEM_MENU | wxCAPTION |
            wxFRAME_NO_TASKBAR | wxFRAME_FLOAT_ON_PARENT |
            wxCLIP_CHILDREN | wxCLOSE_BOX);
        // Prevent floating panels from being resized smaller than a usable area.
        frame->SetMinClientSize(frame->FromDIP(wxSize(300, kFloatingFrameMinHeight)));
        // The size the pane remembers can be from a larger screen. The base class applies
        // it to the frame right after this: the client size if the user resized the pane.
        // By rectangle, as GTK does not know the display of a frame that was never shown.
        const int display = wxDisplay::GetFromRect(frame->GetRect());
        const wxSize screen = (display == wxNOT_FOUND ? wxDisplay(parent) : wxDisplay(display)).GetClientArea().GetSize();
        wxAuiPaneInfo& pane = GetPane(p.window);
        pane.floating_size.DecTo(screen);
        pane.floating_client_size.DecTo(frame->WindowToClientSize(screen));
        return frame;
    }

    // Track a pending center-pane drag until the system drag threshold is met.
    bool m_pendingCenterDrag = false;
    wxWindow* m_centerDragWindow = nullptr;
    wxPoint m_centerDragStart;
    wxPoint m_centerDragOffset;

    // Saved state for horizontal-dock sash clamping.
    // Set on the first OnMotion call of each resize drag (while m_actionPart is
    // still valid), then used for all subsequent calls so we never touch the
    // dangling m_actionPart or the potentially-stale m_currentDragItem again.
    // -1 means "not currently in a horizontal-dock resize".
    int m_horizResizeDockY = -1;
    int m_horizResizeActionOffsetY = 0;
    // Whether both ModelList and ModelSettings were visible (docked, shown) when the
    // drag started. Captured once alongside m_horizResizeDockY rather than re-queried
    // every OnMotion — once the live-resize shrinks a pane to ~0, wxAuiManager itself
    // can flip its IsShown() to false mid-drag, which would otherwise silently disable
    // the clamp below for the rest of the drag and let the sash run the pane's size to
    // zero with no caption/gripper left to grab it back afterwards.
    bool m_horizResizeBothVisible = false;

    void OnLeftDown(wxMouseEvent& event) {
        // Reset per-drag clamping state before the base class sets m_actionPart.
        m_horizResizeDockY = -1;
        m_horizResizeActionOffsetY = 0;
        m_horizResizeBothVisible = false;
        wxAuiDockUIPart* part = HitTest(event.GetX(), event.GetY());
        if (part &&
            (part->type == wxAuiDockUIPart::typeCaption ||
             part->type == wxAuiDockUIPart::typeGripper) &&
            part->dock &&
            part->dock->dock_direction == wxAUI_DOCK_CENTER &&
            part->pane && !part->pane->IsToolbar() &&
            (GetFlags() & wxAUI_MGR_ALLOW_FLOATING) &&
            part->pane->IsFloatable()) {
            m_pendingCenterDrag = true;
            m_centerDragWindow = part->pane->window;
            m_centerDragStart = wxPoint(event.GetX(), event.GetY());
            m_centerDragOffset = wxPoint(event.GetX() - part->rect.x,
                                         event.GetY() - part->rect.y);
        }
        event.Skip();
    }

    void OnMotion(wxMouseEvent& event) {
        if (m_pendingCenterDrag && m_centerDragWindow) {
            int dx = std::abs(event.GetX() - m_centerDragStart.x);
            int dy = std::abs(event.GetY() - m_centerDragStart.y);
            int tx = wxSystemSettings::GetMetric(wxSYS_DRAG_X, GetManagedWindow());
            int ty = wxSystemSettings::GetMetric(wxSYS_DRAG_Y, GetManagedWindow());
            static const int kDefaultDragThreshold = 4;
            if (tx < 0) tx = kDefaultDragThreshold;
            if (ty < 0) ty = kDefaultDragThreshold;
            if (dx > tx || dy > ty) {
                m_pendingCenterDrag = false;
                wxWindow* wnd = m_centerDragWindow;
                wxPoint offset = m_centerDragOffset;
                m_centerDragWindow = nullptr;
                wxAuiPaneInfo& pane = GetPane(wnd);
                if (pane.IsOk() && pane.IsFloatable()) {
                    pane.Float();
                    Update();
                    StartPaneDrag(wnd, offset);
                }
                return;  // don't let wxAuiManager::OnMotion run this cycle
            }
        }

        // Clamp the sash Y to enforce minimum heights for ModelList and the settings pane.
        // This runs before event.Skip() so the base class sees the clamped mouse position.
        //
        // Pointer/index stability problem: m_actionPart becomes a dangling pointer after
        // every live-resize Update() call (OnMotion→base Update() rebuilds m_uiParts).
        // m_currentDragItem can also go stale after a rebuild if GetActionPartIndex()
        // fails to locate the part (e.g. the sash disappears from m_uiParts when one pane
        // reaches its minimum size).  Stale/null lookups skip the clamp entirely, letting
        // the sash fly past the minimum to the raw mouse position.
        //
        // Fix: on the very FIRST OnMotion of each drag (before any Update() has fired,
        // while m_actionPart is still valid), detect whether we are resizing a horizontal
        // dock sizer and save the dock-rect Y and action-offset Y.  All subsequent calls
        // use those saved values — no pointer or index dereferenced again.
        if (m_action == actionResize) {
            if (m_horizResizeDockY < 0) {
                // First call: m_actionPart is still valid; m_currentDragItem may or may
                // not be set yet depending on the wxAUI version.
                wxAuiDockUIPart* part = nullptr;
                if (m_currentDragItem >= 0 && m_currentDragItem < (int)m_uiParts.GetCount())
                    part = &m_uiParts.Item(m_currentDragItem);
                else
                    part = m_actionPart; // valid before the first live-resize Update()
                if (part != nullptr &&
                    part->type == wxAuiDockUIPart::typeDockSizer &&
                    part->dock != nullptr &&
                    (part->dock->dock_direction == wxAUI_DOCK_TOP ||
                     part->dock->dock_direction == wxAUI_DOCK_BOTTOM)) {
                    m_horizResizeDockY = part->dock->rect.y;
                    m_horizResizeActionOffsetY = m_actionOffset.y;

                    wxAuiPaneInfo& listPane = GetPane("ModelList");
                    wxAuiPaneInfo& settingsPane = GetPane("ModelSettings");
                    m_horizResizeBothVisible =
                        listPane.IsOk() && listPane.IsShown() && !listPane.IsFloating() &&
                        settingsPane.IsOk() && settingsPane.IsShown() && !settingsPane.IsFloating();
                }
            }

            if (m_horizResizeDockY >= 0) {
                if (m_horizResizeBothVisible) {
                    // new_size = (event.m_y - m_horizResizeActionOffsetY) - m_horizResizeDockY
                    // Enforce new_size >= 10% of containerH and (containerH - new_size) >= 10%.
                    int containerH = GetManagedWindow()->GetClientSize().GetHeight();
                    int paneMin = std::max(containerH * 10 / 100, GetManagedWindow()->FromDIP(kPaneMinHeight));
                    int minY = paneMin + GetManagedWindow()->FromDIP(kListPaneMinHeight - kPaneMinHeight) + m_horizResizeActionOffsetY + m_horizResizeDockY;
                    int maxY = (containerH - paneMin) + m_horizResizeActionOffsetY + m_horizResizeDockY;
                    if (maxY < minY) maxY = minY; // degenerate: window too small for both minimums
                    event.m_y = std::clamp(event.m_y, minY, maxY);
                }
            }
        }

        event.Skip();
    }

    void OnLeftUp(wxMouseEvent& event) {
        // Capture interaction state before clearing — only trigger the post-layout
        // callback when an actual pane drag or resize took place, not on every click.
        bool wasDragging = m_action != actionNone;
        m_pendingCenterDrag    = false;
        m_centerDragWindow     = nullptr;
        // wxAuiManager's own OnLeftUp (reached via event.Skip() below) commits the
        // resize using THIS event's mouse position, not the last OnMotion position we
        // clamped. Releasing outside the xLights window can deliver a final mouse-up
        // coordinate far past where the drag was ever clamped in OnMotion, letting the
        // pane collapse past its minimum. Clamp here too, using the same saved
        // per-drag state, before it gets reset below.
        if (m_action == actionResize && m_horizResizeDockY >= 0 && m_horizResizeBothVisible) {
            int containerH = GetManagedWindow()->GetClientSize().GetHeight();
            int paneMin = std::max(containerH * 10 / 100, GetManagedWindow()->FromDIP(kPaneMinHeight));
            int minY = paneMin + GetManagedWindow()->FromDIP(kListPaneMinHeight - kPaneMinHeight) + m_horizResizeActionOffsetY + m_horizResizeDockY;
            int maxY = (containerH - paneMin) + m_horizResizeActionOffsetY + m_horizResizeDockY;
            if (maxY < minY) maxY = minY;
            event.m_y = std::clamp(event.m_y, minY, maxY);
        }
        // Reset per-drag clamping state.
        m_horizResizeDockY = -1;
        m_horizResizeActionOffsetY = 0;
        m_horizResizeBothVisible = false;
        event.Skip();
        // After the base-class finishes processing the mouse-up (which may have
        // docked or floated a pane), update the splitter state.
        if (m_onPaneStateChanged && wasDragging) {
            GetManagedWindow()->CallAfter(m_onPaneStateChanged);
        }
    }

};

#define STARTCHANCOLNAME "Start Chan"
#define ENDCHANCOLNAME "End Chan"
#define CONTCONNCOLNAME "Ctrlr Conn"

//(*IdInit(LayoutPanel)
const wxWindowID LayoutPanel::ID_PANEL4 = wxNewId();
const wxWindowID LayoutPanel::ID_PANEL_Objects = wxNewId();
const wxWindowID LayoutPanel::ID_NOTEBOOK_OBJECTS = wxNewId();
const wxWindowID LayoutPanel::ID_PANEL3 = wxNewId();
const wxWindowID LayoutPanel::ID_PANEL2 = wxNewId();
const wxWindowID LayoutPanel::ID_SPLITTERWINDOW1 = wxNewId();
const wxWindowID LayoutPanel::ID_CHECKBOX_3D = wxNewId();
const wxWindowID LayoutPanel::ID_CHECKBOXOVERLAP = wxNewId();
const wxWindowID LayoutPanel::ID_BUTTON_SAVE_PREVIEW = wxNewId();
const wxWindowID LayoutPanel::ID_PANEL5 = wxNewId();
const wxWindowID LayoutPanel::ID_STATICTEXT1 = wxNewId();
const wxWindowID LayoutPanel::ID_CHOICE_PREVIEWS = wxNewId();
const wxWindowID LayoutPanel::ID_SCROLLBAR1 = wxNewId();
const wxWindowID LayoutPanel::ID_SCROLLBAR2 = wxNewId();
const wxWindowID LayoutPanel::ID_PANEL1 = wxNewId();
const wxWindowID LayoutPanel::ID_SPLITTERWINDOW2 = wxNewId();
//*)

BEGIN_EVENT_TABLE(LayoutPanel,wxPanel)
	//(*EventTable(LayoutPanel)
	//*)
    EVT_TREELIST_SELECTION_CHANGED(wxID_ANY, LayoutPanel::OnSelectionChanged)
    EVT_TREELIST_ITEM_CONTEXT_MENU(wxID_ANY, LayoutPanel::OnItemContextMenu)
END_EVENT_TABLE()

const long LayoutPanel::ID_TREELISTVIEW_MODELS = wxNewId();
const long LayoutPanel::ID_TREELISTVIEW_GROUPS = wxNewId();
const long LayoutPanel::ID_PREVIEW_REPLACEMODEL = wxNewId();
const long LayoutPanel::ID_PREVIEW_RESET = wxNewId();
const long LayoutPanel::ID_PREVIEW_MODELS_NOT_ON_CONTROLLER = wxNewId();
const long LayoutPanel::ID_PREVIEW_ALIGN = wxNewId();
const long LayoutPanel::ID_PREVIEW_RESIZE = wxNewId();
const long LayoutPanel::ID_PREVIEW_MODEL_NODELAYOUT = wxNewId();
const long LayoutPanel::ID_PREVIEW_MODEL_LOCK = wxNewId();
const long LayoutPanel::ID_PREVIEW_MODEL_UNLOCK = wxNewId();
const long LayoutPanel::ID_PREVIEW_MODEL_UNLINKFROMBASE = wxNewId();
const long LayoutPanel::ID_PREVIEW_MODEL_PROMOTETOBASE = wxNewId();
const long LayoutPanel::ID_PREVIEW_MODEL_EXPORTASCUSTOM = wxNewId();
const long LayoutPanel::ID_PREVIEW_MODEL_EXPORTASCUSTOM3D = wxNewId();
const long LayoutPanel::ID_PREVIEW_MODEL_CREATEGROUP = wxNewId();
const long LayoutPanel::ID_PREVIEW_MODEL_LINKASSET = wxNewId();
const long LayoutPanel::ID_PREVIEW_MODEL_ADDTOSET = wxNewId();
const long LayoutPanel::ID_PREVIEW_MODEL_REMOVEFROMSET = wxNewId();
const long LayoutPanel::ID_PREVIEW_MODEL_DELETESET = wxNewId();
const long LayoutPanel::ID_PREVIEW_MODEL_RENAMESET = wxNewId();
const long LayoutPanel::ID_PREVIEW_MODEL_MANAGESET = wxNewId();
const long LayoutPanel::ID_PREVIEW_MODEL_WIRINGVIEW = wxNewId();
const long LayoutPanel::ID_PREVIEW_MODEL_WIRETOCLOSESTCONTROLLER = wxNewId();
const long LayoutPanel::ID_PREVIEW_MODEL_ASPECTRATIO = wxNewId();
const long LayoutPanel::ID_PREVIEW_MODEL_EXPORTXLIGHTSMODEL = wxNewId();
const long LayoutPanel::ID_PREVIEW_RESIZE_SAMEWIDTH = wxNewId();
const long LayoutPanel::ID_PREVIEW_RESIZE_SAMEHEIGHT = wxNewId();
const long LayoutPanel::ID_PREVIEW_RESIZE_SAMESIZE = wxNewId();
const long LayoutPanel::ID_PREVIEW_RESIZE_SAMEDEPTH = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_CONTROLLERCONNECTION = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_CONTROLLERNAME = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_SETACTIVE = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_SETINACTIVE = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_SMARTREMOTE = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_TAGCOLOUR = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_PIXELSIZE = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_PIXELSTYLE = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_TRANSPARENCY = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_BLACKTRANSPARENCY = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_SHADOWMODELFOR = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_MODELPROPERTIES = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_CONTROLLERGAMMA = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_CONTROLLERCOLOURORDER = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_CONTROLLERBRIGHTNESS = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_CONTROLLERSTARTNULLNODES = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_CONTROLLERENDNULLNODES = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_CONTROLLERDIRECTION = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_CONTROLLERGROUPCOUNT = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_CONTROLLERPROTOCOL = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_CONTROLLERCONNECTIONINCREMENT = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_SMARTREMOTETYPE = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_PREVIEW = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_DIMMINGCURVES = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_ROTATEX = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_ROTATEY = wxNewId();
const long LayoutPanel::ID_PREVIEW_BULKEDIT_ROTATEZ = wxNewId();
const long LayoutPanel::ID_PREVIEW_ALIGN_TOP = wxNewId();
const long LayoutPanel::ID_PREVIEW_ALIGN_GROUND = wxNewId();
const long LayoutPanel::ID_PREVIEW_ALIGN_BOTTOM = wxNewId();
const long LayoutPanel::ID_PREVIEW_ALIGN_LEFT = wxNewId();
const long LayoutPanel::ID_PREVIEW_ALIGN_RIGHT = wxNewId();
const long LayoutPanel::ID_PREVIEW_ALIGN_H_CENTER = wxNewId();
const long LayoutPanel::ID_PREVIEW_ALIGN_V_CENTER = wxNewId();
const long LayoutPanel::ID_PREVIEW_ALIGN_D_CENTER = wxNewId();
const long LayoutPanel::ID_PREVIEW_ALIGN_FRONT = wxNewId();
const long LayoutPanel::ID_PREVIEW_ALIGN_BACK = wxNewId();
const long LayoutPanel::ID_PREVIEW_DISTRIBUTE = wxNewId();
const long LayoutPanel::ID_PREVIEW_H_DISTRIBUTE = wxNewId();
const long LayoutPanel::ID_PREVIEW_V_DISTRIBUTE = wxNewId();
const long LayoutPanel::ID_PREVIEW_D_DISTRIBUTE = wxNewId();
const long LayoutPanel::ID_MNU_REMOVE_MODEL_FROM_GROUP = wxNewId();
const long LayoutPanel::ID_MNU_EDIT_SUBMODEL_ALIAS = wxNewId();
const long LayoutPanel::ID_MNU_DELETE_MODEL = wxNewId();
const long LayoutPanel::ID_MNU_DELETE_MODEL_GROUP = wxNewId();
const long LayoutPanel::ID_MNU_DELETE_EMPTY_MODEL_GROUPS = wxNewId();
const long LayoutPanel::ID_MNU_DELETE_ALL_ALIASES = wxNewId();
const long LayoutPanel::ID_MNU_RENAME_MODEL_GROUP = wxNewId();
const long LayoutPanel::ID_MNU_CLONE_MODEL_GROUP = wxNewId();
const long LayoutPanel::ID_MNU_BULKEDIT_GROUP_TAGCOLOR = wxNewId();
const long LayoutPanel::ID_MNU_BULKEDIT_GROUP_PREVIEW = wxNewId();
const long LayoutPanel::ID_MNU_MAKESCVALID = wxNewId();
const long LayoutPanel::ID_MNU_MAKEALLSCVALID = wxNewId();
const long LayoutPanel::ID_MNU_MAKEALLSCNOTOVERLAPPING = wxNewId();
const long LayoutPanel::ID_MNU_ADD_MODEL_GROUP = wxNewId();
const long LayoutPanel::ID_MNU_ADD_TO_EXISTING_GROUPS = wxNewId();
const long LayoutPanel::ID_MNU_REMOVE_FROM_EXISTING_GROUPS = wxNewId();
const long LayoutPanel::ID_PREVIEW_DELETE_ACTIVE = wxNewId();
const long LayoutPanel::ID_PREVIEW_RENAME_ACTIVE = wxNewId();
const long LayoutPanel::ID_PREVIEW_MODEL_ADDPOINT = wxNewId();
const long LayoutPanel::ID_PREVIEW_MODEL_DELETEPOINT = wxNewId();
const long LayoutPanel::ID_PREVIEW_MODEL_ADDCURVE = wxNewId();
const long LayoutPanel::ID_PREVIEW_MODEL_DELCURVE = wxNewId();
const long LayoutPanel::ID_PREVIEW_MODEL_SET_SEGMENTS = wxNewId();
const long LayoutPanel::ID_PREVIEW_SAVE_LAYOUT_IMAGE = wxNewId();
const long LayoutPanel::ID_PREVIEW_PRINT_LAYOUT_IMAGE = wxNewId();
const long LayoutPanel::ID_PREVIEW_SAVE_VIEWPOINT = wxNewId();
const long LayoutPanel::ID_PREVIEW_VIEWPOINT_DEFAULT = wxNewId();
const long LayoutPanel::ID_PREVIEW_VIEWPOINT_DEFAULT_RESTORE = wxNewId();
const long LayoutPanel::ID_PREVIEW_SHOW_VIEW_CUBE = wxNewId();
const long LayoutPanel::ID_PREVIEW_ORTHOGRAPHIC = wxNewId();
const long LayoutPanel::ID_PREVIEW_ALIGN_GRID = wxNewId();
const long LayoutPanel::ID_PREVIEW_SNAP_MODELS = wxNewId();
const long LayoutPanel::ID_PREVIEW_SNAP_GRID = wxNewId();
const long LayoutPanel::ID_PREVIEW_VIEWPOINT2D = wxNewId();
const long LayoutPanel::ID_PREVIEW_VIEWPOINT3D = wxNewId();
const long LayoutPanel::ID_PREVIEW_DELETEVIEWPOINT2D = wxNewId();
const long LayoutPanel::ID_PREVIEW_DELETEVIEWPOINT3D = wxNewId();
const long LayoutPanel::ID_PREVIEW_IMPORTMODELSFROMRGBEFFECTS = wxNewId();
const long LayoutPanel::ID_PREVIEW_IMPORT_MODELS_FROM_LORS5 = wxNewId();
const long LayoutPanel::ID_ADD_OBJECT_IMAGE = wxNewId();
const long LayoutPanel::ID_ADD_OBJECT_GRIDLINES = wxNewId();
const long LayoutPanel::ID_ADD_OBJECT_TERRIAN = wxNewId();
const long LayoutPanel::ID_ADD_OBJECT_RULER = wxNewId();
const long LayoutPanel::ID_ADD_OBJECT_MESH = wxNewId();
const long LayoutPanel::ID_ADD_DMX_MOVING_HEAD = wxNewId();
const long LayoutPanel::ID_ADD_DMX_MOVING_HEAD_ADV = wxNewId();
const long LayoutPanel::ID_ADD_DMX_GENERAL = wxNewId();
const long LayoutPanel::ID_ADD_DMX_FOUNTAIN = wxNewId();
const long LayoutPanel::ID_ADD_DMX_COLD_SPARK = wxNewId();
const long LayoutPanel::ID_ADD_DMX_FLAME = wxNewId();
const long LayoutPanel::ID_ADD_DMX_CO2 = wxNewId();
const long LayoutPanel::ID_ADD_DMX_SMOKE = wxNewId();
const long LayoutPanel::ID_ADD_DMX_SNOW = wxNewId();
const long LayoutPanel::ID_ADD_DMX_BUBBLE = wxNewId();
const long LayoutPanel::ID_ADD_DMX_LIGHT_BAR = wxNewId();
const long LayoutPanel::ID_ADD_DMX_BLINDER = wxNewId();
const long LayoutPanel::ID_ADD_DMX_STROBE_BAR = wxNewId();
const long LayoutPanel::ID_ADD_DMX_MOVING_BAR = wxNewId();
const long LayoutPanel::ID_ADD_DMX_SKULL = wxNewId();
const long LayoutPanel::ID_ADD_DMX_SERVO = wxNewId();
const long LayoutPanel::ID_ADD_DMX_SERVO_3D = wxNewId();
const long LayoutPanel::ID_ADD_DMX_FLOODLIGHT = wxNewId();
const long LayoutPanel::ID_ADD_DMX_FLOODAREA = wxNewId();
const long LayoutPanel::ID_PREVIEW_MODEL_CAD_EXPORT = wxNewId();
const long LayoutPanel::ID_PREVIEW_LAYOUT_DXF_EXPORT = wxNewId();
const long LayoutPanel::ID_PREVIEW_EXPORT_FACESSTATESSUBMODELS = wxNewId();
const long LayoutPanel::ID_PREVIEW_FLIP_HORIZONTAL = wxNewId();
const long LayoutPanel::ID_PREVIEW_FLIP_VERTICAL = wxNewId();
const long LayoutPanel::ID_PREVIEW_SWAP_START_END = wxNewId();
const long LayoutPanel::ID_SET_CENTER_OFFSET = wxNewId();
const long LayoutPanel::ID_TEXTCTRL_MODEL_FILTER = wxNewId();
const long LayoutPanel::ID_TEXTCTRL_GROUP_FILTER = wxNewId();

#define CHNUMWIDTH "10000000000000"

#define PlatformHandleSelectionChanged() HandleSelectionChanged()

class ModelTreeData : public wxTreeItemData {
public:
    ModelTreeData(Model *m, int NativeOrder, bool fullname) :wxTreeItemData(), fullname(fullname), model(m) {
        wxASSERT(m != nullptr);
        //a SetFromXML call on the parent (example: recalc start channels) will cause
        //submodel pointers to be deleted.  Need to not save them, but instead, use the parent
        //and query by name
        nativeOrder = NativeOrder;
        SubModel *s = dynamic_cast<SubModel*>(m);
        if (s != nullptr) {
            model = s->GetParent();
            subModel = s->GetName();
        }
        SetChannels(m);
    };
    virtual ~ModelTreeData() {};

    Model *GetModel() const
    {
        if ("" != subModel) {
            return model->GetSubModel(subModel);
        }
        return model;
    }
    void SetChannels(Model* m)
    {
        startingChannel = m->GetNumberFromChannelString(m->ModelStartChannel);
        endingChannel = m->GetLastChannel();
    }
    // The model pointer this item holds, never dereferenced (it may have
    // been freed until the list reloads).
    Model* HeldModel() const { return model; }
    bool IsSubModel() const { return !subModel.empty(); }
    bool IsFor(const Model* m) const
    {
        const SubModel* s = dynamic_cast<const SubModel*>(m);
        return s != nullptr ? model == s->GetParent() && subModel == s->GetName() : model == m && subModel.empty();
    }

    int startingChannel;
    int endingChannel;
    int nativeOrder;
    bool fullname;
private:
    Model *model;
    std::string subModel;
};

// A model button's picture, drawn from the original in exactly the size a display scaling needs.
class ModelButtonBundleImpl : public wxBitmapBundleImpl {
public:
    ModelButtonBundleImpl(const wxImage& image, int size) :
        _image(image), _size(size, size) {}

    wxSize GetDefaultSize() const override { return _size; }
    wxSize GetPreferredBitmapSizeAtScale(double scale) const override { return _size * scale; }

    wxBitmap GetBitmap(const wxSize& size) override {
        if (!_bitmap.IsOk() || _bitmap.GetSize() != size) {
#ifdef __WXMSW__
            const wxImageResizeQuality quality = wxIMAGE_QUALITY_BICUBIC;
#else
            const wxImageResizeQuality quality = wxIMAGE_QUALITY_HIGH;
#endif
            _bitmap = wxBitmap(_image.Scale(size.x, size.y, quality));
        }
        return _bitmap;
    }

private:
    const wxImage _image;
    const wxSize _size;
    wxBitmap _bitmap;
};

class NewModelBitmapButton : public wxBitmapButton
{
public:

    NewModelBitmapButton(wxWindow *parent, const wxImage &img, int iconSize, const std::string &type)
        : wxBitmapButton(parent, wxID_ANY, wxBitmapBundle()), modelType(type),
          originalImage(img), originalDisabled(img.ConvertToDisabled()), originalPressed(img.ConvertToDisabled(128)) {
        ResetToolTip();
        UpdateIconSize(iconSize);
    }
    virtual ~NewModelBitmapButton() {}

    void ResetToolTip() {
        if (modelType == "Download") {
            SetToolTip(_("Download a model"));
        } else if (modelType == "Import Custom") {
            SetToolTip(_("Import a model from a file"));
        } else if (modelType == "Add Object") {
            SetToolTip(_("Add a 3D object"));
        } else {
            SetToolTip("Create new " + modelType);
        }
    }

    wxBitmapBundle GetMenuBitmap() const {
        return wxBitmapBundle::FromBitmaps(originalImage.Scale(24, 24, wxIMAGE_QUALITY_HIGH), originalImage.Scale(48, 48, wxIMAGE_QUALITY_HIGH));
    }

    // iconSize is in DIP: the button picks the size for its screen itself, also after a move.
    void UpdateIconSize(int iconSize) {
        bitmap = wxBitmapBundle::FromImpl(new ModelButtonBundleImpl(originalImage, iconSize));
        bitmapDisabled = wxBitmapBundle::FromImpl(new ModelButtonBundleImpl(originalDisabled, iconSize));
        pressedBitmap = wxBitmapBundle::FromImpl(new ModelButtonBundleImpl(originalPressed, iconSize));

        SetState(state);
        InvalidateBestSize();
    }

    void SetState(unsigned int s) {
        if (s > 2) {
            s = 0;
        }
        state = s;
        if (state == 2) {
            SetBitmap(bitmapDisabled);
        } else if (state == 1) {
            SetBitmap(pressedBitmap);
        } else {
            SetBitmap(bitmap);
        }
    }
    unsigned int GetState() const
    {
        return state;
    }
    const std::string &GetModelType() const
    {
        return modelType;
    }
protected:
private:
    const std::string modelType;
    uint32_t state = 0;
    wxImage originalImage;
    wxImage originalDisabled;
    wxImage originalPressed;
    wxBitmapBundle bitmap;
    wxBitmapBundle bitmapDisabled;
    wxBitmapBundle pressedBitmap;
};

static void SetTreeImages(wxTreeListCtrl* tree, const wxVector<wxBitmapBundle>& images);

static wxString NoModelsText()
{
    return _("No models yet. Pick a shape above the preview, then drag in the preview to draw it.");
}

// `amount` of the first system colour in the second, as they are right now.
static wxColour MixColours(wxSystemColour fg, wxSystemColour bg, double amount)
{
    const wxColour a = wxSystemSettings::GetColour(fg);
    const wxColour b = wxSystemSettings::GetColour(bg);
    return wxColour(wxColour::AlphaBlend(a.Red(), b.Red(), amount),
                    wxColour::AlphaBlend(a.Green(), b.Green(), amount),
                    wxColour::AlphaBlend(a.Blue(), b.Blue(), amount));
}

LayoutPanel::LayoutPanel(wxWindow* parent, xLightsFrame *xl, wxPanel* sequencer) : xlights(xl), main_sequencer(sequencer)
{
    

	//(*Initialize(LayoutPanel)
	wxFlexGridSizer* FlexGridSizer3;
	wxFlexGridSizer* FlexGridSizer4;
	wxFlexGridSizer* FlexGridSizerPreview;
	wxFlexGridSizer* LayoutGLSizer;
	wxFlexGridSizer* LeftPanelSizer;

	Create(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("wxID_ANY"));
	FlexGridSizerPreview = new wxFlexGridSizer(1, 1, 0, 0);
	FlexGridSizerPreview->AddGrowableCol(0);
	FlexGridSizerPreview->AddGrowableRow(0);
	SplitterWindow2 = new wxSplitterWindow(this, ID_SPLITTERWINDOW2, wxDefaultPosition, wxDefaultSize, wxSP_3D|wxSP_LIVE_UPDATE, _T("ID_SPLITTERWINDOW2"));
	SplitterWindow2->SetMinimumPaneSize(10);
	SplitterWindow2->SetSashGravity(0.5);
	LeftPanel = new wxPanel(SplitterWindow2, ID_PANEL5, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL5"));
	LeftPanelSizer = new wxFlexGridSizer(0, 1, 0, 0);
	LeftPanelSizer->AddGrowableCol(0);
	LeftPanelSizer->AddGrowableRow(0);
	ModelSplitter = new wxSplitterWindow(LeftPanel, ID_SPLITTERWINDOW1, wxDefaultPosition, wxDefaultSize, wxSP_3D|wxSP_LIVE_UPDATE, _T("ID_SPLITTERWINDOW1"));
	ModelSplitter->SetMinimumPaneSize(0);
	ModelSplitter->SetSashGravity(0.5);
	FirstPanel = new wxPanel(ModelSplitter, ID_PANEL3, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL3"));
	FlexGridSizer4 = new wxFlexGridSizer(0, 1, 0, 0);
	FlexGridSizer4->AddGrowableCol(0);
	FlexGridSizer4->AddGrowableRow(0);
	Notebook_Objects = new wxNotebook(FirstPanel, ID_NOTEBOOK_OBJECTS, wxDefaultPosition, wxDefaultSize, 0, _T("ID_NOTEBOOK_OBJECTS"));
	Notebook_Objects->SetMinSize(wxDLG_UNIT(FirstPanel,wxSize(-1,100)));
	PanelModels = new wxPanel(Notebook_Objects, ID_PANEL4, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL4"));
	PanelObjects = new wxPanel(Notebook_Objects, ID_PANEL_Objects, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL_Objects"));
	Notebook_Objects->AddPage(PanelModels, _("Models"), false);
	Notebook_Objects->AddPage(PanelObjects, _("3D Objects"), false);
	FlexGridSizer4->Add(Notebook_Objects, 1, wxALL|wxEXPAND, 1);
	FirstPanel->SetSizer(FlexGridSizer4);
	SecondPanel = new wxPanel(ModelSplitter, ID_PANEL2, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL2"));
	ModelSplitter->SplitHorizontally(FirstPanel, SecondPanel);
	LeftPanelSizer->Add(ModelSplitter, 1, wxALL|wxEXPAND, 2);
	FlexGridSizer3 = new wxFlexGridSizer(0, 2, 0, 0);
	CheckBox_3D = new wxCheckBox(LeftPanel, ID_CHECKBOX_3D, _("3D"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX_3D"));
	CheckBox_3D->SetValue(false);
	FlexGridSizer3->Add(CheckBox_3D, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	CheckBoxOverlap = new wxCheckBox(LeftPanel, ID_CHECKBOXOVERLAP, _("Overlap checks enabled"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOXOVERLAP"));
	CheckBoxOverlap->SetValue(false);
	FlexGridSizer3->Add(CheckBoxOverlap, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 1);
	LeftPanelSizer->Add(FlexGridSizer3, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
	ButtonSavePreview = new wxButton(LeftPanel, ID_BUTTON_SAVE_PREVIEW, _("Save"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_SAVE_PREVIEW"));
	LeftPanelSizer->Add(ButtonSavePreview, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	LeftPanel->SetSizer(LeftPanelSizer);
	PreviewGLPanel = new wxPanel(SplitterWindow2, ID_PANEL1, wxDefaultPosition, wxDefaultSize, 0, _T("ID_PANEL1"));
	PreviewGLSizer = new wxFlexGridSizer(3, 1, 0, 0);
	PreviewGLSizer->AddGrowableCol(0);
	PreviewGLSizer->AddGrowableRow(1);
	TopBarSizer = new wxFlexGridSizer(0, 6, 0, 0);
	TopBarSizer->AddGrowableCol(0);
	ToolSizer = new wxFlexGridSizer(0, 10, 0, 0);
	TopBarSizer->Add(ToolSizer, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 3);
	StaticText1 = new wxStaticText(PreviewGLPanel, ID_STATICTEXT1, _("Preview:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT1"));
	wxFont StaticText1Font = wxSystemSettings::GetFont(wxSYS_DEFAULT_GUI_FONT);
	if ( !StaticText1Font.Ok() ) StaticText1Font = wxSystemSettings::GetFont(wxSYS_DEFAULT_GUI_FONT);
	StaticText1Font.SetWeight(wxFONTWEIGHT_BOLD);
	StaticText1->SetFont(StaticText1Font);
	TopBarSizer->Add(StaticText1, 1, wxLEFT|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 40);
	ChoiceLayoutGroups = new wxChoice(PreviewGLPanel, ID_CHOICE_PREVIEWS, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE_PREVIEWS"));
	TopBarSizer->Add(ChoiceLayoutGroups, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 5);
	PreviewGLSizer->Add(TopBarSizer, 1, wxALL|wxALIGN_LEFT, 3);
	LayoutGLSizer = new wxFlexGridSizer(0, 2, 0, 0);
	LayoutGLSizer->AddGrowableCol(0);
	LayoutGLSizer->AddGrowableRow(0);
	ScrollBarLayoutVert = new wxScrollBar(PreviewGLPanel, ID_SCROLLBAR1, wxDefaultPosition, wxDefaultSize, wxSB_VERTICAL, wxDefaultValidator, _T("ID_SCROLLBAR1"));
	ScrollBarLayoutVert->SetScrollbar(0, 1, 10, 1);
	LayoutGLSizer->Add(ScrollBarLayoutVert, 1, wxALL|wxEXPAND, 0);
	ScrollBarLayoutHorz = new wxScrollBar(PreviewGLPanel, ID_SCROLLBAR2, wxDefaultPosition, wxDefaultSize, wxSB_HORIZONTAL, wxDefaultValidator, _T("ID_SCROLLBAR2"));
	ScrollBarLayoutHorz->SetScrollbar(0, 1, 10, 1);
	LayoutGLSizer->Add(ScrollBarLayoutHorz, 1, wxALL|wxEXPAND, 0);
	LayoutGLSizer->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
	PreviewGLSizer->Add(LayoutGLSizer, 1, wxALL|wxEXPAND, 0);
	PreviewGLPanel->SetSizer(PreviewGLSizer);
	SplitterWindow2->SplitVertically(LeftPanel, PreviewGLPanel);
	FlexGridSizerPreview->Add(SplitterWindow2, 1, wxALL|wxEXPAND, 1);
	SetSizer(FlexGridSizerPreview);

	Connect(ID_NOTEBOOK_OBJECTS, wxEVT_COMMAND_NOTEBOOK_PAGE_CHANGED, (wxObjectEventFunction)&LayoutPanel::OnNotebook_ObjectsPageChanged);
	Connect(ID_CHECKBOX_3D, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&LayoutPanel::OnCheckBox_3DClick);
	Connect(ID_CHECKBOXOVERLAP, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&LayoutPanel::OnCheckBoxOverlapClick);
	Connect(ID_BUTTON_SAVE_PREVIEW, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&LayoutPanel::OnButtonSavePreviewClick);
	Connect(ID_CHOICE_PREVIEWS, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&LayoutPanel::OnChoiceLayoutGroupsSelect);
	Connect(ID_SPLITTERWINDOW2, wxEVT_COMMAND_SPLITTER_SASH_POS_CHANGED, (wxObjectEventFunction)&LayoutPanel::OnSplitterWindowSashPosChanged);
	//*)

    TopBarSizer->GetItem(StaticText1)->SetBorder(FromDIP(40));

    PanelGroups = new wxPanel(Notebook_Objects, wxNewId(), wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL_GROUPS"));
    Notebook_Objects->InsertPage(1, PanelGroups, _("Groups"), false);
    PanelControllers = new wxPanel(Notebook_Objects, wxNewId(), wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL_CONTROLLERS"));
    Notebook_Objects->InsertPage(2, PanelControllers, _("Controllers"), false);
    Notebook_Objects->ChangeSelection(0);

    ScrollBarLayoutHorz->Hide();
    ScrollBarLayoutVert->Hide();

    spdlog::debug("LayoutPanel basic setup complete");
    modelPreview = new ModelPreview( (wxPanel*) PreviewGLPanel, xlights, true, 0, false, true);
    modelPreview->SetControllerObjectContext(ControllerObjectContext::LayoutEditor);
    // The card takes the place of the canvas rather than lying on top of it:
    // a window over an OpenGL/Metal/Vulkan surface is not reliable everywhere.
    _previewHint = new wxStaticText(PreviewGLPanel, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxST_NO_AUTORESIZE | wxST_ELLIPSIZE_END);
    _previewHint->Hide();
    CreateStartCard();
    wxBoxSizer* canvasSizer = new wxBoxSizer(wxVERTICAL);
    canvasSizer->Add(_previewHint, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(6));
    canvasSizer->Add(_startCard, 1, wxEXPAND);
    canvasSizer->Add(modelPreview, 1, wxEXPAND);
    LayoutGLSizer->Insert(0, canvasSizer, 1, wxALL | wxEXPAND, 0);
    PreviewGLSizer->Fit(PreviewGLPanel);
    PreviewGLSizer->SetSizeHints(PreviewGLPanel);
    FlexGridSizerPreview->Fit(this);
    FlexGridSizerPreview->SetSizeHints(this);
    spdlog::debug("LayoutPanel ModelPreview created");

    modelPreview->Connect(wxEVT_LEFT_DOWN,(wxObjectEventFunction)&LayoutPanel::OnPreviewLeftDown, nullptr,this);
    modelPreview->Connect(wxEVT_LEFT_UP,(wxObjectEventFunction)&LayoutPanel::OnPreviewLeftUp, nullptr,this);
    modelPreview->Connect(wxEVT_RIGHT_DOWN,(wxObjectEventFunction)&LayoutPanel::OnPreviewRightDown, nullptr,this);
    modelPreview->Connect(wxEVT_RIGHT_UP,(wxObjectEventFunction)&LayoutPanel::OnPreviewRightUp, nullptr,this);
    modelPreview->Connect(wxEVT_MOTION,(wxObjectEventFunction)&LayoutPanel::OnPreviewMouseMove, nullptr,this);
    modelPreview->Connect(wxEVT_LEAVE_WINDOW,(wxObjectEventFunction)&LayoutPanel::OnPreviewMouseLeave, nullptr, this);
    modelPreview->Connect(wxEVT_LEFT_DCLICK, (wxObjectEventFunction)&LayoutPanel::OnPreviewLeftDClick, nullptr, this);
    modelPreview->Connect(wxEVT_MOUSEWHEEL, (wxObjectEventFunction)&LayoutPanel::OnPreviewMouseWheel, nullptr, this);
    modelPreview->Connect(wxEVT_MIDDLE_DOWN, (wxObjectEventFunction)&LayoutPanel::OnPreviewMouseWheelDown, nullptr, this);
    modelPreview->Connect(wxEVT_MIDDLE_UP, (wxObjectEventFunction)&LayoutPanel::OnPreviewMouseWheelUp, nullptr, this);

    if (modelPreview->EnableTouchEvents(wxTOUCH_ROTATE_GESTURE | wxTOUCH_ZOOM_GESTURE)) {
        modelPreview->Connect(wxEVT_GESTURE_ROTATE, (wxObjectEventFunction)&LayoutPanel::OnPreviewRotateGesture, nullptr, this);
        modelPreview->Connect(wxEVT_GESTURE_ZOOM, (wxObjectEventFunction)&LayoutPanel::OnPreviewZoomGesture, nullptr, this);
    }
    modelPreview->Connect(EVT_MOTION3D, (wxObjectEventFunction)&LayoutPanel::OnPreviewMotion3D, nullptr, this);
    modelPreview->Connect(EVT_MOTION3D_BUTTONCLICKED, (wxObjectEventFunction)&LayoutPanel::OnPreviewMotion3DButtonEvent, nullptr, this);

    propertyEditor = new xlPropertyGrid(ModelSplitter,
                                        wxID_ANY, // id
                                        wxDefaultPosition, // position
                                        wxDefaultSize, // size
                                        // Here are just some of the supported window styles
                                        //wxPG_AUTO_SORT | // Automatic sorting after items added
                                        wxPG_SPLITTER_AUTO_CENTER | // Automatically center splitter until user manually adjusts it
                                        // Default style
                                        wxPG_DEFAULT_STYLE);
    propertyEditor->SetExtraStyle(wxWS_EX_PROCESS_IDLE | wxPG_EX_HELP_AS_TOOLTIPS);
    LayoutUtils::CreateImageList(m_imageList);
    _collabLockIcon = (int)m_imageList.size();
    m_imageList.push_back(wxArtProvider::GetBitmapBundle("xlART_PADLOCK_CLOSED", wxART_LIST));

    wxFlexGridSizer* FlexGridSizerModels = new wxFlexGridSizer(0, 1, 0, 0);
	FlexGridSizerModels->AddGrowableCol(0);
	FlexGridSizerModels->AddGrowableRow(0);
	wxPanel* new_panel = new wxPanel(PanelModels, wxNewId(), wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_OBJECTS_PANEL"));
	FlexGridSizerModels->Add(new_panel, 1, wxALL|wxEXPAND, 0);
    PanelModels->SetSizer(FlexGridSizerModels);
    wxSizer* sizer1 = new wxBoxSizer(wxVERTICAL);

    wxBoxSizer* filterSizer = new wxBoxSizer(wxHORIZONTAL);
    ModelFilterCtrl = new wxSearchCtrl(new_panel, ID_TEXTCTRL_MODEL_FILTER,
        wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER);
    ModelFilterCtrl->SetDescriptiveText("Filter models...");
    ModelFilterCtrl->SetToolTip(wxFilterQuery::Hint());
    ModelFilterCtrl->ShowCancelButton(true);
    ModelFilterCtrl->Bind(wxEVT_TEXT_ENTER, &LayoutPanel::OnModelFilterTextChanged, this);
    ModelFilterCtrl->Bind(wxEVT_SEARCHCTRL_SEARCH_BTN, &LayoutPanel::OnModelFilterTextChanged, this);
    ModelFilterCtrl->Bind(wxEVT_SEARCHCTRL_CANCEL_BTN, &LayoutPanel::OnModelFilterCancelBtn, this);
    ModelFilterCtrl->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
        const wxString text = ModelFilterCtrl->GetValue().Trim();
        if (text.IsEmpty()) {
            ApplyModelFilter();
        } else {
            _modelFilterDelay.TextChanged(text);
        }
        });
    filterSizer->Add(ModelFilterCtrl, 1, wxEXPAND | wxTOP, 2);
    sizer1->Add(filterSizer, 0, wxEXPAND);

    _noModelsText = new wxStaticText(new_panel, wxID_ANY, NoModelsText(),
                                     wxDefaultPosition, wxDefaultSize, wxST_WRAP);
    _noModelsText->Hide();
    sizer1->Add(_noModelsText, 0, wxEXPAND | wxALL, FromDIP(8));

    TreeListViewModels = CreateTreeListCtrl(wxTL_MULTIPLE, new_panel, ID_TREELISTVIEW_MODELS, "ID_TREELISTVIEW_MODELS", "LayoutModelListCols", _("Models"), modelsTreeCols);
    TreeListMiewInternalModel = TreeListViewModels->GetDataView()->GetModel();
    TreeListMiewInternalModel->IncRef();
    sizer1->Add(TreeListViewModels, wxSizerFlags(2).Expand());
    new_panel->SetSizer(sizer1);
    sizer1->SetSizeHints(new_panel);

    comparator.SetFrame(xlights);
    TreeListViewModels->SetItemComparator(&comparator);
    InstallTreeListColumnVisibility(TreeListViewModels, "LayoutModelListColsHidden", {}, [this] { MeasureTreeColumns(TreeListViewModels); });

    wxFlexGridSizer* FlexGridSizerGroups = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizerGroups->AddGrowableCol(0);
    FlexGridSizerGroups->AddGrowableRow(0);
    wxPanel* groups_panel_holder = new wxPanel(PanelGroups, wxNewId(), wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_GROUPS_PANEL"));
    FlexGridSizerGroups->Add(groups_panel_holder, 1, wxALL | wxEXPAND, 0);
    PanelGroups->SetSizer(FlexGridSizerGroups);
    wxSizer* groupsSizer = new wxBoxSizer(wxVERTICAL);

    wxBoxSizer* groupFilterSizer = new wxBoxSizer(wxHORIZONTAL);
    GroupFilterCtrl = new wxSearchCtrl(groups_panel_holder, ID_TEXTCTRL_GROUP_FILTER,
        wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER);
    GroupFilterCtrl->SetDescriptiveText("Filter groups...");
    GroupFilterCtrl->SetToolTip(wxFilterQuery::Hint());
    GroupFilterCtrl->ShowCancelButton(true);
    GroupFilterCtrl->Bind(wxEVT_TEXT_ENTER, &LayoutPanel::OnGroupFilterTextChanged, this);
    GroupFilterCtrl->Bind(wxEVT_SEARCHCTRL_SEARCH_BTN, &LayoutPanel::OnGroupFilterTextChanged, this);
    GroupFilterCtrl->Bind(wxEVT_SEARCHCTRL_CANCEL_BTN, &LayoutPanel::OnGroupFilterCancelBtn, this);
    GroupFilterCtrl->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
        const wxString text = GroupFilterCtrl->GetValue().Trim();
        if (text.IsEmpty()) {
            ApplyGroupFilter();
        } else {
            _groupFilterDelay.TextChanged(text);
        }
        });
    groupFilterSizer->Add(GroupFilterCtrl, 1, wxEXPAND | wxTOP, 2);
    groupsSizer->Add(groupFilterSizer, 0, wxEXPAND);

    TreeListViewGroups = CreateTreeListCtrl(wxTL_MULTIPLE, groups_panel_holder, ID_TREELISTVIEW_GROUPS, "ID_TREELISTVIEW_GROUPS", "LayoutGroupListCols", _("Groups"), groupsTreeCols);
    TreeListGroupsInternalModel = TreeListViewGroups->GetDataView()->GetModel();
    TreeListGroupsInternalModel->IncRef();
    groupsSizer->Add(TreeListViewGroups, wxSizerFlags(2).Expand());
    groups_panel_holder->SetSizer(groupsSizer);
    groupsSizer->SetSizeHints(groups_panel_holder);
    TreeListViewGroups->SetItemComparator(&comparator);
    InstallTreeListColumnVisibility(TreeListViewGroups, "LayoutGroupListColsHidden", {}, [this] { MeasureTreeColumns(TreeListViewGroups); });

    ModelSplitter->ReplaceWindow(SecondPanel, propertyEditor);
    SecondPanel->Destroy();

    auto* config = GetXLightsConfig();
    int msp = config->Read("LayoutModelSplitterSash", -1);
    int sp = config->Read("LayoutMainSplitterSashDIP", -1);
    if (sp != -1) {
        sp = FromDIP(sp);
    } else {
        sp = config->Read("LayoutMainSplitterSash", -1); // older versions stored pixels
    }
    is_3d = config->ReadBool("LayoutMode3D", false);
    CheckBox_3D->SetValue(is_3d);
    static_cast<ModelPreview*>(xlights->GetHousePreview())->Set3D(is_3d);

    ChoiceLayoutGroups->Enable();
    modelPreview->Set3D(is_3d);
    modelPreview->SetShowViewCube(config->ReadBool("LayoutShowViewCube", true));
    modelPreview->SetShowAlignGrid(config->ReadBool("LayoutShowAlignGrid", true));
    _snapToModels = config->ReadBool("LayoutSnapToModels", false);
    _snapToGrid = config->ReadBool("LayoutSnapToGrid", false);

    propertyEditor->Connect(wxEVT_PG_CHANGING, (wxObjectEventFunction)&LayoutPanel::OnPropertyGridChanging,0,this);
    propertyEditor->Connect(wxEVT_PG_CHANGED, (wxObjectEventFunction)&LayoutPanel::OnPropertyGridChange,0,this);
    propertyEditor->Connect(wxEVT_PG_SELECTED, (wxObjectEventFunction)&LayoutPanel::OnPropertyGridSelection,0,this);
    propertyEditor->Connect(wxEVT_PG_ITEM_COLLAPSED, (wxObjectEventFunction)&LayoutPanel::OnPropertyGridItemCollapsed,0,this);
    propertyEditor->Connect(wxEVT_PG_ITEM_EXPANDED, (wxObjectEventFunction)&LayoutPanel::OnPropertyGridItemExpanded,0,this);
    propertyEditor->Connect(wxEVT_PG_RIGHT_CLICK, (wxObjectEventFunction)&LayoutPanel::OnPropertyGridRightClick, 0, this);
    propertyEditor->SetValidationFailureBehavior(wxPGVFBFlags::MarkCell | wxPGVFBFlags::Beep);

    spdlog::debug("LayoutPanel property grid created");

    AddModelButton("Arches", arches);
    AddModelButton("Candy Canes", canes);
    AddModelButton("Channel Block", channelblock_xpm);
    AddModelButton("Circle", circles);
    AddModelButton("Cube", cube_xpm);
    AddModelButton("Custom", custom);
    AddModelButton("DMX", add_dmx_xpm);
    AddModelButton("Icicles", icicles_xpm);
    AddModelButton("Image", image_xpm);
    AddModelButton("Label", label_model_xpm);
    AddModelButton("Matrix", matrix);
    AddModelButton("Poly Line", polyline);
    AddModelButton("Single Line", singleline);
    AddModelButton("Sphere", sphere);
    AddModelButton("Spinner", spinner);
    AddModelButton("Star", star);
    AddModelButton("Tree", tree);
    AddModelButton("Window Frame", frame);
    AddModelButton("Download", download);
    AddModelButton("Import Custom", import);
    obj_button = AddModelButton("Add Object", object);
    UpdateAddObjectButton();

    // The model buttons live on a single row. Derive the column count from what
    // was actually added so adding a button here doesn't silently wrap the row.
    ToolSizer->SetCols(ToolSizer->GetItemCount());

    spdlog::debug("LayoutPanel model buttons created");

    modelPreview->Connect(wxID_CUT, wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::DoCut, nullptr,this);
    modelPreview->Connect(wxID_COPY, wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::DoCopy, nullptr,this);
    modelPreview->Connect(wxID_PASTE, wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::DoPaste, nullptr,this);
    modelPreview->Connect(wxID_UNDO, wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::DoUndo, nullptr,this);
    modelPreview->Connect(wxID_ANY, wxEVT_CHAR_HOOK, wxKeyEventHandler(LayoutPanel::OnCharHook), nullptr,this);
    modelPreview->Connect(wxID_ANY, wxEVT_CHAR, wxKeyEventHandler(LayoutPanel::OnChar), nullptr,this);

    TreeListViewModels->GetView()->Connect(wxID_CUT, wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::DoCut, nullptr,this);
    TreeListViewModels->GetView()->Connect(wxID_COPY, wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::DoCopy, nullptr,this);
    TreeListViewModels->GetView()->Connect(wxID_PASTE, wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::DoPaste, nullptr,this);
    TreeListViewModels->GetView()->Connect(wxID_UNDO, wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::DoUndo, nullptr,this);
    TreeListViewModels->GetView()->Connect(wxID_ANY, wxEVT_CHAR_HOOK, wxKeyEventHandler(LayoutPanel::OnListCharHook), nullptr, this);
    TreeListViewGroups->GetView()->Connect(wxID_CUT, wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::DoCut, nullptr,this);
    TreeListViewGroups->GetView()->Connect(wxID_COPY, wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::DoCopy, nullptr,this);
    TreeListViewGroups->GetView()->Connect(wxID_PASTE, wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::DoPaste, nullptr,this);
    TreeListViewGroups->GetView()->Connect(wxID_UNDO, wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::DoUndo, nullptr,this);
    TreeListViewGroups->GetView()->Connect(wxID_ANY, wxEVT_CHAR_HOOK, wxKeyEventHandler(LayoutPanel::OnListCharHook), nullptr, this);
    wxScrolledWindow *sw = new wxScrolledWindow(ModelSplitter);
    wxBoxSizer* sizer = new wxBoxSizer(wxVERTICAL);
    sw->SetSizer(sizer);
    model_grp_panel = new ModelGroupPanel(sw, xlights->AllModels, this);
    sizer->Add( model_grp_panel, 1, wxEXPAND | wxALL, 1 );
    sw->SetScrollRate(FromDIP(5), FromDIP(5));
    sw->Hide();

    spdlog::debug("LayoutPanel model group panel created");

    // Setup the Object List Panel
    //wxScrolledWindow *sw2 = new wxScrolledWindow(ModelSplitter);
    wxBoxSizer* sizer2 = new wxBoxSizer(wxVERTICAL);
    //->SetSizer(sizer2);
    objects_panel = new ViewObjectPanel(PanelObjects, xlights->AllObjects, this);
    sizer2->Add( objects_panel, 1, wxEXPAND | wxALL, 1 );
    sizer2->SetSizeHints(objects_panel);
    PanelObjects->SetSizer(sizer2);
    sizer1->SetSizeHints(PanelObjects);
    //sw2->SetScrollRate(5,5);
    //sw2->Hide();
    //ViewObjectWindow = sw2;
    spdlog::debug("LayoutPanel object panel created");

    wxBoxSizer* controllersSizer = new wxBoxSizer(wxVERTICAL);
    controllers_panel = new ControllerListPanel(PanelControllers, xlights, this);
    controllersSizer->Add(controllers_panel, 1, wxEXPAND | wxALL, 1);
    PanelControllers->SetSizer(controllersSizer);
    controllers_panel->UpdateControllerList();

    LeftPanelSizer->Fit(LeftPanel);
    LeftPanelSizer->SetSizeHints(LeftPanel);
    FlexGridSizerPreview->Fit(this);
    FlexGridSizerPreview->SetSizeHints(this);

    ModelGroupWindow = sw;

    if( !is_3d ) {
        int objPage = FindNotebookPage(ObjectsPage::Objects);
        if (objPage >= 0) Notebook_Objects->RemovePage(objPage);
    }

    // Whatever size the window gets, the preview takes the difference.
    SplitterWindow2->SetSashGravity(0.0);
    if (sp != -1) {
        SplitterWindow2->SetSashPosition(sp);
    } else {
        _defaultSash = true;
    }
    // The splitter has no real size yet, so the default is applied as it gets one.
    SplitterWindow2->Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
        event.Skip();
        if (_defaultSash && SplitterWindow2->IsSplit()) {
            SplitterWindow2->SetSashPosition(LeftPanelDefaultWidth(), false);
        }
    });
    // Only sent while the user drags the sash.
    SplitterWindow2->Bind(wxEVT_SPLITTER_SASH_POS_CHANGING, [this](wxSplitterEvent& event) {
        event.Skip();
        _defaultSash = false;
    });
    // Replace ModelSplitter with an AUI-managed container.
    wxSizer* lps = LeftPanel->GetSizer();

    // Detach the old toolbar row from LeftPanelSizer — controls move to the preview.
    {
        wxSizer* fgs3 = CheckBox_3D->GetContainingSizer();
        if (fgs3) {
            fgs3->Detach(CheckBox_3D);
            fgs3->Detach(CheckBoxOverlap);
            lps->Detach(fgs3);
            delete fgs3;
        }
        lps->Detach(ButtonSavePreview);
    }

    ModelPanelContainer = new wxPanel(LeftPanel, wxID_ANY);
    lps->Replace(ModelSplitter, ModelPanelContainer);
    lps->Layout();

    FirstPanel->Reparent(ModelPanelContainer);

    // The settings pane hosts the property grid, the model-group editor, or
    // the controller properties panel — only one is shown at a time.
    SettingsPaneContainer = new wxPanel(ModelPanelContainer, wxID_ANY);
    propertyEditor->Reparent(SettingsPaneContainer);
    ModelGroupWindow->Reparent(SettingsPaneContainer);

    ModelSplitter->Destroy();
    ModelSplitter = nullptr;

    controllerProps = controllers_panel->CreatePropertiesPanel(SettingsPaneContainer);

    {
        wxBoxSizer* spSizer = new wxBoxSizer(wxVERTICAL);
        spSizer->Add(propertyEditor, 1, wxEXPAND);
        spSizer->Add(ModelGroupWindow, 1, wxEXPAND);
        spSizer->Add(controllerProps, 1, wxEXPAND);
        spSizer->Hide(ModelGroupWindow);
        spSizer->Hide(controllerProps);
        SettingsPaneContainer->SetSizer(spSizer);
    }

    LayoutAuiManager* new_layout_mgr = new LayoutAuiManager(ModelPanelContainer, wxAUI_MGR_ALLOW_FLOATING | wxAUI_MGR_DEFAULT);
    new_layout_mgr->m_onPaneStateChanged = [this]() {
        UpdateLayoutSplitter();
    };
    layout_mgr = new_layout_mgr;
    new_layout_mgr->Bind(wxEVT_AUI_PANE_CLOSE, &LayoutPanel::OnLayoutPaneClose, this);

    FirstPanel->SetMinSize(FromDIP(wxSize(0, kListPaneMinHeight)));
    int listHeight = (msp > 0) ? msp : FromDIP(kListHeightFallback);
    layout_mgr->AddPane(FirstPanel, wxAuiPaneInfo()
        .Name("ModelList")
        .Caption(kListPaneCaption)
        .CaptionVisible(true)
        .GripperTop(true)
        .CloseButton(false)
        .Floatable(true)
        .Dockable(true)
        .TopDockable(true)
        .BottomDockable(true)
        .LeftDockable(false)
        .RightDockable(false)
        .Top().Layer(0).Row(0)
        .BestSize(-1, listHeight)
        .FloatingSize(FloatingPaneSize())
        .MinSize(FromDIP(wxSize(300, kListPaneMinHeight))));

    SettingsPaneContainer->SetMinSize(FromDIP(wxSize(0, kPaneMinHeight)));
    layout_mgr->AddPane(SettingsPaneContainer, wxAuiPaneInfo()
        .Name("ModelSettings")
        .Caption("Background Properties")
        .CaptionVisible(true)
        .CloseButton(false)
        .Floatable(true)
        .TopDockable(false)
        .BottomDockable(false)
        .LeftDockable(false)
        .RightDockable(false)
        .Center()
        .FloatingSize(FloatingPaneSize())
        .MinSize(FromDIP(wxSize(0, kPaneMinHeight))));

    wxString auiPerspective;
    config->Read("LayoutAUIPerspective2", &auiPerspective, wxEmptyString);
    if (!auiPerspective.empty()) {
        layout_mgr->LoadPerspective(ToDisplayScale(auiPerspective, this));
    }
    // Always reapply settings that LoadPerspective overwrites via SafeSet()
    layout_mgr->GetPane("ModelList").MinSize(FromDIP(wxSize(300, kListPaneMinHeight))).CaptionVisible(true).Caption(kListPaneCaption).GripperTop(true)
        .Floatable(true).CloseButton(false).TopDockable(true).BottomDockable(true).LeftDockable(false).RightDockable(false);
    layout_mgr->GetPane("ModelSettings").MinSize(FromDIP(wxSize(0, kPaneMinHeight))).CaptionVisible(true).Caption("Background Properties")
        .Floatable(true).CloseButton(false).TopDockable(false).BottomDockable(false).LeftDockable(false).RightDockable(false);
    // Always start with the two main panels docked and visible regardless of
    // what was saved.  If the saved perspective had them floating or hidden
    // (e.g. closed while on another tab, or crashed), force them back to
    // docked+shown.
    layout_mgr->GetPane("ModelList").Top().Dock().Show();
    layout_mgr->GetPane("ModelSettings").Center().Dock().Show();
    layout_mgr->Update();
    // Enable splitter auto-collapse / expand logic now that AUI is fully set up.
    _auiInitialized = true;
    UpdateLayoutSplitter();

    // Move 3D / Overlap / Save controls to a bar at the bottom-center of the
    // layout preview canvas, below the GL canvas.
    wxPanel* layoutControlsBar = new wxPanel(PreviewGLPanel, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_SIMPLE);
    CheckBox_3D->Reparent(layoutControlsBar);
    CheckBoxOverlap->Reparent(layoutControlsBar);
    ButtonSavePreview->Reparent(layoutControlsBar);

    LabelDirectoriesFooter = new wxStaticText(layoutControlsBar, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, 0);
    LabelDirectoriesFooter->Bind(wxEVT_SYS_COLOUR_CHANGED, [this](wxSysColourChangedEvent& event) {
        event.Skip();
        CallAfter([this]() {
            UpdateDirectoriesFooter();
            LabelDirectoriesFooter->Refresh();
        });
    });
    // The padlock of the collaboration is drawn for light or dark mode
    Bind(wxEVT_SYS_COLOUR_CHANGED, [this](wxSysColourChangedEvent& event) {
        event.Skip();
        CallAfter([this]() {
            m_imageList[_collabLockIcon] = wxArtProvider::GetBitmapBundle("xlART_PADLOCK_CLOSED", wxART_LIST);
            for (wxTreeListCtrl* tree : { TreeListViewModels, TreeListViewGroups }) {
                SetTreeImages(tree, m_imageList);
                tree->GetView()->Refresh();
            }
        });
    });
    ButtonOpenShowFolder = new wxBitmapButton(layoutControlsBar, wxID_ANY, wxArtProvider::GetBitmapBundle("wxART_FOLDER_OPEN", wxART_BUTTON));
    ButtonOpenShowFolder->SetToolTip("Select Show Folder");
    ButtonOpenShowFolder->Bind(wxEVT_BUTTON, [this](wxCommandEvent& e) { xlights->OpenShowDirectoriesDialog(); });
    {
        wxBoxSizer* lcbSizer = new wxBoxSizer(wxHORIZONTAL);
        lcbSizer->Add(ButtonOpenShowFolder, 0, wxALL|wxALIGN_CENTER_VERTICAL, FromDIP(8));
        lcbSizer->Add(LabelDirectoriesFooter, 0, wxALL|wxALIGN_CENTER_VERTICAL, FromDIP(8));
        lcbSizer->AddStretchSpacer(1);
        lcbSizer->Add(ButtonSavePreview, 0, wxALL|wxALIGN_CENTER_VERTICAL, FromDIP(8));
        lcbSizer->Add(CheckBox_3D, 0, wxALL|wxALIGN_CENTER_VERTICAL, FromDIP(8));
        lcbSizer->Add(CheckBoxOverlap, 0, wxALL|wxALIGN_CENTER_VERTICAL, FromDIP(8));
        lcbSizer->AddStretchSpacer(1);
        layoutControlsBar->SetSizer(lcbSizer);
        layoutControlsBar->SetMinSize(FromDIP(wxSize(-1, 68)));
    }
    PreviewGLPanel->GetSizer()->Add(layoutControlsBar, 0, wxEXPAND | wxALIGN_BOTTOM, 3);
    PreviewGLPanel->Layout();

    UpdateDirectoriesFooter();
}

static void SetTreeImages(wxTreeListCtrl* tree, const wxVector<wxBitmapBundle>& images) {
    // The bundles are what is drawn. SetItemImage() does nothing without an image list as well.
    tree->SetImages(images);
    tree->AssignImageList(wxBitmapBundle::CreateImageList(tree, images));
}

wxTreeListCtrl* LayoutPanel::CreateTreeListCtrl(long style, wxPanel* panel, long id, const wxString& windowName, const std::string& colOrderKey, const wxString& nameColTitle, TreeChanColumns& cols)
{
    wxTreeListCtrl* const
        tree = new wxTreeListCtrl(panel, id,
                                  wxDefaultPosition, wxDefaultSize,
                                  style, windowName);
    SetTreeImages(tree, m_imageList);
    tree->Bind(wxEVT_TREELIST_ITEM_EXPANDING, [this, tree](wxTreeListEvent& event) {
        AddSubModelRows(tree, event.GetItem());
        event.Skip();
    });

    tree->AppendColumn(nameColTitle,
                       wxCOL_WIDTH_AUTOSIZE,
                       wxALIGN_LEFT,
                       wxCOL_RESIZABLE | wxCOL_SORTABLE);

    // Because you cant programmatically reorder the columns we have to add them in the right order
    auto* config = GetXLightsConfig();
    auto colOrder = config->Read(colOrderKey, "");

    int sortcol = 0;
    bool sortasc = true;

    wxArrayString colNames;
    if (colOrder != "") {
        colNames = wxSplit(colOrder, ',');
        int cc = 1;
        for (int i = 0; i < (int)colNames.size(); i++) {
            if (colNames[i] != "") {
                if (colNames[i][0] == 'U') {
                    sortcol = cc++;
                    sortasc = true;
                }
                else if (colNames[i][0] == 'D') {
                    sortcol = cc++;
                    sortasc = false;
                }
                else if (colNames[i][0] == ' ') {
                    cc++;
                }
                colNames[i] = colNames[i].substr(1);
            }
        }

        // If cols are missing ... add them in
        if (std::find(begin(colNames), end(colNames), STARTCHANCOLNAME) == end(colNames)) colNames.push_back(STARTCHANCOLNAME);
        if (std::find(begin(colNames), end(colNames), ENDCHANCOLNAME) == end(colNames)) colNames.push_back(ENDCHANCOLNAME);
        if (std::find(begin(colNames), end(colNames), CONTCONNCOLNAME) == end(colNames)) colNames.push_back(CONTCONNCOLNAME);
    }
    else {
        colNames.push_back(STARTCHANCOLNAME);
        colNames.push_back(ENDCHANCOLNAME);
        colNames.push_back(CONTCONNCOLNAME);
    }

    int i = 1;
    for (const auto& c : colNames) {
        if (c == STARTCHANCOLNAME) {
            tree->AppendColumn(STARTCHANCOLNAME,
                tree->WidthFor(CHNUMWIDTH),
                wxALIGN_LEFT,
                wxCOL_RESIZABLE | wxCOL_SORTABLE | wxCOL_REORDERABLE);
            cols.startChan = i++;
        }
        else if (c == ENDCHANCOLNAME) {
            tree->AppendColumn(ENDCHANCOLNAME,
                tree->WidthFor(CHNUMWIDTH),
                wxALIGN_LEFT,
                wxCOL_RESIZABLE | wxCOL_SORTABLE | wxCOL_REORDERABLE);
            cols.endChan = i++;
        }
        else if (c == CONTCONNCOLNAME) {
            tree->AppendColumn(CONTCONNCOLNAME,
                wxCOL_WIDTH_AUTOSIZE,
                wxALIGN_LEFT,
                wxCOL_RESIZABLE | wxCOL_SORTABLE | wxCOL_REORDERABLE);
            cols.contConn = i++;
        }
    }

    tree->SetSortColumn(sortcol, sortasc);
    tree->GetDataView()->Bind(wxEVT_DATAVIEW_COLUMN_REORDERED, [this, tree, colOrderKey](wxDataViewEvent&) {
        SaveTreeListColumns(tree, colOrderKey);
        // On Windows the columns only move after this event.
        CallAfter([this, tree] { MeasureTreeColumns(tree); });
    });
    // At startup the show is loaded before the list has its real width.
    tree->Bind(wxEVT_SIZE, [this, tree](wxSizeEvent& event) {
        event.Skip();
        FitTreeColumns(tree);
    });
#ifdef wxHAS_GENERIC_DATAVIEWCTRL
    // Only the generic control (Windows) scales its column widths itself.
    tree->Bind(wxEVT_DPI_CHANGED, [this, tree](wxDPIChangedEvent& event) {
        event.Skip();
        TreeColumnWidths& widths = TreeWidths(tree);
        for (int col = 0; col < 4; col++) {
            widths.wanted[col] = event.ScaleX(widths.wanted[col]);
            widths.given[col] = event.ScaleX(widths.given[col]);
        }
        FitTreeColumns(tree);
    });
#endif

    return tree;
}

void LayoutPanel::Reset()
{
    // A show-folder load triggered mid-placement leaves _newModel as a raw
    // pointer that AllModels::clear() may or may not have freed (depending
    // on whether placement reached FinalizeModel's AddModel call). Treat
    // the panel as starting fresh: null the pointer without delete so we
    // don't double-free a model already owned by the cleared manager.
    _newModel = nullptr;
    selectedBaseObject = nullptr;
    highlightedBaseObject = nullptr;
    last_highlight = nullptr;
    last_selection = nullptr;
    // A show opened by a script or the automation API gets no start card.
    _startCardAllowed = !xlights->IsNonInteractiveSave();
    _startCardDismissed = false;
    SetCurrentLayoutGroup(xlights->GetStoredLayoutGroup());
    ChoiceLayoutGroups->Clear();
    ChoiceLayoutGroups->Append("Default");
    ChoiceLayoutGroups->Append("All Models");
    ChoiceLayoutGroups->Append("Unassigned");
    ChoiceLayoutGroups->SetToolTip("Select a preview or model group to display in the Layout Preview window. Choose 'Default' for models assigned to the default preview, 'All Models' to show all models, or a specific group to filter displayed models.");
    for (const auto& [name, grp] : xlights->LayoutGroups) {
        ChoiceLayoutGroups->Append(name);
    }
    ChoiceLayoutGroups->Append("<Create New Preview>");
    ChoiceLayoutGroups->SetSelection(0);
    for( int i = 0; i < (int)ChoiceLayoutGroups->GetCount(); i++ )
    {
        if( ChoiceLayoutGroups->GetString(i) == currentLayoutGroup )
        {
            ChoiceLayoutGroups->SetSelection(i);
            break;
        }
    }
    UpdateAddObjectButton();
}

void LayoutPanel::SetDirtyHiLight(bool dirty, std::source_location loc) {
    if (dirty) {
        xlights->UnsavedRgbEffectsChanges = { true, loc };
    }
//    if (dirty)
//    {
//        xlights->RebuildControllerConfig(xlights->GetOutputManager(), &xlights->AllModels);
//    }
    xlights->UpdateLayoutSave();
}

std::string LayoutPanel::GetCurrentPreview() const
{
    return ChoiceLayoutGroups->GetStringSelection().ToStdString();
}

NewModelBitmapButton* LayoutPanel::AddModelButton(const std::string &type, const char *data[]) {

    wxImage image(data);
    NewModelBitmapButton *button = new NewModelBitmapButton(PreviewGLPanel, image, xlights->ToolIconSize(), type);
    ToolSizer->Add(button, 1, wxALL, 0);
    buttons.push_back(button);
    Connect(button->GetId(), wxEVT_BUTTON, (wxObjectEventFunction)&LayoutPanel::OnNewModelTypeButtonClicked);
    return button;
}

void LayoutPanel::UpdateModelButtonSizes() {
    for (auto *btn : buttons) {
        btn->UpdateIconSize(xlights->ToolIconSize());
    }
    ToolSizer->Layout();
    TopBarSizer->Layout();
    PreviewGLSizer->Layout();
}

int LayoutPanel::GetColumnIndex(const std::string& name) const
{
    for (size_t i = 0; i < TreeListViewModels->GetColumnCount(); i++) {
        auto col = TreeListViewModels->GetDataView()->GetColumn(i);
        if (col->GetTitle() == name) return i;
    }
    wxASSERT(false);
    return -1;
}

void LayoutPanel::SaveModelsListColumns()
{
    SaveTreeListColumns(TreeListViewModels, "LayoutModelListCols");
    SaveTreeListColumns(TreeListViewGroups, "LayoutGroupListCols");
}

void LayoutPanel::SaveTreeListColumns(wxTreeListCtrl* tree, const std::string& configKey)
{
    if (tree == nullptr) return;
    wxString colOrder;
    for (size_t i = 0; i < tree->GetColumnCount(); i++) {
        for (int j = 0; j < (int)tree->GetColumnCount(); j++) {
            auto col = tree->GetDataView()->GetColumn(j);
            auto p = tree->GetDataView()->GetColumnPosition(col);
            if (p == (int)i && j != 0) { // column 0 is the fixed name column
                if (col->IsSortKey()) {
                    if (col->IsSortOrderAscending()) {
                        colOrder += "U";
                    }
                    else {
                        colOrder += "D";
                    }
                }
                else {
                    colOrder += " ";
                }
                colOrder += col->GetTitle() + ",";
            }
        }
    }

    auto* config = GetXLightsConfig();
    config->Write(configKey, colOrder);
}

void LayoutPanel::SaveLayoutPerspective()
{
    if (layout_mgr == nullptr) {
        return;
    }
    // If panels were hidden by HideFloatingPanes() (tab-switch stash), restore
    // their info so we can inspect and dock them below.  Pass false to skip
    // the UI update — the frame may be tearing down and rendering could fail.
    if (!_savedFloatingPerspective.empty()) {
        layout_mgr->LoadPerspective(ToDisplayScale(_savedFloatingPerspective, this), false);
        _savedFloatingPerspective.clear();
    }
    // Dock any floating panels before saving so the perspective always
    // starts with panels docked on the next launch.  GetAllPanes() returns
    // a reference to the internal m_panes array; mutations here are read
    // directly by SavePerspective() without needing Update() (which would
    // try to render to a partially-destroyed window).
    wxAuiPaneInfoArray& panes = layout_mgr->GetAllPanes();
    for (size_t i = 0; i < panes.GetCount(); i++) {
        if (panes[i].IsFloating()) {
            if (panes[i].name == "ModelList") {
                panes[i].Top().Dock();
            } else {
                panes[i].Center().Dock();
            }
        }
    }
    auto* config = GetXLightsConfig();
    auto perspective = WithDisplayScale(layout_mgr->SavePerspective(), this);
    config->Write("LayoutAUIPerspective2", perspective);
}

void LayoutPanel::UpdateDirectoriesFooter()
{
    if (LabelDirectoriesFooter == nullptr) return;

    auto get_last_folder = [](const wxString& path) -> wxString {
        if (path.IsEmpty()) return "";
        wxFileName fn;
        fn.AssignDir(path);
        const wxArrayString& dirs = fn.GetDirs();
        if (dirs.GetCount() > 0) {
            return dirs[dirs.GetCount() - 1];
        }
        return "";
    };

    wxString show_dir = get_last_folder(xlights->CurrentDir);
    wxString base_dir = get_last_folder(xlights->_outputManager.GetBaseShowDir());

    wxString label;
    if (xlights->IsShowBaseShowFolder()) {
        if (!base_dir.IsEmpty()) {
            label += wxString::Format("Base: %s\n", base_dir);
        } else {
            label += "Base: (None)\n";
        }
    }
    label += wxString::Format("Show: %s", show_dir);

    bool permanent = (xlights->_permanentShowFolder.empty() || xlights->_permanentShowFolder == xlights->CurrentDir.ToStdString());
    if (permanent) {
        LabelDirectoriesFooter->SetForegroundColour(wxNullColour);
        wxFont font = LabelDirectoriesFooter->GetFont();
        font.SetWeight(wxFONTWEIGHT_NORMAL);
        LabelDirectoriesFooter->SetFont(font);
    } else {
        LabelDirectoriesFooter->SetForegroundColour(IsDarkMode() ? wxColor(255, 200, 0) : OrangeOrDarkOrange());
        wxFont font = LabelDirectoriesFooter->GetFont();
        font.SetWeight(wxFONTWEIGHT_BOLD);
        LabelDirectoriesFooter->SetFont(font);
    }

    LabelDirectoriesFooter->SetLabel(label);
    LabelDirectoriesFooter->GetParent()->Layout();
}

LayoutPanel::~LayoutPanel()
{
    if (layout_mgr != nullptr) {
        layout_mgr->UnInit();
        delete layout_mgr;
        layout_mgr = nullptr;
    }

    SaveModelsListColumns();
    if (background != nullptr) {
        delete background;
    }
    TreeListViewModels->SetItemComparator(nullptr);
    TreeListViewModels->DeleteAllItems();
    TreeListMiewInternalModel->DecRef();
    TreeListViewGroups->SetItemComparator(nullptr);
    TreeListViewGroups->DeleteAllItems();
    TreeListGroupsInternalModel->DecRef();

	//(*Destroy(LayoutPanel)
	//*)
}

void LayoutPanel::OnPropertyGridChange(wxPropertyGridEvent& event) {
    if (xlights->IsLayoutLocked()) {
        return;
    }
    wxString name = event.GetPropertyName();
    updatingProperty = true;
    if (name == "BkgBrightness") {
        if (currentLayoutGroup == "Default" || currentLayoutGroup == "All Models" || currentLayoutGroup == "Unassigned") {
            xlights->SetPreviewBackgroundBrightness(event.GetValue().GetLong(), previewBackgroundAlpha);
        }
        else if (pGrp != nullptr) {
            pGrp->SetBackgroundBrightness(event.GetValue().GetLong(), previewBackgroundAlpha);
            modelPreview->SetBackgroundBrightness(event.GetValue().GetLong(), previewBackgroundAlpha);
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_VISUAL_CHANGE, "LayoutPanel::OnPropertyGridChange::Brightness");
        }
    }
    else if (name == "BkgTransparency") {
        if (currentLayoutGroup == "Default" || currentLayoutGroup == "All Models" || currentLayoutGroup == "Unassigned") {
            xlights->SetPreviewBackgroundBrightness(previewBackgroundBrightness, 100 - event.GetValue().GetLong());
        }
        else if (pGrp != nullptr) {
            pGrp->SetBackgroundBrightness(previewBackgroundBrightness, 100 - event.GetValue().GetLong());
            modelPreview->SetBackgroundBrightness(previewBackgroundBrightness, 100 - event.GetValue().GetLong());
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_VISUAL_CHANGE, "LayoutPanel::OnPropertyGridChange::BkgTransparency");
        }
    }
    else if (name == "BkgSizeWidth") {
        const bool resized = xlights->SetPreviewSize(event.GetValue().GetLong(), modelPreview->GetVirtualCanvasHeight());
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_VISUAL_CHANGE | (resized ? OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER : 0), "LayoutPanel::OnPropertyGridChange::BkgSizeWidth");
    }
    else if (name == "BkgSizeHeight") {
        const bool resized = xlights->SetPreviewSize(modelPreview->GetVirtualCanvasWidth(), event.GetValue().GetLong());
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_VISUAL_CHANGE | (resized ? OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER : 0), "LayoutPanel::OnPropertyGridChange::BkgSizeHeight");
    }
    else if (name == "BoundingBox") {
        modelPreview->SetDisplay2DBoundingBox(event.GetValue().GetBool());
        xlights->SetDisplay2DBoundingBox(event.GetValue().GetBool());
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_VISUAL_CHANGE, "LayoutPanel::OnPropertyGridChange::BoundingBox");
    }
    else if (name == "2DGrid") {
        modelPreview->SetDisplay2DGrid(event.GetValue().GetBool(), xlights->GetDisplay2DGridSpacing());
        xlights->SetDisplay2DGrid(event.GetValue().GetBool());
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_VISUAL_CHANGE, "LayoutPanel::OnPropertyGridChange::2DGrid");
    }
    else if (name == "2DGridSpacing") {
        modelPreview->SetDisplay2DGrid(xlights->GetDisplay2DGrid(), event.GetValue().GetLong());
        xlights->SetDisplay2DGridSpacing(event.GetValue().GetLong());
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_VISUAL_CHANGE, "LayoutPanel::OnPropertyGridChange::2DGridSpacing");
    } else if (name == "2DXZeroIsCenter") {
        modelPreview->SetDisplay2DCenter0(event.GetValue().GetBool());
        xlights->SetDisplay2DCenter0(event.GetValue().GetBool());
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_VISUAL_CHANGE, "LayoutPanel::OnPropertyGridChange::2DXZeroIsCenter");
    } else if (name == "BkgImage") {
        if (currentLayoutGroup == "Default" || currentLayoutGroup == "All Models" || currentLayoutGroup == "Unassigned") {
            xlights->SetPreviewBackgroundImage(event.GetValue().GetString());
        }
        else if (pGrp != nullptr) {
            pGrp->SetBackgroundImage(event.GetValue().GetString());
            modelPreview->SetbackgroundImage(event.GetValue().GetString());
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_VISUAL_CHANGE, "LayoutPanel::OnPropertyGridChange::BkgImage");
        }
    }
    else if (name == "BkgFill") {
        if (currentLayoutGroup == "Default" || currentLayoutGroup == "All Models" || currentLayoutGroup == "Unassigned") {
            xlights->SetPreviewBackgroundScaled(event.GetValue().GetBool());
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_VISUAL_CHANGE, "LayoutPanel::OnPropertyGridChange::BkgFill");
        } else if (pGrp != nullptr) {
            pGrp->SetBackgroundScaled(wxAtoi(event.GetValue().GetString()) > 0);
            modelPreview->SetScaleBackgroundImage(wxAtoi(event.GetValue().GetString()) > 0);
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_VISUAL_CHANGE, "LayoutPanel::OnPropertyGridChange::BkgFill");
        }
    }
    else {
        if (editing_models) {
            xlights->AbortRender();
            // Guard against a dangling selectedBaseObject. A modal dialog that
            // was cancelled mid-edit (ModelStateDialog / SubModelsDialog with an
            // active node-selection in progress, escape pressed before the
            // selection is released) can free the model the cache pointed at
            // without notifying us. The plain != nullptr check below would then
            // pass and the dynamic_cast / SaveDisplayDimensions call that
            // follows would crash on freed memory.
            if (selectedBaseObject != nullptr && !IsSelectedBaseObjectValid()) {
                spdlog::warn("LayoutPanel::OnPropertyGridChange: selectedBaseObject was stale; clearing cached selection.");
                selectedBaseObject = nullptr;
                highlightedBaseObject = nullptr;
                _propertyAdapter.reset();
                updatingProperty = false;
                return;
            }
            if (selectedBaseObject != nullptr) {
                Model* selectedModel = dynamic_cast<Model*>(selectedBaseObject);
                //model property
                if ("ModelName" == name) {
                    std::string safename = Model::SafeModelName(event.GetValue().GetString().ToStdString());
                    if (safename.empty()) {
                        SetNamePropertyInvalid(propertyEditor->GetPropertyByName("ModelName"), true);
                        updatingProperty = false;
                        return;
                    }

                    if (safename != event.GetValue().GetString().ToStdString())
                    {
                        // need to update the property grid with the modified name
                        wxPGProperty* prop = propertyEditor->GetPropertyByName("ModelName");
                        if (prop != nullptr) {
                            prop->SetValue(safename);
                        }
                    }
                    std::string oldname = selectedModel->name;
                    bool nameChanged = (oldname != safename);
                    if (nameChanged) {
                        RenameModelInTree(selectedModel, safename);
                        selectedBaseObject = nullptr;
                        xlights->RenameModel(oldname, safename);
                        if (oldname == lastModelName) {
                            lastModelName = safename;
                        }
                    }
                    uint32_t extraWork = (nameChanged && !ModelMatchesFilter(selectedModel))
                                        ? OutputModelManager::WORK_RELOAD_ALLMODELS : 0;
                    xlights->GetOutputModelManager()->AddASAPWork(extraWork |
                                                                  OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                                  OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                                                                  OutputModelManager::WORK_CALCULATE_START_CHANNELS, "LayoutPanel::OnPropertyGridChange::ModelName", nullptr, nullptr, safename);
                }
                else {
                    if (selectedModel != nullptr) {
                        selectedModel->SaveDisplayDimensions();
                        if (!_propertyAdapter) {
                            // DoUndo selects the model (which sets
                            // selectedBaseObject synchronously) then calls us
                            // immediately, before the deferred SetupPropGrid
                            // rebuild has recreated the adapter. Build it on
                            // demand so the undo value is still applied rather
                            // than dereferencing a null adapter and crashing.
                            _propertyAdapter = ModelPropertyManager::CreateAdapter(*selectedModel);
                        }
                        int i = _propertyAdapter ? _propertyAdapter->OnPropertyGridChange(propertyEditor, event) : 0;
                        if ((i & GRIDCHANGE_SUPPRESS_HOLDSIZE) == 0 &&
                            (dynamic_cast<ModelWithScreenLocation<BoxedScreenLocation>*>(selectedModel) != nullptr ||
                                dynamic_cast<ModelWithScreenLocation<ThreePointScreenLocation>*>(selectedModel) != nullptr)) {
                            // only restore if not suppressed and if it is a boxed screen location
                            xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_RELOAD_MODEL_FROM_XML, "Model::OnPropertyGridChange", selectedModel);
                            selectedModel->RestoreDisplayDimensions();
                        }
                        wxASSERT(i == 0 || i == GRIDCHANGE_SUPPRESS_HOLDSIZE);
                    }
                }
            }
        }
        else {
            objects_panel->OnPropertyGridChange(propertyEditor, event);
        }
    }
    updatingProperty = false;
}

void LayoutPanel::SetDisplay2DBoundingBox(bool bb)
{
    modelPreview->SetDisplay2DBoundingBox(bb);
}

void LayoutPanel::SetDisplay2DGridSpacing(bool bb, long spacing)
{
    modelPreview->SetDisplay2DGrid(bb, spacing);
}

void LayoutPanel::SetDisplay2DCenter0(bool bb) {
    modelPreview->SetDisplay2DCenter0(bb);
}

void LayoutPanel::SetNamePropertyInvalid(wxPGProperty* prop, bool invalid) {
    if (prop == nullptr) {
        return;
    }
    if (invalid) {
        propertyEditor->SetPropertyBackgroundColour(prop, *wxRED, wxPGPropertyValuesFlags::DontRecurse);
        propertyEditor->SetPropertyTextColour(prop, *wxWHITE, wxPGPropertyValuesFlags::DontRecurse);
        std::string propName = prop->GetName().ToStdString();
        CallAfter([this, propName]() {
            wxPGProperty* p = propertyEditor->GetPropertyByName(propName);
            if (p == nullptr) {
                return;
            }
            p->SetValue(wxVariant(wxString()));
            wxTextCtrl* editor = propertyEditor->GetEditorTextCtrl();
            if (editor != nullptr && propertyEditor->GetSelectedProperty() == p) {
                editor->ChangeValue(wxEmptyString);
            }
            propertyEditor->RefreshProperty(p);
        });
    } else {
        propertyEditor->SetPropertyColoursToDefault(prop);
    }
    wxTextCtrl* tc = propertyEditor->GetEditorTextCtrl();
    if (tc != nullptr && propertyEditor->GetSelectedProperty() == prop) {
        tc->SetBackgroundColour(invalid ? *wxRED : wxSystemSettings::GetColour(wxSYS_COLOUR_LISTBOX));
        tc->SetForegroundColour(invalid ? *wxWHITE : wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOWTEXT));
        tc->Refresh();
    }
    propertyEditor->RefreshProperty(prop);
}

void LayoutPanel::OnPropertyGridChanging(wxPropertyGridEvent& event) {
    if (xlights->IsLayoutLocked()) {
        event.Veto();
        return;
    }
    if (IsSelectedBaseObjectValid() && !CollabReadOnlyReason(selectedBaseObject).empty()) {
        event.Veto();
        return;
    }
    std::string name = event.GetPropertyName().ToStdString();
    xlights->AddTraceMessage("LayoutPanel::OnPropertyGridChanging  Property: " + name);
    // event.GetProperty() can be null when wxPropertyGrid fires CHANGING
    // during a grid rebuild (the prior selected property has already been
    // detached). GetPropertyName above survives that case because it falls
    // back to a cached name string, but the dereferences below would
    // segfault. Top of bucket for "BkgSizeWidth" changes during layout-
    // group switch: 5 reports / 2 reporters as of 2026.07.
    wxPGProperty* prop = event.GetProperty();
    if (prop == nullptr) {
        spdlog::warn("LayoutPanel::OnPropertyGridChanging: event has no property (rebuild in flight?); ignoring '{}'.", name);
        return;
    }
    // Same dangling-pointer guard as OnPropertyGridChange - see IsSelectedBaseObjectValid.
    if (selectedBaseObject != nullptr && !IsSelectedBaseObjectValid()) {
        spdlog::warn("LayoutPanel::OnPropertyGridChanging: selectedBaseObject was stale; clearing cached selection.");
        selectedBaseObject = nullptr;
        highlightedBaseObject = nullptr;
        _propertyAdapter.reset();
        return;
    }
    if (selectedBaseObject != nullptr) {
        if( editing_models ) {
            xlights->AbortRender();
            Model* selectedModel = dynamic_cast<Model*>(selectedBaseObject);
            if (selectedModel == nullptr) {
                spdlog::warn("LayoutPanel::OnPropertyGridChanging: selectedBaseObject is not a Model; ignoring property change.");
                return;
            }
            if ("ModelName" == name) {
                std::string safename = Model::SafeModelName(event.GetValue().GetString().ToStdString());
                if (safename.empty()) {
                    SetNamePropertyInvalid(prop, true);
                    event.Veto();
                    return;
                }
                SetNamePropertyInvalid(prop, false);
                // refuse clashing names or names with unsafe characters
                if (xlights->AllModels[safename] != nullptr || safename != event.GetValue().GetString().ToStdString()) {
                    event.Veto();
                } else {
                    CreateUndoPoint("ModelName", selectedModel->name, safename);
                }
                // todo do I need to do anything special here
            //} else if ("SubModels" == name) {
                // ignore the submodel changes for now.
            //    int a = 0;
            } else {
                CreateUndoPoint("ModelProperty", selectedModel->name, name, prop->GetValue().GetString().ToStdString());
                if (_propertyAdapter) {
                    _propertyAdapter->OnPropertyGridChanging(propertyEditor, event);
                }
            }
        } else {
            ViewObject* selectedObject = dynamic_cast<ViewObject*>(selectedBaseObject);
            if ("ObjectName" == name) {
                std::string safename = Model::SafeModelName(event.GetValue().GetString().ToStdString());
                if (safename.empty()) {
                    SetNamePropertyInvalid(prop, true);
                    event.Veto();
                    return;
                }
                SetNamePropertyInvalid(prop, false);
                // refuse clashing names or names with unsafe characters
                if (xlights->AllObjects[safename] != nullptr || safename != event.GetValue().GetString().ToStdString()) {
                    event.Veto();
                } else {
                    CreateUndoPoint("ObjectName", selectedObject->name, safename);
                }
            } else {
                CreateUndoPoint("ObjectProperty", selectedObject->name, name, prop->GetValue().GetString().ToStdString());
                //objects_panel->GetSelectedObject()->OnPropertyGridChanging(propertyEditor, event);
            }
        }
    } else {
        CreateUndoPoint("Background", "", name, prop->GetValue().GetString().ToStdString());
    }
}

void LayoutPanel::OnPropertyGridSelection(wxPropertyGridEvent& event) {
    if (selectedBaseObject != nullptr) {
        if( editing_models ) {
            Model* selectedModel = dynamic_cast<Model*>(selectedBaseObject);
            if( selectedModel != nullptr && _propertyAdapter && selectedModel->GetDisplayAs() == DisplayAsType::PolyLine ) {
                int segment = _propertyAdapter->OnPropertyGridSelection(propertyEditor, event);
                selectedModel->GetBaseObjectScreenLocation().SelectSegment(segment);
                xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPropertyGridSelection");
            }
        }
    }
}

void LayoutPanel::OnPropertyGridItemCollapsed(wxPropertyGridEvent& event) {
    if (selectedBaseObject != nullptr) {
        if( editing_models ) {
            Model* selectedModel = dynamic_cast<Model*>(selectedBaseObject);
            if( selectedModel != nullptr && _propertyAdapter && selectedModel->GetDisplayAs() == DisplayAsType::PolyLine ) {
                _propertyAdapter->OnPropertyGridItemCollapsed(propertyEditor, event);
            }
        }
    }
}

void LayoutPanel::OnPropertyGridItemExpanded(wxPropertyGridEvent& event) {
    if (selectedBaseObject != nullptr) {
        if( editing_models ) {
            Model* selectedModel = dynamic_cast<Model*>(selectedBaseObject);
            if( selectedModel != nullptr && _propertyAdapter && selectedModel->GetDisplayAs() == DisplayAsType::PolyLine ) {
                _propertyAdapter->OnPropertyGridItemExpanded(propertyEditor, event);
            }
        }
    }
}

void LayoutPanel::OnPropertyGridRightClick(wxPropertyGridEvent& event)
{
    if (selectedBaseObject != nullptr) {
        wxMenu mnu;
        if (_propertyAdapter) {
            _propertyAdapter->HandlePropertyGridRightClick(event, mnu);
        }
        if (mnu.GetMenuItemCount() != 0) {
            mnu.Connect(wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::OnPropertyGridContextMenu, nullptr, this);
            PopupMenu(&mnu);
        }
    }
}

void LayoutPanel::OnPropertyGridContextMenu(wxCommandEvent& event)
{
    if (xlights->RefuseIfLayoutLocked(this)) {
        return;
    }
    if (selectedBaseObject != nullptr) {
        if (_propertyAdapter) {
            _propertyAdapter->HandlePropertyGridContextMenu(event);
        }
    }
}

void LayoutPanel::RefreshLayout()
{
    std::string selectedBaseObjectName = "";
    if (selectedBaseObject != nullptr) selectedBaseObjectName = selectedBaseObject->name;
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::RefreshLayout", nullptr, nullptr, selectedBaseObjectName);
    ShowPropGrid(true);
}

void LayoutPanel::RenderLayout()
{
    if (modelPreview == nullptr || !modelPreview->StartDrawing(mPointSize)) return;

    modelPreview->Render();
    if (m_creating_bound_rect)
    {
        if (!is_3d) {
            modelPreview->AddBoundingBoxToAccumulator(m_bound_start_x, m_bound_start_y, m_bound_end_x, m_bound_end_y);
        } else {
            modelPreview->AddScreenSpaceBoundingBoxToAccumulator(m_bound_start_x, m_bound_start_y, m_bound_end_x, m_bound_end_y);
        }
    }
    modelPreview->EndDrawing();
}

void LayoutPanel::UpdatePreview()
{
    spdlog::debug("        UpdatePreview.");
    SetDirtyHiLight(xlights->UnsavedRgbEffectsChanges);
    RenderLayout();
}

void LayoutPanel::updatePropertyGrid()
{
    if (selectedBaseObject == nullptr || propertyEditor == nullptr || ModelsSelectedCount() > 1) return;

    if (_propertyAdapter) {
        _propertyAdapter->UpdateProperties(propertyEditor, xlights->GetOutputManager());
    } else if (_viewObjectAdapter) {
        _viewObjectAdapter->UpdateProperties(propertyEditor, xlights->GetOutputManager());
    }
}

void LayoutPanel::ClearSelectedModelGroup()
{
    if (model_grp_panel != nullptr) model_grp_panel->UpdatePanel("");
}

void LayoutPanel::resetPropertyGrid() {
    spdlog::debug("        resetPropertyGrid.");

    // On the Controllers page the equivalent refresh is the controller pane -
    // this is what keeps the placement fields live while a box is dragged.
    if (CurrentObjectsPage() == ObjectsPage::Controllers) {
        if (controllers_panel != nullptr) {
            controllers_panel->UpdateControllerProperties();
        }
        return;
    }

    // as HandleSelectionChanged does with several selected
    const bool several = editing_models && selectedTreeModels.size() + selectedTreeGroups.size() + selectedTreeSubModels.size() > 1;
    if (selectedBaseObject == nullptr || several) {
        showBackgroundProperties();
        return;
    }

    if (selectedBaseObject != nullptr && selectedBaseObject->GetDisplayAs() == DisplayAsType::ModelGroup)
    {
        ShowPropGrid(false);
    }
    else
    {
        ShowPropGrid(true);
        wxWindow* focus = wxWindow::FindFocus();
        const bool hadFocus = focus != nullptr && (focus == propertyEditor || propertyEditor->IsDescendant(focus));
        propertyEditor->Freeze();
        auto save = propertyEditor->SaveEditableState();
        //auto scroll = propertyEditor->GetScrollPos(wxVERTICAL);
        //auto top = propertyEditor->GetItemAtY(0);
        wxString selProp = "";
        if (propertyEditor->GetSelection() != nullptr)
        {
            selProp = propertyEditor->GetSelection()->GetName();
        }
        clearPropGrid();
        if (selectedBaseObject != nullptr) {
            SetupPropGrid(selectedBaseObject);
            propertyEditor->RestoreEditableState(save);
            if (selProp != "")
            {
                auto p = propertyEditor->GetPropertyByName(selProp);
                if (p != nullptr) propertyEditor->EnsureVisible(p);
            }
            else
            {
                //propertyEditor->SetScrollPos(wxVERTICAL, scroll - 1, true);
                //wxScrollWinEvent e(wxEVT_SCROLLWIN_THUMBRELEASE);
                //e.SetOrientation(wxVERTICAL);
                //e.SetPosition(scroll);
                //propertyEditor->HandleOnScroll(e);
            }
        }
        propertyEditor->Thaw();
        if (hadFocus) {
            wxPGProperty* selected = propertyEditor->GetSelection();
            if (selected != nullptr) {
                propertyEditor->SelectProperty(selected, true);
            } else {
                propertyEditor->SetFocus();
            }
        }
    }
}

void LayoutPanel::clearPropGrid() {
    // remember last selected item
    if (propertyEditor->GetSelection() != nullptr) {
        _lastSelProp = propertyEditor->GetSelection()->GetName();
    }
    propertyEditor->UnfocusEditor();
    propertyEditor->ClearSelection();

    wxPGProperty *p = propertyEditor->GetPropertyByName("ModelAppearance");
    if (p != nullptr) {
        appearanceVisible = propertyEditor->IsPropertyExpanded(p);
    }
    p = propertyEditor->GetPropertyByName("ModelSize");
    if (p != nullptr) {
        sizeVisible = propertyEditor->IsPropertyExpanded(p);
    }
    p = propertyEditor->GetPropertyByName("Dimensions");
    if (p != nullptr) {
        dimensionsVisible = propertyEditor->IsPropertyExpanded(p);
    }
    p = propertyEditor->GetPropertyByName("ModelStringProperties");
    if (p != nullptr) {
        stringPropsVisible = propertyEditor->IsPropertyExpanded(p);
    }
    p = propertyEditor->GetPropertyByName("ModelControllerConnectionProperties");
    if (p != nullptr) {
        controllerConnectionVisible = propertyEditor->IsPropertyExpanded(p);
    }
    p = propertyEditor->GetPropertyByName("Layers");
    if (p != nullptr) {
        layersVisible = propertyEditor->IsPropertyExpanded(p);
    }
    propertyEditor->Clear();
}

void LayoutPanel::refreshObjectList() {
    spdlog::debug("        refreshObjectList.");
    objects_panel->refreshObjectList();
}

std::string LayoutPanel::TreeModelName(const Model* model, bool fullname)
{
    std::string name = fullname ? model->GetFullName() : model->name;
    if (model->IsActive())
    {
        return name;
    }
    else
    {
        return "<" + name + ">";
    }
}

// By the order they were added in: on macOS the index of a column changes when
// it is moved.
static wxDataViewColumn* GetTreeColumn(wxTreeListCtrl* tree, int col) {
    wxDataViewCtrl* view = tree->GetDataView();
    unsigned int i = 0;
    while (i + 1 < view->GetColumnCount() && view->GetColumn(i)->GetModelColumn() != (unsigned int)col) {
        i++;
    }
    return view->GetColumn(i);
}

void LayoutPanel::FreezeTreeListView(wxTreeListCtrl* tree, wxDataViewModel* internalModel, TreeSortState& sortState) {
    tree->Freeze();

    //turn off the column width auto-resize.  Makes it REALLY slow to populate the tree
    for (int col : { 0, (tree == TreeListViewGroups ? groupsTreeCols : modelsTreeCols).contConn }) {
        wxDataViewColumn* column = GetTreeColumn(tree, col);
        column->SetWidth(column->GetWidth());
    }
    sortState.sorted = tree->GetSortColumn(&sortState.col, &sortState.ascending);

    //turn off the sorting as that is ALSO really slow
    tree->SetItemComparator(nullptr);
    if (sortState.sorted) {
        //UnsetAsSortKey may be unimplemented on all  platforms so we'll set a
        //sort column to 0 which is faster due to straight string compare
        tree->SetSortColumn(0, true);
        //then turn it off again so platforms that DO support this can benefit
        tree->GetDataView()->GetSortingColumn()->UnsetAsSortKey();
    }
#ifdef __WXOSX__
    // dis-associate the model so the adds/removes will be a ton faster
    tree->GetDataView()->AssociateModel(nullptr);
#endif
}

#ifdef __WXOSX__
static constexpr int kTreeColumnGap = 17; // NSTableView's spacing, not part of the column width
#else
static constexpr int kTreeColumnGap = 0;
#endif
static constexpr int kTreeNameMinWidth = 150; // DIP

// Not the client size of the inner control, which changes with its scrollbar.
static int GetTreeRoom(wxTreeListCtrl* tree) {
    return tree->GetClientSize().GetWidth() - tree->GetDataView()->GetWindowBorderSize().GetWidth() -
           wxSystemSettings::GetMetric(wxSYS_VSCROLL_X, tree);
}

void LayoutPanel::MeasureTreeColumns(wxTreeListCtrl* tree) {
    const TreeChanColumns& cols = tree == TreeListViewGroups ? groupsTreeCols : modelsTreeCols;
    TreeColumnWidths& widths = TreeWidths(tree);

    int last = 0;
    int lastPosition = -1;
    for (int col = 0; col < 4; col++) {
        const wxDataViewColumn* column = GetTreeColumn(tree, col);
        const int position = tree->GetDataView()->GetColumnPosition(column);
        if (!column->IsHidden() && position > lastPosition) {
            lastPosition = position;
            last = col;
        }
    }

    for (int col = 0; col < 4; col++) {
        wxDataViewColumn* column = GetTreeColumn(tree, col);
        const bool channel = col == cols.startChan || col == cols.endChan;
        if (channel && widths.given[col] != 0 && column->GetWidth() != widths.given[col] && col != last && col != widths.last) {
            continue; // set by the user
        }
        int width = 0;
#ifndef __WXGTK__ // where it does nothing
        column->SetWidth(wxCOL_WIDTH_AUTOSIZE);
        width = column->GetWidth();
#endif
        if (width < 20) {
            width = col == 0 ? tree->FromDIP(300) : tree->WidthFor(channel ? CHNUMWIDTH : CONTCONNCOLNAME) + tree->FromDIP(10);
        }
#ifdef __WXOSX__
        if (col == 0) {
            // The automatic width leaves out the gap beside the icon and the sort
            // arrow, which shortens the longest name, or the heading of an empty list.
            width += tree->FromDIP(24);
        }
#endif
        column->SetWidth(width); // a hidden column would stay automatic, which is slow to fill
        widths.wanted[col] = width;
        widths.given[col] = 0;
    }
    widths.last = last;
    FitTreeColumns(tree);
}

void LayoutPanel::FitTreeColumns(wxTreeListCtrl* tree) {
    const int conn = (tree == TreeListViewGroups ? groupsTreeCols : modelsTreeCols).contConn;
    TreeColumnWidths& widths = TreeWidths(tree);
    if (widths.wanted[0] == 0) {
        return;
    }

    // The channel columns stay in sight beside the names, at least in a list of the
    // default width (less borders and scrollbar). The controller connection may be out
    // of sight if it is last.
    int sharing = 0;
    for (int col = 1; col < 4; col++) {
        if (!GetTreeColumn(tree, col)->IsHidden() && !(col == conn && col == widths.last)) {
            sharing++;
        }
    }
    int room = std::max(GetTreeRoom(tree), tree->FromDIP(kDefaultLeftPanelWidth - 40));
    const int limit = (room - tree->FromDIP(kTreeNameMinWidth) - (sharing + 1) * kTreeColumnGap) / std::max(1, sharing);

    room = GetTreeRoom(tree) - kTreeColumnGap;
    for (int col = 1; col < 4; col++) {
        wxDataViewColumn* column = GetTreeColumn(tree, col);
        if (column->IsHidden()) {
            continue;
        }
        int width = column->GetWidth(); // 0 on GTK until it is first shown
        if (col == widths.last || widths.given[col] == 0 || width == 0 || width == widths.given[col]) {
            width = col == conn && col == widths.last ? widths.wanted[col] : std::min(widths.wanted[col], limit);
            if (width != widths.given[col]) {
                widths.given[col] = width;
                column->SetWidth(width);
            }
        }
        room -= width + kTreeColumnGap;
    }
    if (widths.last == conn) {
        // Names of up to 200 go before the controller connection.
        room = std::max(room, std::min(room + widths.given[conn] + kTreeColumnGap, tree->FromDIP(200)));
    }
    const int minWidth = std::min(widths.wanted[0], tree->FromDIP(kTreeNameMinWidth));
    GetTreeColumn(tree, 0)->SetWidth(std::clamp(room, minWidth, widths.wanted[0]));
}

void LayoutPanel::ThawTreeListView(wxTreeListCtrl* tree, wxDataViewModel* internalModel, const std::list<wxTreeListItem> &toExpand, const TreeSortState& sortState) {
#ifdef __WXOSX__
    // re-associate the model
    tree->GetDataView()->AssociateModel(internalModel);
#endif

    //turn the sorting back on
    tree->SetItemComparator(&comparator);
    if (sortState.sorted) {
#ifdef __WXOSX__
        // if the sort direction doesn't acutally change from previous setting,
        // it won't actually sort for some reason so we'll double toggle to make sure
        tree->SetSortColumn(sortState.col, !sortState.ascending);
#endif
        tree->SetSortColumn(sortState.col, sortState.ascending);
        tree->GetDataView()->GetModel()->Resort();
    }
    
    for (auto &i : toExpand) {
        tree->Expand(i);
    }
    tree->Thaw();
    tree->Refresh();

    MeasureTreeColumns(tree);
}

void LayoutPanel::SetTreeListViewItemText(wxTreeListCtrl* tree, wxTreeListItem &item, int col, const wxString &txt) {
    wxString orig = tree->GetItemText(item, col);
    if (orig != txt) {
        tree->SetItemText(item, col, txt);
    }
}

void LayoutPanel::refreshModelList() {

    spdlog::debug("        refreshModelList.");
    wxStopWatch sw;

    refreshOneModelList(TreeListViewModels, TreeListMiewInternalModel);
    refreshOneModelList(TreeListViewGroups, TreeListGroupsInternalModel);

    if (sw.Time() > 500)
        spdlog::debug("        LayoutPanel::refreshModelList took {}ms", sw.Time());
}

void LayoutPanel::refreshOneModelList(wxTreeListCtrl* tree, wxDataViewModel* internalModel) {
    std::list<wxTreeListItem> toExpand;
    TreeSortState sortState;
    FreezeTreeListView(tree, internalModel, sortState);

    for ( wxTreeListItem item = tree->GetFirstItem();
          item.IsOk();
          item = tree->GetNextItem(item) )
    {
        ModelTreeData *data = dynamic_cast<ModelTreeData*>(tree->GetItemData(item));
        Model *model = data != nullptr ? data->GetModel() : nullptr;

        if (model != nullptr ) {

            data->SetChannels(model);
            SetModelRowText(tree, item, GetModelRowText(model));
        }
    }
    ThawTreeListView(tree, internalModel, toExpand, sortState);
}

void LayoutPanel::RenameModelInTree(Model *model, const std::string& new_name)
{
    for (wxTreeListCtrl* tree : { TreeListViewModels, TreeListViewGroups }) {
        for ( wxTreeListItem item = tree->GetFirstItem();
              item.IsOk();
              item = tree->GetNextItem(item) ) {
            ModelTreeData *data = dynamic_cast<ModelTreeData*>(tree->GetItemData(item));
            if (data != nullptr && data->GetModel() == model) {
                if (model->IsActive()) {
                    SetTreeListViewItemText(tree, item, 0, new_name);
                } else {
                    SetTreeListViewItemText(tree, item, 0, "<" + new_name + ">");
                }
            } else if (data != nullptr && data->HeldModel() == model && data->fullname) {
                if (const Model* sm = data->GetModel(); sm != nullptr) { // a submodel in a group
                    const std::string name = new_name + "/" + sm->GetName();
                    SetTreeListViewItemText(tree, item, 0, sm->IsActive() ? name : "<" + name + ">");
                }
            }
        }
    }
}

LayoutPanel::ModelRowText LayoutPanel::GetModelRowText(Model* model) const {
    ModelRowText text;
    if (model->GetDisplayAs() != DisplayAsType::ModelGroup) {
        if (model->GetDisplayAs() != DisplayAsType::SubModel) {
            wxString startStr = model->GetStartChannelInDisplayFormat(xlights->GetOutputManager());
            text.end = ((startStr[0] == '@' && model->HasIndividualStartChannels()) ? "" : model->GetLastChannelInStartChannelFormat(xlights->GetOutputManager()));
            if ((model->CouldComputeStartChannel || startStr[0] == '@') && model->IsValidStartChannelString()) {
                text.start = startStr;
            } else {
                text.start = "*** " + model->ModelStartChannel;
            }
        }
        text.connection = model->GetControllerConnectionRangeString();
    }
    return text;
}

void LayoutPanel::SetModelRowText(wxTreeListCtrl* tree, wxTreeListItem& item, const ModelRowText& text) {
    const TreeChanColumns& cols = tree == TreeListViewGroups ? groupsTreeCols : modelsTreeCols;
    SetTreeListViewItemText(tree, item, cols.startChan, text.start);
    SetTreeListViewItemText(tree, item, cols.endChan, text.end);
    SetTreeListViewItemText(tree, item, cols.contConn, text.connection);
}

std::vector<Model*> LayoutPanel::GetGroupMembers(ModelGroup* grp) const {
    std::vector<Model*> members;
    for (const auto& it : grp->ModelNames()) {
        Model *m = xlights->AllModels[it];
        if (m == nullptr) {
            spdlog::error("Model group {} thought it contained model. '{}' but it didnt. This would have crashed.", grp->GetName(), it);
        } else if (m == grp) {
            spdlog::error("Model group contains itself. '{}'", grp->GetName());
        } else {
            members.push_back(m);
        }
    }
    return members;
}

// A model is added with one empty row (without data) below it, which makes it
// expandable. Its submodels take the place of that row when they are needed.
void LayoutPanel::AddSubModelRows(wxTreeListCtrl* tree, wxTreeListItem item) {
    wxTreeListItem placeholder = tree->GetFirstChild(item);
    if (!placeholder.IsOk() || tree->GetItemData(placeholder) != nullptr) {
        return;
    }
    auto* data = dynamic_cast<ModelTreeData*>(tree->GetItemData(item));
    if (data == nullptr || !xlights->AllModels.IsModelValid(data->HeldModel())) {
        return;
    }
    std::list<wxTreeListItem> dummyExpand;
    Model* model = data->HeldModel();
    for (int x = 0; x < model->GetNumSubModels(); x++) {
        AddModelToTree(tree, model->GetSubModel(x), item, false, dummyExpand, x);
    }
    tree->DeleteItem(placeholder); // last, as macOS may be asking whether the row can open
}

wxTreeListItem LayoutPanel::AddModelToTree(wxTreeListCtrl* tree, Model *model, wxTreeListItem parent, bool expanded,
                                std::list<wxTreeListItem> &toExpand,
                                int nativeOrder, bool fullName, wxTreeListItem previous) {
    

    if (model == nullptr) {
        spdlog::critical("LayoutPanel::AddModelToTree model is null ... this is going to crash.");
        wxASSERT(false);
    }

    wxTreeListItem item = tree->InsertItem(parent, previous, TreeModelName(model, fullName),
                                                         LayoutUtils::GetModelTreeIcon(DisplayAsTypeToString(model->GetDisplayAs()), LayoutUtils::GroupMode::Closed),
                                                         LayoutUtils::GetModelTreeIcon(DisplayAsTypeToString(model->GetDisplayAs()), LayoutUtils::GroupMode::Opened),
                                                         new ModelTreeData(model, nativeOrder, fullName));
    SetModelRowText(tree, item, GetModelRowText(model));

    if (model->GetNumSubModels() > 0) {
        tree->AppendItem(item, "...");
        if (expanded) {
            AddSubModelRows(tree, item);
        }
    }

    if( model->GetDisplayAs() == DisplayAsType::ModelGroup ) {
        int i = 0;
        for (Model* m : GetGroupMembers((ModelGroup*)model)) {
            AddModelToTree(tree, m, item, false, toExpand, i++, true);
        }
    }
    if (expanded) {
        toExpand.push_back(item);
    }
    return item;
}

// A group edit (reorder/add/remove member) only ever changes that group's
// own children in the Groups tree, below its own row and wherever it is a
// member of another group - nothing else in either tree depends on
// a ModelGroup's member list or order, so there's no need for
// UpdateModelList(true, ...)'s full teardown/rebuild of every model and
// group in the show. Returns false (caller should fall back to the full
// rebuild) if the group's own node can't be found, e.g. it's filtered out
// of the current view, or is genuinely new.
bool LayoutPanel::RefreshGroupTreeNode(ModelGroup* grp) {
    if (grp == nullptr) return false;

    const std::vector<Model*> listed = GetListedGroups();
    if (std::find(listed.begin(), listed.end(), grp) == listed.end()) return false; // moved to another preview

    wxTreeListCtrl* tree = TreeListViewGroups;
    wxTreeListItems groupItems; // its own row, and those in the groups it is a member of
    bool found = false;
    std::function<void(wxTreeListItem)> findGroup = [&](wxTreeListItem parent) {
        for (wxTreeListItem item = tree->GetFirstChild(parent); item.IsOk(); item = tree->GetNextSibling(item)) {
            auto* data = dynamic_cast<ModelTreeData*>(tree->GetItemData(item));
            if (data != nullptr && data->HeldModel() == grp) {
                groupItems.push_back(item);
                found = found || parent == tree->GetRootItem();
            } else if (parent == tree->GetRootItem() || tree->GetFirstChild(item).IsOk()) {
                findGroup(item);
            }
        }
    };
    findGroup(tree->GetRootItem());
    if (!found) return false;

    const std::vector<Model*> members = GetGroupMembers(grp);
    for (auto& groupItem : groupItems) {
        // Most edits touch one or two members, so leave the rows before and after them.
        wxTreeListItems rows;
        std::vector<ModelTreeData*> rowData;
        for (wxTreeListItem child = tree->GetFirstChild(groupItem); child.IsOk(); child = tree->GetNextSibling(child)) {
            rows.push_back(child);
            rowData.push_back(dynamic_cast<ModelTreeData*>(tree->GetItemData(child)));
        }
        auto sameRow = [&](size_t row, size_t member) {
            return rowData[row] != nullptr && rowData[row]->IsFor(members[member]);
        };
        size_t before = 0;
        while (before < rows.size() && before < members.size() && sameRow(before, before)) {
            before++;
        }
        size_t after = 0;
        while (after < rows.size() - before && after < members.size() - before && sameRow(rows.size() - 1 - after, members.size() - 1 - after)) {
            after++;
        }
        const size_t removed = rows.size() - before - after;
        const size_t added = members.size() - before - after;

        size_t changes = removed + added;
        for (size_t i = before; i < before + added; i++) {
            if (members[i]->GetDisplayAs() == DisplayAsType::ModelGroup) {
                changes += static_cast<ModelGroup*>(members[i])->ModelNames().size();
            }
        }

        // Freezing the list properly costs macOS all the expanded rows and the scroll position,
        // so only do it for more rows than fit on a screen.
        const bool many = changes > 40;
        std::list<wxTreeListItem> toExpand;
        std::vector<wxString> rowsInView;
        TreeSortState sortState;
        if (many) {
            rowsInView = LayoutUtils::GetTreeRowsInView(tree);
            for (wxTreeListItem item = tree->GetFirstItem(); item.IsOk(); item = tree->GetNextSibling(item)) {
                if (tree->IsExpanded(item)) {
                    toExpand.push_back(item);
                }
            }
            FreezeTreeListView(tree, TreeListGroupsInternalModel, sortState);
        } else {
            tree->Freeze();
        }

        for (size_t i = 0; i < after; i++) {
            rowData[rows.size() - 1 - i]->nativeOrder = (int)(members.size() - 1 - i);
        }
        for (size_t i = before; i < before + removed; i++) {
            tree->DeleteItem(rows[i]);
        }
        std::list<wxTreeListItem> dummyExpand;
        wxTreeListItem previous = before > 0 ? rows[before - 1] : wxTLI_FIRST;
        for (size_t i = before; i < before + added; i++) {
            previous = AddModelToTree(tree, members[i], groupItem, false, dummyExpand, (int)i, true, previous);
        }

        if (many) {
            ThawTreeListView(tree, TreeListGroupsInternalModel, toExpand, sortState);
            LayoutUtils::ShowTreeRows(tree, rowsInView);
        } else {
            tree->Thaw();
            if (added > 0 && tree->IsExpanded(groupItem)) {
                MeasureTreeColumns(tree);
            }
        }
    }
    UpdateCollabBadges(TreeListViewGroups);

    return true;
}

void LayoutPanel::ReloadModelList() {
    UpdateModelList(true);
}

static inline void SetToolTipForTreeList(wxTreeListCtrl *tv, const std::string &tip) {
#ifdef __WXMSW__
    if (tip == "") {
        tv->GetView()->UnsetToolTip();
    } else {
        tv->GetView()->SetToolTip(tip);
    }
#else
    if (tip == "") {
        tv->UnsetToolTip();
    } else {
        tv->SetToolTip(tip);
    }
#endif
}

// Whether the rows below parent are the ones a rebuild would add for these models.
// Never uses the model a row holds, which may have been freed.
bool LayoutPanel::CollectModelRows(wxTreeListCtrl* tree, wxTreeListItem parent, const std::vector<Model*>& models, bool fullName, std::vector<std::pair<wxTreeListItem, Model*>>& rows) {
    wxTreeListItem item = tree->GetFirstChild(parent);
    for (Model* model : models) {
        auto* data = item.IsOk() ? dynamic_cast<ModelTreeData*>(tree->GetItemData(item)) : nullptr;
        if (data == nullptr || !data->IsFor(model) || tree->GetItemText(item) != TreeModelName(model, fullName)) {
            return false;
        }
        rows.push_back({ item, model });
        if (model->GetDisplayAs() == DisplayAsType::ModelGroup) {
            if (!CollectModelRows(tree, item, GetGroupMembers((ModelGroup*)model), true, rows)) {
                return false;
            }
        } else {
            wxTreeListItem child = tree->GetFirstChild(item);
            if (!child.IsOk() || tree->GetItemData(child) == nullptr) {
                if (child.IsOk() != (model->GetNumSubModels() > 0)) {
                    return false;
                }
            } else {
                const auto& subModels = model->GetSubModels();
                if (!CollectModelRows(tree, item, std::vector<Model*>(subModels.begin(), subModels.end()), false, rows)) {
                    return false;
                }
            }
        }
        item = tree->GetNextSibling(item);
    }
    return !item.IsOk();
}

// Most changes to a model leave the lists as they are but for some channel
// numbers. That is quick to show, and keeps the selection, the expanded rows and
// the scroll position. Returns false if the lists need rebuilding.
bool LayoutPanel::UpdateModelRows(const std::string& select) {
    if (!editing_models || (selectedBaseObject != nullptr && !IsSelectedBaseObjectValid())) {
        return false;
    }
    if ((!selectedTreeGroups.empty() || !selectedTreeSubModels.empty()) && _treeModelsGeneration != xlights->AllModels.GetModelGeneration()) {
        return false; // submodels made anew are not marked as selected
    }
    wxTreeListItems selected;
    ActiveModelTree()->GetSelections(selected);
    if (selected.size() != selectedTreeModels.size() + selectedTreeGroups.size() + selectedTreeSubModels.size()) {
        return false; // UnSelectAllModels() was called, which leaves the rows selected
    }
    if (!select.empty() && (selectedBaseObject == nullptr || selectedBaseObject->GetName() != select)) {
        const bool isSelected = std::any_of(selected.begin(), selected.end(), [&](const wxTreeListItem& item) {
            const Model* model = GetModelFromTreeItem(item);
            return model != nullptr && model->GetName() == select;
        });
        if (!selected.empty() && !isSelected) {
            return false; // the rebuild leaves only this one selected
        }
    }

    wxStopWatch sw;
    std::vector<Model*> models;
    UpdatePreviewModels(models);

    std::unordered_map<Model*, ModelRowText> texts;
    std::vector<std::pair<wxTreeListItem, Model*>> rows[2];
    wxTreeListCtrl* const trees[2] = { TreeListViewModels, TreeListViewGroups };
    bool changed[2] = {};
    bool moved[2] = {}; // channels, which the text does not always show
    for (int t = 0; t < 2; t++) {
        wxTreeListCtrl* tree = trees[t];
        const TreeChanColumns& cols = tree == TreeListViewGroups ? groupsTreeCols : modelsTreeCols;
        if (!CollectModelRows(tree, tree->GetRootItem(), tree == TreeListViewGroups ? GetListedGroups() : GetListedModels(models), false, rows[t])) {
            return false;
        }
        for (auto& [item, model] : rows[t]) {
            auto [it, isNew] = texts.try_emplace(model);
            if (isNew) {
                it->second = GetModelRowText(model);
            }
            const ModelRowText& text = it->second;
            changed[t] = changed[t] || tree->GetItemText(item, cols.startChan) != text.start || tree->GetItemText(item, cols.endChan) != text.end ||
                         tree->GetItemText(item, cols.contConn) != text.connection;

            auto* data = static_cast<ModelTreeData*>(tree->GetItemData(item));
            const int start = data->startingChannel;
            const int end = data->endingChannel;
            data->SetChannels(model); // for sorting later
            moved[t] = moved[t] || data->startingChannel != start || data->endingChannel != end;
        }
        TreeSortState sort;
        if (tree->GetSortColumn(&sort.col, &sort.ascending) && sort.col != 0 && (changed[t] || moved[t] || (int)sort.col == cols.contConn)) {
            return false; // the rows may have to change places
        }
    }

    for (int t = 0; t < 2; t++) {
        if (!changed[t]) {
            continue;
        }
        trees[t]->Freeze();
        for (auto& [item, model] : rows[t]) {
            SetModelRowText(trees[t], item, texts[model]);
        }
        trees[t]->Thaw();
        MeasureTreeColumns(trees[t]);
    }
    _treeModelsGeneration = xlights->AllModels.GetModelGeneration();
    xlights->PreviewModels = models;

    if (selectedTreeModels.size() == 1 && selectedTreeGroups.empty() && selectedTreeSubModels.empty() && CheckBoxOverlap->GetValue()) {
        CheckModelForOverlaps(GetModelFromTreeItem(selectedTreeModels[0]));
    }
    RefreshCollabBadges(); // also takes the tooltips away
    if (!selectedTreeModels.empty() || !selectedTreeGroups.empty() || !selectedTreeSubModels.empty()) {
        SetToolTipForTreeList(ActiveModelTree(), GetSelectionToolTip());
    }
    if (selectedTreeGroups.size() == 1) {
        model_grp_panel->ValidateWindow(); // the group may be from the base show folder now
    }
    objects_panel->UpdateObjectList(true, currentLayoutGroup);
    uint32_t work = OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW;
    if (selectedTreeGroups.empty() && selectedTreeModels.size() + selectedTreeSubModels.size() == 1) {
        work |= OutputModelManager::WORK_RELOAD_PROPERTYGRID; // the selection stays, so nothing else shows the new values
    }
    xlights->GetOutputModelManager()->AddASAPWork(work, "LayoutPanel::UpdateModelRows");
    QueueStartHintsUpdate();

    if (sw.Time() > 500)
        spdlog::debug("        LayoutPanel::UpdateModelRows took {}ms", sw.Time());
    return true;
}

// The models the layout and the custom previews show.
void LayoutPanel::UpdatePreviewModels(std::vector<Model*>& models) {
    std::vector<Model *> dummy_models;

    // Update all the custom previews
    for (const auto& [gname, grp] : xlights->LayoutGroups) {
        dummy_models.clear();
        if (gname == currentLayoutGroup) {
            UpdateModelsForPreview(currentLayoutGroup, grp.get(), models, false);
        } else {
            UpdateModelsForPreview(gname, grp.get(), dummy_models, false);
        }
    }

    // update the Layout tab preview for default options
    if (currentLayoutGroup == "Default" || currentLayoutGroup == "All Models" || currentLayoutGroup == "Unassigned") {
        UpdateModelsForPreview(currentLayoutGroup, nullptr, models, false);
    }

    //spdlog::debug("Layout tab preview models updated.");
}

void LayoutPanel::UpdateModelList(bool full_refresh) {
    std::vector<Model *> models;
    UpdateModelList(full_refresh, models);
    objects_panel->UpdateObjectList(full_refresh, currentLayoutGroup);
}

void LayoutPanel::UpdateModelList(bool full_refresh, std::vector<Model*> &models) {

    
    wxStopWatch sw;

    std::list<std::string> expanded;
    std::list<wxTreeListItem> toExpand;
    std::list<std::string> expandedGroups;
    std::list<wxTreeListItem> toExpandGroups;
    if (full_refresh) {
        // need to save the "expanded" state prior to freeze as freezing will disconnect the model from the view
        // and the query will fail/always return false
        wxTreeListItem item = TreeListViewModels->GetFirstChild(TreeListViewModels->GetRootItem());
        while (item.IsOk()) {
            if (TreeListViewModels->IsExpanded(item)) {
                expanded.push_back(TreeListViewModels->GetItemText(item));
            }
            item = TreeListViewModels->GetNextSibling(item);
        }
        item = TreeListViewGroups->GetFirstChild(TreeListViewGroups->GetRootItem());
        while (item.IsOk()) {
            if (TreeListViewGroups->IsExpanded(item)) {
                expandedGroups.push_back(TreeListViewGroups->GetItemText(item));
            }
            item = TreeListViewGroups->GetNextSibling(item);
        }
    }

    TreeSortState modelsSortState;
    TreeSortState groupsSortState;
    FreezeTreeListView(TreeListViewModels, TreeListMiewInternalModel, modelsSortState);
    FreezeTreeListView(TreeListViewGroups, TreeListGroupsInternalModel, groupsSortState);

    if (full_refresh) {
        UnSelectAllModels();
    }

    UpdatePreviewModels(models);
    xlights->PreviewModels = models;

    if (full_refresh) {
        UnSelectAllModels();
        // UnSelectAllModels() only clears our own bookkeeping (selectedTreeGroups/
        // selectedTreeModels, per-model Selected() flags) - it does not touch the
        // native tree control's selection. DeleteAllItems()/re-add below hands the
        // tree brand new items, but some platforms (e.g. macOS NSOutlineView) can
        // keep a row visually selected across that rebuild if a new item lands in
        // the same row. Explicitly clear both trees so a freshly rebuilt tree never
        // starts out with a stale selection (github issue #7049 - cloning a group
        // left both the original and the clone highlighted).
        TreeListViewModels->UnselectAll();
        TreeListViewGroups->UnselectAll();
        TreeListViewModels->DeleteAllItems();
        TreeListViewGroups->DeleteAllItems();

        AddGroupsToTree(expandedGroups, toExpandGroups);
        AddModelsToTree(models, expanded, toExpand);
        _treeModelsGeneration = xlights->AllModels.GetModelGeneration();
    }
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::UpdateModelList");

    ThawTreeListView(TreeListViewModels, TreeListMiewInternalModel, toExpand, modelsSortState);
    ThawTreeListView(TreeListViewGroups, TreeListGroupsInternalModel, toExpandGroups, groupsSortState);
    RefreshCollabBadges();
    QueueStartHintsUpdate();

    if (sw.Time() > 500)
        spdlog::debug("        LayoutPanel::UpdateModelList took {}ms", sw.Time());
}

std::vector<Model*> LayoutPanel::GetListedGroups() const {
    std::vector<Model*> groups;
    for (const auto& it : xlights->AllModels) {
        Model *model = it.second;
        if (model->GetDisplayAs() == DisplayAsType::ModelGroup) {
            if (currentLayoutGroup == "All Models" || model->GetLayoutGroup() == currentLayoutGroup
                || (model->GetLayoutGroup() == "All Previews" && currentLayoutGroup != "Unassigned")) {
                if (GroupMatchesFilter(model)) groups.push_back(model);
            }
        }
    }
    return groups;
}

std::vector<Model*> LayoutPanel::GetListedModels(const std::vector<Model*>& models) const {
    std::vector<Model*> listed;
    for (Model* model : models) {
        if (model->GetDisplayAs() != DisplayAsType::ModelGroup && model->GetDisplayAs() != DisplayAsType::SubModel) {
            if (ModelMatchesFilter(model)) listed.push_back(model);
        }
    }
    return listed;
}

void LayoutPanel::AddGroupsToTree(const std::list<std::string>& expanded, std::list<wxTreeListItem>& toExpand) {
    for (Model* model : GetListedGroups()) {
        bool expand = (std::find(expanded.begin(), expanded.end(), model->GetName()) != expanded.end());
        AddModelToTree(TreeListViewGroups, model, TreeListViewGroups->GetRootItem(), expand, toExpand, 0);
    }
}

void LayoutPanel::AddModelsToTree(const std::vector<Model*>& models, const std::list<std::string>& expanded, std::list<wxTreeListItem>& toExpand) {
    for (Model* model : GetListedModels(models)) {
        bool expand = (std::find(expanded.begin(), expanded.end(), model->GetName()) != expanded.end());
        AddModelToTree(TreeListViewModels, model, TreeListViewModels->GetRootItem(), expand, toExpand, 0);
    }
}

void LayoutPanel::UpdateModelsForPreview(const std::string &group, LayoutGroup* layout_grp, std::vector<Model *> &prev_models, bool filtering)
{
    
    wxStopWatch sw;
    //spdlog::debug("Updated models for preview: {}.", (const char*)group.c_str());

    std::set<std::string> modelsAdded;

    for (const auto& it : xlights->AllModels) {
        Model *model = it.second;
        if (model->GetDisplayAs() != DisplayAsType::ModelGroup) {
            if (group == "All Models" ||
                model->GetLayoutGroup() == group ||
                (model->GetLayoutGroup() == "All Previews" && group != "Unassigned")) {
                prev_models.push_back(model);
                modelsAdded.insert(model->name);
            }
        }
    }

    // add in any models that were not in preview but belong to a group that is in the preview
    wxArrayString selectedGroupNames;

    if (selectedTreeGroups.size() > 0 && filtering) {
        for (int i = 0; i < (int)selectedTreeGroups.size(); i++) {
            wxString selectedName = ActiveModelTree()->GetItemText(selectedTreeGroups[i]);
            selectedGroupNames.Add(selectedName);
        }
    }

    for (const auto& it : xlights->AllModels) {
        Model *model = it.second;
        bool mark_selected = false;
        if (selectedGroupNames.size() > 0 && filtering && (selectedGroupNames.Index(model->name) != -1)) {
            mark_selected = true;
        }
        if (model->GetDisplayAs() == DisplayAsType::ModelGroup) {
            ModelGroup *grp = (ModelGroup*)(model);
            if (group == "All Models" ||
                model->GetLayoutGroup() == group ||
                (model->GetLayoutGroup() == "All Previews" && group != "Unassigned")) {
                for (const auto& it2 : grp->ModelNames()) {
                    Model *m = xlights->AllModels[it2];
                    if (m != nullptr) {
                        if (mark_selected) {
                            if (selectedBaseObject == nullptr)
                            {
                                // This code here used to choose the first model in the group
                                // which was great if you wanted to align to that model but it causes
                                // problems when trying to display the selected submodels.
                                // Given the model selected to the user was essentially random it is
                                // of limited value (and they can always shift click to select a particular
                                // model for alignment so i am removing this and setting it to the group
                                // itself
                                SelectModel(model, false);
                            }
                            // DP - should not need these
                            // m->GroupSelected = true;
                            // m->Highlighted = true;
                        }
                        if (m->GetDisplayAs() == DisplayAsType::SubModel) {
                            if (mark_selected) {
                              //  prev_models.push_back(m);  // setting this causes exception when prev_models render finds a submodel
                            }
                        }
                        else if (m->GetDisplayAs() == DisplayAsType::ModelGroup) {
                            ModelGroup *mg = (ModelGroup*)m;
                            if (mark_selected) {
                                for (const auto& it3 : mg->Models()) {
                                    if (it3->GetDisplayAs() != DisplayAsType::ModelGroup) {
                                        if (selectedBaseObject == nullptr)
                                        {
                                            SelectModel(it3, false);
                                        }
                                        // DP - shouldn't need these
                                        // it3->GroupSelected = true;
                                        // it3->Highlighted = true;
                                        prev_models.push_back(it3);
                                    }
                                    else
                                    {
                                        // need to process groups within groups ... safely
                                        for (const auto& itm : xlights->AllModels)
                                        {
                                            if (itm.second->GetDisplayAs() == DisplayAsType::ModelGroup)
                                            {
                                                // ignore these
                                            }
                                            else
                                            {
                                                if (dynamic_cast<ModelGroup*>(it3)->ContainsModel(itm.second))
                                                {
                                                    if (std::find(prev_models.begin(), prev_models.end(), itm.second) == prev_models.end())
                                                    {
                                                        if (modelsAdded.find(itm.first) == modelsAdded.end()) {
                                                            modelsAdded.insert(itm.first);
                                                        }
                                                        prev_models.push_back(itm.second);
                                                    }
                                                    // DP - shouldn't need this
                                                    // itm.second->GroupSelected = true;
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                        else if (modelsAdded.find(it2) == modelsAdded.end()) {
                            modelsAdded.insert(it2);
                            prev_models.push_back(m);
                        }
                    }
                }
            }
        }
    }

    // only run this for layout group previews
    if (layout_grp != nullptr) {
        layout_grp->SetModels(prev_models);
        ModelPreview* preview = layout_grp->GetModelPreview();
        if (layout_grp->GetPreviewCreated()) {
            preview->SetActiveLayoutGroup(layout_grp->GetName());
            if (preview->GetActive()) {
                preview->Refresh();
                preview->Update();
            }
        }
    }

    if (sw.Time() > 500)
        spdlog::debug("        LayoutPanel::UpdateModelsForPreview took {}ms", sw.Time());
}

void LayoutPanel::BulkEditDimmingCurves()
{
    std::vector<Model*> modelsToEdit = GetSelectedModelsForEdit();
    CollabLayoutEditLock collabLock(std::vector<const BaseObject*>(modelsToEdit.begin(), modelsToEdit.end()), "dimming curve", this);
    if (!collabLock.Granted()) {
        return;
    }
    ModelDimmingCurveDialog dlg(this);
    std::map<std::string, std::map<std::string, std::string>> dimmingInfo;
    // Get the first non-empty dimming curve from selected models
    for (Model* model : modelsToEdit) {
        if (model != nullptr) {
            dimmingInfo = model->GetDimmingInfo();
            if (!dimmingInfo.empty()) {
                break;
            }
        }
    }
    // If no dimming curve found, use default values
    if (dimmingInfo.empty()) {
        dimmingInfo["all"]["gamma"] = "1.0";
        dimmingInfo["all"]["brightness"] = "0";
    }
    dlg.Init(dimmingInfo);
    OptimiseDialogPosition(&dlg);
    if (dlg.ShowModal() == wxID_OK) {
        dimmingInfo.clear();
        dlg.Update(dimmingInfo);
        // Remember selected tree models and paths for reselect
        std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();
        // Apply the dimming curve to all selected models
        for (Model* model : modelsToEdit) {
            if (model != nullptr) {
                model->SetDimmingInfo(dimmingInfo);
                model->IncrementChangeCount();
            }
        }
        // If we don't do these as ImmediateWork then the Model Tree is still frozen and models don't get reselected after refresh
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                      OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "BulkEditDimmingCurves");
        xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_RELOAD_ALLMODELS, "BulkEditDimmingCurves");
        ReselectTreeModels(selectedModelPaths);
    }
}

void LayoutPanel::BulkEditControllerConnection(int id)
{
    std::vector<Model*> modelsToEdit = GetSelectedModelsForEdit();

    // get the first controller connection
    Model *m = nullptr;

    for (Model* model: modelsToEdit) {
        if (model != nullptr) {
            std::string protocol = model->GetControllerProtocol();
            if (protocol != "") {
                m = model;
                break;
            }
        }
    }

    controller_connection_bulkedit ccbe = controller_connection_bulkedit::CEBE_CONTROLLERCONNECTION;
    if (id == ID_PREVIEW_BULKEDIT_CONTROLLERDIRECTION) {
        ccbe = controller_connection_bulkedit::CEBE_CONTROLLERDIRECTION;
    }
    else if (id == ID_PREVIEW_BULKEDIT_CONTROLLERSTARTNULLNODES) {
        ccbe = controller_connection_bulkedit::CEBE_CONTROLLERSTARTNULLNODES;
    }
    else if (id == ID_PREVIEW_BULKEDIT_CONTROLLERENDNULLNODES) {
        ccbe = controller_connection_bulkedit::CEBE_CONTROLLERENDNULLNODES;
    }
    else if (id == ID_PREVIEW_BULKEDIT_CONTROLLERGAMMA) {
        ccbe = controller_connection_bulkedit::CEBE_CONTROLLERGAMMA;
    }
    else if (id == ID_PREVIEW_BULKEDIT_CONTROLLERBRIGHTNESS) {
        ccbe = controller_connection_bulkedit::CEBE_CONTROLLERBRIGHTNESS;
    }
    else if (id == ID_PREVIEW_BULKEDIT_CONTROLLERCOLOURORDER) {
        ccbe = controller_connection_bulkedit::CEBE_CONTROLLERCOLOURORDER;
    }
    else if (id == ID_PREVIEW_BULKEDIT_SMARTREMOTE) {
        ccbe = controller_connection_bulkedit::CEBE_SMARTREMOTE;
    }
    else if (id == ID_PREVIEW_BULKEDIT_CONTROLLERGROUPCOUNT) {
        ccbe = controller_connection_bulkedit::CEBE_CONTROLLERGROUPCOUNT;
    }
    else if (id == ID_PREVIEW_BULKEDIT_CONTROLLERPROTOCOL) {
        ccbe = controller_connection_bulkedit::CEBE_CONTROLLERPROTOCOL;
    }
    else if (id == ID_PREVIEW_BULKEDIT_CONTROLLERCONNECTIONINCREMENT) {
        ccbe = controller_connection_bulkedit::CEBE_CONTROLLERCONNECTIONINCREMENT;
    }
    else if (id == ID_PREVIEW_BULKEDIT_SMARTREMOTETYPE) {
        ccbe = controller_connection_bulkedit::CEBE_SMARTREMOTETYPE;
    }

    ControllerConnectionDialog dlg(this, ccbe);
    dlg.Set(m);
    OptimiseDialogPosition(&dlg);

    if (dlg.ShowModal() == wxID_OK) {
        // remember selected tree models and paths for reselect
        std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

        for (Model* model: modelsToEdit) {
            if (model != nullptr) {
                dlg.Get(model->GetCtrlConn(), model->GetNumPhysicalStrings());
            }
        }

        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                      OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "ControllerConnectionDialog::Get");
        xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_RELOAD_PROPERTYGRID, "ControllerConnectionDialog::Get");
        xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_RELOAD_ALLMODELS, "BulkEditControllerConnection");

        ReselectTreeModels(selectedModelPaths);
    }
}

void LayoutPanel::BulkEditActive(bool active)
{
    std::vector<Model*> modelsToEdit = GetSelectedModelsForEdit();

    // remember the selected models
    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    for (Model* model: modelsToEdit) {
        if (model != nullptr) {
            std::string preChangeName = TreeModelName(model, false);
            model->SetActive(active);
            std::string postChangeName = TreeModelName(model, false);

            // fix name for reselect
            for (auto& path : selectedModelPaths) {
                if (path.back() == preChangeName) {
                    path.pop_back();
                    path.push_back(postChangeName);
                }
            }
        }
    }

    for (const auto& it : xlights->AllObjects) {

        if (it.second->Selected() || it.second->GroupSelected()) {
            it.second->SetActive(active);
        }

        ViewObject* view_object = it.second;

        if (selectedBaseObject == nullptr) {
            SelectBaseObject(view_object);
        }
    }

    if (selectedBaseObject != nullptr) {
        selectedBaseObject->SetActive(active);
    }

    if (editing_models) {
        // If we don't clear selection and bulk edits were made with models nested in groups selected then as part of the work
        // the model is also selected in the root of the tree even though it wasn't before.  I could not find any issues with
        // subsequent bulk edits/move/show wiring/export/etc but if this going to be a problem we can also force it to be unselected
        // in tree/preview after. BulkEditDimming was the only one this issue didn't appear and after the work there OMM selectedmodel is "".
        xlights->GetOutputModelManager()->ClearSelectedModel();
    }

    xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_RELOAD_ALLMODELS, "BulkEditActive");

    // reselect all the models
    ReselectTreeModels(selectedModelPaths);
}

void LayoutPanel::BulkEditControllerName()
{
    std::vector<Model*> modelsToEdit = GetSelectedModelsForEdit();

    // remember the selected models
    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    std::string name = "";
    for (Model* model: modelsToEdit) {
        if (model != nullptr) {
            name = model->GetControllerName();
            if (name != "") {
                break;
            }
        }
    }

    wxArrayString cn;
    int sel = 0;
    int i = 2;
    cn.push_back("");
    cn.push_back(NO_CONTROLLER);
    if (name == NO_CONTROLLER)
        sel = 1;
    for (const auto& it : xlights->GetOutputManager()->GetAutoLayoutControllerNames())
    {
        if (it == name) sel = i;
        cn.push_back(it);
        i++;
    }
    wxSingleChoiceDialog dlg(this, "Choose the controller name", "Controller Name", cn);
    dlg.SetSelection(sel);
    OptimiseDialogPosition(&dlg);

    if (dlg.ShowModal() == wxID_OK) {
        name = dlg.GetStringSelection();

        for (Model* model : modelsToEdit) {
            model->SetControllerName(name, true); // skip work since we will command it below
        }

        std::string sm = xlights->GetOutputModelManager()->GetSelectedModel();
        xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS, "BulkEditControllerName");
        xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_CALCULATE_START_CHANNELS, "BulkEditControllerName");
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                      OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "BulkEditControllerName");
        xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_UPDATE_PROPERTYGRID, "BulkEditControllerName");
        xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_RELOAD_MODELLIST, "BulkEditControllerName");
        // if we don't do this then we get stuck in a reselect loop on msw/linux in tree
        xlights->GetOutputModelManager()->ForceSelectedModel(sm);

        ReselectTreeModels(selectedModelPaths);
    }
}

void LayoutPanel::BulkEditPixelSize() {
    std::vector<Model*> modelsToEdit = GetSelectedModelsForEdit();
    // remember the selected models
    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    int size = 0;
    for (Model* model: modelsToEdit) {
        if (model != nullptr) {
            size = std::max(model->GetPixelSize(), size);
        }
    }
    wxNumberEntryDialog dlg(this, "Choose the pixel size",  "Pixel Size:", "Pixel Size", size, 1, 500);
    OptimiseDialogPosition(&dlg);
    if (dlg.ShowModal() == wxID_OK) {
        size = dlg.GetValue();
        for (Model* model: modelsToEdit) {
            model->SetPixelSize(size);
        }

        // see comment in BulkEditActive()
        xlights->GetOutputModelManager()->ClearSelectedModel();
        xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_RELOAD_ALLMODELS, "BulkEditPixelSize");
        // reselect all the models
        ReselectTreeModels(selectedModelPaths);
    }
}

// Generic Bulk Edit popup: builds its property grid from whichever type's
// ModelPropertyAdapter::AddTypeProperties the selection shares (see
// BulkEditModelPropertiesDialog), so it isn't hand-written per type/property
// - it works for any DisplayAsType that has type-specific properties
// (string count, node/light count, strands/string, start location,
// direction, ...). Menu entry is gated by IsAllSelectedModelsSameDisplayType
// so the dialog is never shown for a mixed-type selection.
void LayoutPanel::BulkEditModelProperties() {
    if (xlights->RefuseIfLayoutLocked(this)) {
        return;
    }
    std::vector<Model*> modelsToEdit = GetSelectedModelsForEdit();
    if (modelsToEdit.size() < 2) {
        return;
    }

    // remember the selected models
    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    // The dialog edits the primary (modelsToEdit.front()) model live, the
    // same way a single-model edit in the main property grid does, so its
    // own grid behaves normally while open. Snapshot that model first so a
    // Cancel can revert those live edits - without this, clicking Cancel
    // left whatever was changed before the Cancel click applied to the
    // primary model even though nothing was replayed to the rest of the
    // selection.
    CreateUndoPoint("SingleModel", modelsToEdit.front()->name);

    BulkEditModelPropertiesDialog dlg(this, xlights, modelsToEdit);
    if (dlg.ShowAndApply()) {
        // see comment in BulkEditActive()
        xlights->GetOutputModelManager()->ClearSelectedModel();
        xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_RELOAD_ALLMODELS, "BulkEditModelProperties");
        // reselect all the models
        ReselectTreeModels(selectedModelPaths);
    } else {
        // Cancelled (or accepted with nothing actually changed, in which
        // case this just restores the primary model to itself). DoUndo pops
        // the snapshot above and restores the primary model from it, same
        // as a user-initiated Ctrl+Z; it also collapses the selection down
        // to that one model, so restore the original multi-selection after.
        wxCommandEvent undoEvt(wxEVT_MENU, wxID_UNDO);
        DoUndo(undoEvt);
        // DoUndo's model-list refresh is queued as ASAP (deferred) work, not
        // immediate - flush it now so the tree is rebuilt before we try to
        // reselect by path below (same reasoning as the ASAP-flush fixes in
        // BulkEditModelPropertiesDialog::ShowAndApply).
        xlights->DoASAPWork();
        ReselectTreeModels(selectedModelPaths);
    }
}

void LayoutPanel::BulkEditRotateX() { BulkEditRotateAxis('X'); }
void LayoutPanel::BulkEditRotateY() { BulkEditRotateAxis('Y'); }
void LayoutPanel::BulkEditRotateZ() { BulkEditRotateAxis('Z'); }

namespace {
wxString MixedBaseSetMessage() {
    return _("Models from the base show folder can't be in a Set with this show's own models - "
             "the base folder can move its models without moving the rest of the Set.");
}
// Which axes a model's screen-location class meaningfully rotates around.
// BoxedScreenLocation supports all three. ThreePointScreenLocation (Arches,
// CandyCane, Icicles) only exposes X. Two/Poly/Multi/Terrain point screen
// locations derive their orientation from their anchor points - calling
// SetRotateX/Y/Z stores a value but has no visible effect.
bool ModelSupportsRotationAxis(Model* model, char axis) {
    if (model == nullptr) {
        return false;
    }
    if (dynamic_cast<ModelWithScreenLocation<BoxedScreenLocation>*>(model) != nullptr) {
        return true;
    }
    if (dynamic_cast<ModelWithScreenLocation<ThreePointScreenLocation>*>(model) != nullptr) {
        return axis == 'X';
    }
    return false;
}
} // namespace

void LayoutPanel::BulkEditRotateAxis(char axis) {
    std::vector<Model*> modelsToEdit = GetSelectedModelsForEdit();

    std::vector<Model*> editableModels;
    std::vector<Model*> unsupportedModels;
    editableModels.reserve(modelsToEdit.size());
    for (Model* model : modelsToEdit) {
        if (model == nullptr || model->GetBaseObjectScreenLocation().IsLocked()) {
            continue;
        }
        if (ModelSupportsRotationAxis(model, axis)) {
            editableModels.push_back(model);
        } else {
            unsupportedModels.push_back(model);
        }
    }
    auto formatSkippedNames = [](const std::vector<Model*>& skipped) {
        // Cap list to keep the dialog from getting absurdly tall on huge
        // selections. 20 lines is roughly a comfortable max for a message
        // box on a typical display.
        constexpr size_t kMaxLines = 20;
        wxString out;
        size_t n = std::min(skipped.size(), kMaxLines);
        for (size_t i = 0; i < n; ++i) {
            out += "  • " + wxString(skipped[i]->GetName()) + "\n";
        }
        if (skipped.size() > kMaxLines) {
            out += wxString::Format("  … and %zu more\n", skipped.size() - kMaxLines);
        }
        return out;
    };

    if (editableModels.empty()) {
        if (!unsupportedModels.empty()) {
            wxMessageBox(
                wxString::Format(
                    "None of the selected models support rotation on the %c axis.\n\n"
                    "Skipped:\n%s\n"
                    "Arches/CandyCane/Icicles only support X; Lines/PolyLines derive orientation from their endpoints.",
                    axis,
                    formatSkippedNames(unsupportedModels)),
                "Bulk Edit Rotate", wxOK | wxICON_INFORMATION, this);
        }
        return;
    }

    // Pre-fill the dialog with the first editable model's current rotation so
    // the user only has to type a value if they want to change it.
    float initial = 0.0f;
    switch (axis) {
        case 'X': initial = editableModels.front()->GetBaseObjectScreenLocation().GetRotateX(); break;
        case 'Y': initial = editableModels.front()->GetBaseObjectScreenLocation().GetRotateY(); break;
        case 'Z': initial = editableModels.front()->GetBaseObjectScreenLocation().GetRotateZ(); break;
    }

    wxString title = wxString::Format("Bulk Edit Rotate %c", axis);
    wxString prompt = wxString::Format("Rotate %c (degrees):", axis);
    wxTextEntryDialog dlg(this, prompt, title, wxString::Format("%g", initial));
    OptimiseDialogPosition(&dlg);
    if (dlg.ShowModal() != wxID_OK) {
        return;
    }

    // Parse the entered angle. Use strtod (not std::stod) because xLights has
    // effectively no exception handling - see CLAUDE.md "Prefer std::* Over wx*".
    std::string entered = dlg.GetValue().ToStdString();
    char* endp = nullptr;
    double angle = std::strtod(entered.c_str(), &endp);
    if (endp == entered.c_str() || !xl::isfinite(angle)) {
        // Unparseable or NaN/Inf - abort silently rather than letting garbage
        // propagate into transform matrices.
        return;
    }
    // Match the [-180, 180] range enforced by the rotation property grid
    // (see ScreenLocationPropertyHelper.cpp RotateX/Y/Z Min/Max). Out-of-range
    // values are silently reset to 0 by BoxedScreenLocation::Init(), so reject
    // them here with a clear message rather than letting the user lose their
    // change without warning.
    if (angle < -180.0 || angle > 180.0) {
        wxMessageBox(
            wxString::Format("Rotation angle must be between -180 and 180 degrees (got %g).", angle),
            "Invalid rotation angle", wxOK | wxICON_WARNING, this);
        return;
    }
    float newAngle = static_cast<float>(angle);

    CreateUndoPoint("All", editableModels.front()->name,
                    wxString::Format("BulkRotate%c", axis).ToStdString(),
                    entered);

    // Model Sets: if any selected model belongs to a Set, rotate the whole
    // Set around the mean of member centers (positions arc around that
    // pivot; per-member rotation still goes to newAngle). Loose models
    // get the simple per-model rotation as before.
    auto& setMgr = xlights->AllModels.GetSetManager();
    std::set<ModelSet*> touchedSets;
    for (Model* m : editableModels) {
        if (ModelSet* s = setMgr.GetSetContaining(m->GetName())) {
            touchedSets.insert(s);
        }
    }

    // Sets containing a locked model are frozen - no member rotates, so the
    // locked arrangement survives.
    std::set<ModelSet*> blockedSets;
    for (ModelSet* s : touchedSets) {
        if (xlights->AllModels.IsModelSetFrozen(s)) {
            blockedSets.insert(s);
        }
    }
    for (ModelSet* s : blockedSets) {
        touchedSets.erase(s);
    }

    auto rotateAround = [axis](Model* m, float cx, float cy, float cz, float deltaDeg) {
        static constexpr float kPi = 3.14159265358979323846f;
        const float r = deltaDeg * kPi / 180.0f;
        const float s = std::sin(r);
        const float co = std::cos(r);
        float x = m->GetHcenterPos();
        float y = m->GetVcenterPos();
        float z = m->GetDcenterPos();
        float dx = x - cx, dy = y - cy, dz = z - cz;
        switch (axis) {
            case 'Z': {
                float nx = dx * co - dy * s;
                float ny = dx * s + dy * co;
                m->SetHcenterPos(cx + nx);
                m->SetVcenterPos(cy + ny);
                break;
            }
            case 'X': {
                float ny = dy * co - dz * s;
                float nz = dy * s + dz * co;
                m->SetVcenterPos(cy + ny);
                m->SetDcenterPos(cz + nz);
                break;
            }
            case 'Y': {
                float nx = dx * co + dz * s;
                float nz = -dx * s + dz * co;
                m->SetHcenterPos(cx + nx);
                m->SetDcenterPos(cz + nz);
                break;
            }
        }
    };

    // First: handle each touched Set as a group (use ALL its members, not
    // just the selected ones, so the relative arrangement is preserved).
    std::set<Model*> doneViaSet;
    for (ModelSet* s : touchedSets) {
        std::vector<Model*> members;
        members.reserve(s->GetMembers().size());
        for (const auto& name : s->GetMembers()) {
            Model* mm = xlights->AllModels[name];
            if (mm != nullptr && !mm->GetBaseObjectScreenLocation().IsLocked()) {
                members.push_back(mm);
            }
        }
        if (members.empty()) continue;

        // Centroid is the mean of member centers.
        float cx = 0, cy = 0, cz = 0;
        for (Model* mm : members) {
            cx += mm->GetHcenterPos();
            cy += mm->GetVcenterPos();
            cz += mm->GetDcenterPos();
        }
        cx /= members.size();
        cy /= members.size();
        cz /= members.size();

        // Delta from first member's current rotation on this axis.
        // Use the first member as the rotation reference. All Set members
        // share the same rotation after being moved together, so any member
        // would give the same delta; front() is deterministic for a given
        // save/load cycle.
        float oldAngle = 0.0f;
        switch (axis) {
            case 'X': oldAngle = members.front()->GetBaseObjectScreenLocation().GetRotateX(); break;
            case 'Y': oldAngle = members.front()->GetBaseObjectScreenLocation().GetRotateY(); break;
            case 'Z': oldAngle = members.front()->GetBaseObjectScreenLocation().GetRotateZ(); break;
        }
        const float delta = newAngle - oldAngle;

        for (Model* mm : members) {
            rotateAround(mm, cx, cy, cz, delta);
            auto& loc = mm->GetBaseObjectScreenLocation();
            switch (axis) {
                case 'X': loc.SetRotateX(newAngle); break;
                case 'Y': loc.SetRotateY(newAngle); break;
                case 'Z': loc.SetRotateZ(newAngle); break;
            }
            loc.Reload();
            loc.Init();
            doneViaSet.insert(mm);
        }
    }

    // Loose models: original per-model rotation (rotate around own origin).
    // Members of frozen Sets are excluded so they don't rotate individually.
    for (Model* model : editableModels) {
        if (doneViaSet.count(model)) continue;
        if (!blockedSets.empty()) {
            ModelSet* s = setMgr.GetSetContaining(model->GetName());
            if (s != nullptr && blockedSets.count(s) != 0) continue;
        }
        auto& loc = model->GetBaseObjectScreenLocation();
        switch (axis) {
            case 'X': loc.SetRotateX(newAngle); break;
            case 'Y': loc.SetRotateY(newAngle); break;
            case 'Z': loc.SetRotateZ(newAngle); break;
        }
        loc.Reload();
        loc.Init();
    }

    xlights->GetOutputModelManager()->AddASAPWork(
        OutputModelManager::WORK_SCREEN_LOCATION_CHANGE,
        wxString::Format("BulkEditRotate%c", axis).ToStdString());

    if (!blockedSets.empty()) {
        wxString names;
        for (ModelSet* s : blockedSets) {
            if (!names.empty()) names += ", ";
            names += wxString::Format("'%s'", wxString(s->GetName()));
        }
        wxMessageBox(wxString::Format(_("Set %s was not rotated because it contains a locked or base show model."), names),
                     _("Bulk Edit Rotate"), wxOK | wxICON_INFORMATION, this);
    }
    if (!unsupportedModels.empty()) {
        wxMessageBox(
            wxString::Format(
                "Rotated %zu of %zu selected models.\n\n"
                "Skipped because their model type does not support rotation on the %c axis:\n%s\n"
                "Arches/CandyCane/Icicles only support X; Lines/PolyLines derive orientation from their endpoints.",
                editableModels.size(),
                editableModels.size() + unsupportedModels.size(),
                axis,
                formatSkippedNames(unsupportedModels)),
            "Bulk Edit Rotate", wxOK | wxICON_INFORMATION, this);
    }
}

// -- Model Set helpers --
//
// A Model Set is a persistent translation-only link between models. See
// plans/layout-group-move-lock.md. The right-click menu surfaces Set
// management; drag-time propagation lives in OnPreviewLeftDown/Up; the
// rest of the runtime API lives in ModelSetManager.

std::vector<Model*> LayoutPanel::GetSelectedModelsForSetActions() const
{
    std::vector<Model*> out;
    // Include models that have Selected() or GroupSelected() set on the
    // canvas. Cover both tree-selection and click-selection paths.
    for (auto* m : modelPreview->GetModels()) {
        if (m != nullptr && (m->Selected() || m->GroupSelected())) {
            // Skip submodels and ModelGroups - Sets only operate on real
            // top-level models.
            if (m->GetDisplayAs() == DisplayAsType::ModelGroup) continue;
            if (m->GetDisplayAs() == DisplayAsType::SubModel) continue;
            if (std::find(out.begin(), out.end(), m) == out.end()) {
                out.push_back(m);
            }
        }
    }
    return out;
}

void LayoutPanel::TranslateModelSet(ModelSet* s, float delta, float (BaseObject::*getter)(), void (BaseObject::*setter)(float))
{
    if (s == nullptr || delta == 0.0f) {
        return;
    }
    for (const auto& name : s->GetMembers()) {
        Model* mm = xlights->AllModels[name];
        if (mm != nullptr) {
            (mm->*setter)((mm->*getter)() + delta);
        }
    }
}

// Set-aware axis alignment used by the Align/Distribute handlers: a model
// in a Set drags its whole Set rigidly by its own delta (the first aligned
// member of a Set wins; later members are skipped so the Set only moves
// once). Sets containing a locked model are skipped entirely. Loose models
// move to the target individually as before.
bool LayoutPanel::AlignSetAware(Model* model, float target, float (BaseObject::*getter)(), void (BaseObject::*setter)(float), std::set<ModelSet*>& doneSets, std::set<ModelSet*>& blockedSets)
{
    ModelSet* s = xlights->AllModels.GetSetManager().GetSetContaining(model->GetName());
    if (s == nullptr) {
        (model->*setter)(target);
        return true;
    }
    if (doneSets.count(s) != 0 || blockedSets.count(s) != 0) {
        return false;
    }
    if (xlights->AllModels.IsModelSetFrozen(s)) {
        blockedSets.insert(s);
        return false;
    }
    doneSets.insert(s);
    TranslateModelSet(s, target - (model->*getter)(), getter, setter);
    return true;
}

void LayoutPanel::ReportBlockedSets(const std::set<ModelSet*>& blockedSets, const wxString& operation)
{
    if (blockedSets.empty()) {
        return;
    }
    wxString names;
    for (ModelSet* s : blockedSets) {
        if (!names.empty()) names += ", ";
        names += wxString::Format("'%s'", wxString(s->GetName()));
    }
    const wxString msg = blockedSets.size() == 1
        ? wxString::Format(_("Set %s was not moved because it contains a locked or base show model."), names)
        : wxString::Format(_("Sets %s were not moved because they contain a locked or base show model."), names);
    wxMessageBox(msg, operation, wxOK | wxICON_INFORMATION, this);
}

void LayoutPanel::AddModelSetOptionsToMenu(wxMenu& menu)
{
    auto selected = GetSelectedModelsForSetActions();
    if (selected.empty()) return;

    auto& setMgr = xlights->AllModels.GetSetManager();

    // Find which Sets the selection touches.
    std::vector<ModelSet*> touchedSets;
    int loose = 0;
    for (auto* m : selected) {
        ModelSet* s = setMgr.GetSetContaining(m->GetName());
        if (s == nullptr) {
            ++loose;
        } else if (std::find(touchedSets.begin(), touchedSets.end(), s) == touchedSets.end()) {
            touchedSets.push_back(s);
        }
    }

    if (touchedSets.empty()) {
        if (selected.size() >= 2) {
            // 2+ loose models - single action, keep it top-level.
            menu.AppendSeparator();
            menu.Append(ID_PREVIEW_MODEL_LINKASSET, _("Link as Set..."));
        }
        return;
    }

    if (touchedSets.size() == 1) {
        wxMenu* setMenu = new wxMenu();
        if (selected.size() >= 2 && loose > 0) {
            // Some are in this Set, some are loose - offer to add the loose ones.
            setMenu->Append(ID_PREVIEW_MODEL_ADDTOSET, _("Add Selected to Set"));
        }
        setMenu->Append(ID_PREVIEW_MODEL_REMOVEFROMSET, _("Remove from Set"));
        setMenu->Append(ID_PREVIEW_MODEL_RENAMESET, _("Rename..."));
        setMenu->Append(ID_PREVIEW_MODEL_MANAGESET, _("Manage..."));
        setMenu->Append(ID_PREVIEW_MODEL_DELETESET, _("Delete"));
        setMenu->Bind(wxEVT_MENU, &LayoutPanel::OnPreviewModelPopup, this);
        menu.AppendSeparator();
        menu.AppendSubMenu(setMenu, _("Set"));
    }
}

void LayoutPanel::CreateSetUndoPointOnce(bool& taken, const std::string& modelName)
{
    if (taken) return;
    taken = true;
    CreateUndoPoint("All", modelName);
}

void LayoutPanel::DoLinkAsSet()
{
    if (xlights->RefuseIfLayoutLocked(this)) {
        return;
    }
    auto selected = GetSelectedModelsForSetActions();
    if (selected.size() < 2) return;
    auto& setMgr = xlights->AllModels.GetSetManager();

    std::vector<std::string> names;
    names.reserve(selected.size());
    for (auto* m : selected) {
        names.push_back(m->GetName());
    }
    if (xlights->AllModels.ModelsMixBaseAndLocal(names)) {
        wxMessageBox(MixedBaseSetMessage(), _("Link as Set"), wxOK | wxICON_INFORMATION, this);
        return;
    }

    // Re-prompt on a name collision (keeping what the user typed) rather
    // than making them start the whole action over.
    std::string setName;
    wxString prompt = _("Name for the new Set:");
    wxString current = setMgr.SuggestName();
    while (true) {
        wxTextEntryDialog dlg(this, prompt, _("Link as Set"), current);
        OptimiseDialogPosition(&dlg);
        if (dlg.ShowModal() != wxID_OK) return;
        setName = dlg.GetValue().Trim(true).Trim(false).ToStdString();
        if (setName.empty()) {
            setName = setMgr.SuggestName();
        }
        if (setMgr.GetSetByName(setName) == nullptr) break;
        prompt = wxString::Format(_("A Set named '%s' already exists. Choose another name:"), wxString(setName));
        current = setName;
    }

    CreateUndoPoint("All", names.front());
    setMgr.CreateSet(names, setName);
    xlights->UnsavedRgbEffectsChanges = true;
    xlights->GetOutputModelManager()->AddASAPWork(
        OutputModelManager::WORK_RGBEFFECTS_CHANGE, "LayoutPanel::DoLinkAsSet");
}

void LayoutPanel::DoAddSelectedToSet(const std::string& setName)
{
    if (xlights->RefuseIfLayoutLocked(this)) {
        return;
    }
    auto selected = GetSelectedModelsForSetActions();
    if (selected.empty()) return;
    auto& setMgr = xlights->AllModels.GetSetManager();
    ModelSet* target = setMgr.GetSetByName(setName);
    if (target == nullptr) return;

    std::vector<std::string> combined = target->GetMembers();
    for (auto* m : selected) {
        combined.push_back(m->GetName());
    }
    if (xlights->AllModels.ModelsMixBaseAndLocal(combined)) {
        wxMessageBox(MixedBaseSetMessage(), _("Add to Set"), wxOK | wxICON_INFORMATION, this);
        return;
    }

    bool anyMoved = false;
    for (auto* m : selected) {
        ModelSet* existing = setMgr.GetSetContaining(m->GetName());
        if (existing == target) continue;
        if (existing != nullptr) {
            wxString prompt = wxString::Format(
                _("'%s' is already in Set '%s'. Move it to Set '%s'?"),
                wxString(m->GetName()), wxString(existing->GetName()), wxString(target->GetName()));
            if (wxMessageBox(prompt, _("Confirm Move"), wxYES_NO | wxICON_QUESTION, this) != wxYES) {
                continue;
            }
        }
        CreateSetUndoPointOnce(anyMoved, m->GetName());
        setMgr.AddMember(target, m->GetName());
    }
    if (anyMoved) {
        xlights->UnsavedRgbEffectsChanges = true;
        xlights->GetOutputModelManager()->AddASAPWork(
            OutputModelManager::WORK_RGBEFFECTS_CHANGE, "LayoutPanel::DoAddSelectedToSet");
    }
}

void LayoutPanel::DoRemoveSelectedFromSet()
{
    if (xlights->RefuseIfLayoutLocked(this)) {
        return;
    }
    auto selected = GetSelectedModelsForSetActions();
    if (selected.empty()) return;
    auto& setMgr = xlights->AllModels.GetSetManager();
    bool anyRemoved = false;
    for (auto* m : selected) {
        if (setMgr.GetSetContaining(m->GetName()) != nullptr) {
            CreateSetUndoPointOnce(anyRemoved, m->GetName());
            setMgr.RemoveMember(m->GetName());
        }
    }
    if (anyRemoved) {
        xlights->UnsavedRgbEffectsChanges = true;
        xlights->GetOutputModelManager()->AddASAPWork(
            OutputModelManager::WORK_RGBEFFECTS_CHANGE, "LayoutPanel::DoRemoveSelectedFromSet");
    }
}

void LayoutPanel::DoDeleteSet()
{
    if (xlights->RefuseIfLayoutLocked(this)) {
        return;
    }
    auto selected = GetSelectedModelsForSetActions();
    if (selected.empty()) return;
    auto& setMgr = xlights->AllModels.GetSetManager();
    ModelSet* s = nullptr;
    for (auto* m : selected) {
        s = setMgr.GetSetContaining(m->GetName());
        if (s != nullptr) break;
    }
    if (s == nullptr) return;
    wxString prompt = wxString::Format(_("Delete Set '%s'? Member models will not be affected."), wxString(s->GetName()));
    if (wxMessageBox(prompt, _("Confirm Delete"), wxYES_NO | wxICON_QUESTION, this) != wxYES) {
        return;
    }
    CreateUndoPoint("All", selected.front()->GetName());
    setMgr.DeleteSet(s);
    xlights->UnsavedRgbEffectsChanges = true;
    xlights->GetOutputModelManager()->AddASAPWork(
        OutputModelManager::WORK_RGBEFFECTS_CHANGE, "LayoutPanel::DoDeleteSet");
}

void LayoutPanel::DoRenameSet()
{
    if (xlights->RefuseIfLayoutLocked(this)) {
        return;
    }
    auto selected = GetSelectedModelsForSetActions();
    if (selected.empty()) return;
    auto& setMgr = xlights->AllModels.GetSetManager();
    ModelSet* s = nullptr;
    for (auto* m : selected) {
        s = setMgr.GetSetContaining(m->GetName());
        if (s != nullptr) break;
    }
    if (s == nullptr) return;

    // Re-prompt on a name collision (keeping what the user typed) rather
    // than making them start over.
    wxString prompt = _("New Set name:");
    wxString current = s->GetName();
    bool undoTaken = false;
    while (true) {
        wxTextEntryDialog dlg(this, prompt, _("Rename Set"), current);
        OptimiseDialogPosition(&dlg);
        if (dlg.ShowModal() != wxID_OK) return;
        std::string newName = dlg.GetValue().Trim(true).Trim(false).ToStdString();
        if (newName.empty() || newName == s->GetName()) return;
        // Check availability before snapshotting: RenameSet leaves the Set
        // untouched on a collision, and re-prompting then cancelling would
        // otherwise strand an undo step that reverts nothing.
        if (setMgr.GetSetByName(newName) == nullptr) {
            CreateSetUndoPointOnce(undoTaken, selected.front()->GetName());
        }
        if (setMgr.RenameSet(s, newName)) break;
        prompt = wxString::Format(_("A Set named '%s' already exists. Choose another name:"), wxString(newName));
        current = newName;
    }
    xlights->UnsavedRgbEffectsChanges = true;
    xlights->GetOutputModelManager()->AddASAPWork(
        OutputModelManager::WORK_RGBEFFECTS_CHANGE, "LayoutPanel::DoRenameSet");
}

namespace {
// Checkbox-list dialog with realtime filtering for Model Set membership.
class ManageSetDialog : public wxDialog {
public:
    ManageSetDialog(wxWindow* parent, const wxString& setName,
                    const std::vector<std::string>& candidates,
                    const std::vector<wxString>& labels,
                    const std::set<std::string>& initialChecked,
                    std::function<bool(const std::string&)> nameAvailable) :
        wxDialog(parent, wxID_ANY, _("Manage Set"), wxDefaultPosition, wxDefaultSize,
                 wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
        _candidates(candidates),
        _labels(labels),
        _checked(initialChecked),
        _originalName(setName.ToStdString()),
        _nameAvailable(std::move(nameAvailable))
    {
        auto* sizer = new wxBoxSizer(wxVERTICAL);
        const int margin = FromDIP(12);
        const int gap = FromDIP(8);
        auto* nameSizer = new wxBoxSizer(wxHORIZONTAL);
        nameSizer->Add(new wxStaticText(this, wxID_ANY, _("Name:")), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
        _name = new wxTextCtrl(this, wxID_ANY, setName);
        nameSizer->Add(_name, 1, wxEXPAND);
        sizer->Add(nameSizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
        sizer->Add(new wxStaticText(this, wxID_ANY,
                                    _("Checked models are members of this Set.\nCheck to add, uncheck to remove.")),
                   0, wxLEFT | wxRIGHT | wxTOP, margin);
        sizer->AddSpacer(gap);
        _filter = new wxSearchCtrl(this, wxID_ANY);
        _filter->ShowCancelButton(true);
        _filter->SetDescriptiveText(_("Filter models"));
        _filter->SetToolTip(wxFilterQuery::Hint());
        sizer->Add(_filter, 0, wxEXPAND | wxLEFT | wxRIGHT, margin);
        sizer->AddSpacer(gap);
        _list = new wxCheckListBox(this, wxID_ANY);
        _list->SetMinSize(FromDIP(wxSize(300, 160)));
        sizer->Add(_list, 1, wxEXPAND | wxLEFT | wxRIGHT, margin);
        sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, gap);
        SetSizerAndFit(sizer);
        wxSize size = FromDIP(wxSize(450, 600));
        size.DecTo(wxDisplay(this).GetClientArea().GetSize());
        SetSize(size);

        _filter->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { Rebuild(); });
        _filter->Bind(wxEVT_SEARCHCTRL_CANCEL_BTN, [this](wxCommandEvent&) { _filter->Clear(); });
        _list->Bind(wxEVT_CHECKLISTBOX, [this](wxCommandEvent& e) {
            int idx = e.GetInt();
            if (idx >= 0 && idx < (int)_visible.size()) {
                if (_list->IsChecked(idx)) {
                    _checked.insert(_visible[idx]);
                } else {
                    _checked.erase(_visible[idx]);
                }
            }
        });
        // Validate the name on OK so a collision keeps the dialog open for
        // an in-place fix instead of discarding the user's work.
        Bind(wxEVT_BUTTON, [this](wxCommandEvent& e) {
            const std::string n = GetSetName();
            if (!n.empty() && n != _originalName && _nameAvailable && !_nameAvailable(n)) {
                wxMessageBox(wxString::Format(_("A Set named '%s' already exists. Choose another name."), n),
                             _("Manage Set"), wxOK | wxICON_WARNING, this);
                _name->SetFocus();
                _name->SelectAll();
                return;
            }
            e.Skip();
        }, wxID_OK);
        Rebuild();
    }

    const std::set<std::string>& GetChecked() const { return _checked; }
    std::string GetSetName() const { return _name->GetValue().Trim(true).Trim(false).ToStdString(); }

private:
    void Rebuild() {
        const wxFilterQuery query(_filter->GetValue());
        _list->Freeze();
        _list->Clear();
        _visible.clear();
        for (size_t i = 0; i < _candidates.size(); ++i) {
            if (!query.Matches(_labels[i])) continue;
            int pos = _list->Append(_labels[i]);
            _visible.push_back(_candidates[i]);
            if (_checked.count(_candidates[i]) != 0) {
                _list->Check(pos);
            }
        }
        _list->Thaw();
    }

    std::vector<std::string> _candidates;
    std::vector<wxString> _labels;
    std::set<std::string> _checked;
    std::vector<std::string> _visible;
    std::string _originalName;
    std::function<bool(const std::string&)> _nameAvailable;
    wxSearchCtrl* _filter = nullptr;
    wxCheckListBox* _list = nullptr;
    wxTextCtrl* _name = nullptr;
};
} // namespace

void LayoutPanel::DoManageSet()
{
    if (xlights->RefuseIfLayoutLocked(this)) {
        return;
    }
    auto selected = GetSelectedModelsForSetActions();
    if (selected.empty()) return;
    auto& setMgr = xlights->AllModels.GetSetManager();
    ModelSet* s = nullptr;
    for (auto* m : selected) {
        s = setMgr.GetSetContaining(m->GetName());
        if (s != nullptr) break;
    }
    if (s == nullptr) return;

    // Checkbox list: current members first (checked), then the remaining
    // models, each section alphabetized. Checking adds, unchecking removes.
    std::vector<std::string> members;
    std::vector<std::string> nonMembers;
    for (const auto& it : xlights->AllModels) {
        Model* m = it.second;
        if (m == nullptr) continue;
        if (m->GetDisplayAs() == DisplayAsType::ModelGroup) continue;
        if (m->GetDisplayAs() == DisplayAsType::SubModel) continue;
        if (setMgr.GetSetContaining(m->GetName()) == s) {
            members.push_back(m->GetName());
        } else {
            nonMembers.push_back(m->GetName());
        }
    }
    // Only offer models that could legally join: base-folder and local
    // models can't share a Set.
    bool anyBase = false;
    bool anyLocal = false;
    for (const auto& n : members) {
        Model* m = xlights->AllModels[n];
        if (m == nullptr) continue;
        (m->IsFromBase() ? anyBase : anyLocal) = true;
    }
    nonMembers.erase(std::remove_if(nonMembers.begin(), nonMembers.end(),
                                    [&](const std::string& n) {
                                        Model* m = xlights->AllModels[n];
                                        return m != nullptr && (m->IsFromBase() ? anyLocal : anyBase);
                                    }),
                     nonMembers.end());
    std::sort(members.begin(), members.end());
    std::sort(nonMembers.begin(), nonMembers.end());

    std::vector<std::string> candidates = members;
    candidates.insert(candidates.end(), nonMembers.begin(), nonMembers.end());

    std::vector<wxString> labels;
    std::set<std::string> initialChecked;
    labels.reserve(candidates.size());
    for (const auto& name : candidates) {
        wxString label = name;
        // Show foreign-Set membership so the user knows checking it will
        // move the model out of its current Set.
        ModelSet* owner = setMgr.GetSetContaining(name);
        if (owner != nullptr && owner != s) {
            label += wxString::Format(_(" (in Set '%s')"), wxString(owner->GetName()));
        }
        labels.push_back(label);
        if (owner == s) {
            initialChecked.insert(name);
        }
    }

    ManageSetDialog dlg(this, s->GetName(), candidates, labels, initialChecked,
                        [&setMgr, s](const std::string& n) {
                            ModelSet* existing = setMgr.GetSetByName(n);
                            return existing == nullptr || existing == s;
                        });
    OptimiseDialogPosition(&dlg);
    if (dlg.ShowModal() != wxID_OK) return;

    const std::set<std::string>& finalMembers = dlg.GetChecked();

    const std::string undoAnchor = selected.front()->GetName();
    bool undoTaken = false;

    if (finalMembers.size() < 2) {
        if (wxMessageBox(wxString::Format(_("A Set needs at least 2 members. Delete Set '%s' instead?"), wxString(s->GetName())),
                         _("Manage Set"), wxYES_NO | wxICON_QUESTION, this) == wxYES) {
            CreateSetUndoPointOnce(undoTaken, undoAnchor);
            setMgr.DeleteSet(s);
            xlights->UnsavedRgbEffectsChanges = true;
            xlights->GetOutputModelManager()->AddASAPWork(
                OutputModelManager::WORK_RGBEFFECTS_CHANGE, "LayoutPanel::DoManageSet");
        }
        return;
    }

    bool changed = false;

    // Apply a rename typed into the dialog's name field.
    const std::string newName = dlg.GetSetName();
    if (!newName.empty() && newName != s->GetName()) {
        if (setMgr.GetSetByName(newName) == nullptr) {
            CreateSetUndoPointOnce(undoTaken, undoAnchor);
        }
        if (setMgr.RenameSet(s, newName)) {
            changed = true;
        } else {
            wxMessageBox(wxString::Format(_("A Set named '%s' already exists. Name unchanged."), wxString(newName)),
                         _("Manage Set"), wxOK | wxICON_WARNING, this);
        }
    }

    // Adds first so membership never dips below 2 mid-stream (RemoveMember
    // auto-deletes Sets that fall under 2 members).
    for (const auto& name : finalMembers) {
        if (s->HasMember(name)) continue;
        ModelSet* owner = setMgr.GetSetContaining(name);
        if (owner != nullptr && owner != s) {
            wxString prompt = wxString::Format(
                _("'%s' is already in Set '%s'. Move it to Set '%s'?"),
                name, owner->GetName(), s->GetName());
            if (wxMessageBox(prompt, _("Confirm Move"), wxYES_NO | wxICON_QUESTION, this) != wxYES) {
                continue;
            }
        }
        CreateSetUndoPointOnce(undoTaken, undoAnchor);
        setMgr.AddMember(s, name);
        changed = true;
    }

    // Then removals.
    std::vector<std::string> toRemove;
    for (const auto& name : s->GetMembers()) {
        if (finalMembers.count(name) == 0) {
            toRemove.push_back(name);
        }
    }
    for (const auto& name : toRemove) {
        CreateSetUndoPointOnce(undoTaken, undoAnchor);
        setMgr.RemoveMember(name);
        changed = true;
    }

    if (changed) {
        xlights->UnsavedRgbEffectsChanges = true;
        xlights->GetOutputModelManager()->AddASAPWork(
            OutputModelManager::WORK_RGBEFFECTS_CHANGE, "LayoutPanel::DoManageSet");
    }
}

void LayoutPanel::BulkEditPixelStyle() {
    std::vector<Model*> modelsToEdit = GetSelectedModelsForEdit();
    // remember the selected models
    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    int style = 3;
    for (Model* model: modelsToEdit) {
        if (model != nullptr) {
            style = std::min(model->GetTransparency(), style);
        }
    }

    static const char *PIXEL_STYLES_VALUES[] = {"Square", "Smooth", "Solid Circle", "Blended Circle"};
    static wxArrayString PIXEL_STYLES(4, PIXEL_STYLES_VALUES);
    wxSingleChoiceDialog dlg(this, "Choose the Pixel Style",  "Pixel Style", PIXEL_STYLES);
    dlg.SetSelection(style);
    OptimiseDialogPosition(&dlg);
    if (dlg.ShowModal() == wxID_OK) {
        style = dlg.GetSelection();
        for (Model* model: modelsToEdit) {
            model->SetPixelStyle((Model::PIXEL_STYLE)style);
        }

        // see comment in BulkEditActive()
        xlights->GetOutputModelManager()->ClearSelectedModel();
        xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_RELOAD_ALLMODELS, "BulkEditPixelStyle");
        // reselect all the models
        ReselectTreeModels(selectedModelPaths);
    }
}

void LayoutPanel::BulkEditTransparency() {
    std::vector<Model*> modelsToEdit = GetSelectedModelsForEdit();
    // remember the selected models
    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    int trans = 100;
    for (Model* model: modelsToEdit) {
        if (model != nullptr) {
            trans = std::min(model->GetTransparency(), trans);
        }
    }
    wxNumberEntryDialog dlg(this, "Choose the transparency",  "Transparency:", "Transparency", trans, 0, 100);
    OptimiseDialogPosition(&dlg);
    if (dlg.ShowModal() == wxID_OK) {
        trans = dlg.GetValue();
        for (Model* model: modelsToEdit) {
            model->SetTransparency(trans);
        }

        // see comment in BulkEditActive()
        xlights->GetOutputModelManager()->ClearSelectedModel();
        xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_RELOAD_ALLMODELS, "BulkEditTransparency");
        // reselect all the models
        ReselectTreeModels(selectedModelPaths);
    }
}

void LayoutPanel::BulkEditBlackTranparency() {
    std::vector<Model*> modelsToEdit = GetSelectedModelsForEdit();
    // remember the selected models
    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    int trans = 100;
    for (Model* model: modelsToEdit) {
        if (model != nullptr) {
            trans = std::min(model->GetBlackTransparency(), trans);
        }
    }
    wxNumberEntryDialog dlg(this, "Choose the black transparency",  "Black Transparency:", "Black Transparency", trans, 0, 100);
    OptimiseDialogPosition(&dlg);
    if (dlg.ShowModal() == wxID_OK) {
        trans = dlg.GetValue();
        for (Model* model: modelsToEdit) {
            model->SetBlackTransparency(trans);
        }

        // see comment in BulkEditActive()
        xlights->GetOutputModelManager()->ClearSelectedModel();
        xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_RELOAD_ALLMODELS, "BulkEditBlackTranparency");
        // reselect all the models
        ReselectTreeModels(selectedModelPaths);
    }
}

void LayoutPanel::BulkEditShadowModelFor()
{
    std::vector<Model*> modelsToEdit = GetSelectedModelsForEdit();
    // remember the selected models
    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    wxArrayString choices;
    choices.Add("");

    for (size_t i = 0; i < modelPreview->GetModels().size(); i++) {
        if (modelPreview->GetModels()[i]->GetName() != selectedBaseObject->GetName()) {
            choices.Add(modelPreview->GetModels()[i]->GetName());
        }
    }

    wxSingleChoiceDialog dlg(this, "", "Select the model to shadow.", choices);
    dlg.SetSelection(0);
    OptimiseDialogPosition(&dlg);

    if (dlg.ShowModal() == wxID_OK) {
        for (Model* model : modelsToEdit) {
            model->SetShadowModelFor(dlg.GetStringSelection());
        }

        // see comment in BulkEditActive()
        xlights->GetOutputModelManager()->ClearSelectedModel();
        xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_RELOAD_ALLMODELS, "BulkEditBlackShadowModelFor");
        // reselect all the models
        ReselectTreeModels(selectedModelPaths);
    }
}

void LayoutPanel::BulkEditTagColour()
{
    std::vector<Model*> modelsToEdit = GetSelectedModelsForEdit();
    // remember the selected models
    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    xlColor xlColour = xlBLACK;
    for (Model* model: modelsToEdit) {
        if (model != nullptr) {
            xlColour = model->GetTagColour();
            if (xlColour != xlBLACK) {
                break;
            }
        }
    }

    auto const& [res, color] = xlColourData::INSTANCE.ShowColorDialog(this, xlColorToWxColour(xlColour));
    if (res == wxID_OK) {
        xlColour = wxColourToXlColor(color);

        for (Model* model: modelsToEdit) {
            model->SetTagColour(xlColour);
        }

        // see comment in BulkEditActive()
        xlights->GetOutputModelManager()->ClearSelectedModel();
        xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_RELOAD_ALLMODELS, "BulkEditTagColour");

        // reselect all the models
        ReselectTreeModels(selectedModelPaths);
    }
}

void LayoutPanel::BulkEditGroupTagColor()
{
    auto const& [res, color] = xlColourData::INSTANCE.ShowColorDialog(this, *wxBLACK);
    if (res == wxID_OK) {
        xlColor xlC = wxColourToXlColor(color);

        for (const auto& item : selectedTreeGroups) {
            Model* model = GetModelFromTreeItem(item);
            model->SetTagColour(xlC);
        }
    }
}

void LayoutPanel::BulkEditControllerPreview()
{
    std::vector<Model*> modelsToEdit = GetSelectedModelsForEdit();

    // remember the selected models
    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    // get the first preview
    std::string p = "";
    for (Model* model: modelsToEdit) {
        if (model != nullptr) {
            p = model->GetLayoutGroup();
            if (p != "") break;
        }
    }

    auto groupList = Model::GetLayoutGroups(xlights->AllModels);
    wxArrayString choices;
    for (const auto& g : groupList) choices.push_back(g);
    int sel = 0;
    int j = 0;
    for (const auto& it : groupList)
    {
        if (it == p) {
            sel = j;
            break;
        }
        j++;
    }
    wxSingleChoiceDialog dlg(this, "Preview", "Preview", choices);
    dlg.SetSelection(sel);
    OptimiseDialogPosition(&dlg);
    if (dlg.ShowModal() == wxID_OK)
    {
        for (Model* model : modelsToEdit) {
            if (model != nullptr) {
                model->SetLayoutGroup(dlg.GetStringSelection().ToStdString());
            }
        }

        // see comment in BulkEditActive()
        xlights->GetOutputModelManager()->ClearSelectedModel();
        xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_RELOAD_ALLMODELS, "BulkEditControllerPreview");

        // reselect all the models
        ReselectTreeModels(selectedModelPaths);

        RenderLayout();
    }
}

void LayoutPanel::BulkEditGroupControllerPreview() {
    auto groupList = Model::GetLayoutGroups(xlights->AllModels);
    wxArrayString choices;
    for (const auto& g : groupList) choices.push_back(g);
    int sel = 0;
    wxSingleChoiceDialog dlg(this, "Preview", "Preview", choices);
    dlg.SetSelection(sel);
    OptimiseDialogPosition(&dlg);
    if (dlg.ShowModal() == wxID_OK) {
        for (const auto& item : selectedTreeGroups) {
            Model* model = GetModelFromTreeItem(item);
            model->SetLayoutGroup(dlg.GetStringSelection().ToStdString());
        }
        xlights->GetOutputModelManager()->ClearSelectedModel();
        xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_RELOAD_ALLMODELS, "BulkEditGroupControllerPreview");
        RenderLayout();
    }
}

void LayoutPanel::CreateModelGroupFromSelected()
{
    wxTextEntryDialog dlg(this, "Enter name for new group", "Enter name for new group");
    OptimiseDialogPosition(&dlg);
    if (dlg.ShowModal() == wxID_OK) {
        wxString name = wxString(Model::SafeModelName(dlg.GetValue().ToStdString()));
        while (xlights->AllModels.GetModel(name.ToStdString()) != nullptr || name.IsEmpty()) {
            wxTextEntryDialog dlg2(this, "Model of name '" + name + "' already exists. Enter name for new group", "Enter name for new group");
            OptimiseDialogPosition(&dlg2);
            if (dlg2.ShowModal() == wxID_OK) {
                name = wxString(Model::SafeModelName(dlg2.GetValue().ToStdString()));
            }
            else {
                return;
            }
        }

        wxArrayString newGroupModels;

        // save selections so they can be added after create/reload
        // add selected groups
        for (const auto& group : selectedTreeGroups) {
            newGroupModels.Add(GetModelNameFromTreeItem(group));
        }

        // add selected models
        for (const auto& model : selectedTreeModels) {
            newGroupModels.Add(GetModelNameFromTreeItem(model));
        }

        // add selected submodels
        for (const auto& submodel : selectedTreeSubModels) {
            ModelTreeData *submodelData = (ModelTreeData*)ActiveModelTree()->GetItemData(submodel);
            Model* subModel = ((submodelData != nullptr) ? submodelData->GetModel() : nullptr);

            if (subModel != nullptr) {
                newGroupModels.Add(subModel->GetFullName());
            }
        }

        wxString grp = currentLayoutGroup == "All Models" ? "Unassigned" : currentLayoutGroup;

        // Create the model group directly using setters
        ModelGroup* newGroup = new ModelGroup(xlights->AllModels);
        newGroup->SetName(name.ToStdString());
        newGroup->SetLayout("minimalGrid");
        newGroup->SetGridSize(400);
        newGroup->SetLayoutGroup(grp.ToStdString());

        // create group and reload before adding selected models. prior models were added before create and I was seeing frequent
        // crashes in Render() with invalid model pointers especially with mixed selections (groups, submodels & models)
        if (!xlights->AbortRender()) {
            delete newGroup;
            return;
        }
        xlights->AllModels.AddModel(newGroup);
        xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_RELOAD_ALLMODELS, "CreateModelGroupFromSelected");

        // now add the group models to the already created group
        std::vector<std::string> modelsList;
        for (const auto& m : newGroupModels) {
            modelsList.push_back(m.ToStdString());
        }
        newGroup->SetModels(modelsList);

        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                      OutputModelManager::WORK_RELOAD_ALLMODELS, "CreateModelGroupFromSelected", nullptr, nullptr, name.ToStdString());

        // we don't needs these, when group is selected after work is finished OnSelectionChange is fired and takes care of these
        //xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_RELOAD_PROPERTYGRID, "CreateModelGroupFromSelected", nullptr, nullptr, name.ToStdString());
        //xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "CreateModelGroupFromSelected", nullptr, nullptr, name.ToStdString());
    }
}

void LayoutPanel::AddSelectedToExistingGroups() {
    if (xlights->RefuseIfLayoutLocked(this)) {
        return;
    }

    wxArrayString selectedModels;

    // add selected groups
    for (const auto& group : selectedTreeGroups) {
        selectedModels.Add(GetModelNameFromTreeItem(group));
    }

    // add selected models
    for (const auto& model : selectedTreeModels) {
        selectedModels.Add(GetModelNameFromTreeItem(model));
    }

    // add selected submodels
    for (const auto& submodel : selectedTreeSubModels) {
        ModelTreeData *submodelData = (ModelTreeData*)ActiveModelTree()->GetItemData(submodel);
        Model* subModel = ((submodelData != nullptr) ? submodelData->GetModel() : nullptr);

        if (subModel != nullptr) {
            selectedModels.Add(subModel->GetFullName());
        }
    }

    wxArrayString choices;

    for (const auto& it : xlights->AllModels) {
        // Don't add selected groups to choices
        if (it.second->GetDisplayAs() == DisplayAsType::ModelGroup && selectedModels.Index(it.second->GetName()) == -1) {
            choices.Add(it.second->GetName());
        }
    }

    // User has selected all available groups, let them know and bail
    if (choices.size() == 0) {
        std::string userMsg = "You have selected all available groups, there must be at least one group that is not selected and available to add selections to.";
        wxMessageDialog msgDlg(this, userMsg, "No Available Groups To Add To", wxOK | wxCENTRE);
        msgDlg.ShowModal();
        return;
    }

    // Filterable picker - group lists get long. Groups you have already ticked
    // stay visible when you change the filter, so you can search, tick, search
    // again and tick more without losing your earlier choices.
    CheckboxSelectDialog dlg(this, _("Add to Groups"), choices, wxArrayString(), _("Add the selected models to these groups:"));
    OptimiseDialogPosition(&dlg);

    std::string selectgroupName;
    bool reload = false;

    if (dlg.ShowModal() == wxID_OK) {
        xlights->AbortRender();
        for (auto const& groupNameStr : dlg.GetSelectedItems()) {
            std::string groupName = groupNameStr.ToStdString();

            Model* addToGroupModel = xlights->GetModel(groupName);

            if (addToGroupModel != nullptr && addToGroupModel->GetDisplayAs() == DisplayAsType::ModelGroup) {
                ModelGroup* addToGroup = dynamic_cast<ModelGroup*>(addToGroupModel);
                
                if (addToGroup != nullptr) {
                    // Get current model names in the group
                    const std::vector<std::string>& groupModelNames = addToGroup->ModelNames();
                    
                    // Build a new list with existing models plus selected models
                    std::vector<std::string> updatedModelNames(groupModelNames);
                    bool groupChanged = false;
                    
                    for (const auto& selModel : selectedModels) {
                        std::string modelNameStr = selModel.ToStdString();
                        // only add if model doesn't already exist in group
                        if (std::find(updatedModelNames.begin(), updatedModelNames.end(), modelNameStr) == updatedModelNames.end()) {
                            groupChanged = true;
                            updatedModelNames.push_back(modelNameStr);
                        }
                    }

                    if (groupChanged) {
                        // Set the updated model list - this will update the internal state
                        addToGroup->SetModels(updatedModelNames);
                        
                        reload = true;
                        selectgroupName = groupName;
                    }
                }
            }
        }

        if (reload) {
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                          OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                                                          OutputModelManager::WORK_RELOAD_ALLMODELS, "LayoutPanel::AddSelectedToExistingGroups", nullptr, nullptr, selectgroupName);
        }
    }
}


void LayoutPanel::RemoveSelectedFromExistingGroups() {

    std::string selectedModel = this->selectedBaseObject->name;
    Model* sourceModel = xlights->GetModel(selectedModel);
    if (sourceModel != nullptr) {
        auto inModelGroups = sourceModel->GetModelManager().GetGroupsContainingModel(sourceModel);
        if (!inModelGroups.empty()) {
            wxArrayString choices;
            for (const auto& it : inModelGroups) {
                choices.Add(it);
            }
            // Same filterable picker as the add-to-groups path above.
            CheckboxSelectDialog dlg(this, _("Remove from Groups"), choices, wxArrayString(),
                                     wxString::Format(_("Remove \"%s\" from these groups:"), wxString(selectedModel)));
            OptimiseDialogPosition(&dlg);

            bool reload = false;
            if (dlg.ShowModal() == wxID_OK) {
                xlights->AbortRender();
                for (auto const& groupNameStr : dlg.GetSelectedItems()) {
                    std::string groupName = groupNameStr.ToStdString();
                    Model* grp = xlights->GetModel(groupName);
                    if (grp != nullptr && grp->GetDisplayAs() == DisplayAsType::ModelGroup) {
                        ModelGroup* modelGroup = dynamic_cast<ModelGroup*>(grp);

                        if (modelGroup != nullptr) {
                            // Get current model names in the group
                            const std::vector<std::string>& groupModelNames = modelGroup->ModelNames();

                            // Build a new list with the selected model, and any of its
                            // submodels (stored as "ModelName/SubModelName"), removed
                            const std::string submodelPrefix = selectedModel + "/";
                            std::vector<std::string> updatedModelNames;
                            bool groupChanged = false;

                            for (const auto& modelName : groupModelNames) {
                                if (modelName != selectedModel && !modelName.starts_with(submodelPrefix)) {
                                    updatedModelNames.push_back(modelName);
                                } else {
                                    groupChanged = true;
                                }
                            }

                            if (groupChanged) {
                                // Set the updated model list - this will update the internal state
                                modelGroup->SetModels(updatedModelNames);
                                reload = true;
                            }
                        }
                    }
                }
            }

            if (reload) {
                xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                              OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                                                              OutputModelManager::WORK_RELOAD_ALLMODELS, "LayoutPanel::RemoveSelectedFromExistingGroups", nullptr, nullptr, selectedModel);
            }
        }
    }
}

static constexpr const char* BACKGROUND_IMAGE_WILDCARD = "Image files|*.png;*.bmp;*.jpg;*.gif;*.jpeg"
                                                         ";*.webp"
                                                         "|All files (*.*)|*.*";

class xlImageProperty : public wxImageFileProperty {
public:
    xlImageProperty(const wxString& label,
                    const wxString& name,
                    const wxString& value,
                    const wxImage* img) :
        wxImageFileProperty(label, name, ""), lastFileName(value)
    {
        SetAttribute(wxPG_FILE_WILDCARD, BACKGROUND_IMAGE_WILDCARD);
        SetValueFromString(value);
        if (img != nullptr) {
            setImage(*img);
        }
    }
    virtual ~xlImageProperty() {}

    virtual void OnSetValue() override {
        wxFileProperty::OnSetValue();
        wxFileName fn = GetFileName();
        ObtainAccessToURL(fn.GetFullPath());
        if (fn != lastFileName) {
            lastFileName = fn;
            if (FileExists(fn)) {
                setImage(wxImage(fn.GetFullPath()));
            } else {
                setImage(wxImage());
            }
        }
    }
    
    void setImage(const wxImage &img) {
#if (wxRELEASE_NUMBER > 6) || (wxMINOR_VERSION >= 2)
        m_image = img;
#else
        if (img.IsOk()) {
            m_pImage = new wxImage(img);
        } else {
            delete m_pImage;
            m_pImage = nullptr;
        }
#endif
    }

private:
    wxFileName lastFileName;
};

void LayoutPanel::UnSelectModelsOnly()
{
    if (dynamic_cast<Model*>(selectedBaseObject) != nullptr) {
        selectedBaseObject = nullptr;
        _propertyAdapter.reset();
        selectionLatched = false;
    }
    if (dynamic_cast<Model*>(highlightedBaseObject) != nullptr) {
        highlightedBaseObject = nullptr;
    }
    selectedPrimaryTreeItem = nullptr;
    selectedTreeGroups.clear();
    selectedTreeModels.clear();
    selectedTreeSubModels.clear();
    _selectionHiddenByFilter.clear();
    // Not through HandleSelectionChanged, which would clear the view objects as well.
    _ignoreTreeSelection = true;
    ActiveModelTree()->UnselectAll();
    _ignoreTreeSelection = false;

    for (const auto& m : modelPreview->GetModels()) {
        if (m == nullptr || (!xlights->AllModels.IsModelValid(m) && m != _newModel)) {
            continue;
        }
        m->Selected(false);
        m->Highlighted(false);
        m->GroupSelected(false);
        m->SelectHandle();
        m->GetBaseObjectScreenLocation().SetActiveHandle(std::nullopt);
        for (const auto& sm : m->GetSubModels()) {
            sm->Selected(false);
            sm->Highlighted(false);
            sm->GroupSelected(false);
        }
    }
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::UnSelectModelsOnly");
}

void LayoutPanel::UnSelectAllModels(bool addBkgProps)
{

    wxStopWatch sw;

    highlightedBaseObject = nullptr;
    selectedBaseObject = nullptr;
    _propertyAdapter.reset();
    selectionLatched = false;
    selectedPrimaryTreeItem = nullptr;
    selectedTreeGroups.clear();
    selectedTreeModels.clear();
    selectedTreeSubModels.clear();
    _selectionHiddenByFilter.clear();

    // process all models
    for (const auto& m : modelPreview->GetModels()) {
        if (!xlights->AllModels.IsModelValid(m) && m != _newModel) {
            spdlog::error("Really strange ... unselect all models returned an invalid model pointer");
        }
        else {
            xlights->AddTraceMessage("LayoutPanel::UnSelectAllModels Model " + m->GetName());
            if (m != nullptr) {
                m->Selected(false);
                m->Highlighted(false);
                m->GroupSelected(false);
                m->NotOnController = false;
                m->SelectHandle();
                m->GetBaseObjectScreenLocation().SetActiveHandle(std::nullopt);

                for (const auto& sm : m->GetSubModels()) {
                    sm->Selected(false);
                    sm->Highlighted(false);
                    sm->GroupSelected(false);
                }
            }
            else {
                spdlog::error("Really strange ... unselect all models returned a null model pointer");
            }
        }
    }

    // process all view objects
    for (const auto& it : xlights->AllObjects) {
        ViewObject* view_object = it.second;
        xlights->AddTraceMessage("LayoutPanel::UnSelectAllModels Object " + view_object->GetName());
        if (view_object != nullptr) {
            view_object->Selected(false);
            view_object->Highlighted(false);
            view_object->GroupSelected(false);
            view_object->SelectHandle();
            view_object->GetBaseObjectScreenLocation().SetActiveHandle(std::nullopt);
        }
        else {
            spdlog::error("Really strange ... unselect all models returned a null view object pointer");
        }
    }

    // The Controllers page's "models on this controller" yellow highlight is
    // driven by the controller/port tree selection, not by this function's
    // model-selection bookkeeping. A model click/drag in the preview while
    // that page is active still routes through here (via the Models tree's
    // selection-changed handlers), so clearing unconditionally would wipe the
    // highlight as a side effect of moving a model - see ControllerListPanel::
    // UpdatePreviewHighlights/ClearPreviewHighlights for the real owners.
    if (CurrentObjectsPage() != ObjectsPage::Controllers) {
        modelPreview->ClearPortStringHighlights();
    }
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::UnselectAllModels");

    if (!updatingProperty && addBkgProps) {
        showBackgroundProperties();
    }

    if (sw.Time() > 500)
        spdlog::debug("        LayoutPanel::UnSelectAllModels took {}ms", sw.Time());
}

void LayoutPanel::ShowSettingsPropGrid()
{
    if (SettingsPaneContainer == nullptr) return;
    // The Controllers page owns its pane. Without this, dragging a controller
    // box queues WORK_RELOAD_PROPERTYGRID -> resetPropertyGrid -> SetupPropGrid
    // -> here, which swaps the controller properties out mid-drag and leaves no
    // way back short of changing tabs. ShowPropGrid and showBackgroundProperties
    // already guard; this one was the hole.
    if (CurrentObjectsPage() == ObjectsPage::Controllers) return;
    wxSizer* s = SettingsPaneContainer->GetSizer();
    s->Hide(ModelGroupWindow);
    s->Hide(controllerProps);
    s->Show(propertyEditor);
    SettingsPaneContainer->Layout();
}

void LayoutPanel::ShowLoadingOverlay(const wxString& message)
{
    if (_loadingOverlay == nullptr) {
        _loadingOverlay = new wxPanel(this, wxID_ANY);
        _loadingOverlayLabel = new wxStaticText(_loadingOverlay, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxALIGN_CENTRE_HORIZONTAL);
        wxFont f = _loadingOverlayLabel->GetFont();
        f.MakeBold();
        f.SetPointSize(f.GetPointSize() + 2);
        _loadingOverlayLabel->SetFont(f);
        wxBoxSizer* vs = new wxBoxSizer(wxVERTICAL);
        vs->AddStretchSpacer(1);
        vs->Add(_loadingOverlayLabel, 0, wxALIGN_CENTER_HORIZONTAL | wxALL, 6);
        vs->AddStretchSpacer(1);
        _loadingOverlay->SetSizer(vs);
    }
    _loadingOverlay->SetBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW));
    _loadingOverlayLabel->SetLabel(message);
    _loadingOverlay->SetSize(GetClientSize());
    _loadingOverlay->Layout();
    _loadingOverlay->Raise();
    _loadingOverlay->Show();
    // Force an immediate synchronous paint so the message is actually on
    // screen before the (long, non-yielding) show-load work below runs -
    // a normal Show()/Refresh() would just queue a paint event that never
    // gets a chance to run until that work finishes.
    _loadingOverlay->Update();
}

void LayoutPanel::HideLoadingOverlay()
{
    if (_loadingOverlay != nullptr) {
        _loadingOverlay->Hide();
        QueueStartHintsUpdate();
    }
}

void LayoutPanel::CreateStartCard()
{
    _startCard = new wxScrolledWindow(PreviewGLPanel, wxID_ANY);
    _startCard->Hide();
    _startCard->SetScrollRate(FromDIP(10), FromDIP(10));
    _startCard->SetMinSize(wxSize(1, 1));
    // Black like the empty preview it stands in for, in light and dark mode.
    _startCard->SetOwnBackgroundColour(*wxBLACK);

    wxPanel* card = new wxPanel(_startCard);
    auto* title = new wxStaticText(card, wxID_ANY, _("Set up your show"));
    title->SetFont(card->GetFont().Bold().Scaled(1.5f));
    auto* subtitle = new wxStaticText(card, wxID_ANY, _("Three steps to your first lights."));
    std::vector<wxStaticText*> quietTexts{ subtitle };

    const int gap = FromDIP(12);
    auto* steps = new wxFlexGridSizer(3, gap, gap);
    steps->AddGrowableCol(1);
    auto addStep = [&](const wxString& number, const wxString& heading, const wxString& text, const wxString& buttonLabel) {
        auto* circle = new wxWindow(card, wxID_ANY, wxDefaultPosition, FromDIP(wxSize(28, 28)));
        circle->SetBackgroundStyle(wxBG_STYLE_PAINT);
        circle->DisableFocusFromKeyboard();
        circle->Bind(wxEVT_PAINT, [circle, number](wxPaintEvent&) {
            wxAutoBufferedPaintDC pdc(circle);
            pdc.SetBackground(wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE));
            pdc.Clear();
            wxGCDC dc(pdc);
            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.SetBrush(MixColours(wxSYS_COLOUR_HIGHLIGHT, wxSYS_COLOUR_BTNFACE, 0.2));
            const wxRect r = circle->GetClientRect();
            dc.DrawEllipse(r);
            dc.SetFont(circle->GetFont().Bold());
            dc.SetTextForeground(wxSystemSettings::GetColour(wxSYS_COLOUR_BTNTEXT));
            dc.DrawLabel(number, r, wxALIGN_CENTER);
        });
        auto* texts = new wxBoxSizer(wxVERTICAL);
        auto* head = new wxStaticText(card, wxID_ANY, heading);
        head->SetFont(card->GetFont().Bold());
        quietTexts.push_back(new wxStaticText(card, wxID_ANY, text));
        texts->Add(head);
        texts->Add(quietTexts.back(), 0, wxTOP, FromDIP(2));
        auto* button = new wxButton(card, wxID_ANY, buttonLabel);
        steps->Add(circle, 0, wxALIGN_CENTER_VERTICAL);
        steps->Add(texts, 0, wxALIGN_CENTER_VERTICAL);
        steps->Add(button, 0, wxALIGN_CENTER_VERTICAL | wxALIGN_RIGHT | wxLEFT, gap);
        return button;
    };
    addStep("1", _("Add a photo of your house"), _("Draw your lights on top of it"), _("Choose photo..."))->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        ChooseHousePhoto();
    });
    wxButton* addModel = addStep("2", _("Add your props"), _("Trees, arches, matrices, or a downloaded model"), _("Add model") + wxString(L" \u25BE"));
    addModel->Bind(wxEVT_BUTTON, [this, addModel](wxCommandEvent&) {
        ShowAddModelMenu(addModel);
    });
    addStep("3", _("Make a sequence"), _("Pick a song and drop effects on it"), _("New sequence..."))->Bind(wxEVT_BUTTON, [this](wxCommandEvent& event) {
        xlights->OnButtonNewSequenceClick(event);
    });

    auto* footer = new wxBoxSizer(wxHORIZONTAL);
    quietTexts.push_back(new wxStaticText(card, wxID_ANY, _("Controllers can wait until later.")));
    footer->Add(quietTexts.back(), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
    auto* videos = new wxHyperlinkCtrl(card, wxID_ANY, _("Watch the video tutorials"), "https://videos.xlights.org");
    videos->Bind(wxEVT_HYPERLINK, [this](wxHyperlinkEvent& event) {
        xlights->OnMenuItem_VideoTutorialsSelected(event);
    });
    footer->Add(videos, 0, wxALIGN_CENTER_VERTICAL);

    auto* cardSizer = new wxBoxSizer(wxVERTICAL);
    cardSizer->Add(title);
    cardSizer->Add(subtitle, 0, wxTOP, FromDIP(4));
    cardSizer->Add(new wxStaticLine(card), 0, wxEXPAND | wxTOP | wxBOTTOM, gap);
    cardSizer->Add(steps, 0, wxEXPAND);
    cardSizer->Add(new wxStaticLine(card), 0, wxEXPAND | wxTOP | wxBOTTOM, gap);
    cardSizer->Add(footer);
    auto* border = new wxBoxSizer(wxVERTICAL);
    border->Add(cardSizer, 1, wxEXPAND | wxALL, FromDIP(24));
    card->SetSizer(border);

    auto* centre = new wxBoxSizer(wxVERTICAL);
    centre->AddStretchSpacer(1);
    centre->Add(card, 0, wxALIGN_CENTER_HORIZONTAL | wxALL, gap);
    centre->AddStretchSpacer(1);
    _startCard->SetSizer(centre);

    auto setColours = [card, quietTexts, videos]() {
        card->SetBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE));
        for (auto* t : quietTexts) {
            t->SetForegroundColour(MixColours(wxSYS_COLOUR_BTNTEXT, wxSYS_COLOUR_BTNFACE, 0.7));
        }
        const wxColour link = wxHyperlinkCtrl::GetClassDefaultAttributes().colFg;
        videos->SetNormalColour(link);
        videos->SetVisitedColour(link);
        card->Refresh();
    };
    setColours();
    _startCard->Bind(wxEVT_SYS_COLOUR_CHANGED, [setColours](wxSysColourChangedEvent& event) {
        event.Skip();
        setColours();
    });

    // What the empty preview offers stays in reach. A right-click brings the
    // preview back with its menu (importing another layout) until the show is
    // empty the next time, and after a click a model can be pasted.
    _startCard->Bind(wxEVT_CONTEXT_MENU, [this](wxContextMenuEvent&) {
        _startCardDismissed = true;
        UpdateStartHints();
        wxMouseEvent click(wxEVT_RIGHT_DOWN);
        ShowPreviewContextMenu(click);
    });
    auto focusList = [this](wxMouseEvent&) { ActiveModelTree()->SetFocus(); };
    _startCard->Bind(wxEVT_LEFT_DOWN, focusList);
    card->Bind(wxEVT_LEFT_DOWN, focusList);
}

void LayoutPanel::ChooseHousePhoto()
{
    wxFileDialog dlg(this, _("Choose a photo of your house"), wxEmptyString, wxEmptyString, BACKGROUND_IMAGE_WILDCARD, wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() != wxID_OK) {
        return;
    }
    const wxString path = dlg.GetPath();
    ObtainAccessToURL(path.ToStdString());
    if (!wxImage::CanRead(path)) {
        DisplayError("This picture cannot be read. Choose a JPG or PNG picture.", this);
        return;
    }
    CreateUndoPoint("Background", "", "BkgImage", xlights->GetDefaultPreviewBackgroundImage());
    xlights->SetPreviewBackgroundImage(path);
    showBackgroundProperties();
    modelPreview->SetFocus(); // the button that had the focus is gone
}

void LayoutPanel::ShowAddModelMenu(wxWindow* button)
{
    wxMenu menu;
    for (size_t i = 0; i < buttons.size(); ++i) {
        // 3D objects only exist in 3D, where the card is not shown.
        if (buttons[i] != obj_button) {
            menu.Append((int)i + 1, buttons[i]->GetModelType())->SetBitmap(buttons[i]->GetMenuBitmap());
        }
    }
    // The tool is started after the menu has closed: DMX opens a menu of its own.
    const int id = button->GetPopupMenuSelectionFromUser(menu, wxPoint(0, button->GetSize().GetHeight()));
    if (id > 0 && id <= (int)buttons.size()) {
        wxCommandEvent event(wxEVT_BUTTON, buttons[id - 1]->GetId());
        OnNewModelTypeButtonClicked(event);
    }
}

void LayoutPanel::QueueStartHintsUpdate()
{
    if (!_startHintsQueued) {
        _startHintsQueued = true;
        CallAfter([this]() {
            _startHintsQueued = false;
            UpdateStartHints();
        });
    }
}

void LayoutPanel::UpdateStartHints()
{
    // While a show loads its models are not all there yet; HideLoadingOverlay
    // asks again.
    if (_startCard == nullptr || (_loadingOverlay != nullptr && _loadingOverlay->IsShown())) {
        return;
    }
    const bool hasModels = std::any_of(xlights->AllModels.begin(), xlights->AllModels.end(),
                                       [](const auto& it) { return it.second->GetDisplayAs() != DisplayAsType::ModelGroup; });
    if (hasModels) {
        _startCardDismissed = false;
    }
    const bool empty = !hasModels && !xLightsFrame::CurrentDir.empty() && !xlights->IsLayoutLocked();
    const std::string tool = selectedButton == nullptr ? std::string() : selectedButton->GetModelType();
    // The DMX button only becomes a tool once a fixture is picked from its menu.
    const bool toolActive = !tool.empty() && (tool != "DMX" || !selectedDmxModelType.empty());
    const bool showCard = empty && !toolActive && _startCardAllowed && !_startCardDismissed && !is_3d && currentLayoutGroup == "Default" &&
                          !IsControllersPageActive() && xlights->GetDefaultPreviewBackgroundImage().empty();

    wxString hint;
    if (toolActive) {
        if (tool == "Poly Line") {
            hint = _("Poly Line: click each point in the preview. Double-click or press Enter to finish.");
        } else if (tool == "Download" && _lastXlightsModel.empty()) {
            hint = _("Download: draw a box in the preview, then choose a model. Esc cancels.");
        } else if (tool == "Import Custom" && _lastXlightsModel.empty()) {
            hint = _("Import Custom: draw a box in the preview, then choose a file. Esc cancels.");
        } else {
            hint = wxString::Format(_("%s: drag in the preview to draw. Esc cancels."), tool);
        }
    } else if (empty && !showCard) {
        hint = NoModelsText();
    }

    if (_noModelsText->IsShown() != empty) {
        _noModelsText->Show(empty);
        _noModelsText->GetParent()->Layout();
    }
    if (_startCard->IsShown() != showCard || _previewHint->GetLabel() != hint) {
        _previewHint->SetLabel(hint);
        _previewHint->Show(!hint.empty());
        _startCard->Show(showCard);
        if (showCard && modelPreview->HasFocus()) {
            // Undo and Paste only reach the canvas or a list that has the focus.
            ActiveModelTree()->SetFocus();
        }
        modelPreview->Show(!showCard);
        PreviewGLPanel->Layout();
    }
}

void LayoutPanel::showBackgroundProperties()
{
    // With nothing or several selected, the bottom pane shows the global layout/background
    // properties for whichever page is active (Models, Groups, 3D Objects).
    // The Controllers page manages its own pane entirely.
    const ObjectsPage page = CurrentObjectsPage();
    if (page == ObjectsPage::Controllers) {
        return;
    }

    // Ensure ModelSettings is visible. There is no single selection on any of
    // these pages, so the pane always shows the global background/layout
    // properties — caption it accordingly rather than per-page.
    if (layout_mgr != nullptr) {
        wxString caption = "Background Properties";
        const int selected = (int)(selectedTreeGroups.size() + selectedTreeModels.size() + selectedTreeSubModels.size());
        if (selected > 1) {
            caption += wxString::Format(selectedTreeModels.size() == (size_t)selected ? " (%d models selected)" : " (%d items selected)", selected);
        }
        wxAuiPaneInfo& ms = layout_mgr->GetPane("ModelSettings");
        if (ms.IsOk()) {
            if (!ms.IsShown() || ms.caption != caption) {
                ms.Caption(caption).Show();
                layout_mgr->Update();
            }
            // Ensure the splitter is restored if LeftPanel was unsplit while
            // all panes were floating — now that ModelSettings is shown (docked),
            // the left panel needs to be re-split to become visible.
            UpdateLayoutSplitter();
        }
        mPropGridActive = true;
    }

    ShowSettingsPropGrid();
    propertyEditor->Freeze();
    clearPropGrid();

    GetBackgroundImageForSelectedPreview();       // don't need return value....just let it set local variable previewBackgroundFile
    GetBackgroundScaledForSelectedPreview();      // don't need return value....just let it set local variable previewBackgroundScaled
    GetBackgroundBrightnessForSelectedPreview();  // don't need return value....just let it set local variable previewBackgroundBrightness
    GetBackgroundAlphaForSelectedPreview();       // don't need return value....just let it set local variable previewBackgroundBrightness

    if (backgroundFile != previewBackgroundFile) {
        delete background;
        background = nullptr;
    }

    if (background == nullptr) {
        backgroundFile = previewBackgroundFile;
        if (backgroundFile != "" && FileExists(backgroundFile) && wxIsReadable(backgroundFile)) {
            background = new wxImage(backgroundFile);
            if (background->IsOk()) {
                int orientation = GetExifOrientation(backgroundFile);
                if (orientation != 1) { // 1 means no rotation needed
                    *background = ApplyOrientation(*background, orientation);
                }
            }
        }
    }
    wxPGProperty* prop = propertyEditor->Append(new xlImageProperty("Background Image",
        "BkgImage",
        previewBackgroundFile,
        background));

    propertyEditor->Append(new wxBoolProperty("Fill", "BkgFill", previewBackgroundScaled))->SetAttribute("UseCheckbox", 1);
    if (currentLayoutGroup == "Default" || currentLayoutGroup == "All Models" || currentLayoutGroup == "Unassigned") {
        wxPGProperty* prop = propertyEditor->Append(new wxUIntProperty("Width", "BkgSizeWidth", modelPreview->GetVirtualCanvasWidth()));
        prop->SetAttribute("Min", 0);
        prop->SetAttribute("Max", 16384);
        prop->SetEditor("SpinCtrl");
        prop = propertyEditor->Append(new wxUIntProperty("Height", "BkgSizeHeight", modelPreview->GetVirtualCanvasHeight()));
        prop->SetAttribute("Min", 0);
        prop->SetAttribute("Max", 16384);
        prop->SetEditor("SpinCtrl");
    }
    prop = propertyEditor->Append(new wxUIntProperty("Brightness", "BkgBrightness", previewBackgroundBrightness));
    prop->SetAttribute("Min", 0);
    prop->SetAttribute("Max", 100);
    prop->SetEditor("SpinCtrl");

    prop = propertyEditor->Append(new wxUIntProperty("Transparency", "BkgTransparency", 100 - previewBackgroundAlpha));
    prop->SetAttribute("Min", 0);
    prop->SetAttribute("Max", 100);
    prop->SetEditor("SpinCtrl");

    prop = propertyEditor->Append(new wxBoolProperty("2D Bounding Box", "BoundingBox", xlights->GetDisplay2DBoundingBox()));
    prop->SetAttribute("UseCheckbox", true);

    prop = propertyEditor->Append(new wxBoolProperty("2D Grid", "2DGrid", xlights->GetDisplay2DGrid()));
    prop->SetAttribute("UseCheckbox", true);

    prop = propertyEditor->Append(new wxUIntProperty("2D Grid Spacing", "2DGridSpacing", xlights->GetDisplay2DGridSpacing()));
    prop->SetAttribute("Min", 5);
    prop->SetAttribute("Max", 200);
    prop->SetEditor("SpinCtrl");

    prop = propertyEditor->Append(new wxBoolProperty("X0 Is Center", "2DXZeroIsCenter", xlights->GetDisplay2DCenter0()));
    prop->SetAttribute("UseCheckbox", true);

    if (xlights->IsLayoutLocked()) {
        DisablePropertyGridForLock();
    } else {
        propertyEditor->UnsetToolTip();
    }
    propertyEditor->Thaw();
}

void LayoutPanel::SelectAllModels()
{
    highlightedBaseObject = nullptr;
    selectedBaseObject = nullptr;
    selectionLatched = false;

    if (editing_models) {
        SelectModelsInTree(std::vector<Model*>(modelPreview->GetModels()));
    }
    else {
        for (const auto& it : xlights->AllObjects) {
            ViewObject* view_object = it.second;
            if (!IsObjectEditable(view_object)) continue;

            if (selectedBaseObject == nullptr)
            {
                SelectBaseObject(view_object);
            }

            view_object->Selected(false);
            view_object->Highlighted(true);
            view_object->GroupSelected(true);
            view_object->SelectHandle();
            view_object->GetBaseObjectScreenLocation().SetActiveHandle(std::nullopt);
        }
    }

    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::SelectAllModels");
}

void LayoutPanel::SetupPropGrid(BaseObject *base_object) {

    // 

    if (base_object == nullptr || propertyEditor == nullptr) return;
    if (dynamic_cast<ModelGroup*>(base_object) != nullptr) {
        //groups don't use the property grid
        return;
    }

    if (propertyEditor->GetSelection() != nullptr) {
        _lastSelProp = propertyEditor->GetSelection()->GetName();
    }

    ShowSettingsPropGrid();

    auto frozen = propertyEditor->IsFrozen();
    if (!frozen) propertyEditor->Freeze();
    clearPropGrid();

    // Create a property adapter for the model or view object
    Model* model = dynamic_cast<Model*>(base_object);
    if (model != nullptr) {
        _propertyAdapter = ModelPropertyManager::CreateAdapter(*model);
        _viewObjectAdapter.reset();
    } else if (auto* viewObj = dynamic_cast<ViewObject*>(base_object)) {
        _viewObjectAdapter = ViewObjectPropertyManager::CreateAdapter(*viewObj);
        _propertyAdapter.reset();
    } else {
        _propertyAdapter.reset();
        _viewObjectAdapter.reset();
    }

    //propertyEditor->Enable(true);

    if( editing_models ) {
        auto p = propertyEditor->Append(new wxStringProperty("Name", "ModelName", base_object->name));
        if (dynamic_cast<SubModel*>(base_object) != nullptr) {
            p->ChangeFlag(wxPGFlags::ReadOnly, true);
            p->SetTextColour(wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));
            p->SetHelpString("SubModel names cannot be changed here.");
        }
    } else {
        propertyEditor->Append(new wxStringProperty("Name", "ObjectName", base_object->name));
    }

    if (_propertyAdapter) {
        _propertyAdapter->AddProperties(propertyEditor, xlights->GetOutputManager());
    } else if (_viewObjectAdapter) {
        _viewObjectAdapter->AddProperties(propertyEditor, xlights->GetOutputManager());
    }
    if (dynamic_cast<SubModel*>(base_object) == nullptr) {

        wxPGProperty* p2;

        if (RulerObject::GetRuler() != nullptr) {
            p2 = propertyEditor->Append(new wxPropertyCategory("Dimensions", "Dimensions"));

            if (_propertyAdapter) {
                _propertyAdapter->AddDimensionProperties(propertyEditor);
            } else if (_viewObjectAdapter) {
                _viewObjectAdapter->AddDimensionProperties(propertyEditor);
            }
            if (!dimensionsVisible) {
                propertyEditor->Collapse(p2);
            }

            if (p2->GetChildCount() == 0) {
                p2->Hide(true);
            }
        }

        p2 = propertyEditor->Append(new wxPropertyCategory("Size/Location", "ModelSize"));
        if (_propertyAdapter) {
            _propertyAdapter->AddSizeLocationProperties(propertyEditor);
        } else if (_viewObjectAdapter) {
            _viewObjectAdapter->AddSizeLocationProperties(propertyEditor);
        }
        if (!sizeVisible) {
            propertyEditor->Collapse(p2);
        }
        if (!appearanceVisible) {
            wxPGProperty *prop = propertyEditor->GetPropertyByName("ModelAppearance");
            if (prop != nullptr) {
                propertyEditor->Collapse(prop);
            }
        }
        if (!stringPropsVisible) {
            wxPGProperty *prop = propertyEditor->GetPropertyByName("ModelStringProperties");
            if (prop != nullptr) {
                propertyEditor->Collapse(prop);
            }
        }
        if (!controllerConnectionVisible) {
            wxPGProperty *prop = propertyEditor->GetPropertyByName("ModelControllerConnectionProperties");
            if (prop != nullptr) {
                propertyEditor->Collapse(prop);
            }
        }
        if (!layersVisible) {
            wxPGProperty* prop = propertyEditor->GetPropertyByName("Layers");
            if (prop != nullptr) {
                propertyEditor->Collapse(prop);
            }
        }
    }

    if (!frozen) propertyEditor->Thaw();

    if (_lastSelProp != "") {
        auto p = propertyEditor->GetPropertyByName(_lastSelProp);
        if (p != nullptr) propertyEditor->EnsureVisible(p);
    }

    if (base_object->IsFromBase()) {
        propertyEditor->SetToolTip("This model comes from the base folder and its properties cannot be edited.");
        auto it = propertyEditor->GetIterator(wxPG_ITERATE_ALL, nullptr);
        while (!it.AtEnd())
        {
            it.GetProperty()->Enable(false);
            it.Next(true);
        }

    } else if (xlights->IsLayoutLocked()) {
        DisablePropertyGridForLock();
    } else if (std::string why = CollabReadOnlyReason(base_object); !why.empty()) {
        DisablePropertyGridForLock(why);
    } else {
        propertyEditor->UnsetToolTip();
    }
    _collabReadOnlyShown = CollabReadOnlyReason(base_object);
}

void LayoutPanel::DisablePropertyGridForLock(const std::string& reason)
{
    // Disabled properties cannot be selected, so the dialog-launching editors
    // (submodels, faces, states, node names...) cannot open either.
    propertyEditor->SetToolTip(reason.empty() ? wxString(xlights->GetLayoutLockReason()) : wxString::FromUTF8(reason));
    auto it = propertyEditor->GetIterator(wxPG_ITERATE_ALL, nullptr);
    while (!it.AtEnd()) {
        it.GetProperty()->Enable(false);
        it.Next(true);
    }
}

bool LayoutPanel::IsViewOnlyMenuId(int id)
{
    return id == ID_PREVIEW_RESET || id == ID_PREVIEW_MODELS_NOT_ON_CONTROLLER || id == ID_PREVIEW_VIEWPOINT_DEFAULT_RESTORE ||
           id == ID_PREVIEW_EXPORT_FACESSTATESSUBMODELS || id == ID_PREVIEW_LAYOUT_DXF_EXPORT || id == ID_PREVIEW_MODEL_CAD_EXPORT ||
           id == ID_PREVIEW_MODEL_EXPORTASCUSTOM || id == ID_PREVIEW_MODEL_EXPORTASCUSTOM3D || id == ID_PREVIEW_MODEL_EXPORTXLIGHTSMODEL ||
           id == ID_PREVIEW_MODEL_NODELAYOUT || id == ID_PREVIEW_MODEL_WIRINGVIEW || id == ID_PREVIEW_PRINT_LAYOUT_IMAGE ||
           id == ID_PREVIEW_SAVE_LAYOUT_IMAGE || id == ID_PREVIEW_SHOW_VIEW_CUBE || id == ID_PREVIEW_ORTHOGRAPHIC ||
           id == ID_PREVIEW_ALIGN_GRID || id == ID_PREVIEW_SNAP_MODELS || id == ID_PREVIEW_SNAP_GRID;
}

void LayoutPanel::UpdateLayoutLockState()
{
    const bool locked = xlights->IsLayoutLocked();
    const wxString reason = locked ? wxString(xlights->GetLayoutLockReason()) : wxString();
    if (locked) {
        // Drop a half-made model or an armed "add model" button: adding it
        // would be an edit the lock refuses.
        CancelNewModel();
        if (selectedButton != nullptr) {
            selectedButton->SetState(0);
            selectedButton = nullptr;
        }
        selectedDmxModelType = "";
    }
    for (auto* b : buttons) {
        b->Enable(!locked);
        if (locked) {
            b->SetToolTip(reason);
        } else {
            b->ResetToolTip();
        }
    }
    UpdateAddObjectButton();
    if (ModelGroupWindow != nullptr) {
        ModelGroupWindow->Enable(!locked);
    }
    resetPropertyGrid();
}

void LayoutPanel::SelectBaseObject3D()
{
    if (is_3d) {
        // latch center handle immediately
        if (selectedBaseObject != nullptr) {
            if (editing_models) {
                Model* selectedModel = dynamic_cast<Model*>(selectedBaseObject);
                // I think the selected model might not be a model in some undo situations
                if (selectedModel != nullptr) {
                    selectedModel->GetBaseObjectScreenLocation().SetActiveHandleToCentre();
                    selectedModel->GetBaseObjectScreenLocation().SetActiveAxis(ModelScreenLocation::MSLAXIS::NO_AXIS);
                }
            }
            else {
                ViewObject* selectedViewObject = dynamic_cast<ViewObject*>(selectedBaseObject);
                // I think the selected model might not be a view object in some undo situations
                if (selectedViewObject != nullptr) {
                    selectedViewObject->GetObjectScreenLocation().SetActiveHandleToCentre();
                    selectedViewObject->GetObjectScreenLocation().SetActiveAxis(ModelScreenLocation::MSLAXIS::NO_AXIS);
                }
            }
            highlightedBaseObject = selectedBaseObject;
            selectionLatched = true;
        }
    }
}

void LayoutPanel::SelectBaseObject(const std::string & name, bool highlight_tree)
{
    if( editing_models ) {
        Model *m = xlights->AllModels[name];
        if (m == nullptr)
        {
            // Hmmm ... model doesnt exist ... maybe it is the additional model
            if (modelPreview->GetAdditionalModel() != nullptr && modelPreview->GetAdditionalModel()->GetName() == name)
            {
                m = modelPreview->GetAdditionalModel();
            }
            else
            {
                spdlog::warn("LayoutPanel:SelectBaseObject Unable to select model '{}'.", (const char*)name.c_str());
            }
        }
        if (m != nullptr && m != selectedBaseObject)
        {
            SelectModelInTree(m, true);
        }
    } else {
        ViewObject *v = xlights->AllObjects[name];
        if (v == nullptr)
        {
            spdlog::warn("LayoutPanel:SelectBaseObject Unable to select object '{}'.", (const char *)name.c_str());
        }
        if (v != selectedBaseObject)
        {
            for (const auto& it : xlights->AllObjects) {
                ViewObject* view_object = it.second;
                view_object->Selected(false);
                view_object->Highlighted(false);
                view_object->GroupSelected(false);
                view_object->SelectHandle();
                view_object->GetBaseObjectScreenLocation().SetActiveHandle(std::nullopt);
            }
            SelectViewObject(v, highlight_tree);
        }
    }
}

void LayoutPanel::SelectBaseObject(BaseObject *obj, bool highlight_tree)
{
    if( editing_models ) {
        SelectBaseObjectInTree(obj);
    } else {
        SelectViewObject(dynamic_cast<ViewObject*>(obj), highlight_tree);
    }
}

void LayoutPanel::SelectModel(const std::string & name, bool highlight_tree)
{
    
    xlights->AddTraceMessage("LayoutPanel::SelectModel: " + name);
    Model *m = xlights->AllModels[name];
    if (m == nullptr)
    {
        spdlog::warn("LayoutPanel:SelectModel Unable to select model '{}'.", name);
    }
    else {
        SelectModelInTree(m);
    }
}

void LayoutPanel::SelectModelGroupModels(ModelGroup* m, std::list<ModelGroup*>& processed)
{
    processed.push_back(m);
    for (const auto& it : m->Models())
    {
        if (it->GetDisplayAs() == DisplayAsType::ModelGroup)
        {
            if (std::find(processed.begin(), processed.end(), it) == processed.end())
            {
                SelectModelGroupModels(dynamic_cast<ModelGroup*>(it), processed);
            }
        }
        else
        {
            SelectModelInTree(m);
        }
    }
}

void LayoutPanel::SelectModel(Model *m, bool highlight_tree) {
    SelectModelInTree(m);
    //SelectBaseObject3D();
}

void LayoutPanel::SelectViewObject(ViewObject *v, bool highlight_tree) {
    bool changed = false;
    if (v != selectedBaseObject) {
        changed = true;
    }

    modelPreview->SetFocus();

    if (v != nullptr) {
        v->Selected(true);

        // A controller box belongs to the Controllers page, not the objects
        // tree: mirror the selection onto its controller row, which also drives
        // the model highlighting for that controller.
        if (auto* co = dynamic_cast<ControllerObject*>(v); co != nullptr) {
            if (controllers_panel != nullptr && highlight_tree) {
                controllers_panel->SelectController(co->GetControllerName());
            }
        } else {
            if( highlight_tree ) {
                objects_panel->HighlightObject(v);
            }
            if (changed) {
                SetupPropGrid(v);
            }
        }
    } else {
        propertyEditor->Freeze();
        clearPropGrid();
        propertyEditor->Thaw();
    }

    selectedBaseObject = v;
    if (selectedBaseObject != nullptr) {
        selectedBaseObject->GetBaseObjectScreenLocation().SetActiveHandleToCentre();
        selectionLatched = true;
    }
    SelectBaseObject3D();

    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::SelectViewObject");
}

bool LayoutPanel::Is3d() const
{
    return CheckBox_3D->IsChecked();
}

void LayoutPanel::Set3d(bool is3d)
{
    if (CheckBox_3D->IsChecked() != is3d)
    {
        CheckBox_3D->SetValue(is3d);
        wxCommandEvent e;
        OnCheckBox_3DClick(e);
    } else {
        // Checkbox already matches, so OnCheckBox_3DClick will not run.
        // Show open can still have moved the preview onto Default after
        // the button was last updated.
        UpdateAddObjectButton();
    }
    // Show open runs this before the frame is on screen. Re-apply once
    // pending events have been processed so the button matches the
    // settled 3D mode and preview.
    CallAfter([this]() { UpdateAddObjectButton(); });
}

void LayoutPanel::UpdateAddObjectButton()
{
    if (obj_button == nullptr) {
        return;
    }
    obj_button->Enable(is_3d && currentLayoutGroup == "Default" && !xlights->IsLayoutLocked());
    // Everything that changes the button (3D, preview, lock) matters to the start card too.
    QueueStartHintsUpdate();
}

std::string LayoutPanel::GetSelectedModelName() const
{
    if (selectedBaseObject == nullptr) return "";
    return selectedBaseObject->GetName();
}

void LayoutPanel::OnCheckBoxOverlapClick(wxCommandEvent& event)
{
    if (CheckBoxOverlap->GetValue() == false) {
        for (wxTreeListItem item = ActiveModelTree()->GetFirstItem();
            item.IsOk();
            item = ActiveModelTree()->GetNextSibling(item)) {
            ModelTreeData* data = dynamic_cast<ModelTreeData*>(ActiveModelTree()->GetItemData(item));
            Model* model = data != nullptr ? data->GetModel() : nullptr;

            if (model != nullptr) {
                if (model->GetDisplayAs() != DisplayAsType::ModelGroup) {
                    model->Overlapping = false;
                }
            }
        }
    }
}

bool LayoutPanel::SaveEffects()
{
    if (xlights->IsReadOnlyMode()) {
        return false;
    }
    if (!xlights->SaveEffectsFile()) {
        return false;
    }
    xlights->SetStatusText(_("Preview layout saved"));
    SetDirtyHiLight(false);

    return true;
}

void LayoutPanel::OnButtonSavePreviewClick(wxCommandEvent& event)
{
    if (xlights->RefuseIfLayoutLocked(this)) {
        return;
    }
    // if we have auto layout make sure everything is up to date ... and update zcpp files
    if (xlights->GetOutputManager()->GetAutoLayoutControllerNames().size() > 0) {
        xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "LayoutPanel::OnButtonSavePreviewClick");
        xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS, "LayoutPanel::OnButtonSavePreviewClick");
        xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_RESEND_CONTROLLER_CONFIG, "LayoutPanel::OnButtonSavePreviewClick");
    }

    SaveEffects();
    xlights->SaveNetworksFile();
    xlights->UpdateLayoutSave(); // SaveEffects tried to do this, but if the saves are linked it is marked dirty til nets are saved.
}

int LayoutPanel::ModelListComparator::SortElementsFunction(wxTreeListCtrl* treelist, wxTreeListItem item1, wxTreeListItem item2, unsigned sortColumn)
{
    unsigned col;
    bool ascending;
    treelist->GetSortColumn(&col, &ascending);

    ModelTreeData* data1 = dynamic_cast<ModelTreeData*>(treelist->GetItemData(item1));
    ModelTreeData* data2 = dynamic_cast<ModelTreeData*>(treelist->GetItemData(item2));

    if (data1 == nullptr || data2 == nullptr) {
        return (data1 != nullptr) - (data2 != nullptr); // the empty row that makes a model expandable
    }

    Model* a = data1->GetModel();
    Model* b = data2->GetModel();

    if (a == nullptr || b == nullptr) {
        return 0;
    }

    if (a->GetDisplayAs() == DisplayAsType::ModelGroup) {
        if (b->GetDisplayAs() == DisplayAsType::ModelGroup) {
            return NumberAwareStringCompare(a->name, b->name);
        }
        else {
            if (ascending)
                return -1;
            else
                return 1;
        }
    }
    else if (b->GetDisplayAs() == DisplayAsType::ModelGroup) {
        if (ascending)
            return 1;
        else
            return -1;
    }

    auto colobj = treelist->GetDataView()->GetColumn(sortColumn);

    if (colobj->GetTitle() == STARTCHANCOLNAME) {
        int ia = data1->startingChannel;
        int ib = data2->startingChannel;
        if (ia > ib)
            return 1;
        if (ia < ib)
            return -1;
        return NumberAwareStringCompare(a->name, b->name);
    }
    else if (colobj->GetTitle() == ENDCHANCOLNAME) {
        int ia = data1->endingChannel;
        int ib = data2->endingChannel;
        if (ia > ib)
            return 1;
        if (ia < ib)
            return -1;
        return NumberAwareStringCompare(a->name, b->name);
    }
    else if (colobj->GetTitle() == CONTCONNCOLNAME) {
        int32_t sc;
        // group controllers first
        Output* oa = xlights->GetOutputManager()->GetOutput(data1->startingChannel, sc);
        std::string sna = "";
        if (oa != nullptr) sna = oa->GetSortName();
        Output* ob = xlights->GetOutputManager()->GetOutput(data2->startingChannel, sc);
        std::string snb = "";
        if (ob != nullptr) snb = ob->GetSortName();

        if (sna == snb) {
            // then protocol
            std::string pra = data1->GetModel()->GetControllerProtocol();
            std::string prb = data2->GetModel()->GetControllerProtocol();
            if (pra > prb)
                return 1;
            if (pra < prb)
                return -1;

            // then start port
            int pa = data1->GetModel()->GetControllerPort();
            int pb = data2->GetModel()->GetControllerPort();

            if (pa > pb)
                return 1;
            if (pa < pb)
                return -1;

            // then start channel
            if (data1->startingChannel > data2->startingChannel)
                return 1;
            if (data1->startingChannel < data2->startingChannel)
                return -1;
            return 0;
        }
        else {
            return NumberAwareStringCompare(sna, snb);
        }
    }

    // Dont sort things with parents
    auto parent1 = treelist->GetItemParent(item1);
    auto parent2 = treelist->GetItemParent(item2);
    auto root = treelist->GetRootItem();
    if ((parent1 != root || parent2 != root) && parent1 == parent2) {
        int ia = data1->nativeOrder;
        int ib = data2->nativeOrder;
        if (ia > ib) {
            if (ascending) {
                return 1;
            }
            return -1;
        }
        if (ia < ib) {
            if (ascending) {
                return -1;
            }
            return 1;
        }
    }

    return NumberAwareStringCompare(a->name, b->name);
}

int LayoutPanel::ModelListComparator::Compare(wxTreeListCtrl* treelist, unsigned column, wxTreeListItem first, wxTreeListItem second)
{
    return SortElementsFunction(treelist, first, second, column);
}

void LayoutPanel::GetMouseLocation(int x, int y, glm::vec3& ray_origin, glm::vec3& ray_direction)
{
    VectorMath::ScreenPosToWorldRay(
        x, modelPreview->getHeight() - y,
        modelPreview->getWidth(), modelPreview->getHeight(),
        modelPreview->GetProjViewMatrix(),
        ray_origin,
        ray_direction
    );
}

int LayoutPanel::FindModelsClicked(int x, int y, std::vector<int>& found)
{
    glm::vec3 ray_origin;
    glm::vec3 ray_direction;
    GetMouseLocation(x, y, ray_origin, ray_direction);

    for (size_t i = 0; i < modelPreview->GetModels().size(); i++) {
        // This should not be necessary but i see enough crashes to think it is worthwhile
        if (xlights->AllModels.IsModelValid(modelPreview->GetModels()[i])) {
            if (modelPreview->GetModels()[i]->IsActive() ) {
                if (modelPreview->GetModels()[i]->HitTest(modelPreview, ray_origin, ray_direction)) {
                    found.push_back(i);
                }
            }
        }
    }
    return found.size();
}

// 2D view-object pick. The 3D path ray-tests via HitTest3D; in 2D the screen
// location's flat HitTest is the equivalent, same as models use.
ViewObject* LayoutPanel::SelectSingleViewObject(int x, int y)
{
    glm::vec3 ray_origin;
    glm::vec3 ray_direction;
    GetMouseLocation(x, y, ray_origin, ray_direction);

    ViewObject* found = nullptr;
    for (const auto& it : xlights->AllObjects) {
        ViewObject* vo = it.second;
        if (!IsObjectEditable(vo)) continue;
        if (vo->GetBaseObjectScreenLocation().HitTest(ray_origin, ray_direction)) {
            found = vo;  // keep walking - later entries draw on top
        }
    }
    return found;
}

Model* LayoutPanel::SelectSingleModel(int x, int y)
{
    UnSelectAllModelsInTree();
    std::vector<int> found;
    int modelCount = FindModelsClicked(x, y, found);

    if (modelCount == 0) {
        return nullptr;
    }
    else if (modelCount == 1) {
        mHitTestNextSelectModelIndex = 0;
        return modelPreview->GetModels()[found[0]];
    }
    else if (modelCount > 1) {
        for (int i = 0; i < modelCount; i++) {
            if (mHitTestNextSelectModelIndex == i) {
                mHitTestNextSelectModelIndex += 1;
                mHitTestNextSelectModelIndex %= modelCount;
                return modelPreview->GetModels()[found[i]];
            }
        }
    }
    return nullptr;
}

static float LassoClipDepth(IModelPreview* preview, const ModelScreenLocation& loc)
{
    glm::vec4 c = preview->GetProjViewMatrix() * glm::vec4(loc.GetWorldPosition(), 1.0f);
    return c.w; // clip-space W = view-space depth; positive = in front of camera
}

// Find the depth cutoff for a 3D lasso.  sorted_depths must be sorted ascending.
// Scans for the first gap between consecutive depths that exceeds 40 % of
// the nearest model's depth — that gap marks the foreground/background boundary.
static float Lasso3DDepthCutoff(const std::vector<float>& sorted_depths)
{
    if (sorted_depths.empty()) return 0.0f;
    const float gap_threshold = sorted_depths.front() * 0.4f;
    for (size_t i = 1; i < sorted_depths.size(); ++i) {
        if (sorted_depths[i] - sorted_depths[i - 1] > gap_threshold)
            return sorted_depths[i - 1];
    }
    return sorted_depths.back(); // no gap: accept all candidates
}

void LayoutPanel::SelectAllInBoundingRect(bool models_and_objects)
{
    if (editing_models || models_and_objects) {
        if (is_3d) {
            std::vector<std::pair<Model*, float>> candidates;
            for (const auto& it : modelPreview->GetModels()) {
                if (xlights->AllModels.IsModelValid(it) || it == _newModel) {
                    if (it->IsContained(modelPreview, m_bound_start_x, m_bound_start_y, m_bound_end_x, m_bound_end_y)) {
                        float d = LassoClipDepth(modelPreview, it->GetBaseObjectScreenLocation());
                        if (d > 0.0f) candidates.emplace_back(it, d);
                    }
                }
            }
            std::sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
            std::vector<float> depths;
            depths.reserve(candidates.size());
            for (const auto& [m, d] : candidates) depths.push_back(d);
            const float cutoff = Lasso3DDepthCutoff(depths);
            std::vector<Model*> inside;
            for (auto& [m, d] : candidates) {
                if (d <= cutoff) inside.push_back(m);
            }
            SelectModelsInTree(inside);
        } else {
            std::vector<Model*> inside;
            for (const auto& it : modelPreview->GetModels()) {
                if (xlights->AllModels.IsModelValid(it) || it == _newModel) {
                    if (it->IsContained(modelPreview, m_bound_start_x, m_bound_start_y, m_bound_end_x, m_bound_end_y)) {
                        inside.push_back(it);
                    }
                }
            }
            SelectModelsInTree(inside);
        }
    }
    if (!editing_models || models_and_objects) {
        for (const auto& it : xlights->AllObjects) {
            ViewObject* view_object = it.second;
            if (!IsObjectEditable(view_object)) continue;
            {
                if (view_object->IsContained(modelPreview, m_bound_start_x, m_bound_start_y, m_bound_end_x, m_bound_end_y)) {
                    // if we dont have a selected model make the first one we find the selected model so alignment etc works
                    if (selectedBaseObject == nullptr) {
                        SelectBaseObject(view_object->GetName(), false);
                    }
                    view_object->GroupSelected(true);
                }
            }
        }
    }

    modelPreview->SetFocus();
}

void LayoutPanel::HighlightAllInBoundingRect(bool models_and_objects)
{
    if (editing_models || models_and_objects) {
        if (is_3d) {
            const auto& models = modelPreview->GetModels();
            // Collect (depth, index) pairs for candidates that pass 2D containment
            std::vector<std::pair<float, size_t>> sorted_candidates;
            std::vector<float> depths(models.size(), -1.0f);
            for (size_t i = 0; i < models.size(); i++) {
                if (models[i]->IsContained(modelPreview, m_bound_start_x, m_bound_start_y, m_bound_end_x, m_bound_end_y)) {
                    float d = LassoClipDepth(modelPreview, models[i]->GetBaseObjectScreenLocation());
                    if (d > 0.0f) {
                        depths[i] = d;
                        sorted_candidates.emplace_back(d, i);
                    }
                }
            }
            std::sort(sorted_candidates.begin(), sorted_candidates.end());
            std::vector<float> sc_depths;
            sc_depths.reserve(sorted_candidates.size());
            for (const auto& [d, idx] : sorted_candidates) sc_depths.push_back(d);
            const float cutoff = Lasso3DDepthCutoff(sc_depths);
            for (size_t i = 0; i < models.size(); i++) {
                const float d = depths[i];
                if (d > 0.0f && d <= cutoff) {
                    models[i]->Highlighted(true);
                } else if (!models[i]->Selected() && !models[i]->GroupSelected()) {
                    models[i]->Highlighted(false);
                }
            }
        } else {
            for (size_t i = 0; i < modelPreview->GetModels().size(); i++) {
                if (modelPreview->GetModels()[i]->IsContained(modelPreview, m_bound_start_x, m_bound_start_y, m_bound_end_x, m_bound_end_y)) {
                    modelPreview->GetModels()[i]->Highlighted(true);
                } else if (!modelPreview->GetModels()[i]->Selected() &&
                    !modelPreview->GetModels()[i]->GroupSelected()) {
                    modelPreview->GetModels()[i]->Highlighted(false);
                }
            }
        }
    }
    if (!editing_models || models_and_objects) {
        for (const auto& it : xlights->AllObjects) {
            ViewObject* view_object = it.second;
            if (!IsObjectEditable(view_object)) continue;
            if (view_object->GetBaseObjectScreenLocation().IsContained(modelPreview, m_bound_start_x, m_bound_start_y, m_bound_end_x, m_bound_end_y)) {
                view_object->Highlighted(true);
            } else if (!view_object->Selected() &&
                !view_object->GroupSelected()) {
                view_object->Highlighted(false);
            }
        }
    }
}

bool LayoutPanel::SelectMultipleModels(int x,int y)
{
    std::vector<int> found;
    int modelCount = FindModelsClicked(x, y, found);
    if (modelCount == 0)
        return false;

    propertyEditor->Freeze();
    clearPropGrid();
    propertyEditor->Thaw();
    bool mmWorkRequired = false;
    Model* clickedModel = modelPreview->GetModels()[found[0]];

    if (clickedModel->Selected()) {
        UnSelectModelInTree(clickedModel);
    } else if (clickedModel->GroupSelected()) {
        clickedModel->GroupSelected(false);
        clickedModel->Selected(true);
        if (selectedBaseObject != nullptr) {
            selectedBaseObject->GroupSelected(true);
            selectedBaseObject->Selected(false);
            selectedBaseObject->SelectHandle();
            selectedBaseObject->GetBaseObjectScreenLocation().SetActiveHandle(std::nullopt);
        }

        selectedBaseObject = clickedModel;
        highlightedBaseObject = selectedBaseObject;
        selectedBaseObject->SelectHandle();
        selectedBaseObject->GetBaseObjectScreenLocation().SetActiveHandleToCentre();
        mmWorkRequired = true;
    } else {
        SelectModelInTree(clickedModel);
    }

    if (mmWorkRequired) {
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::SelectMultipleModels");
    }

    return true;
}

void LayoutPanel::SetMouseStateForModels(bool value)
{
    if ( mouse_state_set != value) {
        for (size_t i = 0; i < modelPreview->GetModels().size(); i++) {
            modelPreview->GetModels()[i]->GetModelScreenLocation().MouseDown(value);
        }
        mouse_state_set = value;
    }
}

void LayoutPanel::SetSelectedModelToGroupSelected()
{
    for (size_t i = 0; i<modelPreview->GetModels().size(); i++) {
        if (modelPreview->GetModels()[i]->Selected()) {
            modelPreview->GetModels()[i]->Selected(false);
            modelPreview->GetModels()[i]->GroupSelected(true);
        }
    }
}

void LayoutPanel::OnPreviewLeftDClick(wxMouseEvent& event)
{
    // The second of two quick clicks on the cube; the button-up that follows completes it.
    if (modelPreview->ViewCubeLeftDown(event)) {
        return;
    }
    // double-click ends polyline creation. This is the
    // touch-friendly equivalent of pressing ESC or RETURN. The
    // second click of a wxEVT_LEFT_DCLICK does NOT fire a separate
    // LEFT_DOWN (wx replaces it with the DCLICK event), so the
    // first click of the double-click placed the final vertex and
    // the DCLICK finalises immediately.
    if (m_polyline_active) {
        FinalizeModel();
        return;
    }
    if (!event.ControlDown()) {
        // Only ProcessLeftMouseClick3D (the is_3d path inside
        // OnPreviewLeftDown) updates this; reset it first so a stale true
        // from an earlier 3D click can't leak into a 2D double-click here.
        m_lastClickWasCentreCycle = false;
        OnPreviewLeftDown(event);
        OnPreviewLeftUp(event);
        Model* md = dynamic_cast<Model*>(selectedBaseObject);
        if (md != nullptr && md->GetDisplayAs() != DisplayAsType::ModelGroup && md->GetDisplayAs() != DisplayAsType::SubModel) {
            // The centre-cycle handle (the orange marker at the model's
            // centre, used to cycle selection among overlapping models) just
            // consumed this click via ProcessLeftMouseClick3D's selectionOnly
            // path above. Don't pop the edit dialog for that click, and don't
            // fall through to the "nothing selected" deselect-everything path
            // below -- the model is still very much selected.
            //
            // m_lastClickWasCentreCycle (not GetActiveHandleId()) is the
            // right signal here: CentreCycle is the *default* active handle
            // whenever nothing more specific is active, so it stays "active"
            // long after the click that set it -- checking it directly would
            // suppress the dialog for every double-click on the model, not
            // just ones that actually land on the orange marker.
            if (m_lastClickWasCentreCycle) {
                return;
            }
            if (xlights->GetLayoutDoubleClickAction() == "Faces/States/Submodels" && !xlights->IsLayoutLocked()) {
                EditSubmodels();
            }
            return;
        }
        if (editing_models) {
            UnSelectAllModelsInTree();
        } else {
            UnSelectAllModels();
        }
        m_mouse_down = false;
        SetMouseStateForModels(m_mouse_down);
    }
}

Model* LayoutPanel::FindNearestModel3D(const wxMouseEvent& event) {
    glm::vec3 ray_origin;
    glm::vec3 ray_direction;
    GetMouseLocation(event.GetX(), event.GetY(), ray_origin, ray_direction);
    Model* nearest_model = nullptr;
    float nearest_distance = 1000000000.0f;
    for (const auto& it : modelPreview->GetModels()) {
        float hit_distance = 1000000000.0f;
        if (it->GetBaseObjectScreenLocation().HitTest3D(ray_origin, ray_direction, hit_distance)) {
            if (hit_distance < nearest_distance) {
                nearest_distance = hit_distance;
                nearest_model = it;
            }
        }
    }
    return nearest_model;
}

void LayoutPanel::ProcessLeftMouseClick3D(wxMouseEvent& event)
{
    m_moving_handle = false;
    m_lastClickWasCentreCycle = false;
    // don't mark mouse down if a selection is being made
    if (highlightedBaseObject != nullptr) {
        if (selectionLatched) {
            m_over_handle.reset();
            bool handledByNewApi = false;
            if (selectedBaseObject != nullptr) {
                glm::vec3 ray_origin;
                glm::vec3 ray_direction;
                GetMouseLocation(event.GetX(), event.GetY(), ray_origin, ray_direction);

                // Descriptor-based hit-test. CentreCycle / locked /
                // fromBase return nullptr from BeginDrag — those
                // hits route through the selectionOnly path below
                // instead of starting a drag session. BaseObject
                // (not just Model) exposes GetHandles/BeginDrag, so
                // ViewObjects flow through the same path.
                const handles::Tool currentTool =
                    selectedBaseObject->GetBaseObjectScreenLocation().GetAxisTool();
                if (currentTool != handles::Tool::None) {
                    const float zoom = modelPreview->GetCameraZoomForHandles();
                    const int hscale = modelPreview->GetHandleScale();
                    auto& sloc0 = selectedBaseObject->GetBaseObjectScreenLocation();
                    handles::ViewParams view;
                    view.axisArrowLength = sloc0.GetAxisArrowLength(zoom, hscale);
                    view.axisHeadLength  = sloc0.GetAxisHeadLength(zoom, hscale);
                    view.axisRadius      = sloc0.GetAxisRadius(zoom, hscale);
                    auto descriptors = selectedBaseObject->GetHandles(
                        handles::ViewMode::ThreeD, currentTool, view);
                    if (!descriptors.empty()) {
                        handles::ScreenProjection proj{
                            modelPreview->GetProjViewMatrix(),
                            modelPreview->getWidth(),
                            modelPreview->getHeight() };
                        handles::HitTestOptions opts;
                        // XY_TRANS / Elevate model the "single axis"
                        // as a wide drag area on top of the active
                        // handle (legacy AABB is ~half the arrow
                        // length on each side). Use a much looser
                        // screen tolerance so descriptors at the
                        // active handle catch clicks anywhere in
                        // that volume.
                        opts.handleTolerance = (currentTool == handles::Tool::XYTranslate ||
                                                currentTool == handles::Tool::Elevate)
                                                ? 28.0f : 8.0f;
                        glm::vec2 mousePx{ static_cast<float>(event.GetX()),
                                           static_cast<float>(event.GetY()) };
                        auto hit = handles::HitTest(descriptors, proj, mousePx, opts);

                        if (hit) {
                            // selection-only descriptors
                            // (3D spheres, etc.) translate the
                            // hit into a SetActiveHandle without
                            // creating a DragSession.
                            if (hit->selectionOnly) {
                                auto& sloc = selectedBaseObject->GetBaseObjectScreenLocation();
                                if (hit->id.role == handles::Role::Segment) {
                                    // segment click → SelectSegment
                                    // (curve / delete operations target it).
                                    sloc.SelectSegment(hit->id.index);
                                    xlights->GetOutputModelManager()->AddASAPWork(
                                        OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW,
                                        "LayoutPanel::ProcessLeftMouseClick3D-NewAPI-Segment");
                                    handledByNewApi = true;
                                } else {
                                    if (sloc.GetActiveHandleId() == std::optional<handles::Id>(hit->id)) {
                                        sloc.AdvanceAxisTool();
                                    }
                                    sloc.SetActiveHandle(std::optional<handles::Id>(hit->id));
                                    if (hit->id.role == handles::Role::CentreCycle) {
                                        m_lastClickWasCentreCycle = true;
                                    }
                                    xlights->GetOutputModelManager()->AddASAPWork(
                                        OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW,
                                        "LayoutPanel::ProcessLeftMouseClick3D-NewAPI-Select");
                                    handledByNewApi = true;
                                }
                            } else {
                                // Model Sets: a Set containing a locked model is
                                // frozen - block the 3D translate/rotate gizmo
                                // drag at the source so the grabbed member can't
                                // move away from the rest. Alt still allows an
                                // unlocked member to be moved individually.
                                if ((hit->id.role == handles::Role::AxisArrow ||
                                     hit->id.role == handles::Role::AxisRing) &&
                                    !event.AltDown()) {
                                    Model* selModel = dynamic_cast<Model*>(selectedBaseObject);
                                    if (selModel != nullptr) {
                                        ModelSet* ms = xlights->AllModels.GetSetManager().GetSetContaining(selModel->GetName());
                                        if (ms != nullptr && xlights->AllModels.IsModelSetFrozen(ms)) {
                                            xlights->SetStatusText(wxString::Format(
                                                _("Set '%s' contains a locked or base show model - unlock it (or remove the base model from the Set) to move the Set."), ms->GetName()));
                                            handledByNewApi = true;
                                            m_last_mouse_x = event.GetX();
                                            m_last_mouse_y = event.GetY();
                                            return;
                                        }
                                    }
                                }
                                handles::WorldRay startRay{ray_origin, ray_direction};
                                if (auto session = selectedBaseObject->BeginDrag(hit->id, startRay)) {
                                    xlights->AbortRender();
                                    if (selectedBaseObject != _newModel) {
                                        CreateUndoPoint(editing_models ? "SingleModel" : "SingleObject",
                                                        selectedBaseObject->name, "");
                                    }
                                    auto& sloc2 = selectedBaseObject->GetBaseObjectScreenLocation();
                                    const bool isAxisGizmo =
                                        hit->id.role == handles::Role::AxisArrow ||
                                        hit->id.role == handles::Role::AxisCube  ||
                                        hit->id.role == handles::Role::AxisRing;
                                    if (isAxisGizmo) {
                                        // Axis-gizmo drag: keep the body handle as
                                        // active (so GetHandles keeps emitting axis
                                        // descriptors and the gizmo stays anchored),
                                        // but sync the visual cues:
                                        //  • active_axis drives DrawActiveAxisIndicator's
                                        //    long red/green/blue line through the gizmo.
                                        //  • highlighted_handle drives the yellow tint
                                        //    on the dragged arrow/cube/ring in DrawAxisTool.
                                        sloc2.SetActiveAxis(static_cast<ModelScreenLocation::MSLAXIS>(hit->id.axis));
                                        sloc2.MouseOverHandle(hit->id);
                                    } else {
                                        // Vertex / CurveControl picks in XY_TRANS mode
                                        // skip the selectionOnly path; sync active_handle
                                        // here so the property panel and other legacy
                                        // readers reflect the dragged sub-handle.
                                        sloc2.SetActiveHandle(std::optional<handles::Id>(hit->id));
                                    }
                                    StartDragSession(std::move(session), selectedBaseObject);
                                    m_moving_handle = true;
                                    m_mouse_down = true;
                                    last_centerpos   = selectedBaseObject->GetBaseObjectScreenLocation().GetCenterPosition();
                                    last_worldrotate = glm::vec3(0.0f); // accumulated resets to 0 at session start
                                    last_worldscale  = selectedBaseObject->GetBaseObjectScreenLocation().GetScaleMatrix();
                                    xlights->GetOutputModelManager()->AddASAPWork(
                                        OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW,
                                        "LayoutPanel::ProcessLeftMouseClick3D-NewAPI");
                                    handledByNewApi = true;
                                }
                            }
                        }
                    }
                }

            }
            if (!handledByNewApi && !event.ControlDown() && !event.ShiftDown() && !event.AltDown()) {
                // click missed all handles on the currently
                // selected object. If the click landed on a different
                // body, switch selection to it (avoids needing to
                // click empty space first to unlatch). Walks Models
                // or ViewObjects depending on which tab is editing.
                glm::vec3 ray_origin;
                glm::vec3 ray_direction;
                GetMouseLocation(event.GetX(), event.GetY(), ray_origin, ray_direction);
                BaseObject* which_object = nullptr;
                float distance = 1000000000.0f;
                if (editing_models) {
                    for (const auto& it : modelPreview->GetModels()) {
                        if (it == selectedBaseObject) continue;
                        float intersection_distance = 1000000000.0f;
                        if (it->GetBaseObjectScreenLocation().HitTest3D(ray_origin, ray_direction, intersection_distance)) {
                            if (intersection_distance < distance) {
                                distance = intersection_distance;
                                which_object = it;
                            }
                        }
                    }
                } else {
                    for (const auto& it : xlights->AllObjects) {
                        ViewObject* vo = it.second;
                        if (vo == selectedBaseObject) continue;
                        if (!IsObjectEditable(vo)) continue;
                        float intersection_distance = 1000000000.0f;
                        if (vo->GetBaseObjectScreenLocation().HitTest3D(ray_origin, ray_direction, intersection_distance)) {
                            if (intersection_distance < distance) {
                                distance = intersection_distance;
                                which_object = vo;
                            }
                        }
                    }
                }
                bool hitSelectedObjectBody = false;
                if (selectedBaseObject != nullptr) {
                    float selDistance = 1000000000.0f;
                    hitSelectedObjectBody = selectedBaseObject->GetBaseObjectScreenLocation().HitTest3D(ray_origin, ray_direction, selDistance);
                }
                if (which_object != nullptr) {
                    // Clear the tree selection first; otherwise
                    // SelectBaseObjectInTree's Select() call adds
                    // the new model to the existing tree selection
                    // (multi-select tree control), leaving the old
                    // model still group-selected.
                    UnSelectAllModelsInTree();
                    SelectBaseObject(which_object);
                    if (selectedBaseObject != nullptr) {
                        selectionLatched = true;
                        highlightedBaseObject = selectedBaseObject;
                        selectedBaseObject->GetBaseObjectScreenLocation().SetActiveHandleToCentre();
                    }
                    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::ProcessLeftMouseClick3D-SwitchModel");
                } else if (hitSelectedObjectBody) {
                    m_mouse_down = true;
                } else if (IsControllersPageActive()) {
                    if (Model* clicked = FindNearestModel3D(event)) {
                        SwitchToModelsPageAndSelect(clicked);
                    }
                    m_mouse_down = true;
                } else {
                    m_pending_deselect_click = true;
                    m_mouse_down = true;
                }
            }
            else {
                m_mouse_down = true;
            }
        }
        else {
            if (editing_models) {
                SelectBaseObjectInTree(highlightedBaseObject);
            } else {
                SelectBaseObject(highlightedBaseObject);
                selectionLatched = true;
                // latch center handle immediately
                selectedBaseObject->GetBaseObjectScreenLocation().SetActiveHandleToCentre();
                xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::ProcessLeftMouseClick3D");
            }
        }
    }
    else {
        if (editing_models && !event.ControlDown() && !event.ShiftDown() && !event.AltDown()) {
            m_pending_deselect_click = true;
        } else if (IsControllersPageActive() && !event.ControlDown() && !event.ShiftDown() && !event.AltDown()) {
            if (Model* clicked = FindNearestModel3D(event)) {
                SwitchToModelsPageAndSelect(clicked);
            }
        }
        m_mouse_down = true;
    }

    m_last_mouse_x = event.GetX();
    m_last_mouse_y = event.GetY();

    if (selectedButton != nullptr) {
        //create a new model
        int wi, ht;
        modelPreview->GetVirtualCanvasSize(wi, ht);
        m_creating_bound_rect = false;
        const std::string& model_type = selectedButton->GetModelType();
        if (model_type != "DMX") {
            _newModel = CreateNewModel(model_type);
            _newModel->SetLayoutGroup(currentLayoutGroup);
        }
        else if (model_type == "DMX" && selectedDmxModelType != "") {
            _newModel = CreateNewModel(selectedDmxModelType);
            _newModel->SetLayoutGroup(currentLayoutGroup);
        }

        if (_newModel != nullptr) {
            m_moving_handle = true;
            if (model_type == "Poly Line") {
                m_polyline_active = true;
            }
            // also clear the tree control's selection.
            // UnSelectAllModels resets model-side flags but the
            // multi-select tree control still holds the previously-
            // selected model, so the new model is added to the
            // selection rather than replacing it.
            UnSelectAllModelsInTree();
            UnSelectAllModels();
            _newModel->Selected(true);
            _newModel->GetBaseObjectScreenLocation().SetActiveHandleToDefault();
            _newModel->GetBaseObjectScreenLocation().SetAxisTool(_newModel->GetBaseObjectScreenLocation().GetDefaultTool());
            selectionLatched = true;
            highlightedBaseObject = _newModel;
            selectedBaseObject = _newModel;
            // need to ensure the model stays selected
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "LayoutPanel::ProcessLeftMouseClick3D", _newModel, nullptr, _newModel->GetName());
            if (wi > 0 && ht > 0)
            {
                modelPreview->SetCursor(CursorTypeToWx(_newModel->InitializeLocation(m_polyline_create_handle, event.GetX(), event.GetY(), modelPreview)));
            }
            xlights->AbortRender();
            // open a placement DragSession. Session captures
            // the click intersection; mouse-move drives Update().
            handles::WorldRay clickRay{};
            GetMouseLocation(event.GetX(), event.GetY(), clickRay.origin, clickRay.direction);
            auto createSession = selectedBaseObject->GetBaseObjectScreenLocation().BeginCreate(
                _newModel->GetName(), clickRay, handles::ViewMode::ThreeD);
            if (createSession) {
                StartDragSession(std::move(createSession), _newModel);
                m_mouse_down = true;
                // Setup() before the first redraw so Nodes reflect
                // the click point. Without this, the initial render
                // shows stale CreateDefaultModel-time positions and
                // the model appears to jump when the first
                // mouse-move fires Setup later.
                _newModel->Setup();
                _newModel->IncrementChangeCount();
            }
            lastModelName = _newModel->name;
            modelPreview->SetAdditionalModel(_newModel);
        }
    }

    ShowPropGrid(true);
    modelPreview->SetFocus();

    if (event.ControlDown() && !event.ShiftDown())
    {
        glm::vec3 ray_origin;
        glm::vec3 ray_direction;
        GetMouseLocation(event.GetX(), event.GetY(), ray_origin, ray_direction);
        // if control key is down check to see if we are highlighting another model for group selection
        BaseObject* which_object = nullptr;
        float distance = 1000000000.0f;
        float intersection_distance = 1000000000.0f;
        if (editing_models) {
            for (size_t i = 0; i < modelPreview->GetModels().size(); i++)
            {
                if (modelPreview->GetModels()[i]->GetBaseObjectScreenLocation().HitTest3D(ray_origin, ray_direction, intersection_distance)) {
                    if (intersection_distance < distance) {
                        distance = intersection_distance;
                        which_object = modelPreview->GetModels()[i];
                    }
                }
            }
        }
        else {
            for (const auto& it : xlights->AllObjects) {
                ViewObject* view_object = it.second;
                if (!IsObjectEditable(view_object)) continue;
                if (view_object->GetBaseObjectScreenLocation().HitTest3D(ray_origin, ray_direction, intersection_distance)) {
                    if (intersection_distance < distance) {
                        distance = intersection_distance;
                        which_object = view_object;
                    }
                }
            }
        }
        if (which_object != nullptr)
        {
            bool mmWorkRequired = false;
            if (which_object->Highlighted()) {
                if (!which_object->GroupSelected() && !which_object->Selected()) {
                    if (editing_models) {
                        SelectBaseObjectInTree(which_object);
                    } else {
                        which_object->GroupSelected(true);
                        mmWorkRequired = true;
                    }
                } else if (which_object->GroupSelected()) {
                    which_object->GroupSelected(false);
                    which_object->Selected(true);
                    if (selectedBaseObject != nullptr) {
                        selectedBaseObject->GroupSelected(true);
                        selectedBaseObject->Selected(false);
                        selectedBaseObject->SelectHandle();
                        selectedBaseObject->GetBaseObjectScreenLocation().SetActiveHandle(std::nullopt);
                    }
                    selectedBaseObject = which_object;
                    highlightedBaseObject = selectedBaseObject;
                    selectedBaseObject->SelectHandle();
                    selectedBaseObject->GetBaseObjectScreenLocation().SetActiveHandleToCentre();
                    mmWorkRequired = true;
                } else if (which_object->Selected()) {
                    if (editing_models) {
                        UnSelectBaseObjectInTree(which_object);
                    } else {
                        which_object->Selected(false);
                        which_object->Highlighted(false);
                        which_object->SelectHandle();
                        which_object->GetBaseObjectScreenLocation().SetActiveHandle(std::nullopt);
                        selectedBaseObject = nullptr;

                        for (const auto& it : xlights->AllObjects) {
                            ViewObject* view_object = it.second;
                            if (view_object->GroupSelected()) {
                                selectedBaseObject = view_object;
                                break;
                            }
                        }
                        if (selectedBaseObject != nullptr) {
                            selectedBaseObject->GroupSelected(false);
                            selectedBaseObject->Selected(true);
                            selectedBaseObject->SelectHandle();
                            selectedBaseObject->GetBaseObjectScreenLocation().SetActiveHandleToCentre();
                            highlightedBaseObject = selectedBaseObject;
                        }
                        mmWorkRequired = true;
                    }
                }

                if (mmWorkRequired) {
                    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::ProcessLeftMouseClick3D");
                }
            }
        }
    } else if (event.ShiftDown()) {
        m_3d_lasso_fresh_start = !m_3d_lasso_shift_continuous;
        if (m_3d_lasso_fresh_start) {
            UnSelectAllModels(false);
        }
        m_3d_lasso_shift_continuous = false;
        m_creating_bound_rect = true;
        m_bound_start_x = event.GetX();
        m_bound_start_y = event.GetY();
        m_bound_end_x = m_bound_start_x;
        m_bound_end_y = m_bound_start_y;
    } else {
        m_creating_bound_rect = false;
        m_dragging = false;
    }
}

void LayoutPanel::OnPreviewLeftDown(wxMouseEvent& event)
{
    if (modelPreview->ViewCubeLeftDown(event)) {
        return;
    }
    if (CameraNavigation::LeftDownIsNavigation(GetNavigationStyle(), ModelPreview::ButtonsFromMouseEvent(event))) {
        // the left button joins a camera gesture here; it must not click whatever is under the cursor
        modelPreview->SetFocus();
        _navLeftDown = true;
        return;
    }
    _dragUndoTaken = false;
    EndSnap();
    bool clearedHighlight = false;
    for (auto m : modelPreview->GetModels()) {
        // Orange is a Controllers-page affordance; the visualiser's blue can be
        // showing on any page, so it clears on any preview click.
        if (m->NotOnController && IsControllersPageActive()) {
            m->NotOnController = false;
            clearedHighlight = true;
        }
        if (m->HighlightedInVisualiser) {
            m->HighlightedInVisualiser = false;
            clearedHighlight = true;
        }
    }
    if (clearedHighlight) {
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW,
            "LayoutPanel::OnPreviewLeftDown::ClearHighlights");
    }

    if (xlights->IsLayoutLocked()) {
        // Select only: no handle drags, moves, marquee or new models. The
        // drag flags stay clear, so mouse-move and mouse-up change nothing.
        ShowPropGrid(true);
        modelPreview->SetFocus();
        if (!event.ControlDown()) {
            UnSelectAllModelsInTree();
        }
        ViewObject* singleObject = editing_models ? nullptr : SelectSingleViewObject(event.GetX(), event.GetY());
        if (singleObject != nullptr) {
            SelectBaseObject(singleObject, true);
        } else if (Model* singleModel = editing_models ? SelectSingleModel(event.GetX(), event.GetY()) : nullptr; singleModel != nullptr) {
            SelectModelInTree(singleModel);
        }
        return;
    }

    if (m_polyline_active)
    {
        Model *m = _newModel;
        // close the prior vertex's drag session before
        // adding a new one, so the new vertex gets its own
        // session.
        if (m_dragSession) {
            m_dragSession->Commit();
            m_dragSession.reset();
        }
        m->AddHandle(modelPreview, event.GetX(), event.GetY());
        PolyLineModel* poly = dynamic_cast<PolyLineModel*>(m);
        poly->AddHandle();
        m->Reinitialize();
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                      OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                                                      OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewLeftDown");
        m_polyline_create_handle++;
        // Advance active_handle to the next Vertex. If we're not on
        // a vertex yet (model just created), start at vertex 0.
        auto& sloc = m->GetBaseObjectScreenLocation();
        const auto curActive = sloc.GetActiveHandleId();
        const int nextVertexIdx =
            (curActive && curActive->role == handles::Role::Vertex)
                ? curActive->index + 1
                : 0;
        handles::Id nextVertexId;
        nextVertexId.role = handles::Role::Vertex;
        nextVertexId.index = nextVertexIdx;
        sloc.SetActiveHandle(std::optional<handles::Id>(nextVertexId));
        // Open a new session on the just-added vertex.
        auto polyLoc = dynamic_cast<PolyPointScreenLocation*>(&sloc);
        if (polyLoc) {
            handles::WorldRay polyRay{};
            GetMouseLocation(event.GetX(), event.GetY(), polyRay.origin, polyRay.direction);
            auto polySession = polyLoc->BeginExtend(
                m->GetName(), polyRay,
                is_3d ? handles::ViewMode::ThreeD : handles::ViewMode::TwoD,
                nextVertexIdx);
            if (polySession) {
                StartDragSession(std::move(polySession), _newModel);
            }
        }
        return;
    }

    ShowPropGrid(true);
    modelPreview->SetFocus();

    if (is_3d) {
        ProcessLeftMouseClick3D(event);
        return;
    }

    // try descriptor-based 2D handle pick before any
    // Shift / Ctrl / Alt branches. Without this, Shift+click
    // routes to the marquee-select path and never reaches the
    // resize handle, which means aspect-ratio-locked resize
    // (which depends on Shift being held) is unreachable.
    {
        bool handledByNewApi = false;
        if (selectedBaseObject != nullptr) {
            // GetHandles / BeginDrag live on BaseObject, so view objects
            // (controller boxes) flow through the same 2D handle path as
            // models. `model` stays null for them - it is only needed for the
            // Model-Set defer below.
            BaseObject* obj = selectedBaseObject;
            Model* model = dynamic_cast<Model*>(selectedBaseObject);
            {
                handles::ViewParams view2d;  // 2D handles are at
                // fixed positions (no camera-zoom scaling), so the
                // default 60/4 ViewParams are fine.
                auto descriptors = obj->GetHandles(
                    handles::ViewMode::TwoD, handles::Tool::Translate, view2d);
                if (!descriptors.empty()) {
                    handles::ScreenProjection proj{
                        modelPreview->GetProjViewMatrix(),
                        modelPreview->getWidth(),
                        modelPreview->getHeight() };
                    handles::HitTestOptions opts;
                    opts.handleTolerance = 8.0f;
                    glm::vec2 mousePx{ static_cast<float>(event.GetX()),
                                       static_cast<float>(event.GetY()) };
                    if (auto hit = handles::HitTest(descriptors, proj, mousePx, opts)) {
                        // segment click → SelectSegment (2D).
                        if (hit->id.role == handles::Role::Segment) {
                            selectedBaseObject->GetBaseObjectScreenLocation().SelectSegment(hit->id.index);
                            modelPreview->SetCursor(wxCURSOR_DEFAULT);
                            xlights->GetOutputModelManager()->AddASAPWork(
                                OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW,
                                "LayoutPanel::OnPreviewLeftDown-NewAPI2D-Segment");
                            handledByNewApi = true;
                        } else {
                            // Model Sets: a centre-handle translate on a Set
                            // member routes through the body-drag path instead
                            // of a single-model session, so the whole Set
                            // moves (or stays frozen if a member is locked).
                            // Alt keeps the single-model session.
                            bool deferToSetDrag = false;
                            if (model != nullptr && hit->id.role == handles::Role::Move && !event.AltDown()) {
                                deferToSetDrag = xlights->AllModels.GetSetManager().GetSetContaining(model->GetName()) != nullptr;
                            }
                            handles::WorldRay startRay;
                            GetMouseLocation(event.GetX(), event.GetY(),
                                              startRay.origin, startRay.direction);
                            if (!deferToSetDrag) {
                                if (auto session = obj->BeginDrag(hit->id, startRay)) {
                                    xlights->AbortRender();
                                    if (selectedBaseObject != _newModel) {
                                        CreateUndoPoint(model != nullptr ? "SingleModel" : "SingleObject",
                                                        selectedBaseObject->name, "");
                                    }
                                    if (hit->id.role == handles::Role::Vertex ||
                                        hit->id.role == handles::Role::CurveControl) {
                                        // "Delete Point" acts on the selected vertex.
                                        obj->GetBaseObjectScreenLocation().SetActiveHandle(std::optional<handles::Id>(hit->id));
                                    }
                                    StartDragSession(std::move(session), selectedBaseObject);
                                    m_moving_handle = true;
                                    m_mouse_down = true;
                                    last_centerpos   = selectedBaseObject->GetBaseObjectScreenLocation().GetCenterPosition();
                                    last_worldrotate = glm::vec3(0.0f); // accumulated resets to 0 at session start
                                    last_worldscale  = selectedBaseObject->GetBaseObjectScreenLocation().GetScaleMatrix();
                                    xlights->GetOutputModelManager()->AddASAPWork(
                                        OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW,
                                        "LayoutPanel::OnPreviewLeftDown-NewAPI2D");
                                    handledByNewApi = true;
                                }
                            }
                        }
                    }
                }
            }
        }
        if (handledByNewApi) {
            return;
        }
    }

    if (event.ControlDown())
    {
        SelectMultipleModels(event.GetX(), event.GetY());
        m_dragging = true;
        m_previous_mouse_x = event.GetX();
        m_previous_mouse_y = event.GetY();
    }
    else if (event.ShiftDown())
    {
        m_creating_bound_rect = true;
        glm::vec3 ray_origin;
        glm::vec3 ray_direction;
        GetMouseLocation(event.GetX(), event.GetY(), ray_origin, ray_direction);
        m_bound_start_x = ray_origin.x;
        m_bound_start_y = ray_origin.y;
        m_bound_end_x = m_bound_start_x;
        m_bound_end_y = m_bound_start_y;
    }
    else if (event.AltDown())
    {
        // Alt+click on a model starts a single-model drag - the move handler
        // suppresses Model Set propagation while Alt is held, which is how a
        // member is repositioned within its Set. Alt+drag on empty space
        // pans the canvas, as before.
        std::vector<int> found;
        if (FindModelsClicked(event.GetX(), event.GetY(), found) > 0) {
            m_moving_handle = false;
            m_creating_bound_rect = false;
            Model* singleModel = SelectSingleModel(event.GetX(), event.GetY());
            if (singleModel != nullptr) {
                SelectModelInTree(singleModel);
                m_dragging = true;
            }
            m_previous_mouse_x = event.GetX();
            m_previous_mouse_y = event.GetY();
        } else {
            m_previous_mouse_x = event.GetX();
            m_previous_mouse_y = event.GetY();
            m_wheel_down = true;
        }
    }
    else if (selectedButton != nullptr)
    {
        //create a new model
        m_previous_mouse_x = event.GetX();
        m_previous_mouse_y = event.GetY();
        m_creating_bound_rect = false;
        const std::string& model_type = selectedButton->GetModelType();

        if (model_type != "DMX") {
            _newModel = CreateNewModel(model_type);
        }
        else if (model_type == "DMX" && selectedDmxModelType != "") {
            _newModel = CreateNewModel(selectedDmxModelType);
        }

        if (_newModel != nullptr) {
            m_moving_handle = true;
            _newModel->SetLayoutGroup(currentLayoutGroup);
            _newModel->SetControllerName(NO_CONTROLLER);
            if (model_type == "Poly Line") {
                m_polyline_active = true;
            }
            UnSelectAllModelsInTree();
            UnSelectAllModels();
            _newModel->Selected(true);
            // Latch active_handle to the screen location's default
            // handle. The polyline-extend branch reads
            // `GetActiveHandleId()` to compute the next vertex
            // index — without this latch the 2nd click would drag
            // vertex 0 instead of the newly-added trailing vertex.
            _newModel->GetBaseObjectScreenLocation().SetActiveHandleToDefault();
            _newModel->GetBaseObjectScreenLocation().SetAxisTool(_newModel->GetBaseObjectScreenLocation().GetDefaultTool());
            modelPreview->SetCursor(CursorTypeToWx(_newModel->InitializeLocation(m_polyline_create_handle, event.GetX(), event.GetY(), modelPreview)));
            // Open a 2D placement DragSession — mouse-move drives
            // Update() until the session commits.
            handles::WorldRay clickRay2d{};
            GetMouseLocation(event.GetX(), event.GetY(), clickRay2d.origin, clickRay2d.direction);
            auto createSession2d = _newModel->GetBaseObjectScreenLocation().BeginCreate(
                _newModel->GetName(), clickRay2d, handles::ViewMode::TwoD);
            if (createSession2d) {
                StartDragSession(std::move(createSession2d), _newModel);
                // See 3D path comment: rebuild Nodes immediately so
                // the first redraw after click reflects the click-
                // point position.
                _newModel->Setup();
                _newModel->IncrementChangeCount();
            }
            lastModelName = _newModel->name;
            modelPreview->SetAdditionalModel(_newModel);
        }
    }
    else
    {
        m_moving_handle = false;
        m_creating_bound_rect = false;

        if (!event.wxKeyboardState::ControlDown())
        {
            UnSelectAllModelsInTree();
        }

        // View objects first when this page edits them - otherwise a
        // controller box sitting over a model could never be picked.
        ViewObject* singleObject = editing_models ? nullptr : SelectSingleViewObject(event.GetX(), event.GetY());
        if (singleObject != nullptr) {
            SelectBaseObject(singleObject, true);
            m_dragging = true;
            m_previous_mouse_x = event.GetX();
            m_previous_mouse_y = event.GetY();
            return;
        }

        if (IsControllersPageActive() && !event.ControlDown() && !event.ShiftDown() && !event.AltDown()) {
            std::vector<int> found;
            if (FindModelsClicked(event.GetX(), event.GetY(), found) > 0) {
                SwitchToModelsPageAndSelect(modelPreview->GetModels()[found[0]]);
                m_dragging = true;
                m_previous_mouse_x = event.GetX();
                m_previous_mouse_y = event.GetY();
                return;
            }
        }

        Model* singleModel = editing_models ? SelectSingleModel(event.GetX(), event.GetY()) : nullptr;
        if (singleModel != nullptr)
        {
            SelectModelInTree(singleModel);
            m_dragging = true;
            m_previous_mouse_x = event.GetX();
            m_previous_mouse_y = event.GetY();
            xlights->SetStatusText(wxString::Format("x=%d y=%d", m_previous_mouse_x, m_previous_mouse_y));
        }
        else
        {
            m_creating_bound_rect = true;
            glm::vec3 ray_origin;
            glm::vec3 ray_direction;
            GetMouseLocation(event.GetX(), event.GetY(), ray_origin, ray_direction);
            m_bound_start_x = ray_origin.x;
            m_bound_start_y = ray_origin.y;
            m_bound_end_x = m_bound_start_x;
            m_bound_end_y = m_bound_start_y;
        }
    }
}

void LayoutPanel::OnPreviewLeftUp(wxMouseEvent& event)
{
    if (modelPreview->ViewCubeLeftUp(event, [this] { return GetSelectionBounds(); })) {
        return;
    }
    EndSnap();
    if (m_polyline_active) {
        m_mouse_down = false;
        SetMouseStateForModels(m_mouse_down);
        return;
    }

    if (_navLeftDown) {
        _navLeftDown = false;
        EndNavigation();
        return;
    }

    if (m_wheel_down)
    {
        m_wheel_down = false;
        return;
    }

    DropStaleDragSession();
    if (m_mouse_down && m_dragSession) {
        auto commit = m_dragSession->Commit();
        const bool dirty = commit.dirty != handles::DirtyField::None;
        m_dragSession.reset();
        if (dirty) {
            xlights->GetOutputModelManager()->AddASAPWork(
                OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                    OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                    OutputModelManager::WORK_RELOAD_PROPERTYGRID |
                    OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW,
                "LayoutPanel::OnPreviewLeftUp-NewAPI");
        }
    }

    if (is_3d && m_mouse_down) {
        if (selectedBaseObject != nullptr) {
            selectedBaseObject->GetBaseObjectScreenLocation().SetActiveAxis(ModelScreenLocation::MSLAXIS::NO_AXIS);
            selectedBaseObject->GetBaseObjectScreenLocation().SetActivePlane(ModelScreenLocation::MSLPLANE::NO_PLANE);
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewLeftDown");
        }
        modelPreview->SetCameraView(0, 0, true);
    }

    if (m_pending_deselect_click) {
        m_pending_deselect_click = false;
        const int tx = wxSystemSettings::GetMetric(wxSYS_DRAG_X, modelPreview);
        const int ty = wxSystemSettings::GetMetric(wxSYS_DRAG_Y, modelPreview);
        constexpr int kDefaultDragThreshold = 4;
        const int dragThresholdX = tx > 0 ? tx : kDefaultDragThreshold;
        const int dragThresholdY = ty > 0 ? ty : kDefaultDragThreshold;
        const int dx = std::abs(event.GetX() - m_last_mouse_x);
        const int dy = std::abs(event.GetY() - m_last_mouse_y);
        if (dx <= dragThresholdX && dy <= dragThresholdY) {
            if (editing_models) {
                UnSelectAllModelsInTree();
            } else {
                UnSelectAllModels();
            }
        }
    }

    m_mouse_down = false;
    SetMouseStateForModels(m_mouse_down);
    m_moving_handle = false;
    over_handle.reset();

    if (m_creating_bound_rect) {
        if (is_3d) {
            m_bound_end_x = event.GetX();
            m_bound_end_y = event.GetY();
            m_3d_lasso_shift_continuous = event.ShiftDown();
            if (m_3d_lasso_fresh_start) {
                // Fresh-start lasso: clear tree so only the new box items end up selected.
                if (editing_models) {
                    UnSelectAllModelsInTree();
                } else {
                    ActiveModelTree()->UnselectAll();
                }
            }
        } else {
            glm::vec3 ray_origin;
            glm::vec3 ray_direction;
            GetMouseLocation(event.GetX(), event.GetY(), ray_origin, ray_direction);
            m_bound_end_x = ray_origin.x;
            m_bound_end_y = ray_origin.y;
        }
        SelectAllInBoundingRect(event.ControlDown() && event.ShiftDown());
        m_creating_bound_rect = false;
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewLeftUp");
    }
    FinalizeModel();
}

static Model* GetXlightsModel(Model* model, std::string& last_model, xLightsFrame* xlights, bool& cancelled, bool download, wxProgressDialog* prog, int low, int high, ModelPreview* modelPreview, int& widthmm, int& heightmm, int& depthmm, std::vector<DownloadedModelInfo>* additionalModels = nullptr, std::vector<Model*>* additionalModelObjects = nullptr, std::map<std::string, Model*>* modelsByFileName = nullptr)
{
    pugi::xml_document doc;
    bool docLoaded = false;
    if (last_model.empty()) {
        if (download) {
            xlights->SuspendAutoSave(true);
            VendorModelDialog dlg(xlights, xlights->CurrentDir);
            xlights->SetCursor(wxCURSOR_WAIT);
            if (dlg.DlgInit(prog, low, high)) {
                if (prog != nullptr) {
                    prog->Update(100);
                }
                xlights->SetCursor(wxCURSOR_DEFAULT);
                if (dlg.ShowModal() == wxID_OK) {
                    xlights->SuspendAutoSave(false);
                    last_model = dlg.GetModelFile();
                    widthmm = dlg.GetModelWidthMM();
                    heightmm = dlg.GetModelHeightMM();
                    depthmm = dlg.GetModelDepthMM();

                    // Capture additional downloaded models (beyond the first) for batch placement.
                    // Always clear first so callers that reuse the vector don't see stale entries.
                    if (additionalModels != nullptr) {
                        additionalModels->clear();
                        const auto& allDownloaded = dlg.GetDownloadedModels();
                        if (allDownloaded.size() > 1) {
                            additionalModels->assign(allDownloaded.begin() + 1, allDownloaded.end());
                        }
                    }

                    if (last_model.empty()) {
                        DisplayError("Failed to download model file.");

                        cancelled = true;
                        return model;
                    }
                } else {
                    xlights->SuspendAutoSave(false);
                    cancelled = true;
                    return model;
                }
            } else {
                if (prog != nullptr)
                    prog->Hide();
                xlights->SetCursor(wxCURSOR_DEFAULT);
                xlights->SuspendAutoSave(false);
                cancelled = true;
                return model;
            }
        } else {
            std::string filename;
            if (auto* ui = xlights->GetUICallbacks()) {
                filename = ui->PromptForFile("Choose model file",
                    "xLights Model files (*.xmodel)|*.xmodel|LOR prop files (*.lff;*.lpf)|*.lff;*.lpf|General Device Type Format (*.gdtf)|*.gdtf");
            }
            if (filename.empty()) {
                cancelled = true;
                return model;
            }
            last_model = filename;

            std::string last_model_lower = last_model;
            std::transform(last_model_lower.begin(), last_model_lower.end(), last_model_lower.begin(), ::tolower);
            if (last_model_lower.ends_with(".xmodel")) {
                doc.load_file(last_model.c_str());
                {
                    pugi::xml_node modelElem = doc.document_element();
                    // Unwrap new-format <models> container to read model attributes
                    if (modelElem && std::string_view(modelElem.name()) == "models") {
                        modelElem = modelElem.first_child();
                    }
                    if (modelElem && !modelElem.attribute("name").empty()) {
                    docLoaded = true;
                    std::string modelName = modelElem.attribute("name").as_string("");

                    if (!modelElem.attribute("widthmm").empty()) {
                        widthmm = (int)std::strtol(modelElem.attribute("widthmm").as_string(""), nullptr, 10);
                    }
                    if (!modelElem.attribute("heightmm").empty()) {
                        heightmm = (int)std::strtol(modelElem.attribute("heightmm").as_string(""), nullptr, 10);
                    }
                    if (!modelElem.attribute("depthmm").empty()) {
                        depthmm = (int)std::strtol(modelElem.attribute("depthmm").as_string(""), nullptr, 10);
                    }

#ifdef __WXMSW__
                    if (!xlights->GetIgnoreVendorModelRecommendations()) {
#endif
                        std::string mappingJson = "https://raw.githubusercontent.com/xLightsSequencer/xLights/master/download/model_vendor_mapping.json";
                        std::string json = CachedFileDownloader::GetDefaultCache().GetFile(mappingJson, CACHETIME_DAY);
                        if (json == "") {
                            json = FileUtils::GetResourcesDir() + "/model_vendor_mapping.json";
                        }
                        if (json != "" && !FileExists(json)) {
                            json = "";
                        }
                        if (json != "") {
                            try {
                                std::ifstream file(json);
                                if (file.is_open()) {
                                    nlohmann::json origJson = nlohmann::json::parse(file);

                                    VendorModelDialog* dlg = nullptr;
#ifndef __WXMSW__
                                    bool block = false;
#endif
                                    std::string vendorBlock;
                                    for (auto& [name, v] : origJson["mappings"].items()) {
                                        bool matches = false;
                                        std::string newModelName = modelName;
                                        bool localBlock = false;
                                        if (v.contains("regex") && v["regex"].get<bool>()) {
                                            try {
                                                std::regex regex(name);
                                                std::string modelNameStr = modelName;
                                                if (std::regex_search(modelNameStr, regex)) {
                                                    std::string nmodel = v["model"].get<std::string>();
                                                    newModelName = std::regex_replace(modelNameStr, regex, nmodel);
                                                    matches = true;
                                                    if (v.contains("block")) {
                                                        localBlock = v["block"].get<bool>();
                                                    }
                                                }
                                            } catch (std::regex_error&) {
                                            }
                                        } else if (name == modelName) {
                                            matches = true;
                                            newModelName = v["model"].get<std::string>();
                                            if (v.contains("block")) {
                                                localBlock = v["block"].get<bool>();
                                            }
                                        }
                                        if (matches) {
                                            std::string vendor = v["vendor"].get<std::string>();
                                            if (dlg == nullptr) {
                                                dlg = new VendorModelDialog(xlights, xlights->CurrentDir);
                                                UNUSED(dlg->DlgInit(prog, low, high));
                                            }
                                            if (localBlock) {
                                                vendorBlock = vendor;
#ifndef __WXMSW__
                                                block = true;
#endif
                                            }
                                            if (dlg->FindModelFile(vendor, newModelName)) {
                                                if (localBlock) {
                                                    std::string msg = "'" + vendor + "' provides a certified model for '" + newModelName + "' in the xLights downloads.  The " + "vendor has requested that the model they provide be the model that is used." + "Use the Vendor provided model instead?";
                                                    if (auto* ui = xlights->GetUICallbacks()) {
                                                        if (ui->PromptYesNo(msg, "Use Vendor Certified Model?")) {
                                                            last_model = dlg->GetModelFile();
                                                        } else {
                                                            last_model = "";
                                                        }
                                                    }
                                                    docLoaded = false;
                                                    break;
                                                } else if (!xlights->GetIgnoreVendorModelRecommendations()) {
                                                    std::string msg = "xLights found a '" + vendor + "' provided and certified model for '" + newModelName + "' in the xLights downloads.  The " + "Vendor provided models are strongly recommended by the vendor due to their claimed quality and ease of use.\n\nWould you prefer to " + "use the Vendor provided model instead?";
                                                    if (auto* ui = xlights->GetUICallbacks()) {
                                                        if (ui->PromptYesNo(msg, "Use Vendor Certified Model?")) {
                                                            last_model = dlg->GetModelFile();
                                                            docLoaded = false;
                                                            break;
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
#ifndef __WXMSW__
                                    if (block) {
                                        std::string msg = "'" + vendorBlock + "' has requested that the models they provide be the models that are used.";
                                        if (auto* ui = xlights->GetUICallbacks()) {
                                            ui->ShowMessage(msg, "Loading of Model Blocked");
                                        }
                                        last_model = "";
                                    }
#endif
                                    if (dlg) {
                                        delete dlg;
                                    }
                                }
                            }
                            catch (nlohmann::json::parse_error& ) {
                            }
                        }

#ifdef __WXMSW__
                    }
#endif

                }
                } // end modelElem scope
            }
        }
    }
    std::string last_model_lc = last_model;
    std::transform(last_model_lc.begin(), last_model_lc.end(), last_model_lc.begin(), ::tolower);
    if (last_model_lc.ends_with(".gdtf")) {
        wxFileInputStream fin(last_model);
        wxZipInputStream zin(fin);
        std::vector<char> description;
        bool haveDescription = false;
        // gobo and other wheel images, by file name inside wheels/
        std::map<std::string, std::vector<uint8_t>> wheelFiles;
        for (wxZipEntry* ent = zin.GetNextEntry(); ent != nullptr; ent = zin.GetNextEntry()) {
            wxString name = ent->GetName(wxPATH_UNIX);
            bool isDescription = name == "description.xml";
            bool isWheel = name.StartsWith("wheels/") && !ent->IsDir();
            if (isDescription || isWheel) {
                wxMemoryOutputStream memStream;
                zin.Read(memStream);
                size_t sz = memStream.GetLength();
                if (isDescription) {
                    description.resize(sz);
                    memStream.CopyTo(description.data(), sz);
                    haveDescription = true;
                } else {
                    std::vector<uint8_t> bytes(sz);
                    memStream.CopyTo(bytes.data(), sz);
                    wheelFiles[name.Mid(7).ToStdString()] = std::move(bytes);
                }
            }
            delete ent;
        }
        if (haveDescription) {
            pugi::xml_document gdtf_doc;
            gdtf_doc.load_buffer(description.data(), description.size());

            XmlSerialize::GdtfModelData gdtfData;
            if (XmlSerialize::ParseGdtfDescriptionXml(gdtf_doc, xlights->AllModels, xlights->GetUICallbacks(), cancelled, gdtfData)) {
                XmlSerialize::ExtractGdtfWheelMedia(gdtfData, wheelFiles, xlights->GetShowDirectory());
                model = XmlSerialize::CreateDmxModelFromGdtfData(model, gdtfData, xlights->AllModels);
            } else {
                cancelled = true;
            }
        }
        return model;
    } else if (!last_model_lc.ends_with(".xmodel")) {
        return model;
    }

    if (!docLoaded) {
        doc.load_file(last_model.c_str());
    }
    XModelFiles::Unpack(doc.document_element(), xlights->GetShowDirectory());
    if (doc.document_element()) {
        pugi::xml_node root = doc.document_element();

        model->SetStartChannel("1");
        try {
            model = model->CreateDefaultModelFromSavedModelNode(model, root, xlights->AllModels, cancelled);
        } catch (const std::exception& e) {
            // A downloaded/imported model file with an unrecognized or malformed type
            // throws out of the deserializer; xLights has no surrounding handler so it
            // escapes to the main loop and is treated as a crash. Cancel the import
            // cleanly instead (FinalizeModel deletes the in-flight model on cancel).
            spdlog::error("Unable to load model from '{}': {}", last_model, e.what());
            DisplayError("Unable to load model file:\n" + std::string(e.what()));
            cancelled = true;
            // CreateDefaultModelFromSavedModelNode deletes the passed-in model
            // before deserializing, so on a throw `model` is already freed;
            // returning it non-null makes FinalizeModel's cancel path delete
            // it a second time.
            model = nullptr;
        }

        if (!cancelled && model != nullptr) {
            // Reset controller name to NO_CONTROLLER so ReworkStartChannel auto-assigns
            // a correct start channel. Downloaded/imported xmodel files store vendor-specific
            // channel assignments that are not appropriate for the user's setup.
            // The deserialized model object has _controllerName="" (C++ default), not
            // NO_CONTROLLER, which causes ReworkStartChannel to treat it as a fixed reference
            // point rather than auto-assigning it, leaving it stuck at channel 1.
            // Models with individual start channels and models using @/> model-relative
            // references are exempt - those are intentional and must be preserved.
            const std::string& sc = model->GetModelStartChannel();
            if (!model->HasIndividualStartChannels() && (sc.empty() || (sc[0] != '@' && sc[0] != '>')))
                model->SetControllerName(NO_CONTROLLER, true);

            // For multi-model xmodel files (<models> root with multiple children), load
            // each additional sibling into additionalModelObjects so FinalizeModel can
            // place them alongside the primary model.
            if (additionalModelObjects != nullptr && strcmp(root.name(), "models") == 0) {
                auto applyWorldPos = [](Model* m, const pugi::xml_node& n) {
                    m->GetBaseObjectScreenLocation().SetWorldPosition(glm::vec3(
                        n.attribute("WorldPosX").as_float(0.0f),
                        n.attribute("WorldPosY").as_float(0.0f),
                        n.attribute("WorldPosZ").as_float(0.0f)));
                };

                pugi::xml_node primaryNode = root.first_child();
                while (primaryNode && primaryNode.type() != pugi::node_element)
                    primaryNode = primaryNode.next_sibling();
                if (primaryNode) {
                    applyWorldPos(model, primaryNode);
                    if (modelsByFileName != nullptr)
                        (*modelsByFileName)[primaryNode.attribute("name").as_string()] = model;
                }

                for (pugi::xml_node child = primaryNode ? primaryNode.next_sibling() : pugi::xml_node(); child; child = child.next_sibling()) {
                    if (child.type() != pugi::node_element) continue;
                    bool extraCancelled = false;
                    xlights->GetOutputModelManager()->DisableASAPWork(true);
                    Model* extraModel = xlights->AllModels.CreateDefaultModel("Custom", "1");
                    xlights->GetOutputModelManager()->DisableASAPWork(false);
                    if (extraModel == nullptr) continue;
                    extraModel->SetStartChannel("1");
                    try {
                        extraModel = extraModel->CreateDefaultModelFromSavedModelNode(extraModel, child, xlights->AllModels, extraCancelled);
                    } catch (const std::exception& e) {
                        // the callee already deleted extraModel before throwing
                        spdlog::error("Unable to load additional model: {}", e.what());
                        continue;
                    }
                    if (extraCancelled || extraModel == nullptr) continue;
                    const std::string& extraSc = extraModel->GetModelStartChannel();
                    if (!extraModel->HasIndividualStartChannels() && (extraSc.empty() || (extraSc[0] != '@' && extraSc[0] != '>'))) {
                        extraModel->SetControllerName(NO_CONTROLLER, true);
                    }
                    applyWorldPos(extraModel, child);
                    additionalModelObjects->push_back(extraModel);
                    if (modelsByFileName != nullptr)
                        modelsByFileName->emplace(child.attribute("name").as_string(), extraModel);
                }
            }
        }

        if (!cancelled)
            return model;
    }
    return model;
}

// Set for the duration of FinalizeModel. Read by the preview mouse-move
// handlers, which run on the same state FinalizeModel is mutating whenever one
// of FinalizeModel's modal pumps dispatches a motion event.
static bool inFinalize = false;

bool LayoutPanel::IsFinalizingModel()
{
    return inFinalize;
}

void LayoutPanel::CancelNewModel()
{
    // Inside FinalizeModel's pumps the outer call owns _newModel until it
    // returns.
    if (inFinalize) {
        return;
    }
    m_dragSession.reset();
    EndSnap();
    m_moving_handle = false;
    m_dragging = false;
    m_creating_bound_rect = false;
    m_polyline_active = false;
    m_over_handle.reset();
    m_polyline_create_handle = NO_HANDLE;
    if (_newModel == nullptr) {
        return;
    }
    Model* m = _newModel;
    _newModel = nullptr;
    if (modelPreview->GetAdditionalModel() == m) {
        modelPreview->SetAdditionalModel(nullptr);
    }
    if (highlightedBaseObject == m) {
        highlightedBaseObject = nullptr;
    }
    if (selectedBaseObject == m) {
        selectedBaseObject = nullptr;
        _propertyAdapter.reset();
    }
    // Never added to AllModels, so no render job can hold it.
    delete m;
    modelPreview->SetCursor(wxCURSOR_DEFAULT);
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "CancelNewModel");
}

// Swaps the matrix being placed for a custom model wired as the prompt asked.
// Everything that points at the matrix moves over before it is freed.
void LayoutPanel::ReplaceNewMatrixWithCustom(MatrixModel& matrix, const NewMatrixDialog& dlg)
{
    xlights->GetOutputModelManager()->DisableASAPWork(true);
    Model* custom = matrix.CreateCustomModel(dlg.GetPortStarts());
    xlights->GetOutputModelManager()->DisableASAPWork(false);
    if (custom == nullptr) {
        spdlog::error("LayoutPanel: could not make a custom model from the new matrix '{}'.", matrix.GetName());
        return;
    }
    custom->Selected(true);
    custom->GetBaseObjectScreenLocation().SetActiveHandleToDefault();
    custom->GetBaseObjectScreenLocation().SetAxisTool(handles::Tool::Translate);
    if (highlightedBaseObject == &matrix) {
        highlightedBaseObject = custom;
    }
    if (selectedBaseObject == &matrix) {
        _propertyAdapter.reset();
        selectedBaseObject = custom;
    }
    if (modelPreview->GetAdditionalModel() == &matrix) {
        modelPreview->SetAdditionalModel(custom);
    }
    _newModel = custom;
    delete &matrix;
}

void LayoutPanel::FinalizeModel()
{
    xlights->AddTraceMessage("In LayoutPanel::FinalizeModel");
    // Re-entrancy guard. FinalizeModel both pumps the event loop (AbortRender,
    // modal Download / wxProgressDialog, wxMessageBox prompts in GetXlightsModel,
    // ASAP-work dispatch) and mutates _newModel mid-flight. A second
    // OnPreviewLeftUp / Escape / Return delivered during one of those pumps
    // re-enters here, dereferences _newModel after the outer call has freed or
    // reassigned it, and crashes on the vtable read in SetAxisTool. Windows
    // bucket f6bdc90020 (7 reports, still regressing in dev). Drop the
    // re-entrant call — the outer pass will finish the work.
    if (inFinalize) {
        spdlog::warn("LayoutPanel::FinalizeModel called re-entrantly; ignoring inner call.");
        return;
    }
    struct InFinalizeGuard {
        bool& flag;
        InFinalizeGuard(bool& f) : flag(f) { flag = true; }
        ~InFinalizeGuard() { flag = false; }
    } guard(inFinalize);
    // FinalizeModel adds (or deletes, on the cancel paths) the in-flight
    // _newModel; both can race a render job that already snapshotted the
    // model list. Match the pattern used by the other model-mutation
    // entry points (Delete/Replace/Group) and stop the renderer first.
    // A timed-out abort leaves render jobs holding Model*, so the add (or the
    // cancel-path delete) below is not safe; leave _newModel pending and let
    // the user retry rather than mutating the model list under live workers.
    if (!xlights->AbortRender()) {
        spdlog::error("LayoutPanel::FinalizeModel: render would not drain; leaving the new model uncommitted.");
        return;
    }
    // discard any active drag session before mutating mPos.
    // FinalizeModel's polyline DeleteHandle below shrinks mPos, so a
    // session pointing at the trailing vertex would crash on the
    // next mouse-move SetPoint.
    if (m_dragSession) {
        m_dragSession.reset();
    }
    if (m_polyline_active && m_polyline_create_handle > 1) {
        Model *m = _newModel;
        // dynamic_cast below returns null when _newModel isn't a polyline,
        // but m_polyline_active was true. That state invariant (polyline-
        // active <=> _newModel is a polyline) can drift when an
        // in-progress create gets interrupted — e.g. selectedButton swaps
        // mid-gesture, an error path nulls _newModel, or _newModel is
        // re-assigned to a different model type without resetting
        // m_polyline_active. Top Windows crash bucket as of 2026.08: 20
        // reports across 2 reporters all hit the unguarded
        // plm->ClearPolyLineCreate() below. Fall through to the normal
        // state cleanup at the bottom of the function so we don't leave
        // the polyline flags set.
        PolyLineModel* plm = dynamic_cast<PolyLineModel*>(m);
        if (m != nullptr && plm != nullptr)
        {
            xlights->AddTraceMessage("LayoutPanel::FinalizeModel Polyline deleting handle.");
            m->DeleteHandle(m_polyline_create_handle);

            plm->ClearPolyLineCreate(); // disable the auto-distribute node feature
            if (plm->GetNumHandles() < 2) {
                // If we end up with less than 2 points then we destroy the polyline
                highlightedBaseObject = nullptr;
                selectedBaseObject = nullptr;
                modelPreview->SetAdditionalModel(nullptr);
                delete _newModel;
                _newModel = nullptr;
                xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS |
                                                              OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "FinalizeModel");
            }
        } else if (m != nullptr) {
            spdlog::warn("LayoutPanel::FinalizeModel: m_polyline_active true but _newModel is not a PolyLineModel (got '{}'); clearing polyline state.", m->GetName());
        }
    }
    m_moving_handle = false;
    m_dragging = false;
    m_polyline_active = false;
    m_over_handle.reset();
    m_polyline_create_handle = NO_HANDLE;

    if (_newModel != nullptr) {
        xlights->AddTraceMessage("LayoutPanel::FinalizeModel New model is not null.");
        _newModel->GetBaseObjectScreenLocation().SetAxisTool(handles::Tool::Translate);
        // cache the selected button as it may change during a download or some such event
        auto b = selectedButton;
        std::vector<DownloadedModelInfo> additionalModels;
        std::vector<Model*> additionalModelObjects;
        std::map<std::string, Model*> modelsByFileName;
        glm::vec3 firstModelPos(0.0f);
        glm::vec3 multiModelAnchor(0.0f);
        const bool importingFile = b != nullptr && (b->GetModelType() == "Import Custom" || b->GetModelType() == "Download");
        if (importingFile)
        {
            xlights->AddTraceMessage("LayoutPanel::FinalizeModel We were downloading or importing.");
            xlights->AllModels.ClearImportRecord();
            bool cancelled = false;
            auto pos = _newModel->GetBaseObjectScreenLocation().GetWorldPosition();
            firstModelPos = pos;

            wxProgressDialog* prog = nullptr;
            if (b->GetModelType() == "Download")
            {
                prog = new wxProgressDialog("Model download", "Downloading models ...", 100, this, wxPD_APP_MODAL | wxPD_AUTO_HIDE);
                prog->Show();
                prog->CenterOnParent();
            }
            auto oldNewModel = _newModel;
            auto oldam = modelPreview->GetAdditionalModel();
            modelPreview->SetAdditionalModel(nullptr); // just in case we delete the model

            // GetXlightsModel frees the model it is handed and pumps the event loop
            // before it returns the replacement (progress dialog, import prompts), so
            // ASAP work dispatched from that pump runs while oldNewModel is already
            // gone. resetPropertyGrid reads selectedBaseObject unconditionally and
            // faulted in __dynamic_cast on the freed model. Drop the references for
            // the duration and repoint them at whatever comes back - the same reason
            // the additional-model pointer above is cleared.
            const bool highlightWasNewModel = (highlightedBaseObject == oldNewModel);
            const bool selectionWasNewModel = (selectedBaseObject == oldNewModel);
            if (highlightWasNewModel) {
                highlightedBaseObject = nullptr;
            }
            if (selectionWasNewModel) {
                selectedBaseObject = nullptr;
                _propertyAdapter.reset();
            }

            int widthmm = -1;
            int heightmm = -1;
            int depthmm = -1;

            _newModel = GetXlightsModel(_newModel, _lastXlightsModel, xlights, cancelled, b->GetModelType() == "Download", prog, 0, 99, modelPreview, widthmm, heightmm, depthmm, &additionalModels, &additionalModelObjects, &modelsByFileName);

            if (highlightWasNewModel) {
                highlightedBaseObject = _newModel;
            }
            if (selectionWasNewModel) {
                selectedBaseObject = _newModel;
            }

            // These statements ensure the Additional model and _newModel pointers are all ok and any unnecessary models is cleaned up
            if (_newModel != oldNewModel) {
                // model was changed

                if (oldam == oldNewModel) {
                    modelPreview->SetAdditionalModel(_newModel);
                    oldam = nullptr;
                }
                else {
                    modelPreview->SetAdditionalModel(oldam);
                }
                // dont delete the oldNewModel as it should already be deleted
                //delete oldNewModel;
                oldNewModel = nullptr;
            }
            else {
                modelPreview->SetAdditionalModel(oldam);
            }

            if (cancelled || _newModel == nullptr) {
                // Clear the additional model BEFORE deleting the progress dialog,
                // since deleting the dialog can pump events that would try to render
                // the model we are about to delete
                modelPreview->SetAdditionalModel(nullptr);

                // Now safe to delete the progress dialog
                if (prog != nullptr) {
                    delete prog;
                }

                _lastXlightsModel = "";
                xlights->AddTraceMessage("LayoutPanel::FinalizeModel Downloading or importing cancelled.");
                xlights->GetOutputModelManager()->ClearSelectedModel();
                xlights->AddTraceMessage("LayoutPanel::FinalizeModel Additional model cleared.");
                if (_newModel != nullptr) {
                    if (highlightedBaseObject == _newModel) {
                        highlightedBaseObject = nullptr;
                    }
                    if (selectedBaseObject == _newModel) {
                        selectedBaseObject = nullptr;
                    }
                    xlights->AddTraceMessage("LayoutPanel::FinalizeModel About to delete newModel.");
                    auto* modelToDelete = _newModel;
                    _newModel = nullptr;
                    delete modelToDelete;
                    xlights->AddTraceMessage("LayoutPanel::FinalizeModel newModel successfully deleted.");
                }
                xlights->AddTraceMessage("LayoutPanel::Model deleted.");
                modelPreview->SetCursor(wxCURSOR_DEFAULT);
                b->SetState(0);
                selectedButton = nullptr;
                xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS |
                                                              OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "FinalizeModel");
                return;
            }

            // we get rid of progress dialog here (non-cancel path)
            if (prog != nullptr) {
                delete prog;
            }

            if (!additionalModelObjects.empty()) {
                glm::vec3 primaryOrigPos = _newModel->GetBaseObjectScreenLocation().GetWorldPosition();
                float anchorX = primaryOrigPos.x;
                float anchorY = primaryOrigPos.y;
                float anchorZ = primaryOrigPos.z;
                for (Model* em : additionalModelObjects) {
                    if (em == nullptr) continue;
                    glm::vec3 ep = em->GetBaseObjectScreenLocation().GetWorldPosition();
                    anchorX = std::min(anchorX, ep.x);
                    anchorY = std::min(anchorY, ep.y);
                    anchorZ = std::min(anchorZ, ep.z);
                }
                multiModelAnchor = glm::vec3(anchorX, anchorY, anchorZ);
                glm::vec3 adjustedPos(pos.x + (primaryOrigPos.x - anchorX),
                                      pos.y + (primaryOrigPos.y - anchorY),
                                      pos.z + (primaryOrigPos.z - anchorZ));
                if (_newModel->GetDisplayAs() == DisplayAsType::PolyLine) {
                    _newModel->SetPosition(adjustedPos.x, adjustedPos.y);
                } else {
                    _newModel->GetBaseObjectScreenLocation().SetWorldPosition(adjustedPos);
                }
            } else {
                if (_newModel->GetDisplayAs() == DisplayAsType::PolyLine) {
                    _newModel->SetPosition(pos.x, pos.y);
                } else {
                    _newModel->GetBaseObjectScreenLocation().SetWorldPosition(pos);
                }
            }
            if (b->GetState() == 1)
            {
                _lastXlightsModel = "";
            }
        }
        if (b != nullptr && b->GetModelType() == "Matrix") {
            if (auto* matrix = dynamic_cast<MatrixModel*>(_newModel)) {
                NewMatrixDialog dlg(this);
                if (dlg.ShowModal() == wxID_OK && _newModel == matrix) {
                    dlg.SaveAsDefaults();
                    matrix->SetVertical(dlg.IsVertical());
                    // Size first: the string split is worked out from the final size.
                    matrix->SetMatrixSize(dlg.GetMatrixWidth(), dlg.GetMatrixHeight());
                    matrix->SetMatrixPorts(dlg.WantsCustomModel() ? 1 : dlg.GetStrings());
                    matrix->Setup();
                    if (dlg.WantsCustomModel()) {
                        ReplaceNewMatrixWithCustom(*matrix, dlg);
                    }
                }
            }
        }
        xlights->AddTraceMessage("LayoutPanel::FinalizeModel Adding the model.");
        CreateUndoPoint("All", "", "");
        xlights->AllModels.AddModel(_newModel);
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS, "FinalizeModel");

        _newModel->SetLayoutGroup(currentLayoutGroup == "All Models" ? "Default" : currentLayoutGroup);

        if (!additionalModelObjects.empty()) {
            for (Model* extraModel : additionalModelObjects) {
                if (extraModel == nullptr) continue;
                std::string uniqueName = xlights->AllModels.GenerateModelName(extraModel->name);
                extraModel->name = uniqueName;
                glm::vec3 origPos = extraModel->GetBaseObjectScreenLocation().GetWorldPosition();
                glm::vec3 newPos(firstModelPos.x + (origPos.x - multiModelAnchor.x),
                                 firstModelPos.y + (origPos.y - multiModelAnchor.y),
                                 firstModelPos.z + (origPos.z - multiModelAnchor.z));
                extraModel->GetBaseObjectScreenLocation().SetWorldPosition(newPos);
                extraModel->SetLayoutGroup(currentLayoutGroup == "All Models" ? "Default" : currentLayoutGroup);
                xlights->AllModels.AddModel(extraModel);
            }
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS, "FinalizeModel");
        }

        if (importingFile) {
            // Every model of the first file is in the show now; point their
            // references to each other at the names they were given.
            std::map<std::string, std::string> renames;
            for (const auto& [fileName, m] : modelsByFileName) {
                renames[fileName] = m->GetName();
            }
            if (!xlights->AllModels.RemapImportedReferences(renames).empty()) {
                xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS, "FinalizeModel");
            }
        }

        // Process additional models from multi-select download
        if (!additionalModels.empty()) {
            // Space each model by the actual width of its left neighbour (in layout units)
            // plus a small padding, so batch placement scales with model size rather than
            // using a single magic offset for every model.
            constexpr float BATCH_PLACEMENT_PADDING = 50.0f;
            constexpr float BATCH_PLACEMENT_MIN_OFFSET = 100.0f;

            float previousWidth = std::max(_newModel->GetRestorableMWidth(), BATCH_PLACEMENT_MIN_OFFSET);
            float currentX = firstModelPos.x + previousWidth + BATCH_PLACEMENT_PADDING;

            for (const auto& modelInfo : additionalModels) {
                // Each file's models refer to each other only; whatever happens
                // to this one, its names are applied and forgotten before the next.
                struct RemapWhenDone {
                    ModelManager& models;
                    ~RemapWhenDone() { models.RemapImportedReferences(); }
                } remapWhenDone{ xlights->AllModels };
                std::string extraModelPath = modelInfo.modelFile;
                if (extraModelPath.empty()) continue;

                std::string extraModelLower = extraModelPath;
                std::transform(extraModelLower.begin(), extraModelLower.end(), extraModelLower.begin(),
                               [](unsigned char c) { return std::tolower(c); });
                if (!extraModelLower.ends_with(".xmodel")) continue;

                pugi::xml_document extraDoc;
                extraDoc.load_file(extraModelPath.c_str());
                if (!extraDoc.document_element()) continue;
                XModelFiles::Unpack(extraDoc.document_element(), xlights->GetShowDirectory());

                bool extraCancelled = false;
                xlights->GetOutputModelManager()->DisableASAPWork(true);
                Model* extraModel = xlights->AllModels.CreateDefaultModel("Custom", "1");
                xlights->GetOutputModelManager()->DisableASAPWork(false);

                if (extraModel == nullptr) continue;

                extraModel->SetStartChannel("1");
                // CreateDefaultModelFromSavedModelNode takes ownership of extraModel and deletes
                // it internally before returning a newly deserialized model. On failure it returns
                // nullptr having already freed the passed-in pointer, so we must NOT delete
                // extraModel here (would double-delete). Match the primary model path which also
                // just returns without manual cleanup. The deserializer throws on a malformed
                // file (after freeing extraModel), so catch it or it escapes FinalizeModel.
                try {
                    extraModel = extraModel->CreateDefaultModelFromSavedModelNode(extraModel, extraDoc.document_element(), xlights->AllModels, extraCancelled);
                } catch (const std::exception& e) {
                    spdlog::error("Unable to load additional model from '{}': {}", extraModelPath, e.what());
                    continue;
                }

                if (extraCancelled || extraModel == nullptr) {
                    continue;
                }

                // Reset controller name to NO_CONTROLLER so ReworkStartChannel auto-assigns
                // a correct start channel (matches behavior in GetXlightsModel for the primary model)
                extraModel->SetControllerName(NO_CONTROLLER, true);

                extraModel->GetBaseObjectScreenLocation().SetWorldPosition(glm::vec3(currentX, firstModelPos.y, firstModelPos.z));
                extraModel->SetLayoutGroup(currentLayoutGroup == "All Models" ? "Default" : currentLayoutGroup);
                xlights->AllModels.AddModel(extraModel);

                // Advance past this model's own width so the next one sits beside it
                float thisWidth = std::max(extraModel->GetRestorableMWidth(), BATCH_PLACEMENT_MIN_OFFSET);
                currentX += thisWidth + BATCH_PLACEMENT_PADDING;
            }
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS, "FinalizeModel");
        }

        if (importingFile) {
            const std::string renamed = xlights->AllModels.ImportedNameChangesMessage();
            xlights->AllModels.ClearImportRecord();
            if (!renamed.empty()) {
                // A message box runs a nested event loop; let the import finish
                // first so the preview never repaints a half-added model.
                CallAfter([this, renamed]() {
                    if (auto* ui = xlights->GetUICallbacks()) {
                        ui->ShowMessage(renamed, "Names Changed");
                    }
                });
            }
        }

        modelPreview->SetCursor(wxCURSOR_DEFAULT);
        modelPreview->SetAdditionalModel(nullptr);
        if ((b != nullptr && b->GetState() == 1) || selectedDmxModelType != "") {
            xlights->AddTraceMessage("LayoutPanel::FinalizeModel Exiting done.");
            std::string name = _newModel->name;
            _newModel = nullptr;
            if (b != nullptr) {  // needed if dmx model type
                b->SetState(0);
            }
            selectedButton = nullptr;
            selectedBaseObject = nullptr;
            selectedDmxModelType = "";
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS, "FinalizeModel", nullptr, nullptr, name);
            //SelectBaseObject(name);            SelectBaseObject3D();
        }
        else {
            xlights->AddTraceMessage("LayoutPanel::FinalizeModel Exiting but can draw another model.");
            _newModel = nullptr;
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS, "FinalizeModel");
        }
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_MODELLIST |
                                                      OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "FinalizeModel");
    }
}

void LayoutPanel::OnPreviewMouseLeave(wxMouseEvent& event)
{
    modelPreview->ViewCubeLeave();
    m_dragging = false;
    m_wheel_down = false;
    _navLeftDown = false;
    _navRightPending = false;
    EndNavigation();
}

void LayoutPanel::OnPreviewMouseWheelDown(wxMouseEvent& event)
{
    m_previous_mouse_x = event.GetX();
    m_previous_mouse_y = event.GetY();
    m_wheel_down = true;
}

void LayoutPanel::OnPreviewMouseWheelUp(wxMouseEvent& event)
{
    m_wheel_down = false;
    EndNavigation();
}
void LayoutPanel::OnPreviewMotion3DButtonEvent(wxCommandEvent &event) {
    
    if (event.GetString() == "BUTTON_MENU") {
        wxMouseEvent evt;
        ShowPreviewContextMenu(evt);
    } else {
        modelPreview->OnMotion3DButtonEvent(event);
        /*
        int gSize = selectedTreeGroups.size();
        int smSize = selectedTreeSubModels.size();
        if (selectedBaseObject != nullptr && gSize == 0 && smSize == 0) {
        } else {
        }
        */
    }
}

void LayoutPanel::OnPreviewMotion3D(Motion3DEvent &event) {
    int gSize = selectedTreeGroups.size();
    int smSize = selectedTreeSubModels.size();
    if (selectedBaseObject != nullptr && gSize == 0 && smSize == 0 && !event.ControlDown() && !event.RawControlDown()) {
        if (!xlights->AbortRender()) return;
        const auto activeId = selectedBaseObject->GetBaseObjectScreenLocation().GetActiveHandleId();
        const std::string undoTag = activeId
            ? std::to_string(static_cast<int>(activeId->role)) + ":" + std::to_string(activeId->index)
            : std::string("none");
        CreateUndoPoint(editing_models ? "SingleModel" : "SingleObject", selectedBaseObject->name, undoTag);

        float scale = modelPreview->translateToBacking(1.0) * 20.0 * modelPreview->GetZoom(); //20 pixels at max speed, default zoom
        if (!modelPreview->Is3D()) {
            //moving/rotating the entire model
            constexpr float rscale = 10; //10 degrees per full 1.0 aka: max speed
            selectedBaseObject->Rotate(ModelScreenLocation::MSLAXIS::X_AXIS, event.rotations.x * rscale);
            selectedBaseObject->Rotate(ModelScreenLocation::MSLAXIS::Y_AXIS, -event.rotations.z * rscale);
            selectedBaseObject->Rotate(ModelScreenLocation::MSLAXIS::Z_AXIS, event.rotations.y * rscale);

            selectedBaseObject->AddOffset(event.translations.x * scale,
                                          -event.translations.z * scale - event.translations.y * scale,
                                          0.0f);

            last_centerpos = selectedBaseObject->GetBaseObjectScreenLocation().GetCenterPosition();
            last_worldrotate = selectedBaseObject->GetBaseObjectScreenLocation().GetRotationAngles();
            last_worldscale = selectedBaseObject->GetBaseObjectScreenLocation().GetScaleMatrix();

            SetupPropGrid(selectedBaseObject);
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                          OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                                                          OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewMotion3D");
        } else if (modelPreview->Is3D()) {
            // R-9: SpaceMouse path routes through a per-handle
            // session instead of the legacy MoveHandle3D dispatch.
            // The session caches the active handle so we don't
            // re-resolve it every frame; reset it whenever the
            // selection changes.
            if (m_spaceMouseTarget != selectedBaseObject) {
                m_spaceMouseSession.reset();
                m_spaceMouseTarget = selectedBaseObject;
            }
            if (!m_spaceMouseSession) {
                m_spaceMouseSession = selectedBaseObject->BeginSpaceMouseSession();
            }
            if (m_spaceMouseSession) {
                auto result = m_spaceMouseSession->Apply(scale, event.rotations, event.translations);
                if (result == handles::SpaceMouseResult::NeedsInit) {
                    selectedBaseObject->Setup();
                }
                if (result != handles::SpaceMouseResult::Unchanged) {
                    selectedBaseObject->IncrementChangeCount();
                }

                last_centerpos = selectedBaseObject->GetBaseObjectScreenLocation().GetCenterPosition();
                last_worldrotate = selectedBaseObject->GetBaseObjectScreenLocation().GetRotationAngles();
                last_worldscale = selectedBaseObject->GetBaseObjectScreenLocation().GetScaleMatrix();

                SetupPropGrid(selectedBaseObject);
                if (result == handles::SpaceMouseResult::Dirty
                    || result == handles::SpaceMouseResult::NeedsInit) {
                    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "LayoutPanel::OnPreviewMotion3D");
                }
                xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                                                              OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewMotion3D");
            }
        }
    } else {
        // Drop any in-flight SpaceMouse session — selection lost
        // focus or the user is now driving the camera.
        m_spaceMouseSession.reset();
        m_spaceMouseTarget = nullptr;
        modelPreview->OnMotion3DEvent(event);
    }
}

void LayoutPanel::OnPreviewRotateGesture(wxRotateGestureEvent& event) {
    if (!rotate_gesture_active && !event.IsGestureStart()) {
        return;
    }
    if (event.IsGestureEnd()) {
        rotate_gesture_active = false;
    } else if (event.IsGestureStart()) {
        rotate_gesture_active = true;
    }
    int gSize = selectedTreeGroups.size();
    int smSize = selectedTreeSubModels.size();
    
    if (selectedBaseObject != nullptr && gSize == 0 && smSize == 0) {
        //groups and submodels shouldn't rotate
        float delta = _lastGestureAngle - event.GetRotationAngle();
        if (!event.IsGestureStart()) {
            //convert to degrees
            delta = (delta/(2*M_PI))*360.0;
            if (delta > 90) {
                delta -= 360;
            }
            if (delta < -90) {
                delta += 360;
            }

            ModelScreenLocation::MSLAXIS axis = ModelScreenLocation::MSLAXIS::Z_AXIS; //default is around z axis
            if (wxGetKeyState(WXK_SHIFT)) {
                axis = ModelScreenLocation::MSLAXIS::X_AXIS;
            } else if (wxGetKeyState(WXK_CONTROL)) {
                axis = ModelScreenLocation::MSLAXIS::Y_AXIS;
            }
            if (selectedBaseObject->Rotate(axis, delta)) {
                SetupPropGrid(selectedBaseObject);
                xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                              OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                                                              OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewRotateGesture");
            }
        } else {
            CreateUndoPoint(editing_models ? "SingleModel" : "SingleObject", selectedBaseObject->name, "Zoom");
        }
    }
    _lastGestureAngle = event.GetRotationAngle();
}

void LayoutPanel::ZoomPreview(float factor, const wxPoint& pointer)
{
    if (xlights->ZoomMethodToCursor()) {
        modelPreview->ZoomBy(factor, pointer.x - modelPreview->getWidth() / 2.0f, pointer.y - modelPreview->getHeight() / 2.0f);
    } else {
        modelPreview->ZoomBy(factor);
    }
}

void LayoutPanel::OnPreviewZoomGesture(wxZoomGestureEvent& event) {
    if (!zoom_gesture_active && !event.IsGestureStart()) {
        return;
    }
    if (event.IsGestureEnd()) {
        zoom_gesture_active = false;
    } else if (event.IsGestureStart()) {
        zoom_gesture_active = true;
    }
    const float factor = CameraNavigation::PinchZoomFactor(_lastGestureZoom, event.GetZoomFactor());
    
    int gSize = selectedTreeGroups.size();
    int smSize = selectedTreeSubModels.size();
    
    if (selectedBaseObject != nullptr && gSize == 0 && smSize == 0) {
        //groups and submodels shouldn't resize/scale
        if (!event.IsGestureStart()) {
            //resize model
            if (selectedBaseObject->Scale(glm::vec3(1.0f / factor))) {
                SetupPropGrid(selectedBaseObject);
                xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                              OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                                                              OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewZoomGesture");
            }

            if (Is3d()) {
                auto pos = selectedBaseObject->GetBaseObjectScreenLocation().GetWorldPosition();
                xlights->SetStatusText(wxString::Format("x=%.2f y=%.2f z=%.2f %s", pos.x, pos.y, pos.z, selectedBaseObject->GetDimension()));
            }
        } else {
            CreateUndoPoint(editing_models ? "SingleModel" : "SingleObject", selectedBaseObject->name, "Zoom");
        }
    } else if (!event.IsGestureStart()) {
        ZoomPreview(factor, event.GetPosition());
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewZoomGesture");
    }
    _lastGestureZoom = event.GetZoomFactor();
}

void LayoutPanel::OnPreviewMouseWheel(wxMouseEvent& event)
{
    if (event.GetWheelRotation() == 0) {
        //rotation of 0 is sometimes generated for other gestures (pinch/zoom), ignore
        return;
    }
    // Don't allow zoom if panning
    if (!m_wheel_down) {
        bool fromTrackPad = IsMouseEventFromTouchpad();
        if (is_3d) {
            if (event.ShiftDown() && !event.ControlDown()) {
                float new_x = event.GetWheelAxis() == wxMOUSE_WHEEL_VERTICAL ? 0 : -event.GetWheelRotation();
                float new_y = event.GetWheelAxis() == wxMOUSE_WHEEL_VERTICAL ? event.GetWheelRotation() : 0;
                if (std::abs(event.GetWheelRotation()) >= event.GetWheelDelta()) {
                    new_x /= 4.0f;
                    new_y /= 4.0f;
                }

                modelPreview->PanByMouseDelta(new_x, new_y);
            } else if (!fromTrackPad || event.ControlDown()) {
                float zoom_delta = event.GetWheelRotation() > 0 ? -0.1f : 0.1f;
                if (fromTrackPad) {
                    float f = event.GetWheelRotation();
                    zoom_delta = -f / 100.0f;
                }
                ZoomPreview(CameraNavigation::ZoomFactor(zoom_delta), event.GetPosition());
            } else {
                float delta_x = event.GetWheelAxis() == wxMOUSE_WHEEL_VERTICAL ? 0 : -event.GetWheelRotation();
                float delta_y = event.GetWheelAxis() == wxMOUSE_WHEEL_VERTICAL ? -event.GetWheelRotation() : 0;

                modelPreview->SetCameraView(delta_x, delta_y, false);
                modelPreview->SetCameraView(0, 0, true);
            }
        }
        else {
            if (!fromTrackPad || event.ControlDown()) {
                float zoom_delta = event.GetWheelRotation() > 0 ? -0.1f : 0.1f;
                if (fromTrackPad) {
                    float f = event.GetWheelRotation();
                    zoom_delta = -f / 100.0f;
                }
                ZoomPreview(CameraNavigation::ZoomFactor(zoom_delta), event.GetPosition());
            }
            else {
                float delta_x = event.GetWheelAxis() == wxMOUSE_WHEEL_VERTICAL ? 0 : -event.GetWheelRotation();
                float delta_y = event.GetWheelAxis() == wxMOUSE_WHEEL_VERTICAL ? -event.GetWheelRotation() : 0;
                modelPreview->SetPan(delta_x / modelPreview->GetZoom(), delta_y / modelPreview->GetZoom(), 0.0f);
                m_previous_mouse_x = event.GetX();
                m_previous_mouse_y = event.GetY();
            }
        }
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewMouseWheel");
    }
}

void LayoutPanel::OnPreviewMouseMove3D(wxMouseEvent& event)
{
    // FinalizeModel pumps the event loop (vendor-model PromptYesNo, download
    // progress, GetXlightsModel prompts) while it rebuilds the model list and
    // reassigns _newModel. A motion event delivered during one of those pumps
    // lands here and calls UnSelectAllModels / touches selectedBaseObject and
    // highlightedBaseObject, which the outer call is in the middle of
    // invalidating — routing then faults on a freed handler (macOS bucket
    // 22dc52ae61). The FinalizeModel guard only blocks re-entry into
    // FinalizeModel; motion has no useful work to do here either way.
    if (inFinalize) {
        return;
    }

    xlights->AddTraceMessage("LayoutPanel::OnPreviewMouseMove3D");
    DropStaleDragSession();

    if (!m_creating_bound_rect && !event.ShiftDown()) {
        m_3d_lasso_shift_continuous = false;
    }

    if (m_creating_bound_rect)
    {
        xlights->AddTraceMessage("LayoutPanel::OnPreviewMouseMove3D Creating bounding rectangle");
        m_bound_end_x = event.GetX();
        m_bound_end_y = event.GetY();
        HighlightAllInBoundingRect(event.ControlDown() && event.ShiftDown());
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewMouseMove3D");
        return;
    }
    else if (HandleNavigationMotion(event))
    {
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewMouseMove3D");
        return;
    }
    else if (m_wheel_down)
    {
        xlights->AddTraceMessage("LayoutPanel::OnPreviewMouseMove3D Wheel down");
        float new_x = event.GetX() - m_previous_mouse_x;
        float new_y = event.GetY() - m_previous_mouse_y;
        modelPreview->PanByMouseDelta(new_x, new_y);
        m_previous_mouse_x = event.GetX();
        m_previous_mouse_y = event.GetY();
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewMouseMove3D");
    }
    else if (m_mouse_down) {
        if (m_moving_handle) {
            xlights->AddTraceMessage("LayoutPanel::OnPreviewMouseMove3D Mouse down moving handle");
            if (m_dragSession) {
                if (!xlights->AbortRender()) return;
                const auto result = UpdateDragSession(event);
                // NeedsInit: rebuild Nodes when a vertex / curve move changes the
                // spline. Without this, polyline lights stay at their pre-drag
                // positions during creation and vertex moves.
                if (result == handles::UpdateResult::NeedsInit) {
                    if (Model* mModel = dynamic_cast<Model*>(selectedBaseObject)) {
                        mModel->Setup();
                        mModel->IncrementChangeCount();
                    }
                }
                if (result == handles::UpdateResult::Updated ||
                    result == handles::UpdateResult::NeedsInit) {
                    if (selectedBaseObject != nullptr) {
                        auto pos = selectedBaseObject->GetBaseObjectScreenLocation().GetCenterPosition();
                        xlights->SetStatusText(wxString::Format(
                            "x=%.2f y=%.2f z=%.2f %s",
                            pos.x, pos.y, pos.z,
                            selectedBaseObject->GetDimension()));

                        // Multi-select group-drag: routes by the dragged handle's role
                        // (arrow → translate, ring → rotate, cube → scale).
                        const int selectedModelCnt      = ModelsSelectedCount();
                        const int selectedViewObjectCnt = ViewObjectsSelectedCount();
                        const bool multiSel = (selectedModelCnt > 1 || selectedViewObjectCnt > 1);

                        // Model Sets: members of any Set touched by the moved
                        // selection follow translate/rotate even when only one
                        // model is selected. Holding Alt/Option during the drag
                        // suppresses this, allowing a single member to be
                        // repositioned within its Set. See
                        // plans/layout-group-move-lock.md.
                        auto& setMgr = xlights->AllModels.GetSetManager();
                        std::set<ModelSet*> touchedSets;
                        if (!event.AltDown()) {
                            for (auto* mm : modelPreview->GetModels()) {
                                if (mm != nullptr && (mm->Selected() || mm->GroupSelected())) {
                                    if (ModelSet* ts = setMgr.GetSetContaining(mm->GetName())) {
                                        touchedSets.insert(ts);
                                    }
                                }
                            }
                        }
                        // Sets containing a locked model are frozen - drop
                        // them from propagation and keep their selected
                        // members from following a multi-select drag.
                        std::set<ModelSet*> blockedSets;
                        for (auto* ts : touchedSets) {
                            if (xlights->AllModels.IsModelSetFrozen(ts)) {
                                blockedSets.insert(ts);
                            }
                        }
                        for (auto* ts : blockedSets) {
                            touchedSets.erase(ts);
                        }
                        auto isBlockedSetMember = [&](Model* mm) {
                            if (mm == nullptr || blockedSets.empty()) return false;
                            ModelSet* ts = setMgr.GetSetContaining(mm->GetName());
                            return ts != nullptr && blockedSets.count(ts) != 0;
                        };
                        auto isUnselectedSetMember = [&](Model* mm) {
                            if (mm == nullptr || mm == selectedBaseObject) return false;
                            if (mm->Selected() || mm->GroupSelected()) return false;
                            ModelSet* ts = setMgr.GetSetContaining(mm->GetName());
                            return ts != nullptr && touchedSets.count(ts) != 0;
                        };

                        if (multiSel || !touchedSets.empty()) {
                            auto& sloc = selectedBaseObject->GetBaseObjectScreenLocation();
                            const handles::Role dragRole = m_dragSession->GetHandleId().role;
                            if (dragRole == handles::Role::AxisArrow) {
                                glm::vec3 new_centerpos = sloc.GetCenterPosition();
                                glm::vec3 pos_offset    = new_centerpos - last_centerpos;
                                for (size_t i = 0; i < modelPreview->GetModels().size(); i++) {
                                    Model* mm = modelPreview->GetModels()[i];
                                    bool follow = multiSel && (mm->GroupSelected() || mm->Selected()) && mm != selectedBaseObject && !isBlockedSetMember(mm);
                                    if (follow || isUnselectedSetMember(mm)) {
                                        mm->AddOffset(pos_offset.x, pos_offset.y, pos_offset.z);
                                    }
                                }
                                if (multiSel) {
                                    for (const auto& it : xlights->AllObjects) {
                                        ViewObject* vo = it.second;
                                        if ((vo->GroupSelected() || vo->Selected()) && vo != selectedBaseObject) {
                                            vo->AddOffset(pos_offset.x, pos_offset.y, pos_offset.z);
                                        }
                                    }
                                }
                                last_centerpos = new_centerpos;
                            } else if (dragRole == handles::Role::AxisRing) {
                                if (auto ri = m_dragSession->GetRotationInfo()) {
                                    const float per_frame = ri->accumulated - last_worldrotate.x;
                                    if (std::abs(per_frame) > 0.0f) {
                                        glm::vec3 angle(0.0f);
                                        switch (ri->rotationAxis) {
                                            case handles::Axis::X: angle.x = -per_frame; break;
                                            case handles::Axis::Y: angle.y =  per_frame; break;
                                            case handles::Axis::Z: angle.z =  per_frame; break;
                                        }
                                        const glm::vec3 pivot = ri->pivot;
                                        for (size_t i = 0; i < modelPreview->GetModels().size(); i++) {
                                            Model* mm = modelPreview->GetModels()[i];
                                            bool follow = multiSel && (mm->GroupSelected() || mm->Selected()) && mm != selectedBaseObject && !isBlockedSetMember(mm);
                                            if (follow || isUnselectedSetMember(mm)) {
                                                xlights->AbortRender();
                                                mm->RotateAboutPoint(pivot, angle);
                                            }
                                        }
                                        if (multiSel) {
                                            for (const auto& it : xlights->AllObjects) {
                                                ViewObject* vo = it.second;
                                                if ((vo->GroupSelected() || vo->Selected()) && vo != selectedBaseObject) {
                                                    xlights->AbortRender();
                                                    vo->RotateAboutPoint(pivot, angle);
                                                }
                                            }
                                        }
                                        last_worldrotate.x = ri->accumulated;
                                    }
                                }
                            } else if (multiSel && dragRole == handles::Role::AxisCube) {
                                glm::vec3 new_worldscale = sloc.GetScaleMatrix();
                                if (last_worldscale.x == 0 || last_worldscale.y == 0 || last_worldscale.z == 0) {
                                    spdlog::critical("11 multi-select scale: last_worldscale has a zero component");
                                } else {
                                    glm::vec3 scale_offset = new_worldscale / last_worldscale;
                                    for (size_t i = 0; i < modelPreview->GetModels().size(); i++) {
                                        Model* mm = modelPreview->GetModels()[i];
                                        if ((mm->GroupSelected() || mm->Selected()) && mm != selectedBaseObject) {
                                            mm->Scale(scale_offset);
                                        }
                                    }
                                    for (const auto& it : xlights->AllObjects) {
                                        ViewObject* vo = it.second;
                                        if ((vo->GroupSelected() || vo->Selected()) && vo != selectedBaseObject) {
                                            vo->Scale(scale_offset);
                                        }
                                    }
                                }
                                last_worldscale = new_worldscale;
                            }
                        }
                    }
                    xlights->GetOutputModelManager()->AddASAPWork(
                        OutputModelManager::WORK_RELOAD_PROPERTYGRID |
                            OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW,
                        "LayoutPanel::OnPreviewMouseMove3D-NewAPI");
                }
                m_last_mouse_x = event.GetX();
                m_last_mouse_y = event.GetY();
                return;
            }
        }
        else if (GetNavigationStyle() == CameraNavigation::Style::XLIGHTS) {
        xlights->AddTraceMessage("LayoutPanel::OnPreviewMouseMove3D Mouse down NOT moving handle");
            int delta_x = event.GetPosition().x - m_last_mouse_x;
            int delta_y = event.GetPosition().y - m_last_mouse_y;
            modelPreview->SetCameraView(delta_x, delta_y, false);
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewMouseMove3D");
        }
    }
    else {
        if (!selectionLatched) {
            xlights->AddTraceMessage("LayoutPanel::OnPreviewMouseMove3D Not selection latched");
            glm::vec3 ray_origin;
            glm::vec3 ray_direction;
            GetMouseLocation(event.GetX(), event.GetY(), ray_origin, ray_direction);
            BaseObject* which_object = nullptr;
            float distance = 1000000000.0f;
            float intersection_distance = 1000000000.0f;
            if( editing_models ) {
                xlights->AddTraceMessage("LayoutPanel::OnPreviewMouseMove3D Not selection latched - Editing models");
                for (const auto& it : modelPreview->GetModels())
                {
                    if (it == nullptr) {
                        continue;
                    }
                    if (it->GetBaseObjectScreenLocation().HitTest3D(ray_origin, ray_direction, intersection_distance)) {
                        if (intersection_distance < distance) {
                            distance = intersection_distance;
                            which_object = it;
                        }
                    }
                }
            } else {
                xlights->AddTraceMessage("LayoutPanel::OnPreviewMouseMove3D Not selection latched - Not editing models");
                for (const auto& it : xlights->AllObjects) {
                    ViewObject *view_object = it.second;
                    if (!IsObjectEditable(view_object)) continue;
                    if (view_object->GetBaseObjectScreenLocation().HitTest3D(ray_origin, ray_direction, intersection_distance)) {
                        if (intersection_distance < distance) {
                            distance = intersection_distance;
                            which_object = view_object;
                        }
                    }
                }
            }
            if (which_object == nullptr)
            {
                xlights->AddTraceMessage("LayoutPanel::OnPreviewMouseMove3D Not selection latched - Not editing models - AAA");
                if (highlightedBaseObject != nullptr) {
                    highlightedBaseObject->Highlighted(false);
                    highlightedBaseObject = nullptr;
                    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewMouseMove3D");
                }
            }
            else
            {
                xlights->AddTraceMessage("LayoutPanel::OnPreviewMouseMove3D Not selection latched - Not editing models - BBB");
                if (which_object != last_selection) {
                    if (highlightedBaseObject != nullptr) {
                        highlightedBaseObject->Highlighted(false);
                    }
                    highlightedBaseObject = which_object;
                    highlightedBaseObject->Highlighted(true);
                    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewMouseMove3D");
                }
            }
            last_selection = which_object;
        }
        xlights->AddTraceMessage("LayoutPanel::OnPreviewMouseMove3D CCC");
        if (m_moving_handle)
        {
            xlights->AddTraceMessage("LayoutPanel::OnPreviewMouseMove3D Moving handle");
            BaseObject *obj = _newModel;
            if (obj == nullptr) {
                obj = selectedBaseObject;
                if (obj == nullptr) return;
                if (_newModel != obj) {
                    // Validity check covers both Model and ViewObject
                    // selections — the previously-selected object may
                    // have been deleted out from under us.
                    Model* m = dynamic_cast<Model*>(obj);
                    ViewObject* vo = dynamic_cast<ViewObject*>(obj);
                    const bool modelOk = (m != nullptr) && xlights->AllModels.IsModelValid(m);
                    const bool viewOk  = (vo != nullptr) && (xlights->AllObjects[vo->GetName()] == vo);
                    if (!modelOk && !viewOk) return;
                }
            }
            // descriptor session takes the move stream when
            // active. This branch fires for the polyline "trail vertex
            // with cursor" path between clicks (mouse-up cleared
            // m_mouse_down but m_moving_handle is still true).
            if (m_dragSession) {
                if (!xlights->AbortRender()) return;
                handles::WorldRay ray{};
                GetMouseLocation(event.GetX(), event.GetY(), ray.origin, ray.direction);
                auto result = m_dragSession->Update(ray, ModsFromEvent(event));
                if (result == handles::UpdateResult::NeedsInit) {
                    if (Model* mModel = dynamic_cast<Model*>(obj)) {
                        mModel->Setup();
                        mModel->IncrementChangeCount();
                    }
                }
                if (result == handles::UpdateResult::Updated ||
                    result == handles::UpdateResult::NeedsInit) {
                    auto pos = obj->GetBaseObjectScreenLocation().GetCenterPosition();
                    xlights->SetStatusText(wxString::Format(
                        "x=%.2f y=%.2f z=%.2f %s",
                        pos.x, pos.y, pos.z, obj->GetDimension()));
                    xlights->GetOutputModelManager()->AddASAPWork(
                        OutputModelManager::WORK_RELOAD_PROPERTYGRID |
                            OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW,
                        "LayoutPanel::OnPreviewMouseMove3D-NewAPI-trail");
                }
                return;
            }
        }
        else {
            // Validity covers both Model and ViewObject selections —
            // hover handles work for whichever the user is editing.
            Model* m = dynamic_cast<Model*>(selectedBaseObject);
            ViewObject* vo = dynamic_cast<ViewObject*>(selectedBaseObject);
            const bool selectionStillValid = selectedBaseObject != nullptr &&
                (_newModel == selectedBaseObject
                    || (m != nullptr && xlights->AllModels.IsModelValid(m))
                    || (vo != nullptr && xlights->AllObjects[vo->GetName()] == vo));
            if (selectionStillValid) {
                xlights->AddTraceMessage("LayoutPanel::OnPreviewMouseMove3D Moving but no model selected");
                glm::vec3 ray_origin;
                glm::vec3 ray_direction;
                GetMouseLocation(event.GetX(), event.GetY(), ray_origin, ray_direction);
                // hover hit-test through the descriptor system.
                // The descriptor hit's role drives the cursor; the Id
                // is also stored on `m_over_handle` so the click
                // handler can route by descriptor identity.
                CursorType hoverCursor = CursorType::Default;
                std::optional<handles::Id> hoverId;
                {
                    auto& sloc = selectedBaseObject->GetBaseObjectScreenLocation();
                    const handles::Tool hoverTool = sloc.GetAxisTool();
                    if (hoverTool != handles::Tool::None) {
                        const float zoom = modelPreview->GetCameraZoomForHandles();
                        const int hscale = modelPreview->GetHandleScale();
                        handles::ViewParams hoverView;
                        hoverView.axisArrowLength = sloc.GetAxisArrowLength(zoom, hscale);
                        hoverView.axisHeadLength  = sloc.GetAxisHeadLength(zoom, hscale);
                        hoverView.axisRadius      = sloc.GetAxisRadius(zoom, hscale);
                        const auto hoverDescs = selectedBaseObject->GetHandles(handles::ViewMode::ThreeD, hoverTool, hoverView);
                        if (!hoverDescs.empty()) {
                            handles::ScreenProjection hoverProj{
                                modelPreview->GetProjViewMatrix(),
                                modelPreview->getWidth(),
                                modelPreview->getHeight() };
                            handles::HitTestOptions hoverOpts;
                            hoverOpts.handleTolerance = (hoverTool == handles::Tool::XYTranslate ||
                                                          hoverTool == handles::Tool::Elevate)
                                                          ? 28.0f : 8.0f;
                            glm::vec2 hoverPx{ static_cast<float>(event.GetX()),
                                               static_cast<float>(event.GetY()) };
                            if (auto h = handles::HitTest(hoverDescs, hoverProj, hoverPx, hoverOpts)) {
                                hoverCursor = (h->id.role == handles::Role::Segment)
                                              ? CursorType::Default
                                              : CursorType::Hand;
                                hoverId = h->id;
                            }
                        }
                    }
                }
                m_over_handle = hoverId;
                modelPreview->SetCursor(CursorTypeToWx(hoverCursor));
                if (m_over_handle != over_handle) {
                    selectedBaseObject->GetBaseObjectScreenLocation().MouseOverHandle(m_over_handle);
                    over_handle = m_over_handle;
                    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewMouseMove3D");
                } else if( event.ControlDown() ) {
                    // For now require control to be active before we start highlighting other models while a model is selected otherwise
                    // it gets hard to work on selected model with everything else highlighting.
                    // See if hovering over a model and if so highlight it or remove highlight as you leave it if it wasn't selected.
                    BaseObject* which_object = nullptr;
                    float distance = 1000000000.0f;
                    float intersection_distance = 1000000000.0f;
                    if( editing_models ) {
                        for (const auto& it : modelPreview->GetModels()) {
                            if (it == nullptr) {
                                continue;
                            }
                            if (it != selectedBaseObject) {
                                if (it->GetBaseObjectScreenLocation().HitTest3D(ray_origin, ray_direction, intersection_distance)) {
                                    if (intersection_distance < distance) {
                                        distance = intersection_distance;
                                        which_object = it;
                                    }
                                }
                            }
                        }
                    } else {
                        for (const auto& it : xlights->AllObjects) {
                            ViewObject *view_object = it.second;
                            if (!IsObjectEditable(view_object)) continue;
                            if (view_object->GetBaseObjectScreenLocation().HitTest3D(ray_origin, ray_direction, intersection_distance)) {
                                if (intersection_distance < distance) {
                                    distance = intersection_distance;
                                    which_object = view_object;
                                }
                            }
                        }
                    }
                    if (which_object != nullptr)
                    {
                        if (last_highlight != which_object) {
                            if (!which_object->Highlighted()) {
                                which_object->Highlighted(true);
                            }
                            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewMouseMove3D");
                        }
                    }
                    if (last_highlight != nullptr && last_highlight != which_object) {
                        // last_highlight is a cached raw pointer that is not cleared when models/objects
                        // are deleted or the show folder changes, so only touch it if it still exists
                        bool lastHighlightValid = false;
                        for (const auto& it : modelPreview->GetModels()) {
                            if (it != nullptr && static_cast<BaseObject*>(it) == last_highlight) {
                                lastHighlightValid = true;
                                break;
                            }
                        }
                        if (!lastHighlightValid) {
                            for (const auto& it : xlights->AllObjects) {
                                if (static_cast<BaseObject*>(it.second) == last_highlight) {
                                    lastHighlightValid = true;
                                    break;
                                }
                            }
                        }
                        if (!lastHighlightValid) {
                            last_highlight = nullptr;
                        }
                    }
                    if (last_highlight != nullptr && last_highlight != which_object) {
                        if (last_highlight->Highlighted() &&
                            !(last_highlight->Selected() || last_highlight->GroupSelected())) {
                            last_highlight->Highlighted(false);
                            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewMouseMove3D");
                        }
                    }
                    last_highlight = which_object;
                }
            }
        }
    }
}

void LayoutPanel::OnPreviewMouseMove(wxMouseEvent& event)
{
    if (inFinalize) {
        return;
    }
    if (is_3d) {
        if (modelPreview->ViewCubeMotion(event)) {
            return;
        }
        OnPreviewMouseMove3D(event);
        return;
    }
    DropStaleDragSession();

    /*/ FIXME:  Delete when not needed for debugging
    /////////////////////////////////////
    // temporary for debugging
    glm::vec3 ray_origin;
    glm::vec3 ray_direction;
    GetMouseLocation(event.GetX(), event.GetY(), ray_origin, ray_direction);
    for (size_t i = 0; i < modelPreview->GetModels().size(); i++)
    {
        Model* whichModel = modelPreview->GetModels()[i];
        if (modelPreview->GetModels()[i]->GetBaseObjectScreenLocation().HitTest(ray_origin, ray_direction)) {
            whichModel->Highlighted(true);
        }
        else {
            whichModel->Highlighted(false);
        }
        UpdatePreview();
    }
    /////////////////////////////////////*/

    if (m_creating_bound_rect) {
        glm::vec3 ray_origin;
        glm::vec3 ray_direction;
        GetMouseLocation(event.GetX(), event.GetY(), ray_origin, ray_direction);
        m_bound_end_x = ray_origin.x;
        m_bound_end_y = ray_origin.y;
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewMouseMove");
        return;
    }
    else if (m_wheel_down) {
        float delta_x = event.GetX() - m_previous_mouse_x;
        float delta_y = event.GetY() - m_previous_mouse_y;
        delta_x /= modelPreview->GetZoom();
        delta_y /= modelPreview->GetZoom();
        modelPreview->SetPan(delta_x, -delta_y, 0.0f);
        m_previous_mouse_x = event.GetX();
        m_previous_mouse_y = event.GetY();
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewMouseMove");
    }

    // Handle drag, body drag and hover all work off BaseObject, so a selected
    // view object (controller box) drives them the same way a model does.
    // `m` stays null for view objects and gates the model-only branches.
    BaseObject* obj = _newModel;
    if (obj == nullptr) {
        obj = selectedBaseObject;
        if (obj == nullptr) return;
    }
    
    if (m_moving_handle) {
        if (!xlights->AbortRender()) return;
        if (m_dragSession) {
            const auto result = UpdateDragSession(event);
            if (result == handles::UpdateResult::NeedsInit) {
                obj->Setup();
                obj->IncrementChangeCount();
            }
            if (result == handles::UpdateResult::Updated ||
                result == handles::UpdateResult::NeedsInit) {
                xlights->SetStatusText(wxString::Format("x=%.2f y=%.2f",
                    obj->GetBaseObjectScreenLocation().GetCenterPosition().x,
                    obj->GetBaseObjectScreenLocation().GetCenterPosition().y));

                // Multi-select propagation for 2D handle drags.
                const int selectedModelCnt      = ModelsSelectedCount();
                const int selectedViewObjectCnt = ViewObjectsSelectedCount();
                const bool multiSel = (selectedModelCnt > 1 || selectedViewObjectCnt > 1);
                if (multiSel && selectedBaseObject != nullptr) {
                    const handles::Role dragRole = m_dragSession->GetHandleId().role;
                    if (dragRole == handles::Role::Rotate) {
                        if (auto ri = m_dragSession->GetRotationInfo()) {
                            const float per_frame = ri->accumulated - last_worldrotate.x;
                            if (std::abs(per_frame) > 0.0f) {
                                glm::vec3 angle(0.0f);
                                angle.z = per_frame;
                                const glm::vec3 pivot = ri->pivot;
                                for (size_t i = 0; i < modelPreview->GetModels().size(); i++) {
                                    Model* mm = modelPreview->GetModels()[i];
                                    if ((mm->GroupSelected() || mm->Selected()) && mm != selectedBaseObject) {
                                        mm->RotateAboutPoint(pivot, angle);
                                    }
                                }
                                for (const auto& it : xlights->AllObjects) {
                                    ViewObject* vo = it.second;
                                    if ((vo->GroupSelected() || vo->Selected()) && vo != selectedBaseObject) {
                                        vo->RotateAboutPoint(pivot, angle);
                                    }
                                }
                                last_worldrotate.x = ri->accumulated;
                            }
                        }
                    }
                }

                xlights->GetOutputModelManager()->AddASAPWork(
                    OutputModelManager::WORK_RELOAD_PROPERTYGRID |
                        OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW,
                    "LayoutPanel::OnPreviewMouseMove-NewAPI");
            }
            return;
        }
    }
    else if (m_dragging && event.Dragging()) {
        double delta_x = (double)event.GetX() - m_previous_mouse_x;
        double delta_y = -((double)event.GetY() - m_previous_mouse_y);

        auto scale = modelPreview->GetCurrentScaleFactor();
        delta_x /= modelPreview->GetZoom() / scale;
        delta_y /= modelPreview->GetZoom() / scale;
        int wi, ht;
        modelPreview->GetVirtualCanvasSize(wi, ht);
        bool setDragBlocked = false;
        if (wi > 0 && ht > 0) {
            // Model Sets: identify Sets touched by the current selection so
            // their members translate together as one logical prop. Holding
            // Alt/Option during the drag suppresses this, allowing a single
            // member to be repositioned within its Set. See
            // plans/layout-group-move-lock.md.
            auto& setMgr = xlights->AllModels.GetSetManager();
            std::set<ModelSet*> touchedSets;
            if (!event.AltDown()) {
                for (auto* sm : modelPreview->GetModels()) {
                    if (sm != nullptr && (sm->Selected() || sm->GroupSelected())) {
                        if (ModelSet* s = setMgr.GetSetContaining(sm->GetName())) {
                            touchedSets.insert(s);
                        }
                    }
                }
            }
            // Sets containing a locked model are frozen: no member moves
            // (the dragged one included), so the locked arrangement survives.
            std::set<ModelSet*> blockedSets;
            for (auto* ts : touchedSets) {
                if (xlights->AllModels.IsModelSetFrozen(ts)) {
                    blockedSets.insert(ts);
                }
            }
            for (auto* ts : blockedSets) {
                touchedSets.erase(ts);
            }

            if (_snapToModels || _snapToGrid) {
                const glm::vec3 at = obj->GetBaseObjectScreenLocation().GetCenterPosition();
                if (!_snapper.Active()) {
                    BeginSnap(at, true, event.AltDown());
                }
                auto o = GetSnapOptions(at);
                o.axes.z = false;
                const glm::vec3 step = _snapper.Step(glm::vec3((float)delta_x, (float)delta_y, 0.0f), o);
                delta_x = step.x;
                delta_y = step.y;
                modelPreview->SetAlignGuides(_snapper.Guides());
            }

            auto createDragUndoPoint = [this](const std::string& type, const std::string& name) {
                if (_dragUndoTaken) {
                    return;
                }
                _dragUndoTaken = true;
                CreateUndoPoint(ModelsSelectedCount() + ViewObjectsSelectedCount() > 1 ? "All" : type, name, "location");
            };

            for (size_t i = 0; i < modelPreview->GetModels().size(); i++) {
                Model* cur = modelPreview->GetModels()[i];
                bool isSelected = cur->Selected() || cur->GroupSelected();
                bool inTouchedSet = false;
                if ((isSelected || !touchedSets.empty()) && !blockedSets.empty()) {
                    ModelSet* s = setMgr.GetSetContaining(cur->GetName());
                    if (s != nullptr && blockedSets.count(s) != 0) {
                        continue;
                    }
                }
                if (!isSelected && !touchedSets.empty()) {
                    ModelSet* s = setMgr.GetSetContaining(cur->GetName());
                    if (s != nullptr && touchedSets.count(s) != 0) {
                        inTouchedSet = true;
                    }
                }
                if (isSelected || inTouchedSet) {
                    if(!cur->IsLocked()) {
                        createDragUndoPoint("SingleModel", cur->name);
                    }
                    cur->AddOffset(delta_x, delta_y, 0.0);
                    //SetupPropGrid(modelPreview->GetModels()[i]);
                    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_PROPERTYGRID, "LayoutPanel::OnPreviewMouseMove");
                    // dont need these until finished moving
                    //xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "LayoutPanel::OnPreviewMouseMove");
                    //xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "LayoutPanel::OnPreviewMouseMove");
                }
            }
            // View objects drag with the same delta. Model Set semantics are a
            // models-only concept, so none of the Set handling above applies.
            for (const auto& it : xlights->AllObjects) {
                ViewObject* vo = it.second;
                if (!IsObjectEditable(vo)) continue;
                if (!vo->Selected() && !vo->GroupSelected()) continue;
                if (!vo->GetBaseObjectScreenLocation().IsLocked()) {
                    createDragUndoPoint("SingleObject", vo->name);
                }
                vo->AddOffset(delta_x, delta_y, 0.0);
                xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_PROPERTYGRID, "LayoutPanel::OnPreviewMouseMove");
            }
            setDragBlocked = !blockedSets.empty();
        }
        m_previous_mouse_x = event.GetPosition().x;
        m_previous_mouse_y = event.GetPosition().y;
        if (setDragBlocked) {
            xlights->SetStatusText(_("Model Set contains a locked or base show model - unlock it (or remove the base model from the Set) to move the Set (Alt-drag moves a single model)."));
        } else {
            xlights->SetStatusText(wxString::Format("x=%d y=%d", m_previous_mouse_x, m_previous_mouse_y));
        }
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewMouseMove");
    }
    else {
        if (obj->Selected()) {
            extern CursorType GetResizeCursor(int cornerIndex, int PreviewRotation);
            handles::ViewParams view2d;
            const auto descs = obj->GetHandles(handles::ViewMode::TwoD, handles::Tool::Translate, view2d);
            CursorType hoverCur = CursorType::Default;
            std::optional<handles::Id> hoverId;
            if (!descs.empty()) {
                handles::ScreenProjection proj{
                    modelPreview->GetProjViewMatrix(),
                    modelPreview->getWidth(),
                    modelPreview->getHeight() };
                handles::HitTestOptions opts;
                opts.handleTolerance = 8.0f;
                glm::vec2 mousePx{ static_cast<float>(event.GetX()),
                                   static_cast<float>(event.GetY()) };
                if (auto h = handles::HitTest(descs, proj, mousePx, opts)) {
                    hoverId = h->id;
                    switch (h->id.role) {
                        case handles::Role::Segment:
                            hoverCur = CursorType::Default;
                            break;
                        case handles::Role::ResizeCorner: {
                            // id.index uses the L_TOP/R_TOP/etc. constants directly.
                            const int rotZ = static_cast<int>(obj->GetBaseObjectScreenLocation().GetRotateZ());
                            hoverCur = GetResizeCursor(h->id.index, rotZ);
                            break;
                        }
                        default:
                            hoverCur = CursorType::Hand;
                            break;
                    }
                }
            }
            m_over_handle = hoverId;
            modelPreview->SetCursor(CursorTypeToWx(hoverCur));
        }
    }
}

bool LayoutPanel::IsAllSelectedModelsArePixelProtocol() const
{
    for (size_t i = 0; i < modelPreview->GetModels().size(); i++) {
        if (modelPreview->GetModels()[i]->Selected() || modelPreview->GetModels()[i]->GroupSelected()) {
            if (!modelPreview->GetModels()[i]->IsPixelProtocol()) {
                return false;
            }
        }
    }
    return true;
}

// Gates the generic "Edit Properties..." Bulk Edit menu entry: true when at
// least 2 models are selected and every one shares the same DisplayAsType
// (mixed-type selections have no common type-specific property set to edit).
bool LayoutPanel::IsAllSelectedModelsSameDisplayType() const
{
    DisplayAsType type = DisplayAsType::Unknown;
    int count = 0;
    for (size_t i = 0; i < modelPreview->GetModels().size(); i++) {
        Model* m = modelPreview->GetModels()[i];
        if (m->Selected() || m->GroupSelected()) {
            if (count == 0) {
                type = m->GetDisplayAs();
            } else if (m->GetDisplayAs() != type) {
                return false;
            }
            count++;
        }
    }
    return count >= 2;
}

void LayoutPanel::AddSingleModelOptionsToBaseMenu(wxMenu &menu) {

    if (selectedBaseObject == nullptr)
        return;

    int selectedObjectCnt = editing_models ? ModelsSelectedCount() : ViewObjectsSelectedCount();

    if (!selectedBaseObject->GetBaseObjectScreenLocation().IsLocked() && !selectedBaseObject->IsFromBase())
    {
        bool need_sep = false;
        if( editing_models ) {
            Model* model = dynamic_cast<Model*>(selectedBaseObject);
            int sel_seg = model->GetSelectedSegment();
            if( sel_seg != -1 ) {
                if (dynamic_cast<PolyLineModel*>(model) != nullptr) {
                    menu.Append(ID_PREVIEW_MODEL_SET_SEGMENTS,"Enter Segment Size");
                }
                if( !model->HasCurve(sel_seg) ) {
                    menu.Append(ID_PREVIEW_MODEL_ADDPOINT,"Add Point");
                    if( model->SupportsCurves() ) {
                        menu.Append(ID_PREVIEW_MODEL_ADDCURVE,"Define Curve");
                    }
                } else {
                    menu.Append(ID_PREVIEW_MODEL_DELCURVE,"Remove Curve");
                }
                need_sep = true;
            }
            // "Delete Point" only applies to vertex handles —
            // not the centre, not a curve control point, not a
            // segment hover.
            auto selectedId = model->GetSelectedHandleId();
            if (selectedId && selectedId->role == handles::Role::Vertex &&
                model->GetNumHandles() > 2) {
                menu.Append(ID_PREVIEW_MODEL_DELETEPOINT, "Delete Point");
                need_sep = true;
            }
        }
        if( need_sep ) {
            menu.AppendSeparator();
        }
        if( editing_models && (selectedBaseObject->GetDisplayAs() == DisplayAsType::Matrix ))
        {
            menu.Append(ID_PREVIEW_MODEL_ASPECTRATIO,"Correct Aspect Ratio");
        }
        if (is_3d && selectedObjectCnt == 1) {
            menu.Append(ID_PREVIEW_ALIGN_GROUND, "Align With Ground");
        }
    }
    if (editing_models)
    {
        bool anySelectedModelLocked = false;
        bool anySelectedModelUnlocked = false;
        bool allSelectedModelsFromBase = true;
        bool anySelectedModelFromBase = false;

        std::vector<Model*> selectedModels = GetSelectedModelsForEdit();
        for (const auto& it : selectedModels) {
            if (it->IsLocked())
                anySelectedModelLocked = true;
            else
                anySelectedModelUnlocked = true;

            if (!it->IsFromBase())
                allSelectedModelsFromBase = false;
            else
                anySelectedModelFromBase = true;
        }

        auto lm = menu.Append(ID_PREVIEW_MODEL_LOCK, "Lock");
        lm->Enable(anySelectedModelUnlocked && !allSelectedModelsFromBase);
        auto um = menu.Append(ID_PREVIEW_MODEL_UNLOCK, "Unlock");
        um->Enable(anySelectedModelLocked && !allSelectedModelsFromBase);
        auto ul = menu.Append(ID_PREVIEW_MODEL_UNLINKFROMBASE, "Unlink from base show folder");
        ul->Enable(anySelectedModelFromBase);
        if (!xlights->GetOutputManager()->GetBaseShowDir().empty()) {
            menu.Append(ID_PREVIEW_MODEL_PROMOTETOBASE, "Promote to Base Show Folder")->Enable(xlights->CanPromoteToBaseShowFolder() && !allSelectedModelsFromBase);
        }
        
        Model* model = dynamic_cast<Model*>(selectedBaseObject);
        if (model != nullptr && model->GetDisplayAs() != DisplayAsType::ModelGroup && model->GetDisplayAs() != DisplayAsType::SubModel) {
            menu.Append(ID_PREVIEW_MODEL_NODELAYOUT, "Node Layout");
        }
        if (model->SupportsWiringView()) {
            menu.Append(ID_PREVIEW_MODEL_WIRINGVIEW, "Wiring View");
        }
        if (model != nullptr && !xlights->GetOutputManager()->GetControllers().empty()) {
            menu.Append(ID_PREVIEW_MODEL_WIRETOCLOSESTCONTROLLER, "Wire to Closest Controller with Open Port");
        }
        menu.AppendSeparator();
        if (model->SupportsExportAsCustom())
        {
            menu.Append(ID_PREVIEW_MODEL_EXPORTASCUSTOM, "Export as Custom xLights Model");
        }
        if (model->SupportsExportAsCustom3D()) {
            menu.Append(ID_PREVIEW_MODEL_EXPORTASCUSTOM3D, "Export as 3D Custom xLights Model");
        }
        menu.Append(ID_PREVIEW_MODEL_EXPORTXLIGHTSMODEL, "Export xLights Model");
#ifdef _DEBUG
        menu.Append(ID_PREVIEW_MODEL_CAD_EXPORT, "Export As DXF/STL/VRML");
#endif
        menu.Append(ID_PREVIEW_EXPORT_FACESSTATESSUBMODELS, "Export Faces/States/SubModels");
        menu.AppendSeparator();
        for (const auto& it : xlights->AllModels) {
            if (it.second->GetDisplayAs() == DisplayAsType::ModelGroup) {
                menu.Append(ID_MNU_ADD_TO_EXISTING_GROUPS, "Add to Existing Groups");
                break;
            }
        }
        if (selectedTreeModels.size() == 1) {
            menu.Append(ID_MNU_REMOVE_FROM_EXISTING_GROUPS, "Remove from Existing Groups");
        }
        menu.Append(ID_PREVIEW_MODEL_CREATEGROUP, "Create Group");
        menu.AppendSeparator();
        menu.Append(ID_PREVIEW_FLIP_HORIZONTAL, "Flip Horizontal")->Enable(!selectedBaseObject->IsFromBase());
        menu.Append(ID_PREVIEW_FLIP_VERTICAL, "Flip Vertical")->Enable(!selectedBaseObject->IsFromBase());
        if (model->SupportsSwapStartEnd()) {
            menu.Append(ID_PREVIEW_SWAP_START_END, "Swap Start/End")->Enable(!selectedBaseObject->IsFromBase() && !selectedBaseObject->IsLocked());
        }

        if ((selectedObjectCnt == 1) && (modelPreview->GetModels().size() > 1) && !selectedBaseObject->IsFromBase()) {
            menu.Append(ID_PREVIEW_REPLACEMODEL, "Replace Model(s) With This Model...");
        }
    }
}

void LayoutPanel::AddBulkEditOptionsToMenu(wxMenu* mnuBulkEdit) {
    mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_SETACTIVE, "Active");
    mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_SETINACTIVE, "Inactive");
    if (editing_models) {
        if (xlights->GetOutputManager()->GetAutoLayoutControllerNames().size() > 0)
        {
            mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_CONTROLLERNAME, "Controller Name");
        }
        mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_TAGCOLOUR, "Tag Color");
        mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_PIXELSIZE, "Pixel Size");
        mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_PIXELSTYLE, "Pixel Style");
        mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_TRANSPARENCY, "Transparency");
        mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_BLACKTRANSPARENCY, "Black Transparency");
        mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_SHADOWMODELFOR, "Shadow Model For");
        if (IsAllSelectedModelsSameDisplayType()) {
            mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_MODELPROPERTIES, "Edit Properties...");
        }

        mnuBulkEdit->AppendSeparator();
        mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_ROTATEX, "Rotate X");
        mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_ROTATEY, "Rotate Y");
        mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_ROTATEZ, "Rotate Z");

        mnuBulkEdit->AppendSeparator();
        mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_CONTROLLERCONNECTION, "Controller Port");
        mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_CONTROLLERCONNECTIONINCREMENT, "Controller Port and Increment");
        mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_CONTROLLERPROTOCOL, "Controller Protocol");
        if (IsAllSelectedModelsArePixelProtocol())
        {
            mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_SMARTREMOTE, "Controller Smart Remote");
            mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_SMARTREMOTETYPE, "Controller Smart Remote Type");
            mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_CONTROLLERDIRECTION, "Controller Direction");
            mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_CONTROLLERBRIGHTNESS, "Controller Brightness");
            mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_CONTROLLERGAMMA, "Controller Gamma");
            mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_CONTROLLERCOLOURORDER, "Controller Colour Order");
            mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_CONTROLLERSTARTNULLNODES, "Controller Start Null Nodes");
            mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_CONTROLLERENDNULLNODES, "Controller End Null Nodes");
            mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_CONTROLLERGROUPCOUNT, "Controller Group Count");
            mnuBulkEdit->AppendSeparator();
        }
    }
    mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_PREVIEW, "Preview");
    if (editing_models) {
        mnuBulkEdit->Append(ID_PREVIEW_BULKEDIT_DIMMINGCURVES, "Dimming Curves");
    }
}

void LayoutPanel::AddAlignOptionsToMenu(wxMenu* mnuAlign) {
    mnuAlign->Append(ID_PREVIEW_ALIGN_TOP,"Top");
    mnuAlign->Append(ID_PREVIEW_ALIGN_BOTTOM,"Bottom");
    mnuAlign->Append(ID_PREVIEW_ALIGN_LEFT,"Left");
    mnuAlign->Append(ID_PREVIEW_ALIGN_RIGHT, "Right");
    if (is_3d) {
        mnuAlign->Append(ID_PREVIEW_ALIGN_FRONT, "Front");
        mnuAlign->Append(ID_PREVIEW_ALIGN_BACK, "Back");
        mnuAlign->Append(ID_PREVIEW_ALIGN_GROUND, "With Ground");
    }
    mnuAlign->Append(ID_PREVIEW_ALIGN_H_CENTER,"Horizontal Center");
    mnuAlign->Append(ID_PREVIEW_ALIGN_V_CENTER,"Vertical Center");
    if (is_3d) {
        mnuAlign->Append(ID_PREVIEW_ALIGN_D_CENTER, "Depth Center");
    }
}

void LayoutPanel::AddDistributeOptionsToMenu(wxMenu* mnuDistribute) {
    mnuDistribute->Append(ID_PREVIEW_H_DISTRIBUTE,"Horizontal");
    mnuDistribute->Append(ID_PREVIEW_V_DISTRIBUTE,"Vertical");
    if (is_3d) {
        mnuDistribute->Append(ID_PREVIEW_D_DISTRIBUTE, "Depth");
    }
}

void LayoutPanel::AddResizeOptionsToMenu(wxMenu* mnuResize) {
    mnuResize->Append(ID_PREVIEW_RESIZE_SAMEWIDTH, "Match Width");
    mnuResize->Append(ID_PREVIEW_RESIZE_SAMEHEIGHT, "Match Height");
    if (is_3d) {
        mnuResize->Append(ID_PREVIEW_RESIZE_SAMEDEPTH, "Match Depth");
    }
    mnuResize->Append(ID_PREVIEW_RESIZE_SAMESIZE, "Match Size");
}

void LayoutPanel::OnPreviewRightDown(wxMouseEvent& event)
{
    if (!CameraNavigation::ContextMenuOnRightDown(GetNavigationStyle())) {
        // the right button also drags in this style, so the menu waits for the release
        modelPreview->SetFocus();
        auto buttons = ModelPreview::ButtonsFromMouseEvent(event);
        buttons.right = true;
        _navTracker.RightDown(buttons, event.GetX(), event.GetY());
        _navRightPending = true;
        return;
    }
    ShowPreviewContextMenu(event);
}

void LayoutPanel::OnPreviewRightUp(wxMouseEvent& event)
{
    EndNavigation();
    if (_navRightPending) {
        _navRightPending = false;
        if (_navTracker.RightUpIsClick(event.GetX(), event.GetY())) {
            ShowPreviewContextMenu(event);
        }
    }
}

CameraNavigation::Style LayoutPanel::GetNavigationStyle() const
{
    if (!is_3d) {
        return CameraNavigation::Style::XLIGHTS;
    }
    return CameraNavigation::StyleFromInt(xlights->Get3DNavigationStyle());
}

// True when this motion was a camera gesture of the chosen style, so hover/selection handling is skipped.
bool LayoutPanel::HandleNavigationMotion(wxMouseEvent& event)
{
    auto style = GetNavigationStyle();
    if (!CameraNavigation::UsesNavigationTracker(style)) {
        return false;
    }
    if (m_mouse_down && m_moving_handle) {
        return false;
    }
    auto step = _navTracker.Motion(style, ModelPreview::ButtonsFromMouseEvent(event), event.GetX(), event.GetY());
    modelPreview->ApplyNavigationStep(step);
    return step.action != CameraNavigation::Action::NONE;
}

void LayoutPanel::EndNavigation()
{
    modelPreview->EndNavigationAction(_navTracker.Stop());
}

// Frames the selected models (or 3D objects); with nothing selected, everything in the current layout group.
LayoutAlign::Options LayoutPanel::GetSnapOptions(const glm::vec3& at) const
{
    constexpr float SNAP_PIXELS = 8.0f;
    LayoutAlign::Options o;
    o.toModels = _snapToModels;
    o.gridSpacing = _snapToGrid ? (float)xlights->GetDisplay2DGridSpacing() : 0.0f;
    o.tolerance = SNAP_PIXELS * LayoutAlign::WorldPerPixel(modelPreview->GetProjViewMatrix(), at, (float)modelPreview->getHeight());
    if (is_3d) {
        o.viewDirection = LayoutAlign::ViewDirection(modelPreview->GetProjViewMatrix());
    }
    return o;
}

// Measures what is about to move and what it can line up with: every other
// model in the preview.
void LayoutPanel::BeginSnap(const glm::vec3& at, bool wholeModel, bool ignoreSets)
{
    LayoutAlign::Box moving;
    std::vector<LayoutAlign::Box> others;
    if (!wholeModel) {
        moving.Add(at);
    }
    auto& sets = xlights->AllModels.GetSetManager();
    std::set<ModelSet*> moved;
    std::set<ModelSet*> frozen;
    if (wholeModel && !ignoreSets) {
        for (Model* m : modelPreview->GetModels()) {
            if (m != nullptr && (m->Selected() || m->GroupSelected())) {
                if (ModelSet* s = sets.GetSetContaining(m->GetName())) {
                    (xlights->AllModels.IsModelSetFrozen(s) ? frozen : moved).insert(s);
                }
            }
        }
    }
    auto add = [&](BaseObject* o, bool moves) {
        if (!moves) {
            others.push_back(LayoutAlign::BoxOf(*o));
        } else if (wholeModel) {
            moving.Add(LayoutAlign::BoxOf(*o));
        }
    };
    for (Model* m : modelPreview->GetModels()) {
        if (m == nullptr || m->GetDisplayAs() == DisplayAsType::ModelGroup) {
            continue;
        }
        bool moves = m == selectedBaseObject;
        if (wholeModel) {
            ModelSet* s = moved.empty() && frozen.empty() ? nullptr : sets.GetSetContaining(m->GetName());
            moves = (moves || m->Selected() || m->GroupSelected() || moved.count(s) != 0) && frozen.count(s) == 0 && !m->IsLocked();
        }
        add(m, moves);
    }
    for (const auto& it : xlights->AllObjects) {
        ViewObject* vo = it.second;
        if (vo == selectedBaseObject || (wholeModel && (vo->Selected() || vo->GroupSelected()))) {
            if (!vo->GetBaseObjectScreenLocation().IsLocked()) {
                add(vo, true);
            }
        } else if (dynamic_cast<ControllerObject*>(vo) != nullptr && IsObjectEditable(vo)) {
            add(vo, false);
        }
    }
    _snapper.Begin(moving, std::move(others), at);
}

void LayoutPanel::EndSnap()
{
    if (!_snapper.Active()) {
        return;
    }
    _snapper.End();
    modelPreview->SetAlignGuides({});
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::EndSnap");
}

void LayoutPanel::StartDragSession(std::unique_ptr<handles::DragSession> session, BaseObject* target)
{
    m_dragSession = std::move(session);
    m_dragSessionTarget = target;
}

// A session writes straight into its object's screen location. The mouse up that
// should end it can be lost to a dialog or menu, and the object deleted there.
void LayoutPanel::DropStaleDragSession()
{
    if (!m_dragSession) {
        return;
    }
    const bool live = _newModel != nullptr ? m_dragSessionTarget == _newModel
                                           : m_dragSessionTarget == selectedBaseObject && IsSelectedBaseObjectValid();
    if (live) {
        return;
    }
    spdlog::warn("LayoutPanel: dropping a drag whose object is gone or no longer selected.");
    m_dragSession.reset();
    m_dragSessionTarget = nullptr;
    EndSnap();
    m_moving_handle = false;
    m_dragging = false;
    m_mouse_down = false;
    SetMouseStateForModels(false);
}

handles::UpdateResult LayoutPanel::UpdateDragSession(const wxMouseEvent& event)
{
    handles::WorldRay ray{};
    GetMouseLocation(event.GetX(), event.GetY(), ray.origin, ray.direction);
    const bool ignoreSets = event.AltDown();
    const glm::vec3 at = selectedBaseObject != nullptr ? selectedBaseObject->GetBaseObjectScreenLocation().GetCenterPosition() : glm::vec3(0.0f);
    const auto result = LayoutAlign::UpdateSnapped(*m_dragSession, ray, ModsFromEvent(event), _snapper, GetSnapOptions(at),
                                                   [&](const handles::SnapSubject& s) { BeginSnap(s.point, s.whole, ignoreSets); });
    modelPreview->SetAlignGuides(_snapper.Guides());
    return result;
}

std::optional<ViewCube::Bounds> LayoutPanel::GetSelectionBounds()
{
    glm::vec3 lo(std::numeric_limits<float>::max());
    glm::vec3 hi(std::numeric_limits<float>::lowest());
    bool any = false;
    auto add = [&](BaseObject* o) {
        auto& loc = o->GetBaseObjectScreenLocation();
        glm::vec3 a(loc.GetLeft(), loc.GetBottom(), loc.GetFront());
        glm::vec3 b(loc.GetRight(), loc.GetTop(), loc.GetBack());
        lo = glm::min(lo, glm::min(a, b));
        hi = glm::max(hi, glm::max(a, b));
        any = true;
    };

    if (editing_models) {
        for (const auto& m : modelPreview->GetModels()) {
            if (m->Selected() || m->GroupSelected()) {
                add(m);
            }
        }
    } else {
        for (const auto& it : xlights->AllObjects) {
            if (it.second->Selected() || it.second->GroupSelected()) {
                add(it.second);
            }
        }
    }

    if (!any) {
        for (const auto& m : modelPreview->GetModels()) {
            add(m);
        }
        if (is_3d) {
            for (const auto& it : xlights->AllObjects) {
                add(it.second);
            }
        }
    }

    if (!any) {
        return std::nullopt;
    }
    return ViewCube::Bounds{ lo, hi };
}

void LayoutPanel::ZoomToSelection()
{
    if (const auto bounds = GetSelectionBounds()) {
        modelPreview->ZoomToBounds(bounds->lo, bounds->hi);
    } else {
        modelPreview->Reset();
    }
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::ZoomToSelection");
}

void LayoutPanel::ShowPreviewContextMenu(wxMouseEvent& event)
{
    modelPreview->SetFocus();
    wxMenu mnu;

    int selectedObjectCnt = editing_models ? ModelsSelectedCount() : ViewObjectsSelectedCount();

    if (selectedObjectCnt > 1)
    {
        wxMenu* mnuBulkEdit = new wxMenu();
        AddBulkEditOptionsToMenu(mnuBulkEdit);
        mnuBulkEdit->Connect(wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::OnPreviewModelPopup, nullptr, this);

        wxMenu* mnuAlign = new wxMenu();
        AddAlignOptionsToMenu(mnuAlign);
        mnuAlign->Connect(wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::OnPreviewModelPopup, nullptr, this);

        wxMenu* mnuDistribute = new wxMenu();
        AddDistributeOptionsToMenu(mnuDistribute);
        mnuDistribute->Connect(wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::OnPreviewModelPopup, nullptr, this);

        wxMenu* mnuResize = new wxMenu();
        AddResizeOptionsToMenu(mnuResize);
        mnuResize->Connect(wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::OnPreviewModelPopup, nullptr, this);

        mnu.Append(ID_PREVIEW_BULKEDIT, "Bulk Edit", mnuBulkEdit, "");
        mnu.Append(ID_PREVIEW_ALIGN, "Align", mnuAlign, "");
        mnu.Append(ID_PREVIEW_DISTRIBUTE, "Distribute", mnuDistribute, "");
        mnu.Append(ID_PREVIEW_RESIZE, "Resize", mnuResize, "");
        mnu.AppendSeparator();
    }
    if (!is_3d && selectedTreeGroups.size() == 1 && selectedTreeModels.size() == 0 && selectedTreeSubModels.size() == 0) {
        auto mg = GetSelectedModelGroup();
        if (xlights->AllModels.IsModelValid(mg)) {
            mnu.Append(ID_SET_CENTER_OFFSET, _("Set Center Offset Here"));
            mnu.AppendSeparator();
            m_previous_mouse_x = event.GetX();
            m_previous_mouse_y = event.GetY();
        }
    }

    if (selectedObjectCnt > 0) {
        AddSingleModelOptionsToBaseMenu(mnu);
    }

    if (editing_models && selectedObjectCnt > 0) {
        AddModelSetOptionsToMenu(mnu);
    }

    if( currentLayoutGroup != "Default" && currentLayoutGroup != "All Models" && currentLayoutGroup != "Unassigned" ) {
        if (selectedObjectCnt > 0) {
            mnu.AppendSeparator();
        }
        mnu.Append(ID_PREVIEW_DELETE_ACTIVE,"Delete this Preview");
        mnu.Append(ID_PREVIEW_RENAME_ACTIVE, "Rename this Preview");
    }

    mnu.Append(ID_PREVIEW_SAVE_LAYOUT_IMAGE, _("Save Layout Image"));
    mnu.Append(ID_PREVIEW_PRINT_LAYOUT_IMAGE, _("Print Layout Image..."));
    mnu.Append(ID_PREVIEW_IMPORTMODELSFROMRGBEFFECTS, _("Import Previews/Models/Groups/Viewpoints"));
    mnu.Append(ID_PREVIEW_IMPORT_MODELS_FROM_LORS5, _("Import LOR S5 Models/Groups"));
    mnu.Append(ID_PREVIEW_LAYOUT_DXF_EXPORT, _("Export Layout As DXF"));

    // ViewPoint menus
    mnu.AppendSeparator();
    mnu.Append(ID_PREVIEW_RESET, "Reset");
    mnu.Append(ID_PREVIEW_VIEWPOINT_DEFAULT, _("Set Current ViewPoint as Default"));
    mnu.Append(ID_PREVIEW_VIEWPOINT_DEFAULT_RESTORE, _("Restore Default ViewPoint"));
    if (is_3d) {
        mnu.AppendCheckItem(ID_PREVIEW_SHOW_VIEW_CUBE, _("Show View Cube"))->Check(modelPreview->GetShowViewCube());
        mnu.AppendCheckItem(ID_PREVIEW_ORTHOGRAPHIC, _("Orthographic View"))->Check(modelPreview->IsOrthographic());
        if (modelPreview->IsOrthographic()) {
            mnu.AppendCheckItem(ID_PREVIEW_ALIGN_GRID, _("Show Orthographic Grid"))->Check(modelPreview->GetShowAlignGrid());
        }
    }
    mnu.AppendCheckItem(ID_PREVIEW_SNAP_MODELS, _("Snap to Models"))->Check(_snapToModels);
    mnu.AppendCheckItem(ID_PREVIEW_SNAP_GRID, _("Snap to Grid"))->Check(_snapToGrid);
    mnu.AppendSeparator();
    mnu.Append(ID_PREVIEW_SAVE_VIEWPOINT, _("Save Current ViewPoint"));
    if (is_3d) {
        if (xlights->viewpoint_mgr.GetNum3DCameras() > 0) {
            wxMenu* mnuViewPoint = new wxMenu();
            for (int i = 0; i < xlights->viewpoint_mgr.GetNum3DCameras(); ++i)
            {
                mnuViewPoint->Append(ID_PREVIEW_CAMERA_LOAD_BASE + i, xlights->viewpoint_mgr.GetCamera3D(i)->GetName());
            }
            mnu.Append(ID_PREVIEW_VIEWPOINT3D, "Load ViewPoint", mnuViewPoint, "");
            mnuViewPoint->Connect(wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::OnPreviewModelPopup, nullptr, this);

            mnuViewPoint = new wxMenu();
            for (int i = 0; i < xlights->viewpoint_mgr.GetNum3DCameras(); ++i)
            {
                mnuViewPoint->Append(ID_PREVIEW_CAMERA_DELETE_BASE + i, xlights->viewpoint_mgr.GetCamera3D(i)->GetName());
            }
            mnu.Append(ID_PREVIEW_DELETEVIEWPOINT3D, "Delete ViewPoint", mnuViewPoint, "");
            mnuViewPoint->Connect(wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::OnPreviewModelPopup, nullptr, this);
        }
    }
    else {
        if (xlights->viewpoint_mgr.GetNum2DCameras() > 0) {
            wxMenu* mnuViewPoint = new wxMenu();
            for (int i = 0; i < xlights->viewpoint_mgr.GetNum2DCameras(); ++i)
            {
                mnuViewPoint->Append(ID_PREVIEW_CAMERA_LOAD_BASE + i, xlights->viewpoint_mgr.GetCamera2D(i)->GetName());
            }
            mnu.Append(ID_PREVIEW_VIEWPOINT2D, "Load ViewPoint", mnuViewPoint, "");
            mnuViewPoint->Connect(wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::OnPreviewModelPopup, nullptr, this);

            mnuViewPoint = new wxMenu();
            for (int i = 0; i < xlights->viewpoint_mgr.GetNum2DCameras(); ++i)
            {
                mnuViewPoint->Append(ID_PREVIEW_CAMERA_DELETE_BASE + i, xlights->viewpoint_mgr.GetCamera2D(i)->GetName());
            }
            mnu.Append(ID_PREVIEW_DELETEVIEWPOINT2D, "Delete ViewPoint", mnuViewPoint, "");
            mnuViewPoint->Connect(wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::OnPreviewModelPopup, nullptr, this);
        }
    }

    if (IsControllersPageActive()) {
        mnu.AppendSeparator();
        mnu.Append(ID_PREVIEW_MODELS_NOT_ON_CONTROLLER, _("Show Models Not On Controller"));
    }

    mnu.Connect(wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::OnPreviewModelPopup, nullptr, this);
    PopupMenu(&mnu);
    modelPreview->SetFocus();
}

void LayoutPanel::SetSelectedSegmentSize()
{
    PolyLineModel* pmd = dynamic_cast<PolyLineModel*>(selectedBaseObject);
    if (pmd == nullptr) return;
    const int seg = pmd->GetSelectedSegment();
    if (seg < 0 || seg >= pmd->GetNumSegments()) return;

    wxTextEntryDialog dlg(this, "Enter New Segment Size:");
    OptimiseDialogPosition(&dlg);
    if (dlg.ShowModal() != wxID_OK) return;
    long size = -1;
    if (!dlg.GetValue().Trim().Trim(false).ToLong(&size) || size < 0 || size > 100000) {
        DisplayError("The segment size must be a number from 0 to 100000.", this);
        return;
    }
    const auto sizes = pmd->GetSegmentsSizes();
    if (size == 0 && std::accumulate(sizes.begin(), sizes.end(), 0) == sizes[seg]) {
        DisplayError("At least one segment must have lights.", this);
        return;
    }
    // The number of nodes changes, which a running render must not see.
    if (!xlights->AbortRender()) return;
    CreateUndoPoint("SingleModel", pmd->name, std::to_string(seg + 0x800));
    pmd->SetSegmentSize(seg, (int)size);
    pmd->Reinitialize();
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE |
                                                  OutputModelManager::WORK_CALCULATE_START_CHANNELS |
                                                  OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS |
                                                  OutputModelManager::WORK_RELOAD_PROPERTYGRID |
                                                  OutputModelManager::WORK_RELOAD_MODELLIST, "LayoutPanel::SetSelectedSegmentSize", pmd);
}

void LayoutPanel::OnPreviewModelPopup(wxCommandEvent& event)
{
    if (!IsViewOnlyMenuId(event.GetId()) && xlights->RefuseIfLayoutLocked(this)) {
        return;
    }
    if (event.GetId() == ID_PREVIEW_RESET) {
        modelPreview->Reset();
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewModelPopup::ID_PREVIEW_RESET");
    } else if (event.GetId() == ID_PREVIEW_SHOW_VIEW_CUBE) {
        modelPreview->SetShowViewCube(!modelPreview->GetShowViewCube());
        GetXLightsConfig()->Write("LayoutShowViewCube", modelPreview->GetShowViewCube());
    } else if (event.GetId() == ID_PREVIEW_ORTHOGRAPHIC) {
        modelPreview->SetOrthographic(!modelPreview->IsOrthographic());
    } else if (event.GetId() == ID_PREVIEW_ALIGN_GRID) {
        modelPreview->SetShowAlignGrid(!modelPreview->GetShowAlignGrid());
        GetXLightsConfig()->Write("LayoutShowAlignGrid", modelPreview->GetShowAlignGrid());
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewModelPopup::ID_PREVIEW_ALIGN_GRID");
    } else if (event.GetId() == ID_PREVIEW_SNAP_MODELS) {
        _snapToModels = !_snapToModels;
        GetXLightsConfig()->Write("LayoutSnapToModels", _snapToModels);
    } else if (event.GetId() == ID_PREVIEW_SNAP_GRID) {
        _snapToGrid = !_snapToGrid;
        GetXLightsConfig()->Write("LayoutSnapToGrid", _snapToGrid);
    } else if (event.GetId() == ID_PREVIEW_MODELS_NOT_ON_CONTROLLER) {
        UnSelectAllModels();
        for (auto m : modelPreview->GetModels()) {
            const std::string& controllerName = m->GetControllerName();
            m->NotOnController = !m->IsShadowModel() && (controllerName.empty() || controllerName == NO_CONTROLLER);
        }
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW,
            "LayoutPanel::OnPreviewModelPopup::ID_PREVIEW_MODELS_NOT_ON_CONTROLLER");
    } else if (event.GetId() == ID_PREVIEW_MODEL_LINKASSET) {
        DoLinkAsSet();
    } else if (event.GetId() == ID_PREVIEW_MODEL_ADDTOSET) {
        // Find the touched Set and route through DoAddSelectedToSet.
        auto sel = GetSelectedModelsForSetActions();
        ModelSet* target = nullptr;
        for (auto* m : sel) {
            target = xlights->AllModels.GetSetManager().GetSetContaining(m->GetName());
            if (target != nullptr) break;
        }
        if (target != nullptr) DoAddSelectedToSet(target->GetName());
    } else if (event.GetId() == ID_PREVIEW_MODEL_REMOVEFROMSET) {
        DoRemoveSelectedFromSet();
    } else if (event.GetId() == ID_PREVIEW_MODEL_DELETESET) {
        DoDeleteSet();
    } else if (event.GetId() == ID_PREVIEW_MODEL_RENAMESET) {
        DoRenameSet();
    } else if (event.GetId() == ID_PREVIEW_MODEL_MANAGESET) {
        DoManageSet();
    } else if (event.GetId() == ID_PREVIEW_REPLACEMODEL) {
        ReplaceModel();
    } else if (event.GetId() == ID_PREVIEW_ALIGN_TOP) {
        if (editing_models) {
            PreviewModelAlignTops();
        } else {
            objects_panel->PreviewObjectAlignTops();
        }
    } else if (event.GetId() == ID_PREVIEW_SAVE_LAYOUT_IMAGE) {
        PreviewSaveImage();
    } else if (event.GetId() == ID_PREVIEW_PRINT_LAYOUT_IMAGE) {
        PreviewPrintImage();
    } else if (event.GetId() == ID_PREVIEW_IMPORTMODELSFROMRGBEFFECTS) {
        ImportModelsFromRGBEffects();
    } else if (event.GetId() == ID_PREVIEW_IMPORT_MODELS_FROM_LORS5) {
        ImportModelsFromLORS5();
    } else if (event.GetId() == ID_PREVIEW_ALIGN_BOTTOM) {
        if (editing_models) {
            PreviewModelAlignBottoms();
        } else {
            objects_panel->PreviewObjectAlignBottoms();
        }
    } else if (event.GetId() == ID_PREVIEW_ALIGN_GROUND) {
        if (editing_models) {
            PreviewModelAlignWithGround();
        } else {
            objects_panel->PreviewObjectAlignWithGround();
        }
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_CONTROLLERCONNECTION ||
               event.GetId() == ID_PREVIEW_BULKEDIT_CONTROLLERSTARTNULLNODES ||
               event.GetId() == ID_PREVIEW_BULKEDIT_CONTROLLERENDNULLNODES ||
               event.GetId() == ID_PREVIEW_BULKEDIT_CONTROLLERBRIGHTNESS ||
               event.GetId() == ID_PREVIEW_BULKEDIT_CONTROLLERCOLOURORDER ||
               event.GetId() == ID_PREVIEW_BULKEDIT_CONTROLLERGAMMA ||
               event.GetId() == ID_PREVIEW_BULKEDIT_CONTROLLERGROUPCOUNT ||
               event.GetId() == ID_PREVIEW_BULKEDIT_CONTROLLERDIRECTION ||
               event.GetId() == ID_PREVIEW_BULKEDIT_SMARTREMOTE ||
               event.GetId() == ID_PREVIEW_BULKEDIT_CONTROLLERPROTOCOL ||
               event.GetId() == ID_PREVIEW_BULKEDIT_CONTROLLERCONNECTIONINCREMENT ||
               event.GetId() == ID_PREVIEW_BULKEDIT_SMARTREMOTETYPE) {
        BulkEditControllerConnection(event.GetId());
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_CONTROLLERNAME) {
        BulkEditControllerName();
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_SETACTIVE) {
        BulkEditActive(true);
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_SETINACTIVE) {
        BulkEditActive(false);
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_TAGCOLOUR) {
        BulkEditTagColour();
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_PIXELSIZE) {
        BulkEditPixelSize();
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_ROTATEX) {
        BulkEditRotateX();
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_ROTATEY) {
        BulkEditRotateY();
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_ROTATEZ) {
        BulkEditRotateZ();
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_PIXELSTYLE) {
        BulkEditPixelStyle();
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_TRANSPARENCY) {
        BulkEditTransparency();
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_BLACKTRANSPARENCY) {
        BulkEditBlackTranparency();
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_SHADOWMODELFOR) {
        BulkEditShadowModelFor();
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_MODELPROPERTIES) {
        BulkEditModelProperties();
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_PREVIEW) {
        BulkEditControllerPreview();
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_DIMMINGCURVES) {
        BulkEditDimmingCurves();
    } else if (event.GetId() == ID_PREVIEW_ALIGN_LEFT) {
        if (editing_models) {
            PreviewModelAlignLeft();
        } else {
            objects_panel->PreviewObjectAlignLeft();
        }
    } else if (event.GetId() == ID_PREVIEW_ALIGN_RIGHT) {
        if (editing_models) {
            PreviewModelAlignRight();
        } else {
            objects_panel->PreviewObjectAlignRight();
        }
    } else if (event.GetId() == ID_PREVIEW_ALIGN_FRONT) {
        if (editing_models) {
            PreviewModelAlignFronts();
        } else {
            objects_panel->PreviewObjectAlignFronts();
        }
    } else if (event.GetId() == ID_PREVIEW_ALIGN_BACK) {
        if (editing_models) {
            PreviewModelAlignBacks();
        } else {
            objects_panel->PreviewObjectAlignBacks();
        }
    } else if (event.GetId() == ID_PREVIEW_ALIGN_H_CENTER) {
        if (editing_models) {
            PreviewModelAlignHCenter();
        } else {
            objects_panel->PreviewObjectAlignHCenter();
        }
    } else if (event.GetId() == ID_PREVIEW_ALIGN_V_CENTER) {
        if (editing_models) {
            PreviewModelAlignVCenter();
        } else {
            objects_panel->PreviewObjectAlignVCenter();
        }
    } else if (event.GetId() == ID_PREVIEW_ALIGN_D_CENTER) {
        if (editing_models) {
            PreviewModelAlignDCenter();
        } else {
            objects_panel->PreviewObjectAlignDCenter();
        }
    } else if (event.GetId() == ID_PREVIEW_H_DISTRIBUTE) {
        if (editing_models) {
            PreviewModelHDistribute();
        } else {
            objects_panel->PreviewObjectHDistribute();
        }
    } else if (event.GetId() == ID_PREVIEW_V_DISTRIBUTE) {
        if (editing_models) {
            PreviewModelVDistribute();
        } else {
            objects_panel->PreviewObjectVDistribute();
        }
    } else if (event.GetId() == ID_PREVIEW_D_DISTRIBUTE) {
        if (editing_models) {
            PreviewModelDDistribute();
        } else {
            objects_panel->PreviewObjectDDistribute();
        }
    } else if (event.GetId() == ID_PREVIEW_RESIZE_SAMEWIDTH) {
        if (editing_models) {
            PreviewModelResize(true, false, false);
        } else {
            objects_panel->PreviewObjectResize(true, false, false);
        }
    } else if (event.GetId() == ID_PREVIEW_RESIZE_SAMEHEIGHT) {
        if (editing_models) {
            PreviewModelResize(false, true, false);
        } else {
            objects_panel->PreviewObjectResize(false, true, false);
        }
    } else if (event.GetId() == ID_PREVIEW_RESIZE_SAMEDEPTH) {
        if (editing_models) {
            PreviewModelResize(false, false, true);
        } else {
            objects_panel->PreviewObjectResize(false, false, true);
        }
    } else if (event.GetId() == ID_PREVIEW_RESIZE_SAMESIZE) {
        if (editing_models) {
            PreviewModelResize(true, true, true);
        } else {
            objects_panel->PreviewObjectResize(true, true, true);
        }
    } else if (event.GetId() == ID_SET_CENTER_OFFSET) {
        glm::vec3 ray_origin;
        glm::vec3 ray_direction;
        GetMouseLocation(m_previous_mouse_x, m_previous_mouse_y, ray_origin, ray_direction);
        auto mg = GetSelectedModelGroup();
        // The menu was built against a group that can be gone by the time the item
        // is clicked - or the group panel hidden, which makes this return null.
        // Same check the menu-build side already does.
        if (!xlights->AllModels.IsModelValid(mg) || mg == nullptr) {
            return;
        }
        modelPreview->SetCenterOffset(mg, ray_origin.x, ray_origin.y);
        mg->RebuildBuffers();
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                      OutputModelManager::WORK_RELOAD_ALLMODELS |
                                                      OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnModelsPopup::ID_SET_CENTER_OFFSET", nullptr, nullptr, GetSelectedModelName());
    } else if (event.GetId() == ID_PREVIEW_MODEL_NODELAYOUT) {
        ShowNodeLayout();
    } else if (event.GetId() == ID_PREVIEW_MODEL_LOCK) {
        LockSelectedModels(true);
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW |
                                                      OutputModelManager::WORK_RELOAD_PROPERTYGRID, "LayoutPanel::OnPreviewModelPopup::ID_PREVIEW_MODEL_LOCK");
    } else if (event.GetId() == ID_PREVIEW_MODEL_UNLOCK) {
        LockSelectedModels(false);
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW |
                                                      OutputModelManager::WORK_RELOAD_PROPERTYGRID, "LayoutPanel::OnPreviewModelPopup::ID_PREVIEW_MODEL_UNLOCK");
    } else if (event.GetId() == ID_PREVIEW_MODEL_UNLINKFROMBASE) {
        UnlinkSelectedModels();
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewModelPopup::ID_PREVIEW_MODEL_UNLINKFROMBASE");
    } else if (event.GetId() == ID_PREVIEW_MODEL_PROMOTETOBASE) {
        PromoteSelectedModelsToBase();
    } else if (event.GetId() == ID_PREVIEW_MODEL_EXPORTASCUSTOM) {
        Model* md = dynamic_cast<Model*>(selectedBaseObject);
        if (md == nullptr)
            return;
        {
            wxString name = wxString(md->GetName()).Trim(true).Trim(false);
            wxLogNull logNo; // kludge: avoid "error 0" message from wxWidgets after new file is written
            wxString fn = wxFileSelector(_("Choose output file"), wxEmptyString, name, wxEmptyString, "Custom Model files (*.xmodel)|*.xmodel", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
            if (!fn.IsEmpty()) {
                ObtainAccessToURL(ToStdString(fn), true);
                FileSerializingVisitor visitor(ToStdString(fn), true /*exporting*/);
                XModelFiles::Packer packer(md->GetName());
                visitor.SetFilePacker(&packer);
                if (!visitor.IsOpen())
                    DisplayError("Unable to create file " + ToStdString(fn));
                else
                    md->ExportAsCustomXModel(visitor);
            }
        }
    } else if (event.GetId() == ID_PREVIEW_MODEL_EXPORTASCUSTOM3D) {
        Model* md = dynamic_cast<Model*>(selectedBaseObject);
        if (md == nullptr)
            return;
        {
            wxString name = wxString(md->GetName()).Trim(true).Trim(false);
            wxLogNull logNo; // kludge: avoid "error 0" message from wxWidgets after new file is written
            wxString fn = wxFileSelector(_("Choose output file"), wxEmptyString, name, wxEmptyString, "Custom Model files (*.xmodel)|*.xmodel", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
            if (!fn.IsEmpty()) {
                ObtainAccessToURL(ToStdString(fn), true);
                FileSerializingVisitor visitor(ToStdString(fn), true /*exporting*/);
                XModelFiles::Packer packer(md->GetName());
                visitor.SetFilePacker(&packer);
                if (!visitor.IsOpen())
                    DisplayError("Unable to create file " + ToStdString(fn));
                else
                    md->ExportAsCustomXModel3D(visitor);
            }
        }
    } else if (event.GetId() == ID_PREVIEW_MODEL_CREATEGROUP) {
        CreateModelGroupFromSelected();
    } else if (event.GetId() == ID_MNU_ADD_TO_EXISTING_GROUPS) {
        AddSelectedToExistingGroups();
    } else if (event.GetId() == ID_MNU_REMOVE_FROM_EXISTING_GROUPS) {
        RemoveSelectedFromExistingGroups();
    } else if (event.GetId() == ID_PREVIEW_MODEL_WIRINGVIEW) {
        ShowWiring();
    } else if (event.GetId() == ID_PREVIEW_MODEL_WIRETOCLOSESTCONTROLLER) {
        WireToClosestControllerOpenPort();
    } else if (event.GetId() == ID_PREVIEW_MODEL_CAD_EXPORT) {
        ExportModelAsCAD();
    } else if (event.GetId() == ID_PREVIEW_LAYOUT_DXF_EXPORT) {
        ExportLayoutDXF();
    } else if (event.GetId() == ID_PREVIEW_EXPORT_FACESSTATESSUBMODELS) {
        ExportFacesStatesSubModels();
    } else if (event.GetId() == ID_PREVIEW_MODEL_ASPECTRATIO) {
        Model* md = dynamic_cast<Model*>(selectedBaseObject);
        if (md == nullptr)
            return;
        int screen_wi = md->GetBaseObjectScreenLocation().GetMWidth();
        int screen_ht = md->GetBaseObjectScreenLocation().GetMHeight();
        float render_ht = md->GetBaseObjectScreenLocation().GetRenderHt();
        float render_wi = md->GetBaseObjectScreenLocation().GetRenderWi();
        float ht_ratio = render_ht / (float)screen_ht;
        float wi_ratio = render_wi / (float)screen_wi;
        if (ht_ratio > wi_ratio) {
            render_wi = render_wi / ht_ratio;
            md->GetBaseObjectScreenLocation().SetMWidth((int)render_wi);
        } else {
            render_ht = render_ht / wi_ratio;
            md->GetBaseObjectScreenLocation().SetMHeight((int)render_ht);
        }
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW |
                                                      OutputModelManager::WORK_RELOAD_PROPERTYGRID |
                                                      OutputModelManager::WORK_RELOAD_ALLMODELS, "LayoutPanel::OnPreviewModelPopup::ID_PREVIEW_MODEL_ASPECTRATIO", nullptr, nullptr, GetSelectedModelName());
    } else if (event.GetId() == ID_PREVIEW_MODEL_EXPORTXLIGHTSMODEL) {
        std::vector<const Model*> selectedModels;
        for (const auto& m : modelPreview->GetModels()) {
            if (m->Selected() || m->GroupSelected()) {
                const Model* md = dynamic_cast<const Model*>(m);
                if (md != nullptr)
                    selectedModels.push_back(md);
            }
        }
        if (selectedModels.empty()) {
            const Model* md = dynamic_cast<const Model*>(selectedBaseObject);
            if (md != nullptr)
                selectedModels.push_back(md);
        }
        if (selectedModels.empty())
            return;
        XmlSerializer serializer;
        wxString defaultName = selectedModels.size() == 1 ? wxString(selectedModels[0]->GetName()) : wxString("models");
        wxString filename = wxFileSelector(_("Choose output file"), wxEmptyString, defaultName, wxEmptyString, "Custom Model files (*.xmodel)|*.xmodel", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
        if (!filename.IsEmpty()) {
            ObtainAccessToURL(filename, true);
            pugi::xml_document doc = selectedModels.size() == 1
                ? serializer.SerializeModel(selectedModels[0], /*includeGroups*/ true, /*forExport*/ true, /*embedFiles*/ true)
                : serializer.SerializeModels(selectedModels, /*includeGroups*/ true, /*forExport*/ true, /*embedFiles*/ true);
            doc.save_file(ToStdString(filename).c_str());
        }
    } else if (event.GetId() == ID_PREVIEW_DELETE_ACTIVE) {
        DeleteCurrentPreview();
    } else if (event.GetId() == ID_PREVIEW_RENAME_ACTIVE) {
        RenameCurrentPreview();
    } else if (event.GetId() == ID_PREVIEW_MODEL_ADDPOINT) {
        Model* md = dynamic_cast<Model*>(selectedBaseObject);
        if (md == nullptr)
            return;
        int handle = md->GetSelectedSegment();
        CreateUndoPoint("SingleModel", md->name, std::to_string(handle + 0x8000));
        md->InsertHandle(handle, modelPreview->GetCameraZoomForHandles(), modelPreview->GetHandleScale());
        md->Reinitialize();
        // SetupPropGrid(md);
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_PROPERTYGRID |
                                                      OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewModelPopup::ID_PREVIEW_MODEL_ADDPOINT");
    } else if (event.GetId() == ID_PREVIEW_MODEL_DELETEPOINT) {
        Model* md = dynamic_cast<Model*>(selectedBaseObject);
        if (md == nullptr)
            return;
        auto selectedId = md->GetSelectedHandleId();
        if (selectedId && selectedId->role == handles::Role::Vertex &&
            md->GetNumHandles() > 2) {
            // PolyPoint vertex int convention is 1-based.
            const int legacyHandle = selectedId->index + 1;
            CreateUndoPoint("SingleModel", md->name, std::to_string(legacyHandle + 0x4000));
            md->DeleteHandle(legacyHandle);
            md->SelectHandle();
            md->GetModelScreenLocation().SelectSegment(-1);
            md->Reinitialize();
            // SetupPropGrid(md);
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_PROPERTYGRID |
                                                          OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewModelPopup::ID_PREVIEW_MODEL_DELETEPOINT");
        }
    } else if (event.GetId() == ID_PREVIEW_MODEL_ADDCURVE) {
        Model* md = dynamic_cast<Model*>(selectedBaseObject);
        if (md == nullptr)
            return;
        int seg = md->GetSelectedSegment();
        CreateUndoPoint("SingleModel", md->name, std::to_string(seg + 0x2000));
        md->SetCurve(seg, true);
        md->Reinitialize();
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewModelPopup::ID_PREVIEW_MODEL_ADDCURVE");
    } else if (event.GetId() == ID_PREVIEW_MODEL_DELCURVE) {
        Model* md = dynamic_cast<Model*>(selectedBaseObject);
        if (md == nullptr)
            return;
        int seg = md->GetSelectedSegment();
        CreateUndoPoint("SingleModel", md->name, std::to_string(seg + 0x1000));
        md->SetCurve(seg, false);
        md->Reinitialize();
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewModelPopup::ID_PREVIEW_MODEL_DELCURVE");
    } else if (event.GetId() == ID_PREVIEW_MODEL_SET_SEGMENTS) {
        SetSelectedSegmentSize();
    } else if (event.GetId() == ID_PREVIEW_VIEWPOINT_DEFAULT) {
        modelPreview->SaveDefaultCameraPosition();
    } else if (event.GetId() == ID_PREVIEW_VIEWPOINT_DEFAULT_RESTORE) {
        modelPreview->RestoreDefaultCameraPosition();
    } else if (event.GetId() == ID_PREVIEW_SAVE_VIEWPOINT) {
        modelPreview->SaveCurrentCameraPosition();
        SetDirtyHiLight(true);
    } else if (event.GetId() == ID_PREVIEW_FLIP_HORIZONTAL) {
        if (editing_models) {
            PreviewModelFlipH();
        } else {
            objects_panel->PreviewObjectFlipH();
        }
    } else if (event.GetId() == ID_PREVIEW_FLIP_VERTICAL) {
        if (editing_models) {
            PreviewModelFlipV();
        } else {
            objects_panel->PreviewObjectFlipV();
        }
    } else if (event.GetId() == ID_PREVIEW_SWAP_START_END) {
        if (editing_models) {
            Model* md = dynamic_cast<Model*>(selectedBaseObject);
            if (md != nullptr && md->SupportsSwapStartEnd() && !md->IsLocked()) {
                CreateUndoPoint("SingleModel", md->name);
                md->SwapStartEnd();
                xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_SCREEN_LOCATION_CHANGE,
                                                              "LayoutPanel::OnPreviewModelPopup::ID_PREVIEW_SWAP_START_END");
            }
        }
    } else if (is_3d) {
        long loadIdx = event.GetId() - ID_PREVIEW_CAMERA_LOAD_BASE;
        long deleteIdx = event.GetId() - ID_PREVIEW_CAMERA_DELETE_BASE;
        if (loadIdx >= 0 && loadIdx < xlights->viewpoint_mgr.GetNum3DCameras()) {
            modelPreview->SetCamera3D(loadIdx);
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewModelPopup::3dCamera");
        } else if (deleteIdx >= 0 && deleteIdx < xlights->viewpoint_mgr.GetNum3DCameras()) {
            std::string viewpointName = xlights->viewpoint_mgr.GetCamera3D(deleteIdx)->GetName();
            wxString message = wxString::Format("Are you sure you want to delete the 3D viewpoint '%s'?\n\nThis action cannot be undone.", viewpointName);
            if (wxMessageBox(message, "Confirm Delete Viewpoint", wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION, this) == wxYES) {
                xlights->viewpoint_mgr.DeleteCamera3D(deleteIdx);
            }
        }
    } else {
        long loadIdx = event.GetId() - ID_PREVIEW_CAMERA_LOAD_BASE;
        long deleteIdx = event.GetId() - ID_PREVIEW_CAMERA_DELETE_BASE;
        if (loadIdx >= 0 && loadIdx < xlights->viewpoint_mgr.GetNum2DCameras()) {
            modelPreview->SetCamera2D(loadIdx);
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewModelPopup::2dCamera");
        } else if (deleteIdx >= 0 && deleteIdx < xlights->viewpoint_mgr.GetNum2DCameras()) {
            std::string viewpointName = xlights->viewpoint_mgr.GetCamera2D(deleteIdx)->GetName();
            wxString message = wxString::Format("Are you sure you want to delete the 2D viewpoint '%s'?\n\nThis action cannot be undone.", viewpointName);
            if (wxMessageBox(message, "Confirm Delete Viewpoint", wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION, this) == wxYES) {
                xlights->viewpoint_mgr.DeleteCamera2D(deleteIdx);
            }
        }
    }
}

void LayoutPanel::PreviewModelAlignWithGround()
{
    int selectedindex = GetSelectedModelIndex();
    if (selectedindex < 0) return;

    CreateUndoPoint("All", modelPreview->GetModels()[selectedindex]->name);

    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    auto& setMgr = xlights->AllModels.GetSetManager();
    std::set<ModelSet*> doneSets;
    std::set<ModelSet*> blockedSets;
    for (size_t i = 0; i<modelPreview->GetModels().size(); i++)
    {
        Model* m = modelPreview->GetModels()[i];
        if (m->GroupSelected() || m->Selected())
        {
            ModelSet* s = setMgr.GetSetContaining(m->GetName());
            if (s == nullptr) {
                m->SetBottom(0.0F);
                continue;
            }
            if (doneSets.count(s) != 0 || blockedSets.count(s) != 0) {
                continue;
            }
            if (xlights->AllModels.IsModelSetFrozen(s)) {
                blockedSets.insert(s);
                continue;
            }
            doneSets.insert(s);
            // Ground the Set as a rigid unit: shift every member by the same
            // amount so the lowest member touches the ground.
            float minBottom = std::numeric_limits<float>::max();
            for (const auto& name : s->GetMembers()) {
                Model* mm = xlights->AllModels[name];
                if (mm != nullptr) {
                    minBottom = std::min(minBottom, mm->GetBottom());
                }
            }
            if (minBottom != std::numeric_limits<float>::max()) {
                TranslateModelSet(s, -minBottom, &BaseObject::GetBottom, &BaseObject::SetBottom);
            }
        }
    }

    ReportBlockedSets(blockedSets, "Align With Ground");
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_VISUAL_CHANGE, "LayoutPanel::PreviewModelAlignWithGround");

    ReselectTreeModels(selectedModelPaths);
}

void LayoutPanel::EditSubmodels()
{
    Model* md = dynamic_cast<Model*>(selectedBaseObject);
    if (md == nullptr || md->GetDisplayAs() == DisplayAsType::ModelGroup || md->GetDisplayAs() == DisplayAsType::SubModel)
        return;

    CollabLayoutEditLock collabLock(md, "submodels", this);
    if (!collabLock.Granted()) {
        return;
    }
    ModelDefinitionsDialog dlg(this, &xlights->_outputManager, md, TAB_SUBMODELS);
    if (dlg.ShowModal() == wxID_OK) {
        if (dlg.HasContentChanged()) {
            md->IncrementChangeCount();
            md->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "LayoutPanel::EditSubmodels");
        }
        updatePropertyGrid();
    }
    if (dlg.GetReloadLayout()) {
        wxCommandEvent eventForceRefresh(EVT_FORCE_SEQUENCER_REFRESH);
        wxPostEvent(xLightsApp::GetFrame(), eventForceRefresh);
        md->AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS |
                        OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "LayoutPanel::EditSubmodels");
    }
}

void LayoutPanel::EditFaces()
{
    Model* md = dynamic_cast<Model*>(selectedBaseObject);
    if (md == nullptr || md->GetDisplayAs() == DisplayAsType::ModelGroup || md->GetDisplayAs() == DisplayAsType::SubModel)
        return;

    CollabLayoutEditLock collabLock(md, "faces", this);
    if (!collabLock.Granted()) {
        return;
    }
    ModelDefinitionsDialog dlg(this, &xlights->_outputManager, md, TAB_FACES);
    if (dlg.ShowModal() == wxID_OK) {
        if (dlg.HasContentChanged()) {
            for (const auto& [oldName, newName] : dlg.GetRenamedFaces()) {
                xlights->GetSequenceElements().RenameModelFaceReferences(md->GetName(), oldName, newName);
            }
            md->IncrementChangeCount();
            md->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "LayoutPanel::EditFaces");
        }
        updatePropertyGrid();
    }
}

void LayoutPanel::EditStates()
{
    Model* md = dynamic_cast<Model*>(selectedBaseObject);
    if (md == nullptr || md->GetDisplayAs() == DisplayAsType::ModelGroup || md->GetDisplayAs() == DisplayAsType::SubModel)
        return;

    CollabLayoutEditLock collabLock(md, "states", this);
    if (!collabLock.Granted()) {
        return;
    }
    ModelDefinitionsDialog dlg(this, &xlights->_outputManager, md, TAB_STATES);
    if (dlg.ShowModal() == wxID_OK) {
        if (dlg.HasContentChanged()) {
            md->IncrementChangeCount();
            md->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "LayoutPanel::EditStates");
        }
        updatePropertyGrid();
    }
}

void LayoutPanel::EditModelData()
{
    CustomModel* md = dynamic_cast<CustomModel*>(selectedBaseObject);
    if (md == nullptr || md->GetDisplayAs() != DisplayAsType::Custom)
        return;

    CollabLayoutEditLock collabLock(md, "custom model", this);
    if (!collabLock.Granted()) {
        return;
    }
    md->SaveDisplayDimensions();
    auto oldAutoSave = xLightsApp::GetFrame()->_suspendAutoSave;
    xLightsApp::GetFrame()->_suspendAutoSave = true; // because we will tamper with model we need to suspend autosave
    CustomModelDialog dlg(this, &xlights->_outputManager);
    dlg.Setup(md);
    if (dlg.ShowModal() == wxID_OK) {
        dlg.Save(md);
        md->RestoreDisplayDimensions();
        md->IncrementChangeCount();
        md->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "LayoutPanel::EditModelData");
    } else {
        md->RestoreDisplayDimensions();
        xLightsApp::GetFrame()->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "CustomModel::CancelCustomData");
    }
    xLightsApp::GetFrame()->_suspendAutoSave = oldAutoSave;
}

void LayoutPanel::ShowNodeLayout()
{
    Model* md = dynamic_cast<Model*>(selectedBaseObject);
    if (md == nullptr || md->GetDisplayAs() == DisplayAsType::ModelGroup || md->GetDisplayAs() == DisplayAsType::SubModel) return;
    wxString html = md->ChannelLayoutHtml(xlights->GetOutputManager(), IsDarkMode());
    ChannelLayoutDialog dialog(this);
    dialog.SetTitle(wxString::Format(_("Node Layout - %s"), md->GetName()));
    dialog.SetHtmlSource(html);
    dialog.ShowModal();
}

void LayoutPanel::ShowWiring()
{
    Model* md = dynamic_cast<Model*>(selectedBaseObject);
    if (md == nullptr || md->GetDisplayAs() == DisplayAsType::ModelGroup || md->GetDisplayAs() == DisplayAsType::SubModel) return;
    WiringDialog dlg(this, md->GetName());
    dlg.SetData(md);
    dlg.ShowModal();
}

// Finds the nearest controller (by the physical placement of its
// ControllerObject in the layout, when one exists) that still has enough
// *consecutive* unused pixel ports to hold every physical string the model
// needs - a model with N strings occupies ports [port .. port+N-1]
// (ControllerConnection::GetPortSR) - assigns the model to that
// controller/base port, and enables the model in the layout. Controllers
// with no placed ControllerObject are tried last, in output-list order,
// since there is nothing to measure distance against.
void LayoutPanel::WireToClosestControllerOpenPort()
{
    Model* model = dynamic_cast<Model*>(selectedBaseObject);
    if (model == nullptr || model->GetDisplayAs() == DisplayAsType::ModelGroup || model->GetDisplayAs() == DisplayAsType::SubModel) return;

    const int stringsNeeded = std::max(1, model->GetNumPhysicalStrings());

    OutputManager* om = xlights->GetOutputManager();
    auto controllers = om->GetControllers();

    const float mx = model->GetHcenterPos();
    const float my = model->GetVcenterPos();
    const float mz = model->GetDcenterPos();

    std::vector<std::pair<double, Controller*>> placed;
    std::vector<Controller*> unplaced;
    for (auto* c : controllers) {
        ControllerCaps* caps = c->GetControllerCaps();
        if (caps == nullptr || caps->GetMaxPixelPort() < stringsNeeded) continue;

        ControllerObject* co = xlights->AllObjects.GetControllerObject(c->GetName());
        if (co != nullptr) {
            const double dx = co->GetHcenterPos() - mx;
            const double dy = co->GetVcenterPos() - my;
            const double dz = co->GetDcenterPos() - mz;
            placed.emplace_back(std::sqrt(dx * dx + dy * dy + dz * dz), c);
        } else {
            unplaced.push_back(c);
        }
    }
    std::sort(placed.begin(), placed.end(), [](const auto& a, const auto& b) { return a.first < b.first; });

    std::vector<Controller*> candidates;
    candidates.reserve(placed.size() + unplaced.size());
    for (const auto& p : placed) candidates.push_back(p.second);
    for (auto* c : unplaced) candidates.push_back(c);

    for (auto* c : candidates) {
        ControllerCaps* caps = c->GetControllerCaps();
        const int maxPort = caps->GetMaxPixelPort();
        UDController cud(c, om, &xlights->AllModels, false);

        // Which ports are already fully unused, and (as a fallback protocol
        // hint) the protocol of the first occupied port we see.
        std::vector<bool> empty(maxPort + 1, false);
        std::string existingProtocol;
        for (int p = 1; p <= maxPort; ++p) {
            UDControllerPort* port = cud.GetControllerPixelPort(p);
            auto portModels = port->GetModels();
            empty[p] = portModels.empty();
            if (!portModels.empty() && existingProtocol.empty()) {
                existingProtocol = portModels.front()->GetModel()->GetControllerProtocol();
            }
        }

        // First run of `stringsNeeded` consecutive empty ports.
        int openPort = -1;
        for (int p = 1; p + stringsNeeded - 1 <= maxPort; ++p) {
            bool allEmpty = true;
            for (int i = 0; i < stringsNeeded; ++i) {
                if (!empty[p + i]) { allEmpty = false; break; }
            }
            if (allEmpty) { openPort = p; break; }
        }
        if (openPort == -1) continue;

        std::string protocol = model->GetControllerProtocol();
        if (protocol.empty() || !caps->IsValidPixelProtocol(protocol)) {
            protocol = existingProtocol;
        }
        if (protocol.empty() || !caps->IsValidPixelProtocol(protocol)) {
            auto pp = caps->GetPixelProtocols();
            protocol = pp.empty() ? "" : pp.front();
        }
        if (protocol.empty()) continue;

        CreateUndoPoint("SingleModel", model->name);

        model->SetControllerName(c->GetName(), true);
        model->SetControllerProtocol(protocol);
        model->GetCtrlConn().SetCtrlPort(openPort);
        model->SetActive(true);

        xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS, "WireToClosestControllerOpenPort");
        xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_CALCULATE_START_CHANNELS, "WireToClosestControllerOpenPort");
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                      OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "WireToClosestControllerOpenPort");
        xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_RELOAD_PROPERTYGRID, "WireToClosestControllerOpenPort");
        xlights->GetOutputModelManager()->AddImmediateWork(OutputModelManager::WORK_RELOAD_ALLMODELS, "WireToClosestControllerOpenPort");
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "WireToClosestControllerOpenPort");

        xlights->SetStatusText(stringsNeeded > 1
            ? wxString::Format("Wired '%s' to controller '%s' pixel ports %d-%d", model->GetName(), c->GetName(), openPort, openPort + stringsNeeded - 1)
            : wxString::Format("Wired '%s' to controller '%s' pixel port %d", model->GetName(), c->GetName(), openPort));
        return;
    }

    wxMessageBox(stringsNeeded > 1
        ? wxString::Format("No controller with %d consecutive open pixel ports was found.", stringsNeeded)
        : wxString("No controller with an open pixel port was found."),
        "Wire to Closest Controller", wxOK | wxICON_INFORMATION, this);
}

void LayoutPanel::ExportModelAsCAD()
{
    Model* md = dynamic_cast<Model*>(selectedBaseObject);
    if (md == nullptr || md->GetDisplayAs() == DisplayAsType::ModelGroup || md->GetDisplayAs() == DisplayAsType::SubModel) return;

#ifdef __WXOSX__
    static std::string const filter = "DXF STL VRML File (*.dxf;*.stl;*.wrl)|*.dxf;*.stl;*.wrl";
#else
    static std::string const filter = "DXF File (*.dxf)|*.dxf|STL File (*.stl)|*.stl|VRML File (*.wrl)|*.wrl";
#endif

    wxString const filename = wxFileSelector(_("Choose Output File"), wxEmptyString, md->GetName(), wxEmptyString, filter, wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (filename != "") {
        ObtainAccessToURL(ToStdString(filename), true);
        wxFileName file(filename);
        if (ModelToCAD::ExportCAD(md, filename, file.GetExt())) {
            xlights->SetStatusText(wxString::Format("Exported '%s' Successfully", filename));
        } else {
            xlights->SetStatusText(wxString::Format("Export Failed '%s'", filename));
        }
    }
}

void LayoutPanel::ExportLayoutDXF()
{
    wxString const filename = wxFileSelector(_("Choose output file"), wxEmptyString, currentLayoutGroup + "_Layout", wxEmptyString, "DXF File (*.dxf)|*.dxf", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (filename != "") {
        ObtainAccessToURL(ToStdString(filename), true);
        if (ModelToCAD::ExportCAD(&xlights->AllModels, filename, "dxf", currentLayoutGroup)) {
            xlights->SetStatusText(wxString::Format("Exported '%s' Successfully", filename));
        } else {
            xlights->SetStatusText(wxString::Format("Export Failed '%s'", filename));
        }
    }
}

void LayoutPanel::ExportFacesStatesSubModels() {
    Model* selectedModel = dynamic_cast<Model*>(selectedBaseObject);
    if (selectedModel == nullptr || selectedModel->GetDisplayAs() == DisplayAsType::ModelGroup || selectedModel->GetDisplayAs() == DisplayAsType::SubModel)
        return;

    if (wxMessageBox("Are you sure you want to Export this model's Face/States/SubModels definitions to other models?\nThis will override all the other model's existing properties and there is no way to undo it.","Are you sure?", wxYES_NO | wxCENTER, this) == wxNO) {
        return;
    }
    wxArrayString choices;
    
    for (const auto& model : modelPreview->GetModels()) {
        if (model->Name() == selectedBaseObject->Name() || model->GetDisplayAs() == DisplayAsType::Image || model->GetDisplayAs() == DisplayAsType::Label || model->GetDisplayAs() == DisplayAsType::ModelGroup)
            continue;
        choices.Add(model->Name());
    }

    CheckboxSelectDialog dlg(this, "Export Face/States/SubModels to Other Models", choices);
    OptimiseDialogPosition(&dlg);

    if (dlg.ShowModal() == wxID_OK) {
        std::map<std::string, std::map<std::string, std::string>> sourceFaces = selectedModel->GetFaceInfo();
        std::map<std::string, std::map<std::string, std::string>> sourceStates = selectedModel->GetStateInfo();

        for (auto const& name : dlg.GetSelectedItems()) {
            Model* targetModel = xlights->GetModel(name);

            auto targetFaces = targetModel->GetFaceInfo();
            for (const auto& [name, data] : sourceFaces) {
                targetFaces[name] = data;
            }
            targetModel->SetFaceInfo(targetFaces);

            auto targetStates = targetModel->GetStateInfo();
            for (const auto& [name, data] : sourceStates) {
                targetStates[name] = data;
            }
            targetModel->SetStateInfo(targetStates);

            for (int i = 0; i < selectedModel->GetNumSubModels(); ++i) {
                const SubModel* sourceSubModel = dynamic_cast<const SubModel*>(selectedModel->GetSubModel(i));
                if (sourceSubModel != nullptr) {
                    targetModel->RemoveSubModel(sourceSubModel->GetName());
                    SubModel* sm = new SubModel(targetModel, sourceSubModel);
                    targetModel->AddSubmodel(sm);
                }
            }
            targetModel->IncrementChangeCount();
        }
        // The target models' SubModel objects were freed and rebuilt above and
        // model groups cache raw pointers to the submodels they name.
        xlights->AllModels.ResetModelGroups();
        xlights->MarkEffectsFileDirty();
    }
}

void LayoutPanel::PreviewModelAlignTops()
{
    int selectedindex = GetSelectedModelIndex();
    if (selectedindex<0) return;

    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    CreateUndoPoint("All", modelPreview->GetModels()[selectedindex]->name);
    float top = modelPreview->GetModels()[selectedindex]->GetTop();
    std::set<ModelSet*> doneSets;
    std::set<ModelSet*> blockedSets;
    for (size_t i = 0; i < modelPreview->GetModels().size(); i++)
    {
        if(modelPreview->GetModels()[i]->GroupSelected())
        {
            AlignSetAware(modelPreview->GetModels()[i], top, &BaseObject::GetTop, &BaseObject::SetTop, doneSets, blockedSets);
        }
    }

    ReportBlockedSets(blockedSets, "Align Tops");
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::PreviewModelAlignTops");

    ReselectTreeModels(selectedModelPaths);
}

void LayoutPanel::PreviewModelAlignBottoms()
{
    int selectedindex = GetSelectedModelIndex();
    if (selectedindex < 0) return;

    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    CreateUndoPoint("All", modelPreview->GetModels()[selectedindex]->name);
    float bottom = modelPreview->GetModels()[selectedindex]->GetBottom();
    std::set<ModelSet*> doneSets;
    std::set<ModelSet*> blockedSets;
    for (size_t i = 0; i<modelPreview->GetModels().size(); i++)
    {
        if(modelPreview->GetModels()[i]->GroupSelected())
        {
            AlignSetAware(modelPreview->GetModels()[i], bottom, &BaseObject::GetBottom, &BaseObject::SetBottom, doneSets, blockedSets);
        }
    }

    ReportBlockedSets(blockedSets, "Align Bottoms");
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::PreviewModelAlignBottoms");

    ReselectTreeModels(selectedModelPaths);
}

void LayoutPanel::PreviewModelAlignLeft()
{
    int selectedindex = GetSelectedModelIndex();
    if (selectedindex < 0) return;

    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    CreateUndoPoint("All", modelPreview->GetModels()[selectedindex]->name);
    float left = modelPreview->GetModels()[selectedindex]->GetLeft();
    std::set<ModelSet*> doneSets;
    std::set<ModelSet*> blockedSets;
    for (size_t i = 0; i<modelPreview->GetModels().size(); i++)
    {
        if(modelPreview->GetModels()[i]->GroupSelected())
        {
            AlignSetAware(modelPreview->GetModels()[i], left, &BaseObject::GetLeft, &BaseObject::SetLeft, doneSets, blockedSets);
        }
    }

    ReportBlockedSets(blockedSets, "Align Left");
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::PreviewModelAlignLeft");

    ReselectTreeModels(selectedModelPaths);
}

void LayoutPanel::PreviewModelAlignFronts()
{
    int selectedindex = GetSelectedModelIndex();
    if (selectedindex < 0) return;

    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    CreateUndoPoint("All", modelPreview->GetModels()[selectedindex]->name);
    float front = modelPreview->GetModels()[selectedindex]->GetFront();
    std::set<ModelSet*> doneSets;
    std::set<ModelSet*> blockedSets;
    for (size_t i = 0; i<modelPreview->GetModels().size(); i++)
    {
        if (modelPreview->GetModels()[i]->GroupSelected())
        {
            AlignSetAware(modelPreview->GetModels()[i], front, &BaseObject::GetFront, &BaseObject::SetFront, doneSets, blockedSets);
        }
    }

    ReportBlockedSets(blockedSets, "Align Fronts");
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::PreviewModelAlignFronts");

    ReselectTreeModels(selectedModelPaths);
}

void LayoutPanel::PreviewModelAlignBacks()
{
    int selectedindex = GetSelectedModelIndex();
    if (selectedindex < 0) return;

    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    CreateUndoPoint("All", modelPreview->GetModels()[selectedindex]->name);
    float back = modelPreview->GetModels()[selectedindex]->GetBack();
    std::set<ModelSet*> doneSets;
    std::set<ModelSet*> blockedSets;
    for (size_t i = 0; i<modelPreview->GetModels().size(); i++)
    {
        if (modelPreview->GetModels()[i]->GroupSelected())
        {
            AlignSetAware(modelPreview->GetModels()[i], back, &BaseObject::GetBack, &BaseObject::SetBack, doneSets, blockedSets);
        }
    }

    ReportBlockedSets(blockedSets, "Align Backs");
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::PreviewModelAlignBacks");

    ReselectTreeModels(selectedModelPaths);
}

void LayoutPanel::PreviewModelResize(bool sameWidth, bool sameHeight, bool sameDepth)
{
    int selectedindex = GetSelectedModelIndex();
    if (selectedindex < 0) return;

    if (!xlights->AbortRender()) return;

    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    CreateUndoPoint("All", modelPreview->GetModels()[selectedindex]->name);

    Model* selectedModel = modelPreview->GetModels()[selectedindex];
    DisplayAsType selectedType = selectedModel->GetDisplayAs();
    float width = selectedModel->GetRestorableMWidth();
    float height = selectedModel->GetRestorableMHeight();
    float depth = selectedModel->GetRestorableMDepth();

    bool isBoxed = false;
    if ((dynamic_cast<ModelWithScreenLocation<BoxedScreenLocation>*>(selectedModel) != nullptr)) {
        isBoxed = true;
    }

    bool isCustom3d = false;
    std::string customFingerprint = "";

    // check if custom 3d and set model fingerprint
    if (selectedType == DisplayAsType::Custom) {
        CustomModel *cm = dynamic_cast<CustomModel*>(selectedModel);
        isCustom3d = cm && cm->GetCustomDepth() > 1;
        if (isCustom3d) {
            customFingerprint = cm->GetCustomData();
        }
    }

    for (size_t i = 0; i < modelPreview->GetModels().size(); i++) {
        if (modelPreview->GetModels()[i]->GroupSelected()) {
            Model* modelToResize = modelPreview->GetModels()[i];
            DisplayAsType modelType = modelToResize->GetDisplayAs();
            bool custom3dPrintsMatch = false;

            // if selected is Custom3d check if model fingerprints match
            if (isCustom3d && !customFingerprint.empty()) {
                CustomModel *cm = dynamic_cast<CustomModel*>(modelToResize);

                std::string mToResizeFingerprint = cm == nullptr ? "" : cm->GetCustomData();
                if (customFingerprint == mToResizeFingerprint) {
                    custom3dPrintsMatch = true;
                }
            }

            if ((isBoxed && selectedType == modelType && selectedType != DisplayAsType::Custom) || custom3dPrintsMatch) {
                // boxed model, types match and not a custom model OR custom 3d model and fingerprints matched so use scale matrix
                glm::vec3 matrixScale = selectedModel->GetModelScreenLocation().GetScaleMatrix();
                BoxedScreenLocation& resizeLoc = (BoxedScreenLocation&)modelToResize->GetModelScreenLocation();
                if (sameWidth && sameHeight) {
                    resizeLoc.SetScaleMatrix(matrixScale);
                } else {
                    float scaleX = sameWidth ? matrixScale.x : resizeLoc.GetScaleX();
                    float scaleY = sameHeight ? matrixScale.y : resizeLoc.GetScaleY();
                    resizeLoc.SetScale(scaleX, scaleY);
                    // Depth has always followed a partial resize on boxed models.
                    resizeLoc.SetScaleZ(matrixScale.z);
                }
            } else {
                // no special resizing, same as 2020.24 and prior
                bool z_scale = modelToResize->GetBaseObjectScreenLocation().GetSupportsZScaling();

                if (sameWidth) {
                    modelToResize->SetWidth(width);
                }

                if (sameHeight) {
                    modelToResize->SetHeight(height);
                }

                // Width has always carried depth with it on models that z-scale.
                if ((sameDepth || sameWidth) && z_scale) {
                    modelToResize->GetBaseObjectScreenLocation().SetMDepth(depth);
                }
            }
        }
    }

    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::PreviewModelAlignResize");

    ReselectTreeModels(selectedModelPaths);
}

void LayoutPanel::PreviewModelAlignRight()
{
    int selectedindex = GetSelectedModelIndex();
    if (selectedindex < 0) return;

    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    CreateUndoPoint("All", modelPreview->GetModels()[selectedindex]->name);
    float right = modelPreview->GetModels()[selectedindex]->GetRight();
    std::set<ModelSet*> doneSets;
    std::set<ModelSet*> blockedSets;
    for (size_t i = 0; i<modelPreview->GetModels().size(); i++)
    {
        if(modelPreview->GetModels()[i]->GroupSelected())
        {
            AlignSetAware(modelPreview->GetModels()[i], right, &BaseObject::GetRight, &BaseObject::SetRight, doneSets, blockedSets);
        }
    }

    ReportBlockedSets(blockedSets, "Align Right");
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::PreviewModelAlignRight");

    ReselectTreeModels(selectedModelPaths);
}

void LayoutPanel::PreviewModelAlignHCenter()
{
    int selectedindex = GetSelectedModelIndex();
    if (selectedindex < 0) return;

    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    CreateUndoPoint("All", modelPreview->GetModels()[selectedindex]->name);
    float center = modelPreview->GetModels()[selectedindex]->GetHcenterPos();
    std::set<ModelSet*> doneSets;
    std::set<ModelSet*> blockedSets;
    for (size_t i = 0; i<modelPreview->GetModels().size(); i++)
    {
        if(modelPreview->GetModels()[i]->GroupSelected())
        {
            AlignSetAware(modelPreview->GetModels()[i], center, &BaseObject::GetHcenterPos, &BaseObject::SetHcenterPos, doneSets, blockedSets);
        }
    }

    ReportBlockedSets(blockedSets, "Align Horizontal Centers");
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::PreviewModelAlignHCenter");

    ReselectTreeModels(selectedModelPaths);
}

void LayoutPanel::PreviewModelAlignVCenter()
{
    int selectedindex = GetSelectedModelIndex();
    if (selectedindex < 0) return;

    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    CreateUndoPoint("All", modelPreview->GetModels()[selectedindex]->name);
    float center = modelPreview->GetModels()[selectedindex]->GetVcenterPos();
    std::set<ModelSet*> doneSets;
    std::set<ModelSet*> blockedSets;
    for (size_t i = 0; i < modelPreview->GetModels().size(); i++) {
        if (modelPreview->GetModels()[i]->GroupSelected())
        {
            AlignSetAware(modelPreview->GetModels()[i], center, &BaseObject::GetVcenterPos, &BaseObject::SetVcenterPos, doneSets, blockedSets);
        }
    }

    ReportBlockedSets(blockedSets, "Align Vertical Centers");
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::PreviewModelVCenter");

    ReselectTreeModels(selectedModelPaths);
}

void LayoutPanel::PreviewModelAlignDCenter()
{
    int selectedindex = GetSelectedModelIndex();
    if (selectedindex < 0) return;

    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    CreateUndoPoint("All", modelPreview->GetModels()[selectedindex]->name);
    float center = modelPreview->GetModels()[selectedindex]->GetDcenterPos();
    std::set<ModelSet*> doneSets;
    std::set<ModelSet*> blockedSets;
    for (size_t i = 0; i < modelPreview->GetModels().size(); i++) {
        if (modelPreview->GetModels()[i]->GroupSelected())
        {
            AlignSetAware(modelPreview->GetModels()[i], center, &BaseObject::GetDcenterPos, &BaseObject::SetDcenterPos, doneSets, blockedSets);
        }
    }

    ReportBlockedSets(blockedSets, "Align Depth Centers");
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::PreviewModelDCenter");

    ReselectTreeModels(selectedModelPaths);
}

bool SortModelX(const Model* first, const Model* second)
{
    float firstmodelX = first->GetBaseObjectScreenLocation().GetHcenterPos();
    float secondmodelX = second->GetBaseObjectScreenLocation().GetHcenterPos();

    return firstmodelX < secondmodelX;
}

bool SortModelY(const Model* first, const Model* second)
{
    float firstmodelY = first->GetBaseObjectScreenLocation().GetVcenterPos();
    float secondmodelY = second->GetBaseObjectScreenLocation().GetVcenterPos();

    return firstmodelY < secondmodelY;
}

bool SortModelZ(const Model* first, const Model* second)
{
    float firstmodelZ = first->GetBaseObjectScreenLocation().GetDcenterPos();
    float secondmodelZ = second->GetBaseObjectScreenLocation().GetDcenterPos();

    return firstmodelZ < secondmodelZ;
}
void LayoutPanel::PreviewModelHDistribute()
{
    int count = 0;
    float minx = 999999;
    float maxx = -999999;

    std::list<Model*> models;

    for (size_t i = 0; i<modelPreview->GetModels().size(); i++)
    {
        Model* m = modelPreview->GetModels()[i];
        if (m->GroupSelected() || m->Selected())
        {
            count++;
            float x = m->GetHcenterPos();

            if (x < minx) minx = x;
            if (x > maxx) maxx = x;
            models.push_back(m);
        }
    }

    if (count <= 2) return;

    models.sort(SortModelX);

    float space = (maxx - minx) / (count - 1);

    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    CreateUndoPoint("All", models.front()->name);

    std::set<ModelSet*> doneSets;
    std::set<ModelSet*> blockedSets;

    float x = -1;
    for (const auto& it : models)
    {
        if (it == models.front())
        {
            x = it->GetHcenterPos() + space;
        }
        else if (it == models.back())
        {
            // do nothing
        }
        else
        {
            if (AlignSetAware(it, x, &BaseObject::GetHcenterPos, &BaseObject::SetHcenterPos, doneSets, blockedSets)) {
                x += space;
            }
        }
    }

    ReportBlockedSets(blockedSets, "Horizontal Distribute");
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::PreviewModelHDistribute");

    ReselectTreeModels(selectedModelPaths);
}

void LayoutPanel::PreviewModelVDistribute()
{
    int count = 0;
    float miny = 999999;
    float maxy = -999999;

    std::list<Model*> models;

    for (size_t i = 0; i<modelPreview->GetModels().size(); i++)
    {
        Model* m = modelPreview->GetModels()[i];
        if (m->GroupSelected() || m->Selected())
        {
            count++;
            float y = m->GetVcenterPos();

            if (y < miny) miny = y;
            if (y > maxy) maxy = y;
            models.push_back(m);
        }
    }

    if (count <= 2) return;

    models.sort(SortModelY);

    float space = (maxy - miny) / (count - 1);

    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    CreateUndoPoint("All", models.front()->name);

    std::set<ModelSet*> doneSets;
    std::set<ModelSet*> blockedSets;

    float y = -1;
    for (const auto& it : models)
    {
        if (it == models.front())
        {
            y = it->GetVcenterPos() + space;
        }
        else if (it == models.back())
        {
            // do nothing
        }
        else
        {
            if (AlignSetAware(it, y, &BaseObject::GetVcenterPos, &BaseObject::SetVcenterPos, doneSets, blockedSets)) {
                y += space;
            }
        }
    }

    ReportBlockedSets(blockedSets, "Vertical Distribute");
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::PreviewModelVDistribute");

    ReselectTreeModels(selectedModelPaths);
}

void LayoutPanel::PreviewModelDDistribute()
{
    int count = 0;
    float minz = std::numeric_limits<float>::max();
    float maxz = std::numeric_limits<float>::lowest();

    std::list<Model*> models;

    for (size_t i = 0; i<modelPreview->GetModels().size(); i++)
    {
        Model* m = modelPreview->GetModels()[i];
        if (m->GroupSelected() || m->Selected())
        {
            count++;
            float z = m->GetDcenterPos();

            if (z < minz) minz = z;
            if (z > maxz) maxz = z;
            models.push_back(m);
        }
    }

    if (count <= 2) return;

    models.sort(SortModelZ);

    float space = (maxz - minz) / (count - 1);

    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    CreateUndoPoint("All", models.front()->name);

    std::set<ModelSet*> doneSets;
    std::set<ModelSet*> blockedSets;

    float z = -1;
    for (const auto& it : models)
    {
        if (it == models.front())
        {
            z = it->GetDcenterPos() + space;
        }
        else if (it == models.back())
        {
            // do nothing
        }
        else
        {
            if (AlignSetAware(it, z, &BaseObject::GetDcenterPos, &BaseObject::SetDcenterPos, doneSets, blockedSets)) {
                z += space;
            }
        }
    }

    ReportBlockedSets(blockedSets, "Depth Distribute");
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::PreviewModelDDistribute");

    ReselectTreeModels(selectedModelPaths);
}

void LayoutPanel::PreviewModelFlipV() {
    int selectedindex = GetSelectedModelIndex();
    if (selectedindex < 0) {
        return;
    }

    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    CreateUndoPoint("All", modelPreview->GetModels()[selectedindex]->name);

    for (auto model : modelPreview->GetModels()) {
        if (model->Selected()) {
            model->FlipVertical();
        }
    }

    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::PreviewModelVCenter");

    ReselectTreeModels(selectedModelPaths);
}

void LayoutPanel::PreviewModelFlipH() {
    int selectedindex = GetSelectedModelIndex();
    if (selectedindex < 0) {
        return;
    }

    std::vector<std::list<std::string>> selectedModelPaths = GetSelectedTreeModelPaths();

    CreateUndoPoint("All", modelPreview->GetModels()[selectedindex]->name);

    for (auto model : modelPreview->GetModels()) {
        if (model->Selected()) {
            model->FlipHorizontal();
        }
    }

    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::PreviewModelVCenter");

    ReselectTreeModels(selectedModelPaths);    
}

int LayoutPanel::GetSelectedModelIndex() const
{
    for (size_t i = 0; i<modelPreview->GetModels().size(); i++)
    {
        if(modelPreview->GetModels()[i]->Selected())
        {
            return i;
        }
    }
    return -1;
}

// Shortcut to get model pointer from tree item
Model* LayoutPanel::GetModelFromTreeItem(wxTreeListItem treeItem) {
    ModelTreeData *data = (ModelTreeData*)ActiveModelTree()->GetItemData(treeItem);
    Model* model = ((data != nullptr) ? data->GetModel() : nullptr);
    // A queued tree selection-changed event can be delivered after the model it
    // referenced was deleted or the tree was refreshed, leaving the item holding
    // a freed Model*. Validate before returning so callers that dereference the
    // result (e.g. HandleSelectionChanged's force-select and panel-display paths)
    // can't crash on a stale pointer.
    if (model != nullptr && !xlights->AllModels.IsModelValid(model)) {
        return nullptr;
    }
    return model;
}

// The text of a row is not always the name: an inactive model is shown as "<name>".
wxString LayoutPanel::GetModelNameFromTreeItem(wxTreeListItem treeItem) {
    const Model* model = GetModelFromTreeItem(treeItem);
    return model != nullptr ? wxString(model->GetFullName()) : ActiveModelTree()->GetItemText(treeItem);
}

// A plain preview click on a model while the Controllers page is active hands
// the model over to the Models/Groups page so it can be edited there.
void LayoutPanel::SwitchToModelsPageAndSelect(Model* model) {
    if (model == nullptr) {
        return;
    }
    const ObjectsPage targetKind = (model->GetDisplayAs() == DisplayAsType::ModelGroup) ? ObjectsPage::Groups : ObjectsPage::Models;
    const int targetPage = FindNotebookPage(targetKind);
    if (targetPage < 0) {
        return;
    }
    for (auto m : modelPreview->GetModels()) {
        m->NotOnController = false;
    }
    Notebook_Objects->ChangeSelection(targetPage);
    editing_models = true;
    UpdateSettingsPaneForPage();
    UnSelectAllModelsInTree();
    SelectModelInTree(model);
}

void LayoutPanel::ShowPageHolding(const Model* modelToSelect) {
    // a preview click can select a model/group while another notebook page is
    // active — jump to the page that actually holds it (Models or Groups) so
    // the selection is visible there. The Controllers page is exempt: it
    // has its own way of showing/moving a model (the controller/port tree
    // and its "models on this controller" yellow highlight), and jumping
    // away from it would both lose that context and wipe the highlight
    // (UpdateSettingsPaneForPage() clears it for every non-Controllers page).
    if (CurrentObjectsPage() != ObjectsPage::Controllers) {
        const ObjectsPage targetPageKind = (modelToSelect->GetDisplayAs() == DisplayAsType::ModelGroup) ? ObjectsPage::Groups : ObjectsPage::Models;
        const int targetPage = FindNotebookPage(targetPageKind);
        if (targetPage >= 0 && Notebook_Objects->GetSelection() != targetPage) {
            Notebook_Objects->ChangeSelection(targetPage);
            editing_models = true;
            UpdateSettingsPaneForPage();
        }
    }
}

// Select these models in the tree as well, which is much quicker than one by one.
// The first one becomes the primary selection if there is none yet.
void LayoutPanel::SelectModelsInTree(const std::vector<Model*>& models) {
    if (models.empty()) {
        return;
    }
    if (models.size() == 1 || !IsSelectedBaseObjectValid()) {
        SelectModelInTree(models.front());
        if (models.size() == 1) {
            return;
        }
    }
    ShowPageHolding(models.front());
    if (!_filterString.IsEmpty() && !std::all_of(models.begin(), models.end(), [this](Model* m) { return ModelMatchesFilter(m); })) {
        wxCommandEvent dummy;
        OnModelFilterCancelBtn(dummy);
    }
    const std::unordered_set<Model*> wanted(models.begin(), models.end());
    wxTreeListCtrl* tree = ActiveModelTree();
    wxTreeListItem last;
    _ignoreTreeSelection = true;
    for (wxTreeListItem item = tree->GetFirstItem(); item.IsOk(); item = tree->GetNextSibling(item)) {
        auto* data = dynamic_cast<ModelTreeData*>(tree->GetItemData(item));
        if (data != nullptr && wanted.count(data->HeldModel()) != 0) {
            tree->Select(item);
            last = item;
        }
    }
    _ignoreTreeSelection = false;
    PlatformHandleSelectionChanged();
    if (last.IsOk()) {
        tree->EnsureVisible(last);
    }
}

// Select a Model in the tree, currently only selects top level model if found
void LayoutPanel::SelectModelInTree(Model* modelToSelect, bool preserveFilter) {
    if (modelToSelect != nullptr) {
        ShowPageHolding(modelToSelect);
    }
    if (!preserveFilter && modelToSelect != nullptr) {
        wxCommandEvent dummy;
        if (modelToSelect->GetDisplayAs() == DisplayAsType::ModelGroup) {
            if (!GroupMatchesFilter(modelToSelect)) OnGroupFilterCancelBtn(dummy);
        } else if (!ModelMatchesFilter(modelToSelect)) {
            OnModelFilterCancelBtn(dummy);
        }
    }
    for ( wxTreeListItem item = ActiveModelTree()->GetFirstItem();
          item.IsOk();
          item = ActiveModelTree()->GetNextSibling(item) )
    {
        if (ActiveModelTree()->GetItemData(item) != nullptr)
        {
            ModelTreeData *mitem = dynamic_cast<ModelTreeData*>(ActiveModelTree()->GetItemData(item));
            if (mitem != nullptr && mitem->GetModel() == modelToSelect) {
                _ignoreTreeSelection = true;
                ActiveModelTree()->Select(item);
                _ignoreTreeSelection = false;

                PlatformHandleSelectionChanged();
                ActiveModelTree()->EnsureVisible(item);
                break;
            }
        }
    }
}

// Unselect a Model in the tree, currently only unselects top level model if found
void LayoutPanel::UnSelectModelInTree(Model* modelToUnSelect) {
    // clear any flags used for preview
    modelToUnSelect->Selected(false);
    modelToUnSelect->Highlighted(false);
    modelToUnSelect->GroupSelected(false);
    modelToUnSelect->SelectHandle();
    modelToUnSelect->GetBaseObjectScreenLocation().SetActiveHandle(std::nullopt);

    for ( wxTreeListItem item = ActiveModelTree()->GetFirstItem();
          item.IsOk();
          item = ActiveModelTree()->GetNextSibling(item) )
    {
        if (ActiveModelTree()->GetItemData(item) != nullptr)
        {
            ModelTreeData *mitem = dynamic_cast<ModelTreeData*>(ActiveModelTree()->GetItemData(item));
            if (mitem != nullptr && mitem->GetModel() == modelToUnSelect) {
                _ignoreTreeSelection = true;
                ActiveModelTree()->Unselect(item);
                _ignoreTreeSelection = false;
                PlatformHandleSelectionChanged();
                break;
            }
        }
    }
}

// Select a BaseObject in the model tree
void LayoutPanel::SelectBaseObjectInTree(BaseObject* baseObjectToSelect) {
    Model* modelToSelect = dynamic_cast<Model*>(baseObjectToSelect);
    SelectModelInTree(modelToSelect);
}

// Perform unselect of tree item by BaseObject
void LayoutPanel::UnSelectBaseObjectInTree(BaseObject* baseObjectToUnSelect) {
    Model* modelToUnSelect = dynamic_cast<Model*>(baseObjectToUnSelect);
    UnSelectModelInTree(modelToUnSelect);
}

void LayoutPanel::UnSelectAllModelsInTree() {
    _ignoreTreeSelection = true;
    ActiveModelTree()->UnselectAll();
    _ignoreTreeSelection = false;
    PlatformHandleSelectionChanged();
}

void LayoutPanel::FocusModelTree() {
    ActiveModelTree()->SetFocus();
}

std::string LayoutPanel::FindNextModelNameAfterDelete(const wxArrayString& deletedNames) const
{
    std::set<std::string> deleted;
    for (const auto& n : deletedNames) deleted.insert(n.ToStdString());

    // Use the first selected item's parent as the context so we find siblings correctly
    // even when the item is a child of a group rather than a root-level item.
    wxTreeListItem parent = ActiveModelTree()->GetRootItem();
    for (const auto& sel : selectedTreeModels) {
        if (sel.IsOk()) {
            wxTreeListItem p = ActiveModelTree()->GetItemParent(sel);
            if (p.IsOk()) parent = p;
            break;
        }
    }

    std::vector<std::string> ordered;
    for (wxTreeListItem it = ActiveModelTree()->GetFirstChild(parent); it.IsOk(); it = ActiveModelTree()->GetNextSibling(it)) {
        std::string name = ActiveModelTree()->GetItemText(it).ToStdString();
        if (!name.empty() && name.front() == '<') name = name.substr(1, name.size() - 2);
        ordered.push_back(name);
    }

    int lastDeletedIdx = -1;
    for (int i = 0; i < (int)ordered.size(); ++i)
        if (deleted.count(ordered[i])) lastDeletedIdx = i;
    if (lastDeletedIdx < 0) return "";

    for (int i = lastDeletedIdx + 1; i < (int)ordered.size(); ++i) {
        if (!deleted.count(ordered[i])) return ordered[i];
    }

    for (int i = lastDeletedIdx - 1; i >= 0; --i) {
        if (!deleted.count(ordered[i])) return ordered[i];
    }

    return "";
}

// Get unique models from selected tree model group included those deeply nested
std::vector<Model *> LayoutPanel::GetSelectedModelsFromGroup(wxTreeListItem groupItem, bool nested) {
    std::vector<Model *> groupModels;

    if (groupItem.IsOk()) {
        for (wxTreeListItem item = ActiveModelTree()->GetFirstChild(groupItem);
              item.IsOk();
              item = ActiveModelTree()->GetNextSibling(item) )
        {
            ModelTreeData *data = (ModelTreeData*)ActiveModelTree()->GetItemData(item);
            Model* model = ((data != nullptr) ? data->GetModel() : nullptr);
            if (model == nullptr) {
                continue;
            }

            if (model->GetDisplayAs() == DisplayAsType::ModelGroup && nested == true) {
                std::vector<Model *> nestedModels = GetSelectedModelsFromGroup(item, true);
                for (Model* nestedModel: nestedModels) {
                    if (std::find(groupModels.begin(), groupModels.end(), nestedModel) == groupModels.end()) {
                        groupModels.push_back(nestedModel);
                    }
                }
            } else {
                if (std::find(groupModels.begin(), groupModels.end(), model) == groupModels.end()) {
                    groupModels.push_back(model);
                }
            }
        }

    }

    return groupModels;
}

// The will return unique selected models for edit, useful when groups are also selected in model tree
std::vector<Model*> LayoutPanel::GetSelectedModelsForEdit(bool incSubModels) {
    std::vector<Model*> modelsForEdit;

    for (const auto& groupItem : selectedTreeGroups) {
        std::vector<Model*> groupModels = GetSelectedModelsFromGroup(groupItem);
        for (Model* model: groupModels) {
            if (std::find(modelsForEdit.begin(), modelsForEdit.end(), model) == modelsForEdit.end()) {
                if (model->GetDisplayAs() != DisplayAsType::SubModel || incSubModels) {
                    modelsForEdit.push_back(model);
                }
            }
        }
    }

    for (const auto& modelItem : selectedTreeModels) {
        Model* model = GetModelFromTreeItem(modelItem);
        if (std::find(modelsForEdit.begin(), modelsForEdit.end(), model) == modelsForEdit.end()) {
            modelsForEdit.push_back(model);
        }
    }

    return modelsForEdit;
}

void LayoutPanel::SetTreeModelSelected(Model* model, bool isPrimary) {
    if (isPrimary) {
        model->Selected(true);
        model->GroupSelected(false);
        selectionLatched = true;
        selectedBaseObject = model;
        highlightedBaseObject = model;
        selectedBaseObject->Highlighted(true);
        selectedBaseObject->SelectHandle();
        selectedBaseObject->GetBaseObjectScreenLocation().SetActiveHandleToCentre();
        if (CheckBoxOverlap->GetValue() == true) {
            CheckModelForOverlaps(model);
        }
    } else {
        model->Selected(false);
        model->GroupSelected(true);
        model->Highlighted(true);
        model->SelectHandle();
        model->GetBaseObjectScreenLocation().SetActiveHandle(std::nullopt);
    }
}

void LayoutPanel::SetTreeGroupModelsSelected(wxTreeListItem groupItem, Model* model, bool isPrimary) {
    if (isPrimary) {
        selectedBaseObject = model;
        selectionLatched = true;
    }

    std::vector<Model *> groupModels = GetSelectedModelsFromGroup(groupItem, true);

    for (const auto& m : groupModels) {
        m->GroupSelected(true);
        m->Highlighted(true);
        model->SelectHandle();
        model->GetBaseObjectScreenLocation().SetActiveHandle(std::nullopt);
    }
}

void LayoutPanel::SetTreeSubModelSelected(Model* model, bool isPrimary) {
    if (isPrimary) {
        selectedBaseObject = model;
        highlightedBaseObject = model;
        selectionLatched = true;
    }
    model->GroupSelected(true);
    model->Highlighted(true);
    model->SelectHandle();
    model->GetBaseObjectScreenLocation().SetActiveHandle(std::nullopt);
}

void LayoutPanel::CheckModelForOverlaps(Model* model) {
    // this is the channel range of the clicked on model
    int mStart = model->GetNumberFromChannelString(model->ModelStartChannel);
    int mEnd = model->GetLastChannel();

    // The tree holds freed models until a queued reload of it runs.
    std::unordered_set<const Model*> live;
    for (const auto& it : xlights->AllModels) {
        live.insert(it.second);
    }

    for ( wxTreeListItem item = ActiveModelTree()->GetFirstItem();
          item.IsOk();
          item = ActiveModelTree()->GetNextSibling(item) ) {
        if (ActiveModelTree()->GetItemData(item) != nullptr) {
            ModelTreeData *data = dynamic_cast<ModelTreeData*>(ActiveModelTree()->GetItemData(item));
            Model *mm = data != nullptr && live.count(data->HeldModel()) != 0 ? data->GetModel() : nullptr;
            if (mm != nullptr && mm != selectedBaseObject) {
                // this is the channel range of the model we are checking
                int startChan = mm->GetNumberFromChannelString(mm->ModelStartChannel);
                int endChan = mm->GetLastChannel();

                mm->Overlapping = ((mStart <= startChan && mEnd >= startChan) ||
                                   (mStart <= endChan && mEnd >= endChan) ||
                                   (mStart >= startChan && mEnd <= endChan));
            }
        }
    }
}

std::vector<std::list<std::string>> LayoutPanel::GetSelectedTreeModelPaths() {
    std::vector<std::list<std::string>> modelPaths;

    // Add selectedPrimaryTreeItem first if exists
    if (selectedPrimaryTreeItem != nullptr && selectedPrimaryTreeItem.IsOk()) {
        std::list<std::string> baseItemPath = GetTreeItemPath(selectedPrimaryTreeItem);
        modelPaths.push_back(baseItemPath);
    }

    for (const auto& item : selectedTreeGroups) {
        if (selectedPrimaryTreeItem != item) {
            std::list<std::string> modelPath = GetTreeItemPath(item);
            modelPaths.push_back(modelPath);
        }
    }

    for (const auto& item : selectedTreeModels) {
        if (selectedPrimaryTreeItem != item) {
            std::list<std::string> modelPath = GetTreeItemPath(item);
            modelPaths.push_back(modelPath);
        }
    }

    for (const auto& item : selectedTreeSubModels) {
        if (selectedPrimaryTreeItem != item) {
            std::list<std::string> modelPath = GetTreeItemPath(item);
            modelPaths.push_back(modelPath);
        }
    }

    return modelPaths;
}

std::list<std::string> LayoutPanel::GetTreeItemPath(wxTreeListItem item) {
    std::list<std::string> itemPath;
    wxTreeListItem root = ActiveModelTree()->GetRootItem();
    itemPath.push_back(ActiveModelTree()->GetItemText(item));
    wxTreeListItem parent = ActiveModelTree()->GetItemParent(item);
    while (parent.IsOk() && parent != root) {
        itemPath.push_front(ActiveModelTree()->GetItemText(parent));
        parent = ActiveModelTree()->GetItemParent(parent);
    }

    return itemPath;
}

wxTreeListItem LayoutPanel::GetTreeItemBranch(wxTreeListItem parent, std::string branchName) {
    AddSubModelRows(ActiveModelTree(), parent);
    wxTreeListItem branch = ActiveModelTree()->GetFirstChild(parent);
    bool branchFound = false;
    while(branch.IsOk() && !branchFound) {
        if (branchName == ActiveModelTree()->GetItemText(branch)) {
            branchFound = true;
        } else {
            branch = ActiveModelTree()->GetNextSibling(branch);
        }
    }

    return branch;
}

void LayoutPanel::ReselectTreeModels(std::vector<std::list<std::string>> modelPaths) {
    bool selected = false;
    _ignoreTreeSelection = true;
    for (auto path : modelPaths) {
        // model name is last string in path
        std::string modelName = path.back();
        path.pop_back();
        wxTreeListItem branch = ActiveModelTree()->GetRootItem();
        for (auto part : path) {
            branch = GetTreeItemBranch(branch, part);
        }

        if (branch != nullptr && branch.IsOk()) {
            AddSubModelRows(ActiveModelTree(), branch);
            for (wxTreeListItem child = ActiveModelTree()->GetFirstChild(branch); child.IsOk(); child = ActiveModelTree()->GetNextSibling(child)) {
                std::string childName = ActiveModelTree()->GetItemText(child);
                if (ActiveModelTree()->GetItemText(child) == modelName) {
                    ActiveModelTree()->Select(child);
                    selected = true;
                    if (!IsSelectedBaseObjectValid()) {
                        PlatformHandleSelectionChanged(); // makes this one the primary selection
                    }
                    break;
                }
            }
        } else {
            spdlog::critical("LayoutPanel::ReselectTreeModels branch could not be found in tree... this shouldn't happen.");
        }
    }
    _ignoreTreeSelection = false;
    if (selected) {
        PlatformHandleSelectionChanged();
    }
}

int LayoutPanel::ModelsSelectedCount() const
{
    int selectedModelCount = 0;
    for (size_t i = 0; i<modelPreview->GetModels().size(); i++)
    {
        if(modelPreview->GetModels()[i]->Selected() || modelPreview->GetModels()[i]->GroupSelected())
        {
            selectedModelCount++;
        }
    }

    return selectedModelCount;
}

int LayoutPanel::ViewObjectsSelectedCount() const
{
    int selectedObjectCount = 0;
    for (const auto& it : xlights->AllObjects) {
        ViewObject *view_object = it.second;
        if(view_object->Selected() || view_object->GroupSelected())
        {
            selectedObjectCount++;
        }
    }
    return selectedObjectCount;
}


void LayoutPanel::OnSplitterWindowSashPosChanged(wxSplitterEvent& event)
{
    if (ModelGroupWindow == nullptr) {
        //event during creation
        return;
    }
    if (_defaultSash) {
        // moved by a window that got smaller, not by the user
        return;
    }
    auto* config = GetXLightsConfig();
    config->Write("LayoutMainSplitterSashDIP", ToDIP(event.GetSashPosition()));
}

void LayoutPanel::OnNewModelTypeButtonClicked(wxCommandEvent& event) {
    if (xlights->RefuseIfLayoutLocked(this)) {
        return;
    }
    for (const auto& it : buttons) {
        if (event.GetId() == it->GetId()) {
            if (it->GetModelType() == "Add Object") {
                DisplayAddObjectPopup();
            } else if (it->GetModelType() == "DMX") {
                selectedButton = it;
                DisplayAddDmxPopup();
            } else {
                int state = it->GetState();
                it->SetState(state + 1);
                if (it->GetState()) {
                    selectedButton = it;
                    UnSelectAllModels();
                    UpdateStartHints(); // brings the canvas back, so it can take the focus
                    modelPreview->SetFocus();
                } else {
                    selectedButton = nullptr;
                    _lastXlightsModel = "";
                }
                int modelsPage = FindNotebookPage(ObjectsPage::Models);
                if (modelsPage >= 0) Notebook_Objects->ChangeSelection(modelsPage);
                editing_models = true;
            }
        } else if (it->GetState()) {
            it->SetState(0);
        }
    }
    UpdateStartHints();
}

void LayoutPanel::ExitModelDrawMode() {
    for (const auto& it : buttons) {
        if (it->GetState()) {
            it->SetState(0);
        }
    }
    selectedButton = nullptr;
    selectedDmxModelType = "";
    _lastXlightsModel = "";
    modelPreview->SetCursor(wxCURSOR_DEFAULT);
    modelPreview->Refresh();
    UpdateStartHints();
}

void LayoutPanel::BeginImportModelFromFile(const std::string& xmodelPath) {
    // Drive the existing "Import Custom" click-to-place flow with a known file
    // instead of prompting for one. Mirrors OnNewModelTypeButtonClicked selecting
    // the Import-Custom button: when the user next clicks the layout,
    // CreateNewModel("Import Custom") -> FinalizeModel -> GetXlightsModel runs, and
    // because _lastXlightsModel is non-empty GetXlightsModel skips its file prompt
    // and loads xmodelPath. Used by the desktop KLightMapper scan completion to add
    // the mapped model straight onto the layout, just like a vendor download.
    NewModelBitmapButton* importBtn = nullptr;
    for (const auto& it : buttons) {
        if (it->GetModelType() == "Import Custom") {
            importBtn = it;
            it->SetState(1);
        } else {
            it->SetState(0);
        }
    }
    if (importBtn == nullptr) {
        return; // Import-Custom tool missing (shouldn't happen)
    }
    selectedButton = importBtn;
    UnSelectAllModels();
    int modelsPage = FindNotebookPage(ObjectsPage::Models);
    if (modelsPage >= 0) Notebook_Objects->ChangeSelection(modelsPage);
    editing_models = true;
    // Preset the path LAST: selecting a button leaves _lastXlightsModel untouched
    // (only deselecting clears it), and GetXlightsModel keys off it at click time.
    _lastXlightsModel = xmodelPath;
    UpdateStartHints();
    modelPreview->SetFocus();
}

void LayoutPanel::AddObjectButton(wxMenu& mnu, const long id, const std::string &name, const char *icon[]) {
    wxMenuItem* menu_item = mnu.Append(id, name);
    if (icon != nullptr) {
        wxImage image(icon);
        wxImage halfImg = image.Scale(24, 24, wxIMAGE_QUALITY_HIGH);
        menu_item->SetBitmap(wxBitmapBundle::FromBitmaps(halfImg, image));
    }
}

void LayoutPanel::DisplayAddObjectPopup() {
    wxMenu mnuObjects;
    AddObjectButton(mnuObjects, ID_ADD_OBJECT_IMAGE, "Image", add_object_image_xpm);
    AddObjectButton(mnuObjects, ID_ADD_OBJECT_GRIDLINES, "Gridlines", add_object_gridlines_xpm);
    AddObjectButton(mnuObjects, ID_ADD_OBJECT_TERRIAN, "Terrain", add_object_terrian_xpm);
    AddObjectButton(mnuObjects, ID_ADD_OBJECT_MESH, "Mesh", add_object_mesh_xpm);
    if (RulerObject::GetRuler() == nullptr) {
        AddObjectButton(mnuObjects, ID_ADD_OBJECT_RULER, "Ruler", add_object_ruler_xpm);
    }
    mnuObjects.Connect(wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&LayoutPanel::OnAddObjectPopup, nullptr, this);
    PopupMenu(&mnuObjects);
}

void LayoutPanel::OnAddObjectPopup(wxCommandEvent& event)
{
    if (xlights->RefuseIfLayoutLocked(this)) {
        return;
    }
    
    int id = event.GetId();
    ViewObject* vobj = nullptr;
    bool object_created = false;
    if (id == ID_ADD_OBJECT_IMAGE)
    {
        spdlog::debug("OnAddObjectPopup - ID_ADD_OBJECT_IMAGE");
        CreateUndoPoint("All", "", "");
        vobj = xlights->AllObjects.CreateAndAddObject("Image");
        objects_panel->UpdateObjectList(true, currentLayoutGroup);
        object_created = true;
    }
    else if (id == ID_ADD_OBJECT_GRIDLINES)
    {
        spdlog::debug("OnAddObjectPopup - ID_ADD_OBJECT_GRIDLINES");
        CreateUndoPoint("All", "", "");
        vobj = xlights->AllObjects.CreateAndAddObject("Gridlines");
        objects_panel->UpdateObjectList(true, currentLayoutGroup);
        object_created = true;
    }
    else if (id == ID_ADD_OBJECT_TERRIAN)
    {
        spdlog::debug("OnAddObjectPopup - ID_ADD_OBJECT_TERRIAN");
        CreateUndoPoint("All", "", "");
        vobj = xlights->AllObjects.CreateAndAddObject("Terrain");
        objects_panel->UpdateObjectList(true, currentLayoutGroup);
        object_created = true;
    }
    else if (id == ID_ADD_OBJECT_RULER) {
        spdlog::debug("OnAddObjectPopup - ID_ADD_OBJECT_RULER");
        CreateUndoPoint("All", "", "");
        vobj = xlights->AllObjects.CreateAndAddObject("Ruler");
        vobj->GetObjectScreenLocation().SetVcenterPos(100);
        vobj->GetObjectScreenLocation().SetLeft(-50);
        vobj->GetObjectScreenLocation().SetMWidth(100);
        objects_panel->UpdateObjectList(true, currentLayoutGroup);
        object_created = true;
    }
    else if (id == ID_ADD_OBJECT_MESH)
    {
        spdlog::debug("OnAddObjectPopup - ID_ADD_OBJECT_MESH");
        CreateUndoPoint("All", "", "");
        vobj = xlights->AllObjects.CreateAndAddObject("Mesh");
        objects_panel->UpdateObjectList(true, currentLayoutGroup);
        object_created = true;
    }

    if( object_created ) {
        int objPage = FindNotebookPage(ObjectsPage::Objects);
        if (objPage >= 0) Notebook_Objects->ChangeSelection(objPage);
        editing_models = false;
        SelectViewObject(vobj, true);
        //SetupPropGrid(vobj);
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "LayoutPanel::OnAddObjectPopup");
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "LayoutPanel::OnAddObjectPopup");
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_PROPERTYGRID, "LayoutPanel::OnPreviewModelPopup::ID_ADD_OBJECT_MESH");
    }

    Refresh();
}

void LayoutPanel::DisplayAddDmxPopup() {
    wxMenu mnuObjects;
    AddObjectButton(mnuObjects, ID_ADD_DMX_GENERAL, "General", add_dmx_general_xpm);
    AddObjectButton(mnuObjects, ID_ADD_DMX_FLOODLIGHT, "Floodlight", add_dmx_floodlight_xpm);
    AddObjectButton(mnuObjects, ID_ADD_DMX_FLOODAREA, "Area Flood", add_dmx_floodlight_xpm);
    AddObjectButton(mnuObjects, ID_ADD_DMX_LIGHT_BAR, "LED Bar", add_dmx_light_bar_xpm);
    AddObjectButton(mnuObjects, ID_ADD_DMX_BLINDER, "Blinder", add_dmx_blinder_xpm);
    AddObjectButton(mnuObjects, ID_ADD_DMX_STROBE_BAR, "Strobe Bar", add_dmx_strobe_bar_xpm);
    AddObjectButton(mnuObjects, ID_ADD_DMX_MOVING_BAR, "Moving Bar", add_dmx_moving_bar_xpm);
    AddObjectButton(mnuObjects, ID_ADD_DMX_FOUNTAIN, "Fountain", add_dmx_fountain_xpm);
    AddObjectButton(mnuObjects, ID_ADD_DMX_COLD_SPARK, "Cold Spark", add_dmx_cold_spark_xpm);
    AddObjectButton(mnuObjects, ID_ADD_DMX_FLAME, "Flame", add_dmx_flame_xpm);
    AddObjectButton(mnuObjects, ID_ADD_DMX_CO2, "CO2 Jet", add_dmx_co2_xpm);
    AddObjectButton(mnuObjects, ID_ADD_DMX_SMOKE, "Smoke Machine", add_dmx_smoke_xpm);
    AddObjectButton(mnuObjects, ID_ADD_DMX_SNOW, "Snow Machine", add_dmx_snow_xpm);
    AddObjectButton(mnuObjects, ID_ADD_DMX_BUBBLE, "Bubble Machine", add_dmx_bubble_xpm);
    AddObjectButton(mnuObjects, ID_ADD_DMX_MOVING_HEAD_ADV, "Moving Head Adv", dmx_xpm);
    AddObjectButton(mnuObjects, ID_ADD_DMX_MOVING_HEAD, "Moving Head", add_dmx_moving_head_xpm);
    AddObjectButton(mnuObjects, ID_ADD_DMX_SERVO, "Servo", add_dmx_servo_xpm);
    if (is_3d) {
        AddObjectButton(mnuObjects, ID_ADD_DMX_SERVO_3D, "Servo 3D", add_dmx_servo3d_xpm);
    }
    AddObjectButton(mnuObjects, ID_ADD_DMX_SKULL, "Skull", add_dmx_skulltronix_xpm);
    mnuObjects.Connect(wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&LayoutPanel::OnAddDmxPopup, nullptr, this);
    selectedDmxModelType = "";
    PopupMenu(&mnuObjects);
}

void LayoutPanel::OnAddDmxPopup(wxCommandEvent& event)
{
    if (xlights->RefuseIfLayoutLocked(this)) {
        return;
    }
    
    int id = event.GetId();
    bool object_created = false;
    if (id == ID_ADD_DMX_FLOODLIGHT) {
        spdlog::debug("OnAddDmxPopup - ID_ADD_DMX_FLOODLIGHT");
        selectedDmxModelType = "DmxFloodlight";
        object_created = true;
    }
    else if (id == ID_ADD_DMX_GENERAL) {
        spdlog::debug("OnAddDmxPopup - ID_ADD_DMX_GENERAL");
        selectedDmxModelType = "DmxGeneral";
        object_created = true;
    }
    else if (id == ID_ADD_DMX_FOUNTAIN) {
        spdlog::debug("OnAddDmxPopup - ID_ADD_DMX_FOUNTAIN");
        selectedDmxModelType = "DmxFountain";
        object_created = true;
    }
    else if (id == ID_ADD_DMX_COLD_SPARK) {
        spdlog::debug("OnAddDmxPopup - ID_ADD_DMX_COLD_SPARK");
        selectedDmxModelType = "DmxColdSpark";
        object_created = true;
    }
    else if (id == ID_ADD_DMX_FLAME) {
        spdlog::debug("OnAddDmxPopup - ID_ADD_DMX_FLAME");
        selectedDmxModelType = "DmxFlame";
        object_created = true;
    }
    else if (id == ID_ADD_DMX_CO2) {
        spdlog::debug("OnAddDmxPopup - ID_ADD_DMX_CO2");
        selectedDmxModelType = "DmxCO2";
        object_created = true;
    }
    else if (id == ID_ADD_DMX_SMOKE) {
        spdlog::debug("OnAddDmxPopup - ID_ADD_DMX_SMOKE");
        selectedDmxModelType = "DmxSmoke";
        object_created = true;
    }
    else if (id == ID_ADD_DMX_SNOW) {
        spdlog::debug("OnAddDmxPopup - ID_ADD_DMX_SNOW");
        selectedDmxModelType = "DmxSnow";
        object_created = true;
    }
    else if (id == ID_ADD_DMX_BUBBLE) {
        spdlog::debug("OnAddDmxPopup - ID_ADD_DMX_BUBBLE");
        selectedDmxModelType = "DmxBubble";
        object_created = true;
    }
    else if (id == ID_ADD_DMX_LIGHT_BAR) {
        spdlog::debug("OnAddDmxPopup - ID_ADD_DMX_LIGHT_BAR");
        selectedDmxModelType = "DmxLightBar";
        object_created = true;
    }
    else if (id == ID_ADD_DMX_BLINDER) {
        spdlog::debug("OnAddDmxPopup - ID_ADD_DMX_BLINDER");
        selectedDmxModelType = "DmxBlinder";
        object_created = true;
    }
    else if (id == ID_ADD_DMX_STROBE_BAR) {
        spdlog::debug("OnAddDmxPopup - ID_ADD_DMX_STROBE_BAR");
        selectedDmxModelType = "DmxStrobeBar";
        object_created = true;
    }
    else if (id == ID_ADD_DMX_MOVING_BAR) {
        spdlog::debug("OnAddDmxPopup - ID_ADD_DMX_MOVING_BAR");
        selectedDmxModelType = "DmxMovingBar";
        object_created = true;
    }
    else if (id == ID_ADD_DMX_FLOODAREA) {
        spdlog::debug("OnAddDmxPopup - ID_ADD_DMX_FLOODAREA");
        selectedDmxModelType = "DmxFloodArea";
        object_created = true;
    }
    else if (id == ID_ADD_DMX_MOVING_HEAD) {
        spdlog::debug("OnAddDmxPopup - ID_ADD_DMX_MOVING_HEAD");
        selectedDmxModelType = "DmxMovingHead";
        object_created = true;
    }
    else if (id == ID_ADD_DMX_MOVING_HEAD_ADV) {
        spdlog::debug("OnAddDmxPopup - ID_ADD_DMX_MOVING_HEAD_ADV");
        selectedDmxModelType = "DmxMovingHeadAdv";
        object_created = true;
    }
    else if (id == ID_ADD_DMX_SERVO) {
        spdlog::debug("OnAddDmxPopup - ID_ADD_DMX_SERVO");
        selectedDmxModelType = "DmxServo";
        object_created = true;
    }
    else if (id == ID_ADD_DMX_SERVO_3D) {
        spdlog::debug("OnAddDmxPopup - ID_ADD_DMX_SERVO_3D");
        selectedDmxModelType = "DmxServo3d";
        object_created = true;
    }
    else if (id == ID_ADD_DMX_SKULL) {
        spdlog::debug("OnAddDmxPopup - ID_ADD_DMX_SKULL");
        selectedDmxModelType = "DmxSkull";
        object_created = true;
    }

    if (object_created) {
        UnSelectAllModels();
        UpdateStartHints();
        modelPreview->SetFocus();
        int modelsPage = FindNotebookPage(ObjectsPage::Models);
        if (modelsPage >= 0) Notebook_Objects->ChangeSelection(modelsPage);
        editing_models = true;
    }
}

Model *LayoutPanel::CreateNewModel(const std::string &type) const
{
    std::string t = type;
    if (t == "Import Custom" || t == "Download")
    {
        t = "Custom";
    }

    xlights->GetOutputModelManager()->DisableASAPWork(true);
    Model* m = xlights->AllModels.CreateDefaultModel(t, "1");
    xlights->GetOutputModelManager()->DisableASAPWork(false);

    return m;
}

std::list<BaseObject*> LayoutPanel::GetSelectedBaseObjects() const
{
    std::list<BaseObject*> res;

    if (selectedBaseObject != nullptr)
    {
        res.push_back(selectedBaseObject);
    }

    if (editing_models)
    {
        for (const auto& it : modelPreview->GetModels())
        {
            if (it != selectedBaseObject && (it->Selected() || it->GroupSelected()))
            {
                res.push_back(it);
            }
        }
    }

    return res;
}

void LayoutPanel::Nudge(int key)
{
    if (xlights->RefuseIfLayoutLocked(this)) {
        return;
    }
    std::list<BaseObject*> selectedBaseObjects = GetSelectedBaseObjects();
    if (selectedBaseObjects.size() > 0)
    {
        if (selectedBaseObjects.size() == 1)
        {
            CreateUndoPoint(editing_models ? "SingleModel" : "SingleObject", selectedBaseObjects.front()->name, "location");
        }
        else
        {
            CreateUndoPoint("All", "", "");
        }

        // this code speeds up the move the more times it is moved in the same direction in a short period of time
        static wxLongLong lastTime = 0;
        static float lastDelta = 0;
        if (key == WXK_UP || key == WXK_DOWN || key == WXK_LEFT || key == WXK_RIGHT) {
            static int repeats = 0;
            static int lastKey = 0;

            if (wxGetUTCTimeMillis() - lastTime > 500 || key != lastKey || xlights->IsDisableKeyAcceleration())
            {
                lastDelta = 1.0;
                repeats = 0;
            }
            else
            {
                repeats++;
                if (repeats > 5)
                {
                    lastDelta *= 2.0;
                    if (lastDelta > 30) lastDelta = 30;
                }
            }

            lastKey = key;
        }

        for (const auto& it : selectedBaseObjects)
        {
            float deltax = 0;
            float deltay = 0;

            if (key == WXK_UP) {
                deltay = 1.0;
            }
            else if (key == WXK_DOWN) {
                deltay = -1.0;
            }
            else if (key == WXK_LEFT) {
                deltax = -1.0;
            }
            else if (key == WXK_RIGHT) {
                deltax = 1.0;
            }

            if (deltax != 0 || deltay != 0)
            {
                deltax *= lastDelta;
                deltay *= lastDelta;

                if (is_3d)
                {
                    deltay *= -1;
                    int x = modelPreview->GetCameraRotationX();
                    int y = modelPreview->GetCameraRotationY();

                    // round to nearest 90 degrees
                    x += 45;
                    x /= 90;
                    x *= 90;
                    y += 45;
                    y /= 90;
                    y *= 90;

                    float xx = 0.0;
                    float yy = 0.0;
                    float zz = 0.0;

                    if (x == 0 || x == 360)
                    {
                        yy = -deltay;
                        if (y == 0 || y == 360)
                        {
                            xx = deltax;
                        }
                        else if (y == 90)
                        {
                            zz = deltax;
                        }
                        else if (y == 180)
                        {
                            xx = -deltax;
                        }
                        else if (y == 270)
                        {
                            zz = -deltax;
                        }
                    }
                    else if (x == 90)
                    {
                        if (y == 0 || y == 360)
                        {
                            xx = deltax;
                            zz = deltay;
                        }
                        else if (y == 90)
                        {
                            zz = deltax;
                            xx = -deltay;
                        }
                        else if (y == 180)
                        {
                            xx = -deltax;
                            zz = -deltay;
                        }
                        else if (y == 270)
                        {
                            zz = -deltax;
                            xx = deltay;
                        }
                    }
                    else if (x == 180)
                    {
                        yy = deltay;
                        if (y == 0 || y == 360)
                        {
                            xx = deltax;
                        }
                        else if (y == 90)
                        {
                            zz = deltax;
                        }
                        else if (y == 180)
                        {
                            xx = -deltax;
                        }
                        else if (y == 270)
                        {
                            zz = -deltax;
                        }
                    }
                    else if (x == 270)
                    {
                        if (y == 0 || y == 360)
                        {
                            xx = deltax;
                            zz = -deltay;
                        }
                        else if (y == 90)
                        {
                            zz = deltax;
                            xx = deltay;
                        }
                        else if (y == 180)
                        {
                            xx = -deltax;
                            zz = deltay;
                        }
                        else if (y == 270)
                        {
                            zz = -deltax;
                            xx = -deltay;
                        }
                    }

                    it->AddOffset(xx, yy, zz);
                }
                else
                {
                    it->AddOffset(deltax, deltay, 0.0);
                }
                //SetupPropGrid(it);
            }
        }

        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_SCREEN_LOCATION_CHANGE, "LayoutPanel::Nudge");

        // set last time after everything is done
        lastTime = wxGetUTCTimeMillis();
    }
}

void LayoutPanel::OnChar(wxKeyEvent& event) {

    if (HandleLayoutKeyBinding(event)) return;

    wxChar uc = event.GetKeyCode();
    switch (uc) {
        case WXK_UP:
        case WXK_DOWN:
        case WXK_LEFT:
        case WXK_RIGHT:
            Nudge(uc);
            break;
        default:
            break;
    }
}
void LayoutPanel::OnCharHook(wxKeyEvent& event) {

    if (HandleLayoutKeyBinding(event)) return;

  wxChar uc = event.GetKeyCode();

    switch(uc) {
#ifndef __WXOSX__
        case 'z':
        case 'Z':
            if (event.ControlDown()) {
                wxCommandEvent evt(wxEVT_MENU, wxID_UNDO);
                DoUndo(evt);
            }
            break;
        case 'x':
        case 'X':
            if (event.ControlDown()) {
                wxCommandEvent evt(wxEVT_MENU, wxID_CUT);
                DoCut(evt);
            }
            break;
        case 'c':
        case 'C':
            if (event.ControlDown()) {
                wxCommandEvent evt(wxEVT_MENU, wxID_COPY);
                DoCopy(evt);
            }
            break;
        case 'v':
        case 'V':
            if (event.ControlDown()) {
                wxCommandEvent evt(wxEVT_MENU, wxID_PASTE);
                DoPaste(evt);
            }
            break;
    case WXK_INSERT:
    case WXK_NUMPAD_INSERT:
        if (event.ControlDown()) // Copy
        {
            wxCommandEvent evt(wxEVT_MENU, wxID_COPY);
            DoCopy(evt);
            event.StopPropagation();
        }
        else if (event.ShiftDown()) // Paste
        {
            wxCommandEvent evt(wxEVT_MENU, wxID_PASTE);
            DoPaste(evt);
            event.StopPropagation();
        }
        break;
#endif
        case WXK_DELETE:
        case WXK_BACK:
#ifndef __WXOSX__
            if (event.ShiftDown()) // Cut
            {
                wxCommandEvent evt(wxEVT_MENU, wxID_CUT);
                DoCut(evt);
                event.StopPropagation();
            }
            else
#endif
                if (editing_models)
                {
                    if (selectedTreeGroups.size() > 0) {
                        DeleteSelectedGroups();
                    }
                    else {
                        DeleteSelectedModels();
                    }
                }
                else
                {
                    DeleteSelectedObject();
                }
            event.StopPropagation();
            break;
        case WXK_UP:
        case WXK_DOWN:
        case WXK_LEFT:
        case WXK_RIGHT:
            Nudge(uc);
            break;

        case WXK_ESCAPE:
            if (m_polyline_active) {
                FinalizeModel();
            } else if (_newModel == nullptr && (selectedButton != nullptr || selectedDmxModelType != "")) {
                ExitModelDrawMode();
            } else if (is_3d) {
                if (editing_models) {
                    UnSelectAllModelsInTree();
                } else {
                    UnSelectAllModels();
                }
            }
            break;

        case WXK_RETURN:
            if (m_polyline_active) {
                FinalizeModel();
            }
            event.Skip();
            break;
        default:
            event.Skip();
            break;
    }
}

void LayoutPanel::OnListCharHook(wxKeyEvent& event)
{
    wxChar uc = event.GetKeyCode();
    switch (uc) {
    case WXK_UP:
    case WXK_DOWN:
    case WXK_LEFT:
    case WXK_RIGHT:
        event.DoAllowNextEvent();
        break;
    default:
        OnCharHook(event);
        break;
    }
}

ModelGroup* LayoutPanel::GetSelectedModelGroup() const
{
    ModelGroup* res = nullptr;

    // This is here because I am seeing crashes which i believe originate here
    xlights->AddTraceMessage("LayoutPanel::GetSelectedModelGroup");
    //if (mSelectedGroup.IsOk()) {
    //    ModelTreeData* data = dynamic_cast<ModelTreeData*>(ActiveModelTree()->GetItemData(mSelectedGroup));
    //    Model* model = data != nullptr ? data->GetModel() : nullptr;
    //    if (model != nullptr) {
    //        if (model->GetDisplayAs() == DisplayAsType::ModelGroup) {
    //            res = dynamic_cast<ModelGroup*>(model);
    //        }
    //    }
    //}
    //else {
        if (ModelGroupWindow->IsShown()) {
            res = dynamic_cast<ModelGroup*>(xlights->AllModels[model_grp_panel->GetGroupName()]);
        }
    //}
    xlights->AddTraceMessage("LayoutPanel::GetSelectedModelGroup done");
    return res;
}

void LayoutPanel::RemoveSelectedModelsFromGroup() {
    if (selectedBaseObject != nullptr && !selectedBaseObject->GetBaseObjectScreenLocation().IsLocked() && !selectedBaseObject->IsFromBase()) {
        xlights->AddTraceMessage("LayoutPanel::Remove Selected Models From Group");

        wxArrayString modelsToRemove;
        wxString modelsToConfirm = "";
        wxString parentGroup = "";
        for (const auto& item : selectedTreeModels) {
            if (item.IsOk()) {
                parentGroup = GetModelNameFromTreeItem(ActiveModelTree()->GetItemParent(item));
                wxString modelName = GetModelNameFromTreeItem(item);
                modelsToRemove.Add(modelName);
                modelsToConfirm = modelsToConfirm + wxString::Format("%s- %s\n", "    ", modelName);
            }
        }
        for (const auto& item : selectedTreeSubModels) {
            if (item.IsOk()) {
                parentGroup = GetModelNameFromTreeItem(ActiveModelTree()->GetItemParent(item));
                wxString modelName = GetModelNameFromTreeItem(item);
                modelsToRemove.Add(modelName);
                modelsToConfirm = modelsToConfirm + wxString::Format("%s- %s\n", "    ", modelName);
            }
        }
        ModelGroup *grp = dynamic_cast<ModelGroup*>(xlights->GetModel(parentGroup));
        if (grp && wxMessageBox("Are you sure you want to remove the folowing model(s)?:\n\n" + modelsToConfirm, "Confirm Delete?", wxICON_QUESTION | wxYES_NO) == wxYES) {

            // we suspend deferred work because if the delete model pops a dialog then the ASAP work gets done prematurely
            xlights->GetOutputModelManager()->SuspendDeferredWork(true);
            xlights->UnselectEffect(); // we do this just in case the effect is on the model we are deleting

            CreateUndoPoint("All", wxJoin(modelsToRemove, ','));

            for (const auto& it: modelsToRemove) {
                grp->ModelRemoved(it);
            }
            selectedBaseObject = nullptr;

            xlights->GetOutputModelManager()->SuspendDeferredWork(false);
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS |
                                                          OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                          OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                                                          OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS, "LayoutPanel::RemoveSelectedModelsFromGroup");
        }
    }

}
void LayoutPanel::DeleteSelectedModels()
{
    if (xlights->RefuseIfLayoutLocked(this)) {
        return;
    }
    // I deliberately allow objects that come from base to be deleted.
    if (selectedBaseObject != nullptr) {
        xlights->AddTraceMessage("LayoutPanel::Delete Selected Model");

        wxArrayString modelsToDelete;
        wxString modelsToConfirm = "";
        for (const auto& item : selectedTreeModels) {
            if (item.IsOk()) {
                wxString modelName = ActiveModelTree()->GetItemText(item);
                modelName.Replace("<", "");
                modelName.Replace(">", "");
                modelsToDelete.Add(modelName);
                modelsToConfirm = modelsToConfirm + wxString::Format("%s- %s\n", "    ", modelName);
            }
        }

        if (wxMessageBox("Are you sure you want to delete the folowing model(s)?:\n\n" + modelsToConfirm, "Confirm Delete?", wxICON_QUESTION | wxYES_NO) == wxYES) {
            std::string nextModel = FindNextModelNameAfterDelete(modelsToDelete);

            // we suspend deferred work because if the delete model pops a dialog then the ASAP work gets done prematurely
            xlights->GetOutputModelManager()->SuspendDeferredWork(true);
            xlights->UnselectEffect(); // we do this just in case the effect is on the model we are deleting
            if (!xlights->AbortRender()) {
                // Render didn't drain in time — deleting models now would free
                // them out from under a running render worker and crash. Skip
                // the delete and restore the deferred-work flag suspended above.
                xlights->GetOutputModelManager()->SuspendDeferredWork(false);
                return;
            }

            CreateUndoPoint("All", wxJoin(modelsToDelete, ','));

            bool allDeleted = true;

            for (const auto& it : modelsToDelete) {
                auto model = xlights->AllModels[it];
                if (model != nullptr) {
                    xlights->GetDisplayElementsPanel()->RemoveModelFromLists(it);
                    allDeleted = xlights->AllModels.Delete(it) && allDeleted;
                    xlights->AddTraceMessage(wxString::Format("LayoutPanel::Delete Selected Model : %s", it));
                }
                else {
                    allDeleted = false;
                }
            }

            if (!allDeleted) {
                wxBell();
                wxMessageBox("One or more models cannot be deleted. They may have effects on them.", "Delete failed", 5L, this);
            }

            selectedBaseObject = nullptr;

            xlights->GetOutputModelManager()->SuspendDeferredWork(false);
            xlights->GetOutputModelManager()->ClearSelectedModel();
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS |
                                                          OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                          OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                                                          OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS |
                                                          OutputModelManager::WORK_CALCULATE_START_CHANNELS |
                                                          OutputModelManager::WORK_RELOAD_MODELLIST, "LayoutPanel::DeleteSelectedModels",
                                                          nullptr, nullptr, nextModel);
        }
    } else {
        wxBell();
    }
}

void LayoutPanel::DeleteSelectedObject()
{
    if (xlights->RefuseIfLayoutLocked(this)) {
        return;
    }
    objects_panel->DeleteSelectedObject();
}

void LayoutPanel::DeleteSelectedGroups()
{
    if (xlights->RefuseIfLayoutLocked(this)) {
        return;
    }
	wxArrayString groupsToDelete;
	wxString groupsToConfirm = "";
	for (const auto& item : selectedTreeGroups) {
		if (item.IsOk()) {
			wxString groupName = GetModelNameFromTreeItem(item);
			groupsToDelete.Add(groupName);
			groupsToConfirm = groupsToConfirm + wxString::Format("%s- %s\n", "    ", groupName);
		}
	}

	if (wxMessageBox("Are you sure you want to delete the following group(s)?:\n\n" + groupsToConfirm, "Confirm Remove?", wxICON_QUESTION | wxYES_NO) == wxYES) {
        std::string nextModel = FindNextModelNameAfterDelete(groupsToDelete);

		CreateUndoPoint("All", wxJoin(groupsToDelete, ','));

		xlights->UnselectEffect(); // we do this just in case the effect is on the model we are deleting
        // Stop rendering before deleting groups out from under a running render
        // worker (crash). Bail if render won't drain in time.
        if (!xlights->AbortRender()) return;

		for (const auto& it : groupsToDelete) {
			xlights->AllModels.Delete(it.ToStdString());
		}
		UnSelectAllModels();

        xlights->GetOutputModelManager()->ClearSelectedModel();
		xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS |
                                                OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                                                OutputModelManager::WORK_RELOAD_MODELLIST |
                                                OutputModelManager::WORK_RELOAD_PROPERTYGRID, "LayoutPanel::OnModelsPopup::ID_MNU_DELETE_MODEL_GROUP",
                                                nullptr, nullptr, nextModel);
	}
}

void LayoutPanel::EditSubModelAlias() {
    Model* subModel = GetModelFromTreeItem(selectedTreeSubModels[0]);
    if (subModel == nullptr)
        return;

    EditAliasesDialog dlg(this, subModel);

    if (dlg.ShowModal() == wxID_OK) {
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "ReplaceModel");
    }
}

namespace {
// Copy a target model's geometry (size, centre, rotation) onto a freshly-built
// replacement clone, taking a single consistent snapshot from the target's
// screen location.
//
// Applied directly through the screen location rather than via
// Model::SetHcenterPos / SetWidth / etc. The clone is cloned from the source's
// XML and may inherit the source's locked flag; the Model::Set* setters no-op
// when IsLocked(), so going straight to the screen location keeps the copy
// working for a locked source. (Base linkage is not a concern here: the caller
// clears FromBase on the clone, and base-linked targets are blocked up front.)
//
// Size-before-centre ordering and the scale-vs-M-dimension choice live in
// Model::CopyGeometryFrom, shared with the iPad's replaceModels.
void CopyGeometryFromTarget(Model* clone, const Model* target) {
    clone->CopyGeometryFrom(*target);
    clone->Setup();
    clone->IncrementChangeCount();
}
} // namespace

void LayoutPanel::ReplaceModel()
{
    if (selectedBaseObject == nullptr) return;
    Model* sourceModel = dynamic_cast<Model*>(selectedBaseObject);
    if (sourceModel == nullptr) return;

    // Build alphabetised candidate list - everything in the preview except the source itself.
    // Base-folder models are collected separately so the dialog can show them
    // disabled: replacing one would delete a model the base folder owns.
    std::vector<std::string> candidates;
    std::set<std::string> baseLinked;
    candidates.reserve(modelPreview->GetModels().size());
    for (auto* m : modelPreview->GetModels()) {
        if (m != nullptr && m != sourceModel) {
            candidates.push_back(m->GetName());
            if (m->IsFromBase()) {
                baseLinked.insert(m->GetName());
            }
        }
    }
    if (candidates.empty()) {
        wxMessageBox("There are no other models in the layout to replace.",
                     "Replace Model", wxOK | wxICON_INFORMATION, this);
        return;
    }
    std::sort(candidates.begin(), candidates.end());

    ReplaceModelDialog dlg(this, sourceModel->GetName(), candidates, baseLinked);
    OptimiseDialogPosition(&dlg);
    if (dlg.ShowModal() != wxID_OK) return;

    auto targetNames = dlg.GetSelectedNames();
    if (targetNames.empty()) return;

    const bool copyStartCh = dlg.CopyStartChannel();
    const bool mergeSubs   = dlg.MergeSubmodels();
    const bool copySizePos = dlg.CopySizePos();
    const ReplaceGroupMode groupMode = dlg.GroupHandling();

    xlights->UnselectEffect(); // in case an effect lives on one of the targets
    if (!xlights->AbortRender()) return;

    // Suppress Model::Rename's "Save old name as alias?" prompt for the duration
    // of this batch. Each target triggers several intermediate renames (clone
    // temp-name, target trash-name, clone final-name) and the user didn't ask
    // to rename anything - they asked to replace wholesale, so the alias
    // question doesn't apply. Restore the previous setting after the batch so
    // normal rename operations still obey the user's preference.
    //
    // Real RAII guard so the restore is resilient to any early return path
    // (current or future) - the destructor fires on scope exit regardless of
    // how we leave this function.
    struct AliasBehaviorRestore {
        xLightsFrame* frame;
        wxString saved;
        ~AliasBehaviorRestore() { frame->SetRenameModelAliasPromptBehavior(saved); }
    } aliasGuard{ xlights, xlights->GetRenameModelAliasPromptBehavior() };
    xlights->SetRenameModelAliasPromptBehavior("Always No");

    // One undo snapshot for the whole batch so a single Ctrl-Z rolls it all back.
    CreateUndoPoint("All", sourceModel->GetName(), "ReplaceModel");

    // Capture the source's XML ONCE. Each iteration builds a fresh clone from this
    // snapshot so the original source stays intact across the whole batch.
    CopyPasteBaseObject sourceXml;
    sourceXml.SetBaseObject(sourceModel);
    if (!sourceXml.IsOk()) {
        wxMessageBox("Failed to serialize the source model; aborting.",
                     "Replace Model", wxOK | wxICON_ERROR, this);
        return; // aliasGuard destructor restores the behaviour
    }

    int successCount = 0;
    std::vector<std::string> failures;
    std::vector<std::string> replacedNames; // targets successfully swapped, for group reconciliation

    for (const auto& targetName : targetNames) {
        // Re-resolve the target from the model manager each iteration - names
        // are stable but pointers may have changed due to earlier iterations.
        Model* target = xlights->AllModels[targetName];
        if (target == nullptr) {
            failures.push_back(targetName);
            continue;
        }

        auto owned = sourceXml.GetBaseObjectXml();
        pugi::xml_node nd = owned;
        if (!nd) {
            failures.push_back(targetName);
            continue;
        }

        Model* clone = xlights->AllModels.CreateModel(nd);
        if (clone == nullptr) {
            failures.push_back(targetName);
            continue;
        }

        // Park the clone under a temporary name that is GUARANTEED not to
        // collide with any currently-registered model. The double-underscore
        // prefix makes accidental user collisions extremely unlikely, but
        // AllModels.AddModel() silently replaces (deletes!) a pre-existing
        // model with the same name - so we still have to verify uniqueness
        // before handing the name over. Same goes for trashName below.
        auto uniqueTempName = [this](const std::string& base, int seedSuffix) {
            std::string name = base + std::to_string(seedSuffix);
            int suffix = seedSuffix;
            while (xlights->AllModels[name] != nullptr) {
                ++suffix;
                name = base + std::to_string(suffix);
            }
            return name;
        };
        const std::string tmpNewName = uniqueTempName("__xl_rmm_new_", successCount);
        clone->Rename(tmpNewName);
        xlights->AllModels.AddModel(clone);

        // The replacement is a brand-new local model standing in for the
        // target; it is not managed by the base show folder even if the source
        // was. Clearing FromBase keeps us from creating a fake base-linked
        // model and lets its geometry be set to the target's below without
        // overriding a real base lock. (Base-linked targets are themselves
        // blocked in the dialog.)
        clone->SetFromBase(false);

        // The clone was built from the source's XML, so it inherited the
        // source's aliases. Aliases are per-target identity (older names
        // effects/scripts may still reference), not something the source
        // template should overwrite - restore the target's own aliases.
        clone->SetAliases(target->GetAliases());

        // Per-target carryovers. These match the semantics of the three Yes/No
        // prompts in the existing single-replace flow (see ReplaceModel()).
        if (copyStartCh) {
            clone->SetStartChannel(target->ModelStartChannel);
	        clone->SetModelChain(target->GetModelChain());
            clone->SetControllerProtocol(target->GetControllerProtocol());
            clone->SetControllerPort(target->GetControllerPort());
            clone->SetControllerName(target->GetControllerName());
            clone->SetSmartRemote(target->GetSmartRemote());
            clone->SetSmartRemoteType(target->GetSmartRemoteType());
            clone->SetSRMaxCascade(target->GetSRMaxCascade());
            clone->SetSRCascadeOnPort(target->GetSRCascadeOnPort());
        }
        if (mergeSubs) {
            for (int i = 0; i < target->GetNumSubModels(); ++i) {
                const auto smName = target->GetSubModel(i)->Name();
                if (clone->GetSubModel(smName) != nullptr) {
                    continue; // clone already has a submodel with this name - skip
                }
                const SubModel* srcSub = dynamic_cast<const SubModel*>(target->GetSubModel(i));
                if (srcSub == nullptr) continue;
                SubModel* sm = new SubModel(clone, srcSub);
                clone->AddSubmodel(sm);
            }
        }
        if (copySizePos) {
            CopyGeometryFromTarget(clone, target);
        }

        // Rename dance: swap the target out and the clone in under the target's
        // original name, then delete the parked target. Mirrors the approach
        // used by the existing single-replace path.
        const std::string trashName = uniqueTempName("__xl_rmm_old_", successCount);
        xlights->AllModels.RenameInListOnly(targetName, trashName);
        target->Rename(trashName);
        xlights->AllModels.RenameInListOnly(tmpNewName, targetName);
        clone->Rename(targetName);
        // If Delete fails, we'd otherwise leave the layout half-updated: the
        // clone is now under targetName but the original is still sitting in
        // the model list as trashName. Roll back the rename so the original
        // is restored and the clone gets removed, then record the failure.
        if (!xlights->AllModels.Delete(trashName)) {
            spdlog::warn("ReplaceModel: failed to delete trashed target '{}', rolling back swap", trashName);
            // Best-effort rollback. Worst case (also fails): record failure
            // and continue — manual cleanup may be needed, but the partial-
            // state we leave is no worse than before this rollback path.
            xlights->AllModels.RenameInListOnly(targetName, tmpNewName);
            clone->Rename(tmpNewName);
            xlights->AllModels.RenameInListOnly(trashName, targetName);
            target->Rename(targetName);
            xlights->AllModels.Delete(tmpNewName); // remove the clone we couldn't swap in
            failures.push_back(targetName);
            continue;
        }

        replacedNames.push_back(targetName);
        ++successCount;
    }

    // Reconcile group memberships per the dialog's Model Groups choice. The
    // replacement clone kept the target's name, so it already inherited the
    // target's own groups - NoChange needs nothing. The shared core helper
    // handles the ReplaceWithSource / MergeSourceIntoTarget modes (direct
    // membership incl. submodel entries, base-folder groups skipped), and the
    // iPad ReplaceModelSheet calls the same helper. sourceModel is still valid
    // here - it isn't deleted until after this call.
    const std::string sourceName = sourceModel->GetName();
    xlights->AllModels.ReconcileReplacedModelGroups(sourceName, replacedNames, groupMode);

    // The source has now served as the template for every successfully
    // replaced target, so leaving it behind would just be a duplicate of a
    // model that already lives on under the target's name(s) - delete it.
    // Guarded on the menu item only being enabled for non-base-linked models
    // (see AddModelPopUpMenu), so this is always safe to delete outright.
    bool sourceDeleted = false;
    if (successCount > 0) {
        // Delete() can decline (e.g. the user says no to a "model has effects"
        // prompt) - only scrub the source from the list controls if it was
        // actually removed, so a declined delete doesn't leave a null-data
        // row behind for a model that's still alive.
        sourceDeleted = xlights->AllModels.Delete(sourceName);
        if (sourceDeleted) {
            xlights->GetDisplayElementsPanel()->RemoveModelFromLists(sourceName);
            selectedBaseObject = nullptr;
            xlights->GetOutputModelManager()->ClearSelectedModel();
        }
    }

    // Pass the source model name + replaced count as context so logs and any
    // downstream observers can scope the change instead of seeing a bare
    // "ReplaceModel" token.
    const std::string workCtx = wxString::Format(
        "ReplaceModel: source='%s' replaced=%d",
        sourceName, successCount).ToStdString();
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS |
                                                  OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                  OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS |
                                                  OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                                                  OutputModelManager::WORK_RELOAD_MODELLIST,
                                                  workCtx);

    // Always show a confirmation so the user knows the operation finished,
    // even when it was a silent full success. The icon makes the outcome
    // obvious at a glance (info / warning / error).
    if (successCount == static_cast<int>(targetNames.size()) && failures.empty()) {
        wxMessageBox(
            wxString::Format("Successfully replaced %d model%s.%s",
                             successCount, successCount == 1 ? "" : "s",
                             sourceDeleted ? wxString::Format(" Source model '%s' was deleted.", sourceName) : ""),
            "Replace Model", wxOK | wxICON_INFORMATION, this);
    } else if (successCount == 0) {
        wxString msg = "No models were replaced.";
        if (!failures.empty()) {
            msg += "\n\nFailed: ";
            for (size_t i = 0; i < failures.size(); ++i) {
                if (i > 0) msg += ", ";
                msg += failures[i];
            }
        }
        wxMessageBox(msg, "Replace Model", wxOK | wxICON_ERROR, this);
    } else {
        wxString msg = wxString::Format("Replaced %d of %zu model(s).",
                                        successCount, targetNames.size());
        if (sourceDeleted) {
            msg += wxString::Format(" Source model '%s' was deleted.", sourceName);
        }
        if (!failures.empty()) {
            msg += "\n\nFailed: ";
            for (size_t i = 0; i < failures.size(); ++i) {
                if (i > 0) msg += ", ";
                msg += failures[i];
            }
        }
        wxMessageBox(msg, "Replace Model", wxOK | wxICON_WARNING, this);
    }

    // aliasGuard goes out of scope here and restores the user's preference
}

void LayoutPanel::UnlinkSelectedModels()
{
    std::vector<Model*> modelsToLock = GetSelectedModelsForEdit();

    for (const auto& model : modelsToLock) {
        model->SetFromBase(false);
    }

    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "LayoutPanel::LockSelectedModels");
}

void LayoutPanel::PromoteSelectedModelsToBase()
{
    // A selected group is promoted as the group (which brings its members),
    // not expanded into its members the way GetSelectedModelsForEdit does.
    std::vector<std::string> names;
    for (const auto& item : selectedTreeGroups) {
        if (Model* m = GetModelFromTreeItem(item); m != nullptr) names.push_back(m->GetName());
    }
    for (const auto& item : selectedTreeModels) {
        if (Model* m = GetModelFromTreeItem(item); m != nullptr) names.push_back(m->GetName());
    }
    if (names.empty()) {
        for (Model* m : GetSelectedModelsForEdit()) {
            names.push_back(m->GetName());
        }
    }
    xlights->PromoteToBaseShowFolder({}, names, {});
}

void LayoutPanel::LockSelectedModels(bool lock)
{
    if (xlights->RefuseIfLayoutLocked(this)) {
        return;
    }
    std::vector<Model*> modelsToLock = GetSelectedModelsForEdit();

    for (const auto& model : modelsToLock) {
        model->Lock(lock);
    }

    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "LayoutPanel::LockSelectedModels");
}

void LayoutPanel::DoCopy(wxCommandEvent& event) {
    if (!modelPreview->HasFocus() && !ActiveModelTree()->HasFocus() && !ActiveModelTree()->GetView()->HasFocus() && !objects_panel->ObjectListHasFocus()) {
        event.Skip();
    } else if (selectedBaseObject != nullptr) {
        CopyPasteBaseObject copyData;

        copyData.SetBaseObject(selectedBaseObject);

        if (copyData.IsOk() && wxTheClipboard->Open()) {
            if (!wxTheClipboard->SetData(new wxTextDataObject(copyData.Serialise()))) {
                DisplayError("Unable to copy data to clipboard.", this);
            }
            wxTheClipboard->Close();
        }
    }
}

void LayoutPanel::DoCut(wxCommandEvent& event) {
    if (!modelPreview->HasFocus() && !ActiveModelTree()->HasFocus() && !ActiveModelTree()->GetView()->HasFocus() && !objects_panel->ObjectListHasFocus()) {
        event.Skip();
    } else if (xlights->RefuseIfLayoutLocked(this)) {
        return;
    } else if (selectedBaseObject != nullptr) {
        DoCopy(event);
		if (editing_models)
			DeleteSelectedModels();
		else
			DeleteSelectedObject();
    }
}

void LayoutPanel::DoPaste(wxCommandEvent& event) {
    if (!modelPreview->HasFocus() && !ActiveModelTree()->HasFocus() && !ActiveModelTree()->GetView()->HasFocus() && !objects_panel->ObjectListHasFocus()) {
        event.Skip();
    } else if (xlights->RefuseIfLayoutLocked(this)) {
        return;
    } else {
        if (wxTheClipboard->Open()) {
            if (!xlights->AbortRender()) {
                wxTheClipboard->Close();
                return;
            }
            CreateUndoPoint("All", selectedBaseObject == nullptr ? "" : selectedBaseObject->name);

            wxTextDataObject data;
            wxTheClipboard->GetData(data);

            CopyPasteBaseObject copyData(data.GetText().ToStdString());

            wxTheClipboard->Close();

            if (copyData.IsOk())
            {
                auto ownedNd = copyData.GetBaseObjectXml();
                pugi::xml_node nd = ownedNd;
                std::string source_model_name = xlEMPTY_STRING;

                if (nd)
                {
                    auto nda = DisplayAsTypeFromString(nd.attribute("DisplayAs").as_string());
                    auto nx = (int)nd.attribute("WorldPosX").as_double();
                    auto ny = (int)nd.attribute("WorldPosY").as_double();
                    auto nz = (int)nd.attribute("WorldPosZ").as_double();
                    source_model_name = nd.attribute("name").as_string();

                    constexpr float PASTE_PADDING = 20.0f; // extra gap between copies
                    constexpr float PASTE_MIN_OFFSET = 80.0f; // guard against zero-width edge case
                    constexpr int   PASTE_LOOP_MAX  = 500; // safety cap

                    if (!copyData.IsViewObject())
                    {
                        bool moved = true;
                        int loopGuard = 0;
                        bool hitCap = false;
                        while (moved)
                        {
                            if (loopGuard >= PASTE_LOOP_MAX) { hitCap = true; break; }
                            ++loopGuard;
                            moved = false;
                            for (const auto& it : xlights->AllModels)
                            {
                                if (nda != it.second->GetDisplayAs()) continue;

                                auto pos = it.second->GetBaseObjectScreenLocation().GetWorldPosition();
                                float itWidth = it.second->GetRestorableMWidth();
                                if (itWidth <= 0) itWidth = PASTE_MIN_OFFSET;
                                float itHalf = itWidth * 0.5f;

                                if ((int)pos.y == ny &&
                                    (int)pos.z == nz &&
                                    std::abs(static_cast<float>(nx) - pos.x) < itHalf)
                                {
                                    nx = static_cast<int>(pos.x + itWidth + PASTE_PADDING);
                                    SetXmlNodeAttribute(nd, "WorldPosX",
                                                        fmt::format("{:6.4f}", (float)nx));
                                    moved = true;
                                    break;
                                }
                            }
                        }
                    }

                    std::string name = "";

                    if (!copyData.IsViewObject())
					{
						if (!editing_models)//dont paste model in View Object mode
							return;

						UnSelectAllModels();
						UnSelectAllModelsInTree();

						Model *newModel = xlights->AllModels.CreateModel(nd);

                        // Remove any existing controller port config
                        newModel->SetModelChain("");
                        nd.remove_attribute("Controller");
                        pugi::xml_node cc = nd.child("ControllerConnection");
                        if (cc) {
                            nd.remove_child(cc);
                        }

						name = xlights->AllModels.GenerateModelName(newModel->name);
                        newModel->SetControllerName(NO_CONTROLLER);
                        // If original model was already on NO_CONTROLLER, SetControllerName returns
                        // early without clearing the start channel. Force it empty so ReworkStartChannel
                        // assigns the next available channel rather than leaving it at the copied value.
                        newModel->SetStartChannel("");
						newModel->name = name;
						newModel->Lock(false);
						newModel->AddOffset(0.02, 0.02, 0.0);
						xlights->AllModels.AddModel(newModel);
						lastModelName = name;
					}
					else
					{
						if (editing_models)//dont paste view objects in model editing mode
							return;

						UnSelectAllModels();
						UnSelectAllModelsInTree();

						ViewObject *newViewObject = xlights->AllObjects.CreateObject(nd);
						name = xlights->AllObjects.GenerateObjectName(newViewObject->name);
						newViewObject->name = name;
						newViewObject->Lock(false);
						newViewObject->AddOffset(50.0, 0.0, 0.0);
						xlights->AllObjects.AddViewObject(newViewObject);
						lastModelName = name;
					}

                    Model* sourceModel = xlights->GetModel(source_model_name);
                    if (sourceModel != nullptr) {
                        auto inModelGroups = sourceModel->GetModelManager().GetGroupsContainingModel(sourceModel);
                        if (!inModelGroups.empty()) {
                            if (wxMessageBox("Should I add model to the same group(s) as the original?", "Add to groups?", wxICON_QUESTION | wxYES_NO) == wxYES) {
                                for (const auto& grp : inModelGroups) {
                                    Model* addToGroup = xlights->GetModel(grp);
                                    ModelGroup *g = dynamic_cast<ModelGroup *>(addToGroup);
                                    if (g && !g->IsFromBase()) {
                                        auto groupModels = g->ModelNames();
                                        int groupItems = groupModels.size(); // we'll keep adding items, keep inital count
                                        for (int i = 0; i < groupItems; i++) {
                                            if (StartsWith(groupModels[i], source_model_name)) {
                                                auto addnew = groupModels[i];
                                                Replace(addnew, source_model_name, name);
                                                g->AddModel(addnew);
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    //SelectBaseObject(name);
                    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                                  OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                                                                  OutputModelManager::WORK_RELOAD_ALLMODELS |
                                                                  OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS |
                                                                  OutputModelManager::WORK_RELOAD_MODELLIST, "LayoutPanel::DoPaste", nullptr, nullptr, name);
                    modelPreview->SetCursor(wxCURSOR_DEFAULT);
                }
            } else {
                spdlog::warn("LayoutPanel: Error trying to parse XML for paste. Paste request ignored. {}.", data.GetText().ToStdString());
            }
        }
    }
}

void LayoutPanel::DoUndo(wxCommandEvent& event) {
    if (xlights->RefuseIfLayoutLocked(this)) {
        return;
    }
    
    spdlog::debug("LayoutPanel::DoUndo");
    int sz = undoBuffer.size() - 1;
    if (sz >= 0) {
        UnSelectAllModels();
        if (!xlights->AbortRender()) return;

        if (undoBuffer[sz].type == "Background") {
            spdlog::debug("LayoutPanel::DoUndo Background");
            wxPropertyGridEvent pgEvent;
            pgEvent.SetPropertyGrid(propertyEditor);
            wxStringProperty wsp("Background", undoBuffer[sz].key, undoBuffer[sz].data);
            pgEvent.SetProperty(&wsp);
            wxVariant value(undoBuffer[sz].data);
            pgEvent.SetPropertyValue(value);
            OnPropertyGridChange(pgEvent);
            UnSelectAllModels();
        } else if (undoBuffer[sz].type == "ModelProperty") {
            spdlog::debug("LayoutPanel::DoUndo ModelProperty");
            SelectModel(undoBuffer[sz].model);
            wxPropertyGridEvent event2;
            event2.SetPropertyGrid(propertyEditor);
            wxStringProperty wsp("Model", undoBuffer[sz].key, undoBuffer[sz].data);
            event2.SetProperty(&wsp);
            wxVariant value(undoBuffer[sz].data);
            event2.SetPropertyValue(value);
            OnPropertyGridChange(event2);
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                          OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                                                          OutputModelManager::WORK_RELOAD_PROPERTYGRID, "LayoutPanel::DoUndo");
        } else if (undoBuffer[sz].type == "ObjectProperty") {
            spdlog::debug("LayoutPanel::DoUndo ObjectProperty");
            ViewObject* vobj = xlights->AllObjects[undoBuffer[sz].model];
            SelectViewObject(vobj);
            wxPropertyGridEvent event2;
            event2.SetPropertyGrid(propertyEditor);
            wxStringProperty wsp("Object", undoBuffer[sz].key, undoBuffer[sz].data);
            event2.SetProperty(&wsp);
            wxVariant value(undoBuffer[sz].data);
            event2.SetPropertyValue(value);
            OnPropertyGridChange(event2);
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                          OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                                                          OutputModelManager::WORK_RELOAD_PROPERTYGRID, "LayoutPanel::DoUndo");
        } else if (undoBuffer[sz].type == "SingleModel") {
            spdlog::debug("LayoutPanel::DoUndo SingleModel");
            Model *m = xlights->AllModels[undoBuffer[sz].model];
            if (m != nullptr) {
                pugi::xml_document mdoc;
                mdoc.load_string(undoBuffer[sz].data.c_str());
                pugi::xml_node root = mdoc.document_element();
                pugi::xml_node modelNode = root ? root.first_child() : pugi::xml_node();
                if (modelNode) {
                    Model* newModel = xlights->AllModels.CreateModel(modelNode,
                        modelPreview->GetVirtualCanvasWidth(),
                        modelPreview->GetVirtualCanvasHeight());
                    if (newModel != nullptr) {
                        xlights->AllModels.ReplaceModel(undoBuffer[sz].model, newModel);
                    }
                }
                SelectModel(undoBuffer[sz].model);
                xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                              OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                                                              OutputModelManager::WORK_RELOAD_ALLMODELS, "LayoutPanel::DoUndo");
            }
        } else if (undoBuffer[sz].type == "SingleObject") {
            spdlog::debug("LayoutPanel::DoUndo SingleObject");
            ViewObject *m = xlights->AllObjects[undoBuffer[sz].model];
            if (m != nullptr) {
                pugi::xml_document mdoc;
                mdoc.load_string(undoBuffer[sz].data.c_str());
                pugi::xml_node root = mdoc.document_element();
                pugi::xml_node objectNode = root ? root.first_child() : pugi::xml_node();
                if (objectNode) {
                    xlights->AllObjects.Delete(undoBuffer[sz].model);
                    ViewObject* newObj = xlights->AllObjects.CreateObject(objectNode);
                    if (newObj != nullptr) {
                        xlights->AllObjects.AddViewObject(newObj);
                    }
                }
                SelectModel(undoBuffer[sz].model);
                xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                              OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                                                              OutputModelManager::WORK_RELOAD_ALLMODELS, "LayoutPanel::DoUndo");
            }
        } else if (undoBuffer[sz].type == "All") {
            spdlog::debug("LayoutPanel::DoUndo All");
            std::string reselect = undoBuffer[sz].model;
            if (CurrentObjectsPage() == ObjectsPage::Groups && TreeListViewGroups != nullptr) {
                wxTreeListItems items;
                TreeListViewGroups->GetSelections(items);
                for (const auto& item : items) {
                    Model* m = GetModelFromTreeItem(item);
                    if (m != nullptr && m->GetDisplayAs() == DisplayAsType::ModelGroup) {
                        reselect = m->GetName();
                        break;
                    }
                }
            }
            UnSelectAllModels();

            // Restore models and groups from serialized XML
            pugi::xml_document mdoc;
            mdoc.load_string(undoBuffer[sz].models.c_str());
            pugi::xml_node mroot = mdoc.document_element();
            if (mroot) {
                pugi::xml_node modelsNode = mroot.child("models");
                pugi::xml_node groupsNode = mroot.child("modelGroups");
                if (modelsNode) {
                    xlights->AllModels.LoadModels(modelsNode,
                        modelPreview->GetVirtualCanvasWidth(),
                        modelPreview->GetVirtualCanvasHeight());
                }
                if (groupsNode) {
                    xlights->AllModels.LoadGroups(groupsNode,
                        modelPreview->GetVirtualCanvasWidth(),
                        modelPreview->GetVirtualCanvasHeight());
                }
                // Must follow LoadModels, which clears the set manager. Every
                // snapshot carries a <modelSets> node (empty when there are no
                // sets), so restoring an empty one is what makes undoing back
                // past a Set's creation actually remove it.
                pugi::xml_node setsNode = mroot.child(XmlNodeKeys::ModelSetsNodeName);
                if (setsNode) {
                    xlights->AllModels.GetSetManager().Load(setsNode);
                }
            }

            // Restore view objects from serialized XML
            pugi::xml_document odoc;
            odoc.load_string(undoBuffer[sz].objects.c_str());
            pugi::xml_node oroot = odoc.document_element();
            if (oroot) {
                pugi::xml_node objectsNode = oroot.child("view_objects");
                if (objectsNode) {
                    xlights->AllObjects.LoadViewObjects(objectsNode);
                }
            }

            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                          OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                                                          OutputModelManager::WORK_RELOAD_ALLMODELS, "LayoutPanel::DoUndo", nullptr, nullptr, reselect);
        } else if (undoBuffer[sz].type == "ModelName") {
            spdlog::debug("LayoutPanel::DoUndo ModelName");
            std::string origName = undoBuffer[sz].model;
            std::string newName = undoBuffer[sz].key;
            if (xlights->AllModels[origName] != nullptr) {
                spdlog::warn("LayoutPanel::DoUndo ModelName: '{}' already exists, not renaming '{}' back.", origName, newName);
            } else {
                if (lastModelName == newName) {
                    lastModelName = origName;
                }
                xlights->RenameModel(newName, origName);
            }

            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS |
                                                          OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                          OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "LayoutPanel::DoUndo", nullptr, nullptr, origName);
        } else if (undoBuffer[sz].type == "ObjectName") {
            spdlog::debug("LayoutPanel::DoUndo ObjectName");
            std::string origName = undoBuffer[sz].model;
            std::string newName = undoBuffer[sz].key;
            if (xlights->AllObjects[origName] != nullptr) {
                spdlog::warn("LayoutPanel::DoUndo ObjectName: '{}' already exists, not renaming '{}' back.", origName, newName);
            } else {
                xlights->RenameObject(newName, origName);
            }
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                          OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                                                          OutputModelManager::WORK_RELOAD_ALLMODELS, "LayoutPanel::DoUndo", nullptr, nullptr, origName);
        }
        else if (undoBuffer[sz].type == "LayoutFiles") {
            spdlog::debug("LayoutPanel::DoUndo LayoutFiles '{}'", undoBuffer[sz].model);
            Collab::LayoutFiles now;
            xlights->SerializeLayoutFiles(&now.rgbEffects, &now.networks);
            // data/key hold the layout before the step, models/objects after it.
            Collab::LayoutFiles before{ undoBuffer[sz].data, undoBuffer[sz].key };
            Collab::LayoutFiles after{ undoBuffer[sz].models, undoBuffer[sz].sharedNetworks ? undoBuffer[sz].key : undoBuffer[sz].objects };
            Collab::LayoutFiles target;
            std::string why;
            if (!LayoutUndoTarget(before, after, now, target, why)) {
                wxMessageBox(wxString::FromUTF8("This step can't be undone: " + why), "Undo", wxOK | wxICON_INFORMATION, this);
                undoBuffer.resize(sz);
                return;
            }
            if (const auto lost = LayoutUndoModelsWithEffects(now, target, xlights->GetSequenceElements()); !lost.empty()) {
                std::string names;
                for (const auto& n : lost) names += (names.empty() ? "" : ", ") + n;
                // Kept on the stack: the user can delete the rows first, or leave the model.
                wxMessageBox(wxString::FromUTF8("This step can't be undone: it would remove models that have effects in the open sequence (" + names + "). Delete those rows' effects first, or keep the models."), "Undo", wxOK | wxICON_INFORMATION, this);
                return;
            }
            if (!xlights->ApplyAutomationLayout(now, target, why)) {
                // Kept on the stack: the user can try again.
                wxMessageBox(wxString::FromUTF8("The layout can't be undone right now: " + why), "Undo", wxOK | wxICON_INFORMATION, this);
                return;
            }
        }
        else
        {
            wxASSERT(false);
        }
        if (modelPreview->IsShown()) {
            modelPreview->SetFocus();
        }

        undoBuffer.resize(sz);
    }
}

bool LayoutPanel::IsSelectedBaseObjectValid() const {
    // Pointer-address comparison only - never dereferences selectedBaseObject.
    // selectedBaseObject can be left pointing to freed memory if a modal dialog
    // (e.g. ModelStateDialog or SubModelsDialog) was cancelled mid-edit while
    // a node selection was in progress: the dialog tears down the model it was
    // editing without invalidating the LayoutPanel cache. Without this guard,
    // OnPropertyGridChange's null check passes (the pointer isn't literally
    // nullptr) and a subsequent dynamic_cast / dereference crashes on the
    // dangling pointer.
    if (selectedBaseObject == nullptr) {
        return false;
    }
    for (auto it = xlights->AllModels.begin(); it != xlights->AllModels.end(); ++it) {
        if (static_cast<BaseObject*>(it->second) == selectedBaseObject) {
            return true;
        }
        for (auto* sm : it->second->GetSubModels()) {
            if (static_cast<BaseObject*>(sm) == selectedBaseObject) {
                return true;
            }
        }
    }
    for (auto it = xlights->AllObjects.begin(); it != xlights->AllObjects.end(); ++it) {
        if (static_cast<BaseObject*>(it->second) == selectedBaseObject) {
            return true;
        }
    }
    return false;
}

void LayoutPanel::PushLayoutFilesUndo(const std::string& label, const Collab::LayoutFiles& before, const Collab::LayoutFiles& after) {
    if (undoBuffer.size() >= 100) {
        undoBuffer.erase(undoBuffer.begin());
    }
    UndoStep step;
    step.type = "LayoutFiles";
    step.model = label;
    step.data = before.rgbEffects;
    step.key = before.networks;
    step.models = after.rgbEffects;
    step.sharedNetworks = before.networks == after.networks;
    if (!step.sharedNetworks) step.objects = after.networks;
    undoBuffer.push_back(std::move(step));

    // A LayoutFiles step holds up to three copies of the layout; keep the
    // newest regardless, and drop the oldest of them past the byte cap.
    constexpr size_t kLayoutUndoMaxFileBytes = 64u * 1024u * 1024u;
    auto fileBytes = [](const UndoStep& st) {
        return st.type == "LayoutFiles" ? st.data.size() + st.key.size() + st.models.size() + st.objects.size() : (size_t)0;
    };
    size_t total = 0;
    for (const auto& st : undoBuffer) total += fileBytes(st);
    for (auto it = undoBuffer.begin(); total > kLayoutUndoMaxFileBytes && it + 1 != undoBuffer.end();) {
        const size_t b = fileBytes(*it);
        if (b == 0) {
            ++it;
            continue;
        }
        total -= b;
        it = undoBuffer.erase(it);
    }
}

void LayoutPanel::CreateUndoPoint(const std::string &tp, const std::string &model, const std::string &key, const std::string &data) {
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "LayoutPanel::CreateUndoPoint");
    size_t idx = undoBuffer.size();

    std::string type = tp;
    // Callers pick SingleModel/SingleObject from the active page, but the
    // Controllers page edits view objects while a model can still be selected.
    if ((type == "SingleModel" || type == "SingleObject") && _newModel == nullptr && selectedBaseObject != nullptr) {
        type = dynamic_cast<Model*>(selectedBaseObject) != nullptr ? "SingleModel" : "SingleObject";
    }

    //printf("%s   %s   %s  %s\n", type.c_str(), model.c_str(), key.c_str(), data.c_str());
    if (idx > 0 ) {
        if ((type == "SingleModel" || type == "ModelProperty" || type == "Background")
            && undoBuffer[idx - 1].model == model && undoBuffer[idx - 1].key == key) {
            //SingleModel - multi mouse movement, just record the original
            //Background/ModelProperty - multiple changes of the same property (like spinning spin button)
            return;
        }
        else if ((type == "SingleObject" || type == "ObjectProperty")
            && undoBuffer[idx - 1].model == model && undoBuffer[idx - 1].key == key) {
            return;
        }
    }
    
    // if we are doing a move/resize/etc... with multiple models selected, we
    // need to save everything so we can undo the entire operation
    int selectedModelCnt = ModelsSelectedCount();
    int selectedViewObjectCnt = ViewObjectsSelectedCount();
    if (type == "SingleModel" && selectedModelCnt > 1) {
        type = "All";
    }
    // Moving a Set member drags the whole Set along, so a single-model
    // snapshot would only restore the grabbed member on undo.
    if (type == "SingleModel" && !model.empty() &&
        xlights->AllModels.GetSetManager().GetSetContaining(model) != nullptr) {
        type = "All";
    }
    if (type == "SingleObject" && selectedViewObjectCnt > 1) {
        type = "All";
    }

    if (idx >= 100) {  //100 steps is more than enough IMO
        for (size_t x = 1; x < idx; x++) {
            undoBuffer[x-1] = undoBuffer[x];
        }
        idx--;
    }
    undoBuffer.resize(idx + 1);

    undoBuffer[idx].type = type;
    undoBuffer[idx].model = model;
    undoBuffer[idx].key = key;
    undoBuffer[idx].data = data;

    XmlSerializer serializer;

    if (type == "SingleModel") {
        const Model *m = _newModel;
        if (m == nullptr) {
            if( selectedBaseObject == nullptr ) {
                undoBuffer.resize(idx);
                return;
            }
            m=dynamic_cast<Model*>(selectedBaseObject);
            if (m == nullptr) {
                undoBuffer.resize(idx);
                return;
            }
        }
        
        // Use XmlSerializer to create the XML document
        pugi::xml_document doc = serializer.SerializeModel(m, false);

        std::ostringstream stream;
        doc.save(stream);
        undoBuffer[idx].data = stream.str();
    } else if (type == "SingleObject") {
        ViewObject *obj = nullptr;
        if( selectedBaseObject == nullptr ) {
            undoBuffer.resize(idx);
            return;
        }
        obj=dynamic_cast<ViewObject*>(selectedBaseObject);
        if (obj == nullptr) {
            undoBuffer.resize(idx);
            return;
        }

        StringSerializingVisitor visitor;
        serializer.SerializeObject(*obj, visitor);
        undoBuffer[idx].data = visitor.GetResult();
    } else if (type == "All") {
        // Serialize all models, groups and sets. Sets must ride along because
        // restoring the models on undo clears the set manager (ModelManager::clear).
        {
            StringSerializingVisitor visitor;
            visitor.WriteOpenTag("root");
            XmlSerializer::SerializeAllModels(xlights->AllModels, visitor);
            XmlSerializer::SerializeAllModelSets(xlights->AllModels.GetSetManager(), visitor);
            visitor.WriteCloseTag();

            undoBuffer[idx].models = visitor.GetResult();
        }
        
        // Serialize all view objects
        {
            StringSerializingVisitor visitor;
            visitor.WriteOpenTag("root");
            XmlSerializer::SerializeAllObjects(xlights->AllObjects, visitor);
            visitor.WriteCloseTag();

            undoBuffer[idx].objects = visitor.GetResult();
        }
    }
}

void LayoutPanel::OnModelsPopup(wxCommandEvent& event) {
    

    int id = event.GetId();
    if (!IsViewOnlyMenuId(id) && xlights->RefuseIfLayoutLocked(this)) {
        return;
    }
    if (id == ID_MNU_DELETE_MODEL) {
        spdlog::debug("LayoutPanel::OnModelsPopup DELETE_MODEL");
        DeleteSelectedModels();
    } else if (id == ID_MNU_REMOVE_MODEL_FROM_GROUP) {
        spdlog::debug("LayoutPanel::OnModelsPopup REMOVE_MODEL_FROM_GROUP");
        RemoveSelectedModelsFromGroup();
    } else if (id == ID_MNU_EDIT_SUBMODEL_ALIAS) {
        EditSubModelAlias();
    } else if (id == ID_PREVIEW_MODEL_LINKASSET) {
        // "Link as Set..." from the models-tree right-click (the Set submenu
        // routes itself to OnPreviewModelPopup).
        DoLinkAsSet();
    } else if (event.GetId() == ID_PREVIEW_REPLACEMODEL) {
        ReplaceModel();
    } else if (event.GetId() == ID_PREVIEW_MODEL_NODELAYOUT) {
        ShowNodeLayout();
    } else if (event.GetId() == ID_PREVIEW_MODEL_LOCK) {
        LockSelectedModels(true);
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW |
                                                      OutputModelManager::WORK_RELOAD_PROPERTYGRID, "LayoutPanel::OnPreviewModelPopup::ID_PREVIEW_MODEL_LOCK");
    } else if (event.GetId() == ID_PREVIEW_MODEL_UNLOCK) {
        LockSelectedModels(false);
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW |
                                                      OutputModelManager::WORK_RELOAD_PROPERTYGRID, "LayoutPanel::OnPreviewModelPopup::ID_PREVIEW_MODEL_UNLOCK");
    } else if (event.GetId() == ID_PREVIEW_MODEL_UNLINKFROMBASE) {
        UnlinkSelectedModels();
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewModelPopup::ID_PREVIEW_MODEL_UNLINKFROMBASE");
    } else if (event.GetId() == ID_PREVIEW_MODEL_PROMOTETOBASE) {
        PromoteSelectedModelsToBase();
    } else if (event.GetId() == ID_PREVIEW_MODEL_EXPORTASCUSTOM) {
        Model* md = dynamic_cast<Model*>(selectedBaseObject);
        if (md == nullptr)
            return;
        {
            wxString name = wxString(md->GetName()).Trim(true).Trim(false);
            wxLogNull logNo; // kludge: avoid "error 0" message from wxWidgets after new file is written
            wxString fn = wxFileSelector(_("Choose output file"), wxEmptyString, name, wxEmptyString, "Custom Model files (*.xmodel)|*.xmodel", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
            if (!fn.IsEmpty()) {
                ObtainAccessToURL(ToStdString(fn), true);
                FileSerializingVisitor visitor(ToStdString(fn), true /*exporting*/);
                XModelFiles::Packer packer(md->GetName());
                visitor.SetFilePacker(&packer);
                if (!visitor.IsOpen())
                    DisplayError("Unable to create file " + ToStdString(fn));
                else
                    md->ExportAsCustomXModel(visitor);
            }
        }
    } else if (event.GetId() == ID_PREVIEW_MODEL_EXPORTASCUSTOM3D) {
        Model* md = dynamic_cast<Model*>(selectedBaseObject);
        if (md == nullptr)
            return;
        {
            wxString name = wxString(md->GetName()).Trim(true).Trim(false);
            wxLogNull logNo; // kludge: avoid "error 0" message from wxWidgets after new file is written
            wxString fn = wxFileSelector(_("Choose output file"), wxEmptyString, name, wxEmptyString, "Custom Model files (*.xmodel)|*.xmodel", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
            if (!fn.IsEmpty()) {
                ObtainAccessToURL(ToStdString(fn), true);
                FileSerializingVisitor visitor(ToStdString(fn), true /*exporting*/);
                XModelFiles::Packer packer(md->GetName());
                visitor.SetFilePacker(&packer);
                if (!visitor.IsOpen())
                    DisplayError("Unable to create file " + ToStdString(fn));
                else
                    md->ExportAsCustomXModel3D(visitor);
            }
        }
    } else if (event.GetId() == ID_PREVIEW_MODEL_CREATEGROUP) {
        CreateModelGroupFromSelected();
    } else if (event.GetId() == ID_MNU_ADD_TO_EXISTING_GROUPS) {
        AddSelectedToExistingGroups();
    } else if (event.GetId() == ID_MNU_REMOVE_FROM_EXISTING_GROUPS) {
        RemoveSelectedFromExistingGroups();
    } else if (event.GetId() == ID_PREVIEW_MODEL_WIRINGVIEW) {
        ShowWiring();
    } else if (event.GetId() == ID_PREVIEW_MODEL_WIRETOCLOSESTCONTROLLER) {
        WireToClosestControllerOpenPort();
    } else if (event.GetId() == ID_PREVIEW_MODEL_CAD_EXPORT) {
        ExportModelAsCAD();
    } else if (event.GetId() == ID_PREVIEW_EXPORT_FACESSTATESSUBMODELS) {
        ExportFacesStatesSubModels();
    } else if (event.GetId() == ID_PREVIEW_MODEL_ASPECTRATIO) {
        Model* md = dynamic_cast<Model*>(selectedBaseObject);
        if (md == nullptr)
            return;
        int screen_wi = md->GetBaseObjectScreenLocation().GetMWidth();
        int screen_ht = md->GetBaseObjectScreenLocation().GetMHeight();
        float render_ht = md->GetBaseObjectScreenLocation().GetRenderHt();
        float render_wi = md->GetBaseObjectScreenLocation().GetRenderWi();
        float ht_ratio = render_ht / (float)screen_ht;
        float wi_ratio = render_wi / (float)screen_wi;
        if (ht_ratio > wi_ratio) {
            render_wi = render_wi / ht_ratio;
            md->GetBaseObjectScreenLocation().SetMWidth((int)render_wi);
        } else {
            render_ht = render_ht / wi_ratio;
            md->GetBaseObjectScreenLocation().SetMHeight((int)render_ht);
        }
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW |
                                                      OutputModelManager::WORK_RELOAD_PROPERTYGRID |
                                                      OutputModelManager::WORK_RELOAD_ALLMODELS, "LayoutPanel::OnPreviewModelPopup::ID_PREVIEW_MODEL_ASPECTRATIO", nullptr, nullptr, GetSelectedModelName());
    } else if (event.GetId() == ID_PREVIEW_MODEL_EXPORTXLIGHTSMODEL) {
        std::vector<const Model*> selectedModels;
        for (const auto& m : modelPreview->GetModels()) {
            if (m->Selected() || m->GroupSelected()) {
                const Model* md = dynamic_cast<const Model*>(m);
                if (md != nullptr)
                    selectedModels.push_back(md);
            }
        }
        if (selectedModels.empty()) {
            const Model* md = dynamic_cast<const Model*>(selectedBaseObject);
            if (md != nullptr)
                selectedModels.push_back(md);
        }
        if (selectedModels.empty())
            return;
        XmlSerializer serializer;
        wxString defaultName = selectedModels.size() == 1 ? wxString(selectedModels[0]->GetName()) : wxString("models");
        wxString filename = wxFileSelector(_("Choose output file"), wxEmptyString, defaultName, wxEmptyString, "Custom Model files (*.xmodel)|*.xmodel", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
        if (!filename.IsEmpty()) {
            ObtainAccessToURL(filename, true);
            pugi::xml_document doc = selectedModels.size() == 1
                ? serializer.SerializeModel(selectedModels[0], /*includeGroups*/ true, /*forExport*/ true, /*embedFiles*/ true)
                : serializer.SerializeModels(selectedModels, /*includeGroups*/ true, /*forExport*/ true, /*embedFiles*/ true);
            doc.save_file(ToStdString(filename).c_str());
        }
    } else if (event.GetId() == ID_PREVIEW_DELETE_ACTIVE) {
        DeleteCurrentPreview();
    } else if (event.GetId() == ID_PREVIEW_RENAME_ACTIVE) {
        RenameCurrentPreview();
    } else if (event.GetId() == ID_PREVIEW_MODEL_ADDPOINT) {
        Model* md = dynamic_cast<Model*>(selectedBaseObject);
        if (md == nullptr)
            return;
        int handle = md->GetSelectedSegment();
        CreateUndoPoint("SingleModel", md->name, std::to_string(handle + 0x8000));
        md->InsertHandle(handle, modelPreview->GetCameraZoomForHandles(), modelPreview->GetHandleScale());
        md->Reinitialize();
        //SetupPropGrid(md);
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_PROPERTYGRID |
                                                      OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewModelPopup::ID_PREVIEW_MODEL_ADDPOINT");
    } else if (event.GetId() == ID_PREVIEW_MODEL_DELETEPOINT) {
        Model* md = dynamic_cast<Model*>(selectedBaseObject);
        if (md == nullptr)
            return;
        auto selectedId = md->GetSelectedHandleId();
        if (selectedId && selectedId->role == handles::Role::Vertex &&
            md->GetNumHandles() > 2) {
            const int legacyHandle = selectedId->index + 1;
            CreateUndoPoint("SingleModel", md->name, std::to_string(legacyHandle + 0x4000));
            md->DeleteHandle(legacyHandle);
            md->SelectHandle();
            md->GetModelScreenLocation().SelectSegment(-1);
            md->Reinitialize();
            //SetupPropGrid(md);
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_PROPERTYGRID |
                                                          OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewModelPopup::ID_PREVIEW_MODEL_DELETEPOINT");
        }
    } else if (event.GetId() == ID_PREVIEW_MODEL_ADDCURVE) {
        Model* md = dynamic_cast<Model*>(selectedBaseObject);
        if (md == nullptr)
            return;
        int seg = md->GetSelectedSegment();
        CreateUndoPoint("SingleModel", md->name, std::to_string(seg + 0x2000));
        md->SetCurve(seg, true);
        md->Reinitialize();
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewModelPopup::ID_PREVIEW_MODEL_ADDCURVE");
    } else if (event.GetId() == ID_PREVIEW_MODEL_DELCURVE) {
        Model* md = dynamic_cast<Model*>(selectedBaseObject);
        if (md == nullptr)
            return;
        int seg = md->GetSelectedSegment();
        CreateUndoPoint("SingleModel", md->name, std::to_string(seg + 0x1000));
        md->SetCurve(seg, false);
        md->Reinitialize();
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnPreviewModelPopup::ID_PREVIEW_MODEL_DELCURVE");
    } else if (event.GetId() == ID_PREVIEW_MODEL_SET_SEGMENTS) {
        SetSelectedSegmentSize();
    } else if (event.GetId() == ID_PREVIEW_ALIGN_BOTTOM) {
        if (editing_models) {
            PreviewModelAlignBottoms();
        } else {
            objects_panel->PreviewObjectAlignBottoms();
        }
    } else if (event.GetId() == ID_PREVIEW_ALIGN_GROUND) {
        if (editing_models) {
            PreviewModelAlignWithGround();
        } else {
            objects_panel->PreviewObjectAlignWithGround();
        }
    } else if (event.GetId() == ID_PREVIEW_ALIGN_TOP) {
        if (editing_models) {
            PreviewModelAlignTops();
        } else {
            objects_panel->PreviewObjectAlignTops();
        }
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_CONTROLLERCONNECTION ||
               event.GetId() == ID_PREVIEW_BULKEDIT_CONTROLLERSTARTNULLNODES ||
               event.GetId() == ID_PREVIEW_BULKEDIT_CONTROLLERENDNULLNODES ||
               event.GetId() == ID_PREVIEW_BULKEDIT_CONTROLLERBRIGHTNESS ||
               event.GetId() == ID_PREVIEW_BULKEDIT_CONTROLLERCOLOURORDER ||
               event.GetId() == ID_PREVIEW_BULKEDIT_CONTROLLERGAMMA ||
               event.GetId() == ID_PREVIEW_BULKEDIT_CONTROLLERGROUPCOUNT ||
               event.GetId() == ID_PREVIEW_BULKEDIT_CONTROLLERDIRECTION ||
               event.GetId() == ID_PREVIEW_BULKEDIT_SMARTREMOTE ||
               event.GetId() == ID_PREVIEW_BULKEDIT_CONTROLLERPROTOCOL ||
               event.GetId() == ID_PREVIEW_BULKEDIT_CONTROLLERCONNECTIONINCREMENT ||
               event.GetId() == ID_PREVIEW_BULKEDIT_SMARTREMOTETYPE) {
        BulkEditControllerConnection(event.GetId());
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_CONTROLLERNAME) {
        BulkEditControllerName();
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_SETACTIVE) {
        BulkEditActive(true);
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_SETINACTIVE) {
        BulkEditActive(false);
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_TAGCOLOUR) {
        BulkEditTagColour();
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_PIXELSIZE) {
        BulkEditPixelSize();
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_ROTATEX) {
        BulkEditRotateX();
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_ROTATEY) {
        BulkEditRotateY();
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_ROTATEZ) {
        BulkEditRotateZ();
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_PIXELSTYLE) {
        BulkEditPixelStyle();
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_TRANSPARENCY) {
        BulkEditTransparency();
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_BLACKTRANSPARENCY) {
        BulkEditBlackTranparency();
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_SHADOWMODELFOR) {
        BulkEditShadowModelFor();
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_MODELPROPERTIES) {
        BulkEditModelProperties();
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_PREVIEW) {
        BulkEditControllerPreview();
    } else if (event.GetId() == ID_PREVIEW_BULKEDIT_DIMMINGCURVES) {
        BulkEditDimmingCurves();
    } else if (event.GetId() == ID_PREVIEW_ALIGN_LEFT) {
        if (editing_models) {
            PreviewModelAlignLeft();
        } else {
            objects_panel->PreviewObjectAlignLeft();
        }
    } else if (event.GetId() == ID_PREVIEW_ALIGN_RIGHT) {
        if (editing_models) {
            PreviewModelAlignRight();
        } else {
            objects_panel->PreviewObjectAlignRight();
        }
    } else if (event.GetId() == ID_PREVIEW_ALIGN_FRONT) {
        if (editing_models) {
            PreviewModelAlignFronts();
        } else {
            objects_panel->PreviewObjectAlignFronts();
        }
    } else if (event.GetId() == ID_PREVIEW_ALIGN_BACK) {
        if (editing_models) {
            PreviewModelAlignBacks();
        } else {
            objects_panel->PreviewObjectAlignBacks();
        }
    } else if (event.GetId() == ID_PREVIEW_ALIGN_H_CENTER) {
        if (editing_models) {
            PreviewModelAlignHCenter();
        } else {
            objects_panel->PreviewObjectAlignHCenter();
        }
    } else if (event.GetId() == ID_PREVIEW_ALIGN_V_CENTER) {
        if (editing_models) {
            PreviewModelAlignVCenter();
        } else {
            objects_panel->PreviewObjectAlignVCenter();
        }
    } else if (event.GetId() == ID_PREVIEW_ALIGN_D_CENTER) {
        if (editing_models) {
            PreviewModelAlignDCenter();
        } else {
            objects_panel->PreviewObjectAlignDCenter();
        }
    } else if (event.GetId() == ID_PREVIEW_H_DISTRIBUTE) {
        if (editing_models) {
            PreviewModelHDistribute();
        } else {
            objects_panel->PreviewObjectHDistribute();
        }
    } else if (event.GetId() == ID_PREVIEW_V_DISTRIBUTE) {
        if (editing_models) {
            PreviewModelVDistribute();
        } else {
            objects_panel->PreviewObjectVDistribute();
        }
    } else if (event.GetId() == ID_PREVIEW_D_DISTRIBUTE) {
        if (editing_models) {
            PreviewModelDDistribute();
        } else {
            objects_panel->PreviewObjectDDistribute();
        }
    } else if (event.GetId() == ID_PREVIEW_RESIZE_SAMEWIDTH) {
        if (editing_models) {
            PreviewModelResize(true, false, false);
        } else {
            objects_panel->PreviewObjectResize(true, false, false);
        }
    } else if (event.GetId() == ID_PREVIEW_RESIZE_SAMEHEIGHT) {
        if (editing_models) {
            PreviewModelResize(false, true, false);
        } else {
            objects_panel->PreviewObjectResize(false, true, false);
        }
    } else if (event.GetId() == ID_PREVIEW_RESIZE_SAMEDEPTH) {
        if (editing_models) {
            PreviewModelResize(false, false, true);
        } else {
            objects_panel->PreviewObjectResize(false, false, true);
        }
    } else if (event.GetId() == ID_PREVIEW_RESIZE_SAMESIZE) {
        if (editing_models) {
            PreviewModelResize(true, true, true);
        } else {
            objects_panel->PreviewObjectResize(true, true, true);
        }
    } else if (id == ID_MNU_DELETE_MODEL_GROUP) {
        spdlog::debug("LayoutPanel::OnModelsPopup DELETE_MODEL_GROUP");
        DeleteSelectedGroups();
    } else if (id == ID_MNU_DELETE_ALL_ALIASES) {
        spdlog::debug("LayoutPanel::Popup DELETE_ALL_ALIASES");
        if (wxMessageBox("This will remove aliases from *all* models, groups and submodels.\n Do you wish to continue?", "Delete all Aliases...", wxYES_NO, this) == wxYES) {
            bool deleted = false;
            bool rc = false;
            for (const auto& m : xlights->AllModels) {
                if (m.second->GetDisplayAs() == DisplayAsType::ModelGroup) {
                    ModelGroup* mg = dynamic_cast<ModelGroup*>(m.second);
                    rc = mg->DeleteAllAliases();
                    deleted = deleted || rc;
                } else {
                    Model* mm = dynamic_cast<Model*>(m.second);
                    rc = mm->DeleteAllAliases();
                    deleted = deleted || rc;
                    for (auto sm : mm->GetSubModels()) {
                        SubModel* s = dynamic_cast<SubModel*>(sm);
                        if (s != nullptr) {
                            rc = s->DeleteAllAliases();
                            deleted = deleted || rc;
                        }
                    }
                }
            }
            if (deleted) {
                xlights->MarkEffectsFileDirty();
            }
        }
    } else if (id == ID_MNU_DELETE_EMPTY_MODEL_GROUPS) {
        spdlog::debug("LayoutPanel::OnModelsPopup DELETE_EMPTY_MODEL_GROUPS");

        bool deleted = true;

        while (deleted) {
            deleted = false;
            auto it = xlights->AllModels.begin();
            while (it != xlights->AllModels.end()) {
                if (it->second->GetDisplayAs() == DisplayAsType::ModelGroup) {
                    ModelGroup* mg = dynamic_cast<ModelGroup*>(it->second);
                    ++it;
                    if (mg->GetModelCount() == 0) {
                        xlights->UnselectEffect(); // we do this just in case the effect is on the model we are deleting
                        if (!xlights->AbortRender()) return;

                        bool response = xlights->AllModels.Delete(mg->GetName());
                        if (response) {
                            deleted = true;
                        }
                    }
                } else {
                    ++it;
                }
            }
        }

        UnSelectAllModels();

        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS |
                                                      OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                      OutputModelManager::WORK_RELOAD_PROPERTYGRID, "LayoutPanel::OnModelsPopup::ID_MNU_DELETE_EMPTY_MODEL_GROUPS");
    } else if (id == ID_MNU_MAKEALLSCVALID) {
        if (wxMessageBox("While this will make all your start channels valid it will not magically make your start channel right for your show. It will however solve strange nodes lighting up in the sequencer.\nAre you ok with this?", "WARNING", wxYES_NO | wxCENTRE) == wxYES) {
            for (const auto& it : xlights->AllModels) {
                if (it.second->GetDisplayAs() != DisplayAsType::ModelGroup && (!it.second->CouldComputeStartChannel || !it.second->IsValidStartChannelString())) {
                    it.second->SetControllerName(NO_CONTROLLER);
                }
            }

            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS |
                                                          OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                          OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                                                          OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS, "LayoutPanel::OnModelsPopup::ID_MNU_MAKEALLSCVALID");
        }
    } else if (id == ID_MNU_MAKEALLSCNOTOVERLAPPING) {
        if (wxMessageBox("While this will make all your start channels not overlapping it will not magically make your start channel right for your show. It will however solve strange nodes lighting up in the sequencer.\nAre you ok with this?", "WARNING", wxYES_NO | wxCENTRE) == wxYES) {
            for (const auto& it : xlights->AllModels) {
                if (it.second->GetDisplayAs() != DisplayAsType::ModelGroup && xlights->AllModels.IsModelOverlapping(it.second)) {
                    it.second->SetControllerName(NO_CONTROLLER);
                }
            }

            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS |
                                                          OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                          OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                                                          OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS, "LayoutPanel::OnModelsPopup::ID_MNU_MAKEALLSCNOTOVERLAPPING");
        }
    } else if (id == ID_MNU_MAKESCVALID) {
        if (wxMessageBox("While this will make your start channel valid and not overlapping it will not magically make your start channel right for your show. It will however solve strange nodes lighting up in the sequencer.\nAre you ok with this?", "WARNING", wxYES_NO | wxCENTRE) == wxYES) {
            if (selectedBaseObject != nullptr) {
                Model* selectedModel = dynamic_cast<Model*>(selectedBaseObject);
                selectedModel->SetControllerName(NO_CONTROLLER);

                xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS |
                                                              OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                              OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                                                              OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS, "LayoutPanel::OnModelsPopup::ID_MNU_MAKESCVALID");
            }
        }
    } else if (id == ID_MNU_RENAME_MODEL_GROUP) {
        spdlog::debug("LayoutPanel::OnModelsPopup RENAME_MODEL_GROUP");
        if (selectedTreeGroups[0].IsOk()) {
            wxString sel = GetModelNameFromTreeItem(selectedTreeGroups[0]);
            wxTextEntryDialog dlg(this, "Enter new name for group " + sel, "Rename " + sel, sel);
            OptimiseDialogPosition(&dlg);
            if (dlg.ShowModal() == wxID_OK) {
                wxString name = wxString(Model::SafeModelName(dlg.GetValue().ToStdString()));

                while (xlights->AllModels.GetModel(name.ToStdString()) != nullptr || name.IsEmpty()) {
                    wxTextEntryDialog dlg2(this, "Model or Group of name '" + name + "' already exists. Enter new name for group", "Enter new name for group");
                    OptimiseDialogPosition(&dlg2);
                    if (dlg2.ShowModal() == wxID_OK) {
                        name = wxString(Model::SafeModelName(dlg2.GetValue().ToStdString()));
                    } else {
                        return;
                    }
                }

                xlights->RenameModel(sel.ToStdString(), name.ToStdString());
                model_grp_panel->UpdatePanel(name.ToStdString());

                xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS |
                                                              OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                              OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "LayoutPanel::OnModelsPopup::ID_MNU_RENAME_MODEL_GROUP", nullptr, nullptr, name.ToStdString());
            }
        }
    } else if (event.GetId() == ID_PREVIEW_MODEL_CREATEGROUP) {
        CreateModelGroupFromSelected();
    } else if (id == ID_MNU_ADD_MODEL_GROUP) {
        spdlog::debug("LayoutPanel::OnModelsPopup ADD_MODEL_GROUP");
        wxTextEntryDialog dlg(this, "Enter name for new group", "Enter name for new group");
        OptimiseDialogPosition(&dlg);
        if (dlg.ShowModal() == wxID_OK) {
            wxString name = wxString(Model::SafeModelName(dlg.GetValue().ToStdString()));
            while (xlights->AllModels.GetModel(name.ToStdString()) != nullptr || name.IsEmpty()) {
                wxTextEntryDialog dlg2(this, "Model of name '" + name + "' already exists. Enter name for new group", "Enter name for new group");
                OptimiseDialogPosition(&dlg2);
                if (dlg2.ShowModal() == wxID_OK) {
                    name = wxString(Model::SafeModelName(dlg2.GetValue().ToStdString()));
                } else {
                    return;
                }
            }
            wxString grp = currentLayoutGroup == "All Models" ? "Unassigned" : currentLayoutGroup;

            if (!xlights->AbortRender()) return;

            // Create the model group directly using setters
            ModelGroup* newModelGroup = new ModelGroup(xlights->AllModels);
            newModelGroup->SetName(name.ToStdString());
            newModelGroup->SetLayout("minimalGrid");
            newModelGroup->SetGridSize(400);
            newModelGroup->SetLayoutGroup(grp.ToStdString());
            xlights->AllModels.AddModel(newModelGroup);

            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                          OutputModelManager::WORK_RELOAD_ALLMODELS |
                                                          OutputModelManager::WORK_RELOAD_PROPERTYGRID |
                                                          OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnModelsPopup::ID_MNU_ADD_MODEL_GROUP", nullptr, nullptr, name.ToStdString());
        }
    } else if (id == ID_MNU_CLONE_MODEL_GROUP) {
        spdlog::debug("LayoutPanel::OnModelsPopup CLONE_MODEL_GROUP");

        wxString sel = GetModelNameFromTreeItem(selectedTreeGroups[0]);
        ModelGroup* mg = dynamic_cast<ModelGroup*>(xlights->AllModels.GetModel(sel));
        if (mg == nullptr)
            return;
        std::string name = xlights->AllModels.GenerateModelName(sel);

        // Serialize the existing group to a temporary XML node, then rename it
        pugi::xml_document groupsDoc;
        pugi::xml_node groupsRoot = groupsDoc.append_child("modelGroups");
        XmlSerializingVisitor visitor{ groupsRoot };
        mg->Accept(visitor);
        pugi::xml_node node = groupsRoot.first_child();
        if (node) {
            node.remove_attribute("name");
            node.append_attribute("name") = name;
            LayoutObjectId::StripFromXml(node);
        }

        if (node) {
            if (!xlights->AbortRender()) return;
            xlights->AllModels.AddModel(xlights->AllModels.CreateModel(node));
        }
        //model_grp_panel->UpdatePanel(name);
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS |
                                                      OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                      OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                                                      OutputModelManager::WORK_RELOAD_PROPERTYGRID |
                                                      OutputModelManager::WORK_RELOAD_MODELLIST, "LayoutPanel::OnModelsPopup::ID_MNU_CLONE_MODEL_GROUP", nullptr, nullptr, name);
    } else if (event.GetId() == ID_MNU_BULKEDIT_GROUP_TAGCOLOR) {
        BulkEditGroupTagColor();
    } else if (event.GetId() == ID_MNU_BULKEDIT_GROUP_PREVIEW) {
        BulkEditGroupControllerPreview();
    } else if (event.GetId() == ID_PREVIEW_FLIP_HORIZONTAL) {
        if (editing_models) {
            PreviewModelFlipH();
        } else {
            objects_panel->PreviewObjectFlipH();
        }
    } else if (event.GetId() == ID_PREVIEW_FLIP_VERTICAL) {
        if (editing_models) {
            PreviewModelFlipV();
        } else {
            objects_panel->PreviewObjectFlipV();
        }
    } else if (event.GetId() == ID_PREVIEW_SWAP_START_END) {
        if (editing_models) {
            Model* md = dynamic_cast<Model*>(selectedBaseObject);
            if (md != nullptr && md->SupportsSwapStartEnd() && !md->IsLocked()) {
                CreateUndoPoint("SingleModel", md->name);
                md->SwapStartEnd();
                xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_SCREEN_LOCATION_CHANGE,
                                                              "LayoutPanel::OnModelsPopup::ID_PREVIEW_SWAP_START_END");
            }
        }
    }
}

LayoutGroup* LayoutPanel::GetLayoutGroup(const std::string &name)
{
    auto it = xlights->LayoutGroups.find(name);
    if (it != xlights->LayoutGroups.end()) {
        return it->second.get();
    }
    return nullptr;
}

void LayoutPanel::OnChoiceLayoutGroupsSelect(wxCommandEvent& event)
{
    UnSelectAllModels();

    //for (const auto& it : xlights->AllModels) {
    //    Model *model = it.second;
    //    model->Selected = false;
    //    model->GroupSelected = false;
    //    model->Highlighted = false;
    //}

    std::string choice_layout = std::string(ChoiceLayoutGroups->GetStringSelection().c_str());
    if (choice_layout == "<Create New Preview>" && xlights->RefuseIfLayoutLocked(this)) {
        SwitchChoiceToCurrentLayoutGroup();
        return;
    }
    if( choice_layout == "<Create New Preview>" ) {
        wxTextEntryDialog dlg(this, "Enter name for new preview", "Create New Preview");
        OptimiseDialogPosition(&dlg);
        if (dlg.ShowModal() == wxID_OK) {
            wxString name = dlg.GetValue();
            while (GetLayoutGroup(name.ToStdString()) != nullptr || name == "Default" || name == "All Models" || name == "Unassigned") {
                wxTextEntryDialog dlg2(this, "Preview of name " + name + " already exists. Enter name for new preview", "Create New Preview");
                OptimiseDialogPosition(&dlg2);
                if (dlg2.ShowModal() == wxID_OK) {
                    name = dlg2.GetValue();
                } else {
                    SwitchChoiceToCurrentLayoutGroup();
                    return;
                }
            }
            //mSelectedGroup = nullptr;
            auto grp = std::make_unique<LayoutGroup>(name.ToStdString(), xlights);
            grp->SetBackgroundImage(xlights->GetDefaultPreviewBackgroundImage());
            xlights->AddPreviewOption(grp.get());
            xlights->LayoutGroups.emplace(name.ToStdString(), std::move(grp));
            SetCurrentLayoutGroup(name.ToStdString());
            AddPreviewChoice(name.ToStdString());
            ChoiceLayoutGroups->SetSelection(ChoiceLayoutGroups->GetCount() - 2);

            //xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS, "LayoutPanel::OnChoiceLayoutGroupsSelect");
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_PROPERTYGRID, "LayoutPanel::OnChoiceLayoutGroupsSelect");
            //ShowPropGrid(true);
        } else {
            SwitchChoiceToCurrentLayoutGroup();
            return;
        }
    } else {
        SetCurrentLayoutGroup(choice_layout);
        UpdateModelList(true);
    }
    // When switching to a main group, restore the show's saved 3D mode so that
    // temporary 2D viewing of non-default groups doesn't leave the layout in 2D.
    if (choice_layout == "Default" || choice_layout == "All Models" || choice_layout == "Unassigned") {
        auto* config = GetXLightsConfig();
        bool saved_3d = config->ReadBool("LayoutMode3D", false);
        bool xml_3d = xlights->GetXmlSetting("LayoutMode3D", saved_3d ? "1" : "0") == "1";
        Set3d(xml_3d);
    }
    modelPreview->SetDisplay2DBoundingBox(xlights->GetDisplay2DBoundingBox());
    modelPreview->SetDisplay2DGrid(xlights->GetDisplay2DGrid(), xlights->GetDisplay2DGridSpacing());
    modelPreview->SetDisplay2DCenter0(xlights->GetDisplay2DCenter0());
    modelPreview->SetbackgroundImage(GetBackgroundImageForSelectedPreview());
    modelPreview->SetScaleBackgroundImage(GetBackgroundScaledForSelectedPreview());
    modelPreview->SetBackgroundBrightness(GetBackgroundBrightnessForSelectedPreview(), GetBackgroundAlphaForSelectedPreview());
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::OnChoiceLayoutGroupsSelect");

    xlights->SetStoredLayoutGroup(currentLayoutGroup);
    UpdateAddObjectButton();
}

void LayoutPanel::PreviewSaveImage()
{
	const bool viewCube = modelPreview->GetShowViewCube();
	const bool alignGrid = modelPreview->GetShowAlignGrid();
	modelPreview->SetShowViewCube(false);
	modelPreview->SetShowAlignGrid(false);
	wxImage *image = modelPreview->GrabImage();
	modelPreview->SetShowViewCube(viewCube);
	modelPreview->SetShowAlignGrid(alignGrid);
	if (image == nullptr)
	{
		
		spdlog::error("SavePreviewImage() - problem grabbing ModelPreview image");

		wxMessageDialog msgDlg(this, _("Error capturing preview image"), _("Image Capture Error"), wxOK | wxCENTRE);
		msgDlg.ShowModal();
		return;
	}

	const char wildcard[] = "JPG files (*.jpg;*.jpeg)|*.jpg;*.jpeg|PNG files (*.png)|*.png";
	wxFileDialog saveDlg(this, _("Save Image"), wxEmptyString, wxEmptyString,
		wildcard, wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
	if (saveDlg.ShowModal() == wxID_OK)
	{
		wxString path = saveDlg.GetPath();
		wxBitmapType bitmapType = path.EndsWith(".png") ? wxBITMAP_TYPE_PNG : wxBITMAP_TYPE_JPEG;
		image->SaveFile(path, bitmapType);
	}

	delete image;
}

static bool IsEmptySourceGroup(pugi::xml_node group)
{
    std::string const members = group.attribute("models").as_string();
    return members.find_first_not_of(" ,\t\r\n") == std::string::npos;
}

std::string LayoutPanel::ImportModelsFromPreview(std::list<impTreeItemData*> models, wxString const& layoutGroup, std::set<std::string> const& importing, bool includeEmptyGroups, float srcPerUnit)
{
    std::string firstImported;
    float scaleFactor = 1.0f;
    if (srcPerUnit > 0.0f && RulerObject::GetRuler() != nullptr) {
        // srcPerUnit is already in metres/pixel (normalised in GetSourceRulerPerUnit).
        // Convert destination perUnit to metres/pixel using the destination ruler's units.
        float dstPerUnit_native = RulerObject::Measure(1.0f);  // dest native-units/pixel
        int   dstUnits          = RulerObject::GetUnits();
        float dstPerUnit_m      = RulerObject::Convert(dstUnits, std::string("m"), dstPerUnit_native);
        if (dstPerUnit_m > 0.0f) {
            scaleFactor = srcPerUnit / dstPerUnit_m;
            spdlog::debug("ImportModelsFromPreview: ruler scale factor={:.6f} (src={:.6f} m/px, dst={:.6f} m/px)",
                          scaleFactor, srcPerUnit, dstPerUnit_m);
        }
    }

    auto scaleNodeAttr = [scaleFactor](pugi::xml_node node, const char* attrName) {
        if (scaleFactor == 1.0f) return;
        auto attr = node.attribute(attrName);
        if (attr) attr.set_value(attr.as_float() * scaleFactor);
    };

    auto scaleModelNode = [&scaleNodeAttr](pugi::xml_node node) {
        scaleNodeAttr(node, "ScaleX");
        scaleNodeAttr(node, "ScaleY");
        scaleNodeAttr(node, "ScaleZ");
        scaleNodeAttr(node, "X2");
        scaleNodeAttr(node, "Y2");
        scaleNodeAttr(node, "Z2");
    };

    //add models first
    std::map<std::string, std::string> renamedModels;
    for (auto const& it2 : models)
    {
        if (it2->GetKind() == ImpItemKind::Model)
        {
            std::string newName = it2->GetName();
            if (xlights->AllModels.GetModel(newName) != nullptr) {
                newName = xlights->AllModels.GenerateModelName(it2->GetName());
            }
            it2->GetModelNode().remove_attribute("name");
            it2->GetModelNode().remove_attribute("LayoutGroup");
            it2->GetModelNode().append_attribute("name") = newName;
            it2->GetModelNode().append_attribute("LayoutGroup") = layoutGroup.ToStdString();
            LayoutObjectId::StripFromXml(it2->GetModelNode());
            scaleModelNode(it2->GetModelNode());
            try {
                xlights->AllModels.createAndAddModelFromFile(it2->GetModelNode(), modelPreview->getWidth(), modelPreview->getHeight());
            } catch (const std::exception& e) {
                spdlog::error("Model '{}' could not be imported: {}", (const char*)it2->GetName().c_str(), e.what());
                continue;
            }
            if (firstImported.empty()) firstImported = newName;
            renamedModels[it2->GetName().ToStdString()] = newName;
            spdlog::debug("Imported model '{}' as '{}'.", (const char*)it2->GetName().c_str(), (const char*)newName.c_str());
        }
    }
    xlights->AllModels.RemapMotionParents(renamedModels);

    //add model groups second, skip adding duplicates, just add models to existing group
    for (auto const& it2 : models)
    {
        if (it2->GetKind() == ImpItemKind::ModelGroup)//if a group, try to add models if exist
        {
            if (IsEmptySourceGroup(it2->GetModelNode()) && !includeEmptyGroups) {
                spdlog::debug("Skipping empty model group '{}'.", (const char*)it2->GetName().c_str());
                continue;
            }

            wxString const smodels = it2->GetModelNode().attribute("models").as_string();
            auto models = wxSplit(smodels, ',');

            models.erase(std::remove_if(models.begin(), models.end(), [&](std::string const& s)
                {
                    if (xlights->AllModels.GetModel(s) != nullptr) return false;
                    std::string const base = s.substr(0, s.find('/'));
                    return importing.find(base) == importing.end();
                }), models.end());

            std::string memberList;
            for (const auto& m : models) {
                if (!memberList.empty()) memberList += ",";
                memberList += m.utf8_string();
            }

            wxString const name = it2->GetName();
            Model* model = xlights->AllModels.GetModel(name);
            if (model == nullptr) {//if group doesnt exist, create it
                it2->GetModelNode().remove_attribute("LayoutGroup");
                it2->GetModelNode().append_attribute("LayoutGroup") = layoutGroup.ToStdString();
                it2->GetModelNode().remove_attribute("models");
                it2->GetModelNode().append_attribute("models") = memberList;
                LayoutObjectId::StripFromXml(it2->GetModelNode());
                model = xlights->AllModels.createAndAddModel(it2->GetModelNode(), modelPreview->getWidth(), modelPreview->getHeight());
                spdlog::debug("Imported model group '{}'.", (const char*)name.c_str());
            }

            if (model != nullptr && model->GetDisplayAs() == DisplayAsType::ModelGroup) {
                ModelGroup *group = (ModelGroup*)model;
                for (const auto& m : models) {
                    // only add model to group if it doesn't already exist
                    if (group->GetModel(m) == nullptr) {
                        group->AddModel(m);
                        spdlog::debug("    Models model group '{}' added model '{}'.", (const char*)name.c_str(), (const char*)m.c_str());
                    }
                }
            }
        }
    }
    return firstImported;
}

void LayoutPanel::ImportModelsFromRGBEffects()
{
    if (xlights->RefuseIfLayoutLocked(this)) {
        return;
    }
    // ImportModelsFromPreview below reaches ModelManager::createAndAddModel,
    // which silently replaces - and frees - a model of the same name.
    if (!xlights->AbortRender()) return;

    wxLogNull logNo; //kludge: avoid "error 0" message from wxWidgets after new file is written
#ifdef __WXOSX__
    wxString wildcard = "*.xml";
#else
    wxString wildcard = "xlights_rgbeffects.xml";
#endif
    wxString filename = wxFileSelector(_("Choose RGB Effects file to import from"), wxEmptyString,
                                       XLIGHTS_RGBEFFECTS_FILE, wxEmptyString,
                                       "RGB Effects Files (xlights_rgbeffects.xml)|" + wildcard,
                                       wxFD_FILE_MUST_EXIST | wxFD_OPEN);
    if (filename.IsEmpty()) return;

    ImportPreviewsModelsDialog dlg(this, filename, xlights->AllModels, xlights->LayoutGroups);
    OptimiseDialogPosition(&dlg);
    if (dlg.ShowModal() == wxID_OK)
    {
        wxString lg = ChoiceLayoutGroups->GetStringSelection();
        if (lg == "All Models") lg = "Default";

        float srcPerUnit = dlg.GetSourceRulerPerUnit();

        std::set<std::string> importing;
        auto collectImporting = [&importing](std::list<impTreeItemData*> const& items) {
            for (auto const& it : items) {
                importing.insert(it->GetName().ToStdString());
            }
        };
        collectImporting(dlg.GetModelsInPreview(""));
        for (const auto& it : dlg.GetPreviews()) {
            collectImporting(dlg.GetModelsInPreview(it));
        }

        std::string firstImported = ImportModelsFromPreview(dlg.GetModelsInPreview(""), lg, importing, dlg.GetIncludeEmptyGroups(), srcPerUnit);

        for (const auto& it : dlg.GetPreviews())
        {
            bool found = false;
            for (size_t i = 0; i < ChoiceLayoutGroups->GetCount(); i++)
            {
                if (ChoiceLayoutGroups->GetString(i) == it)
                {
                    found = true;
                    break;
                }
            }
            if (!found)
            {
                auto grp = std::make_unique<LayoutGroup>(it.ToStdString(), xlights);
                grp->SetBackgroundImage(xlights->GetDefaultPreviewBackgroundImage());
                xlights->AddPreviewOption(grp.get());
                xlights->LayoutGroups.emplace(it.ToStdString(), std::move(grp));
                AddPreviewChoice(it.ToStdString());
            }
            std::string name = ImportModelsFromPreview(dlg.GetModelsInPreview(it), it, importing, dlg.GetIncludeEmptyGroups(), srcPerUnit);
            if (firstImported.empty()) firstImported = name;
        }

        for (auto* vp : dlg.GetViewpoints())
        {
            xlights->viewpoint_mgr.ImportCameraFromNode(vp->GetModelNode());
        }

        // Places the imported models, and rewrites the string start channels of any saved before 2026.23.2
        // (see ModelManager::createAndAddModelFromFile) before anything can save them
        xlights->AllModels.RecalcStartChannels();

        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                      OutputModelManager::WORK_RELOAD_ALLMODELS |
                                                      OutputModelManager::WORK_RELOAD_MODELLIST |
                                                      OutputModelManager::WORK_FOCUS_MODELTREE, "LayoutPanel::ImportModelsFromRGBEffects",
                                                      nullptr, nullptr, firstImported);
    }
}

void LayoutPanel::ImportModelsFromLORS5()
{
    if (xlights->RefuseIfLayoutLocked(this)) {
        return;
    }
    wxString lg = ChoiceLayoutGroups->GetStringSelection();
    if (lg == "All Models") lg = "Default";
    LORPreview lorPreview(xlights, lg);

    if (lorPreview.LoadPreviewFile())
    {
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS |
                                                      OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::ImportModelsFromLORS5");
    }
}

void LayoutPanel::PreviewPrintImage()
{
    LayoutPrintPreviewDialog dlg(this, xlights, modelPreview, currentLayoutGroup, modelPreview->getWidth(), modelPreview->getHeight());
    dlg.ShowModal();
}

void LayoutPanel::RemovePreviewChoice(const std::string& name)
{
    for (size_t i = 0; i < ChoiceLayoutGroups->GetCount(); ++i) {
        if (ChoiceLayoutGroups->GetString(i) == name) {
            ChoiceLayoutGroups->Delete(i);
            break;
        }
    }
    model_grp_panel->RemovePreviewChoice(name);
    if (currentLayoutGroup == name) {
        SetCurrentLayoutGroup("Default");
        ChoiceLayoutGroups->SetSelection(0);
        xlights->SetStoredLayoutGroup(currentLayoutGroup);
        UpdateModelList(true);
    }
}

void LayoutPanel::AddPreviewChoice(const std::string& name)
{
    ChoiceLayoutGroups->Insert(name, ChoiceLayoutGroups->GetCount() - 1);
    model_grp_panel->AddPreviewChoice(name);

    // see if we need to switch to this one
    const std::string& storedLayoutGroup = xlights->GetStoredLayoutGroup();
    if (storedLayoutGroup == name) {
        for (int i = 0; i < (int)ChoiceLayoutGroups->GetCount(); i++) {
            if (ChoiceLayoutGroups->GetString(i) == storedLayoutGroup) {
                SetCurrentLayoutGroup(storedLayoutGroup);
                ChoiceLayoutGroups->SetSelection(i);
                modelPreview->SetDisplay2DBoundingBox(xlights->GetDisplay2DBoundingBox());
                modelPreview->SetDisplay2DGrid(xlights->GetDisplay2DGrid(), xlights->GetDisplay2DGridSpacing());
                modelPreview->SetDisplay2DCenter0(xlights->GetDisplay2DCenter0());
                modelPreview->SetbackgroundImage(GetBackgroundImageForSelectedPreview());
                modelPreview->SetScaleBackgroundImage(GetBackgroundScaledForSelectedPreview());
                modelPreview->SetBackgroundBrightness(GetBackgroundBrightnessForSelectedPreview(), GetBackgroundAlphaForSelectedPreview());
                xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::AddPreview");
                UpdateAddObjectButton();
                break;
            }
        }
    }
}

const wxString& LayoutPanel::GetBackgroundImageForSelectedPreview() {
    previewBackgroundFile = xlights->GetDefaultPreviewBackgroundImage();
    if (pGrp != nullptr && currentLayoutGroup != "Default" && currentLayoutGroup != "All Models" && currentLayoutGroup != "Unassigned") {
        previewBackgroundFile = pGrp->GetBackgroundImage();
    }
    return previewBackgroundFile;
}

bool LayoutPanel::GetBackgroundScaledForSelectedPreview() {
    previewBackgroundScaled = xlights->GetDefaultPreviewBackgroundScaled();
    if (pGrp != nullptr && currentLayoutGroup != "Default" && currentLayoutGroup != "All Models" && currentLayoutGroup != "Unassigned") {
        previewBackgroundScaled = pGrp->GetBackgroundScaled();
    }
    return previewBackgroundScaled;
}

int LayoutPanel::GetBackgroundBrightnessForSelectedPreview() {
    previewBackgroundBrightness = xlights->GetDefaultPreviewBackgroundBrightness();
    if (pGrp != nullptr && currentLayoutGroup != "Default" && currentLayoutGroup != "All Models" && currentLayoutGroup != "Unassigned") {
        previewBackgroundBrightness = pGrp->GetBackgroundBrightness();
    }
    return previewBackgroundBrightness;
}

int LayoutPanel::GetBackgroundAlphaForSelectedPreview()
{
    previewBackgroundAlpha = xlights->GetDefaultPreviewBackgroundAlpha();
    if (pGrp != nullptr && currentLayoutGroup != "Default" && currentLayoutGroup != "All Models" && currentLayoutGroup != "Unassigned") {
        previewBackgroundAlpha = pGrp->GetBackgroundAlpha();
    }
    return previewBackgroundAlpha;
}

void LayoutPanel::ReloadPreviewBackground() {
    modelPreview->SetbackgroundImage(GetBackgroundImageForSelectedPreview());
    modelPreview->SetScaleBackgroundImage(GetBackgroundScaledForSelectedPreview());
    modelPreview->SetBackgroundBrightness(GetBackgroundBrightnessForSelectedPreview(), GetBackgroundAlphaForSelectedPreview());
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW | OutputModelManager::WORK_RELOAD_PROPERTYGRID,
                                                  "LayoutPanel::ReloadPreviewBackground");
}

void LayoutPanel::SwitchChoiceToCurrentLayoutGroup() {
    ChoiceLayoutGroups->SetSelection(0);
    for (int i = 0; i < (int)ChoiceLayoutGroups->GetCount(); ++i) {
        if (ChoiceLayoutGroups->GetString(i) == currentLayoutGroup) {
            ChoiceLayoutGroups->SetSelection(i);
            break;
        }
    }
}

// Reset() (above) seeds the current group from xlights->GetStoredLayoutGroup()
// before the caller has finished validating it against the just-loaded
// LayoutGroups (a stored preview name that no longer exists gets corrected to
// "Default" only after Reset() already ran). Call this once that correction is
// done so the panel and its dropdown reflect the corrected value instead of
// the raw, possibly-stale one.
void LayoutPanel::SyncCurrentLayoutGroupFromStored() {
    SetCurrentLayoutGroup(xlights->GetStoredLayoutGroup());
    SwitchChoiceToCurrentLayoutGroup();
    // Reset() enables Add Object from the raw stored name, before a missing
    // preview is corrected to Default. Re-apply once that correction lands.
    // Set3d() will not do it when 3D was already on.
    UpdateAddObjectButton();
}

void LayoutPanel::DeleteCurrentPreview() {
    if (wxMessageBox("Are you sure you want to delete the " + currentLayoutGroup + " preview?", "Confirm Delete?", wxICON_QUESTION | wxYES_NO) == wxYES) {
        auto it = xlights->LayoutGroups.find(currentLayoutGroup);
        if (it != xlights->LayoutGroups.end()) {
            xlights->RemovePreviewOption(it->second.get());
            xlights->LayoutGroups.erase(it);
        }
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "LayoutPanel::DeleteCurrentPreview");

        for (size_t i = 0; i < ChoiceLayoutGroups->GetCount(); ++i) {
            if (ChoiceLayoutGroups->GetString(i) == currentLayoutGroup) {
                ChoiceLayoutGroups->Delete(i);
                break;
            }
        }
        // change any existing assignments to this preview to be unassigned
        for (const auto& it : xlights->AllModels) {
            Model* model = it.second;
            if (model->GetLayoutGroup() == currentLayoutGroup) {
                model->SetLayoutGroup("Unassigned");
            }
        }

        SetCurrentLayoutGroup("Default");
        ChoiceLayoutGroups->SetSelection(0);
        UpdateAddObjectButton();
        xlights->SetStoredLayoutGroup(currentLayoutGroup);

        UpdateModelList(true);
        modelPreview->SetDisplay2DBoundingBox(xlights->GetDisplay2DBoundingBox());
        modelPreview->SetDisplay2DGrid(xlights->GetDisplay2DGrid(), xlights->GetDisplay2DGridSpacing());
        modelPreview->SetDisplay2DCenter0(xlights->GetDisplay2DCenter0());
        modelPreview->SetbackgroundImage(GetBackgroundImageForSelectedPreview());
        modelPreview->SetScaleBackgroundImage(GetBackgroundScaledForSelectedPreview());
        modelPreview->SetBackgroundBrightness(GetBackgroundBrightnessForSelectedPreview(), GetBackgroundAlphaForSelectedPreview());
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::DeleteCurrentPreview");
    }
}

void LayoutPanel::RenameCurrentPreview()
{
    wxTextEntryDialog dlg(this, "Change preview name", "Enter the new preview name:", currentLayoutGroup);
    do {
        if (dlg.ShowModal() == wxCANCEL)
            return;
    } while (::Lower(currentLayoutGroup) != ::Lower(dlg.GetValue()) && GetLayoutGroup(dlg.GetValue().ToStdString()) != nullptr);

    for (const auto& it : xlights->AllModels) {
        Model* model = it.second;
        if (model->GetLayoutGroup() == currentLayoutGroup) {
            model->SetLayoutGroup(dlg.GetValue());
        }
    }

    {
        auto node = xlights->LayoutGroups.extract(currentLayoutGroup);
        if (!node.empty()) {
            node.mapped()->SetName(dlg.GetValue());
            node.key() = dlg.GetValue();
            auto* rawGrp = node.mapped().get();
            xlights->LayoutGroups.insert(std::move(node));
            if (rawGrp->GetMenuItem() != nullptr) {
                rawGrp->GetMenuItem()->SetItemLabel(dlg.GetValue());
            }
        }
    }

    for (size_t i = 0; i < ChoiceLayoutGroups->GetCount(); ++i) {
        if (ChoiceLayoutGroups->GetString(i) == currentLayoutGroup) {
            ChoiceLayoutGroups->SetString(i, dlg.GetValue());
            break;
        }
    }

    model_grp_panel->RenamePreviewChoice(currentLayoutGroup, dlg.GetValue().ToStdString());

    currentLayoutGroup = dlg.GetValue();

    SetCurrentLayoutGroup(currentLayoutGroup);
    SwitchChoiceToCurrentLayoutGroup();
    xlights->SetStoredLayoutGroup(currentLayoutGroup);
    UpdateModelList(true);

    modelPreview->SetDisplay2DBoundingBox(xlights->GetDisplay2DBoundingBox());
    modelPreview->SetDisplay2DGrid(xlights->GetDisplay2DGrid(), xlights->GetDisplay2DGridSpacing());
    modelPreview->SetDisplay2DCenter0(xlights->GetDisplay2DCenter0());
    modelPreview->SetbackgroundImage(GetBackgroundImageForSelectedPreview());
    modelPreview->SetScaleBackgroundImage(GetBackgroundScaledForSelectedPreview());
    modelPreview->SetBackgroundBrightness(GetBackgroundBrightnessForSelectedPreview(), GetBackgroundAlphaForSelectedPreview());

    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW |
                                                  OutputModelManager::WORK_RELOAD_PROPERTYGRID |
                                                  OutputModelManager::WORK_RGBEFFECTS_CHANGE, "LayoutPanel::RenameCurrentPreview");
}

void LayoutPanel::DockAndRefresh(bool setModelListHeight) {
    // Shared post-dock sequence used by DockAll() and OnLayoutPaneClose():
    // restore splitter visibility, optionally resize ModelList, commit the layout,
    // then defer sash-minimum enforcement until pending size events have settled.
    UpdateLayoutSplitter();
    if (setModelListHeight) {
        int halfHeight = ModelPanelContainer->GetSize().GetHeight() / 2;
        if (halfHeight < FromDIP(kListHeightFallback)) halfHeight = FromDIP(kListHeightFallback);
        layout_mgr->GetPane("ModelList").BestSize(-1, halfHeight);
    }
    layout_mgr->Update();
    // Defer minimum-size enforcement until after pending size events from
    // SplitVertically / layout_mgr->Update() have been processed.  Do NOT
    // force the sash to the target width — that would leave no room to drag left.
    CallAfter([this]() {
        if (SplitterWindow2->IsSplit()) {
            if (SplitterWindow2->GetSashPosition() < FromDIP(kMinPaneWidth))
                SplitterWindow2->SetSashPosition(FromDIP(kMinPaneWidth));
            SplitterWindow2->SetMinimumPaneSize(FromDIP(kMinPaneWidth));
        }
    });
}

void LayoutPanel::DockAll() {
    if (layout_mgr == nullptr) return;
    // If floating panes were stashed by HideFloatingPanes() (e.g. startup with
    // Layout tab already active, or called from a non-Layout context), restore
    // them now so the loop below sees them as floating+shown and can dock them.
    if (!_savedFloatingPerspective.empty()) {
        RestoreFloatingPanes();
    }
    wxAuiPaneInfoArray& panes = layout_mgr->GetAllPanes();
    bool hasModelList = false;
    bool update = false;
    for (size_t i = 0; i < panes.GetCount(); i++) {
        if (panes[i].IsFloating()) {
            if (panes[i].name == "ModelList") {
                panes[i].Top().Dock();
                hasModelList = true;
            } else {
                panes[i].Center().Dock();
            }
            update = true;
        }
    }
    if (update) {
        DockAndRefresh(hasModelList);
    }
}

void LayoutPanel::ResetToDefaults() {
    if (!_auiInitialized || layout_mgr == nullptr) return;

    // If panes were stashed as floating+hidden by HideFloatingPanes() (tab-switch),
    // restore them first so the AUI manager sees them in their actual floating state
    // before we force-dock them below.
    if (!_savedFloatingPerspective.empty()) {
        layout_mgr->LoadPerspective(ToDisplayScale(_savedFloatingPerspective, this));
        _savedFloatingPerspective.clear();
    }

    // Detach and re-add both panes rather than mutating them in place. wxAuiManager
    // caches each pane's actual dock size once it has been laid out; calling
    // Dock()/Show()/BestSize() on an already-docked pane does not force it to
    // recompute that cached size, so a pane previously dragged to ~0 height would
    // stay collapsed even after this "reset". Re-adding them from scratch mirrors
    // the initial construction in the constructor and guarantees a fresh layout.

    // wxAuiManager keys its dock geometry (dock_size) by (direction, layer, row),
    // not by pane identity — re-adding a pane to the SAME dock cell it was just
    // detached from reuses that cell's existing (still-collapsed) dock_size, so
    // BestSize() below is silently ignored. Committing the detach with Update()
    // first lets wxAUI drop the now-empty dock cells so the re-added panes below
    // land in genuinely fresh cells that must size from BestSize().
    layout_mgr->DetachPane(FirstPanel);
    layout_mgr->DetachPane(SettingsPaneContainer);
    layout_mgr->Update();

    layout_mgr->AddPane(FirstPanel, wxAuiPaneInfo()
        .Name("ModelList")
        .Caption(kListPaneCaption)
        .CaptionVisible(true)
        .GripperTop(true)
        .CloseButton(false)
        .Floatable(true)
        .Dockable(true)
        .TopDockable(true)
        .BottomDockable(true)
        .LeftDockable(false)
        .RightDockable(false)
        .Top().Layer(0).Row(0)
        .BestSize(-1, FromDIP(kListHeightFallback))
        .FloatingSize(FloatingPaneSize())
        .MinSize(FromDIP(wxSize(300, kListPaneMinHeight))));

    layout_mgr->AddPane(SettingsPaneContainer, wxAuiPaneInfo()
        .Name("ModelSettings")
        .Caption("Background Properties")
        .CaptionVisible(true)
        .CloseButton(false)
        .Floatable(true)
        .TopDockable(false)
        .BottomDockable(false)
        .LeftDockable(false)
        .RightDockable(false)
        .Center()
        .FloatingSize(FloatingPaneSize())
        .MinSize(FromDIP(wxSize(0, kPaneMinHeight))));

    // Ensure the left panel is visible in the splitter, then commit the AUI layout.
    // Also discard any saved sash position so the default width is used on the
    // next float/dock cycle (UpdateLayoutSplitter reads _savedSashPos).
    _savedSashPos = -1;
    UpdateLayoutSplitter();
    layout_mgr->Update();

    // The same width as on a first launch with no saved config.
    _defaultSash = true;
    SplitterWindow2->SetSashPosition(LeftPanelDefaultWidth());
    SplitterWindow2->SetMinimumPaneSize(FromDIP(kMinPaneWidth));
    for (wxTreeListCtrl* tree : { TreeListViewModels, TreeListViewGroups }) {
        TreeWidths(tree) = {};
        MeasureTreeColumns(tree);
    }

    // Clear saved state so the defaults persist across restarts.
    auto* config = GetXLightsConfig();
    config->DeleteEntry("LayoutAUIPerspective2");
    config->DeleteEntry("LayoutMainSplitterSashDIP");
    config->DeleteEntry("LayoutMainSplitterSash");
    config->DeleteEntry("LayoutModelSplitterSash");

    // Re-populate the property editor so the Background Properties panel
    // isn't empty after the reset.  Defer via CallAfter so any pending
    // window-resize / sash-minimum events from DockAndRefresh settle first;
    // interacting with the property grid before those events flush can cause
    // re-entrant property changes and a lockup.
    CallAfter([this]() {
        showBackgroundProperties();
    });
}


void LayoutPanel::OnLayoutPaneClose(wxAuiManagerEvent& event) {
    event.Veto();
    wxAuiPaneInfo* pane = event.GetPane();
    if (pane == nullptr) return;
    wxString name = pane->name;
    CallAfter([this, name]() {
        if (layout_mgr == nullptr) return;
        wxAuiPaneInfo& p = layout_mgr->GetPane(name);
        if (!p.IsOk()) return;
        if (name == "ModelList") {
            p.Top().Dock();
        } else {
            p.Center().Dock();
        }
        DockAndRefresh(name == "ModelList");
    });
}

void LayoutPanel::HideFloatingPanes() {
    if (layout_mgr == nullptr) return;
    wxAuiPaneInfoArray& panes = layout_mgr->GetAllPanes();
    bool hasFloating = false;
    for (size_t i = 0; i < panes.GetCount(); i++) {
        if (panes[i].IsFloating() && panes[i].IsShown()) {
            hasFloating = true;
            break;
        }
    }
    if (!hasFloating) return;
    for (size_t i = 0; i < panes.GetCount(); i++) {
        if (panes[i].IsOk() && panes[i].IsFloating() && panes[i].frame != nullptr && panes[i].frame->IsShown()) {
            panes[i].floating_pos = panes[i].frame->GetPosition();
            panes[i].floating_size = panes[i].frame->GetSize();
        }
    }
    _savedFloatingPerspective = WithDisplayScale(layout_mgr->SavePerspective(), this);
    for (size_t i = 0; i < panes.GetCount(); i++) {
        if (panes[i].IsFloating() && panes[i].IsShown()) {
            panes[i].Hide();
        }
    }
    layout_mgr->Update();
}

void LayoutPanel::RestoreFloatingPanes() {
    if (layout_mgr == nullptr || _savedFloatingPerspective.empty()) return;
    layout_mgr->LoadPerspective(ToDisplayScale(_savedFloatingPerspective, this));
    // Reapply pane configuration that LoadPerspective may overwrite via SafeSet(),
    // but preserve the visibility restored from the saved perspective.
    ReapplyPaneAttributes();
    layout_mgr->Update();
    _savedFloatingPerspective.clear();
    UpdateLayoutSplitter();
}

void LayoutPanel::ReapplyPaneAttributes() {
    wxAuiPaneInfo& modelListPane = layout_mgr->GetPane("ModelList");
    if (modelListPane.IsOk()) {
        modelListPane.MinSize(FromDIP(wxSize(300, kListPaneMinHeight))).CaptionVisible(true).Caption(kListPaneCaption).GripperTop(true)
            .Floatable(true).CloseButton(false).TopDockable(true).BottomDockable(true).LeftDockable(false).RightDockable(false);
    }
    wxAuiPaneInfo& modelSettingsPane = layout_mgr->GetPane("ModelSettings");
    if (modelSettingsPane.IsOk()) {
        wxString modelSettingsCaption = modelSettingsPane.caption;
        if (modelSettingsCaption.IsEmpty()) {
            modelSettingsCaption = "Model Settings";
        }
        modelSettingsPane.MinSize(FromDIP(wxSize(0, kPaneMinHeight))).CaptionVisible(true)
            .Caption(modelSettingsCaption)
            .Floatable(true).CloseButton(false).TopDockable(false).BottomDockable(false).LeftDockable(false).RightDockable(false);
    }
}

wxString LayoutPanel::GetLayoutPerspective() {
    if (layout_mgr == nullptr) return "";
    // While another tab is active HideFloatingPanes() has stashed the real
    // arrangement and hidden the floats; that stash is what the user sees on
    // the Layout tab, so it is what a perspective must capture.
    if (!_savedFloatingPerspective.empty()) {
        return _savedFloatingPerspective;
    }
    wxAuiPaneInfoArray& panes = layout_mgr->GetAllPanes();
    for (size_t i = 0; i < panes.GetCount(); i++) {
        if (panes[i].IsOk() && panes[i].IsFloating() && panes[i].frame != nullptr && panes[i].frame->IsShown()) {
            panes[i].floating_pos = panes[i].frame->GetPosition();
            panes[i].floating_size = panes[i].frame->GetSize();
        }
    }
    return WithDisplayScale(layout_mgr->SavePerspective(), this);
}

void LayoutPanel::ApplyLayoutPerspective(const wxString& perspective) {
    if (layout_mgr == nullptr || perspective.empty()) return;

    // The title names what the pane shows now, not what it showed when the
    // perspective was saved.
    const wxString settingsCaption = layout_mgr->GetPane("ModelSettings").caption;
    if (!layout_mgr->LoadPerspective(ToDisplayScale(perspective, this), false)) {
        return;
    }
    layout_mgr->GetPane("ModelSettings").Caption(settingsCaption);
    _savedFloatingPerspective.clear();
    ReapplyPaneAttributes();
    DockPanesOnMissingDisplays();

    wxAuiPaneInfo& modelListPane = layout_mgr->GetPane("ModelList");
    if (modelListPane.IsOk() && !modelListPane.IsShown()) {
        modelListPane.Top().Dock().Show();
    }
    wxAuiPaneInfo& modelSettingsPane = layout_mgr->GetPane("ModelSettings");
    if (modelSettingsPane.IsOk() && !modelSettingsPane.IsShown()) {
        modelSettingsPane.Center().Dock().Show();
    }

    // Stash before Update() rather than after: Update() realizes and shows the
    // floating frames, so hiding them afterwards flashes them over whatever tab
    // is in front (and on macOS they can steal focus on the way past).
    if (!IsShownOnScreen()) {
        HideFloatingPanes();
    }
    layout_mgr->Update();
    UpdateLayoutSplitter();
}

void LayoutPanel::DockPanesOnMissingDisplays() {
    wxAuiPaneInfoArray& panes = layout_mgr->GetAllPanes();
    bool docked = false;
    for (size_t i = 0; i < panes.GetCount(); i++) {
        if (!panes[i].IsOk() || !panes[i].IsFloating()) continue;
        // wxAUI serializes floatx=-1;floaty=-1 for a pane that was marked
        // Float() but never positioned. That is not an off-screen window, and
        // treating it as one force-docks a perfectly good pane.
        if (panes[i].floating_pos == wxDefaultPosition) continue;
        wxRect r(panes[i].floating_pos, panes[i].floating_size);
        if (wxDisplay::GetFromPoint(r.GetTopLeft()) != wxNOT_FOUND ||
            wxDisplay::GetFromPoint(r.GetTopRight()) != wxNOT_FOUND ||
            wxDisplay::GetFromPoint(r.GetBottomLeft()) != wxNOT_FOUND ||
            wxDisplay::GetFromPoint(r.GetBottomRight()) != wxNOT_FOUND) {
            continue;
        }
        if (panes[i].name == "ModelList") {
            panes[i].Top().Dock();
        } else {
            panes[i].Center().Dock();
        }
        docked = true;
    }
    if (docked) {
        xlights->SetStatusText("A saved floating Layout panel was off-screen and has been docked.");
    }
}

wxSize LayoutPanel::FloatingPaneSize() const {
    // Many scaled screens are lower than 1000 DIP. Not all of the height: a pane floats where
    // it was dropped, and its lower edge should still be on the screen.
    return wxSize(FromDIP(600), std::min(FromDIP(1000), wxDisplay(this).GetClientArea().GetHeight() * 3 / 4));
}

int LayoutPanel::LeftPanelDefaultWidth() const
{
    int totalW = SplitterWindow2->GetClientSize().GetWidth();
    return std::max(std::min(FromDIP(kDefaultLeftPanelWidth), totalW / 3), FromDIP(kMinPaneWidth));
}

void LayoutPanel::UpdateLayoutSplitter() {
    if (!_auiInitialized || layout_mgr == nullptr) return;

    // Check if any relevant pane is docked (shown and not floating).
    bool anyDocked = false;
    for (const char* nm : {"ModelList", "ModelSettings"}) {
        wxAuiPaneInfo& p = layout_mgr->GetPane(nm);
        if (p.IsOk() && p.IsShown() && !p.IsFloating()) {
            anyDocked = true;
            break;
        }
    }

    if (!anyDocked) {
        // All panes are floating or hidden — collapse the left panel so the
        // preview canvas expands to fill the full available width.
        if (SplitterWindow2->IsSplit()) {
            _savedSashPos = ToDIP(SplitterWindow2->GetSashPosition());
            SplitterWindow2->SetMinimumPaneSize(0);
            SplitterWindow2->Unsplit(LeftPanel);
            // The GL canvas got a new (larger) size from the sizer but the GL
            // viewport isn't updated until the next paint.  Force a repaint now
            // so the newly-exposed area to the right doesn't stay black.
            if (modelPreview) modelPreview->Refresh();
        }
    } else {
        // Target width: LeftPanelDefaultWidth().  This is where the
        // left panel is placed when (re-)docking.  The hard minimum below is
        // intentionally smaller so the user can drag the sash further left.
        // If the user had previously adjusted the sash, restore their position.
        int targetW = (_savedSashPos >= kMinPaneWidth) ? FromDIP(_savedSashPos) : LeftPanelDefaultWidth();

        if (!SplitterWindow2->IsSplit()) {
            SplitterWindow2->SplitVertically(LeftPanel, PreviewGLPanel, targetW);
        } else {
            int sash = SplitterWindow2->GetSashPosition();
            if (sash < FromDIP(kMinPaneWidth)) {
                SplitterWindow2->SetSashPosition(FromDIP(kMinPaneWidth));
            }
        }
        SplitterWindow2->SetMinimumPaneSize(FromDIP(kMinPaneWidth));
    }
}

// Kept ahead of the early-return below: the notebook page can also change via
// ChangeSelection (which fires no event), so this function - not the page-changed
// handler - is the one reliable funnel for "the active page changed".
void LayoutPanel::UpdateControllerObjectContext() {
    if (modelPreview == nullptr) {
        return;
    }
    const ControllerObjectContext ctx = (CurrentObjectsPage() == ObjectsPage::Controllers)
        ? ControllerObjectContext::LayoutEditorControllerTab
        : ControllerObjectContext::LayoutEditor;
    if (modelPreview->GetControllerObjectContext() == ctx) {
        return;
    }
    modelPreview->SetControllerObjectContext(ctx);
    // The set of visible controller objects just changed.
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW,
                                                 "LayoutPanel::UpdateControllerObjectContext");
}

void LayoutPanel::UpdateSettingsPaneForPage() {
    QueueStartHintsUpdate();
    UpdateControllerObjectContext();
    // The Controllers page also edits view objects, so a left-over selection
    // from the 3D Objects page would still be the target of Delete / align /
    // distribute while a controller box is what is selected on screen.
    if (objects_panel != nullptr && CurrentObjectsPage() != ObjectsPage::Objects) {
        objects_panel->ClearSelectedObject();
    }
    if (layout_mgr == nullptr || controllers_panel == nullptr) {
        return;
    }
    const ObjectsPage page = CurrentObjectsPage();
    if (page == ObjectsPage::Controllers) {
        if (SettingsPaneContainer != nullptr) {
            wxSizer* s = SettingsPaneContainer->GetSizer();
            s->Hide(propertyEditor);
            s->Hide(ModelGroupWindow);
            s->Show(controllerProps);
            SettingsPaneContainer->Layout();
        }
        wxAuiPaneInfo& ms = layout_mgr->GetPane("ModelSettings");
        if (ms.IsOk()) {
            ms.Caption("Controller Properties").Show();
        }
        controllers_panel->UpdateControllerProperties();
        controllers_panel->UpdatePreviewHighlights();
    } else {
        controllers_panel->ClearPreviewHighlights();
        if (selectedBaseObject == nullptr) {
            // nothing selected on the new page — show its global layout /
            // background properties rather than whatever was there before
            showBackgroundProperties();
        } else {
            // If a group or model is selected, show it
            if (page == ObjectsPage::Groups) {
                ShowPropGrid(false); // Shows ModelGroupWindow
            } else {
                ShowPropGrid(true); // Shows propertyEditor
            }
        }
    }
    layout_mgr->Update();
    UpdateLayoutSplitter();
}

void LayoutPanel::ShowPropGrid(bool show) {
    if (CurrentObjectsPage() == ObjectsPage::Controllers) {
        return;
    }

    // HandleSelectionChanged calls this on every reselect, including
    // re-selecting a group right after editing it (see
    // LayoutPanel::ModelGroupUpdated), even though the right pane is
    // already showing. The sizer Hide()/Show() + Layout() below causes a
    // brief visible flash as it reflows, so skip it entirely when the
    // requested state already matches what's on screen.
    wxAuiPaneInfo& ms = layout_mgr->GetPane("ModelSettings");
    if (SettingsPaneContainer != nullptr) {
        // propertyEditor is shared with showBackgroundProperties() (captioned
        // "Background Properties"), so visibility alone can't tell "already
        // showing model properties" apart from "already showing background
        // properties" - compare the caption too, or a reselect right after
        // deselecting leaves the pane captioned for the background.
        bool alreadyInState = show
            ? (propertyEditor->IsShown() && !ModelGroupWindow->IsShown() && !controllerProps->IsShown() && ms.caption == "Model Properties")
            : (ModelGroupWindow->IsShown() && !propertyEditor->IsShown() && !controllerProps->IsShown());
        if (alreadyInState) {
            return;
        }
    }
    if (show) {
        if (SettingsPaneContainer != nullptr) {
            wxSizer* s = SettingsPaneContainer->GetSizer();
            s->Hide(ModelGroupWindow);
            s->Hide(controllerProps);
            s->Show(propertyEditor);
            SettingsPaneContainer->Layout();
        }
        if (ms.IsOk()) {
            ms.Caption("Model Properties").Show();
        }
        mPropGridActive = true;
    } else {
        if (SettingsPaneContainer != nullptr) {
            wxSizer* s = SettingsPaneContainer->GetSizer();
            s->Hide(propertyEditor);
            s->Hide(controllerProps);
            s->Show(ModelGroupWindow);
            SettingsPaneContainer->Layout();
        }
        if (ms.IsOk()) {
            ms.Caption("Model Group Properties").Show();
        }
        mPropGridActive = false;
    }
    layout_mgr->Update();
    UpdateLayoutSplitter();
}

void LayoutPanel::SetCurrentLayoutGroup(const std::string& group)
{
    currentLayoutGroup = group;
    // pGrp must never outlive the LayoutGroup it points at. Leaving the old
    // value in place when the name isn't found kept a freed pointer alive
    // across a show load (LayoutGroups is cleared before Reset() runs) and
    // across DeleteCurrentPreview, which erases the group it was pointing at.
    auto it = xlights->LayoutGroups.find(group);
    pGrp = (it != xlights->LayoutGroups.end()) ? it->second.get() : nullptr;
    modelPreview->SetActiveLayoutGroup(group);
}

void LayoutPanel::OnItemContextMenu(wxTreeListEvent& event)
{
    if (!editing_models) {
        objects_panel->OnItemContextMenu(event);
        return;
    }

    wxMenu mnuContext;

    if (selectedTreeGroups.size() == 0) {
        if (selectedTreeSubModels.size() == 0) {
            if (selectedTreeModels.size() == 1) {
                auto par = ActiveModelTree()->GetItemParent(selectedTreeModels[0]);
                if (par != ActiveModelTree()->GetRootItem()) {
                    mnuContext.Append(ID_MNU_REMOVE_MODEL_FROM_GROUP, "Remove Model From Group");
                    mnuContext.AppendSeparator();
                }
            }
            else 
            if (selectedTreeModels.size() > 1) {
                auto parent = ActiveModelTree()->GetItemParent(selectedTreeModels[0]);
                bool allSameParent = true;
                bool allLocked = true;
                bool allUnlocked = true;
                bool allFromBase = true;
                for (auto &i : selectedTreeModels) {
                    if (parent != ActiveModelTree()->GetItemParent(i)) {
                        allSameParent = false;
                    }

                    ModelTreeData* data = (ModelTreeData*)ActiveModelTree()->GetItemData(i);
                    Model* model = ((data != nullptr) ? data->GetModel() : nullptr);
                    if (model != nullptr) {
                        if (model->IsLocked()) {
                            allUnlocked = false;
                        } else {
                            allLocked = false;
                        }
                        allFromBase = allFromBase && model->IsFromBase();
                    }
                }
                auto lm = mnuContext.Append(ID_PREVIEW_MODEL_LOCK, "Lock Models");
                lm->Enable(!allLocked);
                auto um = mnuContext.Append(ID_PREVIEW_MODEL_UNLOCK, "Unlock Models");
                um->Enable(!allUnlocked);
                auto ul = mnuContext.Append(ID_PREVIEW_MODEL_UNLINKFROMBASE, "Unlink Models from Base Show Folder");
                ul->Enable(allFromBase);
                if (!xlights->GetOutputManager()->GetBaseShowDir().empty()) {
                    mnuContext.Append(ID_PREVIEW_MODEL_PROMOTETOBASE, "Promote Models to Base Show Folder")->Enable(xlights->CanPromoteToBaseShowFolder() && !allFromBase);
                }

                if (allSameParent && parent != ActiveModelTree()->GetRootItem()) {
                    mnuContext.Append(ID_MNU_REMOVE_MODEL_FROM_GROUP, "Remove Models From Group");
                }
                auto dm = mnuContext.Append(ID_MNU_DELETE_MODEL, "Delete Models");
                dm->Enable(!allLocked);

                mnuContext.AppendSeparator();
            }
        } else {
            auto par = ActiveModelTree()->GetItemParent(selectedTreeSubModels[0]);
            if (par != ActiveModelTree()->GetRootItem()) {
                if ((selectedTreeSubModels.size() + selectedTreeModels.size()) == 1) {
                    mnuContext.Append(ID_MNU_REMOVE_MODEL_FROM_GROUP, "Remove Model From Group");
                } else {
                    mnuContext.Append(ID_MNU_REMOVE_MODEL_FROM_GROUP, "Remove Models From Group");
                }
                mnuContext.AppendSeparator();
                if (selectedTreeSubModels.size() == 1) {
                    mnuContext.Append(ID_MNU_EDIT_SUBMODEL_ALIAS, "Add/Edit SubModel Alias");
                    mnuContext.AppendSeparator();
                }
            }
        }
    }

    if (selectedTreeModels.size() == 1 && selectedTreeGroups.size() + selectedTreeSubModels.size() == 0) {
        AddSingleModelOptionsToBaseMenu(mnuContext);
        ModelTreeData* data = (ModelTreeData*)ActiveModelTree()->GetItemData(selectedTreeModels[0]);
        Model* model = ((data != nullptr) ? data->GetModel() : nullptr);
        auto dm = mnuContext.Append(ID_MNU_DELETE_MODEL, "Delete Model");
        if (model != nullptr) {
            dm->Enable(!model->IsLocked());
        }
        // Remove preview 'Create Group' option as it may be confusing with tree list 'Create Group from Selections'
        mnuContext.Remove(ID_PREVIEW_MODEL_CREATEGROUP);
        // Remove preview option 'Add to Existing Group' as it is added with the other group options below
        wxMenuItem* addToExisting = mnuContext.FindItem(ID_MNU_ADD_TO_EXISTING_GROUPS);
        if (addToExisting != nullptr) {
            mnuContext.Remove(ID_MNU_ADD_TO_EXISTING_GROUPS);
        }
        // Remove preview option 'Remove from Existing Groups' as it is added with the other group options below
        wxMenuItem* removeFromExisting = mnuContext.FindItem(ID_MNU_REMOVE_FROM_EXISTING_GROUPS);
        if (removeFromExisting != nullptr) {
            mnuContext.Remove(ID_MNU_REMOVE_FROM_EXISTING_GROUPS);
        }
        // The three removals above can leave the separators either side of that
        // group of options sitting next to each other with nothing between them
        for (size_t i = 1; i < mnuContext.GetMenuItemCount(); ) {
            if (mnuContext.FindItemByPosition(i - 1)->IsSeparator() && mnuContext.FindItemByPosition(i)->IsSeparator()) {
                mnuContext.Destroy(mnuContext.FindItemByPosition(i));
            } else {
                ++i;
            }
        }
        mnuContext.AppendSeparator();
    }

    // add model menu options if only models selected and selected > 1n
    if (selectedTreeModels.size() > 1 && selectedTreeGroups.size() + selectedTreeSubModels.size() == 0) {
        wxMenu* mnuBulkEdit = new wxMenu();
        AddBulkEditOptionsToMenu(mnuBulkEdit);
        mnuBulkEdit->Connect(wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::OnModelsPopup, nullptr, this);

        wxMenu* mnuAlign = new wxMenu();
        AddAlignOptionsToMenu(mnuAlign);
        mnuAlign->Connect(wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::OnModelsPopup, nullptr, this);

        wxMenu* mnuDistribute = new wxMenu();
        AddDistributeOptionsToMenu(mnuDistribute);
        mnuDistribute->Connect(wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::OnModelsPopup, nullptr, this);

        wxMenu* mnuResize = new wxMenu();
        AddResizeOptionsToMenu(mnuResize);
        mnuResize->Connect(wxEVT_MENU, (wxObjectEventFunction)&LayoutPanel::OnModelsPopup, nullptr, this);

        mnuContext.Append(ID_PREVIEW_BULKEDIT, "Bulk Edit", mnuBulkEdit, "");
        mnuContext.Append(ID_PREVIEW_ALIGN, "Align", mnuAlign, "");
        mnuContext.Append(ID_PREVIEW_DISTRIBUTE, "Distribute", mnuDistribute, "");
        mnuContext.Append(ID_PREVIEW_RESIZE, "Resize", mnuResize, "");

        mnuContext.AppendSeparator();
    }

    mnuContext.Append(ID_MNU_ADD_MODEL_GROUP, "Add Empty Group");
    if ((selectedTreeModels.size() + selectedTreeSubModels.size() + selectedTreeGroups.size()) > 0) {
        for (const auto& m : xlights->AllModels) {
            if (m.second->GetDisplayAs() == DisplayAsType::ModelGroup) {
                // adjust label for tree
                mnuContext.Append(ID_MNU_ADD_TO_EXISTING_GROUPS, "Add Selections to Existing Groups");
                break;
            }
        }
        if (selectedTreeModels.size() == 1) {
            mnuContext.Append(ID_MNU_REMOVE_FROM_EXISTING_GROUPS, "Remove from Existing Groups");
        }
        mnuContext.Append(ID_PREVIEW_MODEL_CREATEGROUP, "Create Group from Selections");
    }

    if (selectedTreeModels.size() == 0 && selectedTreeSubModels.size() == 0) {
        if (selectedTreeGroups.size() > 1) {
            mnuContext.Append(ID_MNU_DELETE_MODEL_GROUP, "Delete Groups");
        }

        if (selectedTreeGroups.size() == 1) {
            ModelTreeData* data = (ModelTreeData*)ActiveModelTree()->GetItemData(selectedTreeGroups[0]);
            Model* model = ((data != nullptr) ? data->GetModel() : nullptr);
            mnuContext.Append(ID_MNU_DELETE_MODEL_GROUP, "Delete Group");
            mnuContext.Append(ID_MNU_RENAME_MODEL_GROUP, "Rename Group")->Enable(!model->IsFromBase());
            mnuContext.Append(ID_MNU_CLONE_MODEL_GROUP, "Clone Group");
            auto ul = mnuContext.Append(ID_PREVIEW_MODEL_UNLINKFROMBASE, "Unlink Group from Base Show Folder");
            ul->Enable(model->IsFromBase());
            if (!xlights->GetOutputManager()->GetBaseShowDir().empty()) {
                mnuContext.Append(ID_PREVIEW_MODEL_PROMOTETOBASE, "Promote Group to Base Show Folder")->Enable(xlights->CanPromoteToBaseShowFolder() && !model->IsFromBase());
            }
        }
    }

    mnuContext.Append(ID_MNU_DELETE_EMPTY_MODEL_GROUPS, "Delete Empty Groups");

    mnuContext.Append(ID_MNU_DELETE_ALL_ALIASES, "Delete All Aliases");

    if (selectedTreeGroups.size() > 1) {
        mnuContext.AppendSeparator();
        mnuContext.Append(ID_MNU_BULKEDIT_GROUP_TAGCOLOR, "Bulk Edit Tag Color");
        mnuContext.Append(ID_MNU_BULKEDIT_GROUP_PREVIEW, "Bulk Edit Preview");
    }

    bool foundInvalid = false;
    bool foundOverlapping = false;

    if (selectedTreeModels.size() == 1 && selectedTreeSubModels.size() == 0 && selectedTreeGroups.size() == 0) {
        ModelTreeData* data = (ModelTreeData*)ActiveModelTree()->GetItemData(selectedTreeModels[0]);
        Model* model = ((data != nullptr) ? data->GetModel() : nullptr);
        if (model) {
            if (!model->CouldComputeStartChannel || !model->IsValidStartChannelString()) {
                mnuContext.Append(ID_MNU_MAKESCVALID, "Make Start Channel Valid");
                foundInvalid = true;
            }
            if (xlights->AllModels.IsModelOverlapping(model)) {
                foundOverlapping = true;
                mnuContext.Append(ID_MNU_MAKESCVALID, "Make Start Channel Not Overlapping");
            }
        }
    }

    if (!foundOverlapping && !foundInvalid) { // no point looking again if we already know we have an issue
        for (const auto& it : xlights->AllModels) {
            if (it.second->GetDisplayAs() != DisplayAsType::ModelGroup) {
                if (!foundInvalid && (!it.second->CouldComputeStartChannel || !it.second->IsValidStartChannelString())) {
                    foundInvalid = true;
                    if (foundOverlapping) break;
                }
                if (!foundOverlapping && xlights->AllModels.IsModelOverlapping(it.second)) {
                    foundOverlapping = true;
                    if (foundInvalid) break;
                }
            }
        }
    }

    if (foundInvalid) {
        mnuContext.Append(ID_MNU_MAKEALLSCVALID, "Make All Start Channels Valid");
    }
    if (foundOverlapping) {
        mnuContext.Append(ID_MNU_MAKEALLSCNOTOVERLAPPING, "Make All Start Channels Not Overlapping");
    }

    // Model Set actions (Link as Set / add / remove / manage), same as the
    // preview right-click. Only for a plain model selection - not groups or
    // submodels, which Sets don't operate on. The "Set" submenu self-binds to
    // OnPreviewModelPopup; the top-level "Link as Set..." is routed below in
    // OnModelsPopup.
    if (selectedTreeModels.size() >= 1 && (selectedTreeGroups.size() + selectedTreeSubModels.size()) == 0) {
        AddModelSetOptionsToMenu(mnuContext);
    }

    mnuContext.Connect(wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&LayoutPanel::OnModelsPopup, nullptr, this);
    PopupMenu(&mnuContext);
}

void LayoutPanel::ClearViewObjects()
{
    if (objects_panel != nullptr) {
        objects_panel->ClearObjects();
    }
    // Called as the whole show is torn down, so the selection goes whether it is a
    // model or an object; never dereference it here, the models may already be freed.
    selectedBaseObject = nullptr;
    highlightedBaseObject = nullptr;
    last_highlight = nullptr;
    last_selection = nullptr;
}

void LayoutPanel::OnSelectionChanged(wxTreeListEvent& event)
{
    if (_ignoreTreeSelection) {
        // The code changing the selection deals with it itself, once.
        return;
    }
    if (editing_models) {
        HandleSelectionChanged();
    } else {
        // As in HandleSelectionChanged: deleting items from a frozen tree still
        // fires this, for items whose objects may already be gone.
        wxWindow* tree = dynamic_cast<wxWindow*>(event.GetEventObject());
        if (tree != nullptr && tree->IsFrozen()) {
            return;
        }
        UnSelectAllModels(false);
        ViewObject* view_object = nullptr;
        bool show_prop_grid = objects_panel->OnSelectionChanged(event, &view_object, currentLayoutGroup);
        SelectViewObject(view_object, false);
        ShowPropGrid(show_prop_grid);
        selectedBaseObject = view_object;
    }
}

std::string LayoutPanel::GetSelectionToolTip() {
    const int mSize = selectedTreeModels.size();
    const int gSize = selectedTreeGroups.size();
    const int smSize = selectedTreeSubModels.size();
    std::string tooltip;
    if (mSize + smSize + gSize > 1) {
        tooltip = wxString::Format("Selected Items:\n -Groups: %d\n -Models: %d\n -SubModels: %d\n\nTotal Nodes: %d", gSize, mSize, smSize, calculateNodeCountOfSelected());
    } else if (gSize == 1) {
        Model* model = GetModelFromTreeItem(selectedTreeGroups[0]);
        if (model != nullptr && model->IsFromBase()) {
            tooltip = "From Base Show Folder";
        } else {
            tooltip = wxString::Format("Total Nodes in Group: %d", calculateNodeCountOfSelected());
        }
    } else if (mSize == 1) {
        Model* model = GetModelFromTreeItem(selectedTreeModels[0]);
        if (model != nullptr) {
            tooltip = xlights->GetChannelToControllerMapping(model->GetNumberFromChannelString(model->ModelStartChannel)) + "Nodes: " + wxString::Format("%d", (int)model->GetNodeCount()).ToStdString();
            if (model->IsFromBase()) {
                tooltip += "\nFrom Base Show Folder";
            }
        }
        if (selectedBaseObject != nullptr && selectedBaseObject->GetBaseObjectScreenLocation().hasX2()) {
            const TwoPointScreenLocation& screenLoc = dynamic_cast<const TwoPointScreenLocation&>(selectedBaseObject->GetBaseObjectScreenLocation());
            switch (screenLoc.GetFlipDirection()) {
            case TwoPointScreenLocation::FlipDirection::LeftRight:
                if (!tooltip.empty()) {
                    tooltip += "\n";
                }
                tooltip += "Warning: Model is perhaps flipped left to right.";
                break;
            case TwoPointScreenLocation::FlipDirection::TopBottom:
                if (!tooltip.empty()) {
                    tooltip += "\n";
                }
                tooltip += "Warning: Model is perhaps flipped top to bottom.";
                break;
            case TwoPointScreenLocation::FlipDirection::None:
                break;
            }
        }
    }
    return tooltip;
}

void LayoutPanel::HandleSelectionChanged() {

    

    // Even when Tree is Frozen which happens during full refresh this event is still fired on DeleteItem()/DeleteItems()
    // and randomly causes crash when model is nullptr, so bail when Frozen.  Also make sure tooltip is empty and property
    // grid is shown so background props show after full refresh when nothing is selected.
    if (ActiveModelTree()->IsFrozen()) {
        //ShowPropGrid(true);
        showBackgroundProperties();
        SetToolTipForTreeList(ActiveModelTree(), "");
        return;
    }

    wxStopWatch sw;

    // Undo can delete or replace the selected model and then re-select, and the
    // resulting selection-changed event arrives after the old object is gone, so
    // the cached pointer has to be validated before it is cast - see
    // IsSelectedBaseObjectValid.
    if (selectedBaseObject != nullptr && !IsSelectedBaseObjectValid()) {
        spdlog::warn("LayoutPanel::HandleSelectionChanged: selectedBaseObject was stale; clearing cached selection.");
        selectedBaseObject = nullptr;
        highlightedBaseObject = nullptr;
        _propertyAdapter.reset();
    }

    BaseObject* lastSelectedBaseObject = selectedBaseObject;
    Model* lastSelectedModel = dynamic_cast<Model*>(lastSelectedBaseObject);
    wxTreeListItems selectedItems;
    ActiveModelTree()->GetSelections(selectedItems);

    UnSelectAllModels(false);
    if (CurrentObjectsPage() == ObjectsPage::Controllers) {
        resetPropertyGrid();
    } else {
        propertyEditor->Freeze();
        clearPropGrid(); // filled for the new selection below
        propertyEditor->Thaw();
    }

    if (sw.Time() > 500)
        spdlog::debug("        LayoutPanel::HandleSelectionChanged after reset of property grid {}ms", sw.Time());

    if (selectedItems.size() > 0) {
        bool isPrimary = false;
        if (selectedItems.size() == 1) {
            isPrimary = true;
        }

        for (const auto& item : selectedItems) {
            Model* model = GetModelFromTreeItem(item);
            if (model != nullptr) {
                // The tree hands back models that have already been freed: the selection-changed
                // event is queued before a delete/refresh and delivered after it, so the item data
                // still points at the old Model. Skip that item rather than writing through the
                // stale pointer. Only Linux used to bail here; the same crash arrives on macOS and
                // Windows, which merely logged or asserted and then crashed anyway.
                if (!xlights->AllModels.IsModelValid(model)) {
                    spdlog::error("LayoutPanel::HandleSelectionChanged ignoring a selected tree item holding a stale model pointer.");
                    continue;
                }
                if (model->GetDisplayAs() == DisplayAsType::ModelGroup) {
                    selectedTreeGroups.push_back(item);
                    SetTreeGroupModelsSelected(item, model, isPrimary);
                } else if (model->GetDisplayAs() == DisplayAsType::SubModel) {
                    selectedTreeSubModels.push_back(item);
                    SetTreeSubModelSelected(model, isPrimary);
                } else {
                    selectedTreeModels.push_back(item);
                    if (model == lastSelectedModel || lastSelectedBaseObject == nullptr || isPrimary) {
                        selectedPrimaryTreeItem = item;
                        SetTreeModelSelected(model, true);
                    } else {
                        SetTreeModelSelected(model, false);
                    }
                }
            }
        }
        if (sw.Time() > 500)
            spdlog::debug("        LayoutPanel::HandleSelectionChanged after select in tree {}ms", sw.Time());

        // if we still don't have a primary model selected then force one if we can
        if (selectedPrimaryTreeItem == nullptr) {
            if (selectedTreeModels.size() > 0) {
                Model* model = GetModelFromTreeItem(selectedTreeModels[0]);
                if (model != nullptr) {
                    SetTreeModelSelected(model, true);
                    selectedPrimaryTreeItem = selectedTreeModels[0];
                }
            } else if (selectedTreeSubModels.size() > 0) {
                Model* model = GetModelFromTreeItem(selectedTreeSubModels[0]);
                if (model != nullptr) {
                    SetTreeSubModelSelected(model, true);
                }
            } else if (selectedTreeGroups.size() > 0 && selectedBaseObject == nullptr) {
                Model* model = GetModelFromTreeItem(selectedTreeGroups[0]);
                if (model != nullptr) {
                    SetTreeGroupModelsSelected(selectedTreeGroups[0], model, true);
                }
            }
        }

        if (sw.Time() > 500)
            spdlog::debug("        LayoutPanel::HandleSelectionChanged after force select {}ms", sw.Time());

        // determine which panel and tooltip to show if any
        int mSize = selectedTreeModels.size();
        int gSize = selectedTreeGroups.size();
        int smSize = selectedTreeSubModels.size();
        int totalSelections = mSize + smSize + gSize;

        if (totalSelections > 1) {
            showBackgroundProperties();
        } else if (gSize == 1) {
            Model* model = GetModelFromTreeItem(selectedTreeGroups[0]);
            ShowPropGrid(false);
            // The tree text is a display label (it can differ from the stored name), so
            // look the group up by the model the tree item already resolved to.
            model_grp_panel->UpdatePanel(model != nullptr ? model->GetName() : std::string());
            model_grp_panel->Show();
        } else if (smSize == 1) {
            Model* subModel = GetModelFromTreeItem(selectedTreeSubModels[0]);
            if (subModel != nullptr) {
                SetupPropGrid(subModel);
                ShowPropGrid(true);
            } else {
                showBackgroundProperties();
            }
        } else if (mSize == 1) {
            Model* model = GetModelFromTreeItem(selectedTreeModels[0]);
            if (model == nullptr) {
                spdlog::critical("LayoutPanel::HandleSelectionChanged Model was selected and now is null, this should not have happened.");
            }
            SetupPropGrid(model);
            ShowPropGrid(true);
        } else {
            spdlog::critical("LayoutPanel::HandleSelectionChanged No models selected after processing, this should not have happen, when we started there were {} selections.", selectedItems.size());
            showBackgroundProperties();
        }

        SetToolTipForTreeList(ActiveModelTree(), GetSelectionToolTip());

        if (sw.Time() > 500)
            spdlog::debug("        LayoutPanel::HandleSelectionChanged after tooltip {}ms", sw.Time());

        // removing below or Keyboard Cut/Copy/Paste/etc will not fire when making selections in preview
        // #ifndef LINUX
        // ActiveModelTree()->SetFocus();
        // #endif

        // Nothing above is guaranteed to have latched a selection: every tree item can
        // resolve to a null or stale model, in which case UnSelectAllModels' nulling of
        // selectedBaseObject at the top of this function still stands.
        if (selectedBaseObject != nullptr) {
            auto pos = selectedBaseObject->GetBaseObjectScreenLocation().GetWorldPosition();
            if (Is3d()) {
                xlights->SetStatusText(wxString::Format("x=%.2f y=%.2f z=%.2f %s", pos.x, pos.y, pos.z, selectedBaseObject->GetDimension()));
            } else {
                xlights->SetStatusText(wxString::Format("x=%.2f y=%.2f", pos.x, pos.y));
            }
        } else {
            xlights->SetStatusText("");
        }

        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::HandleSelectionChanged");

    } else {
        selectedBaseObject = nullptr;
        UnSelectAllModels(false);
        showBackgroundProperties();
        SetToolTipForTreeList(ActiveModelTree(), "");
        xlights->SetStatusText("");
    }

    if (sw.Time() > 500)
        spdlog::debug("        LayoutPanel::HandleSelectionChanged took {}ms", sw.Time());
}

void LayoutPanel::ModelGroupUpdated(ModelGroup *grp) {

    if (grp == nullptr) return;

    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW |
                                                  OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                                                  OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "LayoutPanel::ModelGroupUpdated", nullptr, nullptr, grp->GetName());

    // RefreshGroupTreeNode only touches grp's own children, so (unlike the
    // UpdateModelList(true, ...) fallback) it never deselects the tree -
    // github issue #7049's full-rebuild hazard (a stale selection surviving
    // onto the wrong row) doesn't apply when nothing but this one node's
    // children were torn down and rebuilt.
    UnSelectAllModels(false); // while the previews still have the models that are leaving them
    std::vector<Model*> models;
    UpdatePreviewModels(models);
    // The preview and the Models list also show the members that belong to another preview.
    if (models != xlights->PreviewModels || !RefreshGroupTreeNode(grp)) {
        models.clear();
        UpdateModelList(true, models);
    }

    // Reselecting the group re-enters HandleSelectionChanged ->
    // ModelGroupPanel::UpdatePanel(), which is what makes OnButtonUpClick/
    // Down/AddToModelGroup/RemoveFromModelGroup's
    // _lastFirstSelectedModel(InGroup)Index actually get used to restore the
    // moved/added/removed model's own selection. Needed whether or not the
    // tree was fully rebuilt above (UpdateModelList(true,...) explicitly
    // deselects both trees, so the full-rebuild path needs it to restore the
    // group's own selection too; RefreshGroupTreeNode doesn't touch selection,
    // but the ModelGroupPanel reselect is still required either way).
    wxTreeListItems selected;
    ActiveModelTree()->GetSelections(selected);
    if (selected.size() == 1 && GetModelFromTreeItem(selected[0]) == grp) {
        // This may be its row inside another group: selecting its own row as
        // well would make it two items, and close the group panel.
        PlatformHandleSelectionChanged();
        return;
    }
    if (!selected.empty()) {
        // some platforms keep the selection by row, and rows have come or gone
        _ignoreTreeSelection = true;
        ActiveModelTree()->UnselectAll();
        _ignoreTreeSelection = false;
    }
    SelectModelInTree(grp);
}

CopyPasteBaseObject::CopyPasteBaseObject() {
}

CopyPasteBaseObject::CopyPasteBaseObject(const std::string& in)
{
    // check it looks like xml ... to stop parser errors
    wxString xml = in;
    if (!xml.StartsWith("<?xml") || (!xml.Contains("<model ") && !xml.Contains("<view_object "))) {
        // not valid
        return;
    }

	if (xml.Contains("<view_object ")) {
		_viewObject = true;
	}

    _xmlDoc = std::make_shared<pugi::xml_document>();
    pugi::xml_parse_result result = _xmlDoc->load_string(in.c_str());

    if (!result || !_xmlDoc->document_element()) {
        // not valid
        _xmlDoc.reset();
        return;
    }

    _ok = true;
}

void CopyPasteBaseObject::SetBaseObject(BaseObject* model)
{
    _xmlDoc.reset();
    _ok = false;
    if (model != nullptr) {
        _xmlDoc = std::make_shared<pugi::xml_document>();
        XmlSerializingVisitor visitor{ _xmlDoc.get() };
        model->Accept(visitor);

        if (_xmlDoc->document_element()) {
            _ok = true;
        } else {
            _xmlDoc.reset();
        }
    }
}

std::string CopyPasteBaseObject::Serialise() const
{
    if (!_xmlDoc) {
        return "";
    } else {
        std::ostringstream stream;
        _xmlDoc->save(stream);
        return stream.str();
    }
}

void LayoutPanel::OnCheckBox_3DClick(wxCommandEvent& event)
{
    is_3d = CheckBox_3D->GetValue();

    modelPreview->Set3D(is_3d);
    if (is_3d) {
        if (selectedBaseObject != nullptr) {
            selectionLatched = true;
            highlightedBaseObject = selectedBaseObject;
            selectedBaseObject->GetBaseObjectScreenLocation().SetActiveHandleToCentre();
        } else {
            UnSelectAllModels();
        }
	    Notebook_Objects->AddPage(PanelObjects, _("3D Objects"), false);
    } else {
        editing_models = true;
        Model *m = dynamic_cast<Model*>(selectedBaseObject);
        if (m == nullptr) {
            UnSelectAllModels();
        }
        int objPage = FindNotebookPage(ObjectsPage::Objects);
        if (objPage >= 0) Notebook_Objects->RemovePage(objPage);
    }
    UpdateAddObjectButton();

    auto* config = GetXLightsConfig();
    config->Write("LayoutMode3D", is_3d);
    wxString s = xlights->GetXmlSetting("LayoutMode3D", "");
    wxString nv = is_3d ? "1" : "0";
    if (s != nv) {
        xlights->SetXmlSetting("LayoutMode3D", nv);
        xlights->UnsavedRgbEffectsChanges = true;
    }
    Refresh();
}

bool LayoutPanel::HandleLayoutKeyBinding(wxKeyEvent& event) {
    

    auto k = event.GetKeyCode();

    if ((event.ControlDown() || event.CmdDown()) && event.ShiftDown() && k == 'F') { // consume ctrl+shift+F and ctrl+F keybinding and observe the next key press
        ctrlshiftFPressed = true;
        return true;
    } else if ((event.ControlDown() || event.CmdDown()) && k == 'F') {
        ctrlFPressed = true;
        return true;
    }

    if (k == WXK_SHIFT || k == WXK_CONTROL || k == WXK_ALT)
        return false;

    if ((!event.ControlDown() && !event.CmdDown() && !event.AltDown()) ||
        (k == 'A' && (event.ControlDown() || event.CmdDown()) && !event.AltDown())) {
        // Let Control + A through
        // Just a regular key ... If current focus is a control then we need to not process this
        if (dynamic_cast<wxControl*>(event.GetEventObject()) != nullptr &&
            (k < 128 || k == WXK_NUMPAD_END || k == WXK_NUMPAD_HOME || k == WXK_NUMPAD_INSERT || k == WXK_HOME || k == WXK_END || k == WXK_NUMPAD_SUBTRACT || k == WXK_NUMPAD_DECIMAL)) {
            return false;
        }
    }

    if ((ctrlFPressed || ctrlshiftFPressed) && wxIsalpha(k)) {
        wxTreeListItems currentItems;
        ActiveModelTree()->GetSelections(currentItems);

        if (currentItems.empty()) return false;

        wxChar letter = event.GetUnicodeKey();
        if (!wxIsalpha(letter)) return false;

        // Submodels are only added to the list when needed, so add those that could match.
        auto getNextItem = [&](wxTreeListItem item) {
            auto* data = ctrlshiftFPressed ? dynamic_cast<ModelTreeData*>(ActiveModelTree()->GetItemData(item)) : nullptr;
            if (data != nullptr && !data->IsSubModel() && xlights->AllModels.IsModelValid(data->HeldModel())) {
                for (const Model* sm : data->HeldModel()->GetSubModels()) {
                    if (wxToupper(wxString(TreeModelName(sm, false)).GetChar(0)) == wxToupper(letter)) {
                        AddSubModelRows(ActiveModelTree(), item);
                        break;
                    }
                }
            }
            return ActiveModelTree()->GetNextItem(item);
        };

        auto selectFound = [this](wxTreeListItem item) {
            _ignoreTreeSelection = true;
            ActiveModelTree()->UnselectAll();
            ActiveModelTree()->Select(item);
            _ignoreTreeSelection = false;
            ActiveModelTree()->EnsureVisible(item);
            HandleSelectionChanged();
        };

        wxTreeListItem startItem = currentItems[0]; // the last one found, unless something else was selected since
        wxTreeListItem nextItem = getNextItem(startItem);
        bool found = false;

        while (nextItem.IsOk() && !found) {
            if (ActiveModelTree()->GetItemParent(nextItem) == ActiveModelTree()->GetRootItem() || ctrlshiftFPressed) {
                wxString itemName = ActiveModelTree()->GetItemText(nextItem, 0);
                if (wxToupper(itemName.GetChar(0)) == wxToupper(letter)) {
                    selectFound(nextItem);
                    found = true;
                    break;
                }
            }
            nextItem = getNextItem(nextItem);
        }
        if (!found) {       // If not found, wrap around to start
            nextItem = ActiveModelTree()->GetFirstItem();
            while (nextItem.IsOk() && nextItem != startItem && !found) {
                if (ActiveModelTree()->GetItemParent(nextItem) == ActiveModelTree()->GetRootItem() || ctrlshiftFPressed) {
                    wxString itemName = ActiveModelTree()->GetItemText(nextItem, 0);
                    if (wxToupper(itemName.GetChar(0)) == wxToupper(letter)) {
                        selectFound(nextItem);
                        break;
                    }
                }
                nextItem = getNextItem(nextItem);
            }
        }
        ctrlFPressed = ctrlshiftFPressed = false;
        return true;
    }

    // Handle other keybindings
    auto binding = xlights->GetMainSequencer()->keyBindings.Find(event, KBSCOPE::Layout);
    if (binding != nullptr) {
        std::string type = binding->GetType();
        const bool viewOnly = type == "WIRING_VIEW" || type == "EXPORT_MODEL_CAD" || type == "EXPORT_LAYOUT_DXF" ||
                              type == "NODE_LAYOUT" || type == "SELECT_ALL_MODELS" || type == "ZOOM_TO_SELECTION";
        if (!viewOnly && xlights->RefuseIfLayoutLocked(this)) {
            return true;
        }
        if (type == "LOCK_MODEL") {
            LockSelectedModels(true);
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW |
                                                          OutputModelManager::WORK_RELOAD_PROPERTYGRID, "LayoutPanel::HandleLayoutKey::LOCK_MODEL");
        } else if (type == "UNLOCK_MODEL") {
            LockSelectedModels(false);
            xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW |
                                                          OutputModelManager::WORK_RELOAD_PROPERTYGRID, "LayoutPanel::HandleLayoutKey::UNLOCK_MODEL");
        } else if (type == "GROUP_MODELS") {
            CreateModelGroupFromSelected();
        } else if (type == "WIRING_VIEW") {
            ShowWiring();
        } else if (type == "EXPORT_MODEL_CAD") {
            ExportModelAsCAD();
        } else if (type == "EXPORT_LAYOUT_DXF") {
            ExportLayoutDXF();
        } else if (type == "NODE_LAYOUT") {
            ShowNodeLayout();
        } else if (type == "MODEL_SUBMODELS") {
            EditSubmodels();
        } else if (type == "MODEL_FACES") {
            EditFaces();
        } else if (type == "MODEL_STATES") {
            EditStates();
        } else if (type == "MODEL_MODELDATA") {
            EditModelData();
        } else if (type == "SAVE_LAYOUT") {
            SaveEffects();
            xlights->SaveNetworksFile();
        } else if (type == "MODEL_ALIGN_TOP") {
            PreviewModelAlignTops();
        } else if (type == "MODEL_ALIGN_BOTTOM") {
            PreviewModelAlignBottoms();
        } else if (type == "MODEL_ALIGN_LEFT") {
            PreviewModelAlignLeft();
        } else if (type == "MODEL_ALIGN_RIGHT") {
            PreviewModelAlignRight();
        } else if (type == "MODEL_ALIGN_CENTER_VERT") {
            PreviewModelAlignVCenter();
        } else if (type == "MODEL_ALIGN_CENTER_HORIZ") {
            PreviewModelAlignHCenter();
        } else if (type == "MODEL_ALIGN_BACKS") {
            PreviewModelAlignBacks();
        } else if (type == "MODEL_ALIGN_FRONTS") {
            PreviewModelAlignFronts();
        } else if (type == "MODEL_ALIGN_GROUND") {
            PreviewModelAlignWithGround();
        } else if (type == "MODEL_DISTRIBUTE_HORIZ") {
            PreviewModelHDistribute();
        } else if (type == "SELECT_ALL_MODELS") {
            SelectAllModels();
        } else if (type == "ZOOM_TO_SELECTION") {
            ZoomToSelection();
        } else if (type == "MODEL_DISTRIBUTE_VERT") {
            PreviewModelVDistribute();
        } else if (type == "MODEL_FLIP_VERT") {
            PreviewModelFlipV();
        } else if (type == "MODEL_FLIP_HORIZ") {
            PreviewModelFlipH();
        } else {
            spdlog::warn("Keybinding '{}' not recognised.", (const char*)type.c_str());
            wxASSERT(false);
            return false;
        }
        event.StopPropagation();
        return true;
    }

    return xlights->HandleAllKeyBinding(event);
}

int LayoutPanel::FindNotebookPage(ObjectsPage page) const {
    const wxWindow* want = nullptr;
    switch (page) {
    case ObjectsPage::Models: want = PanelModels; break;
    case ObjectsPage::Groups: want = PanelGroups; break;
    case ObjectsPage::Controllers: want = PanelControllers; break;
    case ObjectsPage::Objects: want = PanelObjects; break;
    case ObjectsPage::Unknown: return -1;
    }
    if (want == nullptr) return -1;
    for (size_t i = 0; i < Notebook_Objects->GetPageCount(); i++) {
        if (Notebook_Objects->GetPage(i) == want) return (int)i;
    }
    return -1;
}

LayoutPanel::ObjectsPage LayoutPanel::CurrentObjectsPage() const {
    if (Notebook_Objects == nullptr) return ObjectsPage::Unknown;
    int sel = Notebook_Objects->GetSelection();
    if (sel < 0) return ObjectsPage::Unknown;
    const wxWindow* w = Notebook_Objects->GetPage(sel);
    if (w == PanelModels) return ObjectsPage::Models;
    if (w == PanelGroups) return ObjectsPage::Groups;
    if (w == PanelControllers) return ObjectsPage::Controllers;
    if (w == PanelObjects) return ObjectsPage::Objects;
    return ObjectsPage::Unknown;
}

bool LayoutPanel::IsControllersPageActive() const {
    return CurrentObjectsPage() == ObjectsPage::Controllers;
}

// Which view objects the preview will let you grab on the active page.
// Both pages edit view objects (editing_models is false for each), so without
// this the Controllers page would happily drag a Terrain or Gridlines object
// and the 3D Objects page would drag controller boxes it does not list.
bool LayoutPanel::IsObjectEditable(const ViewObject* view_object) const {
    if (view_object == nullptr) {
        return false;
    }
    const auto* co = dynamic_cast<const ControllerObject*>(view_object);
    if (CurrentObjectsPage() != ObjectsPage::Controllers) {
        return co == nullptr;
    }
    // Only controller objects, and only ones actually being drawn - an
    // invisible or orphaned box must not be grabbable.
    return co != nullptr && modelPreview != nullptr &&
           modelPreview->ShouldDrawViewObject(co);
}

wxTreeListCtrl* LayoutPanel::ActiveModelTree() const {
    if (TreeListViewGroups != nullptr && CurrentObjectsPage() == ObjectsPage::Groups) {
        return TreeListViewGroups;
    }
    return TreeListViewModels;
}

void LayoutPanel::OnNotebook_ObjectsPageChanged(wxNotebookEvent& event)
{
    if (TreeListViewModels == nullptr) {
        return;
    }
    const ObjectsPage page = CurrentObjectsPage();
    if (page != ObjectsPage::Controllers) {
        // "Models not on Controller" highlight only makes sense on the Controllers page.
        for (auto m : modelPreview->GetModels()) {
            m->NotOnController = false;
        }
    }
    // The Controllers page edits view objects too - controller placement boxes.
    // IsObjectEditable() keeps each page to its own subset of AllObjects.
    editing_models = (page != ObjectsPage::Objects && page != ObjectsPage::Controllers);
    if (page == ObjectsPage::Models || page == ObjectsPage::Groups) {
        HandleSelectionChanged();
    } else {
#ifdef __WXOSX__
        UnSelectAllModels();
#else
        UnSelectAllModelsInTree();
#endif
        if (page == ObjectsPage::Controllers) {
            xlights->RefreshControllerStatusNow();
        }
    }
    UpdateSettingsPaneForPage();
}

bool LayoutPanel::IsNewModel(Model* m) const
{
    // if nullptr is passed then it is true if the new model pointer is valid
    if (m == nullptr) return _newModel != nullptr;

    return m == _newModel;
}

//Calculate the total node count of selected items in the panel. Handles calculations of models, submodels and groups
int LayoutPanel::calculateNodeCountOfSelected()
{
    int totalNodeCount = 0;
    std::vector<Model*> modelsProcessed;
    //We can break the selected groups into their components for processing. GetSelectedModelsForEdit already does this, even though we aren't editing. We can reuse that logic. This gives us all models, so I want to split this back up into models and submodels
    std::vector<Model*> selectedModels;
    std::vector<Model*> selectedSubModels;
    
    for (const auto& item : selectedTreeSubModels){
        ModelTreeData *submodelData = (ModelTreeData*)ActiveModelTree()->GetItemData(item);
        Model* subModel = ((submodelData != nullptr) ? submodelData->GetModel() : nullptr);
        if( subModel )
            selectedSubModels.push_back(subModel);
    }
    
    //Now parse the group elements into their perspective groups for processing
    std::vector<Model*> sgModels = GetSelectedModelsForEdit(true);
    for (const auto& item : sgModels){
        if (item->GetDisplayAs() == DisplayAsType::SubModel) {
            selectedSubModels.push_back(item);
        } else {
            selectedModels.push_back(item);
        }
    }
    
    //Process the core models first. Save their pointer addresses for use in submodel and group processing
    for (const auto& model : selectedModels) {
        //If any of this models submodels are already counted, we shouldn't count the nodes from that submodel twice
        if (model != nullptr) {
            if(std::find(modelsProcessed.begin(), modelsProcessed.end(), model) == modelsProcessed.end()){
                totalNodeCount += model->GetNodeCount();
                modelsProcessed.push_back(model);
            }
        }
    }
    // Now process submodels. Submodels might already be counted from the above parent models, so dont process a submodel if it's parent is already processed and accounted for.
    for (const auto& subModel : selectedSubModels) {
        Model* parent_info = dynamic_cast<SubModel*>(subModel)->GetParent();
        if (subModel != nullptr) {
            //if this submodel is already in the count, dont do it
            if(std::find(modelsProcessed.begin(), modelsProcessed.end(), parent_info) == modelsProcessed.end()
               && std::find(modelsProcessed.begin(), modelsProcessed.end(), subModel) == modelsProcessed.end()
               )
            {
                totalNodeCount += subModel->GetNodeCount();
                modelsProcessed.push_back(subModel);
            }
        }
    }
    
    return totalNodeCount;
}

void LayoutPanel::OnModelFilterCancelBtn(wxCommandEvent& event) {
    ModelFilterCtrl->ChangeValue("");
    ApplyModelFilter();
}

void LayoutPanel::OnModelFilterTextChanged(wxCommandEvent& event) {
    ApplyModelFilter();
}

void LayoutPanel::ApplyModelFilter() {
    _modelFilterDelay.Stop();
    ApplyTreeFilter(TreeListViewModels, ModelFilterCtrl->GetValue().Trim());
}

void LayoutPanel::OnGroupFilterCancelBtn(wxCommandEvent& event) {
    GroupFilterCtrl->ChangeValue("");
    ApplyGroupFilter();
}

void LayoutPanel::OnGroupFilterTextChanged(wxCommandEvent& event) {
    ApplyGroupFilter();
}

void LayoutPanel::ApplyGroupFilter() {
    _groupFilterDelay.Stop();
    ApplyTreeFilter(TreeListViewGroups, GroupFilterCtrl->GetValue().Trim());
}

// Rebuilds one tree for a new filter. Unlike UpdateModelList(true) it leaves the
// other tree and the preview alone and keeps the selection, so it is quick
// enough to run while the user types.
void LayoutPanel::ApplyTreeFilter(wxTreeListCtrl* tree, const wxString& text) {
    const bool isGroups = (tree == TreeListViewGroups);
    wxString& filterString = isGroups ? _groupFilterString : _filterString;
    wxFilterQuery& filterQuery = isGroups ? _groupFilterQuery : _filterQuery;
    TreeFilterState& state = isGroups ? _groupTreeFilterState : _modelTreeFilterState;

    const wxFilterQuery newQuery(text);
    bool changed = false;
    std::set<Model*> validModels;
    for (const auto& it : xlights->AllModels) {
        Model* model = it.second;
        validModels.insert(model);
        if ((model->GetDisplayAs() == DisplayAsType::ModelGroup) == isGroups &&
            MatchesFilter(model, filterString, filterQuery) != MatchesFilter(model, text, newQuery)) {
            changed = true;
        }
    }

    std::vector<std::list<std::string>> selection;
    if (tree == ActiveModelTree()) {
        selection = GetSelectedTreeModelPaths();
        selection.insert(selection.end(), _selectionHiddenByFilter.begin(), _selectionHiddenByFilter.end());
    }
    if (filterString.IsEmpty()) {
        state.rowsInView = LayoutUtils::GetTreeRowsInView(tree);
        state.selection = selection;
    }
    filterString = text;
    filterQuery = newQuery;
    if (!changed) {
        return;
    }

    std::list<std::string> expanded;
    for (wxTreeListItem item = tree->GetFirstChild(tree->GetRootItem()); item.IsOk(); item = tree->GetNextSibling(item)) {
        if (tree->IsExpanded(item)) {
            expanded.push_back(tree->GetItemText(item));
        }
    }
    expanded.splice(expanded.end(), state.hiddenExpanded);

    _ignoreTreeSelection = true;
    wxDataViewModel* internalModel = isGroups ? TreeListGroupsInternalModel : TreeListMiewInternalModel;
    TreeSortState sortState;
    FreezeTreeListView(tree, internalModel, sortState);
    tree->UnselectAll();
    tree->DeleteAllItems();
    std::list<wxTreeListItem> toExpand;
    if (isGroups) {
        AddGroupsToTree(expanded, toExpand);
    } else {
        // PreviewModels can still hold a model that was deleted since the last UpdateModelList().
        std::vector<Model*> models;
        for (Model* model : xlights->PreviewModels) {
            if (validModels.count(model) != 0) {
                models.push_back(model);
            }
        }
        AddModelsToTree(models, expanded, toExpand);
    }
    ThawTreeListView(tree, internalModel, toExpand, sortState);
    RefreshCollabBadges();

    if (!text.IsEmpty()) {
        state.hiddenExpanded = expanded;
        for (wxTreeListItem item = tree->GetFirstChild(tree->GetRootItem()); item.IsOk(); item = tree->GetNextSibling(item)) {
            state.hiddenExpanded.remove(tree->GetItemText(item).ToStdString());
        }
    }

    wxTreeListItem firstSelected;
    std::vector<std::list<std::string>> hidden;
    for (const auto& path : selection) {
        wxTreeListItem item = tree->GetRootItem();
        for (const auto& name : path) {
            if (item.IsOk()) item = GetTreeItemBranch(item, name);
        }
        if (!item.IsOk()) {
            hidden.push_back(path);
            continue;
        }
        tree->Select(item);
        if (!firstSelected.IsOk()) {
            firstSelected = item;
            if (selectedBaseObject == nullptr) {
                HandleSelectionChanged(); // makes this one the primary selection
            }
        }
    }
    _ignoreTreeSelection = false;

    if (!selection.empty()) {
        // The lists of selected tree items still name the deleted rows.
        HandleSelectionChanged();
        _selectionHiddenByFilter = std::move(hidden);
    }
    if (text.IsEmpty()) {
        LayoutUtils::ShowTreeRows(tree, state.rowsInView);
    }
    const bool sameSelection = std::is_permutation(selection.begin(), selection.end(), state.selection.begin(), state.selection.end());
    if (firstSelected.IsOk() && (!text.IsEmpty() || !sameSelection)) {
        tree->EnsureVisible(firstSelected);
    }
}

bool LayoutPanel::MatchesFilter(Model* model, const wxString& filterString, const wxFilterQuery& query) {
    if (filterString.IsEmpty()) return true;
    return query.Matches(model->GetName());
}

bool LayoutPanel::ModelMatchesFilter(Model* model) const {
    if (ModelFilterCtrl == nullptr) return true;
    return MatchesFilter(model, _filterString, _filterQuery);
}

bool LayoutPanel::GroupMatchesFilter(Model* model) const {
    if (GroupFilterCtrl == nullptr) return true;
    return MatchesFilter(model, _groupFilterString, _groupFilterQuery);
}


bool LayoutPanel::IsLayoutEditInProgress() const
{
    return m_dragging || m_moving_handle || m_creating_bound_rect || m_polyline_active || _newModel != nullptr || m_dragSession != nullptr ||
           IsFinalizingModel();
}

std::vector<BaseObject*> LayoutPanel::GetSelectedLayoutObjects() const
{
    std::vector<BaseObject*> out;
    for (const auto& it : xlights->AllModels) {
        Model* m = it.second;
        if (m == nullptr) {
            continue;
        }
        if (m->Selected() || m->GroupSelected()) {
            out.push_back(m);
        }
        for (auto* sm : m->GetSubModels()) {
            if (sm->Selected() || sm->GroupSelected()) {
                out.push_back(sm);
            }
        }
    }
    for (const auto& it : xlights->AllObjects) {
        if (it.second != nullptr && it.second->Selected()) {
            out.push_back(it.second);
        }
    }
    return out;
}

std::string LayoutPanel::CollabReadOnlyReason(const BaseObject* obj) const
{
    const CollabLayoutOverlay* overlay = CollabLayoutOverlay::Current();
    if (overlay == nullptr || obj == nullptr || overlay->locks.empty()) {
        return {};
    }
    const CollabLayoutOverlay::Lock* lock = overlay->LockOf(obj);
    if (lock == nullptr) {
        // A submodel, face or state is edited with its model.
        if (auto* sm = dynamic_cast<const SubModel*>(obj)) {
            lock = overlay->LockOf(sm->GetParent());
        }
    }
    return lock != nullptr ? lock->text : std::string();
}

void LayoutPanel::UpdateCollabBadges(wxTreeListCtrl* tree)
{
    // _collabBadged: the items that showed a lock before this call.
    const CollabLayoutOverlay* overlay = CollabLayoutOverlay::Current();
    const bool anyLocks = overlay != nullptr && !overlay->locks.empty();
    if (tree == nullptr || _collabLockIcon < 0) {
        return;
    }
    if (!anyLocks && _collabBadged.empty()) {
        tree->UnsetToolTip();
        return;
    }
    wxString tip;
    for (wxTreeListItem item = tree->GetFirstItem(); item.IsOk(); item = tree->GetNextItem(item)) {
        auto* data = dynamic_cast<ModelTreeData*>(tree->GetItemData(item));
        if (data == nullptr || data->IsSubModel() || !xlights->AllModels.IsModelValid(data->HeldModel())) {
            continue;
        }
        Model* model = data->HeldModel();
        const CollabLayoutOverlay::Lock* lock = anyLocks ? overlay->LockOf(model) : nullptr;
        if (lock != nullptr) {
            tree->SetItemImage(item, _collabLockIcon, _collabLockIcon);
            if (tip.Find(wxString::FromUTF8(lock->text)) == wxNOT_FOUND) {
                tip += (tip.empty() ? "" : "\n") + wxString::FromUTF8(lock->text);
            }
        } else if (_collabBadged.count(CollabLayoutOverlay::KeyOf(model)) > 0) {
            const std::string type = DisplayAsTypeToString(model->GetDisplayAs());
            tree->SetItemImage(item, LayoutUtils::GetModelTreeIcon(type, LayoutUtils::GroupMode::Closed),
                               LayoutUtils::GetModelTreeIcon(type, LayoutUtils::GroupMode::Opened));
        }
    }
    if (tip.empty()) {
        tree->UnsetToolTip();
    } else {
        tree->SetToolTip(tip);
    }
}

void LayoutPanel::RefreshCollabBadges()
{
    UpdateCollabBadges(TreeListViewModels);
    UpdateCollabBadges(TreeListViewGroups);
    _collabBadged.clear();
    if (const CollabLayoutOverlay* overlay = CollabLayoutOverlay::Current()) {
        for (const auto& [key, lock] : overlay->locks) {
            _collabBadged.insert(key);
        }
    }
}

void LayoutPanel::UpdateCollabPresence()
{
    RefreshCollabBadges();
    // The property grid follows the selected object's lock.
    BaseObject* sel = IsSelectedBaseObjectValid() ? selectedBaseObject : nullptr;
    const std::string why = CollabReadOnlyReason(sel);
    if (why != _collabReadOnlyShown && !xlights->IsLayoutLocked()) {
        _collabReadOnlyShown = why;
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_PROPERTYGRID, "LayoutPanel::UpdateCollabPresence");
    }
    xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::UpdateCollabPresence");
}

std::optional<std::string> LayoutPanel::ReleaseSelectionFor(const std::function<bool(const std::string&)>& touched)
{
    auto hit = [&](const BaseObject* o) {
        if (o == nullptr) {
            return false;
        }
        if (touched(CollabLayoutOverlay::KeyOf(o)) || touched(o->GetName())) {
            return true;
        }
        if (auto* sm = dynamic_cast<const SubModel*>(o)) {
            return touched(CollabLayoutOverlay::KeyOf(sm->GetParent())) || touched(sm->GetParent()->GetName());
        }
        return false;
    };
    BaseObject* primary = IsSelectedBaseObjectValid() ? selectedBaseObject : nullptr;
    bool affected = (selectedBaseObject != nullptr && primary == nullptr) || hit(primary);
    if (!affected && highlightedBaseObject != nullptr) {
        // The hovered object is only compared by address: it may already be stale.
        for (const auto& it : xlights->AllModels) {
            if (it.second == highlightedBaseObject) {
                affected = hit(it.second);
            }
        }
        for (const auto& it : xlights->AllObjects) {
            if (it.second == highlightedBaseObject) {
                affected = hit(it.second);
            }
        }
    }
    if (!affected) {
        for (BaseObject* o : GetSelectedLayoutObjects()) {
            if (hit(o)) {
                affected = true;
                break;
            }
        }
    }
    if (!affected) {
        return std::nullopt;
    }
    std::string key = primary != nullptr ? CollabLayoutOverlay::KeyOf(primary) : std::string();
    UnSelectAllModels();
    return key;
}

void LayoutPanel::ReselectLayoutObject(const std::string& key)
{
    if (key.empty()) {
        return;
    }
    // By name, through the queued work: the trees still hold the replaced objects
    // until its reload, which would also clear a selection made here.
    auto reselect = [this](const BaseObject* o) {
        xlights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::ReselectLayoutObject",
                                                      nullptr, nullptr, o->GetName());
    };
    for (const auto& it : xlights->AllModels) {
        if (it.second != nullptr && CollabLayoutOverlay::KeyOf(it.second) == key) {
            reselect(it.second);
            return;
        }
    }
    for (const auto& it : xlights->AllObjects) {
        if (it.second != nullptr && CollabLayoutOverlay::KeyOf(it.second) == key) {
            reselect(it.second);
            return;
        }
    }
}
