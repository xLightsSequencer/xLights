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
    wxPGChoices modes;
    modes.Add("Variable Height");
    modes.Add("On/Off");
    wxPGProperty* p = grid->Append(new wxEnumProperty("Fire Mode", "ColdSparkFireMode", modes, static_cast<int>(_spark.GetFireMode())));
    p->SetHelpString("Variable Height: the output channel sets the spark height. On/Off: the machine fires at full height once "
                     "the channel reaches Fire At Value, and a pixel effect writes 255.");
    if (_spark.GetFireMode() == DmxColdSpark::FireMode::OnOff) {
        p = grid->Append(new wxUIntProperty("Fire At Value", "EmitterHeightStart", _spark.GetHeightStart()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 254);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("The lowest output value that fires the machine (e.g. 112). 0 means 128.");
    }
    p = grid->Append(new wxBoolProperty("Arm Channel", "ColdSparkArm", _spark.HasArm()));
    p->SetEditor("CheckBox");
    p->SetHelpString("A channel (per head, or shared) that must hold a value inside the arm window before the machine fires (the heat or safety channel on most machines).");
    if (_spark.HasArm()) {
        p = grid->Append(new wxUIntProperty("Arm Window Min", "ColdSparkArmMin", _spark.GetArmMin()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 255);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("The lowest arm value that heats / enables the machine. Check the machine's manual: makers differ (e.g. 240-255, 50-200, 50-100).");
        p = grid->Append(new wxUIntProperty("Arm Window Max", "ColdSparkArmMax", _spark.GetArmMax()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 255);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("The highest arm value that heats / enables the machine. On some machines a value above the window is an emergency stop.");
        p = grid->Append(new wxUIntProperty("Arm On Value", "ColdSparkArmOn", _spark.GetArmOn()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 255);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("The value written to the arm channel while it is on (held, or while a head fires). Kept inside the arm window.");
    }
}

void DmxColdSparkPropertyAdapter::AddLookProperties(wxPropertyGridInterface* grid) {
    wxPGProperty* p = grid->Append(new wxUIntProperty("Spark Burn Time (ms)", "ColdSparkBurnTime", _spark.GetBurnTimeMs()));
    p->SetAttribute("Min", 100);
    p->SetAttribute("Max", 10000);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("How long the longest-lived sparks glow before burning out.");
    p = grid->Append(new wxUIntProperty("Ignition Delay (ms)", "ColdSparkIgnition", _spark.GetIgnitionDelayMs()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 5000);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("How long after the trigger the sparks appear (some machines take 0.6-1 s). The preview draws them that late.");
}

void DmxColdSparkPropertyAdapter::AddCheckProperties(wxPropertyGridInterface* grid) {
    wxPGProperty* p = grid->Append(new wxUIntProperty("Min Trigger (ms)", "ColdSparkMinTrigger", _spark.GetMinTriggerMs()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 10000);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("Check Sequence warns about a trigger shorter than this, too short for the machine to respond to. 0 turns the check off.");
    p = grid->Append(new wxFloatProperty("Max Fire (s)", "ColdSparkMaxFire", _spark.GetMaxFireS()));
    p->SetAttribute("Min", 0.0);
    p->SetAttribute("Max", 600.0);
    p->SetAttribute("Precision", 1);
    p->SetAttribute("Step", 0.5);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("Check Sequence warns about firing longer than this without a break. 0 turns the check off.");
    p = grid->Append(new wxFloatProperty("Min Time Between Shots (s)", "ColdSparkMinGap", _spark.GetMinGapS()));
    p->SetAttribute("Min", 0.0);
    p->SetAttribute("Max", 600.0);
    p->SetAttribute("Precision", 1);
    p->SetAttribute("Step", 0.5);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("Check Sequence warns when a head fires again sooner than this after its last shot. Firing too often locks some machines out. 0 turns the check off.");
    if (!_spark.HasArm()) {
        return;
    }
    p = grid->Append(new wxUIntProperty("Warm-Up Time (s)", "ColdSparkWarmUp", _spark.GetWarmUpS()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 1800);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("How long the machine needs after its arm channel comes on before it fires. Check Sequence warns about firing sooner. 0 turns the check off.");
}

int DmxColdSparkPropertyAdapter::OnTypePropertyChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) {
    const wxString name = event.GetPropertyName();
    if (name == "ColdSparkFireMode") {
        _spark.SetFireMode(static_cast<DmxColdSpark::FireMode>(event.GetPropertyValue().GetLong()));
        ChannelMapChanged("DmxColdSparkPropertyAdapter::ColdSparkFireMode");
        return 0;
    } else if (name == "ColdSparkMinTrigger") {
        _spark.SetMinTriggerMs((int)event.GetPropertyValue().GetLong());
        CheckLimitChanged("DmxColdSparkPropertyAdapter::ColdSparkMinTrigger");
        return 0;
    } else if (name == "ColdSparkMaxFire") {
        _spark.SetMaxFireS((float)event.GetPropertyValue().GetDouble());
        CheckLimitChanged("DmxColdSparkPropertyAdapter::ColdSparkMaxFire");
        return 0;
    } else if (name == "ColdSparkMinGap") {
        _spark.SetMinGapS((float)event.GetPropertyValue().GetDouble());
        CheckLimitChanged("DmxColdSparkPropertyAdapter::ColdSparkMinGap");
        return 0;
    } else if (name == "ColdSparkIgnition") {
        _spark.SetIgnitionDelayMs((int)event.GetPropertyValue().GetLong());
        LookChanged("DmxColdSparkPropertyAdapter::ColdSparkIgnition");
        return 0;
    } else if (name == "ColdSparkArm") {
        _spark.SetHasArm(event.GetPropertyValue().GetBool());
        ChannelMapChanged("DmxColdSparkPropertyAdapter::ColdSparkArm");
        return 0;
    } else if (name == "ColdSparkArmMin") {
        _spark.SetArmMin((int)event.GetPropertyValue().GetLong());
        ChannelMapChanged("DmxColdSparkPropertyAdapter::ColdSparkArmMin");
        return 0;
    } else if (name == "ColdSparkArmMax") {
        _spark.SetArmMax((int)event.GetPropertyValue().GetLong());
        ChannelMapChanged("DmxColdSparkPropertyAdapter::ColdSparkArmMax");
        return 0;
    } else if (name == "ColdSparkArmOn") {
        _spark.SetArmOn((int)event.GetPropertyValue().GetLong());
        ChannelMapChanged("DmxColdSparkPropertyAdapter::ColdSparkArmOn");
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
