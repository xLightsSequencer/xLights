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

#include "DmxEmitterPropertyAdapter.h"
#include "../helpers/DmxAbilityPropertyHelpers.h"
#include "models/DMX/DmxEmitter.h"
#include "models/OutputModelManager.h"

static const char* EMITTER_ARRANGEMENT_VALUES[] = { "Line", "Ring", "Ring With Center", "Square", "Grid" };
static wxPGChoices EMITTER_ARRANGEMENT(wxArrayString(5, EMITTER_ARRANGEMENT_VALUES));

static const char* EMITTER_AIM_VALUES[] = { "Same", "Outward", "Inward", "Alternate" };
static wxPGChoices EMITTER_AIM(wxArrayString(4, EMITTER_AIM_VALUES));

DmxEmitterPropertyAdapter::DmxEmitterPropertyAdapter(Model& model)
    : DmxPropertyAdapter(model), _emitter(static_cast<DmxEmitter&>(model)) {}

void DmxEmitterPropertyAdapter::AddTypeProperties(wxPropertyGridInterface* grid, OutputManager* outputManager) {
    const wxString head = _emitter.GetHeadLabel();
    wxPGProperty* p = grid->Append(new wxUIntProperty("# " + head + "s", "EmitterHeads", _emitter.GetNumHeads()));
    p->SetAttribute("Min", 1);
    p->SetAttribute("Max", DmxEmitter::kMaxHeads);
    p->SetEditor("SpinCtrl");

    p = grid->Append(new wxEnumProperty("Arrangement", "EmitterArrangement", EMITTER_ARRANGEMENT, static_cast<int>(_emitter.GetArrangement())));
    p->SetHelpString("Where the " + head.Lower() + "s stand. Ring With Center puts the last one in the middle. Square goes round the edge from the middle of the front. "
                     "Grid fills rows from front to back.");
    p = grid->Append(new wxBoolProperty("Reverse Numbering", "EmitterReverseNumbering", _emitter.GetReverseNumbering()));
    p->SetEditor("CheckBox");
    p->SetHelpString("Rings and squares number clockwise seen from above, lines and grids left to right. On numbers them the other way.");
    p = grid->Append(new wxBoolProperty("Draw Pool", "EmitterPool", _emitter.GetDrawPool()));
    p->SetEditor("CheckBox");
    p->SetHelpString("Draw the basin's water surface under the " + head.Lower() + "s.");

    // On/off heads (a CO2 valve, a flame unit's fire switch) have no height
    // channel to make 16 bit or shape.
    const bool hasHeight = _emitter.GetRoleChannel(0, DmxEmitter::ChannelRole::Height) >= 0;
    if (hasHeight) {
        p = grid->Append(new wxBoolProperty("16 Bit Height", "EmitterHeight16Bit", _emitter.IsHeight16Bit()));
        p->SetEditor("CheckBox");
    }

    AddChannelProperties(grid);

    if (_emitter.SupportsFan()) {
        p = grid->Append(new wxBoolProperty("Fan Channel", "EmitterFan", _emitter.GetHasFanSetting()));
        p->SetEditor("CheckBox");
        p->SetHelpString("A fan speed channel per " + head.Lower() + ", after Output. Off for machines whose fan runs with the output on one channel.");
        if (_emitter.HasFanChannel()) {
            wxPGChoices modes;
            modes.Add("Held On All Sequence");
            modes.Add("Follows Output");
            modes.Add("DMX Effect Only");
            p = grid->Append(new wxEnumProperty("Fan Mode", "EmitterFanMode", modes, static_cast<int>(_emitter.GetFanMode())));
            p->SetHelpString("How pixel effects (Per Head and groups) drive the fan. Held: at Fan Level in every frame of every sequence. "
                             "Follows Output: at Fan Level while the " + head.Lower() + "'s output is on. DMX Effect Only: only the DMX effect sets it.");
            p = grid->Append(new wxUIntProperty("Fan Level", "EmitterFanLevel", _emitter.GetFanLevel()));
            p->SetAttribute("Min", 0);
            p->SetAttribute("Max", 255);
            p->SetEditor("SpinCtrl");
            p->SetHelpString("The fan value pixel effects write (Held, Follows Output).");
        }
    }

    if (_emitter.IsFireMachine()) {
        p = grid->Append(new wxBoolProperty("Allow Pixel Effects To Fire", "EmitterAllowPixelFire", _emitter.GetAllowPixelFire()));
        p->SetEditor("CheckBox");
        p->SetHelpString("Off: only the DMX and SFX effects fire this machine. On: any lit pixel from an effect on the model (Per Head) "
                         "or on a group it is in fires it, so a whole-house effect can set it off.");
        if (_emitter.HasArmChannel()) {
            const wxString arm = _emitter.GetArmLabel();
            wxPGChoices modes;
            modes.Add("Held On All Sequence");
            modes.Add("Follows Fire");
            modes.Add("DMX Effect Only");
            p = grid->Append(new wxEnumProperty(arm + " Mode", "EmitterArmMode", modes, static_cast<int>(_emitter.GetArmMode())));
            p->SetHelpString("Held: the " + arm.Lower() + " channel is on in every frame of every sequence, so the machine keeps its pressure "
                             "or heat between shots. Follows Fire: on only while a pixel effect fires the " + head.Lower() +
                             ". DMX Effect Only: only the DMX effect sets it.");
            wxPGChoices layouts;
            layouts.Add("One Per " + head);
            layouts.Add("Shared, Before the " + head + "s");
            layouts.Add("Shared, After the " + head + "s");
            layouts.Add("Shared, At Its Own Address");
            p = grid->Append(new wxEnumProperty(arm + " Channel Position", "EmitterArmLayout", layouts, static_cast<int>(_emitter.GetArmLayout())));
            p->SetHelpString("Shared: one " + arm.Lower() + " channel for every " + head.Lower() + ", for units with several outputs and a single " +
                             arm.Lower() + " channel. At its own address: the shared channel is somewhere else, such as a separate safety box, "
                             "and isn't one of this model's channels. A shared channel is always held.");
            if (_emitter.GetArmLayout() == DmxEmitter::ArmLayout::AtAddress) {
                p = grid->Append(new wxStringProperty(arm + " Address", "EmitterArmAddress", _emitter.GetArmAddress()));
                p->SetHelpString("The " + arm.Lower() + " channel, written like a start channel: 1201, #2:17 (universe 2, channel 17), "
                                 ">Controller:5 or @Model:1. xLights writes the " + arm.Lower() + " value there in every frame.");
            }
        }
    }

    p = grid->Append(new wxBoolProperty("Pan Channel", "EmitterPanChannel", _emitter.HasPanChannel()));
    p->SetEditor("CheckBox");
    p->SetHelpString("A channel per " + head.Lower() + " that turns it about the vertical. 128 is the fixed aim.");
    p = grid->Append(new wxBoolProperty("Tilt Channel", "EmitterTiltChannel", _emitter.HasTiltChannel()));
    p->SetEditor("CheckBox");
    p->SetHelpString("A channel per " + head.Lower() + " that leans it away from its fixed tilt. 128 is the fixed aim. Tilt alone is a swing nozzle.");

    wxPGChoices layouts;
    layouts.Add("Per " + head);
    layouts.Add("Grouped by Function");
    p = grid->Append(new wxEnumProperty("Channel Layout", "EmitterChannelLayout", layouts, static_cast<int>(_emitter.GetChannelLayout())));
    p->SetHelpString("Per " + head + ": each " + head.Lower() + "'s channels together. Grouped: every " + head.Lower() + "'s height, then every " + head.Lower() + "'s next function, and so on.");

    p = grid->Append(new wxUIntProperty("# Channels", "EmitterChannels", _emitter.ComputeChannelCount()));
    p->Enable(false);

    p = grid->Append(new wxFloatProperty(MaxHeightLabel(), "EmitterMaxHeight", _emitter.GetMaxHeight()));
    p->SetAttribute("Min", 0.1);
    p->SetAttribute("Max", 200.0);
    p->SetAttribute("Precision", 1);
    p->SetAttribute("Step", 0.5);
    p->SetEditor("SpinCtrl");
    p->SetHelpString(MaxHeightHelp());

    if (hasHeight) {
        p = grid->Append(new wxFloatProperty("Height Curve", "EmitterHeightGamma", _emitter.GetHeightGamma()));
        p->SetAttribute("Min", 0.1);
        p->SetAttribute("Max", 5.0);
        p->SetAttribute("Precision", 2);
        p->SetAttribute("Step", 0.1);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("Height = (value / max) ^ curve. 1 is linear; a pump on a VFD is closer to 2.");
        p = grid->Append(new wxUIntProperty("Start Value", "EmitterHeightStart", _emitter.GetHeightStart()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 254);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("The DMX value where water (or output) first appears; below it the pump only ticks over. "
                         "Pixel effects write from here up, so the dimmest lit pixel gives the lowest real jet.");
        p = grid->Append(new wxUIntProperty("Max Value", "EmitterHeightMax", _emitter.GetHeightMax()));
        p->SetAttribute("Min", 1);
        p->SetAttribute("Max", 255);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("The DMX value that gives the Max Height. Lower it on a stronger pump so pumps that differ "
                         "reach the same heights. 16 bit channels scale both values.");
    }

    p = grid->Append(new wxUIntProperty(ResponseLabel(), "EmitterResponse", _emitter.GetResponseMs()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 30000);
    p->SetEditor("SpinCtrl");
    p->SetHelpString(ResponseHelp());

    p = grid->Append(new wxFloatProperty("Spray Angle", "EmitterSprayAngle", _emitter.GetSprayAngle()));
    p->SetAttribute("Min", 0.0);
    p->SetAttribute("Max", 90.0);
    p->SetAttribute("Precision", 1);
    p->SetAttribute("Step", 0.5);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("Full width of the spray cone in degrees.");

    p = grid->Append(new wxFloatProperty("Fixed Tilt", "EmitterFixedTilt", _emitter.GetFixedTilt()));
    p->SetAttribute("Min", -85.0);
    p->SetAttribute("Max", 85.0);
    p->SetAttribute("Precision", 1);
    p->SetAttribute("Step", 1.0);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("Degrees each " + head.Lower() + " leans from vertical. Leaning jets fly lower and further, e.g. jets that leap from one basin to the next.");

    p = grid->Append(new wxFloatProperty("Fixed Pan", "EmitterFixedPan", _emitter.GetFixedPan()));
    p->SetAttribute("Min", -360.0);
    p->SetAttribute("Max", 360.0);
    p->SetAttribute("Precision", 1);
    p->SetAttribute("Step", 5.0);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("Direction of the lean in degrees: 0 is to the right, 90 toward the front.");

    p = grid->Append(new wxEnumProperty("Aim Pattern", "EmitterAimPattern", EMITTER_AIM, static_cast<int>(_emitter.GetAimPattern())));
    p->SetHelpString("Same: every " + head.Lower() + " leans the same way. Outward/Inward: away from or toward the middle of the line or ring. Alternate: every other one turned around.");

    if (_emitter.HasPanChannel()) {
        p = grid->Append(new wxFloatProperty("Pan Range", "EmitterPanRange", _emitter.GetPanRange()));
        p->SetAttribute("Min", 0.0);
        p->SetAttribute("Max", 720.0);
        p->SetAttribute("Precision", 0);
        p->SetAttribute("Step", 5.0);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("Degrees the pan channel covers from 0 to 255, centred on the fixed aim.");
    }
    if (_emitter.HasTiltChannel()) {
        p = grid->Append(new wxFloatProperty("Tilt Range", "EmitterTiltRange", _emitter.GetTiltRange()));
        p->SetAttribute("Min", 0.0);
        p->SetAttribute("Max", 170.0);
        p->SetAttribute("Precision", 0);
        p->SetAttribute("Step", 5.0);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("Degrees the tilt channel covers from 0 to 255, centred on the fixed tilt.");
    }
    if (_emitter.HasPanChannel() || _emitter.HasTiltChannel()) {
        p = grid->Append(new wxUIntProperty("Motion Response (ms)", "EmitterMotionResponse", _emitter.GetMotionResponseMs()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 30000);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("Time for the " + head.Lower() + " to move across its whole pan or tilt range.");
    }

    if (_emitter.UsesDropHeight()) {
        p = grid->Append(new wxFloatProperty("Drop Height (m)", "EmitterDropHeight", _emitter.GetDropHeight()));
        p->SetAttribute("Min", 0.0);
        p->SetAttribute("Max", 100.0);
        p->SetAttribute("Precision", 1);
        p->SetAttribute("Step", 0.5);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("How far below the machine the ground is; what it throws falls this far before it lands.");
    }

    AddLookProperties(grid);
    if (_emitter.HasFanChannel()) {
        p = grid->Append(new wxUIntProperty("Min Fan", "EmitterFanMin", _emitter.GetFanMin()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 255);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("Check Sequence warns when the output runs with the fan below this.");
    }
    AddCheckProperties(grid);

    if (_emitter.HasPresetAbility()) {
        DmxAbilityPropertyHelpers::AddPresetProperties(grid, *_emitter.GetPresetAbility(), _emitter.GetDmxChannelCount());
    }
}

void DmxEmitterPropertyAdapter::ChannelMapChanged(const char* reason) {
    _emitter.IncrementChangeCount();
    _emitter.UpdateChannelCount(_emitter.ComputeChannelCount(), true);
    _emitter.AddASAPWork(OutputModelManager::WORK_UPDATE_PROPERTYGRID |
                         OutputModelManager::WORK_RELOAD_PROPERTYGRID, reason);
}

void DmxEmitterPropertyAdapter::LookChanged(const char* reason) {
    _emitter.IncrementChangeCount();
    _emitter.AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, reason);
}

void DmxEmitterPropertyAdapter::CheckLimitChanged(const char* reason) {
    _emitter.IncrementChangeCount();
    _emitter.AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, reason);
}

int DmxEmitterPropertyAdapter::OnPropertyGridChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) {
    const wxString name = event.GetPropertyName();
    if (name == "EmitterAllowPixelFire") {
        _emitter.SetAllowPixelFire(event.GetPropertyValue().GetBool());
        ChannelMapChanged("DmxEmitterPropertyAdapter::EmitterAllowPixelFire");
        return 0;
    } else if (name == "EmitterArmMode") {
        _emitter.SetArmMode(static_cast<DmxEmitter::ArmMode>(event.GetPropertyValue().GetLong()));
        ChannelMapChanged("DmxEmitterPropertyAdapter::EmitterArmMode");
        return 0;
    } else if (name == "EmitterArmAddress") {
        _emitter.SetArmAddress(event.GetPropertyValue().GetString().ToStdString());
        ChannelMapChanged("DmxEmitterPropertyAdapter::EmitterArmAddress");
        return 0;
    } else if (name == "EmitterArmLayout") {
        _emitter.SetArmLayout(static_cast<DmxEmitter::ArmLayout>(event.GetPropertyValue().GetLong()));
        ChannelMapChanged("DmxEmitterPropertyAdapter::EmitterArmLayout");
        return 0;
    } else if (name == "EmitterFan") {
        _emitter.SetHasFanChannel(event.GetPropertyValue().GetBool());
        ChannelMapChanged("DmxEmitterPropertyAdapter::EmitterFan");
        return 0;
    } else if (name == "EmitterFanMode") {
        _emitter.SetFanMode(static_cast<DmxEmitter::FanMode>(event.GetPropertyValue().GetLong()));
        ChannelMapChanged("DmxEmitterPropertyAdapter::EmitterFanMode");
        return 0;
    } else if (name == "EmitterFanLevel") {
        _emitter.SetFanLevel((int)event.GetPropertyValue().GetLong());
        ChannelMapChanged("DmxEmitterPropertyAdapter::EmitterFanLevel");
        return 0;
    } else if (name == "EmitterFanMin") {
        _emitter.SetFanMin((int)event.GetPropertyValue().GetLong());
        CheckLimitChanged("DmxEmitterPropertyAdapter::EmitterFanMin");
        return 0;
    } else if (name == "EmitterDropHeight") {
        _emitter.SetDropHeight((float)event.GetPropertyValue().GetDouble());
        LookChanged("DmxEmitterPropertyAdapter::EmitterDropHeight");
        return 0;
    } else if (name == "EmitterHeads") {
        _emitter.SetNumHeads((int)event.GetPropertyValue().GetLong());
        ChannelMapChanged("DmxEmitterPropertyAdapter::EmitterHeads");
        return 0;
    } else if (name == "EmitterHeight16Bit") {
        _emitter.SetHeight16Bit(event.GetPropertyValue().GetBool());
        ChannelMapChanged("DmxEmitterPropertyAdapter::EmitterHeight16Bit");
        return 0;
    } else if (name == "EmitterChannelLayout") {
        _emitter.SetChannelLayout(static_cast<DmxEmitter::ChannelLayout>(event.GetPropertyValue().GetLong()));
        ChannelMapChanged("DmxEmitterPropertyAdapter::EmitterChannelLayout");
        return 0;
    } else if (name == "EmitterArrangement") {
        _emitter.SetArrangement(static_cast<DmxEmitter::Arrangement>(event.GetPropertyValue().GetLong()));
        _emitter.IncrementChangeCount();
        _emitter.AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE | OutputModelManager::WORK_RELOAD_PROPERTYGRID,
                             "DmxEmitterPropertyAdapter::EmitterArrangement");
        return 0;
    } else if (name == "EmitterReverseNumbering") {
        _emitter.SetReverseNumbering(event.GetPropertyValue().GetBool());
        LookChanged("DmxEmitterPropertyAdapter::EmitterReverseNumbering");
        return 0;
    } else if (name == "EmitterPool") {
        _emitter.SetDrawPool(event.GetPropertyValue().GetBool());
        LookChanged("DmxEmitterPropertyAdapter::EmitterPool");
        return 0;
    } else if (name == "EmitterMaxHeight") {
        _emitter.SetMaxHeight((float)event.GetPropertyValue().GetDouble());
        LookChanged("DmxEmitterPropertyAdapter::EmitterMaxHeight");
        return 0;
    } else if (name == "EmitterHeightGamma") {
        _emitter.SetHeightGamma((float)event.GetPropertyValue().GetDouble());
        LookChanged("DmxEmitterPropertyAdapter::EmitterHeightGamma");
        return 0;
    } else if (name == "EmitterHeightStart") {
        _emitter.SetHeightStart((int)event.GetPropertyValue().GetLong());
        ChannelMapChanged("DmxEmitterPropertyAdapter::EmitterHeightStart");
        return 0;
    } else if (name == "EmitterHeightMax") {
        _emitter.SetHeightMax((int)event.GetPropertyValue().GetLong());
        ChannelMapChanged("DmxEmitterPropertyAdapter::EmitterHeightMax");
        return 0;
    } else if (name == "EmitterResponse") {
        _emitter.SetResponseMs((int)event.GetPropertyValue().GetLong());
        LookChanged("DmxEmitterPropertyAdapter::EmitterResponse");
        return 0;
    } else if (name == "EmitterSprayAngle") {
        _emitter.SetSprayAngle((float)event.GetPropertyValue().GetDouble());
        LookChanged("DmxEmitterPropertyAdapter::EmitterSprayAngle");
        return 0;
    } else if (name == "EmitterPanChannel") {
        _emitter.SetHasPanChannel(event.GetPropertyValue().GetBool());
        ChannelMapChanged("DmxEmitterPropertyAdapter::EmitterPanChannel");
        return 0;
    } else if (name == "EmitterTiltChannel") {
        _emitter.SetHasTiltChannel(event.GetPropertyValue().GetBool());
        ChannelMapChanged("DmxEmitterPropertyAdapter::EmitterTiltChannel");
        return 0;
    } else if (name == "EmitterFixedTilt") {
        _emitter.SetFixedTilt((float)event.GetPropertyValue().GetDouble());
        LookChanged("DmxEmitterPropertyAdapter::EmitterFixedTilt");
        return 0;
    } else if (name == "EmitterFixedPan") {
        _emitter.SetFixedPan((float)event.GetPropertyValue().GetDouble());
        LookChanged("DmxEmitterPropertyAdapter::EmitterFixedPan");
        return 0;
    } else if (name == "EmitterAimPattern") {
        _emitter.SetAimPattern(static_cast<DmxEmitter::AimPattern>(event.GetPropertyValue().GetLong()));
        LookChanged("DmxEmitterPropertyAdapter::EmitterAimPattern");
        return 0;
    } else if (name == "EmitterPanRange") {
        _emitter.SetPanRange((float)event.GetPropertyValue().GetDouble());
        LookChanged("DmxEmitterPropertyAdapter::EmitterPanRange");
        return 0;
    } else if (name == "EmitterTiltRange") {
        _emitter.SetTiltRange((float)event.GetPropertyValue().GetDouble());
        LookChanged("DmxEmitterPropertyAdapter::EmitterTiltRange");
        return 0;
    } else if (name == "EmitterMotionResponse") {
        _emitter.SetMotionResponseMs((int)event.GetPropertyValue().GetLong());
        LookChanged("DmxEmitterPropertyAdapter::EmitterMotionResponse");
        return 0;
    }

    if (OnTypePropertyChange(grid, event) == 0) {
        return 0;
    }

    if (_emitter.HasPresetAbility() && DmxAbilityPropertyHelpers::OnPresetPropertyGridChange(grid, event, *_emitter.GetPresetAbility(), _emitter.GetDmxChannelCount(), &_emitter) == 0) {
        _emitter.IncrementChangeCount();
        return 0;
    }

    return ModelPropertyAdapter::OnPropertyGridChange(grid, event);
}
