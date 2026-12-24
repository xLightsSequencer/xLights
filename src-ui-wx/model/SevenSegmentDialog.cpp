/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "SevenSegmentDialog.h"

#include <wx/bmpbndl.h>
#include <wx/image.h>
#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/statbmp.h>

#include "preferences/PreferencesLayout.h"
#include "sevensegment.xpm"

SevenSegmentDialog::SevenSegmentDialog(wxWindow* parent) :
    wxDialog(parent, wxID_ANY, _("7 Segment Display")) {
    auto* page = new wxPanel(this);
    wxImage image(sevensegment);
    wxBitmapBundle bitmaps(image);
    if (const wxSize size = FromDIP(image.GetSize()); size != image.GetSize()) {
        // From one size, wxWidgets only makes whole multiples.
        bitmaps = wxBitmapBundle::FromBitmaps(wxBitmap(image), wxBitmap(image.Scale(size.x, size.y, wxIMAGE_QUALITY_HIGH)));
    }
    auto* picture = new wxStaticBitmap(page, wxID_ANY, bitmaps);
    CheckBox_Thousands = new wxCheckBox(page, wxID_ANY, _("Thousands: 0000 to 9000"));
    CheckBox_Hundreds = new wxCheckBox(page, wxID_ANY, _("Hundreds: 000 to 900"));
    CheckBox_Colon = new wxCheckBox(page, wxID_ANY, _("Colon"));
    CheckBox_Tens = new wxCheckBox(page, wxID_ANY, _("Tens: 00 to 90"));
    CheckBox_Decimal = new wxCheckBox(page, wxID_ANY, _("Decimal point"));
    CheckBox_Ones = new wxCheckBox(page, wxID_ANY, _("Ones: 0 to 9"));

    PreferencesLayout layout(page);
    layout.AddText(_("Add states for these parts of the display, from left to right:"));
    layout.AddCheckBox(CheckBox_Thousands);
    layout.AddCheckBox(CheckBox_Hundreds);
    layout.AddCheckBox(CheckBox_Colon);
    layout.AddCheckBox(CheckBox_Tens);
    layout.AddCheckBox(CheckBox_Decimal);
    layout.AddCheckBox(CheckBox_Ones);
    auto* pictureSizer = new wxBoxSizer(wxHORIZONTAL);
    pictureSizer->Add(picture, 0, wxTOP, FromDIP(5));
    layout.AddWide(pictureSizer);
    layout.Finish();

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(page, 1, wxEXPAND);
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(8));
    SetSizerAndFit(sizer);
    CheckBox_Thousands->SetFocus();
}
