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

class wxChoice;
class wxSpinCtrl;

// Asked when a new matrix is drawn on the layout.
class NewMatrixDialog : public wxDialog
{
public:
    explicit NewMatrixDialog(wxWindow* parent);
    virtual ~NewMatrixDialog() = default;

    int GetMatrixWidth() const;
    int GetMatrixHeight() const;
    bool IsVertical() const;
    int GetStrings() const;

    // Remembers the values so the next new matrix starts from them.
    void SaveAsDefaults() const;

private:
    wxSpinCtrl* _widthSpin = nullptr;
    wxSpinCtrl* _heightSpin = nullptr;
    wxChoice* _directionChoice = nullptr;
    wxSpinCtrl* _stringsSpin = nullptr;
};
