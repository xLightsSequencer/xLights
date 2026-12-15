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

#include "DmxPropertyAdapter.h"

class DmxLightBar;

class DmxLightBarPropertyAdapter : public DmxPropertyAdapter {
public:
    explicit DmxLightBarPropertyAdapter(Model& model);

    void AddTypeProperties(wxPropertyGridInterface* grid, OutputManager* outputManager) override;
    void DisableUnusedProperties(wxPropertyGridInterface* grid) override;
    int OnPropertyGridChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) override;

private:
    void ChannelMapChanged(const char* reason);
    void LookChanged(const char* reason);

    DmxLightBar& _bar;
};
