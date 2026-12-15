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

#include <cmath>

#include "DmxFountainPropertyAdapter.h"
#include "models/DMX/DmxFountain.h"

static const char* FOUNTAIN_COLOR_VALUES[] = { "None", "RGB", "RGBW" };
static wxPGChoices FOUNTAIN_COLOR(wxArrayString(3, FOUNTAIN_COLOR_VALUES));

static const char* FOUNTAIN_STREAM_VALUES[] = { "Spray", "Laminar" };
static wxPGChoices FOUNTAIN_STREAM(wxArrayString(2, FOUNTAIN_STREAM_VALUES));

DmxFountainPropertyAdapter::DmxFountainPropertyAdapter(Model& model)
    : DmxEmitterPropertyAdapter(model), _fountain(static_cast<DmxFountain&>(model)) {}

void DmxFountainPropertyAdapter::AddChannelProperties(wxPropertyGridInterface* grid) {
    wxPGProperty* p = grid->Append(new wxBoolProperty("Valve Channel", "FountainValve", _fountain.HasValve()));
    p->SetEditor("CheckBox");
    p->SetHelpString("An on/off channel per nozzle. 128 and above opens the valve.");

    grid->Append(new wxEnumProperty("Lights", "FountainColor", FOUNTAIN_COLOR, static_cast<int>(_fountain.GetColorMode())));
}

void DmxFountainPropertyAdapter::AddLookProperties(wxPropertyGridInterface* grid) {
    wxPGProperty* p = grid->Append(new wxEnumProperty("Stream", "FountainStream", FOUNTAIN_STREAM, static_cast<int>(_fountain.GetStreamStyle())));
    p->SetHelpString("Spray: a jet of separate drops. Laminar: one smooth, unbroken rod of water, like leaping-jet nozzles.");
    p = grid->Append(new wxBoolProperty("Splash", "FountainSplash", _fountain.HasSplash()));
    p->SetEditor("CheckBox");
    p->SetHelpString("Water landing back at the nozzles' height splashes up and spreads in rings of foam, and water falling onto a rising jet bursts into spray. "
                     "Turn off when the water lands somewhere else.");
    if (_fountain.GetArrangement() == DmxEmitter::Arrangement::RingCenter && _fountain.GetNumHeads() > 1) {
        p = grid->Append(new wxFloatProperty("Center Max Height (m)", "FountainCenterHeight", _fountain.GetCenterMaxHeight()));
        p->SetAttribute("Min", 0.0);
        p->SetAttribute("Max", 200.0);
        p->SetAttribute("Precision", 1);
        p->SetAttribute("Step", 0.5);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("Full height of the middle nozzle. 0 uses Max Height.");
    }
    p = grid->Append(new wxUIntProperty("Pump Fall (ms)", "FountainFallResponse", _fountain.GetFallResponseMs()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 30000);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("Time for a pump to drop from Max Height to off. 0: at once, as water leaving a slowing pump does. Pump Response is the time to rise.");
    p = grid->Append(new wxUIntProperty("Instant Rise (%)", "FountainInstantRise", (long)std::lround(_fountain.GetInstantRise() * 100.0f)));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 100);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("Share of Max Height a jet reaches the moment its pump speeds up, before the rest of the rise. Small pumps jump most of the way at once.");
    p = grid->Append(new wxUIntProperty("Pump Delay (ms)", "FountainPumpDelay", _fountain.GetPumpDelayMs()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 5000);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("Time from a new value to water leaving the nozzle at the new speed.");
}

void DmxFountainPropertyAdapter::AddCheckProperties(wxPropertyGridInterface* grid) {
    if (!_fountain.HasValve()) {
        wxPGProperty* p = grid->Append(new wxUIntProperty("Min Pump Restart (s)", "FountainMinPumpRestart", _fountain.GetMinPumpRestartS()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 600);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("Check Sequence warns when a pump is started again sooner than this after it stopped. Pump makers ask for at least about 10 s off between starts. 0 turns the check off.");
        return;
    }
    wxPGProperty* p = grid->Append(new wxUIntProperty("Min Valve Cycle (ms)", "FountainMinValveCycle", _fountain.GetMinValveCycleMs()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 10000);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("Check Sequence warns when a valve opens again sooner than this after it last opened. Fast fountain valves manage about 100 ms; irrigation (pilot-operated) valves need 1000-2000 ms. 0 turns the check off.");
}

int DmxFountainPropertyAdapter::OnTypePropertyChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) {
    const wxString name = event.GetPropertyName();
    if (name == "FountainValve") {
        _fountain.SetHasValve(event.GetPropertyValue().GetBool());
        ChannelMapChanged("DmxFountainPropertyAdapter::FountainValve");
        return 0;
    } else if (name == "FountainMinPumpRestart") {
        _fountain.SetMinPumpRestartS((int)event.GetPropertyValue().GetLong());
        CheckLimitChanged("DmxFountainPropertyAdapter::FountainMinPumpRestart");
        return 0;
    } else if (name == "FountainMinValveCycle") {
        _fountain.SetMinValveCycleMs((int)event.GetPropertyValue().GetLong());
        CheckLimitChanged("DmxFountainPropertyAdapter::FountainMinValveCycle");
        return 0;
    } else if (name == "FountainStream") {
        _fountain.SetStreamStyle(static_cast<DmxFountain::StreamStyle>(event.GetPropertyValue().GetLong()));
        LookChanged("DmxFountainPropertyAdapter::FountainStream");
        return 0;
    } else if (name == "FountainSplash") {
        _fountain.SetSplash(event.GetPropertyValue().GetBool());
        LookChanged("DmxFountainPropertyAdapter::FountainSplash");
        return 0;
    } else if (name == "FountainCenterHeight") {
        _fountain.SetCenterMaxHeight((float)event.GetPropertyValue().GetDouble());
        LookChanged("DmxFountainPropertyAdapter::FountainCenterHeight");
        return 0;
    } else if (name == "FountainFallResponse") {
        _fountain.SetFallResponseMs((int)event.GetPropertyValue().GetLong());
        LookChanged("DmxFountainPropertyAdapter::FountainFallResponse");
        return 0;
    } else if (name == "FountainInstantRise") {
        _fountain.SetInstantRise((float)event.GetPropertyValue().GetLong() / 100.0f);
        LookChanged("DmxFountainPropertyAdapter::FountainInstantRise");
        return 0;
    } else if (name == "FountainPumpDelay") {
        _fountain.SetPumpDelayMs((int)event.GetPropertyValue().GetLong());
        LookChanged("DmxFountainPropertyAdapter::FountainPumpDelay");
        return 0;
    } else if (name == "FountainColor") {
        _fountain.SetColorMode(static_cast<DmxFountain::ColorMode>(event.GetPropertyValue().GetLong()));
        ChannelMapChanged("DmxFountainPropertyAdapter::FountainColor");
        return 0;
    }
    return -1;
}
