/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "LinkJukeboxButtonDialog.h"

#include <algorithm>
#include <list>

#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/sizer.h>

#include "UtilFunctions.h"
#include "media/JukeboxPanel.h"
#include "preferences/PreferencesLayout.h"
#include "sequencer/MainSequencer.h"

LinkJukeboxButtonDialog::LinkJukeboxButtonDialog(wxWindow* parent, int button, ButtonControl* buttonControl, MainSequencer* mainSequencer) :
    wxDialog(parent, wxID_ANY, wxString::Format(_("Link Jukebox Button %d"), button)), _mainSequencer(mainSequencer)
{
    auto* page = new wxPanel(this);
    RadioButton_MLT = new wxRadioButton(page, wxID_ANY, _("Play one effect"), wxDefaultPosition, wxDefaultSize, wxRB_GROUP);
    RadioButton_MLT->SetValue(true);
    Choice_Model = new wxChoice(page, wxID_ANY);
    Choice_Layer = new wxChoice(page, wxID_ANY);
    Choice_Time = new wxChoice(page, wxID_ANY);
    RadioButton_ED = new wxRadioButton(page, wxID_ANY, _("Play the first effect with a description"));
    Choice_Description = new wxChoice(page, wxID_ANY);
    TextCtrl_Tooltip = new wxTextCtrl(page, wxID_ANY);
    CheckBox_LoopEffect = new wxCheckBox(page, wxID_ANY, _("Loop effect playback"));
    CheckBox_LoopEffect->SetValue(true);
    _reason = new wxStaticText(page, wxID_ANY, wxEmptyString);

    LoadChoices();
    if (buttonControl != nullptr) {
        CheckBox_LoopEffect->SetValue(buttonControl->_loop);
        TextCtrl_Tooltip->SetValue(buttonControl->_tooltip);
        if (buttonControl->_type == ButtonControl::LOOKUPTYPE::LTDESCRIPTION) {
            RadioButton_ED->SetValue(true);
            Choice_Description->SetStringSelection(buttonControl->_description);
        } else {
            RadioButton_MLT->SetValue(true);
            Choice_Layer->Clear();
            Choice_Time->Clear();
            Choice_Model->SetStringSelection(buttonControl->_element);
            LoadChoices();
            Choice_Time->Clear();
            Choice_Layer->SetStringSelection(wxString::Format("%d", buttonControl->_layer));
            LoadChoices();
            const auto time = std::find(_times.begin(), _times.end(), buttonControl->_time);
            if (time != _times.end()) {
                Choice_Time->SetSelection(time - _times.begin());
            }
        }
    }

    PreferencesLayout layout(page);
    layout.AddWide(RadioButton_MLT);
    layout.AddRow(_("Model"), Choice_Model);
    layout.AddRow(_("Layer"), Choice_Layer);
    layout.AddRow(_("Start time"), Choice_Time);
    layout.AddWide(RadioButton_ED);
    layout.AddRow(_("Description"), Choice_Description);
    layout.AddHeading(_("Button"));
    layout.AddRow(_("Tooltip"), TextCtrl_Tooltip);
    layout.AddCheckBox(CheckBox_LoopEffect);
    layout.AddWide(_reason);
    layout.Finish();

    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    if (buttonControl != nullptr) {
        auto* removeLink = new wxButton(this, wxID_ANY, _("Remove Link"));
        removeLink->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { EndDialog(wxID_DELETE); });
        buttons->Add(removeLink, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(12));
    }
    buttons->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 1);

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(page, 1, wxEXPAND);
    sizer->Add(buttons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
    SetSizer(sizer);

    auto validate = [this](wxCommandEvent&) { ValidateWindow(); };
    RadioButton_MLT->Bind(wxEVT_RADIOBUTTON, validate);
    RadioButton_ED->Bind(wxEVT_RADIOBUTTON, validate);
    Choice_Model->Bind(wxEVT_CHOICE, &LinkJukeboxButtonDialog::OnChoice_ModelSelect, this);
    Choice_Layer->Bind(wxEVT_CHOICE, &LinkJukeboxButtonDialog::OnChoice_LayerSelect, this);
    Choice_Time->Bind(wxEVT_CHOICE, validate);
    Choice_Description->Bind(wxEVT_CHOICE, validate);

    ValidateWindow();
    (RadioButton_ED->GetValue() ? Choice_Description : Choice_Model)->SetFocus();
}

int LinkJukeboxButtonDialog::GetTime() const
{
    const int selection = Choice_Time->GetSelection();
    return selection < 0 ? 0 : _times[selection];
}

void LinkJukeboxButtonDialog::ValidateWindow()
{
    const bool byDescription = RadioButton_ED->GetValue();
    Choice_Description->Enable(byDescription);
    Choice_Model->Enable(!byDescription);
    Choice_Layer->Enable(!byDescription);
    Choice_Time->Enable(!byDescription);

    wxString reason;
    if (byDescription) {
        if (Choice_Description->IsEmpty()) {
            reason = _("No effect has a description yet. To add one, right-click an effect in the sequencer and choose Description.");
        } else if (Choice_Description->GetSelection() < 0) {
            reason = _("Choose a description.");
        }
    } else if (Choice_Model->IsEmpty()) {
        reason = _("The sequence has no effects yet.");
    } else if (Choice_Model->GetSelection() < 0 || Choice_Layer->GetSelection() < 0 || Choice_Time->GetSelection() < 0) {
        reason = _("Choose a model, a layer and a start time.");
    }
    _reason->SetLabel(reason);
    _reason->Wrap(FromDIP(380));
    _reason->Show(!reason.IsEmpty());
    FindWindow(wxID_OK)->Enable(reason.IsEmpty());
    GetSizer()->SetSizeHints(this);
}

void LinkJukeboxButtonDialog::LoadChoices()
{
    if (Choice_Description->IsEmpty()) {
        auto descs = _mainSequencer->GetAllEffectDescriptions();
        descs.sort();
        for (const auto& it : descs) {
            Choice_Description->Append(it);
        }
    }

    if (Choice_Model->IsEmpty()) {
        auto elements = _mainSequencer->GetAllElementNamesWithEffects();
        elements.sort();
        for (const auto& it : elements) {
            Choice_Model->Append(it);
        }
        if (Choice_Model->GetCount() == 1) {
            Choice_Model->Select(0);
        }
    }

    if (Choice_Model->GetSelection() >= 0 && Choice_Layer->IsEmpty()) {
        std::list<int> layers;
        int layerCount = _mainSequencer->GetElementLayerCount(Choice_Model->GetStringSelection().ToStdString(), &layers);
        for (int i = 1; i <= layerCount; i++) {
            if (std::find(layers.begin(), layers.end(), i - 1) != layers.end()) {
                Choice_Layer->Append(wxString::Format("%d", i));
            }
        }
        if (Choice_Layer->GetCount() == 1) {
            Choice_Layer->Select(0);
        }
    }

    if (Choice_Layer->GetSelection() >= 0 && Choice_Time->IsEmpty()) {
        _times.clear();
        for (const auto& it : _mainSequencer->GetElementLayerEffects(Choice_Model->GetStringSelection().ToStdString(), wxAtoi(Choice_Layer->GetStringSelection()) - 1)) {
            _times.push_back(it->GetStartTimeMS());
            Choice_Time->Append(FormatTime(it->GetStartTimeMS()));
        }
        if (Choice_Time->GetCount() == 1) {
            Choice_Time->Select(0);
        }
    }
}

void LinkJukeboxButtonDialog::OnChoice_LayerSelect(wxCommandEvent& event)
{
    Choice_Time->Clear();
    LoadChoices();
    ValidateWindow();
}

void LinkJukeboxButtonDialog::OnChoice_ModelSelect(wxCommandEvent& event)
{
    Choice_Layer->Clear();
    Choice_Time->Clear();
    LoadChoices();
    ValidateWindow();
}
