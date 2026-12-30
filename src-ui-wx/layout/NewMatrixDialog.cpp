/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "NewMatrixDialog.h"

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>

#include "settings/XLightsConfigAdapter.h"

namespace
{
    const char* const WIDTH_KEY = "NewMatrixWidth";
    const char* const HEIGHT_KEY = "NewMatrixHeight";
    const char* const VERTICAL_KEY = "NewMatrixVertical";
    const char* const STRINGS_KEY = "NewMatrixStrings";
    constexpr int MAX_PIXELS = 10000;
}

NewMatrixDialog::NewMatrixDialog(wxWindow* parent) :
    wxDialog(parent, wxID_ANY, _("New Matrix"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE)
{
    auto* config = GetXLightsConfig();
    const int width = (int)config->Read(WIDTH_KEY, 50L);
    const int height = (int)config->Read(HEIGHT_KEY, 16L);
    const bool vertical = config->ReadBool(VERTICAL_KEY, false);
    const int strings = (int)config->Read(STRINGS_KEY, 1L);

    wxBoxSizer* mainSizer = new wxBoxSizer(wxVERTICAL);
    wxFlexGridSizer* grid = new wxFlexGridSizer(0, 2, 5, 10);
    const wxSize spinSize(FromDIP(90), -1);

    grid->Add(new wxStaticText(this, wxID_ANY, _("Pixels wide:")), 0, wxALIGN_CENTER_VERTICAL);
    _widthSpin = new wxSpinCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, spinSize, wxSP_ARROW_KEYS, 1, MAX_PIXELS, width);
    grid->Add(_widthSpin, 0, wxALIGN_LEFT);

    grid->Add(new wxStaticText(this, wxID_ANY, _("Pixels tall:")), 0, wxALIGN_CENTER_VERTICAL);
    _heightSpin = new wxSpinCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, spinSize, wxSP_ARROW_KEYS, 1, MAX_PIXELS, height);
    grid->Add(_heightSpin, 0, wxALIGN_LEFT);

    grid->Add(new wxStaticText(this, wxID_ANY, _("Direction:")), 0, wxALIGN_CENTER_VERTICAL);
    _directionChoice = new wxChoice(this, wxID_ANY);
    _directionChoice->Append(_("Horizontal"));
    _directionChoice->Append(_("Vertical"));
    _directionChoice->SetSelection(vertical ? 1 : 0);
    _directionChoice->SetToolTip(_("Whether the zig-zag rows run across (Horizontal) or up and down (Vertical)."));
    grid->Add(_directionChoice, 0, wxALIGN_LEFT);

    grid->Add(new wxStaticText(this, wxID_ANY, _("Number of ports:")), 0, wxALIGN_CENTER_VERTICAL);
    _stringsSpin = new wxSpinCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, spinSize, wxSP_ARROW_KEYS, 1, MAX_PIXELS, strings);
    _stringsSpin->SetToolTip(_("Number of controller ports feeding the matrix. Adjust where each starts under Start Nodes."));
    grid->Add(_stringsSpin, 0, wxALIGN_LEFT);

    mainSizer->Add(grid, 0, wxALL | wxEXPAND, 10);

    wxStdDialogButtonSizer* buttonSizer = new wxStdDialogButtonSizer();
    buttonSizer->AddButton(new wxButton(this, wxID_OK));
    buttonSizer->AddButton(new wxButton(this, wxID_CANCEL));
    buttonSizer->Realize();
    mainSizer->Add(buttonSizer, 0, wxALL | wxALIGN_RIGHT, 10);

    SetSizerAndFit(mainSizer);
    CentreOnParent();
    _widthSpin->SetFocus();
}

int NewMatrixDialog::GetMatrixWidth() const
{
    return _widthSpin->GetValue();
}

int NewMatrixDialog::GetMatrixHeight() const
{
    return _heightSpin->GetValue();
}

bool NewMatrixDialog::IsVertical() const
{
    return _directionChoice->GetSelection() == 1;
}

int NewMatrixDialog::GetStrings() const
{
    return _stringsSpin->GetValue();
}

void NewMatrixDialog::SaveAsDefaults() const
{
    auto* config = GetXLightsConfig();
    config->Write(WIDTH_KEY, GetMatrixWidth());
    config->Write(HEIGHT_KEY, GetMatrixHeight());
    config->Write(VERTICAL_KEY, IsVertical());
    config->Write(STRINGS_KEY, GetStrings());
    config->Flush();
}
