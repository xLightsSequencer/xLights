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

#include <wx/dialog.h>
#include <wx/grid.h>

class RemapDMXChannelsDialog: public wxDialog
{
	public:

		RemapDMXChannelsDialog(wxWindow* parent, wxWindowID id = wxID_ANY, const wxPoint& pos = wxDefaultPosition, const wxSize& size = wxDefaultSize);
		virtual ~RemapDMXChannelsDialog();

		wxGrid* Grid1 = nullptr;

		bool DoMapping(int idx);
		double GetChanScale(int idx);
		int GetChanOffset(int idx);
		int GetToChannel(int idx);
        std::string GetChanInvert(int idx);

	private:

		enum DMXMappingColumns { From, To, Scale, Offset, Invert };

		void OnButton_SaveMappingClick(wxCommandEvent& event);
		void OnButton_LoadMappingClick(wxCommandEvent& event);

		void ResetMappings();
		bool IsValidRemapping(const wxString& value);
};
