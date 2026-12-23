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

#include "DmxCO2PropertyAdapter.h"
#include "models/DMX/DmxCO2.h"

DmxCO2PropertyAdapter::DmxCO2PropertyAdapter(Model& model)
    : DmxEmitterPropertyAdapter(model), _co2(static_cast<DmxCO2&>(model)) {}

void DmxCO2PropertyAdapter::AddCheckProperties(wxPropertyGridInterface* grid) {
    wxPGProperty* p = grid->Append(new wxUIntProperty("Min Valve Cycle (ms)", "CO2MinValveCycle", _co2.GetMinValveCycleMs()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 10000);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("Check Sequence warns when a valve opens again sooner than this after it last opened. 0 turns the check off.");
    p = grid->Append(new wxFloatProperty("Max Blast (s)", "CO2MaxBlast", _co2.GetMaxBlastS()));
    p->SetAttribute("Min", 0.0);
    p->SetAttribute("Max", 600.0);
    p->SetAttribute("Precision", 1);
    p->SetAttribute("Step", 0.5);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("Check Sequence warns about a single blast longer than this. 0 turns the check off.");
}

int DmxCO2PropertyAdapter::OnTypePropertyChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) {
    const wxString name = event.GetPropertyName();
    if (name == "CO2MinValveCycle") {
        _co2.SetMinValveCycleMs((int)event.GetPropertyValue().GetLong());
        CheckLimitChanged("DmxCO2PropertyAdapter::CO2MinValveCycle");
        return 0;
    } else if (name == "CO2MaxBlast") {
        _co2.SetMaxBlastS((float)event.GetPropertyValue().GetDouble());
        CheckLimitChanged("DmxCO2PropertyAdapter::CO2MaxBlast");
        return 0;
    }
    return -1;
}
