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

#include <string>

class wxButton;
class wxListBox;

class SeqExportDialog: public wxDialog
{
    std::string _model;
    std::string _filename;
    void ValidateWindow();
    wxString GetWildcardForFormat() const;
    wxString GetDefaultName() const;
    bool PromptForFilename();

public:

    SeqExportDialog(wxWindow* parent, const std::string& model);
    void ModelExportTypes(bool noVideo, bool isGroup = false);
    void SetExportType(bool selectedEffects, bool render);

    // The format string the user selected (e.g. "GIF Image, *.gif").
    wxString GetExportFormat() const;
    // The fully-resolved output path chosen via the Save As dialog. Empty until
    // the dialog returns wxID_OK.
    const std::string& GetExportFilename() const { return _filename; }

    wxButton* ButtonOk;
    wxListBox* ListBoxFormat;

private:

    void OnButtonOkClick(wxCommandEvent& event);
};
