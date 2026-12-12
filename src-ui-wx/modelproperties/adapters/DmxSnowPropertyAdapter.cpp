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

#include "DmxSnowPropertyAdapter.h"
#include "models/DMX/DmxSnow.h"

DmxSnowPropertyAdapter::DmxSnowPropertyAdapter(Model& model)
    : DmxEmitterPropertyAdapter(model), _snow(static_cast<DmxSnow&>(model)) {}

void DmxSnowPropertyAdapter::AddCheckProperties(wxPropertyGridInterface* grid) {
    wxPGProperty* p = grid->Append(new wxFloatProperty("Max Run (s)", "SnowMaxRun", _snow.GetMaxRunS()));
    p->SetAttribute("Min", 0.0);
    p->SetAttribute("Max", 3600.0);
    p->SetAttribute("Precision", 1);
    p->SetAttribute("Step", 5.0);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("Check Sequence warns when a machine runs longer than this without a break. 0 turns the check off.");
}

int DmxSnowPropertyAdapter::OnTypePropertyChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) {
    if (event.GetPropertyName() == "SnowMaxRun") {
        _snow.SetMaxRunS((float)event.GetPropertyValue().GetDouble());
        CheckLimitChanged("DmxSnowPropertyAdapter::SnowMaxRun");
        return 0;
    }
    return -1;
}
