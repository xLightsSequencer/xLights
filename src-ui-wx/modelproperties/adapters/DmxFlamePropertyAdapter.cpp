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
#include "models/OutputModelManager.h"

static const char* FLAME_FIRE_MODE_VALUES[] = { "On/Off", "Variable Height" };
static wxPGChoices FLAME_FIRE_MODE(wxArrayString(2, FLAME_FIRE_MODE_VALUES));

static const char* FLAME_STYLE_VALUES[] = { "Projector", "Poofer" };
static wxPGChoices FLAME_STYLE(wxArrayString(2, FLAME_STYLE_VALUES));

DmxFlamePropertyAdapter::DmxFlamePropertyAdapter(Model& model)
    : DmxEmitterPropertyAdapter(model), _flame(static_cast<DmxFlame&>(model)) {}

void DmxFlamePropertyAdapter::AddChannelProperties(wxPropertyGridInterface* grid) {
    wxPGProperty* p = grid->Append(new wxEnumProperty("Fire Mode", "FlameFireMode", FLAME_FIRE_MODE, static_cast<int>(_flame.GetFireMode())));
    p->SetHelpString("On/Off: 128 and above fires a full-height flame. Variable Height: the value sets the flame height.");

    p = grid->Append(new wxBoolProperty("Safety Channel", "FlameSafety", _flame.HasSafety()));
    p->SetEditor("CheckBox");
    p->SetHelpString("A channel (per head, or shared) that must hold a value inside the safety window before the unit fires.");
    if (_flame.HasSafety()) {
        p = grid->Append(new wxUIntProperty("Safety Window Min", "FlameSafetyMin", _flame.GetSafetyMin()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 255);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("The lowest safety value that arms the unit. Check the unit's manual: makers differ (e.g. 102-153, 153-204, 50-200, 128-255).");
        p = grid->Append(new wxUIntProperty("Safety Window Max", "FlameSafetyMax", _flame.GetSafetyMax()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 255);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("The highest safety value that arms the unit. On many units a value above the window (often 255) is an emergency stop.");
        p = grid->Append(new wxUIntProperty("Safety On Value", "FlameSafetyOn", _flame.GetSafetyOn()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 255);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("The value written to the safety channel while it is on (held, or while a head fires). Kept inside the safety window.");
    }
}

void DmxFlamePropertyAdapter::AddLookProperties(wxPropertyGridInterface* grid) {
    wxPGProperty* p = grid->Append(new wxEnumProperty("Flame Style", "FlameStyle", FLAME_STYLE, static_cast<int>(_flame.GetFlameStyle())));
    p->SetHelpString("Projector: a column of flame that dies away when the fire stops. Poofer: each burst rolls off as a fireball that floats up and burns out.");
    if (_flame.GetFlameStyle() == DmxFlame::FlameStyle::Poofer) {
        p = grid->Append(new wxFloatProperty("Burn-Off Time (s)", "FlameBurnOff", _flame.GetBurnOffS()));
        p->SetAttribute("Min", 0.2);
        p->SetAttribute("Max", 5.0);
        p->SetAttribute("Precision", 2);
        p->SetAttribute("Step", 0.1);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("How long a released fireball burns as it rises.");
        p = grid->Append(new wxFloatProperty("Rise Speed (m/s)", "FlameRise", _flame.GetRiseSpeed()));
        p->SetAttribute("Min", 0.0);
        p->SetAttribute("Max", 10.0);
        p->SetAttribute("Precision", 1);
        p->SetAttribute("Step", 0.5);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("How fast a fireball starts floating up; it slows as it cools.");
    }
}

void DmxFlamePropertyAdapter::AddCheckProperties(wxPropertyGridInterface* grid) {
    wxPGProperty* p = grid->Append(new wxFloatProperty("Max Burn (s)", "FlameMaxBurn", _flame.GetMaxBurnS()));
    p->SetAttribute("Min", 0.0);
    p->SetAttribute("Max", 600.0);
    p->SetAttribute("Precision", 1);
    p->SetAttribute("Step", 0.5);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("Check Sequence warns about a single burn longer than this. 0 turns the check off.");
    p = grid->Append(new wxUIntProperty("Max Duty (%)", "FlameMaxDuty", _flame.GetMaxDutyPct()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 100);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("Check Sequence warns when a head burns more than this share of any minute. 0 or 100 turns the check off.");
    if (_flame.GetNumHeads() > 1) {
        p = grid->Append(new wxFloatProperty("Max Burn, All Heads (s)", "FlameMaxBurnAll", _flame.GetMaxBurnAllS()));
        p->SetAttribute("Min", 0.0);
        p->SetAttribute("Max", 600.0);
        p->SetAttribute("Precision", 1);
        p->SetAttribute("Step", 0.5);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("Check Sequence warns when every head burns at once for longer than this; units with several outputs often allow much less then. 0 turns the check off.");
    }
    p = grid->Append(new wxBoolProperty("Require Safety", "FlameRequireSafety", _flame.GetRequireSafety()));
    p->SetEditor("CheckBox");
    p->SetHelpString("Check Sequence warns when a flame model with no safety channel fires. Turn off for a unit that has no safety channel.");
}

int DmxFlamePropertyAdapter::OnTypePropertyChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) {
    const wxString name = event.GetPropertyName();
    if (name == "FlameFireMode") {
        _flame.SetFireMode(static_cast<DmxFlame::FireMode>(event.GetPropertyValue().GetLong()));
        ChannelMapChanged("DmxFlamePropertyAdapter::FlameFireMode");
        return 0;
    } else if (name == "FlameStyle") {
        _flame.SetFlameStyle(static_cast<DmxFlame::FlameStyle>(event.GetPropertyValue().GetLong()));
        _flame.IncrementChangeCount();
        _flame.AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE | OutputModelManager::WORK_RELOAD_PROPERTYGRID, "DmxFlamePropertyAdapter::FlameStyle");
        return 0;
    } else if (name == "FlameBurnOff") {
        _flame.SetBurnOffS((float)event.GetPropertyValue().GetDouble());
        LookChanged("DmxFlamePropertyAdapter::FlameBurnOff");
        return 0;
    } else if (name == "FlameRise") {
        _flame.SetRiseSpeed((float)event.GetPropertyValue().GetDouble());
        LookChanged("DmxFlamePropertyAdapter::FlameRise");
        return 0;
    } else if (name == "FlameMaxBurn") {
        _flame.SetMaxBurnS((float)event.GetPropertyValue().GetDouble());
        CheckLimitChanged("DmxFlamePropertyAdapter::FlameMaxBurn");
        return 0;
    } else if (name == "FlameMaxBurnAll") {
        _flame.SetMaxBurnAllS((float)event.GetPropertyValue().GetDouble());
        CheckLimitChanged("DmxFlamePropertyAdapter::FlameMaxBurnAll");
        return 0;
    } else if (name == "FlameMaxDuty") {
        _flame.SetMaxDutyPct((int)event.GetPropertyValue().GetLong());
        CheckLimitChanged("DmxFlamePropertyAdapter::FlameMaxDuty");
        return 0;
    } else if (name == "FlameRequireSafety") {
        _flame.SetRequireSafety(event.GetPropertyValue().GetBool());
        CheckLimitChanged("DmxFlamePropertyAdapter::FlameRequireSafety");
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
    } else if (name == "FlameSafetyOn") {
        _flame.SetSafetyOn((int)event.GetPropertyValue().GetLong());
        ChannelMapChanged("DmxFlamePropertyAdapter::FlameSafetyOn");
        return 0;
    }
    return -1;
}
