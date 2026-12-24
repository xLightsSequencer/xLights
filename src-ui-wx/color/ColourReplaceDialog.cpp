/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "ColourReplaceDialog.h"

#include <wx/bmpbuttn.h>
#include <wx/brush.h>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/dc.h>
#include <wx/intl.h>
#include <wx/msgdlg.h>
#include <wx/odcombo.h>
#include <wx/panel.h>
#include <wx/pen.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

#include "Color.h"
#include "color/wxColorCurveButton.h"
#include "color/wxColorCurveRenderer.h"
#include "shared/controls/DialogParts.h"
#include "xLightsMain.h"
#include "shared/utils/wxUtilities.h"

class ColoursList : public wxOwnerDrawnComboBox
{
public:
    ColoursList(wxWindow* parent, wxWindowID id,
               const wxPoint& pos = wxDefaultPosition,
               const wxSize& size = wxDefaultSize,
               long style = 0,
               const wxValidator& validator = wxDefaultValidator,
               const wxString& name = "ColoursList") :
        wxOwnerDrawnComboBox(parent, id, wxEmptyString, pos, size, 0, nullptr, style | wxCB_READONLY, validator, name)
    {
    }

    virtual wxCoord OnMeasureItem(size_t item) const
    {
        return FromDIP(20);
    }

    virtual wxCoord OnMeasureItemWidth(size_t item) const
    {
        return GetSize().GetWidth();
    }

    virtual void OnDrawItem(wxDC& dc, const wxRect& rect, int item, int flags) const
    {
        if (item == wxNOT_FOUND)
            return;

        wxString s = GetString(item);

        wxRect swatch(rect);
        swatch.Deflate(FromDIP(3));
        if (s.Contains("Active")) {
            ColorCurve cc(s.ToStdString());
            if (swatch.GetWidth() > 0 && swatch.GetHeight() > 0) {
                dc.DrawBitmap(wxColorCurveRenderer::GetColorCurveImage(cc, swatch.GetWidth(), swatch.GetHeight(), false), swatch.GetTopLeft());
            }
        } else {
            xlColor c;
            c.SetFromString(s.ToStdString());
            swatch.SetWidth(FromDIP(48));
            dc.SetPen(wxPen(LightOrMediumGrey()));
            dc.SetBrush(wxBrush(xlColorToWxColour(c)));
            dc.DrawRectangle(swatch);
            const wxString code = wxString((std::string)c).Upper();
            dc.DrawText(code, swatch.GetRight() + FromDIP(8), rect.GetTop() + (rect.GetHeight() - dc.GetTextExtent(code).GetHeight()) / 2);
        }
    }
};

ColourReplaceDialog::ColourReplaceDialog(xLightsFrame* frame, wxWindow* parent, wxWindowID id) :
    wxDialog(parent, id, _("Replace Color")), _frame(frame)
{
    _existing = new ColoursList(this, wxID_ANY);
    _existing->SetMinSize(wxSize(FromDIP(260), -1));
    _noColours = CreateHelpText(this);

    const wxSize swatch = FromDIP(wxSize(48, 24));
    // The edge of the panel shows as a thin border, or white is lost on a white window.
    auto* swatchFrame = new wxPanel(this);
    swatchFrame->SetBackgroundColour(LightOrMediumGrey());
    _ccb = new ColorCurveButton(swatchFrame, wxID_ANY, wxNullBitmap, wxDefaultPosition, swatch, wxBU_AUTODRAW | wxNO_BORDER, wxDefaultValidator, "IDCOLOUR");
    _ccb->SetMinSize(swatch);
    auto* swatchSizer = new wxBoxSizer(wxVERTICAL);
    swatchSizer->Add(_ccb, 0, wxALL, FromDIP(1));
    swatchFrame->SetSizer(swatchSizer);
    _newColour = new wxStaticText(this, wxID_ANY, wxEmptyString);
    auto* curve = new wxButton(this, wxID_ANY, _("Color Curve..."));
    curve->SetToolTip(_("Use a color curve instead of one color. A right-click on the color does the same."));
    _selectedOnly = new wxCheckBox(this, wxID_ANY, _("Selected effects only"));

    const int gap = FromDIP(10);
    auto* newRow = new wxBoxSizer(wxHORIZONTAL);
    newRow->Add(swatchFrame, 0, wxALIGN_CENTER_VERTICAL);
    newRow->Add(_newColour, 1, wxALIGN_CENTER_VERTICAL | wxLEFT, FromDIP(8));
    newRow->Add(curve, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, gap);

#ifdef __WXOSX__
    const int labelAlign = wxALIGN_CENTER_VERTICAL | wxALIGN_RIGHT;
    const wxString colon = ":";
#else
    const int labelAlign = wxALIGN_CENTER_VERTICAL | wxALIGN_LEFT;
    const wxString colon;
#endif
    auto* rows = new wxFlexGridSizer(2, gap, gap);
    rows->AddGrowableCol(1);
    rows->Add(new wxStaticText(this, wxID_ANY, _("Replace") + colon), 0, labelAlign);
    auto* existing = new wxBoxSizer(wxVERTICAL);
    existing->Add(_existing, 0, wxEXPAND);
    existing->Add(_noColours, 0, wxTOP, FromDIP(2));
    rows->Add(existing, 0, wxEXPAND);
    rows->Add(new wxStaticText(this, wxID_ANY, _("With") + colon), 0, labelAlign);
    rows->Add(newRow, 0, wxEXPAND);
    rows->Add(0, 0);
    rows->Add(_selectedOnly);

    auto* buttons = new wxStdDialogButtonSizer();
    _replace = new wxButton(this, wxID_ANY, _("Replace"));
    buttons->SetAffirmativeButton(_replace);
    buttons->SetCancelButton(new wxButton(this, wxID_CANCEL, _("Close")));
    buttons->Realize();
    _replace->SetDefault();

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(rows, 0, wxEXPAND | wxALL, gap);
    sizer->Add(CreateSeparatedSizer(buttons), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);
    SetSizer(sizer);

    _replace->Bind(wxEVT_BUTTON, &ColourReplaceDialog::OnReplace, this);
    curve->Bind(wxEVT_BUTTON, &ColourReplaceDialog::OnColorCurve, this);
    _selectedOnly->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { UpdateExistingColours(); });
    Bind(EVT_CC_CHANGED, [this](wxCommandEvent&) { ShowNewColour(); });

    _ccb->SetColor("#FFFFFF", false);
    ShowNewColour();
    UpdateExistingColours();
    _existing->SetFocus();
    CentreOnParent();
}

ColourReplaceDialog::~ColourReplaceDialog()
{
    // ~wxComboCtrlBase hides the popup, and the focus-loss repaint that triggers
    // calls back into OnMeasureItem after the ColoursList part is already gone.
    // Dismiss it here, while the derived object is still whole.
    if (_existing->IsPopupShown()) {
        _existing->HidePopup(false);
    }
}

void ColourReplaceDialog::UpdateExistingColours()
{
    auto usedColours = _frame->GetSequenceElements().GetUsedColours(_selectedOnly->GetValue());

    if (_existing->GetCount() != 0) {
        _existing->Clear();
    }

    for (const auto& it : usedColours) {
        _existing->AppendString(it);
    }

    const bool any = _existing->GetCount() > 0;
    if (any) {
        _existing->SetSelection(0);
    }
    _existing->Enable(any);
    _replace->Enable(any);
    _noColours->SetLabel(_selectedOnly->GetValue() ? _("The selected effects use no colors.") : _("The rows shown in the sequencer use no colors."));
    _noColours->Show(!any);
    GetSizer()->SetSizeHints(this);
    Refresh();
}

std::string ColourReplaceDialog::GetNewColour() const
{
    if (_ccb->GetValue()->IsActive()) {
        return _ccb->GetValue()->Serialise();
    }
    return (std::string)wxColourToXlColor(_ccb->GetBackgroundColour());
}

void ColourReplaceDialog::ShowNewColour()
{
    _newColour->SetLabel(_ccb->GetValue()->IsActive() ? wxString(_("Color curve")) : wxString(GetNewColour()).Upper());
    Layout();
}

void ColourReplaceDialog::OnColorCurve(wxCommandEvent& event)
{
    wxContextMenuEvent open(wxEVT_CONTEXT_MENU, _ccb->GetId());
    open.SetEventObject(_ccb);
    _ccb->GetEventHandler()->ProcessEvent(open);
}

void ColourReplaceDialog::OnReplace(wxCommandEvent& event)
{
    int replaced = _frame->GetSequenceElements().ReplaceColours(_frame, _existing->GetString(_existing->GetSelection()), GetNewColour(), _selectedOnly->GetValue());

    wxMessageBox(wxString::Format(wxPLURAL("%d color replaced.", "%d colors replaced.", replaced), replaced), _("Replace Color"), wxOK | wxCENTRE, this);

    UpdateExistingColours();
}
