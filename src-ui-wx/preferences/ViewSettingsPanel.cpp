/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "ViewSettingsPanel.h"
#include "PreferencesLayout.h"

#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/intl.h>
#include <wx/string.h>

#include "../graphics/xlGraphicsBase.h"
#include "xLightsMain.h"
#include <wx/preferences.h>

const wxWindowID ViewSettingsPanel::ID_CHOICE3 = wxNewId();
const wxWindowID ViewSettingsPanel::ID_CHOICE4 = wxNewId();
const wxWindowID ViewSettingsPanel::ID_CHOICE5 = wxNewId();
const wxWindowID ViewSettingsPanel::ID_CHECKBOX1 = wxNewId();
const wxWindowID ViewSettingsPanel::ID_CHECKBOX2 = wxNewId();
const wxWindowID ViewSettingsPanel::ID_CHECKBOX5 = wxNewId();
const wxWindowID ViewSettingsPanel::ID_CHECKBOX3 = wxNewId();
const wxWindowID ViewSettingsPanel::ID_CHOICE_TIMELINEZOOMING = wxNewId();
const wxWindowID ViewSettingsPanel::ID_CHECKBOX4 = wxNewId();
const wxWindowID ViewSettingsPanel::ID_CHECKBOX_ZoomMethod = wxNewId();
const wxWindowID ViewSettingsPanel::ID_CHOICE_CROSSHAIRSIZE = wxNewId();
const wxWindowID ViewSettingsPanel::ID_CHOICE_PALETTE_SIZE = wxNewId();
const wxWindowID ViewSettingsPanel::ID_CHOICE_NAVIGATION3D = wxNewId();

BEGIN_EVENT_TABLE(ViewSettingsPanel, wxPanel)
END_EVENT_TABLE()

ViewSettingsPanel::ViewSettingsPanel(wxWindow* parent, xLightsFrame* f, wxWindowID id, const wxPoint& pos, const wxSize& size) :
    frame(f)
{
    Create(parent, id, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("id"));
    ToolIconSizeChoice = new wxChoice(this, ID_CHOICE3, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE3"));
    ToolIconSizeChoice->Append(_("Small"));
    ToolIconSizeChoice->SetSelection( ToolIconSizeChoice->Append(_("Medium")) );
    ToolIconSizeChoice->Append(_("Large"));
    ToolIconSizeChoice->Append(_("Extra Large"));
    ModelHandleSizeChoice = new wxChoice(this, ID_CHOICE4, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE4"));
    ModelHandleSizeChoice->SetSelection( ModelHandleSizeChoice->Append(_("Normal")) );
    ModelHandleSizeChoice->Append(_("Large"));
    ModelHandleSizeChoice->Append(_("Extra Large"));
    ModelHandleSizeChoice->Append(_("Small"));
    EffectAssistChoice = new wxChoice(this, ID_CHOICE5, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE5"));
    EffectAssistChoice->Append(_("Always On"));
    EffectAssistChoice->Append(_("Always Off"));
    EffectAssistChoice->SetSelection( EffectAssistChoice->Append(_("Auto Toggle")) );
    PlayControlsCheckBox = new wxCheckBox(this, ID_CHECKBOX1, _("Show Play Controls on Preview"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX1"));
    PlayControlsCheckBox->SetValue(true);
    HousePreviewCheckBox = new wxCheckBox(this, ID_CHECKBOX2, _("Auto Show House Preview"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX2"));
    HousePreviewCheckBox->SetValue(true);
    CheckBox_DisableKeyAcceleration = new wxCheckBox(this, ID_CHECKBOX5, _("Disable key acceleration when held down"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX5"));
    CheckBox_DisableKeyAcceleration->SetValue(false);
    CheckBox_BaseShowFolder = new wxCheckBox(this, ID_CHECKBOX3, _("Enable Base Show Folder Settings"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX3"));
    CheckBox_BaseShowFolder->SetValue(false);
    Choice_TimelineZooming = new wxChoice(this, ID_CHOICE_TIMELINEZOOMING, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE_TIMELINEZOOMING"));
    Choice_TimelineZooming->SetSelection( Choice_TimelineZooming->Append(_("Play Marker Position")) );
    Choice_TimelineZooming->Append(_("Mouse Marker Position"));
    CheckBox_PresetPreview = new wxCheckBox(this, ID_CHECKBOX4, _("Hide Preset Previews"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX4"));
    CheckBox_PresetPreview->SetValue(false);
    CheckBox_ZoomMethod = new wxCheckBox(this, ID_CHECKBOX_ZoomMethod, _("Zoom To Cursor"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX_ZoomMethod"));
    CheckBox_ZoomMethod->SetValue(true);
    CrosshairSizeChoice = new wxChoice(this, ID_CHOICE_CROSSHAIRSIZE, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE_CROSSHAIRSIZE"));
    CrosshairSizeChoice->Append(_("Large"));
    CrosshairSizeChoice->SetSelection( CrosshairSizeChoice->Append(_("Normal")) );
    CrosshairSizeChoice->Append(_("Small"));
    CrosshairSizeChoice->Append(_("Tiny"));
    CrosshairSizeChoice->Append(_("None"));
    CrosshairSizeChoice->SetToolTip(_("Control the size of the crosshair for group centering"));
    Choice_PaletteSize = new wxChoice(this, ID_CHOICE_PALETTE_SIZE, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE_PALETTE_SIZE"));
    Choice_PaletteSize->SetSelection( Choice_PaletteSize->Append(_("Normal")) );
    Choice_PaletteSize->Append(_("Large"));
    Choice_Navigation3D = new wxChoice(this, ID_CHOICE_NAVIGATION3D, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE_NAVIGATION3D"));
    Choice_Navigation3D->SetSelection( Choice_Navigation3D->Append(_("xLights")) );
    Choice_Navigation3D->Append(_("CAD (FreeCAD style)"));
    Choice_Navigation3D->Append(_("Blender"));
    Choice_Navigation3D->Append(_("SketchUp"));
    Choice_Navigation3D->Append(_("Fusion 360"));
    Choice_Navigation3D->SetToolTip(_("Mouse buttons used to orbit, pan and zoom the 3D layout and 3D previews. The wheel zooms in every style.\nxLights: left drag orbits, middle drag pans.\nCAD: middle drag pans; middle+left or Shift+right drag orbits; Ctrl+right drag pans; Ctrl+Shift+right drag zooms.\nBlender: middle drag orbits; Shift+middle pans; Ctrl+middle zooms.\nSketchUp: middle drag orbits; Shift+middle pans.\nFusion 360: middle drag pans; Shift+middle orbits; Ctrl+Shift+middle zooms.\nExcept in xLights, a left click only selects."));

    PreferencesLayout layout(this);
    layout.AddHeading(_("Sequencer"));
    layout.AddRow(_("Effect Icon Size"), ToolIconSizeChoice);
    layout.AddRow(_("Color Palette Size"), Choice_PaletteSize);
    layout.AddRow(_("Effect Assist Window"), EffectAssistChoice);
    layout.AddRow(_("Timeline Zooming"), Choice_TimelineZooming);
    layout.AddCheckBox(CheckBox_PresetPreview);
    layout.AddCheckBox(CheckBox_DisableKeyAcceleration);
    layout.AddHeading(_("House Preview"));
    layout.AddCheckBox(HousePreviewCheckBox);
    layout.AddCheckBox(PlayControlsCheckBox);
    layout.AddHeading(_("Layout"));
    layout.AddRow(_("Model Handle Size"), ModelHandleSizeChoice);
    layout.AddRow(_("Group Center Crosshair Size"), CrosshairSizeChoice);
    layout.AddRow(_("3D Navigation Style"), Choice_Navigation3D);
    layout.AddCheckBox(CheckBox_ZoomMethod);
    layout.AddCheckBox(CheckBox_BaseShowFolder);
    layout.Finish();

    Connect(ID_CHOICE3, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&ViewSettingsPanel::OnToolIconSizeChoiceSelect);
    Connect(ID_CHOICE4, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&ViewSettingsPanel::OnModelHandleSizeChoiceSelect);
    Connect(ID_CHOICE5, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&ViewSettingsPanel::OnEffectAssistChoiceSelect);
    Connect(ID_CHECKBOX1, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&ViewSettingsPanel::OnPlayControlsCheckBoxClick);
    Connect(ID_CHECKBOX2, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&ViewSettingsPanel::OnHousePreviewCheckBoxClick);
    Connect(ID_CHECKBOX3, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&ViewSettingsPanel::OnCheckBox_BaseShowFolderClick);
    Connect(ID_CHOICE_TIMELINEZOOMING, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&ViewSettingsPanel::OnChoice_TimelineZoomingSelect);
    Connect(ID_CHECKBOX4, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&ViewSettingsPanel::OnPresetPreviewCheckBoxClick);
    Connect(ID_CHECKBOX_ZoomMethod, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&ViewSettingsPanel::OnCheckBox_ZoomMethodClick);
    Connect(ID_CHOICE_CROSSHAIRSIZE, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&ViewSettingsPanel::OnCrosshairSizeChoiceSelect);
    Connect(ID_CHOICE_PALETTE_SIZE, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&ViewSettingsPanel::OnChoice_PaletteSizeSelect);
    Connect(ID_CHOICE_NAVIGATION3D, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&ViewSettingsPanel::OnChoice_Navigation3DSelect);
#ifdef _MSC_VER
    MSWDisableComposited();
#endif
}

ViewSettingsPanel::~ViewSettingsPanel()
{
}

bool ViewSettingsPanel::TransferDataToWindow()
{
    HousePreviewCheckBox->SetValue(frame->AutoShowHousePreview());
    PlayControlsCheckBox->SetValue(frame->PlayControlsOnPreview());
    CheckBox_ZoomMethod->SetValue(frame->ZoomMethodToCursor());
    CheckBox_BaseShowFolder->SetValue(frame->IsShowBaseShowFolder());
    int i = frame->EffectAssistMode();
    if (i >= 3) {
        i = 0;
    }
    EffectAssistChoice->SetSelection(i);
    ModelHandleSizeChoice->SetSelection(frame->GetModelHandleSize());
    CrosshairSizeChoice->SetSelection(frame->GetCrosshairSize());
    Choice_Navigation3D->SetSelection(frame->Get3DNavigationStyle());
    int ts = frame->ToolIconSize();
    switch (ts) {
    case 48:
        ToolIconSizeChoice->SetSelection(3);
        break;
    case 32:
        ToolIconSizeChoice->SetSelection(2);
        break;
    case 24:
        ToolIconSizeChoice->SetSelection(1);
        break;
    case 16:
    default:
        ToolIconSizeChoice->SetSelection(0);
        break;
    }

    Choice_TimelineZooming->SetSelection(frame->GetTimelineZooming() & 1);
    CheckBox_PresetPreview->SetValue(frame->HidePresetPreview());
    CheckBox_DisableKeyAcceleration->SetValue(frame->IsDisableKeyAcceleration());
    Choice_PaletteSize->SetStringSelection(frame->GetPaletteSizeString());

    return true;
}
bool ViewSettingsPanel::TransferDataFromWindow()
{
    frame->SetModelHandleSize(ModelHandleSizeChoice->GetSelection());
    frame->SetCrosshairSize(CrosshairSizeChoice->GetSelection());
    frame->Set3DNavigationStyle(Choice_Navigation3D->GetSelection());
    frame->SetEffectAssistMode(EffectAssistChoice->GetSelection());
    frame->SetPlayControlsOnPreview(PlayControlsCheckBox->IsChecked());
    frame->SetAutoShowHousePreview(HousePreviewCheckBox->IsChecked());
    frame->SetZoomMethodToCursor(CheckBox_ZoomMethod->IsChecked());
    frame->SetShowBaseShowFolder(CheckBox_BaseShowFolder->IsChecked());
    frame->SetDisableKeyAcceleration(CheckBox_DisableKeyAcceleration->IsChecked());
    switch (ToolIconSizeChoice->GetSelection()) {
    case 3:
        frame->SetToolIconSize(48);
        break;
    case 2:
        frame->SetToolIconSize(32);
        break;
    case 1:
        frame->SetToolIconSize(24);
        break;
    case 0:
    default:
        frame->SetToolIconSize(16);
        break;
    }

    frame->ViewSizePreferencesChanged();
    frame->SetTimelineZooming(Choice_TimelineZooming->GetSelection());
    frame->SetHidePresetPreview(CheckBox_PresetPreview->IsChecked());
    frame->SetPaletteSizeString(Choice_PaletteSize->GetStringSelection());
    return true;
}

void ViewSettingsPanel::OnToolIconSizeChoiceSelect(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void ViewSettingsPanel::OnHousePreviewCheckBoxClick(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void ViewSettingsPanel::OnPlayControlsCheckBoxClick(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void ViewSettingsPanel::OnPresetPreviewCheckBoxClick(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void ViewSettingsPanel::OnEffectAssistChoiceSelect(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void ViewSettingsPanel::OnModelHandleSizeChoiceSelect(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void ViewSettingsPanel::OnOpenGLRenderOrderChoiceSelect(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void ViewSettingsPanel::OnOpenGLVersionChoiceSelect(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void ViewSettingsPanel::OnCheckBox_BaseShowFolderClick(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void ViewSettingsPanel::OnChoice_TimelineZoomingSelect(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void ViewSettingsPanel::OnCheckBox_ZoomMethodClick(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void ViewSettingsPanel::OnCheckBox_DisableKeyAccelerationClick(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void ViewSettingsPanel::OnCrosshairSizeChoiceSelect(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void ViewSettingsPanel::OnChoice_PaletteSizeSelect(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void ViewSettingsPanel::OnChoice_Navigation3DSelect(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}
