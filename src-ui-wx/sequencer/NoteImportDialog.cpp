/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "NoteImportDialog.h"

#include "TimingDialogLayout.h"

#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/intl.h>
#include <wx/string.h>
#include <wx/textfile.h>

#include "MidiFile.h"
#include "render/SequenceElements.h"
#include "import_export/MusicXML.h"
#include "UtilFunctions.h"
#include "shared/utils/wxUtilities.h"
#include "utils/ExternalHooks.h"

namespace {
constexpr int HELP_WIDTH = 420;

// The caller compares these names.
const wxString AUDACITY = "Audacity Timing File";
const wxString MUSIC_XML = "Music XML File";
const wxString MIDI = "MIDI File";
const wxString POLYPHONIC = "Polyphonic Transcription";
}

NoteImportDialog::NoteImportDialog(wxWindow* parent, SequenceElements& sequenceElements, bool mediaPresent, wxWindowID id,const wxPoint& pos,const wxSize& size) :
    wxDialog(parent, id, _("Import Notes"), pos, size), _sequenceElements(sequenceElements)
{
    auto* page = new wxPanel(this);
    TextCtrl_TimingName = new wxTextCtrl(page, wxID_ANY, _("Notes"));
    Choice_Piano_Notes_Source = new wxChoice(page, wxID_ANY);
    Choice_Piano_Notes_Source->Append(AUDACITY);
    Choice_Piano_Notes_Source->Append(MUSIC_XML);
    Choice_Piano_Notes_Source->Append(MIDI);
    if (mediaPresent) {
        Choice_Piano_Notes_Source->Append(POLYPHONIC);
    }
    Choice_Piano_Notes_Source->SetSelection(0);
    _sourceHelp = TimingDialogLayout::NewHelpText(page, wxEmptyString, HELP_WIDTH);

    _fileRow = new wxPanel(page);
    TextCtrl_Piano_File = new wxTextCtrl(_fileRow, wxID_ANY, wxEmptyString, wxDefaultPosition, FromDIP(wxSize(260, -1)));
    Button_Piano_File = new wxButton(_fileRow, wxID_ANY, _("Choose..."));
    auto* fileSizer = new wxBoxSizer(wxHORIZONTAL);
    fileSizer->Add(TextCtrl_Piano_File, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(8));
    fileSizer->Add(Button_Piano_File, 0, wxALIGN_CENTER_VERTICAL);
    _fileRow->SetSizer(fileSizer);

    Choice_Piano_MIDITrack_APPLYLAST = new wxChoice(page, wxID_ANY);
    _startRow = CreateSliderRow(page, 0, -1000, 1000, "0.00", Slider_Piano_MIDI_Start, TextCtrl_Piano_MIDI_Start);
    _speedRow = CreateSliderRow(page, 100, 1, 200, "100", Slider_Piano_MIDI_Speed, TextCtrl_Piano_MIDI_Speed);
    TextCtrl_Piano_MIDI_Speed->SetToolTip(_("100 keeps the timing of the file. 200 makes it take twice as long."));
    Slider_Piano_MIDI_Speed->SetToolTip(TextCtrl_Piano_MIDI_Speed->GetToolTipText());
    _message = TimingDialogLayout::NewMessage(page);

    PreferencesLayout layout(page);
    TimingDialogLayout::AddGrowingRow(layout, _("Track name"), TextCtrl_TimingName);
    TimingDialogLayout::AddGrowingRow(layout, _("Notes from"), Choice_Piano_Notes_Source);
    layout.AddWide(_sourceHelp);
    TimingDialogLayout::AddGrowingRow(layout, _("File"), _fileRow);
    TimingDialogLayout::AddGrowingRow(layout, _("Track in the file"), Choice_Piano_MIDITrack_APPLYLAST);
    TimingDialogLayout::AddGrowingRow(layout, _("Move start (seconds)"), _startRow);
    TimingDialogLayout::AddGrowingRow(layout, _("Length (%)"), _speedRow);
    layout.AddWide(_message);
    layout.Finish();
    ButtonOk = TimingDialogLayout::AddButtons(this, page, _("Import"));

    TextCtrl_TimingName->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { ValidateWindow(); });
    Choice_Piano_Notes_Source->Bind(wxEVT_CHOICE, &NoteImportDialog::OnChoice_Piano_Notes_SourceSelect, this);
    TextCtrl_Piano_File->Bind(wxEVT_TEXT, &NoteImportDialog::OnTextCtrl_Piano_FileText, this);
    Button_Piano_File->Bind(wxEVT_BUTTON, &NoteImportDialog::OnButton_Piano_FileClick, this);
    Slider_Piano_MIDI_Start->Bind(wxEVT_SLIDER, &NoteImportDialog::OnSlider_Piano_MIDI_StartCmdSliderUpdated, this);
    TextCtrl_Piano_MIDI_Start->Bind(wxEVT_TEXT, &NoteImportDialog::OnTextCtrl_Piano_MIDI_StartText, this);
    Slider_Piano_MIDI_Speed->Bind(wxEVT_SLIDER, &NoteImportDialog::OnSlider_Piano_MIDI_SpeedCmdSliderUpdated, this);
    TextCtrl_Piano_MIDI_Speed->Bind(wxEVT_TEXT, &NoteImportDialog::OnTextCtrl_Piano_MIDI_SpeedText, this);

    ShowSource();
    CentreOnParent();
    TextCtrl_TimingName->SetFocus();
}

NoteImportDialog::~NoteImportDialog()
{
}

wxPanel* NoteImportDialog::CreateSliderRow(wxWindow* page, int value, int min, int max, const wxString& valueText, wxSlider*& slider, wxTextCtrl*& text)
{
    auto* panel = new wxPanel(page);
    slider = new wxSlider(panel, wxID_ANY, value, min, max, wxDefaultPosition, FromDIP(wxSize(180, -1)));
    text = new wxTextCtrl(panel, wxID_ANY, valueText);
    text->SetMinSize(text->GetSizeFromTextSize(text->GetTextExtent("-10.000").x));
    auto* sizer = new wxBoxSizer(wxHORIZONTAL);
    sizer->Add(slider, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(8));
    sizer->Add(text, 0, wxALIGN_CENTER_VERTICAL);
    panel->SetSizer(sizer);
    return panel;
}

// Shows what belongs to the chosen source and reads the file as that kind.
void NoteImportDialog::ShowSource()
{
    const wxString notes = Choice_Piano_Notes_Source->GetStringSelection();
    wxString help;
    if (notes == AUDACITY) {
        help = _("A label file exported from Audacity. Each line has the start and end in seconds and the MIDI note number, with a tab between them.");
    } else if (notes == MUSIC_XML) {
        help = _("Sheet music saved by a notation program, usually as .musicxml or .mxl.");
    } else if (notes == MIDI) {
        help = _("The notes that a keyboard or music program recorded, usually in a .mid file.");
    } else if (notes == POLYPHONIC) {
        help = _("Finds the notes in the music of this sequence. It takes a while and is known to be unstable: save your work first, because xLights can crash.");
    }
    TimingDialogLayout::SetWrappedText(_sourceHelp, help, HELP_WIDTH);

    const bool hasParts = notes == MUSIC_XML || notes == MIDI;
    TimingDialogLayout::ShowRow(_fileRow, notes != POLYPHONIC);
    TimingDialogLayout::ShowRow(Choice_Piano_MIDITrack_APPLYLAST, hasParts);
    TimingDialogLayout::ShowRow(_startRow, hasParts);
    TimingDialogLayout::ShowRow(_speedRow, hasParts);
    GetSizer()->SetSizeHints(this);

    ReadFile();
}

void NoteImportDialog::OnChoice_Piano_Notes_SourceSelect(wxCommandEvent& event)
{
    ShowSource();
}

std::vector<float> NoteImportDialog::Parse(wxString& l)
{
    std::vector<float> res;
    wxString s = l;
    while (s.Len() != 0)
    {
        int end = s.First('\t');
        if (end > 0)
        {
            res.push_back(wxAtof(s.SubString(0, end - 1)));
            s = s.Right(s.Len() - end - 1);
        }
        else
        {
            res.push_back(wxAtof(s));
            s = "";
        }
    }

    return res;
}

bool NoteImportDialog::IsTimingUnique(wxString name) const
{
    int num_elements = _sequenceElements.GetElementCount();
    for (int i = 0; i < num_elements; ++i)
    {
        Element* element = _sequenceElements.GetElement(i);
        if (element->GetType() == ElementType::ELEMENT_TYPE_TIMING)
        {
            if (element->GetName() == name)
            {
                return false;
            }
        }
    }

    return true;
}

bool NoteImportDialog::MIDITrackContainsNotes(int track, smf::MidiFile* midifile) const
{
    for (int i = 0; i < midifile->getNumEvents(track); i++)
    {
        smf::MidiEvent e = midifile->getEvent(track, i);
        if (e.isNote())
        {
            return true;
        }
    }

    return false;
}

// This is slow, so it only runs when the file or the source changes.
void NoteImportDialog::ReadFile()
{
    const wxString notes = Choice_Piano_Notes_Source->GetStringSelection();
    const wxString file = TextCtrl_Piano_File->GetValue();
    TextCtrl_Piano_File->SetToolTip(file);
    _fileProblem.clear();
    Choice_Piano_MIDITrack_APPLYLAST->Disable();

    if (notes == POLYPHONIC || file.empty()) {
        // no file to read
    } else if (!FileExists(file)) {
        _fileProblem = _("This file does not exist.");
    } else if (notes == AUDACITY) {
        ReadAudacityFile(file);
    } else if (notes == MUSIC_XML) {
        ReadMusicXMLFile(file);
    } else if (notes == MIDI) {
        ReadMIDIFile(file);
    }
    ValidateWindow();
}

void NoteImportDialog::ReadAudacityFile(const wxString& file)
{
    wxTextFile f(file);
    if (f.Open()) {
        wxString l;
        for (size_t i = 0; i < f.GetLineCount() && l.empty(); i++) {
            l = f[i];
        }
        if (Parse(l).size() != 3) {
            _fileProblem = _("This is not an Audacity label file with the note numbers.");
        }
    }
}

void NoteImportDialog::ReadMIDIFile(const wxString& file)
{
    smf::MidiFile midifile;
    if (midifile.read(file.ToStdString()) == 0) {
        _fileProblem = _("This is not a MIDI file.");
        return;
    }
    std::list<std::string> tracks;
    for (int i = 1; i <= midifile.getNumTracks(); i++) {
        if (MIDITrackContainsNotes(i - 1, &midifile)) {
            tracks.push_back(std::to_string(i));
        }
    }
    ShowParts(tracks);
}

void NoteImportDialog::ReadMusicXMLFile(const wxString& file)
{
    MusicXML musicxml(file.ToStdString());
    if (!musicxml.IsOk()) {
        _fileProblem = _("This is not a MusicXML file.");
        return;
    }
    ShowParts(musicxml.GetTracks());
}

void NoteImportDialog::ShowParts(const std::list<std::string>& parts)
{
    const wxString selection = Choice_Piano_MIDITrack_APPLYLAST->GetStringSelection();
    Choice_Piano_MIDITrack_APPLYLAST->Clear();
    Choice_Piano_MIDITrack_APPLYLAST->Append("All");
    for (const auto& part : parts) {
        Choice_Piano_MIDITrack_APPLYLAST->Append(part);
    }
    if (!Choice_Piano_MIDITrack_APPLYLAST->SetStringSelection(selection)) {
        Choice_Piano_MIDITrack_APPLYLAST->Select(0);
    }
    Choice_Piano_MIDITrack_APPLYLAST->Enable();
}

void NoteImportDialog::ValidateWindow()
{
    const wxString name = TextCtrl_TimingName->GetValue();
    const bool needsFile = Choice_Piano_Notes_Source->GetStringSelection() != POLYPHONIC;

    wxString problem;
    bool ok = false;
    if (name.empty()) {
        problem = _("Type a name for the timing track.");
    } else if (!IsTimingUnique(name)) {
        problem = _("There already is a timing track with this name.");
    } else if (!_fileProblem.empty()) {
        problem = _fileProblem;
    } else {
        // an empty file box is no mistake yet
        ok = !needsFile || !TextCtrl_Piano_File->GetValue().empty();
    }
    _message->SetLabelText(problem.empty() ? wxString(" ") : problem);
    ButtonOk->Enable(ok);
}

void NoteImportDialog::OnButton_Piano_FileClick(wxCommandEvent& event)
{
    const wxString notes = Choice_Piano_Notes_Source->GetStringSelection();
    wxString title = _("Choose an Audacity Label File");
    wxString wildcard = "Text Files|*.txt|All Files|*.*";
    if (notes == MIDI) {
        title = _("Choose a MIDI File");
        wildcard = "MIDI Files|*.mid;*.midi|All Files|*.*";
    } else if (notes == MUSIC_XML) {
        title = _("Choose a MusicXML File");
        wildcard = "MusicXML Files|*.mxl;*.musicxml;*.xml|All Files|*.*";
    }
    wxFileDialog dialog(this, title, wxFileName(TextCtrl_Piano_File->GetValue()).GetPath(), wxEmptyString, wildcard, wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dialog.ShowModal() == wxID_OK) {
        TextCtrl_Piano_File->SetValue(dialog.GetPath());
        TextCtrl_Piano_File->SetInsertionPointEnd();
    }
}

void NoteImportDialog::OnTextCtrl_Piano_FileText(wxCommandEvent& event)
{
    ReadFile();
}

void NoteImportDialog::OnSlider_Piano_MIDI_SpeedCmdSliderUpdated(wxCommandEvent& event)
{
    int value = Slider_Piano_MIDI_Speed->GetValue();
    wxString val = wxString::Format("%d", value);
    TextCtrl_Piano_MIDI_Speed->ChangeValue(val);
}

void NoteImportDialog::OnTextCtrl_Piano_MIDI_SpeedText(wxCommandEvent& event)
{
    int value = wxAtoi(TextCtrl_Piano_MIDI_Speed->GetValue());

    if (value > 200)
    {
        value = 200;
        wxString val_str;
        val_str << value;
        TextCtrl_Piano_MIDI_Speed->ChangeValue(val_str);
    }
    else if (value < 1)
    {
        value = 1;
        wxString val_str;
        val_str << value;
        TextCtrl_Piano_MIDI_Speed->ChangeValue(val_str);
    }
    Slider_Piano_MIDI_Speed->SetValue(value);
}

void NoteImportDialog::OnSlider_Piano_MIDI_StartCmdSliderUpdated(wxCommandEvent& event)
{
    double value = Slider_Piano_MIDI_Start->GetValue();
    value /= 100;

    wxString val = wxString::Format("%.2f", value);
    TextCtrl_Piano_MIDI_Start->ChangeValue(val);
}

void NoteImportDialog::OnTextCtrl_Piano_MIDI_StartText(wxCommandEvent& event)
{
    // 0-2000 - -10.00->10.00 seconds

    double value = wxAtof(TextCtrl_Piano_MIDI_Start->GetValue());

    if (value > 10.00)
    {
        value = 10.00;
        wxString val_str;
        val_str << value;
        TextCtrl_Piano_MIDI_Start->ChangeValue(val_str);
    }
    else if (value < -10.00)
    {
        value = -10.00;
        wxString val_str;
        val_str << value;
        TextCtrl_Piano_MIDI_Start->ChangeValue(val_str);
    }

    value *= 100.0;
    Slider_Piano_MIDI_Start->SetValue(value);
}
