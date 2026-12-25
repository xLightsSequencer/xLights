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
#include <wx/scrolwin.h>
#include <wx/textctrl.h>

class SequenceFile;

#include "media/AudioManager.h"

class xLightsFrame;

class VAMPPluginDialog: public wxDialog
{
	public:

		VAMPPluginDialog(wxWindow* parent,wxWindowID id=wxID_ANY,const wxPoint& pos=wxDefaultPosition,const wxSize& size=wxDefaultSize);
		virtual ~VAMPPluginDialog();

		wxTextCtrl* TimingName;

    // Shows the settings of the plugin and runs it. Use a new dialog for each plugin.
    wxString ProcessPlugin(SequenceFile* xml_file, xLightsFrame *xLightsParent,
                       const wxString &plugin, AudioManager* media);

	private:

		void FitToScreen();

		wxScrolledWindow* _form;
};
