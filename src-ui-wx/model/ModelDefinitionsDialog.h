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
#include <wx/notebook.h>
#include <map>
#include <string>
#include <utility>
#include <vector>

class ModelFacesPanel;
class ModelStatesPanel;
class SubModelsPanel;
class ModelPreview;
class OutputManager;
class Model;

enum ModelDefinitionsTab {
    TAB_FACES     = 0,
    TAB_STATES    = 1,
    TAB_SUBMODELS = 2
};

class ModelDefinitionsDialog : public wxDialog
{
public:
    ModelDefinitionsDialog(wxWindow* parent, OutputManager* outputManager,
                           Model* model, int initialTab = TAB_FACES);
    virtual ~ModelDefinitionsDialog();

    bool IsDirty() const { return _isDirty; }
    [[nodiscard]] bool HasContentChanged() const { return _contentChanged; }
    // Call this after ShowModal(), also after Cancel. Renamed faces are followed in the sequence, and
    // everything that lists submodels is filled again when their names or order changed. All three
    // tabs can be edited, whichever of them the window was opened on.
    void UpdateShow() const;

private:
    void OnInit(wxInitDialogEvent& event);
    void OnNotebookPageChanged(wxBookCtrlEvent& event);
    void OnOK(wxCommandEvent&);
    void OnCancelButton(wxCommandEvent&);
    void OnClose(wxCloseEvent&);
    void ConfirmClose();
    void NotifyDirty();
    bool CommitAllChanges(); // false if a render could not be stopped, then nothing is saved
    // The names or the order of the submodels were changed and saved, or submodels were saved before
    // OK (e.g. Export SubModels To Other Models), which stays also after Cancel.
    bool GetReloadLayout() const;
    bool HasUnsavedChanges() const;
    bool FacesChanged() const;
    bool StatesChanged() const;
    bool SubModelsChanged() const;
    void LoadTab(int tab);
    void ActivateTab(int tab);
    std::map<std::string, std::map<std::string, std::string>> GetStateInfo() const;
    std::vector<std::string> GetSubModelNames() const;
    std::string GetSubModelRanges(const std::string& name) const;

    wxNotebook*      _notebook       = nullptr;
    // Null until their tab is opened.
    ModelFacesPanel* _facesPanel     = nullptr;
    ModelStatesPanel* _statesPanel   = nullptr;
    SubModelsPanel*  _subModelsPanel = nullptr;
    ModelPreview*    _modelPreview   = nullptr;

    OutputManager*   _outputManager     = nullptr;
    Model*           _model             = nullptr;
    bool             _isDirty           = false;
    bool             _contentChanged    = false;
    bool             _subModelsSaved    = false;
    bool             _subModelListChanged = false;
    bool             _oldOutputToLights = false;

    std::map<std::string, std::map<std::string, std::string>> _originalFaceInfo;
    std::map<std::string, std::map<std::string, std::string>> _originalStateInfo;
    std::vector<std::pair<std::string, std::string>> _renamedStates;

    DECLARE_EVENT_TABLE()
};
