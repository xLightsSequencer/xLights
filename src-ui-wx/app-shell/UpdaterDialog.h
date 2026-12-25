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

class wxButton;
class wxStaticText;

class UpdaterDialog: public wxDialog
{
	public:

		UpdaterDialog(wxWindow* parent, const wxString& currentVersion, const wxString& newVersion, const wxString& url);
		virtual ~UpdaterDialog();

		void DisableIgnore();

	private:

		wxString urlVersion;
		wxString downloadUrl;
		wxStaticText* StaticTextUpdateLabel;
		wxButton* ButtonUpdateIgnore;

		void OnButtonDownloadNewRelease(wxCommandEvent& event);
		void OnButtonUpdateSkipClick(wxCommandEvent& event);
		void OnButtonUpdateIgnoreClick(wxCommandEvent& event);
};
