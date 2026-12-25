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

#include <wx/colour.h>
#include <wx/display.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>
#include <wx/toplevel.h>

#include <functional>
#include <utility>

namespace ModelEditorLayout {

// Small text that explains the control above it, like the help on the
// Preferences pages. Pass a width of 0 for one line.
inline wxStaticText* NewHelpText(wxWindow* parent, const wxString& text, int wrapWidth = 480) {
    auto* help = new wxStaticText(parent, wxID_ANY, text);
    help->SetWindowVariant(wxWINDOW_VARIANT_SMALL);
#ifndef __WXOSX__
    // The system grey for disabled text is too faint to read in dark mode.
    const wxColour fg = parent->GetForegroundColour();
    const wxColour bg = parent->GetBackgroundColour();
    auto blend = [](unsigned char f, unsigned char b) { return wxColour::AlphaBlend(f, b, 0.65); };
    help->SetForegroundColour(wxColour(blend(fg.Red(), bg.Red()), blend(fg.Green(), bg.Green()), blend(fg.Blue(), bg.Blue())));
#endif
    if (wrapWidth > 0) {
        help->Wrap(parent->FromDIP(wrapWidth));
    }
    return help;
}

// Makes the window no larger than its screen, so that its buttons stay in reach.
inline void LimitToScreen(wxTopLevelWindow* window) {
    wxSize size = window->GetSize();
    size.DecTo(wxDisplay(window).GetClientArea().GetSize());
    window->SetSize(size);
}

// Makes a number box check and report the number typed in it, as it does when it loses the focus.
inline void ConfirmNumber(wxSpinCtrl* box) {
#ifdef __WXGTK__
    // GTK does not check the number in response to a focus event.
    wxSpinEvent event(wxEVT_SPINCTRL, box->GetId());
    event.SetPosition(box->GetValue());
#else
    wxFocusEvent event(wxEVT_KILL_FOCUS, box->GetId());
#endif
    event.SetEventObject(box);
    box->ProcessWindowEvent(event);
}

// An emptied box goes back to this value when it loses the focus. Windows would take the lowest one.
inline void KeepWhenEmpty(wxSpinCtrl* box, std::function<int()> value) {
    box->Bind(wxEVT_KILL_FOCUS, [box, value = std::move(value)](wxFocusEvent& event) {
        long number = 0;
        if (!box->GetTextValue().ToLong(&number)) {
            box->SetValue(value());
        }
        event.Skip();
    });
}

// Enter in the box confirms its number instead of pressing the default button of the dialog.
inline void ConfirmOnEnter(wxSpinCtrl* box) {
    box->Bind(wxEVT_CHAR_HOOK, [box](wxKeyEvent& event) {
        if (event.GetKeyCode() != WXK_RETURN && event.GetKeyCode() != WXK_NUMPAD_ENTER) {
            event.Skip();
            return;
        }
        ConfirmNumber(box);
        box->SetSelection(-1, -1);
    });
}

}
