/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "OtherSettingsPanel.h"
#include "color/xlColourData.h"

//(*InternalHeaders(OtherSettingsPanel)
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/gbsizer.h>
#include <wx/intl.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>
#include <wx/string.h>
#include <wx/textctrl.h>
//*)

#include <wx/preferences.h>
#include "xLightsMain.h"
#include "render/GPURenderUtils.h"
#include "settings/XLightsConfigAdapter.h"

//(*IdInit(OtherSettingsPanel)
const wxWindowID OtherSettingsPanel::ID_CHECKBOX1 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHOICE4 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHECKBOX7 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_STATICTEXT3 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHOICE_CODEC = wxNewId();
const wxWindowID OtherSettingsPanel::ID_STATICTEXT5 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_SPINCTRLDOUBLE_BITRATE = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHECKBOX2 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHECKBOX3 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHECKBOX4 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHECKBOX6 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHECKBOX5 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_STATICTEXT4 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHOICE3 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHECKBOX8 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_STATICTEXT2 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHOICE2 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_STATICTEXT6 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHOICE_ALIASPROMPT = wxNewId();
const wxWindowID OtherSettingsPanel::ID_STATICTEXT8 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHOICE_KEYBINDINGSLOCATION = wxNewId();
const wxWindowID OtherSettingsPanel::ID_TEXTCTRL1 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHECKBOX9 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_STATICTEXT7 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CTRLPINGINTERVAL = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHECKBOX10 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHECKBOX11 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHECKBOX_CustomColorPicker = wxNewId();
const wxWindowID OtherSettingsPanel::ID_STATICTEXT_LAYOUTDOUBLECLICKACTION = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHOICE_LAYOUTDOUBLECLICKACTION = wxNewId();
//*)
const wxWindowID OtherSettingsPanel::ID_CHOICE_GfxBackend = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHOICE_DuplicateGroups = wxNewId();

// saved values, in the same order as the choice entries
static const char* const DuplicateGroupsValues[] = { "Ask", "Always", "Never" };
static constexpr int DuplicateGroupsValueCount = sizeof(DuplicateGroupsValues) / sizeof(DuplicateGroupsValues[0]);

BEGIN_EVENT_TABLE(OtherSettingsPanel,wxPanel)
	//(*EventTable(OtherSettingsPanel)
	//*)
END_EVENT_TABLE()

OtherSettingsPanel::OtherSettingsPanel(wxWindow* parent, xLightsFrame* f, wxWindowID id, const wxPoint& pos, const wxSize& size) :
    frame(f)
{
    //(*Initialize(OtherSettingsPanel)
    wxFlexGridSizer* FlexGridSizer1;
    wxFlexGridSizer* FlexGridSizer2;
    wxFlexGridSizer* FlexGridSizer3;
    wxFlexGridSizer* FlexGridSizer4;
    wxFlexGridSizer* FlexGridSizer5;
    wxFlexGridSizer* FlexGridSizer6;
    wxFlexGridSizer* FlexGridSizer7;
    wxFlexGridSizer* FlexGridSizer8;
    wxFlexGridSizer* FlexGridSizer9;
    wxFlexGridSizer* FlexGridSizer10;
    wxGridBagSizer* GridBagSizer1;
    wxGridBagSizer* GridBagSizer2;
    wxStaticBoxSizer* StaticBoxSizer1;
    wxStaticBoxSizer* StaticBoxSizer2;
    wxStaticBoxSizer* StaticBoxSizer3;
    wxStaticBoxSizer* StaticBoxSizer4;
    wxStaticText* StaticText1;

    Create(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("wxID_ANY"));
    GridBagSizer1 = new wxGridBagSizer(0, 0);
    FlexGridSizer3 = new wxFlexGridSizer(0, 2, 0, 0);
    HardwareVideoDecodingCheckBox = new wxCheckBox(this, ID_CHECKBOX1, _("Hardware Video Decoding"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX1"));
    HardwareVideoDecodingCheckBox->SetValue(false);
    FlexGridSizer3->Add(HardwareVideoDecodingCheckBox, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    HardwareVideoRenderChoice = new wxChoice(this, ID_CHOICE4, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE4"));
    HardwareVideoRenderChoice->SetSelection( HardwareVideoRenderChoice->Append(_("DirectX11")) );
    HardwareVideoRenderChoice->Append(_("FFmpeg Auto"));
    HardwareVideoRenderChoice->Append(_("FFmpeg CUDA"));
    HardwareVideoRenderChoice->Append(_("FFmpeg QSV"));
    HardwareVideoRenderChoice->Append(_("FFmpeg Vulkan"));
    HardwareVideoRenderChoice->Append(_("FFmpeg AMF"));
    HardwareVideoRenderChoice->Append(_("FFmpeg DirectX11"));
    FlexGridSizer3->Add(HardwareVideoRenderChoice, 1, wxALL|wxEXPAND, 5);
    GridBagSizer1->Add(FlexGridSizer3, wxGBPosition(1, 0), wxDefaultSpan, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 0);
    ShaderCheckbox = new wxCheckBox(this, ID_CHECKBOX7, _("Shaders on Background Threads"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX7"));
    ShaderCheckbox->SetValue(false);
    GridBagSizer1->Add(ShaderCheckbox, wxGBPosition(3, 0), wxDefaultSpan, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 5);
    StaticBoxSizer2 = new wxStaticBoxSizer(wxHORIZONTAL, this, _("Video Export Settings"));
    FlexGridSizer1 = new wxFlexGridSizer(0, 2, 0, 0);
    FlexGridSizer1->AddGrowableCol(1);
    StaticText4 = new wxStaticText(this, ID_STATICTEXT3, _("Video Codec:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT3"));
    FlexGridSizer1->Add(StaticText4, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 5);
    ChoiceCodec = new wxChoice(this, ID_CHOICE_CODEC, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE_CODEC"));
    ChoiceCodec->Append(_("Auto"));
    ChoiceCodec->SetSelection( ChoiceCodec->Append(_("H.264")) );
    ChoiceCodec->Append(_("H.265"));
    ChoiceCodec->Append(_("MPEG-4"));
    FlexGridSizer1->Add(ChoiceCodec, 1, wxALL|wxEXPAND, 5);
    StaticText6 = new wxStaticText(this, ID_STATICTEXT5, _("Bitrate(KB/s,0=Auto):"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT5"));
    FlexGridSizer1->Add(StaticText6, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 5);
    SpinCtrlDoubleBitrate = new wxSpinCtrlDouble(this, ID_SPINCTRLDOUBLE_BITRATE, _T("0"), wxDefaultPosition, wxDefaultSize, 0, 0, 90000, 0, 1000, _T("ID_SPINCTRLDOUBLE_BITRATE"));
    SpinCtrlDoubleBitrate->SetValue(_T("0"));
    FlexGridSizer1->Add(SpinCtrlDoubleBitrate, 1, wxALL|wxEXPAND, 5);
    StaticBoxSizer2->Add(FlexGridSizer1, 1, wxALL|wxEXPAND, 0);
    GridBagSizer1->Add(StaticBoxSizer2, wxGBPosition(1, 1), wxGBSpan(4, 1), wxALL|wxEXPAND, 0);
    StaticBoxSizer1 = new wxStaticBoxSizer(wxHORIZONTAL, this, _("Packaging Sequences"));
    GridBagSizer2 = new wxGridBagSizer(0, 0);
    ExcludeVideosCheckBox = new wxCheckBox(this, ID_CHECKBOX2, _("Exclude Videos"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX2"));
    ExcludeVideosCheckBox->SetValue(false);
    GridBagSizer2->Add(ExcludeVideosCheckBox, wxGBPosition(0, 0), wxDefaultSpan, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 5);
    ExcludeAudioCheckBox = new wxCheckBox(this, ID_CHECKBOX3, _("Exclude Audio"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX3"));
    ExcludeAudioCheckBox->SetValue(false);
    GridBagSizer2->Add(ExcludeAudioCheckBox, wxGBPosition(0, 1), wxDefaultSpan, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 5);
    StaticBoxSizer1->Add(GridBagSizer2, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
    GridBagSizer1->Add(StaticBoxSizer1, wxGBPosition(5, 1), wxGBSpan(2, 1), wxALL|wxEXPAND, 0);
    CheckBox_BatchRenderPromptIssues = new wxCheckBox(this, ID_CHECKBOX4, _("Prompt issues during batch render"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX4"));
    CheckBox_BatchRenderPromptIssues->SetValue(true);
    GridBagSizer1->Add(CheckBox_BatchRenderPromptIssues, wxGBPosition(4, 0), wxDefaultSpan, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 5);
    CheckBox_PurgeDownloadCache = new wxCheckBox(this, ID_CHECKBOX6, _("Purge download cache at startup"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX6"));
    CheckBox_PurgeDownloadCache->SetValue(false);
    GridBagSizer1->Add(CheckBox_PurgeDownloadCache, wxGBPosition(5, 0), wxDefaultSpan, wxALL|wxEXPAND, 5);
    CheckBox_IgnoreVendorModelRecommendations = new wxCheckBox(this, ID_CHECKBOX5, _("Ignore vendor model recommendations"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX5"));
    CheckBox_IgnoreVendorModelRecommendations->SetValue(false);
    GridBagSizer1->Add(CheckBox_IgnoreVendorModelRecommendations, wxGBPosition(9, 0), wxDefaultSpan, wxALL|wxEXPAND, 5);
    StaticBoxSizer3 = new wxStaticBoxSizer(wxHORIZONTAL, this, _("Tip Of The Day"));
    FlexGridSizer2 = new wxFlexGridSizer(0, 2, 0, 0);
    StaticText5 = new wxStaticText(this, ID_STATICTEXT4, _("Minimum Tip Level"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT4"));
    FlexGridSizer2->Add(StaticText5, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    Choice_MinTipLevel = new wxChoice(this, ID_CHOICE3, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE3"));
    Choice_MinTipLevel->Append(_("Off"));
    Choice_MinTipLevel->SetSelection( Choice_MinTipLevel->Append(_("Beginner")) );
    Choice_MinTipLevel->Append(_("Intermediate"));
    Choice_MinTipLevel->Append(_("Advanced"));
    Choice_MinTipLevel->Append(_("Expert"));
    FlexGridSizer2->Add(Choice_MinTipLevel, 1, wxALL|wxEXPAND, 5);
    FlexGridSizer2->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    CheckBox_RecycleTips = new wxCheckBox(this, ID_CHECKBOX8, _("Recycle tips once all seen"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX8"));
    CheckBox_RecycleTips->SetValue(false);
    FlexGridSizer2->Add(CheckBox_RecycleTips, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    StaticBoxSizer3->Add(FlexGridSizer2, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    GridBagSizer1->Add(StaticBoxSizer3, wxGBPosition(7, 1), wxGBSpan(2, 1), wxALL|wxEXPAND, 0);
    FlexGridSizer5 = new wxFlexGridSizer(0, 2, 0, 0);
    StaticText3 = new wxStaticText(this, ID_STATICTEXT2, _("Link controller upload:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT2"));
    FlexGridSizer5->Add(StaticText3, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    Choice_LinkControllerUpload = new wxChoice(this, ID_CHOICE2, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE2"));
    Choice_LinkControllerUpload->SetSelection( Choice_LinkControllerUpload->Append(_("None")) );
    Choice_LinkControllerUpload->Append(_("Inputs and Outputs"));
    FlexGridSizer5->Add(Choice_LinkControllerUpload, 1, wxALL|wxEXPAND, 5);
    GridBagSizer1->Add(FlexGridSizer5, wxGBPosition(7, 0), wxDefaultSpan, wxALL|wxEXPAND, 0);
    FlexGridSizer7 = new wxFlexGridSizer(0, 2, 0, 0);
    StaticText7 = new wxStaticText(this, ID_STATICTEXT6, _("Model renaming alias behavior:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT6"));
    FlexGridSizer7->Add(StaticText7, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    Choice_AliasPromptBehavior = new wxChoice(this, ID_CHOICE_ALIASPROMPT, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE_ALIASPROMPT"));
    Choice_AliasPromptBehavior->SetSelection( Choice_AliasPromptBehavior->Append(_("Always Prompt")) );
    Choice_AliasPromptBehavior->Append(_("Always Yes"));
    Choice_AliasPromptBehavior->Append(_("Always No"));
    FlexGridSizer7->Add(Choice_AliasPromptBehavior, 1, wxALL|wxEXPAND, 5);
    GridBagSizer1->Add(FlexGridSizer7, wxGBPosition(8, 0), wxDefaultSpan, wxALL|wxEXPAND, 0);
    FlexGridSizer9 = new wxFlexGridSizer(0, 2, 0, 0);
    StaticText9 = new wxStaticText(this, ID_STATICTEXT8, _("Use keybindings from:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT8"));
    FlexGridSizer9->Add(StaticText9, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    Choice_KeybindingsLocation = new wxChoice(this, ID_CHOICE_KEYBINDINGSLOCATION, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE_KEYBINDINGSLOCATION"));
    Choice_KeybindingsLocation->SetSelection( Choice_KeybindingsLocation->Append(_("Show Folder")) );
    Choice_KeybindingsLocation->Append(_("AppData-shared"));
    FlexGridSizer9->Add(Choice_KeybindingsLocation, 1, wxALL|wxEXPAND, 5);
    GridBagSizer1->Add(FlexGridSizer9, wxGBPosition(6, 0), wxDefaultSpan, wxALL|wxEXPAND, 0);
    FlexGridSizer6 = new wxFlexGridSizer(0, 2, 0, 0);
    StaticText1 = new wxStaticText(this, wxID_ANY, _("eMail Address:"), wxDefaultPosition, wxDefaultSize, 0, _T("wxID_ANY"));
    FlexGridSizer6->Add(StaticText1, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 5);
    eMailTextControl = new wxTextCtrl(this, ID_TEXTCTRL1, _("noone@nowhere.xlights.org"), wxDefaultPosition, wxDLG_UNIT(this,wxSize(180,-1)), 0, wxDefaultValidator, _T("ID_TEXTCTRL1"));
    FlexGridSizer6->Add(eMailTextControl, 1, wxALL|wxEXPAND, 5);
    GridBagSizer1->Add(FlexGridSizer6, wxGBPosition(0, 0), wxGBSpan(1, 2), wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 0);
    GPURenderCheckbox = new wxCheckBox(this, ID_CHECKBOX9, _("GPU Rendering"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX9"));
    GPURenderCheckbox->SetValue(true);
    GPURenderCheckbox->SetToolTip(_("Some effects can be rendered on the GPU if this is enabled."));
    GridBagSizer1->Add(GPURenderCheckbox, wxGBPosition(2, 0), wxDefaultSpan, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer8 = new wxFlexGridSizer(0, 2, 0, 0);
    FlexGridSizer8->AddGrowableCol(1);
    StaticText8 = new wxStaticText(this, ID_STATICTEXT7, _("Controller ping interval in seconds (0=Off):"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT7"));
    FlexGridSizer8->Add(StaticText8, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    CtrlPingInterval = new wxSpinCtrlDouble(this, ID_CTRLPINGINTERVAL, _T("0"), wxDefaultPosition, wxDefaultSize, 0, 0, 300, 0, 10, _T("ID_CTRLPINGINTERVAL"));
    CtrlPingInterval->SetValue(_T("0"));
    FlexGridSizer8->Add(CtrlPingInterval, 1, wxALL|wxEXPAND, 5);
    GridBagSizer1->Add(FlexGridSizer8, wxGBPosition(10, 0), wxDefaultSpan, wxALL, 0);
    StaticBoxSizer4 = new wxStaticBoxSizer(wxHORIZONTAL, this, _("Moving Head Adv - Position Zones"));
    FlexGridSizer4 = new wxFlexGridSizer(0, 1, 0, 0);
    CheckBox_EnablePositionZones = new wxCheckBox(this, ID_CHECKBOX10, _("Enable Position Zones"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX10"));
    CheckBox_EnablePositionZones->SetValue(true);
    FlexGridSizer4->Add(CheckBox_EnablePositionZones, 1, wxALL, 5);
    CheckBox_ShowZoneIndicator = new wxCheckBox(this, ID_CHECKBOX11, _("Show Zone Indicator in Preview"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX11"));
    CheckBox_ShowZoneIndicator->SetValue(false);
    FlexGridSizer4->Add(CheckBox_ShowZoneIndicator, 1, wxALL, 5);
    StaticBoxSizer4->Add(FlexGridSizer4, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    GridBagSizer1->Add(StaticBoxSizer4, wxGBPosition(11, 0), wxGBSpan(2, 1), wxALL|wxEXPAND, 0);
    CheckBox_UseCustomColorPicker = new wxCheckBox(this, ID_CHECKBOX_CustomColorPicker, _("Use custom color picker"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX_CustomColorPicker"));
    CheckBox_UseCustomColorPicker->SetValue(false);
    GridBagSizer1->Add(CheckBox_UseCustomColorPicker, wxGBPosition(9, 1), wxDefaultSpan, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer10 = new wxFlexGridSizer(0, 2, 0, 0);
    StaticText10 = new wxStaticText(this, ID_STATICTEXT_LAYOUTDOUBLECLICKACTION, _("Double-click on layout opens:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_LAYOUTDOUBLECLICKACTION"));
    FlexGridSizer10->Add(StaticText10, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    Choice_LayoutDoubleClickAction = new wxChoice(this, ID_CHOICE_LAYOUTDOUBLECLICKACTION, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE_LAYOUTDOUBLECLICKACTION"));
    Choice_LayoutDoubleClickAction->SetSelection( Choice_LayoutDoubleClickAction->Append(_("Faces/States/Submodels")) );
    Choice_LayoutDoubleClickAction->Append(_("Unassigned"));
    FlexGridSizer10->Add(Choice_LayoutDoubleClickAction, 1, wxALL|wxEXPAND, 5);
    GridBagSizer1->Add(FlexGridSizer10, wxGBPosition(11, 1), wxDefaultSpan, wxALL|wxEXPAND, 0);
    SetSizer(GridBagSizer1);

    Connect(ID_CHECKBOX1, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&OtherSettingsPanel::OnControlChanged);
    Connect(ID_CHOICE4, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&OtherSettingsPanel::OnControlChanged);
    Connect(ID_CHECKBOX7, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&OtherSettingsPanel::OnControlChanged);
    Connect(ID_CHOICE_CODEC, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&OtherSettingsPanel::OnControlChanged);
    Connect(ID_SPINCTRLDOUBLE_BITRATE, wxEVT_SPINCTRLDOUBLE, (wxObjectEventFunction)&OtherSettingsPanel::OnSpinCtrlDoubleBitrateChange);
    Connect(ID_CHECKBOX2, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&OtherSettingsPanel::OnControlChanged);
    Connect(ID_CHECKBOX3, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&OtherSettingsPanel::OnControlChanged);
    Connect(ID_CHECKBOX4, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&OtherSettingsPanel::OnControlChanged);
    Connect(ID_CHECKBOX6, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&OtherSettingsPanel::OnControlChanged);
    Connect(ID_CHECKBOX5, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&OtherSettingsPanel::OnControlChanged);
    Connect(ID_CHOICE3, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&OtherSettingsPanel::OnControlChanged);
    Connect(ID_CHECKBOX8, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&OtherSettingsPanel::OnControlChanged);
    Connect(ID_CHOICE2, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&OtherSettingsPanel::OnControlChanged);
    Connect(ID_CHOICE_ALIASPROMPT, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&OtherSettingsPanel::OnControlChanged);
    Connect(ID_CHOICE_KEYBINDINGSLOCATION, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&OtherSettingsPanel::OnControlChanged);
    Connect(ID_TEXTCTRL1, wxEVT_COMMAND_TEXT_UPDATED, (wxObjectEventFunction)&OtherSettingsPanel::OnControlChanged);
    Connect(ID_TEXTCTRL1, wxEVT_COMMAND_TEXT_ENTER, (wxObjectEventFunction)&OtherSettingsPanel::OnControlChanged);
    Connect(ID_CHECKBOX9, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&OtherSettingsPanel::OnControlChanged);
    Connect(ID_CTRLPINGINTERVAL, wxEVT_SPINCTRLDOUBLE, (wxObjectEventFunction)&OtherSettingsPanel::OnSpinCtrlDoubleBitrateChange);
    Connect(ID_CHECKBOX10, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&OtherSettingsPanel::OnControlChanged);
    Connect(ID_CHECKBOX11, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&OtherSettingsPanel::OnControlChanged);
    Connect(ID_CHECKBOX_CustomColorPicker, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&OtherSettingsPanel::OnControlChanged);
    Connect(ID_CHOICE_LAYOUTDOUBLECLICKACTION, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&OtherSettingsPanel::OnControlChanged);
    Connect(wxEVT_PAINT, (wxObjectEventFunction)&OtherSettingsPanel::OnPaint);
    //*)

#ifdef HAVE_VULKAN
    // Hand-added outside the wxSmith guards: preview graphics backend choice
    // (read directly by xlVulkanCanvas::VulkanSelected at startup).
    {
        wxFlexGridSizer* gfxSizer = new wxFlexGridSizer(0, 2, 0, 0);
        wxStaticText* gfxLabel = new wxStaticText(this, wxID_ANY, _("Preview graphics (restart required):"));
        gfxSizer->Add(gfxLabel, 1, wxALL | wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL, 5);
        GraphicsBackendChoice = new wxChoice(this, ID_CHOICE_GfxBackend);
        // "Auto" uses Vulkan only when OpenGL would fall back to software
        // rendering anyway (e.g. llvmpipe in a VM); otherwise it keeps hardware
        // OpenGL.  See xlVulkanCanvas::VulkanSelected.
        GraphicsBackendChoice->Append(_("Auto"));
        GraphicsBackendChoice->Append(_("OpenGL"));
        GraphicsBackendChoice->Append(_("Vulkan"));
        GraphicsBackendChoice->SetSelection(0);
        gfxSizer->Add(GraphicsBackendChoice, 1, wxALL | wxEXPAND, 5);
        GridBagSizer1->Add(gfxSizer, wxGBPosition(10, 1), wxDefaultSpan, wxALL | wxEXPAND, 0);
        Connect(ID_CHOICE_GfxBackend, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&OtherSettingsPanel::OnControlChanged);
    }
#endif

    // hand-added outside the wxSmith guards
    {
        wxBoxSizer* dupBox = new wxBoxSizer(wxVERTICAL);
        wxFlexGridSizer* dupSizer = new wxFlexGridSizer(0, 2, 0, 0);
        wxStaticText* dupLabel = new wxStaticText(this, wxID_ANY, _("Add Duplicated Models to Groups:"));
        dupSizer->Add(dupLabel, 1, wxALL | wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL, 5);
        Choice_DuplicateGroups = new wxChoice(this, ID_CHOICE_DuplicateGroups);
        Choice_DuplicateGroups->Append(_("Ask Every Time"));
        Choice_DuplicateGroups->Append(_("Always"));
        Choice_DuplicateGroups->Append(_("Never"));
        Choice_DuplicateGroups->SetSelection(0);
        dupSizer->Add(Choice_DuplicateGroups, 1, wxALL | wxEXPAND, 5);
        dupBox->Add(dupSizer, 0, wxEXPAND, 0);
        wxStaticText* dupDescription = new wxStaticText(this, wxID_ANY, _("Choose whether duplicated models are automatically added to the same groups as the original."));
        dupDescription->SetForegroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));
        dupDescription->Wrap(FromDIP(360));
        dupBox->Add(dupDescription, 0, wxLEFT | wxRIGHT | wxBOTTOM, 5);
        GridBagSizer1->Add(dupBox, wxGBPosition(12, 1), wxDefaultSpan, wxALL | wxEXPAND, 0);
        Connect(ID_CHOICE_DuplicateGroups, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&OtherSettingsPanel::OnControlChanged);
    }

    // Hand-added outside the wxSmith guards, and only where a collaboration
    // transport exists.
    if (frame->CollaborationAvailable()) {
        CollaborationCheckBox = new wxCheckBox(this, wxID_ANY, _("Live collaboration (beta)"));
        CollaborationCheckBox->SetToolTip(_("Host or join sessions where several people edit one sequence at once (File > Collaborate)."));
        GridBagSizer1->Add(CollaborationCheckBox, wxGBPosition(13, 0), wxDefaultSpan, wxALL | wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL, 5);
        CollaborationCheckBox->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent& e) { OnControlChanged(e); });
    }

#ifdef __LINUX__
    // The renderer choice list is Windows-vendor-specific (CUDA/QSV/AMF/
    // DirectX11); Linux's decode path always auto-tries vaapi then vdpau
    // (FFmpegVideoReader.cpp reopenContext()), so there is nothing for this
    // dropdown to select between here. The checkbox itself is real: it gates
    // that vaapi/vdpau auto-selection.
    ShaderCheckbox->Hide();
    HardwareVideoRenderChoice->Hide();
#endif
#ifdef __WXOSX__
    ShaderCheckbox->Hide();
    HardwareVideoRenderChoice->Hide();
#endif
#ifdef __WXMSW__
    MSWDisableComposited();
#endif
    // Hardware GPU compute backend (Metal / Vulkan) — hide the toggle when no
    // usable device is present, independent of the user-toggleable enable flag.
    if (GPURenderUtils::GetGPUEffectConcurrency() <= 0) {
        GPURenderCheckbox->Hide();
    }

    TransferDataToWindow();
}

OtherSettingsPanel::~OtherSettingsPanel()
{
	//(*Destroy(OtherSettingsPanel)
	//*)
}

bool OtherSettingsPanel::TransferDataFromWindow() {
    frame->SetExcludeAudioFromPackagedSequences(ExcludeAudioCheckBox->IsChecked());
    frame->SetExcludeVideosFromPackagedSequences(ExcludeVideosCheckBox->IsChecked());
    frame->SetHardwareVideoAccelerated(HardwareVideoDecodingCheckBox->IsChecked());
#ifdef __WXMSW__
    frame->SetHardwareVideoRenderer(HardwareVideoRenderChoice->GetSelection());
    HardwareVideoRenderChoice->Enable(HardwareVideoDecodingCheckBox->IsChecked());
#endif
    frame->SetUseGPURendering(GPURenderCheckbox->IsChecked());
    frame->SetShadersOnBackgroundThreads(ShaderCheckbox->IsChecked());
    frame->SetUserEMAIL(eMailTextControl->GetValue());
    frame->SetLinkedControllerUpload(Choice_LinkControllerUpload->GetStringSelection());
    frame->SetRenameModelAliasPromptBehavior(Choice_AliasPromptBehavior->GetStringSelection());
    frame->SetKeybindingsLocation(Choice_KeybindingsLocation->GetStringSelection());
    frame->SetLayoutDoubleClickAction(Choice_LayoutDoubleClickAction->GetStringSelection());
    const int duplicateGroups = Choice_DuplicateGroups->GetSelection();
    frame->SetDuplicateGroupsBehavior(DuplicateGroupsValues[duplicateGroups >= 0 && duplicateGroups < DuplicateGroupsValueCount ? duplicateGroups : 0]);
	frame->SetPromptBatchRenderIssues(CheckBox_BatchRenderPromptIssues->GetValue());
	frame->SetIgnoreVendorModelRecommendations(CheckBox_IgnoreVendorModelRecommendations->GetValue());
    frame->SetControllerPingInterval(CtrlPingInterval->GetValue());
	frame->SetPurgeDownloadCacheOnStart(CheckBox_PurgeDownloadCache->GetValue());
    frame->SetVideoExportCodec(ChoiceCodec->GetStringSelection());
    frame->SetVideoExportBitrate(SpinCtrlDoubleBitrate->GetValue());
    frame->SetMinTipLevel(Choice_MinTipLevel->GetStringSelection());
    frame->SetRecycleTips(!CheckBox_RecycleTips->GetValue());
    frame->SetEnablePositionZones(CheckBox_EnablePositionZones->GetValue());
    frame->SetShowZoneIndicator(CheckBox_ShowZoneIndicator->GetValue());
    xlColourData::INSTANCE.SetUseCustomPicker(CheckBox_UseCustomColorPicker->IsChecked());
    if (CollaborationCheckBox != nullptr) {
        frame->SetCollaborationEnabled(CollaborationCheckBox->IsChecked());
    }
#ifdef HAVE_VULKAN
    if (GraphicsBackendChoice != nullptr) {
        auto* config = GetXLightsConfig();
        config->Write("xLightsGraphicsBackend", GraphicsBackendChoice->GetStringSelection());
        config->Flush();
    }
#endif
    return true;
}

bool OtherSettingsPanel::TransferDataToWindow() {
    ExcludeAudioCheckBox->SetValue(frame->ExcludeAudioFromPackagedSequences());
    ExcludeVideosCheckBox->SetValue(frame->ExcludeVideosFromPackagedSequences());
    HardwareVideoDecodingCheckBox->SetValue(frame->HardwareVideoAccelerated());
#ifdef __WXMSW__
    HardwareVideoRenderChoice->SetSelection(frame->HardwareVideoRenderer());
    HardwareVideoRenderChoice->Enable(frame->HardwareVideoAccelerated());
#endif
    GPURenderCheckbox->SetValue(frame->UseGPURendering());
    ShaderCheckbox->SetValue(frame->ShadersOnBackgroundThreads());
    eMailTextControl->ChangeValue(frame->UserEMAIL());
	Choice_LinkControllerUpload->SetStringSelection(frame->GetLinkedControllerUpload());
    Choice_AliasPromptBehavior->SetStringSelection(frame->GetRenameModelAliasPromptBehavior());
    Choice_KeybindingsLocation->SetStringSelection(frame->GetKeybindingsLocation());
    Choice_LayoutDoubleClickAction->SetStringSelection(frame->GetLayoutDoubleClickAction());
    Choice_DuplicateGroups->SetSelection(0);
    for (int i = 0; i < DuplicateGroupsValueCount; ++i) {
        if (frame->GetDuplicateGroupsBehavior() == DuplicateGroupsValues[i]) {
            Choice_DuplicateGroups->SetSelection(i);
        }
    }
	CheckBox_BatchRenderPromptIssues->SetValue(frame->GetPromptBatchRenderIssues());
	CheckBox_IgnoreVendorModelRecommendations->SetValue(frame->GetIgnoreVendorModelRecommendations());
    CtrlPingInterval->SetValue(frame->GetControllerPingInterval());
	CheckBox_PurgeDownloadCache->SetValue(frame->GetPurgeDownloadCacheOnStart());
    ChoiceCodec->SetStringSelection(frame->GetVideoExportCodec());
    SpinCtrlDoubleBitrate->SetValue(frame->GetVideoExportBitrate());
    Choice_MinTipLevel->SetStringSelection(frame->GetMinTipLevel());
    CheckBox_RecycleTips->SetValue(!frame->GetRecycleTips());
    CheckBox_EnablePositionZones->SetValue(frame->GetEnablePositionZones());
    CheckBox_ShowZoneIndicator->SetValue(frame->GetShowZoneIndicator());
    CheckBox_UseCustomColorPicker->SetValue(xlColourData::INSTANCE.UseCustomPicker());
    if (CollaborationCheckBox != nullptr) {
        CollaborationCheckBox->SetValue(frame->GetCollaborationEnabled());
    }
#ifdef HAVE_VULKAN
    if (GraphicsBackendChoice != nullptr) {
        wxString backend = GetXLightsConfig()->Read("xLightsGraphicsBackend", "Auto");
        if (!GraphicsBackendChoice->SetStringSelection(backend)) {
            GraphicsBackendChoice->SetSelection(0);
        }
    }
#endif

// Remove attempt to sneak functionality into the windows build
#ifndef __WXMSW__
#ifndef IGNORE_VENDORS
    CheckBox_IgnoreVendorModelRecommendations->SetValue(false);
    CheckBox_IgnoreVendorModelRecommendations->Hide();
#endif
#endif
	return true;
}

void OtherSettingsPanel::OnControlChanged(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    } else {
#ifdef __WXMSW__
        frame->SetHardwareVideoRenderer(HardwareVideoRenderChoice->GetSelection());
        HardwareVideoRenderChoice->Enable(HardwareVideoDecodingCheckBox->IsChecked());
#endif
        return;
    }
}

void OtherSettingsPanel::OnSpinCtrlDoubleBitrateChange(wxSpinDoubleEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void OtherSettingsPanel::OnPaint(wxPaintEvent& event)
{
}
