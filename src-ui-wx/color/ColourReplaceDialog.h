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

class ColoursList;
class ColorCurveButton;
class wxButton;
class wxCheckBox;
class wxStaticText;
class xLightsFrame;

class ColourReplaceDialog : public wxDialog
{
public:
    ColourReplaceDialog(xLightsFrame* frame, wxWindow* parent, wxWindowID id = wxID_ANY);
    virtual ~ColourReplaceDialog();

private:
    void OnReplace(wxCommandEvent& event);
    void OnColorCurve(wxCommandEvent& event);
    void UpdateExistingColours();
    void ShowNewColour();
    std::string GetNewColour() const;

    xLightsFrame* _frame;
    ColoursList* _existing;
    ColorCurveButton* _ccb;
    wxStaticText* _newColour;
    wxStaticText* _noColours;
    wxCheckBox* _selectedOnly;
    wxButton* _replace;
};
