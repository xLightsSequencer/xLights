/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "PreferencesLayout.h"

#include <algorithm>
#include <vector>

#include <wx/bmpbuttn.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/colour.h>
#include <wx/filepicker.h>
#include <wx/gbsizer.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/window.h>

namespace {
#ifdef __WXOSX__
    constexpr int PAGE_MARGIN = 20;
#else
    constexpr int PAGE_MARGIN = 12;
#endif
    constexpr int ROW_GAP = 5;
    constexpr int LABEL_GAP = 10;
    constexpr int HEADING_GAP = 6;
    constexpr int TEXT_WIDTH = 560;
    constexpr int HELP_WIDTH = 480;
    constexpr int HELP_INDENT = 18; // under a check box, in line with its text
    constexpr int CHOICE_WIDTH = 150;

    void CollectWindows(const wxSizer* sizer, std::vector<wxWindow*>& windows) {
        wxWindow* previous = nullptr;
        for (const auto* item : sizer->GetChildren()) {
            wxWindow* window = item->GetWindow();
            if (item->IsSizer()) {
                CollectWindows(item->GetSizer(), windows);
            } else if (window != nullptr) {
                // A picture button takes its name from the label to its right.
                const bool labelsPrevious = dynamic_cast<wxStaticText*>(window) != nullptr && dynamic_cast<wxBitmapButton*>(previous) != nullptr;
                windows.insert(labelsPrevious ? windows.end() - 1 : windows.end(), window);
            }
            previous = window;
        }
    }
}

PreferencesLayout::PreferencesLayout(wxWindow* page) :
    _page(page), _grid(new wxGridBagSizer(page->FromDIP(ROW_GAP), page->FromDIP(LABEL_GAP))) {
    _grid->SetEmptyCellSize(wxSize(0, 0));
}

int PreferencesLayout::ControlColumn() const {
#ifdef __WXOSX__
    return 1;
#else
    return 0;
#endif
}

void PreferencesLayout::AddHeading(const wxString& title) {
    auto* heading = new wxStaticText(_page, wxID_ANY, title);
    heading->SetFont(heading->GetFont().Bold());
    _grid->Add(heading, wxGBPosition(_row, 0), wxGBSpan(1, 2), wxTOP, _row == 0 ? 0 : _page->FromDIP(HEADING_GAP));
    ++_row;
}

void PreferencesLayout::AddText(const wxString& text) {
    auto* label = new wxStaticText(_page, wxID_ANY, text);
    label->Wrap(_page->FromDIP(TEXT_WIDTH));
    _grid->Add(label, wxGBPosition(_row++, 0), wxGBSpan(1, 2));
}

void PreferencesLayout::AddRow(const wxString& label, wxWindow* control) {
#ifdef __WXOSX__
    auto* text = new wxStaticText(_page, wxID_ANY, label + ":");
    constexpr int labelAlign = wxALIGN_RIGHT;
#else
    auto* text = new wxStaticText(_page, wxID_ANY, label);
    constexpr int labelAlign = wxALIGN_LEFT;
#endif
    text->SetToolTip(control->GetToolTipText());
    if (auto* choice = dynamic_cast<wxChoice*>(control)) {
        choice->SetMinSize(wxSize(std::max(choice->GetBestSize().x, _page->FromDIP(CHOICE_WIDTH)), -1));
    }
    const bool stretch = dynamic_cast<wxTextCtrl*>(control) != nullptr || dynamic_cast<wxPickerBase*>(control) != nullptr;
    _hasLabels = true;
    _grid->Add(text, wxGBPosition(_row, 0), wxDefaultSpan, labelAlign | wxALIGN_CENTER_VERTICAL);
    _grid->Add(control, wxGBPosition(_row, 1), wxDefaultSpan, stretch ? wxEXPAND : wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL);
    ++_row;
}

void PreferencesLayout::AddCheckBox(wxCheckBox* checkBox, const wxString& help) {
    const int col = ControlColumn();
    if (help.empty()) {
        _grid->Add(checkBox, wxGBPosition(_row++, col), wxGBSpan(1, 2 - col));
        return;
    }
    auto* text = new wxStaticText(_page, wxID_ANY, help);
    text->SetWindowVariant(wxWINDOW_VARIANT_SMALL);
#ifndef __WXOSX__
    // The system grey for disabled text is too faint to read in dark mode.
    // On macOS the window stays around when the appearance changes, so its
    // text keeps the system colour.
    const wxColour fg = _page->GetForegroundColour();
    const wxColour bg = _page->GetBackgroundColour();
    auto blend = [](unsigned char f, unsigned char b) { return wxColour::AlphaBlend(f, b, 0.65); };
    text->SetForegroundColour(wxColour(blend(fg.Red(), bg.Red()), blend(fg.Green(), bg.Green()), blend(fg.Blue(), bg.Blue())));
#endif
    text->Wrap(_page->FromDIP(HELP_WIDTH));
    auto* both = new wxBoxSizer(wxVERTICAL);
    both->Add(checkBox);
    both->Add(text, 0, wxLEFT, _page->FromDIP(HELP_INDENT));
    _grid->Add(both, wxGBPosition(_row++, col), wxGBSpan(1, 2 - col));
}

void PreferencesLayout::AddFolder(const wxString& label, wxCheckBox* useShowFolder, wxDirPickerCtrl* picker) {
    AddRow(label, useShowFolder);
    _grid->Add(picker, wxGBPosition(_row++, 1), wxDefaultSpan, wxEXPAND);
}

void PreferencesLayout::AddWide(wxWindow* window, bool grow) {
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(window, 1, wxEXPAND);
    AddWide(sizer, grow);
}

void PreferencesLayout::AddWide(wxSizer* sizer, bool grow) {
    _grid->Add(sizer, wxGBPosition(_row, 0), wxGBSpan(1, 2), wxEXPAND);
    if (grow) {
        _grid->AddGrowableRow(_row);
    }
    ++_row;
}

void PreferencesLayout::Finish() {
    if (!_hasLabels) {
        // Nothing to line up with, so don't indent past an empty label column.
        for (auto* node : _grid->GetChildren()) {
            auto* item = static_cast<wxGBSizerItem*>(node);
            if (item->GetPos().GetCol() == 1) {
                item->SetPos(wxGBPosition(item->GetPos().GetRow(), 0));
                item->SetSpan(wxGBSpan(1, 2));
            }
        }
    }
    // Tab and screen readers follow the window order, which starts out as the
    // order of creation. Each label goes just before the control it names.
    std::vector<wxWindow*> windows;
    CollectWindows(_grid, windows);
    for (size_t i = 0; i < windows.size(); ++i) {
        if (i > 0) {
            windows[i]->MoveAfterInTabOrder(windows[i - 1]);
        }
#ifdef __WXMSW__
        windows[i]->Lower(); // screen readers use the native order, which wx leaves alone
#endif
    }
    _grid->AddGrowableCol(1);
    auto* margin = new wxBoxSizer(wxVERTICAL);
    margin->Add(_grid, 1, wxEXPAND | wxALL, _page->FromDIP(PAGE_MARGIN));
    _page->SetSizer(margin);
}
