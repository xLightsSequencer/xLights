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

#include <wx/checkbox.h>
#include <wx/dialog.h>

class SevenSegmentDialog : public wxDialog {
public:
    SevenSegmentDialog(wxWindow* parent);

    wxCheckBox* CheckBox_Thousands;
    wxCheckBox* CheckBox_Hundreds;
    wxCheckBox* CheckBox_Colon;
    wxCheckBox* CheckBox_Tens;
    wxCheckBox* CheckBox_Decimal;
    wxCheckBox* CheckBox_Ones;
};
