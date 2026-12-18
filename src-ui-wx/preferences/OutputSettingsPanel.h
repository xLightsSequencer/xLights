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

//(*Headers(OutputSettingsPanel)
#include <wx/panel.h>
class wxButton;
class wxCheckBox;
class wxChoice;
class wxGridBagSizer;
class wxStaticText;
class wxTextCtrl;
//*)

class xLightsFrame;
class OutputSettingsPanel: public wxPanel
{
	public:

		OutputSettingsPanel(wxWindow* parent, xLightsFrame *f, wxWindowID id=wxID_ANY,const wxPoint& pos=wxDefaultPosition,const wxSize& size=wxDefaultSize);
		virtual ~OutputSettingsPanel();

		//(*Declarations(OutputSettingsPanel)
		wxButton* ApplyBrightnessButton;
		wxCheckBox* FrameSyncCheckBox;
		wxChoice* DuplicateSuppressChoice;
		wxChoice* ForceLocalIPChoice;
		wxChoice* NetworkAccessChoice;
		wxChoice* ApprovalChoice;
		wxChoice* xFadexScheduleChoice;
		wxStaticText* StaticText1;
		wxTextCtrl* DefaultMaxBrightnessText;
		//*)

        virtual bool TransferDataFromWindow() override;
        wxCheckBox* EnableSFXOutputCheckBox = nullptr;
        virtual bool TransferDataToWindow() override;

	protected:

		//(*Identifiers(OutputSettingsPanel)
		static const long ID_CHECKBOX1;
		static const long ID_STATICTEXT1;
		static const long ID_CHOICE1;
		static const long ID_CHOICE2;
		static const long ID_CHOICE3;
		static const long ID_CHOICE4;
		static const long ID_CHOICE5;
		static const long ID_TEXTCTRL1;
		static const long ID_BUTTON1;
		//*)

	private:
        xLightsFrame *frame;

		//(*Handlers(OutputSettingsPanel)
		void OnFrameSyncCheckBoxClick(wxCommandEvent& event);
		void OnForceLocalIPChoiceSelect(wxCommandEvent& event);
		void OnDuplicateSuppressChoiceSelect(wxCommandEvent& event);
		void OnxFadexScheduleChoiceSelect(wxCommandEvent& event);
		void OnApprovalChoiceSelect(wxCommandEvent& event);
		void OnNetworkAccessChoiceSelect(wxCommandEvent& event);
		void OnDefaultMaxBrightnessText(wxCommandEvent& event);
		void OnApplyBrightnessButtonClick(wxCommandEvent& event);
		//*)

		DECLARE_EVENT_TABLE()
};
