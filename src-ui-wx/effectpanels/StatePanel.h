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

#include "JsonEffectPanel.h"

class StateEffect;
class Model;
class wxRadioButton;
class wxChoice;

class StatePanel : public JsonEffectPanel {
public:
    StatePanel(wxWindow* parent, const nlohmann::json& metadata);
    ~StatePanel() override = default;

    void ValidateWindow() override;
    void SetDefaultParameters() override;
    void SetPanelStatus(Model* cls) override;
    void SetRenderableEffect(RenderableEffect* eff) override;
    bool BulkEditApplySetting(const std::string& rawId, const std::string& value, ValueCurve* vc, const std::string& vcid) override;

protected:
    wxWindow* CreateCustomControl(wxWindow* parentWin, wxSizer* sizer,
                                   const nlohmann::json& prop, int cols) override;

private:
    // Repopulate the State_State choice using the currently selected
    // State_StateDefinition and the current model.
    void PopulateStates();
    // Repopulate the State_TimingTrack choice from the sequence's timing tracks.
    void PopulateTimingTracks();
    // Enable/disable the state and timing-track choices based on which radio is selected.
    void UpdateStateSourceEnable();
    // Right-click "Bulk Edit" on a source radio: switch all selected State effects to it.
    void ShowSourceBulkEditMenu(bool timingTrack);

    // Resolves _modelName through the model manager; null once the model is gone.
    Model* GetModel() const;

    StateEffect* _effect = nullptr;
    // Held by name, not pointer: the panel outlives model-list rebuilds (show folder
    // change, model delete/rename) that would leave a cached Model* dangling.
    std::string _modelName;

    wxRadioButton* _radioState = nullptr;
    wxRadioButton* _radioTiming = nullptr;
    wxChoice* _stateChoice = nullptr;
    wxChoice* _timingTrackChoice = nullptr;
};
