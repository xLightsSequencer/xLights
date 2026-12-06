#pragma once

/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// The settings key a property of resources/effectmetadata/*.json is saved
// under, e.g. E_SLIDER_Bars_BarCount, E_TEXTCTRL_Bars_Cycles, B_CHOICE_BufferStyle.
//
// The panels build the same key from the control's window name, so these
// copies must stay in step with this one: JsonEffectPanel::BuildPropertyRow /
// GetEffectString (desktop) and PropertyMetadata.controlTypePrefix in
// src-iPad/Metadata/EffectMetadata.swift.

#include <string>

#include <nlohmann/json.hpp>

namespace EffectMetadataKeys {

// "E_" for an effect; the shared panels' files name their own ("B_", "C_", "T_").
inline std::string FilePrefix(const nlohmann::json& metadata) {
    if (metadata.is_object() && metadata.contains("prefix") && metadata["prefix"].is_string()) {
        std::string p = metadata["prefix"].get<std::string>();
        if (!p.empty()) return p;
    }
    return "E_";
}

inline int Divisor(const nlohmann::json& prop) {
    if (prop.is_object() && prop.contains("divisor") && prop["divisor"].is_number()) {
        int d = prop["divisor"].get<int>();
        return d > 1 ? d : 1;
    }
    return 1;
}

// SLIDER, TEXTCTRL, CHECKBOX, CHOICE, ... An explicit settingPrefix wins. A
// slider with a divisor saves its text box (the shown value) unless
// settingPrefix is SLIDER, which saves the raw slider integer.
inline std::string ControlTypePrefix(const nlohmann::json& prop) {
    if (prop.contains("settingPrefix") && prop["settingPrefix"].is_string()) {
        std::string sp = prop["settingPrefix"].get<std::string>();
        if (!sp.empty()) return sp;
    }
    const std::string ct = prop.contains("controlType") && prop["controlType"].is_string() ? prop["controlType"].get<std::string>() : std::string("slider");
    if (ct == "slider") return Divisor(prop) > 1 ? "TEXTCTRL" : "SLIDER";
    if (ct == "checkbox" || ct == "togglebutton") return "CHECKBOX";
    if (ct == "choice" || ct == "combobox") return "CHOICE";
    if (ct == "spin") return "SPINCTRL";
    if (ct == "text") return "TEXTCTRL";
    // The desktop names these windows ID_FILEPICKERCTRL_ / ID_COLOURPICKERCTRL_,
    // and the effects read E_FILEPICKERCTRL_<id> (Glediator, VU Meter).
    if (ct == "filepicker") return "FILEPICKERCTRL";
    if (ct == "fontpicker") return "FONTPICKER";
    if (ct == "colourpicker") return "COLOURPICKERCTRL";
    return "TEXTCTRL";
}

inline std::string SettingKey(const std::string& filePrefix, const nlohmann::json& prop) {
    return filePrefix + ControlTypePrefix(prop) + "_" + prop.value("id", std::string());
}

inline std::string SettingKey(const nlohmann::json& metadata, const nlohmann::json& prop) {
    return SettingKey(FilePrefix(metadata), prop);
}

// The value curve that animates the property ("valueCurve": true).
inline std::string ValueCurveKey(const std::string& filePrefix, const std::string& id) {
    return filePrefix + "VALUECURVE_" + id;
}

} // namespace EffectMetadataKeys
