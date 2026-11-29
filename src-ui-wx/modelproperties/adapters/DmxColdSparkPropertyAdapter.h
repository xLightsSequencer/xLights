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

class DmxColdSpark;

class DmxColdSparkPropertyAdapter : public DmxEmitterPropertyAdapter {
public:
    explicit DmxColdSparkPropertyAdapter(Model& model);

protected:
    void AddChannelProperties(wxPropertyGridInterface* grid) override;
    void AddLookProperties(wxPropertyGridInterface* grid) override;
    void AddCheckProperties(wxPropertyGridInterface* grid) override;
    int OnTypePropertyChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) override;

private:
    DmxColdSpark& _spark;
};
