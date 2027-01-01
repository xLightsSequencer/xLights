/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <wx/propgrid/propgrid.h>
#include <wx/propgrid/advprops.h>
#include <wx/settings.h>

#include "MatrixPropertyAdapter.h"
#include "models/MatrixModel.h"
#include "models/OutputModelManager.h"

static const char* TOP_BOT_LEFT_RIGHT_VALUES[] = {
    "Top Left",
    "Top Right",
    "Bottom Left",
    "Bottom Right"
};
static wxPGChoices TOP_BOT_LEFT_RIGHT(wxArrayString(4, TOP_BOT_LEFT_RIGHT_VALUES));

static const char* MATRIX_STYLES_VALUES[] = {
    "Horizontal",
    "Vertical"
};
static wxPGChoices MATRIX_STYLES(wxArrayString(2, MATRIX_STYLES_VALUES));

MatrixPropertyAdapter::MatrixPropertyAdapter(Model& model)
    : ModelPropertyAdapter(model), _matrix(static_cast<MatrixModel&>(model)) {}

void MatrixPropertyAdapter::AddStyleProperties(wxPropertyGridInterface* grid) {
    grid->Append(new wxEnumProperty("Direction", "MatrixStyle", MATRIX_STYLES, _matrix.isVerticalMatrix() ? 1 : 0));
    wxPGProperty* p = grid->Append(new wxBoolProperty("Alternate Nodes", "AlternateNodes", _matrix.HasAlternateNodes()));
    p->SetEditor("CheckBox");
    p->Enable(_matrix.IsNoZigZag() == false);

    p = grid->Append(new wxBoolProperty("Don't Zig Zag", "NoZig", _matrix.IsNoZigZag()));
    p->SetEditor("CheckBox");
    p->Enable(_matrix.HasAlternateNodes() == false);
}

void MatrixPropertyAdapter::AddSizeProperties(wxPropertyGridInterface* grid) {
    AddStyleProperties(grid);

    wxPGProperty* p = grid->Append(new wxUIntProperty("Width", "MatrixWidth", _matrix.GetMatrixWidth()));
    p->SetAttribute("Min", 1);
    p->SetAttribute("Max", 10000);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("Number of pixels across the matrix.");

    p = grid->Append(new wxUIntProperty("Height", "MatrixHeight", _matrix.GetMatrixHeight()));
    p->SetAttribute("Min", 1);
    p->SetAttribute("Max", 10000);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("Number of pixels from top to bottom of the matrix.");

    const int ports = _matrix.GetNumMatrixStrings();
    p = grid->Append(new wxUIntProperty("Number of ports", "MatrixStringCount", ports));
    p->SetAttribute("Min", 1);
    p->SetAttribute("Max", 10000);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("Number of controller ports feeding the matrix. Set where each one starts under Start Nodes.");

    if (ports > 1) {
        const int total = _matrix.GetMatrixWidth() * _matrix.GetMatrixHeight();
        wxPGProperty* parent = grid->Append(new wxStringProperty("Start Nodes", "MatrixStartNodes", ""));
        for (int x = 0; x < ports; ++x) {
            const std::string nm = _matrix.StartNodeAttrName(x);
            wxPGProperty* sn = grid->AppendIn(parent, new wxUIntProperty(nm, nm, _matrix.GetMatrixStartNode(x)));
            sn->SetAttribute("Min", 1);
            sn->SetAttribute("Max", total);
            sn->SetEditor("SpinCtrl");
            if (x == 0) {
                sn->Enable(false);
            }
        }
    }

    grid->Append(new wxEnumProperty("Starting Location", "MatrixStart", TOP_BOT_LEFT_RIGHT,
        _matrix.GetIsLtoR() ? (_matrix.GetIsBtoT() ? 2 : 0) : (_matrix.GetIsBtoT() ? 3 : 1)));
}

void MatrixPropertyAdapter::AddTypeProperties(wxPropertyGridInterface* grid, OutputManager* outputManager) {
    if (_matrix.SupportsStartNodes()) {
        AddSizeProperties(grid);
        return;
    }
    AddStyleProperties(grid);

    wxPGProperty* p = grid->Append(new wxUIntProperty("# Strings", "MatrixStringCount", _matrix.GetNumPhysicalStrings()));
    p->SetAttribute("Min", 1);
    p->SetAttribute("Max", 10000);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("This is typically the number of connections from the prop to your controller. *This would also be the 'Height' of a Horizontal Virtual Matrix.");

    if (_matrix.IsSingleNode()) {
        p = grid->Append(new wxUIntProperty("Lights/String", "MatrixLightCount", _matrix.GetNodesPerString()));
        p->SetAttribute("Min", 1);
        p->SetAttribute("Max", 10000);
        p->SetEditor("SpinCtrl");
    } else {
        p = grid->Append(new wxUIntProperty("Nodes/String", "MatrixLightCount", _matrix.GetNodesPerString()));
        p->SetAttribute("Min", 1);
        p->SetAttribute("Max", 10000);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("This is typically the total number of pixels per #String. \n *This would also be the 'Width' of a Horizontal Virtual Matrix.");
    }

    p = grid->Append(new wxUIntProperty("Strands/String", "MatrixStrandCount", _matrix.GetStrandsPerString()));
    p->SetAttribute("Min", 1);
    p->SetAttribute("Max", 2500);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("This is typically how many times the #String ZigZags.");
    if (_matrix.GetNodesPerString() % _matrix.GetStrandsPerString() != 0) {
        p->SetBackgroundColour(*wxRED);
        p->SetHelpString("Strands/String must divide into Nodes/String evenly.");
    } else {
        p->SetBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_LISTBOX));
    }

    grid->Append(new wxEnumProperty("Starting Location", "MatrixStart", TOP_BOT_LEFT_RIGHT,
        _matrix.GetIsLtoR() ? (_matrix.GetIsBtoT() ? 2 : 0) : (_matrix.GetIsBtoT() ? 3 : 1)));
}

int MatrixPropertyAdapter::OnPropertyGridChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) {
    static constexpr uint32_t SIZE_WORK = OutputModelManager::WORK_RELOAD_MODEL_CHANGE |
                                          OutputModelManager::WORK_RELOAD_MODELLIST |
                                          OutputModelManager::WORK_CALCULATE_START_CHANNELS |
                                          OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS |
                                          OutputModelManager::WORK_RELOAD_PROPERTYGRID;
    if ("MatrixStyle" == event.GetPropertyName()) {
        _matrix.SetVertical(event.GetPropertyValue().GetLong());
        _matrix.IncrementChangeCount();
        _matrix.AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE |
                    (_matrix.SupportsStartNodes() ? OutputModelManager::WORK_RELOAD_PROPERTYGRID : 0), "MatrixPropertyAdapter::OnPropertyGridChange::MatrixStyle");
        return 0;
    } else if ("MatrixWidth" == event.GetPropertyName() || "MatrixHeight" == event.GetPropertyName()) {
        const int v = static_cast<int>(event.GetPropertyValue().GetLong());
        if ("MatrixWidth" == event.GetPropertyName()) {
            _matrix.SetMatrixSize(v, _matrix.GetMatrixHeight());
        } else {
            _matrix.SetMatrixSize(_matrix.GetMatrixWidth(), v);
        }
        _matrix.IncrementChangeCount();
        _matrix.AddASAPWork(SIZE_WORK, "MatrixPropertyAdapter::OnPropertyGridChange::MatrixSize");
        return 0;
    } else if (event.GetPropertyName().StartsWith("MatrixStartNodes.")) {
        const wxString nm = event.GetPropertyName().AfterFirst('.');
        for (int x = 1; x < _matrix.GetNumMatrixStrings(); ++x) {
            if (nm == _matrix.StartNodeAttrName(x)) {
                _matrix.SetMatrixStartNode(x, static_cast<int>(event.GetPropertyValue().GetLong()));
                break;
            }
        }
        _matrix.IncrementChangeCount();
        _matrix.AddASAPWork(SIZE_WORK, "MatrixPropertyAdapter::OnPropertyGridChange::MatrixStartNodes");
        return 0;
    } else if ("MatrixStringCount" == event.GetPropertyName() && _matrix.SupportsStartNodes()) {
        _matrix.SetMatrixPorts(static_cast<int>(event.GetPropertyValue().GetLong()));
        _matrix.IncrementChangeCount();
        _matrix.AddASAPWork(SIZE_WORK, "MatrixPropertyAdapter::OnPropertyGridChange::MatrixStringCount");
        return 0;
    } else if ("MatrixStringCount" == event.GetPropertyName()) {
        _matrix.SetNumMatrixStrings(static_cast<int>(event.GetPropertyValue().GetLong()));
        _matrix.IncrementChangeCount();
        _matrix.AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE |
                    OutputModelManager::WORK_RELOAD_MODELLIST |
                    OutputModelManager::WORK_CALCULATE_START_CHANNELS |
                    OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS, "MatrixPropertyAdapter::OnPropertyGridChange::MatrixStringCount");
        return 0;
    } else if ("MatrixLightCount" == event.GetPropertyName()) {
        _matrix.SetNodesPerString(static_cast<int>(event.GetPropertyValue().GetLong()));
        _matrix.IncrementChangeCount();
        _matrix.AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE |
                    OutputModelManager::WORK_RELOAD_MODELLIST |
                    OutputModelManager::WORK_CALCULATE_START_CHANNELS |
                    OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS, "MatrixPropertyAdapter::OnPropertyGridChange::MatrixLightCount");
        return 0;
    } else if ("MatrixStrandCount" == event.GetPropertyName()) {
        _matrix.SetStrandsPerString(static_cast<int>(event.GetPropertyValue().GetLong()));
        _matrix.IncrementChangeCount();
        _matrix.AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE |
                    OutputModelManager::WORK_RELOAD_MODELLIST, "MatrixPropertyAdapter::OnPropertyGridChange::MatrixStrandCount");
        return 0;
    } else if ("MatrixStart" == event.GetPropertyName()) {
        long val = event.GetValue().GetLong();
        _matrix.SetDirection(val == 0 || val == 2 ? "L" : "R");
        _matrix.SetStartSide(val == 0 || val == 1 ? "T" : "B");
        _matrix.SetIsLtoR(val == 0 || val == 2);
        _matrix.SetIsBtoT(val >= 2);
        _matrix.IncrementChangeCount();
        _matrix.AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "MatrixPropertyAdapter::OnPropertyGridChange::MatrixStart");
        return 0;
    } else if (event.GetPropertyName() == "AlternateNodes") {
        _matrix.SetAlternateNodes(event.GetPropertyValue().GetBool());
        _matrix.IncrementChangeCount();
        _matrix.AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "MatrixPropertyAdapter::OnPropertyGridChange::AlternateNodes");
        grid->GetPropertyByName("NoZig")->Enable(event.GetPropertyValue().GetBool() == false);
        return 0;
    } else if (event.GetPropertyName() == "NoZig") {
        _matrix.SetNoZigZag(event.GetPropertyValue().GetBool());
        _matrix.IncrementChangeCount();
        _matrix.AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "MatrixPropertyAdapter::OnPropertyGridChange::NoZig");
        grid->GetPropertyByName("AlternateNodes")->Enable(event.GetPropertyValue().GetBool() == false);
        return 0;
    }

    return ModelPropertyAdapter::OnPropertyGridChange(grid, event);
}
