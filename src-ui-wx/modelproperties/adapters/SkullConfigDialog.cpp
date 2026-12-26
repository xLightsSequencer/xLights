/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "SkullConfigDialog.h"

#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/sizer.h>

#include "preferences/PreferencesLayout.h"

SkullConfigDialog::SkullConfigDialog(wxWindow* parent) :
    wxDialog(parent, wxID_ANY, _("Skull Setup")) {
    auto* page = new wxPanel(this);
    auto box = [page](const wxString& label) {
        auto* checkBox = new wxCheckBox(page, wxID_ANY, label);
        checkBox->SetValue(true);
        return checkBox;
    };
    CheckBox_Jaw = box(_("Jaw"));
    CheckBox_Pan = box(_("Pan"));
    CheckBox_Tilt = box(_("Tilt"));
    CheckBox_Nod = box(_("Nod"));
    CheckBox_EyeLR = box(_("Eyes left and right"));
    CheckBox_EyeUD = box(_("Eyes up and down"));
    CheckBox_Color = box(_("Eye color channels"));
    CheckBox_16bits = box(_("Use 16-bit channels"));
    CheckBox_Skulltronix = new wxCheckBox(page, wxID_ANY, _("Set up as a Skulltronix skull"));

    PreferencesLayout layout(page);
    layout.AddHeading(_("Servos"));
    layout.AddCheckBox(CheckBox_Jaw);
    layout.AddCheckBox(CheckBox_Pan);
    layout.AddCheckBox(CheckBox_Tilt);
    layout.AddCheckBox(CheckBox_Nod);
    layout.AddCheckBox(CheckBox_EyeLR);
    layout.AddCheckBox(CheckBox_EyeUD);
    layout.AddHeading(_("Channels"));
    layout.AddCheckBox(CheckBox_Color);
    layout.AddCheckBox(CheckBox_16bits, _("Finer movement, with two channels for each servo."));
    layout.AddCheckBox(CheckBox_Skulltronix, _("OK replaces the channels, ranges and angles of the servos with the Skulltronix ones."));
    layout.Finish();

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(page, 1, wxEXPAND);
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(8));
    SetSizerAndFit(sizer);
    CheckBox_Jaw->SetFocus();
}
