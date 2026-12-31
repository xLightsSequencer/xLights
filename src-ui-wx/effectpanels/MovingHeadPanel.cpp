/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "MovingHeadPanel.h"
#include "effects/MovingHeadEffect.h"
#include "effects/EffectManager.h"
#include "MovingHeadPanels/MHPresetBitmapButton.h"
#include "MovingHeadPanels/MHPathPresetBitmapButton.h"
#include "MovingHeadPanels/MHDimmerPresetBitmapButton.h"
#include "MovingHeadPanels/MHPatternPresetBitmapButton.h"
#include "models/Model.h"
#include "models/DMX/DmxMovingHeadAdv.h"
#include "models/DMX/DmxMovingHeadComm.h"
#include "models/DMX/DmxColorAbility.h"

#include <spdlog/fmt/fmt.h>
#include "../xLightsMain.h"
#include "xLightsVersion.h"
#include "../sequencer/MainSequencer.h"
#include "render/Effect.h"
#include "render/Element.h"
#include "models/ModelGroup.h"
#include "../xLightsApp.h"
#include "shared/utils/wxUtilities.h"
#include <wx/aui/aui.h>
#include <wx/combobox.h>
#include <wx/settings.h>
#include <wx/stdpaths.h>

#include "utils/ExternalHooks.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <vector>

#include <log.h>

//(*InternalHeaders(MovingHeadPanel)
#include <wx/bitmap.h>
#include <wx/font.h>
#include <wx/image.h>
#include <wx/intl.h>
#include <wx/string.h>
//*)

//(*IdInit(MovingHeadPanel)
const wxWindowID MovingHeadPanel::ID_STATICTEXT_Fixtures = wxNewId();
const wxWindowID MovingHeadPanel::ID_BUTTON_All = wxNewId();
const wxWindowID MovingHeadPanel::ID_BUTTON_None = wxNewId();
const wxWindowID MovingHeadPanel::ID_BUTTON_Evens = wxNewId();
const wxWindowID MovingHeadPanel::ID_BUTTON_Odds = wxNewId();
const wxWindowID MovingHeadPanel::ID_BUTTON_Left = wxNewId();
const wxWindowID MovingHeadPanel::ID_BUTTON_Right = wxNewId();
const wxWindowID MovingHeadPanel::IDD_CHECKBOX_MH1 = wxNewId();
const wxWindowID MovingHeadPanel::IDD_CHECKBOX_MH2 = wxNewId();
const wxWindowID MovingHeadPanel::IDD_CHECKBOX_MH3 = wxNewId();
const wxWindowID MovingHeadPanel::IDD_CHECKBOX_MH4 = wxNewId();
const wxWindowID MovingHeadPanel::IDD_CHECKBOX_MH5 = wxNewId();
const wxWindowID MovingHeadPanel::IDD_CHECKBOX_MH6 = wxNewId();
const wxWindowID MovingHeadPanel::IDD_CHECKBOX_MH7 = wxNewId();
const wxWindowID MovingHeadPanel::IDD_CHECKBOX_MH8 = wxNewId();
const wxWindowID MovingHeadPanel::ID_STATICTEXT_Pan = wxNewId();
const wxWindowID MovingHeadPanel::ID_SLIDER_MHPan = wxNewId();
const wxWindowID MovingHeadPanel::ID_VALUECURVE_MHPan = wxNewId();
const wxWindowID MovingHeadPanel::IDD_TEXTCTRL_MHPan = wxNewId();
const wxWindowID MovingHeadPanel::ID_STATICTEXT_Tilt = wxNewId();
const wxWindowID MovingHeadPanel::ID_SLIDER_MHTilt = wxNewId();
const wxWindowID MovingHeadPanel::ID_VALUECURVE_MHTilt = wxNewId();
const wxWindowID MovingHeadPanel::IDD_TEXTCTRL_MHTilt = wxNewId();
const wxWindowID MovingHeadPanel::ID_STATICTEXT_PanOffset = wxNewId();
const wxWindowID MovingHeadPanel::ID_SLIDER_MHPanOffset = wxNewId();
const wxWindowID MovingHeadPanel::ID_VALUECURVE_MHPanOffset = wxNewId();
const wxWindowID MovingHeadPanel::IDD_TEXTCTRL_MHPanOffset = wxNewId();
const wxWindowID MovingHeadPanel::ID_STATICTEXT_TiltOffset = wxNewId();
const wxWindowID MovingHeadPanel::ID_SLIDER_MHTiltOffset = wxNewId();
const wxWindowID MovingHeadPanel::ID_VALUECURVE_MHTiltOffset = wxNewId();
const wxWindowID MovingHeadPanel::IDD_TEXTCTRL_MHTiltOffset = wxNewId();
const wxWindowID MovingHeadPanel::ID_STATICTEXT_Groupings = wxNewId();
const wxWindowID MovingHeadPanel::ID_SLIDER_MHGroupings = wxNewId();
const wxWindowID MovingHeadPanel::ID_VALUECURVE_MHGroupings = wxNewId();
const wxWindowID MovingHeadPanel::IDD_TEXTCTRL_MHGroupings = wxNewId();
const wxWindowID MovingHeadPanel::ID_STATICTEXT_MHCycles = wxNewId();
const wxWindowID MovingHeadPanel::ID_SLIDER_MHCycles = wxNewId();
const wxWindowID MovingHeadPanel::IDD_TEXTCTRL_MHCycles = wxNewId();
const wxWindowID MovingHeadPanel::ID_BUTTON_SavePreset = wxNewId();
const wxWindowID MovingHeadPanel::ID_PANEL_Position = wxNewId();
const wxWindowID MovingHeadPanel::ID_BUTTON_DimmerOn = wxNewId();
const wxWindowID MovingHeadPanel::ID_BUTTON_DimmerOff = wxNewId();
const wxWindowID MovingHeadPanel::ID_BUTTON_SaveDimmerPreset = wxNewId();
const wxWindowID MovingHeadPanel::ID_PANEL_Dimmer = wxNewId();
const wxWindowID MovingHeadPanel::ID_BUTTON_MHPathContinue = wxNewId();
const wxWindowID MovingHeadPanel::ID_BUTTON_MHPathClear = wxNewId();
const wxWindowID MovingHeadPanel::ID_BUTTON_MHPathClose = wxNewId();
const wxWindowID MovingHeadPanel::ID_TEXTCTRL_MHPathDef = wxNewId();
const wxWindowID MovingHeadPanel::ID_STATICTEXT_PathScale = wxNewId();
const wxWindowID MovingHeadPanel::ID_SLIDER_MHPathScale = wxNewId();
const wxWindowID MovingHeadPanel::ID_VALUECURVE_MHPathScale = wxNewId();
const wxWindowID MovingHeadPanel::IDD_TEXTCTRL_MHPathScale = wxNewId();
const wxWindowID MovingHeadPanel::ID_STATICTEXT_TimeOffset = wxNewId();
const wxWindowID MovingHeadPanel::ID_SLIDER_MHTimeOffset = wxNewId();
const wxWindowID MovingHeadPanel::ID_VALUECURVE_MHTimeOffset = wxNewId();
const wxWindowID MovingHeadPanel::IDD_TEXTCTRL_MHTimeOffset = wxNewId();
const wxWindowID MovingHeadPanel::ID_CHECKBOX_MHIgnorePan = wxNewId();
const wxWindowID MovingHeadPanel::ID_CHECKBOX_MHIgnoreTilt = wxNewId();
const wxWindowID MovingHeadPanel::ID_BUTTON_SavePathPreset = wxNewId();
const wxWindowID MovingHeadPanel::ID_PANEL_Pathing = wxNewId();
const wxWindowID MovingHeadPanel::ID_CHECKBOX_MHPatternEnable = wxNewId();
const wxWindowID MovingHeadPanel::ID_STATICTEXT_MHPatternShape = wxNewId();
const wxWindowID MovingHeadPanel::ID_CHOICE_MHPattern = wxNewId();
const wxWindowID MovingHeadPanel::ID_STATICTEXT_MHPatternWidth = wxNewId();
const wxWindowID MovingHeadPanel::ID_SLIDER_MHPatternWidth = wxNewId();
const wxWindowID MovingHeadPanel::IDD_TEXTCTRL_MHPatternWidth = wxNewId();
const wxWindowID MovingHeadPanel::ID_STATICTEXT_MHPatternHeight = wxNewId();
const wxWindowID MovingHeadPanel::ID_SLIDER_MHPatternHeight = wxNewId();
const wxWindowID MovingHeadPanel::IDD_TEXTCTRL_MHPatternHeight = wxNewId();
const wxWindowID MovingHeadPanel::ID_STATICTEXT_MHPatternXOffset = wxNewId();
const wxWindowID MovingHeadPanel::ID_SLIDER_MHPatternXOffset = wxNewId();
const wxWindowID MovingHeadPanel::IDD_TEXTCTRL_MHPatternXOffset = wxNewId();
const wxWindowID MovingHeadPanel::ID_STATICTEXT_MHPatternYOffset = wxNewId();
const wxWindowID MovingHeadPanel::ID_SLIDER_MHPatternYOffset = wxNewId();
const wxWindowID MovingHeadPanel::IDD_TEXTCTRL_MHPatternYOffset = wxNewId();
const wxWindowID MovingHeadPanel::ID_STATICTEXT_MHPatternRotation = wxNewId();
const wxWindowID MovingHeadPanel::ID_SLIDER_MHPatternRotation = wxNewId();
const wxWindowID MovingHeadPanel::ID_VALUECURVE_MHPatternRotation = wxNewId();
const wxWindowID MovingHeadPanel::IDD_TEXTCTRL_MHPatternRotation = wxNewId();
const wxWindowID MovingHeadPanel::ID_STATICTEXT_MHPatternStartOffset = wxNewId();
const wxWindowID MovingHeadPanel::ID_SLIDER_MHPatternStartOffset = wxNewId();
const wxWindowID MovingHeadPanel::IDD_TEXTCTRL_MHPatternStartOffset = wxNewId();
const wxWindowID MovingHeadPanel::ID_STATICTEXT_MHPatternPhaseOffset = wxNewId();
const wxWindowID MovingHeadPanel::ID_SLIDER_MHPatternPhaseOffset = wxNewId();
const wxWindowID MovingHeadPanel::IDD_TEXTCTRL_MHPatternPhaseOffset = wxNewId();
const wxWindowID MovingHeadPanel::ID_STATICTEXT_MHPatternXFreq = wxNewId();
const wxWindowID MovingHeadPanel::ID_SLIDER_MHPatternXFreq = wxNewId();
const wxWindowID MovingHeadPanel::IDD_TEXTCTRL_MHPatternXFreq = wxNewId();
const wxWindowID MovingHeadPanel::ID_STATICTEXT_MHPatternYFreq = wxNewId();
const wxWindowID MovingHeadPanel::ID_SLIDER_MHPatternYFreq = wxNewId();
const wxWindowID MovingHeadPanel::IDD_TEXTCTRL_MHPatternYFreq = wxNewId();
const wxWindowID MovingHeadPanel::ID_STATICTEXT_MHPatternXPhase = wxNewId();
const wxWindowID MovingHeadPanel::ID_SLIDER_MHPatternXPhase = wxNewId();
const wxWindowID MovingHeadPanel::IDD_TEXTCTRL_MHPatternXPhase = wxNewId();
const wxWindowID MovingHeadPanel::ID_STATICTEXT_MHPatternYPhase = wxNewId();
const wxWindowID MovingHeadPanel::ID_SLIDER_MHPatternYPhase = wxNewId();
const wxWindowID MovingHeadPanel::IDD_TEXTCTRL_MHPatternYPhase = wxNewId();
const wxWindowID MovingHeadPanel::ID_BUTTON_SavePatternPreset = wxNewId();
const wxWindowID MovingHeadPanel::ID_PANEL_Pattern = wxNewId();
const wxWindowID MovingHeadPanel::ID_PANEL_Color = wxNewId();
const wxWindowID MovingHeadPanel::ID_CHECKBOX_AUTO_SHUTTER = wxNewId();
const wxWindowID MovingHeadPanel::ID_CHECKBOX_MHShutterEnable = wxNewId();
const wxWindowID MovingHeadPanel::ID_PANEL_ColorWheel = wxNewId();
const wxWindowID MovingHeadPanel::ID_NOTEBOOK2 = wxNewId();
const wxWindowID MovingHeadPanel::ID_PANEL_Control = wxNewId();
const wxWindowID MovingHeadPanel::ID_CHECKBOX_MHLinkToNext = wxNewId();
const wxWindowID MovingHeadPanel::ID_STATICTEXT_MHLinkPreview = wxNewId();
const wxWindowID MovingHeadPanel::ID_PANEL_Link = wxNewId();
const wxWindowID MovingHeadPanel::IDD_TEXTCTRL_Status = wxNewId();
const wxWindowID MovingHeadPanel::ID_BUTTON_ResetToDefault = wxNewId();
const wxWindowID MovingHeadPanel::ID_PANEL1 = wxNewId();
const wxWindowID MovingHeadPanel::ID_NOTEBOOK1 = wxNewId();
const wxWindowID MovingHeadPanel::ID_TEXTCTRL_MH1_Settings = wxNewId();
const wxWindowID MovingHeadPanel::ID_TEXTCTRL_MH2_Settings = wxNewId();
const wxWindowID MovingHeadPanel::ID_TEXTCTRL_MH3_Settings = wxNewId();
const wxWindowID MovingHeadPanel::ID_TEXTCTRL_MH4_Settings = wxNewId();
const wxWindowID MovingHeadPanel::ID_TEXTCTRL_MH5_Settings = wxNewId();
const wxWindowID MovingHeadPanel::ID_TEXTCTRL_MH6_Settings = wxNewId();
const wxWindowID MovingHeadPanel::ID_TEXTCTRL_MH7_Settings = wxNewId();
const wxWindowID MovingHeadPanel::ID_TEXTCTRL_MH8_Settings = wxNewId();
//*)

BEGIN_EVENT_TABLE(MovingHeadPanel,wxPanel)
	//(*EventTable(MovingHeadPanel)
	//*)
END_EVENT_TABLE()

MovingHeadPanel::MovingHeadPanel(wxWindow* parent) : xlEffectPanel()
{
    //(*Initialize(MovingHeadPanel)
    BulkEditTextCtrl* TextCtrl_MHGroupings;
    BulkEditTextCtrlF1* TextCtrl_MHCycles;
    BulkEditTextCtrlF1* TextCtrl_MHPan;
    BulkEditTextCtrlF1* TextCtrl_MHPanOffset;
    BulkEditTextCtrlF1* TextCtrl_MHTilt;
    BulkEditTextCtrlF1* TextCtrl_MHTiltOffset;
    wxFlexGridSizer* FlexGridSizer1;
    wxFlexGridSizer* FlexGridSizer2;
    wxFlexGridSizer* FlexGridSizer3;
    wxFlexGridSizer* FlexGridSizer4;
    wxFlexGridSizer* FlexGridSizerColorMain;
    wxFlexGridSizer* FlexGridSizerColorSliders;
    wxFlexGridSizer* FlexGridSizerColorWheelMain;
    wxFlexGridSizer* FlexGridSizerColorWheelSliders;
    wxFlexGridSizer* FlexGridSizerControl;
    wxFlexGridSizer* FlexGridSizerCycles;
    wxFlexGridSizer* FlexGridSizerDimmer;
    wxFlexGridSizer* FlexGridSizerFixtures;
    wxFlexGridSizer* FlexGridSizerFixturesLabel;
    wxFlexGridSizer* FlexGridSizerFixturesSelection;
    wxFlexGridSizer* FlexGridSizerIgnoreBoxes;
    wxFlexGridSizer* FlexGridSizerPositionPan;
    wxFlexGridSizer* FlexGridSizerPositionTilt;
    wxFlexGridSizer* FlexGridSizer_Groupings;
    wxFlexGridSizer* FlexGridSizer_PanOffset;
    wxFlexGridSizer* FlexGridSizer_PathButtons;
    wxFlexGridSizer* FlexGridSizer_PathControls;
    wxFlexGridSizer* FlexGridSizer_Positions;
    wxFlexGridSizer* FlexGridSizer_TiltOffset;

    Create(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("wxID_ANY"));
    FlexGridSizer_Main = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizer_Main->AddGrowableCol(0);
    FlexGridSizer_Main->AddGrowableRow(1);
    FlexGridSizerFixtures = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizerFixtures->AddGrowableCol(0);
    FlexGridSizerFixturesLabel = new wxFlexGridSizer(0, 3, 0, 0);
    StaticTextFixtures = new wxStaticText(this, ID_STATICTEXT_Fixtures, _("Fixtures"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_Fixtures"));
    wxFont StaticTextFixturesFont(12,wxFONTFAMILY_SWISS,wxFONTSTYLE_NORMAL,wxFONTWEIGHT_NORMAL,false,_T("Arial"),wxFONTENCODING_DEFAULT);
    StaticTextFixtures->SetFont(StaticTextFixturesFont);
    FlexGridSizerFixturesLabel->Add(StaticTextFixtures, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer2 = new wxFlexGridSizer(0, 6, 0, 0);
    Button_All = new wxButton(this, ID_BUTTON_All, _("All"), wxDefaultPosition, wxDLG_UNIT(this,wxSize(25,-1)), 0, wxDefaultValidator, _T("ID_BUTTON_All"));
    FlexGridSizer2->Add(Button_All, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    Button_None = new wxButton(this, ID_BUTTON_None, _("None"), wxDefaultPosition, wxDLG_UNIT(this,wxSize(25,-1)), 0, wxDefaultValidator, _T("ID_BUTTON_None"));
    FlexGridSizer2->Add(Button_None, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    Button_Evens = new wxButton(this, ID_BUTTON_Evens, _("Evens"), wxDefaultPosition, wxDLG_UNIT(this,wxSize(25,-1)), 0, wxDefaultValidator, _T("ID_BUTTON_Evens"));
    FlexGridSizer2->Add(Button_Evens, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    Button_Odds = new wxButton(this, ID_BUTTON_Odds, _("Odds"), wxDefaultPosition, wxDLG_UNIT(this,wxSize(25,-1)), 0, wxDefaultValidator, _T("ID_BUTTON_Odds"));
    FlexGridSizer2->Add(Button_Odds, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    Button_Left = new wxButton(this, ID_BUTTON_Left, _("Left"), wxDefaultPosition, wxDLG_UNIT(this,wxSize(25,-1)), 0, wxDefaultValidator, _T("ID_BUTTON_Left"));
    FlexGridSizer2->Add(Button_Left, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    Button_Right = new wxButton(this, ID_BUTTON_Right, _("Right"), wxDefaultPosition, wxDLG_UNIT(this,wxSize(25,-1)), 0, wxDefaultValidator, _T("ID_BUTTON_Right"));
    FlexGridSizer2->Add(Button_Right, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizerFixturesLabel->Add(FlexGridSizer2, 1, wxBOTTOM|wxLEFT|wxRIGHT|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizerFixtures->Add(FlexGridSizerFixturesLabel, 1, wxLEFT|wxRIGHT|wxEXPAND, 5);
    FlexGridSizerFixturesSelection = new wxFlexGridSizer(0, 8, 0, 0);
    CheckBox_MH1 = new wxCheckBox(this, IDD_CHECKBOX_MH1, _("1"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("IDD_CHECKBOX_MH1"));
    CheckBox_MH1->SetValue(false);
    FlexGridSizerFixturesSelection->Add(CheckBox_MH1, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    CheckBox_MH2 = new wxCheckBox(this, IDD_CHECKBOX_MH2, _("2"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("IDD_CHECKBOX_MH2"));
    CheckBox_MH2->SetValue(false);
    FlexGridSizerFixturesSelection->Add(CheckBox_MH2, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    CheckBox_MH3 = new wxCheckBox(this, IDD_CHECKBOX_MH3, _("3"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("IDD_CHECKBOX_MH3"));
    CheckBox_MH3->SetValue(false);
    FlexGridSizerFixturesSelection->Add(CheckBox_MH3, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    CheckBox_MH4 = new wxCheckBox(this, IDD_CHECKBOX_MH4, _("4"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("IDD_CHECKBOX_MH4"));
    CheckBox_MH4->SetValue(false);
    FlexGridSizerFixturesSelection->Add(CheckBox_MH4, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    CheckBox_MH5 = new wxCheckBox(this, IDD_CHECKBOX_MH5, _("5"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("IDD_CHECKBOX_MH5"));
    CheckBox_MH5->SetValue(false);
    FlexGridSizerFixturesSelection->Add(CheckBox_MH5, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    CheckBox_MH6 = new wxCheckBox(this, IDD_CHECKBOX_MH6, _("6"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("IDD_CHECKBOX_MH6"));
    CheckBox_MH6->SetValue(false);
    FlexGridSizerFixturesSelection->Add(CheckBox_MH6, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    CheckBox_MH7 = new wxCheckBox(this, IDD_CHECKBOX_MH7, _("7"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("IDD_CHECKBOX_MH7"));
    CheckBox_MH7->SetValue(false);
    FlexGridSizerFixturesSelection->Add(CheckBox_MH7, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    CheckBox_MH8 = new wxCheckBox(this, IDD_CHECKBOX_MH8, _("8"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("IDD_CHECKBOX_MH8"));
    CheckBox_MH8->SetValue(false);
    FlexGridSizerFixturesSelection->Add(CheckBox_MH8, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizerFixtures->Add(FlexGridSizerFixturesSelection, 1, wxBOTTOM|wxLEFT|wxRIGHT|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer_Main->Add(FlexGridSizerFixtures, 1, wxTOP|wxLEFT|wxRIGHT|wxEXPAND, 5);
    Notebook1 = new wxNotebook(this, ID_NOTEBOOK1, wxDefaultPosition, wxDefaultSize, 0, _T("ID_NOTEBOOK1"));
    PanelPosition = new wxScrolledWindow(Notebook1, ID_PANEL_Position, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL|wxVSCROLL, _T("ID_PANEL_Position"));
    PanelPosition->SetScrollRate(0, 10);
    FlexGridSizerPosition = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizerPosition->AddGrowableCol(0);
    FlexGridSizerPositionCanvas = new wxFlexGridSizer(1, 1, 0, 0);
    FlexGridSizerPositionCanvas->AddGrowableCol(0);
    FlexGridSizerPositionCanvas->AddGrowableRow(0);
    FlexGridSizerPosition->Add(FlexGridSizerPositionCanvas, 1, wxBOTTOM|wxLEFT|wxRIGHT|wxEXPAND, 5);
    FlexGridSizerPositionPan = new wxFlexGridSizer(0, 4, 0, 0);
    FlexGridSizerPositionPan->AddGrowableCol(1);
    Label_Pan = new wxStaticText(PanelPosition, ID_STATICTEXT_Pan, _("Pan (deg):"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_Pan"));
    FlexGridSizerPositionPan->Add(Label_Pan, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 2);
    Slider_MHPan = new BulkEditSliderF1(PanelPosition, ID_SLIDER_MHPan, 0, -1800, 1800, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_MHPan"));
    FlexGridSizerPositionPan->Add(Slider_MHPan, 1, wxALL|wxEXPAND, 2);
    ValueCurve_MHPan = new BulkEditValueCurveButton(PanelPosition, ID_VALUECURVE_MHPan, GetValueCurveNotSelectedBitmap(), wxDefaultPosition, wxDefaultSize, wxBU_AUTODRAW|wxBORDER_NONE, wxDefaultValidator, _T("ID_VALUECURVE_MHPan"));
    FlexGridSizerPositionPan->Add(ValueCurve_MHPan, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
    TextCtrl_MHPan = new BulkEditTextCtrlF1(PanelPosition, IDD_TEXTCTRL_MHPan, _("0"), wxDefaultPosition, wxDLG_UNIT(PanelPosition,wxSize(25,-1)), wxTE_PROCESS_ENTER, wxDefaultValidator, _T("IDD_TEXTCTRL_MHPan"));
    FlexGridSizerPositionPan->Add(TextCtrl_MHPan, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 2);
    FlexGridSizerPosition->Add(FlexGridSizerPositionPan, 1, wxBOTTOM|wxLEFT|wxRIGHT|wxEXPAND, 5);
    FlexGridSizerPositionTilt = new wxFlexGridSizer(0, 4, 0, 0);
    FlexGridSizerPositionTilt->AddGrowableCol(1);
    Label_Tilt = new wxStaticText(PanelPosition, ID_STATICTEXT_Tilt, _("Tilt (deg): "), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_Tilt"));
    FlexGridSizerPositionTilt->Add(Label_Tilt, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 2);
    Slider_MHTilt = new BulkEditSliderF1(PanelPosition, ID_SLIDER_MHTilt, 0, -1800, 1800, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_MHTilt"));
    FlexGridSizerPositionTilt->Add(Slider_MHTilt, 1, wxALL|wxEXPAND, 2);
    ValueCurve_MHTilt = new BulkEditValueCurveButton(PanelPosition, ID_VALUECURVE_MHTilt, GetValueCurveNotSelectedBitmap(), wxDefaultPosition, wxDefaultSize, wxBU_AUTODRAW|wxBORDER_NONE, wxDefaultValidator, _T("ID_VALUECURVE_MHTilt"));
    FlexGridSizerPositionTilt->Add(ValueCurve_MHTilt, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
    TextCtrl_MHTilt = new BulkEditTextCtrlF1(PanelPosition, IDD_TEXTCTRL_MHTilt, _("0"), wxDefaultPosition, wxDLG_UNIT(PanelPosition,wxSize(25,-1)), wxTE_PROCESS_ENTER, wxDefaultValidator, _T("IDD_TEXTCTRL_MHTilt"));
    FlexGridSizerPositionTilt->Add(TextCtrl_MHTilt, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 2);
    FlexGridSizerPosition->Add(FlexGridSizerPositionTilt, 1, wxBOTTOM|wxLEFT|wxRIGHT|wxEXPAND, 5);
    FlexGridSizer_PanOffset = new wxFlexGridSizer(0, 4, 0, 0);
    FlexGridSizer_PanOffset->AddGrowableCol(1);
    Label_PanOffset = new wxStaticText(PanelPosition, ID_STATICTEXT_PanOffset, _("Fan Pan:  "), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_PanOffset"));
    FlexGridSizer_PanOffset->Add(Label_PanOffset, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 2);
    Slider_MHPanOffset = new BulkEditSliderF1(PanelPosition, ID_SLIDER_MHPanOffset, 0, -1800, 1800, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_MHPanOffset"));
    FlexGridSizer_PanOffset->Add(Slider_MHPanOffset, 1, wxALL|wxEXPAND, 2);
    ValueCurve_MHPanOffset = new BulkEditValueCurveButton(PanelPosition, ID_VALUECURVE_MHPanOffset, GetValueCurveNotSelectedBitmap(), wxDefaultPosition, wxDefaultSize, wxBU_AUTODRAW|wxBORDER_NONE, wxDefaultValidator, _T("ID_VALUECURVE_MHPanOffset"));
    FlexGridSizer_PanOffset->Add(ValueCurve_MHPanOffset, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
    TextCtrl_MHPanOffset = new BulkEditTextCtrlF1(PanelPosition, IDD_TEXTCTRL_MHPanOffset, _("0"), wxDefaultPosition, wxDLG_UNIT(PanelPosition,wxSize(25,-1)), wxTE_PROCESS_ENTER, wxDefaultValidator, _T("IDD_TEXTCTRL_MHPanOffset"));
    FlexGridSizer_PanOffset->Add(TextCtrl_MHPanOffset, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 2);
    FlexGridSizerPosition->Add(FlexGridSizer_PanOffset, 1, wxBOTTOM|wxLEFT|wxRIGHT|wxEXPAND, 5);
    FlexGridSizer_TiltOffset = new wxFlexGridSizer(0, 4, 0, 0);
    FlexGridSizer_TiltOffset->AddGrowableCol(1);
    Label_TiltOffset = new wxStaticText(PanelPosition, ID_STATICTEXT_TiltOffset, _("Fan Tilt:   "), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_TiltOffset"));
    FlexGridSizer_TiltOffset->Add(Label_TiltOffset, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 2);
    Slider_MHTiltOffset = new BulkEditSliderF1(PanelPosition, ID_SLIDER_MHTiltOffset, 0, -1800, 1800, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_MHTiltOffset"));
    FlexGridSizer_TiltOffset->Add(Slider_MHTiltOffset, 1, wxALL|wxEXPAND, 2);
    ValueCurve_MHTiltOffset = new BulkEditValueCurveButton(PanelPosition, ID_VALUECURVE_MHTiltOffset, GetValueCurveNotSelectedBitmap(), wxDefaultPosition, wxDefaultSize, wxBU_AUTODRAW|wxBORDER_NONE, wxDefaultValidator, _T("ID_VALUECURVE_MHTiltOffset"));
    FlexGridSizer_TiltOffset->Add(ValueCurve_MHTiltOffset, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
    TextCtrl_MHTiltOffset = new BulkEditTextCtrlF1(PanelPosition, IDD_TEXTCTRL_MHTiltOffset, _("0"), wxDefaultPosition, wxDLG_UNIT(PanelPosition,wxSize(25,-1)), wxTE_PROCESS_ENTER, wxDefaultValidator, _T("IDD_TEXTCTRL_MHTiltOffset"));
    FlexGridSizer_TiltOffset->Add(TextCtrl_MHTiltOffset, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 2);
    FlexGridSizerPosition->Add(FlexGridSizer_TiltOffset, 1, wxBOTTOM|wxLEFT|wxRIGHT|wxEXPAND, 5);
    FlexGridSizer_Groupings = new wxFlexGridSizer(0, 4, 0, 0);
    FlexGridSizer_Groupings->AddGrowableCol(1);
    StaticText_Groupings = new wxStaticText(PanelPosition, ID_STATICTEXT_Groupings, _("Groupings:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_Groupings"));
    FlexGridSizer_Groupings->Add(StaticText_Groupings, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 2);
    Slider_MHGroupings = new BulkEditSlider(PanelPosition, ID_SLIDER_MHGroupings, 1, 1, 6, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_MHGroupings"));
    FlexGridSizer_Groupings->Add(Slider_MHGroupings, 1, wxALL|wxEXPAND, 2);
    ValueCurve_MHGroupings = new BulkEditValueCurveButton(PanelPosition, ID_VALUECURVE_MHGroupings, GetValueCurveNotSelectedBitmap(), wxDefaultPosition, wxDefaultSize, wxBU_AUTODRAW|wxBORDER_NONE, wxDefaultValidator, _T("ID_VALUECURVE_MHGroupings"));
    FlexGridSizer_Groupings->Add(ValueCurve_MHGroupings, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
    TextCtrl_MHGroupings = new BulkEditTextCtrl(PanelPosition, IDD_TEXTCTRL_MHGroupings, _("1"), wxDefaultPosition, wxDLG_UNIT(PanelPosition,wxSize(25,-1)), wxTE_PROCESS_ENTER, wxDefaultValidator, _T("IDD_TEXTCTRL_MHGroupings"));
    FlexGridSizer_Groupings->Add(TextCtrl_MHGroupings, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 2);
    FlexGridSizerPosition->Add(FlexGridSizer_Groupings, 1, wxBOTTOM|wxLEFT|wxRIGHT|wxEXPAND, 5);
    FlexGridSizerCycles = new wxFlexGridSizer(0, 4, 0, 0);
    FlexGridSizerCycles->AddGrowableCol(1);
    StaticText_MHCycles = new wxStaticText(PanelPosition, ID_STATICTEXT_MHCycles, _("Cycles:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_MHCycles"));
    FlexGridSizerCycles->Add(StaticText_MHCycles, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 2);
    Slider_MHCycles = new BulkEditSliderF1(PanelPosition, ID_SLIDER_MHCycles, 1, 0, 100, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_MHCycles"));
    FlexGridSizerCycles->Add(Slider_MHCycles, 1, wxALL|wxEXPAND, 2);
    FlexGridSizerCycles->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
    TextCtrl_MHCycles = new BulkEditTextCtrlF1(PanelPosition, IDD_TEXTCTRL_MHCycles, _("1"), wxDefaultPosition, wxDLG_UNIT(PanelPosition,wxSize(25,-1)), wxTE_PROCESS_ENTER, wxDefaultValidator, _T("IDD_TEXTCTRL_MHCycles"));
    FlexGridSizerCycles->Add(TextCtrl_MHCycles, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 2);
    FlexGridSizerPosition->Add(FlexGridSizerCycles, 1, wxBOTTOM|wxLEFT|wxRIGHT|wxEXPAND, 5);
    ButtonSavePreset = new wxButton(PanelPosition, ID_BUTTON_SavePreset, _("Save Preset"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_SavePreset"));
    FlexGridSizerPosition->Add(ButtonSavePreset, 1, wxALIGN_TOP|wxALIGN_CENTER_HORIZONTAL, 5);
    FlexGridSizerPresets = new wxWrapSizer(wxHORIZONTAL, 0);
    FlexGridSizerPosition->Add(FlexGridSizerPresets, 1, wxALL|wxEXPAND, 5);
    PanelPosition->SetSizer(FlexGridSizerPosition);
    PanelPosition->FitInside();
    PanelDimmer = new wxScrolledWindow(Notebook1, ID_PANEL_Dimmer, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL|wxVSCROLL, _T("ID_PANEL_Dimmer"));
    PanelDimmer->SetScrollRate(0, 10);
    FlexGridSizerDimmer = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizerDimmer->AddGrowableCol(0);
    FlexGridSizerDimmerCanvas = new wxFlexGridSizer(1, 1, 0, 0);
    FlexGridSizerDimmerCanvas->AddGrowableCol(0);
    FlexGridSizerDimmerCanvas->AddGrowableRow(0);
    FlexGridSizerDimmer->Add(FlexGridSizerDimmerCanvas, 1, wxTOP|wxLEFT|wxRIGHT|wxEXPAND, 5);
    FlexGridSizer3 = new wxFlexGridSizer(0, 4, 0, 0);
    ButtonDimmerOn = new wxButton(PanelDimmer, ID_BUTTON_DimmerOn, _("On"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_DimmerOn"));
    FlexGridSizer3->Add(ButtonDimmerOn, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    ButtonDimmerOff = new wxButton(PanelDimmer, ID_BUTTON_DimmerOff, _("Off"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_DimmerOff"));
    FlexGridSizer3->Add(ButtonDimmerOff, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizerDimmer->Add(FlexGridSizer3, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    ButtonSaveDimmerPreset = new wxButton(PanelDimmer, ID_BUTTON_SaveDimmerPreset, _("Save Preset"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_SaveDimmerPreset"));
    FlexGridSizerDimmer->Add(ButtonSaveDimmerPreset, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizerDimmerPresets = new wxWrapSizer(wxHORIZONTAL, 0);
    FlexGridSizerDimmer->Add(FlexGridSizerDimmerPresets, 1, wxALL|wxEXPAND, 5);
    PanelDimmer->SetSizer(FlexGridSizerDimmer);
    PanelDimmer->FitInside();
    PanelPathing = new wxScrolledWindow(Notebook1, ID_PANEL_Pathing, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL|wxVSCROLL, _T("ID_PANEL_Pathing"));
    PanelPathing->SetScrollRate(0, 10);
    FlexGridSizerPathing = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizerPathing->AddGrowableCol(0);
    FlexGridSizerPathCanvas = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizerPathCanvas->AddGrowableCol(0);
    FlexGridSizerPathCanvas->AddGrowableRow(0);
    FlexGridSizerPathing->Add(FlexGridSizerPathCanvas, 1, wxALL|wxEXPAND, 0);
    FlexGridSizer_PathButtons = new wxFlexGridSizer(0, 4, 0, 0);
    Button_MHPathContinue = new wxButton(PanelPathing, ID_BUTTON_MHPathContinue, _("Continue"), wxDefaultPosition, wxDLG_UNIT(PanelPathing,wxSize(36,-1)), 0, wxDefaultValidator, _T("ID_BUTTON_MHPathContinue"));
    FlexGridSizer_PathButtons->Add(Button_MHPathContinue, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    Button_MHPathClear = new wxButton(PanelPathing, ID_BUTTON_MHPathClear, _("Clear"), wxDefaultPosition, wxDLG_UNIT(PanelPathing,wxSize(36,-1)), 0, wxDefaultValidator, _T("ID_BUTTON_MHPathClear"));
    FlexGridSizer_PathButtons->Add(Button_MHPathClear, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    Button_MHPathClose = new wxButton(PanelPathing, ID_BUTTON_MHPathClose, _("Close"), wxDefaultPosition, wxDLG_UNIT(PanelPathing,wxSize(36,-1)), 0, wxDefaultValidator, _T("ID_BUTTON_MHPathClose"));
    FlexGridSizer_PathButtons->Add(Button_MHPathClose, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    TextCtrl_MHPathDef = new wxTextCtrl(PanelPathing, ID_TEXTCTRL_MHPathDef, wxEmptyString, wxDefaultPosition, wxSize(20,-1), 0, wxDefaultValidator, _T("ID_TEXTCTRL_MHPathDef"));
    TextCtrl_MHPathDef->Hide();
    FlexGridSizer_PathButtons->Add(TextCtrl_MHPathDef, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizerPathing->Add(FlexGridSizer_PathButtons, 1, wxALL|wxEXPAND, 0);
    FlexGridSizer4 = new wxFlexGridSizer(0, 4, 0, 0);
    FlexGridSizer4->AddGrowableCol(1);
    Label_PathScale = new wxStaticText(PanelPathing, ID_STATICTEXT_PathScale, _("Scale:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_PathScale"));
    FlexGridSizer4->Add(Label_PathScale, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 2);
    Slider_MHPathScale = new BulkEditSliderF1(PanelPathing, ID_SLIDER_MHPathScale, 0, -100, 100, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_MHPathScale"));
    FlexGridSizer4->Add(Slider_MHPathScale, 1, wxALL|wxEXPAND, 2);
    ValueCurve_MHPathScale = new BulkEditValueCurveButton(PanelPathing, ID_VALUECURVE_MHPathScale, GetValueCurveNotSelectedBitmap(), wxDefaultPosition, wxDefaultSize, wxBU_AUTODRAW|wxBORDER_NONE, wxDefaultValidator, _T("ID_VALUECURVE_MHPathScale"));
    FlexGridSizer4->Add(ValueCurve_MHPathScale, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
    TextCtrl_MHPathScale = new BulkEditTextCtrlF1(PanelPathing, IDD_TEXTCTRL_MHPathScale, _("0"), wxDefaultPosition, wxDLG_UNIT(PanelPathing,wxSize(25,-1)), wxTE_PROCESS_ENTER, wxDefaultValidator, _T("IDD_TEXTCTRL_MHPathScale"));
    FlexGridSizer4->Add(TextCtrl_MHPathScale, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 2);
    FlexGridSizerPathing->Add(FlexGridSizer4, 1, wxBOTTOM|wxLEFT|wxRIGHT|wxEXPAND, 5);
    FlexGridSizer_PathControls = new wxFlexGridSizer(0, 4, 0, 0);
    FlexGridSizer_PathControls->AddGrowableCol(1);
    Label_TimeOffset = new wxStaticText(PanelPathing, ID_STATICTEXT_TimeOffset, _("Time Offset:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_TimeOffset"));
    FlexGridSizer_PathControls->Add(Label_TimeOffset, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 2);
    Slider_MHTimeOffset = new BulkEditSliderF1(PanelPathing, ID_SLIDER_MHTimeOffset, 0, -1000, 1000, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_MHTimeOffset"));
    FlexGridSizer_PathControls->Add(Slider_MHTimeOffset, 1, wxALL|wxEXPAND, 2);
    ValueCurve_MHTimeOffset = new BulkEditValueCurveButton(PanelPathing, ID_VALUECURVE_MHTimeOffset, GetValueCurveNotSelectedBitmap(), wxDefaultPosition, wxDefaultSize, wxBU_AUTODRAW|wxBORDER_NONE, wxDefaultValidator, _T("ID_VALUECURVE_MHTimeOffset"));
    FlexGridSizer_PathControls->Add(ValueCurve_MHTimeOffset, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
    TextCtrl_MHTimeOffset = new BulkEditTextCtrlF1(PanelPathing, IDD_TEXTCTRL_MHTimeOffset, _("0"), wxDefaultPosition, wxDLG_UNIT(PanelPathing,wxSize(25,-1)), wxTE_PROCESS_ENTER, wxDefaultValidator, _T("IDD_TEXTCTRL_MHTimeOffset"));
    FlexGridSizer_PathControls->Add(TextCtrl_MHTimeOffset, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 2);
    FlexGridSizerPathing->Add(FlexGridSizer_PathControls, 1, wxALL|wxEXPAND, 5);
    FlexGridSizerIgnoreBoxes = new wxFlexGridSizer(0, 3, 0, 0);
    CheckBox_MHIgnorePan = new BulkEditCheckBox(PanelPathing, ID_CHECKBOX_MHIgnorePan, _("Ignore Pan"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX_MHIgnorePan"));
    CheckBox_MHIgnorePan->SetValue(false);
    FlexGridSizerIgnoreBoxes->Add(CheckBox_MHIgnorePan, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    CheckBox_MHIgnoreTilt = new BulkEditCheckBox(PanelPathing, ID_CHECKBOX_MHIgnoreTilt, _("Ignore Tilt"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX_MHIgnoreTilt"));
    CheckBox_MHIgnoreTilt->SetValue(false);
    FlexGridSizerIgnoreBoxes->Add(CheckBox_MHIgnoreTilt, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizerPathing->Add(FlexGridSizerIgnoreBoxes, 1, wxBOTTOM|wxLEFT|wxRIGHT|wxEXPAND, 5);
    ButtonSavePathPreset = new wxButton(PanelPathing, ID_BUTTON_SavePathPreset, _("Save Preset"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_SavePathPreset"));
    FlexGridSizerPathing->Add(ButtonSavePathPreset, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizerPathPresets = new wxWrapSizer(wxHORIZONTAL, 0);
    FlexGridSizerPathing->Add(FlexGridSizerPathPresets, 1, wxALL|wxEXPAND, 5);
    PanelPathing->SetSizer(FlexGridSizerPathing);
    PanelPathing->FitInside();
    PanelPattern = new wxScrolledWindow(Notebook1, ID_PANEL_Pattern, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL|wxVSCROLL, _T("ID_PANEL_Pattern"));
    PanelPattern->SetScrollRate(0, 10);
    FlexGridSizerPattern = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizerPattern->AddGrowableCol(0);
    CheckBox_MHPatternEnable = new wxCheckBox(PanelPattern, ID_CHECKBOX_MHPatternEnable, _("Enable Pattern"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX_MHPatternEnable"));
    CheckBox_MHPatternEnable->SetValue(false);
    FlexGridSizerPattern->Add(CheckBox_MHPatternEnable, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizerPatternShape = new wxFlexGridSizer(0, 2, 0, 0);
    FlexGridSizerPatternShape->AddGrowableCol(1);
    StaticText_MHPatternShape = new wxStaticText(PanelPattern, ID_STATICTEXT_MHPatternShape, _("Shape:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_MHPatternShape"));
    FlexGridSizerPatternShape->Add(StaticText_MHPatternShape, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 2);
    Choice_MHPattern = new wxChoice(PanelPattern, ID_CHOICE_MHPattern, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE_MHPattern"));
    Choice_MHPattern->SetSelection( Choice_MHPattern->Append(_("Circle")) );
    Choice_MHPattern->Append(_("Eight"));
    Choice_MHPattern->Append(_("Line"));
    Choice_MHPattern->Append(_("Line2"));
    Choice_MHPattern->Append(_("Diamond"));
    Choice_MHPattern->Append(_("Square"));
    Choice_MHPattern->Append(_("SquareChoppy"));
    Choice_MHPattern->Append(_("SquareTrue"));
    Choice_MHPattern->Append(_("Leaf"));
    Choice_MHPattern->Append(_("Lissajous"));
    FlexGridSizerPatternShape->Add(Choice_MHPattern, 1, wxALL|wxEXPAND, 2);
    FlexGridSizerPattern->Add(FlexGridSizerPatternShape, 1, wxBOTTOM|wxLEFT|wxRIGHT|wxEXPAND, 5);
    FlexGridSizer_PatternWidth = new wxFlexGridSizer(0, 4, 0, 0);
    FlexGridSizer_PatternWidth->AddGrowableCol(1);
    StaticText_MHPatternWidth = new wxStaticText(PanelPattern, ID_STATICTEXT_MHPatternWidth, _("Pan Size:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_MHPatternWidth"));
    FlexGridSizer_PatternWidth->Add(StaticText_MHPatternWidth, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 2);
    Slider_MHPatternWidth = new BulkEditSlider(PanelPattern, ID_SLIDER_MHPatternWidth, 90, 0, 180, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_MHPatternWidth"));
    FlexGridSizer_PatternWidth->Add(Slider_MHPatternWidth, 1, wxALL|wxEXPAND, 2);
    FlexGridSizer_PatternWidth->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
    TextCtrl_MHPatternWidth = new BulkEditTextCtrl(PanelPattern, IDD_TEXTCTRL_MHPatternWidth, _("90"), wxDefaultPosition, wxDLG_UNIT(PanelPattern,wxSize(25,-1)), wxTE_PROCESS_ENTER, wxDefaultValidator, _T("IDD_TEXTCTRL_MHPatternWidth"));
    FlexGridSizer_PatternWidth->Add(TextCtrl_MHPatternWidth, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 2);
    FlexGridSizerPattern->Add(FlexGridSizer_PatternWidth, 1, wxBOTTOM|wxLEFT|wxRIGHT|wxEXPAND, 2);
    FlexGridSizer_PatternHeight = new wxFlexGridSizer(0, 4, 0, 0);
    FlexGridSizer_PatternHeight->AddGrowableCol(1);
    StaticText_MHPatternHeight = new wxStaticText(PanelPattern, ID_STATICTEXT_MHPatternHeight, _("Tilt Size:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_MHPatternHeight"));
    FlexGridSizer_PatternHeight->Add(StaticText_MHPatternHeight, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 2);
    Slider_MHPatternHeight = new BulkEditSlider(PanelPattern, ID_SLIDER_MHPatternHeight, 45, 0, 180, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_MHPatternHeight"));
    FlexGridSizer_PatternHeight->Add(Slider_MHPatternHeight, 1, wxALL|wxEXPAND, 2);
    FlexGridSizer_PatternHeight->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
    TextCtrl_MHPatternHeight = new BulkEditTextCtrl(PanelPattern, IDD_TEXTCTRL_MHPatternHeight, _("45"), wxDefaultPosition, wxDLG_UNIT(PanelPattern,wxSize(25,-1)), wxTE_PROCESS_ENTER, wxDefaultValidator, _T("IDD_TEXTCTRL_MHPatternHeight"));
    FlexGridSizer_PatternHeight->Add(TextCtrl_MHPatternHeight, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 2);
    FlexGridSizerPattern->Add(FlexGridSizer_PatternHeight, 1, wxBOTTOM|wxLEFT|wxRIGHT|wxEXPAND, 2);
    FlexGridSizer_PatternXOffset = new wxFlexGridSizer(0, 4, 0, 0);
    FlexGridSizer_PatternXOffset->AddGrowableCol(1);
    StaticText_MHPatternXOffset = new wxStaticText(PanelPattern, ID_STATICTEXT_MHPatternXOffset, _("Pan Center:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_MHPatternXOffset"));
    FlexGridSizer_PatternXOffset->Add(StaticText_MHPatternXOffset, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 2);
    Slider_MHPatternXOffset = new BulkEditSlider(PanelPattern, ID_SLIDER_MHPatternXOffset, 0, -180, 180, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_MHPatternXOffset"));
    FlexGridSizer_PatternXOffset->Add(Slider_MHPatternXOffset, 1, wxALL|wxEXPAND, 2);
    FlexGridSizer_PatternXOffset->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
    TextCtrl_MHPatternXOffset = new BulkEditTextCtrl(PanelPattern, IDD_TEXTCTRL_MHPatternXOffset, _("0"), wxDefaultPosition, wxDLG_UNIT(PanelPattern,wxSize(25,-1)), wxTE_PROCESS_ENTER, wxDefaultValidator, _T("IDD_TEXTCTRL_MHPatternXOffset"));
    FlexGridSizer_PatternXOffset->Add(TextCtrl_MHPatternXOffset, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 2);
    FlexGridSizerPattern->Add(FlexGridSizer_PatternXOffset, 1, wxBOTTOM|wxLEFT|wxRIGHT|wxEXPAND, 2);
    FlexGridSizer_PatternYOffset = new wxFlexGridSizer(0, 4, 0, 0);
    FlexGridSizer_PatternYOffset->AddGrowableCol(1);
    StaticText_MHPatternYOffset = new wxStaticText(PanelPattern, ID_STATICTEXT_MHPatternYOffset, _("Tilt Center:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_MHPatternYOffset"));
    FlexGridSizer_PatternYOffset->Add(StaticText_MHPatternYOffset, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 2);
    Slider_MHPatternYOffset = new BulkEditSlider(PanelPattern, ID_SLIDER_MHPatternYOffset, 0, -180, 180, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_MHPatternYOffset"));
    FlexGridSizer_PatternYOffset->Add(Slider_MHPatternYOffset, 1, wxALL|wxEXPAND, 2);
    FlexGridSizer_PatternYOffset->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
    TextCtrl_MHPatternYOffset = new BulkEditTextCtrl(PanelPattern, IDD_TEXTCTRL_MHPatternYOffset, _("0"), wxDefaultPosition, wxDLG_UNIT(PanelPattern,wxSize(25,-1)), wxTE_PROCESS_ENTER, wxDefaultValidator, _T("IDD_TEXTCTRL_MHPatternYOffset"));
    FlexGridSizer_PatternYOffset->Add(TextCtrl_MHPatternYOffset, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 2);
    FlexGridSizerPattern->Add(FlexGridSizer_PatternYOffset, 1, wxBOTTOM|wxLEFT|wxRIGHT|wxEXPAND, 2);
    FlexGridSizer_PatternRotation = new wxFlexGridSizer(0, 4, 0, 0);
    FlexGridSizer_PatternRotation->AddGrowableCol(1);
    StaticText_MHPatternRotation = new wxStaticText(PanelPattern, ID_STATICTEXT_MHPatternRotation, _("Rotation:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_MHPatternRotation"));
    FlexGridSizer_PatternRotation->Add(StaticText_MHPatternRotation, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 2);
    Slider_MHPatternRotation = new BulkEditSlider(PanelPattern, ID_SLIDER_MHPatternRotation, 0, 0, 360, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_MHPatternRotation"));
    FlexGridSizer_PatternRotation->Add(Slider_MHPatternRotation, 1, wxALL|wxEXPAND, 2);
    ValueCurve_MHPatternRotation = new BulkEditValueCurveButton(PanelPattern, ID_VALUECURVE_MHPatternRotation, GetValueCurveNotSelectedBitmap(), wxDefaultPosition, wxDefaultSize, wxBU_AUTODRAW|wxBORDER_NONE, wxDefaultValidator, _T("ID_VALUECURVE_MHPatternRotation"));
    FlexGridSizer_PatternRotation->Add(ValueCurve_MHPatternRotation, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
    TextCtrl_MHPatternRotation = new BulkEditTextCtrl(PanelPattern, IDD_TEXTCTRL_MHPatternRotation, _("0"), wxDefaultPosition, wxDLG_UNIT(PanelPattern,wxSize(25,-1)), wxTE_PROCESS_ENTER, wxDefaultValidator, _T("IDD_TEXTCTRL_MHPatternRotation"));
    FlexGridSizer_PatternRotation->Add(TextCtrl_MHPatternRotation, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 2);
    FlexGridSizerPattern->Add(FlexGridSizer_PatternRotation, 1, wxBOTTOM|wxLEFT|wxRIGHT|wxEXPAND, 2);
    FlexGridSizer_PatternStartOffset = new wxFlexGridSizer(0, 4, 0, 0);
    FlexGridSizer_PatternStartOffset->AddGrowableCol(1);
    StaticText_MHPatternStartOffset = new wxStaticText(PanelPattern, ID_STATICTEXT_MHPatternStartOffset, _("Start Offset:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_MHPatternStartOffset"));
    FlexGridSizer_PatternStartOffset->Add(StaticText_MHPatternStartOffset, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 2);
    Slider_MHPatternStartOffset = new BulkEditSlider(PanelPattern, ID_SLIDER_MHPatternStartOffset, 0, 0, 360, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_MHPatternStartOffset"));
    FlexGridSizer_PatternStartOffset->Add(Slider_MHPatternStartOffset, 1, wxALL|wxEXPAND, 2);
    FlexGridSizer_PatternStartOffset->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
    TextCtrl_MHPatternStartOffset = new BulkEditTextCtrl(PanelPattern, IDD_TEXTCTRL_MHPatternStartOffset, _("0"), wxDefaultPosition, wxDLG_UNIT(PanelPattern,wxSize(25,-1)), wxTE_PROCESS_ENTER, wxDefaultValidator, _T("IDD_TEXTCTRL_MHPatternStartOffset"));
    FlexGridSizer_PatternStartOffset->Add(TextCtrl_MHPatternStartOffset, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 2);
    FlexGridSizerPattern->Add(FlexGridSizer_PatternStartOffset, 1, wxBOTTOM|wxLEFT|wxRIGHT|wxEXPAND, 2);
    FlexGridSizer_PatternPhaseOffset = new wxFlexGridSizer(0, 4, 0, 0);
    FlexGridSizer_PatternPhaseOffset->AddGrowableCol(1);
    StaticText_MHPatternPhaseOffset = new wxStaticText(PanelPattern, ID_STATICTEXT_MHPatternPhaseOffset, _("Head Spread:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_MHPatternPhaseOffset"));
    FlexGridSizer_PatternPhaseOffset->Add(StaticText_MHPatternPhaseOffset, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 2);
    Slider_MHPatternPhaseOffset = new BulkEditSlider(PanelPattern, ID_SLIDER_MHPatternPhaseOffset, 0, -360, 360, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_MHPatternPhaseOffset"));
    FlexGridSizer_PatternPhaseOffset->Add(Slider_MHPatternPhaseOffset, 1, wxALL|wxEXPAND, 2);
    FlexGridSizer_PatternPhaseOffset->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
    TextCtrl_MHPatternPhaseOffset = new BulkEditTextCtrl(PanelPattern, IDD_TEXTCTRL_MHPatternPhaseOffset, _("0"), wxDefaultPosition, wxDLG_UNIT(PanelPattern,wxSize(25,-1)), wxTE_PROCESS_ENTER, wxDefaultValidator, _T("IDD_TEXTCTRL_MHPatternPhaseOffset"));
    FlexGridSizer_PatternPhaseOffset->Add(TextCtrl_MHPatternPhaseOffset, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 2);
    FlexGridSizerPattern->Add(FlexGridSizer_PatternPhaseOffset, 1, wxBOTTOM|wxLEFT|wxRIGHT|wxEXPAND, 2);
    FlexGridSizer_PatternXFreq = new wxFlexGridSizer(0, 4, 0, 0);
    FlexGridSizer_PatternXFreq->AddGrowableCol(1);
    StaticText_MHPatternXFreq = new wxStaticText(PanelPattern, ID_STATICTEXT_MHPatternXFreq, _("X Frequency:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_MHPatternXFreq"));
    FlexGridSizer_PatternXFreq->Add(StaticText_MHPatternXFreq, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 2);
    Slider_MHPatternXFreq = new BulkEditSlider(PanelPattern, ID_SLIDER_MHPatternXFreq, 2, 0, 32, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_MHPatternXFreq"));
    FlexGridSizer_PatternXFreq->Add(Slider_MHPatternXFreq, 1, wxALL|wxEXPAND, 2);
    FlexGridSizer_PatternXFreq->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
    TextCtrl_MHPatternXFreq = new BulkEditTextCtrl(PanelPattern, IDD_TEXTCTRL_MHPatternXFreq, _("2"), wxDefaultPosition, wxDLG_UNIT(PanelPattern,wxSize(25,-1)), wxTE_PROCESS_ENTER, wxDefaultValidator, _T("IDD_TEXTCTRL_MHPatternXFreq"));
    FlexGridSizer_PatternXFreq->Add(TextCtrl_MHPatternXFreq, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 2);
    FlexGridSizerPattern->Add(FlexGridSizer_PatternXFreq, 1, wxBOTTOM|wxLEFT|wxRIGHT|wxEXPAND, 2);
    FlexGridSizer_PatternYFreq = new wxFlexGridSizer(0, 4, 0, 0);
    FlexGridSizer_PatternYFreq->AddGrowableCol(1);
    StaticText_MHPatternYFreq = new wxStaticText(PanelPattern, ID_STATICTEXT_MHPatternYFreq, _("Y Frequency:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_MHPatternYFreq"));
    FlexGridSizer_PatternYFreq->Add(StaticText_MHPatternYFreq, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 2);
    Slider_MHPatternYFreq = new BulkEditSlider(PanelPattern, ID_SLIDER_MHPatternYFreq, 3, 0, 32, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_MHPatternYFreq"));
    FlexGridSizer_PatternYFreq->Add(Slider_MHPatternYFreq, 1, wxALL|wxEXPAND, 2);
    FlexGridSizer_PatternYFreq->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
    TextCtrl_MHPatternYFreq = new BulkEditTextCtrl(PanelPattern, IDD_TEXTCTRL_MHPatternYFreq, _("3"), wxDefaultPosition, wxDLG_UNIT(PanelPattern,wxSize(25,-1)), wxTE_PROCESS_ENTER, wxDefaultValidator, _T("IDD_TEXTCTRL_MHPatternYFreq"));
    FlexGridSizer_PatternYFreq->Add(TextCtrl_MHPatternYFreq, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 2);
    FlexGridSizerPattern->Add(FlexGridSizer_PatternYFreq, 1, wxBOTTOM|wxLEFT|wxRIGHT|wxEXPAND, 2);
    FlexGridSizer_PatternXPhase = new wxFlexGridSizer(0, 4, 0, 0);
    FlexGridSizer_PatternXPhase->AddGrowableCol(1);
    StaticText_MHPatternXPhase = new wxStaticText(PanelPattern, ID_STATICTEXT_MHPatternXPhase, _("X Phase:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_MHPatternXPhase"));
    FlexGridSizer_PatternXPhase->Add(StaticText_MHPatternXPhase, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 2);
    Slider_MHPatternXPhase = new BulkEditSlider(PanelPattern, ID_SLIDER_MHPatternXPhase, 90, 0, 360, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_MHPatternXPhase"));
    FlexGridSizer_PatternXPhase->Add(Slider_MHPatternXPhase, 1, wxALL|wxEXPAND, 2);
    FlexGridSizer_PatternXPhase->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
    TextCtrl_MHPatternXPhase = new BulkEditTextCtrl(PanelPattern, IDD_TEXTCTRL_MHPatternXPhase, _("90"), wxDefaultPosition, wxDLG_UNIT(PanelPattern,wxSize(25,-1)), wxTE_PROCESS_ENTER, wxDefaultValidator, _T("IDD_TEXTCTRL_MHPatternXPhase"));
    FlexGridSizer_PatternXPhase->Add(TextCtrl_MHPatternXPhase, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 2);
    FlexGridSizerPattern->Add(FlexGridSizer_PatternXPhase, 1, wxBOTTOM|wxLEFT|wxRIGHT|wxEXPAND, 2);
    FlexGridSizer_PatternYPhase = new wxFlexGridSizer(0, 4, 0, 0);
    FlexGridSizer_PatternYPhase->AddGrowableCol(1);
    StaticText_MHPatternYPhase = new wxStaticText(PanelPattern, ID_STATICTEXT_MHPatternYPhase, _("Y Phase:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_MHPatternYPhase"));
    FlexGridSizer_PatternYPhase->Add(StaticText_MHPatternYPhase, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 2);
    Slider_MHPatternYPhase = new BulkEditSlider(PanelPattern, ID_SLIDER_MHPatternYPhase, 0, 0, 360, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_MHPatternYPhase"));
    FlexGridSizer_PatternYPhase->Add(Slider_MHPatternYPhase, 1, wxALL|wxEXPAND, 2);
    FlexGridSizer_PatternYPhase->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
    TextCtrl_MHPatternYPhase = new BulkEditTextCtrl(PanelPattern, IDD_TEXTCTRL_MHPatternYPhase, _("0"), wxDefaultPosition, wxDLG_UNIT(PanelPattern,wxSize(25,-1)), wxTE_PROCESS_ENTER, wxDefaultValidator, _T("IDD_TEXTCTRL_MHPatternYPhase"));
    FlexGridSizer_PatternYPhase->Add(TextCtrl_MHPatternYPhase, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 2);
    FlexGridSizerPattern->Add(FlexGridSizer_PatternYPhase, 1, wxBOTTOM|wxLEFT|wxRIGHT|wxEXPAND, 2);
    ButtonSavePatternPreset = new wxButton(PanelPattern, ID_BUTTON_SavePatternPreset, _("Save Preset"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_SavePatternPreset"));
    FlexGridSizerPattern->Add(ButtonSavePatternPreset, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizerPatternPresets = new wxWrapSizer(wxHORIZONTAL, 0);
    FlexGridSizerPattern->Add(FlexGridSizerPatternPresets, 1, wxALL|wxEXPAND, 5);
    PanelPattern->SetSizer(FlexGridSizerPattern);
    PanelPattern->FitInside();
    PanelControl = new wxPanel(Notebook1, ID_PANEL_Control, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL_Control"));
    FlexGridSizerControl = new wxFlexGridSizer(2, 1, 0, 0);
    FlexGridSizerControl->AddGrowableCol(0);
    FlexGridSizerControl->AddGrowableRow(0);
    Notebook2 = new wxNotebook(PanelControl, ID_NOTEBOOK2, wxDefaultPosition, wxDefaultSize, 0, _T("ID_NOTEBOOK2"));
    PanelColor = new wxScrolledWindow(Notebook2, ID_PANEL_Color, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL|wxVSCROLL, _T("ID_PANEL_Color"));
    PanelColor->SetScrollRate(0, 10);
    FlexGridSizerColorMain = new wxFlexGridSizer(2, 1, 0, 0);
    FlexGridSizerColorMain->AddGrowableCol(0);
    FlexGridSizerColor = new wxFlexGridSizer(1, 1, 0, 0);
    FlexGridSizerColor->AddGrowableCol(0);
    FlexGridSizerColor->AddGrowableRow(0);
    FlexGridSizerColorMain->Add(FlexGridSizerColor, 1, wxALL|wxEXPAND, 0);
    FlexGridSizerColorSliders = new wxFlexGridSizer(1, 1, 0, 0);
    FlexGridSizerColorSliders->AddGrowableCol(0);
    FlexGridSizerColorMain->Add(FlexGridSizerColorSliders, 1, wxALL|wxEXPAND, 0);
    PanelColor->SetSizer(FlexGridSizerColorMain);
    PanelColor->FitInside();
    PanelColorWheel = new wxScrolledWindow(Notebook2, ID_PANEL_ColorWheel, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL|wxVSCROLL, _T("ID_PANEL_ColorWheel"));
    PanelColorWheel->SetScrollRate(0, 10);
    PanelColorWheel->Hide();
    FlexGridSizerColorWheelMain = new wxFlexGridSizer(2, 1, 0, 0);
    FlexGridSizerColorWheelMain->AddGrowableCol(0);
    FlexGridSizerColorWheel = new wxFlexGridSizer(1, 1, 0, 0);
    FlexGridSizerColorWheel->AddGrowableCol(0);
    FlexGridSizerColorWheel->AddGrowableRow(0);
    FlexGridSizerColorWheelMain->Add(FlexGridSizerColorWheel, 1, wxALL|wxEXPAND, 0);
    FlexGridSizerColorWheelSliders = new wxFlexGridSizer(1, 1, 0, 0);
    FlexGridSizerColorWheelSliders->AddGrowableCol(0);
    CheckBoxAutoShutter = new wxCheckBox(PanelColorWheel, ID_CHECKBOX_AUTO_SHUTTER, _("Auto Shutter"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX_AUTO_SHUTTER"));
    CheckBoxAutoShutter->SetValue(false);
    FlexGridSizerColorWheelSliders->Add(CheckBoxAutoShutter, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizerColorWheelMain->Add(FlexGridSizerColorWheelSliders, 1, wxALL|wxEXPAND, 0);
    PanelColorWheel->SetSizer(FlexGridSizerColorWheelMain);
    PanelColorWheel->FitInside();
    Notebook2->AddPage(PanelColor, _("Color"), false);
    Notebook2->AddPage(PanelColorWheel, _("ColorWheel"), false);
    FlexGridSizerControl->Add(Notebook2, 1, wxALL|wxEXPAND, 5);
    CheckBox_MHShutterEnable = new wxCheckBox(PanelControl, ID_CHECKBOX_MHShutterEnable, _("Enable Shutter"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX_MHShutterEnable"));
    CheckBox_MHShutterEnable->SetValue(false);
    FlexGridSizerControl->Add(CheckBox_MHShutterEnable, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 5);
    PanelControl->SetSizer(FlexGridSizerControl);
    FlexGridSizerControl->Fit(PanelControl);
    FlexGridSizerControl->SetSizeHints(PanelControl);
    PanelLink = new wxScrolledWindow(Notebook1, ID_PANEL_Link, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL|wxVSCROLL, _T("ID_PANEL_Link"));
    PanelLink->SetScrollRate(0, 10);
    FlexGridSizerLink = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizerLink->AddGrowableCol(0);
    CheckBox_MHLinkToNext = new wxCheckBox(PanelLink, ID_CHECKBOX_MHLinkToNext, _("Link end position to next Moving Head effect\n(forces Dimmer to 0 at end)"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX_MHLinkToNext"));
    CheckBox_MHLinkToNext->SetValue(false);
    FlexGridSizerLink->Add(CheckBox_MHLinkToNext, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 5);
    StaticText_MHLinkPreview = new wxStaticText(PanelLink, ID_STATICTEXT_MHLinkPreview, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_MHLinkPreview"));
    FlexGridSizerLink->Add(StaticText_MHLinkPreview, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 5);
    PanelLink->SetSizer(FlexGridSizerLink);
    PanelLink->FitInside();
    PanelStatus = new wxPanel(Notebook1, ID_PANEL1, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL1"));
    FlexGridSizer1 = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizer1->AddGrowableCol(0);
    FlexGridSizer1->AddGrowableRow(0);
    TextCtrl_Status = new wxTextCtrl(PanelStatus, IDD_TEXTCTRL_Status, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_MULTILINE, wxDefaultValidator, _T("IDD_TEXTCTRL_Status"));
    FlexGridSizer1->Add(TextCtrl_Status, 1, wxALL|wxEXPAND, 5);
    Button_ResetToDefault = new wxButton(PanelStatus, ID_BUTTON_ResetToDefault, _("Reset to Default"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_ResetToDefault"));
    FlexGridSizer1->Add(Button_ResetToDefault, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    PanelStatus->SetSizer(FlexGridSizer1);
    FlexGridSizer1->Fit(PanelStatus);
    FlexGridSizer1->SetSizeHints(PanelStatus);
    Notebook1->AddPage(PanelPosition, _("Position"), false);
    Notebook1->AddPage(PanelDimmer, _("Dimmer"), false);
    Notebook1->AddPage(PanelPathing, _("Pathing"), false);
    Notebook1->AddPage(PanelPattern, _("Pattern"), false);
    Notebook1->AddPage(PanelControl, _("Control"), false);
    Notebook1->AddPage(PanelLink, _("Link"), false);
    Notebook1->AddPage(PanelStatus, _("Status"), false);
    FlexGridSizer_Main->Add(Notebook1, 1, wxALL|wxEXPAND, 5);
    FlexGridSizer_Positions = new wxFlexGridSizer(0, 8, 0, 0);
    TextCtrl_MH1_Settings = new wxTextCtrl(this, ID_TEXTCTRL_MH1_Settings, wxEmptyString, wxDefaultPosition, wxSize(20,-1), 0, wxDefaultValidator, _T("ID_TEXTCTRL_MH1_Settings"));
    TextCtrl_MH1_Settings->Hide();
    FlexGridSizer_Positions->Add(TextCtrl_MH1_Settings, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    TextCtrl_MH2_Settings = new wxTextCtrl(this, ID_TEXTCTRL_MH2_Settings, wxEmptyString, wxDefaultPosition, wxSize(20,-1), 0, wxDefaultValidator, _T("ID_TEXTCTRL_MH2_Settings"));
    TextCtrl_MH2_Settings->Hide();
    FlexGridSizer_Positions->Add(TextCtrl_MH2_Settings, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    TextCtrl_MH3_Settings = new wxTextCtrl(this, ID_TEXTCTRL_MH3_Settings, wxEmptyString, wxDefaultPosition, wxSize(20,-1), 0, wxDefaultValidator, _T("ID_TEXTCTRL_MH3_Settings"));
    TextCtrl_MH3_Settings->Hide();
    FlexGridSizer_Positions->Add(TextCtrl_MH3_Settings, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    TextCtrl_MH4_Settings = new wxTextCtrl(this, ID_TEXTCTRL_MH4_Settings, wxEmptyString, wxDefaultPosition, wxSize(20,-1), 0, wxDefaultValidator, _T("ID_TEXTCTRL_MH4_Settings"));
    TextCtrl_MH4_Settings->Hide();
    FlexGridSizer_Positions->Add(TextCtrl_MH4_Settings, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    TextCtrl_MH5_Settings = new wxTextCtrl(this, ID_TEXTCTRL_MH5_Settings, wxEmptyString, wxDefaultPosition, wxSize(20,-1), 0, wxDefaultValidator, _T("ID_TEXTCTRL_MH5_Settings"));
    TextCtrl_MH5_Settings->Hide();
    FlexGridSizer_Positions->Add(TextCtrl_MH5_Settings, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    TextCtrl_MH6_Settings = new wxTextCtrl(this, ID_TEXTCTRL_MH6_Settings, wxEmptyString, wxDefaultPosition, wxSize(20,-1), 0, wxDefaultValidator, _T("ID_TEXTCTRL_MH6_Settings"));
    TextCtrl_MH6_Settings->Hide();
    FlexGridSizer_Positions->Add(TextCtrl_MH6_Settings, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    TextCtrl_MH7_Settings = new wxTextCtrl(this, ID_TEXTCTRL_MH7_Settings, wxEmptyString, wxDefaultPosition, wxSize(20,-1), 0, wxDefaultValidator, _T("ID_TEXTCTRL_MH7_Settings"));
    TextCtrl_MH7_Settings->Hide();
    FlexGridSizer_Positions->Add(TextCtrl_MH7_Settings, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    TextCtrl_MH8_Settings = new wxTextCtrl(this, ID_TEXTCTRL_MH8_Settings, wxEmptyString, wxDefaultPosition, wxSize(20,-1), 0, wxDefaultValidator, _T("ID_TEXTCTRL_MH8_Settings"));
    TextCtrl_MH8_Settings->Hide();
    FlexGridSizer_Positions->Add(TextCtrl_MH8_Settings, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer_Main->Add(FlexGridSizer_Positions, 1, wxBOTTOM|wxLEFT|wxRIGHT|wxEXPAND, 5);
    SetSizer(FlexGridSizer_Main);
    FlexGridSizer_Main->Fit(this);
    FlexGridSizer_Main->SetSizeHints(this);

    Connect(ID_BUTTON_All,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnButton_AllClick);
    Connect(ID_BUTTON_None,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnButton_NoneClick);
    Connect(ID_BUTTON_Evens,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnButton_EvensClick);
    Connect(ID_BUTTON_Odds,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnButton_OddsClick);
    Connect(ID_BUTTON_Left,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnButton_LeftClick);
    Connect(ID_BUTTON_Right,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnButton_RightClick);
    Connect(IDD_CHECKBOX_MH1,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnCheckBox_MHClick);
    Connect(IDD_CHECKBOX_MH2,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnCheckBox_MHClick);
    Connect(IDD_CHECKBOX_MH3,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnCheckBox_MHClick);
    Connect(IDD_CHECKBOX_MH4,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnCheckBox_MHClick);
    Connect(IDD_CHECKBOX_MH5,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnCheckBox_MHClick);
    Connect(IDD_CHECKBOX_MH6,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnCheckBox_MHClick);
    Connect(IDD_CHECKBOX_MH7,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnCheckBox_MHClick);
    Connect(IDD_CHECKBOX_MH8,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnCheckBox_MHClick);
    Connect(ID_VALUECURVE_MHTiltOffset,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnValueCurve_MHTiltOffsetClick);
    Connect(ID_BUTTON_SavePreset,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnButtonSavePresetClick);
    Connect(ID_BUTTON_DimmerOn,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnButtonDimmerOnClick);
    Connect(ID_BUTTON_DimmerOff,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnButtonDimmerOffClick);
    Connect(ID_BUTTON_SaveDimmerPreset,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnButtonSaveDimmerPresetClick);
    Connect(ID_BUTTON_MHPathContinue,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnButton_MHPathContinueClick);
    Connect(ID_BUTTON_MHPathClear,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnButton_MHPathClearClick);
    Connect(ID_BUTTON_MHPathClose,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnButton_MHPathCloseClick);
    Connect(ID_CHECKBOX_MHIgnorePan,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnCheckBox_MHIgnorePanClick);
    Connect(ID_CHECKBOX_MHIgnoreTilt,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnCheckBox_MHIgnoreTiltClick);
    Connect(ID_BUTTON_SavePathPreset,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnButtonSavePathPresetClick);
    Connect(ID_CHECKBOX_AUTO_SHUTTER,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnCheckBoxAutoShutterClick);
    Connect(ID_CHECKBOX_MHShutterEnable,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnCheckBox_MHShutterEnableClick);
    Connect(ID_CHOICE_MHPattern,wxEVT_COMMAND_CHOICE_SELECTED,(wxObjectEventFunction)&MovingHeadPanel::OnChoice_MHPatternSelect);
    Connect(ID_CHECKBOX_MHPatternEnable,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnCheckBox_MHPatternEnableClick);
    Connect(ID_BUTTON_SavePatternPreset,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnButtonSavePatternPresetClick);
    Connect(ID_CHECKBOX_MHLinkToNext,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnCheckBox_MHLinkToNextClick);
    Connect(ID_BUTTON_ResetToDefault,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnButton_ResetToDefaultClick);
    Connect(ID_NOTEBOOK1,wxEVT_COMMAND_NOTEBOOK_PAGE_CHANGED,(wxObjectEventFunction)&MovingHeadPanel::OnNotebook1PageChanged);
    //*)

    SetName("ID_PANEL_MOVINGHEAD");

    // canvas
    m_movingHeadCanvasPanel = new MovingHeadCanvasPanel(this, PanelPosition, wxID_ANY, wxDefaultPosition, FromDIP(wxSize(250, 250)));
    FlexGridSizerPositionCanvas->Add(m_movingHeadCanvasPanel, 0, wxALL | wxEXPAND);
    m_movingHeadDimmerPanel = new MovingHeadDimmerPanel(this, PanelDimmer, wxID_ANY, wxDefaultPosition, FromDIP(wxSize(250, 125)));
    FlexGridSizerDimmerCanvas->Add(m_movingHeadDimmerPanel, 0, wxALL | wxEXPAND);
    m_sketchCanvasPanel = new SketchCanvasPanel(this, PanelPathing, wxID_ANY, wxDefaultPosition, FromDIP(wxSize(250, 250)));
    FlexGridSizerPathCanvas->Add(m_sketchCanvasPanel, 0, wxALL | wxEXPAND);

    m_sketchCanvasPanel->UpdatePathState(SketchCanvasPathState::DefineStartPoint);
    m_sketchCanvasPanel->DrawGrid(true);

    // Flags a path that crosses directly behind the fixture, where the pan/tilt
    // fold used to reach the back hemisphere snaps 180 degrees mid-move. See
    // MovingHeadEffect::CalculatePathPositions.
    m_pathWarningText = new wxStaticText(PanelPathing, wxID_ANY,
        "⚠ Path crosses behind the fixture - may cause a fast pan/tilt snap",
        wxDefaultPosition, wxDefaultSize, wxALIGN_CENTRE_HORIZONTAL);
    m_pathWarningText->SetForegroundColour(*wxRED);
    m_pathWarningText->Wrap(FromDIP(240));
    FlexGridSizerPathCanvas->Add(m_pathWarningText, 0, wxALL | wxEXPAND, 2);
    m_pathWarningText->Hide();

    m_rgbColorPanel = new MHRgbPickerPanel(this, PanelColor, wxID_ANY, wxDefaultPosition, FromDIP(wxSize(250, 250)));
    FlexGridSizerColor->Add(m_rgbColorPanel, 0, wxALL | wxALIGN_CENTER_HORIZONTAL | wxALIGN_CENTER_VERTICAL);
    PanelColor->Show();
    // Start with only the Color page shown; ColorWheel is re-added on demand in
    // UpdateColorPanel(). Do NOT re-add PanelColor here — it is already page 0
    // (added above), and a duplicate page backed by the same child window makes
    // the RemovePage() below tear down GTK state shared with page 0, which is a
    // use-after-free that crashes during startup layout on wx 3.3/GTK.
    while(Notebook2->GetPageCount()>1) {
        Notebook2->RemovePage(1);
    }
    Notebook2->SetSelection(0);
    UpdateColorPanel();

    CreateBeamPanel();

    Connect(ID_VALUECURVE_MHPatternRotation, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&MovingHeadPanel::OnVCButtonClick);
    ValueCurve_MHPatternRotation->GetValue()->SetLimits(MOVING_HEAD_PATTERN_ROTATION_MIN, MOVING_HEAD_PATTERN_ROTATION_MAX);
    UpdatePatternControlState();

    Connect(wxID_ANY, wxEVT_CHAR_HOOK, wxKeyEventHandler(MovingHeadPanel::OnCharHook), (wxObject*) nullptr, this);
    Connect(wxEVT_SIZE,(wxObjectEventFunction)&MovingHeadPanel::OnResize);

    Connect(ID_VALUECURVE_MHPan,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnVCButtonClick);
    Connect(ID_VALUECURVE_MHTilt,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnVCButtonClick);
    Connect(ID_VALUECURVE_MHPanOffset,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnVCButtonClick);
    Connect(ID_VALUECURVE_MHTiltOffset,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnVCButtonClick);
    Connect(ID_VALUECURVE_MHGroupings,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnVCButtonClick);
    Connect(ID_VALUECURVE_MHTimeOffset,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnVCButtonClick);
    Connect(ID_VALUECURVE_MHPathScale,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&MovingHeadPanel::OnVCButtonClick);

    Connect(wxID_ANY, EVT_VC_CHANGED, (wxObjectEventFunction)&MovingHeadPanel::OnVCChanged, nullptr, this);
    Connect(wxID_ANY, EVT_VALIDATEWINDOW, (wxObjectEventFunction)&MovingHeadPanel::OnValidateWindow, nullptr, this);

    Connect(wxEVT_COMMAND_SLIDER_UPDATED, (wxObjectEventFunction)&MovingHeadPanel::OnSliderUpdated);
    Connect(wxEVT_COMMAND_TEXT_UPDATED, (wxObjectEventFunction)&MovingHeadPanel::OnTextCtrlUpdated);

    ValueCurve_MHPan->GetValue()->SetLimits(MOVING_HEAD_MIN, MOVING_HEAD_MAX);
    ValueCurve_MHPan->GetValue()->SetDivisor(MOVING_HEAD_DIVISOR);
    ValueCurve_MHTilt->GetValue()->SetLimits(MOVING_HEAD_MIN, MOVING_HEAD_MAX);
    ValueCurve_MHTilt->GetValue()->SetDivisor(MOVING_HEAD_DIVISOR);
    ValueCurve_MHPanOffset->GetValue()->SetLimits(MOVING_HEAD_MIN, MOVING_HEAD_MAX);
    ValueCurve_MHPanOffset->GetValue()->SetDivisor(MOVING_HEAD_DIVISOR);
    ValueCurve_MHTiltOffset->GetValue()->SetLimits(MOVING_HEAD_MIN, MOVING_HEAD_MAX);
    ValueCurve_MHTiltOffset->GetValue()->SetDivisor(MOVING_HEAD_DIVISOR);
    ValueCurve_MHGroupings->GetValue()->SetLimits(MOVING_HEAD_GROUP_MIN, MOVING_HEAD_GROUP_MAX);
    ValueCurve_MHTimeOffset->GetValue()->SetLimits(MOVING_HEAD_TIME_MIN, MOVING_HEAD_TIME_MAX);
    ValueCurve_MHTimeOffset->GetValue()->SetDivisor(MOVING_HEAD_DIVISOR);
    ValueCurve_MHTimeOffset->GetValue()->SetLimits(MOVING_HEAD_SCALE_MIN, MOVING_HEAD_SCALE_MAX);
    ValueCurve_MHTimeOffset->GetValue()->SetDivisor(MOVING_HEAD_DIVISOR);

    ValidateWindow();
}

MovingHeadPanel::~MovingHeadPanel()
{
	//(*Destroy(MovingHeadPanel)
	//*)
}

void MovingHeadPanel::ResetPatternControls()
{
    wxCheckBox* enable = (wxCheckBox*)(this->FindWindowByName("ID_CHECKBOX_MHPatternEnable"));
    if( enable != nullptr ) {
        enable->SetValue(false);
    }
    wxChoice* shape = (wxChoice*)(this->FindWindowByName("ID_CHOICE_MHPattern"));
    if( shape != nullptr ) {
        shape->SetSelection(0);
    }
    BulkEditValueCurveButton* rotVC = (BulkEditValueCurveButton*)(this->FindWindowByName("ID_VALUECURVE_MHPatternRotation"));
    if( rotVC != nullptr ) {
        rotVC->SetActive(false);
    }
    auto setSlider = [&](const std::string& name, int val) {
        wxSlider* s = (wxSlider*)(this->FindWindowByName("ID_SLIDER_MH" + name));
        if( s != nullptr ) {
            SetSliderValue(s, val);
        }
    };
    setSlider("PatternWidth", 90);
    setSlider("PatternHeight", 45);
    setSlider("PatternXOffset", 0);
    setSlider("PatternYOffset", 0);
    setSlider("PatternRotation", 0);
    setSlider("PatternStartOffset", 0);
    setSlider("PatternPhaseOffset", 0);
    setSlider("PatternXFreq", 2);
    setSlider("PatternYFreq", 3);
    setSlider("PatternXPhase", 90);
    setSlider("PatternYPhase", 0);
    UpdatePatternControlState();
}

// X/Y Frequency and X/Y Phase only affect the Lissajous algorithm; grey them out otherwise.
void MovingHeadPanel::UpdatePatternControlState()
{
    bool lissajous = (Choice_MHPattern != nullptr) && (Choice_MHPattern->GetStringSelection() == "Lissajous");
    wxWindow* lissajous_ctrls[] = {
        StaticText_MHPatternXFreq, Slider_MHPatternXFreq, TextCtrl_MHPatternXFreq,
        StaticText_MHPatternYFreq, Slider_MHPatternYFreq, TextCtrl_MHPatternYFreq,
        StaticText_MHPatternXPhase, Slider_MHPatternXPhase, TextCtrl_MHPatternXPhase,
        StaticText_MHPatternYPhase, Slider_MHPatternYPhase, TextCtrl_MHPatternYPhase
    };
    for (wxWindow* w : lissajous_ctrls) {
        if (w != nullptr) {
            w->Enable(lissajous);
        }
    }

    // Head Spread staggers the pattern across fixtures, so it only applies to a model group.
    wxWindow* spread_ctrls[] = { StaticText_MHPatternPhaseOffset, Slider_MHPatternPhaseOffset, TextCtrl_MHPatternPhaseOffset };
    for (wxWindow* w : spread_ctrls) {
        if (w != nullptr) {
            w->Enable(m_isModelGroup);
        }
    }
}

void MovingHeadPanel::SetEffectTimeRange(int startTimeMs, int endTimeMs)
{
    startTimeMs_ = startTimeMs;
    endTimeMs_ = endTimeMs;
}

void MovingHeadPanel::OnResize(wxSizeEvent& event)
{
    if ( IsShownOnScreen() ) {
        wxSize old_sz = m_sketchCanvasPanel->GetSize();
        if( old_sz.GetWidth() != old_sz.GetHeight() ) {
            if( old_sz.GetWidth() > 270 ) {
                wxSize new_size = old_sz;
                new_size.SetHeight(new_size.GetWidth());
                m_sketchCanvasPanel->SetMinSize(wxSize(wxDefaultCoord, new_size.GetHeight()));
            }
        }
        wxSize pos_sz = m_movingHeadCanvasPanel->GetSize();
        if( pos_sz.GetWidth() != pos_sz.GetHeight() ) {
            if( pos_sz.GetWidth() > 270 ) {
                m_movingHeadCanvasPanel->SetMinSize(wxSize(wxDefaultCoord, pos_sz.GetWidth()));
            }
        }
        const int MAX_COLOR_PANEL_SIZE = FromDIP(300);
        if( m_rgbColorPanel != nullptr ) {
            int avail = PanelColor->GetClientSize().GetWidth();
            if( avail > 50 ) {
                int sz = std::min(avail, MAX_COLOR_PANEL_SIZE);
                m_rgbColorPanel->SetMinSize(wxSize(sz, sz));
                m_rgbColorPanel->SetMaxSize(wxSize(sz, sz));
                PanelColor->FitInside();
            }
        }
        if( m_wheelColorPanel != nullptr ) {
            int avail = PanelColorWheel->GetClientSize().GetWidth();
            if( avail > 50 ) {
                int sz = std::min(avail, MAX_COLOR_PANEL_SIZE);
                m_wheelColorPanel->SetMinSize(wxSize(sz, sz));
                m_wheelColorPanel->SetMaxSize(wxSize(sz, sz));
                PanelColorWheel->FitInside();
            }
        }
    }
    if (!m_minSizeSet && IsShownOnScreen()) {
        // This must stay gated on IsShownOnScreen(): it used to run once during
        // initial choicebook construction, long before the panel was ever really
        // laid out, using GetBestSize() values that were meaningless that early.
        // Because m_minSizeSet then latched true permanently, that garbage
        // snapshot stuck for the rest of the run. FlexGridSizer_Main->CalcMin()
        // forces a fresh recompute from the sizer's current children instead of
        // relying on GetBestSize(), which is cached and can go stale.
        //
        // wxAuiManager::GetManager(this) doesn't reliably find the manager from
        // this deep in the choicebook/scrolledwindow nesting. SketchPanel.cpp's
        // getSketchAssistPanel() hits the same problem reaching the
        // "EffectAssist" pane and works around it by walking parents for the
        // actual xLightsFrame and using its m_mgr directly -- do the same here,
        // then look the pane up by its *AUI pane name* ("Effect", set in
        // CreateSequencer's m_mgr->AddPane(effectsPnl, ...Name("Effect")...)).
        xLightsFrame* frame = nullptr;
        for (wxWindow* w = GetParent(); w != nullptr; w = w->GetParent()) {
            frame = dynamic_cast<xLightsFrame*>(w);
            if (frame != nullptr) break;
        }
        wxAuiManager* mgr = frame ? frame->m_mgr : nullptr;
        if (mgr) {
            wxAuiPaneInfo& pane = mgr->GetPane(wxT("Effect"));
            if (pane.IsOk()) {
                wxSize best = FlexGridSizer_Main->CalcMin();
                pane.MinSize(wxSize(std::max(best.GetWidth(), FromDIP(350)), best.GetHeight()));
                m_minSizeSet = true;
                // This event can arrive while the manager is still laying out the
                // panes. Update() would then free the sizer that is in use.
                frame->CallAfter([frame, mgr] {
                    if (!frame->IsExiting()) mgr->Update();
                });
            }
        }
    }
    if ( IsShownOnScreen() ) {
        Layout();
        ForceNotebookPageResize(Notebook1);
        ForceNotebookPageResize(Notebook2);
    }
    event.Skip();
}

void MovingHeadPanel::ProcessPresetDir(wxDir& directory, bool subdirs)
{
    spdlog::info("MovingHeadPanel Scanning directory for *.xmh files: {}.", directory.GetNameWithSep().ToStdString());

    auto existing         = FlexGridSizerPresets->GetChildren();
    auto existing_path    = FlexGridSizerPathPresets->GetChildren();
    auto existing_dimmer  = FlexGridSizerDimmerPresets->GetChildren();
    auto existing_pattern = FlexGridSizerPatternPresets->GetChildren();

    auto nameMatches = [](const wxSizerItemList& list, const wxString& name) {
        for (const auto& it : list) {
            if (wxFileName(it->GetWindow()->GetLabel()).GetFullName() == name) {
                return true;
            }
        }
        return false;
    };

    wxArrayString files;
    GetAllFilesInDir(directory.GetNameWithSep(), files, "*.xmh");
    int count = 0;
    for (auto& filename : files) {
        wxFileName fn(filename);
        count++;
        wxString baseName = fn.GetFullName();
        if (!nameMatches(existing, baseName) &&
            !nameMatches(existing_path, baseName) &&
            !nameMatches(existing_dimmer, baseName) &&
            !nameMatches(existing_pattern, baseName)) {
            LoadMHPreset(fn);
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

void MovingHeadPanel::LoadMHPreset(const wxFileName& fn)
{
    LoadMHPreset(fn.GetFullPath().ToStdString());
}

void MovingHeadPanel::LoadMHPreset(const std::string& fn)
{
    if (!FileExists(fn)) {
        spdlog::warn("MH preset file not found, skipping: {}", fn);
        return;
    }
    pugi::xml_document doc;
    pugi::xml_parse_result result = doc.load_file(fn.c_str());
    if (!result) {
        spdlog::error("MH preset file {} is corrupt and will be skipped: {}", fn, result.description());
        return;
    }

    pugi::xml_node root = doc.document_element();
    if (!root) {
        spdlog::error("MH preset file {} has no root element, skipping.", fn);
        return;
    }

    if (std::string_view(root.name()) == "mhpreset")
    {
        wxArrayString heads;
        for( int i = 1; i <=8; ++i ) {
            std::string label = "data" + std::to_string(i);
            wxString data = root.attribute(label.c_str()).as_string();
            heads.Add(data);
        }
        wxString iid = wxString::Format("ID_BITMAPBUTTON_%d", (int)FlexGridSizerPresets->GetItemCount());
        long id = wxNewId();
        MHPresetBitmapButton* presetBtn = new MHPresetBitmapButton(PanelPosition, id, wxNullBitmap, wxDefaultPosition, FromDIP(wxSize(60, 30)), wxBU_AUTODRAW | wxNO_BORDER, wxDefaultValidator, iid);
        presetBtn->SetLabel(fn);
        presetBtn->SetToolTip(fn);
        presets.push_back( presetBtn );
        presetBtn->SetPreset(heads);
        FlexGridSizerPresets->Add(presetBtn, 0, wxALL, 2);
        Connect(id, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&MovingHeadPanel::OnButtonPresetClick);
        presetBtn->Connect(wxEVT_RIGHT_DOWN, (wxObjectEventFunction)&MovingHeadPanel::OnPresetRightClick, nullptr, this);
    }
    else if (std::string_view(root.name()) == "mhpathpreset")
    {
        std::string data = root.attribute("data").as_string();
        wxString iid = wxString::Format("ID_BITMAPBUTTON_%d", (int)FlexGridSizerPathPresets->GetItemCount());
        long id = wxNewId();
        MHPathPresetBitmapButton* presetBtn = new MHPathPresetBitmapButton(PanelPathing, id, wxNullBitmap, wxDefaultPosition, FromDIP(wxSize(48, 48)), wxBU_AUTODRAW | wxNO_BORDER, wxDefaultValidator, iid);
        presetBtn->SetLabel(fn);
        presetBtn->SetToolTip(fn);
        path_presets.push_back( presetBtn );
        presetBtn->SetPreset(data);
        FlexGridSizerPathPresets->Add(presetBtn, 0, wxALL, 2);
        Connect(id, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&MovingHeadPanel::OnButtonPathPresetClick);
        presetBtn->Connect(wxEVT_RIGHT_DOWN, (wxObjectEventFunction)&MovingHeadPanel::OnPresetRightClick, nullptr, this);
    }
    else if (std::string_view(root.name()) == "mhdimmerpreset")
    {
        std::string data = root.attribute("data").as_string();
        wxString iid = wxString::Format("ID_BITMAPBUTTON_%d", (int)FlexGridSizerDimmerPresets->GetItemCount());
        long id = wxNewId();
        MHDimmerPresetBitmapButton* presetBtn = new MHDimmerPresetBitmapButton(PanelDimmer, id, wxNullBitmap, wxDefaultPosition, FromDIP(wxSize(48, 48)), wxBU_AUTODRAW | wxNO_BORDER, wxDefaultValidator, iid);
        presetBtn->SetLabel(fn);
        presetBtn->SetToolTip(fn);
        dimmer_presets.push_back( presetBtn );
        presetBtn->SetPreset(data);
        FlexGridSizerDimmerPresets->Add(presetBtn, 0, wxALL, 2);
        Connect(id, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&MovingHeadPanel::OnButtonDimmerPresetClick);
        presetBtn->Connect(wxEVT_RIGHT_DOWN, (wxObjectEventFunction)&MovingHeadPanel::OnPresetRightClick, nullptr, this);
    }
    else if (std::string_view(root.name()) == "mhpatternpreset")
    {
        std::string data = root.attribute("data").as_string();
        wxString iid = wxString::Format("ID_BITMAPBUTTON_%d", (int)FlexGridSizerPatternPresets->GetItemCount());
        long id = wxNewId();
        MHPatternPresetBitmapButton* presetBtn = new MHPatternPresetBitmapButton(PanelPattern, id, wxNullBitmap, wxDefaultPosition, FromDIP(wxSize(48, 48)), wxBU_AUTODRAW | wxNO_BORDER, wxDefaultValidator, iid);
        presetBtn->SetLabel(fn);
        presetBtn->SetToolTip(fn);
        pattern_presets.push_back( presetBtn );
        presetBtn->SetPreset(data);
        FlexGridSizerPatternPresets->Add(presetBtn, 0, wxALL, 2);
        Connect(id, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&MovingHeadPanel::OnButtonPatternPresetClick);
        presetBtn->Connect(wxEVT_RIGHT_DOWN, (wxObjectEventFunction)&MovingHeadPanel::OnPresetRightClick, nullptr, this);
    }
    else
    {
        spdlog::error("MH preset file {} has unknown root element '{}', skipping.", fn, root.name());
    }
}

void MovingHeadPanel::OnPresetRightClick(wxMouseEvent& event)
{
    m_presetToDelete = (wxWindow*)event.GetEventObject();
    if (m_presetToDelete == nullptr) return;

    long id = wxNewId();
    wxMenu mnu;
    mnu.Append(id, _("Delete Preset"));
    mnu.Connect(wxEVT_MENU, (wxObjectEventFunction)&MovingHeadPanel::OnDeletePresetClick, nullptr, this);
    m_presetToDelete->PopupMenu(&mnu);
}

void MovingHeadPanel::OnDeletePresetClick(wxCommandEvent& event)
{
    if (m_presetToDelete == nullptr) return;

    wxWindow* btn = m_presetToDelete;
    m_presetToDelete = nullptr;

    wxString path = btn->GetLabel();
    if (wxMessageBox(wxString::Format(_("Delete preset file\n%s ?"), path), _("Delete Preset"), wxYES_NO | wxICON_QUESTION, this) != wxYES) {
        return;
    }

    RemovePresetButton(btn);

    if (FileExists(path.ToStdString()) && !wxRemoveFile(path)) {
        DisplayError(wxString::Format("Unable to delete preset file %s.", path).ToStdString());
    }
}

void MovingHeadPanel::RemovePresetButton(wxWindow* btn)
{
    wxSizer* sizer = nullptr;
    wxScrolledWindow* panel = nullptr;

    if (auto* b = dynamic_cast<MHPresetBitmapButton*>(btn)) {
        presets.erase(std::remove(presets.begin(), presets.end(), b), presets.end());
        sizer = FlexGridSizerPresets;
        panel = PanelPosition;
    } else if (auto* b = dynamic_cast<MHPathPresetBitmapButton*>(btn)) {
        path_presets.erase(std::remove(path_presets.begin(), path_presets.end(), b), path_presets.end());
        sizer = FlexGridSizerPathPresets;
        panel = PanelPathing;
    } else if (auto* b = dynamic_cast<MHDimmerPresetBitmapButton*>(btn)) {
        dimmer_presets.erase(std::remove(dimmer_presets.begin(), dimmer_presets.end(), b), dimmer_presets.end());
        sizer = FlexGridSizerDimmerPresets;
        panel = PanelDimmer;
    } else if (auto* b = dynamic_cast<MHPatternPresetBitmapButton*>(btn)) {
        pattern_presets.erase(std::remove(pattern_presets.begin(), pattern_presets.end(), b), pattern_presets.end());
        sizer = FlexGridSizerPatternPresets;
        panel = PanelPattern;
    }

    if (sizer != nullptr) {
        sizer->Detach(btn);
    }
    btn->Destroy();

    if (panel != nullptr) {
        panel->FitInside();
    }
    Layout();
    Refresh();
}

void MovingHeadPanel::PopulatePresets()
{
    spdlog::info("MovingHeadPanel PopulatePresets: CurrentDir='{}'", xLightsFrame::CurrentDir.ToStdString());

    wxDir dir;
    if (wxDir::Exists(xLightsFrame::CurrentDir))
    {
        dir.Open(xLightsFrame::CurrentDir);
        ProcessPresetDir(dir, false);
    }

    wxString d = GetMHPresetFolder(xLightsFrame::CurrentDir.ToStdString());
    if (wxDir::Exists(d))
    {
        dir.Open(d);
        ProcessPresetDir(dir, true);
    }
    else
    {
        spdlog::info("Directory for *.xmh files not found: {}.", d.ToStdString());
    }

    wxStandardPaths stdp = wxStandardPaths::Get();


#ifndef __WXMSW__
    d = wxStandardPaths::Get().GetResourcesDir() + "/mhpresets";
#else
    d = wxFileName(stdp.GetExecutablePath()).GetPath() + "/mhpresets";
#endif
    if (wxDir::Exists(d))
    {
        dir.Open(d);
        ProcessPresetDir(dir, true);
    }
    else
    {
        spdlog::info("Directory for *.xmh files not found: {}.", d.ToStdString());
    }
}

std::string MovingHeadPanel::GetMHPresetFolder(const std::string& showFolder)
{
    if (showFolder == "") return "";

    std::string mhf = showFolder + "/mhpresets";
    if (!wxDir::Exists(mhf))
    {
        wxMkdir(mhf);
        if (!wxDir::Exists(mhf))
        {
            return "";
        }
    }
    return mhf;
}

void MovingHeadPanel::OnButtonSavePresetClick(wxCommandEvent& event)
{
    wxArrayString heads;
    for( int i = 1; i <= 8; ++i ) {
        std::string mh_settings = xlEMPTY_STRING;
        wxString textbox_ctrl = wxString::Format("ID_TEXTCTRL_MH%d_Settings", i);
        wxTextCtrl* mh_textbox = (wxTextCtrl*)(this->FindWindowByName(textbox_ctrl));
        if( mh_textbox != nullptr ) {
            mh_settings = mh_textbox->GetValue();
            heads.Add( mh_settings );
        }
    }
    SavePreset( heads );
    PanelPosition->FitInside();
    Layout();
    Refresh();
}

void MovingHeadPanel::OnButtonSavePathPresetClick(wxCommandEvent& event)
{
    wxArrayString path_def;
    path_def.Add(m_sketchDef);
    SavePreset( path_def, true );
    PanelPathing->FitInside();
    Layout();
    Refresh();
}

void MovingHeadPanel::OnButtonSaveDimmerPresetClick(wxCommandEvent& event)
{
    if( m_movingHeadDimmerPanel != nullptr ) {
        std::string dimmer_text = m_movingHeadDimmerPanel->GetDimmerCommands();
        wxArrayString dimmer_def;
        dimmer_def.Add(dimmer_text);
        SavePreset( dimmer_def, false, true );
        PanelDimmer->FitInside();
        Layout();
        Refresh();
    }
}

void MovingHeadPanel::OnButtonSavePatternPresetClick(wxCommandEvent& event)
{
    wxArrayString pattern_def;
    pattern_def.Add(GetPatternDef());
    SavePreset(pattern_def, false, false, true);
    PanelPattern->FitInside();
    Layout();
    Refresh();
}

std::string MovingHeadPanel::GetPatternDef()
{
    wxChoice* shape = (wxChoice*)(this->FindWindowByName("ID_CHOICE_MHPattern"));
    std::string algorithm = (shape != nullptr) ? shape->GetStringSelection().ToStdString() : "Circle";
    if (algorithm == xlEMPTY_STRING) {
        algorithm = "Circle";
    }

    std::string pattern_def = "Pattern: " + algorithm;
    AddSetting("PatternWidth", "PatternWidth", pattern_def);
    AddSetting("PatternHeight", "PatternHeight", pattern_def);
    AddSetting("PatternXOffset", "PatternXOffset", pattern_def);
    AddSetting("PatternYOffset", "PatternYOffset", pattern_def);
    AddSetting("PatternRotation", "PatternRotation", pattern_def);
    AddSetting("PatternStartOffset", "PatternStartOffset", pattern_def);
    AddSetting("PatternPhaseOffset", "PatternPhaseOffset", pattern_def);
    AddSetting("PatternXFreq", "PatternXFreq", pattern_def);
    AddSetting("PatternYFreq", "PatternYFreq", pattern_def);
    AddSetting("PatternXPhase", "PatternXPhase", pattern_def);
    AddSetting("PatternYPhase", "PatternYPhase", pattern_def);
    return pattern_def;
}

void MovingHeadPanel::ApplyPatternPreset(const std::string& pattern_def)
{
    // Deliberately not routed through RecallSettings: that function also
    // resets the Ignore Pan/Tilt/Shutter checkboxes and clears the Pathing
    // tab's sketch as side effects, neither of which a Pattern preset should
    // touch (mirrors how Dimmer/Path presets avoid it for the same reason).
    UpdateCheckbox("MHPatternEnable", false);

    wxArrayString all_cmds = wxSplit(pattern_def, ';');
    for (size_t j = 0; j < all_cmds.size(); ++j) {
        std::string cmd = all_cmds[j].ToStdString();
        if (cmd == xlEMPTY_STRING) continue;
        size_t pos = cmd.find(":");
        if (pos == std::string::npos) continue;
        std::string cmd_type;
        std::string settings;
        MovingHeadEffect::SplitCommand(cmd, cmd_type, settings);
        std::replace(settings.begin(), settings.end(), '@', ';');

        if (cmd_type == "Pattern") {
            UpdateCheckbox("MHPatternEnable", true);
            wxChoice* shape = (wxChoice*)(this->FindWindowByName("ID_CHOICE_MHPattern"));
            if (shape != nullptr) {
                shape->SetStringSelection(settings);
            }
        } else if (cmd_type == "PatternWidth") {
            UpdateTextbox("PatternWidth", wxAtof(settings.c_str()));
        } else if (cmd_type == "PatternHeight") {
            UpdateTextbox("PatternHeight", wxAtof(settings.c_str()));
        } else if (cmd_type == "PatternXOffset") {
            UpdateTextbox("PatternXOffset", wxAtof(settings.c_str()));
        } else if (cmd_type == "PatternYOffset") {
            UpdateTextbox("PatternYOffset", wxAtof(settings.c_str()));
        } else if (cmd_type == "PatternRotation") {
            UpdateTextbox("PatternRotation", wxAtof(settings.c_str()));
        } else if (cmd_type == "PatternRotation VC") {
            UpdateValueCurve("PatternRotation", settings.c_str());
        } else if (cmd_type == "PatternStartOffset") {
            UpdateTextbox("PatternStartOffset", wxAtof(settings.c_str()));
        } else if (cmd_type == "PatternPhaseOffset") {
            UpdateTextbox("PatternPhaseOffset", wxAtof(settings.c_str()));
        } else if (cmd_type == "PatternXFreq") {
            UpdateTextbox("PatternXFreq", wxAtof(settings.c_str()));
        } else if (cmd_type == "PatternYFreq") {
            UpdateTextbox("PatternYFreq", wxAtof(settings.c_str()));
        } else if (cmd_type == "PatternXPhase") {
            UpdateTextbox("PatternXPhase", wxAtof(settings.c_str()));
        } else if (cmd_type == "PatternYPhase") {
            UpdateTextbox("PatternYPhase", wxAtof(settings.c_str()));
        }
    }
}

void MovingHeadPanel::SavePreset(const wxArrayString& preset, bool is_path, bool is_dimmer, bool is_pattern)
{
    wxLogNull logNo; //kludge: avoid "error 0" message from wxWidgets after new file is written
    std::string mhf = GetMHPresetFolder(xLightsFrame::CurrentDir.ToStdString());
    wxString filename = wxFileSelector(_("MH Preset file to save"), mhf, wxEmptyString, wxEmptyString, "MH Preset files (*.xmh)|*.xmh", wxFD_SAVE);
    if (filename.IsEmpty()) return;

    wxFile f(filename);

    
    spdlog::info("Saving to xcc file {}.", filename.ToStdString());

    bool replace_existing {false};
    if( f.Exists(filename) ) {
        replace_existing = true;
    }

    if (!f.Create(filename, true) || !f.IsOpened())
    {
        DisplayError(wxString::Format("Unable to create file %s. Error %d\n", filename, f.GetLastError()).ToStdString());
        return;
    }

    wxString v = xlights_version_string;
    if( is_path ) {
        f.Write("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<mhpathpreset \n");
        f.Write(wxString::Format("data=\"%s\" ", (const char *)preset[0].c_str()));
        f.Write(wxString::Format("SourceVersion=\"%s\" ", v));
        f.Write(" >\n");
        f.Write("</mhpathpreset>");
        f.Close();
    } else if( is_dimmer ) {
            f.Write("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<mhdimmerpreset \n");
            f.Write(wxString::Format("data=\"%s\" ", (const char *)preset[0].c_str()));
            f.Write(wxString::Format("SourceVersion=\"%s\" ", v));
            f.Write(" >\n");
            f.Write("</mhdimmerpreset>");
            f.Close();
    } else if( is_pattern ) {
            f.Write("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<mhpatternpreset \n");
            f.Write(wxString::Format("data=\"%s\" ", (const char *)preset[0].c_str()));
            f.Write(wxString::Format("SourceVersion=\"%s\" ", v));
            f.Write(" >\n");
            f.Write("</mhpatternpreset>");
            f.Close();
    } else {
        f.Write("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<mhpreset \n");
        for( int i = 1; i <= 8; ++i ) {
            f.Write(wxString::Format("data%i=\"%s\" ", i, (const char *)preset[i-1].c_str()));
        }
        f.Write(wxString::Format("SourceVersion=\"%s\" ", v));
        f.Write(" >\n");
        f.Write("</mhpreset>");
        f.Close();
    }

    if( replace_existing ) {
        wxFileName fn(filename);
        if( is_path ) {
            for (auto preset_ : path_presets) {
                if( fn.GetFullPath() == preset_->GetLabel() ) {
                    preset_->SetPreset( preset[0].ToStdString() );
                    break;
                }
            }
        } else if( is_dimmer ) {
            for (auto preset_ : dimmer_presets) {
                if( fn.GetFullPath() == preset_->GetLabel() ) {
                    preset_->SetPreset( preset[0].ToStdString() );
                    break;
                }
            }
        } else if( is_pattern ) {
            for (auto preset_ : pattern_presets) {
                if( fn.GetFullPath() == preset_->GetLabel() ) {
                    preset_->SetPreset( preset[0].ToStdString() );
                    break;
                }
            }
        } else {
            for (auto preset_ : presets) {
                if( fn.GetFullPath() == preset_->GetLabel() ) {
                    preset_->SetPreset( preset );
                    break;
                }
            }
        }
    }
    else {
        PopulatePresets();
    }
}

void MovingHeadPanel::OnButtonPresetClick(wxCommandEvent& event)
{
    recall = true;
    MHPresetBitmapButton* btn = (MHPresetBitmapButton*)event.GetEventObject();
    wxArrayString settings = btn->GetPreset();
    for( int i = 1; i <= 8; ++i ) {
        wxString textbox_ctrl = wxString::Format("ID_TEXTCTRL_MH%d_Settings", i);
        wxTextCtrl* mh_textbox = (wxTextCtrl*)(this->FindWindowByName(textbox_ctrl));
        mh_textbox->SetValue(settings[i-1]);
    }
    recall = false;

    // Restore fixture checkboxes and sliders from the preset's stored Heads: list
    UncheckAllFixtures();
    std::string first_settings = xlEMPTY_STRING;
    for( int i = 1; i <= 8; ++i ) {
        if( settings[i-1].empty() || first_settings != xlEMPTY_STRING ) continue;
        std::string mh_settings = settings[i-1].ToStdString();
        wxArrayString cmds = wxSplit(mh_settings, ';');
        for( size_t j = 0; j < cmds.size(); ++j ) {
            std::string cmd = cmds[j].ToStdString();
            std::string cmd_type;
            std::string heads_str;
            MovingHeadEffect::SplitCommand(cmd, cmd_type, heads_str);
            if( cmd_type == "Heads" ) {
                wxArrayString head_nums = wxSplit(heads_str, ',');
                for( size_t k = 0; k < head_nums.size(); ++k ) {
                    long num = 0;
                    if( head_nums[k].Trim().ToLong(&num) ) {
                        wxString checkbox_ctrl = wxString::Format("IDD_CHECKBOX_MH%d", num);
                        wxCheckBox* checkbox = (wxCheckBox*)(FindWindowByName(checkbox_ctrl));
                        if( checkbox != nullptr ) checkbox->SetValue(true);
                    }
                }
                first_settings = mh_settings;
                break;
            }
        }
    }

    if( first_settings != xlEMPTY_STRING ) {
        RecallSettings(first_settings);
    }
    UpdateColorPanel();
    UpdateStatusPanel();
    FireChangeEvent();
}

void MovingHeadPanel::OnButtonPathPresetClick(wxCommandEvent& event)
{
    recall = true;
    MHPathPresetBitmapButton* btn = (MHPathPresetBitmapButton*)event.GetEventObject();
    m_sketchDef = btn->GetPreset();
    m_sketch = SketchEffectSketch::SketchFromString(m_sketchDef);
    TextCtrl_MHPathDef->SetValue(m_sketchDef);
    m_sketchCanvasPanel->ResetHandlesState();
    if( m_sketch.paths().size() > 0 ) {
        selected_path = 0;
        m_sketchCanvasPanel->UpdateHandlesForPath(0);
    } else {
        selected_path = -1;
    }
    recall = false;
    UpdatePathSettings();
    FireChangeEvent();
}

void MovingHeadPanel::OnButtonDimmerPresetClick(wxCommandEvent& event)
{
    recall = true;
    MHDimmerPresetBitmapButton* btn = (MHDimmerPresetBitmapButton*)event.GetEventObject();
    std::string dimmer_def = btn->GetPreset();
    m_movingHeadDimmerPanel->SetDimmerCommands(dimmer_def);
    recall = false;
    UpdateDimmerSettings();
    FireChangeEvent();
}

void MovingHeadPanel::OnButtonPatternPresetClick(wxCommandEvent& event)
{
    recall = true;
    MHPatternPresetBitmapButton* btn = (MHPatternPresetBitmapButton*)event.GetEventObject();
    std::string pattern_def = btn->GetPreset();
    ApplyPatternPreset(pattern_def);
    recall = false;
    UpdatePatternControlState();
    UpdatePatternSettings();
    FireChangeEvent();
}

void MovingHeadPanel::RefreshLayoutOnShow()
{
    Layout();
    ForceNotebookPageResize(Notebook1);
    ForceNotebookPageResize(Notebook2);
}

void MovingHeadPanel::OnNotebook1PageChanged(wxNotebookEvent& event)
{
    ForceNotebookPageResize(Notebook1);
    wxString page = Notebook1->GetPageText(Notebook1->GetSelection());
    if (page == "Status") {
        UpdateStatusPanel();
    } else if (page == "Control") {
        UpdateColorPanel();
    }
}

void MovingHeadPanel::ForceNotebookPageResize(wxNotebook* nb)
{
    if (nb == nullptr) return;
    wxWindow* page = nb->GetCurrentPage();
    if (page == nullptr) return;
    wxSize clientSz = nb->GetClientSize();
    if (clientSz.GetWidth() <= 0 || clientSz.GetHeight() <= 0) return;
    // This whole panel is pre-built hidden at startup (EffectsPanel builds every
    // effect's panel up front) and only actually shown later, the first time the
    // user picks "Moving Head" in the effect choicebook. wxNotebook only resizes
    // a page as part of SetSelection(), which already ran once back then, before
    // the outer AUI "Effect" pane had its real geometry -- so the page can be
    // stuck at that stale, too-small size forever afterward. Force it here so it
    // actually fills the notebook's client area the first time it becomes visible.
    //
    // Previously this set page->SetSize(wxRect(wxPoint(0,0), clientSz)) directly.
    // wxNotebook::GetClientSize() here always came back equal to GetSize() --
    // it wasn't reserving room for the tab strip -- so the page was sized to
    // cover the tab strip's own screen pixels, painting over the tabs whenever
    // the page was refreshed (e.g. on every tab change). SendSizeEvent asks the
    // notebook to redo its own internal page layout (which does know how to
    // stay clear of its tab strip) instead of us guessing the page's rect.
    if (page->GetSize() != clientSz) {
        nb->SendSizeEvent();
        page->Layout();
        if (auto* sw = dynamic_cast<wxScrolledWindow*>(page)) {
            sw->FitInside();
        }
    }
}

void MovingHeadPanel::ValidateWindow()
{
    // Lets fix moving head fixture assignments
    auto models = GetActiveModels();
    if (models.empty()) return;
    bool single_model = models.size() == 1;

    // if single model make sure the effect setting is on correct head...if not move it
    auto model = models.front();
    bool remapped_fixture = false;
    if (single_model) {
        if( model->GetDisplayAs() == DisplayAsType::DmxMovingHeadAdv ||
            model->GetDisplayAs() == DisplayAsType::DmxMovingHead) {
            auto mh = dynamic_cast<const DmxMovingHeadComm*>(model);
            int fixture = mh->GetFixtureVal();
            wxString fixture_textbox_ctrl = wxString::Format("ID_TEXTCTRL_MH%d_Settings", fixture);
            wxTextCtrl* fixture_mh_textbox = (wxTextCtrl*)(this->FindWindowByName(fixture_textbox_ctrl));
            if( fixture_mh_textbox != nullptr ) {
                std::string mh_settings = fixture_mh_textbox->GetValue();
                if( mh_settings == xlEMPTY_STRING ) {
                    // need to search for settings
                    for( int i = 1; i <= 8; ++i ) {
                        if (i == fixture) {
                            continue;
                        }
                        wxString textbox_ctrl = wxString::Format("ID_TEXTCTRL_MH%d_Settings", i);
                        wxTextCtrl* mh_textbox = (wxTextCtrl*)(this->FindWindowByName(textbox_ctrl));
                        if( mh_textbox != nullptr ) {
                            mh_settings = mh_textbox->GetValue();
                            if( mh_settings != xlEMPTY_STRING ) {
                                for( int j = 1; j <= 8; ++j ) {
                                    textbox_ctrl = wxString::Format("ID_TEXTCTRL_MH%d_Settings", j);
                                    mh_textbox = (wxTextCtrl*)(this->FindWindowByName(textbox_ctrl));
                                    if( mh_textbox != nullptr ) {
                                        if (j == fixture) {
                                            wxArrayString all_cmds = wxSplit(mh_settings, ';');
                                            wxArrayString new_cmds;
                                            for (size_t k = 0; k < all_cmds.size(); ++k )
                                            {
                                                std::string cmd = all_cmds[k];
                                                if( cmd == xlEMPTY_STRING ) continue;
                                                int pos = cmd.find(":");
                                                std::string cmd_type = cmd.substr(0, pos);
                                                if( cmd_type == "Heads") {
                                                    std::string headset = "Heads: ";
                                                    headset += wxString::Format("%d", fixture);
                                                    new_cmds.push_back(headset);
                                                } else {
                                                    new_cmds.push_back(all_cmds[k]);
                                                }
                                            }
                                            std::string final_cmd = wxJoin(new_cmds, ';');
                                            fixture_mh_textbox->SetValue(final_cmd);
                                        } else {
                                            mh_textbox->SetValue(xlEMPTY_STRING);
                                        }
                                    }
                                }
                                remapped_fixture = true;
                            }
                        }
                    }
                } else {
                    // Own slot already has valid data, so the block above never ran --
                    // but a single model only ever owns one fixture number, so any OTHER
                    // populated slot is guaranteed stale. Two ways to get here: a sequence
                    // saved before the copy/paste fixture-remap fix above existed, or --
                    // more commonly -- copying an effect from a multi-head group (which
                    // legitimately has several MHx_Settings slots populated, one per head
                    // in the group) onto a single-fixture model. Either way, wipe every
                    // other slot so Status/Dimmer stop reporting orphaned heads and the
                    // extra data doesn't keep propagating on further copy/paste.
                    for (int i = 1; i <= 8; ++i) {
                        if (i == fixture) continue;
                        wxString textbox_ctrl = wxString::Format("ID_TEXTCTRL_MH%d_Settings", i);
                        wxTextCtrl* mh_textbox = (wxTextCtrl*)(this->FindWindowByName(textbox_ctrl));
                        if( mh_textbox != nullptr && mh_textbox->GetValue() != xlEMPTY_STRING ) {
                            mh_textbox->SetValue(xlEMPTY_STRING);
                            remapped_fixture = true;
                        }
                    }
                }
            }
        }
    }

    // The remap above updates the hidden per-head textctrls, but our wxEVT_TEXT
    // handler doesn't call FireChangeEvent() for the MH*_Settings fields.
    // Trigger it explicitly so the effect's SettingsMap is reserialized with the
    // corrected head assignment (avoids copy/paste propagating a stale fixture).
    // propagates the stale head number and the status pane starts showing
    // settings for multiple heads at once.
    if (remapped_fixture) {
        FireChangeEvent();
    }

    // updates the status panel if its already active and a new effect is selected
    UpdateStatusPanel();

    // The color wheel / RGB / dimmer sub-panels are only kept in sync with the
    // checked fixture(s) via OnCheckBox_MHClick -> RecallSettings. Moving between
    // effects on the timeline changes the per-head settings textctrls directly
    // (bypassing that handler), so without this the color wheel/dimmer panels
    // kept showing whatever the previously selected effect had.
    UpdateColorPanel();
    {
        bool all_same = false;
        std::string common_mh = GetCheckedHeadsCommonSettings(all_same);
        if (common_mh != xlEMPTY_STRING) {
            RecallSettings(common_mh);
        }
    }

    // If the effect already has settings then uncheck the fixtures so the user doesn't accidentally click somewhere
    // and write to all the heads messing up what was there.  We force them to reselect the heads they want to effect.
    // Only new effects start out with all heads checked.
    /*bool has_settings = false;
    bool all_same = true;
    std::string last_mh = xlEMPTY_STRING;
    for( int i = 1; i <= 8; ++i ) {
        wxString textbox_ctrl = wxString::Format("ID_TEXTCTRL_MH%d_Settings", i);
        wxTextCtrl* mh_textbox = (wxTextCtrl*)(this->FindWindowByName(textbox_ctrl));
        if (mh_textbox != nullptr) {
            std::string val = mh_textbox->GetValue();
            if ( val != xlEMPTY_STRING) {
                has_settings = true;
                if( last_mh == xlEMPTY_STRING ) {
                    last_mh = val;
                } else {
                    if( last_mh != val ) {
                        all_same = false;
                        break;
                    }
                }
            }
        }
    }
    if (has_settings) {
        UncheckAllFixtures();
    }*/

    // if all settings are the same check the fixtures that are active
    /*if (all_same) {
        wxArrayString all_cmds = wxSplit(last_mh, ';');
        for (size_t k = 0; k < all_cmds.size(); ++k )
        {
            std::string cmd = all_cmds[k];
            if( cmd == xlEMPTY_STRING ) continue;
            int pos = cmd.find(":");
            std::string cmd_type = cmd.substr(0, pos);
            if( cmd_type == "Heads") {
                std::string heads = cmd.substr(cmd.find(':') + 2);
                auto setMH = wxSplit(heads, ',');
                for (auto i = 0; i < setMH.size(); i++) {
                    wxString checkbox_ctrl = wxString::Format("IDD_CHECKBOX_MH%s", setMH[i]);
                    wxCheckBox* checkbox = (wxCheckBox*)(FindWindowByName(checkbox_ctrl));
                    if (checkbox != nullptr) {
                        checkbox->SetValue(true);
                    }
                }
            }
        }
    }*/

    // The dimmer window resolves the active timing track itself on each paint
    m_movingHeadDimmerPanel->SetEffectTimeRange(startTimeMs_, endTimeMs_);

    // Silently re-sync to the next effect's current start position every time this
    // effect is (re)selected, per the "Link" tab's checkbox state.
    UpdateLinkTabState();
    if (CheckBox_MHLinkToNext != nullptr && CheckBox_MHLinkToNext->IsChecked()) {
        SyncLinkToNext();
    } else if (StaticText_MHLinkPreview != nullptr && !StaticText_MHLinkPreview->GetLabel().IsEmpty()) {
        // Not linked, so we're not looking for a next effect for this one -- clear any
        // preview text left over from whichever other (linked) effect was selected before,
        // rather than let it keep describing a position that isn't this effect's.
        StaticText_MHLinkPreview->SetLabel(wxEmptyString);
        PanelLink->FitInside();
    }
}

static std::list<std::string> vcurves_pos = {"ID_VALUECURVE_MHPan", "ID_VALUECURVE_MHTilt", "ID_VALUECURVE_MHPanOffset",
                                             "ID_VALUECURVE_MHTiltOffset", "ID_VALUECURVE_MHGroupings" };
static std::list<std::string> vcurves_path = {"ID_VALUECURVE_MHPathScale", "ID_VALUECURVE_MHTimeOffset" };
static std::list<std::string> vcurves_pattern = {"ID_VALUECURVE_MHPatternRotation" };

void MovingHeadPanel::OnVCChanged(wxCommandEvent& event)
{
    if (recall) return;
    EffectPanelUtils::OnVCChanged(event);

    BulkEditValueCurveButton* vc_btn = dynamic_cast<BulkEditValueCurveButton*>(event.GetEventObject());

    if( vc_btn != nullptr && vc_btn->GetValue() != nullptr ) {
        std::string vc_id = vc_btn->GetValue()->GetId();
        bool pos_found = (std::find(vcurves_pos.begin(), vcurves_pos.end(), vc_id) != vcurves_pos.end());
        if( pos_found ) {
            UpdateMHSettings();
        } else {
            bool path_found = (std::find(vcurves_path.begin(), vcurves_path.end(), vc_id) != vcurves_path.end());
            if( path_found ) {
                UpdatePathSettings();
            } else {
                bool pattern_found = (std::find(vcurves_pattern.begin(), vcurves_pattern.end(), vc_id) != vcurves_pattern.end());
                if( pattern_found ) {
                    UpdatePatternSettings();
                } else if (IsBeamControlName(vc_id)) {
                    UpdateBeamSettings();
                }
            }
        }
    }

    FireChangeEvent();
}

void MovingHeadPanel::OnSliderUpdated(wxCommandEvent& event)
{
    int event_id = event.GetId();
    if (event_id == ID_SLIDER_MHPan ||
        event_id == ID_SLIDER_MHTilt ||
        event_id == ID_SLIDER_MHPanOffset ||
        event_id == ID_SLIDER_MHTiltOffset ||
        event_id == ID_SLIDER_MHGroupings ||
        event_id == ID_SLIDER_MHCycles) {
        UpdateMHSettings();
    }
    else if (event_id == ID_SLIDER_MHPathScale ||
             event_id == ID_SLIDER_MHTimeOffset) {
        UpdatePathSettings();
    }
    else {
        wxWindow* win = wxDynamicCast(event.GetEventObject(), wxWindow);
        if (win != nullptr && win->GetName().Contains("MHPattern")) {
            UpdatePatternSettings();
        } else if (win != nullptr && IsBeamControlName(win->GetName())) {
            UpdateBeamSettings();
        }
    }
    if (event_id == ID_SLIDER_MHPan ||
        event_id == ID_SLIDER_MHTilt )
    {
        float pan = 0.0f;
        float tilt = 0.0f;
        GetPosition("Pan", pan);
        GetPosition("Tilt", tilt);
        UpdatePositionCanvas(pan, tilt);
    }
}

void MovingHeadPanel::OnTextCtrlUpdated(wxCommandEvent& event)
{
    int event_id = event.GetId();

    if (event_id == ID_TEXTCTRL_MHPathDef) {
        if( m_sketchDef != TextCtrl_MHPathDef->GetValue() ) {
            m_sketchDef = TextCtrl_MHPathDef->GetValue();
            m_sketch = SketchEffectSketch::SketchFromString(m_sketchDef);
            if( m_sketchDef == xlEMPTY_STRING ) {
                m_sketchCanvasPanel->ResetHandlesState();
                m_sketchCanvasPanel->UpdatePathState(SketchCanvasPathState::DefineStartPoint);
                selected_path = -1;
            } else {
                if( m_sketch.paths().size() > 0 ) {
                    selected_path = 0;
                    m_sketchCanvasPanel->UpdateHandlesForPath(0);
                } else {
                    selected_path = -1;
                }
            }
            UpdatePathBehindWarning();
        }
    }
    else if (event_id == IDD_TEXTCTRL_MHPan ||
             event_id == IDD_TEXTCTRL_MHTilt ||
             event_id == IDD_TEXTCTRL_MHPanOffset ||
             event_id == IDD_TEXTCTRL_MHTiltOffset ||
             event_id == IDD_TEXTCTRL_MHGroupings ||
             event_id == IDD_TEXTCTRL_MHCycles) {
        UpdateMHSettings();
    }
    else if (event_id == IDD_TEXTCTRL_MHTimeOffset ||
             event_id == IDD_TEXTCTRL_MHPathScale) {
        UpdatePathSettings();
    }
    else {
        wxWindow* win = wxDynamicCast(event.GetEventObject(), wxWindow);
        if (win != nullptr && win->GetName().Contains("MHPattern")) {
            UpdatePatternSettings();
        } else if (win != nullptr && IsBeamControlName(win->GetName())) {
            UpdateBeamSettings();
        }
    }
    if( event_id == IDD_TEXTCTRL_MHPan ) {
        float pan = 0.0f;
        float tilt = 0.0f;
        if( GetPosition("Pan", pan) ) {
            GetPosition("Tilt", tilt);
            UpdatePositionCanvas(pan, tilt);
        }
    } else if( event_id == IDD_TEXTCTRL_MHTilt ) {
        float pan = 0.0f;
        float tilt = 0.0f;
        if( GetPosition("Tilt", tilt) ) {
            GetPosition("Pan", pan);
            UpdatePositionCanvas(pan, tilt);
        }
    }
}

// On Linux SetSelection moves the keyboard focus to the page, even when it is selected already. This panel
// also updates while it is hidden, and GTK drops every key sent to a page that has not been shown yet.
static void SelectPageKeepingFocus(wxNotebook* notebook, int page)
{
    if (notebook->GetSelection() == page) return;

    wxWindow* focus = wxWindow::FindFocus();
    notebook->SetSelection(page);
    if (focus != nullptr && !notebook->IsDescendant(focus)) {
        focus->SetFocus();
    }
}

void MovingHeadPanel::UpdateColorPanel()
{
    DmxMovingHeadComm* first_mhead{ nullptr };
    auto models = GetActiveModels();
    bool wheel_active = false;
    unsigned int num_colors = 0;
    for (const auto& it : models) {
        if (it->GetDisplayAs() == DisplayAsType::DmxMovingHeadAdv || it->GetDisplayAs() == DisplayAsType::DmxMovingHead) {
            DmxMovingHeadComm* mhead = (DmxMovingHeadComm*)it;
            bool active = IsHeadActive(mhead->GetFixtureVal()) || (models.size() == 1);
            if( active ) {
                if( mhead->HasColorAbility() ) {
                    DmxColorAbility* ptrColorAbility = mhead->GetColorAbility();
                    std::string color_type = ptrColorAbility->GetTypeName();
                    if (color_type == "ColorWheel" ) {
                        if (wheel_active) {
                            // multiple color wheels so check if num colors is the same
                            if ( ptrColorAbility->GetColors().size() != num_colors ) {
                                wheel_active = false;
                                break;
                            }
                        } else {
                            wheel_active = true;
                            num_colors = ptrColorAbility->GetColors().size();
                            if( first_mhead == nullptr ) {
                                first_mhead = mhead;
                            }
                        }
                    } else {
                        wheel_active = false;
                        break;
                    }
                } else {
                    wheel_active = false;
                    break;
                }
            }
        } else {
            wheel_active = false;
            break;
        }
    }

    // If no fixtures are actively selected but any model has a color wheel, still show the tab
    if (!wheel_active && first_mhead == nullptr) {
        for (const auto& it : models) {
            if (it->GetDisplayAs() == DisplayAsType::DmxMovingHeadAdv || it->GetDisplayAs() == DisplayAsType::DmxMovingHead) {
                DmxMovingHeadComm* mhead = (DmxMovingHeadComm*)it;
                if (mhead->HasColorAbility()) {
                    DmxColorAbility* ptrColorAbility = mhead->GetColorAbility();
                    if (ptrColorAbility->GetTypeName() == "ColorWheel") {
                        wheel_active = true;
                        first_mhead = mhead;
                        break;
                    }
                }
            }
        }
    }

    spdlog::debug("MovingHeadPanel::UpdateColorPanel: wheel_active={} wheelPanel={} rgbPanel={} rgbSize={}x{}",
        wheel_active,
        m_wheelColorPanel != nullptr ? "ok" : "null",
        m_rgbColorPanel != nullptr ? "ok" : "null",
        m_rgbColorPanel != nullptr ? m_rgbColorPanel->GetSize().GetWidth() : -1,
        m_rgbColorPanel != nullptr ? m_rgbColorPanel->GetSize().GetHeight() : -1);
    if( wheel_active ) {
        DmxColorAbility* ptrColorAbility = first_mhead->GetColorAbility();
        auto colors = ptrColorAbility->GetColors();
        if( m_wheelColorPanel == nullptr) {
            m_wheelColorPanel = new MHColorWheelPanel(this, PanelColorWheel, wxID_ANY, wxDefaultPosition, FromDIP(wxSize(250, 250)));
            m_wheelColorPanel->DefineColours(colors);
            FlexGridSizerColorWheel->Add(m_wheelColorPanel, 0, wxALL | wxALIGN_CENTER_HORIZONTAL | wxALIGN_CENTER_VERTICAL);
            PanelColorWheel->Show();
        } else {
            // check if number of colors is still the same
            m_wheelColorPanel->DefineColours(colors);
        }
        if( Notebook2->GetPageCount() == 1 ) {
            Notebook2->AddPage(PanelColorWheel, _("ColorWheel"), false);
        }
        SelectPageKeepingFocus(Notebook2, 1);
    } else {
        while(Notebook2->GetPageCount()>1) {
            Notebook2->RemovePage(1);
        }
        SelectPageKeepingFocus(Notebook2, 0);
    }
}

static std::list<std::string> possettings = {"Heads", "Pan", "Tilt", "PanOffset", "TiltOffset", "Groupings", "Cycles",
                                             "Pan VC", "Tilt VC", "PanOffset VC", "TiltOffset VC", "Groupings VC"};
static std::list<std::string> pathsettings = {"Path", "PathScale", "TimeOffset", "IgnorePan", "IgnoreTilt", "PathScale VC", "TimeOffset VC" };
static std::list<std::string> colorsettings = { "Color", "Wheel", "AutoShutter", "Shutter" };
static std::list<std::string> dimmersettings = {"Dimmer" };
static std::list<std::string> beamsettings = { "Zoom", "Zoom VC", "Iris", "Iris VC", "Focus", "Focus VC",
                                               "Frost", "Frost VC", "Strobe", "Strobe VC",
                                               "Gobo1", "Gobo1Rotate", "Gobo1Rotate VC", "Gobo1Shake", "Gobo1Shake VC",
                                               "Gobo2", "Gobo2Rotate", "Gobo2Rotate VC", "Gobo2Shake", "Gobo2Shake VC",
                                               "Prism", "PrismRotate", "PrismRotate VC", "ColorScroll", "ColorScroll VC" };

namespace {
struct BeamControl {
    const char* name;  // command name and control-name suffix
    const char* label;
    int def;           // slider units
    int min;           // slider units
    int max;           // slider units
    bool tenths;       // slider is in tenths (Hz, rpm)
};
const BeamControl kBeamControls[] = {
    { "Zoom", "Zoom (%)", 50, MOVING_HEAD_OPTICS_MIN, MOVING_HEAD_OPTICS_MAX, false },
    { "Iris", "Iris (% open)", 100, MOVING_HEAD_OPTICS_MIN, MOVING_HEAD_OPTICS_MAX, false },
    { "Focus", "Focus (%)", 50, MOVING_HEAD_OPTICS_MIN, MOVING_HEAD_OPTICS_MAX, false },
    { "Frost", "Frost (%)", 0, MOVING_HEAD_OPTICS_MIN, MOVING_HEAD_OPTICS_MAX, false },
    { "Strobe", "Strobe (Hz)", 50, MOVING_HEAD_STROBE_MIN, MOVING_HEAD_STROBE_MAX, true },
    { "Gobo1Rotate", "Rotate (rpm)", 0, MOVING_HEAD_GOBO_ROTATE_MIN, MOVING_HEAD_GOBO_ROTATE_MAX, true },
    { "Gobo1Shake", "Shake (Hz)", 50, MOVING_HEAD_GOBO_SHAKE_MIN, MOVING_HEAD_GOBO_SHAKE_MAX, true },
    { "Gobo2Rotate", "Rotate (rpm)", 0, MOVING_HEAD_GOBO_ROTATE_MIN, MOVING_HEAD_GOBO_ROTATE_MAX, true },
    { "Gobo2Shake", "Shake (Hz)", 50, MOVING_HEAD_GOBO_SHAKE_MIN, MOVING_HEAD_GOBO_SHAKE_MAX, true },
    { "PrismRotate", "Rotate (rpm)", 0, MOVING_HEAD_GOBO_ROTATE_MIN, MOVING_HEAD_GOBO_ROTATE_MAX, true },
    { "ColorScroll", "Color Scroll (rpm)", 100, MOVING_HEAD_GOBO_ROTATE_MIN, MOVING_HEAD_GOBO_ROTATE_MAX, true },
};
// Rows that pick a slot by name (a combo box) rather than a number; each comes
// just before its Rotate row.
struct SlotRow {
    const char* name;  // command name and control-name suffix
    const char* label;
    const char* before;
};
const SlotRow kSlotRows[] = {
    { "Gobo1", "Gobo Wheel 1", "Gobo1Rotate" },
    { "Gobo2", "Gobo Wheel 2", "Gobo2Rotate" },
    { "Prism", "Prism", "PrismRotate" },
};
const SlotRow* SlotRowBefore(const char* name) {
    for (const auto& r : kSlotRows) {
        if (std::string(r.before) == name) {
            return &r;
        }
    }
    return nullptr;
}
}

bool MovingHeadPanel::IsBeamControlName(const wxString& name)
{
    for (const auto& r : kSlotRows) {
        if (name.EndsWith(wxString("_MH") + r.name)) {
            return true;
        }
    }
    for (const auto& c : kBeamControls) {
        if (name.EndsWith(wxString("_MH") + c.name)) {
            return true;
        }
    }
    return false;
}

void MovingHeadPanel::CreateBeamPanel()
{
    PanelBeam = new wxScrolledWindow(Notebook1, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL | wxVSCROLL, _T("ID_PANEL_Beam"));
    PanelBeam->SetScrollRate(0, 10);
    auto* outer = new wxFlexGridSizer(0, 1, 0, 0);
    outer->AddGrowableCol(0);
    auto* help = new wxStaticText(PanelBeam, wxID_ANY,
        "Tick a feature to drive it. Zoom 0% is the narrowest beam the fixture makes, Iris 100% fully open. "
        "Strobe 0 Hz holds the shutter open. Gobos are picked by slot name (or number); a negative rotation turns counter-clockwise, "
        "and shake needs a gobo picked. Prisms are picked by slot name too (\"Off\" for none). Color Scroll spins a colour wheel, "
        "in wheel turns a minute. The model needs the matching channel, a Strobe shutter range, gobo wheel, prism or colour wheel scroll range.");
    help->Wrap(FromDIP(260));
    outer->Add(help, 0, wxALL | wxEXPAND, 5);

    auto* grid = new wxFlexGridSizer(0, 5, 0, 0);
    grid->AddGrowableCol(2);
    for (const auto& c : kBeamControls) {
        const wxString name = c.name;
        if (const SlotRow* row = SlotRowBefore(c.name); row != nullptr) {
            const wxString gname = row->name;
            auto* gcb = new wxCheckBox(PanelBeam, wxNewId(), wxEmptyString, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, "ID_CHECKBOX_MH" + gname + "Enable");
            grid->Add(gcb, 0, wxALL | wxALIGN_CENTER_VERTICAL, 2);
            grid->Add(new wxStaticText(PanelBeam, wxNewId(), row->label), 0, wxALL | wxALIGN_RIGHT | wxALIGN_CENTER_VERTICAL, 2);
            auto* combo = new wxComboBox(PanelBeam, wxNewId(), wxEmptyString, wxDefaultPosition, wxDefaultSize, 0, nullptr, wxTE_PROCESS_ENTER, wxDefaultValidator, "ID_TEXTCTRL_MH" + gname);
            combo->SetToolTip("The slot, by the name the model gives it (or its number).");
            grid->Add(combo, 1, wxALL | wxEXPAND, 2);
            grid->AddSpacer(0);
            grid->AddSpacer(0);
            Connect(gcb->GetId(), wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&MovingHeadPanel::OnCheckBox_MHBeamClick);
            Connect(combo->GetId(), wxEVT_COMBOBOX, (wxObjectEventFunction)&MovingHeadPanel::OnComboBox_MHGobo);
            Connect(combo->GetId(), wxEVT_TEXT, (wxObjectEventFunction)&MovingHeadPanel::OnComboBox_MHGobo);
        }
        auto* cb = new wxCheckBox(PanelBeam, wxNewId(), wxEmptyString, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, "ID_CHECKBOX_MH" + name + "Enable");
        grid->Add(cb, 0, wxALL | wxALIGN_CENTER_VERTICAL, 2);
        auto* label = new wxStaticText(PanelBeam, wxNewId(), c.label, wxDefaultPosition, wxDefaultSize, 0, "ID_STATICTEXT_MH" + name);
        grid->Add(label, 0, wxALL | wxALIGN_RIGHT | wxALIGN_CENTER_VERTICAL, 2);
        wxSlider* slider = c.tenths
            ? (wxSlider*)new BulkEditSliderF1(PanelBeam, wxNewId(), c.def, c.min, c.max, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, "ID_SLIDER_MH" + name)
            : (wxSlider*)new BulkEditSlider(PanelBeam, wxNewId(), c.def, c.min, c.max, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, "ID_SLIDER_MH" + name);
        grid->Add(slider, 1, wxALL | wxEXPAND, 2);
        auto* vc = new BulkEditValueCurveButton(PanelBeam, wxNewId(), GetValueCurveNotSelectedBitmap(), wxDefaultPosition, wxDefaultSize, wxBU_AUTODRAW | wxBORDER_NONE, wxDefaultValidator, "ID_VALUECURVE_MH" + name);
        vc->GetValue()->SetLimits(c.min, c.max);
        if (c.tenths) {
            vc->GetValue()->SetDivisor(MOVING_HEAD_STROBE_DIVISOR);
        }
        grid->Add(vc, 0, wxALL | wxALIGN_CENTER_HORIZONTAL | wxALIGN_CENTER_VERTICAL, 0);
        wxString text = c.tenths ? wxString::Format("%3.1f", c.def / 10.0) : wxString::Format("%d", c.def);
        auto* tc = new BulkEditTextCtrl(PanelBeam, wxNewId(), text, wxDefaultPosition, wxDLG_UNIT(PanelBeam, wxSize(25, -1)), wxTE_PROCESS_ENTER, wxDefaultValidator, "IDD_TEXTCTRL_MH" + name);
        grid->Add(tc, 0, wxALL | wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL, 2);

        Connect(cb->GetId(), wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&MovingHeadPanel::OnCheckBox_MHBeamClick);
        Connect(vc->GetId(), wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&MovingHeadPanel::OnVCButtonClick);
    }
    outer->Add(grid, 1, wxALL | wxEXPAND, 2);
    PanelBeam->SetSizer(outer);
    outer->Fit(PanelBeam);
    outer->SetSizeHints(PanelBeam);
    // after Control, before Link
    Notebook1->InsertPage(5, PanelBeam, _("Beam"), false);
}

void MovingHeadPanel::ResetBeamControls()
{
    for (const auto& row : kSlotRows) {
        const char* g = row.name;
        UpdateCheckbox(std::string("MH") + g + "Enable", false);
        if (auto* combo = (wxComboBox*)FindWindowByName(wxString("ID_TEXTCTRL_MH") + g)) {
            combo->ChangeValue(wxEmptyString);
        }
    }
    for (const auto& c : kBeamControls) {
        const std::string name = c.name;
        UpdateCheckbox("MH" + name + "Enable", false);
        BulkEditValueCurveButton* vc = (BulkEditValueCurveButton*)(this->FindWindowByName("ID_VALUECURVE_MH" + name));
        if (vc != nullptr) {
            vc->SetActive(false);
        }
        EnableFixedValueControl(name);
        wxSlider* slider = (wxSlider*)(this->FindWindowByName("ID_SLIDER_MH" + name));
        if (slider != nullptr) {
            SetSliderValue(slider, c.def);
        }
    }
}

void MovingHeadPanel::UpdateBeamSettings()
{
    if (recall) return;

    RemoveSettings(beamsettings);

    for (int i = 1; i <= 8; ++i) {
        wxCheckBox* checkbox = (wxCheckBox*)(this->FindWindowByName(wxString::Format("IDD_CHECKBOX_MH%d", i)));
        if (checkbox == nullptr || !checkbox->IsChecked()) {
            continue;
        }
        wxTextCtrl* mh_textbox = (wxTextCtrl*)(this->FindWindowByName(wxString::Format("ID_TEXTCTRL_MH%d_Settings", i)));
        if (mh_textbox == nullptr) {
            continue;
        }
        std::string mh_settings = mh_textbox->GetValue().ToStdString();
        for (const auto& c : kBeamControls) {
            wxCheckBox* enable = (wxCheckBox*)(this->FindWindowByName(wxString("ID_CHECKBOX_MH") + c.name + "Enable"));
            if (enable != nullptr && enable->IsChecked()) {
                AddSetting(c.name, c.name, mh_settings);
            }
        }
        for (const auto& row : kSlotRows) {
            const char* g = row.name;
            wxCheckBox* enable = (wxCheckBox*)(this->FindWindowByName(wxString("ID_CHECKBOX_MH") + g + "Enable"));
            wxComboBox* combo = (wxComboBox*)(this->FindWindowByName(wxString("ID_TEXTCTRL_MH") + g));
            if (enable == nullptr || !enable->IsChecked() || combo == nullptr) {
                continue;
            }
            // ';' separates commands, so a slot name can't carry one
            std::string slot = combo->GetValue().ToStdString();
            std::replace(slot.begin(), slot.end(), ';', ' ');
            if (!slot.empty()) {
                if (!mh_settings.empty()) {
                    mh_settings += ";";
                }
                mh_settings += std::string(g) + ": " + slot;
            }
        }
        mh_textbox->SetValue(mh_settings);
    }
    UpdateStatusPanel();
}

void MovingHeadPanel::OnCheckBox_MHBeamClick(wxCommandEvent& event)
{
    UpdateBeamSettings();
    FireChangeEvent();
}

void MovingHeadPanel::OnComboBox_MHGobo(wxCommandEvent& event)
{
    if (recall) return;
    // picking a gobo turns its wheel on
    if (auto* combo = dynamic_cast<wxComboBox*>(event.GetEventObject())) {
        std::string g = combo->GetName().Mid(wxString("ID_TEXTCTRL_MH").length()).ToStdString(); // "Gobo1", "Prism"
        if (!combo->GetValue().IsEmpty()) {
            UpdateCheckbox("MH" + g + "Enable", true);
        }
    }
    UpdateBeamSettings();
    FireChangeEvent();
}

void MovingHeadPanel::UpdateGoboChoices(const Model* model)
{
    // Clear() can send wxEVT_TEXT, which would drop the slot from the effect
    const bool was_recall = recall;
    recall = true;
    for (int w = 0; w < 2; ++w) {
        auto* combo = (wxComboBox*)FindWindowByName(wxString::Format("ID_TEXTCTRL_MHGobo%d", w + 1));
        if (combo == nullptr) {
            continue;
        }
        wxString current = combo->GetValue();
        combo->Clear();
        for (const auto& n : MovingHeadEffect::GoboSlotNames(model, w)) {
            combo->Append(n);
        }
        combo->ChangeValue(current);
    }
    if (auto* combo = (wxComboBox*)FindWindowByName("ID_TEXTCTRL_MHPrism")) {
        wxString current = combo->GetValue();
        combo->Clear();
        for (const auto& n : MovingHeadEffect::PrismSlotNames(model)) {
            combo->Append(n);
        }
        combo->ChangeValue(current);
    }
    recall = was_recall;
}
static std::list<std::string> patternsettings = {"Pattern", "PatternWidth", "PatternHeight", "PatternXOffset", "PatternYOffset",
                                                 "PatternRotation", "PatternRotation VC", "PatternStartOffset", "PatternPhaseOffset",
                                                 "PatternXFreq", "PatternYFreq", "PatternXPhase", "PatternYPhase" };

void MovingHeadPanel::UpdateMHSettings()
{
    if( recall ) return;

    if( !presets_loaded ) { // I'd like to do this during construction but apparently the current directory is not set yet
        PopulatePresets();
        presets_loaded = !xLightsFrame::CurrentDir.empty(); // don't lock out if show folder wasn't set yet
        if (!IsShownOnScreen()) {
            return;
        }
        FlexGridSizer_Main->SetSizeHints(this);
        PanelPosition->FitInside();
        PanelPathing->FitInside();
        PanelPattern->FitInside();
        PanelDimmer->FitInside();
        PanelBeam->FitInside();
        Layout();
        Refresh();
    }

    UpdateColorPanel();

    RemoveSettings(possettings);

    std::string headset = xlEMPTY_STRING;

    // build a string with the selected moving heads
    bool add_comma = false;
    headset = "Heads:";
    for( int i = 1; i <= 8; ++i ) {
        wxString checkbox_ctrl = wxString::Format("IDD_CHECKBOX_MH%d", i);
        wxCheckBox* checkbox = (wxCheckBox*)(this->FindWindowByName(checkbox_ctrl));
        if( checkbox != nullptr ) {
            if( checkbox->IsChecked() ) {
                if( add_comma ) {
                    headset += ",";
                } else {
                    headset += " ";
                }
                int fixture_num = 1;
                auto models = GetActiveModels();
                for (const auto& it : models) {
                    if (it->GetDisplayAs() == DisplayAsType::DmxMovingHeadAdv || it->GetDisplayAs() == DisplayAsType::DmxMovingHead) {
                        DmxMovingHeadComm* mhead = (DmxMovingHeadComm*)it;
                        if( mhead->GetFixtureVal() == i ) {
                            fixture_num = mhead->GetFixtureVal();
                        }
                    }
                }
                headset += wxString::Format("%d", fixture_num);
                add_comma = true;
            }
        }
    }

    for( int i = 1; i <= 8; ++i ) {
        wxString checkbox_ctrl = wxString::Format("IDD_CHECKBOX_MH%d", i);
        wxCheckBox* checkbox = (wxCheckBox*)(this->FindWindowByName(checkbox_ctrl));
        if( checkbox != nullptr ) {
            if( checkbox->IsChecked() ) {
                wxString textbox_ctrl = wxString::Format("ID_TEXTCTRL_MH%d_Settings", i);
                wxTextCtrl* mh_textbox = (wxTextCtrl*)(this->FindWindowByName(textbox_ctrl));
                if( mh_textbox != nullptr ) {
                    std::string mh_settings = mh_textbox->GetValue();

                    AddSetting( "Pan", "Pan", mh_settings );
                    AddSetting( "Tilt", "Tilt", mh_settings );
                    AddSetting( "PanOffset", "PanOffset", mh_settings );
                    AddSetting( "TiltOffset", "TiltOffset", mh_settings );
                    AddSetting( "Groupings", "Groupings", mh_settings );
                    AddSetting( "Cycles", "Cycles", mh_settings );
                    mh_settings += ";";
                    mh_settings += headset;

                    // update the settings textbox
                    mh_textbox->SetValue(mh_settings);
                }
            }
        }
    }
    UpdateStatusPanel();
}

void MovingHeadPanel::UpdateColorSettings()
{
    if( recall ) return;

    bool rgb_active = false;
    bool wheel_active = false;
    std::string color_text{xlEMPTY_STRING};
    std::string wheel_text{xlEMPTY_STRING};

    RemoveSettings(colorsettings);

    if( m_rgbColorPanel != nullptr && m_rgbColorPanel->HasColour() ) {
        color_text = m_rgbColorPanel->GetColour();
        rgb_active = true;
    }

    if( m_wheelColorPanel != nullptr && m_wheelColorPanel->HasColour() && Notebook2->GetPageCount() > 1 ) {
        wheel_text = m_wheelColorPanel->GetColour();
        wheel_active = true;
    }

    bool shutter_enable = CheckBox_MHShutterEnable->IsChecked();

    if( color_text != xlEMPTY_STRING || wheel_text != xlEMPTY_STRING || shutter_enable ) {
        for( int i = 1; i <= 8; ++i ) {
            wxString checkbox_ctrl = wxString::Format("IDD_CHECKBOX_MH%d", i);
            wxCheckBox* checkbox = (wxCheckBox*)(this->FindWindowByName(checkbox_ctrl));
            if( checkbox != nullptr ) {
                if( checkbox->IsChecked() ) {
                    wxString textbox_ctrl = wxString::Format("ID_TEXTCTRL_MH%d_Settings", i);
                    wxTextCtrl* mh_textbox = (wxTextCtrl*)(this->FindWindowByName(textbox_ctrl));
                    if( mh_textbox != nullptr ) {
                        std::string mh_settings = mh_textbox->GetValue();
                        if( rgb_active ) {
                            mh_settings += ";";
                            mh_settings += color_text;
                        }
                        if( wheel_active ) {
                            mh_settings += ";";
                            mh_settings += wheel_text;
                            if (CheckBoxAutoShutter->IsChecked()) {
                                mh_settings += ";AutoShutter: true";
                            }
                        }
                        if( shutter_enable ) {
                            mh_settings += ";Shutter: On";
                        }
                        mh_textbox->SetValue(mh_settings);
                    }
                }
            }
        }
    }
}

void MovingHeadPanel::UpdatePathSettings()
{
    if( recall ) return;

    RemoveSettings(pathsettings);

    for( int i = 1; i <= 8; ++i ) {
        wxString checkbox_ctrl = wxString::Format("IDD_CHECKBOX_MH%d", i);
        wxCheckBox* checkbox = (wxCheckBox*)(this->FindWindowByName(checkbox_ctrl));
        if( checkbox != nullptr ) {
            if( checkbox->IsChecked() ) {
                wxString textbox_ctrl = wxString::Format("ID_TEXTCTRL_MH%d_Settings", i);
                wxTextCtrl* mh_textbox = (wxTextCtrl*)(this->FindWindowByName(textbox_ctrl));
                if( mh_textbox != nullptr ) {
                    std::string mh_settings = mh_textbox->GetValue();

                    // See if there are any path segments
                    if( m_sketch.getLength() > 0.0 ) {
                        AddPath( mh_settings );
                        AddSetting( "PathScale", "PathScale", mh_settings );
                        AddSetting( "TimeOffset", "TimeOffset", mh_settings );

                        // See if pan path is ignored
                        checkbox = (wxCheckBox*)(this->FindWindowByName("ID_CHECKBOX_MHIgnorePan"));
                        if( checkbox != nullptr ) {
                            if( checkbox->IsChecked() ) {
                                mh_settings += ";IgnorePan: ";
                            }
                        }

                        // See if tilt path is ignored
                        checkbox = (wxCheckBox*)(this->FindWindowByName("ID_CHECKBOX_MHIgnoreTilt"));
                        if( checkbox != nullptr ) {
                            if( checkbox->IsChecked() ) {
                                mh_settings += ";IgnoreTilt: ";
                            }
                        }

                        // update the settings textbox
                        mh_textbox->SetValue(mh_settings);
                    }
                }
            }
        }
    }
    UpdatePathBehindWarning();
}

void MovingHeadPanel::UpdatePatternSettings()
{
    if( recall ) return;

    RemoveSettings(patternsettings);

    wxCheckBox* enable = (wxCheckBox*)(this->FindWindowByName("ID_CHECKBOX_MHPatternEnable"));
    bool active = (enable != nullptr) && enable->IsChecked();
    if( !active ) {
        UpdateStatusPanel();
        return;
    }

    wxChoice* shape = (wxChoice*)(this->FindWindowByName("ID_CHOICE_MHPattern"));
    std::string algorithm = (shape != nullptr) ? shape->GetStringSelection().ToStdString() : "Circle";
    if( algorithm == xlEMPTY_STRING ) {
        algorithm = "Circle";
    }

    for( int i = 1; i <= 8; ++i ) {
        wxString checkbox_ctrl = wxString::Format("IDD_CHECKBOX_MH%d", i);
        wxCheckBox* checkbox = (wxCheckBox*)(this->FindWindowByName(checkbox_ctrl));
        if( checkbox != nullptr && checkbox->IsChecked() ) {
            wxString textbox_ctrl = wxString::Format("ID_TEXTCTRL_MH%d_Settings", i);
            wxTextCtrl* mh_textbox = (wxTextCtrl*)(this->FindWindowByName(textbox_ctrl));
            if( mh_textbox != nullptr ) {
                std::string mh_settings = mh_textbox->GetValue();
                if( mh_settings != xlEMPTY_STRING ) {
                    mh_settings += ";";
                }
                mh_settings += "Pattern: " + algorithm;
                AddSetting( "PatternWidth", "PatternWidth", mh_settings );
                AddSetting( "PatternHeight", "PatternHeight", mh_settings );
                AddSetting( "PatternXOffset", "PatternXOffset", mh_settings );
                AddSetting( "PatternYOffset", "PatternYOffset", mh_settings );
                AddSetting( "PatternRotation", "PatternRotation", mh_settings );
                AddSetting( "PatternStartOffset", "PatternStartOffset", mh_settings );
                AddSetting( "PatternPhaseOffset", "PatternPhaseOffset", mh_settings );
                AddSetting( "PatternXFreq", "PatternXFreq", mh_settings );
                AddSetting( "PatternYFreq", "PatternYFreq", mh_settings );
                AddSetting( "PatternXPhase", "PatternXPhase", mh_settings );
                AddSetting( "PatternYPhase", "PatternYPhase", mh_settings );
                mh_textbox->SetValue(mh_settings);
            }
        }
    }
    UpdateStatusPanel();
}

void MovingHeadPanel::OnChoice_MHPatternSelect(wxCommandEvent& event)
{
    UpdatePatternControlState();
    UpdatePatternSettings();
    FireChangeEvent();
}

void MovingHeadPanel::OnCheckBox_MHPatternEnableClick(wxCommandEvent& event)
{
    UpdatePatternSettings();
    FireChangeEvent();
}

void MovingHeadPanel::OnCheckBox_MHLinkToNextClick(wxCommandEvent& event)
{
    UpdateLinkTabState();
    if( CheckBox_MHLinkToNext->IsChecked() ) {
        if (m_movingHeadDimmerPanel != nullptr) {
            m_movingHeadDimmerPanel->SetDimmerCommands("0.0,0.0,1.0,0.0");
        }
        SyncLinkToNext(); // also fires the change event
    } else {
        // Clear the preview so it doesn't keep showing the last-synced position/heads
        // now that Link is off and that text no longer describes anything real.
        if (StaticText_MHLinkPreview != nullptr) {
            StaticText_MHLinkPreview->SetLabel(wxEmptyString);
            PanelLink->FitInside();
        }
        FireChangeEvent();
    }
}

// The Link feature fully owns Pan/Tilt/Dimmer for linked heads and forces them on every
// resync (see ApplyLinkedHeadPosition), so edits made on those tabs would appear to
// silently vanish -- gray them out while linked, with a "(Linked)" tab-text suffix so
// it's obvious why.
void MovingHeadPanel::UpdateLinkTabState()
{
    UpdateLinkTabState(HasActiveFixture());
}

void MovingHeadPanel::UpdateLinkTabState(bool anyFixtureActive)
{
    bool linked = CheckBox_MHLinkToNext != nullptr && CheckBox_MHLinkToNext->IsChecked();
    if (PanelPathing != nullptr) {
        PanelPathing->Enable(!linked && anyFixtureActive);
        int idx = Notebook1->FindPage(PanelPathing);
        if (idx != wxNOT_FOUND) Notebook1->SetPageText(idx, linked ? _("Pathing (Linked)") : _("Pathing"));
    }
    if (PanelPattern != nullptr) {
        PanelPattern->Enable(!linked && anyFixtureActive);
        int idx = Notebook1->FindPage(PanelPattern);
        if (idx != wxNOT_FOUND) Notebook1->SetPageText(idx, linked ? _("Pattern (Linked)") : _("Pattern"));
    }
    if (PanelDimmer != nullptr) {
        PanelDimmer->Enable(!linked && anyFixtureActive);
        int idx = Notebook1->FindPage(PanelDimmer);
        if (idx != wxNOT_FOUND) Notebook1->SetPageText(idx, linked ? _("Dimmer (Linked)") : _("Dimmer"));
    }
}

// Commands that define a head's Pan/Tilt at all (raw value, VC, offsets, path or
// pattern driven) are stripped before splicing in the linked static Pan/Tilt so the
// head unconditionally ends the effect at the next effect's computed start position,
// regardless of how this effect was originally driving it.
static std::list<std::string> linkedPositionOverrideSettings = {
    "Pan", "Tilt", "Pan VC", "Tilt VC", "PanOffset", "TiltOffset", "PanOffset VC", "TiltOffset VC",
    "Path", "PathScale", "PathScale VC", "TimeOffset", "TimeOffset VC", "IgnorePan", "IgnoreTilt",
    "Pattern", "PatternWidth", "PatternHeight", "PatternXOffset", "PatternYOffset",
    "PatternRotation", "PatternRotation VC", "PatternStartOffset", "PatternPhaseOffset",
    "PatternXFreq", "PatternYFreq", "PatternXPhase", "PatternYPhase"
};

void MovingHeadPanel::ApplyLinkedHeadPosition(int headNum, float pan, float tilt, const std::string& next_head_settings)
{
    wxString textbox_ctrl = wxString::Format("ID_TEXTCTRL_MH%d_Settings", headNum);
    wxTextCtrl* mh_textbox = (wxTextCtrl*)(this->FindWindowByName(textbox_ctrl));
    if( mh_textbox == nullptr ) return;

    std::string mh_settings = mh_textbox->GetValue();

    // Carry over the next effect's color -- RGB ("Color") or color wheel ("Wheel") setting
    // -- so the head is already showing the right color once Link brings it to life, instead
    // of flashing whatever color this effect last had. Never carry "Shutter"/"AutoShutter":
    // Link's whole point is to keep the head dark (Dimmer forced to 0 below) until the next
    // effect actually opens it, so copying a shutter-open command here would undo that.
    wxArrayString next_cmds = wxSplit(next_head_settings, ';');
    wxArrayString color_cmds_to_copy;
    for (size_t j = 0; j < next_cmds.size(); ++j) {
        std::string cmd = next_cmds[j];
        if( cmd == xlEMPTY_STRING ) continue;
        int pos = cmd.find(":");
        std::string cmd_type = cmd.substr(0, pos);
        if( cmd_type == "Color" || cmd_type == "Wheel" ) {
            color_cmds_to_copy.Add(next_cmds[j]);
        }
    }

    // Strip any existing position-defining commands (and any existing Dimmer curve --
    // Link's whole point is to keep the head dark while it moves into position for the
    // next effect, so the entire effect is forced off, not just its last handle), then
    // splice in a plain static Pan/Tilt override and a flat-zero Dimmer curve. Also strip
    // any existing Color/Wheel so the copied-in one above isn't appended alongside a stale one.
    wxArrayString all_cmds = wxSplit(mh_settings, ';');
    wxArrayString updated_cmds;
    for (size_t j = 0; j < all_cmds.size(); ++j) {
        std::string cmd = all_cmds[j];
        if( cmd == xlEMPTY_STRING ) continue;
        int pos = cmd.find(":");
        std::string cmd_type = cmd.substr(0, pos);
        if( cmd_type == "Dimmer" || cmd_type == "Color" || cmd_type == "Wheel" ) continue;
        bool found = (std::find(linkedPositionOverrideSettings.begin(), linkedPositionOverrideSettings.end(), cmd_type) != linkedPositionOverrideSettings.end());
        if( !found ) {
            updated_cmds.Add(all_cmds[j]);
        }
    }

    updated_cmds.Add(wxString::Format("Pan: %.1f", pan));
    updated_cmds.Add(wxString::Format("Tilt: %.1f", tilt));
    updated_cmds.Add("Dimmer: 0.0,0.0,1.0,0.0");
    for (size_t j = 0; j < color_cmds_to_copy.size(); ++j) {
        updated_cmds.Add(color_cmds_to_copy[j]);
    }

    mh_textbox->SetValue(wxJoin(updated_cmds, ';'));
}

void MovingHeadPanel::SyncLinkToNext()
{
    // IsHeadActive() reflects the fixture checkboxes, which are UI-only state that
    // ValidateWindow deliberately does NOT resync when a different effect is selected
    // (see the disabled auto-check block above it) -- they can be left over from
    // whatever head was last clicked/edited, on a completely different effect. So a
    // checked box is not reliable evidence of which heads *this* effect defines right
    // after a reselect/drag/move: relying on it alone can point Link at the wrong (empty)
    // head slot in the next effect and wrongly report "no defined position". But we also
    // can't drop the checkboxes entirely -- a blank "warmup" effect with no per-head data
    // yet, whose only signal of intent is which heads are checked, is a real use case for
    // this feature. So for a fixture group, take the union: any head that already has
    // settings on this effect (ground truth), plus any head that's checked (intent for an
    // otherwise-blank effect). For a single model, trust the model's actual
    // GetFixtureVal() instead of either signal.
    std::vector<int> heads_to_sync;
    auto models_for_sync = GetActiveModels();
    if (models_for_sync.size() == 1) {
        auto sync_model = models_for_sync.front();
        if (sync_model->GetDisplayAs() == DisplayAsType::DmxMovingHeadAdv ||
            sync_model->GetDisplayAs() == DisplayAsType::DmxMovingHead) {
            auto mh = dynamic_cast<const DmxMovingHeadComm*>(sync_model);
            if (mh != nullptr) {
                heads_to_sync.push_back(mh->GetFixtureVal());
            }
        }
    }
    if (heads_to_sync.empty()) {
        for (int i = 1; i <= 8; ++i) {
            wxString textbox_ctrl = wxString::Format("ID_TEXTCTRL_MH%d_Settings", i);
            wxTextCtrl* mh_textbox = (wxTextCtrl*)(this->FindWindowByName(textbox_ctrl));
            bool has_settings = mh_textbox != nullptr && !mh_textbox->GetValue().IsEmpty();
            if (has_settings || IsHeadActive(i)) {
                heads_to_sync.push_back(i);
            }
        }
    }

    bool found_next = false;
    bool next_is_moving_head = false;
    wxArrayString preview_lines;
    int refreshed_head = -1;

    xLightsApp::GetFrame()->CallOnEffectAfterSelected([this, &found_next, &next_is_moving_head, &preview_lines, &heads_to_sync, &models_for_sync, &refreshed_head](Effect* ef) {
        found_next = true;
        if (ef == nullptr || ef->GetEffectIndex() != EffectManager::eff_MOVINGHEAD) {
            return false;
        }
        next_is_moving_head = true;

        bool next_single_model = models_for_sync.size() == 1;
        for (int i : heads_to_sync) {
            std::string next_head_settings = ef->GetSettings().Get("E_TEXTCTRL_MH" + std::to_string(i) + "_Settings", "");
            if (next_head_settings.empty() && next_single_model) {
                // The next effect may be an un-remapped copy/paste from a different
                // fixture model: ValidateWindow's fixture-remap block only moves an
                // effect's data into the correct MH<fixture>_Settings slot once that
                // effect itself gets selected, and CheckEffectSettings does nothing
                // equivalent at load/paste time. For a single-model row there's only
                // ever one real head, so fall back to whichever slot actually has data
                // rather than reporting a false "no defined position".
                for (int j = 1; j <= 8 && next_head_settings.empty(); ++j) {
                    if (j == i) continue;
                    next_head_settings = ef->GetSettings().Get("E_TEXTCTRL_MH" + std::to_string(j) + "_Settings", "");
                }
            }
            float pan = 0.0f, tilt = 0.0f;
            if (MovingHeadEffect::GetHeadStartPosition(next_head_settings, i, ef->GetStartTimeMS(), ef->GetEndTimeMS(), pan, tilt)) {
                ApplyLinkedHeadPosition(i, pan, tilt, next_head_settings);
                preview_lines.Add(wxString::Format("Head %d: Pan %.1f deg / Tilt %.1f deg", i, pan, tilt));
                if (refreshed_head == -1) refreshed_head = i;
            } else {
                preview_lines.Add(wxString::Format("Head %d: next effect has no defined position", i));
            }
        }

        // We only ever read the next effect's settings, never mutate it, so there is
        // never an undo step to capture for it.
        return false;
    });

    // ApplyLinkedHeadPosition only writes the hidden per-head settings textctrl. The
    // visible Position/Dimmer tab widgets (sliders, spinners, the dimmer curve editor)
    // are otherwise only refreshed from that text via RecallSettings, which runs once
    // per effect-(re)selection in ValidateWindow's "all_same" block -- and that already
    // ran *before* this sync, off the pre-link settings. Re-run it now so the visible
    // controls (and the Status tab) show what we just linked in, instead of stale
    // pre-link values until the user clicks to another effect and back.
    if (refreshed_head != -1) {
        wxString textbox_ctrl = wxString::Format("ID_TEXTCTRL_MH%d_Settings", refreshed_head);
        wxTextCtrl* mh_textbox = (wxTextCtrl*)(this->FindWindowByName(textbox_ctrl));
        if (mh_textbox != nullptr) {
            RecallSettings(mh_textbox->GetValue().ToStdString());
        }
    }

    wxString preview;
    if (!found_next) {
        preview = _("No following Moving Head effect on this row");
    } else if (!next_is_moving_head) {
        preview = _("Next effect is not a Moving Head effect");
    } else if (preview_lines.empty()) {
        preview = _("No active heads");
    } else {
        preview = wxJoin(preview_lines, '\n');
    }
    if (StaticText_MHLinkPreview != nullptr) {
        StaticText_MHLinkPreview->SetLabel(preview);
        PanelLink->FitInside();
    }

    UpdateStatusPanel();
    FireChangeEvent();
}

void MovingHeadPanel::UpdateDimmerSettings()
{
    if( recall ) return;

    std::string dimmer_text{xlEMPTY_STRING};

    RemoveSettings(dimmersettings);

    if( m_movingHeadDimmerPanel != nullptr ) {
        dimmer_text = m_movingHeadDimmerPanel->GetDimmerCommands();
    }

    if( dimmer_text != xlEMPTY_STRING ) {
        for( int i = 1; i <= 8; ++i ) {
            wxString checkbox_ctrl = wxString::Format("IDD_CHECKBOX_MH%d", i);
            wxCheckBox* checkbox = (wxCheckBox*)(this->FindWindowByName(checkbox_ctrl));
            if( checkbox != nullptr ) {
                if( checkbox->IsChecked() ) {
                    wxString textbox_ctrl = wxString::Format("ID_TEXTCTRL_MH%d_Settings", i);
                    wxTextCtrl* mh_textbox = (wxTextCtrl*)(this->FindWindowByName(textbox_ctrl));
                    if( mh_textbox != nullptr ) {
                        std::string mh_settings = mh_textbox->GetValue();
                        mh_settings += ";";
                        mh_settings += dimmer_text;
                        mh_textbox->SetValue(mh_settings);
                    }
                }
            }
        }
    }
}

void MovingHeadPanel::UpdateStatusPanel()
{
    bool headselect_set = false;
    bool hasrealvalues = false;
    GetFixturesGroups();
    Button_All->SetBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE));
    Button_None->SetBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE));
    Button_Evens->SetBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE));
    Button_Odds->SetBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE));
    Button_Left->SetBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE));
    Button_Right->SetBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE));
    wxColor btntext(0, 0, 0);
    if (IsDarkMode()) {
        btntext = wxColor (255, 255, 255);
    }
    Button_All->SetForegroundColour(wxColour(btntext));
    Button_None->SetForegroundColour(wxColour(btntext));
    Button_Evens->SetForegroundColour(wxColour(btntext));
    Button_Odds->SetForegroundColour(wxColour(btntext));
    Button_Left->SetForegroundColour(wxColour(btntext));
    Button_Right->SetForegroundColour(wxColour(btntext));

    std::string all_settings = xlEMPTY_STRING;
    // Link is a single effect-wide checkbox, not per-fixture data parsed out of an
    // MHx_Settings string, so it's reported once here rather than inside the per-head loop below.
    if (CheckBox_MHLinkToNext != nullptr && CheckBox_MHLinkToNext->IsChecked()) {
        all_settings += "Link: Active\n\n";
    }
    for( int i = 1; i <= 8; ++i ) {
        wxString textbox_ctrl = wxString::Format("ID_TEXTCTRL_MH%d_Settings", i);
        wxTextCtrl* mh_textbox = (wxTextCtrl*)(this->FindWindowByName(textbox_ctrl));
        if( mh_textbox != nullptr ) {
            std::string mh_settings = mh_textbox->GetValue();
            if( mh_settings != xlEMPTY_STRING ) {
                wxString settings = wxString::Format("MH%d:\n", i);
                all_settings += settings;
                wxArrayString all_cmds = wxSplit(mh_settings, ';');
                bool pos_set = false;
                bool path_set = false;
                bool color_set = false;
                bool dimmer_set = false;
                bool pattern_set = false;
                std::string pattern_name;
                hasrealvalues = false;
                for (size_t j = 0; j < all_cmds.size(); ++j )
                {
                    std::string cmd = all_cmds[j];
                    if( cmd == xlEMPTY_STRING ) continue;
                    std::string cmd_type;
                    std::string cmd_value;
                    MovingHeadEffect::SplitCommand(cmd, cmd_type, cmd_value);
                    if (cmd_type == "Pan" || cmd_type == "Pan VC") {
                        pos_set = true;
                        if (cmd != "Pan: 0.0")
                            hasrealvalues = true;
                    } else if (cmd_type == "Tilt" || cmd_type == "Tilt VC") {
                        pos_set = true;
                        if (cmd != "Tilt: 0.0")
                            hasrealvalues = true;
                    } else if (cmd_type == "PanOffset") {
                        pos_set = true;
                        if (cmd != "PanOffset: 0.0")
                            hasrealvalues = true;
                    } else if (cmd_type == "TiltOffset") {
                        pos_set = true;
                        if (cmd != "TiltOffset: 0.0")
                            hasrealvalues = true;
                    } else if (cmd_type == "Path") {
                        path_set = true;
                    } else if (cmd_type == "Pattern") {
                        pattern_set = true;
                        pattern_name = cmd_value;
                    } else if (cmd_type == "Color") {
                        color_set = true;
                    } else if (cmd_type == "Dimmer") {
                        dimmer_set = true;
                    } else if (cmd_type == "Heads") {
                        std::string hascmd_heads = cmd_value;
                        if (hasrealvalues && headselect_set == false) {
                            /*
                            auto setMH = wxSplit(hascmd_heads, ',');
                            for (auto i = 0; i < setMH.size(); i++) {
                                wxString checkbox_ctrl = wxString::Format("IDD_CHECKBOX_MH%s", setMH[i]);
                                wxCheckBox* checkbox = (wxCheckBox*)(FindWindowByName(checkbox_ctrl));
                                if (checkbox != nullptr) {
                                    checkbox->SetValue(true);
                                }
                            }
                            */
                            headselect_set = true;
                        }
                        // Gil - turning this off until we can find a way to prevent the button from staying permanently highlighted
                        /*if (hasrealvalues) {
                            if (hascmd_heads == mh_evens) {
                                Button_Evens->SetBackgroundColour(*wxBLUE);
                                Button_Evens->SetForegroundColour(wxColour(255,255,255));
                            } else if (hascmd_heads == mh_odds) {
                                Button_Odds->SetBackgroundColour(*wxBLUE);
                                Button_Odds->SetForegroundColour(wxColour(255,255,255));
                            } else if (hascmd_heads == mh_all) {
                                Button_All->SetBackgroundColour(*wxBLUE);
                                Button_All->SetForegroundColour(wxColour(255,255,255));
                            }
                        }*/
                    }
                }
                if (pos_set) {
                    all_settings += "Position: ";
                    for (size_t j = 0; j < all_cmds.size(); ++j )
                    {
                        std::string cmd = all_cmds[j];
                        if( cmd == xlEMPTY_STRING ) continue;
                        int pos = cmd.find(":");
                        std::string cmd_type = cmd.substr(0, pos);
                        int vc_pos = cmd_type.find("VC");
                        if (vc_pos >= 0) {
                            all_settings += cmd_type + " ";
                        } else {
                            bool found = (std::find(possettings.begin(), possettings.end(), cmd_type) != possettings.end());
                            if( found ) {
                                all_settings += (all_cmds[j]) + " ";
                            }
                        }
                    }
                    all_settings += "\n";
                }
                if (path_set) {
                    all_settings += "Path: Active\n";
                }
                if (pattern_set) {
                    all_settings += "Pattern: " + pattern_name + "\n";
                }
                if (color_set) {
                    all_settings += "Color: Active\n";
                }
                if (dimmer_set) {
                    all_settings += "Dimmer: Active\n";
                }
                all_settings += "\n";
            }
        }
    }
    TextCtrl_Status->SetValue(all_settings);
}

// Added special case to remove all path settings at once so we don't have to search several times
void MovingHeadPanel::RemoveSettings(std::list<std::string>& settings)
{
    for( int i = 1; i <= 8; ++i ) {
        wxString checkbox_ctrl = wxString::Format("IDD_CHECKBOX_MH%d", i);
        wxCheckBox* checkbox = (wxCheckBox*)(this->FindWindowByName(checkbox_ctrl));
        if( checkbox != nullptr ) {
            if( checkbox->IsChecked() ) {
                wxString textbox_ctrl = wxString::Format("ID_TEXTCTRL_MH%d_Settings", i);
                wxTextCtrl* mh_textbox = (wxTextCtrl*)(this->FindWindowByName(textbox_ctrl));
                if( mh_textbox != nullptr ) {
                    std::string mh_settings = mh_textbox->GetValue();
                    if( mh_settings != xlEMPTY_STRING ) {
                        wxArrayString all_cmds = wxSplit(mh_settings, ';');
                        wxArrayString updated_cmds;
                        for (size_t j = 0; j < all_cmds.size(); ++j )
                        {
                            std::string cmd = all_cmds[j];
                            if( cmd == xlEMPTY_STRING ) continue;
                            int pos = cmd.find(":");
                            std::string cmd_type = cmd.substr(0, pos);
                            bool found = (std::find(settings.begin(), settings.end(), cmd_type) != settings.end());
                            if( !found ) {
                                updated_cmds.Add(all_cmds[j]);
                            }
                        }
                        mh_settings = wxJoin( updated_cmds, ';');
                        mh_textbox->SetValue(mh_settings);
                    }
                }
            }
        }
    }
}

// Pan/Tilt/PanOffset/TiltOffset/Groupings have no member pointer (only locals in the
// wxSmith constructor), so look them up by name.
void MovingHeadPanel::EnableFixedValueControl(const std::string& ctrl_name)
{
    wxTextCtrl* textbox = (wxTextCtrl*)(this->FindWindowByName("IDD_TEXTCTRL_MH" + ctrl_name));
    if (textbox != nullptr) textbox->Enable(true);
    wxSlider* slider = (wxSlider*)(this->FindWindowByName("ID_SLIDER_MH" + ctrl_name));
    if (slider != nullptr) slider->Enable(true);
}

void MovingHeadPanel::AddSetting(const std::string& name, const std::string& ctrl_name, std::string& mh_settings)
{
    // Decide VC-vs-fixed from the VC button's own active flag, not textbox->IsEnabled()
    // (which cascades from a disabled ancestor and misclassified unrelated controls).
    BulkEditValueCurveButton* vc_button = (BulkEditValueCurveButton*)(this->FindWindowByName("ID_VALUECURVE_MH" + ctrl_name));
    if( vc_button != nullptr && vc_button->GetValue() != nullptr && vc_button->GetValue()->IsActive() ) {
        AddValueCurve(vc_button->GetValue(), name + " VC", mh_settings);
    } else {
        AddTextbox("IDD_TEXTCTRL_MH" + ctrl_name, name, mh_settings);
    }
}

void MovingHeadPanel::AddPath(std::string& mh_settings)
{
    wxTextCtrl* textbox = (wxTextCtrl*)(this->FindWindowByName("ID_TEXTCTRL_MHPathDef"));
    if( textbox != nullptr ) {
        if( mh_settings != xlEMPTY_STRING ) {
            mh_settings += ";";
        }
        wxString value = wxString::Format("Path: ");
        std::string path_text = textbox->GetValue();
        std::replace( path_text.begin(), path_text.end(), ';', '@'); // custom value curves were using my delimiter
        mh_settings += value + path_text;
    }
}

void MovingHeadPanel::AddValueCurve(ValueCurve* vc, const std::string& name, std::string& mh_settings)
{
    if( mh_settings != xlEMPTY_STRING ) {
        mh_settings += ";";
    }
    std::string vc_text = vc->Serialise();
    std::replace( vc_text.begin(), vc_text.end(), ';', '@'); // custom value curves were using my delimiter
    wxString value = wxString::Format("%s: %s", name, vc_text);
    mh_settings += value;
}

void MovingHeadPanel::AddTextbox(const std::string& ctrl_id, const std::string& name, std::string& mh_settings)
{
    wxTextCtrl* textbox = (wxTextCtrl*)(this->FindWindowByName(ctrl_id));
    if( textbox != nullptr ) {
        if( mh_settings != xlEMPTY_STRING ) {
            mh_settings += ";";
        }
        wxString value = wxString::Format("%s: %s", name, textbox->GetValue());
        mh_settings += value;
    }
}

void MovingHeadPanel::UncheckAllFixtures()
{
    for( int i = 1; i <= 8; ++i ) {
        wxString checkbox_ctrl = wxString::Format("IDD_CHECKBOX_MH%d", i);
        wxCheckBox* checkbox = (wxCheckBox*)(this->FindWindowByName(checkbox_ctrl));
        if( checkbox != nullptr ) {
            checkbox->SetValue(false);
        }
    }
}

std::vector<int> MovingHeadPanel::GetCheckedFixtures() const
{
    std::vector<int> fixtures;
    for (int i = 1; i <= 8; ++i) {
        wxCheckBox* checkbox = (wxCheckBox*)(this->FindWindowByName(wxString::Format("IDD_CHECKBOX_MH%d", i)));
        if (checkbox != nullptr && checkbox->IsChecked()) {
            fixtures.push_back(i);
        }
    }
    return fixtures;
}

// Remove any existing "Name: ..." fragments in stripNames from a per-fixture settings
// blob (semicolon-separated "Name: value" commands, see RecallSettings) and append
// newFragment. Mirrors RemoveSettings()+AddSetting(), but operates on an arbitrary
// blob string instead of the live UI, so it can be used to patch other selected
// effects' settings during a bulk edit.
std::string MovingHeadPanel::MergeMHSettingFragment(const std::string& blob, const std::list<std::string>& stripNames, const std::string& newFragment)
{
    wxArrayString all_cmds = wxSplit(blob, ';');
    wxArrayString updated_cmds;
    for (size_t j = 0; j < all_cmds.size(); ++j) {
        std::string cmd = all_cmds[j].ToStdString();
        if (cmd == xlEMPTY_STRING) continue;
        size_t pos = cmd.find(":");
        std::string cmd_type = cmd.substr(0, pos);
        bool found = (std::find(stripNames.begin(), stripNames.end(), cmd_type) != stripNames.end());
        if (!found) {
            updated_cmds.Add(all_cmds[j]);
        }
    }
    if (newFragment != xlEMPTY_STRING) {
        updated_cmds.Add(newFragment);
    }
    return wxJoin(updated_cmds, ';').ToStdString();
}

// The Fixtures row is hidden entirely for a single (non-group) moving head model -- there
// is nothing to check, but there is exactly one implied head, so it counts as active --
// provided that model is actually a moving head (an effect dropped on some other model
// type has no fixture to control, so the panels must stay disabled).
// Otherwise at least one fixture must be checked, since that's what tells us which head(s)
// an edit -- bulk or otherwise -- should actually touch.
bool MovingHeadPanel::HasActiveFixture()
{
    auto models = GetActiveModels();
    if (models.size() == 1) {
        return dynamic_cast<DmxMovingHeadComm*>(models.front()) != nullptr;
    }
    return !GetCheckedFixtures().empty();
}

// The fixture(s) an edit -- bulk or otherwise -- made from this panel should be read
// from. For a group effect this is whatever's checked in the Fixtures row. For a single
// (non-group) model the Fixtures row is hidden/unused (see HasActiveFixture), but the
// edit still applies to that model's own implicit head, so fall back to its fixture
// number rather than reporting no source fixtures at all.
std::vector<int> MovingHeadPanel::GetSourceFixtures()
{
    auto models = GetActiveModels();
    if (models.size() == 1) {
        DmxMovingHeadComm* mhead = dynamic_cast<DmxMovingHeadComm*>(models.front());
        if (mhead != nullptr) {
            return { mhead->GetFixtureVal() };
        }
    }
    return GetCheckedFixtures();
}

bool MovingHeadPanel::IsBulkEditAllowed()
{
    return HasActiveFixture();
}

bool MovingHeadPanel::BulkEditApplySetting(const std::string& rawId, const std::string& value, ValueCurve* vc, const std::string& vcid)
{
    static const std::string SLIDER_PREFIX = "ID_SLIDER_MH";
    static const std::string CHECKBOX_PREFIX = "ID_CHECKBOX_MH";
    const bool isIgnore = rawId == "ID_CHECKBOX_MHIgnorePan" || rawId == "ID_CHECKBOX_MHIgnoreTilt";
    if (!isIgnore && rawId.rfind(SLIDER_PREFIX, 0) != 0) {
        return false;
    }
    std::string settingName = rawId.substr(isIgnore ? CHECKBOX_PREFIX.length() : SLIDER_PREFIX.length());

    // Only the Position and Pattern tab sliders are handled here -- these are the
    // "friendly" names used inside the per-fixture settings blobs (see possettings /
    // patternsettings above).
    static const std::set<std::string> handledSettings = {
        "Pan", "Tilt", "PanOffset", "TiltOffset", "Groupings", "Cycles",
        "PatternWidth", "PatternHeight", "PatternXOffset", "PatternYOffset",
        "PatternRotation", "PatternStartOffset", "PatternPhaseOffset",
        "PatternXFreq", "PatternYFreq", "PatternXPhase", "PatternYPhase",
        "Zoom", "Iris", "Focus", "Frost", "Strobe"
    };
    if (!isIgnore && handledSettings.find(settingName) == handledSettings.end()) {
        return false;
    }

    std::vector<int> sourceFixtures = GetSourceFixtures();
    if (sourceFixtures.empty()) {
        return true; // nothing to do -- IsBulkEditAllowed() should already have hidden the menu
    }

    // By the time we get here the caller (BulkEditSlider::OnSliderPopup) has already
    // pushed the new value into this panel's own slider/textbox/value-curve controls,
    // so read the correctly-formatted fragment value back from them rather than trying
    // to reformat "value" (which, for a plain int-named slider, is the raw unscaled
    // slider position, not the "12.3"-style text the settings blob expects).
    std::string fragmentName = settingName;
    std::string fragmentValue;
    if (isIgnore) {
        // The command's presence is the setting, see UpdatePathSettings().
    } else if (vc != nullptr && vc->IsActive()) {
        fragmentName += " VC";
        fragmentValue = vc->Serialise();
        std::replace(fragmentValue.begin(), fragmentValue.end(), ';', '@');
    } else {
        wxTextCtrl* t = (wxTextCtrl*)(this->FindWindowByName("IDD_TEXTCTRL_MH" + settingName));
        if (t == nullptr) {
            return true;
        }
        fragmentValue = t->GetValue().ToStdString();
    }
    std::string fragment = isIgnore && value != "1" ? xlEMPTY_STRING : fragmentName + ": " + fragmentValue;
    std::list<std::string> namesToStrip = { settingName, settingName + " VC" };

    xLightsFrame* frame = xLightsApp::GetFrame();

    // Match by fixture *number*, not by which effect the user happened to right-click.
    // A moving-head-group effect stores one settings blob per fixture number
    // (E_TEXTCTRL_MHn_Settings); a single (non-group) model effect only ever uses the
    // slot for its own fixture number. So: for a group target, apply to every checked
    // fixture; for a single-model target, apply only if that model's own fixture number
    // is one of the checked ones -- in both directions, group-source/single-target and
    // single-source/group-target.
    auto mutator = [frame, sourceFixtures, namesToStrip, fragment](Effect* targetEffect) -> bool {
        if (targetEffect == nullptr || targetEffect->GetParentEffectLayer() == nullptr) {
            return false;
        }
        Element* el = targetEffect->GetParentEffectLayer()->GetParentElement();
        if (el == nullptr) {
            return false;
        }
        Model* model = frame->GetModel(el->GetModelName());

        std::vector<int> targetFixtures;
        if (model != nullptr && model->GetDisplayAs() == DisplayAsType::ModelGroup) {
            targetFixtures = sourceFixtures;
        } else if (model != nullptr && (model->GetDisplayAs() == DisplayAsType::DmxMovingHeadAdv || model->GetDisplayAs() == DisplayAsType::DmxMovingHead)) {
            DmxMovingHeadComm* mhead = (DmxMovingHeadComm*)model;
            int fv = mhead->GetFixtureVal();
            if (fv >= 1 && fv <= 8 && std::find(sourceFixtures.begin(), sourceFixtures.end(), fv) != sourceFixtures.end()) {
                targetFixtures.push_back(fv);
            }
        }
        if (targetFixtures.empty()) {
            return false;
        }

        bool changed = false;
        SettingsMap& settings = targetEffect->GetSettings();
        for (int f : targetFixtures) {
            std::string key = "E_TEXTCTRL_MH" + std::to_string(f) + "_Settings";
            // Only touch fixtures the target effect already defines something for --
            // a bulk edit shouldn't invent a brand new head on an effect that never had one.
            if (!settings.Contains(key)) {
                continue;
            }
            std::string blob = settings.Get(key, "");
            std::string newBlob = MergeMHSettingFragment(blob, namesToStrip, fragment);
            if (newBlob != blob) {
                settings[key] = newBlob;
                changed = true;
            }
        }
        return changed;
    };

    frame->GetMainSequencer()->ApplyCallbackToSelected("Moving Head", mutator);

    if (isIgnore) {
        // Unlike a slider's text box, a checkbox set from code sends no event, so the
        // panel's own copy of the head settings doesn't have the change yet.
        for (int f : sourceFixtures) {
            auto* mh_textbox = dynamic_cast<wxTextCtrl*>(FindWindowByName(wxString::Format("ID_TEXTCTRL_MH%d_Settings", f)));
            if (mh_textbox != nullptr && !mh_textbox->GetValue().IsEmpty()) {
                mh_textbox->SetValue(MergeMHSettingFragment(mh_textbox->GetValue().ToStdString(), namesToStrip, fragment));
            }
        }
        UpdateStatusPanel();
    }

    return true;
}

void MovingHeadPanel::CheckAllFixtures(bool force) {
	if (recall && !force) return;
    auto models = GetActiveModels();

    for (const auto& it : models) {
        if (it->GetDisplayAs() == DisplayAsType::DmxMovingHeadAdv || it->GetDisplayAs() == DisplayAsType::DmxMovingHead) {
            DmxMovingHeadComm* mhead = (DmxMovingHeadComm*)it;
            int num = mhead->GetFixtureVal();
            wxString checkbox_ctrl = wxString::Format("IDD_CHECKBOX_MH%d", num);
            wxCheckBox* checkbox = (wxCheckBox*)(this->FindWindowByName(checkbox_ctrl));
            if (checkbox != nullptr) {
                checkbox->SetValue(true);
            }
        }
    }
}

void MovingHeadPanel::OnButton_AllClick(wxCommandEvent& event)
{
    auto models = GetActiveModels();
    bool selection_changed = false;

    for (const auto& it : models) {
        if (it->GetDisplayAs() == DisplayAsType::DmxMovingHeadAdv || it->GetDisplayAs() == DisplayAsType::DmxMovingHead) {
            DmxMovingHeadComm* mhead = (DmxMovingHeadComm*)it;
            int num = mhead->GetFixtureVal();
            wxString checkbox_ctrl = wxString::Format("IDD_CHECKBOX_MH%d", num);
            wxCheckBox* checkbox = (wxCheckBox*)(this->FindWindowByName(checkbox_ctrl));
            if (checkbox != nullptr) {
                if (!checkbox->IsChecked()) selection_changed = true;
                checkbox->SetValue(true);
            }
        }
    }

    if (selection_changed) {
        wxCommandEvent _event;
        OnCheckBox_MHClick(_event);
    } else {
        UpdateColorPanel();
        UpdateStatusPanel();
    }
}

void MovingHeadPanel::OnButton_NoneClick(wxCommandEvent& event)
{
    UncheckAllFixtures();

    SetSliderValue(Slider_MHPan, 0.0f);
    SetSliderValue(Slider_MHTilt, 0.0f);
    NotifyPositionUpdated();

    m_movingHeadDimmerPanel->SetDimmerCommands("0.0,0.0,1.0,0.0");
    UpdateDimmerSettings();

    OnButton_MHPathClearClick(event);

    if (m_rgbColorPanel != nullptr) {
        m_rgbColorPanel->ResetColours();
    }
    if (m_wheelColorPanel != nullptr) {
        m_wheelColorPanel->ResetColours();
    }

    UpdateColorPanel();
    UpdateStatusPanel();

    // UncheckAllFixtures() uses SetValue(false), which is silent (no wxEVT_CHECKBOX),
    // so it never reaches OnCheckBox_MHClick's UpdateLinkTabState() call -- do it
    // explicitly so Dimmer/Pathing/Pattern get disabled now that no fixture is checked.
    UpdateLinkTabState();

    FireChangeEvent();
}

void MovingHeadPanel::OnButton_EvensClick(wxCommandEvent& event)
{
    auto models = GetActiveModels();
    bool selection_changed = false;

    for (const auto& it : models) {
        if (it->GetDisplayAs() == DisplayAsType::DmxMovingHeadAdv || it->GetDisplayAs() == DisplayAsType::DmxMovingHead) {
            DmxMovingHeadComm* mhead = (DmxMovingHeadComm*)it;
            int num = mhead->GetFixtureVal();
            wxString checkbox_ctrl = wxString::Format("IDD_CHECKBOX_MH%d", num);
            wxCheckBox* checkbox = (wxCheckBox*)(this->FindWindowByName(checkbox_ctrl));
            if (checkbox != nullptr && checkbox->IsChecked() != (num % 2 == 0)) {
                selection_changed = true;
                break;
            }
        }
    }

    UncheckAllFixtures();

    for (const auto& it : models) {
        if (it->GetDisplayAs() == DisplayAsType::DmxMovingHeadAdv || it->GetDisplayAs() == DisplayAsType::DmxMovingHead) {
            DmxMovingHeadComm* mhead = (DmxMovingHeadComm*)it;
            int num = mhead->GetFixtureVal();
            if (num % 2 == 0) {
                wxString checkbox_ctrl = wxString::Format("IDD_CHECKBOX_MH%d", num);
                wxCheckBox* checkbox = (wxCheckBox*)(this->FindWindowByName(checkbox_ctrl));
                if (checkbox != nullptr) checkbox->SetValue(true);
            }
        }
    }

    if (selection_changed) {
        wxCommandEvent _event;
        OnCheckBox_MHClick(_event);
    } else {
        UpdateColorPanel();
        UpdateStatusPanel();
    }
}

void MovingHeadPanel::OnButton_OddsClick(wxCommandEvent& event)
{
    auto models = GetActiveModels();
    bool selection_changed = false;

    for (const auto& it : models) {
        if (it->GetDisplayAs() == DisplayAsType::DmxMovingHeadAdv || it->GetDisplayAs() == DisplayAsType::DmxMovingHead) {
            DmxMovingHeadComm* mhead = (DmxMovingHeadComm*)it;
            int num = mhead->GetFixtureVal();
            wxString checkbox_ctrl = wxString::Format("IDD_CHECKBOX_MH%d", num);
            wxCheckBox* checkbox = (wxCheckBox*)(this->FindWindowByName(checkbox_ctrl));
            if (checkbox != nullptr && checkbox->IsChecked() != (num % 2 != 0)) {
                selection_changed = true;
                break;
            }
        }
    }

    UncheckAllFixtures();

    for (const auto& it : models) {
        if (it->GetDisplayAs() == DisplayAsType::DmxMovingHeadAdv || it->GetDisplayAs() == DisplayAsType::DmxMovingHead) {
            DmxMovingHeadComm* mhead = (DmxMovingHeadComm*)it;
            int num = mhead->GetFixtureVal();
            if (num % 2 != 0) {
                wxString checkbox_ctrl = wxString::Format("IDD_CHECKBOX_MH%d", num);
                wxCheckBox* checkbox = (wxCheckBox*)(this->FindWindowByName(checkbox_ctrl));
                if (checkbox != nullptr) checkbox->SetValue(true);
            }
        }
    }

    if (selection_changed) {
        wxCommandEvent _event;
        OnCheckBox_MHClick(_event);
    } else {
        UpdateColorPanel();
        UpdateStatusPanel();
    }
}

void MovingHeadPanel::OnButton_LeftClick(wxCommandEvent& event)
{
    auto models = GetActiveModels();

    int count = 0;
    for (const auto& it : models) {
        if (it->GetDisplayAs() == DisplayAsType::DmxMovingHeadAdv || it->GetDisplayAs() == DisplayAsType::DmxMovingHead) {
            count++;
        }
    }
    int half = (count + 1) / 2;

    bool selection_changed = false;
    for (const auto& it : models) {
        if (it->GetDisplayAs() == DisplayAsType::DmxMovingHeadAdv || it->GetDisplayAs() == DisplayAsType::DmxMovingHead) {
            DmxMovingHeadComm* mhead = (DmxMovingHeadComm*)it;
            int num = mhead->GetFixtureVal();
            wxString checkbox_ctrl = wxString::Format("IDD_CHECKBOX_MH%d", num);
            wxCheckBox* checkbox = (wxCheckBox*)(this->FindWindowByName(checkbox_ctrl));
            if (checkbox != nullptr && checkbox->IsChecked() != (num <= half)) {
                selection_changed = true;
                break;
            }
        }
    }

    UncheckAllFixtures();

    for (const auto& it : models) {
        if (it->GetDisplayAs() == DisplayAsType::DmxMovingHeadAdv || it->GetDisplayAs() == DisplayAsType::DmxMovingHead) {
            DmxMovingHeadComm* mhead = (DmxMovingHeadComm*)it;
            int num = mhead->GetFixtureVal();
            if (num <= half) {
                wxString checkbox_ctrl = wxString::Format("IDD_CHECKBOX_MH%d", num);
                wxCheckBox* checkbox = (wxCheckBox*)(this->FindWindowByName(checkbox_ctrl));
                if (checkbox != nullptr) checkbox->SetValue(true);
            }
        }
    }

    if (selection_changed) {
        wxCommandEvent _event;
        OnCheckBox_MHClick(_event);
    } else {
        UpdateColorPanel();
        UpdateStatusPanel();
    }
}

void MovingHeadPanel::OnButton_RightClick(wxCommandEvent& event)
{
    auto models = GetActiveModels();

    int count = 0;
    for (const auto& it : models) {
        if (it->GetDisplayAs() == DisplayAsType::DmxMovingHeadAdv || it->GetDisplayAs() == DisplayAsType::DmxMovingHead) {
            count++;
        }
    }
    int half = (count + 1) / 2;

    bool selection_changed = false;
    for (const auto& it : models) {
        if (it->GetDisplayAs() == DisplayAsType::DmxMovingHeadAdv || it->GetDisplayAs() == DisplayAsType::DmxMovingHead) {
            DmxMovingHeadComm* mhead = (DmxMovingHeadComm*)it;
            int num = mhead->GetFixtureVal();
            wxString checkbox_ctrl = wxString::Format("IDD_CHECKBOX_MH%d", num);
            wxCheckBox* checkbox = (wxCheckBox*)(this->FindWindowByName(checkbox_ctrl));
            if (checkbox != nullptr && checkbox->IsChecked() != (num > half)) {
                selection_changed = true;
                break;
            }
        }
    }

    UncheckAllFixtures();

    for (const auto& it : models) {
        if (it->GetDisplayAs() == DisplayAsType::DmxMovingHeadAdv || it->GetDisplayAs() == DisplayAsType::DmxMovingHead) {
            DmxMovingHeadComm* mhead = (DmxMovingHeadComm*)it;
            int num = mhead->GetFixtureVal();
            if (num > half) {
                wxString checkbox_ctrl = wxString::Format("IDD_CHECKBOX_MH%d", num);
                wxCheckBox* checkbox = (wxCheckBox*)(this->FindWindowByName(checkbox_ctrl));
                if (checkbox != nullptr) checkbox->SetValue(true);
            }
        }
    }

    if (selection_changed) {
        wxCommandEvent _event;
        OnCheckBox_MHClick(_event);
    } else {
        UpdateColorPanel();
        UpdateStatusPanel();
    }
}

std::list<Model*> MovingHeadPanel::GetActiveModels()
{
    std::list<Model*> res;

    if (xLightsApp::GetFrame()->GetMainSequencer() == nullptr) return res;
    if (!xLightsApp::GetFrame()->IsSequenceLoaded()) return res;

    auto effect = xLightsApp::GetFrame()->GetMainSequencer()->GetSelectedEffect();
    if (effect != nullptr) {
        if (effect->GetParentEffectLayer() != nullptr) {
            Element* element = effect->GetParentEffectLayer()->GetParentElement();
            if (element != nullptr) {
                ModelElement* me = dynamic_cast<ModelElement*>(element);
                if (me != nullptr) {
                    auto model = xLightsApp::GetFrame()->AllModels[me->GetModelName()];
                    if (model != nullptr) {
                        if (model->GetDisplayAs() == DisplayAsType::ModelGroup) {
                            auto mg = dynamic_cast<ModelGroup*>(model);
                            if (mg != nullptr) {
                                for (const auto& it : mg->GetFlatModels(true, false)) {
                                    if (it->GetDisplayAs() != DisplayAsType::ModelGroup && it->GetDisplayAs() != DisplayAsType::SubModel) {
                                        res.push_back(it);
                                    }
                                }
                            }
                        }
                        else if (model->GetDisplayAs() == DisplayAsType::SubModel) {
                            // don't add SubModels
                        }
                        else {
                            res.push_back(model);
                        }
                    }
                }
            }
        }
    }

    return res;
}

void MovingHeadPanel::OnCheckBox_MHIgnorePanClick(wxCommandEvent& event)
{
    CheckBox_MHIgnorePan->SetValue(event.GetInt());
    UpdatePathSettings();
}

void MovingHeadPanel::OnCheckBox_MHIgnoreTiltClick(wxCommandEvent& event)
{
    CheckBox_MHIgnoreTilt->SetValue(event.GetInt());
    UpdatePathSettings();
}

void MovingHeadPanel::OnCharHook(wxKeyEvent& event)
{
    if( Notebook1->GetPageText(Notebook1->GetSelection()) == "Pathing" ) {
        if( TextCtrl_MHTimeOffset->HasFocus() || TextCtrl_MHPathScale->HasFocus() ) {
            event.Skip();
        } else {
            if (m_sketchCanvasPanel != nullptr)
                m_sketchCanvasPanel->OnSketchKeyDown(event);
        }
    } else {
        event.Skip();
    }
}

void MovingHeadPanel::SetSketchDef(const std::string& sketchDef)
{
    if ( sketchDef != m_sketchDef) {
        m_sketchDef = sketchDef;
        m_sketch = SketchEffectSketch::SketchFromString(m_sketchDef);
    }
}

SketchEffectSketch& MovingHeadPanel::GetSketch()
{
    return m_sketch;
}

int MovingHeadPanel::GetSelectedPathIndex()
{
    return selected_path;
}

void MovingHeadPanel::NotifySketchUpdated()
{
    m_sketchDef = m_sketch.toString();
    TextCtrl_MHPathDef->SetValue(m_sketchDef);
    UpdatePathSettings();
}

void MovingHeadPanel::NotifySketchPathsUpdated()
{
    if( m_sketch.paths().size() > 0 ) {
        selected_path = 0;
    } else {
        selected_path = -1;
    }
}

void MovingHeadPanel::NotifyPathStateUpdated(SketchCanvasPathState state)
{
}

// Samples the current path across its full progress range using the same
// math the renderer uses (MovingHeadEffect::CalculatePathPositions) and
// flags a large frame-to-frame pan swing as a sign the path crosses directly
// behind the fixture - see the "adjust pan if pointed backwards" branch
// there for why that direction is a singularity in the pan/tilt fold.
void MovingHeadPanel::UpdatePathBehindWarning()
{
    if (m_pathWarningText == nullptr) return;

    bool warn = false;
    if (m_sketch.getLength() > 0.0) {
        float path_scale = (Slider_MHPathScale != nullptr) ? (float)Slider_MHPathScale->GetValue() : 0.0f;
        const int NUM_SAMPLES = 100;
        float prev_pan = 0.0f;
        for (int i = 0; i <= NUM_SAMPLES && !warn; ++i) {
            double progress = (double)i / (double)NUM_SAMPLES;
            float pan_pos = 0.0f;
            float tilt_pos = 0.0f;
            MovingHeadEffect::CalculatePathPositions(true, true, pan_pos, tilt_pos, 0.0f, path_scale, 0.0f, progress, m_sketchDef);
            // A smoothly-moving path can't legitimately jump pan this far between
            // adjacent samples - this only happens at the fold's singularity.
            if (i > 0 && std::fabs(pan_pos - prev_pan) > 45.0f) {
                warn = true;
            }
            prev_pan = pan_pos;
        }
    }

    if (m_pathWarningText->IsShown() != warn) {
        m_pathWarningText->Show(warn);
        if (m_pathWarningText->GetParent() != nullptr) {
            m_pathWarningText->GetParent()->Layout();
        }
    }
}

void MovingHeadPanel::SelectLastPath()
{
    selected_path = 0;
}

bool MovingHeadPanel::canContinuePath() const
{
    return true;
}

void MovingHeadPanel::OnButton_MHPathContinueClick(wxCommandEvent& event)
{
    m_sketchCanvasPanel->UpdatePathState(SketchCanvasPathState::LineToNewPoint);
}

void MovingHeadPanel::OnButton_MHPathClearClick(wxCommandEvent& event)
{
    m_sketchCanvasPanel->ResetHandlesState(SketchCanvasPathState::DefineStartPoint);
    SetSketchDef(xlEMPTY_STRING);
    NotifySketchUpdated();
    NotifySketchPathsUpdated();
    m_sketchCanvasPanel->Changed();
}

void MovingHeadPanel::OnButton_MHPathCloseClick(wxCommandEvent& event)
{
    m_sketchCanvasPanel->ClosePath();
    NotifySketchUpdated();
    m_sketchCanvasPanel->Changed();
}

void MovingHeadPanel::NotifyPositionUpdated()
{
    wxPoint2DDouble pt = m_movingHeadCanvasPanel->GetPosition();
    float pos_x = pt.m_x * 360.0f - 180.0f;
    float pos_y = -pt.m_y * 360.0f + 180.0f;
    UpdateTextbox("Pan", pos_x);
    UpdateTextbox("Tilt", pos_y);
    UpdateMHSettings();
    FireChangeEvent();
}

DmxMovingHeadComm* MovingHeadPanel::GetReferenceFixture()
{
    auto models = GetActiveModels();
    for (const auto& it : models) {
        if (it->GetDisplayAs() == DisplayAsType::DmxMovingHeadAdv || it->GetDisplayAs() == DisplayAsType::DmxMovingHead) {
            auto* mhead = dynamic_cast<DmxMovingHeadComm*>(it);
            if (mhead != nullptr && (IsHeadActive(mhead->GetFixtureVal()) || models.size() == 1)) {
                return mhead;
            }
        }
    }
    return nullptr;
}

DmxMotor* MovingHeadPanel::GetReferencePanMotor()
{
    auto* mhead = GetReferenceFixture();
    return mhead != nullptr ? mhead->GetPanMotor() : nullptr;
}

DmxMotor* MovingHeadPanel::GetReferenceTiltMotor()
{
    auto* mhead = GetReferenceFixture();
    return mhead != nullptr ? mhead->GetTiltMotor() : nullptr;
}

void MovingHeadPanel::UpdatePositionCanvas(float pan, float tilt)
{
    wxPoint2DDouble new_pos;
    new_pos.m_x = (pan + 180.0f) / 360.0f;
    new_pos.m_y = (180.0f - tilt) / 360.0f;
    m_movingHeadCanvasPanel->SetPosition(new_pos);
}

void MovingHeadPanel::UpdateTextbox(const std::string& ctrl_name, float pos)
{
    wxTextCtrl* textbox = (wxTextCtrl*)(this->FindWindowByName("IDD_TEXTCTRL_MH" + ctrl_name));
    if( textbox != nullptr ) {
        textbox->Enable(true);
        BulkEditSliderF1* slider = (BulkEditSliderF1*)(this->FindWindowByName("ID_SLIDER_MH" + ctrl_name));
        if( slider != nullptr ) {
            slider->Enable(true);
        }
        BulkEditValueCurveButton* vc_button = (BulkEditValueCurveButton*)(this->FindWindowByName("ID_VALUECURVE_MH" + ctrl_name));
        if( vc_button != nullptr ) {
            vc_button->SetActive(false);
        }
        wxString new_pos = wxString::Format("%3.1f", pos);
        textbox->SetValue(new_pos);
    }
}

void MovingHeadPanel::UpdateValueCurve(const std::string& ctrl_name, const std::string& curve_settings)
{
    BulkEditValueCurveButton* vc_button = (BulkEditValueCurveButton*)(this->FindWindowByName("ID_VALUECURVE_MH" + ctrl_name));
    wxTextCtrl* textbox = (wxTextCtrl*)(this->FindWindowByName("IDD_TEXTCTRL_MH" + ctrl_name));
    if( textbox != nullptr ) {
        textbox->Enable(false);
        BulkEditSliderF1* slider = (BulkEditSliderF1*)(this->FindWindowByName("ID_SLIDER_MH" + ctrl_name));
        if( slider != nullptr ) {
            slider->Enable(false);
        }
        if( vc_button != nullptr ) {
            vc_button->SetActive(true);
        }
    }
    if( vc_button != nullptr ) {
        vc_button->SetValue(curve_settings);
    }
}

void MovingHeadPanel::UpdateCheckbox(const std::string& ctrl_name, bool value)
{
    wxCheckBox* checkbox = (wxCheckBox*)(this->FindWindowByName("ID_CHECKBOX_" + ctrl_name));
    if( checkbox != nullptr ) {
        checkbox->SetValue(value);
    }
}

bool MovingHeadPanel::GetPosition(const std::string& ctrl_name, float& pos)
{
    bool ret_val = false;
    wxTextCtrl* textbox = (wxTextCtrl*)(this->FindWindowByName("IDD_TEXTCTRL_MH" + ctrl_name));
    BulkEditSliderF1* slider = (BulkEditSliderF1*)(this->FindWindowByName("ID_SLIDER_MH" + ctrl_name));
    if( slider != nullptr && textbox != nullptr ) {
        if( slider->HasFocus() || textbox->HasFocus() ) {
            ret_val = true;
        }
        pos = wxAtof(textbox->GetValue());
    }
    return ret_val;
}

void MovingHeadPanel::NotifyColorUpdated()
{
    UpdateColorSettings();
    FireChangeEvent();
}

void MovingHeadPanel::NotifyDimmerUpdated()
{
    UpdateDimmerSettings();
    FireChangeEvent();
}

const Element* MovingHeadPanel::GetDimmerTimingTrack() const
{
    xLightsFrame* xlights = xLightsApp::GetFrame();
    if (xlights == nullptr || xlights->GetMainSequencer() == nullptr) {
        return nullptr;
    }
    return xlights->GetMainSequencer()->PanelEffectGrid->GetActiveTimingElement();
}

void MovingHeadPanel::OnCheckBox_MHClick(wxCommandEvent& event)
{
    // update color panels since selected heads changed
    UpdateColorPanel();

    bool all_same = false;
    std::string common_mh = GetCheckedHeadsCommonSettings(all_same);
    if( common_mh != xlEMPTY_STRING ) {
        RecallSettings(common_mh);
    }
    if( !all_same ) {
        UpdateMHSettings();
        FireChangeEvent();
    }
    UpdateStatusPanel();

    // Checking/unchecking a fixture changes HasActiveFixture(), which is what gates
    // whether the Dimmer/Pathing/Pattern tabs are enabled -- refresh them here rather
    // than waiting for the next ValidateWindow() (e.g. reselecting the effect).
    UpdateLinkTabState();
}

// Heads that differ in only some commands (typically Wheel/Color) must still show the
// commands they share -- e.g. a Dimmer curve applied to all heads -- so compare per
// command type rather than the whole settings string. Returns the full settings when
// every checked head is identical (all_same = true), otherwise only the commands that
// match on every checked head that has settings.
std::string MovingHeadPanel::GetCheckedHeadsCommonSettings(bool& all_same)
{
    all_same = false;
    std::vector<std::string> head_settings;
    bool any_empty = false;
    for( int i = 1; i <= 8; ++i ) {
        if( !IsHeadActive(i) ) continue;
        wxString textbox_ctrl = wxString::Format("ID_TEXTCTRL_MH%d_Settings", i);
        wxTextCtrl* mh_textbox = (wxTextCtrl*)(this->FindWindowByName(textbox_ctrl));
        if( mh_textbox == nullptr ) continue;
        std::string settings = mh_textbox->GetValue().ToStdString();
        if( settings == xlEMPTY_STRING ) {
            any_empty = true;
        } else {
            head_settings.push_back(settings);
        }
    }
    if( head_settings.empty() ) {
        return xlEMPTY_STRING;
    }
    if( !any_empty && std::all_of(head_settings.begin(), head_settings.end(),
                                  [&](const std::string& s) { return s == head_settings.front(); }) ) {
        all_same = true;
        return head_settings.front();
    }

    auto split_cmds = [](const std::string& settings) {
        std::map<std::string, std::string> cmds;
        wxArrayString all_cmds = wxSplit(settings, ';');
        for( const auto& c : all_cmds ) {
            std::string cmd = c.ToStdString();
            if( cmd == xlEMPTY_STRING ) continue;
            cmds[cmd.substr(0, cmd.find(':'))] = cmd;
        }
        return cmds;
    };

    std::vector<std::map<std::string, std::string>> others;
    for( size_t h = 1; h < head_settings.size(); ++h ) {
        others.push_back(split_cmds(head_settings[h]));
    }

    wxArrayString common;
    wxArrayString first_cmds = wxSplit(head_settings.front(), ';');
    for( const auto& c : first_cmds ) {
        std::string cmd = c.ToStdString();
        if( cmd == xlEMPTY_STRING ) continue;
        std::string cmd_type = cmd.substr(0, cmd.find(':'));
        bool shared = std::all_of(others.begin(), others.end(), [&](const std::map<std::string, std::string>& o) {
            auto it = o.find(cmd_type);
            return it != o.end() && it->second == cmd;
        });
        if( shared ) {
            common.Add(cmd);
        }
    }
    return wxJoin(common, ';').ToStdString();
}

bool MovingHeadPanel::IsHeadActive(int num)
{
    wxString checkbox_ctrl = wxString::Format("IDD_CHECKBOX_MH%d", num);
    wxCheckBox* checkbox = (wxCheckBox*)(this->FindWindowByName(checkbox_ctrl));
    if( checkbox != nullptr ) {
        if( checkbox->IsChecked() ) {
            return true;
        }
    }
    return false;
}

void MovingHeadPanel::RecallSettings(const std::string mh_settings)
{
    spdlog::debug("MovingHeadPanel::RecallSettings: settings length={}", mh_settings.length());
    spdlog::debug("MovingHeadPanel::RecallSettings: rgbPanel={} rgbSize={}x{} wheelPanel={} wheelSize={}x{}",
        m_rgbColorPanel != nullptr ? "ok" : "null",
        m_rgbColorPanel != nullptr ? m_rgbColorPanel->GetSize().GetWidth() : -1,
        m_rgbColorPanel != nullptr ? m_rgbColorPanel->GetSize().GetHeight() : -1,
        m_wheelColorPanel != nullptr ? "ok" : "null",
        m_wheelColorPanel != nullptr ? m_wheelColorPanel->GetSize().GetWidth() : -1,
        m_wheelColorPanel != nullptr ? m_wheelColorPanel->GetSize().GetHeight() : -1);
    recall = true;
    bool handled_path {false};

    UpdateCheckbox("MHIgnorePan", false);
    UpdateCheckbox("MHIgnoreTilt", false);
    UpdateCheckbox("MHPatternEnable", false);
    UpdateCheckbox("MHShutterEnable", false);
    for (const auto& c : kBeamControls) {
        UpdateCheckbox(std::string("MH") + c.name + "Enable", false);
    }
    for (const auto& row : kSlotRows) {
        const char* g = row.name;
        UpdateCheckbox(std::string("MH") + g + "Enable", false);
    }

    wxArrayString all_cmds = wxSplit(mh_settings, ';');
    for (size_t j = 0; j < all_cmds.size(); ++j )
    {
        std::string cmd = all_cmds[j];
        if( cmd == xlEMPTY_STRING ) continue;
        std::string cmd_type;
        std::string settings;
        MovingHeadEffect::SplitCommand(cmd, cmd_type, settings);
        std::replace( settings.begin(), settings.end(), '@', ';');

        if( cmd_type == "Pan" ) {
            UpdateTextbox("Pan", wxAtof(settings.c_str()));
        } else if ( cmd_type == "Tilt" ) {
            UpdateTextbox("Tilt", wxAtof(settings.c_str()));
        } else if ( cmd_type == "Pan VC" ) {
            UpdateValueCurve("Pan", settings.c_str());
        } else if ( cmd_type == "Tilt VC" ) {
            UpdateValueCurve("Tilt", settings.c_str());
        } else if( cmd_type == "PanOffset" ) {
            UpdateTextbox("PanOffset", wxAtof(settings.c_str()));
        } else if( cmd_type == "TiltOffset" ) {
            UpdateTextbox("TiltOffset", wxAtof(settings.c_str()));
        } else if( cmd_type == ("PanOffset VC") ) {
            UpdateValueCurve("PanOffset", settings.c_str());
        } else if( cmd_type == ("TiltOffset VC") ) {
            UpdateValueCurve("TiltOffset", settings.c_str());
        } else if ( cmd_type == "IgnorePan" ) {
            UpdateCheckbox("MHIgnorePan", true);
        } else if ( cmd_type == "IgnoreTilt" ) {
            UpdateCheckbox("MHIgnoreTilt", true);
        } else if ( cmd_type == "Path" ) {
            handled_path = true;
            m_sketchDef = settings;
            m_sketch = SketchEffectSketch::SketchFromString(m_sketchDef);
            if( m_sketchDef == xlEMPTY_STRING ) {
                m_sketchCanvasPanel->ResetHandlesState();
                m_sketchCanvasPanel->UpdatePathState(SketchCanvasPathState::DefineStartPoint);
                selected_path = -1;
            } else {
                if( m_sketch.paths().size() > 0 ) {
                    selected_path = 0;
                    m_sketchCanvasPanel->UpdateHandlesForPath(0);
                } else {
                    selected_path = -1;
                }
            }
        } else if( cmd_type == "Groupings" ) {
            UpdateTextbox("Groupings", wxAtof(settings.c_str()));
        } else if( cmd_type == "Groupings VC" ) {
            UpdateValueCurve("Groupings", settings.c_str());
        } else if( cmd_type == "TimeOffset" ) {
            UpdateTextbox("TimeOffset", wxAtof(settings.c_str()));
        } else if( cmd_type == "PathScale" ) {
            UpdateTextbox("PathScale", wxAtof(settings.c_str()));
        } else if( cmd_type == "TimeOffset VC" ) {
            UpdateValueCurve("TimeOffset", settings.c_str());
        } else if( cmd_type == "PathScale VC" ) {
            UpdateValueCurve("PathScale", settings.c_str());
        } else if( cmd_type == "Color" ) {
            spdlog::debug("MovingHeadPanel::RecallSettings: Color rgbPanel={} rgbSize={}x{}",
                m_rgbColorPanel != nullptr ? "ok" : "null",
                m_rgbColorPanel != nullptr ? m_rgbColorPanel->GetSize().GetWidth() : -1,
                m_rgbColorPanel != nullptr ? m_rgbColorPanel->GetSize().GetHeight() : -1);
            if( m_rgbColorPanel != nullptr ) {
                m_rgbColorPanel->SetColours(settings);
            }
        } else if( cmd_type == "Wheel" ) {
            spdlog::debug("MovingHeadPanel::RecallSettings: Wheel wheelPanel={} wheelSize={}x{}",
                m_wheelColorPanel != nullptr ? "ok" : "null",
                m_wheelColorPanel != nullptr ? m_wheelColorPanel->GetSize().GetWidth() : -1,
                m_wheelColorPanel != nullptr ? m_wheelColorPanel->GetSize().GetHeight() : -1);
            if( m_wheelColorPanel != nullptr ) {
                m_wheelColorPanel->SetColours(settings);
            }
        } else if( cmd_type == "Dimmer" ) {
            if( m_movingHeadDimmerPanel != nullptr ) {
                m_movingHeadDimmerPanel->SetDimmerCommands(settings);
            }
        } else if (cmd_type == "AutoShutter") {
            UpdateCheckbox("AutoShutter", true);
        } else if (cmd_type == "Shutter") {
            UpdateCheckbox("MHShutterEnable", true);
        } else if( cmd_type == "Pattern" ) {
            UpdateCheckbox("MHPatternEnable", true);
            wxChoice* shape = (wxChoice*)(this->FindWindowByName("ID_CHOICE_MHPattern"));
            if( shape != nullptr ) {
                shape->SetStringSelection(settings);
            }
        } else if( cmd_type == "PatternWidth" ) {
            UpdateTextbox("PatternWidth", wxAtof(settings.c_str()));
        } else if( cmd_type == "PatternHeight" ) {
            UpdateTextbox("PatternHeight", wxAtof(settings.c_str()));
        } else if( cmd_type == "PatternXOffset" ) {
            UpdateTextbox("PatternXOffset", wxAtof(settings.c_str()));
        } else if( cmd_type == "PatternYOffset" ) {
            UpdateTextbox("PatternYOffset", wxAtof(settings.c_str()));
        } else if( cmd_type == "PatternRotation" ) {
            UpdateTextbox("PatternRotation", wxAtof(settings.c_str()));
        } else if( cmd_type == "PatternRotation VC" ) {
            UpdateValueCurve("PatternRotation", settings.c_str());
        } else if( cmd_type == "PatternStartOffset" ) {
            UpdateTextbox("PatternStartOffset", wxAtof(settings.c_str()));
        } else if( cmd_type == "PatternPhaseOffset" ) {
            UpdateTextbox("PatternPhaseOffset", wxAtof(settings.c_str()));
        } else if( cmd_type == "PatternXFreq" ) {
            UpdateTextbox("PatternXFreq", wxAtof(settings.c_str()));
        } else if( cmd_type == "PatternYFreq" ) {
            UpdateTextbox("PatternYFreq", wxAtof(settings.c_str()));
        } else if( cmd_type == "PatternXPhase" ) {
            UpdateTextbox("PatternXPhase", wxAtof(settings.c_str()));
        } else if( cmd_type == "PatternYPhase" ) {
            UpdateTextbox("PatternYPhase", wxAtof(settings.c_str()));
        } else if (cmd_type == "Gobo1" || cmd_type == "Gobo2" || cmd_type == "Prism") {
            UpdateCheckbox("MH" + cmd_type + "Enable", true);
            if (auto* combo = (wxComboBox*)FindWindowByName("ID_TEXTCTRL_MH" + cmd_type)) {
                combo->ChangeValue(settings);
            }
        } else {
            for (const auto& c : kBeamControls) {
                if (cmd_type == c.name) {
                    UpdateCheckbox(std::string("MH") + c.name + "Enable", true);
                    UpdateTextbox(c.name, wxAtof(settings.c_str()));
                } else if (cmd_type == std::string(c.name) + " VC") {
                    UpdateCheckbox(std::string("MH") + c.name + "Enable", true);
                    UpdateValueCurve(c.name, settings.c_str());
                }
            }
        }
    }
    float pan = 0.0f;
    float tilt = 0.0f;
    GetPosition("Pan", pan);
    GetPosition("Tilt", tilt);
    UpdatePositionCanvas(pan, tilt);

    if( !handled_path ) {
        m_sketchDef = xlEMPTY_STRING;
        m_sketch = SketchEffectSketch::SketchFromString(m_sketchDef);
        m_sketchCanvasPanel->ResetHandlesState();
        m_sketchCanvasPanel->UpdatePathState(SketchCanvasPathState::DefineStartPoint);
        selected_path = -1;
    }
    // UpdatePathSettings() writes the path from this hidden control rather than m_sketch,
    // so it must follow the heads just recalled -- otherwise a Scale/Time Offset/Ignore
    // edit copies whichever path was last drawn (possibly for other heads) onto them.
    TextCtrl_MHPathDef->ChangeValue(m_sketchDef);
    UpdatePathBehindWarning();

    UpdatePatternControlState();

    recall = false;
}

void MovingHeadPanel::OnButton_ResetToDefaultClick(wxCommandEvent& event)
{
    std::string all_settings = xlEMPTY_STRING;

    ValueCurve_MHPan->SetActive(false);
    ValueCurve_MHTilt->SetActive(false);
    ValueCurve_MHPanOffset->SetActive(false);
    ValueCurve_MHTiltOffset->SetActive(false);
    ValueCurve_MHGroupings->SetActive(false);
    EnableFixedValueControl("Pan");
    EnableFixedValueControl("Tilt");
    EnableFixedValueControl("PanOffset");
    EnableFixedValueControl("TiltOffset");
    EnableFixedValueControl("Groupings");
    SetSliderValue(Slider_MHPan, 0.0f);
    SetSliderValue(Slider_MHTilt, 0.0f);
    SetSliderValue(Slider_MHPanOffset, 0.0f);
    SetSliderValue(Slider_MHTiltOffset, 0.0f);
    SetSliderValue(Slider_MHGroupings, 1);
    SetSliderValue(Slider_MHCycles, 10);
    NotifyPositionUpdated();

    m_movingHeadDimmerPanel->SetDimmerCommands("0.0,0.0,1.0,0.0");

    OnButton_MHPathClearClick(event);
    ValueCurve_MHPathScale->SetActive(false);
    ValueCurve_MHTimeOffset->SetActive(false);
    TextCtrl_MHPathScale->Enable(true);
    Slider_MHPathScale->Enable(true);
    TextCtrl_MHTimeOffset->Enable(true);
    Slider_MHTimeOffset->Enable(true);
    SetSliderValue(Slider_MHPathScale, 0.0f);
    SetSliderValue(Slider_MHTimeOffset, 0.0f);
    CheckBox_MHIgnorePan->SetValue(false);
    CheckBox_MHIgnoreTilt->SetValue(false);
    UpdatePathSettings();
    ResetPatternControls();
    UpdatePatternSettings();
    ResetBeamControls();
    UpdateBeamSettings();
    CheckBox_MHShutterEnable->SetValue(false);
    TextCtrl_Status->SetValue("");
    if (m_rgbColorPanel != nullptr) {
        m_rgbColorPanel->ResetColours();
    }
    if (m_wheelColorPanel != nullptr) {
        m_wheelColorPanel->ResetColours();
    }

    for( int i = 1; i <= 8; ++i ) {
        wxString textbox_ctrl = wxString::Format("ID_TEXTCTRL_MH%d_Settings", i);
        wxTextCtrl* mh_textbox = (wxTextCtrl*)(this->FindWindowByName(textbox_ctrl));
        if( mh_textbox != nullptr ) {
            std::string mh_settings = mh_textbox->GetValue();
            if( mh_settings != xlEMPTY_STRING ) {
                mh_textbox->SetValue(xlEMPTY_STRING);
            }
        }
    }
    CheckAllFixtures();

    FireChangeEvent();
    ValidateWindow();
}

void MovingHeadPanel::SetSliderValue(wxSlider* slider, int value) {
    slider->SetValue(value);
    wxScrollEvent event(wxEVT_SLIDER, slider->GetId());
    event.SetEventObject(slider);
    event.SetInt(value);
    slider->ProcessWindowEvent(event);
}

void MovingHeadPanel::OnButtonDimmerOnClick(wxCommandEvent& event)
{
    m_movingHeadDimmerPanel->SetDimmerCommands("0.0,1.0,1.0,1.0");
    UpdateDimmerSettings();
    FireChangeEvent();
}

void MovingHeadPanel::OnButtonDimmerOffClick(wxCommandEvent& event)
{
    m_movingHeadDimmerPanel->SetDimmerCommands("0.0,0.0,1.0,0.0");
    UpdateDimmerSettings();
    FireChangeEvent();
}

void MovingHeadPanel::OnValueCurve_MHTiltOffsetClick(wxCommandEvent& event)
{
}

void MovingHeadPanel::OnCheckBoxAutoShutterClick(wxCommandEvent& event)
{
    UpdateColorSettings();
    FireChangeEvent();
}

void MovingHeadPanel::OnCheckBox_MHShutterEnableClick(wxCommandEvent& event)
{
    UpdateColorSettings();
    FireChangeEvent();
}

void MovingHeadPanel::GetFixturesGroups() {
    if (mh_all == "") {
        mh_evens = "";
        mh_odds = "";
        auto models = GetActiveModels();
        for (const auto& it : models) {
            if (it->GetDisplayAs() == DisplayAsType::DmxMovingHeadAdv || it->GetDisplayAs() == DisplayAsType::DmxMovingHead) {
                DmxMovingHeadComm* mhead = (DmxMovingHeadComm*)it;
                int num = mhead->GetFixtureVal();
                if (!mh_all.empty()) {
                    mh_all += ",";
                }
                mh_all += std::to_string(num);
                if (num % 2 > 0) {
                    if (!mh_odds.empty()) {
                        mh_odds += ",";
                    }
                    mh_odds += std::to_string(num);
                } else {
                    if (!mh_evens.empty()) {
                        mh_evens += ",";
                    }
                    mh_evens += std::to_string(num);
                }
            }
        }
    }
}

static std::list<const Model*> GetModelsForPanel(const Model* model)
{
    std::list<const Model*> model_list;
    if (model != nullptr) {
        if (model->GetDisplayAs() == DisplayAsType::ModelGroup) {
            auto mg = dynamic_cast<const ModelGroup*>(model);
            if (mg != nullptr) {
                for (const auto& it : mg->GetFlatModels(true, false)) {
                    if (it->GetDisplayAs() != DisplayAsType::ModelGroup && it->GetDisplayAs() != DisplayAsType::SubModel) {
                        model_list.push_back(it);
                    }
                }
            }
        } else if (model->GetDisplayAs() == DisplayAsType::SubModel) {
            // don't add SubModels
        } else {
            model_list.push_back(model);
        }
    }
    return model_list;
}

void MovingHeadPanel::SetDefaultParameters()
{
    // Suppress the live update handlers while we programmatically populate the
    // controls. SetSliderValue synthesises wxEVT_SLIDER events that otherwise
    // cascade into UpdateMHSettings->UpdateColorPanel->GetActiveModels, which
    // dereferences the (now stale) selected effect/model during CloseSequence
    // teardown.
    recall = true;

    ValueCurve_MHPan->SetActive(false);
    ValueCurve_MHTilt->SetActive(false);
    ValueCurve_MHPanOffset->SetActive(false);
    ValueCurve_MHTiltOffset->SetActive(false);
    ValueCurve_MHGroupings->SetActive(false);
    ValueCurve_MHPathScale->SetActive(false);
    ValueCurve_MHTimeOffset->SetActive(false);
    EnableFixedValueControl("Pan");
    EnableFixedValueControl("Tilt");
    EnableFixedValueControl("PanOffset");
    EnableFixedValueControl("TiltOffset");
    EnableFixedValueControl("Groupings");
    TextCtrl_MHPathScale->Enable(true);
    Slider_MHPathScale->Enable(true);
    TextCtrl_MHTimeOffset->Enable(true);
    Slider_MHTimeOffset->Enable(true);

    SetSliderValue(Slider_MHPan, 0);
    SetSliderValue(Slider_MHTilt, 0);
    SetSliderValue(Slider_MHPanOffset, 0);
    SetSliderValue(Slider_MHTiltOffset, 0);
    SetSliderValue(Slider_MHGroupings, 1);
    SetSliderValue(Slider_MHCycles, 10);
    SetSliderValue(Slider_MHPathScale, 0);
    SetSliderValue(Slider_MHTimeOffset, 0);

    CheckBox_MHIgnorePan->SetValue(false);
    CheckBox_MHIgnoreTilt->SetValue(false);
    CheckBoxAutoShutter->SetValue(false);
    CheckBox_MHShutterEnable->SetValue(false);
    CheckBox_MHLinkToNext->SetValue(false);
    if (StaticText_MHLinkPreview != nullptr) {
        // Link is off and has never been checked for this (brand-new) effect, so we haven't
        // actually looked for a next effect -- leave this blank rather than asserting "no
        // following effect", which would be a claim we never verified.
        StaticText_MHLinkPreview->SetLabel(wxEmptyString);
    }

    ResetPatternControls();

    // The freeform sketched path isn't tied to a single control's value like the
    // sliders/checkboxes above -- it's canvas handle state (m_sketch/m_sketchDef)
    // that only OnButton_MHPathClearClick knows how to fully reset. Without this,
    // a newly dropped effect could inherit whatever path was last drawn.
    if (m_sketchCanvasPanel != nullptr) {
        wxCommandEvent clearPathEvent(wxEVT_BUTTON, ID_BUTTON_MHPathClear);
        OnButton_MHPathClearClick(clearPathEvent);
    }

    // Newly dropped effects have no settings of their own, so the color/dimmer
    // sub-panels must be reset here too -- otherwise they keep showing whatever
    // was last displayed for the previously selected effect.
    if (m_rgbColorPanel != nullptr) {
        m_rgbColorPanel->ResetColours();
    }
    if (m_wheelColorPanel != nullptr) {
        m_wheelColorPanel->ResetColours();
    }
    if (m_movingHeadDimmerPanel != nullptr) {
        m_movingHeadDimmerPanel->SetDimmerCommands("0.0,0.0,1.0,0.0");
    }

    // CheckAllFixtures() normally bails out while recall is true -- force it here so the
    // fixture checkboxes actually get checked on initial placement (otherwise
    // UpdateLinkTabState() below would see none checked and leave Dimmer/Pathing/Pattern
    // disabled until something later re-runs ValidateWindow()). Keep `recall` itself true
    // for the remainder of this function -- the rest of the programmatic setup below
    // (SetTextValue, UpdateStatusPanel, FitInside/Layout) still relies on it to suppress
    // the live-update handlers, per the comment at the top of this function.
    CheckAllFixtures(/*force=*/true);

    SetTextValue(TextCtrl_MH1_Settings, "");
    SetTextValue(TextCtrl_MH2_Settings, "");
    SetTextValue(TextCtrl_MH3_Settings, "");
    SetTextValue(TextCtrl_MH4_Settings, "");
    SetTextValue(TextCtrl_MH5_Settings, "");
    SetTextValue(TextCtrl_MH6_Settings, "");
    SetTextValue(TextCtrl_MH7_Settings, "");
    SetTextValue(TextCtrl_MH8_Settings, "");

    UpdateStatusPanel();

    if (presets_loaded) {
        PanelPosition->FitInside();
        PanelPathing->FitInside();
        PanelPattern->FitInside();
        PanelDimmer->FitInside();
        PanelBeam->FitInside();
        Layout();
    }

    recall = false;
    UpdateLinkTabState();
}

void MovingHeadPanel::SetPanelStatus(Model* cls)
{
    if (cls == nullptr) {
        return;
    }

    m_isModelGroup = (cls->GetDisplayAs() == DisplayAsType::ModelGroup);
    UpdateGoboChoices(cls);

    // disable all fixtures
    for (int i = 1; i <= 8; ++i) {
        wxString checkbox_ctrl = wxString(fmt::format("IDD_CHECKBOX_MH{}", i));
        wxCheckBox* checkbox = (wxCheckBox*)(FindWindowByName(checkbox_ctrl));
        if (checkbox != nullptr) {
            checkbox->Enable(false);
            checkbox->SetValue(false);
        }
    }

    // find fixture numbers to enable
    auto models = GetModelsForPanel(cls);
    bool single_model = models.size() == 1;
    for (const auto& it : models) {
        if (it->GetDisplayAs() == DisplayAsType::DmxMovingHeadAdv || it->GetDisplayAs() == DisplayAsType::DmxMovingHead) {
            DmxMovingHeadComm* mhead = (DmxMovingHeadComm*)it;
            wxString checkbox_ctrl = wxString(fmt::format("IDD_CHECKBOX_MH{}", mhead->GetFixtureVal()));
            wxCheckBox* checkbox = (wxCheckBox*)(FindWindowByName(checkbox_ctrl));
            if (checkbox != nullptr) {
                checkbox->Enable(true);
                if (single_model) {
                    checkbox->SetValue(true);
                }
            }
        }
    }

    if (single_model) {
        // Hide all the stuff not applicable to a single moving head
        wxButton* button = (wxButton*)(FindWindowByName("ID_BUTTON_All"));
        if (button != nullptr) { button->Hide(); }
        button = (wxButton*)(FindWindowByName("ID_BUTTON_None"));
        if (button != nullptr) { button->Hide(); }
        button = (wxButton*)(FindWindowByName("ID_BUTTON_Evens"));
        if (button != nullptr) { button->Hide(); }
        button = (wxButton*)(FindWindowByName("ID_BUTTON_Odds"));
        if (button != nullptr) { button->Hide(); }
        button = (wxButton*)(FindWindowByName("ID_BUTTON_Left"));
        if (button != nullptr) { button->Hide(); }
        button = (wxButton*)(FindWindowByName("ID_BUTTON_Right"));
        if (button != nullptr) { button->Hide(); }
        wxStaticText* text = (wxStaticText*)(FindWindowByName("ID_STATICTEXT_Fixtures"));
        if (text != nullptr) { text->Hide(); }
        for (int i = 1; i <= 8; ++i) {
            wxString checkbox_ctrl = wxString(fmt::format("IDD_CHECKBOX_MH{}", i));
            wxCheckBox* checkbox = (wxCheckBox*)(FindWindowByName(checkbox_ctrl));
            if (checkbox != nullptr) {
                checkbox->Hide();
            }
        }
        wxTextCtrl* groupings = (wxTextCtrl*)(FindWindowByName("IDD_TEXTCTRL_MHGroupings"));
        if (groupings != nullptr) { groupings->Enable(); groupings->SetValue("1"); groupings->Hide(); }
        wxSlider* slider = (wxSlider*)(FindWindowByName("ID_SLIDER_MHGroupings"));
        if (slider != nullptr) { slider->Enable(); slider->Hide(); }
        BulkEditValueCurveButton* curve = (BulkEditValueCurveButton*)(FindWindowByName("ID_VALUECURVE_MHGroupings"));
        if (curve != nullptr) { curve->Hide(); }
        text = (wxStaticText*)(FindWindowByName("ID_STATICTEXT_Groupings"));
        if (text != nullptr) { text->Hide(); }
    } else {
        wxButton* button = (wxButton*)(FindWindowByName("ID_BUTTON_All"));
        if (button != nullptr) { button->Show(); }
        button = (wxButton*)(FindWindowByName("ID_BUTTON_None"));
        if (button != nullptr) { button->Show(); }
        button = (wxButton*)(FindWindowByName("ID_BUTTON_Evens"));
        if (button != nullptr) { button->Show(); }
        button = (wxButton*)(FindWindowByName("ID_BUTTON_Odds"));
        if (button != nullptr) { button->Show(); }
        button = (wxButton*)(FindWindowByName("ID_BUTTON_Left"));
        if (button != nullptr) { button->Show(); }
        button = (wxButton*)(FindWindowByName("ID_BUTTON_Right"));
        if (button != nullptr) { button->Show(); }
        wxStaticText* text = (wxStaticText*)(FindWindowByName("ID_STATICTEXT_Fixtures"));
        if (text != nullptr) { text->Show(); }
        for (int i = 1; i <= 8; ++i) {
            wxString checkbox_ctrl = wxString(fmt::format("IDD_CHECKBOX_MH{}", i));
            wxCheckBox* checkbox = (wxCheckBox*)(FindWindowByName(checkbox_ctrl));
            if (checkbox != nullptr) {
                checkbox->Show();
            }
        }
        wxTextCtrl* groupings = (wxTextCtrl*)(FindWindowByName("IDD_TEXTCTRL_MHGroupings"));
        if (groupings != nullptr) { groupings->Show(); }
        wxSlider* slider = (wxSlider*)(FindWindowByName("ID_SLIDER_MHGroupings"));
        if (slider != nullptr) { slider->Show(); }
        BulkEditValueCurveButton* curve = (BulkEditValueCurveButton*)(FindWindowByName("ID_VALUECURVE_MHGroupings"));
        if (curve != nullptr) { curve->Show(); }
        text = (wxStaticText*)(FindWindowByName("ID_STATICTEXT_Groupings"));
        if (text != nullptr) { text->Show(); }
    }
    UpdatePatternControlState();
    FlexGridSizerPosition->Layout();
    FlexGridSizer_Main->Layout();
    Refresh();
}
