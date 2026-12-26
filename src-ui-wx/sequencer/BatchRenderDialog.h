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
#include <wx/progdlg.h>
#include <wx/treelist.h>

#include <set>
#include <string>

class wxButton;
class wxCheckBox;
class wxChoice;
class wxStaticText;
class OutputManager;

class SeqScanProgress;

class BatchRenderDialog : public wxDialog
{
public:
    BatchRenderDialog(wxWindow* parent, OutputManager* outputManager);

    [[nodiscard]] bool Prepare(const wxString& dir);
    [[nodiscard]] wxArrayString GetFileList() const;

    wxButton* Button_Ok;
    wxCheckBox* CheckBox_ForceHighDefinition;
    wxCheckBox* CheckBox_ValidateAssets;

private:
    static const long ID_MNU_SELECTALL;
    static const long ID_MNU_SELECTNONE;
    static const long ID_MNU_SELECTHIGH;
    static const long ID_MNU_DESELECTHIGH;
    static const long ID_MNU_SELECTFPP;
    static const long ID_MNU_SELECTFOLDER;

    void OnInit(wxInitDialogEvent& event);
    void OnButton_OkClick(wxCommandEvent& event);
    void OnButton_CancelClick(wxCommandEvent& event);
    void SequenceListPopup(wxTreeListEvent& event);
    void OnPopupCommand(wxCommandEvent& event);

    void GetSeqList(const wxString& folder, SeqScanProgress* prgs = nullptr);
    void FillFolderList();
    void RememberTicks();
    void FillSequenceList();
    [[nodiscard]] bool isFileInFolder(const wxString& file) const;
    void DisplayDateModified(std::string const& fileName, wxTreeListItem& index) const;
    void DisplayDateRendered(std::string const& fileName, wxTreeListItem& item) const;
    void SelectFromFPPPlayList();
    uint32_t UpdateCount();
    void ValidateWindow();
    void SaveSettings(const wxArrayString& ticked);

    wxChoice* FolderChoice;
    wxTreeListCtrl* CheckListBox_Sequences;
    wxStaticText* StaticText_Selected;

    wxArrayString allFiles;
    std::set<wxString> _ticked; // also in the folders not shown
    wxString showDirectory;
    wxString m_contextMenuFolder;
    OutputManager* m_outputManager;

    DECLARE_EVENT_TABLE()
};
