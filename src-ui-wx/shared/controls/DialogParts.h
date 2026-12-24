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

#include <functional>

#include <wx/scrolwin.h>

class wxBitmap;
class wxFlexGridSizer;
class wxStaticText;

// Small, softer text that explains the controls beside it, as on the
// Preferences pages.
wxStaticText* CreateHelpText(wxWindow* parent, const wxString& text = wxString());

// The saved curves of the color and value curve dialogs: pictures to click, in
// as many columns as fit. It scrolls, so many files can't push the buttons of
// the dialog off the screen.
class CurvePresetList : public wxScrolledWindow
{
public:
    explicit CurvePresetList(wxWindow* parent);

    wxSize GetPictureSize() const;
    bool Contains(const wxString& filename) const;
    void Add(const wxString& filename, const wxBitmap& picture, std::function<void()> onClick);
    // Call it after adding the files that were found, even if there were none.
    void Finish();

private:
    wxStaticText* _empty;
    wxFlexGridSizer* _grid;
};
