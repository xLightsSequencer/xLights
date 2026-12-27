/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "EditAliasesDialog.h"

#include <algorithm>
#include <list>

#include <wx/button.h>
#include <wx/intl.h>
#include <wx/listbox.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textdlg.h>

#include "models/Model.h"

EditAliasesDialog::EditAliasesDialog(wxWindow* parent, Model* m) :
    wxDialog(parent, wxID_ANY, wxString::Format(_("Aliases - %s"), m->GetFullName()), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER), _m(m) {
    auto* help = new wxStaticText(this, wxID_ANY, wxString::Format(_("Other names for %s. They are used to match it when a sequence calls it something else."), m->GetName()));
    help->Wrap(FromDIP(400));

    _list = new wxListBox(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0, nullptr, wxLB_SINGLE);
    _list->SetMinSize(FromDIP(wxSize(240, 160)));
    for (const auto& it : _m->GetAliases()) {
        _list->Append(it);
    }

    auto* buttons = new wxBoxSizer(wxVERTICAL);
    auto button = [this, buttons](const wxString& label, auto onClick) {
        auto* b = new wxButton(this, wxID_ANY, label);
        b->Bind(wxEVT_BUTTON, [this, onClick](wxCommandEvent&) {
            onClick();
            ValidateWindow();
        });
        buttons->Add(b, 0, wxEXPAND | wxBOTTOM, FromDIP(5));
        return b;
    };
    button(_("Add..."), [this] { AddAlias(); });
    _edit = button(_("Edit..."), [this] { EditAlias(); });
    _delete = button(_("Delete"), [this] { DeleteAlias(); });
    _up = button(_("Move Up"), [this] { MoveAlias(-1); });
    _down = button(_("Move Down"), [this] { MoveAlias(1); });

    auto* content = new wxBoxSizer(wxHORIZONTAL);
    content->Add(_list, 1, wxEXPAND | wxRIGHT, FromDIP(8));
    content->Add(buttons);

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(help, 0, wxALL, FromDIP(12));
    sizer->Add(content, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(8));
    SetSizerAndFit(sizer);

    _list->Bind(wxEVT_LISTBOX, [this](wxCommandEvent&) { ValidateWindow(); });
    _list->Bind(wxEVT_LISTBOX_DCLICK, [this](wxCommandEvent&) { EditAlias(); });
    _list->Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& event) {
        if (event.GetKeyCode() == WXK_DELETE || event.GetKeyCode() == WXK_BACK) {
            DeleteAlias();
            ValidateWindow();
        } else {
            event.Skip();
        }
    });
    Bind(wxEVT_BUTTON, [this](wxCommandEvent& event) {
        std::list<std::string> aliases;
        for (const auto& it : _list->GetStrings()) {
            aliases.push_back(it.ToStdString());
        }
        _m->SetAliases(aliases);
        event.Skip();
    }, wxID_OK);

    ValidateWindow();
    _list->SetFocus();
}

void EditAliasesDialog::ValidateWindow() {
    const int row = _list->GetSelection();
    _edit->Enable(row != wxNOT_FOUND);
    _delete->Enable(row != wxNOT_FOUND);
    _up->Enable(row > 0);
    _down->Enable(row != wxNOT_FOUND && row + 1 < (int)_list->GetCount());
}

wxString EditAliasesDialog::AskForAlias(const wxString& title, int row) {
    wxString alias = row < 0 ? wxString() : _list->GetString(row);
    while (true) {
        wxTextEntryDialog te(this, _("Alias (upper and lower case do not matter):"), title, alias);
        if (te.ShowModal() != wxID_OK) {
            return wxString();
        }
        alias = te.GetValue().Lower().Strip(wxString::both);
        if (alias.empty()) {
            return wxString();
        }
        const int existing = _list->FindString(alias);
        if (existing == wxNOT_FOUND || existing == row) {
            return alias;
        }
        wxMessageBox(wxString::Format(_("\"%s\" is already in the list."), alias), title, wxOK | wxICON_INFORMATION, this);
    }
}

void EditAliasesDialog::AddAlias() {
    const wxString alias = AskForAlias(_("Add Alias"), -1);
    if (!alias.empty()) {
        _list->SetSelection(_list->Append(alias));
    }
}

void EditAliasesDialog::EditAlias() {
    const int row = _list->GetSelection();
    if (row == wxNOT_FOUND) {
        return;
    }
    const wxString alias = AskForAlias(_("Edit Alias"), row);
    if (!alias.empty()) {
        _list->SetString(row, alias);
        _list->SetSelection(row);
    }
}

void EditAliasesDialog::DeleteAlias() {
    const int row = _list->GetSelection();
    if (row == wxNOT_FOUND) {
        return;
    }
    _list->Delete(row);
    if (!_list->IsEmpty()) {
        _list->SetSelection(std::min(row, (int)_list->GetCount() - 1));
    }
}

void EditAliasesDialog::MoveAlias(int offset) {
    const int row = _list->GetSelection();
    const wxString alias = _list->GetString(row);
    _list->Delete(row);
    _list->Insert(alias, row + offset);
    _list->SetSelection(row + offset);
}
