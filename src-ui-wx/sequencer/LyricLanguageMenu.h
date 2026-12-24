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

#include <wx/control.h>
#include <wx/menu.h>

#include <functional>
#include <string>
#include <vector>

#include "lyrics/LyricLanguage.h"

// Adds a "break down words" entry to a context menu. When other lyric languages
// than English are installed it is a submenu to pick one; otherwise the plain
// entry. onPick gets the language and must run the command plainId stands for.
inline void AppendLyricBreakdown(wxMenu& menu, int plainId, const wxString& label,
                                 const std::vector<LyricLanguage>& languages,
                                 std::function<void(const std::string&)> onPick)
{
    if (languages.empty()) {
        menu.Append(plainId, label);
        return;
    }
    wxMenu* sub = new wxMenu();
    auto add = [&](const wxString& text, const std::string& code) {
        const int id = sub->Append(wxID_ANY, text)->GetId();
        sub->Bind(wxEVT_MENU, [onPick, code](wxCommandEvent&) { onPick(code); }, id);
    };
    add("Automatic", LYRIC_LANGUAGE_AUTO);
    add("English", LYRIC_LANGUAGE_ENGLISH);
    for (const auto& language : languages) {
        add(wxControl::EscapeMnemonics(wxString::FromUTF8(language.name)), language.code);
    }
    menu.AppendSubMenu(sub, label);
}
