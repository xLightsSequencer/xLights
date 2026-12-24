/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "BulkEditComboDialog.h"

#include <wx/button.h>
#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/sizer.h>

#include "UtilFunctions.h"
#include "preferences/PreferencesLayout.h"

BulkEditComboDialog::BulkEditComboDialog(wxWindow* parent, const std::string& value, const std::string& label, const wxArrayString& choices) :
    wxDialog(parent, wxID_ANY, _("Bulk Edit"))
{
    auto* page = new wxPanel(this);
    ComboBox_Combo = new wxComboBox(page, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, choices);
    ComboBox_Combo->SetValue(value);
    StaticText_Hint = new wxStaticText(page, wxID_ANY, _("Enter a number."));
    StaticText_Hint->Hide();

    // AddRow adds the colon itself where the platform uses one.
    wxString name(label);
    if (name.EndsWith(":")) {
        name.RemoveLast();
    }

    PreferencesLayout layout(page);
    layout.AddText(_("Changes this setting in all selected effects."));
    layout.AddRow(name, ComboBox_Combo);
    layout.AddWide(StaticText_Hint);
    layout.Finish();

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(page, 1, wxEXPAND);
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
    SetSizerAndFit(sizer);

    ComboBox_Combo->Bind(wxEVT_COMBOBOX, [this](wxCommandEvent&) { ValidateWindow(); });
    ComboBox_Combo->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { ValidateWindow(); });
    ComboBox_Combo->SetFocus();
}

void BulkEditComboDialog::ValidateWindow()
{
    const bool valid = IsFloat(ComboBox_Combo->GetValue());
    FindWindow(wxID_OK)->Enable(valid);
    if (StaticText_Hint->IsShown() == valid) {
        StaticText_Hint->Show(!valid);
        GetSizer()->SetSizeHints(this);
    }
}
