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

#include "models/ControllerConnection.h"

enum class controller_connection_bulkedit
{
    CEBE_CONTROLLERCONNECTION,
    CEBE_CONTROLLERCONNECTIONINCREMENT,
    CEBE_CONTROLLERGAMMA,
    CEBE_CONTROLLERCOLOURORDER,
    CEBE_CONTROLLERGROUPCOUNT,
    CEBE_CONTROLLERDIRECTION,
	CEBE_CONTROLLERSTARTNULLNODES,
	CEBE_CONTROLLERENDNULLNODES,
	CEBE_CONTROLLERBRIGHTNESS,
    CEBE_SMARTREMOTE,
    CEBE_CONTROLLERPROTOCOL,
    CEBE_SMARTREMOTETYPE
};

class Model;
class wxCheckBox;
class wxChoice;
class wxSpinCtrl;
class wxSpinCtrlDouble;

// Changes one controller setting of every model selected in the layout. Only
// the controls of that setting are created, so the others stay null.
class ControllerConnectionDialog: public wxDialog
{
    controller_connection_bulkedit _type;
    wxString _protocol;

	public:

		ControllerConnectionDialog(wxWindow* parent, controller_connection_bulkedit type, wxWindowID id=wxID_ANY,const wxPoint& pos=wxDefaultPosition,const wxSize& size=wxDefaultSize);
		virtual ~ControllerConnectionDialog();

		wxCheckBox* CheckBox_Set = nullptr;
		wxChoice* Choice_Protocol = nullptr;
		wxChoice* Choice_SmartRemote = nullptr;
		wxChoice* ColorOrder = nullptr;
		wxChoice* PixelDirection = nullptr;
		wxSpinCtrl* Brightness = nullptr;
		wxSpinCtrl* EndNullNodes = nullptr;
		wxSpinCtrl* GroupCount = nullptr;
		wxSpinCtrl* SpinCtrl_Port = nullptr;
		wxSpinCtrl* StartNullNodes = nullptr;
		wxSpinCtrlDouble* Gamma = nullptr;

        void Set(Model *m);
        void Get(ControllerConnection& cc, int strings);
};
