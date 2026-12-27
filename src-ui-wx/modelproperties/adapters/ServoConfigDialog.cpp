/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "ServoConfigDialog.h"

#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/sizer.h>

#include "preferences/PreferencesLayout.h"

ServoConfigDialog::ServoConfigDialog(wxWindow* parent) :
    wxDialog(parent, wxID_ANY, _("Servo Setup")) {
    auto* page = new wxPanel(this);
    auto spin = [page]() {
        auto* ctrl = new wxSpinCtrl(page, wxID_ANY, "1", wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 1, 24, 1);
        // Otherwise a control gets narrower when its range is made smaller.
        ctrl->SetMinSize(ctrl->GetBestSize());
        return ctrl;
    };
    SpinCtrl_NumServos = spin();
    SpinCtrl_NumStatic = spin();
    SpinCtrl_NumMotion = spin();
    CheckBox_16bits = new wxCheckBox(page, wxID_ANY, _("Use 16-bit channels"));
    CheckBox_16bits->SetValue(true);

    PreferencesLayout layout(page);
    layout.AddRow(_("Servos"), SpinCtrl_NumServos);
    layout.AddRow(_("Static meshes"), SpinCtrl_NumStatic);
    layout.AddRow(_("Motion meshes"), SpinCtrl_NumMotion);
    layout.AddText(_("There can be as many motion meshes as servos."));
    layout.AddCheckBox(CheckBox_16bits, _("Finer movement, with two channels for each servo. Changing this renumbers the channels of all servos."));
    layout.Finish();

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(page, 1, wxEXPAND);
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(8));
    SetSizerAndFit(sizer);

    SpinCtrl_NumServos->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent&) {
        SpinCtrl_NumMotion->SetRange(1, SpinCtrl_NumServos->GetValue());
    });
    SpinCtrl_NumServos->SetFocus();
}
