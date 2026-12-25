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

class wxCheckBox;

class LorConvertDialog : public wxDialog {
public:
    explicit LorConvertDialog(wxWindow* parent);

    wxCheckBox* CheckBoxMapEmptyChannels;
    wxCheckBox* CheckBoxOffAtEnd;
    wxCheckBox* MapLORChannelsWithNoNetwork;
};
