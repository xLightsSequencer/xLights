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

class wxBitmapBundle;

class AboutDialog: public wxDialog
{
public:

    // licenseUrl adds a link to the End User License Agreement when it is not empty.
    AboutDialog(wxWindow* parent, const wxString& title, const wxBitmapBundle& icon, const wxString& version, const wxString& legalText, const wxString& licenseUrl);
    virtual ~AboutDialog();
};
