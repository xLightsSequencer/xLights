/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "EffectTimingDialog.h"

#include <wx/intl.h>
#include <wx/sizer.h>

#include "UtilFunctions.h"
#include "preferences/PreferencesLayout.h"
#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "shared/utils/wxUtilities.h"
#include "utils/SequencerDialogHelpers.h"

const long EffectTimingDialog::ID_SPINCTRL1 = wxNewId();
const long EffectTimingDialog::ID_SPINCTRL2 = wxNewId();
const long EffectTimingDialog::ID_SPINCTRL3 = wxNewId();

EffectTimingDialog::EffectTimingDialog(wxWindow* parent, Effect* eff, EffectLayer* el, int timeInterval, int sequenceEndMS) :
    wxDialog(parent, wxID_ANY, _("Effect Timing"))
{
    wxASSERT(timeInterval > 0);
    _effectLayer = el;
    _timeInterval = 1000 / timeInterval;
    _effectId = eff->GetID();

    // The boxes send their events to their parent, so that has to be the dialog.
    SpinCtrl_StartTime = new StepSpinCtrl(this, ID_SPINCTRL1);
    SpinCtrl_Duration = new StepSpinCtrl(this, ID_SPINCTRL2);
    SpinCtrl_EndTime = new StepSpinCtrl(this, ID_SPINCTRL3);
    for (auto* spin : { SpinCtrl_StartTime, SpinCtrl_Duration, SpinCtrl_EndTime }) {
        spin->SetMinSize(wxSize(FromDIP(110), -1));
    }
    const wxString overlap = _("Overlaps another effect on this layer.");
    StaticText_Status = new wxStaticText(this, wxID_ANY, overlap);
    StaticText_Status->SetMinSize(StaticText_Status->GetBestSize());

    SpinCtrl_StartTime->SetStep(_timeInterval);
    SpinCtrl_EndTime->SetStep(_timeInterval);
    SpinCtrl_Duration->SetStep(_timeInterval);

    const int latest = SequencerDialogs::LatestEffectEndMS(sequenceEndMS, eff->GetEndTimeMS(), _timeInterval);
    SpinCtrl_StartTime->SetRange(0, latest - _timeInterval);
    SpinCtrl_EndTime->SetRange(_timeInterval, latest);
    SpinCtrl_Duration->SetRange(_timeInterval, latest);

    SpinCtrl_StartTime->SetValue(eff->GetStartTimeMS());
    SpinCtrl_EndTime->SetValue(eff->GetEndTimeMS());
    SpinCtrl_Duration->SetValue(eff->GetEndTimeMS() - eff->GetStartTimeMS());

    auto* buttons = new wxBoxSizer(wxVERTICAL);
    buttons->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxTOP, FromDIP(8));

    PreferencesLayout layout(this);
    layout.AddRow(_("Start (ms)"), SpinCtrl_StartTime);
    layout.AddRow(_("Duration (ms)"), SpinCtrl_Duration);
    layout.AddRow(_("End (ms)"), SpinCtrl_EndTime);
    layout.AddWide(StaticText_Status);
    layout.AddWide(buttons);
    layout.Finish();
    GetSizer()->SetSizeHints(this);

    Connect(ID_SPINCTRL1, wxEVT_SPINCTRL, (wxObjectEventFunction)&EffectTimingDialog::OnSpinCtrl_StartTimeChange);
    Connect(ID_SPINCTRL2, wxEVT_SPINCTRL, (wxObjectEventFunction)&EffectTimingDialog::OnSpinCtrl_DurationChange);
    Connect(ID_SPINCTRL3, wxEVT_SPINCTRL, (wxObjectEventFunction)&EffectTimingDialog::OnSpinCtrl_EndTimeChange);

    Connect(ID_SPINCTRL1, wxEVT_KILL_FOCUS, (wxObjectEventFunction)&EffectTimingDialog::OnSpinCtrl_StartTimeLoseFocus);
    Connect(ID_SPINCTRL2, wxEVT_KILL_FOCUS, (wxObjectEventFunction)&EffectTimingDialog::OnSpinCtrl_DurationLoseFocus);
    Connect(ID_SPINCTRL3, wxEVT_KILL_FOCUS, (wxObjectEventFunction)&EffectTimingDialog::OnSpinCtrl_EndTimeLoseFocus);

    Bind(wxEVT_BUTTON, &EffectTimingDialog::OnOk, this, wxID_OK);

    ValidateWindow();
    // A corrected time is checked by OK, before the box loses focus.
    Bind(wxEVT_TEXT, [this](wxCommandEvent& event) {
        if (!FindWindow(wxID_OK)->IsEnabled()) {
            FindWindow(wxID_OK)->Enable();
            StaticText_Status->SetForegroundColour(wxNullColour);
            StaticText_Status->SetLabel(_("OK checks the new time."));
            StaticText_Status->Refresh();
        }
        event.Skip();
    });
    SpinCtrl_StartTime->SetFocus();
}

void EffectTimingDialog::OnOk(wxCommandEvent& event)
{
    // Enter gets here before the box being typed in loses focus.
    for (auto* spin : { SpinCtrl_StartTime, SpinCtrl_Duration, SpinCtrl_EndTime }) {
        spin->CommitText();
    }
    if (SpinCtrl_StartTime->GetValue() != _start) {
        StartTimeChange();
    } else if (SpinCtrl_EndTime->GetValue() != _end) {
        EndTimeChange();
    } else if (SpinCtrl_Duration->GetValue() != _end - _start) {
        DurationChange();
    } else {
        ValidateWindow();
    }
    if (FindWindow(wxID_OK)->IsEnabled()) {
        EndDialog(wxID_OK);
    }
}

void EffectTimingDialog::OnSpinCtrl_StartTimeChange(wxSpinEvent& event)
{
    StartTimeChange();
}

void EffectTimingDialog::StartTimeChange()
{
    if (SpinCtrl_StartTime->GetValue() >= SpinCtrl_EndTime->GetValue())
    {
        SpinCtrl_EndTime->SetValue(SpinCtrl_StartTime->GetValue() + _timeInterval);
    }
    SpinCtrl_Duration->SetValue(SpinCtrl_EndTime->GetValue() - SpinCtrl_StartTime->GetValue());

    ValidateWindow();
}

void EffectTimingDialog::OnSpinCtrl_DurationChange(wxSpinEvent& event)
{
    DurationChange();
}

void EffectTimingDialog::DurationChange()
{
    SpinCtrl_EndTime->SetValue(SpinCtrl_StartTime->GetValue() + SpinCtrl_Duration->GetValue());

    ValidateWindow();
}

void EffectTimingDialog::OnSpinCtrl_EndTimeChange(wxSpinEvent& event)
{
    EndTimeChange();
}

void EffectTimingDialog::EndTimeChange()
{
    if (SpinCtrl_EndTime->GetValue() <= SpinCtrl_StartTime->GetValue())
    {
        SpinCtrl_StartTime->SetValue(SpinCtrl_EndTime->GetValue() - _timeInterval);
    }
    SpinCtrl_Duration->SetValue(SpinCtrl_EndTime->GetValue() - SpinCtrl_StartTime->GetValue());

    ValidateWindow();
}

void EffectTimingDialog::OnSpinCtrl_StartTimeLoseFocus(wxFocusEvent& event)
{
    StartTimeChange();
    event.Skip();
}

void EffectTimingDialog::OnSpinCtrl_DurationLoseFocus(wxFocusEvent& event)
{
    DurationChange();
    event.Skip();
}

void EffectTimingDialog::OnSpinCtrl_EndTimeLoseFocus(wxFocusEvent& event)
{
    EndTimeChange();
    event.Skip();
}

void EffectTimingDialog::ValidateWindow()
{
    _start = SpinCtrl_StartTime->GetValue();
    _end = SpinCtrl_EndTime->GetValue();

    bool overlaps = false;
    for (int i = 0; i < _effectLayer->GetEffectCount() && !overlaps; ++i) {
        const Effect* other = _effectLayer->GetEffect(i);
        overlaps = other->GetID() != _effectId && _start < other->GetEndTimeMS() && _end > other->GetStartTimeMS();
    }

    FindWindow(wxID_OK)->Enable(!overlaps && _start != _end);
    StaticText_Status->SetForegroundColour(overlaps ? RedOrLightRed() : wxNullColour);
    if (overlaps) {
        StaticText_Status->SetLabel(_("Overlaps another effect on this layer."));
    } else {
        StaticText_Status->SetLabel(wxString::Format(_("From %s to %s"), FormatTime(_start), FormatTime(_end)));
    }
    StaticText_Status->Refresh();
}
