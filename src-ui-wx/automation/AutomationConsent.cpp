/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "AutomationConsent.h"

#include "../xLightsMain.h"

#include <wx/button.h>
#include <wx/dialog.h>
#include <wx/menu.h>
#include <wx/scrolwin.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/timer.h>

#include <algorithm>
#include <chrono>
#include <functional>

int64_t DesktopAutomationConsent::NowMS() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

DesktopAutomationConsent::DesktopAutomationConsent(xLightsFrame* frame) :
    _frame(frame) {
    _sessions.onChanged = [this]() { Update(); };
    // Requests expire on their own; check now and then so a prompt for one
    // doesn't stay up offering an answer that no longer counts.
    _expiryTimer = std::make_unique<wxTimer>();
    _expiryTimer->Bind(wxEVT_TIMER, [this](wxTimerEvent&) { WithdrawIfAnswered(); });
}

DesktopAutomationConsent::~DesktopAutomationConsent() {
    _sessions.onChanged = nullptr;
    _expiryTimer->Stop();
}

void DesktopAutomationConsent::CreateUI(wxMenu* toolsMenu) {
    if (toolsMenu == nullptr) {
        return;
    }
    toolsMenu->AppendSeparator();
    _endItem = toolsMenu->Append(wxID_ANY, "End Automation Edit Sessions",
                                 "Stop scripts and AI assistants you allowed to edit the open sequence");
    _endItem->Enable(false);
    _frame->Bind(wxEVT_MENU, &DesktopAutomationConsent::OnEndSessions, this, _endItem->GetId());
}

bool DesktopAutomationConsent::Prompt(const EditSessionRequest& request) {
    (void)request;
    _frame->CallAfter([this]() { ShowPending(); });
    return true;
}

namespace {
// Not modal: a modal dialog's event loop doesn't serve automation requests
// on every platform, and the client polls while the user decides.
class ConsentPrompt : public wxDialog {
public:
    ConsentPrompt(wxWindow* parent, const std::string& message, std::function<void(bool)> answered) :
        // Stays on top: a modeless dialog otherwise opens behind the main
        // window (macOS), where the user won't see that something is waiting.
        wxDialog(parent, wxID_ANY, "Automation Edit Request", wxDefaultPosition, wxDefaultSize, wxCAPTION | wxSTAY_ON_TOP),
        _answered(std::move(answered)) {
        auto* sizer = new wxBoxSizer(wxVERTICAL);
        // The caller writes part of the text and may ask for hundreds of rows:
        // scroll it, so that the buttons stay on the screen.
        auto* page = new wxScrolledWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL);
        auto* text = new wxStaticText(page, wxID_ANY, wxString::FromUTF8(message));
        text->Wrap(FromDIP(420));
        auto* pageSizer = new wxBoxSizer(wxVERTICAL);
        pageSizer->Add(text, 0, wxALL, FromDIP(12));
        page->SetSizer(pageSizer);
        page->SetScrollRate(0, FromDIP(10));
        const wxSize best = pageSizer->GetMinSize();
        const int height = std::min(best.y, FromDIP(420));
        const int bar = height < best.y ? wxSystemSettings::GetMetric(wxSYS_VSCROLL_X, this) : 0;
        page->SetMinSize(wxSize(best.x + bar, height));
        sizer->Add(page, 1, wxEXPAND);
        auto* buttons = new wxBoxSizer(wxHORIZONTAL);
        auto* deny = new wxButton(this, wxID_ANY, "Deny");
        auto* allow = new wxButton(this, wxID_ANY, "Allow");
        // A queued prompt opens where the last one was answered, so it can
        // catch a double-click meant for that one.
        deny->Disable();
        allow->Disable();
        _enableTimer.Bind(wxEVT_TIMER, [deny, allow](wxTimerEvent&) {
            deny->Enable();
            allow->Enable();
        });
        buttons->Add(deny, 0, wxRIGHT, FromDIP(8));
        buttons->Add(allow, 0);
        sizer->Add(buttons, 0, wxALL | wxALIGN_RIGHT, FromDIP(12));
        SetSizerAndFit(sizer);
        deny->SetDefault();
        SetEscapeId(deny->GetId());
        deny->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { Answer(false); });
        allow->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { Answer(true); });
        CentreOnParent();
        _enableTimer.StartOnce(500);
    }

    // Closes the prompt without an answer.
    void Withdraw() {
        _answered = nullptr;
        Hide();
        Destroy();
    }

private:
    void Answer(bool allow) {
        auto answered = std::move(_answered);
        Hide();
        Destroy();
        if (answered) answered(allow);
    }
    std::function<void(bool)> _answered;
    wxTimer _enableTimer;
};

std::string PromptText(const EditSessionRequest& req) {
    if (req.callerGrant) {
        return req.callerDescription +
               " wants to control xLights through its automation interface.\n\n"
               "If you allow it, it can do anything a script can: change and save sequences and the layout, render, "
               "upload to controllers, turn on output to lights, and run scripts.\n\n"
               "Only allow this if you started it. It lasts until you end it with Tools > End Automation Edit Sessions "
               "or it is unused for 30 minutes.";
    }
    std::string msg;
    if (req.sequenceFile.empty()) {
        msg = req.client + " wants to change the layout (models, groups and view objects).";
    } else {
        std::string seq = xLightsFrame::CurrentSeqXmlFile != nullptr ? xLightsFrame::CurrentSeqXmlFile->GetName() : std::string("the open sequence");
        msg = req.client + " wants to edit \"" + seq + "\"" + (req.layout ? " and the layout (models, groups and view objects)." : ".");
    }
    if (!req.callerDescription.empty()) {
        msg += "\n\nRequest from: " + req.callerDescription + ".";
    }
    if (!req.purpose.empty()) {
        msg += "\n\n\"" + req.purpose + "\"";
    }
    if (req.sequenceFile.empty()) {
        // No sequence: there are no rows to list.
    } else if (req.rows.empty()) {
        msg += "\n\nIt may change any row.";
    } else {
        std::string list;
        for (const auto& r : req.rows) {
            list += (list.empty() ? "" : ", ") + r;
        }
        msg += "\n\nOnly these rows: " + list + ".";
    }
    msg += std::string("\n\nEach change appears as it is made and can be undone") + (req.layout ? " (layout changes with the Layout tab's Undo)" : "") +
           ". You can stop it at any time with Tools > End Automation Edit Sessions.";
    return msg;
}
} // namespace

void DesktopAutomationConsent::ShowPending() {
    if (_prompt != nullptr) {
        return;
    }
    auto req = _sessions.NextPending(NowMS());
    if (!req) {
        return;
    }
    const std::string id = req->id;
    auto* dlg = new ConsentPrompt(_frame, PromptText(*req), [this, id](bool allow) {
        _prompt = nullptr;
        _promptId.clear();
        _expiryTimer->Stop();
        const bool counted = allow ? _sessions.Approve(id, NowMS()) : _sessions.Deny(id, NowMS());
        if (!counted) {
            _frame->SetStatusText("That automation edit request had already ended; nothing was allowed.");
        }
        _frame->CallAfter([this]() { ShowPending(); });
    });
    _prompt = dlg;
    _promptId = id;
    _expiryTimer->Start(5000);
    dlg->Show();
    dlg->Raise();
    // The request usually comes while another app (the assistant, a browser) is in front.
    _frame->RequestUserAttention(wxUSER_ATTENTION_INFO);
}

void DesktopAutomationConsent::WithdrawIfAnswered() {
    if (_prompt == nullptr || _sessions.IsPending(_promptId, NowMS())) {
        return;
    }
    auto* dlg = static_cast<ConsentPrompt*>(_prompt);
    _prompt = nullptr;
    _promptId.clear();
    _expiryTimer->Stop();
    dlg->Withdraw();
    _frame->SetStatusText("An automation edit request expired before it was answered.");
    _frame->CallAfter([this]() { ShowPending(); });
}

void DesktopAutomationConsent::SequenceClosed() {
    _sessions.EndSequenceSessions();
}

void DesktopAutomationConsent::Update() {
    if (_prompt != nullptr) {
        // Not from here directly: Update runs inside the table's own calls.
        _frame->CallAfter([this]() { WithdrawIfAnswered(); });
    }
    std::vector<std::string> names;
    for (const auto& s : _sessions.Active(NowMS())) {
        names.push_back(s.client);
    }
    for (const auto& g : _sessions.ActiveGrants(NowMS())) {
        names.push_back(g.description);
    }
    if (_endItem != nullptr) {
        _endItem->Enable(!names.empty());
    }
    if (names.size() != _lastActive) {
        if (names.empty()) {
            _frame->SetStatusText("Automation edit session ended.");
        } else {
            std::string list;
            for (const auto& n : names) {
                list += (list.empty() ? "" : ", ") + n;
            }
            _frame->SetStatusText(wxString::FromUTF8("Automation editing allowed for: " + list));
        }
        _lastActive = names.size();
    }
}

void DesktopAutomationConsent::OnEndSessions(wxCommandEvent& event) {
    (void)event;
    _sessions.EndAll();
}
