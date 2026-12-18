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

namespace {
constexpr int kMaxVisibleRows = 3;
}

AutomationAgentBar::AutomationAgentBar(wxWindow* parent, xLightsFrame* frame) :
    wxScrolledWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL), _frame(frame) {
    SetScrollRate(0, FromDIP(8));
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

    int rows = 0;
    int firstRowHeight = 0;
    if (c != nullptr && _frame->CurrentSeqXmlFile != nullptr) {
        SeqAutomationSessions& sessions = c->Sessions();
        for (const auto& a : sessions.AgentClients()) {
            ++rows;
            const std::string client = a.client;
            const bool live = a.live;

            auto* row = new wxBoxSizer(wxHORIZONTAL);
            auto* swatch = new wxPanel(this, wxID_ANY, wxDefaultPosition, wxSize(FromDIP(12), FromDIP(12)));
            swatch->SetBackgroundColour(xlColorToWxColour(a.colour));
            row->Add(swatch, 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, FromDIP(6));

            wxString text = wxString::FromUTF8(client);
            if (!a.message.empty()) text += wxString::FromUTF8(": " + a.message);
            if (!live) text += " (finished)";
            auto* label = new wxStaticText(this, wxID_ANY, text, wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_END);
            wxString tip;
            int undoable = 0;
            for (const auto& s : a.steps) {
                tip += wxString::FromUTF8(s.label) + (s.undone ? " (undone)" : "") + "\n";
                if (!s.undone) ++undoable;
            }
            if (tip.empty()) tip = "No changes yet";
            label->SetToolTip(tip);
            row->Add(label, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(8));

            wxButton* stopOrClose;
            if (live) {
                stopOrClose = new wxButton(this, wxID_ANY, "Stop", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
                stopOrClose->SetToolTip("End this client's edit sessions; its changes stay and can still be undone");
                stopOrClose->Bind(wxEVT_BUTTON, [this, client](wxCommandEvent&) {
                    if (_hooked != nullptr) _hooked->Sessions().EndAgentClient(client);
                });
            } else {
                stopOrClose = new wxButton(this, wxID_ANY, "Close", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
                stopOrClose->SetToolTip("Remove this client from the list; its changes stay (Edit > Undo can still take them back)");
                stopOrClose->Bind(wxEVT_BUTTON, [this, client](wxCommandEvent&) {
                    if (_hooked != nullptr) _hooked->Sessions().CloseAgentClient(client);
                    ScheduleRebuild();
                });
            }
            auto* undoLast = new wxButton(this, wxID_ANY, "Undo last", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
            undoLast->SetToolTip("Take back this client's newest change");
            undoLast->Enable(undoable > 0);
            auto* undoAll = new wxButton(this, wxID_ANY, "Undo all", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
            undoAll->SetToolTip("Take back everything this client changed");
            undoAll->Enable(undoable > 0);
            row->Add(stopOrClose, 0, wxRIGHT, FromDIP(4));
            row->Add(undoLast, 0, wxRIGHT, FromDIP(4));
            row->Add(undoAll, 0, wxRIGHT, FromDIP(6));

            auto undo = [this, client](int count) {
                std::string why = _frame->AutomationUndoClientSteps(client, count);
                if (!why.empty()) _frame->SetStatusText(wxString::FromUTF8(why));
                ScheduleRebuild();
            };
            undoLast->Bind(wxEVT_BUTTON, [undo](wxCommandEvent&) { undo(1); });
            undoAll->Bind(wxEVT_BUTTON, [undo](wxCommandEvent&) { undo(0); });

            sizer->Add(row, 0, wxEXPAND | wxTOP | wxBOTTOM, FromDIP(2));
            if (rows == 1) firstRowHeight = row->CalcMin().y + 2 * FromDIP(2);
        }

        for (const auto& a : sessions.Agents().All()) {
            if (a.closed || sessions.Find(a.token) == nullptr) continue;
            AgentPresence::Entry e;
            e.colour = a.colour;
            e.rows = a.focusRows;
            e.startMS = a.focusStartMS;
            e.endMS = a.focusEndMS;
            _presence.agents.push_back(std::move(e));
        }
    }

    AgentPresence::Current() = _presence.agents.empty() ? nullptr : &_presence;
    const bool any = rows > 0;
    if (any) {
        const int full = sizer->CalcMin().y;
        const int height = rows > kMaxVisibleRows ? firstRowHeight * kMaxVisibleRows : full;
        SetMinSize(wxSize(-1, height));
        SetMaxSize(wxSize(-1, height));
        FitInside();
    }
    if (any != IsShown()) {
        Show(any);
    }
    GetParent()->Layout();
    Layout();
    RefreshSequencer();
}
