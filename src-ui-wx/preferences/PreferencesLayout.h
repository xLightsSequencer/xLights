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

#include <wx/string.h>

class wxCheckBox;
class wxDirPickerCtrl;
class wxGridBagSizer;
class wxSizer;
class wxStaticText;
class wxWindow;

// Lays out one preferences page, so every page has the same margin, spacing,
// headings and label column. Create the controls, add them in order, then call
// Finish(). Labels sit right-aligned beside their control on macOS and
// left-aligned on Windows and Linux, as is usual on each.
class PreferencesLayout {
public:
    explicit PreferencesLayout(wxWindow* page);

    void AddHeading(const wxString& title);
    // Text across the whole page.
    void AddText(const wxString& text);
    // Returns the label, for a control that can be hidden.
    wxStaticText* AddRow(const wxString& label, wxWindow* control);
    // help is shown in small text below the check box.
    void AddCheckBox(wxCheckBox* checkBox, const wxString& help = wxString());
    // "Use Show Folder" with the picker for any other folder below it.
    void AddFolder(const wxString& label, wxCheckBox* useShowFolder, wxDirPickerCtrl* picker);
    // A control or sizer across the whole page. Pass grow for one that should
    // take up any spare height.
    void AddWide(wxWindow* window, bool grow = false);
    void AddWide(wxSizer* sizer, bool grow = false);
    void Finish();

private:
    int ControlColumn() const;
    wxWindow* _page;
    wxGridBagSizer* _grid;
    int _row = 0;
    bool _hasLabels = false;
};
