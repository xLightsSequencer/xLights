/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "SubModelGenerateDialog.h"

#include <algorithm>

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include "models/Model.h"
#include "preferences/PreferencesLayout.h"

namespace {
// The names submodel_ops::ParseSliceType understands, in the order of the list.
constexpr const char* SLICE_TYPES[] = {
    "Vertical Slices",
    "Horizontal Slices",
    "Segments 2 Wide",
    "Segments 2 High",
    "Segments 3 Wide",
    "Segments 3 High",
    "Nodes",
};
}

SubModelGenerateDialog::SubModelGenerateDialog(wxWindow* parent, int modelWidth, int modelHeight, int modelNodes) :
    wxDialog(parent, wxID_ANY, _("Generate SubModels")), _modelWidth(modelWidth), _modelHeight(modelHeight), _modelNodes(modelNodes) {
    auto* page = new wxPanel(this);
    _type = new wxChoice(page, wxID_ANY);
    _type->Append(_("Vertical slices (side by side)"));
    _type->Append(_("Horizontal slices (one above the other)"));
    _type->Append(_("A grid with 2 columns"));
    _type->Append(_("A grid with 2 rows"));
    _type->Append(_("A grid with 3 columns"));
    _type->Append(_("A grid with 3 rows"));
    _type->Append(_("Ranges of nodes"));
    _type->SetSelection(0);
    _count = new wxSpinCtrl(page, wxID_ANY, "5", wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 2, 100, 5);
    _name = new wxTextCtrl(page, wxID_ANY, "SubModel");
    _result = new wxStaticText(page, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(FromDIP(300), -1), wxST_NO_AUTORESIZE | wxST_ELLIPSIZE_MIDDLE);

    PreferencesLayout layout(page);
    layout.AddRow(_("Split into"), _type);
    layout.AddRow(_("Number of parts"), _count);
    layout.AddRow(_("Name"), _name);
    layout.AddWide(_result);
    layout.Finish();

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(page, 1, wxEXPAND);
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(8));
    FindWindow(wxID_OK)->SetLabel(_("Generate"));

    _type->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
        UpdateRange();
        UpdateResult();
    });
    _count->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent&) {
        const int count = GetCount();
        if (count != _count->GetValue()) {
            _count->SetValue(count);
        }
        _lastCount = count;
        UpdateResult();
    });
    _count->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { UpdateResult(); });
    _name->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { UpdateResult(); });

    UpdateRange();
    UpdateResult();
    SetSizerAndFit(sizer);
    _type->SetFocus();
}

int SubModelGenerateDialog::GetStep() const {
    switch (_type->GetSelection()) {
    case 2:
    case 3:
        return 2;
    case 4:
    case 5:
        return 3;
    default:
        return 1;
    }
}

void SubModelGenerateDialog::UpdateRange() {
    const int step = GetStep();
    int max = _modelNodes;
    switch (_type->GetSelection()) {
    case 0:
        max = _modelWidth;
        break;
    case 1:
        max = _modelHeight;
        break;
    case 2:
    case 4:
        max = step * _modelHeight;
        break;
    case 3:
    case 5:
        max = step * _modelWidth;
        break;
    default:
        break;
    }
    const int min = std::max(2, step);
    max = std::max(min, max);
    const int count = std::clamp(_count->GetValue(), min, max);
    _count->SetRange(min, max);
    _count->SetValue(count - count % step);
    _lastCount = _count->GetValue();
}

void SubModelGenerateDialog::UpdateResult() {
    const bool named = !Model::SafeModelName(GetBaseName().ToStdString(), true).empty();
    const int count = GetCount();
    const int other = count / GetStep();
    wxString result;
    if (!named) {
        result = _("Type a name for the new SubModels.");
    } else {
        switch (_type->GetSelection()) {
        case 0:
            result = wxString::Format(_("Creates %d SubModels from left to right."), count);
            break;
        case 1:
            result = wxString::Format(_("Creates %d SubModels from bottom to top."), count);
            break;
        case 2:
        case 4:
            result = wxString::Format(_("Creates %d SubModels in %d columns and %d rows."), count, GetStep(), other);
            break;
        case 3:
        case 5:
            result = wxString::Format(_("Creates %d SubModels in %d columns and %d rows."), count, other, GetStep());
            break;
        default:
            result = wxString::Format(_("Creates %d SubModels of about %d nodes each."), count, std::max(1, _modelNodes / count));
            break;
        }
    }
    _result->SetLabel(result);
    FindWindow(wxID_OK)->Enable(named);
}

int SubModelGenerateDialog::GetCount() const {
    const int step = GetStep();
    const int count = _count->GetValue();
    const int extra = count % step;
    if (extra == 0) {
        return count;
    }
    // Rounded in the direction of the change, so both arrows go to the next complete grid.
    return count < _lastCount ? std::max(step, count - extra) : count + step - extra;
}

wxString SubModelGenerateDialog::GetBaseName() const {
    return _name->GetValue();
}

wxString SubModelGenerateDialog::GetType() const {
    return SLICE_TYPES[_type->GetSelection()];
}
