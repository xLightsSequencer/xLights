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

class DmxSnow;

class DmxSnowPropertyAdapter : public DmxEmitterPropertyAdapter {
public:
    explicit DmxSnowPropertyAdapter(Model& model);

protected:
    void AddCheckProperties(wxPropertyGridInterface* grid) override;
    int OnTypePropertyChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) override;
    [[nodiscard]] const char* MaxHeightLabel() const override { return "Throw (m)"; }
    [[nodiscard]] const char* MaxHeightHelp() const override { return "How far the flakes are blown at full fan."; }
    [[nodiscard]] const char* ResponseHelp() const override { return "Time for the pump and fan to build from off to full."; }

private:
    DmxSnow& _snow;
};
