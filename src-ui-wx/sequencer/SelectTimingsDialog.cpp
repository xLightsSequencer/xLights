/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "SelectTimingsDialog.h"
#include "TimingDialogLayout.h"

#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/string.h>

SelectTimingsDialog::SelectTimingsDialog(wxWindow* parent,wxWindowID id,const wxPoint& pos,const wxSize& size) :
    wxDialog(parent, id, _("Export Timing Tracks"), pos, size, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX)
{
    auto* page = new wxPanel(this);
    CheckListBox_Timings = new wxCheckListBox(page, wxID_ANY);
    CheckListBox_Timings->SetMinSize(FromDIP(wxSize(260, 120)));
    auto* all = new wxButton(page, wxID_ANY, _("Select All"));
    auto* none = new wxButton(page, wxID_ANY, _("Select None"));
    auto* select = new wxBoxSizer(wxHORIZONTAL);
    select->Add(all, 0, wxRIGHT, FromDIP(8));
    select->Add(none);

    PreferencesLayout layout(page);
    layout.AddText(_("Choose the timing tracks to put in the file."));
    layout.AddWide(CheckListBox_Timings, true);
    layout.AddWide(select);
    layout.Finish();
    TimingDialogLayout::AddButtons(this, page, _("Export"));
    TimingDialogLayout::SetOpeningSize(this, 380, 420);

    all->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { CheckAll(true); });
    none->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { CheckAll(false); });
    // The caller fills and ticks the list, which sends no events.
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& event) {
        wxArrayInt checked;
        event.Enable(CheckListBox_Timings->GetCheckedItems(checked) > 0);
    }, wxID_OK);
    CheckListBox_Timings->SetFocus();
}

SelectTimingsDialog::~SelectTimingsDialog()
{
}

void SelectTimingsDialog::CheckAll(bool check)
{
    for (unsigned int i = 0; i < CheckListBox_Timings->GetCount(); i++) {
        CheckListBox_Timings->Check(i, check);
    }
}
