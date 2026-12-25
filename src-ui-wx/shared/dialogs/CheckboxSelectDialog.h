#pragma once

#include "shared/utils/wxFilterQuery.h"

/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <wx/checklst.h>
#include <wx/dialog.h>
#include <wx/srchctrl.h>
#include <wx/timer.h>

#include <set>

class wxStaticText;

class CheckboxSelectDialog: public wxDialog
{
    void ValidateWindow();

	public:

        // A question belongs in header, which wraps; the title bar cuts it.
        CheckboxSelectDialog(wxWindow* parent, const wxString &title, const wxArrayString& items, const wxArrayString& itemsSelected = wxArrayString(), const wxString& header = wxEmptyString);
		virtual ~CheckboxSelectDialog();
        wxArrayString GetSelectedItems() const;

		wxCheckListBox* CheckListBox_Items;

	protected:

		static const long ID_MCU_SELECTALL;
		static const long ID_MCU_SELECTNONE;
		static const long ID_MCU_SELECT_HIGH;
        static const long ID_MCU_DESELECT_HIGH;
		static const long ID_FILTERTIMER;

	private:

		void OnButton_CancelClick(wxCommandEvent& event);
		void OnButton_OkClick(wxCommandEvent& event);
		void OnCheckListBox_ItemsToggled(wxCommandEvent& event);

		void OnListRClick(wxContextMenuEvent& event);
		void OnPopup(wxCommandEvent &event);

        void SelectAllLayers(bool select = true);
		void SelectHighLightedLayers(bool select = true);

		void OnFilterText(wxCommandEvent& event);
		void OnFilterEnter(wxCommandEvent& event);
		void OnFilterCancel(wxCommandEvent& event);
		void OnCloseWindow(wxCloseEvent& event);
		void OnFilterTimer(wxTimerEvent& event);
		void ApplyFilter();
		void PopulateList();
		void SyncCheckedFromList();
		bool MatchesFilter(const wxString& item) const;

		wxSearchCtrl* _filterCtrl = nullptr;
		wxStaticText* _countText = nullptr;
		wxTimer _filterTimer;
		wxString _filter;
		wxFilterQuery _filterQuery;
		wxArrayString _allItems;
		std::set<wxString> _checked;
};

// Filterable single-choice model picker (a search box above a single-select
// list). Returns the chosen model name, or an empty string if cancelled.
// title defaults to "Select Model".
wxString ChooseModelWithFilter(wxWindow* parent, const wxArrayString& choices, const wxString& title = wxString());
