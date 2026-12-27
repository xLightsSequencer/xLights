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
#include <wx/fontpicker.h>

class BulkEditFontPickerDialog : public wxDialog
{
public:
    BulkEditFontPickerDialog(wxWindow* parent, const std::string& label, const std::string& value);
    std::string GetValue() const;

    wxFontPickerCtrl* FontPickerCtrl1;
};
