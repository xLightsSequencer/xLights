/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "AlignmentDialog.h"

#include <iterator>

#include <wx/intl.h>
#include <wx/radiobut.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

AlignmentDialog::AlignmentDialog(wxWindow* parent) :
    wxDialog(parent, wxID_ANY, _("Place Imported Model")) {
    auto* text = new wxStaticText(this, wxID_ANY, _("The imported model is smaller than this model. Choose where to place it."));
    text->Wrap(FromDIP(360));

    const wxString names[] = {
        _("Top left"), _("Top"), _("Top right"),
        _("Left"), _("Center"), _("Right"),
        _("Bottom left"), _("Bottom"), _("Bottom right")
    };
    auto* grid = new wxFlexGridSizer(3, 3, FromDIP(8), FromDIP(24));
    for (int column = 0; column < 3; ++column) {
        grid->AddGrowableCol(column);
    }
    for (size_t i = 0; i < std::size(names); ++i) {
        _positions[i] = new wxRadioButton(this, wxID_ANY, names[i], wxDefaultPosition, wxDefaultSize, i == 0 ? wxRB_GROUP : 0);
        grid->Add(_positions[i]);
    }
    _positions[4]->SetValue(true);

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(text, 0, wxALL, FromDIP(12));
    sizer->Add(grid, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(8));
    SetSizerAndFit(sizer);
    _positions[4]->SetFocus();
}

int AlignmentDialog::GetPosition() const {
    int position = 0;
    while (position < 8 && !_positions[position]->GetValue()) {
        ++position;
    }
    return position;
}

AlignmentDialog::Alignment AlignmentDialog::GetX() const {
    constexpr Alignment columns[] = { Alignment::LEFT, Alignment::CENTRE, Alignment::RIGHT };
    return columns[GetPosition() % 3];
}

AlignmentDialog::Alignment AlignmentDialog::GetY() const {
    constexpr Alignment rows[] = { Alignment::TOP, Alignment::MIDDLE, Alignment::BOTTOM };
    return rows[GetPosition() / 3];
}
