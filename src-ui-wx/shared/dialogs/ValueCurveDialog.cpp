/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <wx/dcbuffer.h>
#include <wx/display.h>
#include <wx/file.h>
#include <wx/filedlg.h>
#include <wx/intl.h>
#include <wx/msgdlg.h>
#include <wx/settings.h>
#include <wx/stdpaths.h>
#include <wx/textdlg.h>
#include <wx/valnum.h>

#include "utils/ExternalHooks.h"
#include "UtilFunctions.h"
#include "shared/controls/DialogParts.h"
#include "shared/utils/wxUtilities.h"
#include "render/ValueCurve.h"
#include "ValueCurveDialog.h"
#include "shared/utils/ValueCurveRendering.h"
#include "xLightsApp.h"
#include "xLightsMain.h"
#include "xLightsVersion.h"
#include "sequencer/MainSequencer.h"
#include "render/SequenceElements.h"

#include <log.h>
#include <algorithm>
#include <cmath>

BEGIN_EVENT_TABLE(ValueCurvePanel, wxWindow)
EVT_MOTION(ValueCurvePanel::mouseMoved)
EVT_LEFT_DOWN(ValueCurvePanel::mouseLeftDown)
EVT_LEFT_UP(ValueCurvePanel::mouseLeftUp)
EVT_ENTER_WINDOW(ValueCurvePanel::mouseEnter)
EVT_LEAVE_WINDOW(ValueCurvePanel::mouseLeave)
EVT_LEFT_DCLICK(ValueCurvePanel::mouseLeftDClick)
EVT_PAINT(ValueCurvePanel::Paint)
EVT_MOUSE_CAPTURE_LOST(ValueCurvePanel::mouseCaptureLost)
END_EVENT_TABLE()

ValueCurvePanel::ValueCurvePanel(wxWindow* parent, Element* timingElement, int start, int end, wxWindowID id, const wxPoint& pos, const wxSize& size, long style) :
    wxWindow(parent, id, pos, size, style, "ID_VCP"), xlCustomControl() {
    Connect(wxEVT_LEFT_DOWN, (wxObjectEventFunction)&ValueCurvePanel::mouseLeftDown, 0, this);
    Connect(wxEVT_LEFT_UP, (wxObjectEventFunction)&ValueCurvePanel::mouseLeftUp, 0, this);
    Connect(wxEVT_ENTER_WINDOW, (wxObjectEventFunction)&ValueCurvePanel::mouseEnter, 0, this);
    Connect(wxEVT_LEAVE_WINDOW, (wxObjectEventFunction)&ValueCurvePanel::mouseLeave, 0, this);
    Connect(wxEVT_MOTION, (wxObjectEventFunction)&ValueCurvePanel::mouseMoved, 0, this);
    Connect(wxEVT_PAINT, (wxObjectEventFunction)&ValueCurvePanel::Paint, 0, this);
    Connect(wxEVT_MOUSE_CAPTURE_LOST, (wxObjectEventFunction)&ValueCurvePanel::mouseCaptureLost, 0, this);
    Connect(wxEVT_LEFT_DCLICK, (wxObjectEventFunction)&ValueCurvePanel::mouseLeftDClick, 0, this);
    // ReSharper disable CppVirtualFunctionCallInsideCtor
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    // ReSharper restore CppVirtualFunctionCallInsideCtor
    _grabbedPoint = -1;
    _start = start;
    _end = end;
    _timingElement = timingElement;
}

#define X_VC_MARGIN FromDIP(5)
#define Y_VC_MARGIN FromDIP(4)

bool ValueCurvePanel::CanEditPoints() const {
    return _type == "Custom" && std::lround(_vc->GetParameter1()) == 1 && _timeOffset == 0;
}

void ValueCurvePanel::Convert(float& x, float& y, wxMouseEvent& event) {
    wxSize size = GetSize();
    float startX = X_VC_MARGIN;
    float startY = Y_VC_MARGIN;
    float bw = size.GetWidth() - 2 * X_VC_MARGIN;
    float bh = size.GetHeight() - 2 * Y_VC_MARGIN;

    if (event.GetX() < X_VC_MARGIN) {
        x = 0;
    } else if (event.GetX() > X_VC_MARGIN + bw) {
        x = 1.0;
    } else {
        x = (event.GetX() - startX) / bw;
    }
    if (event.GetY() < Y_VC_MARGIN) {
        y = 1.0;
    } else if (event.GetY() > Y_VC_MARGIN + bh) {
        y = 0.0;
    } else {
        y = 1.0 - (event.GetY() - startY) / bh;
    }
}

const long ValueCurveDialog::ID_CHOICE1 = wxNewId();
const long ValueCurveDialog::ID_SLIDER_Parameter1 = wxNewId();
const long ValueCurveDialog::IDD_TEXTCTRL_Parameter1 = wxNewId();
const long ValueCurveDialog::ID_SLIDER_Parameter2 = wxNewId();
const long ValueCurveDialog::IDD_TEXTCTRL_Parameter2 = wxNewId();
const long ValueCurveDialog::ID_SLIDER_Parameter3 = wxNewId();
const long ValueCurveDialog::IDD_TEXTCTRL_Parameter3 = wxNewId();
const long ValueCurveDialog::ID_SLIDER_Parameter4 = wxNewId();
const long ValueCurveDialog::IDD_TEXTCTRL_Parameter4 = wxNewId();
const long ValueCurveDialog::ID_CHECKBOX_WrapValues = wxNewId();
const long ValueCurveDialog::ID_BUTTON5 = wxNewId();
const long ValueCurveDialog::ID_BUTTON6 = wxNewId();
const long ValueCurveDialog::ID_SLIDER1 = wxNewId();
const long ValueCurveDialog::ID_TEXTCTRL1 = wxNewId();
const long ValueCurveDialog::ID_CHOICE2 = wxNewId();
const long ValueCurveDialog::ID_TEXTCTRL2 = wxNewId();
const long ValueCurveDialog::ID_CHECKBOX1 = wxNewId();
const long ValueCurveDialog::ID_BUTTON3 = wxNewId();
const long ValueCurveDialog::ID_BUTTON4 = wxNewId();
const long ValueCurveDialog::ID_CHOICE_AudioTrack = wxNewId();

BEGIN_EVENT_TABLE(ValueCurveDialog, wxDialog)
END_EVENT_TABLE()

// As on the Preferences pages: labels sit against their control on macOS.
static wxString RowLabel(const wxString& text) {
#ifdef __WXOSX__
    return text + ":";
#else
    return text;
#endif
}

ValueCurveDialog::ValueCurveDialog(wxWindow* parent, ValueCurve* vc, bool slideridd, SequenceElements* sequenceElements, wxWindowID id) {
    _vc = vc;
    _slideridd = slideridd;

    Create(parent, id, _("Value Curve"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER);

    StaticText_TopValue = new wxStaticText(this, wxID_ANY, _("100"), wxDefaultPosition, wxDefaultSize, wxALIGN_RIGHT);
    StaticText_BottomValue = new wxStaticText(this, wxID_ANY, _("0"), wxDefaultPosition, wxDefaultSize, wxALIGN_RIGHT);
    StaticText_Help = CreateHelpText(this);
    StaticText_Help->Hide();

    Choice1 = new wxChoice(this, ID_CHOICE1, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE1"));
    Choice1->SetSelection( Choice1->Append(_("Flat")) );
    Choice1->Append(_("Ramp"));
    Choice1->Append(_("Ramp Up/Down"));
    Choice1->Append(_("Ramp Up/Down Hold"));
    Choice1->Append(_("Saw Tooth"));
    Choice1->Append(_("Parabolic Down"));
    Choice1->Append(_("Parabolic Up"));
    Choice1->Append(_("Logarithmic Up"));
    Choice1->Append(_("Logarithmic Down"));
    Choice1->Append(_("Exponential Up"));
    Choice1->Append(_("Exponential Down"));
    Choice1->Append(_("Sine"));
    Choice1->Append(_("Abs Sine"));
    Choice1->Append(_("Decaying Sine"));
    Choice1->Append(_("Square"));
    Choice1->Append(_("Random"));
    Choice1->Append(_("Music"));
    Choice1->Append(_("Inverted Music"));
    Choice1->Append(_("Music Trigger Fade"));
    Choice1->Append(_("Timing Track Toggle"));
    Choice1->Append(_("Timing Track Fade Fixed"));
    Choice1->Append(_("Timing Track Fade Proportional"));
    Choice1->Append(_("Custom"));
    Button_Reverse = new wxButton(this, ID_BUTTON5, _("Reverse"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON5"));
    Button_Reverse->SetToolTip(_("Swap the start and the end of the curve."));
    Button_Flip = new wxButton(this, ID_BUTTON6, _("Flip"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON6"));
    Button_Flip->SetToolTip(_("Turn the curve upside down."));

    const wxSize valueSize = wxDLG_UNIT(this, wxSize(30, -1));
    StaticText_P1 = new wxStaticText(this, wxID_ANY, wxEmptyString);
    Slider_Parameter1 = new wxSlider(this, ID_SLIDER_Parameter1, 0, 0, 100, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_Parameter1"));
    TextCtrl_Parameter1 = new wxTextCtrl(this, IDD_TEXTCTRL_Parameter1, _("0"), wxDefaultPosition, valueSize, 0, wxDefaultValidator, _T("IDD_TEXTCTRL_Parameter1"));
    TextCtrl_Parameter1->SetMaxLength(6);
    StaticText_P2 = new wxStaticText(this, wxID_ANY, wxEmptyString);
    Slider_Parameter2 = new wxSlider(this, ID_SLIDER_Parameter2, 0, 0, 100, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_Parameter2"));
    TextCtrl_Parameter2 = new wxTextCtrl(this, IDD_TEXTCTRL_Parameter2, _("0"), wxDefaultPosition, valueSize, 0, wxDefaultValidator, _T("IDD_TEXTCTRL_Parameter2"));
    TextCtrl_Parameter2->SetMaxLength(6);
    StaticText_P3 = new wxStaticText(this, wxID_ANY, wxEmptyString);
    Slider_Parameter3 = new wxSlider(this, ID_SLIDER_Parameter3, 0, 0, 100, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_Parameter3"));
    TextCtrl_Parameter3 = new wxTextCtrl(this, IDD_TEXTCTRL_Parameter3, _("0"), wxDefaultPosition, valueSize, 0, wxDefaultValidator, _T("IDD_TEXTCTRL_Parameter3"));
    TextCtrl_Parameter3->SetMaxLength(6);
    StaticText_P4 = new wxStaticText(this, wxID_ANY, wxEmptyString);
    Slider_Parameter4 = new wxSlider(this, ID_SLIDER_Parameter4, 0, 0, 100, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_Parameter4"));
    TextCtrl_Parameter4 = new wxTextCtrl(this, IDD_TEXTCTRL_Parameter4, _("0"), wxDefaultPosition, valueSize, 0, wxDefaultValidator, _T("IDD_TEXTCTRL_Parameter4"));
    TextCtrl_Parameter4->SetMaxLength(6);
    auto* offsetLabel = new wxStaticText(this, wxID_ANY, RowLabel(_("Time offset")));
    Slider_TimeOffset = new wxSlider(this, ID_SLIDER1, 0, 0, 100, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER1"));
    TextCtrl_TimeOffset = new wxTextCtrl(this, ID_TEXTCTRL1, _("0"), wxDefaultPosition, valueSize, 0, wxDefaultValidator, _T("ID_TEXTCTRL1"));
    TextCtrl_TimeOffset->SetMaxLength(5);

    auto* timingLabel = new wxStaticText(this, wxID_ANY, RowLabel(_("Timing track")));
    Choice_TimingTrack = new wxChoice(this, ID_CHOICE2, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE2"));
    StaticText_TimingHelp = CreateHelpText(this);
    auto* filterLabel = new wxStaticText(this, wxID_ANY, RowLabel(_("Label filter")));
    TextCtrl_FilterLabel = new wxTextCtrl(this, ID_TEXTCTRL2, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_TEXTCTRL2"));
    CheckBox_FilterLabelRegex = new wxCheckBox(this, ID_CHECKBOX1, _("Regular expression"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX1"));
    auto* filterHelp = CreateHelpText(this, _("Use only timing marks with this text in their label.\nSeparate several with ; or leave it empty to use every mark."));
    filterHelp->Wrap(FromDIP(340));
    StaticText_AudioTrack = new wxStaticText(this, wxID_ANY, RowLabel(_("Audio track")));
    Choice_AudioTrack = new wxChoice(this, ID_CHOICE_AudioTrack, wxDefaultPosition, wxDefaultSize, 0, nullptr, 0);
    CheckBox_WrapValues = new wxCheckBox(this, ID_CHECKBOX_WrapValues, _("Wrap values"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX_WrapValues"));
    CheckBox_WrapValues->SetToolTip(_("A value past the top or the bottom goes on from the other side instead of stopping there."));

    auto* presetHeading = new wxStaticText(this, wxID_ANY, _("Presets"));
    presetHeading->SetFont(presetHeading->GetFont().Bold());
    ButtonLoad = new wxButton(this, ID_BUTTON3, _("Load..."), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON3"));
    ButtonExport = new wxButton(this, ID_BUTTON4, _("Export..."), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON4"));
    PresetList = new CurvePresetList(this);

    // Every row is a label and one cell, and the space between rows is part of the
    // rows, so a row whose controls are all hidden takes no space.
    const int gap = FromDIP(5);
    const int margin = FromDIP(10);
#ifdef __WXOSX__
    const int labelAlign = wxALIGN_CENTER_VERTICAL | wxALIGN_RIGHT;
#else
    const int labelAlign = wxALIGN_CENTER_VERTICAL | wxALIGN_LEFT;
#endif
    auto* rows = new wxFlexGridSizer(2, 0, margin);
    rows->AddGrowableCol(1);
    auto addRow = [rows, gap, labelAlign](wxStaticText* label, wxWindow* wide, wxWindow* right1 = nullptr, wxWindow* right2 = nullptr) {
        auto* cell = new wxBoxSizer(wxHORIZONTAL);
        cell->Add(wide, 1, wxALIGN_CENTER_VERTICAL);
        for (auto* right : { right1, right2 }) {
            if (right != nullptr) {
                cell->Add(right, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, gap);
            }
        }
        rows->Add(label, 0, labelAlign | wxTOP, gap);
        rows->Add(cell, 0, wxEXPAND | wxTOP, gap);
    };
    auto addWithoutLabel = [rows](wxWindow* window, int space) {
        rows->Add(0, 0);
        rows->Add(window, 0, wxTOP, space);
    };
    // The labels change with the curve. This keeps the column as wide as the widest of them.
    rows->Add(GetTextExtent(RowLabel(_("Start/end level"))).x + gap, 0);
    rows->Add(0, 0);
    addRow(new wxStaticText(this, wxID_ANY, RowLabel(_("Curve"))), Choice1, Button_Reverse, Button_Flip);
    addRow(StaticText_P1, Slider_Parameter1, TextCtrl_Parameter1);
    addRow(StaticText_P2, Slider_Parameter2, TextCtrl_Parameter2);
    addRow(StaticText_P3, Slider_Parameter3, TextCtrl_Parameter3);
    addRow(StaticText_P4, Slider_Parameter4, TextCtrl_Parameter4);
    addRow(offsetLabel, Slider_TimeOffset, TextCtrl_TimeOffset);
    addRow(timingLabel, Choice_TimingTrack);
    addWithoutLabel(StaticText_TimingHelp, FromDIP(2));
    addRow(filterLabel, TextCtrl_FilterLabel, CheckBox_FilterLabelRegex);
    addWithoutLabel(filterHelp, FromDIP(2));
    _timingRow = { timingLabel, Choice_TimingTrack };
    _filterRows = { filterLabel, TextCtrl_FilterLabel, CheckBox_FilterLabelRegex, filterHelp };
    addRow(StaticText_AudioTrack, Choice_AudioTrack);
    addWithoutLabel(CheckBox_WrapValues, gap);

    auto* scale = new wxBoxSizer(wxVERTICAL);
    scale->Add(StaticText_TopValue, 0, wxALIGN_RIGHT);
    scale->AddStretchSpacer();
    scale->Add(StaticText_BottomValue, 0, wxALIGN_RIGHT);
    auto* graph = new wxBoxSizer(wxHORIZONTAL);
    graph->Add(scale, 0, wxEXPAND | wxRIGHT, gap);

    auto* presetRow = new wxBoxSizer(wxHORIZONTAL);
    presetRow->Add(presetHeading, 0, wxALIGN_CENTER_VERTICAL);
    presetRow->AddStretchSpacer();
    presetRow->Add(ButtonLoad, 0, wxALIGN_CENTER_VERTICAL);
    presetRow->Add(ButtonExport, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, gap);

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(graph, 3, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
    sizer->Add(StaticText_Help, 0, wxLEFT | wxRIGHT | wxTOP, margin);
    sizer->AddSpacer(gap);
    sizer->Add(rows, 0, wxEXPAND | wxLEFT | wxRIGHT, margin);
    sizer->Add(presetRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
    sizer->Add(PresetList, 1, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
    sizer->Add(CreateSeparatedButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, margin);
    SetSizer(sizer);
    Button_Ok = wxDynamicCast(FindWindow(wxID_OK), wxButton);

    Connect(ID_CHOICE1,wxEVT_COMMAND_CHOICE_SELECTED,(wxObjectEventFunction)&ValueCurveDialog::OnChoice1Select);
    Connect(ID_SLIDER_Parameter1,wxEVT_COMMAND_SLIDER_UPDATED,(wxObjectEventFunction)&ValueCurveDialog::OnSlider_Parameter1CmdSliderUpdated);
    Connect(IDD_TEXTCTRL_Parameter1,wxEVT_COMMAND_TEXT_UPDATED,(wxObjectEventFunction)&ValueCurveDialog::OnTextCtrl_Parameter1Text);
    Connect(ID_SLIDER_Parameter2,wxEVT_COMMAND_SLIDER_UPDATED,(wxObjectEventFunction)&ValueCurveDialog::OnSlider_Parameter2CmdSliderUpdated);
    Connect(IDD_TEXTCTRL_Parameter2,wxEVT_COMMAND_TEXT_UPDATED,(wxObjectEventFunction)&ValueCurveDialog::OnTextCtrl_Parameter2Text);
    Connect(ID_SLIDER_Parameter3,wxEVT_COMMAND_SLIDER_UPDATED,(wxObjectEventFunction)&ValueCurveDialog::OnSlider_Parameter3CmdSliderUpdated);
    Connect(IDD_TEXTCTRL_Parameter3,wxEVT_COMMAND_TEXT_UPDATED,(wxObjectEventFunction)&ValueCurveDialog::OnTextCtrl_Parameter3Text);
    Connect(ID_SLIDER_Parameter4,wxEVT_COMMAND_SLIDER_UPDATED,(wxObjectEventFunction)&ValueCurveDialog::OnSlider_Parameter4CmdSliderUpdated);
    Connect(IDD_TEXTCTRL_Parameter4,wxEVT_COMMAND_TEXT_UPDATED,(wxObjectEventFunction)&ValueCurveDialog::OnTextCtrl_Parameter4Text);
    Connect(ID_CHECKBOX_WrapValues,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&ValueCurveDialog::OnCheckBox_WrapValuesClick);
    Connect(ID_BUTTON5,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&ValueCurveDialog::OnButton_ReverseClick);
    Connect(ID_BUTTON6,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&ValueCurveDialog::OnButton_FlipClick);
    Connect(ID_SLIDER1,wxEVT_COMMAND_SLIDER_UPDATED,(wxObjectEventFunction)&ValueCurveDialog::OnSlider_TimeOffsetCmdSliderUpdated);
    Connect(ID_TEXTCTRL1,wxEVT_COMMAND_TEXT_UPDATED,(wxObjectEventFunction)&ValueCurveDialog::OnTextCtrl_TimeOffsetText);
    Connect(ID_CHOICE2,wxEVT_COMMAND_CHOICE_SELECTED,(wxObjectEventFunction)&ValueCurveDialog::OnChoice_TimingTrackSelect);
    Connect(ID_TEXTCTRL2,wxEVT_COMMAND_TEXT_UPDATED,(wxObjectEventFunction)&ValueCurveDialog::OnTextCtrl_FilterLabelText);
    Connect(ID_CHECKBOX1,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&ValueCurveDialog::OnCheckBox_FilterLabelRegexClick);
    Connect(ID_BUTTON3,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&ValueCurveDialog::OnButtonLoadClick);
    Connect(ID_BUTTON4,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&ValueCurveDialog::OnButtonExportClick);
    Connect(wxID_OK,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&ValueCurveDialog::OnButton_OkClick);
    Connect(wxID_CANCEL,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&ValueCurveDialog::OnButton_CancelClick);

    Connect(wxID_ANY, wxEVT_CHAR_HOOK, wxKeyEventHandler(ValueCurveDialog::OnChar), (wxObject*)nullptr, this);

    Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
        int sel = Choice_AudioTrack->GetSelection();
        _vc->SetAudioTrack(sel > 0 ? Choice_AudioTrack->GetStringSelection().ToStdString() : "");
    }, ID_CHOICE_AudioTrack);

    int start = -1;
    int end = -1;
    Effect* eff = xLightsApp::GetFrame()->GetMainSequencer()->GetSelectedEffect();
    if (eff != nullptr) {
        start = eff->GetStartTimeMS();
        end = eff->GetEndTimeMS();
    }

    for (int i = 0; i < sequenceElements->GetNumberOfTimingElements(); i++) {
        auto te = sequenceElements->GetTimingElement(i);
        Choice_TimingTrack->Append(te->GetName());
    }

    Element* timingElement = xLightsApp::GetFrame()->GetMainSequencer()->PanelEffectGrid->GetActiveTimingElement();

    _vcp = new ValueCurvePanel(this, timingElement, start, end, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE | wxFULL_REPAINT_ON_RESIZE);
    _vcp->SetMinSize(FromDIP(wxSize(200, 70)));
    _vcp->SetValue(_vc);
    _vcp->SetType(_vc->GetType());
    _vcp->SetTimeOffset(_vc->GetTimeOffset());
    graph->Add(_vcp, 1, wxEXPAND);

    _backup = *_vc;

    wxString sMin; // = "";
    wxString sMax; // = "";

    switch (_vc->GetDivisor()) {
    case 360:
        sMin = wxString::Format("%.2f", _vc->GetMin() / 360.0);
        sMax = wxString::Format("%.2f", _vc->GetMax() / 360.0);
        break;
    case 100:
        sMin = wxString::Format("%.2f", _vc->GetMin() / 100.0);
        sMax = wxString::Format("%.2f", _vc->GetMax() / 100.0);
        break;
    case 10:
        sMin = wxString::Format("%.1f", _vc->GetMin() / 10.0);
        sMax = wxString::Format("%.1f", _vc->GetMax() / 10.0);
        break;
    default:
        sMin = wxString::Format("%i", (int)_vc->GetMin());
        sMax = wxString::Format("%i", (int)_vc->GetMax());
        break;
    }

    SetSliderMinMax();

    StaticText_BottomValue->SetLabel(sMin);
    StaticText_TopValue->SetLabel(sMax);

    CheckBox_WrapValues->SetValue(_vc->GetWrap());
    Choice1->SetStringSelection(wxString(_vc->GetType().c_str()));
    Choice_TimingTrack->SetSelection(wxNOT_FOUND); // macOS starts with the first one
    if (!_vc->GetTimingTrack().empty()) {
        Choice_TimingTrack->SetStringSelection(_vc->GetTimingTrack());
    }
    Slider_TimeOffset->SetValue(_vc->GetTimeOffset());
    SetParameter(1, _vc->GetParameter1());
    SetParameter(2, _vc->GetParameter2());
    SetParameter(3, _vc->GetParameter3());
    SetParameter(4, _vc->GetParameter4());
    SetTextCtrlsFromSliders();
    Choice1->SetFocus();
    TextCtrl_FilterLabel->SetValue(_vc->GetFilterLabelText());
    CheckBox_FilterLabelRegex->SetValue(_vc->IsFilterLabelRegex());

    PopulatePresets();

    // Populate audio track choice with available alt tracks
    Choice_AudioTrack->Clear();
    Choice_AudioTrack->Append(_("(Main Track)"));
    {
        auto* seqFile = xLightsApp::GetFrame()->CurrentSeqXmlFile;
        if (seqFile != nullptr) {
            for (int i = 0; i < seqFile->GetAltTrackCount(); i++) {
                Choice_AudioTrack->Append(wxString(seqFile->GetAltTrackDisplayName(i)));
            }
        }
    }
    SelectAudioTrack();

    ValidateWindow(); // sets the smallest size
    wxSize size = FromDIP(wxSize(620, 580));
    size.IncTo(GetMinSize());
    size.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(size);
    CentreOnParent();
}

void ValueCurveDialog::SelectAudioTrack() {
    if (_vc->GetAudioTrack().empty() || !Choice_AudioTrack->SetStringSelection(wxString(_vc->GetAudioTrack()))) {
        Choice_AudioTrack->SetSelection(0);
    }
}

void ValueCurveDialog::OnButton_OkClick(wxCommandEvent& event) {
    _vc->SetRealValue();
    EndDialog(wxOK);
}

void ValueCurveDialog::OnButton_CancelClick(wxCommandEvent& event) {
    *_vc = _backup;
    EndDialog(wxCANCEL);
}

void ValueCurveDialog::SetParameter100(int p, float v) {
    float low, high;
    _vc->GetRangeParm(p, Choice1->GetStringSelection().ToStdString(), low, high);

    if (low == MINVOID) {
        low = _vc->GetMin();
    }
    if (high == MAXVOID) {
        high = _vc->GetMax();
    }

    float vv = (high - low) * v / 100.0 + low;
    SetParameter(p, vv);
}

void ValueCurveDialog::SetParameter(int p, float v) {
    switch (p) {
    case 1:
        _vc->SetParameter1(v);
        Slider_Parameter1->SetValue(std::round(v));
        break;
    case 2:
        _vc->SetParameter2(v);
        Slider_Parameter2->SetValue(std::round(v));
        break;
    case 3:
        _vc->SetParameter3(v);
        Slider_Parameter3->SetValue(std::round(v));
        break;
    case 4:
        _vc->SetParameter4(v);
        Slider_Parameter4->SetValue(std::round(v));
        break;
    default:
        break;
    }
    SetTextCtrlsFromSliders();
}

static int computePageSize(double min, double max) {
    return std::max(1, (int)std::round((max - min) / 10.0));
}

void ValueCurveDialog::SetSliderMinMax() {
    float min, max;

    ValueCurve::GetRangeParm1(_vc->GetType(), min, max);
    if (min == MINVOID) {
        Slider_Parameter1->SetMin(_vc->GetMin());
        Slider_Parameter1->SetMax(_vc->GetMax());
        Slider_Parameter1->SetPageSize(computePageSize(_vc->GetMin(), _vc->GetMax()));
    } else {
        Slider_Parameter1->SetMin(min);
        Slider_Parameter1->SetMax(max);
        Slider_Parameter1->SetPageSize(computePageSize(min, max));
    }

    ValueCurve::GetRangeParm2(_vc->GetType(), min, max);
    if (min == MINVOID) {
        Slider_Parameter2->SetMin(_vc->GetMin());
        Slider_Parameter2->SetMax(_vc->GetMax());
        Slider_Parameter2->SetPageSize(computePageSize(_vc->GetMin(), _vc->GetMax()));
    } else {
        Slider_Parameter2->SetMin(min);
        Slider_Parameter2->SetMax(max);
        Slider_Parameter2->SetPageSize(computePageSize(min, max));
    }

    ValueCurve::GetRangeParm3(_vc->GetType(), min, max);
    if (min == MINVOID) {
        Slider_Parameter3->SetMin(_vc->GetMin());
        Slider_Parameter3->SetMax(_vc->GetMax());
        Slider_Parameter3->SetPageSize(computePageSize(_vc->GetMin(), _vc->GetMax()));
    } else {
        Slider_Parameter3->SetMin(min);
        Slider_Parameter3->SetMax(max);
        Slider_Parameter3->SetPageSize(computePageSize(min, max));
    }
    ValueCurve::GetRangeParm4(_vc->GetType(), min, max);
    if (min == MINVOID) {
        Slider_Parameter4->SetMin(_vc->GetMin());
        Slider_Parameter4->SetMax(_vc->GetMax());
        Slider_Parameter4->SetPageSize(computePageSize(_vc->GetMin(), _vc->GetMax()));
    } else {
        Slider_Parameter4->SetMin(min);
        Slider_Parameter4->SetMax(max);
        Slider_Parameter4->SetPageSize(computePageSize(min, max));
    }
}

static bool IsStartEndLevelType(const std::string& type)
{
    return type == "Exponential Up" || type == "Exponential Down" ||
           type == "Logarithmic Up" || type == "Logarithmic Down" ||
           type == "Parabolic Down" || type == "Parabolic Up";
}

void ValueCurveDialog::OnChoice1Select(wxCommandEvent& event) {
    _vcp->SetType(std::string(Choice1->GetStringSelection().c_str()));
    _vcp->SetTimeOffset(Slider_TimeOffset->GetValue());
    _vc->SetType(std::string(Choice1->GetStringSelection().c_str()));
    _vcp->Refresh();
    ValidateWindow();

    SetSliderMinMax();

    wxString type = Choice1->GetStringSelection();
    _vc->SetStartEndLevelActive(IsStartEndLevelType(type.ToStdString()));
    if (type == "Flat") {
        // Dont change anything
    } else if (type == "Ramp") {
        if (_vc->GetParameter1_100() < 50) {
            SetParameter100(2, 100);
        } else {
            SetParameter100(2, 0);
        }
    } else if (type == "Ramp Up/Down") {
        SetParameter100(1, 0);
        SetParameter100(2, 100);
        SetParameter100(3, 0);
    } else if (type == "Music" || type == "Inverted Music") {
        SetParameter100(1, 0);
        SetParameter100(2, 100);
        SetParameter100(3, 50);
    } else if (type == "Music Trigger Fade") {
        SetParameter100(1, 0);
        SetParameter100(2, 100);
        SetParameter100(3, 50);
        SetParameter100(4, 10);
    } else if (type == "Timing Track Toggle") {
        SetParameter100(1, 0);
        SetParameter100(2, 100);
        if (Choice_TimingTrack->GetCount() > 0) {
            Choice_TimingTrack->SetSelection(0);
            _vc->SetTimingTrack(Choice_TimingTrack->GetStringSelection());
        }
    } else if (type == "Timing Track Fade Fixed") {
        SetParameter100(1, 0);
        SetParameter100(2, 100);
        SetParameter(3, 10);
        if (Choice_TimingTrack->GetCount() > 0) {
            Choice_TimingTrack->SetSelection(0);
            _vc->SetTimingTrack(Choice_TimingTrack->GetStringSelection());
        }
    } else if (type == "Timing Track Fade Proportional") {
        SetParameter100(1, 0);
        SetParameter100(2, 100);
        SetParameter(3, 50);
        if (Choice_TimingTrack->GetCount() > 0) {
            Choice_TimingTrack->SetSelection(0);
            _vc->SetTimingTrack(Choice_TimingTrack->GetStringSelection());
        }
    } else if (type == "Ramp Up/Down Hold") {
        SetParameter100(1, 0);
        SetParameter100(2, 100);
        SetParameter100(3, 80);
    } else if (type == "Saw Tooth") {
        SetParameter100(1, 0);
        SetParameter100(2, 100);
        SetParameter100(3, 2);
    } else if (type == "Parabolic Down") {
        SetParameter100(1, 4);
        SetParameter100(2, 0);
        SetParameter100(3, 0);
        SetParameter100(4, 100);
    } else if (type == "Parabolic Up") {
        SetParameter100(1, 4);
        SetParameter100(2, 100);
        SetParameter100(3, 0);
        SetParameter100(4, 100);
    } else if (type == "Logarithmic Up") {
        SetParameter100(1, 4);
        SetParameter100(2, 100);
        SetParameter100(3, 0);
        SetParameter100(4, 100);
    } else if (type == "Logarithmic Down") {
        SetParameter100(1, 15);
        SetParameter100(2, 50);
        SetParameter100(3, 0);
        SetParameter100(4, 100);
    } else if (type == "Exponential Up") {
        SetParameter100(1, 100);
        SetParameter100(2, 50);
        SetParameter100(3, 0);
        SetParameter100(4, 100);
    } else if (type == "Exponential Down") {
        SetParameter100(1, 100);
        SetParameter100(2, 50);
        SetParameter100(3, 0);
        SetParameter100(4, 100);
    } else if (type == "Sine") {
        SetParameter100(1, 75);
        _vc->SetTimeOffset(0);
        SetParameter100(2, 100);
        SetParameter100(3, 10);
        SetParameter100(4, 50);
    } else if (type == "Decaying Sine") {
        SetParameter100(1, 75);
        _vc->SetTimeOffset(0);
        SetParameter100(2, 100);
        SetParameter100(3, 10);
        SetParameter100(4, 50);
    } else if (type == "Random") {
        SetParameter100(1, 0);
        SetParameter100(2, 100);
        SetParameter100(3, 5);
        SetParameter100(4, 0);
    } else if (type == "Abs Sine") {
        SetParameter100(1, 0);
        _vc->SetTimeOffset(0);
        SetParameter100(2, 100);
        SetParameter100(3, 10);
        SetParameter100(4, 50);
    } else if (type == "Square") {
        SetParameter100(1, 0);
        SetParameter100(2, 100);
        SetParameter100(3, 1);
        SetParameter100(4, 0);
    } else if (type == "Custom") {
        SetParameter(1, 1.0f);
        // If there are no points add some
        if (_vc->GetPoints().size() == 0) {
            _vc->SetValueAt(0.0, 0.5);
            _vc->SetValueAt(1.0, 0.5);
        }
    }

    ValidateWindow();
}

#pragma region Mouse Control

void ValueCurvePanel::Undo() {
    if (_undo.size() > 0) {
        wxRealPoint p = _undo.back();
        _undo.pop_back();

        if (p.y < 0) {
            _vc->DeletePoint(p.x);
        } else {
            _vc->SetValueAt(p.x, p.y);
        }
    }
}

void ValueCurvePanel::SaveUndo(float x, float y) {
    wxRealPoint p(x, y);
    _undo.push_back(p);
}

void ValueCurvePanel::SaveUndoSelected() {
    if (_vc->IsSetPoint(_grabbedPoint)) {
        SaveUndo(_grabbedPoint, _vc->GetValueAt(_grabbedPoint, 0, 1));
    } else {
        SaveUndo(_grabbedPoint, -1.0f);
    }
}

float ValueCurvePanel::ToReal(float y) {
    return (_vc->GetMin() + y * (_vc->GetMax() - _vc->GetMin())) / _vc->GetDivisor();
}

float ValueCurvePanel::ToNormalised(float y) {
    return (y * _vc->GetDivisor() - _vc->GetMin()) / (_vc->GetMax() - _vc->GetMin());
}

void ValueCurvePanel::mouseLeftDClick(wxMouseEvent& event) {
    if (CanEditPoints()) {
        float x, y;
        Convert(x, y, event);

        if (_vc->NearCustomPoint(x, y)) {
            auto point = vcSortablePoint::Normalise(x);
            wxTextEntryDialog dlg(GetParent(), wxString::Format(_("Value, from %g to %g:"), _vc->GetMin() / _vc->GetDivisor(), _vc->GetMax() / _vc->GetDivisor()),
                                  _("Point Value"), wxString::Format("%g", ToReal(_vc->GetPointAt(point))));
            if (dlg.ShowModal() == wxID_OK) {
                float v = wxAtof(dlg.GetValue());
                if (v < _vc->GetMin() / _vc->GetDivisor())
                    v = _vc->GetMin() / _vc->GetDivisor();
                if (v > _vc->GetMax() / _vc->GetDivisor())
                    v = _vc->GetMax() / _vc->GetDivisor();
                SaveUndoSelected();
                _vc->SetValueAt(x, ToNormalised(v));
                Refresh();
            }
        }
    }
}
void ValueCurvePanel::mouseLeftDown(wxMouseEvent& event) {
    if (CanEditPoints()) {
        float x, y;
        SetFocus(); // so that Delete and undo act on the point, not on a text box
        Convert(x, y, event);
        _grabbedPoint = x;
        if (_grabbedPoint < 0.0f) {
            _grabbedPoint = 0.0f;
        } else if (_grabbedPoint > 1.0f) {
            _grabbedPoint = 1.0f;
        }
        _grabbedPoint = vcSortablePoint::Normalise(_grabbedPoint);
        _originalGrabbedPoint = _grabbedPoint;
        _minGrabbedPoint = _vc->FindMinPointLessThan(_grabbedPoint);
        _maxGrabbedPoint = _vc->FindMaxPointGreaterThan(_grabbedPoint);
        SaveUndoSelected();
        if (!HasCapture()) CaptureMouse();
        mouseMoved(event);
        Refresh();
    }
}
void ValueCurvePanel::mouseCaptureLost(wxMouseCaptureLostEvent& event) {
    if (CanEditPoints()) {
        // lets not do anything
    }
    Refresh();
}
void ValueCurvePanel::mouseLeftUp(wxMouseEvent& event) {
    if (CanEditPoints() && HasCapture()) {
        float x, y;
        Convert(x, y, event);
        if (y < 0.0f) {
            y = 0.0f;
        } else if (y > 1.0f) {
            y = 1.0f;
        }
        _vc->SetValueAt(_grabbedPoint, y);
        //_grabbedPoint = -1;
        ReleaseMouse();
    }
    Refresh();
}

void ValueCurvePanel::Delete() {
    if (_grabbedPoint > 0.0 && _grabbedPoint < 1.0) {
        _vc->DeletePoint(_grabbedPoint);
        _grabbedPoint = -1;
        Refresh();
    } else {
        wxBell();
    }
}

void ValueCurvePanel::mouseEnter(wxMouseEvent& event) {
    if (CanEditPoints()) {
        SetCursor(wxCURSOR_CROSS);
        mouseMoved(event);
    }
}

void ValueCurvePanel::mouseLeave(wxMouseEvent& event) {
    SetCursor(wxCURSOR_DEFAULT);
}

void ValueCurvePanel::mouseMoved(wxMouseEvent& event) {
    if (CanEditPoints()) {
        static const wxCursor s_hand(wxCURSOR_HAND);
        static const wxCursor s_cross(wxCURSOR_CROSS);

        float x, y;
        Convert(x, y, event);
        if (y < 0.0f) {
            y = 0.0f;
        } else if (y > 1.0f) {
            y = 1.0f;
        }

        if (_vc->NearCustomPoint(x, y)) {
            SetCursor(s_hand);
        } else {
            SetCursor(s_cross);
        }

        if (HasCapture()) {
            if (x <= _minGrabbedPoint) {
                x = _minGrabbedPoint;
            } else if (x > _maxGrabbedPoint) {
                x = _maxGrabbedPoint;
            }

            if (_originalGrabbedPoint == 0 || _originalGrabbedPoint == 1.0) {
                // dont allow x to change
            } else {
                _vc->DeletePoint(_grabbedPoint);
                _grabbedPoint = x;
            }
            _vc->SetValueAt(_grabbedPoint, y);

            Refresh();
        }

        std::string time = "";
        if (_start != -1) {
            time = std::string(FORMATTIME((int)(_start + (_end - _start) * x))) + ", ";
        }

        if (_vc->IsSetPoint(vcSortablePoint::Normalise(x))) {
            SetToolTip(wxString::Format(wxT("%s%.2f,%.1f -> %.1f"), time, x, _vc->GetScaledValue(y), ToReal(_vc->GetPointAt(vcSortablePoint::Normalise(x)))));
        } else {
            SetToolTip(wxString::Format(wxT("%s%.2f,%.1f"), time, x, _vc->GetScaledValue(y)));
        }
    } else {
        float x, y;
        Convert(x, y, event);
        if (y < 0.0f) {
            y = 0.0f;
        } else if (y > 1.0f) {
            y = 1.0f;
        }

        std::string time = "";
        if (_start != -1) {
            time = std::string(FORMATTIME((int)(_start + (_end - _start) * x))) + ", ";
        }

        SetToolTip(wxString::Format(wxT("%s%.2f,%.1f"), time, x, _vc->GetScaledValue(y)));
    }
}
#pragma endregion Mouse Control

#pragma region Sliders and TextCtrls

void ValueCurveDialog::UpdateLinkedSlider(wxCommandEvent& event) {
    SetSlidersFromTextCtrls();
}

void ValueCurveDialog::UpdateLinkedTextCtrl(wxScrollEvent& event) {
    SetTextCtrlsFromSliders();
}

void ValueCurveDialog::SetTextCtrlFromSlider(int parm, wxTextCtrl* txt, int value) {
    std::string type = Choice1->GetStringSelection().ToStdString();
    float low, high;
    ValueCurve::GetRangeParm(parm, type, low, high);

    float v = value;
    int d = _vc->GetDivisor();
    if (low == MINVOID) {
        v /= d;
    } else {
        d = 1;
    }

    switch (d) {
    case 10:
    case 360: // this kinda sucks ... its not really the same
        txt->ChangeValue(wxString::Format("%.1f", v));
        break;
    case 100:
        txt->ChangeValue(wxString::Format("%.2f", v));
        break;
    default:
        txt->ChangeValue(wxString::Format("%d", value));
        break;
    }
}

void ValueCurveDialog::SetSliderFromTextCtrl(int parm, wxSlider* slider, float value) {
    std::string type = Choice1->GetStringSelection().ToStdString();
    float low, high;
    ValueCurve::GetRangeParm(parm, type, low, high);

    float v = value;
    int d = _vc->GetDivisor();
    if (low == MINVOID) {
        v *= d;
    }

    slider->SetValue(v);
}

void ValueCurveDialog::SetTextCtrlsFromSliders() {
    SetTextCtrlFromSlider(1, TextCtrl_Parameter1, Slider_Parameter1->GetValue());
    SetTextCtrlFromSlider(2, TextCtrl_Parameter2, Slider_Parameter2->GetValue());
    SetTextCtrlFromSlider(3, TextCtrl_Parameter3, Slider_Parameter3->GetValue());
    SetTextCtrlFromSlider(4, TextCtrl_Parameter4, Slider_Parameter4->GetValue());
    TextCtrl_TimeOffset->SetValue(wxString::Format("%d", Slider_TimeOffset->GetValue()));
}

void ValueCurveDialog::SetSlidersFromTextCtrls() {
    SetSliderFromTextCtrl(1, Slider_Parameter1, wxAtof(TextCtrl_Parameter1->GetValue()));
    SetSliderFromTextCtrl(2, Slider_Parameter2, wxAtof(TextCtrl_Parameter2->GetValue()));
    SetSliderFromTextCtrl(3, Slider_Parameter3, wxAtof(TextCtrl_Parameter3->GetValue()));
    SetSliderFromTextCtrl(4, Slider_Parameter4, wxAtof(TextCtrl_Parameter4->GetValue()));

    Slider_TimeOffset->SetValue(wxAtoi(TextCtrl_TimeOffset->GetValue()));
}

void ValueCurveDialog::OnTextCtrl_Parameter1Text(wxCommandEvent& event) {
    UpdateLinkedSlider(event);
    float i = wxAtof(TextCtrl_Parameter1->GetValue());
    float low, high;
    ValueCurve::GetRangeParm1(Choice1->GetStringSelection().ToStdString(), low, high);
    if (low == MINVOID)
        i *= _vc->GetDivisor();
    _vc->SetParameter1(i);
    UpdateReverseAndFlip();
    UpdateHelp();
    _vcp->Refresh();
}

void ValueCurveDialog::OnSlider_Parameter1CmdSliderUpdated(wxScrollEvent& event) {
    int val = Slider_Parameter1->GetValue();
    UpdateLinkedTextCtrl(event);
    _vc->SetParameter1(val);
    UpdateReverseAndFlip();
    UpdateHelp();
    _vcp->Refresh();
}

void ValueCurveDialog::OnTextCtrl_Parameter2Text(wxCommandEvent& event) {
    UpdateLinkedSlider(event);
    float i = wxAtof(TextCtrl_Parameter2->GetValue());
    float low, high;
    ValueCurve::GetRangeParm2(Choice1->GetStringSelection().ToStdString(), low, high);
    if (low == MINVOID)
        i *= _vc->GetDivisor();
    _vc->SetParameter2(i);
    _vcp->Refresh();
}

void ValueCurveDialog::OnSlider_Parameter2CmdSliderUpdated(wxScrollEvent& event) {
    int val = Slider_Parameter2->GetValue();
    UpdateLinkedTextCtrl(event);
    _vc->SetParameter2(val);
    _vcp->Refresh();
}

void ValueCurveDialog::OnTextCtrl_Parameter3Text(wxCommandEvent& event) {
    UpdateLinkedSlider(event);
    float i = wxAtof(TextCtrl_Parameter3->GetValue());
    float low, high;
    ValueCurve::GetRangeParm3(Choice1->GetStringSelection().ToStdString(), low, high);
    if (low == MINVOID) {
        if (IsStartEndLevelType(_vc->GetType()))
            _vc->SetStartEndLevelActive(true);
        i *= _vc->GetDivisor();
    }
    _vc->SetParameter3(i);
    _vcp->Refresh();
}

void ValueCurveDialog::OnSlider_Parameter3CmdSliderUpdated(wxScrollEvent& event) {
    int val = Slider_Parameter3->GetValue();
    UpdateLinkedTextCtrl(event);
    float low, high;
    ValueCurve::GetRangeParm3(Choice1->GetStringSelection().ToStdString(), low, high);
    if (low == MINVOID && IsStartEndLevelType(_vc->GetType()))
        _vc->SetStartEndLevelActive(true);
    _vc->SetParameter3(val);
    _vcp->Refresh();
}

void ValueCurveDialog::OnTextCtrl_Parameter4Text(wxCommandEvent& event) {
    UpdateLinkedSlider(event);
    float i = wxAtof(TextCtrl_Parameter4->GetValue());
    float low, high;
    ValueCurve::GetRangeParm4(Choice1->GetStringSelection().ToStdString(), low, high);
    if (low == MINVOID) {
        if (IsStartEndLevelType(_vc->GetType()))
            _vc->SetStartEndLevelActive(true);
        i *= _vc->GetDivisor();
    }
    _vc->SetParameter4(i);
    _vcp->Refresh();
}

void ValueCurveDialog::OnSlider_Parameter4CmdSliderUpdated(wxScrollEvent& event) {
    int val = Slider_Parameter4->GetValue();
    UpdateLinkedTextCtrl(event);
    float low, high;
    ValueCurve::GetRangeParm4(Choice1->GetStringSelection().ToStdString(), low, high);
    if (low == MINVOID && IsStartEndLevelType(_vc->GetType()))
        _vc->SetStartEndLevelActive(true);
    _vc->SetParameter4(val);
    _vcp->Refresh();
}

#pragma endregion Sliders and TextCtrls

void ValueCurvePanel::DrawTiming(wxAutoBufferedPaintDC& pdc, long timeMS) {
    wxSize s = GetSize();
    float w = s.GetWidth() - 2 * X_VC_MARGIN;
    long interval = _end - _start;
    float pos = (float)(timeMS - _start) / (float)interval;
    int x = pos * w + X_VC_MARGIN;

    pdc.SetPen(BlueOrLightBlue());
    pdc.DrawLine(x, 0, x, s.GetHeight());
}

void ValueCurvePanel::DrawTiming(wxAutoBufferedPaintDC& pdc) {
    if (_timingElement == nullptr) {
        return;
    }

    EffectLayer* el = _timingElement->GetEffectLayer(0);

    for (int i = 0; i < el->GetEffectCount(); i++) {
        Effect* e = el->GetEffect(i);
        if (e->GetStartTimeMS() >= _start || e->GetStartTimeMS() <= _end) {
            DrawTiming(pdc, e->GetStartTimeMS());
        }
        if (e->GetEndTimeMS() >= _start || e->GetEndTimeMS() <= _end) {
            DrawTiming(pdc, e->GetEndTimeMS());
        }
    }
}

void ValueCurvePanel::Paint(wxPaintEvent& event) {
    // wxPaintDC pdc(this);
    wxAutoBufferedPaintDC pdc(this);
    pdc.SetPen(wxPen(LightOrMediumGrey()));
    pdc.SetBrush(wxBrush(wxSystemSettings::GetColour(wxSYS_COLOUR_FRAMEBK)));
    wxSize size = GetSize();
    float w = size.GetWidth() - 2 * X_VC_MARGIN;
    float th = size.GetHeight();
    float h = size.GetHeight() - 2 * Y_VC_MARGIN;

    pdc.DrawRectangle(0, 0, size.GetWidth(), size.GetHeight());

    DrawTiming(pdc);

    pdc.SetBrush(*wxTRANSPARENT_BRUSH);
    if (_vc != nullptr) {
        if (_type == "Custom" && std::lround(_vc->GetParameter1()) > 1) {
            pdc.SetPen(wxPen(RedOrLightRed(), FromDIP(2), wxPENSTYLE_LONG_DASH));
        } else {
            pdc.SetPen(wxPen(IsDarkMode() ? *wxGREEN : wxColour(0, 140, 0), FromDIP(2), wxPENSTYLE_LONG_DASH));
        }
        std::list<vcSortablePoint> pts = _vc->GetPoints();
        std::vector<double> offsets;
        int cycles = 1;
        if (_type == "Custom" && std::lround(_vc->GetParameter1()) > 1) {
            cycles = std::lround(_vc->GetParameter1());
            if (cycles < 1) cycles = 1;
            if (cycles > 10) cycles = 10;
            offsets = _vc->GetResampledOffsets(_start, _end, cycles);
        }

        auto alignX = [&offsets, cycles](double val) -> double {
            if (cycles > 1 && !offsets.empty()) {
                int j = (int)(val * cycles);
                if (j >= cycles) j = cycles - 1;
                if (j < 0) j = 0;
                double frac = (val * cycles) - j;
                if (j < (int)offsets.size() - 1) {
                    return offsets[j] + frac * (offsets[j+1] - offsets[j]);
                } else {
                    return 1.0;
                }
            }
            return val;
        };

        if (pts.size() > 1) {
            std::list<vcSortablePoint>::iterator last = pts.begin();
            for (auto p = ++pts.begin(); p != pts.end(); ++p) {
                double x = alignX(p->x);
                double lastx = alignX(last->x);

                x += (double)_timeOffset / 100.0;
                lastx += (double)_timeOffset / 100.0;

                if (x > 1.0 && lastx <= 1.0) {
                    x -= 1.0;

                    double yat1 = (1.0 - lastx) * (p->y - last->y) + last->y;
                    if (last->IsWrapped() == p->IsWrapped()) {
                        pdc.DrawLine(lastx * w + X_VC_MARGIN, th - last->y * h - Y_VC_MARGIN,
                                     1.0 * w + X_VC_MARGIN, th - yat1 * h - Y_VC_MARGIN);
                    } else {
                        pdc.DrawLine(lastx * w + X_VC_MARGIN, th - p->y * h - Y_VC_MARGIN,
                                     1.0 * w + X_VC_MARGIN, th - p->y * h - Y_VC_MARGIN);
                    }

                    if (last->IsWrapped() == p->IsWrapped()) {
                        pdc.DrawLine(0.0 * w + X_VC_MARGIN, th - yat1 * h - Y_VC_MARGIN,
                                     x * w + X_VC_MARGIN, th - p->y * h - Y_VC_MARGIN);
                    } else {
                        pdc.DrawLine(0.0 * w + X_VC_MARGIN, th - p->y * h - Y_VC_MARGIN,
                                     x * w + X_VC_MARGIN, th - p->y * h - Y_VC_MARGIN);
                    }
                } else {
                    if (x > 1.0) {
                        x -= 1.0;
                    }
                    if (lastx > 1.0) {
                        lastx -= 1.0;
                    }

                    if (last->IsWrapped() == p->IsWrapped()) {
                        pdc.DrawLine(lastx * w + X_VC_MARGIN, th - last->y * h - Y_VC_MARGIN,
                                     x * w + X_VC_MARGIN, th - p->y * h - Y_VC_MARGIN);
                    } else {
                        pdc.DrawLine(lastx * w + X_VC_MARGIN, th - p->y * h - Y_VC_MARGIN,
                                     x * w + X_VC_MARGIN, th - p->y * h - Y_VC_MARGIN);
                    }
                }
                last = p;
            }
        }

        // The core has no points for the curves that follow timing marks or music.
        const bool timing = _type.starts_with("Timing Track");
        if (pts.empty() && (timing || _type.find("Music") != std::string::npos)) {
            pdc.SetFont(GetFont());
            pdc.SetTextForeground(GetForegroundColour());
            pdc.DrawLabel(timing ? _("This curve follows the timing marks. Its shape can't be shown here.")
                                 : _("This curve follows the music. Its shape can't be shown here."),
                          wxRect(size), wxALIGN_CENTER);
        }

        const int dot = FromDIP(5);
        const int half = dot / 2;
        pdc.SetPen(wxPen(RedOrLightRed(), FromDIP(2), wxPENSTYLE_SOLID));
        for (auto it = pts.begin(); it != pts.end(); ++it) {
            double x = alignX(it->x);

            x += (double)_timeOffset / 100.0;
            if (x > 1.0) {
                x -= 1.0;
            }
            pdc.DrawRectangle((x * w) - half + X_VC_MARGIN, th - (it->y * h) - half - Y_VC_MARGIN, dot, dot);
        }

        if (_grabbedPoint != -1 && CanEditPoints()) {
            pdc.SetPen(wxPen(CyanOrBlue(), FromDIP(2), wxPENSTYLE_SOLID));
            pdc.DrawRectangle((_grabbedPoint * w) - half + X_VC_MARGIN, th - (_vc->GetValueAt(_grabbedPoint, 0, 1) * h) - half - Y_VC_MARGIN, dot, dot);
        }
    }
}

void ValueCurveDialog::ValidateWindow() {
    wxString type = Choice1->GetStringSelection();

    float min = 0;
    float max = 100;
    ValueCurve::GetRangeParm1(type.ToStdString(), min, max);
    if (min == MINVOID)
        min = _vc->GetMin();
    if (max == MAXVOID)
        max = _vc->GetMax();
    if (Slider_Parameter1->GetMin() != min || Slider_Parameter1->GetMax() != max)
        Slider_Parameter1->SetRange(min, max);
    Slider_Parameter1->SetPageSize(computePageSize(min, max));

    ValueCurve::GetRangeParm2(type.ToStdString(), min, max);
    if (min == MINVOID)
        min = _vc->GetMin();
    if (max == MAXVOID)
        max = _vc->GetMax();
    if (Slider_Parameter2->GetMin() != min || Slider_Parameter2->GetMax() != max)
        Slider_Parameter2->SetRange(min, max);
    Slider_Parameter2->SetPageSize(computePageSize(min, max));

    ValueCurve::GetRangeParm3(type.ToStdString(), min, max);
    if (min == MINVOID)
        min = _vc->GetMin();
    if (max == MAXVOID)
        max = _vc->GetMax();
    if (Slider_Parameter3->GetMin() != min || Slider_Parameter3->GetMax() != max)
        Slider_Parameter3->SetRange(min, max);
    Slider_Parameter3->SetPageSize(computePageSize(min, max));

    ValueCurve::GetRangeParm4(type.ToStdString(), min, max);
    if (min == MINVOID)
        min = _vc->GetMin();
    if (max == MAXVOID)
        max = _vc->GetMax();
    if (Slider_Parameter4->GetMin() != min || Slider_Parameter4->GetMax() != max)
        Slider_Parameter4->SetRange(min, max);
    Slider_Parameter4->SetPageSize(computePageSize(min, max));

    struct ParameterRow {
        wxStaticText* label;
        wxSlider* slider;
        wxTextCtrl* text;
    };
    const ParameterRow parameterRows[] = {
        { StaticText_P1, Slider_Parameter1, TextCtrl_Parameter1 },
        { StaticText_P2, Slider_Parameter2, TextCtrl_Parameter2 },
        { StaticText_P3, Slider_Parameter3, TextCtrl_Parameter3 },
        { StaticText_P4, Slider_Parameter4, TextCtrl_Parameter4 }
    };
    auto showParameters = [&parameterRows](const std::vector<wxString>& names) {
        for (size_t i = 0; i < std::size(parameterRows); ++i) {
            const auto& row = parameterRows[i];
            const bool used = i < names.size();
            if (used) {
                row.label->SetLabel(RowLabel(names[i]));
            }
            row.label->Show(used);
            row.slider->Show(used);
            row.text->Show(used);
        }
    };

    if (type == "Flat") {
        showParameters({ _("Level") });
        _vc->SetParameter2(0);
        _vc->SetParameter3(0);
        _vc->SetParameter4(0);
    } else if (type == "Ramp") {
        showParameters({ _("Start level"), _("End level") });
        _vc->SetParameter3(0);
        _vc->SetParameter4(0);
    } else if (type == "Timing Track Toggle") {
        showParameters({ _("Low"), _("High") });
        _vc->SetParameter3(0);
        _vc->SetParameter4(0);
    } else if (type == "Timing Track Fade Fixed") {
        showParameters({ _("Low"), _("High"), _("Frames") });
        _vc->SetParameter4(0);
    } else if (type == "Timing Track Fade Proportional") {
        showParameters({ _("Low"), _("High"), _("Proportion") });
        _vc->SetParameter4(0);
    } else if (type == "Music" || type == "Inverted Music") {
        showParameters({ _("Low"), _("High"), _("Gain") });
        _vc->SetParameter4(0);
    } else if (type == "Music Trigger Fade") {
        showParameters({ _("Low"), _("High"), _("Trigger"), _("Fade") });
    } else if (type == "Ramp Up/Down") {
        showParameters({ _("Start level"), _("Mid level"), _("End level") });
        _vc->SetParameter4(0);
    } else if (type == "Ramp Up/Down Hold") {
        showParameters({ _("Start/end level"), _("Mid level"), _("Mid level time") });
        _vc->SetParameter4(0);
    } else if (type == "Saw Tooth") {
        showParameters({ _("Start level"), _("End level"), _("Cycles") });
        _vc->SetParameter4(0);
    } else if (type == "Parabolic Down") {
        showParameters({ _("Slope"), _("Vertical offset"), _("Start level"), _("End level") });
    } else if (type == "Parabolic Up") {
        showParameters({ _("Slope"), _("Vertical offset"), _("Start level"), _("End level") });
    } else if (type == "Logarithmic Up") {
        showParameters({ _("Rate"), _("Vertical offset"), _("Start level"), _("End level") });
    } else if (type == "Logarithmic Down") {
        showParameters({ _("Rate"), _("Vertical offset"), _("Start level"), _("End level") });
    } else if (type == "Exponential Up" || type == "Exponential Down") {
        showParameters({ _("Rate"), _("Vertical offset"), _("Start level"), _("End level") });
    } else if (type == "Sine") {
        showParameters({ _("Start"), _("Amplitude"), _("Cycles"), _("Vertical offset") });
    } else if (type == "Decaying Sine") {
        showParameters({ _("Start"), _("Amplitude"), _("Cycles"), _("Vertical offset") });
    } else if (type == "Random") {
        showParameters({ _("Minimum"), _("Maximum"), _("Points") });
    } else if (type == "Abs Sine") {
        showParameters({ _("Start"), _("Amplitude"), _("Cycles"), _("Vertical offset") });
    } else if (type == "Square") {
        showParameters({ _("Start level"), _("End level"), _("Cycles") });
        _vc->SetParameter4(0);
    } else if (type == "Custom") {
        showParameters({ _("Cycles") });
        _vc->SetParameter2(0);
        _vc->SetParameter3(0);
        _vc->SetParameter4(0);
    }

    if (type == "Timing Track Toggle" ||
        type == "Timing Track Fade Fixed" ||
        type == "Timing Track Fade Proportional") {
        const bool hasTrack = Choice_TimingTrack->GetStringSelection() != "";
        Button_Ok->Enable(hasTrack);
        StaticText_TimingHelp->SetLabel(Choice_TimingTrack->IsEmpty() ? _("This sequence has no timing tracks. Add one to use this curve.")
                                                                      : _("Choose the timing track this curve follows."));
        StaticText_TimingHelp->Show(!hasTrack);
        for (auto* w : _timingRow) {
            w->Show();
        }
        for (auto* w : _filterRows) {
            w->Show(hasTrack);
        }
    } else {
        Button_Ok->Enable();
        StaticText_TimingHelp->Hide();
        for (auto* w : _timingRow) {
            w->Hide();
        }
        for (auto* w : _filterRows) {
            w->Hide();
        }
        _vc->SetTimingTrack("");
    }

    // Show audio track selector only for music-reactive types
    bool isMusicType = (type == "Music" || type == "Inverted Music" || type == "Music Trigger Fade");
    StaticText_AudioTrack->Show(isMusicType);
    Choice_AudioTrack->Show(isMusicType);
    if (!isMusicType) {
        _vc->SetAudioTrack("");
        if (!Choice_AudioTrack->IsEmpty()) {
            Choice_AudioTrack->SetSelection(0);
        }
    }
    UpdateReverseAndFlip();
    UpdateHelp();
    FitContents();
}

void ValueCurveDialog::UpdateReverseAndFlip() {
    const wxString type = Choice1->GetStringSelection();
    if (type == "Flat" ||
        type == "Saw Tooth" ||
        type == "Ramp Up/Down Hold" ||
        type == "Parabolic Down" ||
        type == "Parabolic Up" ||
        type == "Decaying Sine" ||
        type == "Logarithmic Up" ||
        type == "Logarithmic Down" ||
        type == "Exponential Up" ||
        type == "Random" ||
        type == "Music" ||
        type == "Inverted Music" ||
        type == "Music Trigger Fade" ||
        type == "Timing Track Toggle" ||
        type == "Timing Track Fade Fixed" ||
        type == "Timing Track Fade Proportional" ||
        type == "Exponential Down" ||
        (type == "Custom" && _vc->GetParameter1() > 1.0f)) {
        Button_Reverse->Enable(false);
    } else {
        Button_Reverse->Enable();
    }
    if (type == "Logarithmic Up" ||
        type == "Logarithmic Down" ||
        type == "Sine" ||
        type == "Abs Sine" ||
        type == "Music" ||
        type == "Inverted Music" ||
        type == "Music Trigger Fade" ||
        type == "Timing Track Toggle" ||
        type == "Timing Track Fade Fixed" ||
        type == "Timing Track Fade Proportional" ||
        type == "Decaying Sine" ||
        (type == "Custom" && _vc->GetParameter1() > 1.0f)) {
        Button_Flip->Enable(false);
    } else {
        Button_Flip->Enable();
    }
}

void ValueCurveDialog::UpdateHelp() {
    wxString help;
    if (_vc->GetType() == "Custom") {
        if (_vcp->CanEditPoints()) {
#ifdef __WXOSX__
            const wxString undo = "Cmd+Z";
#else
            const wxString undo = "Ctrl+Z";
#endif
            help = wxString::Format(_("Click to add a point, drag to move it, double-click to type its value.\nDelete removes the selected point, %s undoes."), undo);
        } else {
            help = _("Set Cycles to 1 and Time offset to 0 to move the points.");
        }
    }
    if (help != _help) {
        _help = help;
        StaticText_Help->SetLabel(help);
        StaticText_Help->Wrap(FromDIP(440));
        StaticText_Help->Show(!help.empty());
        FitContents();
    }
}

// The rows that show depend on the curve, so the window may need more room.
// It never shrinks, so the buttons stay where they are while trying curves.
void ValueCurveDialog::FitContents() {
    const wxSize fit = GetSizer()->ComputeFittingWindowSize(this);
    SetMinSize(fit);
    wxSize size = GetSize();
    size.IncTo(fit);
    if (size != GetSize()) {
        SetSize(size);
    }
    Layout();
}

void ValueCurveDialog::OnChar(wxKeyEvent& event) {
    const int key = event.GetKeyCode();
    const bool typing = dynamic_cast<wxTextEntry*>(wxWindow::FindFocus()) != nullptr;
    if (typing || !_vcp->CanEditPoints()) {
        event.Skip();
    } else if ((key == WXK_DELETE || key == WXK_BACK) && _vcp->HasSelected()) {
        _vcp->SaveUndoSelected();
        _vcp->Delete();
    } else if (key == 'Z' && event.ControlDown() && _vcp->IsDirty()) {
        _vcp->Undo();
        _vcp->Refresh();
    } else {
        event.Skip();
    }
}

void ValueCurveDialog::OnCheckBox_WrapValuesClick(wxCommandEvent& event) {
    _vc->SetWrap(CheckBox_WrapValues->IsChecked());
    Refresh();
}

void ValueCurveDialog::LoadCurve(const wxString& filename) {
    std::string id = _vc->GetId(); // save if because it will be overwritten
    float min = _vc->GetMin();
    float max = _vc->GetMax();
    int div = _vc->GetDivisor();
    _vc->SetLimits(0, 100);
    _vc->SetDivisor(1);
    _vc->LoadXVC(filename.ToStdString());
    _vc->SetLimits(min, max);
    _vc->SetDivisor(div);
    SetSliderMinMax();
    _vc->FixChangedScale(min, max, 1);
    _vcp->Refresh();
    _vcp->ClearUndo();
    _vc->SetId(id);
    Choice1->SetStringSelection(wxString(_vc->GetType().c_str()));
    Slider_TimeOffset->SetValue(_vc->GetTimeOffset());
    CheckBox_WrapValues->SetValue(_vc->GetWrap());
    SetParameter(1, _vc->GetParameter1());
    SetParameter(2, _vc->GetParameter2());
    SetParameter(3, _vc->GetParameter3());
    SetParameter(4, _vc->GetParameter4());
    SetTextCtrlsFromSliders();
    _vcp->SetType(_vc->GetType());
    _vcp->SetTimeOffset(_vc->GetTimeOffset());
    if (_vc->GetTimingTrack().empty() || !Choice_TimingTrack->SetStringSelection(_vc->GetTimingTrack())) {
        Choice_TimingTrack->SetSelection(wxNOT_FOUND);
    }
    TextCtrl_FilterLabel->ChangeValue(_vc->GetFilterLabelText());
    CheckBox_FilterLabelRegex->SetValue(_vc->IsFilterLabelRegex());
    SelectAudioTrack();
    ValidateWindow();
}

void ValueCurveDialog::OnButtonLoadClick(wxCommandEvent& event) {
    wxString filename = wxFileSelector(_("Choose value curve file"), wxEmptyString, wxEmptyString, wxEmptyString, "Value Curve files (*.xvc)|*.xvc", wxFD_OPEN, this);
    if (!filename.IsEmpty()) {
        LoadCurve(filename);
    }
}

void ValueCurveDialog::LoadPreset(const wxString& filename) {
    if (_vcp->IsDirty() && wxMessageBox(_("Replace the value curve you changed with this preset?"), _("Replace Value Curve"), wxYES_NO | wxCENTER, this) == wxNO) {
        return;
    }
    LoadCurve(filename);
}

void ValueCurveDialog::OnButtonExportClick(wxCommandEvent& event) {
    wxLogNull logNo; // kludge: avoid "error 0" message from wxWidgets after new file is written
    wxString filename = wxFileSelector(_("Choose output file"), wxEmptyString, "ValueCurve", wxEmptyString, "Value Curves (*.xvc)|*.xvc", wxFD_SAVE | wxFD_OVERWRITE_PROMPT, this);
    if (filename.IsEmpty())
        return;

    _vc->SaveXVC(filename.ToStdString());

    _vcp->ClearUndo();

    PopulatePresets();

    _exported = true;
}

void ValueCurveDialog::ProcessPresetDir(wxDir& directory, bool subdirs) {
    
    spdlog::info("ValueCurveDialog Scanning directory for *.xvc files: {}.", (const char*)directory.GetNameWithSep().c_str());

    wxArrayString files;
    GetAllFilesInDir(directory.GetNameWithSep(), files, "*.xvc");
    int count = 0;
    for (auto& filename : files) {
        wxFileName fn(filename);
        count++;
        const wxString path = fn.GetFullPath();
        if (!PresetList->Contains(path)) {
            ValueCurve vc("");
            vc.LoadXVC(path.ToStdString());
            const wxSize size = PresetList->GetPictureSize();
            PresetList->Add(path, GetValueCurveImage(vc, size.x, size.y, GetContentScaleFactor()), [this, path] { LoadPreset(path); });
        }
    }
    spdlog::info("    Found {}.", count);

    if (subdirs) {
        wxString filename;
        bool cont = directory.GetFirst(&filename, "*", wxDIR_DIRS);
        while (cont) {
            wxDir dir(directory.GetNameWithSep() + filename);
            ProcessPresetDir(dir, subdirs);
            cont = directory.GetNext(&filename);
        }
    }
}

void ValueCurveDialog::PopulatePresets() {
    
    wxDir dir(xLightsFrame::CurrentDir);

    ProcessPresetDir(dir, false);

    wxString d = ValueCurve::GetValueCurveFolder(xLightsFrame::CurrentDir.ToStdString());

    if (wxDir::Exists(d)) {
        dir.Open(d);
        ProcessPresetDir(dir, true);
    } else {
        spdlog::info("Directory for *.xvc files not found: {}.", (const char*)d.c_str());
    }

    wxStandardPaths stdp = wxStandardPaths::Get();

#ifndef __WXMSW__
    d = wxStandardPaths::Get().GetResourcesDir() + "/valuecurves";
#else
    d = wxFileName(stdp.GetExecutablePath()).GetPath() + "/valuecurves";
#endif
    if (wxDir::Exists(d)) {
        dir.Open(d);
        ProcessPresetDir(dir, true);
    } else {
        spdlog::info("Directory for *.xvc files not found: {}.", (const char*)d.c_str());
    }

    PresetList->Finish();
}

void ValueCurveDialog::OnButton_ReverseClick(wxCommandEvent& event) {
    _vc->Reverse();
    Choice1->SetStringSelection(wxString(_vc->GetType().c_str()));
    Slider_TimeOffset->SetValue(_vc->GetTimeOffset());
    SetParameter(1, _vc->GetParameter1());
    SetParameter(2, _vc->GetParameter2());
    SetParameter(3, _vc->GetParameter3());
    SetParameter(4, _vc->GetParameter4());
    SetTextCtrlsFromSliders();
    _vcp->Refresh();
    _vcp->SetType(_vc->GetType());
    _vcp->SetTimeOffset(_vc->GetTimeOffset());
    _vcp->ClearUndo();
    ValidateWindow();
}

void ValueCurveDialog::OnSlider_TimeOffsetCmdSliderUpdated(wxScrollEvent& event) {
    int i = Slider_TimeOffset->GetValue();
    wxString s = wxString::Format("%d", i);
    if (TextCtrl_TimeOffset->GetValue() != s) {
        TextCtrl_TimeOffset->SetValue(s);
    }
    _vc->SetTimeOffset(i);
    _vcp->SetTimeOffset(i);
    UpdateHelp();
    _vcp->Refresh();
}

void ValueCurveDialog::OnTextCtrl_TimeOffsetText(wxCommandEvent& event) {
    int i = wxAtoi(TextCtrl_TimeOffset->GetValue());
    if (Slider_TimeOffset->GetValue() != i) {
        Slider_TimeOffset->SetValue(i);
    }
    _vc->SetTimeOffset(i);
    _vcp->SetTimeOffset(Slider_TimeOffset->GetValue());
    UpdateHelp();
    _vcp->Refresh();
}

void ValueCurveDialog::OnButton_FlipClick(wxCommandEvent& event) {
    _vc->Flip();
    Choice1->SetStringSelection(wxString(_vc->GetType().c_str()));
    Slider_TimeOffset->SetValue(_vc->GetTimeOffset());
    SetParameter(1, _vc->GetParameter1());
    SetParameter(2, _vc->GetParameter2());
    SetParameter(3, _vc->GetParameter3());
    SetParameter(4, _vc->GetParameter4());
    SetTextCtrlsFromSliders();
    _vcp->Refresh();
    _vcp->SetType(_vc->GetType());
    _vcp->SetTimeOffset(_vc->GetTimeOffset());
    _vcp->ClearUndo();
    ValidateWindow();
}

void ValueCurveDialog::OnChoice_TimingTrackSelect(wxCommandEvent& event) {
    _vc->SetTimingTrack(Choice_TimingTrack->GetStringSelection());
    ValidateWindow();
}

void ValueCurveDialog::OnTextCtrl_FilterLabelText(wxCommandEvent& event)
{
    _vc->SetFilterLabelText(TextCtrl_FilterLabel->GetValue().ToStdString());
    ValidateWindow();
}

void ValueCurveDialog::OnCheckBox_FilterLabelRegexClick(wxCommandEvent& event)
{
    _vc->SetFilterLabelRegex(CheckBox_FilterLabelRegex->IsChecked());
}
