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

#include "DmxEmitterPropertyAdapter.h"

class DmxFountain;

class DmxFountainPropertyAdapter : public DmxEmitterPropertyAdapter {
public:
    explicit DmxFountainPropertyAdapter(Model& model);

protected:
    void AddChannelProperties(wxPropertyGridInterface* grid) override;
    void AddLookProperties(wxPropertyGridInterface* grid) override;
    void AddCheckProperties(wxPropertyGridInterface* grid) override;
    int OnTypePropertyChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) override;
    [[nodiscard]] const char* ResponseLabel() const override { return "Pump Response (ms)"; }
    [[nodiscard]] const char* ResponseHelp() const override { return "Time for the pump to go from off to full height."; }

private:
    DmxFountain& _fountain;
};
