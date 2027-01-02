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
#include <wx/brush.h>
#include <wx/numdlg.h>
#include <wx/confbase.h>

#include "RowHeading.h"
#include "CollabOverlay.h"
#include "app-shell/Collaboration.h"
#include "xLightsVersion.h"
#include "shared/utils/BitmapCache.h"
#include "settings/XLightsConfigAdapter.h"
#include "models/ModelGroup.h"
#include "sequencer/SelectTimingsDialog.h"
#include "models/SubModel.h"
#include "MainSequencer.h"
#include "EffectsGrid.h"
#include "color/ColorManager.h"
#include "render/SequenceElements.h"
#include "render/CommandExecutor.h"
#include "render/SequenceElementCommands.h"
#include "render/SongStructureManager.h"
#include "media/AudioManager.h"
#include "media/OnsetDetector.h"
#include "media/TempoDetector.h"
#include "media/ChordDetector.h"
#include "xLightsMain.h"
#include "effects/EffectManager.h"
#include "effects/RenderableEffect.h"
#include "xLightsApp.h"
#include "sequencer/NewTimingDialog.h"
#include "sequencer/VAMPPluginDialog.h"
#include "UtilFunctions.h"
#include "graphics/opengl/xlGLCanvas.h"
#include "sequencer/MetronomeLabelDialog.h"

#include <log.h>
#include "shared/utils/wxUtilities.h"
#include "sequencer/LyricsDialog.h"
#include "LRCLIBSearchDialog.h"
#include "LyricLanguageMenu.h"
#include "lyrics/LyricBreakdown.h"
#include "TimeLine.h"
#include "TimingDialogLayout.h"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#define ICON_SPACE FromDIP(25)
#define EFFECT_NOTICE_WIDTH FromDIP(4)

static float ComputeRHFontSize();
static void SetFontPixelSize(wxFont& font, float f, const wxWindow* window);
static bool IsLaterModelLayer(const Row_Information_Struct* rowInfo);
static wxString LaterLayerText(const Row_Information_Struct* rowInfo);

BEGIN_EVENT_TABLE(RowHeading, wxWindow)
EVT_LEFT_DOWN(RowHeading::mouseLeftDown)
EVT_LEFT_UP(RowHeading::mouseLeftUp)
EVT_RIGHT_DOWN(RowHeading::rightClick)
EVT_LEFT_DCLICK(RowHeading::leftDoubleClick)
EVT_ENTER_WINDOW(RowHeading::mouseEnter)
EVT_LEAVE_WINDOW(RowHeading::mouseLeave)
EVT_MOTION(RowHeading::mouseMove)
EVT_MOUSEWHEEL(RowHeading::mouseWheelMoved)
EVT_MOUSE_CAPTURE_LOST(RowHeading::OnLostMouseCapture)
EVT_PAINT(RowHeading::render)
END_EVENT_TABLE()

// Dialog for selecting subdivision options
class SubdivisionOptionsDialog : public wxDialog
{
public:
    SubdivisionOptionsDialog(wxWindow* parent)
        : wxDialog(parent, wxID_ANY, "Generate Subdivided Timing Tracks", wxDefaultPosition, wxDefaultSize)
    {
        auto* page = new wxPanel(this);
        auto newCheck = [page](const wxString& label, bool checked) {
            auto* check = new wxCheckBox(page, wxID_ANY, label);
            check->SetValue(checked);
            return check;
        };
        m_check_half = newCheck("1/2: two marks from each mark", true);
        m_check_third = newCheck("1/3: three marks from each mark", true);
        m_check_quarter = newCheck("1/4: four marks from each mark", true);
        m_check_sixth = newCheck("1/6: six marks from each mark", true);
        m_check_eighth = newCheck("1/8: eight marks from each mark", true);
        m_check_double = newCheck("2x: every two marks become one", false);
        m_check_quadruple = newCheck("4x: every four marks become one", false);
        m_check_octuple = newCheck("8x: every eight marks become one", false);

        auto* selectAllBtn = new wxButton(page, wxID_ANY, "Select All");
        auto* selectNoneBtn = new wxButton(page, wxID_ANY, "Select None");
        selectAllBtn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { CheckAll(true); });
        selectNoneBtn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { CheckAll(false); });
        auto* selectionButtonSizer = new wxBoxSizer(wxHORIZONTAL);
        selectionButtonSizer->Add(selectAllBtn, 0, wxRIGHT, FromDIP(8));
        selectionButtonSizer->Add(selectNoneBtn);

        PreferencesLayout layout(page);
        layout.AddText("Each choice makes a new timing track. This track stays as it is.");
        layout.AddHeading("Split the marks");
        for (auto* check : { m_check_half, m_check_third, m_check_quarter, m_check_sixth, m_check_eighth }) {
            layout.AddCheckBox(check);
        }
        layout.AddHeading("Combine the marks");
        for (auto* check : { m_check_double, m_check_quadruple, m_check_octuple }) {
            layout.AddCheckBox(check);
        }
        layout.AddWide(selectionButtonSizer);
        layout.Finish();
        TimingDialogLayout::AddButtons(this, page, "Generate");
        Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& event) {
            const auto checks = Checks();
            event.Enable(std::any_of(checks.begin(), checks.end(), [](wxCheckBox* check) { return check->GetValue(); }));
        }, wxID_OK);
        CenterOnParent();
    }

    bool GetHalfSelected() const { return m_check_half->GetValue(); }
    bool GetThirdSelected() const { return m_check_third->GetValue(); }
    bool GetQuarterSelected() const { return m_check_quarter->GetValue(); }
    bool GetSixthSelected() const { return m_check_sixth->GetValue(); }
    bool GetEighthSelected() const { return m_check_eighth->GetValue(); }
    bool GetDoubleSelected() const { return m_check_double->GetValue(); }
    bool GetQuadrupleSelected() const { return m_check_quadruple->GetValue(); }
    bool GetOctupleSelected() const { return m_check_octuple->GetValue(); }

private:
    std::vector<wxCheckBox*> Checks() const {
        return { m_check_half, m_check_third, m_check_quarter, m_check_sixth, m_check_eighth, m_check_double, m_check_quadruple, m_check_octuple };
    }
    void CheckAll(bool checked) {
        for (auto* check : Checks()) {
            check->SetValue(checked);
        }
    }

    wxCheckBox* m_check_half;
    wxCheckBox* m_check_third;
    wxCheckBox* m_check_quarter;
    wxCheckBox* m_check_sixth;
    wxCheckBox* m_check_eighth;
    wxCheckBox* m_check_double;
    wxCheckBox* m_check_quadruple;
    wxCheckBox* m_check_octuple;
};

// Menu constants
const long RowHeading::ID_ROW_MNU_INSERT_LAYER_ABOVE = wxNewId();
const long RowHeading::ID_ROW_MNU_INSERT_LAYER_BELOW = wxNewId();
const long RowHeading::ID_ROW_MNU_INSERT_LAYERS_BELOW = wxNewId();
const long RowHeading::ID_ROW_MNU_DELETE_LAYER = wxNewId();
const long RowHeading::ID_ROW_MNU_DELETE_LAYERS = wxNewId();
const long RowHeading::ID_ROW_MNU_DELETE_UNUSEDLAYERS = wxNewId();
const long RowHeading::ID_ROW_MNU_LAYER = wxNewId();
const long RowHeading::ID_ROW_MNU_PLAY_MODEL = wxNewId();
const long RowHeading::ID_ROW_MNU_EXPORT_MODEL_SELECTED_EFFECTS = wxNewId();
const long RowHeading::ID_ROW_MNU_EXPORT_RENDERED_MODEL_SELECTED_EFFECTS = wxNewId();
const long RowHeading::ID_ROW_MNU_EXPORT_MODEL = wxNewId();
const long RowHeading::ID_ROW_MNU_EXPORT_RENDERED_MODEL = wxNewId();
const long RowHeading::ID_ROW_MNU_EDIT_DISPLAY_ELEMENTS = wxNewId();
const long RowHeading::ID_ROW_MNU_TOGGLE_STRANDS = wxNewId();
const long RowHeading::ID_ROW_MNU_SHOW_EFFECTS = wxNewId();
const long RowHeading::ID_ROW_MNU_COLLAPSEALLMODELS = wxNewId();
const long RowHeading::ID_ROW_MNU_COLLAPSEALLLAYERS = wxNewId();
const long RowHeading::ID_ROW_MNU_TOGGLE_NODES = wxNewId();
const long RowHeading::ID_ROW_MNU_CONVERT_TO_EFFECTS = wxNewId();
const long RowHeading::ID_ROW_MNU_CREATE_TIMING_FROM_EFFECTS = wxNewId();
const long RowHeading::ID_ROW_MNU_PROMOTE_EFFECTS = wxNewId();
const long RowHeading::ID_ROW_MNU_CUT_ROW = wxNewId();
const long RowHeading::ID_ROW_MNU_CUT_MODEL = wxNewId();
const long RowHeading::ID_ROW_MNU_COPY_ROW = wxNewId();
const long RowHeading::ID_ROW_MNU_COPY_MODEL = wxNewId();
const long RowHeading::ID_ROW_MNU_COPY_MODEL_INCL_SUBMODELS = wxNewId();
const long RowHeading::ID_ROW_MNU_COPY_MODEL_TO_MODELS = wxNewId();
const long RowHeading::ID_ROW_MNU_PASTE_ROW = wxNewId();
const long RowHeading::ID_ROW_MNU_PASTE_MODEL = wxNewId();
const long RowHeading::ID_ROW_MNU_RENDERENABLE_MODEL = wxNewId();
const long RowHeading::ID_ROW_MNU_RENDERDISABLE_MODEL = wxNewId();
const long RowHeading::ID_ROW_MNU_DELETE_ROW_EFFECTS = wxNewId();
const long RowHeading::ID_ROW_MNU_DELETE_MODEL_EFFECTS = wxNewId();
const long RowHeading::ID_ROW_MNU_DELETE_MODEL_SUBMODEL_EFFECTS = wxNewId();
const long RowHeading::ID_ROW_MNU_DELETE_MODEL_STRAND_EFFECTS = wxNewId();
const long RowHeading::ID_ROW_MNU_DELETE_MODEL_NODE_EFFECTS = wxNewId();
const long RowHeading::ID_ROW_MNU_SELECT_ROW_EFFECTS = wxNewId();
const long RowHeading::ID_ROW_MNU_SELECT_MODEL_EFFECTS = wxNewId();
const long RowHeading::ID_ROW_MNU_SELECT_MODEL_EFFECTS_INCL_SUBMODELS = wxNewId();
const long RowHeading::ID_ROW_MNU_SELECT_TIMING_EFFECTS = wxNewId();
const long RowHeading::ID_ROW_MNU_ADD_TIMING_TRACK_ALL_VIEWS = wxNewId();
const long RowHeading::ID_ROW_MNU_MODEL_CONVERTTOPERMODEL = wxNewId();
const long RowHeading::ID_ROW_MNU_ROW_CONVERTTOPERMODEL = wxNewId();
const long RowHeading::ID_ROW_MNU_RENDERENABLE_ALL = wxNewId();

// Timing Track popup menu
const long RowHeading::ID_ROW_MNU_ADD_TIMING_TRACK = wxNewId();
const long RowHeading::ID_ROW_MNU_RENAME_TIMING_TRACK = wxNewId();
const long RowHeading::ID_ROW_MNU_DELETE_TIMING_TRACK = wxNewId();
const long RowHeading::ID_ROW_MNU_IMPORT_TIMING_TRACK = wxNewId();
const long RowHeading::ID_ROW_MNU_EXPORT_TIMING_TRACK = wxNewId();
const long RowHeading::ID_ROW_MNU_UNFIX_TIMING_TRACK = wxNewId();
const long RowHeading::ID_ROW_MNU_IMPORT_NOTES = wxNewId();
const long RowHeading::ID_ROW_MNU_IMPORT_LYRICS = wxNewId();
const long RowHeading::ID_ROW_MNU_SEARCH_LYRICS_ONLINE = wxNewId();
const long RowHeading::ID_ROW_MNU_AI_LYRICS = wxNewId();
const long RowHeading::ID_ROW_MNU_BREAKDOWN_TIMING_PHRASES = wxNewId();
const long RowHeading::ID_ROW_MNU_BREAKDOWN_TIMING_WORDS = wxNewId();
const long RowHeading::ID_ROW_MNU_REMOVE_TIMING_WORDS = wxNewId();
const long RowHeading::ID_ROW_MNU_REMOVE_TIMING_PHONEMES = wxNewId();
const long RowHeading::ID_ROW_MNU_REMOVE_TIMING_WORDS_PHONEMES = wxNewId();
const long RowHeading::ID_ROW_MNU_HIDEALLTIMING = wxNewId();
const long RowHeading::ID_ROW_MNU_FOLDTIMING = wxNewId();
const long RowHeading::ID_ROW_MNU_SHOWALLTIMING = wxNewId();
const long RowHeading::ID_ROW_MNU_GENERATE_SUBDIVIDED_TRACKS = wxNewId();
const long RowHeading::ID_ROW_MNU_GENERATE_FROM_ONSETS = wxNewId();
const long RowHeading::ID_ROW_MNU_GENERATE_FROM_TEMPO = wxNewId();
const long RowHeading::ID_ROW_MNU_GENERATE_FROM_CHORDS = wxNewId();
const long RowHeading::ID_ROW_MNU_CREATE_SONG_REGIONS = wxNewId();
const long RowHeading::ID_ROW_MNU_SETLAYERNAME = wxNewId();
const long RowHeading::ID_ROW_MNU_HIDE_UNUSED_SUBMODELS = wxNewId();
const long RowHeading::ID_ROW_MNU_SHOW_ALL_SUBMODELS = wxNewId();

int DEFAULT_ROW_HEADING_HEIGHT = 22;

RowHeading::RowHeading(MainSequencer* parent, wxWindowID id, const wxPoint &pos, const wxSize &size,
                       long style, const wxString &name):
                       wxWindow((wxWindow*)parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxFULL_REPAINT_ON_RESIZE)
{
    
    spdlog::debug("                Creating RowHeading");

    DOUBLE_BUFFER(this);

    papagayo_icon = BitmapCache::GetPapgayoIcon();
    papagayox_icon = BitmapCache::GetPapgayoXIcon();
    model_group_icon = BitmapCache::GetModelGroupIcon();
    fppCommand_icon = BitmapCache::GetFPPIcon();
    fppEffect_icon = BitmapCache::GetFPPIcon();
    
    mCanPaste = false;

    CallAfter(&RowHeading::LoadWidth);
    Bind(wxEVT_DPI_CHANGED, [this](wxDPIChangedEvent& event) {
        event.Skip();
        // wx rescales the last width instead, and the rounding would add up from move to move
        SetMinSize(wxSize(FromDIP(_rowHeadingWidth), -1));
    });
    _scrollTimer.Bind(wxEVT_TIMER, &RowHeading::OnScrollTimer, this);
}

RowHeading::~RowHeading()
{
}

void RowHeading::ProcessTooltip(wxMouseEvent& event)
{
    int mSelectedRow = event.GetY() / DEFAULT_ROW_HEADING_HEIGHT;
    if (mSelectedRow < (int)mSequenceElements->GetVisibleRowInformationSize()) {
        auto* rowInfo = mSequenceElements->GetVisibleRowInformation(mSelectedRow);
        Element* e = rowInfo ? rowInfo->element : nullptr;
        if (e != nullptr) {
            const bool laterLayer = IsLaterModelLayer(rowInfo);
            wxString label = laterLayer ? GetRowName(rowInfo) + LaterLayerText(rowInfo) : GetRowLabel(rowInfo);
            label.Trim(); // as in render()

            // wxClientDC is going to be deprecated and removed as it cannot draw onto the
            // screen from all ports (example: wayland).  However, it can be used
            // at this point to query text metrics until they can introduce a replacement.
            // https://github.com/wxWidgets/wxWidgets/issues/12486
            wxClientDC dc(this);
            wxFont font = dc.GetFont();
            SetFontPixelSize(font, ComputeRHFontSize(), this);
            dc.SetFont(font);
            wxSize size = dc.GetTextExtent(label);

            const int rightSpace = SpaceRightOfLabel(dc, rowInfo, xLightsApp::GetFrame()->AllModels[e->GetModelName()]);
            wxString tip;
            if (laterLayer || size.x > getWidth() - DEFAULT_ROW_HEADING_MARGIN - rowInfo->nestDepth * FromDIP(8) - rightSpace) {
                tip = label;
            }
            if (e->GetType() == ElementType::ELEMENT_TYPE_MODEL) {
                if (!tip.empty()) tip += "\n";
                tip += "Double-click: show/hide submodels\nShift+double-click: show/hide submodels and strands";
            }
            if (GetToolTipText() != tip) {
                SetToolTip(tip);
            }
        }
        else {
            SetToolTip("");
        }
    }
    else {
        SetToolTip("");
    }
}

void RowHeading::mouseEnter(wxMouseEvent& event)
{
    mouseMove(event);
}

void RowHeading::mouseLeave(wxMouseEvent& event)
{
    SetToolTip("");
}

void RowHeading::OnScrollTimer(wxTimerEvent&)
{
    if (!_rowDragging) {
        _scrollTimer.Stop();
        return;
    }
    MainSequencer* ms = static_cast<MainSequencer*>(GetParent());
    if (IsDraggingTimingRow()) {
        ms->ScrollTimingRows(_scrollDir);
        ComputeRowDragTarget(_lastDragY);
        Refresh(false);
        return;
    }
    int cur = mSequenceElements->GetFirstVisibleModelRow();
    int maxRow = mSequenceElements->GetTotalNumberOfModelRows() - mSequenceElements->GetMaxModelsDisplayed();
    int next = std::clamp(cur + _scrollDir, 0, std::max(0, maxRow));
    bool scrolled = (next != cur);
    if (scrolled) {
        int scroll = mSequenceElements->SetFirstVisibleModelRow(next);
        ms->PanelEffectGrid->ScrollBy(scroll);
        ms->UpdateEffectGridVerticalScrollBar();
    }
    ComputeRowDragTarget(_lastDragY);
    if (!scrolled) Refresh(false);
}

bool RowHeading::IsDraggingTimingRow() const
{
    Element* e = _rowDragSourceIdx < 0 ? nullptr : mSequenceElements->GetElement(_rowDragSourceIdx, mSequenceElements->GetCurrentView());
    return e != nullptr && e->GetType() == ElementType::ELEMENT_TYPE_TIMING;
}

bool RowHeading::CanMoveTimingDivider() const
{
    return mSequenceElements->GetTotalNumberOfTimingRows() > 1 && !mSequenceElements->GetTimingRowsFolded();
}

bool RowHeading::IsOnTimingDivider(int y) const
{
    const int rows = mSequenceElements->GetNumberOfTimingRows();
    return CanMoveTimingDivider() && std::abs(y - rows * DEFAULT_ROW_HEADING_HEIGHT) <= FromDIP(3);
}

void RowHeading::TimingRowsChanged(const SequenceElements::TimingRowsChange& change)
{
    mSelectedRow = change.VisibleRow(mSelectedRow);
}

void RowHeading::ComputeRowDragTarget(int cursorY)
{
    int view = mSequenceElements->GetCurrentView();
    int visCount = (int)mSequenceElements->GetVisibleRowInformationSize();
    int elemCount = (int)mSequenceElements->GetElementCount(view);
    // Below the last timing row shown there can be more tracks before the models
    const bool timing = IsDraggingTimingRow();
    if (timing) {
        visCount = std::min(visCount, mSequenceElements->GetNumberOfTimingRows());
    }

    struct TopLevelBlock { int viewIdx; int blockStartY; int blockEndY; };
    std::vector<TopLevelBlock> blocks;
    for (int r = 0; r < visCount; ++r) {
        auto* ri = mSequenceElements->GetVisibleRowInformation(r);
        if (timing && mSequenceElements->GetFullTimingRow(r) != mSequenceElements->GetFirstVisibleTimingRow() + r) {
            // the active track, kept in view away from its place
            if (!blocks.empty()) blocks.back().blockEndY = r * DEFAULT_ROW_HEADING_HEIGHT;
            continue;
        }
        if (ri && ri->layerIndex == 0 && ri->strandIndex < 0 && ri->nodeIndex < 0 && !ri->submodel) {
            int idx = mSequenceElements->GetElementIndex(ri->element->GetFullName(), view);
            if (idx < 0) continue;
            if (!blocks.empty()) blocks.back().blockEndY = r * DEFAULT_ROW_HEADING_HEIGHT;
            blocks.push_back({idx, r * DEFAULT_ROW_HEADING_HEIGHT, visCount * DEFAULT_ROW_HEADING_HEIGHT});
        }
    }

    if (timing && blocks.empty()) {
        _rowDragTargetBefore = -1; // no other track to drop it between
        _rowDragIndicatorY = -1;
        return;
    }
    _rowDragTargetBefore = elemCount;
    _rowDragIndicatorY = visCount * DEFAULT_ROW_HEADING_HEIGHT;
    for (const auto& b : blocks) {
        if (cursorY < (b.blockStartY + b.blockEndY) / 2) {
            _rowDragTargetBefore = b.viewIdx;
            _rowDragIndicatorY = b.blockStartY;
            break;
        }
        _rowDragTargetBefore = b.viewIdx + 1;
        _rowDragIndicatorY = b.blockEndY;
    }
}

void RowHeading::SetWidth(int w)
{
    auto minSize = GetMinSize();
    w = std::max(w, FromDIP(_minRowHeadingWidth));
    if (minSize.GetWidth() != w) {
        SetMinSize(wxSize(w, -1));
        GetParent()->Layout();
    }
}

void RowHeading::LoadWidth()
{
    auto* config = GetXLightsConfig();
    if (!config->Read("xLightsRowHeaderWidthDIP", &_rowHeadingWidth)) {
        // 2026.24 and older kept the width in pixels of the screen.
        _rowHeadingWidth = std::max(_minRowHeadingWidth, ToDIP((int)config->ReadLong("xLightsRowHeaderWidth", 0)));
        config->Write("xLightsRowHeaderWidthDIP", _rowHeadingWidth);
    }
    SetWidth(FromDIP(_rowHeadingWidth));
}

void RowHeading::mouseMove(wxMouseEvent& event)
{
    if (_rowDragging) {
        int cursorY = std::max(0, event.GetY());
        _lastDragY = cursorY;
        ComputeRowDragTarget(cursorY);

        int h = GetSize().GetHeight();
        int zone = FromDIP(40);
        if (IsDraggingTimingRow()) {
            h = mSequenceElements->GetNumberOfTimingRows() * DEFAULT_ROW_HEADING_HEIGHT;
            zone = std::min(zone, DEFAULT_ROW_HEADING_HEIGHT / 2);
        }
        if (cursorY < zone) {
            _scrollDir = -1;
            if (!_scrollTimer.IsRunning()) _scrollTimer.Start(150);
        } else if (cursorY > h - zone) {
            _scrollDir = 1;
            if (!_scrollTimer.IsRunning()) _scrollTimer.Start(150);
        } else {
            _scrollDir = 0;
            _scrollTimer.Stop();
        }

        static const wxCursor s_hand(wxCURSOR_HAND);
        SetCursor(s_hand);
        Refresh(false);
        return;
    }

    if (_dividerDragging) {
        const int by = std::lround(static_cast<double>(event.GetY() - _dividerStartY) / DEFAULT_ROW_HEADING_HEIGHT);
        // At least the two rows it takes to scroll through the tracks
        const int rows = by == 0 ? _dividerStartRows : std::clamp(_dividerStartRows + by, 2, mSequenceElements->GetTotalNumberOfTimingRows());
        const int setting = rows == _dividerStartRows ? _dividerStartSetting : rows;
        if (setting != mSequenceElements->GetTimingRowsDisplayed()) {
            static_cast<MainSequencer*>(GetParent())->SetTimingRowsDisplayed(setting);
        }
        return;
    }

    if (_rowDragSourceIdx >= 0 && !_rowDragging) {
        int dy = event.GetY() - _rowDragStart.y;
        if (dy > FromDIP(5) || dy < -FromDIP(5)) {
            _rowDragging = true;
            if (!HasCapture()) CaptureMouse();
            return;
        }
    }

    if (_dragging) {
        SetWidth(event.GetX());
    }

    static const wxCursor s_sizeWE(wxCURSOR_SIZEWE);
    static const wxCursor s_arrow(wxCURSOR_ARROW);
    auto size = GetSize();
    const bool onEdge = HasCapture() || (event.GetX() > size.GetWidth() - FromDIP(5) && event.GetX() < size.GetWidth());
    const bool onDivider = !onEdge && IsOnTimingDivider(event.GetY());
    if (!onDivider) {
        ProcessTooltip(event);
    }
    if (onEdge) {
        SetCursor(s_sizeWE);
    } else if (onDivider) {
        static const wxCursor s_sizeNS(wxCURSOR_SIZENS);
        SetCursor(s_sizeNS);
        const wxString tip = _("Drag to show more or fewer timing tracks\nDouble-click for the usual size");
        if (GetToolTipText() != tip) {
            SetToolTip(tip);
        }
    } else {
        SetCursor(s_arrow);
    }
}

void RowHeading::mouseLeftUp(wxMouseEvent& event)
{
    if (_rowDragging) {
        if (HasCapture()) ReleaseMouse();
        _rowDragging = false;

        if (_rowDragSourceIdx >= 0 && _rowDragTargetBefore >= 0
            && _rowDragTargetBefore != _rowDragSourceIdx
            && _rowDragTargetBefore != _rowDragSourceIdx + 1) {
            int view = mSequenceElements->GetCurrentView();
            int dest = _rowDragTargetBefore;
            mSequenceElements->get_undo_mgr().CreateUndoStep();
            ElementEdits::MoveElement(*mSequenceElements, _rowDragSourceIdx, dest, view);
            wxCommandEvent evt(EVT_ROW_HEADINGS_CHANGED);
            wxPostEvent(GetParent(), evt);
        }

        _scrollTimer.Stop();
        _scrollDir = 0;
        _rowDragSourceIdx = -1;
        _rowDragTargetBefore = -1;
        _rowDragIndicatorY = -1;
        Refresh(false);
        return;
    }

    if (_dividerDragging) {
        EndDividerDrag();
        if (HasCapture()) ReleaseMouse();
        return;
    }

    if (_dragging) {
        auto size = GetSize();
        auto* config = GetXLightsConfig();
        _rowHeadingWidth = ToDIP(size.GetWidth());
        config->Write("xLightsRowHeaderWidthDIP", _rowHeadingWidth);
        ReleaseMouse();
        _dragging = false;
    }

    _rowDragSourceIdx = -1;
}

void RowHeading::EndDividerDrag()
{
    _dividerDragging = false;
    GetXLightsConfig()->Write("xLightsTimingRows", mSequenceElements->GetTimingRowsDisplayed());
}

void RowHeading::mouseWheelMoved(wxMouseEvent& event)
{
    // Left to itself, the event reaches the parent on Linux with a position in this window
    GetParent()->GetEventHandler()->SafelyProcessEvent(event);
}

void RowHeading::OnLostMouseCapture(wxMouseCaptureLostEvent&)
{
    if (_dividerDragging) {
        EndDividerDrag();
    }
    _dragging = false;
    _rowDragging = false;
    _scrollTimer.Stop();
    _scrollDir = 0;
    _rowDragSourceIdx = -1;
    _rowDragTargetBefore = -1;
    _rowDragIndicatorY = -1;
    Refresh(false);
}

void RowHeading::mouseLeftDown(wxMouseEvent& event)
{
    _dragging = false;
    _dividerDragging = false;
    _rowDragging = false;
    _rowDragSourceIdx = -1;

    auto size = GetSize();
    if (event.GetX() > size.GetWidth() - FromDIP(5) && event.GetX() < size.GetWidth()) {
        CaptureMouse();
        _dragging = true;
        return;
    }
    if (IsOnTimingDivider(event.GetY())) {
        CaptureMouse();
        _dividerDragging = true;
        _dividerStartY = event.GetY();
        _dividerStartRows = mSequenceElements->GetNumberOfTimingRows();
        _dividerStartSetting = mSequenceElements->GetTimingRowsDisplayed();
        return;
    }
    mSelectedRow = event.GetY() / DEFAULT_ROW_HEADING_HEIGHT;
    if (mSelectedRow < (int)mSequenceElements->GetVisibleRowInformationSize()) {
        bool result;
        Row_Information_Struct* rowInfo = mSequenceElements->GetVisibleRowInformation(mSelectedRow);
        if (rowInfo == nullptr) {
            return;
        }
        Element* e = rowInfo->element;
        if (e == nullptr) {
            return;
        }
        if (e->GetType() == ElementType::ELEMENT_TYPE_MODEL) {
            mSequenceElements->UnSelectAllElements();
            ModelElement* me = dynamic_cast<ModelElement*>(e);
            me->SetSelected(true);
            wxCommandEvent playEvent(EVT_MODEL_SELECTED); // send model selection in case we need to switch playback to this model
            playEvent.SetString(e->GetModelName());
            wxPostEvent(GetParent(), playEvent);
            Refresh(false);
        }
        if (HitTestCollapseExpand(mSelectedRow, event.GetX(), &result)) {
            e->SetCollapsed(!result);
            wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
            wxPostEvent(GetParent(), eventRowHeaderChanged);
        } else if (HitTestTimingActive(mSelectedRow, event.GetX(), &result)) {
            TimingElement* te = dynamic_cast<TimingElement*>(e);
            if (result) {
                // It can be in view only because it is active; keep it under the mouse
                static_cast<MainSequencer*>(GetParent())->ShowTimingTrack(te);
            }
            te->SetActive(!result);
            mSequenceElements->PopulateRowInformation();
            wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
            wxPostEvent(GetParent(), eventRowHeaderChanged);
        } else {
            Row_Information_Struct* ri = mSequenceElements->GetVisibleRowInformation(mSelectedRow);
            const bool foldedTiming = e->GetType() == ElementType::ELEMENT_TYPE_TIMING && mSequenceElements->GetTimingRowsFolded();
            if (ri && ri->layerIndex == 0 && ri->strandIndex < 0 && ri->nodeIndex < 0 && !ri->submodel && !foldedTiming) {
                int view = mSequenceElements->GetCurrentView();
                _rowDragSourceIdx = mSequenceElements->GetElementIndex(ri->element->GetFullName(), view);
                _rowDragStart = event.GetPosition();
            }
        }
    }
}

void RowHeading::SelectTiming(int timing) {

    if (timing >= 0) {
        auto te = mSequenceElements->GetTimingElement(timing);
        if (te != nullptr) {
            mSequenceElements->DeactivateAllTimingElements();
            te->SetActive(true);
            mSequenceElements->PopulateRowInformation();
            wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
            wxPostEvent(GetParent(), eventRowHeaderChanged);
        } else {
            timing = -1;
        }
    }
    if (timing == -1) {
        mSequenceElements->DeactivateAllTimingElements();
        mSequenceElements->PopulateRowInformation();
        wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
        wxPostEvent(GetParent(), eventRowHeaderChanged);
    }
}

void RowHeading::ToggleExpand(Element* element)
{
    if (element->GetType() == ElementType::ELEMENT_TYPE_MODEL) {
        ModelElement *me = dynamic_cast<ModelElement *>(element);
        me->ShowStrands(!me->ShowStrands());
        wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
        eventRowHeaderChanged.SetString(element->GetModelName());
        wxPostEvent(GetParent(), eventRowHeaderChanged);
    }
    else if (element->GetType() == ElementType::ELEMENT_TYPE_SUBMODEL) {

    }
    else if (element->GetType() == ElementType::ELEMENT_TYPE_STRAND) {
        StrandElement *se = dynamic_cast<StrandElement *>(element);
        se->ShowNodes(!se->ShowNodes());

        wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
        eventRowHeaderChanged.SetString(element->GetName());
        wxPostEvent(GetParent(), eventRowHeaderChanged);
    }
    else if (element->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
        if (element->GetEffectLayerCount() > 1) {
            if (element->GetCollapsed()) {
                element->SetCollapsed(false);
                mSequenceElements->PopulateRowInformation();
                static_cast<MainSequencer*>(GetParent())->ShowTimingTrack(element);
            }
            else {
                element->SetCollapsed(true);
            }
            wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
            eventRowHeaderChanged.SetString(element->GetName());
            wxPostEvent(GetParent(), eventRowHeaderChanged);
        }
    }
}

void RowHeading::leftDoubleClick(wxMouseEvent& event)
{
    if (IsOnTimingDivider(event.GetY())) {
        static_cast<MainSequencer*>(GetParent())->SetTimingRowsDisplayed(SequenceElements::AUTO_TIMING_ROWS);
        GetXLightsConfig()->Write("xLightsTimingRows", SequenceElements::AUTO_TIMING_ROWS);
        return;
    }
    mSelectedRow = event.GetY()/DEFAULT_ROW_HEADING_HEIGHT;
    if (mSelectedRow >= (int)mSequenceElements->GetVisibleRowInformationSize()) {
        return;
    }
    Row_Information_Struct *ri =  mSequenceElements->GetVisibleRowInformation(mSelectedRow);
    if (ri == nullptr) {
        return;
    }
    Element* element = ri->element;
    if (element == nullptr) {
        return;
    }

    if (element->GetType() == ElementType::ELEMENT_TYPE_MODEL) {
        ModelElement* me = dynamic_cast<ModelElement*>(element);
        if (event.ShiftDown()) {
            // Shift+DblClick: submodels + strands
            bool showAll = !(me->ShowSubModels() && me->ShowStrands());
            me->ShowSubModels(showAll);
            me->ShowStrands(showAll);
        } else {
            Model* m = xLightsApp::GetFrame()->AllModels[me->GetModelName()];
            bool isGroup = m && m->GetDisplayAs() == DisplayAsType::ModelGroup;
            if (isGroup) {
                // Groups expand via ShowStrands — ShowSubModels has no effect on them
                me->ShowStrands(!me->ShowStrands());
            } else {
                // Plain DblClick: submodels only (no strands), unless strands have effects
                if (me->ShowSubModels()) {
                    me->ShowSubModels(false);
                    me->ShowStrands(false);
                } else {
                    me->ShowSubModels(true);
                    for (int i = 0; i < (int)me->GetStrandCount() && !me->ShowStrands(); ++i) {
                        StrandElement* se = me->GetStrand(i);
                        if (se && se->HasEffects())
                            me->ShowStrands(true);
                    }
                }
            }
        }
        wxCommandEvent evt(EVT_ROW_HEADINGS_CHANGED);
        evt.SetString(element->GetModelName());
        wxPostEvent(GetParent(), evt);
        return;
    }
    ToggleExpand(element);
}

void RowHeading::rightClick( wxMouseEvent& event)
{
    wxMenu mnuLayer;
    mSelectedRow = event.GetY()/DEFAULT_ROW_HEADING_HEIGHT;
    if (mSelectedRow >= (int)mSequenceElements->GetVisibleRowInformationSize()) {
        if (xLightsApp::GetFrame()->GetMainSequencer() != nullptr &&
            xLightsFrame::CurrentSeqXmlFile != nullptr) {
            wxMenu mnuEmpty;
            mnuEmpty.Append(ID_ROW_MNU_EDIT_DISPLAY_ELEMENTS, "Edit Display Elements");
            mnuEmpty.Connect(wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&RowHeading::OnLayerPopup, nullptr, this);
            PopupMenu(&mnuEmpty);
        }
        return;
    }

    Row_Information_Struct *ri =  mSequenceElements->GetVisibleRowInformation(mSelectedRow);
    if (ri != nullptr) {
        Element* element = ri->element;
        if (element != nullptr) {
            if (element->GetType() == ElementType::ELEMENT_TYPE_MODEL
                || element->GetType() == ElementType::ELEMENT_TYPE_SUBMODEL
                || element->GetType() == ElementType::ELEMENT_TYPE_STRAND) {
                if (ri->nodeIndex < 0) {
                    mnuLayer.Append(ID_ROW_MNU_INSERT_LAYER_ABOVE, "Insert Layer Above");
                    mnuLayer.Append(ID_ROW_MNU_INSERT_LAYER_BELOW, "Insert Layer Below");
                    mnuLayer.Append(ID_ROW_MNU_INSERT_LAYERS_BELOW, "Insert Multiple Layers Below");

                    if (element->GetEffectLayerCount() > 1) {
                        mnuLayer.Append(ID_ROW_MNU_DELETE_LAYER, "Delete Layer");
                        mnuLayer.Append(ID_ROW_MNU_DELETE_LAYERS, "Delete Multiple Layers");
                    }
                    {
                        bool canDeleteUnused = element->GetEffectLayerCount() > 1;
                        if (!canDeleteUnused) {
                            ModelElement* checkMe = dynamic_cast<ModelElement*>(element);
                            if (checkMe != nullptr) {
                                for (int s = 0; s < checkMe->GetSubModelCount() && !canDeleteUnused; ++s) {
                                    if (checkMe->GetSubModel(s)->GetEffectLayerCount() > 1)
                                        canDeleteUnused = true;
                                }
                            }
                        }
                        if (canDeleteUnused)
                            mnuLayer.Append(ID_ROW_MNU_DELETE_UNUSEDLAYERS, "Delete Unused Layers");
                    }
                    mnuLayer.Append(ID_ROW_MNU_SETLAYERNAME, "Edit Layer Name");
                    mnuLayer.AppendSeparator();
                }
                if (mSequenceElements->GetHiddenTimingCount() > 0) {
                    mnuLayer.Append(ID_ROW_MNU_SHOWALLTIMING, "Show All Timing Tracks");
                }
                if (mSequenceElements->GetHideUnusedSubmodels()) {
                    mnuLayer.Append(ID_ROW_MNU_SHOW_ALL_SUBMODELS, "Show All Submodels");
                } else {
                    mnuLayer.Append(ID_ROW_MNU_HIDE_UNUSED_SUBMODELS, "Hide Unused Submodels");
                }
                bool canPromote = false;
                ModelElement* me = dynamic_cast<ModelElement*>(element);
                if (element->GetType() == ElementType::ELEMENT_TYPE_STRAND || element->GetType() == ElementType::ELEMENT_TYPE_SUBMODEL) {
                    me = dynamic_cast<SubModelElement*>(element)->GetModelElement();
                }
                if (me != nullptr && me->GetSubModelAndStrandCount() > 0) {
                    if (element->GetType() != ElementType::ELEMENT_TYPE_SUBMODEL) {
                        canPromote = true;
                    }
                    mnuLayer.Append(ID_ROW_MNU_TOGGLE_STRANDS, "Toggle Strands (Shift+DblClick)");
                    if (ri->strandIndex >= 0) {
                        mnuLayer.Append(ID_ROW_MNU_TOGGLE_NODES, "Toggle Nodes");
                    }
                } else {
                    mnuLayer.Append(ID_ROW_MNU_TOGGLE_STRANDS, "Toggle Models");
                }
                mnuLayer.Append(ID_ROW_MNU_SHOW_EFFECTS, "Show All Effects");
                mnuLayer.Append(ID_ROW_MNU_COLLAPSEALLMODELS, "Collapse All Models");
                mnuLayer.Append(ID_ROW_MNU_COLLAPSEALLLAYERS, "Collapse All Layers");
                if (ri->nodeIndex > -1) {
                    StrandElement* se = dynamic_cast<StrandElement*>(element);
                    if (se != nullptr && se->GetNodeLayer(ri->nodeIndex)->GetEffectCount() == 0) {
                        mnuLayer.Append(ID_ROW_MNU_CONVERT_TO_EFFECTS, "Convert To Effect");
                    }
                }
                else {
                    if (element->GetType() == ElementType::ELEMENT_TYPE_MODEL) {
                        Model* m = xLightsApp::GetFrame()->AllModels[ri->element->GetModelName()];
                        if (m != nullptr && m->GetDisplayAs() != DisplayAsType::ModelGroup) {
                            mnuLayer.Append(ID_ROW_MNU_CONVERT_TO_EFFECTS, "Convert To Effect");
                        }
                    }
                    else if (element->GetType() == ElementType::ELEMENT_TYPE_STRAND) {
                        mnuLayer.Append(ID_ROW_MNU_CONVERT_TO_EFFECTS, "Convert To Effect");
                    }
                }

                if (canPromote) {
                    mnuLayer.Append(ID_ROW_MNU_PROMOTE_EFFECTS, "Promote Node Effects");
                }
                mnuLayer.AppendSeparator();

                Model* m = xLightsApp::GetFrame()->AllModels[ri->element->GetModelName()];
                wxMenu* rowMenu = new wxMenu();
                wxMenu* modelMenu = new wxMenu();
                if (element->IsRenderDisabled()) {
                    modelMenu->Append(ID_ROW_MNU_RENDERENABLE_MODEL, "Enable Render");
                } else {
                    modelMenu->Append(ID_ROW_MNU_RENDERDISABLE_MODEL, "Disable Render");
                }

                bool modelDisabled = false;
                for (int i = 0; i < (int)mSequenceElements->GetElementCount(); ++i) {
                    auto e = mSequenceElements->GetElement(i);
                    if (e->IsRenderDisabled()) {
                        modelDisabled = true;
                        break;
                    }
                }
                if (modelDisabled) {
                    modelMenu->Append(ID_ROW_MNU_RENDERENABLE_ALL, "Enable Render On All Models");
                } 

                modelMenu->Append(ID_ROW_MNU_PLAY_MODEL, "Play");
                modelMenu->Append(ID_ROW_MNU_EXPORT_MODEL, "Export")->Enable(m != nullptr);
                modelMenu->Append(ID_ROW_MNU_EXPORT_RENDERED_MODEL, "Render and Export")->Enable(m != nullptr);
                modelMenu->Append(ID_ROW_MNU_EXPORT_MODEL_SELECTED_EFFECTS, "Export Selected Model Effects")->Enable(m != nullptr && element->GetSelectedEffectCount() > 0);
                modelMenu->Append(ID_ROW_MNU_EXPORT_RENDERED_MODEL_SELECTED_EFFECTS, "Render and Export Selected Model Effects")->Enable(m != nullptr && element->GetSelectedEffectCount() > 0);
                rowMenu->Append(ID_ROW_MNU_SELECT_ROW_EFFECTS, "Select Effects");
                modelMenu->Append(ID_ROW_MNU_SELECT_MODEL_EFFECTS, "Select Effects");
                modelMenu->Append(ID_ROW_MNU_SELECT_MODEL_EFFECTS_INCL_SUBMODELS, "Select Effects incl SubModels");
                rowMenu->Append(ID_ROW_MNU_CUT_ROW, "Cut Effects");
                modelMenu->Append(ID_ROW_MNU_CUT_MODEL, "Cut Effects");
                rowMenu->Append(ID_ROW_MNU_COPY_ROW, "Copy Effects");
                modelMenu->Append(ID_ROW_MNU_COPY_MODEL, "Copy Effects");
                modelMenu->Append(ID_ROW_MNU_COPY_MODEL_INCL_SUBMODELS, "Copy Effects incl SubModels");
                modelMenu->Append(ID_ROW_MNU_COPY_MODEL_TO_MODELS, "Copy Layers/SubModels to Models");
                wxMenuItem* menu_paste = rowMenu->Append(ID_ROW_MNU_PASTE_ROW, "Paste Effects");
                wxMenuItem* menu_pastem = modelMenu->Append(ID_ROW_MNU_PASTE_MODEL, "Paste Effects");
                if (!mCanPaste) {
                    menu_paste->Enable(false);
                    menu_pastem->Enable(false);
                }
                rowMenu->Append(ID_ROW_MNU_DELETE_ROW_EFFECTS, "Delete Effects");
                rowMenu->Append(ID_ROW_MNU_CREATE_TIMING_FROM_EFFECTS, "Create Timing From Effects");
                modelMenu->Append(ID_ROW_MNU_DELETE_MODEL_EFFECTS, "Delete Effects");
                modelMenu->Append(ID_ROW_MNU_DELETE_MODEL_SUBMODEL_EFFECTS, "Delete SubModel Effects");
                modelMenu->Append(ID_ROW_MNU_DELETE_MODEL_STRAND_EFFECTS, "Delete Strand Effects");
                modelMenu->Append(ID_ROW_MNU_DELETE_MODEL_NODE_EFFECTS, "Delete Node Effects");

                if (m != nullptr && m->GetDisplayAs() == DisplayAsType::ModelGroup) {
                    modelMenu->Append(ID_ROW_MNU_MODEL_CONVERTTOPERMODEL, "Convert Effects to 'Per Model'");
                    rowMenu->Append(ID_ROW_MNU_ROW_CONVERTTOPERMODEL, "Convert Effects to 'Per Model'");
                }

                mnuLayer.AppendSubMenu(modelMenu, "Model");
                mnuLayer.AppendSubMenu(rowMenu, "Row");
                rowMenu->Connect(wxEVT_MENU, (wxObjectEventFunction)&RowHeading::OnLayerPopup, nullptr, this);
                modelMenu->Connect(wxEVT_MENU, (wxObjectEventFunction)&RowHeading::OnLayerPopup, nullptr, this);
            } else {
                EffectLayer* el = element->GetEffectLayer(ri->layerIndex);
                if (el != nullptr) {
                    mnuLayer.Append(ID_ROW_MNU_ADD_TIMING_TRACK, "Add Timing Track");
                    mnuLayer.Append(ID_ROW_MNU_RENAME_TIMING_TRACK, "Rename Timing Track");
                    mnuLayer.Append(ID_ROW_MNU_DELETE_TIMING_TRACK, "Delete Timing Track");
                    mnuLayer.Append(ID_ROW_MNU_IMPORT_TIMING_TRACK, "Import Timing Track");
                    mnuLayer.Append(ID_ROW_MNU_EXPORT_TIMING_TRACK, "Export Timing Track");
                    mnuLayer.Append(ID_ROW_MNU_UNFIX_TIMING_TRACK, "Make Timing Track Variable")->Enable(el->IsFixedTimingLayer());
                    if (mSequenceElements->GetCurrentView() == MASTER_VIEW) {
                        mnuLayer.Append(ID_ROW_MNU_HIDEALLTIMING, "Hide All Timing Tracks");
                    }
                    if (mSequenceElements->GetHiddenTimingCount() > 0) {
                        mnuLayer.Append(ID_ROW_MNU_SHOWALLTIMING, "Show All Timing Tracks");
                    }
                    mnuLayer.AppendCheckItem(ID_ROW_MNU_FOLDTIMING, "Fold the Timing Tracks")->Check(mSequenceElements->GetTimingRowsFolded());
                    mnuLayer.Append(ID_ROW_MNU_ADD_TIMING_TRACK_ALL_VIEWS, "Add Timing Tracks to All Views");
                    mnuLayer.Append(ID_ROW_MNU_SELECT_TIMING_EFFECTS, "Select Timing Marks");
                    mnuLayer.Append(ID_ROW_MNU_GENERATE_SUBDIVIDED_TRACKS, "Generate Subdivided Timing Tracks");
                    mnuLayer.Append(ID_ROW_MNU_IMPORT_NOTES, "Import Notes");
                    if ( xLightsApp::GetFrame()->GetAIService(aiType::SPEECH2TEXT) != nullptr) {
                        SequenceFile* xml_file = xLightsApp::GetFrame()->CurrentSeqXmlFile;
                        if (xml_file->HasAudioMedia()) {
                            mnuLayer.Append(ID_ROW_MNU_AI_LYRICS, "AI Speech 2 Lyrics");
                        }
                    }
                    mnuLayer.AppendSeparator();
                    mnuLayer.Append(ID_ROW_MNU_IMPORT_LYRICS, "Import Lyrics");
                    mnuLayer.Append(ID_ROW_MNU_CREATE_SONG_REGIONS, "Create Song Regions from Timing Track");
                    mnuLayer.Append(ID_ROW_MNU_SEARCH_LYRICS_ONLINE, "Search for Lyrics Online...");
                    TimingElement *te = dynamic_cast<TimingElement*>(element);
                    if (te->GetSubType() == "") {
                        mnuLayer.Append(ID_ROW_MNU_BREAKDOWN_TIMING_PHRASES, "Breakdown Phrases");
                        if (element->GetEffectLayerCount() > 1) {
                            mBreakdownLanguage = LYRIC_LANGUAGE_AUTO;
                            AppendLyricBreakdown(mnuLayer, ID_ROW_MNU_BREAKDOWN_TIMING_WORDS, "Breakdown Words",
                                                 xLightsApp::GetFrame()->GetLyricLanguages(),
                                                 [this](const std::string& language) {
                                                     mBreakdownLanguage = language;
                                                     wxCommandEvent pick(wxEVT_MENU, ID_ROW_MNU_BREAKDOWN_TIMING_WORDS);
                                                     OnLayerPopup(pick);
                                                 });
                        }
                        if (element->GetEffectLayerCount() == 2) {
                            mnuLayer.Append(ID_ROW_MNU_REMOVE_TIMING_WORDS, "Remove Words");
                        }
                        else if (element->GetEffectLayerCount() == 3) {
                            if (ri->layerIndex == 2) {
                                mnuLayer.Append(ID_ROW_MNU_REMOVE_TIMING_PHONEMES, "Remove Phonemes");
                            }
                            else {
                                mnuLayer.Append(ID_ROW_MNU_REMOVE_TIMING_WORDS_PHONEMES, "Remove Words and Phonemes");
                            }
                        }
                    }
                    mnuLayer.AppendSeparator();
                    mnuLayer.Append(ID_ROW_MNU_COPY_ROW, "Copy Row");
                    wxMenuItem* menu_paste = mnuLayer.Append(ID_ROW_MNU_PASTE_ROW, "Paste Row");
                    if (!mCanPaste) {
                        menu_paste->Enable(false);
                    }
                }
            }
        }

        if (DesktopCollab* collab = xLightsApp::GetFrame()->GetCollab(); collab != nullptr && element != nullptr && ri->nodeIndex < 0) {
            if (wxMenu* sub = collab->AppendRowMenu(mnuLayer, element)) {
                sub->Connect(wxEVT_MENU, (wxObjectEventFunction)&RowHeading::OnLayerPopup, nullptr, this);
            }
        }
        mnuLayer.AppendSeparator();
        mnuLayer.Append(ID_ROW_MNU_EDIT_DISPLAY_ELEMENTS, "Edit Display Elements");
        mnuLayer.Connect(wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&RowHeading::OnLayerPopup, nullptr, this);
        Refresh(false);
        Update();
        PopupMenu(&mnuLayer);
    }
}

std::vector<std::string> RowHeading::ParseTags(const wxString& tagString) {
    std::vector<std::string> tags;
    if (!tagString.empty()) {
        wxArrayString splitTags = wxSplit(tagString, ',');
        for (auto& tag : splitTags) {
            wxString trimmedTag = tag.Trim().Trim(false); // Remove leading/trailing whitespace
            if (!trimmedTag.empty()) {
                tags.push_back(trimmedTag.ToStdString());
            }
        }
    }
    return tags;
}

static void ImportLyrics(SequenceElements* seqElements, TimingElement* element, wxWindow* parent)
{
    int sequenceEndMS = seqElements->GetSequenceEnd();
    LyricsDialog dlgLyrics(sequenceEndMS, parent);

    if (dlgLyrics.ShowModal() == wxID_OK)
    {
        seqElements->get_undo_mgr().CreateUndoStep();
        int total_num_phrases = dlgLyrics.TextCtrlLyrics->GetNumberOfLines();
        int num_phrases = total_num_phrases;
        for (int i = 0; i < dlgLyrics.TextCtrlLyrics->GetNumberOfLines(); i++)
        {
            if (dlgLyrics.TextCtrlLyrics->GetLineText(i).length() == 0)
            {
                num_phrases--;
            }
        }

        if (num_phrases == 0)
        {
            DisplayError("No phrases found.");
            return;
        }

        ElementEdits::SetTimingFixed(*seqElements, element, 0);
        // remove all existing layers from timing track, adding the new one
        // first because the last layer of an element can't be removed
        CommandExecutor& exec = seqElements->GetCommandExecutor();
        int num_layers = element->GetEffectLayerCount();
        EffectLayer* phrase_layer = exec.InsertLayer(element, num_layers);
        for( int k = num_layers-1; k >= 0; k-- )
        {
            exec.RemoveLayer(element, k);
        }

        int start_time = std::strtod(dlgLyrics.TextCtrl_Lyric_StartTime->GetValue().ToStdString().c_str(), nullptr) * 1000;
        int end_time = std::strtod(dlgLyrics.TextCtrl_Lyric_EndTime->GetValue().ToStdString().c_str(), nullptr) * 1000;
        int total_time = end_time - start_time;

        if(total_time <= 0 || total_time > sequenceEndMS)
        {
            start_time = 0;
            end_time = sequenceEndMS;
        }

        int interval_ms = (end_time - start_time) / num_phrases;
        
        for( int i = 0; i < total_num_phrases; i++ )
        {
            wxString wxLine = dlgLyrics.TextCtrlLyrics->GetLineText(i).Trim(true).Trim(false);
            // Handle common unicode characters before falling back to ascii
            wxLine.Replace(wxT("\u2019"),"'",true);
            wxLine.Replace(wxT("\u2018"),"'",true);
            wxLine.Replace(wxT("\u201c"),'"',true);
            wxLine.Replace(wxT("\u201d"),'"',true);
            wxLine.Replace(wxT("\""),"",true); // strip out double quotes
            wxLine.Replace(wxT("<"),"",true); // strip out illegal characters
            wxLine.Replace(wxT(">"),"",true); // strip out illegal characters
            std::string line = wxLine.ToStdString();
            if (line.empty()) {
                wxString asciiLine = dlgLyrics.TextCtrlLyrics->GetLineText(i).ToAscii();
                asciiLine.Replace("_","'",true);
                line = asciiLine.ToStdString();
            }
            if (!line.empty()) {
                PhonemeDictionary::InsertSpacesAfterPunctuation(line);
                end_time = TimeLine::RoundToMultipleOfPeriod(start_time+interval_ms, seqElements->GetFrequency());
                exec.AddEffect(phrase_layer, line, "", "", start_time, end_time, EFFECT_NOT_SELECTED, false);
                start_time = end_time;
            }
        }
    }
}

static void ImportSyncedLyrics(SequenceElements* seqElements, TimingElement* element, wxWindow* parent)
{
    wxString songTitle;
    wxString artistName;
    if (xLightsFrame::CurrentSeqXmlFile) {
        songTitle = xLightsFrame::CurrentSeqXmlFile->GetHeaderInfo(HEADER_INFO_TYPES::SONG);
        artistName = xLightsFrame::CurrentSeqXmlFile->GetHeaderInfo(HEADER_INFO_TYPES::ARTIST);
    }

    LRCLIBSearchDialog dlg(parent, songTitle, artistName);

    if (dlg.ShowModal() != wxID_OK)
        return;

    int sequenceEndMS = seqElements->GetSequenceEnd();

    seqElements->get_undo_mgr().CreateUndoStep();

    ElementEdits::SetTimingFixed(*seqElements, element, 0);
    // Add the new layer first: the last layer of an element can't be removed.
    CommandExecutor& exec = seqElements->GetCommandExecutor();
    int num_layers = element->GetEffectLayerCount();
    EffectLayer* phrase_layer = exec.InsertLayer(element, num_layers);
    for (int k = num_layers - 1; k >= 0; k--) {
        exec.RemoveLayer(element, k);
    }

    if (dlg.HasSyncedLyrics()) {
        auto lines = ParseLRC(dlg.GetSelectedSyncedLyrics());

        std::vector<std::pair<int, std::string>> filtered;
        for (const auto& line : lines) {
            if (!line.second.empty()) {
                filtered.push_back(line);
            }
        }

        if (filtered.empty()) {
            DisplayError("No synced lyrics lines found.");
            return;
        }

        for (size_t i = 0; i < filtered.size(); i++) {
            int startMS = TimeLine::RoundToMultipleOfPeriod(filtered[i].first, seqElements->GetFrequency());

            int endMS;
            if (i + 1 < filtered.size()) {
                endMS = TimeLine::RoundToMultipleOfPeriod(filtered[i + 1].first, seqElements->GetFrequency());
            } else {
                endMS = sequenceEndMS;
            }

            if (startMS >= sequenceEndMS)
                break;
            if (endMS > sequenceEndMS)
                endMS = sequenceEndMS;
            if (endMS <= startMS)
                continue;

            wxString text(filtered[i].second);
            text.Replace(wxT("’"), "'", true);
            text.Replace(wxT("Ș"), "'", true);
            text.Replace(wxT("“"), "\"", true);
            text.Replace(wxT("”"), "\"", true);
            text.Replace(wxT("\""), "", true);
            text.Replace(wxT("<"), "", true);
            text.Replace(wxT(">"), "", true);

            if (!text.Trim().IsEmpty()) {
                std::string s = text.ToStdString();
                PhonemeDictionary::InsertSpacesAfterPunctuation(s);
                exec.AddEffect(phrase_layer, s, "", "", startMS, endMS, EFFECT_NOT_SELECTED, false);
            }
        }
    } else {
        std::string plainLyrics = dlg.GetSelectedPlainLyrics();
        std::istringstream stream(plainLyrics);
        std::string line;
        std::vector<std::string> phrases;
        while (std::getline(stream, line)) {
            wxString wl(line);
            wl = wl.Trim().Trim(false);
            wl.Replace(wxT("’"), "'", true);
            wl.Replace(wxT("Ș"), "'", true);
            wl.Replace(wxT("“"), "\"", true);
            wl.Replace(wxT("”"), "\"", true);
            wl.Replace(wxT("\""), "", true);
            wl.Replace(wxT("<"), "", true);
            wl.Replace(wxT(">"), "", true);
            if (!wl.Trim().IsEmpty()) {
                phrases.push_back(wl.ToStdString());
            }
        }

        if (phrases.empty()) {
            DisplayError("No lyrics lines found.");
            return;
        }

        int interval_ms = sequenceEndMS / phrases.size();
        int start_time = 0;
        for (size_t i = 0; i < phrases.size(); i++) {
            int end_time = TimeLine::RoundToMultipleOfPeriod(start_time + interval_ms, seqElements->GetFrequency());
            if (i == phrases.size() - 1 || end_time > sequenceEndMS)
                end_time = sequenceEndMS;

            std::string s = phrases[i];
            PhonemeDictionary::InsertSpacesAfterPunctuation(s);
            exec.AddEffect(phrase_layer, s, "", "", start_time, end_time, EFFECT_NOT_SELECTED, false);
            start_time = end_time;
        }
    }
}

void RowHeading::OnLayerPopup(wxCommandEvent& event)
{
    int id = event.GetId();
    if (id == ID_ROW_MNU_EDIT_DISPLAY_ELEMENTS) {
        wxCommandEvent displayElementEvent(EVT_SHOW_DISPLAY_ELEMENTS);
        wxPostEvent(GetParent(), displayElementEvent);
        return;
    }
    if (DesktopCollab* collab = xLightsApp::GetFrame()->GetCollab(); collab != nullptr && collab->HandleRowMenu(id)) {
        Refresh(false);
        return;
    }

    // The menu is popped up from rightClick() and the selection is delivered
    // later from inside the platform's own menu-tracking run loop, so the
    // sequence can be closed or reloaded before this handler runs.
    if (mSequenceElements == nullptr)
        return;

    Row_Information_Struct* ri = mSequenceElements->GetVisibleRowInformation(mSelectedRow);
    if (ri == nullptr)
        return;

    Element* element = ri->element;
    if (element == nullptr)
        return;

    int layer_index = ri->layerIndex;
    CommandExecutor& exec = mSequenceElements->GetCommandExecutor();
    if (id == ID_ROW_MNU_INSERT_LAYER_ABOVE) {
        exec.InsertLayer(element, layer_index, false);
        wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
        wxPostEvent(GetParent(), eventRowHeaderChanged);
    } else if (id == ID_ROW_MNU_INSERT_LAYER_BELOW) {
        exec.InsertLayer(element, layer_index + 1, false);
        wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
        wxPostEvent(GetParent(), eventRowHeaderChanged);
    } else if (id == ID_ROW_MNU_INSERT_LAYERS_BELOW) {
        int numtoinsert = wxGetNumberFromUser("Enter number of layers to insert", "Layers", "Insert multiple layers", 2, 1, 100, this, wxGetMousePosition());

        if (numtoinsert > 0) {
            if (layer_index < (int)element->GetEffectLayerCount() - 1) {
                for (int i = 0; i < numtoinsert; i++) {
                    exec.InsertLayer(element, layer_index + 1, false);
                }
            } else {
                for (int i = 0; i < numtoinsert; i++) {
                    exec.InsertLayer(element, (int)element->GetEffectLayerCount(), false);
                }
            }
            wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
            wxPostEvent(GetParent(), eventRowHeaderChanged);
        }
    } else if (id == ID_ROW_MNU_DELETE_LAYER) {
        spdlog::debug("RowHeading::OnLayerPopup Deleting layer.");
        if (mSequenceElements->GetVisibleRowInformation(mSelectedRow) != nullptr) {
            int layerIndex = mSequenceElements->GetVisibleRowInformation(mSelectedRow)->layerIndex;

            int answer = wxYES;

            // only prompt the user if there are effects on the layer
            if (element->GetEffectLayer(layerIndex)->GetEffectCount() > 0) {
                wxString prompt = wxString::Format("Layer contains one or more effects. Are you sure you want to delete 'Layer %d' of '%s'?",
                                                   layerIndex + 1, element->GetModelName());
                wxString caption = "Confirm Layer Deletion";

                answer = wxMessageBox(prompt, caption, wxYES_NO);
            }

            if (answer == wxYES) {
                xLightsApp::GetFrame()->AbortRender();
                exec.RemoveLayer(element, layerIndex, false);
                wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
                wxPostEvent(GetParent(), eventRowHeaderChanged);
            }
        }
    } else if (id == ID_ROW_MNU_DELETE_LAYERS) {
        spdlog::debug("RowHeading::OnLayerPopup Deleting layers.");
        if (mSequenceElements->GetVisibleRowInformation(mSelectedRow) != nullptr) {
            int layerIndex = mSequenceElements->GetVisibleRowInformation(mSelectedRow)->layerIndex;
            int bottomLayer = element->GetEffectLayerCount();

            int numtoDelete = wxGetNumberFromUser("Enter number of layers to delete", "Layers", "Delete multiple layers", bottomLayer - layerIndex, 1, bottomLayer - layerIndex, this);

            if (numtoDelete > 0) {
                int startDeleteLayer = layerIndex + (numtoDelete - 1);

                bool containsEffects = false;
                bool deleteLayers = true;
                for (int deleteLayer = startDeleteLayer; deleteLayer >= layerIndex; deleteLayer--) {
                    // Check for effects
                    if (element->GetEffectLayer(deleteLayer)->GetEffectCount() > 0) {
                        containsEffects = true;
                        break;
                    }
                }

                if (containsEffects == true) {
                    wxString prompt = wxString::Format("One or more layers contain effects.  Delete?");
                    wxString caption = "Confirm Layer Deletion";

                    int answer = wxMessageBox(prompt, caption, wxYES_NO);
                    if (answer == wxNO) {
                        deleteLayers = false;
                    }
                }
                if (deleteLayers == true) {
                    xLightsApp::GetFrame()->AbortRender();
                    // Add a new layer if the topmost layer is removed. It goes
                    // in first because the last layer of an element can't be
                    // removed; appending leaves the indices below unchanged.
                    if (layerIndex == 0)
                        exec.InsertLayer(element, (int)element->GetEffectLayerCount(), false);

                    for (int deleteLayer = startDeleteLayer; deleteLayer >= layerIndex; deleteLayer--) {
                        exec.RemoveLayer(element, deleteLayer, false);
                    }

                    wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
                    wxPostEvent(GetParent(), eventRowHeaderChanged);
                }
            }
        }
    } else if (id == ID_ROW_MNU_DELETE_UNUSEDLAYERS) {
        spdlog::debug("RowHeading::OnLayerPopup Deleting unused layers.");
        bool deleted = false;
        auto deleteUnusedLayers = [&](Element* elem) {
            for (int i = 0; i < (int)elem->GetEffectLayerCount(); ++i) {
                if (elem->GetEffectLayer(i)->GetEffectCount() == 0 && elem->GetEffectLayerCount() > 1) {
                    xLightsApp::GetFrame()->AbortRender();
                    exec.RemoveLayer(elem, i, false);
                    --i;
                    deleted = true;
                }
            }
        };
        deleteUnusedLayers(element);
        ModelElement* me = dynamic_cast<ModelElement*>(element);
        if (me != nullptr) {
            for (int s = 0; s < me->GetSubModelCount(); ++s) {
                deleteUnusedLayers(me->GetSubModel(s));
            }
        }
        if (deleted) {
            wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
            wxPostEvent(GetParent(), eventRowHeaderChanged);
        }
    } else if (id == ID_ROW_MNU_SETLAYERNAME) {
        if (mSequenceElements->GetVisibleRowInformation(mSelectedRow) != nullptr) {
            std::string layerName = mSequenceElements->GetVisibleRowInformation(mSelectedRow)->layerName;
            std::string name = wxGetTextFromUser("What is the new name of the layer?", "Layer Name", layerName).ToStdString();
            name = RemoveUnsafeXmlChars(name);
            if (name != layerName) {
                exec.SetLayerName(element->GetEffectLayer(mSequenceElements->GetVisibleRowInformation(mSelectedRow)->layerIndex), name, false);
                wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
                wxPostEvent(GetParent(), eventRowHeaderChanged);
            }
        }
    } else if (id == ID_ROW_MNU_ADD_TIMING_TRACK) {
        bool timing_added = false;
        SequenceFile* xml_file = xLightsApp::GetFrame()->CurrentSeqXmlFile;
        if (xml_file == nullptr)
            return;
        NewTimingDialog dialog(this);
        OptimiseDialogPosition(&dialog);
        dialog.Fit();
        if (xml_file->GetFrequency() < 40) {
            dialog.RemoveChoice("25ms");
        }
        if (xml_file->GetFrequency() < 20) {
            dialog.RemoveChoice("50ms");
        }
        
        VAMPPluginDialog vamp(this);

        // Use the waveform's currently selected audio track for VAMP analysis
        AudioManager* vampMedia = xml_file->GetMedia();
        {
            auto* frame = xLightsApp::GetFrame();
            if (frame != nullptr && frame->GetMainSequencer() != nullptr) {
                int trackIdx = frame->GetMainSequencer()->GetActiveAudioTrackIndex();
                if (trackIdx > 0) {
                    int altTrackIdx = trackIdx - 1;
                    if (altTrackIdx < xml_file->GetAltTrackCount()) {
                        AudioManager* altTrackMedia = xml_file->GetAltTrackMedia(altTrackIdx);
                        if (altTrackMedia != nullptr) {
                            vampMedia = altTrackMedia;
                        }
                    }
                }
            }
        }

        std::list<std::string> plugins;
        if (vampMedia != nullptr) {
            plugins = vampMedia->GetVamp()->GetAvailablePlugins(vampMedia);

            // The built-in detectors produce timing tracks
            // directly from audio analysis. Listed after the FPP
            // options (which end the default list) but before VAMP
            // plugins so the dialog reads as: built-in → xLights
            // detectors → VAMP analyzers.
            if (xml_file->GetMedia() != nullptr) {
                dialog.Choice_New_Fixed_Timing->Append("Audio Onsets");
                dialog.Choice_New_Fixed_Timing->Append("Audio Tempo");
                dialog.Choice_New_Fixed_Timing->Append("Audio Chords");
                // AI lyric transcription. Reuses the existing
                // EVT_AI_LYRICS handler in tabSequencer.cpp; only
                // offered when at least one SPEECH2TEXT service is
                // configured (Apple Intelligence on Apple Silicon
                // covers this without an API key).
                if (xLightsApp::GetFrame()->GetAIService(aiType::SPEECH2TEXT) != nullptr) {
                    dialog.Choice_New_Fixed_Timing->Append("AI Lyrics from Audio");
                }
            }

            if (plugins.size() == 0) {
                dialog.Choice_New_Fixed_Timing->Append("Download Queen Mary Vamp plugins for audio analysis");
            } else {
                for (const auto& it : plugins) {
                    dialog.Choice_New_Fixed_Timing->Append(it);
                }
            }
        }

        dialog.Fit();
        OptimiseDialogPosition(&dialog);
        
        wxString name = "";
        if (dialog.ShowModal() == wxID_OK) {
            std::string selected_timing = dialog.GetTiming().ToStdString();
            
            if (selected_timing == "Download Queen Mary Vamp plugins for audio analysis") {
                DownloadVamp();
            } else if (selected_timing == "Audio Onsets" ||
                       selected_timing == "Audio Tempo" ||
                       selected_timing == "Audio Chords") {
                // Dispatch to the corresponding built-in detector via
                // the existing menu handlers — reuse the same code
                // path so behavior stays consistent.
                long detectorId =
                    selected_timing == "Audio Onsets" ? ID_ROW_MNU_GENERATE_FROM_ONSETS :
                    selected_timing == "Audio Tempo" ? ID_ROW_MNU_GENERATE_FROM_TEMPO :
                    ID_ROW_MNU_GENERATE_FROM_CHORDS;
                wxCommandEvent evt(wxEVT_MENU, detectorId);
                OnLayerPopup(evt);
                return;
            } else if (selected_timing == "AI Lyrics from Audio") {
                // Reuse the EVT_AI_LYRICS handler that powers the
                // row-context-menu "AI Speech 2 Lyrics" entry.
                wxCommandEvent aiEvt(EVT_AI_LYRICS);
                wxPostEvent(GetParent(), aiEvt);
                return;
            } else {
                if (std::find(plugins.begin(), plugins.end(), selected_timing) != plugins.end()) {
                    name = vamp.ProcessPlugin(xml_file, xLightsApp::GetFrame(), selected_timing, vampMedia);
                    if (name != "") {
                        timing_added = true;
                    }
                } else if (selected_timing == "FPP Commands" || selected_timing == "FPP Effects") {
                    bool first = true;
                    wxString subType = selected_timing;
                    wxTextEntryDialog te(this, "Enter a name for the " + selected_timing + " track", wxGetTextFromUserPromptStr, selected_timing);
                    OptimiseDialogPosition(&te);
                    while (first || xml_file->TimingAlreadyExists(selected_timing, xLightsApp::GetFrame()) || selected_timing == "") {
                        first = false;
                        
                        auto base = selected_timing;
                        
                        int suffix = 2;
                        while (xml_file->TimingAlreadyExists(selected_timing, xLightsApp::GetFrame())) {
                            selected_timing = wxString::Format("%s_%d", base, suffix++);
                        }
                        
                        te.SetValue(selected_timing);
                        if (te.ShowModal() == wxID_OK) {
                            selected_timing = te.GetValue();
                            selected_timing = RemoveUnsafeXmlChars(selected_timing);
                        } else {
                            selected_timing = "";
                            break;
                        }
                    }
                    
                    if (selected_timing != "") {
                        xml_file->AddNewTimingSection(selected_timing, xLightsApp::GetFrame(), subType);
                        timing_added = true;
                    }
                    
                } else if (selected_timing == "Empty") {
                    bool first = true;
                    wxTextEntryDialog te(this, "Enter a name for the timing track", wxGetTextFromUserPromptStr, selected_timing);
                    selected_timing = RemoveUnsafeXmlChars(selected_timing);
                    OptimiseDialogPosition(&te);
                    while (first || 
                           xml_file->TimingAlreadyExists(selected_timing, xLightsApp::GetFrame()) || 
                           xml_file->TimingMatchesModelName(selected_timing, xLightsApp::GetFrame()) ||
                           selected_timing == "") {
                        first = false;
                        
                        auto base = selected_timing;
                        
                        int suffix = 2;
                        while (xml_file->TimingAlreadyExists(selected_timing, xLightsApp::GetFrame()) ||
                               xml_file->TimingMatchesModelName(selected_timing, xLightsApp::GetFrame())) {
                            selected_timing = wxString::Format("%s_%d", base, suffix++);
                        }
                        
                        te.SetValue(selected_timing);
                        if (te.ShowModal() == wxID_OK) {
                            selected_timing = te.GetValue();
                            selected_timing = RemoveUnsafeXmlChars(selected_timing);
                        } else {
                            selected_timing = "";
                            break;
                        }
                    }
                    
                    if (selected_timing != "") {
                        xml_file->AddFixedTimingSection(selected_timing, xLightsApp::GetFrame());
                        timing_added = true;
                    }
                } else if (!xml_file->TimingAlreadyExists(selected_timing, xLightsApp::GetFrame())) {
                    name = selected_timing;
                    if (selected_timing == "Metronome") {
                        int base_timing = xml_file->GetFrameMS();
                        wxNumberEntryDialog dlg(this, "Enter metronome timing", "Milliseconds", "Metronome timing", 10 * base_timing, base_timing, 60000);
                        OptimiseDialogPosition(&dlg);
                        if (dlg.ShowModal() == wxID_OK) {
                            int ms = (dlg.GetValue() + base_timing / 2) / base_timing * base_timing;

                            if (ms != dlg.GetValue()) {
                                DisplayWarning(wxString::Format("Timing adjusted to match sequence timing %dms -> %dms", dlg.GetValue(), ms).ToStdString());
                            }
                            wxString ttn = wxString::Format("%dms Metronome", ms);
                            // Suggest a unique name then let user edit it
                            while (xml_file->TimingAlreadyExists(ttn.ToStdString(), xLightsApp::GetFrame())) {
                                ttn = wxString::Format("%dms Metronome_%d", ms, 2);
                                int suffix = 3;
                                while (xml_file->TimingAlreadyExists(ttn.ToStdString(), xLightsApp::GetFrame())) {
                                    ttn = wxString::Format("%dms Metronome_%d", ms, suffix++);
                                }
                            }
                            wxTextEntryDialog te(this, "Enter a name for the timing track", wxGetTextFromUserPromptStr, ttn);
                            OptimiseDialogPosition(&te);
                            if (te.ShowModal() == wxID_OK) {
                                ttn = RemoveUnsafeXmlChars(te.GetValue().ToStdString());
                                if (!ttn.empty() && !xml_file->TimingAlreadyExists(ttn.ToStdString(), xLightsApp::GetFrame())) {
                                    xml_file->AddFixedTimingSection(ttn.ToStdString(), ms, xLightsApp::GetFrame());
                                    timing_added = true;
                                }
                            }
                        }
                    } else if (selected_timing == "Metronome w/ Tags") {
                        int base_timing = xml_file->GetFrameMS();
                        MetronomeLabelDialog dlg(base_timing, this);
                        if (dlg.ShowModal() == wxID_OK) {
                            int ms = (dlg.GetTiming() + base_timing / 2) / base_timing * base_timing;

                            if (ms != dlg.GetTiming()) {
                                DisplayWarning(wxString::Format("Timing adjusted to match sequence timing %dms -> %dms", dlg.GetTiming(), ms).ToStdString());
                            }
                            wxString ttn = wxString::Format("%s%dms Metronome %d Tag", dlg.IsRandomTiming() || dlg.IsRandomTags() ? "Random " : "", ms, dlg.GetTagCount());

                            // Ensure suggested name is unique before presenting to user
                            if (xml_file->TimingAlreadyExists(ttn.ToStdString(), xLightsApp::GetFrame())) {
                                int copyNum = 1;
                                wxString new_ttn = ttn;
                                do {
                                    new_ttn = ttn + wxString::Format("_%d", copyNum++);
                                } while (xml_file->TimingAlreadyExists(new_ttn.ToStdString(), xLightsApp::GetFrame()));
                                ttn = new_ttn;
                            }

                            wxTextEntryDialog te(this, "Enter a name for the timing track", wxGetTextFromUserPromptStr, ttn);
                            OptimiseDialogPosition(&te);
                            if (te.ShowModal() == wxID_OK) {
                                ttn = RemoveUnsafeXmlChars(te.GetValue().ToStdString());
                                if (!ttn.empty() && !xml_file->TimingAlreadyExists(ttn.ToStdString(), xLightsApp::GetFrame())) {
                                    // Get and parse custom tags
                                    std::vector<std::string> customTags = ParseTags(dlg.GetTextLabels());
                                    // If no valid custom tags, use default numbered tags (1, 2, 3, ...)
                                    if (customTags.empty()) {
                                        for (int i = 1; i <= dlg.GetTagCount(); ++i) {
                                            customTags.push_back(std::to_string(i));
                                        }
                                    }

                                    // Add the timing track with custom or default tags
                                    xml_file->AddMetronomeLabelTimingSection(ttn.ToStdString(), ms, customTags,
                                        xLightsApp::GetFrame(),
                                        dlg.GetMinRandomTiming(),
                                        dlg.IsRandomTags());
                                    timing_added = true;
                                }
                            }
                        }
                    } else {
                        xml_file->AddFixedTimingSection(selected_timing, xLightsApp::GetFrame());
                        timing_added = true;
                    }
                } else {
                    DisplayError(wxString::Format("Fixed Timing section %s already exists!", selected_timing).ToStdString());
                }
            }
        }

        if (timing_added) {
            wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
            wxPostEvent(GetParent(), eventRowHeaderChanged);
        }
    } else if (id == ID_ROW_MNU_RENAME_TIMING_TRACK) {
        std::string name = wxGetTextFromUser("What is the new name of the timing track?", "Timing Track Name", element->GetName()).ToStdString();
        name = RemoveUnsafeXmlChars(name);
        if (mSequenceElements->ElementExists(name)) {
            DisplayError("Timing name already exists in sequence as a model or another timing.");
        } else if (name.size() > 0) {
            xLightsApp::GetFrame()->AbortRender(); // stop rendering in case there is an effect referring to the timing track we are about to rename
            std::string oldname = element->GetName();
            xLightsApp::GetFrame()->RenameTimingElement(oldname, name);
        }
    } else if (id == ID_ROW_MNU_GENERATE_SUBDIVIDED_TRACKS) {
        // Generate subdivided timing tracks from the current timing track
        SequenceFile* xml_file = xLightsApp::GetFrame()->CurrentSeqXmlFile;
        std::string originalName = element->GetName();
        EffectLayer* sourceLayer = element->GetEffectLayer(0);

        if (sourceLayer == nullptr || sourceLayer->GetEffectCount() == 0) {
            wxMessageBox("The selected timing track has no timing marks to subdivide.", "No Timing Marks", wxOK | wxICON_WARNING);
            return;
        }

        // Show subdivision options dialog
        SubdivisionOptionsDialog dialog(this);
        if (dialog.ShowModal() != wxID_OK) {
            return;
        }

        // Build vectors based on user selections
        std::vector<int> divisors;
        std::vector<std::string> suffixes;

        if (dialog.GetHalfSelected()) {
            divisors.push_back(2);
            suffixes.push_back(" - 1/2");
        }
        if (dialog.GetThirdSelected()) {
            divisors.push_back(3);
            suffixes.push_back(" - 1/3");
        }
        if (dialog.GetQuarterSelected()) {
            divisors.push_back(4);
            suffixes.push_back(" - 1/4");
        }
        if (dialog.GetSixthSelected()) {
            divisors.push_back(6);
            suffixes.push_back(" - 1/6");
        }
        if (dialog.GetEighthSelected()) {
            divisors.push_back(8);
            suffixes.push_back(" - 1/8");
        }
        if (dialog.GetDoubleSelected()) {
            divisors.push_back(-2);  // negative value indicates multiplication (half-time)
            suffixes.push_back(" - 2x");
        }
        if (dialog.GetQuadrupleSelected()) {
            divisors.push_back(-4);  // negative value indicates multiplication
            suffixes.push_back(" - 4x");
        }
        if (dialog.GetOctupleSelected()) {
            divisors.push_back(-8);  // negative value indicates multiplication
            suffixes.push_back(" - 8x");
        }

        // If no options selected, nothing to do
        if (divisors.empty()) {
            wxMessageBox("No subdivision options selected.", "No Selection", wxOK | wxICON_INFORMATION);
            return;
        }

        ScopedCommandBatch batch(*mSequenceElements, "Generate Subdivided Timing Tracks");

        for (size_t i = 0; i < divisors.size(); i++) {
            int divisor = divisors[i];
            std::string newTrackName = originalName + suffixes[i];

            // Check if track already exists
            if (xml_file->TimingAlreadyExists(newTrackName, xLightsApp::GetFrame())) {
                wxMessageBox("Timing track '" + newTrackName + "' already exists. Skipping.", "Track Exists", wxOK | wxICON_WARNING);
                continue;
            }

            // Create new timing track
            xml_file->AddNewTimingSection(newTrackName, xLightsApp::GetFrame());
            Element* newElement = mSequenceElements->GetElement(newTrackName);

            if (newElement == nullptr) {
                wxMessageBox("Failed to create timing track '" + newTrackName + "'", "Error", wxOK | wxICON_ERROR);
                continue;
            }

            EffectLayer* newLayer = newElement->GetEffectLayer(0);
            if (newLayer == nullptr) {
                wxMessageBox("Failed to get effect layer for '" + newTrackName + "'", "Error", wxOK | wxICON_ERROR);
                continue;
            }

            // Copy and subdivide timing marks
            for (int j = 0; j < sourceLayer->GetEffectCount(); j++) {
                Effect* sourceEffect = sourceLayer->GetEffect(j);
                long startTime = sourceEffect->GetStartTimeMS();
                long endTime = sourceEffect->GetEndTimeMS();
                long duration = endTime - startTime;

                if (divisor > 0) {
                    // Subdivision mode (divide by 2, 3, 4, 6, or 8)
                    float subdivisionDuration = (float)duration / (float)divisor;

                    for (int k = 0; k < divisor; k++) {
                        long newStart = startTime + (long)(subdivisionDuration * k);
                        long newEnd = (k == divisor - 1) ? endTime : startTime + (long)(subdivisionDuration * (k + 1));

                        if (newStart < newEnd) {
                            exec.AddEffect(newLayer, "", "", "", newStart, newEnd, EFFECT_NOT_SELECTED, false, false);
                        }
                    }
                } else {
                    // Combine mode (multiply - combine every N marks)
                    int multiplier = -divisor;  // Convert negative divisor to positive multiplier
                    if (j % multiplier == 0) {
                        // Only add every Nth timing mark, combining the marks in between
                        long nextEndTime = endTime;

                        // Find the end time of the (multiplier-1)th mark ahead
                        for (int m = 1; m < multiplier && (j + m) < sourceLayer->GetEffectCount(); m++) {
                            nextEndTime = sourceLayer->GetEffect(j + m)->GetEndTimeMS();
                        }

                        exec.AddEffect(newLayer, "", "", "", startTime, nextEndTime, EFFECT_NOT_SELECTED, false, false);
                    }
                }
            }
        }

        wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
        wxPostEvent(GetParent(), eventRowHeaderChanged);
    } else if (id == ID_ROW_MNU_GENERATE_FROM_ONSETS) {
        // A2: derive a variable timing track from percussive onsets in
        // the current audio. Marks get a 20 ms nominal width so the
        // existing overlap check doesn't reject adjacent onsets.
        SequenceFile* xml_file = xLightsApp::GetFrame()->CurrentSeqXmlFile;
        if (xml_file == nullptr || xml_file->GetMedia() == nullptr) {
            DisplayError("No audio media loaded — cannot detect onsets.");
            return;
        }
        AudioManager* media = xml_file->GetMedia();
        wxSetCursor(wxCURSOR_WAIT);
        std::vector<long> onsets = DetectOnsets(media);
        wxSetCursor(wxCURSOR_ARROW);
        if (onsets.empty()) {
            DisplayError("No onsets detected in the current audio.");
            return;
        }

        std::string trackName = "Onsets";
        int suffix = 2;
        while (xml_file->TimingAlreadyExists(trackName, xLightsApp::GetFrame())) {
            trackName = wxString::Format("Onsets_%d", suffix++).ToStdString();
        }
        xml_file->AddNewTimingSection(trackName, xLightsApp::GetFrame());
        Element* newElement = mSequenceElements->GetElement(trackName);
        if (newElement == nullptr) {
            DisplayError("Failed to create timing track '" + trackName + "'");
            return;
        }
        EffectLayer* layer = newElement->GetEffectLayer(0);
        if (layer == nullptr) {
            DisplayError("Failed to get effect layer for '" + trackName + "'");
            return;
        }
        long lengthMS = media->LengthMS();
        // Each mark spans from one onset to the next (last one runs
        // to track end) — matches the back-to-back idiom that fixed
        // timing tracks like "100ms" use, and lets effects snap to
        // the full region between beats.
        for (size_t i = 0; i < onsets.size(); i++) {
            long start = onsets[i];
            long end = (i + 1 < onsets.size()) ? onsets[i + 1] : lengthMS;
            if (end <= start) continue;
            exec.AddEffect(layer, "", "", "", start, end, EFFECT_NOT_SELECTED, false, false);
        }

        wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
        wxPostEvent(GetParent(), eventRowHeaderChanged);
    } else if (id == ID_ROW_MNU_GENERATE_FROM_CHORDS) {
        // A9: detect chord progression + key, offer to create a
        // variable timing track whose mark labels are chord names.
        SequenceFile* xml_file = xLightsApp::GetFrame()->CurrentSeqXmlFile;
        if (xml_file == nullptr || xml_file->GetMedia() == nullptr) {
            DisplayError("No audio media loaded — cannot detect chords.");
            return;
        }
        AudioManager* media = xml_file->GetMedia();
        wxSetCursor(wxCURSOR_WAIT);
        HarmonyAnalysis harmony = DetectChords(media);
        wxSetCursor(wxCURSOR_ARROW);
        if (harmony.chords.empty()) {
            DisplayError("Could not detect chords in the current audio.");
            return;
        }

        wxString preview;
        int previewCount = std::min<int>(12, int(harmony.chords.size()));
        for (int i = 0; i < previewCount; i++) {
            if (i > 0) preview += " → ";
            preview += harmony.chords[i].name;
        }
        wxString prompt = wxString::Format(
            "Detected key: %s\nSegments: %d\n\nOpening progression:\n%s\n\n"
            "Create a timing track with chord-labelled marks?",
            harmony.key.empty() ? "(unknown)" : harmony.key,
            int(harmony.chords.size()), preview);
        if (wxMessageBox(prompt, "Detected Chords", wxYES_NO | wxICON_INFORMATION) != wxYES) {
            return;
        }

        std::string trackName = harmony.key.empty()
            ? std::string("Chords")
            : std::string("Chords in ") + harmony.key;
        int suffix = 2;
        std::string tryName = trackName;
        while (xml_file->TimingAlreadyExists(tryName, xLightsApp::GetFrame())) {
            tryName = wxString::Format("%s_%d", trackName, suffix++).ToStdString();
        }
        trackName = tryName;

        xml_file->AddNewTimingSection(trackName, xLightsApp::GetFrame());
        Element* newElement = mSequenceElements->GetElement(trackName);
        if (newElement == nullptr) {
            DisplayError("Failed to create timing track '" + trackName + "'");
            return;
        }
        EffectLayer* layer = newElement->GetEffectLayer(0);
        if (layer == nullptr) {
            DisplayError("Failed to get effect layer for '" + trackName + "'");
            return;
        }
        long lengthMS = media->LengthMS();
        long prevEnd = 0;
        for (const auto& seg : harmony.chords) {
            long s = std::max(long(seg.startMS), prevEnd);
            long e = std::min(long(seg.endMS), lengthMS);
            if (e <= s) continue;
            exec.AddEffect(layer, seg.name, "", "", s, e, EFFECT_NOT_SELECTED, false, false);
            prevEnd = e;
        }

        wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
        wxPostEvent(GetParent(), eventRowHeaderChanged);
    } else if (id == ID_ROW_MNU_GENERATE_FROM_TEMPO) {
        // A4: detect BPM, confirm, then add a fixed timing track with
        // one mark per beat.
        SequenceFile* xml_file = xLightsApp::GetFrame()->CurrentSeqXmlFile;
        if (xml_file == nullptr || xml_file->GetMedia() == nullptr) {
            DisplayError("No audio media loaded — cannot detect tempo.");
            return;
        }
        AudioManager* media = xml_file->GetMedia();
        wxSetCursor(wxCURSOR_WAIT);
        TempoResult tempo = DetectTempo(media);
        wxSetCursor(wxCURSOR_ARROW);
        if (tempo.beatMS.empty() || tempo.bpm <= 0) {
            DisplayError("Could not detect a tempo in the current audio.");
            return;
        }

        wxString prompt = wxString::Format(
            "Detected tempo: %.1f BPM\nConfidence: %.0f%%\nBeats: %d\n\nCreate a timing track with one mark per beat?",
            tempo.bpm, tempo.confidence * 100.0f, int(tempo.beatMS.size()));
        if (wxMessageBox(prompt, "Detected Tempo", wxYES_NO | wxICON_INFORMATION) != wxYES) {
            return;
        }

        std::string trackName = wxString::Format("Tempo (%d BPM)", int(std::round(tempo.bpm))).ToStdString();
        int suffix = 2;
        while (xml_file->TimingAlreadyExists(trackName, xLightsApp::GetFrame())) {
            trackName = wxString::Format("Tempo (%d BPM)_%d", int(std::round(tempo.bpm)), suffix++).ToStdString();
        }
        xml_file->AddNewTimingSection(trackName, xLightsApp::GetFrame());
        Element* newElement = mSequenceElements->GetElement(trackName);
        if (newElement == nullptr) {
            DisplayError("Failed to create timing track '" + trackName + "'");
            return;
        }
        EffectLayer* layer = newElement->GetEffectLayer(0);
        if (layer == nullptr) {
            DisplayError("Failed to get effect layer for '" + trackName + "'");
            return;
        }
        long lengthMS = media->LengthMS();
        // Back-to-back marks: each beat region runs to the next beat
        // (last one to track end) so effects can snap to the full
        // bar segment, not just a 20 ms tick at the downbeat.
        for (size_t i = 0; i < tempo.beatMS.size(); i++) {
            long start = tempo.beatMS[i];
            long end = (i + 1 < tempo.beatMS.size())
                ? tempo.beatMS[i + 1]
                : lengthMS;
            if (end <= start) continue;
            exec.AddEffect(layer, "", "", "", start, end, EFFECT_NOT_SELECTED, false, false);
        }

        wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
        wxPostEvent(GetParent(), eventRowHeaderChanged);
    } else if (id == ID_ROW_MNU_DELETE_TIMING_TRACK) {
        wxString prompt = wxString::Format("Delete 'Timing Track '%s'?", element->GetName());
        wxString caption = "Confirm Timing Track Deletion";

        int answer = wxMessageBox(prompt, caption, wxYES_NO);
        if (answer == wxYES) {
            xLightsApp::GetFrame()->AbortRender(); // stop rendering in case there is an effect referring to the timing track we are about to delete
            mSequenceElements->get_undo_mgr().CreateUndoStep();
            ElementEdits::DeleteElement(*mSequenceElements, element->GetModelName());
            wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
            wxPostEvent(GetParent(), eventRowHeaderChanged);
        }
    } else if (id == ID_ROW_MNU_UNFIX_TIMING_TRACK) {
        mSequenceElements->get_undo_mgr().CreateUndoStep();
        ElementEdits::SetTimingFixed(*mSequenceElements, dynamic_cast<TimingElement*>(element), 0);
    } else if (id == ID_ROW_MNU_EXPORT_TIMING_TRACK) {
        wxLogNull logNo; // kludge: avoid "error 0" message from wxWidgets after new file is written
        wxString filetypes;
        if (mSequenceElements->GetElement(element->GetName())->GetEffectLayerCount() == 3) {
            filetypes = "Timing files (*.xtiming)|*.xtiming|Papagayo files (*.pgo)|*.pgo";
        } else {
            filetypes = "Timing files (*.xtiming)|*.xtiming";
        }
        wxString filename = wxFileSelector(_("Choose output file"), wxEmptyString, element->GetModelName(), wxEmptyString, filetypes, wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
        if (filename.IsEmpty())
            return;
        wxFileName fn(filename);
        TimingElement* te = dynamic_cast<TimingElement*>(element);
        if (fn.GetExt().Lower() == "xtiming") {
            SelectTimingsDialog dlg(this);
            for (int i = 0; i < mSequenceElements->GetNumberOfTimingElements(); i++) {
                TimingElement* te2 = mSequenceElements->GetTimingElement(i);
                dlg.CheckListBox_Timings->Insert(te2->GetName(), i);
                if (te2->GetName() == element->GetName()) {
                    dlg.CheckListBox_Timings->Check(i);
                }
            }
            OptimiseDialogPosition(&dlg);
            if (mSequenceElements->GetNumberOfTimingElements() == 1 || dlg.ShowModal() == wxID_OK) {
                wxArrayInt sel;
                dlg.CheckListBox_Timings->GetCheckedItems(sel);

                if (sel.size() > 0) {
                    wxFile f(filename);
                    spdlog::info("Saving to xtiming file {}.", (const char*)filename.c_str());
                    if (!f.Create(filename, true) || !f.IsOpened()) {
                        DisplayError(ToStdString(wxString::Format("Unable to create file %s. Error %d", filename, f.GetLastError())));
                        return;
                    }
                    wxString v = xlights_version_string;
                    f.Write("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n");
                    if (sel.size() > 1) {
                        f.Write("<timings>\n");
                    }
                    for (size_t i = 0; i < dlg.CheckListBox_Timings->GetCount(); i++) {
                        if (dlg.CheckListBox_Timings->IsChecked(i)) {
                            TimingElement* tee = dynamic_cast<TimingElement*>(mSequenceElements->GetElement(ToStdString(dlg.CheckListBox_Timings->GetString(i))));

                            wxString td = wxString(tee->GetExport().c_str());
                            f.Write("<timing ");
                            f.Write(wxString::Format("name=\"%s\" ", XmlSafe(tee->GetName())));
                            f.Write(wxString::Format("subType=\"%s\" ", tee->GetSubType()));
                            f.Write(wxString::Format("SourceVersion=\"%s\">\n", v));
                            f.Write(td);
                            f.Write("</timing>\n");
                        }
                    }
                    if (sel.size() > 1) {
                        f.Write("</timings>\n");
                    }
                    f.Close();
                }
            }
        } else if (fn.GetExt().Lower() == "pgo") {
            wxFile f(filename);
            spdlog::info("Saving to papagayo file {}.", (const char*)filename.c_str());
            if (!f.Create(filename, true) || !f.IsOpened()) {
                DisplayError(ToStdString(wxString::Format("Unable to create file %s. Error %d\n", filename, f.GetLastError())));
                return;
            }
            wxString td = wxString(te->GetPapagayoExport(mSequenceElements->GetFrequency()).c_str());
            f.Write(td);
            f.Close();
        }
    } else if (id == ID_ROW_MNU_IMPORT_TIMING_TRACK) {
        wxCommandEvent playEvent(EVT_IMPORT_TIMING);
        wxPostEvent(GetParent(), playEvent);
    } else if (id == ID_ROW_MNU_IMPORT_NOTES) {
        wxCommandEvent importNotesEvent(EVT_IMPORT_NOTES);
        wxPostEvent(GetParent(), importNotesEvent);
    } else if (id == ID_ROW_MNU_AI_LYRICS) {
        wxCommandEvent aiLyricsEvent(EVT_AI_LYRICS);
        wxPostEvent(GetParent(), aiLyricsEvent);
    } else if (id == ID_ROW_MNU_IMPORT_LYRICS) {
        ImportLyrics(mSequenceElements, dynamic_cast<TimingElement*>(element), GetParent());
    } else if (id == ID_ROW_MNU_SEARCH_LYRICS_ONLINE) {
        ImportSyncedLyrics(mSequenceElements, dynamic_cast<TimingElement*>(element), GetParent());
    } else if (id == ID_ROW_MNU_BREAKDOWN_TIMING_PHRASES) {
        int result = wxOK;
        if (element->GetEffectLayerCount() > 1) {
            result = wxMessageBox("Breakdown phrases? Any existing words and phonemes will be deleted.", "Confirm Action", wxOK | wxCANCEL | wxCENTER);
        }
        if (result == wxOK) {
            BreakdownTimingPhrases(dynamic_cast<TimingElement*>(element));
        }
    } else if (id == ID_ROW_MNU_BREAKDOWN_TIMING_WORDS) {
        int result = wxOK;
        if (element->GetEffectLayerCount() > 2) {
            result = wxMessageBox("Breakdown words? Any existing phonemes will be deleted.", "Confirm Action", wxOK | wxCANCEL | wxCENTER);
        }
        if (result == wxOK) {
            BreakdownTimingWords(dynamic_cast<TimingElement*>(element));
        }
    } else if (id == ID_ROW_MNU_REMOVE_TIMING_WORDS) {
        auto te = dynamic_cast<TimingElement*>(element);
        if (te != nullptr) {
            mSequenceElements->get_undo_mgr().CreateUndoStep();
            exec.RemoveLayer(te, 1);
        }
    } else if (id == ID_ROW_MNU_REMOVE_TIMING_PHONEMES) {
        auto te = dynamic_cast<TimingElement*>(element);
        if (te != nullptr) {
            mSequenceElements->get_undo_mgr().CreateUndoStep();
            exec.RemoveLayer(te, 2);
        }
    } else if (id == ID_ROW_MNU_FOLDTIMING) {
        static_cast<MainSequencer*>(GetParent())->SetTimingRowsFolded(!mSequenceElements->GetTimingRowsFolded());
    } else if (id == ID_ROW_MNU_HIDEALLTIMING) {
        mSequenceElements->HideAllTimingTracks(true);
        wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
        wxPostEvent(GetParent(), eventRowHeaderChanged);
    } else if (id == ID_ROW_MNU_SHOWALLTIMING) {
        mSequenceElements->HideAllTimingTracks(false);
        wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
        wxPostEvent(GetParent(), eventRowHeaderChanged);
    } else if (id == ID_ROW_MNU_HIDE_UNUSED_SUBMODELS) {
        mSequenceElements->SetHideUnusedSubmodels(true);
        GetXLightsConfig()->Write("HideUnusedSubmodels", true);
        wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
        wxPostEvent(GetParent(), eventRowHeaderChanged);
    } else if (id == ID_ROW_MNU_SHOW_ALL_SUBMODELS) {
        mSequenceElements->SetHideUnusedSubmodels(false);
        GetXLightsConfig()->Write("HideUnusedSubmodels", false);
        wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
        wxPostEvent(GetParent(), eventRowHeaderChanged);
    } else if (id == ID_ROW_MNU_REMOVE_TIMING_WORDS_PHONEMES) {
        auto te = dynamic_cast<TimingElement*>(element);
        if (te != nullptr) {
            mSequenceElements->get_undo_mgr().CreateUndoStep();
            exec.RemoveLayer(te, 2);
            exec.RemoveLayer(te, 1);
        }
    } else if (id == ID_ROW_MNU_CREATE_SONG_REGIONS) {
        TimingElement* te = dynamic_cast<TimingElement*>(element);
        if (te != nullptr && mSequenceElements != nullptr) {
            EffectLayer* el = te->GetEffectLayer(0);
            if (el != nullptr && el->GetEffectCount() > 0) {
                SongStructureManager& ssm = mSequenceElements->GetSongStructureManager();

                if (ssm.GetViewCount() > 0 || ssm.AnyViewHasRegions()) {
                    int result = wxMessageBox(
                        "This will replace existing song structure views and regions. Continue?",
                        "Create Song Regions", wxYES_NO | wxICON_QUESTION, this);
                    if (result != wxYES) {
                        return;
                    }
                }

                int seqEndMS = mSequenceElements->GetSequenceEnd();
                int regionId = 1;
                int colorIdx = 0;
                int lastEndMS = 0;

                std::vector<SongStructureRegion> regions;

                for (int k = 0; k < el->GetEffectCount(); ++k) {
                    Effect* eff = el->GetEffect(k);
                    int markStart = eff->GetStartTimeMS();
                    int markEnd = eff->GetEndTimeMS();

                    std::string label = eff->GetEffectName();
                    if (label.empty()) {
                        label = wxString::Format("Region %d", k + 1).ToStdString();
                    }

                    if (markStart > lastEndMS) {
                        regions.emplace_back(regionId++, lastEndMS, markStart, "", 0x40808080);
                    }

                    uint32_t color = SongStructureManager::GetPaletteColor(colorIdx % SongStructureManager::PALETTE_SIZE);
                    regions.emplace_back(regionId++, markStart, markEnd, label, color);
                    colorIdx++;

                    lastEndMS = markEnd;
                }

                if (lastEndMS < seqEndMS) {
                    regions.emplace_back(regionId++, lastEndMS, seqEndMS, "", 0x40808080);
                }

                mSequenceElements->get_undo_mgr().CreateUndoStep();
                ElementEdits::EditSongStructure(*mSequenceElements, [&](SongStructureManager& m) {
                    m.Clear();
                    m.SetActiveView(m.AddView("Default"));
                    m.SetRegions(regions);
                });

                wxCommandEvent eventSequenceChanged(EVT_SEQUENCE_CHANGED);
                wxPostEvent(GetParent(), eventSequenceChanged);
                MainSequencer* ms = dynamic_cast<MainSequencer*>(GetParent());
                if (ms != nullptr) {
                    ms->PanelTimeLine->Refresh(false);
                    if (ms->PanelEffectGrid) ms->PanelEffectGrid->Refresh(false);
                }
            }
        }
    } else if (id == ID_ROW_MNU_EXPORT_MODEL) {
        wxCommandEvent playEvent(EVT_EXPORT_MODEL);
        playEvent.SetInt(0);
        playEvent.SetString(element->GetModelName());
        wxPostEvent(GetParent(), playEvent);
    } else if (id == ID_ROW_MNU_EXPORT_RENDERED_MODEL) {
        wxCommandEvent playEvent(EVT_EXPORT_MODEL);
        playEvent.SetInt(1);
        playEvent.SetString(element->GetModelName());
        wxPostEvent(GetParent(), playEvent);
    } else if (id == ID_ROW_MNU_RENDERDISABLE_MODEL) {
        // Like an effect's render-disable, not an undo step.
        ElementEdits::SetRenderDisabled(*mSequenceElements, element, true, false);
        wxCommandEvent eventForceRefresh(EVT_FORCE_SEQUENCER_REFRESH);
        wxPostEvent(GetParent(), eventForceRefresh);
    } else if (id == ID_ROW_MNU_RENDERENABLE_MODEL) {
        ElementEdits::SetRenderDisabled(*mSequenceElements, element, false, false);
        wxCommandEvent eventForceRefresh(EVT_FORCE_SEQUENCER_REFRESH);
        wxPostEvent(GetParent(), eventForceRefresh);
    } else if (id == ID_ROW_MNU_RENDERENABLE_ALL) {
        for (int i = 0; i < (int)mSequenceElements->GetElementCount(); ++i) {
            auto e = mSequenceElements->GetElement(i);
            if (e->IsRenderDisabled()) {
                ElementEdits::SetRenderDisabled(*mSequenceElements, e, false, false);
            }
        }
        wxCommandEvent eventForceRefresh(EVT_FORCE_SEQUENCER_REFRESH);
        wxPostEvent(GetParent(), eventForceRefresh);
    } else if (id == ID_ROW_MNU_EXPORT_MODEL_SELECTED_EFFECTS) {
        int startFrame = element->GetFirstSelectedEffectStartMS();
        int endFrame = element->GetLastSelectedEffectEndMS();
        if (startFrame != -1 && endFrame != -1) {
            SequenceFile* xml_file = xLightsApp::GetFrame()->CurrentSeqXmlFile;
            startFrame /= xml_file->GetFrameMS();
            endFrame /= xml_file->GetFrameMS();
            wxCommandEvent playEvent(EVT_EXPORT_MODEL);
            playEvent.SetInt(0);
            playEvent.SetString(element->GetModelName() + wxString::Format("|%d|%d", startFrame, endFrame));
            wxPostEvent(GetParent(), playEvent);
        }
    } else if (id == ID_ROW_MNU_EXPORT_RENDERED_MODEL_SELECTED_EFFECTS) {
        int startFrame = element->GetFirstSelectedEffectStartMS();
        int endFrame = element->GetLastSelectedEffectEndMS();
        if (startFrame != -1 && endFrame != -1) {
            SequenceFile* xml_file = xLightsApp::GetFrame()->CurrentSeqXmlFile;
            startFrame /= xml_file->GetFrameMS();
            endFrame /= xml_file->GetFrameMS();
            wxCommandEvent playEvent(EVT_EXPORT_MODEL);
            playEvent.SetInt(1);
            playEvent.SetString(element->GetModelName() + wxString::Format("|%d|%d", startFrame, endFrame));
            wxPostEvent(GetParent(), playEvent);
        }
    } else if (id == ID_ROW_MNU_PLAY_MODEL) {
        wxCommandEvent playEvent(EVT_PLAY_MODEL);
        playEvent.SetString(element->GetModelName());
        wxPostEvent(GetParent(), playEvent);
    } else if (id == ID_ROW_MNU_CUT_ROW) {
        wxCommandEvent cutRowEvent(EVT_CUT_MODEL_EFFECTS);
        cutRowEvent.SetInt(mSelectedRow);
        wxPostEvent(GetParent(), cutRowEvent);
        mCanPaste = true;
    } else if (id == ID_ROW_MNU_CUT_MODEL) {
        wxCommandEvent cutRowEvent(EVT_CUT_MODEL_EFFECTS);
        cutRowEvent.SetInt(mSelectedRow);
        cutRowEvent.SetString("All");
        wxPostEvent(GetParent(), cutRowEvent);
        mCanPaste = true;
    } else if (id == ID_ROW_MNU_COPY_ROW) {
        wxCommandEvent copyRowEvent(EVT_COPY_MODEL_EFFECTS);
        copyRowEvent.SetInt(mSelectedRow);
        wxPostEvent(GetParent(), copyRowEvent);
        mCanPaste = true;
    } else if (id == ID_ROW_MNU_COPY_MODEL) {
        wxCommandEvent copyRowEvent(EVT_COPY_MODEL_EFFECTS);
        copyRowEvent.SetInt(mSelectedRow);
        copyRowEvent.SetString("All");
        wxPostEvent(GetParent(), copyRowEvent);
        mCanPaste = true;
    } else if (id == ID_ROW_MNU_COPY_MODEL_INCL_SUBMODELS) {
        wxCommandEvent copyRowEvent(EVT_COPY_MODEL_EFFECTS);
        copyRowEvent.SetInt(mSelectedRow);
        copyRowEvent.SetString("AllInclSub");
        wxPostEvent(GetParent(), copyRowEvent);
        mCanPaste = true;
    } else if (id == ID_ROW_MNU_COPY_MODEL_TO_MODELS) {
        wxCommandEvent evt(EVT_COPY_MODEL_EFFECTS_TO_MODELS);
        evt.SetInt(mSelectedRow);
        wxPostEvent(GetParent(), evt);
    } else if (id == ID_ROW_MNU_DELETE_ROW_EFFECTS) {
        wxCommandEvent eventUnSelected(EVT_UNSELECTED_EFFECT);
        m_parent->ProcessWindowEvent(eventUnSelected);
        xLightsApp::GetFrame()->AbortRender();
        mSequenceElements->get_undo_mgr().CreateUndoStep();
        if (layer_index < (int)element->GetEffectLayerCount()) {
            if (ri->nodeIndex == -1) {
                element->GetEffectLayer(layer_index)->RemoveAllEffects(&mSequenceElements->get_undo_mgr());
            } else {
                StrandElement* se = (StrandElement*)element;
                NodeLayer* nl = se->GetNodeLayer(ri->nodeIndex, false);
                if (nl != nullptr) {
                    nl->RemoveAllEffects(&mSequenceElements->get_undo_mgr());
                }
            }
        }
    } else if (id == ID_ROW_MNU_SELECT_ROW_EFFECTS) {
        if (layer_index < (int)element->GetEffectLayerCount()) {
            if (ri->nodeIndex == -1) {
                element->GetEffectLayer(layer_index)->SelectAllEffects();
            } else {
                StrandElement* se = (StrandElement*)element;
                NodeLayer* nl = se->GetNodeLayer(ri->nodeIndex, false);
                if (nl != nullptr) {
                    nl->SelectAllEffects();
                }
            }
        }
    } else if (id == ID_ROW_MNU_ROW_CONVERTTOPERMODEL) {
        mSequenceElements->get_undo_mgr().CreateUndoStep();
        xLightsApp::GetFrame()->AbortRender();
        if (layer_index < (int)element->GetEffectLayerCount()) {
            if (ri->nodeIndex == -1) {
                element->GetEffectLayer(layer_index)->ConvertEffectsToPerModel(mSequenceElements->get_undo_mgr());
            } else {
                StrandElement* se = (StrandElement*)element;
                NodeLayer* nl = se->GetNodeLayer(ri->nodeIndex, false);
                if (nl != nullptr) {
                    nl->ConvertEffectsToPerModel(mSequenceElements->get_undo_mgr());
                }
            }
        }
        wxCommandEvent eventForceRefresh(EVT_FORCE_SEQUENCER_REFRESH);
        wxPostEvent(GetParent(), eventForceRefresh);
        xLightsApp::GetFrame()->RenderEffectForModel(element->GetModelName(), 0, 99999999);
        RefreshSelectedEffectPanelIfOnElement(element);
    } else if (id == ID_ROW_MNU_MODEL_CONVERTTOPERMODEL) {
        mSequenceElements->get_undo_mgr().CreateUndoStep();
        xLightsApp::GetFrame()->AbortRender();
        for (int i = 0; i < (int)element->GetEffectLayerCount(); i++) {
            element->GetEffectLayer(i)->ConvertEffectsToPerModel(mSequenceElements->get_undo_mgr());
        }

        wxCommandEvent eventForceRefresh(EVT_FORCE_SEQUENCER_REFRESH);
        wxPostEvent(GetParent(), eventForceRefresh);
        xLightsApp::GetFrame()->RenderEffectForModel(element->GetModelName(), 0, 99999999);
        RefreshSelectedEffectPanelIfOnElement(element);
    } else if (id == ID_ROW_MNU_SELECT_MODEL_EFFECTS) {
        for (int i = 0; i < (int)element->GetEffectLayerCount(); i++) {
            element->GetEffectLayer(i)->SelectAllEffects();
        }
    } else if (id == ID_ROW_MNU_SELECT_MODEL_EFFECTS_INCL_SUBMODELS) {
        ModelElement* me = dynamic_cast<ModelElement*>(element);
        if (me == nullptr) {
            if (auto* se = dynamic_cast<SubModelElement*>(element)) me = se->GetModelElement();
        }
        if (me != nullptr) {
            for (int i = 0; i < (int)me->GetEffectLayerCount(); i++) {
                me->GetEffectLayer(i)->SelectAllEffects();
            }
            for (int s = 0; s < me->GetSubModelCount(); s++) {
                SubModelElement* se = me->GetSubModel(s);
                if (se == nullptr) continue;
                for (int i = 0; i < (int)se->GetEffectLayerCount(); i++) {
                    se->GetEffectLayer(i)->SelectAllEffects();
                }
            }
        }
    } else if (id == ID_ROW_MNU_SELECT_TIMING_EFFECTS) {
        for (int i = 0; i < (int)element->GetEffectLayerCount(); i++) {
            element->GetEffectLayer(i)->SelectAllEffects();
        }
    } else if (id == ID_ROW_MNU_ADD_TIMING_TRACK_ALL_VIEWS) {
        mSequenceElements->get_undo_mgr().CreateUndoStep();
        xLightsApp::GetFrame()->AbortRender();
        for (int i = 0; i < (int)mSequenceElements->GetElementCount(); i++) {
            Element* e = mSequenceElements->GetElement(i);
            if (e->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
                if (e->GetVisible()) {
                    mSequenceElements->AddTimingToAllViews(e->GetName());
                }
            }
        }
    } else if (id == ID_ROW_MNU_DELETE_MODEL_EFFECTS) {
        wxCommandEvent eventUnSelected(EVT_UNSELECTED_EFFECT);
        m_parent->ProcessWindowEvent(eventUnSelected);
        mSequenceElements->get_undo_mgr().CreateUndoStep();
        xLightsApp::GetFrame()->AbortRender();
        for (int i = 0; i < (int)element->GetEffectLayerCount(); ++i) {
            if (element->GetEffectLayer(i)->GetEffectCount() > 0) {
                element->GetEffectLayer(i)->RemoveAllEffects(&mSequenceElements->get_undo_mgr());
            }
        }
    } else if (id == ID_ROW_MNU_DELETE_MODEL_SUBMODEL_EFFECTS) {
        wxCommandEvent eventUnSelected(EVT_UNSELECTED_EFFECT);
        m_parent->ProcessWindowEvent(eventUnSelected);
        mSequenceElements->get_undo_mgr().CreateUndoStep();
        xLightsApp::GetFrame()->AbortRender();
        ModelElement* me = dynamic_cast<ModelElement*>(element);
        if (me == nullptr) {
            SubModelElement* se = dynamic_cast<SubModelElement*>(element);
            me = se->GetModelElement();
        }
        if (me != nullptr) {
            for (int s = 0; s < (int)me->GetSubModelCount(); ++s) {
                auto se = me->GetSubModel(s);
                if (se != nullptr) {
                    for (int i = 0; i < (int)se->GetEffectLayerCount(); ++i) {
                        if (se->GetEffectLayer(i)->GetEffectCount() > 0) {
                            se->GetEffectLayer(i)->RemoveAllEffects(&mSequenceElements->get_undo_mgr());
                        }
                    }
                }
            }
        }
    } else if (id == ID_ROW_MNU_DELETE_MODEL_STRAND_EFFECTS) {
        wxCommandEvent eventUnSelected(EVT_UNSELECTED_EFFECT);
        m_parent->ProcessWindowEvent(eventUnSelected);
        mSequenceElements->get_undo_mgr().CreateUndoStep();
        xLightsApp::GetFrame()->AbortRender();
        auto me = dynamic_cast<ModelElement*>(element);
        if (me != nullptr) {
            for (int s = 0; s < (int)me->GetStrandCount(); ++s) {
                auto se = me->GetStrand(s);
                if (se != nullptr) {
                    for (int i = 0; i < (int)se->GetEffectLayerCount(); ++i) {
                        if (se->GetEffectLayer(i)->GetEffectCount() > 0) {
                            se->GetEffectLayer(i)->RemoveAllEffects(&mSequenceElements->get_undo_mgr());
                        }
                    }
                }
            }
        }
    } else if (id == ID_ROW_MNU_DELETE_MODEL_NODE_EFFECTS) {
        wxCommandEvent eventUnSelected(EVT_UNSELECTED_EFFECT);
        m_parent->ProcessWindowEvent(eventUnSelected);
        mSequenceElements->get_undo_mgr().CreateUndoStep();
        auto me = dynamic_cast<ModelElement*>(element);
        if (me != nullptr) {
            for (int s = 0; s < (int)me->GetStrandCount(); ++s) {
                auto se = me->GetStrand(s);
                if (se != nullptr) {
                    for (int n = 0; n < (int)se->GetNodeLayerCount(); ++n) {
                        if (se->GetNodeLayer(n)->GetEffectCount() > 0) {
                            se->GetNodeLayer(n)->RemoveAllEffects(&mSequenceElements->get_undo_mgr());
                        }
                    }
                }
            }
        }

        // force redraw
        wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
        wxPostEvent(GetParent(), eventRowHeaderChanged);

    } else if (id == ID_ROW_MNU_PASTE_ROW) {
        wxCommandEvent pasteRowEvent(EVT_PASTE_MODEL_EFFECTS);
        pasteRowEvent.SetInt(mSelectedRow);
        wxPostEvent(GetParent(), pasteRowEvent);
    } else if (id == ID_ROW_MNU_PASTE_MODEL) {
        wxCommandEvent pasteRowEvent(EVT_PASTE_MODEL_EFFECTS_WITH_SUB_LAYERS);
        pasteRowEvent.SetInt(mSelectedRow);
        wxPostEvent(GetParent(), pasteRowEvent);
    } else if (id == ID_ROW_MNU_TOGGLE_STRANDS) {
        ModelElement* me = dynamic_cast<ModelElement*>(element);
        if (me == nullptr) {
            SubModelElement* se = dynamic_cast<SubModelElement*>(element);
            me = se->GetModelElement();
        }
        if (me != nullptr) {
            bool show = !me->ShowStrands();
            me->ShowStrands(show);
            if (show) me->ShowSubModels(true);
            wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
            eventRowHeaderChanged.SetString(element->GetModelName());
            wxPostEvent(GetParent(), eventRowHeaderChanged);
        }
    } else if (id == ID_ROW_MNU_SHOW_EFFECTS) {
        spdlog::debug("RowHeading::OnLayerPopup Show effects.");
        int view = mSequenceElements->GetCurrentView();
        for (int i = 0; i < (int)mSequenceElements->GetElementCount(view); ++i) {
            Element* e = mSequenceElements->GetElement(i, view);
            if (e != nullptr && e->GetType() != ElementType::ELEMENT_TYPE_TIMING) {
                if (ExpandElementIfEffects(e)) {
                    ModelElement* me = dynamic_cast<ModelElement*>(e);
                    if (me != nullptr) {
                        me->ShowStrands(true);
                        me->ShowSubModels(true);
                    }
                }
            }
        }
    } else if (id == ID_ROW_MNU_COLLAPSEALLMODELS) {
        spdlog::debug("RowHeading::OnLayerPopup Collapse all models.");
        int view = mSequenceElements->GetCurrentView();

        for (int i = 0; i < (int)mSequenceElements->GetElementCount(view); ++i) {
            Element* e = mSequenceElements->GetElement(i, view);
            if (e != nullptr && e->GetType() != ElementType::ELEMENT_TYPE_TIMING) {
                ModelElement* me = dynamic_cast<ModelElement*>(e);
                if (me != nullptr) {
                    me->ShowStrands(false);
                    me->ShowSubModels(false);
                }
            }
        }
        wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
        wxPostEvent(GetParent(), eventRowHeaderChanged);
    } else if (id == ID_ROW_MNU_COLLAPSEALLLAYERS) {
        spdlog::debug("RowHeading::OnLayerPopup Collapse all layers.");

        int view = mSequenceElements->GetCurrentView();
        for (int i = 0; i < (int)mSequenceElements->GetElementCount(view); ++i) {
            Element* e = mSequenceElements->GetElement(i, view);
            if (e != nullptr) {
                e->SetCollapsed(true);
            }
        }
        for (int i = 0; i < mSequenceElements->GetNumberOfTimingElements(); ++i) {
            TimingElement* te = mSequenceElements->GetTimingElement(i);
            if (te != nullptr) {
                te->SetCollapsed(true);
            }
        }
        wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
        wxPostEvent(GetParent(), eventRowHeaderChanged);
    } else if (id == ID_ROW_MNU_TOGGLE_NODES) {
        StrandElement* se = dynamic_cast<StrandElement*>(element);
        if (se != nullptr) {
            se->ShowNodes(!se->ShowNodes());
            wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
            wxPostEvent(GetParent(), eventRowHeaderChanged);
        }
    } else if (id == ID_ROW_MNU_CONVERT_TO_EFFECTS) {
        wxCommandEvent evt(EVT_CONVERT_DATA_TO_EFFECTS);
        evt.SetClientData(element);
        int i = ((ri->strandIndex << 16) & 0xFFFF0000) + (ri->nodeIndex & 0xFFFF);
        evt.SetInt(i);
        wxPostEvent(GetParent(), evt);
    } else if (id == ID_ROW_MNU_CREATE_TIMING_FROM_EFFECTS) {
        SequenceFile* xml_file = xLightsApp::GetFrame()->CurrentSeqXmlFile;
        if (xml_file == nullptr)
            return;

        wxString selectedTiming = "FromEffects";
        auto base = selectedTiming;

        int suffix = 2;
        while (xml_file->TimingAlreadyExists(selectedTiming, xLightsApp::GetFrame())) {
            selectedTiming = wxString::Format("%s_%d", base, suffix++);
        }
        ScopedCommandBatch batch(*mSequenceElements, "Create Timing From Effects");
        xml_file->AddFixedTimingSection(selectedTiming, xLightsApp::GetFrame());
        auto te = mSequenceElements->GetTimingElement(selectedTiming);
        if (te != nullptr) {
            auto tl = te->GetEffectLayer(0);

            if (tl != nullptr) {
                if (layer_index < (int)element->GetEffectLayerCount()) {
                    EffectLayer* el = nullptr;
                    if (ri->nodeIndex == -1) {
                        el = element->GetEffectLayer(layer_index);
                    } else {
                        StrandElement* se = (StrandElement*)element;
                        if (se != nullptr) {
                            el = se->GetNodeLayer(ri->nodeIndex, false);
                        }
                    }

                    if (el != nullptr) {
                        xLightsFrame* frame = xLightsApp::GetFrame();
                        int lastEnd = -1;
                        for (const auto& ef : el->GetAllEffects()) {
                            // One mark the length of the effect, or the marks the effect asks for (an SFX effect's cues).
                            std::vector<std::pair<int, int>> marks;
                            RenderableEffect* fx = frame->GetEffectManager().GetEffect(ef->GetEffectName());
                            if (fx != nullptr) {
                                marks = fx->GetTimingCues(ef, frame->GetModel(element->GetFullName()), xml_file->GetMedia(), mSequenceElements->GetFrameMS());
                            }
                            if (marks.empty()) {
                                marks.emplace_back(ef->GetStartTimeMS(), ef->GetEndTimeMS());
                            }
                            for (const auto& [start, end] : marks) {
                                if (start >= lastEnd) {
                                    exec.AddEffect(tl, "", "", "", start, end, EFFECT_NOT_SELECTED, false);
                                    lastEnd = end;
                                }
                            }
                        }
                    }

                    wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
                    wxPostEvent(GetParent(), eventRowHeaderChanged);
                }
            }
        }
    } else if (id == ID_ROW_MNU_PROMOTE_EFFECTS) {
        wxCommandEvent evt(EVT_PROMOTE_EFFECTS);
        SubModelElement* se = dynamic_cast<SubModelElement*>(element);
        if (se != nullptr) {
            evt.SetClientData(se->GetModelElement());
        } else {
            evt.SetClientData(element);
        }
        wxPostEvent(GetParent(), evt);
    }

    // Several of the actions above add or remove layers. The posted refresh rebuilds
    // the rows too, but the grid can paint before it is handled (as soon as a modal
    // dialog closes), and the stale rows would still point at the removed layers.
    mSequenceElements->PopulateRowInformation();

    // Make sure message box is painted over by grid.
    wxCommandEvent eventForceRefresh(EVT_FORCE_SEQUENCER_REFRESH);
    wxPostEvent(GetParent(), eventForceRefresh);
}

bool RowHeading::ExpandElementIfEffects(Element* e)
{
    if (e == nullptr)
        return false;

    bool hasEffects = false;

    if (e->GetCollapsed()) {
        for (int layer = 0; layer < (int)e->GetEffectLayerCount(); layer++) {
            EffectLayer* el = e->GetEffectLayer(layer);
            if (el->GetEffectCount() > 0) {
                e->SetCollapsed(false);
                break;
            }
        }
    }

    if (e->GetType() == ElementType::ELEMENT_TYPE_MODEL) {
        ModelElement* me = dynamic_cast<ModelElement*>(e);
        Model* m = xLightsApp::GetFrame()->AllModels[me->GetModelName()];

        if (m->GetDisplayAs() == DisplayAsType::ModelGroup) {
            int view = mSequenceElements->GetCurrentView();
            ModelGroup* mg = dynamic_cast<ModelGroup*>(m);
            auto models = mg->ModelNames();
            for (auto it = models.begin(); it != models.end(); ++it) {
                ModelElement* mm = dynamic_cast<ModelElement*>(mSequenceElements->GetElement(*it));

                if (mm != nullptr && !ModelInView(*it, view)) {
                    hasEffects = mm->HasEffects();
                    hasEffects |= ExpandElementIfEffects(mSequenceElements->GetElement(*it));

                    if (hasEffects) {
                        me->ShowStrands(true);
                        me->ShowSubModels(true);
                    }
                }
            }
        } else {
            for (int i = 0; i < (int)me->GetStrandCount(); ++i) {
                hasEffects |= ExpandElementIfEffects(me->GetStrand(i));
            }
            for (int i = 0; i < me->GetSubModelAndStrandCount(); ++i) {
                hasEffects |= ExpandElementIfEffects(me->GetSubModel(i));
            }

            if (hasEffects) {
                me->ShowStrands(true);
                me->ShowSubModels(true);
            }
        }
    } else if (e->GetType() == ElementType::ELEMENT_TYPE_STRAND) {
        StrandElement* se = dynamic_cast<StrandElement*>(e);
        hasEffects = se->HasEffects();
        for (int k = 0; k < (int)se->GetNodeLayerCount(); ++k) {
            NodeLayer* nl = se->GetNodeLayer(k, false);
            if (nl != nullptr && nl->HasEffectsInTimeRange(0, 9999999)) {
                se->ShowNodes(true);
                return true;
            }
        }
    } else {
        // Submodel
        SubModelElement* sme = dynamic_cast<SubModelElement*>(e);
        hasEffects = sme->HasEffects();
    }

    return hasEffects;
}

// O(1) replacements for GetElement(name) and ModelInView() in the group effect
// indicator: calling those per group member made scrolling a large show slow.
// The keys point into the elements' names, so only use them while the elements stay as they are.
static void BuildGroupEffectLookups(const SequenceElements* sequenceElements,
                                    std::unordered_map<std::string_view, Element*>& masterByName,
                                    std::unordered_set<std::string_view>& visibleInView)
{
    const size_t masterCount = sequenceElements->GetElementCount(MASTER_VIEW);
    masterByName.reserve(masterCount);
    for (size_t j = 0; j < masterCount; ++j) {
        Element* e = sequenceElements->GetElement(j, MASTER_VIEW);
        if (e != nullptr) {
            masterByName.try_emplace(e->GetName(), e);
        }
    }

    const int view = sequenceElements->GetCurrentView();
    const size_t viewCount = sequenceElements->GetElementCount(view);
    visibleInView.reserve(viewCount);
    for (size_t j = 0; j < viewCount; ++j) {
        Element* e = sequenceElements->GetElement(j, view);
        if (e != nullptr && e->GetVisible()) {
            visibleInView.insert(e->GetName());
        }
    }
}

bool RowHeading::ModelInView(const std::string& model, int view) const
{
    for (int j = 0; j < (int)mSequenceElements->GetElementCount(view); ++j) {
        auto m = mSequenceElements->GetElement(j, view);
        if (model == m->GetName() && m->GetVisible()) {
            return true;
        }
    }

    return false;
}

// ConvertEffectsToPerModel mutates the effect's settings directly rather than
// going through the Layer Settings (BufferPanel) controls, so if the effect
// currently displayed there belongs to the element just converted, the panel
// is left showing the stale buffer style until re-selected.
void RowHeading::RefreshSelectedEffectPanelIfOnElement(Element* element) const
{
    if (element == nullptr)
        return;

    MainSequencer* mainSequencer = xLightsApp::GetFrame()->GetMainSequencer();
    if (mainSequencer == nullptr || mainSequencer->PanelEffectGrid == nullptr)
        return;

    Effect* selectedEffect = mainSequencer->PanelEffectGrid->GetSelectedEffect();
    if (selectedEffect != nullptr && selectedEffect->GetParentEffectLayer()->GetParentElement() == element) {
        mainSequencer->PanelEffectGrid->RaiseSelectedEffectChanged(selectedEffect, false, true);
    }
}

void RowHeading::BreakdownTimingPhrases(TimingElement* element)
{
    EffectLayer* layer = element->GetEffectLayer(0);
    if (element->GetEffectLayerCount() > 1) {
        for (int k = (int)element->GetEffectLayerCount() - 1; k > 0; --k) {
            EffectLayer* check_layer = element->GetEffectLayer(k);
            bool found_locked = false;
            for (auto&& e : check_layer->GetAllEffects()) {
                if (e->IsLocked()) {
                    found_locked = true;
                    break;
                }
            }
            if (found_locked) {
                wxMessageBox("Locked words/phonemes in the way - Can not break down phrases", "Error", wxOK);
                return;
            }
        }
    }

    // No locked elements in the way now
    mSequenceElements->get_undo_mgr().CreateUndoStep();
    ElementEdits::SetTimingFixed(*mSequenceElements, element, 0);
    CommandExecutor& exec = mSequenceElements->GetCommandExecutor();
    if (element->GetEffectLayerCount() > 1) {
        for (int k = (int)element->GetEffectLayerCount() - 1; k > 0; --k) {
            exec.RemoveLayer(element, k);
        }
    }
    EffectLayer* word_layer = exec.InsertLayer(element, (int)element->GetEffectLayerCount());
    for (int i = 0; i < layer->GetEffectCount(); ++i) {
        Effect* effect = layer->GetEffect(i);
        std::string phrase = effect->GetEffectName();
        BreakdownPhrase(word_layer, effect->GetStartTimeMS(), effect->GetEndTimeMS(), phrase, mSequenceElements->GetFrequency(), mSequenceElements->get_undo_mgr());
    }
    wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
    wxPostEvent(GetParent(), eventRowHeaderChanged);
}

void RowHeading::BreakdownTimingWords(TimingElement* element)
{
    if (element->GetEffectLayerCount() > 2) {
        EffectLayer* phoneme_layer = element->GetEffectLayer(2);
        bool found_locked = false;
        for (auto&& e : phoneme_layer->GetAllEffects()) {
            if (e->IsLocked()) {
                found_locked = true;
                break;
            }
        }
        if (found_locked) {
            wxMessageBox("Locked phonemes in the way - Can not break down words", "Error", wxOK);
            return;
        }
    }
    mSequenceElements->get_undo_mgr().CreateUndoStep();
    if (element->GetEffectLayerCount() > 2) {
        mSequenceElements->GetCommandExecutor().RemoveLayer(element, 2);
    }
    EffectLayer* word_layer = element->GetEffectLayer(1);
    EffectLayer* phoneme_layer = mSequenceElements->GetCommandExecutor().InsertLayer(element, (int)element->GetEffectLayerCount());
    xLightsFrame* xframe = xLightsApp::GetFrame();
    xframe->LoadPhonemeDictionaries(true, mBreakdownLanguage);
    const LyricTrackLanguage language(xframe->dictionary, element, mBreakdownLanguage);
    for (int i = 0; i < word_layer->GetEffectCount(); i++) {
        Effect* effect = word_layer->GetEffect(i);
        std::string word = effect->GetEffectName();
        BreakdownWord(phoneme_layer, effect->GetStartTimeMS(), effect->GetEndTimeMS(), word, mSequenceElements->GetFrequency(), xframe->dictionary, mSequenceElements->get_undo_mgr(), language.At(effect->GetStartTimeMS()));
    }
    wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
    wxPostEvent(GetParent(), eventRowHeaderChanged);
}

bool RowHeading::HitTestCollapseExpand(int row, int x, bool* IsCollapsed)
{
    Row_Information_Struct* rowInfo = mSequenceElements->GetVisibleRowInformation(row);
    if (rowInfo == nullptr || rowInfo->element == nullptr) return false;
    if (rowInfo->element->GetType() != ElementType::ELEMENT_TYPE_TIMING) {
        int indentX = rowInfo->nestDepth * FromDIP(8);
        if (x >= indentX && x < indentX + DEFAULT_ROW_HEADING_MARGIN) {
            *IsCollapsed = rowInfo->Collapsed;
            return true;
        }
    }
    return false;
}

bool RowHeading::HitTestTimingActive(int row,int x, bool* IsActive)
{
    if (mSequenceElements->GetVisibleRowInformation(row)->element->GetType() == ElementType::ELEMENT_TYPE_TIMING
        && x < DEFAULT_ROW_HEADING_MARGIN) {

        *IsActive = dynamic_cast<TimingElement*>(mSequenceElements->GetVisibleRowInformation(row)->element)->GetActive();
        return true;
    }
    return false;
}

void RowHeading::SetSelectedRow(int row_number)
{
    mSequenceElements->UnSelectAllElements();
    mSelectedRow = row_number;
    Refresh(false);
}

void RowHeading::ScrollBy(int by)
{
    mSelectedRow = mSequenceElements->ScrollVisibleRow(mSelectedRow, by);
}

int RowHeading::GetMaxRows()
{
    int max = (int)(getHeight()/DEFAULT_ROW_HEADING_HEIGHT);
    return max;
}

static float ComputeRHFontSize() {
    // DEFAULT_ROW_HEADING_HEIGHT is either 18, 22, 30, 38, or 54, times the screen scaling
    // default size is appropriate for "22", scale others appropriately.
    // Since there are currently only 5 sizes, this would be better as
    // a switch statement, but this allows future sizes
    float fontSize = 15 * DEFAULT_ROW_HEADING_HEIGHT;
    fontSize /= 22.0f;
    if (fontSize < 9) {
        fontSize = 8;
    }
    return fontSize;
}
#ifndef __WXMSW__
static void SetFontPixelSize(wxFont &font, float f, const wxWindow*) {
    float i = font.GetPixelSize().y;
    float p = font.GetFractionalPointSize();
    // map to "points" so we can use the fractional sizing
    float points = f * p;
    points /= i;
    font.SetFractionalPointSize(points);
}
#else
static void SetFontPixelSize(wxFont &font, float f, const wxWindow* window) {
    // SetPixelSize() counts with the scaling of the main screen, but the DC with that of the window.
    font.SetFractionalPointSize(std::round(f * 0.8f) * 72.0 / window->GetDPI().y);
}
#endif

void RowHeading::DrawRowIcon(wxDC& dc, const wxBitmapBundle& icon, int startY)
{
    const wxBitmap bitmap = icon.GetBitmapFor(this);
    dc.DrawBitmap(bitmap, getWidth() - ICON_SPACE, startY + (DEFAULT_ROW_HEADING_HEIGHT - (int)bitmap.GetLogicalHeight()) / 2, true);
}

// Whether render() draws an icon or a colour box at the right of the row, which the name must not run into.
static bool HasRowIcon(const Row_Information_Struct* rowInfo, const Model* m)
{
    if (rowInfo->element->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
        const auto* te = dynamic_cast<const TimingElement*>(rowInfo->element);
        return te != nullptr && rowInfo->layerIndex == 0 &&
               (te->GetSubType() == "FPP Commands" || te->GetSubType() == "FPP Effects" || te->GetEffectLayerCount() >= 2);
    }
    if (m == nullptr) {
        return false;
    }
    if (m->GetDisplayAs() == DisplayAsType::ModelGroup) {
        return true;
    }
    return (StartsWith(m->GetStringType(), "Single Color") || m->GetStringType() == "Node Single Color") && m->GetNodeCount() > 0;
}

// The name of the participant a row is assigned to in a live collaboration; empty where none is drawn.
static wxString AssignedName(const Row_Information_Struct* rowInfo)
{
    CollabOverlay* o = CollabOverlay::Current();
    if (o == nullptr || rowInfo->layerIndex != 0 || rowInfo->nodeIndex >= 0) {
        return wxString();
    }
    auto as = o->assigned.find(rowInfo->element->GetUid());
    if (as == o->assigned.end()) {
        return wxString();
    }
    return wxString::FromUTF8(as->second.mine ? std::string("you") : as->second.name);
}

static wxFont AssignedNameFont(const wxFont& rowFont)
{
    wxFont font = rowFont;
    font.SetPointSize(std::max(6, font.GetPointSize() - 2));
    return font;
}

// A row of layer 2 and up of a model, submodel or strand, which has only the number and name of the layer.
static bool IsLaterModelLayer(const Row_Information_Struct* rowInfo)
{
    return rowInfo->layerIndex > 0 && rowInfo->element->GetType() != ElementType::ELEMENT_TYPE_TIMING;
}

// What follows the name on such a row. Not "[3]": after a name that means that there are 3 layers.
static wxString LaterLayerText(const Row_Information_Struct* rowInfo)
{
    const wxString text = wxString::Format(", layer %d", rowInfo->layerIndex + 1);
    return rowInfo->layerName.empty() ? text : text + ": " + rowInfo->layerName;
}

// The text, shortened to the width; empty where not even that fits.
static wxString ShortenedText(const wxString& text, wxDC& dc, int width)
{
    if (width <= 0) {
        return wxString();
    }
    const wxString shortened = wxControl::Ellipsize(text, dc, wxELLIPSIZE_END, width, wxELLIPSIZE_FLAGS_NONE);
    return dc.GetTextExtent(shortened).x > width ? wxString() : shortened;
}

int RowHeading::SpaceRightOfLabel(wxDC& dc, const Row_Information_Struct* rowInfo, const Model* m) const
{
    const wxString who = AssignedName(rowInfo);
    if (who.empty()) {
        if (HasRowIcon(rowInfo, m)) {
            return ICON_SPACE;
        }
        // the bar that shows that a row has effects
        return m != nullptr && rowInfo->element->GetType() != ElementType::ELEMENT_TYPE_TIMING ? EFFECT_NOTICE_WIDTH + FromDIP(2) : 0;
    }
    const wxFont font = AssignedNameFont(dc.GetFont());
    int width = 0;
    int height = 0;
    dc.GetTextExtent(who, &width, &height, nullptr, nullptr, &font);
    return ICON_SPACE + FromDIP(6) + width + FromDIP(4);
}

// The whole text of the row; render() shortens it where it does not fit, and the tooltip shows it.
wxString RowHeading::GetRowLabel(const Row_Information_Struct* rowInfo) const
{
    if (rowInfo->layerIndex > 0 && rowInfo->nodeIndex < 0) {
        const wxString label = wxString::Format("[%d] ", rowInfo->layerIndex + 1) + rowInfo->layerName;
        if (rowInfo->element->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
            const auto* above = mSequenceElements->GetVisibleRowInformation(rowInfo->Index - 1);
            if (above == nullptr || above->element != rowInfo->element) {
                // The row with the name of the track is scrolled away
                return rowInfo->element->GetName() + " " + label;
            }
        }
        return label;
    }

    wxString layers;
    if (rowInfo->element->GetType() != ElementType::ELEMENT_TYPE_TIMING && rowInfo->element->GetEffectLayerCount() > 1) {
        layers = wxString::Format(" [%d] ", (int)rowInfo->element->GetEffectLayerCount());
    }

    if (rowInfo->nodeIndex >= 0) {
        return rowInfo->displayName.empty() ? wxString::Format("Node %d", rowInfo->nodeIndex + 1) : wxString(rowInfo->displayName);
    }
    return GetRowName(rowInfo) + layers + rowInfo->layerName;
}

// The name of the element of the row, on every layer of it.
wxString RowHeading::GetRowName(const Row_Information_Struct* rowInfo) const
{
    if (rowInfo->strandIndex >= 0) {
        return rowInfo->displayName.empty() ? wxString::Format("Strand %d", rowInfo->strandIndex + 1) : wxString(rowInfo->displayName);
    }

    auto name = rowInfo->element->GetName();
    if (rowInfo->element->GetType() == ElementType::ELEMENT_TYPE_SUBMODEL) {
        // find the parent row so we can work out its type
        int toprow = mSequenceElements->GetFirstVisibleModelRow();
        int parent = toprow + rowInfo->RowNumber;
        bool done = false;
        while (!done && parent >= 0) {
            auto maybeParent = mSequenceElements->GetRowInformationFromRow(parent);
            if (maybeParent != nullptr && maybeParent->element->GetType() == ElementType::ELEMENT_TYPE_MODEL && !maybeParent->submodel) {
                done = true;
            } else {
                parent--;
            }
        }

        if (done) {
            Model* pm = xLightsApp::GetFrame()->AllModels[mSequenceElements->GetRowInformationFromRow(parent)->element->GetModelName()];
            if (pm != nullptr && pm->GetDisplayAs() == DisplayAsType::ModelGroup) {
                name = rowInfo->element->GetFullName();
            }
        }
    }
    return name;
}

// The text of the top row when the row with the name is scrolled away. Only the names are shortened, as
// a layer number that is cut off would read as another layer.
wxString RowHeading::GetTopRowLabel(wxDC& dc, const Row_Information_Struct* rowInfo, int width) const
{
    const wxString layer = LaterLayerText(rowInfo).Trim();
    const wxString number = layer.BeforeFirst(':');
    const int layerWidth = std::max(dc.GetTextExtent(number).x, std::min(dc.GetTextExtent(layer).x, width / 2)) + FromDIP(2);
    const wxString name = ShortenedText(GetRowName(rowInfo), dc, width - layerWidth);
    const wxString label = name.empty() ? number.Mid(2) : name + number;
    const wxString layerName = ShortenedText(layer.Mid(number.length() + 2), dc, width - dc.GetTextExtent(label + ": ").x);
    return layerName.empty() ? label : label + ": " + layerName;
}

std::vector<RowHeading::RowMarks> RowHeading::GetRowMarks() const
{
    // built on first use by a group row (see BuildGroupEffectLookups)
    std::unordered_map<std::string_view, Element*> masterByName;
    std::unordered_set<std::string_view> visibleInView;
    bool groupLookupsBuilt = false;

    std::vector<RowMarks> marks(mSequenceElements->GetVisibleRowInformationSize());
    for (size_t i = 0; i < marks.size(); i++) {
        const Row_Information_Struct* rowInfo = mSequenceElements->GetVisibleRowInformation(i);
        marks[i].renderDisabled = rowInfo->element->IsRenderDisabled();
        if (rowInfo->element->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
            continue;
        }
        const Model* m = xLightsApp::GetFrame()->AllModels[rowInfo->element->GetModelName()];
        if (m == nullptr) {
            continue;
        }
        bool hasEffects = rowInfo->element->HasEffects();
        if (!hasEffects && groupEffectIndicator && m->GetDisplayAs() == DisplayAsType::ModelGroup) {
            // model groups are only marked if model group has direct effects or the model with effects is otherwise hidden in the view
            if (!groupLookupsBuilt) {
                BuildGroupEffectLookups(mSequenceElements, masterByName, visibleInView);
                groupLookupsBuilt = true;
            }
            const ModelGroup* mg = dynamic_cast<const ModelGroup*>(m);
            for (const auto& member : mg->ModelNames()) {
                auto found = masterByName.find(member);
                if (found == masterByName.end()) {
                    continue;
                }
                ModelElement* mm = dynamic_cast<ModelElement*>(found->second);
                if (mm != nullptr && !visibleInView.contains(member) && mm->HasEffects()) {
                    hasEffects = true;
                    break;
                }
            }
        }
        marks[i].hasEffects = hasEffects;
    }
    return marks;
}

bool RowHeading::AreRowMarksDrawn() const
{
    return mDrawnMarks == GetRowMarks();
}

void RowHeading::render( wxPaintEvent& event )
{
#ifdef __LINUX__
    if(!IsShownOnScreen()) return;
#endif
    if (xLightsApp::GetFrame()->GetMainSequencer() == nullptr) return;

    wxPaintDC dc(this);

    wxCoord w,h;
    dc.GetSize(&w,&h);
    xlColor rowHeaderCol = ColorManager::instance()->GetColor(ColorManager::COLOR_ROW_HEADER);
    xlColor outlineCol(32, 32, 32);
    bool isDark = IsDarkMode();
    if (isDark) {
        outlineCol.Set(55, 55, 55);
    }
    wxPen penOutline(xlColorToWxColour(outlineCol));

    wxBrush brush(xlColorToWxColour(rowHeaderCol), wxBRUSHSTYLE_SOLID);
    dc.SetBrush(brush);
    dc.SetPen(penOutline);

    // If effect labels grow with row size then so should labels.
    auto font = dc.GetFont();
    
    // Note: DEFAULT_ROW_HEADING_HEIGHT is in PIXELS and already follows the
    // screen scaling, thus, we need to set the font size in Pixels,
    // not points which would end up scaling depending on scale factor
    auto fontSize = ComputeRHFontSize();
    SetFontPixelSize(font, fontSize, this);
    dc.SetFont(font);

    int row = 0;
    int endY = 0;

    int dragRow = xLightsApp::GetFrame()->GetMainSequencer()->PanelEffectGrid->GetDropRow();

    xlColor labelColor = ColorManager::instance()->GetColor(ColorManager::COLOR_ROW_HEADER_TEXT);
    wxColor labelWxColor = xlColorToWxColour(labelColor);
    
    int effectNoticeWidth = EFFECT_NOTICE_WIDTH;
    wxColor  effectNoticeColor(*wxYELLOW);
    if (IsDarkMode()) {
        // drop to a mustard yellow so not so jarring on the eyes
        effectNoticeColor = wxColour(0xEA, 0xAA, 0x00);
    }
    wxPen effectNoticePen(effectNoticeColor);
    wxBrush effectNoticeBrush(effectNoticeColor);

    const int indentPerLevel = FromDIP(8);

    mDrawnMarks = GetRowMarks();

    for (int i = 0; i < (int)mSequenceElements->GetVisibleRowInformationSize(); i++) {
        Row_Information_Struct* rowInfo = mSequenceElements->GetVisibleRowInformation(i);
        int indentX = rowInfo->nestDepth * indentPerLevel;
        xlColor rowHeaderColor = GetHeaderColor(rowInfo, dragRow);
        wxBrush brush2(xlColorToWxColour(rowHeaderColor), wxBRUSHSTYLE_SOLID);
        dc.SetBrush(brush2);
        int startY = DEFAULT_ROW_HEADING_HEIGHT*row;
        endY = DEFAULT_ROW_HEADING_HEIGHT*(row+1);
        dc.SetBackgroundMode(wxTRANSPARENT);
        dc.DrawRectangle(0, startY, w, DEFAULT_ROW_HEADING_HEIGHT + (i == 0 ? 0 : 1));

        Model* m = xLightsApp::GetFrame()->AllModels[rowInfo->element->GetModelName()];
        if (m != nullptr && m->GetTagColour() != xlBLACK) {
            wxBrush tagBrush(xlColorToWxColour(m->GetTagColour()), wxBRUSHSTYLE_SOLID);
            wxPen tagPen(xlColorToWxColour(m->GetTagColour()));
            dc.SetBrush(tagBrush);
            dc.SetPen(tagPen);
            dc.DrawRectangle(2, startY + 2, DEFAULT_ROW_HEADING_MARGIN - 4, DEFAULT_ROW_HEADING_HEIGHT - 4);
        }
        // Live collaboration: a stripe per participant focused on this row.
        if (CollabOverlay* o = CollabOverlay::Current()) {
            auto it = o->rowStripes.find(rowInfo->element->GetUid());
            if (it != o->rowStripes.end()) {
                const int sw = FromDIP(4);
                for (size_t k = 0; k < it->second.size(); ++k) {
                    wxColour c = xlColorToWxColour(it->second[k]);
                    dc.SetBrush(wxBrush(c));
                    dc.SetPen(wxPen(c));
                    dc.DrawRectangle(w - (int)(k + 1) * sw - 1, startY + 1, sw, DEFAULT_ROW_HEADING_HEIGHT - 2);
                }
            }
        }
        if (AgentPresence* ap = AgentPresence::Current()) {
            std::vector<xlColor> cols;
            if (ap->FocusesRow(rowInfo->element->GetName(), cols)) {
                const int sw = FromDIP(4);
                for (size_t k = 0; k < cols.size(); ++k) {
                    wxColour c = xlColorToWxColour(cols[k]);
                    dc.SetBrush(wxBrush(c));
                    dc.SetPen(wxPen(c));
                    dc.DrawRectangle(1 + (int)k * sw, startY + 1, sw, DEFAULT_ROW_HEADING_HEIGHT - 2);
                }
            }
        }

        dc.SetBrush(brush2);
        dc.SetPen(penOutline);
        if (labelColor.HasSufficientContrast(rowHeaderColor)) {
            dc.SetTextForeground(labelWxColor);
        } else if (xlBLACK.HasSufficientContrast(rowHeaderColor)) {
            dc.SetTextForeground(*wxBLACK);
        } else {
            dc.SetTextForeground(*wxWHITE);
        }

        // display model name in red if the model has rendering disabled
        if (mDrawnMarks[i].renderDisabled) {
            // dark red where black is readable, light red on all darker rows
            const xlColor disabledColor = xlBLACK.HasSufficientContrast(rowHeaderColor) ? xlColor(140, 0, 0) : xlColor(255, 128, 128);
            dc.SetTextForeground(xlColorToWxColour(disabledColor));
        }

        if (rowInfo->layerIndex > 0 || rowInfo->strandIndex >= 0) {
            if (isDark) {
                dc.SetPen(*wxMEDIUM_GREY_PEN);
            } else {
                dc.SetPen(*wxLIGHT_GREY_PEN);
            }
            dc.DrawLine(1,startY,w-1,startY);
            dc.DrawLine(1,startY-1,w-1,startY-1);
            dc.SetPen(penOutline);
        }

        wxString label = GetRowLabel(rowInfo);
        label.Trim();
        wxRect r(DEFAULT_ROW_HEADING_MARGIN + indentX, startY, w - DEFAULT_ROW_HEADING_MARGIN - indentX, DEFAULT_ROW_HEADING_HEIGHT);
        r.width = std::max(0, r.width - SpaceRightOfLabel(dc, rowInfo, m));
        if (i == mSequenceElements->GetNumberOfTimingRows() && IsLaterModelLayer(rowInfo)) {
            label = GetTopRowLabel(dc, rowInfo, r.width);
        } else if (dc.GetTextExtent(label).x > r.width) {
            label = wxControl::Ellipsize(label, dc, wxELLIPSIZE_END, r.width, wxELLIPSIZE_FLAGS_NONE);
        }
        dc.DrawLabel(label, r, wxALIGN_CENTER_VERTICAL | wxALIGN_LEFT);

        // Live collaboration: a row only one participant may edit, in their
        // colour, with their name.
        if (CollabOverlay* o = CollabOverlay::Current()) {
            auto as = o->assigned.find(rowInfo->element->GetUid());
            if (as != o->assigned.end()) {
                wxColour c = xlColorToWxColour(as->second.colour);
                dc.SetBrush(wxBrush(c));
                dc.SetPen(wxPen(c));
                dc.DrawRectangle(0, startY + DEFAULT_ROW_HEADING_HEIGHT - FromDIP(3), w, FromDIP(3));
                if (const wxString who = AssignedName(rowInfo); !who.empty()) {
                    wxFont font = dc.GetFont();
                    dc.SetFont(AssignedNameFont(font));
                    wxSize ts = dc.GetTextExtent(who);
                    dc.SetTextForeground(c);
                    dc.DrawText(who, w - ICON_SPACE - FromDIP(6) - ts.x, startY + 1);
                    dc.SetFont(font);
                }
                dc.SetPen(penOutline);
                dc.SetBrush(brush2);
            }
        }

        if (rowInfo->element->GetType() != ElementType::ELEMENT_TYPE_TIMING) {
            if (rowInfo->element->GetEffectLayerCount() > 1
                && rowInfo->layerIndex == 0
                && rowInfo->nodeIndex == -1) {
                // The +/- to expand/contract the elements layers
                dc.SetBrush(*wxWHITE_BRUSH);
                dc.SetPen(*wxBLACK_PEN);
                const int box = FromDIP(9) | 1; // odd, so the lines are in the middle
                const int boxX = FromDIP(2) + indentX;
                const int midY = startY + DEFAULT_ROW_HEADING_HEIGHT/2;
                dc.DrawRectangle(boxX, midY - box/2, box, box);
                dc.DrawLine(boxX, midY, boxX + box - 2, midY);
                if (rowInfo->Collapsed) {
                    dc.DrawLine(boxX + box/2, midY + box/2, boxX + box/2, midY - box/2);
                }
                dc.SetPen(penOutline);
                dc.SetBrush(brush2);
            }
            // draw Model Group icon if necessary
            Model* m = xLightsApp::GetFrame()->AllModels[rowInfo->element->GetModelName()];
            if (m != nullptr) {
                if (m->GetDisplayAs() == DisplayAsType::ModelGroup) {
                    DrawRowIcon(dc, model_group_icon, startY);
                } else if (StartsWith(m->GetStringType(), "Single Color") || m->GetStringType() == "Node Single Color") {
                    if (m->GetNodeCount() > 0) {
                        xlColor color;
                        if (m->GetDisplayAs() == DisplayAsType::ChannelBlock) {
                            StrandElement* se = dynamic_cast<StrandElement*>(rowInfo->element);
                            if (se != nullptr) {
                                color = m->GetNodeMaskColor(se->GetStrand());
                            } else {
                                color = xlWHITE;
                            }
                        } else {
                            color = m->GetNodeMaskColor(0);
                        }
                        dc.SetPen(*wxBLACK_PEN);
                        dc.SetBrush(wxBrush(xlColorToWxColour(color)));
                        dc.DrawRectangle(getWidth() - FromDIP(21), startY + (DEFAULT_ROW_HEADING_HEIGHT - FromDIP(12)) / 2, FromDIP(12), FromDIP(12));
                        dc.SetPen(penOutline);
                        dc.SetBrush(brush2);
                    }
                }

                if (mDrawnMarks[i].hasEffects) {
                    dc.SetPen(effectNoticePen);
                    dc.SetBrush(effectNoticeBrush);
                    dc.DrawRectangle(getWidth() - effectNoticeWidth, startY, effectNoticeWidth, getHeight());
                    dc.SetPen(penOutline);
                    dc.SetBrush(brush2);
                }
            }
        } else if (rowInfo->element->GetType()== ElementType::ELEMENT_TYPE_TIMING) {
            if (rowInfo->layerIndex == 0) {
                TimingElement *ti = dynamic_cast<TimingElement*>(rowInfo->element);
                dc.SetPen(*wxBLACK_PEN);
                if (ti->GetActive()) {
                    dc.SetBrush(*wxWHITE_BRUSH);
                    dc.DrawCircle(FromDIP(7), startY + DEFAULT_ROW_HEADING_HEIGHT/2, FromDIP(5));

                    dc.SetBrush(*wxGREY_BRUSH);
                    dc.DrawCircle(FromDIP(7), startY + DEFAULT_ROW_HEADING_HEIGHT/2, FromDIP(2));
                } else {
                    dc.SetBrush(*wxWHITE_BRUSH);
                    dc.DrawCircle(FromDIP(7), startY + DEFAULT_ROW_HEADING_HEIGHT/2, FromDIP(5));
                }
                dc.SetPen(penOutline);
                dc.SetBrush(brush2);
                
                if (ti->GetSubType() == "FPP Commands") {
                    DrawRowIcon(dc, fppCommand_icon, startY);
                } else if (ti->GetSubType() == "FPP Effects") {
                    DrawRowIcon(dc, fppEffect_icon, startY);
                } else if (rowInfo->element->GetEffectLayerCount() == 2) {
                    DrawRowIcon(dc, papagayox_icon, startY);
                } else if (rowInfo->element->GetEffectLayerCount() > 2) {
                    DrawRowIcon(dc, papagayo_icon, startY);
                }
            }
        }
        row++;
    }
    wxBrush b(xlColorToWxColour(ColorManager::instance()->GetColor(ColorManager::COLOR_ROW_HEADER)),wxBRUSHSTYLE_SOLID);
    dc.SetBrush(b);
    dc.DrawRectangle(0,endY,w,h);

    if (const int timingRows = mSequenceElements->GetNumberOfTimingRows(); timingRows > 0) {
        const int y = timingRows * DEFAULT_ROW_HEADING_HEIGHT;
        const int half = std::max(1, FromDIP(2) / 2);
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.SetBrush(wxBrush(xlColorToWxColour(TimingDividerColor())));
        dc.DrawRectangle(0, y - half, w, 2 * half);
        if (CanMoveTimingDivider()) {
            // a grip
            const int grip = FromDIP(28);
            dc.DrawRectangle((w - grip) / 2, y - 2 * half, grip, 4 * half);
        }
    }

    if (_rowDragging && _rowDragIndicatorY >= 0) {
        wxPen linePen(wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHT), FromDIP(3));
        dc.SetPen(linePen);
        dc.DrawLine(0, _rowDragIndicatorY, w, _rowDragIndicatorY);
    }
}

xlColor RowHeading::GetHeaderColor(Row_Information_Struct* info, int dragRow) const
{
    if (info->element->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
        return ColorManager::instance()->GetTimingColor(info->colorIndex);
    }
    if (info->RowNumber == mSelectedRow || info->RowNumber == dragRow) {
        return ColorManager::instance()->GetColor(ColorManager::COLOR_ROW_HEADER_SELECTED);
    }

    return ColorManager::instance()->GetColor(ColorManager::COLOR_ROW_HEADER);
}

void RowHeading::SetSequenceElements(SequenceElements* elements)
{
    mSequenceElements = elements;
    if (mSequenceElements != nullptr) {
        mSequenceElements->SetHideUnusedSubmodels(GetXLightsConfig()->ReadBool("HideUnusedSubmodels", false));
    }
}

void RowHeading::DrawHeading(wxPaintDC* dc, pugi::xml_node model, int width, int row)
{
}

int RowHeading::getWidth() const
{
    return GetSize().x;
}

int RowHeading::getHeight() const
{
    return GetSize().y;
}
