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

#include <wx/choice.h>
#include <wx/dialog.h>
#include <wx/spinctrl.h>

class wxCheckBox;
class wxInitDialogEvent;
class wxStaticText;

// Set the two sizes to those of the picture before showing the dialog.
class ResizeImageDialog: public wxDialog
{
public:
    ResizeImageDialog(wxWindow* parent);
    virtual ~ResizeImageDialog();

    wxChoice* ResizeChoice = nullptr;
    wxSpinCtrl* HeightSpinCtrl = nullptr;
    wxSpinCtrl* WidthSpinCtrl = nullptr;

private:
    void OnInit(wxInitDialogEvent& event);
    void OnSizeChanged(wxSpinCtrl* changed, int value);
    void OnMethodChanged();
    void UpdateLimits();
    bool KeepsProportions() const;

    wxCheckBox* CheckBox_KeepProportions = nullptr;
    wxStaticText* StaticText_CurrentSize = nullptr;
    wxSize _original;
    wxSpinCtrl* _lastChanged = nullptr;
    int _lastValue = 0;
    bool _updating = false;
};
