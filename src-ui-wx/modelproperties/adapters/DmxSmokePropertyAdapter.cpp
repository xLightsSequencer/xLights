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

#include "DmxSmokePropertyAdapter.h"
#include "models/DMX/DmxSmoke.h"

static const char* SMOKE_STYLE_VALUES[] = { "Fog", "Low Fog" };
static wxPGChoices SMOKE_STYLE(wxArrayString(2, SMOKE_STYLE_VALUES));

DmxSmokePropertyAdapter::DmxSmokePropertyAdapter(Model& model)
    : DmxEmitterPropertyAdapter(model), _smoke(static_cast<DmxSmoke&>(model)) {}

void DmxSmokePropertyAdapter::AddLookProperties(wxPropertyGridInterface* grid) {
    wxPGProperty* p = grid->Append(new wxEnumProperty("Smoke Style", "SmokeStyle", SMOKE_STYLE, static_cast<int>(_smoke.GetSmokeStyle())));
    p->SetHelpString("Fog: drifts and slowly rises. Low Fog: chilled smoke that sinks and spreads along the ground.");
}

void DmxSmokePropertyAdapter::AddCheckProperties(wxPropertyGridInterface* grid) {
    wxPGProperty* p = grid->Append(new wxFloatProperty("Max Run (s)", "SmokeMaxRun", _smoke.GetMaxRunS()));
    p->SetAttribute("Min", 0.0);
    p->SetAttribute("Max", 3600.0);
    p->SetAttribute("Precision", 1);
    p->SetAttribute("Step", 5.0);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("Check Sequence warns when a machine runs longer than this without a break. 0 turns the check off.");
}

int DmxSmokePropertyAdapter::OnTypePropertyChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) {
    if (event.GetPropertyName() == "SmokeStyle") {
        _smoke.SetSmokeStyle(static_cast<DmxSmoke::SmokeStyle>(event.GetPropertyValue().GetLong()));
        LookChanged("DmxSmokePropertyAdapter::SmokeStyle");
        return 0;
    } else if (event.GetPropertyName() == "SmokeMaxRun") {
        _smoke.SetMaxRunS((float)event.GetPropertyValue().GetDouble());
        CheckLimitChanged("DmxSmokePropertyAdapter::SmokeMaxRun");
        return 0;
    }
    return -1;
}
