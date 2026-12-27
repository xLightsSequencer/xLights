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

#include <vector>

class wxButton;
class wxListCtrl;
class wxListEvent;
class wxStaticText;
class xLightsFrame;

class ShowFolderSearchDialog: public wxDialog
{
    xLightsFrame* _xLights = nullptr;
    wxString _selectedFolder;

public:
    ShowFolderSearchDialog(xLightsFrame* parent);
    virtual ~ShowFolderSearchDialog();

    wxButton* ButtonOpen = nullptr;
    wxButton* ButtonPermanent = nullptr;
    wxButton* ButtonTemp = nullptr;
    wxListCtrl* ListCtrl_Folders = nullptr;
    wxStaticText* StaticText_Info = nullptr;

private:
    void ValidateWindow();
    struct LogFolder {
        wxString path;
        int dirFlags;
    };
    std::vector<LogFolder> FindLogFolders() const;
    wxArrayString FindLogFiles(std::vector<LogFolder> const& folders) const;
    void FindShowFolders(wxArrayString const& logs);

    void OnListCtrl_FoldersItemSelect(wxListEvent& event);
    void OnButtonTempClick(wxCommandEvent& event);
    void OnButtonPermanentClick(wxCommandEvent& event);
    void OnButtonOpenClick(wxCommandEvent& event);
};
