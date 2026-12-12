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

#include "DmxBubblePropertyAdapter.h"
#include "models/DMX/DmxBubble.h"

static const char* BUBBLE_LIGHTS_VALUES[] = { "None", "RGB" };
static wxPGChoices BUBBLE_LIGHTS(wxArrayString(2, BUBBLE_LIGHTS_VALUES));

DmxBubblePropertyAdapter::DmxBubblePropertyAdapter(Model& model)
    : DmxEmitterPropertyAdapter(model), _bubble(static_cast<DmxBubble&>(model)) {}

void DmxBubblePropertyAdapter::AddChannelProperties(wxPropertyGridInterface* grid) {
    wxPGProperty* p = grid->Append(new wxEnumProperty("Lights", "BubbleLights", BUBBLE_LIGHTS, static_cast<int>(_bubble.GetColorMode())));
    p->SetHelpString("RGB channels per machine that light the bubbles.");
    p = grid->Append(new wxBoolProperty("Haze Channel", "BubbleHaze", _bubble.HasHaze()));
    p->SetAttribute("UseCheckbox", true);
    p->SetHelpString("A haze channel per machine: bubble-haze machines fill the bubbles with fog.");
    if (_bubble.HasHaze()) {
        p = grid->Append(new wxBoolProperty("Haze With Pixel Effects", "BubbleHazePixels", _bubble.GetHazeFromPixels()));
        p->SetAttribute("UseCheckbox", true);
        p->SetHelpString("In Per Head and model groups, a lit pixel turns the haze fully on. Off: only the DMX effect drives the haze.");
    }
}

void DmxBubblePropertyAdapter::AddLookProperties(wxPropertyGridInterface* grid) {
    wxPGProperty* p = grid->Append(new wxFloatProperty("Bubble Size (cm)", "BubbleSize", _bubble.GetBubbleSizeCm()));
    p->SetAttribute("Min", 0.5);
    p->SetAttribute("Max", 50.0);
    p->SetAttribute("Precision", 1);
    p->SetAttribute("Step", 0.5);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("Average bubble diameter.");
}

void DmxBubblePropertyAdapter::AddCheckProperties(wxPropertyGridInterface* grid) {
    wxPGProperty* p = grid->Append(new wxFloatProperty("Max Run (s)", "BubbleMaxRun", _bubble.GetMaxRunS()));
    p->SetAttribute("Min", 0.0);
    p->SetAttribute("Max", 3600.0);
    p->SetAttribute("Precision", 1);
    p->SetAttribute("Step", 5.0);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("Check Sequence warns when a machine runs longer than this without a break. 0 turns the check off.");
    if (_bubble.HasHaze()) {
        p = grid->Append(new wxUIntProperty("Haze Warm-Up (s)", "BubbleHazeWarmUp", _bubble.GetHazeWarmUpS()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 1800);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("How long the fog heater takes after the machine is switched on. Check Sequence warns when haze is asked for sooner "
                         "than this into the sequence. 0 turns the check off (for a machine that is on all evening).");
    }
}

int DmxBubblePropertyAdapter::OnTypePropertyChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) {
    const wxString name = event.GetPropertyName();
    if (name == "BubbleLights") {
        _bubble.SetColorMode(static_cast<DmxBubble::ColorMode>(event.GetPropertyValue().GetLong()));
        ChannelMapChanged("DmxBubblePropertyAdapter::BubbleLights");
        return 0;
    } else if (name == "BubbleSize") {
        _bubble.SetBubbleSizeCm((float)event.GetPropertyValue().GetDouble());
        LookChanged("DmxBubblePropertyAdapter::BubbleSize");
        return 0;
    } else if (name == "BubbleHaze") {
        _bubble.SetHasHaze(event.GetPropertyValue().GetBool());
        ChannelMapChanged("DmxBubblePropertyAdapter::BubbleHaze");
        return 0;
    } else if (name == "BubbleHazePixels") {
        _bubble.SetHazeFromPixels(event.GetPropertyValue().GetBool());
        ChannelMapChanged("DmxBubblePropertyAdapter::BubbleHazePixels");
        return 0;
    } else if (name == "BubbleHazeWarmUp") {
        _bubble.SetHazeWarmUpS((int)event.GetPropertyValue().GetLong());
        CheckLimitChanged("DmxBubblePropertyAdapter::BubbleHazeWarmUp");
        return 0;
    } else if (name == "BubbleMaxRun") {
        _bubble.SetMaxRunS((float)event.GetPropertyValue().GetDouble());
        CheckLimitChanged("DmxBubblePropertyAdapter::BubbleMaxRun");
        return 0;
    }
    return -1;
}
