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
#include <wx/font.h>

class CharMapGrid;
class wxChoice;
class wxSpinCtrl;
class wxStaticText;

class CharMapDialog: public wxDialog
{
public:
    CharMapDialog(wxWindow* parent, wxFont f, int charCode);
    virtual ~CharMapDialog();

    // The character passed in, until the user accepts another one.
    int GetCharCode() const { return _charCode; }

private:
    void ShowPage(int page);
    void UpdateSelection();

    int _charCode;
    CharMapGrid* _grid = nullptr;
    wxChoice* Choice_Block = nullptr;
    wxSpinCtrl* SpinCtrl_Page = nullptr;
    wxStaticText* StaticText_Character = nullptr;
    wxStaticText* StaticText_Code = nullptr;
};
