/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "StartChannelDialog.h"

#include <algorithm>
#include <set>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/intl.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>

#include "models/Model.h"
#include "models/ModelManager.h"
#include "outputs/Controller.h"
#include "outputs/OutputManager.h"
#include "shared/utils/wxUtilities.h"

StartChannelDialog::StartChannelDialog(wxWindow* parent) :
    wxDialog(parent, wxID_ANY, _("Start Channel")) {
    // Rows without a visible control take no space in this sizer.
    _form = new wxFlexGridSizer(2, FromDIP(8), FromDIP(10));
    _form->AddGrowableCol(1);

    _startFrom = AddChoice(_("Count from"));
    _startFrom->Append(_("Channel 1 of the show"));
    _startFrom->Append(_("The start of a controller"));
    _startFrom->Append(_("The start of a universe"));
    _startFrom->Append(_("The end of another model"));
    _startFrom->Append(_("The start of another model"));
    _startFrom->SetSelection(0);
    _controller = AddChoice(_("Controller"));
    _ip = AddChoice(_("IP address"));
    _universe = AddChoice(_("Universe"));
    _otherModel = AddChoice(_("Model"));
    AddLabel(wxEmptyString);
    _thisPreviewOnly = new wxCheckBox(this, wxID_ANY, _("List only models in this preview"));
    _thisPreviewOnly->SetValue(true);
    _form->Add(_thisPreviewOnly);
    AddLabel(_("Channel"));
    _channel = new wxSpinCtrl(this, wxID_ANY, "1", wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 1, 100000000, 1);
    _form->Add(_channel);

    _help = new wxStaticText(this, wxID_ANY, wxEmptyString);
    _problem = new wxStaticText(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxST_NO_AUTORESIZE);
    _problem->SetForegroundColour(RedOrLightRed());
    // Room for two lines, so the window keeps its size while the text changes.
    _problem->SetMinSize(wxSize(FromDIP(360), 2 * GetCharHeight() + FromDIP(4)));

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    const int margin = FromDIP(12);
    sizer->Add(_form, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
    sizer->Add(_help, 0, wxLEFT | wxRIGHT | wxTOP, margin);
    sizer->Add(_problem, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, FromDIP(8));
    SetSizer(sizer);

    _startFrom->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
        _unavailableReason.clear();
        if (UsesModel()) {
            _channel->SetValue(1);
        }
        UpdateFields();
    });
    _ip->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { UpdateUniverses(); });
    _thisPreviewOnly->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) {
        UpdateModels();
        UpdateFields();
    });
    auto validate = [this](wxCommandEvent&) { ValidateWindow(); };
    _controller->Bind(wxEVT_CHOICE, validate);
    _universe->Bind(wxEVT_CHOICE, validate);
    _otherModel->Bind(wxEVT_CHOICE, validate);
    _channel->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent&) { ValidateWindow(); });
    _channel->Bind(wxEVT_TEXT, validate);
    _startFrom->SetFocus();
}

void StartChannelDialog::AddLabel(const wxString& label) {
#ifdef __WXOSX__
    _form->Add(new wxStaticText(this, wxID_ANY, label.empty() ? label : label + ":"), 0, wxALIGN_RIGHT | wxALIGN_CENTER_VERTICAL);
#else
    _form->Add(new wxStaticText(this, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL);
#endif
}

wxChoice* StartChannelDialog::AddChoice(const wxString& label) {
    AddLabel(label);
    auto* choice = new wxChoice(this, wxID_ANY);
    _form->Add(choice, 0, wxEXPAND);
    return choice;
}

// SetStringSelection ignores case, but names that differ only in case are different models and controllers.
static bool SelectExact(wxChoice* choice, const wxString& name) {
    const int item = choice->FindString(name, true);
    choice->SetSelection(item);
    return item != wxNOT_FOUND;
}

StartChannelDialog::StartFrom StartChannelDialog::GetStartFrom() const {
    return static_cast<StartFrom>(_startFrom->GetSelection());
}

bool StartChannelDialog::UsesModel() const {
    return GetStartFrom() == StartFrom::MODEL_END || GetStartFrom() == StartFrom::MODEL_START;
}

void StartChannelDialog::UpdateModels() {
    const wxString selected = _otherModel->GetStringSelection();
    wxArrayString list;
    for (const auto& [name, preview] : _modelsPreview) {
        if (_model != nullptr && name == _model->GetName()) {
            continue;
        }
        // The chosen model stays in the list, otherwise it would no longer be chosen.
        if (!_thisPreviewOnly->GetValue() || preview == "All Previews" || preview == _preview || name == selected) {
            list.push_back(name);
        }
    }
    _otherModel->Set(list);
    // Also when it is not found: macOS selects the first item of a new list by itself.
    SelectExact(_otherModel, selected);
}

void StartChannelDialog::Set(const wxString& s, const ModelManager& models, const std::string& preview, Model* model) {
    _outputManager = models.GetOutputManager();
    _preview = preview;
    _model = model;
    if (model != nullptr) {
        SetTitle(wxString::Format(_("Start Channel - %s"), model->GetName()));
    }

    for (const auto& it : models) {
        if (it.second->GetDisplayAs() != DisplayAsType::ModelGroup) {
            _modelsPreview[it.first] = it.second->GetLayoutGroup();
        }
    }
    UpdateModels();

    _ip->Append(_("Any"));
    for (const auto& it : _outputManager->GetIps()) {
        if (it != "MULTICAST" && _ip->FindString(it) == wxNOT_FOUND) {
            _ip->Append(it);
        }
    }
    _ip->SetSelection(0);

    for (const auto& it : _outputManager->GetControllers()) {
        _controller->Append(it->GetName());
    }
    _controller->SetSelection(wxNOT_FOUND);

    auto setStartFrom = [this](StartFrom startFrom) { _startFrom->SetSelection(static_cast<int>(startFrom)); };

    wxString start = s;
    wxArrayString universe;
    if (start.Contains(":")) {
        wxString sNet = start.SubString(0, start.Find(":") - 1);
        if (sNet[0] == '!') {
            setStartFrom(StartFrom::CONTROLLER);
            if (!SelectExact(_controller, sNet.substr(1))) {
                _unavailableReason = wxString::Format(_("%s no longer exists."), sNet.substr(1));
            }
        } else if (sNet[0] == '#') {
            setStartFrom(StartFrom::UNIVERSE);
            universe = wxSplit(start.substr(1), ':');
            if (universe.size() == 3) {
                const wxString ip = universe[0].Strip(wxString::both);
                if (!ip.empty() && !_ip->SetStringSelection(ip)) {
                    if (_outputManager->GetIPUniverses(ip.ToStdString()).empty()) {
                        _ip->SetSelection(wxNOT_FOUND);
                        _unavailableReason = wxString::Format(_("%s no longer exists."), ip);
                    } else {
                        // Not in the list, but valid: the address of a controller set up by host name, or MULTICAST.
                        _ip->SetSelection(_ip->Append(ip));
                    }
                }
            }
        } else if (const int32_t absolute = sNet.IsNumber() && models[sNet.ToStdString()] == nullptr ? _outputManager->DecodeStartChannel(s.ToStdString()) : 0; absolute > 0) {
            // The old form output:channel.
            setStartFrom(StartFrom::CHANNEL);
            start = std::to_string(absolute);
        } else {
            // A name without a prefix is the old form of the end of a model.
            setStartFrom(sNet[0] == '@' ? StartFrom::MODEL_START : StartFrom::MODEL_END);
            const wxString other = sNet[0] == '@' || sNet[0] == '<' || sNet[0] == '>' ? sNet.substr(1) : sNet;
            if (!SelectExact(_otherModel, other)) {
                const Model* existing = models[other.ToStdString()];
                if (existing == nullptr) {
                    _unavailableReason = wxString::Format(_("%s no longer exists."), other);
                } else if (existing->GetDisplayAs() == DisplayAsType::ModelGroup) {
                    _unavailableReason = wxString::Format(_("%s is a group, which has no start channel."), other);
                } else {
                    // A model of another preview, or a submodel, which UpdateModels lists only when it is known here.
                    _modelsPreview.try_emplace(other.ToStdString(), existing->GetLayoutGroup());
                    _otherModel->SetSelection(_otherModel->Append(other));
                }
            }
        }
        start = start.AfterLast(':');
    }
    UpdateUniverses();
    if (universe.size() >= 2) {
        const wxString number = universe[universe.size() - 2].Strip(wxString::both);
        if (!_universe->SetStringSelection(number)) {
            _universe->SetSelection(wxNOT_FOUND);
            if (_unavailableReason.empty()) {
                _unavailableReason = wxString::Format(_("%s no longer exists."), number);
            }
        }
    } else if (!_universe->IsEmpty()) {
        _universe->SetSelection(0);
    }
    _channel->SetValue(wxAtoi(start));

    UpdateFields();
    CentreOnParent();
}

std::string StartChannelDialog::Get() {
    const std::string channel = std::to_string(_channel->GetValue());
    switch (GetStartFrom()) {
    case StartFrom::CONTROLLER:
        return "!" + _controller->GetStringSelection().ToStdString() + ":" + channel;
    case StartFrom::UNIVERSE:
        if (_ip->GetSelection() > 0) {
            return "#" + _ip->GetStringSelection().ToStdString() + ":" + _universe->GetStringSelection().ToStdString() + ":" + channel;
        }
        return "#" + _universe->GetStringSelection().ToStdString() + ":" + channel;
    case StartFrom::MODEL_END:
        return ">" + _otherModel->GetStringSelection().ToStdString() + ":" + channel;
    case StartFrom::MODEL_START:
        return "@" + _otherModel->GetStringSelection().ToStdString() + ":" + channel;
    case StartFrom::CHANNEL:
        break;
    }
    return channel;
}

void StartChannelDialog::UpdateFields() {
    // Every control is created right after its label.
    auto show = [](wxWindow* control, bool visible) {
        control->GetPrevSibling()->Show(visible);
        control->Show(visible);
    };
    const StartFrom startFrom = GetStartFrom();
    show(_controller, startFrom == StartFrom::CONTROLLER);
    show(_ip, startFrom == StartFrom::UNIVERSE);
    show(_universe, startFrom == StartFrom::UNIVERSE);
    show(_otherModel, UsesModel());
    show(_thisPreviewOnly, UsesModel());

    wxString help;
    switch (startFrom) {
    case StartFrom::CHANNEL:
        help = _("Channels are counted over all controllers, in order.");
        break;
    case StartFrom::CONTROLLER:
        help = _("Channel 1 is the first channel of the controller.");
        break;
    case StartFrom::UNIVERSE:
        help = _("Channel 1 is the first channel of the universe.");
        break;
    case StartFrom::MODEL_END:
        help = _("Channel 1 is the first channel after the model.");
        break;
    case StartFrom::MODEL_START:
        help = _("Channel 1 is the channel that the model starts at.");
        break;
    }
    _help->SetLabel(help);

    ValidateWindow();
    GetSizer()->SetSizeHints(this);
}

void StartChannelDialog::ValidateWindow() {
    bool ok = true;
    wxString problem;
    auto choose = [&](const wxChoice* choice, const wxString& none, const wxString& what) {
        if (choice->GetSelection() != wxNOT_FOUND) {
            return;
        }
        ok = false;
        if (choice->IsEmpty()) {
            problem = none;
        } else if (!_unavailableReason.empty()) {
            problem = _unavailableReason + " " + what;
        } else {
            problem = what;
        }
    };
    auto checkChannel = [&](const std::string& name, int channels) {
        if (_channel->GetValue() > channels) {
            problem = wxString::Format(wxPLURAL("Warning: %s has only %d channel.", "Warning: %s has only %d channels.", channels), name, channels);
        }
    };

    if (GetStartFrom() == StartFrom::CONTROLLER) {
        choose(_controller, _("No controllers are set up."), _("Choose a controller."));
        if (ok) {
            const auto* controller = _outputManager->GetController(_controller->GetStringSelection().ToStdString());
            if (controller != nullptr) {
                checkChannel(controller->GetName(), (int)controller->GetChannels());
            }
        }
    } else if (GetStartFrom() == StartFrom::UNIVERSE) {
        choose(_ip, wxString(), _("Choose an IP address."));
        if (ok) {
            choose(_universe, _("No universes are set up."), _("Choose a universe."));
        }
    } else if (UsesModel()) {
        choose(_otherModel, _("This preview has no other models."), _("Choose a model."));
        // A channel after the end of a model can be higher than the model has channels.
        if (ok && _model != nullptr && GetStartFrom() == StartFrom::MODEL_START) {
            const auto* other = _model->GetModelManager()[_otherModel->GetStringSelection().ToStdString()];
            if (other != nullptr) {
                checkChannel(other->GetName(), (int)other->GetChanCount());
            }
        }
    }

    _problem->SetLabelText(problem);
    _problem->Wrap(std::max(_problem->GetClientSize().x, _problem->GetMinSize().x));
    FindWindow(wxID_OK)->Enable(ok);
}

void StartChannelDialog::UpdateUniverses() {
    const wxString selected = _universe->GetStringSelection();
    std::set<int> universes;
    if (_ip->GetSelection() > 0) {
        for (int it : _outputManager->GetIPUniverses(_ip->GetStringSelection().ToStdString())) {
            universes.insert(it);
        }
    } else {
        for (const auto* it : _outputManager->GetAllOutputs()) {
            universes.insert(it->GetUniverse());
        }
    }

    _universe->Clear();
    for (int it : universes) {
        _universe->Append(std::to_string(it));
    }
    // Nothing is chosen when the universe is not in the new list, so that it is not replaced without a word.
    SelectExact(_universe, selected);
    ValidateWindow();
}
