/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "SuperStarImportDialog.h"
#include "preferences/PreferencesLayout.h"

#include <wx/choice.h>
#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

SuperStarImportDialog::SuperStarImportDialog(wxWindow* parent) :
    wxDialog(parent, wxID_ANY, _("Import SuperStar Sequence")) {
    auto* page = new wxPanel(this);
    ChoiceSuperStarImportModel = new wxChoice(page, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0, nullptr, wxCB_SORT);

    auto addNumber = [](wxWindow* row, const wxString& label, const wxString& value) {
        if (row->GetSizer() == nullptr) {
            row->SetSizer(new wxBoxSizer(wxHORIZONTAL));
        } else {
            row->GetSizer()->AddSpacer(row->FromDIP(12));
        }
        row->GetSizer()->Add(new wxStaticText(row, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, row->FromDIP(5));
        auto* number = new wxTextCtrl(row, wxID_ANY, value, wxDefaultPosition, row->FromDIP(wxSize(60, -1)));
        row->GetSizer()->Add(number, 0, wxALIGN_CENTER_VERTICAL);
        return number;
    };
    auto* size = new wxPanel(page);
    TextCtrl_SS_X_Size = addNumber(size, _("Width"), "12");
    TextCtrl_SS_Y_Size = addNumber(size, _("Height"), "50");
    auto* offset = new wxPanel(page);
    TextCtrl_SS_X_Offset = addNumber(offset, _("X"), "0");
    TextCtrl_SS_Y_Offset = addNumber(offset, _("Y"), "0");

    ImageResizeChoice = new wxChoice(page, wxID_ANY);
    ImageResizeChoice->Append(_("None"));
    ImageResizeChoice->Append(_("Exact Width"));
    ImageResizeChoice->Append(_("Exact Height"));
    ImageResizeChoice->Append(_("Exact Width or Height"));
    ImageResizeChoice->SetSelection(ImageResizeChoice->Append(_("All")));
    Choice_LayerBlend = new wxChoice(page, wxID_ANY);
    Choice_LayerBlend->Append("Average");
    Choice_LayerBlend->Append("Normal");
    Choice_LayerBlend->SetSelection(Choice_LayerBlend->Append("2 reveals 1"));
    TimeAdjSpinCtrl = new wxSpinCtrl(page, wxID_ANY, "0", wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, -60000, 60000, 0);
    StaticText_Problem = new wxStaticText(page, wxID_ANY, wxEmptyString);

    PreferencesLayout layout(page);
    layout.AddRow(_("Import to model"), ChoiceSuperStarImportModel);
    layout.AddRow(_("Size"), size);
    layout.AddText(_("The size is only used when the SuperStar file is a visualization. Sequences for CCR ribbon trees have their own size."));
    layout.AddRow(_("Offset"), offset);
    layout.AddRow(_("Resize images"), ImageResizeChoice);
    layout.AddRow(_("Layer blending"), Choice_LayerBlend);
    layout.AddRow(_("Time adjustment (ms)"), TimeAdjSpinCtrl);
    layout.AddWide(StaticText_Problem);
    layout.Finish();
    // The caller adds the models after the window has its size.
    ChoiceSuperStarImportModel->SetMinSize(FromDIP(wxSize(280, -1)));

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(page, 1, wxEXPAND);
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(8));
    FindWindow(wxID_OK)->SetLabel(_("Import"));
    ValidateWindow();
    SetSizerAndFit(sizer);
    CentreOnParent();
    ChoiceSuperStarImportModel->SetFocus();

    ChoiceSuperStarImportModel->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { ValidateWindow(); });
    for (auto* number : { TextCtrl_SS_X_Size, TextCtrl_SS_Y_Size, TextCtrl_SS_X_Offset, TextCtrl_SS_Y_Offset }) {
        number->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { ValidateWindow(); });
    }
}

void SuperStarImportDialog::ValidateWindow() {
    wxString problem;
    if (ChoiceSuperStarImportModel->GetStringSelection().empty()) {
        problem = _("Choose the model to import to.");
    } else if (wxAtoi(TextCtrl_SS_X_Size->GetValue()) <= 0 || wxAtoi(TextCtrl_SS_Y_Size->GetValue()) <= 0) {
        problem = _("The width and height must be 1 or more.");
    } else if (!TextCtrl_SS_X_Offset->GetValue().IsNumber() || !TextCtrl_SS_Y_Offset->GetValue().IsNumber()) {
        problem = _("The offsets must be whole numbers.");
    }
    StaticText_Problem->SetLabel(problem);
    FindWindow(wxID_OK)->Enable(problem.empty());
}
