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
#include <wx/spinctrl.h>

class DuplicateDialog : public wxDialog
{
public:
    // pasteByCell is the sequencer's paste mode, which decides what a gap is measured in.
    explicit DuplicateDialog(wxWindow* parent, bool pasteByCell = false);

    int GetCount() const { return SpinCtrl_Count->GetValue(); }
    int GetGap() const { return SpinCtrl_Gap->GetValue(); }
    bool GetRetainDuration() const { return Checkbox_Retain_Duration->GetValue(); }

    wxCheckBox* Checkbox_Retain_Duration;
    wxSpinCtrl* SpinCtrl_Count;
    wxSpinCtrl* SpinCtrl_Gap;

private:
    void OnOk(wxCommandEvent& event);
};
