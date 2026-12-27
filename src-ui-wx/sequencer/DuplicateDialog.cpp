/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "DuplicateDialog.h"

#include <algorithm>

#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/sizer.h>

#include "preferences/PreferencesLayout.h"
#include "settings/XLightsConfigAdapter.h"

DuplicateDialog::DuplicateDialog(wxWindow* parent, bool pasteByCell) :
    wxDialog(parent, wxID_ANY, _("Duplicate Effect"))
{
    auto* page = new wxPanel(this);
    SpinCtrl_Count = new wxSpinCtrl(page, wxID_ANY, "1", wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 1, 100, 1);
    SpinCtrl_Gap = new wxSpinCtrl(page, wxID_ANY, "0", wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 0, 100, 0);
    Checkbox_Retain_Duration = new wxCheckBox(page, wxID_ANY, _("Keep the length of the effect"));

    PreferencesLayout layout(page);
    layout.AddRow(_("Copies"), SpinCtrl_Count);
    layout.AddRow(pasteByCell ? _("Gap before each copy (timing cells)") : _("Gap before each copy (effect lengths)"), SpinCtrl_Gap);
    if (pasteByCell) {
        layout.AddCheckBox(Checkbox_Retain_Duration, _("Otherwise each copy fills its timing cell."));
    } else {
        Checkbox_Retain_Duration->Hide();
    }
    layout.Finish();

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(page, 1, wxEXPAND);
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
    SetSizerAndFit(sizer);

    auto* config = GetXLightsConfig();
    if (config != nullptr) {
        int count { 1 };
        int gap { 0 };
        config->Read("DuplicateDialogCount", &count);
        config->Read("DuplicateDialogGap", &gap);
        SpinCtrl_Count->SetValue(count);
        SpinCtrl_Gap->SetValue(gap);
    }

    Bind(wxEVT_BUTTON, &DuplicateDialog::OnOk, this, wxID_OK);
    SpinCtrl_Count->SetFocus();
}

void DuplicateDialog::OnOk(wxCommandEvent& event)
{
    // On macOS GetValue only sees typed text once the box loses focus, which can be after this.
    for (auto* spin : { SpinCtrl_Count, SpinCtrl_Gap }) {
        long value = 0;
        if (spin->GetTextValue().ToLong(&value)) {
            spin->SetValue((int)std::clamp<long>(value, spin->GetMin(), spin->GetMax()));
        }
    }
    auto* config = GetXLightsConfig();
    if (config != nullptr) {
        config->Write("DuplicateDialogCount", SpinCtrl_Count->GetValue());
        config->Write("DuplicateDialogGap", SpinCtrl_Gap->GetValue());
        config->Flush();
    }
    event.Skip();
}
