/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "ModelDefinitionsDialog.h"
#include "ModelEditorLayout.h"
#include "effects/FacesEffect.h"
#include "ModelFacesPanel.h"
#include "ModelStatesPanel.h"
#include "SubModelsPanel.h"
#include "layout/ModelPreview.h"
#include "models/Model.h"
#include "outputs/OutputManager.h"
#include <wx/button.h>
#include <wx/intl.h> // _() - don't rely on a transitive include
#include <wx/sizer.h>
#include <wx/splitter.h>
#include <wx/msgdlg.h>
#include <algorithm>
#include "shared/utils/wxUtilities.h"
#include "utils/ModelEditorHelpers.h"
#include "render/SequenceElements.h"
#include "../xLightsApp.h"
#include "../xLightsMain.h"

BEGIN_EVENT_TABLE(ModelDefinitionsDialog, wxDialog)
    EVT_INIT_DIALOG(                ModelDefinitionsDialog::OnInit)
    EVT_NOTEBOOK_PAGE_CHANGED(wxID_ANY, ModelDefinitionsDialog::OnNotebookPageChanged)
    EVT_BUTTON(wxID_OK,     ModelDefinitionsDialog::OnOK)
    EVT_BUTTON(wxID_CANCEL, ModelDefinitionsDialog::OnCancelButton)
    EVT_CLOSE(              ModelDefinitionsDialog::OnClose)
END_EVENT_TABLE()

ModelDefinitionsDialog::ModelDefinitionsDialog(wxWindow* parent, OutputManager* outputManager,
                                               Model* model, int initialTab)
    // Name the model in the title - with three tabs and a preview it was
    // otherwise impossible to tell which model was being edited.
    : wxDialog(parent, wxID_ANY,
               model != nullptr
                   ? wxString::Format(_("Model Definitions - %s"), wxString::FromUTF8(model->GetName()))
                   : wxString(_("Model Definitions")),
               wxDefaultPosition, wxDefaultSize,
               wxCAPTION | wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX),
      _outputManager(outputManager),
      _model(model)
{
    auto* outerSizer = new wxBoxSizer(wxVERTICAL);

    auto* splitter = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                          wxSP_3D | wxSP_LIVE_UPDATE);
    splitter->SetSashGravity(0.6);

    // Left: notebook with three tabs
    _notebook = new wxNotebook(splitter, wxID_ANY);

    _facesPanel = new ModelFacesPanel(_notebook, outputManager);
    _statesPanel = new ModelStatesPanel(_notebook, outputManager);
    _subModelsPanel = new SubModelsPanel(_notebook, outputManager);

    _notebook->AddPage(_facesPanel,     "Faces",     false);
    _notebook->AddPage(_statesPanel,    "States",    false);
    _notebook->AddPage(_subModelsPanel, "SubModels", false);

    // Right: preview panel
    auto* previewPanel = new wxPanel(splitter, wxID_ANY);
    auto* previewSizer = new wxFlexGridSizer(1, 1, 0, 0);
    previewSizer->AddGrowableCol(0);
    previewSizer->AddGrowableRow(0);

    _modelPreview = new ModelPreview(previewPanel);
    _modelPreview->SetMinSize(FromDIP(wxSize(150, 150)));
    _modelPreview->SetSupportsPencil(true);
    previewSizer->Add(_modelPreview, 1, wxALL | wxEXPAND, 0);
    previewPanel->SetSizer(previewSizer);

    splitter->SplitVertically(_notebook, previewPanel);
    outerSizer->Add(splitter, 1, wxALL | wxEXPAND, 0);

    outerSizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxALL | wxEXPAND, FromDIP(10));

    SetSizer(outerSizer);
    outerSizer->Fit(this);
    outerSizer->SetSizeHints(this);
    // The pages want more room than a small screen has; there the pages are cut, not the buttons.
    wxSize minSize = GetMinSize();
    minSize.DecTo(FromDIP(wxSize(760, 500)));
    SetMinSize(minSize);
    Center();

    // Wire shared preview and dirty-state callbacks to all panels
    _facesPanel->SetModelPreview(_modelPreview);
    _statesPanel->SetModelPreview(_modelPreview);
    _subModelsPanel->SetModelPreview(_modelPreview);

    _facesPanel->SetChangeCallback([this]{ NotifyDirty(); });
    _statesPanel->SetChangeCallback([this]{ NotifyDirty(); });
    _subModelsPanel->SetChangeCallback([this]{ NotifyDirty(); });

    // Wire cross-tab submodel access so panels read in-flight data without touching _model
    auto getSubModelNames  = [this]{ return _subModelsPanel->GetCurrentSubModelNames(); };
    auto getSubModelRanges = [this](const std::string& n){ return _subModelsPanel->GetSubModelRanges(n); };
    _facesPanel->SetSubModelCallbacks(getSubModelNames, getSubModelRanges);
    _statesPanel->SetSubModelCallbacks(getSubModelNames, getSubModelRanges);

    // Wire cross-tab state access so the Faces state-outline overlay reflects
    // in-flight (not-yet-saved) States tab edits.
    _facesPanel->SetStateInfoCallback([this] { return _statesPanel->GetStateInfo(); });
    _facesPanel->SetStateImportCallback([this](std::map<std::string, std::string>& face, const FaceStateData& sourceStates) {
        FaceStateData states = _statesPanel->GetStateInfo();
        const size_t count = states.size();
        FacesEffect::ImportStateOutline(face, sourceStates, states);
        if (states.size() != count) {
            _statesPanel->SetStateInfo(_model, states);
            _facesPanel->RefreshStateOutlineChoice(states);
        }
    });
    _statesPanel->SetRenameCallback([this](const std::string& from, const std::string& to) {
        _facesPanel->OnStateRenamed(from, to);
        _renamedStates.emplace_back(from, to);
    });

    // Load data into panels
    _originalFaceInfo = _model->GetFaceInfo();
    _originalStateInfo = _model->GetStateInfo();
    _facesPanel->SetFaceInfo(_model, _originalFaceInfo);
    _statesPanel->SetStateInfo(_model, _originalStateInfo);
    // Seed the state-outline dropdown up front - it's otherwise only refreshed
    // on a tab switch into Faces, leaving it empty when Faces is the initial tab.
    _facesPanel->RefreshStateOutlineChoice(_statesPanel->GetStateInfo());
    _subModelsPanel->Setup(_model);

    // Select initial tab and activate it. ChangeSelection() (unlike SetSelection())
    // does not fire EVT_NOTEBOOK_PAGE_CHANGED, so OnActivate() below is the only
    // trigger - avoiding a double-bind of the preview mouse handlers.
    _notebook->ChangeSelection(initialTab);
    switch (initialTab) {
        case TAB_FACES:     _facesPanel->OnActivate();     break;
        case TAB_STATES:    _statesPanel->OnActivate();    break;
        case TAB_SUBMODELS: _subModelsPanel->OnActivate(); break;
    }

    SetEscapeId(wxID_CANCEL);

    _oldOutputToLights = _outputManager->IsOutputting();
    if (_oldOutputToLights) {
        _outputManager->StopOutput();
        SetConfigBool("OutputActive", false);
    }
}

ModelDefinitionsDialog::~ModelDefinitionsDialog()
{
    SaveWindowPosition("xLightsSubModelDialogPosition", this);

    // Stop any in-progress per-tab "Output to Lights" test before restoring the
    // pre-dialog output state. Each panel also stops its own test output in its
    // destructor, but those run AFTER this body (the wxWindow base tears down
    // child panels last) - so without this the panel's StopOutput() would clobber
    // the StartOutput() restore below and leave the show's live output off. This
    // reproduces the old single-dialog stop-test-then-restore ordering.
    _facesPanel->OnDeactivate();
    _statesPanel->OnDeactivate();
    _subModelsPanel->OnDeactivate();

    if (_oldOutputToLights) {
        if (_outputManager->StartOutput()) SetConfigBool("OutputActive", true);
    }
}

void ModelDefinitionsDialog::OnInit(wxInitDialogEvent& event)
{
    SetSize(FromDIP(wxSize(1200, 800)));
    wxPoint loc(-1, -1);
    wxSize sz;
    LoadWindowPosition("xLightsSubModelDialogPosition", sz, loc);
    if (loc.x != -1) {
        sz.IncTo(GetMinSize());
        SetPosition(loc);
        SetSize(sz);
    }
    ModelEditorLayout::LimitToScreen(this);
    EnsureWindowIsOnScreen(this);
    Layout();
    // Room for the row buttons of the SubModels page and the tools of the States page.
    auto* splitter = static_cast<wxSplitterWindow*>(_notebook->GetParent());
    splitter->SetSashPosition(std::min(FromDIP(760), splitter->GetClientSize().x - FromDIP(150)));
}

void ModelDefinitionsDialog::NotifyDirty()
{
    _isDirty = true;
}

const std::vector<std::pair<std::string, std::string>>& ModelDefinitionsDialog::GetRenamedFaces() const
{
    return _facesPanel->GetRenamedFaces();
}

bool ModelDefinitionsDialog::GetReloadLayout() const
{
    return _subModelsPanel->ReloadLayout;
}

void ModelDefinitionsDialog::CommitAllChanges()
{
    FaceStateData faces = _facesPanel->GetFaceInfo();
    FacesEffect::PruneStateOutlines(faces, _statesPanel->GetStateInfo());
    bool facesChanged = faces != _originalFaceInfo;
    bool statesChanged = _statesPanel->GetStateInfo() != _originalStateInfo;
    bool subModelsChanged = _subModelsPanel->HasChanges();

    _model->SetFaceInfo(faces);
    _model->SetStateInfo(_statesPanel->GetStateInfo());
    _subModelsPanel->Save();

    // done here, not by the callers: every way of opening the dialog can rename
    if (xLightsFrame* frame = xLightsApp::GetFrame(); frame != nullptr) {
        for (const auto& [from, to] : _renamedStates) {
            frame->GetSequenceElements().RenameModelStateOutlineReferences(_model->GetName(), from, to);
        }
    }

    _contentChanged = facesChanged || statesChanged || subModelsChanged;
}

void ModelDefinitionsDialog::OnNotebookPageChanged(wxBookCtrlEvent& event)
{
    if (event.GetEventObject() != _notebook) {
        event.Skip();
        return;
    }

    int oldPage = event.GetOldSelection();
    int newPage = event.GetSelection();

    if (oldPage != wxNOT_FOUND) {
        switch (oldPage) {
            case TAB_FACES:     _facesPanel->OnDeactivate();     break;
            case TAB_STATES:    _statesPanel->OnDeactivate();    break;
            case TAB_SUBMODELS: _subModelsPanel->OnDeactivate(); break;
        }
    }

    switch (newPage) {
        case TAB_FACES:
            // Refresh the state outline dropdown from the States panel's live in-memory data
            _facesPanel->RefreshStateOutlineChoice(_statesPanel->GetStateInfo());
            _facesPanel->OnActivate();
            break;
        case TAB_STATES:    _statesPanel->OnActivate();    break;
        case TAB_SUBMODELS: _subModelsPanel->OnActivate(); break;
    }

    event.Skip();
}

bool ModelDefinitionsDialog::HasUnsavedChanges() const
{
    return _isDirty || _subModelsPanel->HasChanges() ||
           !ModelEditors::SameDefinitions(_facesPanel->GetFaceInfo(), _originalFaceInfo) ||
           !ModelEditors::SameDefinitions(_statesPanel->GetStateInfo(), _originalStateInfo);
}

void ModelDefinitionsDialog::OnOK(wxCommandEvent&)
{
    _subModelsPanel->ApplyTyping();
    if (_statesPanel->HasInvalidRows()) {
        wxMessageBox("One or more state rows have a name without a channel or a channel without a name. Please fix the highlighted rows before saving.",
                     "Invalid State Data", wxOK | wxICON_WARNING, this);
        _notebook->SetSelection(TAB_STATES);
        return;
    }
    CommitAllChanges();
    EndModal(wxID_OK);
}

void ModelDefinitionsDialog::ConfirmClose()
{
    _subModelsPanel->ApplyTyping();
    if (HasUnsavedChanges()) {
        wxMessageDialog prompt(this, _("Your changes to the faces, states and submodels will be lost."),
                               _("Discard Your Changes?"), wxOK | wxCANCEL | wxCANCEL_DEFAULT | wxICON_QUESTION);
        prompt.SetOKCancelLabels(_("Discard"), _("Keep Editing"));
        if (prompt.ShowModal() != wxID_OK) {
            return;
        }
    }
    EndModal(wxID_CANCEL);
}

void ModelDefinitionsDialog::OnClose(wxCloseEvent&)          { ConfirmClose(); }
void ModelDefinitionsDialog::OnCancelButton(wxCommandEvent&)  { ConfirmClose(); }
