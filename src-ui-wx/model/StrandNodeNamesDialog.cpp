/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "StrandNodeNamesDialog.h"

#include <algorithm>
#include <map>
#include <set>

#include <wx/button.h>
#include <wx/display.h>
#include <wx/grid.h>
#include <wx/intl.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

#include "models/DMX/DmxModel.h"
#include "models/Model.h"
#include "shared/utils/wxUtilities.h"

StrandNodeNamesDialog::StrandNodeNamesDialog(wxWindow* parent) :
    wxDialog(parent, wxID_ANY, _("Strand and Node Names"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX) {
    auto* help = new wxStaticText(this, wxID_ANY, _("Names are optional. Leave a row empty to use its number."));

    auto heading = [this](const wxString& title) {
        auto* text = new wxStaticText(this, wxID_ANY, title);
        text->SetFont(text->GetFont().Bold());
        return text;
    };
    auto* grids = new wxFlexGridSizer(2, FromDIP(5), FromDIP(12));
    grids->AddGrowableCol(0);
    grids->AddGrowableCol(1);
    grids->AddGrowableRow(1);
    grids->Add(heading(_("Strand Names")));
    grids->Add(heading(_("Node Names")));
    StrandsGrid = CreateNamesGrid();
    grids->Add(StrandsGrid, 1, wxEXPAND);
    NodesGrid = CreateNamesGrid();
    grids->Add(NodesGrid, 1, wxEXPAND);
    grids->AddStretchSpacer(0);
    ButtonGenNames = new wxButton(this, wxID_ANY, _("Generate Node Names"));
    ButtonGenNames->Hide();
    grids->Add(ButtonGenNames);

    _problem = new wxStaticText(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxST_NO_AUTORESIZE | wxST_ELLIPSIZE_END);
    _problem->SetForegroundColour(RedOrLightRed());

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    const int margin = FromDIP(12);
    sizer->Add(help, 0, wxLEFT | wxRIGHT | wxTOP, margin);
    sizer->Add(grids, 1, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
    sizer->Add(_problem, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, FromDIP(8));
    SetSizer(sizer);

    StrandsGrid->Bind(wxEVT_GRID_CELL_CHANGED, [this](wxGridEvent&) { ValidateWindow(); });
    NodesGrid->Bind(wxEVT_GRID_CELL_CHANGED, [this](wxGridEvent&) { ValidateWindow(); });
    ButtonGenNames->Bind(wxEVT_BUTTON, &StrandNodeNamesDialog::OnButtonGenNamesClick, this);
    Bind(wxEVT_BUTTON, [this](wxCommandEvent& event) {
        // A name still being typed is not in the grid yet, and may not be valid.
        StrandsGrid->DisableCellEditControl();
        NodesGrid->DisableCellEditControl();
        event.Skip(FindWindow(wxID_OK)->IsEnabled());
    }, wxID_OK);
}

wxGrid* StrandNodeNamesDialog::CreateNamesGrid() {
    auto* grid = new wxGrid(this, wxID_ANY);
    grid->CreateGrid(0, 1);
    grid->HideColLabels();
    grid->SetMinSize(FromDIP(wxSize(180, 160)));
    grid->Bind(wxEVT_SIZE, [grid](wxSizeEvent& event) {
        grid->SetColSize(0, std::max(grid->FromDIP(60), grid->GetClientSize().x - grid->GetRowLabelSize()));
        event.Skip();
    });
    return grid;
}

void StrandNodeNamesDialog::FillGrid(wxGrid* grid, const std::vector<wxString>& names) {
    int width = 0;
    int height = 0;
    wxFont font = grid->GetLabelFont();
    grid->GetTextExtent(wxString::Format("%d", (int)names.size()), &width, &height, nullptr, nullptr, &font);

    grid->BeginBatch();
    grid->SetRowLabelSize(std::max(FromDIP(40), width + FromDIP(16)));
    grid->AppendRows(names.size());
    for (int x = 0; x < (int)names.size(); x++) {
        grid->SetCellValue(x, 0, names[x]);
    }
    grid->EndBatch();
}

static std::vector<wxString> SplitNames(const std::string& names) {
    std::vector<wxString> res;
    wxString tempstr = names;
    while (tempstr.size() > 0) {
        wxString t2 = tempstr;
        if (tempstr[0] == ',') {
            t2 = "";
            tempstr = tempstr(1, tempstr.length());
        } else if (tempstr.Contains(",")) {
            t2 = tempstr.SubString(0, tempstr.Find(",") - 1);
            tempstr = tempstr.SubString(tempstr.Find(",") + 1, tempstr.length());
        } else {
            tempstr = "";
        }
        res.push_back(t2);
    }
    return res;
}

void StrandNodeNamesDialog::Setup(const Model* md, const std::string& nodeNames, const std::string& strandNames) {
    m = md;
    SetTitle(wxString::Format(_("Strand and Node Names - %s"), md->GetName()));

    std::vector<wxString> strands = SplitNames(strandNames);
    if ((int)strands.size() < md->GetNumStrands()) {
        strands.resize(md->GetNumStrands());
    }
    FillGrid(StrandsGrid, strands);

    std::vector<wxString> nodes = SplitNames(nodeNames);
    // A custom model with unused node numbers has more names than nodes
    if (size_t slots = md->GetNodeNameList().size(); nodes.size() < slots) {
        nodes.resize(slots);
    }
    FillGrid(NodesGrid, nodes);

    ButtonGenNames->Show(md->IsDMXModel());
    ValidateWindow();

    GetSizer()->SetSizeHints(this);
    wxSize size = FromDIP(wxSize(560, 520));
    size.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(size);
    CentreOnParent();
}

static std::string JoinNames(const wxGrid* grid) {
    std::string names;
    for (int x = grid->GetNumberRows(); x > 0; x--) {
        if ("" != grid->GetCellValue(x - 1, 0) || names.size() > 0) {
            if (names.size() > 0) {
                names = "," + names;
            }
            names = grid->GetCellValue(x - 1, 0) + names;
        }
    }
    return names;
}

std::string StrandNodeNamesDialog::GetNodeNames() {
    return JoinNames(NodesGrid);
}

std::string StrandNodeNamesDialog::GetStrandNames() {
    return JoinNames(StrandsGrid);
}

wxString StrandNodeNamesDialog::MarkWrongNames(wxGrid* grid, const wxString& what) {
    const int rows = grid->GetNumberRows();
    std::vector<bool> wrong(rows);
    std::map<std::string, int> firstRow;
    wxString problem;
    for (int i = 0; i < rows; i++) {
        const std::string name = grid->GetCellValue(i, 0).ToStdString();
        if (name.empty()) {
            continue;
        }
        if (name != Model::SafeModelName(name)) {
            wrong[i] = true;
            if (problem.empty()) {
                problem = name != Trim(name) ? wxString::Format(_("%s %d has a space before or after its name."), what, i + 1)
                                             : wxString::Format(_("%s %d: a name cannot contain , ~ ! ; < > \" ' & : | / \\ @"), what, i + 1);
            }
        } else if (const auto [first, isNew] = firstRow.emplace(name, i); !isNew) {
            wrong[i] = true;
            wrong[first->second] = true;
            if (problem.empty()) {
                problem = wxString::Format(_("%s %d and %s %d have the same name."), what, first->second + 1, what.Lower(), i + 1);
            }
        }
    }
    for (int i = 0; i < rows; i++) {
        const wxColour colour = wrong[i] ? RedOrLightRed() : grid->GetDefaultCellTextColour();
        if (grid->GetCellTextColour(i, 0) != colour) {
            grid->SetCellTextColour(i, 0, colour);
        }
    }
    grid->ForceRefresh();
    return problem;
}

void StrandNodeNamesDialog::ValidateWindow() {
    const wxString strandProblem = MarkWrongNames(StrandsGrid, _("Strand"));
    const wxString nodeProblem = MarkWrongNames(NodesGrid, _("Node"));
    const wxString problem = strandProblem.empty() ? nodeProblem : strandProblem;
    _problem->SetLabelText(problem);
    _problem->SetToolTip(problem);
    FindWindow(wxID_OK)->Enable(problem.empty());
}

void StrandNodeNamesDialog::OnButtonGenNamesClick(wxCommandEvent& event) {
    if (m->IsDMXModel()) {
        DmxModel* dmx = (DmxModel*)m;
        auto names = dmx->GenerateNodeNames();
        std::set<std::string> used;
        // A model with fewer channels than before still has the names of the old ones.
        for (int x = (int)names.size(); x < NodesGrid->GetNumberRows(); x++) {
            used.insert(Trim(NodesGrid->GetCellValue(x, 0).ToStdString()));
        }
        for (int x = 0; x < std::min((int)names.size(), NodesGrid->GetNumberRows()); x++) {
            // The description of a preset is free text: it can hold characters a name cannot, or be used twice.
            const std::string base = Trim(Model::SafeModelName(names[x]));
            std::string name = base;
            for (int n = 2; !name.empty() && !used.insert(name).second; n++) {
                name = base + " " + std::to_string(n);
            }
            NodesGrid->SetCellValue(x, 0, name);
        }
        ValidateWindow();
    }
}
