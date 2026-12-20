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

// The desktop's side of automation edit consent (SeqAutomationConsent.h):
// asks the user about each requestEditSession, and lets them end sessions
// from Tools > End Automation Edit Sessions.

#include "render/SeqAutomationConsent.h"

#include <memory>

class xLightsFrame;
class wxMenu;
class wxMenuItem;
class wxCommandEvent;
class wxDialog;
class wxTimer;

class DesktopAutomationConsent {
public:
    explicit DesktopAutomationConsent(xLightsFrame* frame);
    ~DesktopAutomationConsent();
    DesktopAutomationConsent(const DesktopAutomationConsent&) = delete;
    DesktopAutomationConsent& operator=(const DesktopAutomationConsent&) = delete;

    void CreateUI(wxMenu* toolsMenu);
    SeqAutomationSessions& Sessions() { return _sessions; }
    // Shows the request after the current event (the request answers "pending" first).
    bool Prompt(const EditSessionRequest& request);
    void SequenceClosed();
    static int64_t NowMS();

private:
    void ShowPending();
    void Update();
    void WithdrawIfAnswered();
    void OnEndSessions(wxCommandEvent& event);

    xLightsFrame* _frame;
    SeqAutomationSessions _sessions;
    wxMenuItem* _endItem = nullptr;
    wxDialog* _prompt = nullptr; // the prompt on screen, if any
    std::string _promptId;
    std::unique_ptr<wxTimer> _expiryTimer;
    size_t _lastActive = 0;
};
