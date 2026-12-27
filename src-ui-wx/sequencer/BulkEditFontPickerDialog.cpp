/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "BulkEditFontPickerDialog.h"

#include <algorithm>

#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/sizer.h>

#include "preferences/PreferencesLayout.h"

BulkEditFontPickerDialog::BulkEditFontPickerDialog(wxWindow* parent, const std::string& label, const std::string& value) :
    wxDialog(parent, wxID_ANY, _("Bulk Edit"))
{
    auto* page = new wxPanel(this);
    wxFont font;
    font.SetNativeFontInfoUserDesc(value);
    FontPickerCtrl1 = new wxFontPickerCtrl(page, wxID_ANY, wxNullFont, wxDefaultPosition, wxDefaultSize, wxFNTP_FONTDESC_AS_LABEL);
    FontPickerCtrl1->SetSelectedFont(font);
    FontPickerCtrl1->SetMinSize(wxSize(std::max(FromDIP(220), FontPickerCtrl1->GetBestSize().x), -1));

    // AddRow adds the colon itself where the platform uses one.
    wxString name(label);
    if (name.EndsWith(":")) {
        name.RemoveLast();
    }

    PreferencesLayout layout(page);
    layout.AddText(_("Changes this setting in all selected effects."));
    layout.AddRow(name, FontPickerCtrl1);
    layout.Finish();

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(page, 1, wxEXPAND);
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
    SetSizerAndFit(sizer);

    FontPickerCtrl1->SetFocus();
}

std::string BulkEditFontPickerDialog::GetValue() const
{
    wxFont f = FontPickerCtrl1->GetSelectedFont();
    if (f.IsOk()) {
        wxString FontDesc = f.GetNativeFontInfoUserDesc();
        FontDesc.Replace(" unknown-90", "");
        return FontDesc.ToStdString();
    }
    return "";
}
