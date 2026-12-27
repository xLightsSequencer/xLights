/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "sequencer/BufferPanel.h"

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <vector>

#include "effects/BufferStyles.h"
#include "models/Model.h"
#include "models/ModelGroup.h"
#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "render/PixelBuffer.h"
#include "effectpanels/EffectPanelManager.h"
#include "effectpanels/EffectPanelUtils.h"
#include "sequencer/MainSequencer.h"
#include "sequencer/SubBufferPanel.h"
#include "xLightsMain.h"
#include "xLightsApp.h"
#include "settings/XLightsConfigAdapter.h"

namespace {
nlohmann::json LoadBufferMetadata() {
    std::string metaDir = EffectPanelManager::GetMetadataDirectory();
    if (metaDir.empty()) return {};
    return JsonEffectPanel::LoadMetadata(metaDir + "/shared/Buffer.json");
}

// Roto-Zoom presets (in legacy display order).
const wxString ROTOZOOM_PRESETS[] = {
    "",
    "None - Reset",
    "1 Rev CW",
    "1 Rev CCW",
    "Explode",
    "Collapse",
    "Explode + Spin CW",
    "Shake",
    "Spin CW Accelerate"
};
} // namespace

BufferPanel::BufferPanel(wxWindow* parent, wxWindowID /*id*/,
                         const wxPoint& /*pos*/, const wxSize& /*size*/) :
    JsonEffectPanel(parent, LoadBufferMetadata(), /*deferBuild*/ true) {
    BuildFromJson(metadata_);

    SetName("Buffer");

    // Restore the 'Reset panel when changing effects' preference.
    auto* config = GetXLightsConfig();
    bool reset = true;
    if (config) config->Read("xLightsResetBufferPanel", &reset, true);
    if (_resetBufferPanelCheck) _resetBufferPanelCheck->SetValue(reset);

    // Bind events on the framework-built choices that drive visibility /
    // camera / stagger enable logic.
    if (auto* bufferStyle = GetPropertyInfo("BufferStyle")) {
        if (bufferStyle->choice) {
            bufferStyle->choice->Bind(wxEVT_CHOICE, &BufferPanel::OnBufferStyleChoiceSelect, this);
        }
    }
    if (auto* xform = GetPropertyInfo("BufferTransform")) {
        if (xform->choice) {
            xform->choice->Bind(wxEVT_CHOICE, &BufferPanel::OnBufferTransformSelect, this);
        }
    }

#ifdef __WXOSX__
    // The longest text of the transformations and the default 150 of the sliders
    // would give a narrow panel a horizontal scroll bar.
    for (const char* id : { "BufferTransform", "Blur", "Rotation", "Rotations", "PivotPointX", "PivotPointY",
                            "Zoom", "ZoomQuality", "XRotation", "XPivot", "YRotation", "YPivot" }) {
        if (auto* info = GetPropertyInfo(id)) {
            if (info->choice) info->choice->SetMinSize(FromDIP(wxSize(150, -1)));
            if (info->slider) info->slider->SetMinSize(FromDIP(wxSize(100, -1)));
        }
    }
#endif

    ValidateWindow();
    SetMinSize(wxSize(50, 50));
}

wxWindow* BufferPanel::CreateCustomControl(wxWindow* parentWin, wxSizer* sizer,
                                            const nlohmann::json& prop, int /*cols*/) {
    std::string id = prop.value("id", "");
    if (id == "ResetPanelRow") return BuildResetPanelRow(parentWin, sizer);
    if (id == "SubBuffer") return BuildSubBufferRow(parentWin, sizer);
    if (id == "RotoZoomPreset") return BuildRotoZoomPresetRow(parentWin, sizer);
    return nullptr;
}

wxWindow* BufferPanel::BuildResetPanelRow(wxWindow* parentWin, wxSizer* sizer) {
    _resetBufferPanelCheck = new wxCheckBox(parentWin, wxNewId(),
                                             "Reset panel when changing effects",
                                             wxDefaultPosition, wxDefaultSize, 0,
                                             wxDefaultValidator,
                                             _T("IDD_CHECKBOX_ResetBufferPanel"));
    _resetBufferPanelCheck->SetValue(true);
    sizer->Add(_resetBufferPanelCheck, 0, wxALL | wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL, 2);
    _resetBufferPanelCheck->Bind(wxEVT_CHECKBOX, &BufferPanel::OnResetBufferPanelClick, this);
    return _resetBufferPanelCheck;
}

wxWindow* BufferPanel::BuildSubBufferRow(wxWindow* parentWin, wxSizer* sizer) {
    // The SubBufferPanel is a live-preview rectangle editor that already
    // exposes xlCustomControl semantics with hardcoded name "ID_CUSTOM_SubBuffer",
    // so the ApplySetting restore path finds it automatically.
    auto* panelParent = dynamic_cast<wxPanel*>(parentWin);
    if (panelParent == nullptr) panelParent = reinterpret_cast<wxPanel*>(parentWin);
    subBufferPanel = new SubBufferPanel(panelParent, /*usevc*/ true, wxID_ANY,
                                         wxDefaultPosition, wxDefaultSize, 0);
    // Match the legacy 30dlg-unit minimum so the natural content size stays
    // small — the surrounding growable-row logic stretches it to fill the
    // tab page when there's space, and it collapses to the minimum when the
    // user resizes the panel smaller without forcing a perpetual scrollbar.
    subBufferPanel->SetMinSize(wxDLG_UNIT(parentWin, wxSize(30, 30)));

    Connect(subBufferPanel->GetId(), SUBBUFFER_RANGE_CHANGED,
            (wxObjectEventFunction)&BufferPanel::HandleCommandChange);

    sizer->Add(subBufferPanel, 1, wxALL | wxEXPAND, 2);
    return subBufferPanel;
}

wxWindow* BufferPanel::BuildRotoZoomPresetRow(wxWindow* parentWin, wxSizer* sizer) {
    auto* row = new wxFlexGridSizer(0, 2, 0, 0);
    row->AddGrowableCol(1);

    auto* label = new wxStaticText(parentWin, wxID_ANY, "Preset");
    row->Add(label, 0, wxALL | wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL, 2);

    _rotoZoomPresetChoice = new BulkEditChoice(parentWin, wxNewId(),
                                                wxDefaultPosition, wxDefaultSize,
                                                0, nullptr, 0, wxDefaultValidator,
                                                _T("IDD_CHOICE_RotoZoomPreset"));
    // The preset picker is a UI-only action dropdown — selecting an entry
    // mutates several other sliders / value curves in this panel. Bulk Edit
    // would need to replay those mutations into each target effect's settings
    // map, which isn't supported by the generic bulk-edit path. Disable it
    // rather than offer a menu item that silently does nothing useful.
    _rotoZoomPresetChoice->SetSupportsBulkEdit(false);
    for (const auto& p : ROTOZOOM_PRESETS) {
        _rotoZoomPresetChoice->Append(p);
    }
    _rotoZoomPresetChoice->SetSelection(0);
    row->Add(_rotoZoomPresetChoice, 1, wxALL | wxEXPAND, 2);
    _rotoZoomPresetChoice->Bind(wxEVT_CHOICE, &BufferPanel::OnPresetSelect, this);

    sizer->Add(row, 1, wxALL | wxEXPAND, 2);
    return _rotoZoomPresetChoice;
}

void BufferPanel::OnResetBufferPanelClick(wxCommandEvent& /*event*/) {
    auto* config = GetXLightsConfig();
    if (config && _resetBufferPanelCheck) {
        config->Write("xLightsResetBufferPanel", _resetBufferPanelCheck->IsChecked());
    }
}

void BufferPanel::OnBufferTransformSelect(wxCommandEvent& event) {
    ValidateWindow();
    // Must Skip so HandleCommandChange on the parent fires and the save
    // timer starts — otherwise the user's choice is silently discarded.
    event.Skip();
}

void BufferPanel::OnBufferStyleChoiceSelect(wxCommandEvent& event) {
    UpdateCameraForBufferStyle();
    ValidateWindow();
    // Must Skip so HandleCommandChange on the parent fires and the save
    // timer starts — otherwise the user's choice is silently discarded.
    event.Skip();
}

// Give each selected effect the camera UpdateCameraForBufferStyle() would show for it.
bool BufferPanel::BulkEditApplySetting(const std::string& rawId, const std::string& value, ValueCurve* /*vc*/, const std::string& /*vcid*/) {
    if (rawId != "ID_CHOICE_BufferStyle") return false;

    xLightsFrame* frame = xLightsApp::GetFrame();
    frame->GetMainSequencer()->ApplyCallbackToSelected("", [frame, &value](Effect* e) -> bool {
        SettingsMap& settings = e->GetSettings();
        const std::string before = settings.AsString();
        const bool wasCamera = BufferStyles::CanRenderBufferUseCamera(settings.Get("B_CHOICE_BufferStyle", "Default"));
        settings["B_CHOICE_BufferStyle"] = value;
        if (!BufferStyles::CanRenderBufferUseCamera(value)) {
            settings.erase("B_CHOICE_PerPreviewCamera");
        } else if (!wasCamera) {
            settings.erase("B_CHOICE_PerPreviewCamera");
            Model* model = frame->GetModel(e->GetParentEffectLayer()->GetParentElement()->GetModelName());
            if (auto* group = dynamic_cast<ModelGroup*>(model)) {
                settings["B_CHOICE_PerPreviewCamera"] = group->GetDefaultCamera();
            }
        }
        if (settings.AsString() == before) return false;
        e->IncrementChangeCount();
        return true;
    });
    UpdateCameraForBufferStyle();
    return true;
}

void BufferPanel::UpdateCameraForBufferStyle() {
    auto* bsInfo = GetPropertyInfo("BufferStyle");
    auto* camInfo = GetPropertyInfo("PerPreviewCamera");
    if (!bsInfo || !camInfo || !bsInfo->choice || !camInfo->choice) {
        return;
    }

    std::string bs = bsInfo->choice->GetStringSelection().ToStdString();
    bool prevWasCamera = BufferStyles::CanRenderBufferUseCamera(_prevBufferStyle);
    if (BufferStyles::CanRenderBufferUseCamera(bs)) {
        wxString currentCamera = camInfo->choice->GetStringSelection();

        camInfo->choice->Clear();
        camInfo->choice->Append("2D");
        xLightsFrame* frame = xLightsApp::GetFrame();
        if (frame) {
            for (int i = 0; i < frame->viewpoint_mgr.GetNum3DCameras(); ++i) {
                camInfo->choice->Append(frame->viewpoint_mgr.GetCamera3D(i)->GetName());
            }
        }

        // Only preserve the existing selection when coming from another camera
        // style (e.g. toggling Per Preview <-> Per Model Per Preview) — otherwise
        // "2D" here is just the placeholder a non-camera style forces below, not
        // a real user choice, and the group's Default Camera should win.
        if (prevWasCamera && camInfo->choice->FindString(currentCamera) != wxNOT_FOUND && !currentCamera.empty()) {
            camInfo->choice->SetStringSelection(currentCamera);
        } else {
            camInfo->choice->SetStringSelection(_defaultCamera);
        }
    } else {
        camInfo->choice->SetStringSelection("2D");
    }
    _prevBufferStyle = bs;
}

void BufferPanel::UpdateBufferStyles(const Model* model) {
    auto* info = GetPropertyInfo("BufferStyle");
    if (!info || !info->choice) return;

    wxString sel = info->choice->GetStringSelection();
    info->choice->Clear();
    if (model != nullptr) {
        for (const auto& it : model->GetBufferStyles()) {
            info->choice->Append(it);
        }
        _mg = model->GetDisplayAs() == DisplayAsType::ModelGroup;
        sel = model->AdjustBufferStyle(sel.ToStdString());
    } else {
        _mg = false;
    }
    if (info->choice->IsEmpty()) {
        info->choice->Append("Default");
        info->choice->Append("Per Preview");
        info->choice->Append("As Pixel");
    }
    info->choice->SetStringSelection(sel);
    // Programmatic — doesn't fire OnBufferStyleChoiceSelect, so track it directly.
    _prevBufferStyle = info->choice->GetStringSelection().ToStdString();
}

void BufferPanel::UpdateCamera(const Model* model) {
    auto* info = GetPropertyInfo("PerPreviewCamera");
    if (!info || !info->choice) return;

    _defaultCamera = "2D";
    info->choice->SetStringSelection("2D");
    if (model != nullptr) {
        auto mg = dynamic_cast<const ModelGroup*>(model);
        if (mg != nullptr) {
            info->choice->SetStringSelection(mg->GetDefaultCamera());
            _defaultCamera = mg->GetDefaultCamera();
        }
        _mg = model->GetDisplayAs() == DisplayAsType::ModelGroup;
    } else {
        _mg = false;
    }
}

void BufferPanel::SetDefaultControls(const Model* model, bool optionbased) {
    bool reset = !optionbased || (_resetBufferPanelCheck && _resetBufferPanelCheck->GetValue());
    if (!reset) {
        ValidateWindow();
        return;
    }

    // Framework defaults reset all standard rows (sliders, choices, spin,
    // checkboxes) to their JSON defaults.
    JsonEffectPanel::SetDefaultParameters();

    UpdateBufferStyles(model);
    UpdateCamera(model);

    if (subBufferPanel) subBufferPanel->SetDefaults();
    if (_rotoZoomPresetChoice) _rotoZoomPresetChoice->SetSelection(0);

    ValidateWindow();
}

void BufferPanel::ValidateWindow() {
    JsonEffectPanel::ValidateWindow();

    auto* bsInfo = GetPropertyInfo("BufferStyle");
    auto* camInfo = GetPropertyInfo("PerPreviewCamera");
    auto* staggerInfo = GetPropertyInfo("BufferStagger");
    if (!bsInfo || !bsInfo->choice) return;

    std::string bs = bsInfo->choice->GetStringSelection().ToStdString();

    if (camInfo && camInfo->choice) {
        bool cameraActive = (bs == "Per Preview" || bs == "Per Model Per Preview");
        camInfo->choice->Enable(cameraActive);
    }

    if (staggerInfo && staggerInfo->spinCtrl) {
        // Only some ModelGroup shapes support stagger.
        bool staggerOk = _mg && (bs == "Horizontal Stack" || bs == "Vertical Stack");
        staggerInfo->spinCtrl->Enable(staggerOk);
    }
}

wxString BufferPanel::GetBufferString() {
    // Framework's GetEffectString honours suppressIfDefault on every property.
    // Swap the E_ prefix for B_ to match the legacy Buffer panel output.
    wxString s = JsonEffectPanel::GetEffectString();
    s.Replace(",E_", ",B_");
    if (s.StartsWith("E_")) {
        s = "B_" + s.Mid(2);
    }

    // SubBufferPanel is a custom widget, not in properties_, so append
    // its value explicitly with the legacy B_CUSTOM_SubBuffer key.
    if (subBufferPanel) {
        wxString subB = subBufferPanel->GetValue();
        if (!subB.empty()) {
            if (!s.empty() && !s.EndsWith(",")) s += ",";
            s += "B_CUSTOM_SubBuffer=" + subB + ",";
        }
    }

    return s;
}

void BufferPanel::OnPresetSelect(wxCommandEvent& event) {
    // Must Skip so HandleCommandChange on the parent panel fires and the
    // save timer captures all the slider/VC mutations below.
    event.Skip();
    if (!_rotoZoomPresetChoice) return;
    wxString preset = _rotoZoomPresetChoice->GetStringSelection();
    // The blank entry is the idle state — programmatic reselection after a
    // preset fires this handler too, and must be a no-op so it doesn't wipe
    // the values the preset just applied.
    if (preset.IsEmpty()) return;

    // Helper lookups into the framework-built controls. Both int and float
    // sliders are SLIDER-primary (info->slider + info->buddyText). For float
    // sliders the slider holds the raw integer (value * divisor) and the
    // buddy text displays the formatted float.
    auto setIntValue = [this](const char* propId, int value) {
        auto* info = GetPropertyInfo(propId);
        if (info == nullptr) return;
        if (info->slider) info->slider->SetValue(value);
        if (info->buddyText) static_cast<wxTextCtrl*>(info->buddyText)->SetValue(wxString::Format("%d", value));
    };
    auto setFloatValue = [this](const char* propId, double value) {
        auto* info = GetPropertyInfo(propId);
        if (info == nullptr) return;
        int scaled = static_cast<int>(value * info->divisor);
        if (info->slider) info->slider->SetValue(scaled);
        if (info->buddyText) static_cast<wxTextCtrl*>(info->buddyText)->SetValue(wxString::Format("%.1f", value));
    };
    auto vcSetRamp = [this](const char* propId, double p1, double p2, bool active = true) {
        auto* info = GetPropertyInfo(propId);
        if (info == nullptr || info->valueCurveBtn == nullptr) return;
        info->valueCurveBtn->GetValue()->SetType("Ramp");
        info->valueCurveBtn->GetValue()->SetParameter1(p1);
        info->valueCurveBtn->GetValue()->SetParameter2(p2);
        info->valueCurveBtn->SetActive(active);
    };
    auto vcClear = [this](const char* propId) {
        auto* info = GetPropertyInfo(propId);
        if (info == nullptr || info->valueCurveBtn == nullptr) return;
        info->valueCurveBtn->GetValue()->SetDefault();
        info->valueCurveBtn->SetActive(false);
    };

    // Reset everything Roto-Zoom related first, then apply preset overrides.
    setFloatValue("Zoom", 1.0);
    setIntValue("PivotPointX", 50);
    setIntValue("PivotPointY", 50);
    setIntValue("Rotation", 0);
    setFloatValue("Rotations", 0.0);
    setIntValue("ZoomQuality", 1);
    setIntValue("XPivot", 50);
    setIntValue("YPivot", 50);
    setIntValue("XRotation", 0);
    setIntValue("YRotation", 0);

    for (const char* p : { "Zoom", "PivotPointX", "PivotPointY", "Rotation", "Rotations",
                           "XPivot", "YPivot", "XRotation", "YRotation" }) {
        vcClear(p);
    }

    if (preset == "None - Reset") {
        // nothing more to do
    } else if (preset == "1 Rev CW") {
        setFloatValue("Rotations", 1.0);
        vcSetRamp("Rotation", 0, 100);
        setIntValue("ZoomQuality", 2);
    } else if (preset == "1 Rev CCW") {
        setFloatValue("Rotations", 1.0);
        vcSetRamp("Rotation", 100, 0);
        setIntValue("ZoomQuality", 2);
    } else if (preset == "Explode") {
        vcSetRamp("Zoom", 0, 10);
    } else if (preset == "Collapse") {
        vcSetRamp("Zoom", 10, 0);
    } else if (preset == "Explode + Spin CW") {
        vcSetRamp("Zoom", 0, 10);
        setFloatValue("Rotations", 1.0);
        vcSetRamp("Rotation", 0, 100);
        setIntValue("ZoomQuality", 2);
    } else if (preset == "Shake") {
        setFloatValue("Rotations", 1.0);
        if (auto* info = GetPropertyInfo("Rotation"); info && info->valueCurveBtn) {
            auto* vc = info->valueCurveBtn->GetValue();
            vc->SetType("Sine");
            vc->SetParameter1(0);
            vc->SetParameter2(10);
            vc->SetParameter3(50);
            vc->SetParameter4(25);
            vc->SetWrap(true);
            info->valueCurveBtn->SetActive(true);
        }
        setIntValue("ZoomQuality", 2);
    } else if (preset == "Spin CW Accelerate") {
        vcSetRamp("Rotation", 0, 100);
        vcSetRamp("Rotations", 0, 10);
        setIntValue("ZoomQuality", 2);
    }

    _rotoZoomPresetChoice->SetSelection(0);
    if (auto* rotOrder = GetPropertyInfo("RZ_RotationOrder"); rotOrder && rotOrder->choice) {
        rotOrder->choice->SetSelection(0);
    }
    ValidateWindow();
}
