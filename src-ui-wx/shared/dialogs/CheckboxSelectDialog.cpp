/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "CheckboxSelectDialog.h"

#include <wx/button.h>
#include <wx/display.h>
#include <wx/font.h>
#include <wx/intl.h>
#include <wx/listbox.h>
#include <wx/menu.h>
#include <wx/sizer.h>
#include <wx/srchctrl.h>
#include <wx/stattext.h>
#include <wx/string.h>
#include <wx/tokenzr.h>

#include <algorithm>
#include <vector>

#include "utils/UtilFunctions.h"
#include "shared/utils/wxFilterQuery.h"

const long CheckboxSelectDialog::ID_MCU_SELECTALL = wxNewId();
const long CheckboxSelectDialog::ID_MCU_SELECTNONE = wxNewId();
const long CheckboxSelectDialog::ID_MCU_SELECT_HIGH = wxNewId();
const long CheckboxSelectDialog::ID_MCU_DESELECT_HIGH = wxNewId();
const long CheckboxSelectDialog::ID_FILTERTIMER = wxNewId();

CheckboxSelectDialog::CheckboxSelectDialog(wxWindow* parent, const wxString &title, const wxArrayString& items, const wxArrayString& itemsSelected, const wxString& header)
: wxDialog(parent, wxID_ANY, title, wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX)
{
    _allItems = items;
    for (const auto& item : itemsSelected) {
        _checked.insert(item);
    }

    const int margin = FromDIP(12);
    const int gap = FromDIP(8);
    const wxSize minSize = FromDIP(wxSize(420, 360));
    auto* top = new wxBoxSizer(wxVERTICAL);

    if (!header.IsEmpty()) {
        auto* question = new wxStaticText(this, wxID_ANY, wxControl::EscapeMnemonics(header));
        question->Wrap(minSize.x - 5 * margin);
        top->Add(question, 0, wxLEFT | wxRIGHT | wxTOP, margin);
    }

    _filterCtrl = new wxSearchCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER);
    _filterCtrl->ShowCancelButton(true);
    _filterCtrl->SetDescriptiveText(_("Filter"));
    _filterCtrl->SetToolTip(wxFilterQuery::Hint());
    top->Add(_filterCtrl, 0, wxLEFT | wxRIGHT | wxTOP | wxEXPAND, margin);

    CheckListBox_Items = new wxCheckListBox(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0, nullptr, wxLB_EXTENDED);
    top->Add(CheckListBox_Items, 1, wxLEFT | wxRIGHT | wxTOP | wxEXPAND, margin);

    auto* selection = new wxBoxSizer(wxHORIZONTAL);
    _countText = new wxStaticText(this, wxID_ANY, wxEmptyString);
    selection->Add(_countText, 1, wxALIGN_CENTER_VERTICAL);
    auto* selectAll = new wxButton(this, wxID_ANY, _("Select All"));
    selection->Add(selectAll, 0, wxLEFT, gap);
    auto* selectNone = new wxButton(this, wxID_ANY, _("Select None"));
    selection->Add(selectNone, 0, wxLEFT, gap);
    top->Add(selection, 0, wxLEFT | wxRIGHT | wxTOP | wxEXPAND, margin);

    top->Add(CreateSeparatedButtonSizer(wxOK | wxCANCEL), 0, wxALL | wxEXPAND, margin);
    SetSizer(top);

    CheckListBox_Items->Bind(wxEVT_CHECKLISTBOX, &CheckboxSelectDialog::OnCheckListBox_ItemsToggled, this);
    CheckListBox_Items->Bind(wxEVT_CONTEXT_MENU, &CheckboxSelectDialog::OnListRClick, this);
    selectAll->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { SelectAllLayers(); });
    selectNone->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { SelectAllLayers(false); });
    Bind(wxEVT_BUTTON, &CheckboxSelectDialog::OnButton_OkClick, this, wxID_OK);
    Bind(wxEVT_BUTTON, &CheckboxSelectDialog::OnButton_CancelClick, this, wxID_CANCEL);

    _filterCtrl->Bind(wxEVT_TEXT, &CheckboxSelectDialog::OnFilterText, this);
    _filterCtrl->Bind(wxEVT_TEXT_ENTER, &CheckboxSelectDialog::OnFilterEnter, this);
    _filterCtrl->Bind(wxEVT_SEARCHCTRL_CANCEL_BTN, &CheckboxSelectDialog::OnFilterCancel, this);

    _filterTimer.SetOwner(this, ID_FILTERTIMER);
    Bind(wxEVT_TIMER, &CheckboxSelectDialog::OnFilterTimer, this, ID_FILTERTIMER);
    Bind(wxEVT_CLOSE_WINDOW, &CheckboxSelectDialog::OnCloseWindow, this);

    PopulateList();

    SetEscapeId(wxID_CANCEL);
    SetMinSize(minSize);
    wxSize size = FromDIP(wxSize(440, 500));
    size.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(size);
    CentreOnParent();
    CheckListBox_Items->SetFocus();

    ValidateWindow();
}

CheckboxSelectDialog::~CheckboxSelectDialog()
{
}

wxArrayString CheckboxSelectDialog::GetSelectedItems() const
{
    // _checked is the source of truth so items hidden by an active filter are still returned.
    wxArrayString res;
    for (const auto& item : _allItems)
    {
        if (_checked.find(item) != _checked.end())
        {
            res.Add(item);
        }
    }

    return res;
}

void CheckboxSelectDialog::OnButton_CancelClick(wxCommandEvent& event)
{
    _filterTimer.Stop();
    EndDialog(wxID_CANCEL);
}

void CheckboxSelectDialog::OnButton_OkClick(wxCommandEvent& event)
{
    _filterTimer.Stop();
    SyncCheckedFromList();
    EndDialog(wxID_OK);
}

void CheckboxSelectDialog::OnCheckListBox_ItemsToggled(wxCommandEvent& event)
{
    SyncCheckedFromList();
    ValidateWindow();
}

bool CheckboxSelectDialog::MatchesFilter(const wxString& item) const
{
    if (_filter.IsEmpty())
    {
        return true;
    }

    return _filterQuery.Matches(item);
}

void CheckboxSelectDialog::SyncCheckedFromList()
{
    // Merge visible check state into _checked; filtered-out items keep their prior state.
    for (size_t i = 0; i < CheckListBox_Items->GetCount(); ++i)
    {
        const wxString name = CheckListBox_Items->GetString(i);
        if (CheckListBox_Items->IsChecked(i))
        {
            _checked.insert(name);
        }
        else
        {
            _checked.erase(name);
        }
    }
}

void CheckboxSelectDialog::PopulateList()
{
    // Ticked items are listed first, then everything matching the filter, each
    // block name-ordered. Ticked items stay listed even when the filter would
    // exclude them, so you can filter, tick some, change the filter, tick more,
    // and still see everything chosen before pressing OK.
    //
    // This only runs on construction and on a filter change - never on a tick -
    // so ticking an item does not make it jump out from under the cursor.
    std::vector<wxString> ticked;
    std::vector<wxString> rest;
    for (const auto& item : _allItems)
    {
        if (_checked.find(item) != _checked.end())
        {
            ticked.push_back(item);
        }
        else if (MatchesFilter(item))
        {
            rest.push_back(item);
        }
    }

    auto byName = [](const wxString& a, const wxString& b) {
        return stdlistNumberAwareStringCompare(a.ToStdString(), b.ToStdString());
    };
    std::sort(ticked.begin(), ticked.end(), byName);
    std::sort(rest.begin(), rest.end(), byName);

    CheckListBox_Items->Freeze();
    CheckListBox_Items->Clear();
    for (const auto& item : ticked)
    {
        CheckListBox_Items->Append(item);
        CheckListBox_Items->Check(CheckListBox_Items->GetCount() - 1);
    }
    for (const auto& item : rest)
    {
        CheckListBox_Items->Append(item);
    }
    CheckListBox_Items->Thaw();
}

void CheckboxSelectDialog::OnFilterText(wxCommandEvent& event)
{
    _filterTimer.StartOnce(200);
}

void CheckboxSelectDialog::OnFilterEnter(wxCommandEvent& event)
{
    // Enter applies the pending filter immediately rather than waiting on the debounce.
    _filterTimer.Stop();
    ApplyFilter();
}

void CheckboxSelectDialog::OnFilterCancel(wxCommandEvent& event)
{
    _filterTimer.Stop();
    SyncCheckedFromList();
    _filterCtrl->ChangeValue(wxEmptyString);
    _filter.Clear();
    _filterQuery = wxFilterQuery();
    PopulateList();
    ValidateWindow();
}

void CheckboxSelectDialog::OnCloseWindow(wxCloseEvent& event)
{
    _filterTimer.Stop();
    event.Skip();
}

void CheckboxSelectDialog::OnFilterTimer(wxTimerEvent& event)
{
    ApplyFilter();
}

void CheckboxSelectDialog::ApplyFilter()
{
    SyncCheckedFromList();
    _filter = _filterCtrl->GetValue().Trim(true).Trim(false);
    _filterQuery = wxFilterQuery(_filter);
    PopulateList();
    ValidateWindow();
}

void CheckboxSelectDialog::ValidateWindow()
{
    if (CheckListBox_Items->IsEmpty() && !_allItems.IsEmpty()) {
        _countText->SetLabel(_("Nothing matches the filter"));
    } else {
        _countText->SetLabel(wxString::Format(_("%d of %d selected"), (int)GetSelectedItems().size(), (int)_allItems.size()));
    }
}

void CheckboxSelectDialog::OnListRClick(wxContextMenuEvent& event)
{
	wxMenu mnu;
	mnu.Append(ID_MCU_SELECTALL, "Select All");
	mnu.Append(ID_MCU_SELECTNONE, "Select None");
    mnu.Append(ID_MCU_SELECT_HIGH, "Select Highlighted");
    mnu.Append(ID_MCU_DESELECT_HIGH, "Deselect Highlighted");

	mnu.Connect(wxEVT_MENU, (wxObjectEventFunction)&CheckboxSelectDialog::OnPopup, nullptr, this);
	PopupMenu(&mnu);
}

void CheckboxSelectDialog::OnPopup(wxCommandEvent& event)
{
	if (event.GetId() == ID_MCU_SELECTALL)
	{
		SelectAllLayers();
	}
	else if (event.GetId() == ID_MCU_SELECTNONE)
	{
        SelectAllLayers(false);
	}
    else if (event.GetId() == ID_MCU_SELECT_HIGH)
    {
        SelectHighLightedLayers();
    }
    else if (event.GetId() == ID_MCU_DESELECT_HIGH)
    {
        SelectHighLightedLayers(false);
    }
}

void CheckboxSelectDialog::SelectAllLayers(bool select)
{
    for (size_t i = 0; i < CheckListBox_Items->GetCount(); i++)
    {
        CheckListBox_Items->Check(i, select);
    }
    SyncCheckedFromList();
    ValidateWindow();
}

void CheckboxSelectDialog::SelectHighLightedLayers(bool select)
{
	for (size_t i = 0; i < CheckListBox_Items->GetCount(); i++)
	{
        if (CheckListBox_Items->IsSelected(i))
        {
            CheckListBox_Items->Check(i, select);
        }
	}
    SyncCheckedFromList();
    ValidateWindow();
}

wxString ChooseModelWithFilter(wxWindow* parent, const wxArrayString& choices, const wxString& title)
{
    wxDialog dlg(parent, wxID_ANY, title.IsEmpty() ? _("Select Model") : title,
                 wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);

    const int margin = dlg.FromDIP(12);
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    auto* filterCtrl = new wxSearchCtrl(&dlg, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER);
    filterCtrl->SetDescriptiveText(_("Filter models..."));
    filterCtrl->ShowCancelButton(true);
    filterCtrl->SetToolTip(wxFilterQuery::Hint());
    sizer->Add(filterCtrl, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);

    auto* list = new wxListBox(&dlg, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0, nullptr, wxLB_SINGLE);
    sizer->Add(list, 1, wxEXPAND | wxALL, margin);
    sizer->Add(dlg.CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, margin);
    dlg.SetSizer(sizer);
    wxWindow* okButton = dlg.FindWindow(wxID_OK);

    auto updateOk = [list, okButton]() {
        if (okButton != nullptr) okButton->Enable(list->GetSelection() != wxNOT_FOUND);
    };

    // Keep a row selected whenever any is shown, as wxSingleChoiceDialog did, so
    // Enter or OK straight after typing takes the top match rather than nothing.
    auto repopulate = [list, &choices, &updateOk](const wxString& filterText) {
        const wxString previous = list->GetStringSelection();
        const wxFilterQuery query(filterText);
        wxArrayString shown;
        for (const auto& c : choices) {
            if (query.IsEmpty() || query.Matches(c)) shown.Add(c);
        }
        list->Freeze();
        list->Set(shown);
        if (!shown.IsEmpty()) {
            const int keep = previous.IsEmpty() ? wxNOT_FOUND : shown.Index(previous);
            list->SetSelection(keep == wxNOT_FOUND ? 0 : keep);
        }
        list->Thaw();
        updateOk();
    };
    repopulate(wxEmptyString);

    auto accept = [&dlg, list](wxCommandEvent&) {
        if (list->GetSelection() != wxNOT_FOUND) dlg.EndModal(wxID_OK);
    };

    filterCtrl->Bind(wxEVT_TEXT, [filterCtrl, &repopulate](wxCommandEvent&) { repopulate(filterCtrl->GetValue()); });
    filterCtrl->Bind(wxEVT_TEXT_ENTER, accept);
    filterCtrl->Bind(wxEVT_SEARCHCTRL_CANCEL_BTN, [filterCtrl, &repopulate](wxCommandEvent&) {
        filterCtrl->ChangeValue(wxEmptyString);
        repopulate(wxEmptyString);
    });
    list->Bind(wxEVT_LISTBOX, [&updateOk](wxCommandEvent&) { updateOk(); });
    list->Bind(wxEVT_LISTBOX_DCLICK, accept);

    dlg.SetSize(dlg.FromDIP(wxSize(380, 460)));
    dlg.SetMinSize(dlg.FromDIP(wxSize(300, 280)));
    dlg.CentreOnParent();

    if (dlg.ShowModal() != wxID_OK) return wxEmptyString;
    const int sel = list->GetSelection();
    return sel == wxNOT_FOUND ? wxEmptyString : list->GetString(sel);
}
