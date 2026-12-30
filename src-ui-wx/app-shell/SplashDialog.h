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

//(*Headers(SplashDialog)
#include <wx/dialog.h>
//*)

#include <wx/bmpbndl.h>

class wxGraphicsContext;

class SplashDialog: public wxDialog
{
	public:

		SplashDialog(wxWindow* parent,wxWindowID id=wxID_ANY,const wxPoint& pos=wxDefaultPosition,const wxSize& size=wxDefaultSize);
		virtual ~SplashDialog();

        bool Show(bool show = true) override;

        // Names the current startup phase and lights that share of the logo's bulbs.
        // Shows the splash again if it was hidden.
        void SetStatus(const wxString& status, int percent);

		//(*Declarations(SplashDialog)
		//*)

	protected:

		//(*Identifiers(SplashDialog)
		//*)

	private:

		//(*Handlers(SplashDialog)
		void OnPaint(wxPaintEvent& event);
		//*)

		DECLARE_EVENT_TABLE()

        void DrawBulbs(wxGraphicsContext& gc, double dip, const wxColour& background, double unlitFade) const;

        bool _dark = true;
        bool _awaitingFirstPaint = false;
        wxBitmapBundle _logo;
        wxString _status;
        int _percent = 5;
};
