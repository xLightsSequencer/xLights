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

class DmxBubble;

class DmxBubblePropertyAdapter : public DmxEmitterPropertyAdapter {
public:
    explicit DmxBubblePropertyAdapter(Model& model);

protected:
    void AddChannelProperties(wxPropertyGridInterface* grid) override;
    void AddLookProperties(wxPropertyGridInterface* grid) override;
    void AddCheckProperties(wxPropertyGridInterface* grid) override;
    int OnTypePropertyChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) override;
    [[nodiscard]] const char* MaxHeightLabel() const override { return "Throw (m)"; }
    [[nodiscard]] const char* MaxHeightHelp() const override { return "How far the bubbles are blown at full fan."; }
    [[nodiscard]] const char* ResponseHelp() const override { return "Time for the wheel and fan to build from off to full."; }

private:
    DmxBubble& _bubble;
};
