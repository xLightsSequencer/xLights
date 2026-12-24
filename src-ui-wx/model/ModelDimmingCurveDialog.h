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

#include <map>
#include <string>

class DimmingCurvePanel;
class wxBoxSizer;
class wxChoicebook;
class wxFilePickerCtrl;
class wxSlider;
class wxStaticText;
class wxTextCtrl;

class ModelDimmingCurveDialog : public wxDialog {
public:
    ModelDimmingCurveDialog(wxWindow* parent);

    void Init(std::map<std::string, std::map<std::string, std::string>>& dimmingInfo);
    void Update(std::map<std::string, std::map<std::string, std::string>>& dimmingInfo);

private:
    // The pages of _type.
    enum {
        VALUES,
        CURVE_FILE,
        RGB_VALUES,
        RGB_CURVE_FILES
    };

    struct Values {
        wxSlider* slider;
        wxTextCtrl* brightness;
        wxTextCtrl* gamma;
    };

    void AddValuesPage(const wxString& title, const wxString* names, Values* values, int count);
    void AddFilesPage(const wxString& title, const wxString* names, wxFilePickerCtrl** files, int count);
    static void SetValues(const Values& values, std::map<std::string, std::string>& info);
    static void GetValues(const Values& values, std::map<std::string, std::string>& info);
    bool IsRgb() const;
    // Shows the curves of the chosen type and fits the window to it.
    void UpdateType();
    void UpdateCurves();

    wxChoicebook* _type;
    Values _all;
    Values _rgb[3];
    wxFilePickerCtrl* _file;
    wxFilePickerCtrl* _rgbFiles[3];
    wxBoxSizer* _curves;
    wxStaticText* _curveNames[3];
    DimmingCurvePanel* _curvePanels[3];
};
