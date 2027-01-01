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

#include <array>
#include <vector>

#include <wx/dialog.h>

#include "models/MatrixModel.h"

class wxChoice;
class wxCommandEvent;
class wxFlexGridSizer;
class wxScrolledWindow;
class wxSpinCtrl;
class wxStaticText;

// Asked when a new matrix is drawn on the layout.
class NewMatrixDialog : public wxDialog
{
public:
    explicit NewMatrixDialog(wxWindow* parent);
    virtual ~NewMatrixDialog() = default;

    int GetMatrixWidth() const;
    int GetMatrixHeight() const;
    bool IsVertical() const;
    int GetStrings() const;

    // True when the ports don't all get the same number of lights, which makes
    // this a custom model.
    bool WantsCustomModel() const;
    std::vector<MatrixModel::PortStart> GetPortStarts() const;

    // Remembers the values so the next new matrix starts from them.
    void SaveAsDefaults() const;

private:
    struct PortRow {
        wxSpinCtrl* pixel = nullptr;
        wxChoice* side = nullptr;
    };

    int GetStrands() const;
    int GetPixels() const;
    bool CanSplitEqually() const;
    void UpdatePorts();
    void RebuildPortRows();
    void OnOk(wxCommandEvent& event);

    wxSpinCtrl* _widthSpin = nullptr;
    wxSpinCtrl* _heightSpin = nullptr;
    wxChoice* _directionChoice = nullptr;
    wxSpinCtrl* _stringsSpin = nullptr;
    wxStaticText* _equalLabel = nullptr;
    wxChoice* _equalChoice = nullptr;
    wxStaticText* _unevenText = nullptr;
    wxScrolledWindow* _portPanel = nullptr;
    wxFlexGridSizer* _portGrid = nullptr;
    std::vector<PortRow> _portRows;
    std::array<int, 4> _shape = {}; // width, height, vertical, ports last shown
    bool _equal = true;             // the user's answer, kept while it can't apply
};
