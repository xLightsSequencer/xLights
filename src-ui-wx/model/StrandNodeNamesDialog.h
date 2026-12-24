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

#include <string>
#include <vector>

class Model;
class wxGrid;
class wxStaticText;

class StrandNodeNamesDialog : public wxDialog {
public:
    StrandNodeNamesDialog(wxWindow* parent);

    void Setup(const Model* md, const std::string& nodeNames, const std::string& strandNames);
    std::string GetNodeNames();
    std::string GetStrandNames();

private:
    wxGrid* CreateNamesGrid();
    void FillGrid(wxGrid* grid, const std::vector<wxString>& names);
    // Marks the wrong names in the grid and returns what is wrong with the first of them.
    wxString CheckNames(wxGrid* grid, const wxString& what);
    void ValidateWindow();
    void OnButtonGenNamesClick(wxCommandEvent& event);

    const Model* m = nullptr;
    wxGrid* StrandsGrid;
    wxGrid* NodesGrid;
    wxButton* ButtonGenNames;
    wxStaticText* _problem;
};
