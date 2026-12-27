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

class SkullConfigDialog : public wxDialog {
public:
    SkullConfigDialog(wxWindow* parent);

    wxCheckBox* CheckBox_16bits;
    wxCheckBox* CheckBox_Color;
    wxCheckBox* CheckBox_EyeLR;
    wxCheckBox* CheckBox_EyeUD;
    wxCheckBox* CheckBox_Jaw;
    wxCheckBox* CheckBox_Nod;
    wxCheckBox* CheckBox_Pan;
    wxCheckBox* CheckBox_Skulltronix;
    wxCheckBox* CheckBox_Tilt;
};
