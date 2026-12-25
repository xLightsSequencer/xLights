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

#include <wx/choice.h>
#include <wx/dialog.h>

class wxStaticText;

class NewTimingDialog: public wxDialog
{
	public:

		NewTimingDialog(wxWindow* parent,wxWindowID id=wxID_ANY,const wxPoint& pos=wxDefaultPosition,const wxSize& size=wxDefaultSize);
		virtual ~NewTimingDialog();

        wxString GetTiming()
        {
            int selection = Choice_New_Fixed_Timing->GetSelection();
            return Choice_New_Fixed_Timing->GetString(selection);
        }

        void RemoveChoice(const wxString selection);

		wxChoice* Choice_New_Fixed_Timing;

	private:

		void UpdateDescription();

		wxStaticText* _description;
};
