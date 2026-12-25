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

#include <wx/arrstr.h>
#include <wx/dialog.h>

#include <string>
#include <vector>

class wxCheckBox;
class wxListBox;
class wxTextCtrl;

class SelectModelDialog : public wxDialog
{
public:
    SelectModelDialog(wxWindow* parent, const std::vector<std::string>& modelNames, const std::string& missingName);
    virtual ~SelectModelDialog() = default;

    std::string GetSelectedModel() const;
    bool ShouldAddAlias() const;

private:
    void ShowModels();

    wxArrayString _modelNames;
    wxTextCtrl* TextCtrlSearch = nullptr;
    wxListBox* ListBoxModels = nullptr;
    wxCheckBox* CheckBoxAddAlias = nullptr;
};
