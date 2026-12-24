/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "LyricsDialog.h"
#include "TimingDialogLayout.h"

#include <cstdlib>

#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/string.h>

LyricsDialog::LyricsDialog(int endtime, wxWindow* parent,wxWindowID id,const wxPoint& pos,const wxSize& size) :
    wxDialog(parent, id, _("Import Lyrics"), pos, size, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX),
    _sequenceEndMS(endtime)
{
    auto* page = new wxPanel(this);
    // Without wrapping: the importer asks for the lines, and a wrapped phrase counts as two.
    TextCtrlLyrics = new wxTextCtrl(page, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_MULTILINE | wxTE_DONTWRAP);
    TextCtrlLyrics->SetMinSize(FromDIP(wxSize(380, 140)));

    auto* start = new wxStaticText(page, wxID_ANY, _("Start (seconds)"));
    TextCtrl_Lyric_StartTime = new wxTextCtrl(page, wxID_ANY, "0.000");
    TextCtrl_Lyric_StartTime->SetMaxLength(7);
    auto* end = new wxStaticText(page, wxID_ANY, _("End (seconds)"));
    TextCtrl_Lyric_EndTime = new wxTextCtrl(page, wxID_ANY, std::to_string(double(endtime / 1000.0)).substr(0, 7));
    TextCtrl_Lyric_EndTime->SetMaxLength(7);
    auto* times = new wxBoxSizer(wxHORIZONTAL);
    times->Add(start, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(8));
    times->Add(TextCtrl_Lyric_StartTime, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(20));
    times->Add(end, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(8));
    times->Add(TextCtrl_Lyric_EndTime, 0, wxALIGN_CENTER_VERTICAL);

    _message = TimingDialogLayout::NewMessage(page);

    PreferencesLayout layout(page);
    layout.AddText(_("Type or paste the lyrics, one phrase on each line."));
    layout.AddWide(TextCtrlLyrics, true);
    layout.AddWide(times);
    layout.AddWide(TimingDialogLayout::NewHelpText(page, _("The phrases are spread evenly between these times.\nThey replace everything on this timing track.")));
    layout.AddWide(_message);
    layout.Finish();
    _importButton = TimingDialogLayout::AddButtons(this, page, _("Import"));
    TimingDialogLayout::SetOpeningSize(this, 560, 480);

    for (auto* text : { TextCtrlLyrics, TextCtrl_Lyric_StartTime, TextCtrl_Lyric_EndTime }) {
        text->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { ValidateWindow(); });
    }
    ValidateWindow();
    TextCtrlLyrics->SetFocus();
}

LyricsDialog::~LyricsDialog()
{
}

void LyricsDialog::ValidateWindow()
{
    wxString lyrics = TextCtrlLyrics->GetValue();
    _importButton->Enable(!lyrics.Trim().Trim(false).empty());

    const int start = std::strtod(TextCtrl_Lyric_StartTime->GetValue().ToStdString().c_str(), nullptr) * 1000;
    const int end = std::strtod(TextCtrl_Lyric_EndTime->GetValue().ToStdString().c_str(), nullptr) * 1000;
    const bool fits = end > start && end - start <= _sequenceEndMS;
    _message->SetLabel(fits ? wxString(" ") : _("These times do not fit: the whole sequence is used."));
}
