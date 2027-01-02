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
#include <wx/grid.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <string>
#include <vector>

class PhonemeDictionary;

class LyricUserDictDialog: public wxDialog
{
    void ValidateWindow();

	public:

		LyricUserDictDialog(PhonemeDictionary* dictionary, const wxString &showDirectory, wxWindow* parent,wxWindowID id=wxID_ANY,const wxPoint& pos=wxDefaultPosition,const wxSize& size=wxDefaultSize);
		virtual ~LyricUserDictDialog();

		wxButton* ButtonAddLyric;
		wxButton* ButtonDeleteRow;
		wxButton* ButtonLyricOK;
		wxGrid* GridUserLyricDict;
		wxTextCtrl* TextCtrlNewLyric;
		wxTextCtrl* TextCtrlOldLyric;

	private:

        PhonemeDictionary* m_dictionary;
        wxString m_showDirectory;
        wxArrayString m_removeList;
        std::string m_fileText;
        bool m_unreadable = false;
        bool m_saveFailed = false;
        wxStaticText* m_newPhonemes;
        wxStaticText* m_message;

        void LoadUserDictionary();
        bool WriteUserDictionary();
        void InsertRow(const wxString& text, std::vector<std::vector<std::string>> phonemeList) const;
        bool DoesGridContain(const wxString& text) const;
        bool IsValidPhoneme(const wxString& text) const;
        void ShowNewPhonemes(const wxString& phonemes);

		void OnButtonAddLyricClick(wxCommandEvent& event);
		void OnButtonDeleteRowClick(wxCommandEvent& event);
		void OnButtonLyricOKClick(wxCommandEvent& event);
		void OnTextCtrlOldLyricText(wxCommandEvent& event);
		void OnGridUserLyricDictCellSelect(wxGridEvent& event);
		void OnGridUserLyricDictCellChanged(wxGridEvent& event);
		void OnTextCtrlNewLyricText(wxCommandEvent& event);
		void OnGridUserLyricDictRangeSelected(wxGridRangeSelectEvent& event);
		void OnGridUserLyricDictSize(wxSizeEvent& event);
};
