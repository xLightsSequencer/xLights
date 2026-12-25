/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "LorConvertDialog.h"
#include "preferences/PreferencesLayout.h"

#include <wx/checkbox.h>
#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/sizer.h>

LorConvertDialog::LorConvertDialog(wxWindow* parent) :
    wxDialog(parent, wxID_ANY, _("Import LOR Sequence")) {
    auto* page = new wxPanel(this);
    CheckBoxOffAtEnd = new wxCheckBox(page, wxID_ANY, _("Turn all channels off at the end"));
    CheckBoxMapEmptyChannels = new wxCheckBox(page, wxID_ANY, _("Include channels without effects"));
    MapLORChannelsWithNoNetwork = new wxCheckBox(page, wxID_ANY, _("Include channels without a network"));

    PreferencesLayout layout(page);
    layout.AddCheckBox(CheckBoxOffAtEnd);
    layout.AddCheckBox(CheckBoxMapEmptyChannels, _("When off, channels that have no effects in the LOR file are left out."));
    layout.AddCheckBox(MapLORChannelsWithNoNetwork, _("When on, channels that have no network in the LOR file are added one after the other."));
    layout.Finish();

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(page, 1, wxEXPAND);
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(8));
    FindWindow(wxID_OK)->SetLabel(_("Import"));
    SetSizerAndFit(sizer);
    CentreOnParent();
}
