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
class wxStaticText;
class wxTextCtrl;

class SuperStarImportDialog : public wxDialog {
    void ValidateWindow();

public:
    explicit SuperStarImportDialog(wxWindow* parent);

    wxChoice* ChoiceSuperStarImportModel;
    wxChoice* Choice_LayerBlend;
    wxChoice* ImageResizeChoice;
    wxSpinCtrl* TimeAdjSpinCtrl;
    wxTextCtrl* TextCtrl_SS_X_Offset;
    wxTextCtrl* TextCtrl_SS_X_Size;
    wxTextCtrl* TextCtrl_SS_Y_Offset;
    wxTextCtrl* TextCtrl_SS_Y_Size;

private:
    wxStaticText* StaticText_Problem;
};
