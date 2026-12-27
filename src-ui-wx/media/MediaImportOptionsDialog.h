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

#include <map>

#include <wx/dialog.h>

#include "render/SequencePackage.h"

class wxDirPickerCtrl;

class MediaImportOptionsDialog: public wxDialog
{
public:
    MediaImportOptionsDialog(wxWindow* parent, SeqPkgImportOptions* importOptions);
    virtual ~MediaImportOptionsDialog();

private:
    void ShowFolders(SeqPkgImportOptions options);
    void OnButtonOKClick(wxCommandEvent& event);

    SeqPkgImportOptions* _importOptions;
    std::map<MediaTargetDir, wxDirPickerCtrl*> _folders;
};
