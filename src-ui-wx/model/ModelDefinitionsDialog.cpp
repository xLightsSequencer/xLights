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
#include "models/SubModel.h"
#include "outputs/OutputManager.h"
#include <wx/button.h>
#include <wx/intl.h> // _() - don't rely on a transitive include
#include <wx/sizer.h>
#include <wx/splitter.h>
#include <wx/msgdlg.h>
#include <wx/wupdlock.h>
#include <algorithm>
#include "shared/utils/wxUtilities.h"
#include "utils/ModelEditorHelpers.h"
#include "render/SequenceElements.h"
#include "xLightsApp.h"
#include "xLightsMain.h"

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

    // Most visits need one tab only, so each page stays empty until LoadTab() fills it.
    for (const char* title : { "Faces", "States", "SubModels" }) {
        auto* page = new wxPanel(_notebook);
        page->SetSizer(new wxBoxSizer(wxVERTICAL));
        _notebook->AddPage(page, title, false);
    }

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
    SetMinSize(FromDIP(wxSize(760, 500)));
    Center();

    // ChangeSelection() (unlike SetSelection()) does not fire EVT_NOTEBOOK_PAGE_CHANGED, so
    // ActivateTab() below is the only trigger - avoiding a double-bind of the preview mouse handlers.
    _notebook->ChangeSelection(initialTab);
    ActivateTab(initialTab);

    SetEscapeId(wxID_CANCEL);

    _oldOutputToLights = _outputManager->IsOutputting();
    if (_oldOutputToLights) {
        _outputManager->StopOutput();
        SetConfigBool("OutputActive", false);
    }
}

void ModelDefinitionsDialog::LoadTab(int tab)
{
    wxWindow* page = _notebook->GetPage(tab);
    wxWindowUpdateLocker locker(page);

    // The change callbacks are set after the data: filling a panel is not a change.
    switch (tab) {
        case TAB_FACES:
            if (_facesPanel != nullptr) return;
            _facesPanel = new ModelFacesPanel(page, _outputManager);
            _facesPanel->SetModelPreview(_modelPreview);
            _facesPanel->SetSubModelCallbacks([this] { return GetSubModelNames(); },
                                              [this](const std::string& n) { return GetSubModelRanges(n); });
            _facesPanel->SetStateInfoCallback([this] { return GetStateInfo(); });
            _facesPanel->SetStateImportCallback([this](std::map<std::string, std::string>& face, const FaceStateData& sourceStates) {
                FaceStateData states = GetStateInfo();
                const size_t count = states.size();
                FacesEffect::ImportStateOutline(face, sourceStates, states);
                if (states.size() != count) {
                    LoadTab(TAB_STATES);
                    _statesPanel->SetStateInfo(_model, states);
                    _facesPanel->RefreshStateOutlineChoice(states);
                }
            });
            _facesPanel->SetFaceInfo(_model, _model->GetFaceInfo());
            _originalFaceInfo = _facesPanel->GetFaceInfo();
            _facesPanel->SetChangeCallback([this] { NotifyDirty(); });
            page->GetSizer()->Add(_facesPanel, 1, wxEXPAND);
            break;
        case TAB_STATES:
            if (_statesPanel != nullptr) return;
            _statesPanel = new ModelStatesPanel(page, _outputManager);
            _statesPanel->SetModelPreview(_modelPreview);
            _statesPanel->SetSubModelCallbacks([this] { return GetSubModelNames(); },
                                               [this](const std::string& n) { return GetSubModelRanges(n); });
            _statesPanel->SetStateInfo(_model, _model->GetStateInfo());
            _originalStateInfo = _statesPanel->GetStateInfo();
            _statesPanel->SetChangeCallback([this] { NotifyDirty(); });
            _statesPanel->SetRenameCallback([this](const std::string& from, const std::string& to) {
                // A face can name the state as its outline, so its tab is needed too.
                LoadTab(TAB_FACES);
                _facesPanel->OnStateRenamed(from, to);
                _renamedStates.emplace_back(from, to);
            });
            page->GetSizer()->Add(_statesPanel, 1, wxEXPAND);
            break;
        case TAB_SUBMODELS:
            if (_subModelsPanel != nullptr) return;
            _subModelsPanel = new SubModelsPanel(page, _outputManager);
            _subModelsPanel->SetModelPreview(_modelPreview);
            _subModelsPanel->Setup(_model);
            _subModelsPanel->SetChangeCallback([this] { NotifyDirty(); });
            page->GetSizer()->Add(_subModelsPanel, 1, wxEXPAND);
            break;
    }
    page->Layout();
}

void ModelDefinitionsDialog::ActivateTab(int tab)
{
    LoadTab(tab);
    switch (tab) {
        case TAB_FACES:
            // The States tab may hold edits that are not saved yet.
            _facesPanel->RefreshStateOutlineChoice(GetStateInfo());
            _facesPanel->OnActivate();
            break;
        case TAB_STATES:    _statesPanel->OnActivate();    break;
        case TAB_SUBMODELS: _subModelsPanel->OnActivate(); break;
    }
}

// The tabs read each other's data here: with the edits of a tab that was opened, else from the model.
std::map<std::string, std::map<std::string, std::string>> ModelDefinitionsDialog::GetStateInfo() const
{
    return _statesPanel != nullptr ? _statesPanel->GetStateInfo() : _model->GetStateInfo();
}

std::vector<std::string> ModelDefinitionsDialog::GetSubModelNames() const
{
    if (_subModelsPanel != nullptr) {
        return _subModelsPanel->GetCurrentSubModelNames();
    }
    std::vector<std::string> names;
    for (const auto* sm : _model->GetSubModels()) {
        names.push_back(sm->GetName());
    }
    return names;
}

std::string ModelDefinitionsDialog::GetSubModelRanges(const std::string& name) const
{
    if (_subModelsPanel != nullptr) {
        return _subModelsPanel->GetSubModelRanges(name);
    }
    std::string ranges;
    const auto* sm = dynamic_cast<const SubModel*>(_model->GetSubModel(name));
    if (sm != nullptr && sm->IsRanges()) {
        for (int i = 0; i < sm->GetNumRanges(); i++) {
            const std::string range = sm->GetRange(i);
            if (!range.empty()) {
                ranges += (ranges.empty() ? "" : ",") + range;
            }
        }
    }
    return ranges;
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
    if (_facesPanel != nullptr) _facesPanel->OnDeactivate();
    if (_statesPanel != nullptr) _statesPanel->OnDeactivate();
    if (_subModelsPanel != nullptr) _subModelsPanel->OnDeactivate();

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

void ModelDefinitionsDialog::UpdateShow() const
{
    xLightsFrame* frame = xLightsApp::GetFrame();
    if (_contentChanged && _facesPanel != nullptr) {
        for (const auto& [oldName, newName] : _facesPanel->GetRenamedFaces()) {
            frame->GetSequenceElements().RenameModelFaceReferences(_model->GetName(), oldName, newName);
        }
    }
    if (GetReloadLayout()) {
        wxCommandEvent eventForceRefresh(EVT_FORCE_SEQUENCER_REFRESH);
        wxPostEvent(frame, eventForceRefresh);
        _model->AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS |
                            OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                            OutputModelManager::WORK_RGBEFFECTS_CHANGE, "ModelDefinitionsDialog::UpdateShow");
    } else if (_subModelsSaved) {
        // The model list may be sorted by the channels, which follow the nodes.
        _model->AddASAPWork(OutputModelManager::WORK_RELOAD_MODELLIST |
                            OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "ModelDefinitionsDialog::UpdateShow");
    }
}

bool ModelDefinitionsDialog::GetReloadLayout() const
{
    return _subModelListChanged || (_subModelsPanel != nullptr && _subModelsPanel->ReloadLayout);
}

bool ModelDefinitionsDialog::FacesChanged() const
{
    return _facesPanel != nullptr && !ModelEditors::SameDefinitions(_facesPanel->GetFaceInfo(), _originalFaceInfo);
}

bool ModelDefinitionsDialog::StatesChanged() const
{
    return _statesPanel != nullptr && !ModelEditors::SameDefinitions(_statesPanel->GetStateInfo(), _originalStateInfo);
}

bool ModelDefinitionsDialog::SubModelsChanged() const
{
    return _subModelsPanel != nullptr && _subModelsPanel->HasChanges();
}

bool ModelDefinitionsDialog::CommitAllChanges()
{
    bool faces = FacesChanged();
    const bool states = StatesChanged();
    const bool subModels = SubModelsChanged();
    if (!faces && !states && !subModels) return true;

    FaceStateData newFaces = _facesPanel != nullptr ? _facesPanel->GetFaceInfo() : _model->GetFaceInfo();
    const FaceStateData unpruned = newFaces;
    FacesEffect::PruneStateOutlines(newFaces, GetStateInfo());
    faces = faces || newFaces != unpruned;

    // A render may be reading what is replaced here, and the effect settings show the old names.
    if (!SubModelsPanel::StopRender()) return false;
    xLightsApp::GetFrame()->UnselectEffect();

    // This deletes and recreates all submodels. It is first as it is the one that can still fail.
    if (subModels) {
        const bool namesChanged = _subModelsPanel->HaveNamesChanged();
        if (!_subModelsPanel->Save()) return false;
        _subModelsSaved = true;
        _subModelListChanged = namesChanged;
    }
    _contentChanged = true;
    if (faces) _model->SetFaceInfo(newFaces);
    if (states) _model->SetStateInfo(_statesPanel->GetStateInfo());
    // done here, not by the callers: every way of opening the dialog can rename
    for (const auto& [from, to] : _renamedStates) {
        xLightsApp::GetFrame()->GetSequenceElements().RenameModelStateOutlineReferences(_model->GetName(), from, to);
    }
    return true;
}

void ModelDefinitionsDialog::OnNotebookPageChanged(wxBookCtrlEvent& event)
{
    if (event.GetEventObject() != _notebook) {
        event.Skip();
        return;
    }

    int oldPage = event.GetOldSelection();
    int newPage = event.GetSelection();

    if (oldPage == TAB_FACES && _facesPanel != nullptr) _facesPanel->OnDeactivate();
    if (oldPage == TAB_STATES && _statesPanel != nullptr) _statesPanel->OnDeactivate();
    if (oldPage == TAB_SUBMODELS && _subModelsPanel != nullptr) _subModelsPanel->OnDeactivate();

    if (newPage != wxNOT_FOUND) ActivateTab(newPage);

    event.Skip();
}

bool ModelDefinitionsDialog::HasUnsavedChanges() const
{
    return _isDirty || SubModelsChanged() || FacesChanged() || StatesChanged();
}

void ModelDefinitionsDialog::OnOK(wxCommandEvent&)
{
    if (_subModelsPanel != nullptr) _subModelsPanel->ApplyTyping();
    if (_statesPanel != nullptr && _statesPanel->HasInvalidRows()) {
        wxMessageBox("One or more state rows have a name without a channel or a channel without a name. Please fix the highlighted rows before saving.",
                     "Invalid State Data", wxOK | wxICON_WARNING, this);
        _notebook->SetSelection(TAB_STATES);
        return;
    }
    if (!CommitAllChanges()) {
        DisplayError("A render is still running. Try again in a moment.", this);
        return;
    }
    EndModal(wxID_OK);
}

void ModelDefinitionsDialog::ConfirmClose()
{
    if (_subModelsPanel != nullptr) _subModelsPanel->ApplyTyping();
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
