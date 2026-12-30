/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "OutputSettingsPanel.h"
#include "PreferencesLayout.h"

#include <algorithm>

#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/intl.h>
#include <wx/string.h>

#include <wx/preferences.h>
#include "xLightsMain.h"
#include "utils/ip_utils.h"

const long OutputSettingsPanel::ID_CHECKBOX1 = wxNewId();
const long OutputSettingsPanel::ID_CHOICE1 = wxNewId();
const long OutputSettingsPanel::ID_CHOICE2 = wxNewId();
const long OutputSettingsPanel::ID_CHOICE3 = wxNewId();
const long OutputSettingsPanel::ID_CHOICE4 = wxNewId();
const long OutputSettingsPanel::ID_CHOICE5 = wxNewId();

BEGIN_EVENT_TABLE(OutputSettingsPanel,wxPanel)
END_EVENT_TABLE()

OutputSettingsPanel::OutputSettingsPanel(wxWindow* parent,xLightsFrame *f,wxWindowID id,const wxPoint& pos,const wxSize& size) : frame(f)
{
	Create(parent, id, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("id"));
	FrameSyncCheckBox = new wxCheckBox(this, ID_CHECKBOX1, _("Use Frame Sync"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX1"));
	FrameSyncCheckBox->SetValue(false);
	ForceLocalIPChoice = new wxChoice(this, ID_CHOICE1, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE1"));
	ForceLocalIPChoice->SetSelection( ForceLocalIPChoice->Append(wxEmptyString) );
	DuplicateSuppressChoice = new wxChoice(this, ID_CHOICE2, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE2"));
	DuplicateSuppressChoice->SetSelection( DuplicateSuppressChoice->Append(_("None")) );
	DuplicateSuppressChoice->Append(_("10"));
	DuplicateSuppressChoice->Append(_("20"));
	DuplicateSuppressChoice->Append(_("40"));
	xFadexScheduleChoice = new wxChoice(this, ID_CHOICE3, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE3"));
	xFadexScheduleChoice->SetSelection( xFadexScheduleChoice->Append(_("Disabled")) );
	xFadexScheduleChoice->Append(_("Port A (49913)"));
	xFadexScheduleChoice->Append(_("Port B (49914)"));
	ApprovalChoice = new wxChoice(this, ID_CHOICE4, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE4"));
	ApprovalChoice->SetSelection( ApprovalChoice->Append(_("Auto (web pages and other computers)")) );
	ApprovalChoice->Append(_("Always"));
	ApprovalChoice->Append(_("Never"));
	ApprovalChoice->SetToolTip(_("Whether changes made through the automation API need your approval. Auto asks for web pages and other computers, and for programs on this computer that edit the open sequence or layout live (an edit session); the older commands from programs on this computer, such as addEffect or runScript, do not ask. Always asks for every program outside xLights. Never turns the prompts off and trusts every caller, including any web page open in your browser and, with API Access From set to \"Other computers too\", other computers: they can run the older commands (runScript, uploads) and read the replies. Auto is recommended. Scripts run inside xLights never ask."));
	NetworkAccessChoice = new wxChoice(this, ID_CHOICE5, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE5"));
	NetworkAccessChoice->SetSelection( NetworkAccessChoice->Append(_("This computer only")) );
	NetworkAccessChoice->Append(_("Other computers too"));
	NetworkAccessChoice->SetToolTip(_("Whether other computers on the network can reach the automation API. With \"This computer only\" it listens on 127.0.0.1."));

	Connect(ID_CHECKBOX1,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&OutputSettingsPanel::OnFrameSyncCheckBoxClick);
	Connect(ID_CHOICE1,wxEVT_COMMAND_CHOICE_SELECTED,(wxObjectEventFunction)&OutputSettingsPanel::OnForceLocalIPChoiceSelect);
	Connect(ID_CHOICE2,wxEVT_COMMAND_CHOICE_SELECTED,(wxObjectEventFunction)&OutputSettingsPanel::OnDuplicateSuppressChoiceSelect);
	Connect(ID_CHOICE3,wxEVT_COMMAND_CHOICE_SELECTED,(wxObjectEventFunction)&OutputSettingsPanel::OnxFadexScheduleChoiceSelect);
	Connect(ID_CHOICE4,wxEVT_COMMAND_CHOICE_SELECTED,(wxObjectEventFunction)&OutputSettingsPanel::OnApprovalChoiceSelect);
	Connect(ID_CHOICE5,wxEVT_COMMAND_CHOICE_SELECTED,(wxObjectEventFunction)&OutputSettingsPanel::OnNetworkAccessChoiceSelect);
    
    LoadForceLocalIPs();
    LabelAPIPorts();

    EnableSFXOutputCheckBox = new wxCheckBox(this, wxID_ANY, _("Enable SFX Output (flame, spark, CO2)"));
    EnableSFXOutputCheckBox->SetToolTip(_("Off: xLights sends 0 to every flame, cold spark and CO2 model while outputting to lights, "
                                          "so a sequence can be tested with the machines connected. This only covers what xLights sends; "
                                          "a sequence played by FPP is not affected."));
    EnableSFXOutputCheckBox->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) {
        if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
            TransferDataFromWindow();
        }
    });

    PreferencesLayout layout(this);
    layout.AddHeading(_("Lights"));
    layout.AddRow(_("Force Local IP"), ForceLocalIPChoice);
    layout.AddRow(_("Duplicate Frames to Suppress"), DuplicateSuppressChoice);
    layout.AddCheckBox(FrameSyncCheckBox);
    layout.AddCheckBox(EnableSFXOutputCheckBox);
    layout.AddHeading(_("Automation API"));
    layout.AddRow(_("API Port"), xFadexScheduleChoice);
    layout.AddRow(_("API Access From"), NetworkAccessChoice);
    layout.AddRow(_("API Edit Approval"), ApprovalChoice);
    layout.Finish();
}

OutputSettingsPanel::~OutputSettingsPanel()
{
}

void OutputSettingsPanel::LoadForceLocalIPs()
{
    const std::string localIP = frame->_outputManager.GetGlobalForceLocalIP();

    _forceLocalIPs = { "" };
    for (const auto& it : ip_utils::GetLocalIPs()) {
        _forceLocalIPs.push_back(it);
    }
    wxArrayString choices;
    for (const auto& it : _forceLocalIPs) {
        choices.push_back(it);
    }

    // The adapter may only be unplugged, so an address this computer doesn't
    // have right now stays in the list; otherwise saving would clear it.
    auto sel = std::find(_forceLocalIPs.begin(), _forceLocalIPs.end(), localIP);
    if (sel == _forceLocalIPs.end()) {
        sel = _forceLocalIPs.insert(sel, localIP);
        choices.push_back(wxString::Format(_("%s (not available)"), wxString(localIP)));
    }
    ForceLocalIPChoice->Set(choices);
    ForceLocalIPChoice->SetSelection(sel - _forceLocalIPs.begin());
}

void OutputSettingsPanel::LabelAPIPorts()
{
    const wxString ports[] = { _("Disabled"), _("Port A (49913)"), _("Port B (49914)") };
    const int chosen = frame->XFadePort();
    const int inUse = frame->XFadePortInUse();

    for (int i = 0; i < 3; ++i) {
        wxString label = ports[i];
        if (i == chosen && inUse != chosen) {
            label = inUse == 0 ? wxString::Format(_("%s, not available"), label) : wxString::Format(_("%s, not available, using Port %s"), label, inUse == 1 ? "A" : "B");
        }
        if (xFadexScheduleChoice->GetString(i) != label) {
            xFadexScheduleChoice->SetString(i, label);
        }
    }
    xFadexScheduleChoice->SetMinSize(wxSize(std::max(xFadexScheduleChoice->GetMinSize().x, xFadexScheduleChoice->GetBestSize().x), -1));
    Layout();
}

bool OutputSettingsPanel::TransferDataFromWindow() {
    frame->SetAutomationAllowNetwork(NetworkAccessChoice->GetSelection() == 1);
    frame->SetXFadePort(xFadexScheduleChoice->GetSelection());
    LabelAPIPorts();
    frame->SetAutomationApprovalMode(ApprovalChoice->GetSelection());
    frame->SetE131Sync(FrameSyncCheckBox->IsChecked());
    frame->SetEnableSFXOutput(EnableSFXOutputCheckBox->IsChecked());
    frame->_outputManager.SetGlobalForceLocalIP(_forceLocalIPs[std::max(0, ForceLocalIPChoice->GetSelection())]);
    switch (DuplicateSuppressChoice->GetSelection()) {
        case 3:
            frame->SetSuppressDuplicateFrames(40);
            break;
        case 2:
            frame->SetSuppressDuplicateFrames(20);
            break;
        case 1:
            frame->SetSuppressDuplicateFrames(10);
            break;
        default:
            frame->SetSuppressDuplicateFrames(0);
            break;
    }
    return true;
}
bool OutputSettingsPanel::TransferDataToWindow() {
    LoadForceLocalIPs();
    LabelAPIPorts();
    xFadexScheduleChoice->SetSelection(frame->XFadePort());
    ApprovalChoice->SetSelection(frame->AutomationApprovalMode());
    NetworkAccessChoice->SetSelection(frame->AutomationAllowNetwork() ? 1 : 0);
    FrameSyncCheckBox->SetValue(frame->E131Sync());
    EnableSFXOutputCheckBox->SetValue(frame->GetEnableSFXOutput());
    switch (frame->SuppressDuplicateFrames()) {
        case 40:
            DuplicateSuppressChoice->SetSelection(3);
            break;
        case 20:
            DuplicateSuppressChoice->SetSelection(2);
            break;
        case 10:
            DuplicateSuppressChoice->SetSelection(1);
            break;
        default:
            DuplicateSuppressChoice->SetSelection(0);
            break;
    }
    return true;
}

void OutputSettingsPanel::OnFrameSyncCheckBoxClick(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void OutputSettingsPanel::OnForceLocalIPChoiceSelect(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void OutputSettingsPanel::OnDuplicateSuppressChoiceSelect(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void OutputSettingsPanel::OnxFadexScheduleChoiceSelect(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void OutputSettingsPanel::OnApprovalChoiceSelect(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void OutputSettingsPanel::OnNetworkAccessChoiceSelect(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}
