/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "ResizeImageDialog.h"

#include <algorithm>
#include <cmath>

#include <wx/checkbox.h>
#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

#include "preferences/PreferencesLayout.h"

static constexpr int METHOD_CROP_OR_BORDER = 4;
static constexpr int MAX_PIXELS = 10000;

ResizeImageDialog::ResizeImageDialog(wxWindow* parent) :
    wxDialog(parent, wxID_ANY, _("Resize Image"))
{
    auto* page = new wxPanel(this);
    StaticText_CurrentSize = new wxStaticText(page, wxID_ANY, wxEmptyString);
    WidthSpinCtrl = new wxSpinCtrl(page, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 1, MAX_PIXELS, 1);
    HeightSpinCtrl = new wxSpinCtrl(page, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 1, MAX_PIXELS, 1);
    for (auto* spin : { WidthSpinCtrl, HeightSpinCtrl }) {
        spin->SetMinSize(spin->GetBestSize()); // it follows the limits, which change
    }
    CheckBox_KeepProportions = new wxCheckBox(page, wxID_ANY, _("Keep proportions"));
    CheckBox_KeepProportions->SetValue(true);
    // The callers use the position in this list.
    ResizeChoice = new wxChoice(page, wxID_ANY);
    ResizeChoice->Append(_("Sharp pixels (nearest)"));
    ResizeChoice->Append(_("Smooth (bilinear)"));
    ResizeChoice->Append(_("Smoother (bicubic)"));
    ResizeChoice->Append(_("Average, for making smaller (box)"));
    ResizeChoice->Append(_("No scaling, crop or add a border"));
    ResizeChoice->SetSelection(0);

    PreferencesLayout layout(page);
    layout.AddRow(_("Current size"), StaticText_CurrentSize);
    layout.AddRow(_("Width (pixels)"), WidthSpinCtrl);
    layout.AddRow(_("Height (pixels)"), HeightSpinCtrl);
    layout.AddCheckBox(CheckBox_KeepProportions);
    layout.AddRow(_("Method"), ResizeChoice);
    layout.Finish();

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(page, 1, wxEXPAND);
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, FromDIP(10));
    SetSizerAndFit(sizer);

    Bind(wxEVT_INIT_DIALOG, &ResizeImageDialog::OnInit, this);
    // The text event as well: a size that is being typed has not been sent as a spin event yet.
    // On macOS GetValue() is still the old size then, only the event has the typed one.
    for (auto* spin : { WidthSpinCtrl, HeightSpinCtrl }) {
        spin->Bind(wxEVT_SPINCTRL, [this, spin](wxSpinEvent&) { OnSizeChanged(spin, spin->GetValue()); });
        spin->Bind(wxEVT_TEXT, [this, spin](wxCommandEvent& event) {
            if (!event.GetString().empty()) {
                OnSizeChanged(spin, event.GetInt());
            }
        });
    }
    CheckBox_KeepProportions->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) {
        UpdateLimits();
        if (_lastChanged == nullptr) {
            OnSizeChanged(WidthSpinCtrl, WidthSpinCtrl->GetValue());
        } else {
            OnSizeChanged(_lastChanged, _lastValue);
        }
    });
    // Enter can close the dialog before the typed size has become the value the callers read.
    Bind(wxEVT_BUTTON, [this](wxCommandEvent& event) {
        if (_lastChanged != nullptr) {
            _lastChanged->SetValue(_lastValue);
        }
        event.Skip();
    }, wxID_OK);
    ResizeChoice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { OnMethodChanged(); });
    WidthSpinCtrl->SetFocus();
}

ResizeImageDialog::~ResizeImageDialog()
{
}

void ResizeImageDialog::OnInit(wxInitDialogEvent& event)
{
    event.Skip();
    _original = wxSize(WidthSpinCtrl->GetValue(), HeightSpinCtrl->GetValue());
    StaticText_CurrentSize->SetLabel(wxString::Format(_("%d x %d pixels"), _original.x, _original.y));
    OnMethodChanged();
    Fit();
    CenterOnParent();
}

void ResizeImageDialog::OnMethodChanged()
{
    // Cropping or adding a border is done to change the proportions.
    CheckBox_KeepProportions->Enable(ResizeChoice->GetSelection() != METHOD_CROP_OR_BORDER);
    UpdateLimits();
    if (_lastChanged != nullptr) {
        OnSizeChanged(_lastChanged, _lastValue);
    }
}

bool ResizeImageDialog::KeepsProportions() const
{
    return CheckBox_KeepProportions->GetValue() && CheckBox_KeepProportions->IsEnabled();
}

// With the proportions kept, a size can only go as high as the other one still fits its limit.
void ResizeImageDialog::UpdateLimits()
{
    wxSize limit(MAX_PIXELS, MAX_PIXELS);
    if (KeepsProportions() && _original.x > 0 && _original.y > 0) {
        limit.x = std::clamp((int)((double)MAX_PIXELS * _original.x / _original.y), 1, MAX_PIXELS);
        limit.y = std::clamp((int)((double)MAX_PIXELS * _original.y / _original.x), 1, MAX_PIXELS);
    }
    _updating = true;
    WidthSpinCtrl->SetRange(1, limit.x);
    HeightSpinCtrl->SetRange(1, limit.y);
    _updating = false;
}

void ResizeImageDialog::OnSizeChanged(wxSpinCtrl* changed, int value)
{
    if (_updating || _original.x <= 0 || _original.y <= 0) {
        return;
    }
    _lastChanged = changed;
    _lastValue = std::clamp(value, changed->GetMin(), changed->GetMax());
    if (!KeepsProportions()) {
        return;
    }
    const bool width = changed == WidthSpinCtrl;
    auto* other = width ? HeightSpinCtrl : WidthSpinCtrl;
    const double ratio = width ? (double)_original.y / _original.x : (double)_original.x / _original.y;
    _updating = true;
    other->SetValue(std::clamp((int)std::lround(_lastValue * ratio), other->GetMin(), other->GetMax()));
    _updating = false;
}
