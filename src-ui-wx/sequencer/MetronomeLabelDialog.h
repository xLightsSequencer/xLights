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

#include <wx/checkbox.h>
#include <wx/dialog.h>
#include <wx/spinctrl.h>
#include <wx/textctrl.h>

class MetronomeLabelDialog: public wxDialog
{
	public:

		MetronomeLabelDialog(int base_timing, wxWindow* parent,wxWindowID id=wxID_ANY,const wxPoint& pos=wxDefaultPosition,const wxSize& size=wxDefaultSize);
		virtual ~MetronomeLabelDialog();

		wxCheckBox* CheckBox_RandomTagsEnabled;
		wxCheckBox* CheckBox_RandomTiming;
		wxSpinCtrl* SpinCtrlRepeating;
		wxSpinCtrl* SpinCtrlTiming;
		wxSpinCtrl* SpinCtrl_MinTiming;
		wxTextCtrl* TextCtrl_TextLabels;

		[[nodiscard]] int GetTiming() const { return SpinCtrlTiming->GetValue(); }
		[[nodiscard]] int GetTagCount() const { return SpinCtrlRepeating->GetValue(); }
        [[nodiscard]] int GetMinRandomTiming() const { return CheckBox_RandomTiming->IsChecked() ? SpinCtrl_MinTiming->GetValue() : -1; }
        [[nodiscard]] bool IsRandomTags() const { return CheckBox_RandomTagsEnabled->IsChecked(); }
        [[nodiscard]] bool IsRandomTiming() const { return CheckBox_RandomTiming->IsChecked(); }
		[[nodiscard]] wxString GetTextLabels() const { return TextCtrl_TextLabels->GetValue(); }

	private:

		void OnCheckBox_RandomTimingClick(wxCommandEvent& event);
		void OnSpinCtrlTimingChange(wxSpinEvent& event);
		void OnTextLabelsChange(wxCommandEvent& event);
};
