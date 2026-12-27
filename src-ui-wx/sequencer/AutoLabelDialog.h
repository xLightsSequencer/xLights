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

#include <cstdint>

#include <wx/checkbox.h>
#include <wx/dialog.h>
#include <wx/spinctrl.h>

class AutoLabelDialog : public wxDialog
{
public:
    explicit AutoLabelDialog(wxWindow* parent);

    uint32_t GetStart() const { return SpinCtrl_Start->GetValue(); }
    uint32_t GetEnd() const { return SpinCtrl_end->GetValue(); }
    bool IsOverwrite() const { return CheckBox_Overwrite->IsChecked(); }

    wxCheckBox* CheckBox_Overwrite;
    wxSpinCtrl* SpinCtrl_Start;
    wxSpinCtrl* SpinCtrl_end;
};
