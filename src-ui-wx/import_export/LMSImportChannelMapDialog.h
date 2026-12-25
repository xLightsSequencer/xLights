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
#include <vector>
#include "Color.h"

#include <wx/dialog.h>
#include <wx/filename.h>
#include <wx/grid.h>

class SequenceElements;
class xLightsFrame;
class Model;
class wxButton;
class wxCheckBox;
class wxChoice;

class LMSImportChannelMapDialog: public wxDialog
{
    wxFileName _filename;
        bool _dirty;
    public:

        LMSImportChannelMapDialog(wxWindow* parent, const wxFileName &filename);
        virtual ~LMSImportChannelMapDialog();

        void Init(bool allModels = false);

        wxButton* AddModelButton;
        wxButton* Button_Ok;
        wxCheckBox* MapByStrand;
        wxChoice* ModelsChoice;
        wxGrid* ChannelMapGrid;

        SequenceElements *mSequenceElements;
        xLightsFrame * xlights;
    
        std::vector<std::string> channelNames;
        std::map<std::string, xlColor> channelColors;
        std::vector<std::string> ccrNames;
        std::vector<std::string> modelNames;
    private:
        bool allowAddModels;
        void UpdateAddButton();
        void SetupByNode();
        void SetupByStrand();
        void AddModel(Model &cls);

        void OnMapByStrandClick(wxCommandEvent& event);
        void OnAddModelButtonClick(wxCommandEvent& event);
        void OnChannelMapGridCellChange(wxGridEvent& event);
        void OnChannelMapGridCellLeftDClick(wxGridEvent& event);
        void OnChannelMapGridEditorShown(wxGridEvent& event);
        void OnChannelMapGridEditorHidden(wxGridEvent& event);
        void LoadMapping(wxCommandEvent& event);
        void SaveMapping(wxCommandEvent& event);
        void OnButton_OkClick(wxCommandEvent& event);
        void OnButton_CancelClick(wxCommandEvent& event);
};
