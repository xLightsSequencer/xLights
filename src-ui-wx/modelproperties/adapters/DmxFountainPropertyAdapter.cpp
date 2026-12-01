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
    p->SetHelpString("Water landing back at the nozzles' height splashes up and spreads in rings of foam. Turn off when the water lands somewhere else.");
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
    } else if (name == "FountainColor") {
        _fountain.SetColorMode(static_cast<DmxFountain::ColorMode>(event.GetPropertyValue().GetLong()));
        ChannelMapChanged("DmxFountainPropertyAdapter::FountainColor");
        return 0;
    }
    return -1;
}
