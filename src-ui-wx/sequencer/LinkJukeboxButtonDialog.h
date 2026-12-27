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

#include <vector>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/dialog.h>
#include <wx/radiobut.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

class ButtonControl;
class MainSequencer;

// Ends with wxID_DELETE when the user removes the existing link.
class LinkJukeboxButtonDialog : public wxDialog
{
public:
    LinkJukeboxButtonDialog(wxWindow* parent, int button, ButtonControl* buttonControl, MainSequencer* mainSequencer);

    int GetTime() const; // start of the chosen effect in ms

    wxCheckBox* CheckBox_LoopEffect;
    wxChoice* Choice_Description;
    wxChoice* Choice_Layer;
    wxChoice* Choice_Model;
    wxChoice* Choice_Time;
    wxRadioButton* RadioButton_ED;
    wxRadioButton* RadioButton_MLT;
    wxTextCtrl* TextCtrl_Tooltip;

private:
    void ValidateWindow();
    void LoadChoices();
    void OnChoice_LayerSelect(wxCommandEvent& event);
    void OnChoice_ModelSelect(wxCommandEvent& event);

    MainSequencer* _mainSequencer;
    wxStaticText* _reason; // why OK is off
    std::vector<int> _times; // matches Choice_Time
};
