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

#include <string>

class wxButton;
class wxStaticText;
class wxTextCtrl;

class EmailDialog: public wxDialog
{
    void ValidateWindow();

	public:

		EmailDialog(wxWindow* parent, const std::string& email);
		virtual ~EmailDialog();
        std::string GetEmail() const;

		wxButton* Button_Ok;
		wxStaticText* StaticText_Problem;
		wxTextCtrl* TextCtrl_Email;
};
