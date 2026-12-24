/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "EmailDialog.h"

#include <wx/button.h>
#include <wx/intl.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/string.h>
#include <wx/textctrl.h>

#include "UtilFunctions.h"

EmailDialog::EmailDialog(wxWindow* parent, const std::string& email)
: wxDialog(parent, wxID_ANY, _("Crash Report Email"))
{
    const int margin = FromDIP(16);
    const int textWidth = FromDIP(440);
    auto* top = new wxBoxSizer(wxVERTICAL);

    auto* why = new wxStaticText(this, wxID_ANY, _("If xLights crashes, the developers sometimes need to ask what happened. Where can they reach you? This is optional."));
    why->Wrap(textWidth);
    top->Add(why, 0, wxLEFT | wxRIGHT | wxTOP, margin);

    auto* row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(new wxStaticText(this, wxID_ANY, _("Email address:")), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(8));
    TextCtrl_Email = new wxTextCtrl(this, wxID_ANY);
    TextCtrl_Email->SetHint("name@example.com");
    row->Add(TextCtrl_Email, 1, wxALIGN_CENTER_VERTICAL);
    top->Add(row, 0, wxLEFT | wxRIGHT | wxTOP | wxEXPAND, margin);

    auto* policy = new wxStaticText(this, wxID_ANY, _("The address is kept on this computer, in the settings and in the log file. The log goes with every crash report you send, and the xLights developers use the address only to contact you about crashes. You can change it at any time in Preferences."));
    policy->SetWindowVariant(wxWINDOW_VARIANT_SMALL);
    policy->Wrap(textWidth);
    top->Add(policy, 0, wxLEFT | wxRIGHT | wxTOP, margin);

    auto* bottom = new wxBoxSizer(wxHORIZONTAL);
    StaticText_Problem = new wxStaticText(this, wxID_ANY, _("Enter a full email address."));
    bottom->Add(StaticText_Problem, 1, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRESERVE_SPACE_EVEN_IF_HIDDEN, FromDIP(4));
    Button_Ok = new wxButton(this, wxID_OK, _("Save"));
    auto* buttons = new wxStdDialogButtonSizer();
    buttons->AddButton(Button_Ok);
    buttons->AddButton(new wxButton(this, wxID_CANCEL, _("No Thanks")));
    buttons->Realize();
    bottom->Add(buttons, 0, wxALIGN_CENTER_VERTICAL);
    top->Add(bottom, 0, wxALL | wxEXPAND, FromDIP(12));
    Button_Ok->SetDefault();

    SetSizerAndFit(top);
    CentreOnParent();

    // What is stored when somebody did not want to give an address.
    if (email != "noone@nowhere.xlights.org") {
        TextCtrl_Email->ChangeValue(email);
    }
    TextCtrl_Email->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { ValidateWindow(); });
    TextCtrl_Email->SetFocus();

    ValidateWindow();
}

EmailDialog::~EmailDialog()
{
}

void EmailDialog::ValidateWindow()
{
    const bool valid = IsEmailValid(GetEmail());
    Button_Ok->Enable(valid);
    StaticText_Problem->Show(!valid && !TextCtrl_Email->IsEmpty());
}

std::string EmailDialog::GetEmail() const
{
    return TextCtrl_Email->GetValue().ToStdString();
}
