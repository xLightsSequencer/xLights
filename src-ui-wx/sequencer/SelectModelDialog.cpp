/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "SelectModelDialog.h"

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/display.h>
#include <wx/listbox.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

// Custom dialog replacing the inline wxSingleChoiceDialog in HandleChoices() so that
// an "also add alias" checkbox can be offered — wxSingleChoiceDialog has no extension point for that.
SelectModelDialog::SelectModelDialog(wxWindow* parent, const std::vector<std::string>& modelNames, const std::string& missingName)
    : wxDialog(parent, wxID_ANY, "Choose Replacement Model", wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER)
{
    for (const auto& name : modelNames)
        _modelNames.Add(wxString(name));

    const int gap = FromDIP(8);
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    auto* text = new wxStaticText(this, wxID_ANY, wxString::Format("Choose the model that takes over the effects of \"%s\".", missingName));
    text->Wrap(FromDIP(380));
    sizer->Add(text, 0, wxALL, gap);

    TextCtrlSearch = new wxTextCtrl(this, wxID_ANY);
    TextCtrlSearch->SetHint("Search");
    sizer->Add(TextCtrlSearch, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);

    ListBoxModels = new wxListBox(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, _modelNames, wxLB_SINGLE | wxLB_SORT);
    ListBoxModels->SetMinSize(FromDIP(wxSize(380, 160)));
    sizer->Add(ListBoxModels, 1, wxEXPAND | wxLEFT | wxRIGHT, gap);

    CheckBoxAddAlias = new wxCheckBox(this, wxID_ANY, "Do the same in other sequences");
    CheckBoxAddAlias->SetToolTip("Adds the missing name to the chosen model as an alias, so other sequences find the model without asking.");
    CheckBoxAddAlias->SetValue(true);
    sizer->Add(CheckBoxAddAlias, 0, wxLEFT | wxRIGHT | wxTOP, gap);

    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, gap);
    FindWindow(wxID_OK)->Enable(false);

    SetSizerAndFit(sizer);
    wxSize size(-1, FromDIP(440));
    size.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(size);
    Centre();
    TextCtrlSearch->SetFocus();

    TextCtrlSearch->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { ShowModels(); });
    ListBoxModels->Bind(wxEVT_LISTBOX, [this](wxCommandEvent&) {
        FindWindow(wxID_OK)->Enable(ListBoxModels->GetSelection() != wxNOT_FOUND);
    });
    ListBoxModels->Bind(wxEVT_LISTBOX_DCLICK, [this](wxCommandEvent&) {
        if (ListBoxModels->GetSelection() != wxNOT_FOUND)
            EndModal(wxID_OK);
    });
}

void SelectModelDialog::ShowModels()
{
    const wxString search = TextCtrlSearch->GetValue().Lower();
    const wxString selected = ListBoxModels->GetStringSelection();
    wxArrayString shown;
    for (const auto& name : _modelNames) {
        if (name.Lower().Contains(search))
            shown.Add(name);
    }
    ListBoxModels->Set(shown);
    const bool found = !selected.empty() && ListBoxModels->SetStringSelection(selected);
    FindWindow(wxID_OK)->Enable(found);
}

std::string SelectModelDialog::GetSelectedModel() const
{
    int sel = ListBoxModels->GetSelection();
    if (sel == wxNOT_FOUND)
        return "";
    return ListBoxModels->GetString(sel).ToStdString();
}

bool SelectModelDialog::ShouldAddAlias() const
{
    return CheckBoxAddAlias->IsChecked();
}
