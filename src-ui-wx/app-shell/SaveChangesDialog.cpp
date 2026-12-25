/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "SaveChangesDialog.h"

#include <wx/button.h>
#include <wx/dcclient.h>
#include <wx/intl.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/string.h>

SaveChangesDialog::SaveChangesDialog(wxWindow* parent, const wxString& sequenceName)
: wxDialog(parent, wxID_ANY, _("Unsaved Changes")), mSaveChanges(false)
{
    auto* top = new wxBoxSizer(wxVERTICAL);

    auto* question = new wxStaticText(this, wxID_ANY, wxEmptyString);
    question->SetFont(question->GetFont().Bold());
    wxString text = _("Save changes to this sequence before closing it?");
    if (!sequenceName.empty()) {
        // A file name often has no spaces to wrap at.
        wxClientDC dc(question);
        dc.SetFont(question->GetFont());
        const wxString shortName = wxControl::Ellipsize(sequenceName, dc, wxELLIPSIZE_MIDDLE, FromDIP(320), wxELLIPSIZE_FLAGS_NONE);
        text = wxString::Format(_("Save changes to \"%s\" before closing it?"), shortName);
    }
    question->SetLabelText(text);
    question->Wrap(FromDIP(400));
    top->Add(question, 0, wxLEFT | wxRIGHT | wxTOP, FromDIP(16));

    auto* consequence = new wxStaticText(this, wxID_ANY, _("Your changes will be lost if you don't save them."));
    consequence->Wrap(FromDIP(400));
    top->Add(consequence, 0, wxLEFT | wxRIGHT | wxTOP, FromDIP(16));

    auto* save = new wxButton(this, wxID_SAVE, _("&Save"));
    auto* discard = new wxButton(this, wxID_NO, _("Do&n't Save"));
    auto* buttons = new wxStdDialogButtonSizer();
    buttons->AddButton(save);
    buttons->AddButton(discard);
    buttons->AddButton(new wxButton(this, wxID_CANCEL));
    buttons->Realize();
    top->Add(buttons, 0, wxALL | wxEXPAND, FromDIP(12));

    save->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        mSaveChanges = true;
        EndModal(wxID_OK);
    });
    discard->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        mSaveChanges = false;
        EndModal(wxID_OK);
    });

    SetSizerAndFit(top);
    CentreOnParent();
    SetEscapeId(wxID_CANCEL);
    save->SetDefault();
    save->SetFocus();
}

SaveChangesDialog::~SaveChangesDialog()
{
}
