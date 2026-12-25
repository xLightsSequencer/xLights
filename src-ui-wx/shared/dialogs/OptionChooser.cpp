/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "shared/dialogs/OptionChooser.h"

#include <wx/button.h>
#include <wx/intl.h>
#include <wx/listbox.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/string.h>

OptionChooser::OptionChooser(wxWindow* parent)
: wxDialog(parent, wxID_ANY, _("Select Options"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER)
{
    const int margin = FromDIP(12);
    auto* top = new wxBoxSizer(wxVERTICAL);
    StaticText_Option_Select = new wxStaticText(this, wxID_ANY, wxEmptyString);
    top->Add(StaticText_Option_Select, 0, wxLEFT | wxRIGHT | wxTOP, margin);
    ListBox_Options = new wxListBox(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0, nullptr, wxLB_MULTIPLE);
    ListBox_Options->SetMinSize(FromDIP(wxSize(300, 160)));
    top->Add(ListBox_Options, 1, wxLEFT | wxRIGHT | wxTOP | wxEXPAND, margin);
    top->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxALL | wxEXPAND, margin);

    // The callers take an empty choice for Cancel.
    wxWindow* ok = FindWindow(wxID_OK);
    ok->Disable();
    ListBox_Options->Bind(wxEVT_LISTBOX, [this, ok](wxCommandEvent&) {
        wxArrayInt selections;
        ok->Enable(ListBox_Options->GetSelections(selections) > 0);
    });

    SetSizerAndFit(top);
    ListBox_Options->SetFocus();
}

OptionChooser::~OptionChooser()
{
}

void OptionChooser::SetInstructionText(const wxString& text)
{
    StaticText_Option_Select->SetLabelText(text);
    StaticText_Option_Select->Wrap(FromDIP(300));
    GetSizer()->SetSizeHints(this);
    SetSize(FromDIP(wxSize(360, 340)));
    CentreOnParent();
}

void OptionChooser::SetOptions(const wxArrayString& options)
{
    ListBox_Options->Append(options);
}

void OptionChooser::GetSelectedOptions(wxArrayString& options)
{
    wxArrayInt selections;
    ListBox_Options->GetSelections(selections);
    for( int i = 0; i < (int)selections.GetCount(); i++ )
    {
        options.push_back(ListBox_Options->GetString(selections[i]));
    }
}
