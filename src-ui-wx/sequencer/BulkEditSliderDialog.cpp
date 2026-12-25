/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "BulkEditSliderDialog.h"

#include <algorithm>
#include <cmath>

#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

#include "preferences/PreferencesLayout.h"
#include "shared/dialogs/ValueCurveDialog.h"
#include "shared/utils/wxUtilities.h"

BulkEditSliderDialog::BulkEditSliderDialog(wxWindow* parent, const std::string& label, int value, int min, int max, int pageSize, BESLIDERTYPE type, ValueCurveButton* vcb) :
    wxDialog(parent, wxID_ANY, _("Bulk Edit")), _type(type)
{
    auto* page = new wxPanel(this);
    auto* control = new wxPanel(page);
    Slider_BulkEdit = new wxSlider(control, wxID_ANY, value, min, max, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, "ID_SLIDER_BulkEdit");
    Slider_BulkEdit->SetPageSize(pageSize);
    Slider_BulkEdit->SetMinSize(wxSize(FromDIP(260), -1));
    BitmapButton_VC = new ValueCurveButton(control, wxID_ANY, wxNullBitmap, wxDefaultPosition, wxDefaultSize, wxBU_AUTODRAW, wxDefaultValidator, "ID_VALUECURVE_BulkEdit");
    BitmapButton_VC->SetToolTip(_("Use a value curve"));
    TextCtrl_BulkEdit = new wxTextCtrl(control, wxID_ANY, FormatValue(Slider_BulkEdit->GetValue()), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, "ID_TEXTCTRL_BulkEdit");
    const int textWidth = std::max({ FromDIP(60), TextCtrl_BulkEdit->GetSizeFromText(FormatValue(min)).x, TextCtrl_BulkEdit->GetSizeFromText(FormatValue(max)).x });
    TextCtrl_BulkEdit->SetMinSize(wxSize(textWidth, -1));
    auto* range = new wxStaticText(control, wxID_ANY, wxString::Format(_("%s to %s"), FormatValue(min), FormatValue(max)));

    auto* controlSizer = new wxBoxSizer(wxHORIZONTAL);
    controlSizer->Add(Slider_BulkEdit, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(8));
    controlSizer->Add(BitmapButton_VC, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(8));
    controlSizer->Add(TextCtrl_BulkEdit, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(8));
    controlSizer->Add(range, 0, wxALIGN_CENTER_VERTICAL);
    control->SetSizer(controlSizer);

    Slider_BulkEdit->Bind(wxEVT_SLIDER, &BulkEditSliderDialog::OnSliderUpdated, this);
    BitmapButton_VC->Bind(wxEVT_BUTTON, &BulkEditSliderDialog::OnValueCurveClick, this);
    TextCtrl_BulkEdit->Bind(wxEVT_TEXT, &BulkEditSliderDialog::OnText, this);
    control->Bind(EVT_VC_CHANGED, &BulkEditSliderDialog::OnVCChanged, this);

    if (vcb == nullptr) {
        BitmapButton_VC->Hide();
    } else {
        BitmapButton_VC->SetLimits(vcb->GetValue()->GetMin(), vcb->GetValue()->GetMax());
        BitmapButton_VC->SetValue(vcb->GetValue()->Serialise());
    }

    // AddRow adds the colon itself where the platform uses one.
    wxString name(label);
    if (name.EndsWith(":")) {
        name.RemoveLast();
    }

    PreferencesLayout layout(page);
    layout.AddText(_("Changes this setting in all selected effects."));
    layout.AddRow(name, control);
    layout.Finish();

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(page, 1, wxEXPAND);
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
    SetSizerAndFit(sizer);

    if (TextCtrl_BulkEdit->IsEnabled()) {
        TextCtrl_BulkEdit->SetFocus();
        TextCtrl_BulkEdit->SelectAll();
    }
}

int BulkEditSliderDialog::Divisor() const
{
    switch (_type) {
    case BESLIDERTYPE::BE_FLOAT1:
        return 10;
    case BESLIDERTYPE::BE_FLOAT2:
        return 100;
    case BESLIDERTYPE::BE_FLOAT360:
        return 360;
    case BESLIDERTYPE::BE_INT:
        break;
    }
    return 1;
}

wxString BulkEditSliderDialog::FormatValue(int value) const
{
    if (_type == BESLIDERTYPE::BE_INT) {
        return wxString::Format("%d", value);
    }
    return wxString::Format(_type == BESLIDERTYPE::BE_FLOAT1 ? "%.1f" : "%.2f", (float)value / (double)Divisor());
}

void BulkEditSliderDialog::OnSliderUpdated(wxCommandEvent& event)
{
    const wxString s = FormatValue(Slider_BulkEdit->GetValue());
    if (TextCtrl_BulkEdit->GetValue() != s) {
        TextCtrl_BulkEdit->SetValue(s);
    }
}

void BulkEditSliderDialog::OnText(wxCommandEvent& event)
{
    int value;
    if (_type == BESLIDERTYPE::BE_INT) {
        value = wxAtoi(TextCtrl_BulkEdit->GetValue());
    } else {
        value = std::lround(wxAtof(TextCtrl_BulkEdit->GetValue()) * Divisor());
    }
    if (Slider_BulkEdit->GetValue() != value) {
        Slider_BulkEdit->SetValue(value);
    }
}

void BulkEditSliderDialog::OnVCChanged(wxCommandEvent& event)
{
    const bool active = BitmapButton_VC->GetValue()->IsActive();
    Slider_BulkEdit->Enable(!active);
    TextCtrl_BulkEdit->Enable(!active);
}

void BulkEditSliderDialog::OnValueCurveClick(wxCommandEvent& event)
{
    BitmapButton_VC->ToggleActive();
    if (BitmapButton_VC->GetValue()->IsActive()) {
        ValueCurveDialog vcd(this, BitmapButton_VC->GetValue(), false, ValueCurve::GetSequenceElements());
        OptimiseDialogPosition(&vcd);
        if (vcd.ShowModal() != wxOK) {
            BitmapButton_VC->SetActive(false);
        }
        BitmapButton_VC->UpdateState();
    }
}
