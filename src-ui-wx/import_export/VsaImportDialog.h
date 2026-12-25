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
#include <vector>

class SequenceElements;
class xLightsFrame;
class VSAFile;
class EzGrid;
class wxButton;
class wxChoice;
class wxGridEvent;

class VsaImportDialog: public wxDialog
{
	public:

        explicit VsaImportDialog(wxWindow* parent);

        void Init(VSAFile* file, bool allModels);

        EzGrid* ChannelMapGrid;
        wxButton* Button_Ok;
        wxChoice* ChoiceSetModels;

        SequenceElements *mSequenceElements;
        xLightsFrame * xlights;
        std::vector<std::string> modelNames;

        std::vector<std::string> trackNames;
        std::vector<size_t> trackIndex;
        std::vector<std::string> selectedModels;
        std::vector<std::string> selectedChannels;
        std::vector<size_t> selectedLayers;

	private:
        bool allowAddModels;
        bool _dirty;
        VSAFile* _file;
        size_t _num_tracks;
        void UpdateChannels(int row, const wxString& match_channel = wxEmptyString);

        void LoadMapping(wxCommandEvent& event);
        void SaveMapping(wxCommandEvent& event);
        void OnButton_OkClick(wxCommandEvent& event);
        void OnButton_CancelClick(wxCommandEvent& event);
        void OnChoiceSetModelsSelect(wxCommandEvent& event);
        void OnChannelMapGridCellChange(wxGridEvent& event);
};
