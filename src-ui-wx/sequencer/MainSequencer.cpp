/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/
 
//(*InternalHeaders(MainSequencer)
#include <wx/intl.h>
#include <wx/string.h>
//*)

#include <wx/dcbuffer.h>
#include <wx/event.h>
#include <wx/clipbrd.h>
#include <wx/artprov.h>
#include <wx/bmpbuttn.h>

#include "MainSequencer.h"
#include "render/SequenceElements.h"
#include "render/CommandExecutor.h"
#include "render/NewEffectPalette.h"
#include "xLightsMain.h"
#include "xLightsApp.h"
#include "media/JukeboxPanel.h"
#include "TimeLine.h"
#include "UtilFunctions.h"
#include "shared/utils/wxUtilities.h"
#include "shared/utils/wxFilterQuery.h"
#include "xLightsVersion.h"
#include "sequencer/EffectsPanel.h"
#include "shared/utils/ExternalHooksUI.h"
#include "effects/RenderableEffect.h"
#include "effectpanels/EffectIconCache.h"
#include "../graphics/xlGraphicsBase.h"

#include <log.h>

#include <set>
#include <string>

//(*IdInit(MainSequencer)
const wxWindowID MainSequencer::ID_BITMAPBUTTON_VIEW_SEARCH = wxNewId();
const wxWindowID MainSequencer::ID_CHOICE_VIEW_CHOICE = wxNewId();
const wxWindowID MainSequencer::ID_PANEL1 = wxNewId();
const wxWindowID MainSequencer::ID_PANEL3 = wxNewId();
const wxWindowID MainSequencer::ID_PANEL6 = wxNewId();
const wxWindowID MainSequencer::ID_PANEL2 = wxNewId();
const wxWindowID MainSequencer::ID_SCROLLBAR_EFFECTS_VERTICAL = wxNewId();
const wxWindowID MainSequencer::ID_CHECKBOX1 = wxNewId();
const wxWindowID MainSequencer::ID_SCROLLBAR_EFFECT_GRID_HORZ = wxNewId();
//*)
const wxWindowID MainSequencer::ID_TEXTCTRL_SEQ_FILTER = wxNewId();

wxDEFINE_EVENT(EVT_HORIZ_SCROLL, wxCommandEvent);
wxDEFINE_EVENT(EVT_SCROLL_RIGHT, wxCommandEvent);

BEGIN_EVENT_TABLE(MainSequencer,wxPanel)
    EVT_MOUSEWHEEL(MainSequencer::mouseWheelMoved)

    EVT_COMMAND(wxID_ANY, EVT_HORIZ_SCROLL, MainSequencer::HorizontalScrollChanged)
    EVT_COMMAND(wxID_ANY, EVT_SCROLL_RIGHT, MainSequencer::ScrollRight)
    EVT_COMMAND(wxID_ANY, EVT_TIME_LINE_CHANGED, MainSequencer::TimelineChanged)
    EVT_COMMAND(wxID_ANY, EVT_SEQUENCE_CHANGED, MainSequencer::SequenceChanged)
    EVT_COMMAND(wxID_ANY, EVT_WAVE_FORM_HIGHLIGHT, MainSequencer::TimeLineSelectionChanged)

END_EVENT_TABLE()

void MainSequencer::SetHandlers(wxWindow *window)
{
    if (window) {
        window->Connect(wxID_ANY,
                        wxEVT_CHAR,
                        wxKeyEventHandler(MainSequencer::OnChar),
                        (wxObject*) nullptr,
                        this);
        window->Connect(wxID_ANY,
                        wxEVT_CHAR_HOOK,
                        wxKeyEventHandler(MainSequencer::OnCharHook),
                        (wxObject*) nullptr,
                        this);
        window->Connect(wxID_ANY,
                        wxEVT_KEY_DOWN,
                        wxKeyEventHandler(MainSequencer::OnKeyDown),
                        (wxObject*) nullptr,
                        this);

        wxWindowList &list = window->GetChildren();
        for (wxWindowList::iterator it = list.begin(); it != list.end(); ++it) {
            wxWindow* pclChild = *it;
            SetHandlers(pclChild);
        }

        window->Connect(wxID_CUT, wxEVT_MENU, (wxObjectEventFunction)&MainSequencer::DoCut,0,this);
        window->Connect(wxID_COPY, wxEVT_MENU, (wxObjectEventFunction)&MainSequencer::DoCopy,0,this);
        window->Connect(wxID_PASTE, wxEVT_MENU, (wxObjectEventFunction)&MainSequencer::DoPaste,0,this);
        window->Connect(wxID_UNDO, wxEVT_MENU, (wxObjectEventFunction)&MainSequencer::DoUndo,0,this);
        window->Connect(wxID_REDO, wxEVT_MENU, (wxObjectEventFunction)&MainSequencer::DoRedo,0,this);
    }
}

class TimeDisplayControl : public GRAPHICS_BASE_CLASS
{
public:
    TimeDisplayControl(wxPanel* parent, wxWindowID id, const wxPoint &pos=wxDefaultPosition,
                       const wxSize &size=wxDefaultSize, long style=0)
    : GRAPHICS_BASE_CLASS(parent, id, pos, size, style, "TimeDisplay") {
        _time = "Time: 00:00:00";
        _selected = "";
        _fps = "";
        newFontSize = 14;
        fontSize = 0;
        SetColors();
    }
    virtual ~TimeDisplayControl(){};

    void SetSelected(const wxString &sel) {
        _selected = sel;
        Refresh();
    }
    bool SetLabels(const wxString &time, const wxString &fps = wxEmptyString, bool r = true) {
        bool changed = _fps != fps || _time != time;
        _fps = fps;
        _time = time;
        if (r) {
            render();
        }
        return changed;
    }

    protected:
    DECLARE_EVENT_TABLE()
    void Paint( wxPaintEvent& event ) {
        wxPaintDC dc(this);
        render();
    }

    virtual xlColor ClearBackgroundColor() const override {
        return bgColor;
    }

    void SetColors() {
        wxColor c = wxSystemSettings::GetColour(wxSYS_COLOUR_3DFACE);
        AdjustColorToDeviceColorspace(c, bgColor.red, bgColor.green, bgColor.blue, bgColor.alpha);
        fgColor = ColorManager::instance()->GetColor(ColorManager::COLOR_ROW_HEADER_TEXT);
    }
    void OnSysColourChanged(wxSysColourChangedEvent& event) {
        event.Skip();
        SetColors();
        Refresh();
    }
public:
    void render() override {
        if(!IsShownOnScreen()) return;
        if(!mIsInitialized) {
            PrepareCanvas();
        }

        xlGraphicsContext *ctx = PrepareContextForDrawing();
        if (ctx == nullptr) {
            return;
        }
        
        int h = mWindowHeight;
        if (!drawingUsingLogicalSize()) {
            h /= GetContentScaleFactor();
        }
        h = ToDIP(h);
        if (h > 50) {
            newFontSize = 14;
        } else if (h > 27) {
            newFontSize = 11;
        } else if (h > 24) {
            newFontSize = 10;
        } else if (h > 20) {
            newFontSize = 9;
        } else if (h > 14) {
            newFontSize = 11; // drop the second line
        } else {
            newFontSize = 10;
        }
        ctx->SetViewport(0, 0, mWindowWidth, mWindowHeight);
        
        float fs = translateToBacking(FromDIP(fontSize));
        if (newFontSize != fontSize || backedFontSize != fs) {
            if (fontTexture) {
                delete fontTexture;
                fontTexture = nullptr;
            }
            fontSize = newFontSize;
            fs = translateToBacking(FromDIP(fontSize));
            backedFontSize = fs;
            const xlFontInfo &fi = xlFontInfo::FindFont((int)fs);
            fontTexture = ctx->createTextureForFont(fi);
        }
        const xlFontInfo &fi = xlFontInfo::FindFont(fs);
#define LINEGAP 1.2
        xlVertexTextureAccumulator *vta = ctx->createVertexTextureAccumulator();
        float x = mapLogicalToAbsolute(FromDIP(5));
        float perLine = fi.getSize() * LINEGAP;
        float y = perLine;
        if (mWindowHeight > (perLine * 3)) {
            y += perLine / 2;
        }
        float factor = drawingUsingLogicalSize() ? translateToBacking(1.0) : 1.0;
        fi.populate(*vta, x, y, _time, factor);
        y += perLine;
        if (y <= mWindowHeight) {
            fi.populate(*vta, x, y, _selected, factor);
            y += perLine;
        }
        // only display FPS if we have room
        if (y <= mWindowHeight && !_fps.empty()) {
            fi.populate(*vta, x, y, _fps, factor);
            y += perLine;
        }
        ctx->enableBlending();
        ctx->drawTexture(vta, fontTexture, fgColor);
        delete vta;
        FinishDrawing(ctx);
    }

private:
    xlColor bgColor;
    xlColor fgColor;
    xlTexture *fontTexture = nullptr;

    std::string _time;
    std::string _fps;
    std::string _selected;

    int fontSize = 0;
    int backedFontSize = 0;
    int newFontSize = 14;
};

BEGIN_EVENT_TABLE(TimeDisplayControl, GRAPHICS_BASE_CLASS)
EVT_PAINT(TimeDisplayControl::Paint)
EVT_SYS_COLOUR_CHANGED(TimeDisplayControl::OnSysColourChanged)
END_EVENT_TABLE()

// The two vertical scroll bars. The one of the timing rows has a fixed height, which must not stop
// the rows from shrinking with the window, or they push out the horizontal scroll bar.
class ScrollBarSizer : public wxBoxSizer
{
public:
    ScrollBarSizer() : wxBoxSizer(wxVERTICAL) {}

    wxSize CalcMin() override
    {
        return wxSize(wxBoxSizer::CalcMin().GetWidth(), 0);
    }
};

// The header above the timing rows, which folds them away except for the active track.
class TimingFoldBar : public wxWindow
{
public:
    TimingFoldBar(wxWindow* parent, std::function<void()> toggle)
        : wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxFULL_REPAINT_ON_RESIZE), _toggle(std::move(toggle)) {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        SetName("TimingFoldBar");
        SetMinSize(wxSize(-1, GetCharHeight() + FromDIP(6)));
        Bind(wxEVT_PAINT, &TimingFoldBar::OnPaint, this);
        Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent&) { _toggle(); });
        Bind(wxEVT_LEFT_DCLICK, [this](wxMouseEvent&) { _toggle(); });
        Bind(wxEVT_ENTER_WINDOW, [this](wxMouseEvent&) { _hover = true; Refresh(); });
        Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) { _hover = false; Refresh(); });
        Bind(wxEVT_SYS_COLOUR_CHANGED, [this](wxSysColourChangedEvent& e) { Refresh(); e.Skip(); });
        Bind(wxEVT_DPI_CHANGED, [this](wxDPIChangedEvent& e) { SetMinSize(wxSize(-1, GetCharHeight() + FromDIP(6))); e.Skip(); });
    }
    bool AcceptsFocus() const override { return false; }

    void Set(int tracks, bool folded) {
        if (tracks == _tracks && folded == _folded) return;
        _tracks = tracks;
        _folded = folded;
        SetLabel(wxString::Format(_("Timing tracks (%d)"), tracks)); // also read aloud by screen readers
        SetToolTip(folded ? _("Unfold the timing tracks") : _("Fold the timing tracks, so that only the active one stays"));
        Refresh();
    }

private:
    void OnPaint(wxPaintEvent&) {
        wxAutoBufferedPaintDC dc(this);
        const wxSize size = GetClientSize();
        auto* colors = ColorManager::instance();
        const xlColor header = colors->GetColor(ColorManager::COLOR_ROW_HEADER);
        xlColor label = colors->GetColor(ColorManager::COLOR_ROW_HEADER_TEXT);
        if (!label.HasSufficientContrast(header)) {
            label = xlBLACK.HasSufficientContrast(header) ? xlBLACK : xlWHITE;
        }
        const wxColour text = xlColorToWxColour(label);
        wxColour back = xlColorToWxColour(header);
        if (_hover) {
            back = back.ChangeLightness(back.GetLuminance() < 0.5 ? 115 : 92);
        }
        dc.SetBackground(back);
        dc.Clear();

        const int mid = size.y / 2;
        const int left = FromDIP(5);
        const int half = FromDIP(4);
        const int depth = FromDIP(5);
        dc.SetPen(text);
        dc.SetBrush(text);
        if (_folded) {
            const wxPoint points[] = { { left + 1, mid - half }, { left + 1 + depth, mid }, { left + 1, mid + half } };
            dc.DrawPolygon(3, points);
        } else {
            const wxPoint points[] = { { left, mid - depth / 2 }, { left + 2 * half, mid - depth / 2 }, { left + half, mid - depth / 2 + depth } };
            dc.DrawPolygon(3, points);
        }
        dc.SetFont(GetFont());
        dc.SetTextForeground(text);
        const int x = left + 2 * half + FromDIP(5);
        dc.DrawText(wxControl::Ellipsize(GetLabel(), dc, wxELLIPSIZE_END, std::max(0, size.x - x)), x, (size.y - dc.GetCharHeight()) / 2);
    }

    std::function<void()> _toggle;
    int _tracks = -1;
    bool _folded = false;
    bool _hover = false;
};

MainSequencer::MainSequencer(wxWindow* parent, bool smallWaveform, wxWindowID id, const wxPoint& pos, const wxSize& size)
{
    
    spdlog::debug("                Creating main sequencer");

    //(*Initialize(MainSequencer)
    wxFlexGridSizer* FlexGridSizer1;
    wxFlexGridSizer* FlexGridSizer2;
    wxFlexGridSizer* FlexGridSizer4;
    wxBoxSizer* BoxSizerViewRow;
    wxStaticText* StaticText1;

    Create(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL|wxWANTS_CHARS, _T("wxID_ANY"));
    FlexGridSizer1 = new wxFlexGridSizer(3, 3, 0, 0);
    FlexGridSizer1->AddGrowableCol(1);
    FlexGridSizer1->AddGrowableRow(1);
    FlexGridSizer2 = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizer2->AddGrowableCol(0);
    BoxSizerViewRow = new wxBoxSizer(wxHORIZONTAL);
    ViewLabel = new wxStaticText(this, wxID_ANY, _("View:"), wxDefaultPosition, wxDefaultSize, 0, _T("wxID_ANY"));
    StaticText1 = ViewLabel;
    BoxSizerViewRow->Add(StaticText1, 1, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 0);
    BitmapButton_ViewSearch = new wxBitmapButton(this, ID_BITMAPBUTTON_VIEW_SEARCH, wxArtProvider::GetBitmapBundle("wxART_FIND", wxART_BUTTON), wxDefaultPosition, wxDefaultSize, wxBU_AUTODRAW, wxDefaultValidator, _T("ID_BITMAPBUTTON_VIEW_SEARCH"));
    BitmapButton_ViewSearch->SetToolTip(_("Show sequencer prop filter"));
    BoxSizerViewRow->Add(BitmapButton_ViewSearch, 0, wxALIGN_CENTER_VERTICAL, 0);
    FlexGridSizer2->Add(BoxSizerViewRow, 1, wxTOP|wxLEFT|wxRIGHT|wxEXPAND, 3);
    ViewChoice = new wxChoice(this, ID_CHOICE_VIEW_CHOICE, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE_VIEW_CHOICE"));
    FlexGridSizer2->Add(ViewChoice, 1, wxBOTTOM|wxLEFT|wxRIGHT|wxEXPAND, 0);
    FlexGridSizer2->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer1->Add(FlexGridSizer2, 0, wxEXPAND, 0);
    FlexGridSizer4 = new wxFlexGridSizer(2, 0, 0, 0);
    FlexGridSizer4->AddGrowableCol(0);
    FlexGridSizer4->AddGrowableRow(1);
    PanelTimeLine = new TimeLine(this, ID_PANEL1, wxDefaultPosition, wxDLG_UNIT(this,wxSize(-1,15)), wxTAB_TRAVERSAL, _T("ID_PANEL1"));
    PanelTimeLine->SetMinSize(wxDLG_UNIT(this,wxSize(-1,15)));
    PanelTimeLine->SetMaxSize(wxDLG_UNIT(this,wxSize(-1,15)));
    FlexGridSizer4->Add(PanelTimeLine, 1, wxALL|wxEXPAND, 0);
    PanelWaveForm = new Waveform(this, ID_PANEL3, wxDefaultPosition, wxDLG_UNIT(this,wxSize(-1,40)), wxTAB_TRAVERSAL, _T("ID_PANEL3"));
    PanelWaveForm->SetMinSize(wxDLG_UNIT(this,wxSize(-1,40)));
    PanelWaveForm->SetMaxSize(wxDLG_UNIT(this,wxSize(-1,40)));
    FlexGridSizer4->Add(PanelWaveForm, 1, wxALL|wxEXPAND, 0);
    FlexGridSizer1->Add(FlexGridSizer4, 1, wxALL|wxEXPAND, 0);
    FlexGridSizer1->Add(-1,-1,1, wxALL|wxEXPAND, 5);
    PanelRowHeadings = new RowHeading(this, ID_PANEL6, wxDefaultPosition, wxDLG_UNIT(this,wxSize(90,-1)), wxTAB_TRAVERSAL, _T("ID_PANEL6"));
    PanelRowHeadings->SetMinSize(wxDLG_UNIT(this,wxSize(90,-1)));
    PanelRowHeadings->SetMaxSize(wxDLG_UNIT(this,wxSize(90,-1)));
    FlexGridSizer1->Add(PanelRowHeadings, 1, wxALL|wxEXPAND, 0);
    PanelEffectGrid = new EffectsGrid(this, ID_PANEL2, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL|wxFULL_REPAINT_ON_RESIZE, _T("ID_PANEL2"));
    FlexGridSizer1->Add(PanelEffectGrid, 1, wxALL|wxEXPAND, 0);
    ScrollBarEffectsVertical = new wxScrollBar(this, ID_SCROLLBAR_EFFECTS_VERTICAL, wxDefaultPosition, wxDefaultSize, wxSB_VERTICAL|wxALWAYS_SHOW_SB, wxDefaultValidator, _T("ID_SCROLLBAR_EFFECTS_VERTICAL"));
    ScrollBarEffectsVertical->SetScrollbar(0, 1, 10, 1);
    FlexGridSizer1->Add(ScrollBarEffectsVertical, 1, wxALL|wxEXPAND, 0);
    CheckBox_SuspendRender = new wxCheckBox(this, ID_CHECKBOX1, _("Suspend Render"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX1"));
    CheckBox_SuspendRender->SetValue(false);
    FlexGridSizer1->Add(CheckBox_SuspendRender, 1, wxALL|wxEXPAND, 0);
    ScrollBarEffectsHorizontal = new wxScrollBar(this, ID_SCROLLBAR_EFFECT_GRID_HORZ, wxDefaultPosition, wxDefaultSize, wxSB_HORIZONTAL|wxALWAYS_SHOW_SB, wxDefaultValidator, _T("ID_SCROLLBAR_EFFECT_GRID_HORZ"));
    ScrollBarEffectsHorizontal->SetScrollbar(0, 1, 100, 1);
    FlexGridSizer1->Add(ScrollBarEffectsHorizontal, 1, wxALL|wxEXPAND, 0);
    SetSizer(FlexGridSizer1);

    Connect(ID_SCROLLBAR_EFFECTS_VERTICAL, wxEVT_SCROLL_TOP|wxEVT_SCROLL_BOTTOM|wxEVT_SCROLL_LINEUP|wxEVT_SCROLL_LINEDOWN|wxEVT_SCROLL_PAGEUP|wxEVT_SCROLL_PAGEDOWN|wxEVT_SCROLL_THUMBTRACK|wxEVT_SCROLL_THUMBRELEASE|wxEVT_SCROLL_CHANGED, (wxObjectEventFunction)&MainSequencer::OnScrollBarEffectsVerticalScrollChanged);
    Connect(ID_SCROLLBAR_EFFECTS_VERTICAL, wxEVT_SCROLL_TOP, (wxObjectEventFunction)&MainSequencer::OnScrollBarEffectsVerticalScrollChanged);
    Connect(ID_SCROLLBAR_EFFECTS_VERTICAL, wxEVT_SCROLL_BOTTOM, (wxObjectEventFunction)&MainSequencer::OnScrollBarEffectsVerticalScrollChanged);
    Connect(ID_SCROLLBAR_EFFECTS_VERTICAL, wxEVT_SCROLL_LINEUP, (wxObjectEventFunction)&MainSequencer::OnScrollBarEffectsVerticalScrollChanged);
    Connect(ID_SCROLLBAR_EFFECTS_VERTICAL, wxEVT_SCROLL_LINEDOWN, (wxObjectEventFunction)&MainSequencer::OnScrollBarEffectsVerticalScrollChanged);
    Connect(ID_SCROLLBAR_EFFECTS_VERTICAL, wxEVT_SCROLL_PAGEUP, (wxObjectEventFunction)&MainSequencer::OnScrollBarEffectsVerticalScrollChanged);
    Connect(ID_SCROLLBAR_EFFECTS_VERTICAL, wxEVT_SCROLL_PAGEDOWN, (wxObjectEventFunction)&MainSequencer::OnScrollBarEffectsVerticalScrollChanged);
    Connect(ID_SCROLLBAR_EFFECTS_VERTICAL, wxEVT_SCROLL_THUMBTRACK, (wxObjectEventFunction)&MainSequencer::OnScrollBarEffectsVerticalScrollChanged);
    Connect(ID_SCROLLBAR_EFFECTS_VERTICAL, wxEVT_SCROLL_CHANGED, (wxObjectEventFunction)&MainSequencer::OnScrollBarEffectsVerticalScrollChanged);
    Connect(ID_BITMAPBUTTON_VIEW_SEARCH, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&MainSequencer::OnBitmapButton_ViewSearchClick);
    Connect(ID_CHECKBOX1, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&MainSequencer::OnCheckBox_SuspendRenderClick);
    Connect(ID_SCROLLBAR_EFFECT_GRID_HORZ, wxEVT_SCROLL_TOP|wxEVT_SCROLL_BOTTOM|wxEVT_SCROLL_LINEUP|wxEVT_SCROLL_LINEDOWN|wxEVT_SCROLL_PAGEUP|wxEVT_SCROLL_PAGEDOWN|wxEVT_SCROLL_THUMBTRACK|wxEVT_SCROLL_THUMBRELEASE|wxEVT_SCROLL_CHANGED, (wxObjectEventFunction)&MainSequencer::OnScrollBarEffectGridHorzScroll);
    Connect(ID_SCROLLBAR_EFFECT_GRID_HORZ, wxEVT_SCROLL_TOP, (wxObjectEventFunction)&MainSequencer::OnScrollBarEffectGridHorzScroll);
    Connect(ID_SCROLLBAR_EFFECT_GRID_HORZ, wxEVT_SCROLL_BOTTOM, (wxObjectEventFunction)&MainSequencer::OnScrollBarEffectGridHorzScroll);
    Connect(ID_SCROLLBAR_EFFECT_GRID_HORZ, wxEVT_SCROLL_LINEUP, (wxObjectEventFunction)&MainSequencer::OnScrollBarEffectsHorizontalScrollLineUp);
    Connect(ID_SCROLLBAR_EFFECT_GRID_HORZ, wxEVT_SCROLL_LINEDOWN, (wxObjectEventFunction)&MainSequencer::OnScrollBarEffectsHorizontalScrollLineDown);
    Connect(ID_SCROLLBAR_EFFECT_GRID_HORZ, wxEVT_SCROLL_PAGEUP, (wxObjectEventFunction)&MainSequencer::OnScrollBarEffectGridHorzScroll);
    Connect(ID_SCROLLBAR_EFFECT_GRID_HORZ, wxEVT_SCROLL_PAGEDOWN, (wxObjectEventFunction)&MainSequencer::OnScrollBarEffectGridHorzScroll);
    Connect(ID_SCROLLBAR_EFFECT_GRID_HORZ, wxEVT_SCROLL_THUMBTRACK, (wxObjectEventFunction)&MainSequencer::OnScrollBarEffectGridHorzScroll);
    Connect(ID_SCROLLBAR_EFFECT_GRID_HORZ, wxEVT_SCROLL_CHANGED, (wxObjectEventFunction)&MainSequencer::OnScrollBarEffectGridHorzScroll);
    //*)

#ifdef __WXOSX__
    wxFont fnt = CheckBox_SuspendRender->GetFont();
    fnt.SetFractionalPointSize(10.0);
    CheckBox_SuspendRender->SetFont(fnt);
#endif

    // Sequencer prop filter - hidden by default
    _seqFilterCtrl = new wxSearchCtrl(this, ID_TEXTCTRL_SEQ_FILTER,
        wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER);
    // Cap the min width so revealing it doesn't widen the View column past what
    // ViewChoice/ViewLabel already require - wxSearchCtrl's natural best size is wider.
    _seqFilterCtrl->SetMinSize(wxSize(FromDIP(1), -1));
    _seqFilterCtrl->SetDescriptiveText("Filter props...");
    _seqFilterCtrl->ShowCancelButton(true);
    _seqFilterCtrl->Bind(wxEVT_TEXT, &MainSequencer::OnSeqFilterText, this);
    _seqFilterCtrl->Bind(wxEVT_TEXT_ENTER, &MainSequencer::OnSeqFilterEnter, this);
    _seqFilterCtrl->Bind(wxEVT_SEARCHCTRL_CANCEL_BTN, &MainSequencer::OnSeqFilterCancel, this);
    _seqFilterCtrl->Bind(wxEVT_SEARCHCTRL_SEARCH_BTN, &MainSequencer::OnSeqFilterEnter, this);
    _seqFilterCtrl->Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& e) {
        if (e.GetKeyCode() == WXK_ESCAPE) { ShowSeqFilterPanel(false); }
        else { e.Skip(); }
    });
    FlexGridSizer2->Add(_seqFilterCtrl, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 2);
    _seqFilterCtrl->Hide();

    spdlog::debug("                Create time display control");
    timeDisplay = new TimeDisplayControl(this, wxID_ANY);
    FlexGridSizer2->Add(timeDisplay, 1, wxALL |wxEXPAND, 0);
    FlexGridSizer2->AddGrowableRow(4);

    _timingFoldBar = new TimingFoldBar(this, [this] { SetTimingRowsFolded(!mSequenceElements->GetTimingRowsFolded()); });
    FlexGridSizer2->Add(_timingFoldBar, 1, wxEXPAND, 0);

    // The timing rows scroll on their own, so each part gets a scroll bar beside it
    _timingScrollBar = new wxScrollBar(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSB_VERTICAL | wxALWAYS_SHOW_SB, wxDefaultValidator, "TimingScrollBar");
    _timingScrollBar->SetMinSize(wxSize(-1, 0));
    _timingScrollBar->Hide();
    for (const auto& type : { wxEVT_SCROLL_TOP, wxEVT_SCROLL_BOTTOM, wxEVT_SCROLL_LINEUP, wxEVT_SCROLL_LINEDOWN, wxEVT_SCROLL_PAGEUP,
                              wxEVT_SCROLL_PAGEDOWN, wxEVT_SCROLL_THUMBTRACK, wxEVT_SCROLL_CHANGED }) {
        _timingScrollBar->Bind(type, &MainSequencer::OnTimingScrollBar, this);
    }
    _verticalScrollBars = new ScrollBarSizer();
    FlexGridSizer1->Detach(ScrollBarEffectsVertical);
    _verticalScrollBars->Add(_timingScrollBar, 0, wxEXPAND | wxRESERVE_SPACE_EVEN_IF_HIDDEN);
    _verticalScrollBars->Add(ScrollBarEffectsVertical, 1, wxEXPAND);
    FlexGridSizer1->Insert(5, _verticalScrollBars, 1, wxEXPAND);

    FlexGridSizer2->Fit(this);
    FlexGridSizer2->SetSizeHints(this);

    if (smallWaveform) {
        SetSmallWaveform();
    } else {
        SetLargeWaveform();
    }

    // The same colour as the time display, the ruler and the row headings. Set last and as our own,
    // so that the controls in here keep theirs.
    SetOwnBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE));
    Bind(wxEVT_SYS_COLOUR_CHANGED, [this](wxSysColourChangedEvent& event) {
        event.Skip();
        SetOwnBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE));
        Refresh();
    });
    // The rows have to follow the new scaling, once the frame has laid itself out for it.
    Bind(wxEVT_DPI_CHANGED, [this](wxDPIChangedEvent& event) {
        event.Skip();
        CallAfter([this]() {
            if (xLightsFrame* frame = xLightsApp::GetFrame()) {
                frame->SetGridSpacing(frame->GridSpacing());
            }
            timeDisplay->Refresh();
        });
    });

    // The frame only learns of a new size from the Effect panel, which can be closed or floating
    PanelRowHeadings->Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
        event.Skip();
        CallAfter([this] {
            xLightsFrame* frame = xLightsApp::GetFrame();
            if (frame != nullptr && mSequenceElements != nullptr && PanelRowHeadings->GetMaxRows() != mSequenceElements->GetMaxRowsDisplayed()) {
                frame->ResizeMainSequencer();
            }
        });
    });

    _savedTopModel = "";
    mParent = parent;

    spdlog::debug("                Set handlers");
    SetHandlers(this);

    spdlog::debug("                Load key bindings");
    keyBindings.LoadDefaults();
    mCanUndo = false;
    mPasteByCell = false;
    // ReSharper disable CppVirtualFunctionCallInsideCtor
    SetName("MainSequencer");
    // ReSharper restore CppVirtualFunctionCallInsideCtor

    spdlog::debug("                Initialise touch bar");
#ifdef __XLIGHTS_HAS_TOUCHBARS__
    touchBarSupport.Init(this);
#endif
}

MainSequencer::~MainSequencer()
{
    // Tag positions are stored in SequenceElements now; nothing to clean up
    timeDisplay = nullptr; // wxWidgets will delete it

	//(*Destroy(MainSequencer)
	//*)
}

void MainSequencer::SetSequenceElements(SequenceElements* elements)
{
    mSequenceElements = elements;
    if (mSequenceElements != nullptr) {
        auto* config = GetXLightsConfig();
        mSequenceElements->SetTimingRowsChanged([this](const SequenceElements::TimingRowsChange& change) {
            PanelEffectGrid->TimingRowsChanged(change);
            PanelRowHeadings->TimingRowsChanged(change);
        });
        mSequenceElements->SetTimingRowsDisplayed(std::max<int>(SequenceElements::AUTO_TIMING_ROWS, config->ReadLong("xLightsTimingRows", SequenceElements::AUTO_TIMING_ROWS)));
        mSequenceElements->SetTimingRowsFolded(config->ReadBool("xLightsTimingRowsFolded", false));
    }
}

void MainSequencer::SetTimingRowsDisplayed(int rows)
{
    mSequenceElements->SetTimingRowsDisplayed(rows);
    UpdateEffectGridVerticalScrollBar();
}

void MainSequencer::SetTimingRowsFolded(bool folded)
{
    // Not under the mouse during a drag in the grid
    if (PanelEffectGrid->HasCapture()) return;
    mSequenceElements->SetTimingRowsFolded(folded);
    GetXLightsConfig()->Write("xLightsTimingRowsFolded", folded);
    UpdateEffectGridVerticalScrollBar();
}

void MainSequencer::ScrollTimingRows(int by)
{
    if (PanelEffectGrid->HasCapture()) return;
    mSequenceElements->SetFirstVisibleTimingRow(mSequenceElements->GetFirstVisibleTimingRow() + by);
    UpdateEffectGridVerticalScrollBar();
}

void MainSequencer::RefreshTimingFoldBar()
{
    _timingFoldBar->Refresh();
}

void MainSequencer::ShowTimingTrack(const Element* element, int layer)
{
    mSequenceElements->ShowTimingTrack(element, layer);
    UpdateEffectGridVerticalScrollBar();
}

void MainSequencer::OnTimingScrollBar(wxScrollEvent&)
{
    ScrollTimingRows(_timingScrollBar->GetThumbPosition() - mSequenceElements->GetFirstVisibleTimingRow());
}

void MainSequencer::SetShowAlternateTimingMark(bool b) {
    mShowAlternateTimingFormat = b;
}

void MainSequencer::UpdateEffectGridVerticalScrollBar()
{
    int position = mSequenceElements->GetFirstVisibleModelRow();
    int range = mSequenceElements->GetTotalNumberOfModelRows();
    int pageSize = std::max(1, mSequenceElements->GetMaxModelsDisplayed());
    int thumbSize = pageSize;
    ScrollBarEffectsVertical->SetScrollbar(position,thumbSize,range,pageSize);
    ScrollBarEffectsVertical->Refresh();

    const int timingRows = mSequenceElements->GetNumberOfTimingRows();
    const int allTimingRows = mSequenceElements->GetTotalNumberOfTimingRows();
    const bool scrolls = !mSequenceElements->GetTimingRowsFolded() && timingRows < allTimingRows;
    const int height = timingRows * DEFAULT_ROW_HEADING_HEIGHT;
    if (height != _timingScrollBar->GetMinSize().GetHeight() || scrolls != _timingScrollBar->IsShown()) {
        _timingScrollBar->SetMinSize(wxSize(-1, height));
        _timingScrollBar->Show(scrolls);
        _verticalScrollBars->Layout();
    }
    if (scrolls) {
        _timingScrollBar->SetScrollbar(mSequenceElements->GetFirstVisibleTimingRow(), timingRows, allTimingRows, timingRows);
    }
    int tracks = 0;
    for (int i = 0; i < allTimingRows; ++i) {
        if (mSequenceElements->GetAllRowInformation(i)->layerIndex == 0) ++tracks;
    }
    _timingFoldBar->Set(tracks, mSequenceElements->GetTimingRowsFolded());
    PanelEffectGrid->Draw();
    PanelRowHeadings->Refresh();
}

bool MainSequencer::UpdateTimeDisplay(int time_ms, const std::vector<float> &fps, bool render)
{
    int time = time_ms >= 0 ? time_ms : 0;
    int msec = time % 1000;
    int seconds = time / 1000;
    int minutes = seconds / 60;
    seconds = seconds % 60;
    wxString play_time = wxString::Format("Time: %d:%02d.%03d", minutes, seconds, msec);
    if(mShowAlternateTimingFormat) {
        int totalSeconds = (minutes * 60) + seconds;
        play_time = wxString::Format("Time: %d.%03ds", totalSeconds, msec);
    }
    wxString fpsStr;
    if (!fps.empty()) {
        fpsStr = wxString::Format("FPS: ");
        for (auto &f : fps) {
            fpsStr += wxString::Format(" %5.1f", f);
        }
    }
    if (timeDisplay != nullptr) {
        return timeDisplay->SetLabels(play_time, fpsStr, render);
    }
    return false;
}

void MainSequencer::UpdateSelectedDisplay(int selected)
{
    if (selected == 0) {
        timeDisplay->SetSelected("");
    } else {
        if(mShowAlternateTimingFormat) {
            int seconds = selected / 1000;
            int milliseconds = selected % 1000;
            timeDisplay->SetSelected(wxString::Format("Selected: %d.%03ds", seconds, milliseconds));
        } else {
            timeDisplay->SetSelected(wxString::Format("Selected: %s", FORMATTIME(selected)));
        }
    }
}

void MainSequencer::OnScrollBarEffectGridHorzScroll(wxScrollEvent& event)
{
    int position = ScrollBarEffectsHorizontal->GetThumbPosition();
    int timeLength = PanelTimeLine->GetTimeLength();

    int startTime = (int)(((double)position/(double)timeLength) * (double)timeLength);
    PanelTimeLine->SetStartTimeMS(startTime);
    UpdateEffectGridHorizontalScrollBar();
}

void MainSequencer::OnScrollBarEffectsVerticalScrollChanged(wxScrollEvent& event)
{
    int position = ScrollBarEffectsVertical->GetThumbPosition();
    int scroll = mSequenceElements->SetFirstVisibleModelRow(position);
    PanelEffectGrid->ScrollBy(scroll);
    UpdateEffectGridVerticalScrollBar();
}

void MainSequencer::mouseWheelMoved(wxMouseEvent& event)
{
    bool fromTrackPad = IsMouseEventFromTouchpad();
    int i = event.GetWheelRotation();
    if (event.GetWheelAxis() == wxMOUSE_WHEEL_HORIZONTAL) {
        int position = ScrollBarEffectsHorizontal->GetThumbPosition();
        int ts = ScrollBarEffectsHorizontal->GetThumbSize() / 10;
        if (fromTrackPad) {
            ts = PanelTimeLine->GetTimeMSfromPosition(std::abs(event.GetWheelRotation()));
        }
        if (ts ==0) {
            ts = 1;
        }
        if (i < 0) {
            if (position > 0) {
                position -= ts;
            }
        } else if (i > 0) {
            position += ts;
        }
        if (position >= ScrollBarEffectsHorizontal->GetRange()) {
            position = ScrollBarEffectsHorizontal->GetRange() - 1;
        }
        ScrollBarEffectsHorizontal->SetThumbPosition(position);
        wxCommandEvent eventScroll(EVT_HORIZ_SCROLL);
        HorizontalScrollChanged(eventScroll);
    } else {
        int position = ScrollBarEffectsVertical->GetThumbPosition();
        int positionAdj = 1;
        if (fromTrackPad) {
            static int accumulated = 0;
            static long long lastEventTime = 0;
            long long eventTime = event.GetTimestamp();
            long long diffTime = eventTime - lastEventTime;
            lastEventTime = eventTime;
            if (diffTime > 500) {
                accumulated = 0;
            }
            if (accumulated < 0 && event.GetWheelRotation() > 0) {
                if (std::abs(accumulated) > DEFAULT_ROW_HEADING_HEIGHT) {
                    positionAdj = std::abs(accumulated) / DEFAULT_ROW_HEADING_HEIGHT;
                }
                accumulated = i;
                i = -1;
            } else if (accumulated > 0 && event.GetWheelRotation() < 0) {
                if (std::abs(accumulated) > DEFAULT_ROW_HEADING_HEIGHT) {
                    positionAdj = std::abs(accumulated) / DEFAULT_ROW_HEADING_HEIGHT;
                }
                accumulated = i;
                i = 1;
            } else {
                accumulated += event.GetWheelRotation();
                if (std::abs(accumulated) > DEFAULT_ROW_HEADING_HEIGHT) {
                    positionAdj = std::abs(accumulated) / DEFAULT_ROW_HEADING_HEIGHT;
                    if (accumulated > 0) {
                        accumulated -= positionAdj * DEFAULT_ROW_HEADING_HEIGHT;
                    } else {
                        accumulated += positionAdj * DEFAULT_ROW_HEADING_HEIGHT;
                    }
                } else {
                    positionAdj = 0;
                }
                if (event.GetWheelRotation() == 0) {
                    accumulated = 0;
                }
            }
        }
        
        // Over the timing rows it scrolls those, if they do not all fit
        auto* source = wxDynamicCast(event.GetEventObject(), wxWindow);
        const int y = PanelEffectGrid->ScreenToClient(source != nullptr ? source->ClientToScreen(event.GetPosition()) : wxGetMousePosition()).y;
        if (_timingScrollBar->IsShown() && y >= 0 && y < mSequenceElements->GetNumberOfTimingRows() * DEFAULT_ROW_HEADING_HEIGHT) {
            if (positionAdj && i != 0) {
                ScrollTimingRows(i < 0 ? positionAdj : -positionAdj);
            }
            return;
        }

        if (positionAdj) {
            if (i < 0) {
                if (position < ScrollBarEffectsVertical->GetRange()-1) {
                    position += positionAdj;
                    ScrollBarEffectsVertical->SetThumbPosition(position);
                    int scroll = mSequenceElements->SetFirstVisibleModelRow(position);
                    PanelEffectGrid->ScrollBy(scroll);
                }
            } else if (i > 0) {
                if (position > 0) {
                    position -= positionAdj;
                    ScrollBarEffectsVertical->SetThumbPosition(position);
                    int scroll = mSequenceElements->SetFirstVisibleModelRow(position);
                    PanelEffectGrid->ScrollBy(scroll);
                }
            }
        }
        mSequenceElements->PopulateVisibleRowInformation();
        PanelEffectGrid->ForceRefresh();  // call this so we can check if we need to update which effects are selected
        PanelRowHeadings->Refresh();
    }
}

// Bindings that only move the view or the playback, so they leave a marquee drag in progress.
static bool KeepsMarqueeDrag(const std::string& type)
{
    static const std::set<std::string> types = {
        "ZOOM_IN", "ZOOM_OUT", "MARK_SPOT", "RETURN_TO_SPOT",
        "PRIOR_TAG", "NEXT_TAG", "PLAY_PRIOR_TAG", "PLAY_NEXT_TAG",
        "PREVIOUS_FRAME", "NEXT_FRAME", "INCREASE_SPEED", "DECREASE_SPEED",
        "AUDIO_FULL_SPEED", "AUDIO_F_1_5_SPEED", "AUDIO_F_2_SPEED", "AUDIO_F_3_SPEED", "AUDIO_F_4_SPEED",
        "AUDIO_S_3_4_SPEED", "AUDIO_S_1_2_SPEED", "AUDIO_S_1_4_SPEED",
        "CANCEL_RENDER", "TOGGLE_RENDER"
    };
    return types.contains(type);
}

bool MainSequencer::HandleSequencerKeyBinding(wxKeyEvent& event)
{
    

    if (mSequenceElements != nullptr) {

        auto k = event.GetKeyCode();
        if (k == WXK_SHIFT || k == WXK_CONTROL || k == WXK_ALT || k == WXK_RAW_CONTROL) return false;

        if ((!event.ControlDown() && !event.CmdDown() && !event.AltDown() && !event.RawControlDown()) ||
            ((k == 'A' || k == 'a') && (event.ControlDown() || event.CmdDown() || event.RawControlDown()) && !event.AltDown())) {
            // Just a regular key ... If current focus is a control then we need to not process this
            if (dynamic_cast<wxControl*>(event.GetEventObject()) != nullptr &&
                (k < 128 || k == WXK_NUMPAD_END || k == WXK_NUMPAD_HOME || k == WXK_NUMPAD_INSERT || k == WXK_HOME || k == WXK_END || k == WXK_NUMPAD_SUBTRACT || k == WXK_NUMPAD_DECIMAL)) {
                return false;
            }
        }

        auto binding = keyBindings.Find(event, KBSCOPE::Sequence);
        if (binding != nullptr) {
            std::string type = binding->GetType();
            // A key can arrive in the middle of a drag, and most of them act on the selected effect.
            if (!KeepsMarqueeDrag(type)) {
                PanelEffectGrid->FinishMarquee();
            }
            if (type == "TIMING_ADD") {
                InsertTimingMarkFromRange();
            }
            else if (type == "TIMING_SPLIT") {
                SplitTimingMark();
            }
            else if (type == "TIMING_DIVIDE_2") {
                DivideTimingTrack(2);
            }
            else if (type == "TIMING_DIVIDE_3") {
                DivideTimingTrack(3);
            }
            else if (type == "TIMING_DIVIDE_4") {
                DivideTimingTrack(4);
            }
            else if (type == "TIMING_DIVIDE_6") {
                DivideTimingTrack(6);
            }
            else if (type == "TIMING_DIVIDE_8") {
                DivideTimingTrack(8);
            }
            else if (type == "TIMING_DIVIDE_12") {
                DivideTimingTrack(12);
            }
            else if (type == "TIMING_DIVIDE_16") {
                DivideTimingTrack(16);
            } else if (type == "EFFECTS_TO_TIMING") {
                PanelEffectGrid->CreateTimingFromSelectedEffects();
            } else if (type == "SELECT_TIMING_1") {
                PanelRowHeadings->SelectTiming(0);
            } else if (type == "SELECT_TIMING_2") {
                PanelRowHeadings->SelectTiming(1);
            } else if (type == "SELECT_TIMING_3") {
                PanelRowHeadings->SelectTiming(2);
            } else if (type == "SELECT_TIMING_4") {
                PanelRowHeadings->SelectTiming(3);
            } else if (type == "SELECT_TIMING_5") {
                PanelRowHeadings->SelectTiming(4);
            } else if (type == "SELECT_TIMING_6") {
                PanelRowHeadings->SelectTiming(5);
            } else if (type == "SELECT_TIMING_7") {
                PanelRowHeadings->SelectTiming(6);
            } else if (type == "SELECT_TIMING_8") {
                PanelRowHeadings->SelectTiming(7);
            } else if (type == "SELECT_TIMING_9") {
                PanelRowHeadings->SelectTiming(8);
            } else if (type == "SELECT_NO_TIMING") {
                PanelRowHeadings->SelectTiming(-1);
            } else if (type == "ZOOM_IN") {
                PanelTimeLine->ZoomIn();
            }
            else if (type == "ZOOM_OUT") {
                PanelTimeLine->ZoomOut();
            }
            else if (type == "ZOOM_SEL") {
                PanelTimeLine->ZoomSelection();
            }
            else if (type == "RANDOM") {
                Effect* ef = PanelEffectGrid->Paste("Random\t\t\n", xlights_version_string);
                SelectEffect(ef);
            }
            else if (type == "EFFECT") {
                if (PanelEffectGrid->GetSelectedEffect() == nullptr) {
                    // reset default settings if appropriate
                    if (binding->GetEffectName() != xLightsApp::GetFrame()->GetEffectsPanel()->EffectChoicebook->GetChoiceCtrl()->GetStringSelection()) {
                        xLightsApp::GetFrame()->ResetPanelDefaultSettings(binding->GetEffectName(), nullptr, true);
                    }

                    // If the binding has no effect string, get the default settings from the panel
                    // This ensures effects added via keyboard shortcut get proper defaults (like Scale to Buffer)
                    std::string effectSettings = binding->GetEffectString();
                    std::string panelPalette;
                    const std::string panelSettings = xLightsApp::GetFrame()->GetEffectTextFromWindows(panelPalette);
                    const std::string palette = PaletteForNewEffect(effectSettings, panelPalette);
                    if (effectSettings.empty()) {
                        effectSettings = panelSettings;
                    }

                    Effect* ef = PanelEffectGrid->PasteNewEffect(binding->GetEffectName() + "\t" + effectSettings + "\t" + palette + "\n", binding->GetEffectDataVersion(),
                                                               !binding->GetEffectString().empty());
                    if (ef != nullptr) {
                        SelectEffect(ef);
                    }
                }
            }
            else if (type == "APPLYSETTING") {
                SettingsMap newSetting = SettingsMap();
                newSetting.Parse(nullptr, binding->GetEffectString(), "");

                // Apply setting on the UI
                xLightsApp::GetFrame()->SetEffectControls(newSetting);

                // Now apply it to all selected effects
                for (const auto& s : newSetting) {
                    ApplyEffectSettingToSelected("", s.first, s.second, nullptr, "");
                }
            }
            else if (type == "PRESET") {
                Effect* ef = xLightsApp::GetFrame()->ApplyEffectsPreset(binding->GetEffectName());
                PanelEffectGrid->SelectEffect(ef);
            }
            else if (type == "EFFECT_SETTINGS_TOGGLE") {
                wxCommandEvent e;
                xLightsApp::GetFrame()->ShowHideEffectSettingsWindow(e);
            }
            else if (type == "SAVE_SEQUENCE") {
                xLightsApp::GetFrame()->SaveSequence();
            }
            else if (type == "SAVEAS_SEQUENCE") {
                xLightsApp::GetFrame()->SaveAsSequence();
            }
            else if (type == "EFFECT_ASSIST_TOGGLE") {
                wxCommandEvent e;
                xLightsApp::GetFrame()->ShowHideEffectAssistWindow(e);
            }
            else if (type == "COLOR_TOGGLE") {
                wxCommandEvent e;
                xLightsApp::GetFrame()->ShowHideColorWindow(e);
            }
            else if (type == "LAYER_SETTING_TOGGLE") {
                wxCommandEvent e;
                xLightsApp::GetFrame()->ShowHideBufferSettingsWindow(e);
            }
            else if (type == "LAYER_BLENDING_TOGGLE") {
                wxCommandEvent e;
                xLightsApp::GetFrame()->ShowHideLayerBlendingWindow(e);
            }
            else if (type == "MODEL_PREVIEW_TOGGLE") {
                ToggleModelPreview();
            }
            else if (type == "HOUSE_PREVIEW_TOGGLE") {
                ToggleHousePreview();
            }
            else if (type == "VIDEO_PREVIEW_TOGGLE") {
                ToggleVideoPreview();
            }
            else if (type == "EFFECTS_TOGGLE") {
                wxCommandEvent e;
                xLightsApp::GetFrame()->ShowHideEffectDropper(e);
            }
            else if (type == "DISPLAY_ELEMENTS_TOGGLE") {
                wxCommandEvent e;
                xLightsApp::GetFrame()->ShowHideDisplayElementsWindow(e);
            }
            else if (type == "JUKEBOX_TOGGLE") {
                wxCommandEvent e;
                xLightsApp::GetFrame()->OnMenuItem_JukeboxSelected(e);
            }
            else if (type == "LOCK_EFFECT") {
                PanelEffectGrid->LockEffects(true);
            }
            else if (type == "CANCEL_RENDER") {
                CancelRender();
            }
            else if (type == "TOGGLE_RENDER") {
                CheckBox_SuspendRender->SetValue(!CheckBox_SuspendRender->GetValue());
                ToggleRender(CheckBox_SuspendRender->GetValue());
            }
            else if (type == "UNLOCK_EFFECT") {
                PanelEffectGrid->LockEffects(false);
            }
            else if (type == "MARK_SPOT") {
                SavePosition();
            }
            else if (type == "RETURN_TO_SPOT") {
                RestorePosition();
            }
            else if (type == "PRIOR_TAG") {
                PanelTimeLine->GoToPriorTag();
            } else if (type == "JUKEBOX_BTN_1") {
                JukeboxPanel* jukeboxPanel = xLightsApp::GetFrame()->GetJukeboxPanel();
                if (jukeboxPanel != nullptr) {
                    jukeboxPanel->PlayItem(1);
                }
            } else if (type == "JUKEBOX_BTN_2") {
                JukeboxPanel* jukeboxPanel = xLightsApp::GetFrame()->GetJukeboxPanel();
                if (jukeboxPanel != nullptr) {
                    jukeboxPanel->PlayItem(2);
                }
            } else if (type == "JUKEBOX_BTN_3") {
                JukeboxPanel* jukeboxPanel = xLightsApp::GetFrame()->GetJukeboxPanel();
                if (jukeboxPanel != nullptr) {
                    jukeboxPanel->PlayItem(3);
                }
            } else if (type == "JUKEBOX_BTN_4") {
                JukeboxPanel* jukeboxPanel = xLightsApp::GetFrame()->GetJukeboxPanel();
                if (jukeboxPanel != nullptr) {
                    jukeboxPanel->PlayItem(4);
                }
            } else if (type == "JUKEBOX_BTN_5") {
                JukeboxPanel* jukeboxPanel = xLightsApp::GetFrame()->GetJukeboxPanel();
                if (jukeboxPanel != nullptr) {
                    jukeboxPanel->PlayItem(5);
                }
            }
            else if (type == "PREVIOUS_FRAME" || type == "NEXT_FRAME") {
                xLightsApp::GetFrame()->StepSequenceFrame(type == "PREVIOUS_FRAME" ? -1 : 1);
            }
            else if (type == "NEXT_TAG") {
                PanelTimeLine->GoToNextTag();
            }
            else if (type == "EFFECT_DESCRIPTION") {
                PanelEffectGrid->SetEffectsDescription();
            }
            else if (type == "EFFECT_ALIGN_START") {
                PanelEffectGrid->AlignSelectedEffects(EFF_ALIGN_MODE::ALIGN_START_TIMES);
            }
            else if (type == "EFFECT_ALIGN_END") {
                PanelEffectGrid->AlignSelectedEffects(EFF_ALIGN_MODE::ALIGN_END_TIMES);
            }
            else if (type == "EFFECT_ALIGN_BOTH") {
                PanelEffectGrid->AlignSelectedEffects(EFF_ALIGN_MODE::ALIGN_BOTH_TIMES);
            }
            else if (type == "INSERT_LAYER_ABOVE") {
                PanelEffectGrid->InsertEffectLayerAbove();
            } else if (type == "INCREASE_SPEED") {
                float t = xLightsApp::GetFrame()->GetPlaySpeed();
                xLightsApp::GetFrame()->SetPlaySpeedTo(t + 0.25);
                xLightsApp::GetFrame()->SetStatusText(wxString::Format("Speed now set %.2f ", t + 0.25));
            } else if (type == "DECREASE_SPEED") {
                float t = xLightsApp::GetFrame()->GetPlaySpeed();
                if (t > 0.50) {
                    xLightsApp::GetFrame()->SetPlaySpeedTo(t - 0.25);
                    xLightsApp::GetFrame()->SetStatusText(wxString::Format("Speed now set %.2f ", t - 0.25));
                }
            } else if (type == "PLAY_PRIOR_TAG") {
                spdlog::debug("play prior tag");
                wxCommandEvent playEvent(EVT_SEQUENCE_PRIOR_TAG);
                wxPostEvent(xLightsApp::GetFrame(), playEvent);
            } else if (type == "PLAY_NEXT_TAG") {
                spdlog::debug("play next tag");
                wxCommandEvent playEvent(EVT_SEQUENCE_NEXT_TAG);
                wxPostEvent(xLightsApp::GetFrame(), playEvent);
            }
            else if (type == "AUDIO_FULL_SPEED") {
                xLightsApp::GetFrame()->SetPlaySpeedTo(1.0);
            }
            else if (type == "AUDIO_F_1_5_SPEED") {
                xLightsApp::GetFrame()->SetPlaySpeedTo(1.5);
            }
            else if (type == "AUDIO_F_2_SPEED") {
                xLightsApp::GetFrame()->SetPlaySpeedTo(2.0);
            }
            else if (type == "AUDIO_F_3_SPEED") {
                xLightsApp::GetFrame()->SetPlaySpeedTo(3.0);
            }
            else if (type == "AUDIO_F_4_SPEED") {
                xLightsApp::GetFrame()->SetPlaySpeedTo(4.0);
            }
            else if (type == "AUDIO_S_3_4_SPEED") {
                xLightsApp::GetFrame()->SetPlaySpeedTo(0.75);
            }
            else if (type == "AUDIO_S_1_2_SPEED") {
                xLightsApp::GetFrame()->SetPlaySpeedTo(0.5);
            }
            else if (type == "AUDIO_S_1_4_SPEED") {
                xLightsApp::GetFrame()->SetPlaySpeedTo(0.25);
            }
            else if (type == "SELECT_ALL") {
                mSequenceElements->SelectAllEffects();
                PanelEffectGrid->Refresh();
            }
            else if (type == "SELECT_ALL_NO_TIMING") {
                mSequenceElements->SelectAllEffectsNoTiming();
                PanelEffectGrid->Refresh();
            }
            else if (type == "INSERT_LAYER_BELOW") {
                PanelEffectGrid->InsertEffectLayerBelow();
            }
            else if (type == "TOGGLE_ELEMENT_EXPAND") {
                PanelEffectGrid->ToggleExpandElement(PanelRowHeadings);
            }
            else if (type == "SHOW_PRESETS") {
                xLightsApp::GetFrame()->ShowPresetsPanel();
            }
            else if (type == "PRESETS_TOGGLE") {
                xLightsApp::GetFrame()->TogglePresetsPanel();
            }
            else if (type == "VALUECURVES_TOGGLE") {
                wxCommandEvent e;
                xLightsApp::GetFrame()->OnMenuItem_ValueCurvesSelected(e);
            }
            else if (type == "COLOR_DROPPER_TOGGLE") {
                wxCommandEvent e;
                xLightsApp::GetFrame()->OnMenuItem_ColourDropperSelected(e);
            }
            else if (type == "SEARCH_TOGGLE") {
                wxCommandEvent e;
                xLightsApp::GetFrame()->OnMenuItemSelectEffectSelected(e);
            }
            else if (type == "FILTER_SEQUENCER") {
                ShowSeqFilterPanel(!_seqFilterCtrl->IsShown());
            }
            else if (type == "PERSPECTIVES_TOGGLE") {
                wxCommandEvent e;
                xLightsApp::GetFrame()->ShowHidePerspectivesWindow(e);
            }
            else if (type == "EFFECT_UPDATE") {
                wxCommandEvent eventEffectUpdated(EVT_EFFECT_UPDATED);
                wxPostEvent(GetParent(), eventEffectUpdated);
            }
            else if (type == "COLOR_UPDATE") {
                wxCommandEvent eventEffectUpdated(EVT_EFFECT_PALETTE_UPDATED);
                wxPostEvent(GetParent(), eventEffectUpdated);
            }
            else if (type == "MODEL_TOGGLE") {
                
                PanelEffectGrid->EnDisableSelectedModelWithRefresh();
            
            } else if (type == "MODEL_DISABLE") {
                
                PanelEffectGrid->EnDisableSelectedModelWithRefresh(1);

            }
            else if (type == "MODEL_ENABLE") {
                
                PanelEffectGrid->EnDisableSelectedModelWithRefresh(0);

            } 
            else if (type == "EFFECT_TOGGLE") {

                PanelEffectGrid->EnDisableRenderEffectsWithRefresh();                

            } 
            else if (type == "EFFECT_DISABLE") {

                PanelEffectGrid->EnDisableRenderEffectsWithRefresh(1);

            } 
            else if (type == "EFFECT_ENABLE") {

                PanelEffectGrid->EnDisableRenderEffectsWithRefresh(0);

            } 
            else if (type == "MODEL_EFFECT_TOGGLE") {

                PanelEffectGrid->EnDisableSelectedModelOrEffectsWithRefresh();

            } else if (type == "ALTERNATE_PASTE") {
                if (mSequenceElements != nullptr) {
                    Paste(false, true);
                }
            }
            else {
                spdlog::warn("Keybinding '{}' not recognised.", (const char*)type.c_str());
                wxASSERT(false);
                return false;
            }
            event.StopPropagation();
            return true;
        }
    }

    return xLightsApp::GetFrame()->HandleAllKeyBinding(event);
}

void MainSequencer::OnCharHook(wxKeyEvent& event)
{
    // wxSearchCtrl on Windows contains inner children; walk ancestry to check
    if (_seqFilterCtrl != nullptr && _seqFilterCtrl->IsShown()) {
        wxWindow* evtWin = dynamic_cast<wxWindow*>(event.GetEventObject());
        while (evtWin != nullptr) {
            if (evtWin == _seqFilterCtrl) { event.Skip(); return; }
            evtWin = evtWin->GetParent();
        }
    }

    wxChar uc = event.GetKeyCode();

    // Before the key bindings: Escape is bound to cancelling a render.
    if (uc == WXK_ESCAPE && PanelEffectGrid->CancelEffectMove()) {
        event.StopPropagation();
        return;
    }

    if (mSequenceElements != nullptr && xLightsApp::GetFrame() != nullptr && xLightsApp::GetFrame()->IsACActive())
    {
        if (PanelEffectGrid->HandleACKey(uc, event.ShiftDown()))
        {
            event.StopPropagation();
            return;
        }
    }

    if (HandleSequencerKeyBinding(event)) return;

    switch (uc) {
    case WXK_BACK:
    case WXK_INSERT:
    case WXK_NUMPAD_INSERT:
    case WXK_DELETE:
    case WXK_UP:
    case WXK_DOWN:
    case WXK_LEFT:
    case WXK_RIGHT:
        PanelEffectGrid->FinishMarquee();
        break;
    default:
        break;
    }

    //printf("OnCharHook %d   %c\n", uc, uc);
    switch(uc)
    {
        case WXK_BACK:
			PanelEffectGrid->DeleteSelectedEffects();
			event.StopPropagation();
			break;
		case WXK_INSERT:
		case WXK_NUMPAD_INSERT:
#ifdef __WXMSW__
			if (event.ControlDown())
			{
                if (mSequenceElements != nullptr) {
                    Copy();
                }
				event.StopPropagation();
			}
			else if (event.ShiftDown())
			{
                if (mSequenceElements != nullptr) {
                    Paste();
                }
				event.StopPropagation();
			}
#endif
			break;
		case WXK_DELETE:
#ifdef __WXMSW__
			if (!event.ShiftDown())
#endif
			{
				// Delete
                if (mSequenceElements != nullptr) {
                    PanelEffectGrid->DeleteSelectedEffects();
                }
				event.StopPropagation();
			}
#ifdef __WXMSW__
			else
			{
				// Cut - windows only
                if (mSequenceElements != nullptr) {
                    Cut();
                }
				event.StopPropagation();
			}
#endif
			break;
        case WXK_UP:
            PanelEffectGrid->MoveSelectedEffectUp(event.ShiftDown());
            event.StopPropagation();
            break;
        case WXK_DOWN:
            PanelEffectGrid->MoveSelectedEffectDown(event.ShiftDown());
            event.StopPropagation();
            break;
        case WXK_LEFT:
            PanelEffectGrid->MoveSelectedEffectLeft(event.ShiftDown(), event.ControlDown() || event.RawControlDown(), event.AltDown());
            event.StopPropagation();
            break;
        case WXK_RIGHT:
            PanelEffectGrid->MoveSelectedEffectRight(event.ShiftDown(), event.ControlDown() || event.RawControlDown(), event.AltDown());
            event.StopPropagation();
            break;
        case '0':
        case '1':
        case '2':
        case '3':
        case '4':
        case '5':
        case '6':
        case '7':
        case '8':
        case '9':
        case WXK_NUMPAD0:
        case WXK_NUMPAD1:
        case WXK_NUMPAD2:
        case WXK_NUMPAD3:
        case WXK_NUMPAD4:
        case WXK_NUMPAD5:
        case WXK_NUMPAD6:
        case WXK_NUMPAD7:
        case WXK_NUMPAD8:
        case WXK_NUMPAD9:
        {
            int number = wxAtoi(uc);

            if (number > 9) number -= WXK_NUMPAD0;

            if (event.ControlDown() || event.RawControlDown()) {
                if (event.ShiftDown()) {
                    PanelTimeLine->SetStartTimeMS(number * 10 * PanelTimeLine->GetTimeLength() / 100);
                    UpdateEffectGridHorizontalScrollBar();
                } else {
                    PanelTimeLine->GoToTag(number);
                }
            }
        }
            break;
        case WXK_PAGEUP:
            if (event.ControlDown() || event.RawControlDown()) {
                ScrollToRow(0);
            } else {
                ScrollToRow(std::max(0, mSequenceElements->GetFirstVisibleModelRow() - mSequenceElements->GetMaxModelsDisplayed()));
            }
            break;
        case WXK_PAGEDOWN:
            if (event.ControlDown() || event.RawControlDown()) {
                ScrollToRow(mSequenceElements->GetTotalNumberOfModelRows());
            } else {
                ScrollToRow(std::min(mSequenceElements->GetTotalNumberOfModelRows() - mSequenceElements->GetMaxModelsDisplayed(), mSequenceElements->GetFirstVisibleModelRow() + mSequenceElements->GetMaxModelsDisplayed()));
            }
            break;
        case WXK_ESCAPE:
            CancelRender();
            break;
        default:
            event.Skip();
            break;
    }
}

void MainSequencer::CancelRender()
{
    static bool escapeReenter = false;

    if (!escapeReenter) {
        escapeReenter = true;
        if (mSequenceElements != nullptr && xLightsApp::GetFrame() != nullptr) {
            xLightsApp::GetFrame()->AbortRender();
        }
        escapeReenter = false;
    }
}

void MainSequencer::ToggleRender(bool off)
{
    if (mSequenceElements == nullptr) return;
    if (off) CancelRender();
    xLightsApp::GetFrame()->SuspendRender(off);
}

void MainSequencer::OnKeyDown(wxKeyEvent& event)
{
    //wxChar uc = event.GetUnicodeKey();
    //printf("OnKeyDown %d   %c\n", uc, uc);
    event.Skip();
}

void MainSequencer::OnChar(wxKeyEvent& event)
{
    // wxSearchCtrl on Windows contains inner children; walk ancestry to check
    if (_seqFilterCtrl != nullptr && _seqFilterCtrl->IsShown()) {
        wxWindow* evtWin = dynamic_cast<wxWindow*>(event.GetEventObject());
        while (evtWin != nullptr) {
            if (evtWin == _seqFilterCtrl) { event.Skip(); return; }
            evtWin = evtWin->GetParent();
        }
    }

    wxChar uc = event.GetUnicodeKey();

    // While the mouse is captured Windows sends no wxEVT_CHAR_HOOK for Escape, only this event.
    if (uc == WXK_ESCAPE && PanelEffectGrid->CancelEffectMove()) {
        event.StopPropagation();
        return;
    }

    if (mSequenceElements != nullptr && xLightsApp::GetFrame() != nullptr && xLightsApp::GetFrame()->IsACActive())
    {
        if (PanelEffectGrid->HandleACKey(uc))
        {
            event.StopPropagation();
            return;
        }
    }

    if (HandleSequencerKeyBinding(event)) return;

    if (event.CmdDown() || event.ControlDown()) {
        PanelEffectGrid->FinishMarquee(); // cut, copy, paste, undo and redo
    }

    //printf("OnChar %d   %c\n", uc, uc);
    switch(uc)
    {
        case 'c':
        case 'C':
        case WXK_CONTROL_C:
            if (event.CmdDown() || event.ControlDown()) {
                if (mSequenceElements != nullptr) {
                    Copy();
                    event.StopPropagation();
                }
            }
            break;
        case 'x':
        case 'X':
        case WXK_CONTROL_X:
            if (event.CmdDown() || event.ControlDown()) {
                if (mSequenceElements != nullptr) {
                    Cut();
                    event.StopPropagation();
                }
            }
            break;
        case 'v':
        case 'V':
        case WXK_CONTROL_V:
            if (event.CmdDown() || event.ControlDown()) {
                Paste();
                event.StopPropagation();
            }
            break;
        case 'z':
        case 'Z':
        case WXK_CONTROL_Z:
            if(!event.ShiftDown()) {
                if ((event.CmdDown() || event.ControlDown())) {
                    UndoOrRedo(false);
                    event.StopPropagation();
                }
            } else {
                if ((event.CmdDown() || event.ControlDown())) {
                    UndoOrRedo(true);
                    event.StopPropagation();
                }
            }
            break;
        case 'y':
        case 'Y':
        case WXK_CONTROL_Y:
            if (event.CmdDown() || event.ControlDown()) {
                UndoOrRedo(true);
                event.StopPropagation();
            }
            break;
        case WXK_ESCAPE: {
            static bool escapeReenter = false;

            if (!escapeReenter) {
                escapeReenter = true;
                if (mSequenceElements != nullptr && xLightsApp::GetFrame() != nullptr) {
                    xLightsApp::GetFrame()->AbortRender();
                }
                escapeReenter = false;
            }
        }
        break;
    }
}

void MainSequencer::ToggleHousePreview() {
    if (mSequenceElements != nullptr && xLightsApp::GetFrame() != nullptr) {
        wxCommandEvent event;
        xLightsApp::GetFrame()->ShowHideHousePreview(event);
    }
}

void MainSequencer::ToggleModelPreview() {
    if (mSequenceElements != nullptr && xLightsApp::GetFrame() != nullptr) {
        wxCommandEvent event;
        xLightsApp::GetFrame()->ShowHideModelPreview(event);
    }
}

void MainSequencer::ToggleVideoPreview() {
    if (mSequenceElements != nullptr && xLightsApp::GetFrame() != nullptr) {
        wxCommandEvent event;
        xLightsApp::GetFrame()->OnMenuItemShowHideVideoPreview(event);
    }
}

void MainSequencer::TouchPlayControl(const std::string &evt) {
    wxCommandEvent e;
    if (evt == "Play") {
        xLightsApp::GetFrame()->OnAuiToolBarItemPlayButtonClick(e);
    } else if (evt == "Pause") {
        xLightsApp::GetFrame()->OnAuiToolBarItemPauseButtonClick(e);
    } else if (evt == "Stop") {
        xLightsApp::GetFrame()->OnAuiToolBarItemStopClick(e);
    } else if (evt == "Back") {
        xLightsApp::GetFrame()->OnAuiToolBarFirstFrameClick(e);
    } else if (evt == "Forward") {
        xLightsApp::GetFrame()->OnAuiToolBarLastFrameClick(e);
    }
}

void MainSequencer::TouchButtonEvent(wxCommandEvent &event) {
    if (mSequenceElements != nullptr) {
        wxString effect = ((wxWindow*)event.GetEventObject())->GetName();
        std::string panelPalette;
        xLightsApp::GetFrame()->GetEffectTextFromWindows(panelPalette);
        Effect* ef = PanelEffectGrid->PasteNewEffect(effect + "\t\t" + PaletteForNewEffect("", panelPalette) + "\n", xlights_version_string);
        SelectEffect(ef);
    }
}

#ifdef __XLIGHTS_HAS_TOUCHBARS__
void MainSequencer::SetupTouchBar(EffectManager &effectManager, ColorPanelTouchBar *colorBar) {
    if (effectGridTouchbar == nullptr && touchBarSupport.HasTouchBar()) {
        std::vector<TouchBarItem*> items;
        std::vector<ButtonTouchBarItem*> pvitems;
        
        pvitems.push_back(new ButtonTouchBarItem([this]() {
            ToggleHousePreview();
        },
                                                 "Toggle House Preview",
                                                 wxArtProvider::GetBitmapBundle("xlART_HOUSE_PREVIEW", wxART_TOOLBAR)));
        pvitems.push_back(new ButtonTouchBarItem([this]() {
            ToggleModelPreview();
        },
                                                 "Toggle Model Preview",
                                                 wxArtProvider::GetBitmapBundle("xlART_MODEL_PREVIEW", wxART_TOOLBAR)));
        items.push_back(new GroupTouchBarItem("Previews", pvitems));
        
        
        std::vector<ButtonTouchBarItem*> pbitems;
        
        pbitems.push_back(new ButtonTouchBarItem([this]() { TouchPlayControl("Play"); },
                                                 "Play",
                                                 wxArtProvider::GetBitmapBundle("xlART_PLAY", wxART_TOOLBAR)));
        pbitems.push_back(new ButtonTouchBarItem([this]() { TouchPlayControl("Pause"); },
                                                 "Pause",
                                                 wxArtProvider::GetBitmapBundle("xlART_PAUSE", wxART_TOOLBAR)));
        pbitems.push_back(new ButtonTouchBarItem([this]() { TouchPlayControl("Stop"); },
                                                 "Stop",
                                                 wxArtProvider::GetBitmapBundle("xlART_STOP", wxART_TOOLBAR)));
        pbitems.push_back(new ButtonTouchBarItem([this]() { TouchPlayControl("Back"); },
                                                 "Backward",
                                                 wxArtProvider::GetBitmapBundle("xlART_BACKWARD", wxART_TOOLBAR)));
        pbitems.push_back(new ButtonTouchBarItem([this]() { TouchPlayControl("Forward"); },
                                                 "Forward",
                                                 wxArtProvider::GetBitmapBundle("xlART_FORWARD", wxART_TOOLBAR)));
        
        items.push_back(new GroupTouchBarItem("Playback Controls", pbitems));
        
        std::vector<ButtonTouchBarItem*> zitems;
        
        zitems.push_back(new ButtonTouchBarItem([this]() {
            PanelTimeLine->ZoomIn();
        },
                                                 "Zoom In",
                                                 wxArtProvider::GetBitmapBundle("xlART_ZOOM_IN", wxART_TOOLBAR)));
        zitems.push_back(new ButtonTouchBarItem([this]() {
            PanelTimeLine->ZoomOut();
        },
                                                 "Zoom Out",
                                                 wxArtProvider::GetBitmapBundle("xlART_ZOOM_OUT", wxART_TOOLBAR)));
        items.push_back(new GroupTouchBarItem("Zoom", zitems));
        

        
        ButtonTouchBarItem *colorsButton = new ButtonTouchBarItem([colorBar]() {
            colorBar->SetActive();
        }, "NSTouchBarColorPickerFill", "Colors");
        items.push_back(colorsButton);
        
        for (auto it = effectManager.begin(); it != effectManager.end(); ++it) {
            wxButton *b = new wxButton(touchBarSupport.GetControlParent(), wxID_ANY,
                                       "",
                                       wxDefaultPosition,
                                       wxDefaultSize,
                                       0,
                                       wxDefaultValidator,
                                       (*it)->Name());
            b->SetBitmap(EffectIconCache::GetEffectIcon(*it));
            b->Connect(wxEVT_BUTTON, (wxObjectEventFunction)&MainSequencer::TouchButtonEvent, nullptr, this);
            
            items.push_back(new wxControlTouchBarItem(b));
        }
        
        
        effectGridTouchbar = std::unique_ptr<EffectGridTouchBar>(new EffectGridTouchBar(touchBarSupport, items));
        effectGridTouchbar->SetActive();
    }
}
#endif

void MainSequencer::DoCopy(wxCommandEvent& event) {
    if (mSequenceElements != nullptr) {
        Copy();
    }
}
void MainSequencer::DoCut(wxCommandEvent& event) {
    if (mSequenceElements != nullptr) {
        Cut();
    }
}
void MainSequencer::DoPaste(wxCommandEvent& event) {
    if (mSequenceElements != nullptr) {
        Paste();
    }
}

void MainSequencer::DoUndo(wxCommandEvent& event) {
    UndoOrRedo(false);
}

void MainSequencer::DoRedo(wxCommandEvent& event) {
    UndoOrRedo(true);
}

bool MainSequencer::UndoOrRedo(bool redo) {
    if (PanelEffectGrid == nullptr || mSequenceElements == nullptr) return false;
    UndoManager& undo = mSequenceElements->get_undo_mgr();
    // Re-entered from the event loop while the render stop below waits.
    static bool inUndoOrRedo = false;
    if (inUndoOrRedo || undo.IsReplaying() || !(redo ? undo.CanRedo() : undo.CanUndo())) return false;
    inUndoOrRedo = true;
    struct Reset {
        ~Reset() { inUndoOrRedo = false; }
    } reset;

    // Stop the render here, before the replay, where waiting may run the
    // event loop; inside the replay it can only block.
    if (undo.NextStepNeedsRenderStopped(redo) && !xLightsApp::GetFrame()->AbortRender()) return false;
    if (!(redo ? undo.CanRedo() : undo.CanUndo())) return false;

    // The step may delete rows or effects the frame, the effect panel or the
    // grid still point at.
    xLightsApp::GetFrame()->ClearEffectSelectionForDocumentChange();
    mSequenceElements->UnSelectAllEffects();
    PanelEffectGrid->ClearSelection();
    const bool replayed = redo ? undo.RedoLastStep() : undo.UndoLastStep();
    if (!replayed) return false;
    PanelEffectGrid->Draw();
    PanelEffectGrid->sendRenderDirtyEvent();
    // Undo can add, remove or reorder rows.
    wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
    wxPostEvent(GetParent(), eventRowHeaderChanged);
    return true;
}

void MainSequencer::SetLargeWaveform()
{
    PanelWaveForm->SetWaveFormSize(FromDIP(Waveform::GetLargeSize()));
    Layout();
    PanelWaveForm->Refresh();
    timeDisplay->Refresh();
}

void MainSequencer::SetSmallWaveform()
{
    PanelWaveForm->SetWaveFormSize(FromDIP(Waveform::GetSmallSize()));
    Layout();
    PanelWaveForm->Refresh();
    timeDisplay->Refresh();
}
 
void MainSequencer::GetPresetData(wxString& copy_data, bool relativeMode)
{
    if (PanelEffectGrid->IsACActive()) {
        GetACEffectsData(copy_data);
    } else {
        GetSelectedEffectsData(copy_data, false, true, relativeMode);
    }
}

bool MainSequencer::GetSelectedEffectsData(wxString& copy_data, bool includeElementInfo, bool forPreset, bool relativeMode) {
    

    bool effectsPresent = false;

    int start_column = PanelEffectGrid->GetStartColumn();
    int column_start_time = -1000;
    int number_of_timings = 0;
    int number_of_effects = 0;
    // The rows are numbered as if every timing row was shown, so that the data does not
    // depend on how the timing rows were scrolled or folded when it was copied.
    int number_of_timing_rows = mSequenceElements->GetTotalNumberOfTimingRows();
    const int timing_rows_not_shown = number_of_timing_rows - mSequenceElements->GetNumberOfTimingRows();
    int first_timing_row = -1;
    int last_timing_row = 0;
    wxString effect_data;
    EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
    if( tel != nullptr && start_column != -1) {
        Effect* eff = tel->GetEffect(start_column);
        if( eff != nullptr ) {
            column_start_time = eff->GetStartTimeMS();
        }
    }

    for(int i=0;i<mSequenceElements->GetAllRowInformationSize();i++)
    {
        int row_number;
        if( i < number_of_timing_rows )
        {
            row_number = i;
        }
        else
        {
            row_number = i-mSequenceElements->GetFirstVisibleModelRow();
        }
        EffectLayer* el = mSequenceElements->GetAllRowsEffectLayer(i);
        for (int x = 0; x < el->GetEffectCount(); x++) {
            Effect *ef = el->GetEffect(x);
            if( ef == nullptr ) break;
            if (ef->GetSelected() != EFFECT_NOT_SELECTED && !ef->GetTagged()) {
                ef->SetTagged(true);
                wxString start_time = wxString::Format("%d",ef->GetStartTimeMS());
                wxString end_time = wxString::Format("%d",ef->GetEndTimeMS());
                wxString row = wxString::Format("%d",row_number);
                wxString column_start = wxString::Format("%d",column_start_time);
                effect_data += ef->GetEffectName() + "\t" + ef->GetSettingsAsString() + "\t" + ef->GetPaletteAsString() +
                               "\t" + start_time + "\t" + end_time + "\t" + row + "\t" + column_start;
                if( i < number_of_timing_rows )
                {
                    ++number_of_timings;
                    last_timing_row = row_number;
                    if( first_timing_row < 0 )
                    {
                        first_timing_row = row_number;
                    }
                    effect_data += "\tTIMING_EFFECT\n";
                }
                else
                {
                    ++number_of_effects;
                    wxString element_suffix;
                    if (includeElementInfo) {
                        auto* ri = mSequenceElements->GetAllRowInformation(i);
                        auto* se = ri ? dynamic_cast<SubModelElement*>(ri->element) : nullptr;
                        if (se != nullptr) {
                            element_suffix = wxString("\tSUBMODEL:") + se->GetName();
                        }
                    }
                    if( column_start_time == -1000 && mSequenceElements->GetSelectedTimingRow() >= 0 )
                    {
                        if (tel == nullptr)
                        {
                            spdlog::critical("MainSequencer::GetSelectedEffectsData tel is nullptr ... this is going to crash.");
                        }

                        if( tel->HitTestEffectByTime(ef->GetStartTimeMS()+1,start_column) )
                        {
                            column_start_time = tel->GetEffect(start_column)->GetStartTimeMS();
                        }
                    }
                    Row_Information_Struct* ri = mSequenceElements->GetAllRowInformation(i);
                    int layerIndex = ri ? ri->layerIndex : 0;
                    wxString layer_suffix = wxString::Format("\tLAYER:%d", layerIndex);
                    if( column_start_time != -1000 )  // add paste by cell info
                    {
                        if( mSequenceElements->GetSelectedTimingRow() >= 0 )
                        {
                            Effect* te_start = tel->GetEffectByTime(ef->GetStartTimeMS() + 1); // if we don't add 1ms, it picks up the end of the previous timing instead of the start of this one
                            Effect* te_end = tel->GetEffectByTime(ef->GetEndTimeMS());
                            if( te_start != nullptr && te_end != nullptr )
                            {
                                if (tel == nullptr)
                                {
                                    spdlog::critical("MainSequencer::GetSelectedEffectsData tel is nullptr ... this is going to crash.");
                                }

                                if (te_start->GetEndTimeMS() == te_start->GetStartTimeMS()) {
                                    spdlog::critical("MainSequencer::GetSelectedEffectsData start effect start and end time is the same ... this is going to crash.");
                                }
                                int start_pct = ((ef->GetStartTimeMS() - te_start->GetStartTimeMS()) * 100) / (te_start->GetEndTimeMS() - te_start->GetStartTimeMS());

                                if (te_end->GetEndTimeMS() == te_end->GetStartTimeMS()) {
                                    spdlog::critical("MainSequencer::GetSelectedEffectsData end effect start and end time is the same ... this is going to crash.");
                                }
                                int end_pct = ((ef->GetEndTimeMS() - te_end->GetStartTimeMS()) * 100) / (te_end->GetEndTimeMS() - te_end->GetStartTimeMS());
                                int start_index;
                                int end_index;
                                tel->HitTestEffectByTime(te_start->GetStartTimeMS()+1,start_index);
                                tel->HitTestEffectByTime(te_end->GetStartTimeMS()+1,end_index);
                                wxString start_pct_str = wxString::Format("%d",start_pct);
                                wxString end_pct_str = wxString::Format("%d",end_pct);
                                wxString start_index_str = wxString::Format("%d",start_index);
                                wxString end_index_str = wxString::Format("%d",end_index);
                                effect_data += "\t" + start_index_str + "\t" + end_index_str + "\t" + start_pct_str + "\t" + end_pct_str + element_suffix + layer_suffix + "\n";
                            } else {effect_data += "\tNO_PASTE_BY_CELL" + element_suffix + layer_suffix + "\n";}
                        } else {effect_data += "\tNO_PASTE_BY_CELL" + element_suffix + layer_suffix + "\n";}
                    } else {effect_data += "\tNO_PASTE_BY_CELL" + element_suffix + layer_suffix + "\n";}
                }
            }
        }
    }
    if( first_timing_row >= 0 )
    {
        last_timing_row -= first_timing_row;  // calculate the total number of timing rows
    }

    effectsPresent = number_of_timings + number_of_effects > 0;

    wxString num_timings = wxString::Format("%d",number_of_timings);
    wxString num_effects = wxString::Format("%d",number_of_effects);
    wxString num_timing_rows = wxString::Format("%d",number_of_timing_rows);
    wxString last_row = wxString::Format("%d",last_timing_row);
    wxString starting_column = wxString::Format("%d",start_column);
    // Record the lasso selection's top row as the anchor so that empty rows above the first effect are preserved when pasting (ANCHOR_ROW: token).
    // Only meaningful (and only trustworthy) for preset save/update, where the selection is
    // deliberately drawn from a model's own row down through its submodel/layer rows. For an
    // ordinary interactive copy, a loosely-drawn lasso commonly overshoots the topmost effect's
    // row by a row or two, which turned this into an unwanted paste-position shift -- see
    // https://github.com/xLightsSequencer/xLights/issues/6944.
    wxString anchorToken;
    if (forPreset) {
        int selStart = PanelEffectGrid->GetStartRow();
        if (selStart >= 0 && selStart >= mSequenceElements->GetNumberOfTimingRows()) {
            int relAnchor = selStart + timing_rows_not_shown - mSequenceElements->GetFirstVisibleModelRow();
            if (relAnchor >= 0)
                anchorToken = wxString::Format("\tANCHOR_ROW:%d", relAnchor);
        }
        // Per-effect LAYER: tokens are always written (below) so older
        // presets/paste code keep working, but that means the mere presence
        // of LAYER: can't tell a "Relative" preset apart from a "Using
        // Layers" one. RELATIVE is the explicit marker for what the dialog's
        // radio was actually set to when the preset was captured -- see
        // EffectTreeDialog::OnTreeCtrl1SelectionChanged, which checks for it
        // before falling back to the legacy LAYER: heuristic.
        if (relativeMode)
            anchorToken += "\tRELATIVE";
    }

    copy_data = "CopyFormat1\t" + num_timings + "\t" + num_effects + "\t" + num_timing_rows + "\t" + last_row + "\t" + starting_column;
    if( column_start_time != -1000 ) {
        copy_data += "\tPASTE_BY_CELL" + anchorToken + "\n" + effect_data;
    }
    else {
        copy_data += "\tNO_PASTE_BY_CELL" + anchorToken + "\n" + effect_data;
    }
    UnTagAllEffects();

    return effectsPresent;
}

bool MainSequencer::GetACEffectsData(wxString& copy_data) {
    

    bool effectsPresent = false;

    int start_column = PanelEffectGrid->GetStartColumn();
    int end_column = PanelEffectGrid->GetEndColumn();
    int start_row = PanelEffectGrid->GetStartRow();
    int end_row = PanelEffectGrid->GetEndRow();
    int column_start_time = -1000;
    int column_end_time = -1000;
    int number_of_timings = 0;
    int number_of_effects = 0;
    int number_of_timing_rows = mSequenceElements->GetNumberOfTimingRows();
    int last_timing_row = 0;
    wxString effect_data;
    EffectLayer* tel = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetSelectedTimingRow());
    if (tel != nullptr && start_column != -1) {
        Effect* eff1 = tel->GetEffect(start_column);
        Effect* eff2 = tel->GetEffect(end_column);
        if (eff1 != nullptr && eff2 != nullptr) {
            column_start_time = eff1->GetStartTimeMS();
            column_end_time = eff2->GetEndTimeMS();
        }
        else {
            return false;
        }
    }
    else {
        return false;  // there should always be a range selection in AC copy mode
    }

    for (int i = 0; i < mSequenceElements->GetRowInformationSize(); i++)
    {
        int row_number;
        if (i < number_of_timing_rows)
        {
            row_number = mSequenceElements->GetRowInformation(i)->Index;
        }
        else
        {
            row_number = mSequenceElements->GetRowInformation(i)->Index;// -mSequenceElements->GetFirstVisibleModelRow();
        }
        if (row_number >= start_row && row_number <= end_row)
        {
            EffectLayer* el = mSequenceElements->GetEffectLayer(i);
            for (int x = 0; x < el->GetEffectCount(); x++) {
                Effect *ef = el->GetEffect(x);
                if (ef == nullptr) break;
                if (!ef->GetTagged()) {
                    ef->SetTagged(true);
                    if (ef->GetStartTimeMS() < column_end_time && ef->GetEndTimeMS() > column_start_time) {
                        int start_offset = 0;
                        int end_offset = 0;
                        if (ef->GetStartTimeMS() < column_start_time) {
                            start_offset = column_start_time - ef->GetStartTimeMS();
                        }
                        if (ef->GetEndTimeMS() > column_end_time) {
                            end_offset = ef->GetEndTimeMS() - column_end_time;
                        }
                        int adj_start_time = ef->GetStartTimeMS() + start_offset;
                        int adj_end_time = ef->GetEndTimeMS() - end_offset;
                        wxString start_time = wxString::Format("%d", adj_start_time);
                        wxString end_time = wxString::Format("%d", adj_end_time);
                        wxString row = wxString::Format("%d", row_number);
                        wxString column_start = wxString::Format("%d", column_start_time);
                        std::string settings = PanelEffectGrid->TruncateEffectSettings(ef->GetSettings(), ef->GetEffectName(), ef->GetStartTimeMS(), ef->GetEndTimeMS(), adj_start_time, adj_end_time);

                        effect_data += ef->GetEffectName() + "\t" + settings + "\t" + ef->GetPaletteAsString() +
                            "\t" + start_time + "\t" + end_time + "\t" + row + "\t" + column_start;
                        ++number_of_effects;
                        Effect* te_start = tel->GetEffectByTime(adj_start_time + 1); // if we don't add 1ms, it picks up the end of the previous timing instead of the start of this one
                        Effect* te_end = tel->GetEffectByTime(adj_end_time);
                        if (te_start != nullptr && te_end != nullptr)
                        {
                            if (tel == nullptr)
                            {
                                spdlog::critical("MainSequencer::GetSelectedEffectsData tel is nullptr ... this is going to crash.");
                            }

                            int start_pct = ((adj_start_time - te_start->GetStartTimeMS()) * 100) / (te_start->GetEndTimeMS() - te_start->GetStartTimeMS());
                            int end_pct = ((adj_end_time - te_end->GetStartTimeMS()) * 100) / (te_end->GetEndTimeMS() - te_end->GetStartTimeMS());
                            int start_index;
                            int end_index;
                            tel->HitTestEffectByTime(te_start->GetStartTimeMS() + 1, start_index);
                            tel->HitTestEffectByTime(te_end->GetStartTimeMS() + 1, end_index);
                            wxString start_pct_str = wxString::Format("%d", start_pct);
                            wxString end_pct_str = wxString::Format("%d", end_pct);
                            wxString start_index_str = wxString::Format("%d", start_index);
                            wxString end_index_str = wxString::Format("%d", end_index);
                            effect_data += "\t" + start_index_str + "\t" + end_index_str + "\t" + start_pct_str + "\t" + end_pct_str + "\n";
                        }
                    }
                }
            }
        }
    }

    effectsPresent = number_of_effects + number_of_timings > 0;

    wxString num_timings = wxString::Format("%d", number_of_timings);
    wxString num_effects = wxString::Format("%d", number_of_effects);
    wxString num_timing_rows = wxString::Format("%d", number_of_timing_rows);
    wxString last_row = wxString::Format("%d", last_timing_row);
    wxString starting_column = wxString::Format("%d", start_column);
    wxString ending_column = wxString::Format("%d", end_column);
    wxString starting_row = wxString::Format("%d", start_row);
    wxString ending_row = wxString::Format("%d", end_row);
    wxString starting_time = wxString::Format("%d", column_start_time);
    wxString ending_time = wxString::Format("%d", column_end_time);
    copy_data = "CopyFormatAC\t" + num_timings + "\t" + num_effects + "\t" + num_timing_rows + "\t" + last_row + "\t" + starting_column + "\t" + ending_column + "\t" + starting_row + "\t" + ending_row + "\t" + starting_time + "\t" + ending_time;
    copy_data += "\tPASTE_BY_CELL\n" + effect_data;
    UnTagAllEffects();

    return effectsPresent;
}

bool MainSequencer::CopySelectedEffects() {
    wxString copy_data;
    bool dataPresent = false;
    if (PanelEffectGrid->IsACActive()) {
        dataPresent = GetACEffectsData(copy_data);
    }
    else {
        dataPresent = GetSelectedEffectsData(copy_data);
    }
    if (dataPresent && !copy_data.IsEmpty() && wxTheClipboard != nullptr && wxTheClipboard->Open()) {
        bool ok = wxTheClipboard->SetData(new wxTextDataObject(copy_data));
        wxTheClipboard->Close();
        if (!ok) {
            DisplayError("Unable to copy data to clipboard.", this);
            return false;
        }
        PanelRowHeadings->SetCanPaste(true);
        return true;
    }
    return false;
}

bool MainSequencer::CopySelectedEffectsWithElementInfo() {
    wxString copy_data;
    bool dataPresent = GetSelectedEffectsData(copy_data, true);
    if (dataPresent && !copy_data.IsEmpty() && wxTheClipboard != nullptr && wxTheClipboard->Open()) {
        if (!wxTheClipboard->SetData(new wxTextDataObject(copy_data))) {
            DisplayError("Unable to copy data to clipboard.", this);
        }
        wxTheClipboard->Close();
        return true;
    }
    return false;
}

void MainSequencer::Copy() {
    CopySelectedEffects();
}

void MainSequencer::Cut() {
    if (CopySelectedEffects()) {
        if (PanelEffectGrid->IsACActive())
        {
            PanelEffectGrid->DoACDraw(false, ACTYPE::OFF, ACSTYLE::INTENSITY, ACTOOL::TOOLNIL, ACMODE::MODENIL);
        }
        else
        {
            PanelEffectGrid->DeleteSelectedEffects();
        }
    }
}

Effect* MainSequencer::GetSelectedEffect()
{
    return PanelEffectGrid->GetSelectedEffect();
}

int MainSequencer::GetSelectedEffectCount(const std::string effectName) const
{
    return PanelEffectGrid->GetSelectedEffectCount(effectName);
}

bool MainSequencer::AreAllSelectedEffectsOnTheSameElement() const
{
    return PanelEffectGrid->AreAllSelectedEffectsOnTheSameElement();
}

void MainSequencer::ApplyEffectSettingToSelected(const std::string& effectName, const std::string id, const std::string value, ValueCurve* vc, const std::string& vcid)
{
    return PanelEffectGrid->ApplyEffectSettingToSelected(effectName, id, value, vc, vcid);
}

void MainSequencer::ApplyCallbackToSelected(const std::string& effectName, const std::function<bool(Effect*)>& mutator)
{
    return PanelEffectGrid->ApplyCallbackToSelected(effectName, mutator);
}

void MainSequencer::ApplyButtonPressToSelected(const std::string& effectName, const std::string id)
{
    return PanelEffectGrid->ApplyButtonPressToSelected(effectName, id);
}

void MainSequencer::RemapSelectedDMXEffectValues(const std::vector<std::tuple<int, int, float, int, std::string>>& dmxmappings) {
    return PanelEffectGrid->RemapSelectedDMXEffectValues(dmxmappings);
}

void MainSequencer::ConvertSelectedEffectsTo(const std::string& effectName)
{
    return PanelEffectGrid->ConvertSelectedEffectsTo(effectName);
}

void MainSequencer::UnselectAllEffects()
{
    mSequenceElements->UnSelectAllEffects();
}

void MainSequencer::SelectEffect(Effect* ef)
{
    if (!xLightsApp::GetFrame()->IsACActive())
    {
        PanelEffectGrid->SelectEffect(ef);
    }
}

Effect* MainSequencer::SelectEffectUsingDescription(std::string description)
{
    mSequenceElements->UnSelectAllEffects();
    return mSequenceElements->SelectEffectUsingDescription(description);
}

Effect* MainSequencer::SelectEffectUsingElementLayerTime(std::string element, int layer, int time)
{
    mSequenceElements->UnSelectAllEffects();
    return mSequenceElements->SelectEffectUsingElementLayerTime(element, layer, time);
}

void MainSequencer::SetChanged()
{
    mSequenceElements->IncrementChangeCount(nullptr);
}

std::list<std::string> MainSequencer::GetAllElementNamesWithEffects()
{
    return mSequenceElements->GetAllElementNamesWithEffects();
}

int MainSequencer::GetElementLayerCount(std::string elementName, std::list<int>* layers)
{
    return mSequenceElements->GetElementLayerCount(elementName, layers);
}

std::list<Effect*> MainSequencer::GetElementLayerEffects(std::string elementName, int layer)
{
    return mSequenceElements->GetElementLayerEffects(elementName, layer);
}

std::list<std::string> MainSequencer::GetUniqueEffectPropertyValues(const std::string& id)
{
    return mSequenceElements->GetUniqueEffectPropertyValues(id);
}

std::list<std::string> MainSequencer::GetAllEffectDescriptions()
{
    return mSequenceElements->GetAllEffectDescriptions();
}

void MainSequencer::Paste(bool row_paste, bool invertPasteAsLayers) {
    wxTextDataObject data;
    wxClipboard *cbd = wxClipboard::Get();
    if (cbd && cbd->Open()) {
        if ((cbd->IsSupported(wxDF_TEXT) || cbd->IsSupported(wxDF_UNICODETEXT))
            && cbd->GetData(data)) {
            //assume clipboard always has data from same version of xLights
            wxString text = data.GetText();
            bool pasteAsLayers = xLightsApp::GetFrame()->IsPasteAsLayers();
            if (invertPasteAsLayers)
                pasteAsLayers = !pasteAsLayers;
            bool layerMode = pasteAsLayers && text.Contains("\tLAYER:");
            Effect* ef = PanelEffectGrid->Paste(text, xlights_version_string, row_paste, layerMode);
            SelectEffect(ef);
        }
        cbd->Close();
    }
}

void MainSequencer::InsertTimingMarkFromRange()
{
    bool is_range = true;
    int x1;
    int x2;
    if (xLightsApp::GetFrame()->GetPlayStatus() == PLAY_TYPE_MODEL) {
        x1 = PanelTimeLine->GetPlayMarker();
        x2 = x1;
    }
    else {
        x1 = PanelTimeLine->GetSelectedPositionStart();
        x2 = PanelTimeLine->GetSelectedPositionEnd();

        int pm = PanelTimeLine->GetPlayMarker();
        if ((x1 == -1 || x2 == -1 || x1 == x2) && pm != -1) {
            x1 = pm;
            x2 = x1;
        }
    }
    if (x2 == -1) x2 = x1;
    if (x1 == x2) is_range = false;

    int selectedTiming = mSequenceElements->GetSelectedTimingRow();
    if (selectedTiming >= 0) {
        int t1 = PanelTimeLine->GetAbsoluteTimeMSfromPosition(x1);
        int t2 = PanelTimeLine->GetAbsoluteTimeMSfromPosition(x2);
        if (t2 > PanelTimeLine->GetTimeLength()) {
            t2 = PanelTimeLine->GetTimeLength();
        }
        if (is_range) {
            Element* e = mSequenceElements->GetVisibleRowInformation(selectedTiming)->element;
            if (e != nullptr) {
                EffectLayer* el = e->GetEffectLayer(mSequenceElements->GetVisibleRowInformation(selectedTiming)->layerIndex);
                if (el != nullptr) {
                    int i1 = -1;
                    int i2 = -1;
                    el->HitTestEffectByTime(t1, i1);
                    el->HitTestEffectByTime(t2, i2);

                    if ((!el->HitTestEffectByTime(t1, i1) && !el->HitTestEffectByTime(t2, i2) && !el->HitTestEffectBetweenTime(t1, t2)) ||
                        (!el->HitTestEffectBetweenTime(t1, t2) && i1 != i2)) {
                        std::string name, settings;
                        mSequenceElements->GetCommandExecutor().AddEffect(el, name, settings, "", t1, t2, false, false, false);
                        PanelEffectGrid->ForceRefresh();
                    }
                    else
                    {
                        DisplayError("Timing placement error: Timing exists already in the selected region", this);
                    }
                }
            }
        }
        else
        {
            // x1 and x2 are the same. Insert from end time of timing to the left to x2
            Element* e = mSequenceElements->GetVisibleRowInformation(selectedTiming)->element;
            if (e != nullptr) {
                EffectLayer* el = e->GetEffectLayer(mSequenceElements->GetVisibleRowInformation(selectedTiming)->layerIndex);
                if (el != nullptr) {
                    int index = 0;
                    if (!el->HitTestEffectByTime(t2, index)) {
                        // get effect to left and right
                        Effect* lefteffect = nullptr;
                        Effect* righteffect = nullptr;
                        for (int x = 0; x < el->GetEffectCount(); x++) {
                            Effect* eff = el->GetEffect(x);
                            if (eff->GetEndTimeMS() < t2 && (lefteffect == nullptr || lefteffect->GetEndTimeMS() < eff->GetEndTimeMS())) {
                                lefteffect = eff;
                            }
                            if (righteffect == nullptr && eff->GetStartTimeMS() > t2) {
                                righteffect = eff;
                                break;
                            }
                        }

                        std::string name;
                        std::string settings;
                        CommandExecutor& exec = mSequenceElements->GetCommandExecutor();
                        if (lefteffect != nullptr && righteffect != nullptr) {
                            // fill to left and right
                            exec.AddEffect(el, name, settings, "", lefteffect->GetEndTimeMS(), t2, false, false, false);
                            exec.AddEffect(el, name, settings, "", t2, righteffect->GetStartTimeMS(), false, false, false);
                        }
                        else if (lefteffect != nullptr) {
                            exec.AddEffect(el, name, settings, "", lefteffect->GetEndTimeMS(), t2, false, false, false);
                        }
                        else if (righteffect != nullptr) {
                            exec.AddEffect(el, name, settings, "", t2, righteffect->GetStartTimeMS(), false, false, false);
                        }
                        else {
                            exec.AddEffect(el, name, settings, "", 0, t2, false, false, false);
                        }

                        PanelEffectGrid->ForceRefresh();
                    }
                    else {
                        SplitTimingMark();  // inserting a timing mark inside a timing mark same as a split
                    }
                }
            }
        }
    }
}

void MainSequencer::SplitTimingMark()
{
    

    int x1;
    int x2;
    if (xLightsApp::GetFrame()->GetPlayStatus() == PLAY_TYPE_MODEL)
    {
        x1 = PanelTimeLine->GetPlayMarker();
        x2 = x1;
    }
    else
    {
        x1 = PanelTimeLine->GetSelectedPositionStart();
        x2 = PanelTimeLine->GetSelectedPositionEnd();

        int pm = PanelTimeLine->GetPlayMarker();
        if ((x1 == -1 || x2 == -1 || x1 == x2) && pm != -1)
        {
            x1 = pm;
            x2 = x1;
        }
    }
    if (x2 == -1) x2 = x1;
    int selectedTiming = mSequenceElements->GetSelectedTimingRow();
    if (selectedTiming >= 0)
    {
        Element* e = mSequenceElements->GetVisibleRowInformation(selectedTiming)->element;
        EffectLayer* el = e->GetEffectLayer(mSequenceElements->GetVisibleRowInformation(selectedTiming)->layerIndex);

        if (el == nullptr)
        {
            spdlog::critical("MainSequencer::SplitTimingMark el is nullptr ... this is going to crash.");
        }

        int index1, index2;
        int t1 = PanelTimeLine->GetAbsoluteTimeMSfromPosition(x1);
        int t2 = PanelTimeLine->GetAbsoluteTimeMSfromPosition(x2);
        if (el->HitTestEffectByTime(t1, index1) && el->HitTestEffectByTime(t2, index2))
        {
            if (index1 == index2)
            {
                Effect* eff1 = el->GetEffect(index1);
                int old_end_time = eff1->GetEndTimeMS();
                if (t1 != t2 || ((t1 == t2) && t1 != eff1->GetStartTimeMS() && t1 != eff1->GetEndTimeMS()))
                {
                    CommandExecutor& exec = mSequenceElements->GetCommandExecutor();
                    exec.MoveEffect(eff1, eff1->GetStartTimeMS(), t1, false);
                    std::string name, settings;
                    exec.AddEffect(el, name, settings, "", t2, old_end_time, false, false, false);
                    PanelEffectGrid->ForceRefresh();
                }
            }
            else
            {
                DisplayError("Timing placement error: Timing cannot be split across timing marks.");
            }
        }
    }
}

void MainSequencer::DivideTimingTrack(int divisor)
{
    

    int selectedTiming = mSequenceElements->GetSelectedTimingRow();
    if (selectedTiming >= 0)
    {
        Element* e = mSequenceElements->GetVisibleRowInformation(selectedTiming)->element;
        EffectLayer* el = e->GetEffectLayer(mSequenceElements->GetVisibleRowInformation(selectedTiming)->layerIndex);

        if (el == nullptr)
        {
            spdlog::critical("MainSequencer::DivideTimingTrack el is nullptr ... this is going to crash.");
            return;
        }

        if (el->IsFixedTimingLayer())
        {
            spdlog::warn("MainSequencer::DivideTimingTrack Cannot divide fixed timing layer.");
            return;
        }

        mSequenceElements->get_undo_mgr().CreateUndoStep();
        CommandExecutor& exec = mSequenceElements->GetCommandExecutor();
        auto frequency = PanelTimeLine->GetTimeFrequency();
        int base_timing = 1000.0 / frequency;

        for (int i = 0; i < el->GetEffectCount(); i++) {
            auto ef = el->GetEffect(i);
            if (ef->GetSelected()) {
                long s = ef->GetStartTimeMS();
                long e_time = ef->GetEndTimeMS();
                if (e_time - s > base_timing) {
                    float splitf = (float)(e_time - s) / (float)divisor;
                    long newend = TimeLine::RoundToMultipleOfPeriod((float)s + splitf, frequency);
                    exec.MoveEffect(ef, ef->GetStartTimeMS(), newend);

                    for (int j = 1; j < divisor; j++) {
                        long newstart = newend;
                        if (j == divisor - 1) {
                            newend = e_time;
                        } else {
                            newend = TimeLine::RoundToMultipleOfPeriod((long)((float)s + splitf * (float)(j + 1)), frequency);
                        }

                        if (newstart != newend) {
                            if (exec.AddEffect(el, "", "", "", newstart, newend, EFFECT_SELECTED, false) != nullptr) {
                                ++i; // jump over the one we just inserted
                            }
                        }
                    }
                    ef->SetSelected(EFFECT_SELECTED);
                }
            }
        }
        PanelEffectGrid->ForceRefresh();
    }
}

void MainSequencer::OnScrollBarEffectsHorizontalScrollLineUp(wxScrollEvent& event)
{
    int position = ScrollBarEffectsHorizontal->GetThumbPosition();
    if( position > 0 )
    {
        int ts = ScrollBarEffectsHorizontal->GetThumbSize() / 10;
        if (ts == 0) {
            ts = 1;
        }
        position -= ts;
        if (position < 0) {
            position = 0;
        }
        ScrollBarEffectsHorizontal->SetThumbPosition(position);
    }
}

void MainSequencer::OnScrollBarEffectsHorizontalScrollLineDown(wxScrollEvent& event)
{
    int position = ScrollBarEffectsHorizontal->GetThumbPosition();
    int limit = ScrollBarEffectsHorizontal->GetRange();
    if( position < limit-1 )
    {
        int ts = ScrollBarEffectsHorizontal->GetThumbSize() / 10;
        if (ts == 0) {
            ts = 1;
        }
        position += ts;
        if (position >= limit) {
            position = limit - 1;
        }
        ScrollBarEffectsHorizontal->SetThumbPosition(position);
    }
}


void MainSequencer::HorizontalScrollChanged( wxCommandEvent& event)
{
    int position = ScrollBarEffectsHorizontal->IsEnabled() ? ScrollBarEffectsHorizontal->GetThumbPosition() : 0;
    int timeLength = PanelTimeLine->GetTimeLength();
    int startTime = (int)(((double)position/(double)timeLength) * (double)timeLength);
    PanelTimeLine->SetStartTimeMS(startTime);
    UpdateEffectGridHorizontalScrollBar();
}

void MainSequencer::ScrollRight(wxCommandEvent& event)
{
    int position = ScrollBarEffectsHorizontal->GetThumbPosition();
    int limit = ScrollBarEffectsHorizontal->GetRange();
    if( position < limit-1 )
    {
        int ts = ScrollBarEffectsHorizontal->GetThumbSize();
        if (ts == 0) {
            ts = 1;
        }
        position += ts;
        if (position >= limit) {
            position = limit - 1;
        }
        ScrollBarEffectsHorizontal->SetThumbPosition(position);
        wxCommandEvent eventScroll(EVT_HORIZ_SCROLL);
        HorizontalScrollChanged(eventScroll);
    }
}

void MainSequencer::TimeLineSelectionChanged(wxCommandEvent& event)
{
    UpdateSelectedDisplay(event.GetInt());
}

void MainSequencer::SequenceChanged(wxCommandEvent& event)
{
    mSequenceElements->IncrementChangeCount(nullptr);
}

void MainSequencer::TimelineChanged( wxCommandEvent& event)
{
    UpdateEffectGridHorizontalScrollBar();
}

void MainSequencer::UpdateEffectGridHorizontalScrollBar()
{
    PanelWaveForm->SetZoomLevel(PanelTimeLine->GetZoomLevel());
    PanelWaveForm->SetStartPixelOffset(PanelTimeLine->GetStartPixelOffset());
    UpdateTimeDisplay(PanelTimeLine->GetCurrentPlayMarkerMS(), {});

    //printf("%d\n", PanelTimeLine->GetStartPixelOffset());
    PanelTimeLine->Refresh();
    PanelTimeLine->Update();
    PanelWaveForm->render();
    PanelEffectGrid->SetStartPixelOffset(PanelTimeLine->GetStartPixelOffset());
    PanelEffectGrid->Draw();

    int visibleStart = 0;
    int visibleEnd = 0;
    PanelTimeLine->GetViewableTimeRange(visibleStart, visibleEnd);
    xLightsApp::GetFrame()->SetVisibleTimeRange(visibleStart, visibleEnd);

    int zoomLevel = PanelTimeLine->GetZoomLevel();
    int maxZoomLevel = PanelTimeLine->GetMaxZoomLevel(); 
    if (zoomLevel >= maxZoomLevel) {
        // Max Zoom so scrollbar is same size as window.
        int range = PanelTimeLine->GetSize().x;
        int pageSize =range;
        int thumbSize = range;
        ScrollBarEffectsHorizontal->SetScrollbar(0,thumbSize,range,pageSize);
        ScrollBarEffectsHorizontal->Disable();
    } else {
        int startTime;
        int endTime;
        int range = PanelTimeLine->GetTimeLength();
        PanelTimeLine->GetViewableTimeRange(startTime,endTime);

        int diff = endTime - startTime;
        int thumbSize = diff;
        int pageSize = thumbSize;
        int position = startTime;
        ScrollBarEffectsHorizontal->SetScrollbar(position,thumbSize,range,pageSize);
        ScrollBarEffectsHorizontal->Enable();
    }
    ScrollBarEffectsHorizontal->Refresh();
}

void MainSequencer::SetEffectDuration(const std::string& effectType, const uint32_t durationMS)
{
    // find the selected effect
    auto eff = GetSelectedEffect();
    if (eff != nullptr) {
        // check it matches the effect type
        if (eff->GetEffectName() == effectType) {
            auto start = eff->GetStartTimeMS();
            if (start < PanelTimeLine->GetSequenceEnd()) {
                // get the end of the sequence
                uint32_t seqLeft = PanelTimeLine->GetSequenceEnd() - start;
                // get its start time
                // get the next effect after that effect
                uint32_t nextEffectTime = 0xFFFFFFFF;
                auto nextEff = eff->GetParentEffectLayer()->GetEffectAfterTime(eff->GetEndTimeMS());
                if (nextEff != nullptr) {
                    nextEffectTime = nextEff->GetStartTimeMS() - start;
                }
                // set the effect duration to the minimum of (video length, space up until next effect, space up until sequence end)
                uint32_t duration = TimeLine::RoundToMultipleOfPeriod(std::min(durationMS, std::min(nextEffectTime, seqLeft)), PanelTimeLine->GetFrameMS());
                mSequenceElements->GetCommandExecutor().MoveEffect(eff, start, start + duration, false);
                PanelEffectGrid->ForceRefresh(); // update the display of effects
            }
        }
    }
}

void MainSequencer::TagAllSelectedEffects()
{
    for (int row = 0; row < mSequenceElements->GetAllRowInformationSize(); row++) {
        EffectLayer* el = mSequenceElements->GetAllRowsEffectLayer(row);
        el->TagAllSelectedEffects();
    }
}

void MainSequencer::UnTagAllEffects()
{
    for (int i = 0; i < mSequenceElements->GetAllRowInformationSize(); i++) {
        EffectLayer* el = mSequenceElements->GetAllRowsEffectLayer(i);
        if (el != nullptr) {
            el->UnTagAllEffects();
        }
    }
}

void MainSequencer::RestorePosition()
{
    if (mSequenceElements == nullptr) return;

    if (_savedTopModel != "") {
        PanelTimeLine->RestorePosition();
        Element* elem = mSequenceElements->GetElement(_savedTopModel);
        if (elem != nullptr) {
            for (int row = 0; row < mSequenceElements->GetRowInformationSize(); row++) {
                EffectLayer* el = mSequenceElements->GetEffectLayer(row);
                if (el->GetParentElement()->GetModelName() == elem->GetName()) {
                    ScrollToRow(row - mSequenceElements->GetNumberOfTimingRows());
                }
            }
        }
    }
}

void MainSequencer::SavePosition()
{
    if (mSequenceElements == nullptr || mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetNumberOfTimingRows()) == nullptr)
    {
        _savedTopModel = "";
    }
    else
    {
        PanelTimeLine->SavePosition();
        Element* elem = mSequenceElements->GetVisibleEffectLayer(mSequenceElements->GetNumberOfTimingRows())->GetParentElement();
        _savedTopModel = elem->GetName();
    }
}

void MainSequencer::ScrollToRow(int row)
{
    if (mSequenceElements == nullptr) return;

    int scroll = mSequenceElements->SetFirstVisibleModelRow(row);
    PanelEffectGrid->ScrollBy(scroll);
    UpdateEffectGridVerticalScrollBar();
}

namespace
{
    // A hidden effect layer can be hidden for two independent reasons: the owning
    // element's own layers are collapsed into one summary row (GetCollapsed), or an
    // ancestor submodel/strand/node level is collapsed (ShowSubModels/ShowStrands/ShowNodes).
    // Expand whichever of those actually apply so the layer's row exists in mRowInformation.
    bool ExpandElementToRevealEffectLayer(Element* owner, EffectLayer* effectLayer)
    {
        if (owner == nullptr) return false;

        bool changed = false;

        if (owner->GetType() == ElementType::ELEMENT_TYPE_STRAND) {
            StrandElement* strand = dynamic_cast<StrandElement*>(owner);
            if (strand != nullptr && dynamic_cast<NodeLayer*>(effectLayer) != nullptr && !strand->ShowNodes()) {
                strand->ShowNodes(true);
                changed = true;
            }
        }

        if (owner->GetCollapsed()) {
            owner->SetCollapsed(false);
            changed = true;
        }

        if (owner->GetType() == ElementType::ELEMENT_TYPE_SUBMODEL || owner->GetType() == ElementType::ELEMENT_TYPE_STRAND) {
            SubModelElement* subModel = dynamic_cast<SubModelElement*>(owner);
            ModelElement* parentModel = subModel != nullptr ? subModel->GetModelElement() : nullptr;
            if (parentModel != nullptr) {
                if (owner->GetType() == ElementType::ELEMENT_TYPE_STRAND && !parentModel->ShowStrands()) {
                    parentModel->ShowStrands(true);
                    changed = true;
                } else if (owner->GetType() == ElementType::ELEMENT_TYPE_SUBMODEL && !parentModel->ShowSubModels()) {
                    parentModel->ShowSubModels(true);
                    changed = true;
                }
            }
        }

        return changed;
    }
}

void MainSequencer::EnsureEffectsVisible(const std::vector<Effect*>& effects)
{
    if (effects.empty() || mSequenceElements == nullptr) return;

    std::set<std::string> expandedModels;
    for (Effect* e : effects) {
        EffectLayer* layer = e->GetParentEffectLayer();
        if (layer == nullptr) continue;
        Element* owner = layer->GetParentElement();
        if (ExpandElementToRevealEffectLayer(owner, layer)) {
            expandedModels.insert(owner->GetModelName());
        }
    }
    if (!expandedModels.empty()) {
        mSequenceElements->PopulateRowInformation();

        // Also notify via the normal row-heading-changed path so model-group member
        // insertion / display-elements-panel refresh / grid resize stay consistent
        // with every other place that toggles Show*/Collapsed state. The name only
        // matters for a group whose members get shown, which nothing here does, so
        // one event is enough for any number of models.
        wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
        if (expandedModels.size() == 1) {
            eventRowHeaderChanged.SetString(*expandedModels.begin());
        }
        wxPostEvent(GetParent(), eventRowHeaderChanged);
    }

    Effect* eff = effects.front();
    EffectLayer* effectLayer = eff->GetParentEffectLayer();
    if (effectLayer == nullptr) return;

    for (int i = 0; i < mSequenceElements->GetRowInformationSize(); ++i) {
        if (mSequenceElements->GetEffectLayer(i) == effectLayer) {
            int modelRow = i - mSequenceElements->GetNumberOfTimingRows();
            if (modelRow >= 0) {
                int firstVisible = mSequenceElements->GetFirstVisibleModelRow();
                int maxDisplayed = mSequenceElements->GetMaxModelsDisplayed();
                if (modelRow < firstVisible || modelRow >= firstVisible + maxDisplayed) {
                    ScrollToRow(modelRow);
                }
            }
            break;
        }
    }

    PanelTimeLine->EnsureTimeVisible(eff->GetStartTimeMS(), eff->GetEndTimeMS());
}

void MainSequencer::OnCheckBox_SuspendRenderClick(wxCommandEvent& event)
{
    ToggleRender(CheckBox_SuspendRender->IsChecked());
}

void MainSequencer::OnBitmapButton_ViewSearchClick(wxCommandEvent& event)
{
    ShowSeqFilterPanel(_seqFilterCtrl == nullptr || !_seqFilterCtrl->IsShown());
}

void MainSequencer::ShowSeqFilterPanel(bool show)
{
    if (_seqFilterCtrl == nullptr) return;
    if (show) {
        _seqFilterCtrl->Show();
        GetSizer()->Layout();
        _seqFilterCtrl->SetFocus();
        _seqFilterCtrl->SelectAll();
    } else {
        CloseSeqFilterPanel("");
    }
}

// Shows all rows again, with this model at the top; without one, scrolled back
// to where the list was before filtering.
void MainSequencer::CloseSeqFilterPanel(const std::string& scrollToModel)
{
    _seqFilterCtrl->Hide();
    _seqFilterCtrl->ChangeValue("");
    GetSizer()->Layout();
    ApplySeqFilter("");
    if (!scrollToModel.empty()) {
        const int row = FindFirstModelRow(scrollToModel);
        if (row >= 0) ScrollToRow(row);
    }
    PanelEffectGrid->SetFocus();
}

int MainSequencer::FindFirstModelRow(const std::string& model) const
{
    const int timingRows = mSequenceElements->GetNumberOfTimingRows();
    int nested = -1; // inside an expanded group, used only if the model has no row of its own
    for (int i = timingRows; i < mSequenceElements->GetRowInformationSize(); ++i) {
        const Row_Information_Struct* ri = mSequenceElements->GetRowInformation(i);
        if (ri->element->GetModelName() != model) continue;
        if (ri->nestDepth == 0) return i - timingRows;
        if (nested < 0) nested = i - timingRows;
    }
    return nested;
}

void MainSequencer::ResetSeqFilter()
{
    if (_seqFilterCtrl == nullptr) return;
    _seqFilterCtrl->ChangeValue("");
    if (_seqFilterCtrl->IsShown()) {
        _seqFilterCtrl->Hide();
        GetSizer()->Layout();
    }
    PanelEffectGrid->ForgetFilteredSelection();
    if (mSequenceElements != nullptr) {
        mSequenceElements->SetModelRowFilter(nullptr);
    }
}

void MainSequencer::ApplySeqFilter(const wxString& filter)
{
    if (mSequenceElements == nullptr) return;

    const bool wasFiltered = mSequenceElements->HasModelRowFilter();
    if (filter.IsEmpty()) {
        if (!wasFiltered) return;
        mSequenceElements->SetModelRowFilter(nullptr);
        spdlog::debug("SeqFilter: cleared");
    } else {
        if (!wasFiltered) {
            const int top = mSequenceElements->GetFirstVisibleModelRow();
            const int topIndex = top + mSequenceElements->GetNumberOfTimingRows();
            _seqFilterReturnModel.clear();
            if (topIndex < mSequenceElements->GetRowInformationSize()) {
                _seqFilterReturnModel = mSequenceElements->GetRowInformation(topIndex)->element->GetModelName();
                _seqFilterReturnOffset = top - FindFirstModelRow(_seqFilterReturnModel);
            }
        }
        wxFilterQuery const query(filter);
        mSequenceElements->SetModelRowFilter([query](const std::string& name) { return query.Matches(name); });
        spdlog::debug("SeqFilter: filter='{}'", filter.ToStdString());
    }

    PanelEffectGrid->RebuildRows([&] {
        mSequenceElements->PopulateRowInformation();
        int top = 0;
        if (filter.IsEmpty() && !_seqFilterReturnModel.empty()) {
            const int row = FindFirstModelRow(_seqFilterReturnModel);
            if (row >= 0) top = row + _seqFilterReturnOffset;
        }
        mSequenceElements->SetFirstVisibleModelRow(top);
        mSequenceElements->PopulateVisibleRowInformation();
    });
    UpdateEffectGridVerticalScrollBar();
    PanelEffectGrid->ForceRefresh();
    PanelRowHeadings->Refresh();
}

void MainSequencer::OnSeqFilterText(wxCommandEvent& event)
{
    wxString filter = _seqFilterCtrl->GetValue();
    filter.Trim();
    filter.Trim(false);
    ApplySeqFilter(filter);
}

void MainSequencer::OnSeqFilterEnter(wxCommandEvent& event)
{
    std::string firstMatch;
    if (mSequenceElements != nullptr && mSequenceElements->HasModelRowFilter() && mSequenceElements->GetTotalNumberOfModelRows() > 0) {
        firstMatch = mSequenceElements->GetRowInformation(mSequenceElements->GetNumberOfTimingRows())->element->GetModelName();
    }
    CloseSeqFilterPanel(firstMatch);
}

void MainSequencer::OnSeqFilterCancel(wxCommandEvent& event)
{
    ShowSeqFilterPanel(false);
}
