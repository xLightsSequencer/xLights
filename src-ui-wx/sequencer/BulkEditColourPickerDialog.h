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

#include <string>

#include <wx/dialog.h>

#include "color/xlColourPickerButton.h"

class BulkEditColourPickerDialog : public wxDialog
{
public:
    BulkEditColourPickerDialog(wxWindow* parent, const std::string& label, wxColour value = *wxBLACK);
    wxColour GetValue() const { return ColourPickerCtrl1->GetColour(); }

    xlColourPickerButton* ColourPickerCtrl1;
};
