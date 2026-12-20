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

#include "DmxLightBarPropertyAdapter.h"
#include "../helpers/DmxAbilityPropertyHelpers.h"
#include "models/DMX/DmxLightBar.h"
#include "models/DMX/DmxBeamAbility.h"
#include "models/DMX/DmxShutterAbility.h"
#include "models/OutputModelManager.h"

DmxLightBarPropertyAdapter::DmxLightBarPropertyAdapter(Model& model)
    : DmxPropertyAdapter(model), _bar(static_cast<DmxLightBar&>(model)) {}

void DmxLightBarPropertyAdapter::AddTypeProperties(wxPropertyGridInterface* grid, OutputManager* outputManager) {
    wxPGProperty* p = grid->Append(new wxUIntProperty("# Columns", "LightBarColumns", _bar.GetColumns()));
    p->SetAttribute("Min", 1);
    p->SetAttribute("Max", DmxLightBar::kMaxColumns);
    p->SetEditor("SpinCtrl");
    p = grid->Append(new wxUIntProperty("# Rows", "LightBarRows", _bar.GetRows()));
    p->SetAttribute("Min", 1);
    p->SetAttribute("Max", DmxLightBar::kMaxRows);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("Rows of cells: 1 for a bar, more for a blinder or panel. At most 512 cells in all.");

    p = grid->Append(new wxStringProperty("Cell Channels", "LightBarCellChannels", _bar.GetCellChannels()));
    p->SetHelpString("The channels of one cell, one letter each, in order: R red, G green, B blue, W white, A amber, U UV, "
                     "D cell dimmer, S cell strobe, T cell tilt, Z cell zoom, F fine byte of the D, T or Z before it, - unused. "
                     "RGB, RGBW, WRGB, DRGB, W, RGBWTF...");
    p = grid->Append(new wxStringProperty("Channels Before Cells", "LightBarChannelsBefore", _bar.GetChannelsBefore()));
    p->SetHelpString("Fixture-wide channels before the cells, one letter each: D master dimmer, S shutter/strobe, T tilt, Z zoom, "
                     "F fine byte of the D, T or Z before it, - anything else (a mode or macro channel; hold it with a preset). Empty for none.");
    p = grid->Append(new wxStringProperty("Channels After Cells", "LightBarChannelsAfter", _bar.GetChannelsAfter()));
    p->SetHelpString("Fixture-wide channels after the cells: D master dimmer, S shutter/strobe, T tilt, Z zoom, F fine byte of the D, T or Z "
                     "before it, - anything else. Empty for none.");

    wxPGChoices layouts;
    layouts.Add("Per Cell");
    layouts.Add("Grouped by Color");
    p = grid->Append(new wxEnumProperty("Cell Layout", "LightBarCellLayout", layouts, static_cast<int>(_bar.GetCellLayout())));
    p->SetHelpString("Per Cell: each cell's channels together (RGBRGB...). Grouped: every cell's first channel, then every cell's second (RR..GG..BB..).");

    wxPGChoices corners;
    corners.Add("Top Left");
    corners.Add("Top Right");
    corners.Add("Bottom Left");
    corners.Add("Bottom Right");
    p = grid->Append(new wxEnumProperty("Cell 1 At", "LightBarStartCorner", corners, static_cast<int>(_bar.GetStartCorner())));
    p->SetHelpString("Where the first cell is. The cells run along the rows from there.");
    if (_bar.GetRows() > 1) {
        p = grid->Append(new wxBoolProperty("Zig Zag", "LightBarZigZag", _bar.GetZigZag()));
        p->SetEditor("CheckBox");
        p->SetHelpString("Alternate rows run the other way.");
    }

    const std::string& cell = _bar.GetCellChannels();
    if (cell.find('W') != std::string::npos && cell.find_first_of("RGB") != std::string::npos) {
        wxPGChoices modes;
        modes.Add("Mix");
        modes.Add("Add");
        modes.Add("RGB Only");
        p = grid->Append(new wxEnumProperty("White", "LightBarWhiteMode", modes, static_cast<int>(_bar.GetWhiteMode())));
        p->SetHelpString("How a pixel colour reaches the cells. Mix: the part common to red, green and blue goes to white and is taken out of them. "
                         "Add: white gets it and red, green and blue keep it. RGB Only: white stays dark.");
    }
    p = grid->Append(new wxUIntProperty("Max Flash Rate", "LightBarMaxFlashRate", _bar.GetMaxFlashRate()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", DmxLightBar::kMaxFlashRateLimit);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("The most flashes a second the SFX effect may ask of this bar, by its strobe or by switching cells on and off. 0 = no limit. "
                     "For an audience, 3 a second or fewer is the usual advice for photosensitive epilepsy. Other effects are not held to it.");
    if (_bar.GetFixtureChannel(DmxLightBar::Role::Dimmer) >= 0) {
        p = grid->Append(new wxUIntProperty("Dimmer Level", "LightBarDimmerLevel", _bar.GetDimmerLevel()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 255);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("The master dimmer value pixel effects hold. The DMX effect sets it directly.");
    }

    if (_bar.HasTilt() || _bar.HasCellTilt()) {
        p = grid->Append(new wxUIntProperty("Tilt Range (deg)", "LightBarTiltRange", _bar.GetTiltRange()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 720);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("Degrees the tilt sweeps from DMX 0 to full. The middle of the range points straight out of the front.");
        p = grid->Append(new wxUIntProperty("Tilt Travel Time (ms)", "LightBarTiltTravel", _bar.GetTiltTravelMs()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 60000);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("How long a full tilt move takes. The preview moves at this speed and Check Sequence warns when the tilt is asked to move faster. 0 = instant.");
        p = grid->Append(new wxUIntProperty("Tilt Hold", "LightBarTiltHold", _bar.GetTiltHold()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 255);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("The tilt value pixel effects hold. The DMX effect sets it directly.");
    }
    if (_bar.HasZoom()) {
        p = grid->Append(new wxUIntProperty("Zoom At 0 (deg)", "LightBarZoomAt0", _bar.GetZoomAt0()));
        p->SetAttribute("Min", 1);
        p->SetAttribute("Max", 120);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("The beam angle at zoom DMX 0.");
        p = grid->Append(new wxUIntProperty("Zoom At 255 (deg)", "LightBarZoomAt255", _bar.GetZoomAt255()));
        p->SetAttribute("Min", 1);
        p->SetAttribute("Max", 120);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("The beam angle at zoom DMX 255.");
        p = grid->Append(new wxUIntProperty("Zoom Hold", "LightBarZoomHold", _bar.GetZoomHold()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 255);
        p->SetEditor("SpinCtrl");
        p->SetHelpString("The zoom value pixel effects hold. The DMX effect sets it directly.");
    }

    p = grid->Append(new wxUIntProperty("# Channels", "LightBarChannels", _bar.ComputeChannelCount()));
    p->Enable(false);

    if (_bar.HasPresetAbility()) {
        DmxAbilityPropertyHelpers::AddPresetProperties(grid, *_bar.GetPresetAbility(), _bar.GetDmxChannelCount());
    }
    const bool strobe = _bar.GetFixtureChannel(DmxLightBar::Role::Shutter) >= 0 || cell.find('S') != std::string::npos;
    if (strobe && _bar.HasShutterAbility()) {
        DmxAbilityPropertyHelpers::AddShutterProperties(grid, *_bar.GetShutterAbility());
        // the S channel is the shutter channel
        if (wxPGProperty* sc = grid->GetPropertyByName("DmxShutterChannel"); sc != nullptr) {
            sc->Enable(false);
        }
        grid->Collapse("DmxShutterProperties");
    }
    if (_bar.HasBeamAbility()) {
        DmxAbilityPropertyHelpers::AddBeamProperties(grid, *_bar.GetBeamAbility());
        grid->Collapse("DmxBeamProperties");
    }
    grid->Append(new wxPropertyCategory("Common Properties", "CommonProperties"));
}

void DmxLightBarPropertyAdapter::DisableUnusedProperties(wxPropertyGridInterface* grid) {
    DmxPropertyAdapter::DisableUnusedProperties(grid);
    if (wxPGProperty* p = grid->GetPropertyByName("ModelPixelSize"); p != nullptr) {
        p->Enable(false);
    }
    if (wxPGProperty* p = grid->GetPropertyByName("ModelPixelStyle"); p != nullptr) {
        p->Enable(false);
    }
}

void DmxLightBarPropertyAdapter::ChannelMapChanged(const char* reason) {
    _bar.IncrementChangeCount();
    _bar.UpdateChannelCount(_bar.ComputeChannelCount(), true);
    _bar.AddASAPWork(OutputModelManager::WORK_UPDATE_PROPERTYGRID |
                     OutputModelManager::WORK_RELOAD_PROPERTYGRID, reason);
}

void DmxLightBarPropertyAdapter::LookChanged(const char* reason) {
    _bar.IncrementChangeCount();
    _bar.AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE |
                     OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, reason);
}

int DmxLightBarPropertyAdapter::OnPropertyGridChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) {
    const wxString name = event.GetPropertyName();
    if (name == "LightBarColumns") {
        _bar.SetColumns((int)event.GetPropertyValue().GetLong());
        ChannelMapChanged("DmxLightBarPropertyAdapter::LightBarColumns");
        return 0;
    } else if (name == "LightBarRows") {
        _bar.SetRows((int)event.GetPropertyValue().GetLong());
        ChannelMapChanged("DmxLightBarPropertyAdapter::LightBarRows");
        return 0;
    } else if (name == "LightBarCellChannels") {
        _bar.SetCellChannels(event.GetPropertyValue().GetString().ToStdString());
        ChannelMapChanged("DmxLightBarPropertyAdapter::LightBarCellChannels");
        return 0;
    } else if (name == "LightBarChannelsBefore") {
        _bar.SetChannelsBefore(event.GetPropertyValue().GetString().ToStdString());
        ChannelMapChanged("DmxLightBarPropertyAdapter::LightBarChannelsBefore");
        return 0;
    } else if (name == "LightBarChannelsAfter") {
        _bar.SetChannelsAfter(event.GetPropertyValue().GetString().ToStdString());
        ChannelMapChanged("DmxLightBarPropertyAdapter::LightBarChannelsAfter");
        return 0;
    } else if (name == "LightBarCellLayout") {
        _bar.SetCellLayout(static_cast<DmxLightBar::CellLayout>(event.GetPropertyValue().GetLong()));
        ChannelMapChanged("DmxLightBarPropertyAdapter::LightBarCellLayout");
        return 0;
    } else if (name == "LightBarStartCorner") {
        _bar.SetStartCorner(static_cast<DmxLightBar::StartCorner>(event.GetPropertyValue().GetLong()));
        ChannelMapChanged("DmxLightBarPropertyAdapter::LightBarStartCorner");
        return 0;
    } else if (name == "LightBarZigZag") {
        _bar.SetZigZag(event.GetPropertyValue().GetBool());
        ChannelMapChanged("DmxLightBarPropertyAdapter::LightBarZigZag");
        return 0;
    } else if (name == "LightBarWhiteMode") {
        _bar.SetWhiteMode(static_cast<DmxLightBar::WhiteMode>(event.GetPropertyValue().GetLong()));
        LookChanged("DmxLightBarPropertyAdapter::LightBarWhiteMode");
        return 0;
    } else if (name == "LightBarMaxFlashRate") {
        _bar.SetMaxFlashRate((int)event.GetPropertyValue().GetLong());
        LookChanged("DmxLightBarPropertyAdapter::LightBarMaxFlashRate");
        return 0;
    } else if (name == "LightBarDimmerLevel") {
        _bar.SetDimmerLevel((int)event.GetPropertyValue().GetLong());
        LookChanged("DmxLightBarPropertyAdapter::LightBarDimmerLevel");
        return 0;
    } else if (name == "LightBarTiltRange") {
        _bar.SetTiltRange((int)event.GetPropertyValue().GetLong());
        LookChanged("DmxLightBarPropertyAdapter::LightBarTiltRange");
        return 0;
    } else if (name == "LightBarTiltTravel") {
        _bar.SetTiltTravelMs((int)event.GetPropertyValue().GetLong());
        LookChanged("DmxLightBarPropertyAdapter::LightBarTiltTravel");
        return 0;
    } else if (name == "LightBarTiltHold") {
        _bar.SetTiltHold((int)event.GetPropertyValue().GetLong());
        LookChanged("DmxLightBarPropertyAdapter::LightBarTiltHold");
        return 0;
    } else if (name == "LightBarZoomAt0") {
        _bar.SetZoomAt0((int)event.GetPropertyValue().GetLong());
        LookChanged("DmxLightBarPropertyAdapter::LightBarZoomAt0");
        return 0;
    } else if (name == "LightBarZoomAt255") {
        _bar.SetZoomAt255((int)event.GetPropertyValue().GetLong());
        LookChanged("DmxLightBarPropertyAdapter::LightBarZoomAt255");
        return 0;
    } else if (name == "LightBarZoomHold") {
        _bar.SetZoomHold((int)event.GetPropertyValue().GetLong());
        LookChanged("DmxLightBarPropertyAdapter::LightBarZoomHold");
        return 0;
    }

    if (_bar.HasShutterAbility() && DmxAbilityPropertyHelpers::OnShutterPropertyGridChange(grid, event, *_bar.GetShutterAbility(), &_bar) == 0) {
        return 0;
    }
    if (_bar.HasBeamAbility() && DmxAbilityPropertyHelpers::OnBeamPropertyGridChange(grid, event, *_bar.GetBeamAbility(), &_bar) == 0) {
        return 0;
    }
    return DmxPropertyAdapter::OnPropertyGridChange(grid, event);
}
