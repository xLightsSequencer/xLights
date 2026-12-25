/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "ConvertLogDialog.h"

#include <algorithm>

#include <wx/display.h>
#include <wx/intl.h>
#include <wx/sizer.h>
#include <wx/textctrl.h>

ConvertLogDialog::ConvertLogDialog(wxWindow* parent) :
    wxDialog(parent, wxID_ANY, _("Conversion Log"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX) {
    const int gap = FromDIP(8);
    TextCtrlLog = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_MULTILINE | wxTE_READONLY);
    TextCtrlLog->SetMinSize(FromDIP(wxSize(300, 160)));

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(TextCtrlLog, 1, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, gap);
    sizer->Add(CreateStdDialogButtonSizer(wxCLOSE), 0, wxEXPAND | wxALL, gap);
    SetEscapeId(wxID_CLOSE);
    SetSizerAndFit(sizer);
    wxSize s = FromDIP(wxSize(600, 440));
    s.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(s);
}

void ConvertLogDialog::ShowBesideParent() {
    if (!IsShown()) {
        const wxRect parent = GetParent()->GetRect();
        const wxRect screen = wxDisplay(GetParent()).GetClientArea();
        const wxSize size = GetSize();
        Move(std::max(screen.x, std::min(parent.x + parent.width, screen.x + screen.width - size.x)),
             std::max(screen.y, std::min(parent.y, screen.y + screen.height - size.y)));
        Show();
    }
}

void ConvertLogDialog::AppendConvertStatus(const wxString& msg, bool flushBuffer) {
    if (flushBuffer && !msgBuffer.IsEmpty()) {
        msgBuffer.append(msg);
        TextCtrlLog->AppendText(msgBuffer);
        msgBuffer.Clear();
    }
    else if (flushBuffer) {
        TextCtrlLog->AppendText(msg);
    }
    else {
        msgBuffer.append(msg);
        if (msgBuffer.size() > 10000) {
            TextCtrlLog->AppendText(msgBuffer);
            msgBuffer.Clear();
        }
    }
}

void ConvertLogDialog::Done() {
    AppendConvertStatus("\nDone.\n");
}
