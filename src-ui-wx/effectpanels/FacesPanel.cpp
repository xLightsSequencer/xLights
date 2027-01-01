/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "FacesPanel.h"

#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/radiobut.h>
#include <wx/sizer.h>
#include <wx/slider.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include "shared/controls/BulkEditControls.h"
#include "effects/FacesEffect.h"
#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "sequencer/MainSequencer.h"
#include "xLightsApp.h"
#include "xLightsMain.h"
#include "models/Model.h"
#include "models/ModelGroup.h"
#include "models/SubModel.h"
#include "render/SequenceElements.h"

FacesPanel::FacesPanel(wxWindow* parent, const nlohmann::json& metadata)
    : JsonEffectPanel(parent, metadata, /*deferBuild*/ true) {
    BuildFromJson(metadata);
    ValidateWindow();

    // Fired by the user only, not when an effect is loaded into the panel.
    auto* faceChoice = dynamic_cast<wxChoice*>(
        wxWindow::FindWindowByName("ID_CHOICE_Faces_FaceDefinition", this));
    if (faceChoice != nullptr) {
        faceChoice->Bind(wxEVT_CHOICE, [this](wxCommandEvent& e) {
            OnFaceDefinitionChosen();
            e.Skip();
        });
    }
}

wxWindow* FacesPanel::CreateCustomControl(wxWindow* parentWin, wxSizer* sizer,
                                           const nlohmann::json& prop, int cols) {
    std::string id = prop.value("id", "");

    if (id == "Faces_MouthMovements") {
        return BuildMouthMovements(parentWin, sizer);
    }
    if (id == "Faces_TransparentBlackRow") {
        return BuildTransparentBlackRow(parentWin, sizer);
    }
    return nullptr;
}

wxWindow* FacesPanel::BuildMouthMovements(wxWindow* parentWin, wxSizer* sizer) {
    // 2-column grid: radio button on the left, paired choice on the right.
    // Mirrors the legacy layout of the Mouth Movements static box.
    auto* grid = new wxFlexGridSizer(0, 2, 0, 0);
    grid->AddGrowableCol(1);

    // --- Phoneme row ---
    _radioPhoneme = new wxRadioButton(parentWin, wxNewId(), _("Phoneme"),
                                       wxDefaultPosition, wxDefaultSize,
                                       wxRB_GROUP, wxDefaultValidator,
                                       _T("IDD_RADIOBUTTON_Faces_Phoneme"));
    _radioPhoneme->SetValue(true);
    grid->Add(_radioPhoneme, 0, wxALL | wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL, 5);

    _phonemeChoice = new BulkEditChoice(parentWin, wxNewId(),
                                         wxDefaultPosition, wxDefaultSize,
                                         0, nullptr, 0, wxDefaultValidator,
                                         _T("ID_CHOICE_Faces_Phoneme"));
    _phonemeChoice->Append("AI");
    _phonemeChoice->Append("E");
    _phonemeChoice->Append("FV");
    _phonemeChoice->Append("L");
    _phonemeChoice->Append("MBP");
    _phonemeChoice->Append("O");
    _phonemeChoice->Append("U");
    _phonemeChoice->Append("WQ");
    _phonemeChoice->Append("etc");
    _phonemeChoice->Append("rest");
    _phonemeChoice->Append("(off)");
    _phonemeChoice->SetSelection(0);
    AddChoice(grid, _phonemeChoice, 5, true);

    // --- Timing Track row ---
    _radioTiming = new wxRadioButton(parentWin, wxNewId(), _("Timing Track"),
                                      wxDefaultPosition, wxDefaultSize,
                                      0, wxDefaultValidator,
                                      _T("IDD_RADIOBUTTON_Faces_TimingTrack"));
    grid->Add(_radioTiming, 0, wxALL | wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL, 5);

    _timingTrackChoice = new BulkEditChoice(parentWin, wxNewId(),
                                             wxDefaultPosition, wxDefaultSize,
                                             0, nullptr, 0, wxDefaultValidator,
                                             _T("ID_CHOICE_Faces_TimingTrack"));
    AddChoice(grid, _timingTrackChoice, 5, true);

    sizer->Add(grid, 1, wxALL | wxEXPAND, 0);

    // Either radio toggles the enabled state of both paired choices.
    _radioPhoneme->Bind(wxEVT_RADIOBUTTON, [this](wxCommandEvent& e) {
        UpdateMouthMovementEnable();
        e.Skip();
    });
    _radioTiming->Bind(wxEVT_RADIOBUTTON, [this](wxCommandEvent& e) {
        UpdateMouthMovementEnable();
        e.Skip();
    });
    // Right-click "Bulk Edit" on a radio switches all selected Faces effects to that source.
    _radioPhoneme->Bind(wxEVT_RIGHT_DOWN, [this](wxMouseEvent&) {
        ShowExclusiveSourceBulkEditMenu(this, _radioPhoneme, _phonemeChoice, "Faces",
                                        "E_CHOICE_Faces_Phoneme", "E_CHOICE_Faces_TimingTrack",
                                        [this]() { UpdateMouthMovementEnable(); });
    });
    _radioTiming->Bind(wxEVT_RIGHT_DOWN, [this](wxMouseEvent&) {
        ShowExclusiveSourceBulkEditMenu(this, _radioTiming, _timingTrackChoice, "Faces",
                                        "E_CHOICE_Faces_TimingTrack", "E_CHOICE_Faces_Phoneme",
                                        [this]() { UpdateMouthMovementEnable(); });
    });

    return _phonemeChoice;
}

wxWindow* FacesPanel::BuildTransparentBlackRow(wxWindow* parentWin, wxSizer* sizer) {
    // Single 1-col slot in the parent — build a horizontal 3-col sub-grid
    // holding the checkbox, the brightness-threshold slider, and the text
    // buddy so they read as a single visually-linked row (matches legacy).
    auto* row = new wxFlexGridSizer(0, 3, 0, 0);
    row->AddGrowableCol(1);

    _transparentBlackCheck = new BulkEditCheckBox(parentWin, wxNewId(),
                                                   _("Transparent Black"),
                                                   wxDefaultPosition, wxDefaultSize,
                                                   0, wxDefaultValidator,
                                                   _T("ID_CHECKBOX_Faces_TransparentBlack"));
    _transparentBlackCheck->SetValue(false);
    row->Add(_transparentBlackCheck, 0, wxALL | wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL, 5);

    auto* slider = new BulkEditSlider(parentWin, wxNewId(), 0, 0, 300,
                                       wxDefaultPosition, wxDefaultSize,
                                       0, wxDefaultValidator,
                                       _T("IDD_SLIDER_Faces_TransparentBlack"));
    row->Add(slider, 1, wxALL | wxEXPAND, 5);

    auto* textCtrl = new BulkEditTextCtrl(parentWin, wxNewId(), _T("0"),
                                           wxDefaultPosition,
                                           wxDLG_UNIT(parentWin, wxSize(20, -1)),
                                           wxTE_RIGHT, wxDefaultValidator,
                                           _T("ID_TEXTCTRL_Faces_TransparentBlack"));
    textCtrl->SetMaxLength(5);
    row->Add(textCtrl, 0, wxALL | wxALIGN_CENTER_VERTICAL, 5);

    sizer->Add(row, 1, wxALL | wxEXPAND, 0);
    return _transparentBlackCheck;
}

void FacesPanel::UpdateMouthMovementEnable() {
    if (_radioPhoneme == nullptr || _radioTiming == nullptr) return;
    bool phonemeMode = _radioPhoneme->GetValue();
    if (_phonemeChoice) _phonemeChoice->Enable(phonemeMode);
    if (_timingTrackChoice) _timingTrackChoice->Enable(!phonemeMode);
}

void FacesPanel::ValidateWindow() {
    // First run the JSON-driven visibility rules (Outline → UseState etc.).
    JsonEffectPanel::ValidateWindow();
    // Then re-apply the mouth-movement enable state so it survives the base
    // class running through visibility rules on the surrounding controls.
    UpdateMouthMovementEnable();
}

void FacesPanel::SetDefaultParameters() {
    JsonEffectPanel::SetDefaultParameters();
    // The metadata default "Default" is not listed when the model has faces;
    // fall back to the first face rather than keeping the previous selection.
    auto* faceChoice = dynamic_cast<wxChoice*>(
        wxWindow::FindWindowByName("ID_CHOICE_Faces_FaceDefinition", this));
    if (faceChoice != nullptr && faceChoice->GetCount() > 0 && faceChoice->FindString("Default") == wxNOT_FOUND) {
        faceChoice->SetSelection(0);
    }
    if (_radioPhoneme) _radioPhoneme->SetValue(true);
    if (_radioTiming) _radioTiming->SetValue(false);
    if (_phonemeChoice) _phonemeChoice->SetStringSelection("AI");
    if (_timingTrackChoice) {
        if (_timingTrackChoice->GetCount() > 0) _timingTrackChoice->SetSelection(0);
    }
    if (_transparentBlackCheck) _transparentBlackCheck->SetValue(false);
    UpdateMouthMovementEnable();
}

void FacesPanel::OnFaceDefinitionChosen() {
    auto* faceChoice = dynamic_cast<wxChoice*>(
        wxWindow::FindWindowByName("ID_CHOICE_Faces_FaceDefinition", this));
    auto* outline = dynamic_cast<wxCheckBox*>(
        wxWindow::FindWindowByName("ID_CHECKBOX_Faces_Outline", this));
    auto* useState = dynamic_cast<wxChoice*>(
        wxWindow::FindWindowByName("ID_CHOICE_Faces_UseState", this));
    if (faceChoice == nullptr || outline == nullptr || useState == nullptr || _modelName.empty()) return;

    SettingsMap settings;
    if (outline->GetValue()) settings["E_CHECKBOX_Faces_Outline"] = "1";
    if (!useState->GetStringSelection().empty()) {
        settings["E_CHOICE_Faces_UseState"] = useState->GetStringSelection().ToStdString();
    }
    Model* model = xLightsApp::GetFrame()->AllModels[_modelName];
    if (!FacesEffect::ApplyFaceChange(settings, model, faceChoice->GetStringSelection().ToStdString())) return;

    outline->SetValue(std::as_const(settings).Get("E_CHECKBOX_Faces_Outline", "") == "1");
    useState->SetStringSelection(std::as_const(settings).Get("E_CHOICE_Faces_UseState", ""));
    ValidateWindow();
}

// Same exclusive pair as the State panel: only one of Phoneme / TimingTrack is stored.
// Leaving both would make the phoneme win the mouth shape while "suppress when not
// singing" still follows the timing track.
bool FacesPanel::BulkEditApplySetting(const std::string& rawId, const std::string& value, ValueCurve* /*vc*/, const std::string& /*vcid*/) {
    if (rawId == "ID_CHOICE_Faces_Phoneme") {
        BulkEditSetExclusiveSetting("Faces", "E_CHOICE_Faces_Phoneme", value, "E_CHOICE_Faces_TimingTrack");
        return true;
    }
    if (rawId == "ID_CHOICE_Faces_TimingTrack") {
        BulkEditSetExclusiveSetting("Faces", "E_CHOICE_Faces_TimingTrack", value, "E_CHOICE_Faces_Phoneme");
        return true;
    }
    if (rawId == "ID_CHOICE_Faces_FaceDefinition") {
        xLightsApp::GetFrame()->GetMainSequencer()->ApplyCallbackToSelected("Faces", [value](Effect* e) -> bool {
            SettingsMap& settings = e->GetSettings();
            if (std::as_const(settings).Get("E_CHOICE_Faces_FaceDefinition", "") == value) return false;
            settings["E_CHOICE_Faces_FaceDefinition"] = value;
            Element* element = e->GetParentEffectLayer()->GetParentElement();
            FacesEffect::ApplyFaceChange(settings, xLightsApp::GetFrame()->AllModels[element->GetModelName()], value);
            e->IncrementChangeCount();
            return true;
        });
        return true;
    }
    return false;
}

void FacesPanel::PopulateLyricTimingTracks() {
    if (_timingTrackChoice == nullptr) return;

    // Only lyric timing tracks are usable for Faces. The legacy panel filtered
    // with GetEffectLayerCount() == 3 (phrase / word / phoneme layers), which
    // is narrower than the default "timingTracks" source.
    wxString selection = _timingTrackChoice->GetStringSelection();
    _timingTrackChoice->Clear();
    if (mSequenceElements != nullptr) {
        for (size_t i = 0; i < mSequenceElements->GetElementCount(); i++) {
            Element* e = mSequenceElements->GetElement(i);
            if (e->GetType() == ElementType::ELEMENT_TYPE_TIMING && e->GetEffectLayerCount() == 3) {
                _timingTrackChoice->Append(e->GetName());
            }
        }
    }
    if (!selection.empty()) {
        _timingTrackChoice->SetStringSelection(selection);
    }
    if (_timingTrackChoice->GetSelection() == wxNOT_FOUND && _timingTrackChoice->GetCount() > 0) {
        _timingTrackChoice->SetSelection(0);
    }
}

void FacesPanel::SetPanelStatus(Model* cls) {
    // Base populates face-definition (dynamicOptions:"faces") and state choices
    // (dynamicOptions:"states"), plus non-lyric timing tracks for anything with
    // dynamicOptions:"timingTracks" — Faces has none of those.
    JsonEffectPanel::SetPanelStatus(cls);

    // "Default" means "the first face definition", so it is only offered when
    // there are none; otherwise a new effect gets the first real face.
    auto* faceChoice = dynamic_cast<wxChoice*>(
        wxWindow::FindWindowByName("ID_CHOICE_Faces_FaceDefinition", this));
    if (faceChoice != nullptr) {
        wxString selection = faceChoice->GetStringSelection();
        bool hasFaces = faceChoice->GetCount() > 0;

        // Submodel falls back to its parent model (matches old behavior).
        Model* m = cls;
        if (cls != nullptr) {
            if (cls->GetDisplayAs() == DisplayAsType::ModelGroup) {
                m = static_cast<ModelGroup*>(cls)->GetFirstModel();
            } else if (cls->GetDisplayAs() == DisplayAsType::SubModel) {
                m = static_cast<SubModel*>(cls)->GetParent();
            }
        }

        _modelName = m != nullptr ? m->GetFullName() : std::string();

        bool addRender = true;
        if (m != nullptr) {
            for (const auto& it : m->GetFaceInfo()) {
                auto typeIt = it.second.find("Type");
                const std::string& type = typeIt != it.second.end() ? typeIt->second : std::string();
                if (type == "Coro" || type == "SingleNode" || type == "NodeRange") {
                    addRender = false;
                    break;
                }
            }
        }

        bool hasDefault = false;
        bool hasRendered = false;
        for (unsigned int i = 0; i < faceChoice->GetCount(); i++) {
            wxString s = faceChoice->GetString(i);
            if (s == "Default") hasDefault = true;
            if (s == "Rendered") hasRendered = true;
        }
        if (!hasFaces && !hasDefault) faceChoice->Append("Default");
        if (addRender && !hasRendered) faceChoice->Append("Rendered");

        if (!selection.empty() && faceChoice->SetStringSelection(selection)) {
            // kept
        } else if (faceChoice->GetCount() > 0) {
            faceChoice->SetSelection(0);
        }
    }

    // Lyric timing tracks for the Mouth Movements timing-track choice.
    PopulateLyricTimingTracks();
    UpdateMouthMovementEnable();
}
