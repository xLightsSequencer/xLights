/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "ModelChainDialog.h"

#include <algorithm>

#include <wx/choice.h>
#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

#include "UtilFunctions.h"
#include "models/Model.h"
#include "models/ModelManager.h"
#include "preferences/PreferencesLayout.h"
#include "shared/utils/wxUtilities.h"

ModelChainDialog::ModelChainDialog(wxWindow* parent) :
    wxDialog(parent, wxID_ANY, _("Model Chain")) {
    auto* page = new wxPanel(this);
    ModelChoice = new wxChoice(page, wxID_ANY);
    ModelChoice->Append(_("Nothing (first on the port)"));

    PreferencesLayout layout(page);
    layout.AddRow(_("Connect after"), ModelChoice);
    layout.AddText(_("Only models on the same controller port, with the same protocol and smart remote, are listed."));
    layout.Finish();

    _problem = new wxStaticText(this, wxID_ANY, wxEmptyString);
    _problem->SetForegroundColour(RedOrLightRed());
    _problem->Hide();

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(page, 1, wxEXPAND);
    sizer->Add(_problem, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(8));
    SetSizerAndFit(sizer);
    ModelChoice->SetFocus();
}

void ModelChainDialog::Set(Model* m, const ModelManager& models) {
    SetTitle(wxString::Format(_("Model Chain - %s"), m->GetName()));

    wxString chain = m->GetModelChain();
    if (chain.StartsWith(">")) {
        chain = chain.substr(1);
    }
    int port = m->GetControllerPort();
    std::string protocol = m->GetControllerProtocol();
    std::string controller = m->GetControllerName();
    auto smartRemote = m->GetSmartRemote();

    wxArrayString list;
    for (const auto& it : models) {
        if (it.second->GetDisplayAs() != DisplayAsType::ModelGroup &&
            m != it.second &&
            controller == it.second->GetControllerName() &&
            port >= it.second->GetControllerPort() &&
            port <= it.second->GetControllerPort() + it.second->GetNumPhysicalStrings() - 1 &&
            smartRemote == it.second->GetSmartRemote() &&
            ::Lower(protocol) == ::Lower(it.second->GetControllerProtocol())) {
            list.push_back(it.first);
        }
    }

    ModelChoice->Append(list);
    // SetStringSelection would ignore case, but names that differ only in case are different models.
    const int chosen = ModelChoice->FindString(chain, true);
    ModelChoice->SetSelection(chosen == wxNOT_FOUND ? 0 : chosen);
    if (chosen == wxNOT_FOUND && !chain.empty() && chain != "Beginning") {
        _problem->SetLabelText(wxString::Format(_("%s can no longer be chosen. With OK, this model becomes the first on the port."), chain));
        _problem->Wrap(FromDIP(360));
        _problem->Show();
        ModelChoice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
            _problem->Show(ModelChoice->GetSelection() == 0);
            Layout();
        });
    }

    // The names are longer than the list was when it was laid out.
    ModelChoice->SetMinSize(wxSize(std::max(ModelChoice->GetBestSize().x, ModelChoice->GetMinSize().x), -1));
    GetSizer()->SetSizeHints(this);
}

std::string ModelChainDialog::Get() {
    if (ModelChoice->GetSelection() <= 0) {
        return "Beginning";
    }
    return ">" + ModelChoice->GetStringSelection().ToStdString();
}
