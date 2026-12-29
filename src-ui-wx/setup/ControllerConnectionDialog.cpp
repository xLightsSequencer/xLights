/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "ControllerConnectionDialog.h"
#include "models/Model.h"
#include "models/Pixels.h"
#include "preferences/PreferencesLayout.h"

#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>

namespace {
wxString TitleFor(controller_connection_bulkedit type) {
    switch (type) {
    case controller_connection_bulkedit::CEBE_CONTROLLERCONNECTION:
        return _("Bulk Edit Controller Port");
    case controller_connection_bulkedit::CEBE_CONTROLLERCONNECTIONINCREMENT:
        return _("Bulk Edit Controller Port and Increment");
    case controller_connection_bulkedit::CEBE_CONTROLLERPROTOCOL:
        return _("Bulk Edit Controller Protocol");
    case controller_connection_bulkedit::CEBE_SMARTREMOTE:
        return _("Bulk Edit Smart Remote");
    case controller_connection_bulkedit::CEBE_SMARTREMOTETYPE:
        return _("Bulk Edit Smart Remote Type");
    case controller_connection_bulkedit::CEBE_CONTROLLERBRIGHTNESS:
        return _("Bulk Edit Controller Brightness");
    case controller_connection_bulkedit::CEBE_CONTROLLERGAMMA:
        return _("Bulk Edit Controller Gamma");
    case controller_connection_bulkedit::CEBE_CONTROLLERCOLOURORDER:
        return _("Bulk Edit Controller Color Order");
    case controller_connection_bulkedit::CEBE_CONTROLLERGROUPCOUNT:
        return _("Bulk Edit Controller Group Count");
    case controller_connection_bulkedit::CEBE_CONTROLLERDIRECTION:
        return _("Bulk Edit Controller Direction");
    case controller_connection_bulkedit::CEBE_CONTROLLERSTARTNULLNODES:
        return _("Bulk Edit Controller Start Null Nodes");
    case controller_connection_bulkedit::CEBE_CONTROLLERENDNULLNODES:
        return _("Bulk Edit Controller End Null Nodes");
    }
    return _("Bulk Edit");
}
}

ControllerConnectionDialog::ControllerConnectionDialog(wxWindow* parent, controller_connection_bulkedit type, wxWindowID id, const wxPoint& pos, const wxSize& size) :
    wxDialog(parent, id, TitleFor(type), pos, size, wxDEFAULT_DIALOG_STYLE), _type(type)
{
    auto* page = new wxPanel(this);
    PreferencesLayout layout(page);

    auto addOptional = [this, page, &layout](const wxString& check, const wxString& label, wxControl* value) {
        CheckBox_Set = new wxCheckBox(page, wxID_ANY, check);
        CheckBox_Set->Bind(wxEVT_CHECKBOX, [value](wxCommandEvent& event) { value->Enable(event.IsChecked()); });
        layout.AddCheckBox(CheckBox_Set, _("When this is off, the setting is removed from the selected models."));
        layout.AddRow(label, value);
        value->Disable();
    };
    auto makeSpin = [page](int min, int max, int value) {
        return new wxSpinCtrl(page, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, min, max, value);
    };

    switch (type) {
    case controller_connection_bulkedit::CEBE_CONTROLLERCONNECTION:
    case controller_connection_bulkedit::CEBE_CONTROLLERCONNECTIONINCREMENT:
    case controller_connection_bulkedit::CEBE_CONTROLLERPROTOCOL:
        Choice_Protocol = new wxChoice(page, wxID_ANY);
        Choice_Protocol->AppendString("");
        for (const auto& protocol : GetAllPixelTypes(true, true)) {
            Choice_Protocol->AppendString(wxString(protocol));
        }
        Choice_Protocol->SetSelection(1);
        layout.AddRow(_("Protocol"), Choice_Protocol);
        if (type != controller_connection_bulkedit::CEBE_CONTROLLERPROTOCOL) {
            SpinCtrl_Port = makeSpin(1, 100, 1);
            layout.AddRow(_("Port"), SpinCtrl_Port);
        }
        if (type == controller_connection_bulkedit::CEBE_CONTROLLERCONNECTIONINCREMENT) {
            layout.AddText(_("The first model gets this port. Each next model starts after the ports of the one before it."));
        }
        break;
    case controller_connection_bulkedit::CEBE_SMARTREMOTE:
    case controller_connection_bulkedit::CEBE_SMARTREMOTETYPE:
        Choice_SmartRemote = new wxChoice(page, wxID_ANY);
        layout.AddRow(type == controller_connection_bulkedit::CEBE_SMARTREMOTE ? _("Smart remote") : _("Smart remote type"), Choice_SmartRemote);
        break;
    case controller_connection_bulkedit::CEBE_CONTROLLERBRIGHTNESS:
        Brightness = makeSpin(0, 100, 100);
        addOptional(_("Set the brightness"), _("Brightness (%)"), Brightness);
        break;
    case controller_connection_bulkedit::CEBE_CONTROLLERGAMMA:
        Gamma = new wxSpinCtrlDouble(page, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 0.1, 5.0, 1.0, 0.1);
        addOptional(_("Set the gamma"), _("Gamma"), Gamma);
        break;
    case controller_connection_bulkedit::CEBE_CONTROLLERCOLOURORDER:
        ColorOrder = new wxChoice(page, wxID_ANY);
        for (const char* order : { "RGB", "RBG", "GBR", "GRB", "BGR", "BRG", "RGBW", "RBGW", "GBRW", "GRBW", "BGRW", "BRGW", "WRGB", "WRBG", "WGBR", "WGRB", "WBGR", "WBRG", "RGBWW", "RBGWW", "GBRWW", "GRBWW", "BGRWW", "BRGWW", "WWRGB", "WWRBG", "WWGBR", "WWGRB", "WWBGR", "WWBRG"  }) {
            ColorOrder->AppendString(order);
        }
        ColorOrder->SetSelection(0);
        addOptional(_("Set the color order"), _("Color order"), ColorOrder);
        break;
    case controller_connection_bulkedit::CEBE_CONTROLLERGROUPCOUNT:
        GroupCount = makeSpin(1, 100, 1);
        addOptional(_("Set the group count"), _("Group count"), GroupCount);
        break;
    case controller_connection_bulkedit::CEBE_CONTROLLERDIRECTION:
        PixelDirection = new wxChoice(page, wxID_ANY);
        PixelDirection->AppendString(_("Forward"));
        PixelDirection->AppendString(_("Reverse"));
        PixelDirection->SetSelection(0);
        addOptional(_("Set the direction"), _("Direction"), PixelDirection);
        break;
    case controller_connection_bulkedit::CEBE_CONTROLLERSTARTNULLNODES:
        StartNullNodes = makeSpin(0, 25, 0);
        addOptional(_("Set the null nodes at the start"), _("Start null nodes"), StartNullNodes);
        break;
    case controller_connection_bulkedit::CEBE_CONTROLLERENDNULLNODES:
        EndNullNodes = makeSpin(0, 25, 0);
        addOptional(_("Set the null nodes at the end"), _("End null nodes"), EndNullNodes);
        break;
    }
    layout.Finish();

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(page, 1, wxEXPAND);
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(8));
    SetSizerAndFit(sizer);
}

ControllerConnectionDialog::~ControllerConnectionDialog()
{
}

void ControllerConnectionDialog::Set(Model* m) {
    if (m != nullptr) {
        ControllerConnection& cc = m->GetCtrlConn();
        _protocol = cc.GetProtocol();
        if (_type == controller_connection_bulkedit::CEBE_CONTROLLERCONNECTION ||
            _type == controller_connection_bulkedit::CEBE_CONTROLLERCONNECTIONINCREMENT ||
            _type == controller_connection_bulkedit::CEBE_CONTROLLERPROTOCOL) {
            _protocol.UpperCase();
            Choice_Protocol->SetStringSelection(_protocol);
        }

        if (_type == controller_connection_bulkedit::CEBE_CONTROLLERCONNECTION ||
            _type == controller_connection_bulkedit::CEBE_CONTROLLERCONNECTIONINCREMENT) {
            SpinCtrl_Port->SetValue(cc.GetCtrlPort());
        }

        if (IsPixelProtocol(_protocol)) {
            if (_type == controller_connection_bulkedit::CEBE_CONTROLLERBRIGHTNESS) {
                if (cc.IsPropertySet(CtrlProps::BRIGHTNESS_ACTIVE)) {
                    CheckBox_Set->SetValue(true);
                    Brightness->Enable(true);
                    Brightness->SetValue(cc.GetBrightness());
                }
            }
            if (_type == controller_connection_bulkedit::CEBE_CONTROLLERGAMMA) {
                if (cc.IsPropertySet(CtrlProps::GAMMA_ACTIVE)) {
                    CheckBox_Set->SetValue(true);
                    Gamma->Enable(true);
                    Gamma->SetValue(cc.GetGamma());
                }
            }
            if (_type == controller_connection_bulkedit::CEBE_CONTROLLERSTARTNULLNODES) {
                if (cc.IsPropertySet(CtrlProps::START_NULLS_ACTIVE)) {
                    CheckBox_Set->SetValue(true);
                    StartNullNodes->Enable(true);
                    StartNullNodes->SetValue(cc.GetStartNulls());
                }
            }
            if (_type == controller_connection_bulkedit::CEBE_CONTROLLERENDNULLNODES) {
                if (cc.IsPropertySet(CtrlProps::END_NULLS_ACTIVE)) {
                    CheckBox_Set->SetValue(true);
                    EndNullNodes->Enable(true);
                    EndNullNodes->SetValue(cc.GetEndNulls());
                }
            }
            if (_type == controller_connection_bulkedit::CEBE_CONTROLLERCOLOURORDER) {
                if (cc.IsPropertySet(CtrlProps::COLOR_ORDER_ACTIVE)) {
                    CheckBox_Set->SetValue(true);
                    ColorOrder->Enable(true);
                    ColorOrder->SetStringSelection(cc.GetColorOrder());
                }
            }
            if (_type == controller_connection_bulkedit::CEBE_CONTROLLERDIRECTION) {
                if (cc.IsPropertySet(CtrlProps::REVERSE_ACTIVE)) {
                    CheckBox_Set->SetValue(true);
                    PixelDirection->Enable(true);
                    PixelDirection->SetSelection(cc.GetReverse());
                }
            }
            if (_type == controller_connection_bulkedit::CEBE_CONTROLLERGROUPCOUNT) {
                if (cc.IsPropertySet(CtrlProps::GROUP_COUNT_ACTIVE)) {
                    CheckBox_Set->SetValue(true);
                    GroupCount->Enable(true);
                    GroupCount->SetValue(cc.GetGroupCount());
                }
            }
            if (_type == controller_connection_bulkedit::CEBE_SMARTREMOTE) {
                Choice_SmartRemote->AppendString("None");
                int smartRemoteCount = m->GetSmartRemoteCount();
                for (int i = 0; i < smartRemoteCount; i++) {
                    Choice_SmartRemote->AppendString(wxString(char(65 + i)));
                }
                Choice_SmartRemote->SetSelection(0);

                if (cc.IsPropertySet(CtrlProps::USE_SMART_REMOTE)) {
                    Choice_SmartRemote->SetSelection(cc.GetSmartRemote());
                }
            }
            if (_type == controller_connection_bulkedit::CEBE_SMARTREMOTETYPE) {
                for (auto const& type: m->GetSmartRemoteTypes()) {
                    Choice_SmartRemote->AppendString(type);
                }
                Choice_SmartRemote->SetSelection(0);

                Choice_SmartRemote->SetStringSelection(cc.GetSmartRemoteType());
            }
        }
        if (_type == controller_connection_bulkedit::CEBE_CONTROLLERCONNECTION ||
            _type == controller_connection_bulkedit::CEBE_CONTROLLERCONNECTIONINCREMENT) {
            Choice_Protocol->SetFocus();
            Choice_Protocol->SetFocusFromKbd();
            SpinCtrl_Port->SetFocus();
            SpinCtrl_Port->SetFocusFromKbd();
        }
        if (_type == controller_connection_bulkedit::CEBE_CONTROLLERPROTOCOL) {
            Choice_Protocol->SetFocus();
            Choice_Protocol->SetFocusFromKbd();
        }
        if (CheckBox_Set != nullptr) {
            CheckBox_Set->SetFocus();
        }
        if (Choice_SmartRemote != nullptr) {
            Choice_SmartRemote->SetFocus();
        }
    }
}

void ControllerConnectionDialog::Get(ControllerConnection& cc, int strings) {
    if (_type == controller_connection_bulkedit::CEBE_CONTROLLERCONNECTION ||
        _type == controller_connection_bulkedit::CEBE_CONTROLLERCONNECTIONINCREMENT) {
        _protocol = Choice_Protocol->GetStringSelection().ToStdString();
        cc.SetProtocol(_protocol);
        cc.SetCtrlPort(SpinCtrl_Port->GetValue());
        if (_type == controller_connection_bulkedit::CEBE_CONTROLLERCONNECTIONINCREMENT) {
            SpinCtrl_Port->SetValue(SpinCtrl_Port->GetValue() + strings);
        }
    }

    if (_type == controller_connection_bulkedit::CEBE_CONTROLLERPROTOCOL) {
        _protocol = Choice_Protocol->GetStringSelection().ToStdString();
        cc.SetProtocol(_protocol);
    }

    if (IsPixelProtocol(_protocol)) {
        if (_type == controller_connection_bulkedit::CEBE_CONTROLLERBRIGHTNESS) {
            if (CheckBox_Set->IsChecked()) {
                cc.SetBrightness(Brightness->GetValue());
                cc.SetProperty(CtrlProps::BRIGHTNESS_ACTIVE);
            } else {
                cc.ClearProperty(CtrlProps::BRIGHTNESS_ACTIVE);
            }
        }
        if (_type == controller_connection_bulkedit::CEBE_CONTROLLERGAMMA) {
            if (CheckBox_Set->IsChecked()) {
                cc.SetGamma(Gamma->GetValue());
                cc.SetProperty(CtrlProps::GAMMA_ACTIVE);
            } else {
                cc.ClearProperty(CtrlProps::GAMMA_ACTIVE);
            }
        }
        if (_type == controller_connection_bulkedit::CEBE_CONTROLLERSTARTNULLNODES) {
            if (CheckBox_Set->IsChecked()) {
                cc.SetStartNulls(StartNullNodes->GetValue());
                cc.SetProperty(CtrlProps::START_NULLS_ACTIVE);
            } else {
                cc.ClearProperty(CtrlProps::START_NULLS_ACTIVE);
            }
        }
        if (_type == controller_connection_bulkedit::CEBE_CONTROLLERENDNULLNODES) {
            if (CheckBox_Set->IsChecked()) {
                cc.SetEndNulls(EndNullNodes->GetValue());
                cc.SetProperty(CtrlProps::END_NULLS_ACTIVE);
            } else {
                cc.ClearProperty(CtrlProps::END_NULLS_ACTIVE);
            }
        }
        if (_type == controller_connection_bulkedit::CEBE_CONTROLLERCOLOURORDER) {
            if (CheckBox_Set->IsChecked()) {
                cc.SetColorOrder(ColorOrder->GetStringSelection());
                cc.SetProperty(CtrlProps::COLOR_ORDER_ACTIVE);
            } else {
                cc.ClearProperty(CtrlProps::COLOR_ORDER_ACTIVE);
            }
        }
        if (_type == controller_connection_bulkedit::CEBE_CONTROLLERGROUPCOUNT) {
            if (CheckBox_Set->IsChecked()) {
                cc.SetGroupCount(GroupCount->GetValue());
                cc.SetProperty(CtrlProps::GROUP_COUNT_ACTIVE);
            } else {
                cc.ClearProperty(CtrlProps::GROUP_COUNT_ACTIVE);
            }
        }
        if (_type == controller_connection_bulkedit::CEBE_CONTROLLERDIRECTION) {
            if (CheckBox_Set->IsChecked()) {
                cc.SetReverse(PixelDirection->GetSelection());
                cc.SetProperty(CtrlProps::REVERSE_ACTIVE);
            } else {
                cc.ClearProperty(CtrlProps::REVERSE_ACTIVE);
            }
        }
        if (_type == controller_connection_bulkedit::CEBE_SMARTREMOTE) {
            cc.SetSmartRemote(Choice_SmartRemote->GetSelection());
        }
        if (_type == controller_connection_bulkedit::CEBE_SMARTREMOTETYPE) {
            cc.SetSmartRemoteType(Choice_SmartRemote->GetStringSelection());
        }
    }
}
