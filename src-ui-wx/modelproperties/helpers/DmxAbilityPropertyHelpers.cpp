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

#include "DmxAbilityPropertyHelpers.h"
#include "models/DMX/DmxColorAbility.h"
#include "models/DMX/DmxShutterAbility.h"
#include "models/DMX/DmxDimmerAbility.h"
#include "models/DMX/DmxOpticsAbility.h"
#include "models/DMX/DmxGoboAbility.h"
#include "models/DMX/DmxGoboImages.h"
#include "models/DMX/DmxPrismAbility.h"
#include "utils/ExternalHooks.h"
#include "models/DMX/DmxBeamAbility.h"
#include "models/DMX/DmxPresetAbility.h"
#include "models/DMX/DmxColorAbilityRGB.h"
#include "models/DMX/DmxColorAbilityCMY.h"
#include "models/DMX/DmxColorAbilityWheel.h"
#include "models/OutputModelManager.h"
#include "shared/utils/wxUtilities.h"
#include "../../xLightsMain.h"
#include "../../xLightsApp.h"

namespace DmxAbilityPropertyHelpers {

// ---- Polymorphic Color Dispatch ----

void AddColorProperties(wxPropertyGridInterface* grid, DmxColorAbility* color, bool pwm) {
    if (!color) return;
    switch (color->GetColorType()) {
        case DmxColorAbility::DMX_COLOR_TYPE::DMX_COLOR_RGBW:
            AddColorRGBProperties(grid, static_cast<DmxColorAbilityRGB&>(*color), pwm);
            break;
        case DmxColorAbility::DMX_COLOR_TYPE::DMX_COLOR_CMYW:
            AddColorCMYProperties(grid, static_cast<DmxColorAbilityCMY&>(*color), pwm);
            break;
        case DmxColorAbility::DMX_COLOR_TYPE::DMX_COLOR_WHEEL:
            AddColorWheelProperties(grid, static_cast<DmxColorAbilityWheel&>(*color), pwm);
            break;
        case DmxColorAbility::DMX_COLOR_TYPE::DMX_COLOR_UNUSED:
            break;
    }
}

int OnColorPropertyGridChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event, DmxColorAbility* color, BaseObject* base) {
    if (!color) return -1;
    switch (color->GetColorType()) {
        case DmxColorAbility::DMX_COLOR_TYPE::DMX_COLOR_RGBW:
            return OnColorRGBPropertyGridChange(grid, event, static_cast<DmxColorAbilityRGB&>(*color), base);
        case DmxColorAbility::DMX_COLOR_TYPE::DMX_COLOR_CMYW:
            return OnColorCMYPropertyGridChange(grid, event, static_cast<DmxColorAbilityCMY&>(*color), base);
        case DmxColorAbility::DMX_COLOR_TYPE::DMX_COLOR_WHEEL:
            return OnColorWheelPropertyGridChange(grid, event, static_cast<DmxColorAbilityWheel&>(*color), base);
        case DmxColorAbility::DMX_COLOR_TYPE::DMX_COLOR_UNUSED:
            break;
    }
    return -1;
}

// ---- Shutter ----

void AddShutterProperties(wxPropertyGridInterface* grid, const DmxShutterAbility& shutter) {
    grid->Append(new wxPropertyCategory("Shutter Properties", "DmxShutterProperties"));

    auto p = grid->Append(new wxUIntProperty("Shutter Channel", "DmxShutterChannel", shutter.GetShutterChannel()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 512);
    p->SetEditor("SpinCtrl");

    p = grid->Append(new wxIntProperty("Shutter Open Threshold", "DmxShutterOpen", shutter.GetShutterThreshold()));
    p->SetAttribute("Min", -255);
    p->SetAttribute("Max", 255);
    p->SetEditor("SpinCtrl");

    p = grid->Append(new wxIntProperty("Shutter On Value", "DmxShutterOnValue", shutter.GetShutterOnValue()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 255);
    p->SetEditor("SpinCtrl");

    // What each slice of the shutter channel does. With none, the threshold above decides.
    const auto& ranges = shutter.GetRanges();
    auto rp = grid->Append(new wxUIntProperty("Shutter Ranges", "DmxShutterRangeCount", (int)ranges.size()));
    rp->SetAttribute("Min", 0);
    rp->SetAttribute("Max", DmxShutterAbility::MAX_RANGES);
    rp->SetEditor("SpinCtrl");
    rp->SetHelpString("Describe the shutter channel slice by slice (closed, open, strobe from slow to fast Hz...) so the preview can strobe and the Moving Head effect can set a strobe rate. With no ranges, the Open Threshold decides open or closed.");
    wxPGChoices types;
    for (int t = 0; t < DmxShutterAbility::RANGE_TYPE_COUNT; ++t) {
        types.Add(DmxShutterAbility::RangeTypeName((DmxShutterAbility::RangeType)t), t);
    }
    int index = 0;
    for (const auto& r : ranges) {
        wxString n = wxString::Format("%d", index);
        wxString label = wxString::Format("Range %d ", index + 1);
        grid->AppendIn(rp, new wxEnumProperty(label + "Type", "DmxShutterRangeType" + n, types, r.type));
        auto sp = grid->AppendIn(rp, new wxUIntProperty(label + "DMX Min", "DmxShutterRangeMin" + n, r.dmx_min));
        sp->SetAttribute("Min", 0);
        sp->SetAttribute("Max", 255);
        sp->SetEditor("SpinCtrl");
        sp = grid->AppendIn(rp, new wxUIntProperty(label + "DMX Max", "DmxShutterRangeMax" + n, r.dmx_max));
        sp->SetAttribute("Min", 0);
        sp->SetAttribute("Max", 255);
        sp->SetEditor("SpinCtrl");
        if (DmxShutterAbility::RangeTypeHasRate((DmxShutterAbility::RangeType)r.type)) {
            sp = grid->AppendIn(rp, new wxFloatProperty(label + "Rate at Min (Hz)", "DmxShutterRangeFrom" + n, r.phys_from));
            sp->SetAttribute("Min", 0);
            sp->SetAttribute("Max", 100);
            sp->SetAttribute("Precision", 2);
            sp->SetAttribute("Step", 0.5);
            sp->SetEditor("SpinCtrl");
            sp = grid->AppendIn(rp, new wxFloatProperty(label + "Rate at Max (Hz)", "DmxShutterRangeTo" + n, r.phys_to));
            sp->SetAttribute("Min", 0);
            sp->SetAttribute("Max", 100);
            sp->SetAttribute("Precision", 2);
            sp->SetAttribute("Step", 0.5);
            sp->SetEditor("SpinCtrl");
        }
        ++index;
    }
}

// Index of a "DmxShutterRangeCount.<prefix><n>" child property, or -1.
static int ShutterRangeIndex(const wxString& name, const char* prefix) {
    wxString full = wxString("DmxShutterRangeCount.") + prefix;
    if (!name.StartsWith(full)) {
        return -1;
    }
    long idx = -1;
    if (!name.Mid(full.length()).ToLong(&idx)) {
        return -1;
    }
    return (int)idx;
}

int OnShutterPropertyGridChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event, DmxShutterAbility& shutter, BaseObject* base) {
    if ("DmxShutterChannel" == event.GetPropertyName()) {
        shutter.SetShutterChannel((int)event.GetPropertyValue().GetLong());
        base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxShutterAbility::OnPropertyGridChange::DMXShutterChannel");
        return 0;
    } else if ("DmxShutterOpen" == event.GetPropertyName()) {
        shutter.SetShutterThreshold((int)event.GetPropertyValue().GetLong());
        base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxShutterAbility::OnPropertyGridChange::DMXShutterOpen");
        return 0;
    } else if ("DmxShutterOnValue" == event.GetPropertyName()) {
        shutter.SetShutterOnValue((int)event.GetPropertyValue().GetLong());
        base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxShutterAbility::OnPropertyGridChange::DmxShutterOnValue");
        return 0;
    } else if ("DmxShutterRangeCount" == event.GetPropertyName()) {
        int count = std::clamp((int)event.GetPropertyValue().GetLong(), 0, DmxShutterAbility::MAX_RANGES);
        auto& ranges = shutter.GetRanges();
        while ((int)ranges.size() > count) {
            ranges.pop_back();
        }
        while ((int)ranges.size() < count) {
            // continue from where the last range ends
            DmxChannelRange r;
            r.type = (int)DmxShutterAbility::RangeType::Open;
            r.dmx_min = ranges.empty() ? 0 : std::min(255, ranges.back().dmx_max + 1);
            r.dmx_max = 255;
            r.phys_from = 1.0f;
            r.phys_to = 20.0f;
            ranges.push_back(r);
        }
        base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE | OutputModelManager::WORK_RELOAD_PROPERTYGRID, "DmxShutterAbility::OnPropertyGridChange::DmxShutterRangeCount");
        return 0;
    }
    auto& ranges = shutter.GetRanges();
    const wxString name = event.GetPropertyName();
    int idx = -1;
    if ((idx = ShutterRangeIndex(name, "DmxShutterRangeType")) >= 0 && idx < (int)ranges.size()) {
        ranges[idx].type = std::clamp((int)event.GetPropertyValue().GetLong(), 0, DmxShutterAbility::RANGE_TYPE_COUNT - 1);
        base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE | OutputModelManager::WORK_RELOAD_PROPERTYGRID, "DmxShutterAbility::OnPropertyGridChange::DmxShutterRangeType");
        return 0;
    } else if ((idx = ShutterRangeIndex(name, "DmxShutterRangeMin")) >= 0 && idx < (int)ranges.size()) {
        ranges[idx].dmx_min = std::clamp((int)event.GetPropertyValue().GetLong(), 0, 255);
        base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxShutterAbility::OnPropertyGridChange::DmxShutterRangeMin");
        return 0;
    } else if ((idx = ShutterRangeIndex(name, "DmxShutterRangeMax")) >= 0 && idx < (int)ranges.size()) {
        ranges[idx].dmx_max = std::clamp((int)event.GetPropertyValue().GetLong(), 0, 255);
        base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxShutterAbility::OnPropertyGridChange::DmxShutterRangeMax");
        return 0;
    } else if ((idx = ShutterRangeIndex(name, "DmxShutterRangeFrom")) >= 0 && idx < (int)ranges.size()) {
        ranges[idx].phys_from = (float)event.GetPropertyValue().GetDouble();
        base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxShutterAbility::OnPropertyGridChange::DmxShutterRangeFrom");
        return 0;
    } else if ((idx = ShutterRangeIndex(name, "DmxShutterRangeTo")) >= 0 && idx < (int)ranges.size()) {
        ranges[idx].phys_to = (float)event.GetPropertyValue().GetDouble();
        base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxShutterAbility::OnPropertyGridChange::DmxShutterRangeTo");
        return 0;
    }
    return -1;
}

// ---- Optics (zoom, iris, focus, frost) ----

namespace {
struct OpticsLabels {
    const char* from;
    const char* to;
};
OpticsLabels LabelsFor(DmxOpticsAbility::Feature f) {
    switch (f) {
    case DmxOpticsAbility::Feature::Zoom:
        return { "Beam Angle at DMX Min (deg)", "Beam Angle at DMX Max (deg)" };
    case DmxOpticsAbility::Feature::Iris:
        return { "Open % at DMX Min", "Open % at DMX Max" };
    case DmxOpticsAbility::Feature::Frost:
        return { "Frost % at DMX Min", "Frost % at DMX Max" };
    case DmxOpticsAbility::Feature::Focus:
        break;
    }
    return { "", "" };
}
}

void AddOpticsProperties(wxPropertyGridInterface* grid, const DmxOpticsAbility& optics) {
    grid->Append(new wxPropertyCategory("Zoom, Iris, Focus & Frost", "DmxOpticsProperties"));
    for (int i = 0; i < DmxOpticsAbility::FEATURE_COUNT; ++i) {
        const auto f = (DmxOpticsAbility::Feature)i;
        const DmxLinearChannel& c = optics.Get(f);
        const wxString name = DmxOpticsAbility::FeatureName(f);
        const wxString key = "Dmx" + name;
        auto p = grid->Append(new wxUIntProperty(name + " Channel", key + "Channel", c.coarse));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 512);
        p->SetEditor("SpinCtrl");
        if (!c.IsSet()) {
            continue;
        }
        auto sp = grid->AppendIn(p, new wxUIntProperty(name + " Fine Channel", key + "FineChannel", c.fine));
        sp->SetAttribute("Min", 0);
        sp->SetAttribute("Max", 512);
        sp->SetEditor("SpinCtrl");
        sp = grid->AppendIn(p, new wxUIntProperty("DMX Min", key + "DmxMin", c.dmx_min));
        sp->SetAttribute("Min", 0);
        sp->SetAttribute("Max", 255);
        sp->SetEditor("SpinCtrl");
        sp = grid->AppendIn(p, new wxUIntProperty("DMX Max", key + "DmxMax", c.dmx_max));
        sp->SetAttribute("Min", 0);
        sp->SetAttribute("Max", 255);
        sp->SetEditor("SpinCtrl");
        if (f == DmxOpticsAbility::Feature::Focus) {
            sp = grid->AppendIn(p, new wxFloatProperty("Sharp at % of Travel", "DmxFocusSharp", optics.GetFocusSharp()));
            sp->SetAttribute("Min", 0);
            sp->SetAttribute("Max", 100);
            sp->SetAttribute("Precision", 1);
            sp->SetAttribute("Step", 1);
            sp->SetEditor("SpinCtrl");
            sp->SetHelpString("Where in the focus travel the beam is sharp at your throw distance. The preview softens the beam either side of it.");
            continue;
        }
        OpticsLabels labels = LabelsFor(f);
        const double maxPhys = f == DmxOpticsAbility::Feature::Zoom ? 170.0 : 100.0;
        sp = grid->AppendIn(p, new wxFloatProperty(labels.from, key + "From", c.phys_from));
        sp->SetAttribute("Min", 0);
        sp->SetAttribute("Max", maxPhys);
        sp->SetAttribute("Precision", 1);
        sp->SetAttribute("Step", 1);
        sp->SetEditor("SpinCtrl");
        sp = grid->AppendIn(p, new wxFloatProperty(labels.to, key + "To", c.phys_to));
        sp->SetAttribute("Min", 0);
        sp->SetAttribute("Max", maxPhys);
        sp->SetAttribute("Precision", 1);
        sp->SetAttribute("Step", 1);
        sp->SetEditor("SpinCtrl");
    }
}

int OnOpticsPropertyGridChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event, DmxOpticsAbility& optics, BaseObject* base) {
    const wxString name = event.GetPropertyName();
    for (int i = 0; i < DmxOpticsAbility::FEATURE_COUNT; ++i) {
        const auto f = (DmxOpticsAbility::Feature)i;
        DmxLinearChannel& c = optics.Get(f);
        const wxString key = wxString("Dmx") + DmxOpticsAbility::FeatureName(f);
        const wxString child = key + "Channel." + key;
        if (name == key + "Channel") {
            bool was = c.IsSet();
            c.coarse = (int)event.GetPropertyValue().GetLong();
            int work = OutputModelManager::WORK_RELOAD_MODEL_CHANGE | OutputModelManager::WORK_RELOAD_MODELLIST;
            if (was != c.IsSet()) {
                work |= OutputModelManager::WORK_RELOAD_PROPERTYGRID;
            }
            base->AddASAPWork(work, "DmxOpticsAbility::OnPropertyGridChange::Channel");
            return 0;
        } else if (name == child + "FineChannel") {
            c.fine = (int)event.GetPropertyValue().GetLong();
            base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE | OutputModelManager::WORK_RELOAD_MODELLIST, "DmxOpticsAbility::OnPropertyGridChange::FineChannel");
            return 0;
        } else if (name == child + "DmxMin") {
            c.dmx_min = std::clamp((int)event.GetPropertyValue().GetLong(), 0, 255);
            base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxOpticsAbility::OnPropertyGridChange::DmxMin");
            return 0;
        } else if (name == child + "DmxMax") {
            c.dmx_max = std::clamp((int)event.GetPropertyValue().GetLong(), 0, 255);
            base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxOpticsAbility::OnPropertyGridChange::DmxMax");
            return 0;
        } else if (name == child + "From") {
            c.phys_from = (float)event.GetPropertyValue().GetDouble();
            base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxOpticsAbility::OnPropertyGridChange::From");
            return 0;
        } else if (name == child + "To") {
            c.phys_to = (float)event.GetPropertyValue().GetDouble();
            base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxOpticsAbility::OnPropertyGridChange::To");
            return 0;
        }
    }
    if (name == "DmxFocusChannel.DmxFocusSharp") {
        optics.SetFocusSharp(std::clamp((float)event.GetPropertyValue().GetDouble(), 0.0f, 100.0f));
        base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxOpticsAbility::OnPropertyGridChange::FocusSharp");
        return 0;
    }
    return -1;
}

// ---- Gobo wheels ----

namespace {
wxPGProperty* AddDmxSpin(wxPropertyGridInterface* grid, wxPGProperty* parent, const wxString& label, const wxString& name, int value, int max) {
    auto p = grid->AppendIn(parent, new wxUIntProperty(label, name, value));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", max);
    p->SetEditor("SpinCtrl");
    return p;
}

wxPGProperty* AddPhysSpin(wxPropertyGridInterface* grid, wxPGProperty* parent, const wxString& label, const wxString& name, float value, double min, double max) {
    auto p = grid->AppendIn(parent, new wxFloatProperty(label, name, value));
    p->SetAttribute("Min", min);
    p->SetAttribute("Max", max);
    p->SetAttribute("Precision", 1);
    p->SetAttribute("Step", 1);
    p->SetEditor("SpinCtrl");
    return p;
}

// The last part of a nested property name ("A.B.DmxGobo1Slot0Name" -> "DmxGobo1Slot0Name").
wxString LastPart(const wxString& name) {
    int dot = name.Find('.', true);
    return dot == wxNOT_FOUND ? name : name.Mid(dot + 1);
}

// "<part><n><field>" -> n and field; false if `rest` doesn't have that shape.
bool IndexedField(const wxString& rest, const wxString& part, int& idx, wxString& field) {
    if (!rest.StartsWith(part)) {
        return false;
    }
    size_t i = part.length();
    size_t start = i;
    while (i < rest.length() && wxIsdigit(rest[i])) {
        ++i;
    }
    if (i == start) {
        return false;
    }
    long n = 0;
    rest.Mid(start, i - start).ToLong(&n);
    idx = (int)n;
    field = rest.Mid(i);
    return true;
}

// Builtin gobos, then "Image File" for a slot whose image is a file.
int ImageChoice(const std::string& image) {
    const auto& names = DmxGoboImages::BuiltinNames();
    if (image.empty()) {
        return 0;
    }
    std::string b = DmxGoboImages::BuiltinName(image);
    if (b.empty()) {
        return (int)names.size();
    }
    auto it = std::find(names.begin(), names.end(), b);
    return it == names.end() ? 0 : (int)(it - names.begin());
}
}

void AddGoboProperties(wxPropertyGridInterface* grid, const DmxGoboAbility& gobo) {
    grid->Append(new wxPropertyCategory("Gobo Wheels", "DmxGoboProperties"));
    wxPGChoices images;
    for (const auto& n : DmxGoboImages::BuiltinNames()) {
        images.Add(n);
    }
    images.Add("Image File");
    wxPGChoices rotTypes;
    for (int t = 0; t < DmxGoboWheel::ROTATION_TYPE_COUNT; ++t) {
        rotTypes.Add(DmxGoboAbility::RotationTypeName((DmxGoboWheel::RotationType)t), t);
    }
    for (int w = 0; w < DmxGoboAbility::WHEEL_COUNT; ++w) {
        const DmxGoboWheel& wheel = gobo.GetWheel(w);
        const wxString p = DmxGoboAbility::AttrPrefix(w);
        const wxString label = wxString::Format("Gobo Wheel %d", w + 1);
        auto cp = grid->Append(new wxUIntProperty(label + " Channel", p + "Channel", wheel.channel));
        cp->SetAttribute("Min", 0);
        cp->SetAttribute("Max", 512);
        cp->SetEditor("SpinCtrl");
        cp->SetHelpString("The channel that picks the gobo. Describe each slot (the DMX values that select it and its image) so the preview can draw it and the Moving Head effect can choose it by name.");
        if (!wheel.IsSet()) {
            continue;
        }
        auto sp = AddDmxSpin(grid, cp, "Slots", p + "SlotCount", (int)wheel.slots.size(), DmxGoboAbility::MAX_SLOTS);
        for (size_t i = 0; i < wheel.slots.size(); ++i) {
            const auto& s = wheel.slots[i];
            const wxString n = p + wxString::Format("Slot%d", (int)i);
            const wxString l = wxString::Format("Slot %d ", (int)i + 1);
            grid->AppendIn(sp, new wxStringProperty(l + "Name", n + "Name", s.name));
            grid->AppendIn(sp, new wxEnumProperty(l + "Image", n + "Image", images, ImageChoice(s.image)));
            auto fp = grid->AppendIn(sp, new wxImageFileProperty(l + "File", n + "File", DmxGoboImages::BuiltinName(s.image).empty() ? s.image : ""));
            fp->SetAttribute(wxPG_FILE_WILDCARD, "Image files|*.png;*.bmp;*.jpg;*.gif;*.jpeg;*.webp;*.svg|All files (*.*)|*.*");
            fp->SetHelpString("An image of the gobo: bright parts let light through. Choosing a file sets the slot's image to it.");
            AddDmxSpin(grid, sp, l + "DMX Min", n + "Min", s.dmx_min, 255);
            AddDmxSpin(grid, sp, l + "DMX Max", n + "Max", s.dmx_max, 255);
        }
        auto shp = AddDmxSpin(grid, cp, "Shake Ranges", p + "ShakeCount", (int)wheel.shakes.size(), DmxGoboAbility::MAX_RANGES);
        shp->SetHelpString("Slices of the gobo channel that shake a slot, from slow to fast.");
        wxPGChoices slotNames;
        for (size_t i = 0; i < wheel.slots.size(); ++i) {
            slotNames.Add(wheel.slots[i].name.empty() ? wxString::Format("Slot %d", (int)i + 1) : wxString(wheel.slots[i].name), (int)i);
        }
        for (size_t i = 0; i < wheel.shakes.size(); ++i) {
            const auto& r = wheel.shakes[i];
            const wxString n = p + wxString::Format("Shake%d", (int)i);
            const wxString l = wxString::Format("Shake %d ", (int)i + 1);
            if (slotNames.GetCount() > 0) {
                grid->AppendIn(shp, new wxEnumProperty(l + "Slot", n + "Slot", slotNames, std::clamp(r.index, 0, (int)wheel.slots.size() - 1)));
            }
            AddDmxSpin(grid, shp, l + "DMX Min", n + "Min", r.dmx_min, 255);
            AddDmxSpin(grid, shp, l + "DMX Max", n + "Max", r.dmx_max, 255);
            AddPhysSpin(grid, shp, l + "Rate at Min (Hz)", n + "From", r.phys_from, 0, 50);
            AddPhysSpin(grid, shp, l + "Rate at Max (Hz)", n + "To", r.phys_to, 0, 50);
        }
        AddDmxSpin(grid, cp, "Rotation Channel", p + "RotationChannel", wheel.rotation_channel, 512)
            ->SetHelpString("The channel that turns the gobo: to an angle (Index), continuously (Spin, rpm; negative turns counter-clockwise) or not at all (Stop).");
        AddDmxSpin(grid, cp, "Rotation Fine Channel", p + "RotationFineChannel", wheel.rotation_fine, 512);
        auto rp = AddDmxSpin(grid, cp, "Rotation Ranges", p + "RotationCount", (int)wheel.rotations.size(), DmxGoboAbility::MAX_RANGES);
        for (size_t i = 0; i < wheel.rotations.size(); ++i) {
            const auto& r = wheel.rotations[i];
            const wxString n = p + wxString::Format("Rotation%d", (int)i);
            const wxString l = wxString::Format("Range %d ", (int)i + 1);
            grid->AppendIn(rp, new wxEnumProperty(l + "Type", n + "Type", rotTypes, r.type));
            AddDmxSpin(grid, rp, l + "DMX Min", n + "Min", r.dmx_min, 255);
            AddDmxSpin(grid, rp, l + "DMX Max", n + "Max", r.dmx_max, 255);
            if (r.type == (int)DmxGoboWheel::RotationType::Index) {
                AddPhysSpin(grid, rp, l + "Angle at Min (deg)", n + "From", r.phys_from, -720, 720);
                AddPhysSpin(grid, rp, l + "Angle at Max (deg)", n + "To", r.phys_to, -720, 720);
            } else if (r.type == (int)DmxGoboWheel::RotationType::Spin) {
                AddPhysSpin(grid, rp, l + "Speed at Min (rpm)", n + "From", r.phys_from, -300, 300);
                AddPhysSpin(grid, rp, l + "Speed at Max (rpm)", n + "To", r.phys_to, -300, 300);
            }
        }
    }
}

int OnGoboPropertyGridChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event, DmxGoboAbility& gobo, BaseObject* base) {
    const wxString name = LastPart(event.GetPropertyName());
    const int change = OutputModelManager::WORK_RELOAD_MODEL_CHANGE;
    const int rebuild = OutputModelManager::WORK_RELOAD_MODEL_CHANGE | OutputModelManager::WORK_RELOAD_PROPERTYGRID;
    for (int w = 0; w < DmxGoboAbility::WHEEL_COUNT; ++w) {
        const wxString p = DmxGoboAbility::AttrPrefix(w);
        if (!name.StartsWith(p)) {
            continue;
        }
        DmxGoboWheel& wheel = gobo.GetWheel(w);
        const wxString rest = name.Mid(p.length());
        // spin and enum properties hold a long; names, files and rates don't
        const wxVariant& value = event.GetPropertyValue();
        const long lv = value.IsType("long") ? value.GetLong() : 0;
        auto dmx = [&]() { return std::clamp((int)lv, 0, 255); };
        if (rest == "Channel") {
            bool was = wheel.IsSet();
            wheel.channel = (int)lv;
            base->AddASAPWork((was != wheel.IsSet() ? rebuild : change) | OutputModelManager::WORK_RELOAD_MODELLIST, "DmxGoboAbility::OnPropertyGridChange::Channel");
            return 0;
        }
        if (rest == "RotationChannel" || rest == "RotationFineChannel") {
            (rest == "RotationChannel" ? wheel.rotation_channel : wheel.rotation_fine) = (int)lv;
            base->AddASAPWork(change | OutputModelManager::WORK_RELOAD_MODELLIST, "DmxGoboAbility::OnPropertyGridChange::RotationChannel");
            return 0;
        }
        if (rest == "SlotCount") {
            int count = std::clamp((int)lv, 0, DmxGoboAbility::MAX_SLOTS);
            const auto& builtins = DmxGoboImages::BuiltinNames();
            wheel.slots.resize(std::min((int)wheel.slots.size(), count));
            while ((int)wheel.slots.size() < count) {
                // each new slot follows the last and gets the next builtin gobo
                DmxGoboSlot s;
                int i = (int)wheel.slots.size();
                s.name = i == 0 ? "Open" : wxString::Format("Gobo %d", i).ToStdString();
                s.image = DmxGoboImages::BuiltinKey(builtins[i % builtins.size()]);
                s.dmx_min = wheel.slots.empty() ? 0 : std::min(255, wheel.slots.back().dmx_max + 1);
                s.dmx_max = std::min(255, s.dmx_min + 9);
                wheel.slots.push_back(s);
            }
            base->AddASAPWork(rebuild, "DmxGoboAbility::OnPropertyGridChange::SlotCount");
            return 0;
        }
        if (rest == "ShakeCount" || rest == "RotationCount") {
            const bool shake = rest == "ShakeCount";
            auto& ranges = shake ? wheel.shakes : wheel.rotations;
            int count = std::clamp((int)lv, 0, DmxGoboAbility::MAX_RANGES);
            ranges.resize(std::min((int)ranges.size(), count));
            while ((int)ranges.size() < count) {
                DmxChannelRange r;
                r.dmx_min = ranges.empty() ? 0 : std::min(255, ranges.back().dmx_max + 1);
                r.dmx_max = 255;
                if (shake) {
                    r.index = std::min((int)ranges.size(), std::max(0, (int)wheel.slots.size() - 1));
                    r.phys_from = 1.0f;
                    r.phys_to = 10.0f;
                } else {
                    r.type = ranges.empty() ? (int)DmxGoboWheel::RotationType::Index : (int)DmxGoboWheel::RotationType::Spin;
                    r.phys_from = ranges.empty() ? 0.0f : 1.0f;
                    r.phys_to = ranges.empty() ? 360.0f : 60.0f;
                }
                ranges.push_back(r);
            }
            base->AddASAPWork(rebuild, "DmxGoboAbility::OnPropertyGridChange::RangeCount");
            return 0;
        }
        int idx = -1;
        wxString field;
        if (IndexedField(rest, "Slot", idx, field) && idx < (int)wheel.slots.size()) {
            DmxGoboSlot& s = wheel.slots[idx];
            if (field == "Name") {
                s.name = event.GetValue().GetString().ToStdString();
                base->AddASAPWork(rebuild, "DmxGoboAbility::OnPropertyGridChange::SlotName");
            } else if (field == "Image") {
                const auto& builtins = DmxGoboImages::BuiltinNames();
                if (lv >= 0 && lv < (long)builtins.size()) {
                    s.image = DmxGoboImages::BuiltinKey(builtins[lv]);
                }
                base->AddASAPWork(rebuild, "DmxGoboAbility::OnPropertyGridChange::SlotImage");
            } else if (field == "File") {
                std::string file = event.GetValue().GetString().ToStdString();
                if (!file.empty()) {
                    ObtainAccessToURL(file);
                    s.image = xLightsApp::GetFrame() != nullptr ? DmxGoboImages::ImportFile(*xLightsApp::GetFrame(), file) : file;
                } else if (DmxGoboImages::BuiltinName(s.image).empty()) {
                    s.image = DmxGoboImages::BuiltinKey("Open");
                }
                base->AddASAPWork(rebuild, "DmxGoboAbility::OnPropertyGridChange::SlotFile");
            } else if (field == "Min") {
                s.dmx_min = dmx();
                base->AddASAPWork(change, "DmxGoboAbility::OnPropertyGridChange::SlotMin");
            } else if (field == "Max") {
                s.dmx_max = dmx();
                base->AddASAPWork(change, "DmxGoboAbility::OnPropertyGridChange::SlotMax");
            } else {
                return -1;
            }
            return 0;
        }
        const bool shake = IndexedField(rest, "Shake", idx, field);
        if ((shake || IndexedField(rest, "Rotation", idx, field)) && idx >= 0) {
            auto& ranges = shake ? wheel.shakes : wheel.rotations;
            if (idx >= (int)ranges.size()) {
                return -1;
            }
            DmxChannelRange& r = ranges[idx];
            if (field == "Slot") {
                r.index = (int)lv;
            } else if (field == "Type") {
                r.type = std::clamp((int)lv, 0, DmxGoboWheel::ROTATION_TYPE_COUNT - 1);
                base->AddASAPWork(rebuild, "DmxGoboAbility::OnPropertyGridChange::RotationType");
                return 0;
            } else if (field == "Min") {
                r.dmx_min = dmx();
            } else if (field == "Max") {
                r.dmx_max = dmx();
            } else if (field == "From") {
                r.phys_from = (float)event.GetPropertyValue().GetDouble();
            } else if (field == "To") {
                r.phys_to = (float)event.GetPropertyValue().GetDouble();
            } else {
                return -1;
            }
            base->AddASAPWork(change, "DmxGoboAbility::OnPropertyGridChange::Range");
            return 0;
        }
    }
    return -1;
}

// ---- Prism ----

void AddPrismProperties(wxPropertyGridInterface* grid, const DmxPrismAbility& prism_ability) {
    const DmxPrism& prism = prism_ability.Get();
    grid->Append(new wxPropertyCategory("Prism", "DmxPrismProperties"));
    auto cp = grid->Append(new wxUIntProperty("Prism Channel", "DmxPrismChannel", prism.channel));
    cp->SetAttribute("Min", 0);
    cp->SetAttribute("Max", 512);
    cp->SetEditor("SpinCtrl");
    cp->SetHelpString("The channel that puts a prism in the beam. Describe each slot (the DMX values that select it and how many beams it makes) so the preview can draw it and the Moving Head effect can choose it by name.");
    if (!prism.IsSet()) {
        return;
    }
    auto sp = AddDmxSpin(grid, cp, "Slots", "DmxPrismSlotCount", (int)prism.slots.size(), DmxPrismAbility::MAX_SLOTS);
    for (size_t i = 0; i < prism.slots.size(); ++i) {
        const auto& s = prism.slots[i];
        const wxString n = wxString::Format("DmxPrismSlot%d", (int)i);
        const wxString l = wxString::Format("Slot %d ", (int)i + 1);
        grid->AppendIn(sp, new wxStringProperty(l + "Name", n + "Name", s.name));
        AddDmxSpin(grid, sp, l + "Facets", n + "Facets", s.facets, DmxPrismAbility::MAX_FACETS)
            ->SetHelpString("How many beams the prism makes; 0 for no prism.");
        grid->AppendIn(sp, new wxBoolProperty(l + "Linear", n + "Linear", s.linear))->SetHelpString("The beams are in a row rather than a ring.");
        AddDmxSpin(grid, sp, l + "DMX Min", n + "Min", s.dmx_min, 255);
        AddDmxSpin(grid, sp, l + "DMX Max", n + "Max", s.dmx_max, 255);
    }
    wxPGChoices rotTypes;
    for (int t = 0; t < DMX_ROTATION_TYPE_COUNT; ++t) {
        rotTypes.Add(DmxRotationTypeName((DmxRotationType)t), t);
    }
    AddDmxSpin(grid, cp, "Rotation Channel", "DmxPrismRotationChannel", prism.rotation_channel, 512)
        ->SetHelpString("The channel that turns the prism: to an angle (Index), continuously (Spin, rpm; negative turns counter-clockwise) or not at all (Stop).");
    AddDmxSpin(grid, cp, "Rotation Fine Channel", "DmxPrismRotationFineChannel", prism.rotation_fine, 512);
    auto rp = AddDmxSpin(grid, cp, "Rotation Ranges", "DmxPrismRotationCount", (int)prism.rotations.size(), DmxPrismAbility::MAX_RANGES);
    for (size_t i = 0; i < prism.rotations.size(); ++i) {
        const auto& r = prism.rotations[i];
        const wxString n = wxString::Format("DmxPrismRotation%d", (int)i);
        const wxString l = wxString::Format("Range %d ", (int)i + 1);
        grid->AppendIn(rp, new wxEnumProperty(l + "Type", n + "Type", rotTypes, r.type));
        AddDmxSpin(grid, rp, l + "DMX Min", n + "Min", r.dmx_min, 255);
        AddDmxSpin(grid, rp, l + "DMX Max", n + "Max", r.dmx_max, 255);
        if (r.type == (int)DmxRotationType::Index) {
            AddPhysSpin(grid, rp, l + "Angle at Min (deg)", n + "From", r.phys_from, -720, 720);
            AddPhysSpin(grid, rp, l + "Angle at Max (deg)", n + "To", r.phys_to, -720, 720);
        } else if (r.type == (int)DmxRotationType::Spin) {
            AddPhysSpin(grid, rp, l + "Speed at Min (rpm)", n + "From", r.phys_from, -300, 300);
            AddPhysSpin(grid, rp, l + "Speed at Max (rpm)", n + "To", r.phys_to, -300, 300);
        }
    }
}

int OnPrismPropertyGridChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event, DmxPrismAbility& prism_ability, BaseObject* base) {
    const wxString name = LastPart(event.GetPropertyName());
    const wxString p = "DmxPrism";
    if (!name.StartsWith(p)) {
        return -1;
    }
    DmxPrism& prism = prism_ability.Get();
    const int change = OutputModelManager::WORK_RELOAD_MODEL_CHANGE;
    const int rebuild = OutputModelManager::WORK_RELOAD_MODEL_CHANGE | OutputModelManager::WORK_RELOAD_PROPERTYGRID;
    const wxString rest = name.Mid(p.length());
    const wxVariant& value = event.GetPropertyValue();
    const long lv = value.IsType("long") ? value.GetLong() : 0;
    auto dmx = [&]() { return std::clamp((int)lv, 0, 255); };
    if (rest == "Channel") {
        bool was = prism.IsSet();
        prism.channel = (int)lv;
        base->AddASAPWork((was != prism.IsSet() ? rebuild : change) | OutputModelManager::WORK_RELOAD_MODELLIST, "DmxPrismAbility::OnPropertyGridChange::Channel");
        return 0;
    }
    if (rest == "RotationChannel" || rest == "RotationFineChannel") {
        (rest == "RotationChannel" ? prism.rotation_channel : prism.rotation_fine) = (int)lv;
        base->AddASAPWork(change | OutputModelManager::WORK_RELOAD_MODELLIST, "DmxPrismAbility::OnPropertyGridChange::RotationChannel");
        return 0;
    }
    if (rest == "SlotCount") {
        int count = std::clamp((int)lv, 0, DmxPrismAbility::MAX_SLOTS);
        prism.slots.resize(std::min((int)prism.slots.size(), count));
        while ((int)prism.slots.size() < count) {
            // the first new slot is "off", then prisms of 3, 4, 5... beams
            DmxPrismSlot s;
            int i = (int)prism.slots.size();
            s.facets = i == 0 ? 0 : 2 + i;
            s.name = i == 0 ? "Off" : wxString::Format("%d Facet", s.facets).ToStdString();
            s.dmx_min = prism.slots.empty() ? 0 : std::min(255, prism.slots.back().dmx_max + 1);
            s.dmx_max = std::min(255, s.dmx_min + 9);
            prism.slots.push_back(s);
        }
        base->AddASAPWork(rebuild, "DmxPrismAbility::OnPropertyGridChange::SlotCount");
        return 0;
    }
    if (rest == "RotationCount") {
        int count = std::clamp((int)lv, 0, DmxPrismAbility::MAX_RANGES);
        auto& ranges = prism.rotations;
        ranges.resize(std::min((int)ranges.size(), count));
        while ((int)ranges.size() < count) {
            DmxChannelRange r;
            r.dmx_min = ranges.empty() ? 0 : std::min(255, ranges.back().dmx_max + 1);
            r.dmx_max = 255;
            r.type = ranges.empty() ? (int)DmxRotationType::Index : (int)DmxRotationType::Spin;
            r.phys_from = ranges.empty() ? 0.0f : 1.0f;
            r.phys_to = ranges.empty() ? 360.0f : 60.0f;
            ranges.push_back(r);
        }
        base->AddASAPWork(rebuild, "DmxPrismAbility::OnPropertyGridChange::RotationCount");
        return 0;
    }
    int idx = -1;
    wxString field;
    if (IndexedField(rest, "Slot", idx, field) && idx < (int)prism.slots.size()) {
        DmxPrismSlot& s = prism.slots[idx];
        if (field == "Name") {
            s.name = event.GetValue().GetString().ToStdString();
        } else if (field == "Facets") {
            s.facets = std::clamp((int)lv, 0, DmxPrismAbility::MAX_FACETS);
        } else if (field == "Linear") {
            s.linear = event.GetValue().GetBool();
        } else if (field == "Min") {
            s.dmx_min = dmx();
        } else if (field == "Max") {
            s.dmx_max = dmx();
        } else {
            return -1;
        }
        base->AddASAPWork(change, "DmxPrismAbility::OnPropertyGridChange::Slot");
        return 0;
    }
    if (IndexedField(rest, "Rotation", idx, field) && idx >= 0 && idx < (int)prism.rotations.size()) {
        DmxChannelRange& r = prism.rotations[idx];
        if (field == "Type") {
            r.type = std::clamp((int)lv, 0, DMX_ROTATION_TYPE_COUNT - 1);
            base->AddASAPWork(rebuild, "DmxPrismAbility::OnPropertyGridChange::RotationType");
            return 0;
        } else if (field == "Min") {
            r.dmx_min = dmx();
        } else if (field == "Max") {
            r.dmx_max = dmx();
        } else if (field == "From") {
            r.phys_from = (float)value.GetDouble();
        } else if (field == "To") {
            r.phys_to = (float)value.GetDouble();
        } else {
            return -1;
        }
        base->AddASAPWork(change, "DmxPrismAbility::OnPropertyGridChange::Rotation");
        return 0;
    }
    return -1;
}

// ---- Dimmer ----

void AddDimmerProperties(wxPropertyGridInterface* grid, const DmxDimmerAbility& dimmer) {
    grid->Append(new wxPropertyCategory("Dimmer Properties", "DmxDimmerProperties"));

    auto p = grid->Append(new wxUIntProperty("Dimmer Channel", "MhDimmerChannel", dimmer.GetDimmerChannel()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 512);
    p->SetEditor("SpinCtrl");
}

int OnDimmerPropertyGridChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event, DmxDimmerAbility& dimmer, BaseObject* base) {
    if ("MhDimmerChannel" == event.GetPropertyName()) {
        dimmer.SetDimmerChannel((int)event.GetPropertyValue().GetLong());
        base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxDimmerAbility::OnPropertyGridChange::DMXDimmerChannel");
        return 0;
    }
    return -1;
}

// ---- Beam ----

void AddBeamProperties(wxPropertyGridInterface* grid, const DmxBeamAbility& beam) {
    grid->Append(new wxPropertyCategory("Beam Properties", "DmxBeamProperties"));

    auto p = grid->Append(new wxFloatProperty("Beam Display Length", "DmxBeamLength", beam.GetBeamLength()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 100);
    p->SetAttribute("Precision", 2);
    p->SetAttribute("Step", 0.1);
    p->SetEditor("SpinCtrl");

    p = grid->Append(new wxFloatProperty("Beam Display Width", "DmxBeamWidth", beam.GetBeamWidth()));
    p->SetAttribute("Min", 0.01);
    p->SetAttribute("Max", 150);
    p->SetAttribute("Precision", 2);
    p->SetAttribute("Step", 0.1);
    p->SetEditor("SpinCtrl");

    if (beam.SupportsOrient()) {
        p = grid->Append(new wxUIntProperty("Beam Orientation", "DmxBeamOrient", beam.GetBeamOrient()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 360);
        p->SetEditor("SpinCtrl");
    }

    if (beam.SupportsYOffset()) {
        p = grid->Append(new wxFloatProperty("Beam Y Offset", "DmxBeamYOffset", beam.GetBeamYOffset()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 500);
        p->SetAttribute("Precision", 1);
        p->SetAttribute("Step", 1);
        p->SetEditor("SpinCtrl");
    }
}

int OnBeamPropertyGridChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event, DmxBeamAbility& beam, BaseObject* base) {
    if ("DmxBeamLength" == event.GetPropertyName()) {
        beam.SetBeamLength((float)event.GetPropertyValue().GetDouble());
        base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxBeamAbility::OnBeamPropertyGridChange::DmxBeamLength");
        return 0;
    } else if ("DmxBeamWidth" == event.GetPropertyName()) {
        beam.SetBeamWidth((float)event.GetPropertyValue().GetDouble());
        base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxBeamAbility::OnBeamPropertyGridChange::DmxBeamWidth");
        return 0;
    } else if ("DmxBeamOrient" == event.GetPropertyName()) {
        beam.SetBeamOrient((int)event.GetPropertyValue().GetLong());
        base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxBeamAbility::OnBeamPropertyGridChange::DmxBeamOrient");
        return 0;
    } else if ("DmxBeamYOffset" == event.GetPropertyName()) {
        beam.SetBeamYOffset((float)event.GetPropertyValue().GetDouble());
        base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxBeamAbility::OnBeamPropertyGridChange::DmxBeamYOffset");
        return 0;
    }
    return -1;
}

// ---- Preset ----

void AddPresetProperties(wxPropertyGridInterface* grid, DmxPresetAbility& preset, int num_channels) {
    int fixedChannelSize = preset.GetPresetsCount();
    int maxChannelSize = num_channels;
    if (fixedChannelSize > num_channels) {
        fixedChannelSize = num_channels;
    }

    auto p = grid->Append(new wxUIntProperty("Number of Fixed Channels", "DmxPresetSize", fixedChannelSize));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", maxChannelSize);
    p->SetEditor("SpinCtrl");

    while (maxChannelSize < (int)preset.GetPresetsCount()) {
        preset.PopPreset();
    }

    auto const& presets = preset.GetPresetSettings();
    int index = 0;
    for (auto const& pre : presets) {
        auto sp = grid->AppendIn(p, new wxUIntProperty(wxString::Format("Fixed Channel %d DMX Channel", 1 + index),
                                                       wxString::Format("DmxPresetChannel%d", index), pre.DMXChannel));
        sp->SetAttribute("Min", 1);
        sp->SetAttribute("Max", maxChannelSize);
        sp->SetEditor("SpinCtrl");

        sp = grid->AppendIn(p, new wxUIntProperty(wxString::Format("Fixed Channel %d DMX Value", 1 + index),
                                                  wxString::Format("DmxPresetValue%d", index), pre.DMXValue));
        sp->SetAttribute("Min", 0);
        sp->SetAttribute("Max", 255);
        sp->SetEditor("SpinCtrl");

        grid->AppendIn(p, new wxStringProperty(wxString::Format("Fixed Channel %d Description", 1 + index),
                                               wxString::Format("DmxPresetDesc%d", index), pre.Description));
        ++index;
    }

    grid->Collapse("DmxPresetSize");
}

int OnPresetPropertyGridChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event, DmxPresetAbility& preset, int num_channels, BaseObject* base) {
    if ("DmxPresetSize" == event.GetPropertyName()) {
        int presetSize = (int)event.GetPropertyValue().GetInteger();
        if (presetSize > num_channels) {
            presetSize = num_channels;
        }
        while (presetSize < (int)preset.GetPresetsCount()) {
            preset.PopPreset();
        }
        int diff = presetSize - preset.GetPresetsCount();
        for (int i = 0; i < diff; i++) {
            preset.AddPreset(preset.GetPresetsCount() + 1, 0, "");
        }
        base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE |
                          OutputModelManager::WORK_RELOAD_PROPERTYGRID, "DmxPresetAbility::OnPropertyGridChange::DmxPresetSize");
        return 0;
    } else if (event.GetPropertyName().StartsWith("DmxPresetSize.DmxPresetChannel")) {
        int dxmVal = (int)event.GetPropertyValue().GetInteger();
        wxString namekey = event.GetPropertyName();
        namekey.Replace("DmxPresetSize.DmxPresetChannel", "");
        int index = wxAtoi(namekey);
        if (index >= 0 && index < (int)preset.GetPresetsCount()) {
            preset.SetPresetChannel(index, dxmVal);
            base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxPresetAbility::OnPropertyGridChange::DmxPresetChannel");
        }
    } else if (event.GetPropertyName().StartsWith("DmxPresetSize.DmxPresetValue")) {
        int dxmVal = (int)event.GetPropertyValue().GetInteger();
        wxString namekey = event.GetPropertyName();
        namekey.Replace("DmxPresetSize.DmxPresetValue", "");
        int index = wxAtoi(namekey);
        if (index >= 0 && index < (int)preset.GetPresetsCount()) {
            preset.SetPresetValue(index, dxmVal);
            base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxPresetAbility::OnPropertyGridChange::DmxPresetValue");
        }
    } else if (event.GetPropertyName().StartsWith("DmxPresetSize.DmxPresetDesc")) {
        auto dxmDesc = event.GetPropertyValue().GetString();
        wxString namekey = event.GetPropertyName();
        namekey.Replace("DmxPresetSize.DmxPresetDesc", "");
        int index = wxAtoi(namekey);
        if (index >= 0 && index < (int)preset.GetPresetsCount()) {
            preset.SetPresetDescription(index, dxmDesc.ToStdString());
            base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxPresetAbility::OnPropertyGridChange::DmxPresetDesc");
        }
    }
    return -1;
}

// ---- Color RGB ----

void AddColorRGBProperties(wxPropertyGridInterface* grid, const DmxColorAbilityRGB& color, bool pwm) {
    auto p = grid->Append(new wxUIntProperty("Red Channel", "DmxRedChannel", color.GetRedChannel()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 512);
    p->SetEditor("SpinCtrl");
    if (pwm) {
        p = grid->Append(new wxUIntProperty("   PWM Red Brightness", "DmxRedBrightness", color.GetRedBrightness()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 200);
        p->SetEditor("SpinCtrl");
        p = grid->Append(new wxFloatProperty("   PWM Red Gamma", "DmxRedGamma", color.GetRedGamma()));
        p->SetAttribute("Min", 0.1F);
        p->SetAttribute("Max", 5.0F);
        p->SetEditor("SpinCtrlDouble");
    }

    p = grid->Append(new wxUIntProperty("Green Channel", "DmxGreenChannel", color.GetGreenChannel()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 512);
    p->SetEditor("SpinCtrl");
    if (pwm) {
        p = grid->Append(new wxUIntProperty("   PWM Green Brightness", "DmxGreenBrightness", color.GetGreenBrightness()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 200);
        p->SetEditor("SpinCtrl");
        p = grid->Append(new wxFloatProperty("   PWM Green Gamma", "DmxGreenGamma", color.GetGreenGamma()));
        p->SetAttribute("Min", 0.1F);
        p->SetAttribute("Max", 5.0F);
        p->SetEditor("SpinCtrlDouble");
    }

    p = grid->Append(new wxUIntProperty("Blue Channel", "DmxBlueChannel", color.GetBlueChannel()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 512);
    p->SetEditor("SpinCtrl");
    if (pwm) {
        p = grid->Append(new wxUIntProperty("   PWM Blue Brightness", "DmxBlueBrightness", color.GetBlueBrightness()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 200);
        p->SetEditor("SpinCtrl");
        p = grid->Append(new wxFloatProperty("   PWM Blue Gamma", "DmxBlueGamma", color.GetBlueGamma()));
        p->SetAttribute("Min", 0.1F);
        p->SetAttribute("Max", 5.0F);
        p->SetEditor("SpinCtrlDouble");
    }

    p = grid->Append(new wxUIntProperty("White Channel", "DmxWhiteChannel", color.GetWhiteChannel()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 512);
    p->SetEditor("SpinCtrl");
    if (pwm) {
        p = grid->Append(new wxUIntProperty("   PWM White Brightness", "DmxWhiteBrightness", color.GetWhiteBrightness()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 200);
        p->SetEditor("SpinCtrl");
        p = grid->Append(new wxFloatProperty("   PWM White Gamma", "DmxWhiteGamma", color.GetWhiteGamma()));
        p->SetAttribute("Min", 0.1F);
        p->SetAttribute("Max", 5.0F);
        p->SetEditor("SpinCtrlDouble");
    }
}

int OnColorRGBPropertyGridChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event, DmxColorAbilityRGB& color, BaseObject* base) {
    std::string propName = event.GetPropertyName().ToStdString();

    if ("DmxRedChannel" == propName) {
        color.SetRedChannel((int)event.GetPropertyValue().GetLong());
    } else if ("DmxGreenChannel" == propName) {
        color.SetGreenChannel((int)event.GetPropertyValue().GetLong());
    } else if ("DmxBlueChannel" == propName) {
        color.SetBlueChannel((int)event.GetPropertyValue().GetLong());
    } else if ("DmxWhiteChannel" == propName) {
        color.SetWhiteChannel((int)event.GetPropertyValue().GetLong());
    } else if ("DmxRedBrightness" == propName) {
        color.SetRedBrightness((int)event.GetPropertyValue().GetLong());
    } else if ("DmxGreenBrightness" == propName) {
        color.SetGreenBrightness((int)event.GetPropertyValue().GetLong());
    } else if ("DmxBlueBrightness" == propName) {
        color.SetBlueBrightness((int)event.GetPropertyValue().GetLong());
    } else if ("DmxWhiteBrightness" == propName) {
        color.SetWhiteBrightness((int)event.GetPropertyValue().GetLong());
    } else if ("DmxRedGamma" == propName) {
        color.SetRedGamma((float)event.GetPropertyValue().GetDouble());
    } else if ("DmxGreenGamma" == propName) {
        color.SetGreenGamma((float)event.GetPropertyValue().GetDouble());
    } else if ("DmxBlueGamma" == propName) {
        color.SetBlueGamma((float)event.GetPropertyValue().GetDouble());
    } else if ("DmxWhiteGamma" == propName) {
        color.SetWhiteGamma((float)event.GetPropertyValue().GetDouble());
    } else {
        return -1;
    }
    base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxColorAbilityRGB::OnColorPropertyGridChange::" + propName);
    return 0;
}

// ---- Color CMY ----

void AddColorCMYProperties(wxPropertyGridInterface* grid, const DmxColorAbilityCMY& color, bool pwm) {
    auto p = grid->Append(new wxUIntProperty("Cyan Channel", "DmxCyanChannel", color.GetCyanChannel()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 512);
    p->SetEditor("SpinCtrl");

    p = grid->Append(new wxUIntProperty("Magenta Channel", "DmxMagentaChannel", color.GetMagentaChannel()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 512);
    p->SetEditor("SpinCtrl");

    p = grid->Append(new wxUIntProperty("Yellow Channel", "DmxYellowChannel", color.GetYellowChannel()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 512);
    p->SetEditor("SpinCtrl");

    p = grid->Append(new wxUIntProperty("White Channel", "DmxWhiteChannel", color.GetWhiteChannel()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 512);
    p->SetEditor("SpinCtrl");
}

int OnColorCMYPropertyGridChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event, DmxColorAbilityCMY& color, BaseObject* base) {
    std::string propName = event.GetPropertyName().ToStdString();

    if ("DmxCyanChannel" == propName) {
        color.SetCyanChannel((int)event.GetPropertyValue().GetLong());
    } else if ("DmxMagentaChannel" == propName) {
        color.SetMagentaChannel((int)event.GetPropertyValue().GetLong());
    } else if ("DmxYellowChannel" == propName) {
        color.SetYellowChannel((int)event.GetPropertyValue().GetLong());
    } else if ("DmxWhiteChannel" == propName) {
        color.SetWhiteChannel((int)event.GetPropertyValue().GetLong());
    } else {
        return -1;
    }
    base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxColorAbilityCMY::OnColorPropertyGridChange::" + propName);
    return 0;
}

// ---- Color Wheel ----

void AddColorWheelProperties(wxPropertyGridInterface* grid, const DmxColorAbilityWheel& color, bool pwm) {
    auto p = grid->Append(new wxUIntProperty("Color Wheel Channel", "DmxColorWheelChannel", color.GetWheelChannel()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 512);
    p->SetEditor("SpinCtrl");

    p = grid->Append(new wxUIntProperty("Dimmer Channel", "DmxDimmerChannel", color.GetDimmerChannel()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 512);
    p->SetEditor("SpinCtrl");
    p->SetHelpString("Optional DMX channel that when set will enable the dimmer when a color is selected on the color wheel. Set to 0 if dimmer is set directly.");

    p = grid->Append(new wxUIntProperty("Color Wheel Delay(ms)", "DmxColorWheelDelay", color.GetWheelDelay()));
    p->SetAttribute("Min", 0);
    p->SetAttribute("Max", 10000);
    p->SetEditor("SpinCtrl");

    p = grid->Append(new wxUIntProperty("Color Wheel Size", "DmxColorWheelSize", color.GetColorWheelColorSize()));
    p->SetAttribute("Min", 1);
    p->SetAttribute("Max", DmxColorAbilityWheel::MAX_COLORS);
    p->SetEditor("SpinCtrl");

    auto const& colors = color.GetWheelColorSettings();
    int index = 0;
    for (auto const& col : colors) {
        grid->AppendIn(p,
                       new wxColourProperty(wxString::Format("Color %d", 1 + index),
                                            wxString::Format("DmxColorWheelColor%d", index), xlColorToWxColour(col.color)));
        auto sp = grid->AppendIn(p,
            new wxUIntProperty(wxString::Format("Color %d DMX", 1 + index),
                wxString::Format("DmxColorWheelDMX%d", index), col.dmxValue));
        sp->SetAttribute("Min", 0);
        sp->SetAttribute("Max", 255);
        sp->SetEditor("SpinCtrl");
        ++index;
    }

    grid->Append(new wxBoolProperty("Split Colors", "DmxColorWheelSplit", color.IsSplit()))
        ->SetHelpString("The wheel moves smoothly with its channel: a value between two colours' DMX values shows both colours in the beam, as the wheel does when it stops between slots.");
    const auto& scrolls = color.GetScrolls();
    auto rp = grid->Append(new wxUIntProperty("Scroll Ranges", "DmxColorWheelScrollCount", (int)scrolls.size()));
    rp->SetAttribute("Min", 0);
    rp->SetAttribute("Max", DmxColorAbilityWheel::MAX_SCROLLS);
    rp->SetEditor("SpinCtrl");
    rp->SetHelpString("Slices of the colour wheel channel that spin the wheel continuously (wheel turns per minute; negative turns it backwards).");
    for (size_t i = 0; i < scrolls.size(); ++i) {
        const auto& r = scrolls[i];
        const wxString n = wxString::Format("DmxColorWheelScroll%d", (int)i);
        const wxString l = wxString::Format("Scroll %d ", (int)i + 1);
        AddDmxSpin(grid, rp, l + "DMX Min", n + "Min", r.dmx_min, 255);
        AddDmxSpin(grid, rp, l + "DMX Max", n + "Max", r.dmx_max, 255);
        AddPhysSpin(grid, rp, l + "Speed at Min (rpm)", n + "From", r.phys_from, -300, 300);
        AddPhysSpin(grid, rp, l + "Speed at Max (rpm)", n + "To", r.phys_to, -300, 300);
    }
}

int OnColorWheelPropertyGridChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event, DmxColorAbilityWheel& color, BaseObject* base) {
    {
        const wxString name = LastPart(event.GetPropertyName());
        const wxVariant& value = event.GetPropertyValue();
        const long lv = value.IsType("long") ? value.GetLong() : 0;
        if (name == "DmxColorWheelSplit") {
            color.SetSplit(value.GetBool());
            base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxColorAbility::OnColorPropertyGridChange::DmxColorWheelSplit");
            return 0;
        }
        auto& scrolls = color.GetScrolls();
        if (name == "DmxColorWheelScrollCount") {
            int count = std::clamp((int)lv, 0, DmxColorAbilityWheel::MAX_SCROLLS);
            scrolls.resize(std::min((int)scrolls.size(), count));
            while ((int)scrolls.size() < count) {
                DmxChannelRange r;
                r.type = (int)DmxRotationType::Spin;
                r.dmx_min = scrolls.empty() ? 128 : std::min(255, scrolls.back().dmx_max + 1);
                r.dmx_max = 255;
                r.phys_from = 1.0f;
                r.phys_to = 30.0f;
                scrolls.push_back(r);
            }
            base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE | OutputModelManager::WORK_RELOAD_PROPERTYGRID, "DmxColorAbility::OnColorPropertyGridChange::DmxColorWheelScrollCount");
            return 0;
        }
        int idx = -1;
        wxString field;
        if (IndexedField(name, "DmxColorWheelScroll", idx, field) && idx >= 0 && idx < (int)scrolls.size()) {
            DmxChannelRange& r = scrolls[idx];
            if (field == "Min") {
                r.dmx_min = std::clamp((int)lv, 0, 255);
            } else if (field == "Max") {
                r.dmx_max = std::clamp((int)lv, 0, 255);
            } else if (field == "From") {
                r.phys_from = (float)value.GetDouble();
            } else if (field == "To") {
                r.phys_to = (float)value.GetDouble();
            } else {
                return -1;
            }
            base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxColorAbility::OnColorPropertyGridChange::DmxColorWheelScroll");
            return 0;
        }
    }
    if ("DmxColorWheelChannel" == event.GetPropertyName()) {
        color.SetWheelChannel((int)event.GetPropertyValue().GetLong());
        base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxColorAbility::OnColorPropertyGridChange::DmxColorWheelChannel");
        return 0;
    } else if ("DmxDimmerChannel" == event.GetPropertyName()) {
        color.SetDimmerChannel((int)event.GetPropertyValue().GetLong());
        base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxColorAbility::OnColorPropertyGridChange::DmxDimmerChannel");
        return 0;
    } else if ("DmxColorWheelDelay" == event.GetPropertyName()) {
        color.SetWheelDelay((int)event.GetPropertyValue().GetLong());
        base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxColorAbility::OnColorPropertyGridChange::DmxColorWheelDelay");
        return 0;
    } else if ("DmxColorWheelSize" == event.GetPropertyName()) {
        int colorSize = (int)event.GetPropertyValue().GetInteger();
        while (colorSize < (int)color.GetColorWheelColorSize()) {
            color.PopColor();
        }
        int diff = colorSize - color.GetColorWheelColorSize();
        for (int i = 0; i < diff; i++) {
            auto lastValue = (color.GetLastColorDMX() + 50) % 255;
            color.AddWheelColor(xlRED, lastValue);
        }
        base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE |
                          OutputModelManager::WORK_RELOAD_PROPERTYGRID, "DmxColorAbility::OnColorPropertyGridChange::DmxColorWheelSize");
        return 0;
    } else if (event.GetPropertyName().StartsWith("DmxColorWheelSize.DmxColorWheelDMX")) {
        int dxmVal = (int)event.GetPropertyValue().GetInteger();
        wxString namekey = event.GetPropertyName();
        namekey.Replace("DmxColorWheelSize.DmxColorWheelDMX", "");
        int index = wxAtoi(namekey);
        if (index >= 0 && index < (int)color.GetColorWheelColorSize()) {
            color.SetWheelColorDMX(index, dxmVal);
            base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxColorAbility::OnColorPropertyGridChange::DmxColorWheelDMX");
        }
    } else if (event.GetPropertyName().StartsWith("DmxColorWheelSize.DmxColorWheelColor")) {
        wxColour wheelColour = *wxBLACK;
        wheelColour << event.GetProperty()->GetValue();
        wxString namekey = event.GetPropertyName();
        namekey.Replace("DmxColorWheelSize.DmxColorWheelColor", "");
        int index = wxAtoi(namekey);
        if (index >= 0 && index < (int)color.GetColorWheelColorSize()) {
            xlColor xc = wxColourToXlColor(wheelColour);
            color.SetWheelColor(index, xc);
            event.GetProperty()->SetValue(WXVARIANT(xlColorToWxColour(xc)));
            base->AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "DmxColorAbility::OnColorPropertyGridChange::DmxColorWheelColor");
        }
    }
    return -1;
}

} // namespace DmxAbilityPropertyHelpers
