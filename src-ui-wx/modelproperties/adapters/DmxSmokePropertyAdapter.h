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

class DmxSmoke;

class DmxSmokePropertyAdapter : public DmxEmitterPropertyAdapter {
public:
    explicit DmxSmokePropertyAdapter(Model& model);

protected:
    void AddLookProperties(wxPropertyGridInterface* grid) override;
    void AddCheckProperties(wxPropertyGridInterface* grid) override;
    int OnTypePropertyChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) override;
    [[nodiscard]] const char* MaxHeightLabel() const override { return "Throw (m)"; }
    [[nodiscard]] const char* MaxHeightHelp() const override { return "How far the smoke blows at full output."; }
    [[nodiscard]] const char* ResponseHelp() const override { return "Time for the output to build from off to full."; }

private:
    DmxSmoke& _smoke;
};
