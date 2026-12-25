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

class SaveChangesDialog: public wxDialog
{
	public:

		// sequenceName may be empty for a sequence that has no file yet.
		SaveChangesDialog(wxWindow* parent, const wxString& sequenceName = wxString());
		virtual ~SaveChangesDialog();

        bool GetSaveChanges() { return mSaveChanges; }

	private:
        bool mSaveChanges;
};
