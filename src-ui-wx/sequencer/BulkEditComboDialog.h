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

#include <wx/combobox.h>
#include <wx/dialog.h>
#include <wx/stattext.h>

class BulkEditComboDialog : public wxDialog
{
public:
    BulkEditComboDialog(wxWindow* parent, const std::string& value, const std::string& label, const wxArrayString& choices);
    std::string GetValue() const { return ComboBox_Combo->GetValue().ToStdString(); }

    wxComboBox* ComboBox_Combo;

private:
    void ValidateWindow();

    wxStaticText* StaticText_Hint;
};
