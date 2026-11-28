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

#include "DmxFlamePropertyAdapter.h"
#include "models/DMX/DmxFlame.h"

static const char* FLAME_FIRE_MODE_VALUES[] = { "On/Off", "Variable Height" };
static wxPGChoices FLAME_FIRE_MODE(wxArrayString(2, FLAME_FIRE_MODE_VALUES));

DmxFlamePropertyAdapter::DmxFlamePropertyAdapter(Model& model)
    : DmxEmitterPropertyAdapter(model), _flame(static_cast<DmxFlame&>(model)) {}

void DmxFlamePropertyAdapter::AddChannelProperties(wxPropertyGridInterface* grid) {
    wxPGProperty* p = grid->Append(new wxEnumProperty("Fire Mode", "FlameFireMode", FLAME_FIRE_MODE, static_cast<int>(_flame.GetFireMode())));
    p->SetHelpString("On/Off: 128 and above fires a full-height flame. Variable Height: the value sets the flame height.");

    p = grid->Append(new wxBoolProperty("Safety Channel", "FlameSafety", _flame.HasSafety()));
    p->SetEditor("CheckBox");
    p->SetHelpString("A channel per head that must hold a value inside the safety window before the unit fires.");
    if (_flame.HasSafety()) {
        p = grid->Append(new wxUIntProperty("Safety Window Min", "FlameSafetyMin", _flame.GetSafetyMin()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 255);
        p->SetEditor("SpinCtrl");
        p = grid->Append(new wxUIntProperty("Safety Window Max", "FlameSafetyMax", _flame.GetSafetyMax()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 255);
        p->SetEditor("SpinCtrl");
    }
}

int DmxFlamePropertyAdapter::OnTypePropertyChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) {
    const wxString name = event.GetPropertyName();
    if (name == "FlameFireMode") {
        _flame.SetFireMode(static_cast<DmxFlame::FireMode>(event.GetPropertyValue().GetLong()));
        ChannelMapChanged("DmxFlamePropertyAdapter::FlameFireMode");
        return 0;
    } else if (name == "FlameSafety") {
        _flame.SetHasSafety(event.GetPropertyValue().GetBool());
        ChannelMapChanged("DmxFlamePropertyAdapter::FlameSafety");
        return 0;
    } else if (name == "FlameSafetyMin") {
        _flame.SetSafetyMin((int)event.GetPropertyValue().GetLong());
        ChannelMapChanged("DmxFlamePropertyAdapter::FlameSafetyMin");
        return 0;
    } else if (name == "FlameSafetyMax") {
        _flame.SetSafetyMax((int)event.GetPropertyValue().GetLong());
        ChannelMapChanged("DmxFlamePropertyAdapter::FlameSafetyMax");
        return 0;
    }
    return -1;
}
