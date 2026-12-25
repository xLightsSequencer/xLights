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

#include <list>
#include <string>
#include <vector>

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/dialog.h>
#include <wx/panel.h>
#include <wx/slider.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

namespace smf { class MidiFile; }
class SequenceElements;

class NoteImportDialog: public wxDialog
{
    SequenceElements& _sequenceElements;

    bool IsTimingUnique(wxString name) const;
    void ValidateWindow();
    void ShowSource();
    void ReadFile();
    void ReadAudacityFile(const wxString& file);
    void ReadMIDIFile(const wxString& file);
    void ReadMusicXMLFile(const wxString& file);
    void ShowParts(const std::list<std::string>& parts);
    bool MIDITrackContainsNotes(int track, smf::MidiFile* midifile) const;

	public:

    static std::vector<float> Parse(wxString& l);
        NoteImportDialog(wxWindow* parent, SequenceElements& sequenceElements, bool mediaPresent, wxWindowID id=wxID_ANY,const wxPoint& pos=wxDefaultPosition,const wxSize& size=wxDefaultSize);
		virtual ~NoteImportDialog();

		wxButton* ButtonOk;
		wxButton* Button_Piano_File;
		wxChoice* Choice_Piano_MIDITrack_APPLYLAST;
		wxChoice* Choice_Piano_Notes_Source;
		wxSlider* Slider_Piano_MIDI_Speed;
		wxSlider* Slider_Piano_MIDI_Start;
		wxTextCtrl* TextCtrl_Piano_File;
		wxTextCtrl* TextCtrl_Piano_MIDI_Speed;
		wxTextCtrl* TextCtrl_Piano_MIDI_Start;
		wxTextCtrl* TextCtrl_TimingName;

	private:

		wxStaticText* _sourceHelp;
		wxStaticText* _message;
		wxPanel* _fileRow;
		wxPanel* _startRow;
		wxPanel* _speedRow;
		wxString _fileProblem;

		wxPanel* CreateSliderRow(wxWindow* page, int value, int min, int max, const wxString& valueText, wxSlider*& slider, wxTextCtrl*& text);
		void OnChoice_Piano_Notes_SourceSelect(wxCommandEvent& event);
		void OnButton_Piano_FileClick(wxCommandEvent& event);
		void OnTextCtrl_Piano_FileText(wxCommandEvent& event);
		void OnSlider_Piano_MIDI_SpeedCmdSliderUpdated(wxCommandEvent& event);
		void OnTextCtrl_Piano_MIDI_SpeedText(wxCommandEvent& event);
		void OnSlider_Piano_MIDI_StartCmdSliderUpdated(wxCommandEvent& event);
		void OnTextCtrl_Piano_MIDI_StartText(wxCommandEvent& event);
};
