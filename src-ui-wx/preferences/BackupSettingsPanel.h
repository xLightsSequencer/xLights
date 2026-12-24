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
class wxCheckBox;
class wxChoice;
class wxDirPickerCtrl;

#include <wx/filepicker.h>

class xLightsFrame;

class BackupSettingsPanel: public wxPanel
{
	bool ValidateWindow();

	public:

        BackupSettingsPanel(wxWindow* parent, xLightsFrame *frame, wxWindowID id=wxID_ANY);
		virtual ~BackupSettingsPanel();

		wxCheckBox* BackupOnLaunchCheckBox;
		wxCheckBox* BackupOnSaveCheckBox;
		wxCheckBox* BackupSubfoldersCheckBox;
		wxCheckBox* CheckBox_Backup;
		wxChoice* PurgeIntervalChoice;
		wxDirPickerCtrl* DirPickerCtrl_AltBackup;
		wxDirPickerCtrl* DirPickerCtrl_Backup;

        virtual bool TransferDataFromWindow() override;
        virtual bool TransferDataToWindow() override;

	protected:

		static const long ID_CHECKBOX1;
		static const long ID_CHECKBOX2;
		static const long ID_CHECKBOX3;
		static const long ID_CHOICE1;
		static const long ID_CHECKBOX4;
		static const long ID_DIRPICKERCTRL1;
		static const long ID_DIRPICKERCTRL2;

	private:
        xLightsFrame *frame;
    
		void OnBackupOnSaveCheckBoxClick(wxCommandEvent& event);
		void OnBackupOnLaunchCheckBoxClick(wxCommandEvent& event);
		void OnBackupSubfoldersCheckBoxClick(wxCommandEvent& event);
		void OnPurgeIntervalChoiceSelect(wxCommandEvent& event);
		void OnCheckBox_BackupClick(wxCommandEvent& event);
		void OnCheckBox_AltBackupClick(wxCommandEvent& event);
		void OnDirPickerCtrl_BackupDirChanged(wxFileDirPickerEvent& event);
		void OnDirPickerCtrl_AltBackupDirChanged(wxFileDirPickerEvent& event);

		DECLARE_EVENT_TABLE()
};
