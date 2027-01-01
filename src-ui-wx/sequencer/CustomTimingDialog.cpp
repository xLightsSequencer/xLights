/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "CustomTimingDialog.h"
#include "TimingDialogLayout.h"

#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/spinctrl.h>
#include <wx/string.h>

#include <algorithm>

CustomTimingDialog::CustomTimingDialog(wxWindow* parent,wxWindowID id,const wxPoint& pos,const wxSize& size) :
    wxDialog(parent, id, _("Frame Interval"), pos, size)
{
    auto* page = new wxPanel(this);
    auto* interval = new wxPanel(page);
    SpinCtrl_Interval = new wxSpinCtrl(interval, wxID_ANY, _T("33"), wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 10, 1000, 33);
    // the longest text it will show, so the window has room for it
    StaticText_FPS = new wxStaticText(interval, wxID_ANY, wxString::Format(_("%.2f frames per second"), 100.0));
    auto* sizer = new wxBoxSizer(wxHORIZONTAL);
    sizer->Add(SpinCtrl_Interval, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(10));
    sizer->Add(StaticText_FPS, 0, wxALIGN_CENTER_VERTICAL);
    interval->SetSizer(sizer);

    PreferencesLayout layout(page);
    layout.AddRow(_("Frame interval (ms)"), interval);
    layout.AddWide(TimingDialogLayout::NewHelpText(page, _("A shorter interval looks smoother but makes larger files.")));
    layout.Finish();
    TimingDialogLayout::AddButtons(this, page);

    SpinCtrl_Interval->Bind(wxEVT_TEXT, [this](wxCommandEvent& event) {
        UpdateFPS();
        event.Skip();
    });
    SpinCtrl_Interval->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent& event) {
        UpdateFPS();
        event.Skip();
    });
    UpdateFPS();
    SpinCtrl_Interval->SetFocus();
}

CustomTimingDialog::~CustomTimingDialog()
{
}

wxString CustomTimingDialog::GetTiming() const
{
    return wxString::Format("%i ms", SpinCtrl_Interval->GetValue());
}

int CustomTimingDialog::GetValue() const
{
    return SpinCtrl_Interval->GetValue();
}

void CustomTimingDialog::SetTiming(int value)
{
    SpinCtrl_Interval->SetRange(std::min(10, value), std::max(1000, value)); // a saved one can be outside the usual range
    SpinCtrl_Interval->SetValue(value);
    UpdateFPS();
}

void CustomTimingDialog::UpdateFPS()
{
    StaticText_FPS->SetLabel(wxString::Format(_("%.2f frames per second"), 1000.0 / SpinCtrl_Interval->GetValue()));
}
