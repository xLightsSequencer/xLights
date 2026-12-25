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

#include <wx/arrstr.h>
#include <wx/dialog.h>

#include <vector>

class wxButton;
class wxCheckListBox;
class wxListBox;
class wxStaticText;
class wxTreeCtrl;

struct BController;
struct BModel;

class RestoreBackupDialog: public wxDialog
{
	public:

		RestoreBackupDialog(wxString const& showDir, wxString const& backupDir, wxWindow* parent);
		virtual ~RestoreBackupDialog();

		wxButton* ButtonRun;
		wxCheckListBox* CheckListBoxLayout;
		wxCheckListBox* CheckListBoxSequences;
		wxListBox* ListBoxBackups;
		wxStaticText* StaticTextBackUpFolder;
		wxTreeCtrl* TreeCtrlBackupLayout;

		wxString GetRestoreFolder() { return _restoreDir; }
		wxStringList GetRestoreFiles() { return _restoreFiles; }

	private:

		void OnButtonRunClick(wxCommandEvent& event);

        wxString _showDir;
        wxString _backupDir;
        wxString _restoreDir;
        wxStringList _restoreFiles;

        void ListBackupDir();
        void ShowSelectedBackup();
        void PopulateLayoutList(wxString const& folder);
        void PopulateLayoutDataBox(wxString const& folder);
        void PopulateSequenceList(wxString const& folder);
        [[nodiscard]] wxArrayString GetSeqList(wxString const& folder) const;
        [[nodiscard]] std::vector<BController> LoadNetworkFile(wxString const& folder) const;
        [[nodiscard]] std::vector<BModel> LoadRGBEffectsFile(wxString const& folder) const;

        void ValidateWindow();
};

