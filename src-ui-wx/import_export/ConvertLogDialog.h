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

class wxTextCtrl;

class ConvertLogDialog : public wxDialog {
    wxString msgBuffer;

public:
    explicit ConvertLogDialog(wxWindow* parent);

    void ShowBesideParent();
    void Done();
    void AppendConvertStatus(const wxString& msg, bool flushBuffer = true);

    wxTextCtrl* TextCtrlLog;
};
