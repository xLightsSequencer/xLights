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

#include "DmxColdSparkPropertyAdapter.h"
#include "models/DMX/DmxColdSpark.h"

DmxColdSparkPropertyAdapter::DmxColdSparkPropertyAdapter(Model& model)
    : DmxEmitterPropertyAdapter(model), _spark(static_cast<DmxColdSpark&>(model)) {}

void DmxColdSparkPropertyAdapter::AddChannelProperties(wxPropertyGridInterface* grid) {
    wxPGProperty* p = grid->Append(new wxBoolProperty("Arm Channel", "ColdSparkArm", _spark.HasArm()));
    p->SetEditor("CheckBox");
    p->SetHelpString("A channel per head that must be 128 or above before the machine fires (the heat or safety channel on most machines).");
}

void DmxColdSparkPropertyAdapter::AddLookProperties(wxPropertyGridInterface* grid) {
    wxPGProperty* p = grid->Append(new wxUIntProperty("Spark Burn Time (ms)", "ColdSparkBurnTime", _spark.GetBurnTimeMs()));
    p->SetAttribute("Min", 100);
    p->SetAttribute("Max", 10000);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("How long the longest-lived sparks glow before burning out.");
}

int DmxColdSparkPropertyAdapter::OnTypePropertyChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) {
    const wxString name = event.GetPropertyName();
    if (name == "ColdSparkArm") {
        _spark.SetHasArm(event.GetPropertyValue().GetBool());
        ChannelMapChanged("DmxColdSparkPropertyAdapter::ColdSparkArm");
        return 0;
    } else if (name == "ColdSparkBurnTime") {
        _spark.SetBurnTimeMs((int)event.GetPropertyValue().GetLong());
        LookChanged("DmxColdSparkPropertyAdapter::ColdSparkBurnTime");
        return 0;
    }
    return -1;
}
