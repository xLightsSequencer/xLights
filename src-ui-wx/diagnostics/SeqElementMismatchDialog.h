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
class wxChoice;
class wxRadioButton;
class wxSizerItem;
class wxStaticText;

// Asks what should happen to the effects of a model that is not in the layout.
class SeqElementMismatchDialog: public wxDialog
{
public:

    SeqElementMismatchDialog(wxWindow* parent);
    virtual ~SeqElementMismatchDialog();

    void SetMessage(const wxString& message);
    void SetModels(const wxArrayString& names);
    // For a caller that has already decided to move the effects.
    void ShowModelListOnly();

    wxCheckBox* CheckBoxAddAlias;
    wxChoice* ChoiceModels;
    wxRadioButton* RadioButtonDelete;
    wxRadioButton* RadioButtonMap;
    wxRadioButton* RadioButtonRename;
    wxStaticText* StaticTextMessage;

private:
    wxSizerItem* _indent;
};
