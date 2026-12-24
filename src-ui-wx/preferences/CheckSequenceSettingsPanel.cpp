/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "CheckSequenceSettingsPanel.h"
#include "PreferencesLayout.h"

#include <wx/checkbox.h>
#include <wx/intl.h>
#include <wx/string.h>

#include <wx/preferences.h>
#include "xLightsMain.h"
#include "../graphics/xlGraphicsBase.h"

const long CheckSequenceSettingsPanel::ID_CHECKBOX1 = wxNewId();
const long CheckSequenceSettingsPanel::ID_CHECKBOX2 = wxNewId();
const long CheckSequenceSettingsPanel::ID_CHECKBOX3 = wxNewId();
const long CheckSequenceSettingsPanel::ID_CHECKBOX4 = wxNewId();
const long CheckSequenceSettingsPanel::ID_CHECKBOX5 = wxNewId();
const long CheckSequenceSettingsPanel::ID_CHECKBOX6 = wxNewId();
const long CheckSequenceSettingsPanel::ID_CHECKBOX7 = wxNewId();
const long CheckSequenceSettingsPanel::ID_CHECKBOX8 = wxNewId();

BEGIN_EVENT_TABLE(CheckSequenceSettingsPanel,wxPanel)
END_EVENT_TABLE()

CheckSequenceSettingsPanel::CheckSequenceSettingsPanel(wxWindow* parent, xLightsFrame *f, wxWindowID id,const wxPoint& pos,const wxSize& size) : frame(f)
{
	Create(parent, id, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("id"));
	CheckBox_DupUniv = new wxCheckBox(this, ID_CHECKBOX1, _("Disable checks on duplicate use of universe/id across controllers."), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX1"));
	CheckBox_DupUniv->SetValue(false);
	CheckBox_NonContigChOnPort = new wxCheckBox(this, ID_CHECKBOX2, _("Disable checks for non-contiguous channels on controller ports."), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX2"));
	CheckBox_NonContigChOnPort->SetValue(false);
	CheckBox_PreviewGroup = new wxCheckBox(this, ID_CHECKBOX3, _("Disable checks for groups containing models from different previews."), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX3"));
	CheckBox_PreviewGroup->SetValue(false);
	CheckBox_DupNodeMG = new wxCheckBox(this, ID_CHECKBOX4, _("Disable checks for duplicate nodes in model groups."), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX4"));
	CheckBox_DupNodeMG->SetValue(false);
	CheckBox_TransTime = new wxCheckBox(this, ID_CHECKBOX5, _("Disable transition time checking."), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX5"));
	CheckBox_TransTime->SetValue(false);
	CheckBox_CustomSizeCheck = new wxCheckBox(this, ID_CHECKBOX6, _("Disable custom model size checking."), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX6"));
	CheckBox_CustomSizeCheck->SetValue(false);
	CheckBox_DisableSketch = new wxCheckBox(this, ID_CHECKBOX7, _("Disable sketch image file checking."), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX7"));
	CheckBox_DisableSketch->SetValue(false);
	CheckBox_MediaCompat = new wxCheckBox(this, ID_CHECKBOX8, _("Disable media compatibility checking."), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX8"));
	CheckBox_MediaCompat->SetValue(false);

    PreferencesLayout layout(this);
    layout.AddText(_("Disabling check sequence checks can reduce clutter in your check sequence results but can also mask causes of issues such as incorrect pixels lighting up or slow rendering."));
    layout.AddText(_("Please ensure you understand what the check sequence options do before deciding to disable them on someone's advice."));
    layout.AddHeading(_("Controllers"));
    layout.AddCheckBox(CheckBox_DupUniv,
                       _("If you are using unicast and not using #universe:startchannel addressing then this check can be disabled."));
    layout.AddCheckBox(CheckBox_NonContigChOnPort,
                       _("If you only use controllers that support virtual strings then this check can be safely disabled."));
    layout.AddHeading(_("Models and Groups"));
    layout.AddCheckBox(CheckBox_PreviewGroup,
                       _("Adding models to groups from different previews can make them appear in other views with no obvious reason why they do."));
    layout.AddCheckBox(CheckBox_DupNodeMG,
                       _("Duplicate nodes in model groups can lead to pixels lighting during effects at unexpected times."));
    layout.AddCheckBox(CheckBox_CustomSizeCheck,
                       _("Large custom models with largely empty cells generate significant rendering overhead. You may want to consider shrinking the custom model dimensions if this can be done without too significantly adversely affecting appearance."));
    layout.AddHeading(_("Effects and Media"));
    layout.AddCheckBox(CheckBox_TransTime,
                       _("Transition times that overlap or extend beyond the duration of the effect can lead to unexpected amounts of dimming."));
    layout.AddCheckBox(CheckBox_DisableSketch,
                       _("Sketch effect image files are not essential to rendering."));
    layout.AddCheckBox(CheckBox_MediaCompat,
                       _("Checks that video and audio files are in formats that will keep working on upcoming versions of xLights and on iPad."));
    layout.Finish();

	Connect(ID_CHECKBOX1,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&CheckSequenceSettingsPanel::OnCheckBox_DupUnivClick);
	Connect(ID_CHECKBOX2,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&CheckSequenceSettingsPanel::OnCheckBox_NonContigChOnPortClick);
	Connect(ID_CHECKBOX3,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&CheckSequenceSettingsPanel::OnCheckBox_PreviewGroupClick);
	Connect(ID_CHECKBOX4,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&CheckSequenceSettingsPanel::OnCheckBox_DupNodeMGClick);
	Connect(ID_CHECKBOX5,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&CheckSequenceSettingsPanel::OnCheckBox_TransTimeClick);
	Connect(ID_CHECKBOX6,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&CheckSequenceSettingsPanel::OnCheckBox_CustomSizeCheckClick);
	Connect(ID_CHECKBOX7,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&CheckSequenceSettingsPanel::OnCheckBox_DisableSketchClick);
	Connect(ID_CHECKBOX8,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&CheckSequenceSettingsPanel::OnCheckBox_MediaCompatClick);
}

CheckSequenceSettingsPanel::~CheckSequenceSettingsPanel()
{
}

bool CheckSequenceSettingsPanel::TransferDataToWindow() {
    CheckBox_DupUniv->SetValue(xLightsFrame::IsCheckSequenceOptionDisabledS("DupUniv"));
    CheckBox_NonContigChOnPort->SetValue(xLightsFrame::IsCheckSequenceOptionDisabledS("NonContigChOnPort"));
    CheckBox_PreviewGroup->SetValue(xLightsFrame::IsCheckSequenceOptionDisabledS("PreviewGroup"));
    CheckBox_DupNodeMG->SetValue(xLightsFrame::IsCheckSequenceOptionDisabledS("DupNodeMG"));
    CheckBox_TransTime->SetValue(xLightsFrame::IsCheckSequenceOptionDisabledS("TransTime"));
    CheckBox_CustomSizeCheck->SetValue(xLightsFrame::IsCheckSequenceOptionDisabledS("CustomSizeCheck"));
    CheckBox_DisableSketch->SetValue(xLightsFrame::IsCheckSequenceOptionDisabledS("SketchImage"));
    CheckBox_MediaCompat->SetValue(xLightsFrame::IsCheckSequenceOptionDisabledS("MediaCompat"));
    return true;
}
bool CheckSequenceSettingsPanel::TransferDataFromWindow() {
    xLightsFrame::SetCheckSequenceOptionDisable("DupUniv", CheckBox_DupUniv->IsChecked());
    xLightsFrame::SetCheckSequenceOptionDisable("NonContigChOnPort", CheckBox_NonContigChOnPort->IsChecked());
    xLightsFrame::SetCheckSequenceOptionDisable("PreviewGroup", CheckBox_PreviewGroup->IsChecked());
    xLightsFrame::SetCheckSequenceOptionDisable("DupNodeMG", CheckBox_DupNodeMG->IsChecked());
    xLightsFrame::SetCheckSequenceOptionDisable("TransTime", CheckBox_TransTime->IsChecked());
    xLightsFrame::SetCheckSequenceOptionDisable("CustomSizeCheck", CheckBox_CustomSizeCheck->IsChecked());
    xLightsFrame::SetCheckSequenceOptionDisable("SketchImage", CheckBox_DisableSketch->IsChecked());
    xLightsFrame::SetCheckSequenceOptionDisable("MediaCompat", CheckBox_MediaCompat->IsChecked());
    return true;
}

void CheckSequenceSettingsPanel::OnCheckBox_DupUnivClick(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void CheckSequenceSettingsPanel::OnCheckBox_NonContigChOnPortClick(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void CheckSequenceSettingsPanel::OnCheckBox_PreviewGroupClick(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void CheckSequenceSettingsPanel::OnCheckBox_DupNodeMGClick(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void CheckSequenceSettingsPanel::OnCheckBox_TransTimeClick(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void CheckSequenceSettingsPanel::OnCheckBox_CustomSizeCheckClick(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void CheckSequenceSettingsPanel::OnCheckBox_DisableSketchClick(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void CheckSequenceSettingsPanel::OnCheckBox_MediaCompatClick(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}
