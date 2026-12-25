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
#include <wx/textctrl.h>

class wxButton;
class wxStaticText;

class LyricsDialog: public wxDialog
{
	public:

		LyricsDialog(int endtime, wxWindow* parent,wxWindowID id=wxID_ANY,const wxPoint& pos=wxDefaultPosition,const wxSize& size=wxDefaultSize);
		virtual ~LyricsDialog();

		wxTextCtrl* TextCtrlLyrics;
		wxTextCtrl* TextCtrl_Lyric_EndTime;
		wxTextCtrl* TextCtrl_Lyric_StartTime;

	private:

		void ValidateWindow();

		int _sequenceEndMS;
		wxButton* _importButton;
		wxStaticText* _message;
};
