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

void DmxColdSparkPropertyAdapter::AddCheckProperties(wxPropertyGridInterface* grid) {
    if (!_spark.HasArm()) {
        return;
    }
    wxPGProperty* p = grid->Append(new wxUIntProperty("Warm-Up Time (s)", "ColdSparkWarmUp", _spark.GetWarmUpS()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 1800);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("How long the machine needs after its arm channel comes on before it fires. Check Sequence warns about firing sooner. 0 turns the check off.");
}

int DmxColdSparkPropertyAdapter::OnTypePropertyChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) {
    const wxString name = event.GetPropertyName();
    if (name == "ColdSparkArm") {
        _spark.SetHasArm(event.GetPropertyValue().GetBool());
        ChannelMapChanged("DmxColdSparkPropertyAdapter::ColdSparkArm");
        return 0;
    } else if (name == "ColdSparkWarmUp") {
        _spark.SetWarmUpS((int)event.GetPropertyValue().GetLong());
        CheckLimitChanged("DmxColdSparkPropertyAdapter::ColdSparkWarmUp");
        return 0;
    } else if (name == "ColdSparkBurnTime") {
        _spark.SetBurnTimeMs((int)event.GetPropertyValue().GetLong());
        LookChanged("DmxColdSparkPropertyAdapter::ColdSparkBurnTime");
        return 0;
    }
    return -1;
}
