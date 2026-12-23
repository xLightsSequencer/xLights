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

#include <wx/panel.h>

#include <vector>

class wxCheckBox;
class xLightsFrame;
class RandomEffectsSettingsPanel: public wxPanel
{
	public:

		RandomEffectsSettingsPanel(wxWindow* parent, xLightsFrame *f, wxWindowID id=wxID_ANY,const wxPoint& pos=wxDefaultPosition,const wxSize& size=wxDefaultSize);
		virtual ~RandomEffectsSettingsPanel();


        virtual bool TransferDataFromWindow() override;
        virtual bool TransferDataToWindow() override;

	protected:


	private:
        xLightsFrame* frame;
        std::vector<wxCheckBox*> _effectCheckBoxes;

		void OnEffectCheckBoxClick(wxCommandEvent& event);

		DECLARE_EVENT_TABLE()
};
