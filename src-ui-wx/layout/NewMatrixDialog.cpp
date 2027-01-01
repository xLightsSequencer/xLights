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
    _stringsSpin->SetToolTip(_("Number of controller ports feeding the matrix."));
    grid->Add(_stringsSpin, 0, wxALIGN_LEFT);

    _equalLabel = new wxStaticText(this, wxID_ANY, _("Equally spaced:"));
    grid->Add(_equalLabel, 0, wxALIGN_CENTER_VERTICAL);
    _equalChoice = new wxChoice(this, wxID_ANY);
    _equalChoice->Append(_("Yes"));
    _equalChoice->Append(_("No"));
    _equalChoice->SetSelection(0);
    _equalChoice->SetToolTip(_("Yes gives every port the same number of pixels. No asks where each port starts and makes a custom model."));
    grid->Add(_equalChoice, 0, wxALIGN_LEFT);

    mainSizer->Add(grid, 0, wxALL | wxEXPAND, 10);

    _unevenText = new wxStaticText(this, wxID_ANY, wxEmptyString);
    mainSizer->Add(_unevenText, 0, wxLEFT | wxRIGHT | wxBOTTOM, 10);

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
    UpdatePorts();
    CentreOnParent();

    for (wxSpinCtrl* spin : { _widthSpin, _heightSpin, _stringsSpin }) {
        spin->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent&) { UpdatePorts(); });
        spin->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { UpdatePorts(); });
    }
    _directionChoice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { UpdatePorts(); });
    _equalChoice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
        _equal = _equalChoice->GetSelection() == 0;
        UpdatePorts();
    });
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

int NewMatrixDialog::GetPixels() const
{
    return GetMatrixWidth() * GetMatrixHeight();
}

bool NewMatrixDialog::CanSplitEqually() const
{
    return MatrixModel::CanSplitEqually(GetStrands(), GetStrings());
}

bool NewMatrixDialog::WantsCustomModel() const
{
    return GetStrings() > 1 && !(_equal && CanSplitEqually());
}

std::vector<MatrixModel::PortStart> NewMatrixDialog::GetPortStarts() const
{
    std::vector<MatrixModel::PortStart> starts;
    for (const auto& row : _portRows) {
        starts.push_back({ row.pixel->GetValue(), row.side->GetSelection() == 1 });
    }
    return starts;
}

// Asks about spacing once there is more than one port, and for the starting
// pixels when the ports aren't equally spaced.
void NewMatrixDialog::UpdatePorts()
{
    const int ports = GetStrings();
    const bool equalPossible = CanSplitEqually();
    const bool custom = WantsCustomModel();
    const bool listPorts = custom && ports <= MatrixModel::MAX_CUSTOM_MODEL_PORTS;
    const std::array<int, 4> shape = { GetMatrixWidth(), GetMatrixHeight(), IsVertical() ? 1 : 0, ports };
    if (shape == _shape && _portPanel->IsShown() == listPorts) {
        return;
    }
    if (shape != _shape) {
        _portGrid->Clear(true);
        _portRows.clear();
        _shape = shape;
    }
    if (listPorts && _portRows.empty()) {
        RebuildPortRows();
    }

    _equalLabel->Show(ports > 1);
    _equalChoice->Show(ports > 1);
    _equalChoice->Enable(equalPossible);
    _equalChoice->SetSelection(custom ? 1 : 0);
    _unevenText->Show(!equalPossible);
    _unevenText->SetLabel(wxString::Format(IsVertical() ? _("%d columns don't divide evenly across %d ports.")
                                                        : _("%d rows don't divide evenly across %d ports."),
                                           GetStrands(), ports));
    _portPanel->Show(listPorts);
    if (listPorts) {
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
    const bool vertical = IsVertical();
    const auto starts = MatrixModel::DefaultPortStarts(GetStrands(), GetPixels() / GetStrands(), GetStrings());
    _portGrid->AddSpacer(0);
    _portGrid->Add(new wxStaticText(_portPanel, wxID_ANY, _("Starting pixel")));
    _portGrid->Add(new wxStaticText(_portPanel, wxID_ANY, _("From")));
    for (size_t i = 0; i < starts.size(); ++i) {
        PortRow row;
        _portGrid->Add(new wxStaticText(_portPanel, wxID_ANY, wxString::Format(_("Port %d:"), (int)i + 1)), 0, wxALIGN_CENTER_VERTICAL);
        row.pixel = new wxSpinCtrl(_portPanel, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(FromDIP(90), -1), wxSP_ARROW_KEYS, 1, GetPixels(), starts[i].pixel);
        row.pixel->SetToolTip(vertical ? _("Pixels are counted down the columns, starting from the left. The port runs on until the next port's starting pixel.")
                                       : _("Pixels are counted along the rows, starting from the top. The port runs on until the next port's starting pixel."));
        _portGrid->Add(row.pixel);
        row.side = new wxChoice(_portPanel, wxID_ANY);
        row.side->Append(vertical ? _("Top") : _("Left"));
        row.side->Append(vertical ? _("Bottom") : _("Right"));
        row.side->SetSelection(starts[i].farEnd ? 1 : 0);
        _portGrid->Add(row.side, 0, wxALIGN_CENTER_VERTICAL);
        _portRows.push_back(row);
    }
}

void NewMatrixDialog::OnOk(wxCommandEvent& event)
{
    // A typed value may only be committed now; let the user see the question it raises.
    const auto shown = _shape;
    UpdatePorts();
    if (shown != _shape && WantsCustomModel()) {
        return;
    }
    if (WantsCustomModel()) {
        wxString problem;
        if (GetStrings() > MatrixModel::MAX_CUSTOM_MODEL_PORTS) {
            problem = wxString::Format(_("More than %d ports have to be equally spaced."), MatrixModel::MAX_CUSTOM_MODEL_PORTS);
        } else if (!MatrixModel::ArePortStartsValid(GetPortStarts(), GetPixels())) {
            problem = _("Each port needs its own starting pixel, and one port has to start at pixel 1.");
        }
        if (!problem.empty()) {
            wxMessageBox(problem, _("New Matrix"), wxOK | wxICON_WARNING, this);
            return;
        }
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
