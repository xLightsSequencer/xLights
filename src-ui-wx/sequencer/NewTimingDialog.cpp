/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "NewTimingDialog.h"
#include "TimingDialogLayout.h"

#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/string.h>

namespace {
constexpr int DESCRIPTION_WIDTH = 340;

wxString Describe(const wxString& type)
{
    if (type == "Empty") {
        return _("A track without marks. You add them yourself.");
    }
    if (type == "25ms" || type == "50ms" || type == "100ms") {
        return wxString::Format(_("A mark every %d milliseconds."), wxAtoi(type));
    }
    if (type == "Metronome") {
        return _("Marks at a steady interval that you choose.");
    }
    if (type == "Metronome w/ Tags") {
        return _("Marks at a steady or random interval, with labels that repeat, such as 1, 2, 3, 4.");
    }
    if (type == "FPP Commands") {
        return _("Each label is the name of a command preset that Falcon Player (FPP) runs at that mark.");
    }
    if (type == "FPP Effects") {
        return _("Each label is the name of an effect that Falcon Player (FPP) runs at that mark.");
    }
    if (type == "Audio Onsets") {
        return _("Marks where a new sound starts in the music, such as a drum hit or a note.");
    }
    if (type == "Audio Tempo") {
        return _("A mark on every beat found in the music.");
    }
    if (type == "Audio Chords") {
        return _("The chords found in the music.");
    }
    if (type == "AI Lyrics from Audio") {
        return _("The words that an AI service hears in the music.");
    }
    if (type == "Download Queen Mary Vamp plugins for audio analysis") {
        return _("Gets free plugins that find beats, bars, notes and more in the music.");
    }
    return _("Marks made by this Vamp audio analysis plugin.");
}
}

NewTimingDialog::NewTimingDialog(wxWindow* parent,wxWindowID id,const wxPoint& pos,const wxSize& size) :
    wxDialog(parent, id, _("Add Timing Track"), pos, size)
{
    auto* page = new wxPanel(this);
    Choice_New_Fixed_Timing = new wxChoice(page, wxID_ANY);
    // The callers compare these names and use some of them for the track.
    Choice_New_Fixed_Timing->Append(_("Empty"));
    Choice_New_Fixed_Timing->Append(_("25ms"));
    Choice_New_Fixed_Timing->Append(_("50ms"));
    Choice_New_Fixed_Timing->Append(_("100ms"));
    Choice_New_Fixed_Timing->Append(_("Metronome"));
    Choice_New_Fixed_Timing->Append(_("Metronome w/ Tags"));
    Choice_New_Fixed_Timing->Append(_("FPP Commands"));
    Choice_New_Fixed_Timing->Append(_("FPP Effects"));
    Choice_New_Fixed_Timing->SetSelection(0);
    // room for two lines, so the window keeps its size when the text changes
    _description = TimingDialogLayout::NewHelpText(page, "\n", DESCRIPTION_WIDTH);
    _description->SetMinSize(wxSize(FromDIP(DESCRIPTION_WIDTH), _description->GetBestSize().y));

    PreferencesLayout layout(page);
    TimingDialogLayout::AddGrowingRow(layout, _("Type"), Choice_New_Fixed_Timing);
    // the callers add longer names, so its width must not stay as it is now
    Choice_New_Fixed_Timing->SetMinSize(wxDefaultSize);
    layout.AddWide(_description);
    layout.Finish();
    TimingDialogLayout::AddButtons(this, page);

    Choice_New_Fixed_Timing->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { UpdateDescription(); });
    UpdateDescription();
    Choice_New_Fixed_Timing->SetFocus();
}

NewTimingDialog::~NewTimingDialog()
{
}

void NewTimingDialog::UpdateDescription()
{
    TimingDialogLayout::SetWrappedText(_description, Describe(GetTiming()), DESCRIPTION_WIDTH);
}

void NewTimingDialog::RemoveChoice(const wxString selection)
{
    for (size_t i = 0; i < Choice_New_Fixed_Timing->GetCount(); i++)
    {
        if (Choice_New_Fixed_Timing->GetString(i) == selection)
        {
            bool removed = false;
            if ((size_t)Choice_New_Fixed_Timing->GetSelection() == i) removed = true;
            Choice_New_Fixed_Timing->Delete(i);
            if (removed) Choice_New_Fixed_Timing->SetSelection(0);
            return;
        }
    }
}
