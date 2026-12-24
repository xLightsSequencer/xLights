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

// A strip above the sequencer shown while an automation client (an AI
// assistant, a script) has an edit session or steps on the open sequence:
// one row per client, however many sessions it used, with what it says it is
// doing and Stop (Close once it is done) / Undo last / Undo all. Scrolls past
// a few rows so the grid keeps its room. Also owns the presence the grid draws
// for each live session (AgentPresence).

#include <wx/scrolwin.h>

#include <memory>

#include "sequencer/CollabOverlay.h"

class xLightsFrame;
class DesktopAutomationConsent;

class AutomationAgentBar : public wxScrolledWindow {
public:
    AutomationAgentBar(wxWindow* parent, xLightsFrame* frame);
    ~AutomationAgentBar() override;

    // Starts following the consent object's agent record; safe to call again.
    void Hook();

private:
    void ScheduleRebuild();
    void Rebuild();
    void RefreshSequencer();

    xLightsFrame* _frame;
    DesktopAutomationConsent* _hooked = nullptr;
    std::shared_ptr<bool> _alive = std::make_shared<bool>(true);
    bool _pending = false;
    AgentPresence _presence;
};
