/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "AutomationAgentBar.h"

#include "AutomationConsent.h"
#include "../xLightsMain.h"
#include "../sequencer/MainSequencer.h"
#include "../sequencer/EffectsGrid.h"
#include "../sequencer/RowHeading.h"
#include "../sequencer/TimeLine.h"
#include "render/SeqAutomationAgents.h"
#include "shared/utils/wxUtilities.h"

#include <wx/button.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/window.h>

AutomationAgentBar::AutomationAgentBar(wxWindow* parent, xLightsFrame* frame) :
    wxPanel(parent, wxID_ANY), _frame(frame) {
    SetSizer(new wxBoxSizer(wxVERTICAL));
    Hide();
    Hook();
}

AutomationAgentBar::~AutomationAgentBar() {
    *_alive = false;
    if (AgentPresence::Current() == &_presence) {
        AgentPresence::Current() = nullptr;
    }
}

void AutomationAgentBar::Hook() {
    DesktopAutomationConsent* c = _frame->GetAutomationConsent();
    if (c == nullptr || c == _hooked) {
        return;
    }
    _hooked = c;
    std::shared_ptr<bool> alive = _alive;
    auto chain = [this, alive](std::function<void()> previous) {
        return [this, alive, previous]() {
            if (previous) previous();
            if (*alive) ScheduleRebuild();
        };
    };
    c->Sessions().onChanged = chain(c->Sessions().onChanged);
    c->Sessions().Agents().onChanged = chain(c->Sessions().Agents().onChanged);
    ScheduleRebuild();
}

void AutomationAgentBar::ScheduleRebuild() {
    if (_pending) return;
    _pending = true;
    std::shared_ptr<bool> alive = _alive;
    CallAfter([this, alive]() {
        if (!*alive) return;
        _pending = false;
        Rebuild();
    });
}

void AutomationAgentBar::RefreshSequencer() {
    MainSequencer* ms = _frame->GetMainSequencer();
    if (ms == nullptr) return;
    if (ms->PanelTimeLine) ms->PanelTimeLine->Refresh(false);
    if (ms->PanelRowHeadings) ms->PanelRowHeadings->Refresh(false);
    if (ms->PanelEffectGrid) ms->PanelEffectGrid->Refresh(false);
}

void AutomationAgentBar::Rebuild() {
    DesktopAutomationConsent* c = _hooked;
    wxSizer* sizer = GetSizer();
    DestroyChildren();
    sizer->Clear(false);
    _presence.agents.clear();

    bool any = false;
    if (c != nullptr) {
        SeqAutomationSessions& sessions = c->Sessions();
        const bool open = _frame->CurrentSeqXmlFile != nullptr;
        for (const auto& a : sessions.Agents().All()) {
            const bool live = sessions.Find(a.token) != nullptr;
            if (!open || (!live && a.steps.empty())) continue;
            any = true;
            const std::string token = a.token;
            const wxColour colour = xlColorToWxColour(a.colour);

            auto* row = new wxBoxSizer(wxHORIZONTAL);
            auto* swatch = new wxPanel(this, wxID_ANY, wxDefaultPosition, wxSize(FromDIP(12), FromDIP(12)));
            swatch->SetBackgroundColour(colour);
            row->Add(swatch, 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, FromDIP(6));

            std::string what = a.message.empty() ? a.purpose : a.message;
            wxString text = wxString::FromUTF8(a.client);
            if (!what.empty()) text += wxString::FromUTF8(": " + what);
            if (!live) text += " (stopped)";
            auto* label = new wxStaticText(this, wxID_ANY, text, wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_END);
            wxString tip;
            for (const auto& s : a.steps) {
                tip += wxString::FromUTF8(s.label) + (s.undone ? " (undone)" : "") + "\n";
            }
            if (tip.empty()) tip = "No changes yet";
            label->SetToolTip(tip);
            row->Add(label, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(8));

            bool canUndo = false;
            for (const auto& s : a.steps) {
                if (!s.undone) canUndo = true;
            }

            auto* stop = new wxButton(this, wxID_ANY, "Stop", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
            stop->SetToolTip("End this client's edit session; its changes stay and can still be undone");
            stop->Enable(live);
            auto* undoLast = new wxButton(this, wxID_ANY, "Undo last", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
            undoLast->SetToolTip("Take back this client's newest change");
            undoLast->Enable(canUndo);
            auto* undoAll = new wxButton(this, wxID_ANY, "Undo all", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
            undoAll->SetToolTip("Take back everything this client changed");
            undoAll->Enable(canUndo);
            row->Add(stop, 0, wxRIGHT, FromDIP(4));
            row->Add(undoLast, 0, wxRIGHT, FromDIP(4));
            row->Add(undoAll, 0, wxRIGHT, FromDIP(6));

            stop->Bind(wxEVT_BUTTON, [this, token](wxCommandEvent&) {
                if (_hooked != nullptr) _hooked->Sessions().End(token);
            });
            auto undo = [this, token](int count) {
                std::string why = _frame->AutomationUndoAgentSteps(token, count);
                if (!why.empty()) _frame->SetStatusText(wxString::FromUTF8(why));
                ScheduleRebuild();
            };
            undoLast->Bind(wxEVT_BUTTON, [undo](wxCommandEvent&) { undo(1); });
            undoAll->Bind(wxEVT_BUTTON, [undo](wxCommandEvent&) { undo(0); });

            sizer->Add(row, 0, wxEXPAND | wxTOP | wxBOTTOM, FromDIP(2));

            AgentPresence::Entry e;
            e.colour = a.colour;
            e.rows = a.focusRows;
            e.startMS = a.focusStartMS;
            e.endMS = a.focusEndMS;
            if (live) _presence.agents.push_back(std::move(e));
        }
    }

    AgentPresence::Current() = _presence.agents.empty() ? nullptr : &_presence;
    if (any != IsShown()) {
        Show(any);
    }
    GetParent()->Layout();
    Layout();
    RefreshSequencer();
}
