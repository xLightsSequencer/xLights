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

class wxRadioButton;

class AlignmentDialog : public wxDialog {
public:
    enum class Alignment {
        TOP, MIDDLE, BOTTOM,
        LEFT, CENTRE, RIGHT
    };

    AlignmentDialog(wxWindow* parent);
    Alignment GetX() const;
    Alignment GetY() const;

private:
    // Row by row from the top left. Column and row count from 0.
    wxRadioButton* _positions[9];
    int GetPosition() const;
};
