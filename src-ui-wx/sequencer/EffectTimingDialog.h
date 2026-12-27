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

#include <algorithm>

#include <wx/dialog.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>

class Effect;
class EffectLayer;

// Keeps its value on a multiple of the step, and tells its parent about every change.
class StepSpinCtrl : public wxSpinCtrl
{
    int _step = 1;
    int _value = 0; // as last accepted
    wxWindow* _parent;

    void OnKillFocus(wxFocusEvent& event)
    {
        long value = 0;
        if (!GetTextValue().ToLong(&value)) {
            SetValue(_value); // Windows would take the lowest value
        }
        wxPostEvent(_parent, event);
        event.Skip();
    }

    void OnSpin(wxSpinEvent& event)
    {
        SetValue(GetValue());
        event.Skip();
    }

public:
    StepSpinCtrl(wxWindow* parent, wxWindowID id) :
        wxSpinCtrl(parent, id, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS | wxALIGN_RIGHT), _parent(parent)
    {
        Bind(wxEVT_SPINCTRL, &StepSpinCtrl::OnSpin, this);
        Bind(wxEVT_KILL_FOCUS, &StepSpinCtrl::OnKillFocus, this);
    }

    void SetStep(int step)
    {
        _step = step;
        SetIncrement(step);
    }

    // Goes to the nearest step.
    virtual void SetValue(int value)
    {
        const int oldValue = GetValue();
        const int v = std::clamp((value + _step / 2) / _step * _step, GetMin(), GetMax());
        wxSpinCtrl::SetValue(v);
        _value = v;

        if (v != oldValue) {
            wxSpinEvent event(wxEVT_SPINCTRL, GetId());
            event.SetEventObject(this);
            event.SetInt(v);
            wxPostEvent(_parent, event);
        }
    }

    // Takes over typed text, or goes back to the last value when it is not a number.
    // On macOS GetValue only sees the text once the box loses focus.
    void CommitText()
    {
        long value = 0;
        SetValue(GetTextValue().ToLong(&value) ? (int)std::clamp<long>(value, GetMin(), GetMax()) : _value);
    }
};

class EffectTimingDialog : public wxDialog
{
public:
    EffectTimingDialog(wxWindow* parent, Effect* eff, EffectLayer* el, int timingInterval, int sequenceEndMS);
    int GetStartTime() const { return SpinCtrl_StartTime->GetValue(); }
    int GetEndTime() const { return SpinCtrl_EndTime->GetValue(); }

    StepSpinCtrl* SpinCtrl_Duration;
    StepSpinCtrl* SpinCtrl_EndTime;
    StepSpinCtrl* SpinCtrl_StartTime;
    wxStaticText* StaticText_Status;

private:
    static const long ID_SPINCTRL1;
    static const long ID_SPINCTRL2;
    static const long ID_SPINCTRL3;

    void OnOk(wxCommandEvent& event);
    void OnSpinCtrl_StartTimeChange(wxSpinEvent& event);
    void OnSpinCtrl_DurationChange(wxSpinEvent& event);
    void OnSpinCtrl_EndTimeChange(wxSpinEvent& event);
    void OnSpinCtrl_StartTimeLoseFocus(wxFocusEvent& event);
    void OnSpinCtrl_DurationLoseFocus(wxFocusEvent& event);
    void OnSpinCtrl_EndTimeLoseFocus(wxFocusEvent& event);

    void ValidateWindow();
    void StartTimeChange();
    void DurationChange();
    void EndTimeChange();

    int _timeInterval;
    EffectLayer* _effectLayer;
    int _effectId;
    int _start = 0; // as last checked by ValidateWindow
    int _end = 0;
};
