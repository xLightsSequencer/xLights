/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "wxColorCurveButton.h"

#include <wx/dcmemory.h>
#include <wx/settings.h>

#include "color/ColorCurveDialog.h"
#include "color/wxColorCurveRenderer.h"
#include "shared/utils/wxUtilities.h"
#include "color/xlColourData.h"

wxDEFINE_EVENT(EVT_CC_CHANGED, wxCommandEvent);

ColorCurveButton::ColorCurveButton(wxWindow* parent,
                                   wxWindowID id,
                                   const wxBitmap& bitmap,
                                   const wxPoint& pos,
                                   const wxSize& size,
                                   long style,
                                   const wxValidator& validator,
                                   const wxString& name)
    : wxBitmapButton(parent, id, bitmap, pos, size, style, validator, name)
{
    _color = "#FFFFFF";
    _cc = new ColorCurve(name.ToStdString(), "Gradient", _color);
    Connect(id, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&ColorCurveButton::LeftClick);
    Connect(id, wxEVT_CONTEXT_MENU, (wxObjectEventFunction)&ColorCurveButton::RightClick);

    // UpdateBitmap sends no change event, so the effect does not count as edited.
    Bind(wxEVT_SYS_COLOUR_CHANGED, [this](wxSysColourChangedEvent& event) {
        event.Skip();
        UpdateBitmap();
    });
#ifdef __WXMSW__
    // The picture is drawn for one size, which changes with the display scaling.
    Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
        event.Skip();
        if (event.GetSize().GetWidth() > 0 && event.GetSize().GetHeight() > 0) {
            UpdateBitmap();
        }
    });
#endif
}

void ColorCurveButton::LeftClick(wxCommandEvent& event)
{
    ColorCurveButton* w = static_cast<ColorCurveButton*>(event.GetEventObject());
    wxColour color = w->GetBackgroundColour();
    auto applyColor = [this](const wxColour& c) {
        _cc->SetActive(false);
        _color = c.GetAsString();
        _cc->SetDefault(wxColourToXlColor(c));
        UpdateBitmap();
    };
    const ColorCurve savedCC = *_cc;
    const std::string savedColor = _color;
    bool previewed = false;
    auto const& [res, ncolor] = xlColourData::INSTANCE.ShowColorDialog(this, color, [&](const wxColour& c) {
        // Preview without reloading the colours panel, which would add every
        // intermediate colour to its list.
        applyColor(c);
        previewed = true;
        NotifyChange(false);
    });
    if (res == wxID_OK) {
        applyColor(ncolor);
        NotifyChange(true);
    } else if (previewed) {
        *_cc = savedCC;
        _color = savedColor;
        UpdateBitmap();
        NotifyChange(false);
    }
}

void ColorCurveButton::RightClick(wxContextMenuEvent& event)
{
    ColorCurveButton* w = static_cast<ColorCurveButton*>(event.GetEventObject());

    ColorCurveDialog ccd(this, w->GetValue());
    if (ccd.ShowModal() == wxID_OK) {
        w->SetActive(true);
        UpdateBitmap();
        NotifyChange(true);
    } else {
        if (ccd.DidExport()) {
            NotifyChange(true);
        }
    }
}

ColorCurveButton::~ColorCurveButton()
{
    if (_cc != nullptr) {
        delete _cc;
    }
}

void ColorCurveButton::SetActive(bool active, bool notify)
{
    _cc->SetActive(active);
    UpdateState(notify);
}

void ColorCurveButton::ToggleActive()
{
    _cc->ToggleActive();
    UpdateState();
}

void ColorCurveButton::SetDefaultCC(const std::string& color)
{
    _cc->SetDefault(xlColor(color));
}

void ColorCurveButton::SetColor(std::string color, bool notify)
{
    _cc->SetActive(false);
    _cc->SetDefault(xlColor(color));
    _color = color;
    UpdateBitmap();
    if (notify) {
        NotifyChange();
    }
}

void ColorCurveButton::UpdateBitmap()
{
    wxSize sz = GetSize();
    if (GetValue()->IsActive()) {
        wxBitmap bmp = wxColorCurveRenderer::GetColorCurveImage(*_cc, sz.GetWidth(), sz.GetHeight(), false);
        SetBitmapScale(bmp, this);
        SetBitmap(bmp);
        UnsetToolTip();
    } else {
        wxColor color(_color);
        SetBackgroundColour(color);
        SetForegroundColour(color);
        wxImage image(sz.GetWidth(), sz.GetHeight());
        xlColor xc = wxColourToXlColor(color);
        if (color.IsOk()) {
            image.SetRGB(wxRect(0, 0, sz.GetWidth(), sz.GetHeight()),
                         xc.red, xc.green, xc.blue);
        }
        if (wxSystemSettings::GetAppearance().IsDark()) {
            // a black or very dark color would look like a gap in the row
            const int w = FromDIP(1);
            const unsigned char grey = 80;
            image.SetRGB(wxRect(0, 0, sz.GetWidth(), w), grey, grey, grey);
            image.SetRGB(wxRect(0, sz.GetHeight() - w, sz.GetWidth(), w), grey, grey, grey);
            image.SetRGB(wxRect(0, 0, w, sz.GetHeight()), grey, grey, grey);
            image.SetRGB(wxRect(sz.GetWidth() - w, 0, w, sz.GetHeight()), grey, grey, grey);
        }
        wxBitmap bmp(image);
        SetBitmapScale(bmp, this);
        SetBitmap(bmp);
        SetToolTip(wxString::Format("%s\n%d,%d,%d\n%s", _color, xc.red, xc.green, xc.blue, GetColorName(xc)));
    }
    Refresh();
}

void ColorCurveButton::UpdateState(bool notify)
{
    UpdateBitmap();
    if (notify) {
        NotifyChange();
    }
}

void ColorCurveButton::SetValue(const wxString& value)
{
    _cc->Deserialise(value.ToStdString());
    _cc->SetId(GetName().ToStdString());
    UpdateState();
}

void ColorCurveButton::NotifyChange(bool coloursPanelReload)
{
    wxCommandEvent eventCCChange(EVT_CC_CHANGED);
    eventCCChange.SetInt(coloursPanelReload);
    eventCCChange.SetEventObject(this);
    wxPostEvent(GetParent(), eventCCChange);
}

ColorCurve* ColorCurveButton::GetValue() const
{
    return _cc;
}
