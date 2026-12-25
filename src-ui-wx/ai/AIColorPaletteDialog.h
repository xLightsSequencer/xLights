#pragma once

#include <wx/dialog.h>

#include "ai/aiBase.h"

class wxButton;
class wxChoice;
class wxHtmlWindow;
class wxRadioButton;
class wxTextCtrl;

class AIColorPaletteDialog : public wxDialog
{
public:
    explicit AIColorPaletteDialog(wxWindow* parent, wxWindowID id = wxID_ANY);

    wxArrayString GetColorStrings() const { return colors; }

private:
    void OnGenerate(wxCommandEvent& event);
    void ShowSource();
    void ShowPalette(const aiBase::AIColorPalette& palette);
    void ShowPage(const wxString& html);
    void DescribeSong();

    wxChoice* AIServiceChoice;
    wxRadioButton* SongRadioButton;
    wxRadioButton* FreeFormRadioButton;
    wxTextCtrl* SongTextCtrl;
    wxTextCtrl* FreeFormText;
    wxButton* GenerateButton;
    wxHtmlWindow* ResultHTMLCtrl;
    wxButton* UseButton;

    wxArrayString colors;
};
