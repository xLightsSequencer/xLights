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
#include <wx/panel.h>
#include <wx/slider.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

class NoteRangeDialog: public wxDialog
{
    int& _lowNote;
    int& _highNote;
    void UpdateNotes();

	public:

		NoteRangeDialog(wxWindow* parent, int&lowNote, int&highNote, wxWindowID id=wxID_ANY,const wxPoint& pos=wxDefaultPosition,const wxSize& size=wxDefaultSize);
		virtual ~NoteRangeDialog();

		wxButton* Button_Ok;
		wxSlider* Slider_High;
		wxSlider* Slider_Low;
		wxStaticText* StaticText_HighHz;
		wxStaticText* StaticText_LowHz;
		wxTextCtrl* TextCtrl_High;
		wxTextCtrl* TextCtrl_Low;

	private:

		wxStaticText* _message;

		wxPanel* CreateNoteControls(wxWindow* page, int note, wxSlider*& slider, wxTextCtrl*& text, wxStaticText*& frequency);
		void OnSlider_LowCmdScroll(wxCommandEvent& event);
		void OnSlider_HighCmdScroll(wxCommandEvent& event);
		void OnTextCtrl_HighText(wxCommandEvent& event);
		void OnTextCtrl_LowText(wxCommandEvent& event);
		void OnButton_OkClick(wxCommandEvent& event);
};
