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

class DmxFlame;

class DmxFlamePropertyAdapter : public DmxEmitterPropertyAdapter {
public:
    explicit DmxFlamePropertyAdapter(Model& model);

protected:
    void AddChannelProperties(wxPropertyGridInterface* grid) override;
    void AddLookProperties(wxPropertyGridInterface* grid) override;
    void AddCheckProperties(wxPropertyGridInterface* grid) override;
    int OnTypePropertyChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) override;

private:
    DmxFlame& _flame;
};
