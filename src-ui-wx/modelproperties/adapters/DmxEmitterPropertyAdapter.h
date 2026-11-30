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

class DmxEmitter;

// Properties shared by every DmxEmitter (fountain, cold spark, ...). A
// subclass adds its own channel options and look settings through the hooks.
class DmxEmitterPropertyAdapter : public DmxPropertyAdapter {
public:
    explicit DmxEmitterPropertyAdapter(Model& model);

    void AddTypeProperties(wxPropertyGridInterface* grid, OutputManager* outputManager) override;
    int OnPropertyGridChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) override;

protected:
    // Optional channels per head (valve, lights, arm, ...), shown before the layout.
    virtual void AddChannelProperties(wxPropertyGridInterface* grid) {}
    // Type-specific look settings, shown after the shared ones.
    virtual void AddLookProperties(wxPropertyGridInterface* grid) {}
    // Hardware limits that Check Sequence holds the sequence to.
    virtual void AddCheckProperties(wxPropertyGridInterface* grid) {}
    // Returns 0 when the event was handled.
    virtual int OnTypePropertyChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) { return -1; }
    [[nodiscard]] virtual const char* ResponseLabel() const { return "Response (ms)"; }
    [[nodiscard]] virtual const char* ResponseHelp() const { return "Time to go from off to full output."; }
    [[nodiscard]] virtual const char* MaxHeightLabel() const { return "Max Height (m)"; }
    [[nodiscard]] virtual const char* MaxHeightHelp() const { return "Height reached at full output."; }

    void ChannelMapChanged(const char* reason);
    void LookChanged(const char* reason);
    // A setting that only Check Sequence reads: save it, nothing to redraw.
    void CheckLimitChanged(const char* reason);

    DmxEmitter& _emitter;
};
