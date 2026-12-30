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

#include <string>
#include <vector>

#include <wx/panel.h>
class wxCheckBox;
class wxChoice;

class xLightsFrame;
class OutputSettingsPanel: public wxPanel
{
	public:

		OutputSettingsPanel(wxWindow* parent, xLightsFrame *f, wxWindowID id=wxID_ANY,const wxPoint& pos=wxDefaultPosition,const wxSize& size=wxDefaultSize);
		virtual ~OutputSettingsPanel();

		wxCheckBox* FrameSyncCheckBox;
		wxChoice* DuplicateSuppressChoice;
		wxChoice* ForceLocalIPChoice;
		wxChoice* NetworkAccessChoice;
		wxChoice* ApprovalChoice;
		wxChoice* xFadexScheduleChoice;

        virtual bool TransferDataFromWindow() override;
        wxCheckBox* EnableSFXOutputCheckBox = nullptr;
        virtual bool TransferDataToWindow() override;

	protected:

		static const long ID_CHECKBOX1;
		static const long ID_CHOICE1;
		static const long ID_CHOICE2;
		static const long ID_CHOICE3;
		static const long ID_CHOICE4;
		static const long ID_CHOICE5;

	private:
        xLightsFrame *frame;
        std::vector<std::string> _forceLocalIPs; // the address for each ForceLocalIPChoice entry

        void LoadForceLocalIPs();
        void LabelAPIPorts();

		void OnFrameSyncCheckBoxClick(wxCommandEvent& event);
		void OnForceLocalIPChoiceSelect(wxCommandEvent& event);
		void OnDuplicateSuppressChoiceSelect(wxCommandEvent& event);
		void OnxFadexScheduleChoiceSelect(wxCommandEvent& event);
		void OnApprovalChoiceSelect(wxCommandEvent& event);
		void OnNetworkAccessChoiceSelect(wxCommandEvent& event);

		DECLARE_EVENT_TABLE()
};
