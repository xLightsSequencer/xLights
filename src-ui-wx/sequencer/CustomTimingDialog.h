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

#include <wx/dialog.h>

class wxSpinCtrl;
class wxStaticText;

class CustomTimingDialog: public wxDialog
{
	public:

		CustomTimingDialog(wxWindow* parent,wxWindowID id=wxID_ANY,const wxPoint& pos=wxDefaultPosition,const wxSize& size=wxDefaultSize);
		virtual ~CustomTimingDialog();
        wxString GetTiming() const;
        int GetValue() const;
        void SetTiming(int value);

		wxSpinCtrl* SpinCtrl_Interval;
		wxStaticText* StaticText_FPS;

	private:

		void UpdateFPS();
};
