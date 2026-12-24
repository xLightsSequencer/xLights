#pragma once

/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <wx/button.h>
#include <wx/dialog.h>
#include <wx/display.h>
#include <wx/gbsizer.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textwrapper.h>

#include "preferences/PreferencesLayout.h"
#include "shared/utils/wxUtilities.h"

// What the timing and lyrics dialogs need besides PreferencesLayout.
namespace TimingDialogLayout {

// Small muted text, as PreferencesLayout shows below a check box.
inline wxStaticText* NewHelpText(wxWindow* parent, const wxString& text, int width = 400) {
    auto* help = new wxStaticText(parent, wxID_ANY, text);
    help->SetWindowVariant(wxWINDOW_VARIANT_SMALL);
#ifndef __WXOSX__
    const wxColour fg = parent->GetForegroundColour();
    const wxColour bg = parent->GetBackgroundColour();
    auto blend = [](unsigned char f, unsigned char b) { return wxColour::AlphaBlend(f, b, 0.65); };
    help->SetForegroundColour(wxColour(blend(fg.Red(), bg.Red()), blend(fg.Green(), bg.Green()), blend(fg.Blue(), bg.Blue())));
#endif
    help->Wrap(parent->FromDIP(width));
    return help;
}

// Replaces a wrapped text. wxStaticText::Wrap() does nothing the second time it gets the same width.
inline void SetWrappedText(wxStaticText* control, const wxString& text, int width) {
    struct Wrapper : public wxTextWrapper {
        wxString wrapped;
        void OnOutputLine(const wxString& line) override { wrapped += line; }
        void OnNewLine() override { wrapped += '\n'; }
    } wrapper;
    wrapper.Wrap(control, text, control->FromDIP(width));
    control->SetLabelText(wrapper.wrapped);
}

// One line that says why the main button is grey. It keeps its height while empty.
inline wxStaticText* NewMessage(wxWindow* parent) {
    auto* message = new wxStaticText(parent, wxID_ANY, " ", wxDefaultPosition, wxDefaultSize, wxST_NO_AUTORESIZE | wxST_ELLIPSIZE_END);
    message->SetForegroundColour(RedOrLightRed());
    return message;
}

// A row whose control takes the spare width, or is a panel with several controls.
inline void AddGrowingRow(PreferencesLayout& layout, const wxString& label, wxWindow* control) {
    layout.AddRow(label, control);
    control->GetContainingSizer()->GetItem(control)->SetFlag(wxEXPAND);
}

inline void ShowRow(wxWindow* control, bool show) {
    auto* grid = static_cast<wxGridBagSizer*>(control->GetContainingSizer());
    grid->FindItemAtPosition(wxGBPosition(grid->GetItemPosition(control).GetRow(), 0))->Show(show);
    grid->Show(control, show);
}

// Puts OK and Cancel below the page and fits the dialog around both. Returns the
// main button, which is the default.
inline wxButton* AddButtons(wxDialog* dialog, wxWindow* page, const wxString& mainButton = wxString()) {
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(page, 1, wxEXPAND);
    sizer->Add(dialog->CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, dialog->FromDIP(8));
    auto* ok = static_cast<wxButton*>(dialog->FindWindow(wxID_OK));
    if (!mainButton.empty()) {
        ok->SetLabel(mainButton);
    }
    dialog->SetSizerAndFit(sizer);
    return ok;
}

// wxSmith writes the borders between the controls as pixels.
inline void ScaleBorders(wxSizer* sizer, const wxWindow* window) {
    for (auto* item : sizer->GetChildren()) {
        item->SetBorder(window->FromDIP(item->GetBorder()));
        if (item->IsSizer()) {
            ScaleBorders(item->GetSizer(), window);
        }
    }
}

// The size a resizable dialog opens with, if the screen has room for it.
inline void SetOpeningSize(wxDialog* dialog, int width, int height) {
    wxSize size = dialog->FromDIP(wxSize(width, height));
    size.DecTo(wxDisplay(dialog->GetParent() != nullptr ? dialog->GetParent() : dialog).GetClientArea().GetSize());
    dialog->SetSize(size);
    dialog->CentreOnParent();
}

}
