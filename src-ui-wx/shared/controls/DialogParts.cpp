/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "DialogParts.h"

#include <algorithm>

#include <wx/bitmap.h>
#include <wx/bmpbuttn.h>
#include <wx/colour.h>
#include <wx/filename.h>
#include <wx/intl.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

namespace {
    constexpr int PICTURE_SIZE = 30;
    constexpr int PICTURE_GAP = 4;
}

wxStaticText* CreateHelpText(wxWindow* parent, const wxString& text)
{
    auto* help = new wxStaticText(parent, wxID_ANY, text);
    help->SetWindowVariant(wxWINDOW_VARIANT_SMALL);
#ifndef __WXOSX__
    // The system grey for disabled text is too faint to read in dark mode.
    const wxColour fg = parent->GetForegroundColour();
    const wxColour bg = parent->GetBackgroundColour();
    auto blend = [](unsigned char f, unsigned char b) { return wxColour::AlphaBlend(f, b, 0.65); };
    help->SetForegroundColour(wxColour(blend(fg.Red(), bg.Red()), blend(fg.Green(), bg.Green()), blend(fg.Blue(), bg.Blue())));
#endif
    return help;
}

CurvePresetList::CurvePresetList(wxWindow* parent) :
    wxScrolledWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL | wxTAB_TRAVERSAL)
{
    const int gap = FromDIP(PICTURE_GAP);
    const int step = FromDIP(PICTURE_SIZE) + gap;
    _grid = new wxFlexGridSizer(1, gap, gap);
    _empty = CreateHelpText(this, _("No presets yet. Curves you export to the show folder are listed here."));
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(_empty);
    sizer->Add(_grid);
    SetSizer(sizer);
    SetScrollRate(0, step);
    SetMinSize(wxSize(6 * step, step));
    Bind(wxEVT_SIZE, [this, gap, step](wxSizeEvent& event) {
        _grid->SetCols(std::max(1, (GetClientSize().GetWidth() + gap) / step));
        event.Skip();
    });
}

wxSize CurvePresetList::GetPictureSize() const
{
    return FromDIP(wxSize(PICTURE_SIZE, PICTURE_SIZE));
}

bool CurvePresetList::Contains(const wxString& filename) const
{
    return std::any_of(GetChildren().begin(), GetChildren().end(), [&filename](const wxWindow* w) { return w->GetName() == filename; });
}

void CurvePresetList::Add(const wxString& filename, const wxBitmap& picture, std::function<void()> onClick)
{
    const wxString title = wxFileName(filename).GetName();
    auto* button = new wxBitmapButton(this, wxID_ANY, picture, wxDefaultPosition, GetPictureSize(), wxBU_AUTODRAW | wxBORDER_NONE,
                                      wxDefaultValidator, filename);
    button->SetLabel(title); // not drawn, but read aloud by screen readers
    button->SetToolTip(title);
    button->Bind(wxEVT_BUTTON, [onClick = std::move(onClick)](wxCommandEvent&) { onClick(); });
    _grid->Add(button);
}

void CurvePresetList::Finish()
{
    _empty->Show(_grid->IsEmpty());
    Layout();
    FitInside();
}
