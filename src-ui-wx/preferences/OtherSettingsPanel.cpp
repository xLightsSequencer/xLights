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
#include "PreferencesLayout.h"
#include "color/xlColourData.h"

#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/intl.h>
#include <wx/spinctrl.h>
#include <wx/string.h>
#include <wx/textctrl.h>

#include <wx/preferences.h>
#include "xLightsMain.h"
#include "render/GPURenderUtils.h"
#include "settings/XLightsConfigAdapter.h"

const wxWindowID OtherSettingsPanel::ID_CHECKBOX1 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHOICE4 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHECKBOX7 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHOICE_CODEC = wxNewId();
const wxWindowID OtherSettingsPanel::ID_SPINCTRLDOUBLE_BITRATE = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHECKBOX2 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHECKBOX3 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHECKBOX4 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHECKBOX6 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHECKBOX5 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHOICE3 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHECKBOX8 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHOICE2 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHOICE_ALIASPROMPT = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHOICE_KEYBINDINGSLOCATION = wxNewId();
const wxWindowID OtherSettingsPanel::ID_TEXTCTRL1 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHECKBOX9 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CTRLPINGINTERVAL = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHECKBOX10 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHECKBOX11 = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHECKBOX_CustomColorPicker = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHOICE_LAYOUTDOUBLECLICKACTION = wxNewId();
const wxWindowID OtherSettingsPanel::ID_CHOICE_GfxBackend = wxNewId();

BEGIN_EVENT_TABLE(OtherSettingsPanel,wxPanel)
END_EVENT_TABLE()

OtherSettingsPanel::OtherSettingsPanel(wxWindow* parent, xLightsFrame* f, wxWindowID id, const wxPoint& pos, const wxSize& size) :
    frame(f)
{
    Create(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("wxID_ANY"));
    HardwareVideoDecodingCheckBox = new wxCheckBox(this, ID_CHECKBOX1, _("Hardware Video Decoding"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX1"));
    HardwareVideoDecodingCheckBox->SetValue(false);
    HardwareVideoRenderChoice = new wxChoice(this, ID_CHOICE4, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE4"));
    HardwareVideoRenderChoice->SetSelection( HardwareVideoRenderChoice->Append(_("DirectX11")) );
    HardwareVideoRenderChoice->Append(_("FFmpeg Auto"));
    HardwareVideoRenderChoice->Append(_("FFmpeg CUDA"));
    HardwareVideoRenderChoice->Append(_("FFmpeg QSV"));
    HardwareVideoRenderChoice->Append(_("FFmpeg Vulkan"));
    HardwareVideoRenderChoice->Append(_("FFmpeg AMF"));
    HardwareVideoRenderChoice->Append(_("FFmpeg DirectX11"));
    ShaderCheckbox = new wxCheckBox(this, ID_CHECKBOX7, _("Shaders on Background Threads"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX7"));
    ShaderCheckbox->SetValue(false);
    ChoiceCodec = new wxChoice(this, ID_CHOICE_CODEC, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE_CODEC"));
    ChoiceCodec->Append(_("Auto"));
    ChoiceCodec->SetSelection( ChoiceCodec->Append(_("H.264")) );
    ChoiceCodec->Append(_("H.265"));
    ChoiceCodec->Append(_("MPEG-4"));
    SpinCtrlDoubleBitrate = new wxSpinCtrlDouble(this, ID_SPINCTRLDOUBLE_BITRATE, _T("0"), wxDefaultPosition, wxDefaultSize, 0, 0, 90000, 0, 1000, _T("ID_SPINCTRLDOUBLE_BITRATE"));
    SpinCtrlDoubleBitrate->SetValue(_T("0"));
    ExcludeVideosCheckBox = new wxCheckBox(this, ID_CHECKBOX2, _("Exclude Videos"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX2"));
    ExcludeVideosCheckBox->SetValue(false);
    ExcludeAudioCheckBox = new wxCheckBox(this, ID_CHECKBOX3, _("Exclude Audio"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX3"));
    ExcludeAudioCheckBox->SetValue(false);
    CheckBox_BatchRenderPromptIssues = new wxCheckBox(this, ID_CHECKBOX4, _("Prompt issues during batch render"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX4"));
    CheckBox_BatchRenderPromptIssues->SetValue(true);
    CheckBox_PurgeDownloadCache = new wxCheckBox(this, ID_CHECKBOX6, _("Purge download cache at startup"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX6"));
    CheckBox_PurgeDownloadCache->SetValue(false);
    CheckBox_IgnoreVendorModelRecommendations = new wxCheckBox(this, ID_CHECKBOX5, _("Ignore vendor model recommendations"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX5"));
    CheckBox_IgnoreVendorModelRecommendations->SetValue(false);
    Choice_MinTipLevel = new wxChoice(this, ID_CHOICE3, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE3"));
    Choice_MinTipLevel->Append(_("Off"));
    Choice_MinTipLevel->SetSelection( Choice_MinTipLevel->Append(_("Beginner")) );
    Choice_MinTipLevel->Append(_("Intermediate"));
    Choice_MinTipLevel->Append(_("Advanced"));
    Choice_MinTipLevel->Append(_("Expert"));
    CheckBox_RecycleTips = new wxCheckBox(this, ID_CHECKBOX8, _("Recycle tips once all seen"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX8"));
    CheckBox_RecycleTips->SetValue(false);
    Choice_LinkControllerUpload = new wxChoice(this, ID_CHOICE2, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE2"));
    Choice_LinkControllerUpload->SetSelection( Choice_LinkControllerUpload->Append(_("None")) );
    Choice_LinkControllerUpload->Append(_("Inputs and Outputs"));
    Choice_AliasPromptBehavior = new wxChoice(this, ID_CHOICE_ALIASPROMPT, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE_ALIASPROMPT"));
    Choice_AliasPromptBehavior->SetSelection( Choice_AliasPromptBehavior->Append(_("Always Prompt")) );
    Choice_AliasPromptBehavior->Append(_("Always Yes"));
    Choice_AliasPromptBehavior->Append(_("Always No"));
    Choice_KeybindingsLocation = new wxChoice(this, ID_CHOICE_KEYBINDINGSLOCATION, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE_KEYBINDINGSLOCATION"));
    Choice_KeybindingsLocation->SetSelection( Choice_KeybindingsLocation->Append(_("Show Folder")) );
    Choice_KeybindingsLocation->Append(_("AppData-shared"));
    eMailTextControl = new wxTextCtrl(this, ID_TEXTCTRL1, _("noone@nowhere.xlights.org"), wxDefaultPosition, wxDLG_UNIT(this,wxSize(180,-1)), 0, wxDefaultValidator, _T("ID_TEXTCTRL1"));
    GPURenderCheckbox = new wxCheckBox(this, ID_CHECKBOX9, _("GPU Rendering"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX9"));
    GPURenderCheckbox->SetValue(true);
    GPURenderCheckbox->SetToolTip(_("Some effects can be rendered on the GPU if this is enabled."));
    CtrlPingInterval = new wxSpinCtrlDouble(this, ID_CTRLPINGINTERVAL, _T("0"), wxDefaultPosition, wxDefaultSize, 0, 0, 300, 0, 10, _T("ID_CTRLPINGINTERVAL"));
    CtrlPingInterval->SetValue(_T("0"));
    CheckBox_EnablePositionZones = new wxCheckBox(this, ID_CHECKBOX10, _("Enable Position Zones"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX10"));
    CheckBox_EnablePositionZones->SetValue(true);
    CheckBox_ShowZoneIndicator = new wxCheckBox(this, ID_CHECKBOX11, _("Show Zone Indicator in Preview"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX11"));
    CheckBox_ShowZoneIndicator->SetValue(false);
    CheckBox_UseCustomColorPicker = new wxCheckBox(this, ID_CHECKBOX_CustomColorPicker, _("Use custom color picker"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX_CustomColorPicker"));
    CheckBox_UseCustomColorPicker->SetValue(false);
    Choice_LayoutDoubleClickAction = new wxChoice(this, ID_CHOICE_LAYOUTDOUBLECLICKACTION, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE_LAYOUTDOUBLECLICKACTION"));
    Choice_LayoutDoubleClickAction->SetSelection( Choice_LayoutDoubleClickAction->Append(_("Faces/States/Submodels")) );
    Choice_LayoutDoubleClickAction->Append(_("Unassigned"));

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
#ifdef HAVE_VULKAN
    // "Auto" uses Vulkan only when OpenGL would fall back to software
    // rendering anyway (e.g. llvmpipe in a VM); otherwise it keeps hardware
    // OpenGL.  Read directly by xlVulkanCanvas::VulkanSelected at startup.
    GraphicsBackendChoice = new wxChoice(this, ID_CHOICE_GfxBackend);
    GraphicsBackendChoice->Append(_("Auto"));
    GraphicsBackendChoice->Append(_("OpenGL"));
    GraphicsBackendChoice->Append(_("Vulkan"));
    GraphicsBackendChoice->SetSelection(0);
    Connect(ID_CHOICE_GfxBackend, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&OtherSettingsPanel::OnControlChanged);
#endif

    // Only where a collaboration transport exists.
    if (frame->CollaborationAvailable()) {
        CollaborationCheckBox = new wxCheckBox(this, wxID_ANY, _("Live collaboration (beta)"));
        CollaborationCheckBox->SetToolTip(_("Host or join sessions where several people edit one sequence at once (File > Collaborate)."));
        CollaborationCheckBox->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent& e) { OnControlChanged(e); });
    }


    PreferencesLayout layout(this);
    layout.AddHeading(_("General"));
    layout.AddRow(_("Email Address"), eMailTextControl);
    layout.AddRow(_("Use Key Bindings From"), Choice_KeybindingsLocation);
    layout.AddCheckBox(CheckBox_UseCustomColorPicker);
    layout.AddCheckBox(CheckBox_PurgeDownloadCache);
    if (CollaborationCheckBox != nullptr) {
        layout.AddCheckBox(CollaborationCheckBox);
    }
    layout.AddHeading(_("Rendering"));
    // Hardware GPU compute backend (Metal / Vulkan) — hide the toggle when no
    // usable device is present, independent of the user-toggleable enable flag.
    if (GPURenderUtils::GetGPUEffectConcurrency() > 0) {
        layout.AddCheckBox(GPURenderCheckbox);
    } else {
        GPURenderCheckbox->Hide();
    }
#ifdef __WXMSW__
    layout.AddCheckBox(ShaderCheckbox);
#endif
    layout.AddCheckBox(CheckBox_BatchRenderPromptIssues);
    layout.AddCheckBox(HardwareVideoDecodingCheckBox);
#ifdef __WXMSW__
    layout.AddRow(_("Video Decoder"), HardwareVideoRenderChoice);
#endif
#ifdef HAVE_VULKAN
    layout.AddRow(_("Preview Graphics (restart required)"), GraphicsBackendChoice);
#endif
    layout.AddHeading(_("Layout and Controllers"));
    layout.AddRow(_("Double-click on Layout Opens"), Choice_LayoutDoubleClickAction);
    layout.AddRow(_("Alias When Renaming a Model"), Choice_AliasPromptBehavior);
    layout.AddRow(_("Link Controller Upload"), Choice_LinkControllerUpload);
    layout.AddRow(_("Controller Ping Interval (seconds, 0 = off)"), CtrlPingInterval);
#if defined(__WXMSW__) || defined(IGNORE_VENDORS)
    layout.AddCheckBox(CheckBox_IgnoreVendorModelRecommendations);
#endif
    layout.AddHeading(_("Moving Head Position Zones"));
    layout.AddCheckBox(CheckBox_EnablePositionZones);
    layout.AddCheckBox(CheckBox_ShowZoneIndicator);
    layout.AddHeading(_("Video Export"));
    layout.AddRow(_("Video Codec"), ChoiceCodec);
    layout.AddRow(_("Bitrate (KB/s, 0 = auto)"), SpinCtrlDoubleBitrate);
    layout.AddHeading(_("Packaging Sequences"));
    layout.AddCheckBox(ExcludeVideosCheckBox);
    layout.AddCheckBox(ExcludeAudioCheckBox);
    layout.AddHeading(_("Tip Of The Day"));
    layout.AddRow(_("Minimum Tip Level"), Choice_MinTipLevel);
    layout.AddCheckBox(CheckBox_RecycleTips);
    layout.Finish();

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

    TransferDataToWindow();
}

OtherSettingsPanel::~OtherSettingsPanel()
{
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
