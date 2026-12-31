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

    // True when the ports don't divide evenly and the user is wiring each one
    // separately, which only a custom model can hold.
    bool WantsCustomModel() const;
    std::vector<MatrixModel::PortStart> GetPortStarts() const;

    // Remembers the values so the next new matrix starts from them.
    void SaveAsDefaults() const;

private:
    struct PortRow {
        wxSpinCtrl* strand = nullptr;
        wxChoice* side = nullptr;
    };

    int GetStrands() const;
    bool CanChoosePortStarts() const;
    void UpdateWiring();
    void RebuildPortRows();
    void OnOk(wxCommandEvent& event);

    wxSpinCtrl* _widthSpin = nullptr;
    wxSpinCtrl* _heightSpin = nullptr;
    wxChoice* _directionChoice = nullptr;
    wxSpinCtrl* _stringsSpin = nullptr;
    wxStaticText* _wiringLabel = nullptr;
    wxChoice* _wiringChoice = nullptr;
    wxScrolledWindow* _portPanel = nullptr;
    wxFlexGridSizer* _portGrid = nullptr;
    std::vector<PortRow> _portRows;
    int _rowsStrands = 0;
    bool _rowsVertical = false;
};
