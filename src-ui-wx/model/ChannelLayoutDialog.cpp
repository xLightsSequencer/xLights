/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "ChannelLayoutDialog.h"

#include <algorithm>
#include <array>
#include <string>

#include <wx/button.h>
#include <wx/display.h>
#include <wx/font.h>
#include <wx/html/htmlwin.h>
#include <wx/html/htmprint.h>
#include <wx/intl.h>
#include <wx/sizer.h>
#include <wx/slider.h>
#include <wx/stattext.h>

#include "UtilFunctions.h"
#include "shared/utils/wxUtilities.h"

namespace {
constexpr int ZOOM_MIN = 10;
constexpr int ZOOM_MAX = 300;
constexpr int ZOOM_STEP = 10;

// mirrors wx's own wxGetDefaultHTMLFontSize() so 100% renders identically to an unzoomed page
int DefaultHtmlFontSize() {
    return std::max(10, wxNORMAL_FONT->GetPointSize());
}
}

ChannelLayoutDialog::ChannelLayoutDialog(wxWindow* parent) :
    wxDialog(parent, wxID_ANY, _("Node Layout"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX)
{
    auto* tools = new wxBoxSizer(wxHORIZONTAL);
    const int gap = FromDIP(8);
    tools->Add(new wxStaticText(this, wxID_ANY, _("Zoom:")), 0, wxALIGN_CENTER_VERTICAL);
    SliderZoom = new wxSlider(this, wxID_ANY, 100, ZOOM_MIN, ZOOM_MAX, wxDefaultPosition, wxSize(FromDIP(150), -1));
    SliderZoom->SetToolTip(_("Hold Ctrl/Cmd and use the mouse wheel over the node layout to zoom."));
    tools->Add(SliderZoom, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, gap);
    StaticTextZoom = new wxStaticText(this, wxID_ANY, "300%", wxDefaultPosition, wxDefaultSize, wxALIGN_RIGHT | wxST_NO_AUTORESIZE);
    tools->Add(StaticTextZoom, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, gap);
    auto* fit = new wxButton(this, wxID_ANY, _("Fit"));
    fit->SetToolTip(_("Fit the complete node layout in the window."));
    tools->Add(fit, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, gap);
    tools->AddStretchSpacer();
    auto* browser = new wxButton(this, wxID_ANY, _("Open in Browser"));
    tools->Add(browser, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, gap);
    auto* print = new wxButton(this, wxID_ANY, _("Print..."));
    tools->Add(print, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, gap);

    HtmlWindow1 = new wxHtmlWindow(this, wxID_ANY);
    HtmlWindow1->SetMinSize(FromDIP(wxSize(300, 200)));

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    const int margin = FromDIP(12);
    sizer->Add(tools, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
    sizer->AddSpacer(gap);
    sizer->Add(HtmlWindow1, 1, wxEXPAND | wxLEFT | wxRIGHT, margin);
    sizer->Add(CreateStdDialogButtonSizer(wxCLOSE), 0, wxEXPAND | wxALL, gap);
    SetSizerAndFit(sizer);
    SetAffirmativeId(wxID_CLOSE);
    SetEscapeId(wxID_CLOSE);
    auto* close = static_cast<wxButton*>(FindWindow(wxID_CLOSE));
    close->SetDefault();
    close->SetFocus();

    wxPoint position = wxDefaultPosition;
    wxSize size = wxDefaultSize;
    LoadWindowPosition("xLightsNodeLayoutPosition", size, position);
    const bool remembered = size.IsFullySpecified();
    if (remembered) {
        SetPosition(position);
    } else {
        size = FromDIP(wxSize(900, 700));
    }
    size.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(size);
    if (!remembered) {
        CentreOnParent();
    }
    EnsureWindowIsOnScreen(this);

    SliderZoom->Bind(wxEVT_SLIDER, [this](wxCommandEvent&) { ApplyZoom(SliderZoom->GetValue()); });
    fit->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { FitNodeLayoutToWindow(); });
    browser->Bind(wxEVT_BUTTON, &ChannelLayoutDialog::OnButtonOpenInBrowerClick, this);
    print->Bind(wxEVT_BUTTON, &ChannelLayoutDialog::OnButton_PrintClick, this);
    HtmlEasyPrint=new wxHtmlEasyPrinting("xLights Printing", this);
    HtmlWindow1->Bind(wxEVT_MOUSEWHEEL, &ChannelLayoutDialog::OnHtmlMouseWheel, this);
}

ChannelLayoutDialog::~ChannelLayoutDialog()
{
    SaveWindowPosition("xLightsNodeLayoutPosition", this);
    delete HtmlEasyPrint;
}

void ChannelLayoutDialog::OnButton_PrintClick(wxCommandEvent& event)
{
    HtmlEasyPrint->SetStandardFonts(7, "Arial");
    HtmlEasyPrint->PageSetup();
    HtmlEasyPrint->PreviewText(HtmlSource);
}

void ChannelLayoutDialog::SetHtmlSource(wxString& html)
{
    HtmlSource=html;
    // set the fonts while the window is still empty; SetFonts reparses the page,
    // so doing it after SetPage would parse a large layout twice
    ApplyZoom(_zoomPercent);
    HtmlWindow1->SetPage(GetDisplayHtml());
}

void ChannelLayoutDialog::OnButtonOpenInBrowerClick(wxCommandEvent& event)
{
	ViewTempFile(HtmlSource, "ModelHTML", "html");
}

void ChannelLayoutDialog::OnHtmlMouseWheel(wxMouseEvent& event)
{
    if (!event.CmdDown() || event.GetWheelAxis() == wxMOUSE_WHEEL_HORIZONTAL) {
        event.Skip();
        return;
    }

    const int wheelDelta = event.GetWheelDelta();
    if (wheelDelta <= 0) {
        event.Skip();
        return;
    }

    _wheelRotation += event.GetWheelRotation();
    const int steps = _wheelRotation / wheelDelta;
    _wheelRotation %= wheelDelta;
    if (steps != 0) {
        ApplyZoom(_zoomPercent + steps * ZOOM_STEP);
    }
}

int ChannelLayoutDialog::ZoomToFontSize(int zoomPercent) const
{
    return std::max(1, (DefaultHtmlFontSize() * zoomPercent + 50) / 100);
}

int ChannelLayoutDialog::FontSizeToZoom(int fontSize) const
{
    const int defaultFontSize = DefaultHtmlFontSize();
    int zoomPercent = std::clamp((fontSize * 100 + defaultFontSize / 2) / defaultFontSize, ZOOM_MIN, ZOOM_MAX);
    while (zoomPercent > ZOOM_MIN && ZoomToFontSize(zoomPercent) > fontSize) {
        --zoomPercent;
    }
    while (zoomPercent < ZOOM_MAX && ZoomToFontSize(zoomPercent) < fontSize) {
        ++zoomPercent;
    }
    return zoomPercent;
}

void ChannelLayoutDialog::ApplyZoom(int zoomPercent)
{
    _zoomPercent = std::clamp(zoomPercent, ZOOM_MIN, ZOOM_MAX);
    if (SliderZoom->GetValue() != _zoomPercent) {
        SliderZoom->SetValue(_zoomPercent);
    }
    StaticTextZoom->SetLabel(wxString::Format("%d%%", _zoomPercent));
    ApplyFontSize(ZoomToFontSize(_zoomPercent));
}

void ChannelLayoutDialog::ApplyFontSize(int fontSize)
{
    // SetFonts reparses and relays out the whole page, which is expensive on a large
    // grid, and many zoom percentages map to the same point size
    if (fontSize == _fontSize) {
        return;
    }
    _fontSize = fontSize;

    int viewX = 0;
    int viewY = 0;
    HtmlWindow1->GetViewStart(&viewX, &viewY);

    // slots 2-7 reproduce wx's own wxBuildFontSizes() so everything outside the node
    // grid keeps its normal size; only slot 1, which the grid cells use, follows the zoom
    const int defaultFontSize = DefaultHtmlFontSize();
    const std::array<int, 7> fontSizes {
        fontSize,
        std::max(1, defaultFontSize * 83 / 100),
        defaultFontSize,
        std::max(1, defaultFontSize * 120 / 100),
        std::max(1, defaultFontSize * 144 / 100),
        std::max(1, defaultFontSize * 173 / 100),
        std::max(1, defaultFontSize * 2)
    };
    HtmlWindow1->SetFonts(wxNORMAL_FONT->GetFaceName(), wxEmptyString, fontSizes.data());
    HtmlWindow1->Scroll(viewX, viewY);
}

void ChannelLayoutDialog::FitNodeLayoutToWindow()
{
    int minimum = ZoomToFontSize(ZOOM_MIN);
    int maximum = ZoomToFontSize(ZOOM_MAX);
    int bestFit = minimum;

    while (minimum <= maximum) {
        const int candidate = (minimum + maximum) / 2;
        ApplyFontSize(candidate);

        const wxSize contentSize = HtmlWindow1->GetVirtualSize();
        const wxSize windowSize = HtmlWindow1->GetClientSize();
        if (contentSize.GetWidth() <= windowSize.GetWidth() && contentSize.GetHeight() <= windowSize.GetHeight()) {
            bestFit = candidate;
            minimum = candidate + 1;
        } else {
            maximum = candidate - 1;
        }
    }

    ApplyZoom(FontSizeToZoom(bestFit));
    HtmlWindow1->Scroll(0, 0);
}

wxString ChannelLayoutDialog::GetDisplayHtml() const
{
    const std::string src = HtmlSource.utf8_string();
    const std::string tableStartTag = "<table border=1>";
    const size_t tableStart = src.find(tableStartTag);
    if (tableStart == std::string::npos) {
        return HtmlSource;
    }

    size_t tableEnd = src.find("</table>", tableStart + tableStartTag.length());
    if (tableEnd == std::string::npos) {
        tableEnd = src.length();
    }

    // built in one pass rather than inserting into the source: a big model has tens of
    // thousands of cells and each insert would shift the whole remaining document
    std::string html;
    html.reserve(src.length() * 5 / 4);
    html.append(src, 0, tableStart);

    size_t pos = tableStart;
    while (true) {
        const size_t cellStart = src.find("<td", pos);
        if (cellStart == std::string::npos || cellStart >= tableEnd) {
            break;
        }
        const size_t openingTagEnd = src.find('>', cellStart);
        if (openingTagEnd == std::string::npos) {
            break;
        }
        const size_t cellEnd = src.find("</td>", openingTagEnd);
        if (cellEnd == std::string::npos || cellEnd > tableEnd) {
            break;
        }

        html.append(src, pos, openingTagEnd + 1 - pos);
        html += "<font size=1>";
        html.append(src, openingTagEnd + 1, cellEnd - (openingTagEnd + 1));
        html += "</font>";
        pos = cellEnd;
    }
    html.append(src, pos, std::string::npos);

    return wxString::FromUTF8(html);
}
