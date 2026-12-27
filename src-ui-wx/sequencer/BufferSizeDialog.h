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

#include <list>
#include <string>

#include <wx/button.h>
#include <wx/combobox.h>
#include <wx/dialog.h>
#include <wx/dir.h>
#include <wx/spinctrl.h>

#include "shared/controls/ValueCurveButton.h"

class BufferSizeDialog : public wxDialog
{
public:
    BufferSizeDialog(wxWindow* parent, bool usevc);

    void SetSizes(double top, double left, double bottom, double right, const std::string& topvc, const std::string& leftvc, const std::string& bottomvc, const std::string& rightvc, double x, double y, const std::string& xvc, const std::string& yvc);

    ValueCurveButton* ValueCurve_Bottom;
    ValueCurveButton* ValueCurve_Left;
    ValueCurveButton* ValueCurve_Right;
    ValueCurveButton* ValueCurve_Top;
    ValueCurveButton* ValueCurve_XC;
    ValueCurveButton* ValueCurve_YC;
    wxButton* Button_DeletePreset;
    wxComboBox* ComboBoxBufferPresets;
    wxSpinCtrlDouble* SpinCtrl_Bottom;
    wxSpinCtrlDouble* SpinCtrl_Left;
    wxSpinCtrlDouble* SpinCtrl_Right;
    wxSpinCtrlDouble* SpinCtrl_Top;
    wxSpinCtrlDouble* SpinCtrl_XC;
    wxSpinCtrlDouble* SpinCtrl_YC;

private:
    static const long ID_VALUECURVE_BufferTop;
    static const long ID_VALUECURVE_BufferLeft;
    static const long ID_VALUECURVE_BufferBottom;
    static const long ID_VALUECURVE_BufferRight;
    static const long ID_VALUECURVE_BufferXC;
    static const long ID_VALUECURVE_BufferYC;

    void ValidateWindow();
    void OnSpinCtrl_TopChange(wxSpinDoubleEvent& event);
    void OnSpinCtrl_LeftChange(wxSpinDoubleEvent& event);
    void OnSpinCtrl_BottomChange(wxSpinDoubleEvent& event);
    void OnSpinCtrl_RightChange(wxSpinDoubleEvent& event);
    void OnValueCurve_Click(wxCommandEvent& event);

    void OnPresetSelect(wxCommandEvent& event);
    void OnPresetSaveAs(wxCommandEvent& event);
    void OnPresetDelete(wxCommandEvent& event);
    void LoadBufferPreset(wxString const& name);
    bool SaveBufferPreset(wxString const& name);
    void CreateBufferPresetsList(wxDir& directory, bool subdirs);
    void LoadAllBufferPresets();
    wxString FindBufferPreset(const wxString& name) const;

    bool _usevc;
    std::list<std::string> _loadedBufferPresets;
};
