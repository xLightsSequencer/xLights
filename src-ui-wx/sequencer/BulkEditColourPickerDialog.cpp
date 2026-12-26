/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "BulkEditColourPickerDialog.h"

#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/sizer.h>

#include "preferences/PreferencesLayout.h"

BulkEditColourPickerDialog::BulkEditColourPickerDialog(wxWindow* parent, const std::string& label, wxColour value) :
    wxDialog(parent, wxID_ANY, _("Bulk Edit"))
{
    auto* page = new wxPanel(this);
    ColourPickerCtrl1 = new xlColourPickerButton(page, wxID_ANY, value, wxDefaultPosition, FromDIP(wxSize(64, 28)));

    // AddRow adds the colon itself where the platform uses one.
    wxString name(label);
    if (name.EndsWith(":")) {
        name.RemoveLast();
    }

    PreferencesLayout layout(page);
    layout.AddText(_("Changes this setting in all selected effects."));
    layout.AddRow(name, ColourPickerCtrl1);
    layout.Finish();

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(page, 1, wxEXPAND);
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
    SetSizerAndFit(sizer);

    ColourPickerCtrl1->SetFocus();
}
