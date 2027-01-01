/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "MovingHeadImportDialog.h"

#include "settings/XLightsConfigAdapter.h"

#include <algorithm>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/intl.h>
#include <wx/msgdlg.h>
#include <wx/scrolwin.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

using MovingHeadImport::Fill;

namespace {

constexpr const char* REPORT_KEY = "xLightsImportMovingHeadsReport";

wxString PatternName(Fill fill) {
    switch (fill) {
    case Fill::Spread:
        return _("Spread evenly");
    case Fill::Mirror:
        return _("Mirror left and right");
    case Fill::Repeat:
        return _("Repeat left to right");
    case Fill::Ends:
        return _("Use the outer heads");
    case Fill::Center:
        return _("Use the middle heads");
    }
    return wxEmptyString;
}

wxString Lines(const std::vector<std::string>& lines) {
    wxString text;
    for (const std::string& line : lines) {
        text += (text.empty() ? "" : "\n") + wxString::FromUTF8(line);
    }
    return text;
}

}

MovingHeadImportDialog::MovingHeadImportDialog(wxWindow* parent, const MovingHeadImport::ScanResult& scan, const std::vector<int>& mapping,
                                               const MovingHeadImport::Options& options) :
    wxDialog(parent, wxID_ANY, _("Convert Moving Heads"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
    _scan(scan) {
    const int gap = FromDIP(8);
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->SetMinSize(FromDIP(440) + 2 * gap, -1);

    auto addText = [&](const wxString& label, int flags) {
        auto* text = new wxStaticText(this, wxID_ANY, label);
        text->Wrap(FromDIP(440));
        sizer->Add(text, 0, flags, gap);
    };
    addText(_("This sequence was made for other moving heads. Here you choose which of its heads each of your heads copies."), wxALL);
    addText(_("1. Pick a pattern. It matches all your heads at once. If you aren't sure, keep the one that is already chosen."), wxLEFT | wxRIGHT | wxBOTTOM);

    auto* patternRow = new wxBoxSizer(wxHORIZONTAL);
    patternRow->Add(new wxStaticText(this, wxID_ANY, _("Pattern:")), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
    _pattern = new wxChoice(this, wxID_ANY);
    for (Fill fill : { Fill::Spread, Fill::Mirror, Fill::Repeat, Fill::Ends, Fill::Center }) {
        if (MovingHeadImport::FillApplies(fill, (int)_scan.sourceHeads.size(), (int)_scan.heads.size())) {
            _patterns.push_back(fill);
            _pattern->Append(PatternName(fill));
        }
    }
    _pattern->Append(_("By hand"));
    _pattern->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { ApplyPattern(); });
    patternRow->Add(_pattern, 1, wxALIGN_CENTER_VERTICAL);
    sizer->Add(patternRow, 0, wxEXPAND | wxLEFT | wxRIGHT, gap);
    _patternNote = new wxStaticText(this, wxID_ANY, "\n");
    _patternNote->SetMinSize(wxSize(-1, _patternNote->GetBestSize().y));
    sizer->Add(_patternNote, 0, wxALL, gap);

    addText(_("2. Check the list. Your heads are in order from left to right. To change one, pick another head for it to copy, or (none) to leave it out."), wxLEFT | wxRIGHT | wxBOTTOM);

    auto* scroller = new wxScrolledWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL | wxTAB_TRAVERSAL);
    scroller->SetScrollRate(0, FromDIP(10));
    auto* grid = new wxFlexGridSizer(2, FromDIP(4), gap);
    grid->AddGrowableCol(1);
    auto addHeading = [&](const wxString& label) {
        auto* text = new wxStaticText(scroller, wxID_ANY, label);
        text->SetFont(text->GetFont().Bold());
        grid->Add(text, 0, wxALIGN_CENTER_VERTICAL);
    };
    addHeading(_("Your head"));
    addHeading(_("Copies"));
    wxArrayString sources;
    sources.Add(_("(none)"));
    for (const auto& head : _scan.sourceHeads) {
        sources.Add(wxString::FromUTF8(head.name));
    }
    for (size_t i = 0; i < _scan.heads.size(); ++i) {
        grid->Add(new wxStaticText(scroller, wxID_ANY, wxString::FromUTF8(_scan.heads[i].name)), 0, wxALIGN_CENTER_VERTICAL);
        auto* choice = new wxChoice(scroller, wxID_ANY, wxDefaultPosition, wxDefaultSize, sources);
        choice->SetSelection(i < mapping.size() ? mapping[i] + 1 : 0);
        choice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
            ShowMatchingPattern();
            ShowNotes();
        });
        grid->Add(choice, 1, wxEXPAND);
        _heads.push_back(choice);
    }
    scroller->SetSizer(grid);
    wxSize gridSize = grid->CalcMin();
    if (gridSize.y > FromDIP(280)) {
        gridSize.x += wxSystemSettings::GetMetric(wxSYS_VSCROLL_X, this);
        gridSize.y = FromDIP(280);
    }
    scroller->SetMinSize(gridSize);
    sizer->Add(scroller, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);

    _oneRow = new wxCheckBox(this, wxID_ANY, _("Put all moves on one row"));
    _oneRow->SetToolTip(_("Uses your group of these heads, so the whole move is one effect. Without it each head gets a row of its own."));
    _oneRow->SetValue(options.groupRow);
    _oneRow->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { ShowNotes(); });
    sizer->Add(_oneRow, 0, wxLEFT | wxRIGHT, gap);
    _oneRowNote = new wxStaticText(this, wxID_ANY, "\n");
    sizer->Add(_oneRowNote, 0, wxLEFT, gap + FromDIP(18));
    _waits = new wxCheckBox(this, wxID_ANY, _("Get heads in place while they are dark"));
    _waits->SetToolTip(_("Between moves a head goes to where its next move starts, and after the last one it faces the audience. Without it a head has no position there."));
    _waits->SetValue(options.waits);
    sizer->Add(_waits, 0, wxLEFT | wxRIGHT, gap);
    _report = new wxCheckBox(this, wxID_ANY, _("Show a report after the import"));
    _report->SetToolTip(_("Says what was converted, changed and left out."));
    _report->SetValue(WantsReport());
    sizer->Add(_report, 0, wxLEFT | wxRIGHT | wxBOTTOM, gap);

    if (!_scan.notes.empty()) {
        auto* notes = new wxStaticText(this, wxID_ANY, Lines(_scan.notes));
        notes->Wrap(FromDIP(440));
        sizer->Add(notes, 0, wxLEFT | wxRIGHT | wxBOTTOM, gap);
    }

    addText(_("3. Click OK, then finish in the import window. Your sequence doesn't change until you click Import there."), wxLEFT | wxRIGHT);

    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, gap);
    Bind(wxEVT_BUTTON, &MovingHeadImportDialog::OnOk, this, wxID_OK);
    SetSizerAndFit(sizer);
    ShowMatchingPattern();
    ShowNotes();
    CentreOnParent();
}

std::vector<int> MovingHeadImportDialog::GetMapping() const {
    std::vector<int> mapping;
    for (const wxChoice* choice : _heads) {
        mapping.push_back(choice->GetSelection() - 1);
    }
    return mapping;
}

MovingHeadImport::Options MovingHeadImportDialog::GetOptions() const {
    return { _oneRow->GetValue(), _waits->GetValue() };
}

bool MovingHeadImportDialog::WantsReport() {
    bool wants = false;
    if (auto* config = GetXLightsConfig()) {
        config->Read(REPORT_KEY, &wants, false);
    }
    return wants;
}

void MovingHeadImportDialog::ShowNotes() {
    const int selected = _pattern->GetSelection();
    _patternNote->SetLabelText(selected >= 0 && selected < (int)_patterns.size()
                                   ? wxString::FromUTF8(MovingHeadImport::FillNote(_patterns[selected], (int)_scan.sourceHeads.size(), (int)_scan.heads.size()))
                                   : _("Match the heads yourself in the list below."));
    _patternNote->Wrap(FromDIP(440));

    std::string why;
    const std::string group = MovingHeadImport::FindGroup(_scan, GetMapping(), why);
    wxString note;
    if (_oneRow->GetValue()) {
        note = group.empty() ? wxString::Format(_("Not possible: %s."), wxString::FromUTF8(why)) : wxString::Format(_("The row is '%s'."), wxString::FromUTF8(group));
    }
    _oneRowNote->SetLabelText(note);
    _oneRowNote->Wrap(FromDIP(420));
    Layout();
}

void MovingHeadImportDialog::ApplyPattern() {
    const int selected = _pattern->GetSelection();
    if (selected < 0 || selected >= (int)_patterns.size()) {
        ShowNotes();
        return;
    }
    const std::vector<int> mapping = MovingHeadImport::FillPattern((int)_scan.sourceHeads.size(), (int)_scan.heads.size(), _patterns[selected]);
    for (size_t i = 0; i < _heads.size() && i < mapping.size(); ++i) {
        _heads[i]->SetSelection(mapping[i] + 1);
    }
    ShowNotes();
}

void MovingHeadImportDialog::ShowMatchingPattern() {
    const std::vector<int> mapping = GetMapping();
    const auto match = std::find_if(_patterns.begin(), _patterns.end(), [&](Fill fill) {
        return MovingHeadImport::FillPattern((int)_scan.sourceHeads.size(), (int)_scan.heads.size(), fill) == mapping;
    });
    _pattern->SetSelection((int)(match - _patterns.begin()));
}

void MovingHeadImportDialog::OnOk(wxCommandEvent& event) {
    const std::vector<int> mapping = GetMapping();
    if (std::all_of(mapping.begin(), mapping.end(), [](int source) { return source < 0; })) {
        wxMessageBox(_("Choose a head to copy for at least one of your heads."), GetTitle(), wxOK | wxICON_INFORMATION, this);
        return;
    }
    const MovingHeadImport::SetupCheck check = MovingHeadImport::CheckSetup(_scan, mapping);
    if (!check.stops.empty()) {
        wxMessageDialog dialog(this, _("Not compatible with your head setup."), GetTitle(), wxOK | wxICON_ERROR);
        dialog.SetExtendedMessage(Lines(check.stops) + "\n\n" + _("Fix this in the Layout tab, or choose (none) for that head. Nothing was changed."));
        dialog.ShowModal();
        return;
    }
    if (!check.warnings.empty()) {
        wxMessageDialog dialog(this, _("Check your head setup."), GetTitle(), wxOK | wxCANCEL | wxICON_WARNING);
        dialog.SetExtendedMessage(Lines(check.warnings));
        dialog.SetOKCancelLabels(_("Convert Anyway"), _("Cancel"));
        if (dialog.ShowModal() != wxID_OK) {
            return;
        }
    }
    if (auto* config = GetXLightsConfig()) {
        config->Write(REPORT_KEY, _report->GetValue());
    }
    event.Skip();
}
