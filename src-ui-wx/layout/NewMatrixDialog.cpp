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

#include <algorithm>

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/msgdlg.h>
#include <wx/scrolwin.h>
#include <wx/settings.h>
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

    _wiringLabel = new wxStaticText(this, wxID_ANY, _("Wiring:"));
    grid->Add(_wiringLabel, 0, wxALIGN_CENTER_VERTICAL);
    _wiringChoice = new wxChoice(this, wxID_ANY);
    _wiringChoice->Append(_("One continuous zig-zag"));
    _wiringChoice->Append(_("Each port wired separately (custom model)"));
    _wiringChoice->SetSelection(0);
    _wiringChoice->SetToolTip(_("The ports don't divide evenly. A matrix can hold this as one continuous zig-zag. Any other wiring needs a custom model."));
    grid->Add(_wiringChoice, 0, wxALIGN_LEFT);

    mainSizer->Add(grid, 0, wxALL | wxEXPAND, 10);

    _portPanel = new wxScrolledWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL | wxTAB_TRAVERSAL);
    _portPanel->SetScrollRate(0, FromDIP(10));
    _portGrid = new wxFlexGridSizer(0, 3, 5, 10);
    _portPanel->SetSizer(_portGrid);
    mainSizer->Add(_portPanel, 1, wxLEFT | wxRIGHT | wxEXPAND, 10);

    wxStdDialogButtonSizer* buttonSizer = new wxStdDialogButtonSizer();
    buttonSizer->AddButton(new wxButton(this, wxID_OK));
    buttonSizer->AddButton(new wxButton(this, wxID_CANCEL));
    buttonSizer->Realize();
    mainSizer->Add(buttonSizer, 0, wxALL | wxALIGN_RIGHT, 10);

    SetSizer(mainSizer);
    UpdateWiring();
    CentreOnParent();

    for (wxSpinCtrl* spin : { _widthSpin, _heightSpin, _stringsSpin }) {
        spin->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent&) { UpdateWiring(); });
        spin->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { UpdateWiring(); });
    }
    _directionChoice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { UpdateWiring(); });
    _wiringChoice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { UpdateWiring(); });
    Bind(wxEVT_BUTTON, &NewMatrixDialog::OnOk, this, wxID_OK);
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

int NewMatrixDialog::GetStrands() const
{
    return IsVertical() ? GetMatrixWidth() : GetMatrixHeight();
}

bool NewMatrixDialog::CanChoosePortStarts() const
{
    return MatrixModel::CanChoosePortStarts(GetStrands(), GetStrings());
}

bool NewMatrixDialog::WantsCustomModel() const
{
    return CanChoosePortStarts() && _wiringChoice->GetSelection() == 1;
}

std::vector<MatrixModel::PortStart> NewMatrixDialog::GetPortStarts() const
{
    std::vector<MatrixModel::PortStart> starts;
    for (const auto& row : _portRows) {
        starts.push_back({ row.strand->GetValue() - 1, row.side->GetSelection() == 1 });
    }
    return starts;
}

// Shows the wiring question only while the ports don't divide evenly, and the
// port list only for a custom model.
void NewMatrixDialog::UpdateWiring()
{
    const bool askWiring = CanChoosePortStarts();
    const bool custom = WantsCustomModel();
    const bool stale = custom && ((int)_portRows.size() != GetStrings() || _rowsStrands != GetStrands() || _rowsVertical != IsVertical());
    if (!stale && _wiringChoice->IsShown() == askWiring && _portPanel->IsShown() == custom) {
        return;
    }
    if (stale) {
        RebuildPortRows();
    }
    _wiringLabel->Show(askWiring);
    _wiringChoice->Show(askWiring);
    _portPanel->Show(custom);
    if (custom) {
        wxSize size = _portGrid->CalcMin();
        size.x += wxSystemSettings::GetMetric(wxSYS_VSCROLL_X, this);
        size.y = std::min(size.y, FromDIP(260));
        _portPanel->SetMinSize(size);
        _portPanel->FitInside();
    }
    GetSizer()->SetSizeHints(this);
    Fit();
}

void NewMatrixDialog::RebuildPortRows()
{
    _portGrid->Clear(true);
    _portRows.clear();
    _rowsStrands = GetStrands();
    _rowsVertical = IsVertical();

    const auto starts = MatrixModel::DefaultPortStarts(_rowsStrands, GetStrings());
    _portGrid->AddSpacer(0);
    _portGrid->Add(new wxStaticText(_portPanel, wxID_ANY, _rowsVertical ? _("Starts at column") : _("Starts at row")));
    _portGrid->Add(new wxStaticText(_portPanel, wxID_ANY, _("From")));
    for (size_t i = 0; i < starts.size(); ++i) {
        PortRow row;
        _portGrid->Add(new wxStaticText(_portPanel, wxID_ANY, wxString::Format(_("Port %d:"), (int)i + 1)), 0, wxALIGN_CENTER_VERTICAL);
        row.strand = new wxSpinCtrl(_portPanel, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(FromDIP(90), -1), wxSP_ARROW_KEYS, 1, _rowsStrands, starts[i].strand + 1);
        row.strand->SetToolTip(_rowsVertical ? _("Columns are counted from the left. The port runs on until the next column where a port starts.")
                                             : _("Rows are counted from the top. The port runs on until the next row where a port starts."));
        _portGrid->Add(row.strand);
        row.side = new wxChoice(_portPanel, wxID_ANY);
        row.side->Append(_rowsVertical ? _("Top") : _("Left"));
        row.side->Append(_rowsVertical ? _("Bottom") : _("Right"));
        row.side->SetSelection(starts[i].farEnd ? 1 : 0);
        _portGrid->Add(row.side, 0, wxALIGN_CENTER_VERTICAL);
        _portRows.push_back(row);
    }
}

void NewMatrixDialog::OnOk(wxCommandEvent& event)
{
    // A typed value may only be committed now; let the user see the question it raises.
    const bool asked = _wiringChoice->IsShown();
    UpdateWiring();
    if (!asked && _wiringChoice->IsShown()) {
        return;
    }
    if (WantsCustomModel() && !MatrixModel::ArePortStartsValid(GetPortStarts(), GetStrands())) {
        wxMessageBox(IsVertical() ? _("Each port needs its own starting column, and one port has to start at column 1.")
                                  : _("Each port needs its own starting row, and one port has to start at row 1."),
                     _("New Matrix"), wxOK | wxICON_WARNING, this);
        return;
    }
    event.Skip();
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
