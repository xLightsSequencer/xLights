#pragma once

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

class SelectTimingsDialog: public wxDialog
{
	public:

		SelectTimingsDialog(wxWindow* parent,wxWindowID id=wxID_ANY,const wxPoint& pos=wxDefaultPosition,const wxSize& size=wxDefaultSize);
		virtual ~SelectTimingsDialog();

		wxCheckListBox* CheckListBox_Timings;

	private:

		void CheckAll(bool check);
};
