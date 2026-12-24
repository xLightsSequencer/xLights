/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "SeqElementMismatchDialog.h"

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/intl.h>
#include <wx/radiobut.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/string.h>

SeqElementMismatchDialog::SeqElementMismatchDialog(wxWindow* parent)
: wxDialog(parent, wxID_ANY, _("Missing Model"))
{
    const int margin = FromDIP(16);
    const int gap = FromDIP(8);
    const int indent = FromDIP(20);
    auto* top = new wxBoxSizer(wxVERTICAL);

    StaticTextMessage = new wxStaticText(this, wxID_ANY, wxEmptyString);
    top->Add(StaticTextMessage, 0, wxLEFT | wxRIGHT | wxTOP, margin);

    RadioButtonRename = new wxRadioButton(this, wxID_ANY, _("Move its effects to this model:"), wxDefaultPosition, wxDefaultSize, wxRB_GROUP);
    RadioButtonRename->SetValue(true);
    top->Add(RadioButtonRename, 0, wxLEFT | wxRIGHT | wxTOP, margin);
    ChoiceModels = new wxChoice(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0, nullptr, wxCB_SORT);
    auto* target = new wxBoxSizer(wxVERTICAL);
    target->Add(ChoiceModels, 0, wxTOP | wxEXPAND, gap);
    CheckBoxAddAlias = new wxCheckBox(this, wxID_ANY, _("Do the same in other sequences"));
    CheckBoxAddAlias->SetToolTip(_("Adds the old name to the model as an alias, so other sequences that use it follow without asking."));
    CheckBoxAddAlias->SetValue(true);
    target->Add(CheckBoxAddAlias, 0, wxTOP, gap);
    target->SetMinSize(FromDIP(wxSize(300, -1)));
    auto* targetRow = new wxBoxSizer(wxHORIZONTAL);
    _indent = targetRow->AddSpacer(indent);
    targetRow->Add(target, 1);
    top->Add(targetRow, 0, wxLEFT | wxRIGHT | wxEXPAND, margin);

    RadioButtonMap = new wxRadioButton(this, wxID_ANY, _("Choose where its effects go in the next step"));
    top->Add(RadioButtonMap, 0, wxLEFT | wxRIGHT | wxTOP, margin);
    RadioButtonDelete = new wxRadioButton(this, wxID_ANY, _("Delete its effects"));
    top->Add(RadioButtonDelete, 0, wxLEFT | wxRIGHT | wxTOP, margin);

    auto* ok = new wxButton(this, wxID_OK);
    auto* buttons = new wxStdDialogButtonSizer();
    buttons->AddButton(ok);
    buttons->AddButton(new wxButton(this, wxID_CANCEL));
    buttons->Realize();
    top->Add(buttons, 0, wxALL | wxEXPAND, FromDIP(12));
    ok->SetDefault();
    // The callers fit the window once they have set the text and hidden
    // what does not apply: a fit here would keep it from getting smaller.
    SetSizer(top);
    SetEscapeId(wxID_CANCEL);

    // Not before the dialog is shown: opening a sequence creates it without knowing if it is
    // needed, and on Windows a focus in a hidden dialog takes the main window's away.
    Bind(wxEVT_INIT_DIALOG, [this](wxInitDialogEvent& e) {
        e.Skip();
        wxWindow* first = ChoiceModels;
        for (auto* choice : { RadioButtonRename, RadioButtonMap, RadioButtonDelete }) {
            if (choice->IsShown() && choice->GetValue()) {
                first = choice;
            }
        }
        first->SetFocus();
    });

    // The callers set the controls directly, which sends no other event.
    ChoiceModels->Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Enable(RadioButtonRename->GetValue()); });
    CheckBoxAddAlias->Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Enable(RadioButtonRename->GetValue()); });
    ok->Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) {
        e.Enable(!RadioButtonRename->GetValue() || ChoiceModels->GetSelection() != wxNOT_FOUND);
    });
}

SeqElementMismatchDialog::~SeqElementMismatchDialog()
{
}

void SeqElementMismatchDialog::SetMessage(const wxString& message)
{
    StaticTextMessage->SetLabelText(message);
    StaticTextMessage->Wrap(FromDIP(400));
}

void SeqElementMismatchDialog::SetModels(const wxArrayString& names)
{
    ChoiceModels->Set(names);
    // macOS shows the first name as chosen, and OK would then move the effects there.
    ChoiceModels->SetSelection(wxNOT_FOUND);
}

void SeqElementMismatchDialog::ShowModelListOnly()
{
    RadioButtonRename->SetValue(true);
    RadioButtonRename->Hide();
    RadioButtonDelete->Hide();
    RadioButtonMap->Hide();
    CheckBoxAddAlias->Hide();
    _indent->Show(false);
}
