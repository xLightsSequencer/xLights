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
#include <wx/slider.h>
#include <wx/textctrl.h>

#include "shared/controls/BulkEditControls.h"
#include "shared/controls/ValueCurveButton.h"

class BulkEditSliderDialog : public wxDialog
{
public:
    BulkEditSliderDialog(wxWindow* parent, const std::string& label, int value, int min, int max, int pageSize, BESLIDERTYPE type, ValueCurveButton* vcb);

    ValueCurveButton* BitmapButton_VC;
    wxSlider* Slider_BulkEdit;
    wxTextCtrl* TextCtrl_BulkEdit;

private:
    int Divisor() const;
    wxString FormatValue(int value) const;
    void OnSliderUpdated(wxCommandEvent& event);
    void OnText(wxCommandEvent& event);
    void OnValueCurveClick(wxCommandEvent& event);
    void OnVCChanged(wxCommandEvent& event);

    BESLIDERTYPE _type;
};
