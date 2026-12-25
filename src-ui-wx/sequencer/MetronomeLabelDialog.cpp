/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "MetronomeLabelDialog.h"
#include "TimingDialogLayout.h"

#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/string.h>

MetronomeLabelDialog::MetronomeLabelDialog(int base_timing, wxWindow* parent,wxWindowID id,const wxPoint& pos,const wxSize& size) :
    wxDialog(parent, id, _("Metronome Timing Track"), pos, size)
{
    auto* page = new wxPanel(this);
    SpinCtrlTiming = new wxSpinCtrl(page, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, base_timing, 60000, 10 * base_timing);
    // marks only fall on frames, so the arrows step from frame to frame
    SpinCtrlTiming->SetIncrement(base_timing);
    CheckBox_RandomTiming = new wxCheckBox(page, wxID_ANY, _("Vary the interval at random"));
    SpinCtrl_MinTiming = new wxSpinCtrl(page, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 50, 60000, 50);
    SpinCtrl_MinTiming->SetMinSize(SpinCtrl_MinTiming->GetBestSize()); // which changes with its range
    SpinCtrl_MinTiming->Disable();
    SpinCtrlRepeating = new wxSpinCtrl(page, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 0, 10000, 4);
    TextCtrl_TextLabels = new wxTextCtrl(page, wxID_ANY, wxEmptyString, wxDefaultPosition, FromDIP(wxSize(220, -1)));
    TextCtrl_TextLabels->SetHint(_("up, down, left"));
    CheckBox_RandomTagsEnabled = new wxCheckBox(page, wxID_ANY, _("Use the labels in random order"));

    PreferencesLayout layout(page);
    layout.AddHeading(_("Marks"));
    layout.AddRow(_("Interval (ms)"), SpinCtrlTiming);
    layout.AddCheckBox(CheckBox_RandomTiming);
    layout.AddRow(_("Shortest interval (ms)"), SpinCtrl_MinTiming);
    layout.AddHeading(_("Labels"));
    layout.AddRow(_("Number the marks from 1 to"), SpinCtrlRepeating);
    layout.AddRow(_("Or use these words"), TextCtrl_TextLabels);
    layout.AddWide(TimingDialogLayout::NewHelpText(page, _("Put a comma between words. The labels repeat until the end of the sequence.")));
    layout.AddCheckBox(CheckBox_RandomTagsEnabled);
    layout.Finish();
    TimingDialogLayout::AddButtons(this, page);

    CheckBox_RandomTiming->Bind(wxEVT_CHECKBOX, &MetronomeLabelDialog::OnCheckBox_RandomTimingClick, this);
    SpinCtrlTiming->Bind(wxEVT_SPINCTRL, &MetronomeLabelDialog::OnSpinCtrlTimingChange, this);
    TextCtrl_TextLabels->Bind(wxEVT_TEXT, &MetronomeLabelDialog::OnTextLabelsChange, this);
    SpinCtrlTiming->SetFocus();
}

MetronomeLabelDialog::~MetronomeLabelDialog()
{
}

void MetronomeLabelDialog::OnCheckBox_RandomTimingClick(wxCommandEvent& event)
{
    if( CheckBox_RandomTiming->IsChecked() ) {
        SpinCtrl_MinTiming->Enable();
        SpinCtrl_MinTiming->SetRange(1, SpinCtrlTiming->GetValue());
    }
    else
        SpinCtrl_MinTiming->Disable();
}

void MetronomeLabelDialog::OnSpinCtrlTimingChange(wxSpinEvent& event)
{
    if( CheckBox_RandomTiming->IsChecked() ) {
        SpinCtrl_MinTiming->SetRange(1, SpinCtrlTiming->GetValue());
        if( SpinCtrl_MinTiming->GetValue() > SpinCtrlTiming->GetValue() )
            SpinCtrl_MinTiming->SetValue(SpinCtrlTiming->GetValue());

    }
}

void MetronomeLabelDialog::OnTextLabelsChange(wxCommandEvent& event)
{
    // Commas and spaces alone make no labels, so the numbers still count.
    SpinCtrlRepeating->Enable(TextCtrl_TextLabels->GetValue().find_first_not_of(", ") == wxString::npos);
}
