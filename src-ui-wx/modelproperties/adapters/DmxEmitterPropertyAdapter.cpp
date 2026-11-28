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

static const char* EMITTER_ARRANGEMENT_VALUES[] = { "Line", "Ring" };
static wxPGChoices EMITTER_ARRANGEMENT(wxArrayString(2, EMITTER_ARRANGEMENT_VALUES));

DmxEmitterPropertyAdapter::DmxEmitterPropertyAdapter(Model& model)
    : DmxPropertyAdapter(model), _emitter(static_cast<DmxEmitter&>(model)) {}

void DmxEmitterPropertyAdapter::AddTypeProperties(wxPropertyGridInterface* grid, OutputManager* outputManager) {
    const wxString head = _emitter.GetHeadLabel();
    wxPGProperty* p = grid->Append(new wxUIntProperty("# " + head + "s", "EmitterHeads", _emitter.GetNumHeads()));
    p->SetAttribute("Min", 1);
    p->SetAttribute("Max", DmxEmitter::kMaxHeads);
    p->SetEditor("SpinCtrl");

    grid->Append(new wxEnumProperty("Arrangement", "EmitterArrangement", EMITTER_ARRANGEMENT, static_cast<int>(_emitter.GetArrangement())));

    p = grid->Append(new wxBoolProperty("16 Bit Height", "EmitterHeight16Bit", _emitter.IsHeight16Bit()));
    p->SetEditor("CheckBox");

    AddChannelProperties(grid);

    wxPGChoices layouts;
    layouts.Add("Per " + head);
    layouts.Add("Grouped by Function");
    p = grid->Append(new wxEnumProperty("Channel Layout", "EmitterChannelLayout", layouts, static_cast<int>(_emitter.GetChannelLayout())));
    p->SetHelpString("Per " + head + ": each " + head.Lower() + "'s channels together. Grouped: every " + head.Lower() + "'s height, then every " + head.Lower() + "'s next function, and so on.");

    p = grid->Append(new wxUIntProperty("# Channels", "EmitterChannels", _emitter.ComputeChannelCount()));
    p->Enable(false);

    p = grid->Append(new wxFloatProperty("Max Height (m)", "EmitterMaxHeight", _emitter.GetMaxHeight()));
    p->SetAttribute("Min", 0.1);
    p->SetAttribute("Max", 200.0);
    p->SetAttribute("Precision", 1);
    p->SetAttribute("Step", 0.5);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("Height reached at full output.");

    p = grid->Append(new wxFloatProperty("Height Curve", "EmitterHeightGamma", _emitter.GetHeightGamma()));
    p->SetAttribute("Min", 0.1);
    p->SetAttribute("Max", 5.0);
    p->SetAttribute("Precision", 2);
    p->SetAttribute("Step", 0.1);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("Height = (value / max) ^ curve. 1 is linear; a pump on a VFD is closer to 2.");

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

    AddLookProperties(grid);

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

int DmxEmitterPropertyAdapter::OnPropertyGridChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) {
    const wxString name = event.GetPropertyName();
    if (name == "EmitterHeads") {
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
        _emitter.SetArrangement(event.GetPropertyValue().GetLong() == 1 ? DmxEmitter::Arrangement::Ring : DmxEmitter::Arrangement::Line);
        LookChanged("DmxEmitterPropertyAdapter::EmitterArrangement");
        return 0;
    } else if (name == "EmitterMaxHeight") {
        _emitter.SetMaxHeight((float)event.GetPropertyValue().GetDouble());
        LookChanged("DmxEmitterPropertyAdapter::EmitterMaxHeight");
        return 0;
    } else if (name == "EmitterHeightGamma") {
        _emitter.SetHeightGamma((float)event.GetPropertyValue().GetDouble());
        LookChanged("DmxEmitterPropertyAdapter::EmitterHeightGamma");
        return 0;
    } else if (name == "EmitterResponse") {
        _emitter.SetResponseMs((int)event.GetPropertyValue().GetLong());
        LookChanged("DmxEmitterPropertyAdapter::EmitterResponse");
        return 0;
    } else if (name == "EmitterSprayAngle") {
        _emitter.SetSprayAngle((float)event.GetPropertyValue().GetDouble());
        LookChanged("DmxEmitterPropertyAdapter::EmitterSprayAngle");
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
