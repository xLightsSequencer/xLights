/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "AutoLabelDialog.h"

#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/sizer.h>

#include "preferences/PreferencesLayout.h"

AutoLabelDialog::AutoLabelDialog(wxWindow* parent) :
    wxDialog(parent, wxID_ANY, _("Label Timing Marks"))
{
    auto* page = new wxPanel(this);
    SpinCtrl_Start = new wxSpinCtrl(page, wxID_ANY, "1", wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 0, 1000, 1);
    SpinCtrl_end = new wxSpinCtrl(page, wxID_ANY, "4", wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 0, 1000, 4);
    CheckBox_Overwrite = new wxCheckBox(page, wxID_ANY, _("Overwrite existing labels"));
    CheckBox_Overwrite->SetValue(true);

    PreferencesLayout layout(page);
    layout.AddText(_("Numbers the selected timing marks in order.\nAfter the last number the count starts again."));
    layout.AddRow(_("First number"), SpinCtrl_Start);
    layout.AddRow(_("Last number"), SpinCtrl_end);
    layout.AddCheckBox(CheckBox_Overwrite);
    layout.Finish();

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(page, 1, wxEXPAND);
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
    SetSizerAndFit(sizer);

    SpinCtrl_Start->SetFocus();
}
