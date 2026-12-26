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

// Used by the adapter that fills in the dialog and reads it back.
#include <wx/checkbox.h>
#include <wx/spinctrl.h>

class ServoConfigDialog : public wxDialog {
public:
    ServoConfigDialog(wxWindow* parent);

    wxCheckBox* CheckBox_16bits;
    wxSpinCtrl* SpinCtrl_NumMotion;
    wxSpinCtrl* SpinCtrl_NumServos;
    wxSpinCtrl* SpinCtrl_NumStatic;
};
