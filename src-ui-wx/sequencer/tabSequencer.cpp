/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <algorithm>
#include <chrono>
#include <atomic>
#include <filesystem>
#include <map>
#include <set>
#include <system_error>
#include <thread>

#include <wx/progdlg.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/choicdlg.h>
#include <wx/radiobut.h>
#include <wx/utils.h>
#include <wx/display.h>
#include <wx/tokenzr.h>
#include <wx/clipbrd.h>
#include <wx/filename.h>
#include <wx/filepicker.h>
#include <wx/fontpicker.h>
#include "settings/XLightsConfigAdapter.h"
#include <wx/textfile.h>

#include "xLightsMain.h"
#include "../../common/xlBaseApp.h"
#include "shared/utils/wxUtilities.h"
#include "render/LayoutRaster.h"
#include "render/SequenceElements.h"
#include "render/CommandExecutor.h"
#include "render/SequenceMediaCommands.h"
#include "render/SequenceElementCommands.h"
#include "import_export/ImportDataRow.h"
#include "render/SequenceBulkEdits.h"
#include "render/SequenceEditCapture.h"
#include "render/SequenceMedia.h"
#include "media/ManageMediaPanel.h"
#include "sequencer/TopEffectsPanel.h"
#include "sequencer/EffectIconPanel.h"
#include "shared/controls/ValueCurvesPanel.h"
#include "color/ColoursPanel.h"
#include "render/Element.h"
#include "render/Effect.h"
#include "sequencer/BufferPanel.h"
#include "sequencer/SeqSettingsDialog.h"
#include "layout/ViewsModelsPanel.h"
#include "effects/RenderableEffect.h"
#include "effectpanels/EffectIconCache.h"
#include "shared/utils/xlCustomControl.h"
#include "sequencer/NoteImportDialog.h"
#include "MidiFile.h"
#include "import_export/MusicXML.h"
#include "diagnostics/SeqElementMismatchDialog.h"
#include "sequencer/SelectModelDialog.h"
#include "media/SequenceVideoPanel.h"
#include "sequencer/RenderCommandEvent.h"
#include "xLightsVersion.h"
#include "layout/HousePreviewPanel.h"
#include "UtilFunctions.h"
#include "media/JukeboxPanel.h"
#include "diagnostics/FindDataPanel.h"
#include "sequencer/EffectsPanel.h"
#include "effects/EffectAssist.h"
#include "color/ColorPanel.h"
#include "color/xlColourPickerButton.h"
#include "sequencer/BlendingPanel.h"
#include "layout/ModelPreview.h"
#include "MainSequencer.h"
#include "sequencer/PerspectivesPanel.h"
#include "sequencer/SelectPanel.h"
#include "sequencer/EffectTreeDialog.h"
#include "diagnostics/SearchPanel.h"
#include "layout/LayoutGroup.h"
#include "media/JukeboxPanel.h"
#include "render/ViewpointMgr.h"
#include "layout/LayoutPanel.h"
#include "utils/TraceLog.h"
#include "effectpanels/EffectPanelUtils.h"
#include "shared/controls/BulkEditControls.h"
#include "UtilFunctions.h"
#include "utils/ExternalHooks.h"
#include "models/ModelGroup.h"

#include "ai/aiType.h"
#include "ai/aiBase.h"
#include "ai/ServiceManager.h"
#include "lyrics/LyricBreakdown.h"

#include "../automation/AutomationAgentBar.h"

#include <log.h>

static wxSize DefaultDisplayElementsSize(const wxWindow* frame)
{
    wxSize size = frame->FromDIP(wxSize(750, 1050));
    size.DecTo(wxDisplay(frame).GetClientArea().GetSize());
    return size;
}

void xLightsFrame::CreateSequencer()
{
    // Lots of logging here as this function hard crashes
    
    EffectsPanel1 = nullptr;
    blendingPanel = nullptr;

    spdlog::debug("CreateSequencer: Creating Panels.");

    spdlog::debug("        Sequencer grid.");
    mainSequencer = new MainSequencer(PanelSequencer, _smallWaveform);

    if (wxSizer* seqSizer = mainSequencer->GetSizer()) {
        mainSequencer->SetSizer(nullptr, false);
        auto* withBar = new wxBoxSizer(wxVERTICAL);
        _agentBar = new AutomationAgentBar(mainSequencer, this);
        withBar->Add(_agentBar, 0, wxEXPAND);
        withBar->Add(seqSizer, 1, wxEXPAND);
        mainSequencer->SetSizer(withBar);
    }

    spdlog::debug("                Set render data sources.");
    mainSequencer->PanelEffectGrid->SetRenderDataSources(this, &_seqData);
    mainSequencer->SetSequenceElements(&_sequenceElements);

    spdlog::debug("                Set timeline.");
    mainSequencer->PanelWaveForm->SetTimeline(mainSequencer->PanelTimeLine);
    mainSequencer->PanelTimeLine->SetSequenceElements(&_sequenceElements);
    mainSequencer->PanelTimeLine->SyncTagsFrom(_sequenceElements);

    spdlog::debug("                Set sequence elements.");
    mainSequencer->PanelRowHeadings->SetSequenceElements(&_sequenceElements);
    _sequenceElements.SetMaxRowsDisplayed(mainSequencer->PanelRowHeadings->GetMaxRows());

    spdlog::debug("                Set dock size constraints.");
    m_mgr->SetDockSizeConstraint(0.25, 0.15);
    m_mgr->SetArtProvider(new PaneDockArt());

    spdlog::debug("        Model preview.");
    _modelPreviewPanel = new ModelPreview(PanelSequencer, this);
    m_mgr->AddPane(_modelPreviewPanel, wxAuiPaneInfo().Name(wxT("ModelPreview")).Caption(wxT("Model Preview")).
                   Left().Layer(1).PaneBorder(true).BestSize(FromDIP(wxSize(250, 250))).MaximizeButton(true).Dockable(IsDockable("MP")));

    spdlog::debug("        House preview.");
    _housePreviewPanel = new HousePreviewPanel(PanelSequencer, this, _playControlsOnPreview, PreviewModels, false, 0, true);
    m_mgr->AddPane(_housePreviewPanel, wxAuiPaneInfo().Name(wxT("HousePreview")).Caption(wxT("House Preview")).
        Left().Layer(1).BestSize(FromDIP(wxSize(250, 250))).MaximizeButton(true).Dockable(IsDockable("HP")));

    spdlog::debug("        Effects.");
    effectsPnl = new TopEffectsPanel(PanelSequencer);
    effectsPnl->BitmapButtonSelectedEffect->SetEffect(effectManager[0], mIconSize);

    spdlog::debug("        Effect settings.");
    ReportLoadStatus(_("Creating effect panels..."), 20);
    // This step takes about 5 seconds to create all the effects panels
    EffectsPanel1 = new EffectsPanel(effectsPnl, &effectManager, &effectPanelManager, &EffectSettingsTimer);
    EffectsPanel1->SetSequenceElements(&_sequenceElements);
    effectsPnl->EffectSizer->Add(EffectsPanel1, wxEXPAND);
    effectsPnl->MainSizer->Fit(effectsPnl);
    effectsPnl->MainSizer->SetSizeHints(effectsPnl);

    spdlog::debug("        Effect assist.");
    sEffectAssist = new EffectAssist(PanelSequencer);
    m_mgr->AddPane(sEffectAssist,wxAuiPaneInfo().Name(wxT("EffectAssist")).Caption(wxT("Effect Assist")).
                   Left().Layer(1).BestSize(FromDIP(wxSize(250, 250))).Hide());
    sEffectAssist->Layout();
    sEffectAssist->Hide();

    spdlog::debug("        Color.");
    colorPanel = new ColorPanel(PanelSequencer);
    colorPanel->AddChangeListeners(&EffectSettingsTimer);

    spdlog::debug("        Timing.");
    blendingPanel = new BlendingPanel(PanelSequencer);
    blendingPanel->AddChangeListeners(&EffectSettingsTimer);

    spdlog::debug("        Buffer.");
    bufferPanel = new BufferPanel(PanelSequencer);
    bufferPanel->AddChangeListeners(&EffectSettingsTimer);

    spdlog::debug("        Perspective.");
    perspectivePanel = new PerspectivesPanel(PanelSequencer);

    spdlog::debug("        Effect Icons.");
    effectPalettePanel = new EffectIconPanel(effectManager, PanelSequencer);

    spdlog::debug("        Value Curves.");
    _valueCurvesPanel = new ValueCurvesPanel(PanelSequencer);

    spdlog::debug("        Colours.");
    _coloursPanel = new ColoursPanel(PanelSequencer);

    spdlog::debug("        Jukebox.");
    jukeboxPanel = new JukeboxPanel(PanelSequencer);
    
    spdlog::debug("        Find Data.");
    _findDataPanel = new FindDataPanel(PanelSequencer);

    // DisplayElements Panel
    spdlog::debug("        Display Elements.");
    displayElementsPanel = new ViewsModelsPanel(this, PanelSequencer);
    displayElementsPanel->SetViewChoice(mainSequencer->ViewChoice);
    displayElementsPanel->Fit();

    spdlog::debug("CreateSequencer: Hooking up the panes.");
    m_mgr->AddPane(displayElementsPanel,wxAuiPaneInfo().Name(wxT("DisplayElements")).Caption(wxT("Display Elements"))
                   .Float().MaximizeButton(true));
    // Hide the panel on start.
    wxAuiPaneInfo & info = m_mgr->GetPane("DisplayElements");
    wxSize displayElementsSize = DefaultDisplayElementsSize(this);
    info.BestSize(displayElementsSize);
    displayElementsSize.IncTo(displayElementsPanel->GetSize());
    info.FloatingSize(displayElementsSize);
    info.Hide();

    m_mgr->AddPane(perspectivePanel,wxAuiPaneInfo().Name(wxT("Perspectives")).Caption(wxT("Perspectives")).Left().Layer(1).Hide());
    m_mgr->AddPane(effectsPnl,wxAuiPaneInfo().Name(wxT("Effect")).Caption(wxT("Effect Settings")).
                   Left().Layer(0).Row(1));

    spdlog::debug("CreateSequencer: Adding Select Effects Panel.");
    _selectPanel = new SelectPanel(&_sequenceElements, mainSequencer, PanelSequencer);
    m_mgr->AddPane(_selectPanel, wxAuiPaneInfo().Name(wxT("SelectEffect")).Caption(wxT("Select Effects")).
        Left().Layer(1).Hide());

    spdlog::debug("CreateSequencer: Adding Search Panel.");
    _searchPanel = new SearchPanel(&_sequenceElements, mainSequencer, PanelSequencer);
    m_mgr->AddPane(_searchPanel, wxAuiPaneInfo().Name(wxT("SearchPanel")).Caption(wxT("Search Effects")).Left().Layer(1).Hide());

    m_mgr->AddPane(effectPalettePanel,wxAuiPaneInfo().Name(wxT("EffectDropper")).Caption(wxT("Effect Dropper")).Top().Layer(0).Hide());
    m_mgr->AddPane(_valueCurvesPanel, wxAuiPaneInfo().Name(wxT("ValueCurveDropper")).Caption(wxT("Value Curves")).Top().Layer(0).Hide());
    m_mgr->AddPane(_coloursPanel, wxAuiPaneInfo().Name(wxT("ColourDropper")).Caption(wxT("Color Dropper")).Top().Layer(0).Hide());
    m_mgr->AddPane(jukeboxPanel,wxAuiPaneInfo().Name(wxT("Jukebox")).Caption(wxT("Jukebox")).Top().Layer(0).Hide());
    m_mgr->AddPane(_findDataPanel, wxAuiPaneInfo().Name(wxT("FindData")).Caption(wxT("Find Effect Data")).Top().Layer(0).Hide());

    spdlog::debug("CreateSequencer: Adding Effect Presets Panel.");
    EffectTreeDlg = new EffectTreeDialog(PanelSequencer);
    m_mgr->AddPane(EffectTreeDlg, wxAuiPaneInfo().Name(wxT("EffectPresets")).Caption(wxT("Effect Presets"))
        .Float().BestSize(FromDIP(wxSize(700, 600))).Hide());
    // The three shared panels use an internal wxScrolledWindow so they can
    // shrink below the natural content size. MinSize on the AUI pane lets
    // the user drag below the natural content height — the inner scroll
    // window shows the scroll bar.
    auto smallMin = FromDIP(wxSize(50, 50));
    m_mgr->AddPane(colorPanel, wxAuiPaneInfo().Name(wxT("Color")).Caption(wxT("Colors")).Top().Layer(0).MinSize(smallMin));
    // AUI pane id kept as "LayerTiming" so users' saved perspectives continue
    // to resolve this pane after the class/JSON rename to Blending.
    m_mgr->AddPane(blendingPanel,wxAuiPaneInfo().Name(wxT("LayerTiming")).Caption(wxT("Layer Blending")).Top().Layer(0).MinSize(smallMin));
    m_mgr->AddPane(bufferPanel,wxAuiPaneInfo().Name(wxT("LayerSettings")).Caption(wxT("Layer Settings")).Top().Layer(0).MinSize(smallMin));

    spdlog::debug( "        Sequence Video." );
    sequenceVideoPanel = new SequenceVideoPanel( this );
    m_mgr->AddPane(sequenceVideoPanel,wxAuiPaneInfo().Name(wxT("SequenceVideo")).Caption(wxT("Video Preview")).Float().Hide() );

    m_mgr->AddPane(mainSequencer,wxAuiPaneInfo().Name(_T("Main Sequencer")).CenterPane().Caption(_("Main Sequencer")));

    spdlog::debug("CreateSequencer: Updating the layout.");
    m_mgr->Update();

    // Snapshot the arrangement the AddPane calls above just built, before any
    // saved perspective touches it.  This is what "Reset to Defaults" restores
    // (with the sizes from DefaultSequencerPerspective), so it can never drift
    // out of step with the panes actually created here.
    _defaultSequencerPerspective = WithDisplayScale(m_mgr->SavePerspective(), this);
    for (const auto& pane : m_mgr->GetAllPanes()) {
        _sequencerPaneTitles[pane.name] = pane.caption;
    }
    UpdateFindCommandLabel();

    spdlog::debug("CreateSequencer: Resizing everything.");
    mainSequencer->Layout();
    spdlog::debug("CreateSequencer: Done.");

#ifdef __XLIGHTS_HAS_TOUCHBARS__
    mainSequencer->SetupTouchBar(effectManager, colorPanel->SetupTouchBar(mainSequencer->touchBarSupport));
#endif
}

static void ReplaceSize(wxString& perspective, const wxString& key, int size, size_t from = 0)
{
    const size_t start = perspective.find(key, from);
    if (start == wxString::npos) return;
    const size_t value = start + key.length();
    perspective.replace(value, perspective.find_first_of(";|", value) - value, wxString::Format("%d", size));
}

static void ReplaceDockSize(wxString& perspective, int direction, int layer, int row, int size)
{
    ReplaceSize(perspective, wxString::Format("dock_size(%d,%d,%d)=", direction, layer, row), size);
}

wxString xLightsFrame::DefaultSequencerPerspective() const
{
    // The snapshot was taken before the window got its saved or maximized size,
    // and wxAUI keeps the dock sizes it worked out then, limited to a share of
    // that small window.  So work out these from the window as it is now.
    const wxSize window = GetClientSize();
    wxString perspective = ToDisplayScale(_defaultSequencerPerspective, this);
    // Color, Layer Blending and Layer Settings
    ReplaceDockSize(perspective, wxAUI_DOCK_TOP, 0, 0, std::clamp(window.y * 18 / 100, FromDIP(110), FromDIP(200)));
    // Effect Settings, which cuts off its number boxes and locks when narrower than this
    const int effectSettings = FromDIP(360);
    ReplaceDockSize(perspective, wxAUI_DOCK_LEFT, 0, 1, effectSettings);
    // Model Preview and House Preview, narrower where the two docks would take over half of the window
    ReplaceDockSize(perspective, wxAUI_DOCK_LEFT, 1, 0, std::clamp(window.x / 2 - effectSettings, FromDIP(150), FromDIP(250)));
    // Display Elements floats: its size is in pixels on its own screen, where a reset leaves it
    const wxSize displayElements = DefaultDisplayElementsSize(wxGetTopLevelParent(displayElementsPanel));
    const size_t pane = perspective.find("name=DisplayElements;");
    ReplaceSize(perspective, "floatw=", displayElements.x, pane);
    ReplaceSize(perspective, "floath=", displayElements.y, pane);
    return perspective;
}

void xLightsFrame::LoadDefaultSequencerPerspective()
{
    m_mgr->LoadPerspective(DefaultSequencerPerspective(), false);
    m_mgr->GetPane("ModelPreview").MaximizeButton(true).Dockable(IsDockable("MP"));
    m_mgr->GetPane("HousePreview").MaximizeButton(true).Dockable(IsDockable("HP"));
    m_mgr->GetPane("DisplayElements").MaximizeButton(true);
}

void xLightsFrame::RestoreSequencerPaneTitles()
{
    for (const auto& [name, title] : _sequencerPaneTitles) {
        m_mgr->GetPane(name).Caption(title);
    }
}

void xLightsFrame::ResetWindowsToDefaultPositions(wxCommandEvent& event)
{
    // Both tabs get reset, not just the one that happens to be in front -- a
    // perspective now spans both, so a half-reset leaves the two out of step.
    if (layoutPanel != nullptr) {
        layoutPanel->ResetToDefaults();
    }

    if (m_mgr != nullptr && !_defaultSequencerPerspective.empty()) {
        LoadDefaultSequencerPerspective();
        _sequencerArranged = true;
        if (Notebook1->GetSelection() != NEWSEQUENCER) {
            // Off the Sequencer tab the floating panes are stashed in
            // savedPaneShown; drop the stash or returning to the tab would
            // restore the arrangement we just discarded.
            savedPaneShown.clear();
        }
        m_mgr->Update();
    }

    // reset preview pane positions
    for (auto& [name, grp] : LayoutGroups) {
        grp->ResetPositions();
    }

    auto* config = GetXLightsConfig();
    config->DeleteEntry("ToolbarLocations");
    mResetToolbars = true; // or closing xLights writes the current places back
    config->DeleteEntry("xLightsMachinePerspective");
    SaveWindowPosition("xLightsSubModelDialogPosition", nullptr);
    SaveWindowPosition("xLightsTipOfTheDay", nullptr);
    SaveWindowPosition("xLightsImportDialogPosition", nullptr);
    SaveWindowPosition("xLightsNodeSelectDialogPosition", nullptr);
    SaveWindowPosition("ControllerModelDialogPosition", nullptr);
    SaveWindowPosition("xLightsTestDialogPosition", nullptr);
    SaveWindowPosition("xLightsMultiControllerUploadPos", nullptr);
    SaveWindowPosition("xLightsFPPConnectPos", nullptr);
    SaveWindowPosition("RenderProgress", nullptr);
    SaveWindowPosition("BatchRendererPos", nullptr);
    SaveWindowPosition("ControllerFullColumnsDialogPosition", nullptr);
    SaveWindowPosition("xLightsWiringDialogPosition", nullptr);
    SaveWindowPosition("xLightsCustomModelDialogPosition", nullptr);
    SaveWindowPosition("xLightsNodeLayoutPosition", nullptr);

    UpdateViewMenu();
}

void xLightsFrame::InitSequencer()
{
    

    // check if sequence data is the right size
    if (CurrentSeqXmlFile != nullptr && CurrentSeqXmlFile->GetSequenceLoaded()) {
        if (_seqData.NumChannels() != roundTo4(GetMaxNumChannels())) {
            spdlog::info("Number of channels has changed ... reallocating sequence data memory.");
            spdlog::info("Channels prior {} and channels current {}", _seqData.NumChannels(), roundTo4(GetMaxNumChannels()));

            // Reallocating _seqData frees the channel buffer a live render
            // job may still be writing into. Only proceed if the render has
            // actually drained — AbortRender() returns false if it timed out.
            if (AbortRender()) {
                wxString mss = CurrentSeqXmlFile->GetSequenceTiming();
                int ms = wxAtoi(mss);

                ReinitSeqData(GetMaxNumChannels(), CurrentSeqXmlFile->GetSequenceDurationMS() / ms, ms);
                _sequenceElements.IncrementChangeCount(nullptr);

                SetStatusTextWarning("Render buffer recreated. A render all is required.");
            } else {
                spdlog::error("Could not abort in-flight render before reallocating sequence data; skipping reallocation to avoid a crash.");
            }
        }
    }

    if (EffectsPanel1 == nullptr || blendingPanel == nullptr) {
        return;
    }

    if (mSequencerInitialize) {
        return;
    }

    if (mCurrentPerpective == nullptr && !_sequencerArranged) {
        LoadDefaultSequencerPerspective();
        m_mgr->Update();
    }

    // if we have a saved perspective on this machine then make that the current one
    if (_autoSavePerspecive) {
        auto* config = GetXLightsConfig();
        wxString machinePerspective = config->Read("xLightsMachinePerspective", "");
        if (machinePerspective != "") {
            if (!m_mgr->LoadPerspective(ToDisplayScale(machinePerspective, this), true)) {
                spdlog::debug("Failed to load AutoSave perspective.");
            }
            else {
                spdlog::debug("Loaded AutoSave perspective.");
                RestoreSequencerPaneTitles();
                ShowHideAllSequencerWindows(true);
                _modelPreviewPanel->Refresh(false);
                _housePreviewPanel->Refresh(false);
                m_mgr->Update();
            }
            LogPerspective(machinePerspective);
        } else {
            if (mCurrentPerpective != nullptr) {
                DoLoadPerspective(mCurrentPerpective);
            }
        }
    }
    else if (mCurrentPerpective != nullptr) {
        DoLoadPerspective(mCurrentPerpective);
    }

    _sequencerArranged = true;
    mSequencerInitialize = true;
    _housePreviewPanel->GetModelPreview()->InitializePreview(mBackgroundImage, mBackgroundBrightness, mBackgroundAlpha, GetDisplay2DCenter0());
    _housePreviewPanel->GetModelPreview()->SetScaleBackgroundImage(mScaleBackgroundImage);
}

Model *xLightsFrame::GetModel(const std::string& name) const
{
    if (_presetModel != nullptr && name == _presetModel->GetName()) {
        return _presetModel;
    }
    return AllModels[name];
}

void xLightsFrame::CheckForAndCreateDefaultPerpective()
{
    

    mCurrentPerpective = nullptr;
    if (_perspectives.empty()) {
        _currentPerspectiveName = "Default Perspective";
        Perspective pv;
        pv.name = "Default Perspective";
        wxString perspective = BuildPerspectiveSettings();
        pv.settings = perspective.ToStdString();
        pv.version = "3.0";
        CapturePerspectiveViewSettings(pv);
        spdlog::debug("Saved perspective.");
        LogPerspective(perspective);
        _perspectives.push_back(pv);
        mCurrentPerpective = &_perspectives.back();
        MarkPerspectivesUnsaved("default perspective created");
        UpdateLayoutSave();
    } else {
        RepointCurrentPerspective();
    }
}

void xLightsFrame::RepointCurrentPerspective()
{
    mCurrentPerpective = nullptr;
    for (auto& p : _perspectives) {
        if (!p.name.empty() && p.name == _currentPerspectiveName) {
            mCurrentPerpective = &p;
        }
    }
}

static wxArrayString ToArrayString(const std::vector<std::string> &names) {
    wxArrayString ret;
    for (auto it = names.begin(); it != names.end(); ++it) {
        ret.push_back(*it);
    }
    return ret;
}

static void Remove(std::vector<std::string> &names, const std::string &str) {
    names.erase(std::remove(names.begin(), names.end(), str), names.end());
}

static void HandleChoices(xLightsFrame *frame,
                          std::vector<std::string> &AllNames,
                          std::vector<std::string> &ModelNames,
                          Element *element,
                          const std::string &msg,
                          std::vector<Element*> &toMap,
                          std::vector<Element*> &ignore,
                          bool mapall)
{
    

    wxArrayString choices;
    choices.push_back("Rename the model in the sequence");
    choices.push_back("Delete the model in the sequence");
    choices.push_back("Map the effects to different models");
    choices.push_back("Ignore (Handle Later) - Effects will not render");

    if (mapall) {
        toMap.push_back(element);
    }
    else {
        bool ok = false;
        wxSingleChoiceDialog dlg(frame, msg,
            "Warning", choices);
        while (!ok) {
            ok = true;
            if (dlg.ShowModal() == wxID_OK) {
                switch (dlg.GetSelection()) {
                case 0: {
                    // Rename Model
                    SelectModelDialog namedlg(frame, ModelNames, element->GetFullName());
                    if (namedlg.ShowModal() == wxID_OK) {
                        std::string newName = namedlg.GetSelectedModel();
                        std::string oldName = element->GetName();

                        spdlog::debug("Sequence Element Mismatch 2: rename '{}' to '{}'", (const char*)element->GetFullName().c_str(), (const char*)newName.c_str());

                        // remove the existing element before we rename
                        SubModelElement* sme = dynamic_cast<SubModelElement*>(element);
                        if (sme != nullptr) {
                            sme->GetModelElement()->RemoveSubModel(newName);
                        }
                        else {
                            frame->GetSequenceElements().DeleteElement(newName);
                        }

                        element->SetName(newName);
                        Remove(AllNames, newName);
                        Remove(ModelNames, newName);

                        if (namedlg.ShouldAddAlias()) {
                            Model* target = nullptr;
                            if (sme != nullptr) {
                                target = frame->AllModels[sme->GetModelElement()->GetName() + "/" + newName];
                            } else {
                                target = frame->AllModels[newName];
                            }
                            if (target != nullptr && !target->IsAlias("oldname:" + oldName)) {
                                target->AddAlias("oldname:" + oldName);
                                frame->UnsavedRgbEffectsChanges = { true, "model rename alias added" };
                                spdlog::debug("Sequence Element Mismatch 2: added alias 'oldname:{}' to '{}'", oldName.c_str(), newName.c_str());
                            }
                        }
                    }
                    else {
                        ok = false;
                    }
                }
                      break;
                case 1:
                    // Delete the model
                    if (dynamic_cast<SubModelElement*>(element) != nullptr) {
                        SubModelElement* sme = dynamic_cast<SubModelElement*>(element);
                        spdlog::debug("Sequence Element Mismatch 2: delete '{}'", (const char*)sme->GetFullName().c_str());
                        sme->GetModelElement()->RemoveSubModel(sme->GetName());
                    }
                    else {
                        spdlog::debug("Sequence Element Mismatch 2: delete '{}'", (const char*)element->GetFullName().c_str());
                        frame->GetSequenceElements().DeleteElement(element->GetName());
                    }
                    break;
                case 2:
                    // Map effects
                    spdlog::debug("Sequence Element Mismatch 2: map '{}'", (const char*)element->GetFullName().c_str());
                    toMap.push_back(element);
                    //relo
                    break;
                case 3:
                    // Handle later
                    spdlog::debug("Sequence Element Mismatch 2: handle later '{}'", (const char*)element->GetFullName().c_str());
                    ignore.push_back(element);
                    break;
                default:
                    break;
                }
            }
        }
    }
}

static bool HasEffects(ModelElement *el) {
    if (el->HasEffects()) {
        return true;
    }
    for (int sm = 0; sm < (int)el->GetSubModelAndStrandCount(); sm++) {
        SubModelElement *sme = el->GetSubModel(sm);

        if (sme->HasEffects()) {
            return true;
        }
        StrandElement *ste = dynamic_cast<StrandElement *>(sme);
        if (ste != nullptr) {
            for (int n = 0; n < ste->GetNodeLayerCount(); n++) {
                NodeLayer *nl = ste->GetNodeLayer(n, true);
                if (nl->GetEffectCount() > 0) {
                    return true;
                }
            }
        }
    }
    return false;
}

void xLightsFrame::CheckForValidModels()
{
    // Reconciling the sequence with the layout is part of opening it, not
    // an edit.
    SeqMutationGuard::Scope opening;

    // Baseline the "saved" change count here — after AdjustEffectSettingsForVersion
    // (so migrations don't read as unsaved) but before the remap below (so a remap
    // does mark the sequence dirty). Same seam as before; now reached from
    // xLightsShowContext::LoadSequenceElements.
    mSavedChangeCount = _sequenceElements.GetChangeCount();
    mLastAutosaveCount = mSavedChangeCount;

    // Rows whose model was renamed since the sequence was saved follow the
    // rename; only what that cannot place reaches the prompts below.
    if (auto mapped = MapRenamedModels(); !mapped.empty() && !IsNonInteractiveSave()) {
        wxString msg = "Some models in this sequence were renamed in the layout since it was saved. Their rows were renamed to match:\n\n";
        for (size_t i = 0; i < mapped.size() && i < 20; ++i) {
            msg += wxString::FromUTF8(mapped[i].first) + wxString::FromUTF8(" \u2192 ") + wxString::FromUTF8(mapped[i].second) + "\n";
        }
        if (mapped.size() > 20) {
            msg += wxString::Format("... and %d more\n", (int)mapped.size() - 20);
        }
        msg += "\nSave the sequence to keep the new names.";
        CallAfter([this, msg]() { wxMessageBox(msg, "Renamed Models", wxOK | wxICON_INFORMATION, this); });
    }

    bool cancelled = false;

    spdlog::debug("CheckForValidModels: building model list.");

    std::vector<std::string> AllNames;
    std::vector<std::string> ModelNames;
    for (const auto& it : AllModels) {
        if (it.second != nullptr) {
            AllNames.push_back(it.first);
            if (it.second->GetDisplayAs() != DisplayAsType::ModelGroup) {
                ModelNames.push_back(it.first);
            }
        }
    }

    spdlog::debug("CheckForValidModels: Remove models that already exist.");

    std::vector<std::string> missingModels;
    bool ringBell = _promptBatchRenderIssues;

    if ((!_renderMode && !_checkSequenceMode) || _promptBatchRenderIssues) {
        MissingModelScan scan = ScanForMissingModels();
        missingModels = std::move(scan.missing);
        AllNames = std::move(scan.availableNames);
        ModelNames = std::move(scan.availableModels);
    }

    bool mapall = false;
    if (missingModels.size() > 7) {
        std::string seqName = "No Name";
        if (CurrentSeqXmlFile != nullptr) {
            seqName = CurrentSeqXmlFile->GetFullName();
        }
        std::string missings;
        for (const auto &name: missingModels) {
            missings += name + ", ";
        }
        missings.pop_back();
        missings.pop_back(); //drop last delimiter
        if (ringBell && _renderMode) {
            ringBell = false; 
            if (IsRenderBell()) {
                wxBell();
            }
        }
        auto msg = wxString::Format("The sequence you are opening '%s' contains %d models which are not in your layout (%s). We suggest you import this sequence instead. Do you want to continue to open it?", seqName, (int)missingModels.size(), missings.c_str());
        if (wxMessageBox(msg, "Many missing models in this sequence", wxYES_NO) == wxNO) {
            mapall = true;
        }
    }

    std::vector<Element*> mapLater;
    SeqElementMismatchDialog dialog(this);

    spdlog::debug("CheckForValidModels: Remmap missing models.");

    // Check each model element in the sequence
    // We do this because we can just rename them so it is easy
    // Strands, nodes and submodels are not so easy ... we have to delete them or map them
    for (int x = _sequenceElements.GetElementCount() - 1; x >= 0; x--) {
        if (ElementType::ELEMENT_TYPE_MODEL == _sequenceElements.GetElement(x)->GetType()) {

            // Find the model/model group for the element
            Element *el = _sequenceElements.GetElement(x);
            ModelElement* me = static_cast<ModelElement*>(el);
            if (me != nullptr) {
                std::string name = me->GetModelName();
                Model* m = AllModels[name];

                // If model is not found we need to remap
                if (m == nullptr) {
                    spdlog::debug("CheckForValidModels:    Missing model: {}.", (const char*)name.c_str());
                    if (!mapall) {
                        if (ringBell && _renderMode) {
                            ringBell = false; 
                            if (IsRenderBell()) {
                                wxBell();
                            }
                        }
                        dialog.SetMessage("'" + name + "' is not in your layout. What should happen to its effects?");
                        dialog.SetModels(ToArrayString(AllNames));
                        bool renameAlias = false;
                        if (AllNames.size() > 0) {

                            std::string mapto = "";
                            // go through all the models looking for an alias match
                            for (const auto& it : AllModels)
                            {
                                if (it.second->IsAlias(name, true)) {
                                    renameAlias = true;
                                    mapto = it.first;
                                    break;
                                } else if (it.second->IsAlias(name, false)) {
                                    // this is an alias but not a rename one
                                    mapto = it.first;                                
                                }
                            }

                            if (mapto != "") {
                                dialog.ChoiceModels->SetStringSelection(mapto);
                            }
                            // Deleting is never the answer that a stray Enter gives.
                            if (mapto != "" || dialog.RadioButtonDelete->GetValue()) {
                                dialog.RadioButtonRename->SetValue(true);
                            }
                        }
                        else {
                            dialog.RadioButtonMap->SetValue(true);
                            dialog.ChoiceModels->Hide();
                            dialog.RadioButtonRename->Hide();
                            dialog.CheckBoxAddAlias->Hide();
                            dialog.Layout();
                        }
                        dialog.GetSizer()->SetSizeHints(&dialog);
                        dialog.CentreOnParent();

                        // if mapto is not blank then we can use an oldname alias to remap automagically
                        if (!renameAlias && ((!_renderMode && !_checkSequenceMode) || _promptBatchRenderIssues) && !cancelled && HasEffects(me)) {
                            if (ringBell && _renderMode) {
                                ringBell = false; 
                                if (IsRenderBell()) {
                                    wxBell();
                                }
                            }
                            while (dialog.ShowModal() == wxID_CANCEL) {
                                if (wxMessageBox("Open the sequence without '" + name + "' and the missing models after it?\n\n"
                                                 "They are removed from the open sequence with their effects. What you chose for earlier ones stays. "
                                                 "The file changes only when you save it.",
                                                 "Missing Model", wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION, this) == wxYES) {
                                    cancelled = true;
                                    break;
                                }
                            }
                        }
                    }

                    if (cancelled || (!_promptBatchRenderIssues && (_renderMode || _checkSequenceMode)) || !HasEffects(me) || (!mapall && dialog.RadioButtonDelete->GetValue())) {
                        // Just delete the element from the sequence we are opening
                        spdlog::debug("Sequence Element Mismatch: deleting '{}'", (const char*)name.c_str());
                        _sequenceElements.DeleteElement(name);
                    }
                    else if (mapall || dialog.RadioButtonMap->GetValue()) {
                        // add it to the list of things we will map later
                        spdlog::debug("Sequence Element Mismatch: map later '{}'", (const char*)name.c_str());
                        mapLater.push_back(me);
                    }
                    else {
                        // change the name of the element to the new name
                        std::string newName = dialog.ChoiceModels->GetStringSelection().ToStdString();
                        if (newName != "") {
                            spdlog::debug("Sequence Element Mismatch: rename '{}' to '{}'", (const char*)name.c_str(), (const char*)newName.c_str());
                            // This does not seem to be necessary and it has some bad side effects such as removing the model from all views
                            //_sequenceElements.DeleteElement(newName);
                            _sequenceElements.GetElement(x)->SetName(newName);
                            if (AllModels[newName] == nullptr) {
                                spdlog::critical("Sequence Element Mismatch: rename '{}' to '{}' AllModels[newName] returned nullptr ... this is going to crash", (const char*)name.c_str(), (const char*)newName.c_str());
                            }
                            ((ModelElement*)_sequenceElements.GetElement(x))->Init(*AllModels[newName]);
                            Remove(AllNames, newName);
                            Remove(ModelNames, newName);
                            if (dialog.CheckBoxAddAlias->IsChecked() && AllModels[newName] != nullptr &&
                                !AllModels[newName]->IsAlias("oldname:" + name)) {
                                AllModels[newName]->AddAlias("oldname:" + name);
                                UnsavedRgbEffectsChanges = { true, "model rename alias added" };
                                spdlog::debug("Sequence Element Mismatch: added alias 'oldname:{}' to '{}'", (const char*)name.c_str(), (const char*)newName.c_str());
                            }
                        }
                        else {
                            spdlog::error("Sequence Element Mismatch: rename '{}' to '{}' tried to rename to blank.", (const char*)name.c_str(), (const char*)newName.c_str());
                        }
                    }
                }
            }
        }
    }

    spdlog::debug("CheckForValidModels: Prepare for map later.");

    std::vector<Element*> toMap;
    std::vector<Element*> ignore;

    // build the list of models to map
    for (const auto& a : mapLater) {
        toMap.push_back(a);
    }
    mapLater.clear();

    do {
        // If we have something to map ask the user to do so
        if (!toMap.empty()) {

            // we only map at the model level so we need to build a list of them only
            std::vector<Element*> modelElements;
            for (const auto& it : toMap) {
                Element* me = it;
                if (it->GetType() == ElementType::ELEMENT_TYPE_SUBMODEL) {
                    auto sme = dynamic_cast<SubModelElement*>(it);
                    if (sme != nullptr) {
                        me = sme->GetModelElement();
                    }
                }

                if (std::find(modelElements.begin(), modelElements.end(), me) == modelElements.end()) {
                    modelElements.push_back(me);
                }
            }

            ImportXLights(_sequenceElements, modelElements, wxFileName(), false, false, true, true);

            for (const auto& it : toMap) {
                if (it->GetType() == ElementType::ELEMENT_TYPE_MODEL) {
                    _sequenceElements.DeleteElement(it->GetName());
                }
                else if (it->GetType() == ElementType::ELEMENT_TYPE_SUBMODEL) {
                    SubModelElement* sme = dynamic_cast<SubModelElement*>(it);
                    if (sme != nullptr) {
                        sme->GetModelElement()->RemoveSubModel(sme->GetName());
                    }
                }
            }
        }

        toMap.clear();

        // Now we go through everything again ... but we also look at strands and submodels and nodes
        for (int x = _sequenceElements.GetElementCount() - 1; x >= 0; x--) {

            if (ElementType::ELEMENT_TYPE_MODEL == _sequenceElements.GetElement(x)->GetType()) {

                std::string name = _sequenceElements.GetElement(x)->GetModelName();
                ModelElement* el = dynamic_cast<ModelElement*>(_sequenceElements.GetElement(x));
                if (el != nullptr) {
                    Model* m = AllModels[name];

                    // model still doesnt exist
                    if (m == nullptr) {
                        // If we have effects at any level
                        if (((!_renderMode && !_checkSequenceMode) || _promptBatchRenderIssues) && HasEffects(el)) {
                            if (ringBell && _renderMode) {
                                ringBell = false; 
                                if (IsRenderBell()) {
                                    wxBell();
                                }
                            }
                            HandleChoices(this, AllNames, ModelNames, el,
                                "Model " + name + " does not exist in your layout.\n"
                                + "How should we handle this?",
                                toMap, ignore, mapall);
                        }
                        else {
                            // no effects at any level so just remove it
                            spdlog::debug("Sequence Element Mismatch 2: deleting '{}'", (const char*)name.c_str());
                            _sequenceElements.DeleteElement(name);
                        }
                    }
                    else if (m->GetDisplayAs() == DisplayAsType::ModelGroup) {
                        bool hasStrandEffects = false;
                        bool hasNodeEffects = false;
                        for (int l = 0; l < el->GetStrandCount(); l++) {
                            StrandElement* sl = el->GetStrand(l);
                            for (int l2 = 0; l2 < (int)sl->GetEffectLayerCount(); l2++) {
                                if (sl->GetEffectLayer(l2)->GetEffectCount() > 0) {
                                    hasStrandEffects = true;
                                }
                            }
                            for (int n = 0; n < sl->GetNodeLayerCount(); n++) {
                                if (sl->GetNodeLayer(n)->GetEffectCount()) {
                                    hasNodeEffects = true;
                                }
                            }
                        }
                        for (const auto& a : ignore) {
                            if (el == a) {
                                hasNodeEffects = false;
                                hasStrandEffects = false;
                            }
                        }
                        if (((!_renderMode && !_checkSequenceMode) || _promptBatchRenderIssues) && (hasNodeEffects || hasStrandEffects)) {
                            if (ringBell && _renderMode) {
                                ringBell = false; 
                                if (IsRenderBell()) {
                                    wxBell();
                                }
                            }
                            HandleChoices(this, AllNames, ModelNames, el,
                                "Model " + name + " is a Model Group but has Node/Strand effects.\n"
                                + "How should we handle this?",
                                toMap, ignore, mapall);
                        }
                    }
                    else {
                        for (int x1 = 0; x1 < el->GetSubModelAndStrandCount(); x1++) {
                            SubModelElement* sme = el->GetSubModel(x1);
                            if (sme != nullptr &&
                                dynamic_cast<StrandElement*>(sme) == nullptr &&
                                m->GetSubModel(sme->GetName()) == nullptr) {
                                // Check for an oldname alias match — auto-remap silently without prompting
                                bool submodelRenameAlias = false;
                                for (int z = 0; z < m->GetNumSubModels(); z++) {
                                    Model* sm = m->GetSubModel(z);
                                    if (sm != nullptr && sm->IsAlias(sme->GetName(), true)) {
                                        // Only silently remap if the target name doesn't already exist in
                                        // the sequence — never delete an existing row or its effects.
                                        if (el->GetSubModel(sm->GetName(), false) == nullptr) {
                                            spdlog::debug("CheckForValidModels: auto-renamed submodel '{}' to '{}' via alias",
                                                sme->GetName(), sm->GetName());
                                            sme->SetName(sm->GetName());
                                            submodelRenameAlias = true;
                                        }
                                        break;
                                    }
                                }
                                if (!submodelRenameAlias) {
                                    std::vector<std::string> AllSMNames;
                                    std::vector<std::string> ModelSMNames;
                                    for (int z = 0; z < m->GetNumSubModels(); z++) {
                                        AllSMNames.push_back(m->GetSubModel(z)->GetName());
                                        ModelSMNames.push_back(m->GetSubModel(z)->GetName());
                                    }
                                    if ((!_renderMode && !_checkSequenceMode) || _promptBatchRenderIssues) {
                                        int priorCnt = el->GetSubModelAndStrandCount();
                                        if (ringBell && _renderMode) {
                                            ringBell = false;
                                            if (IsRenderBell()) {
                                                wxBell();
                                            }
                                        }
                                        HandleChoices(this, AllSMNames, ModelSMNames, sme,
                                            "SubModel " + sme->GetName() + " of Model " + m->GetName() + " does not exist.\n"
                                            + "How should we handle this?",
                                            toMap, ignore, mapall);
                                        // if count after is less than the count before then the submodel list is shorter, so rewind the index
                                        if (priorCnt != el->GetSubModelAndStrandCount()) {
                                            --x1;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    } while (!toMap.empty());

    _matchedChangeCount = _sequenceElements.GetChangeCount();
}

void xLightsFrame::LoadAudioData(SequenceFile& xml_file)
{
    // abort any in progress render ... as it may be using any already open media
    if (xml_file.GetMedia() != nullptr) {
        AbortRender();
    }

    mMediaLengthMS = xml_file.GetSequenceDurationMS();

    if (xml_file.GetSequenceType() == "Media") {
        int musicLength = 0;
        mediaFilename = "";
        if (xml_file.GetMedia() == nullptr) {
            mediaFilename = xml_file.GetMediaFile();
            ObtainAccessToURL(mediaFilename);
            if (mediaFilename.empty() || !FileExists(mediaFilename) || !wxIsReadable(mediaFilename)) {
                SeqSettingsDialog setting_dlg(this, &xml_file, &_sequenceElements, mediaDirectories, wxT(""), wxEmptyString);
                setting_dlg.Fit();
                int ret_val = setting_dlg.ShowModal();

                mediaFilename = xml_file.GetMediaFile();

                if (xml_file.GetMedia() != nullptr) {
                    mediaFilename = xml_file.GetMedia()->FileName();
                    ObtainAccessToURL(mediaFilename);
                    if (xml_file.GetMedia() != nullptr && xml_file.GetMedia()->GetFrameInterval() < 0) {
                        xml_file.GetMedia()->SetFrameInterval(xml_file.GetFrameMS());
                    }
                    SetAudioControls();
                }

                if (ret_val == NEEDS_RENDER) {
                    RenderAll();
                }
            }
        }
        else {
            mediaFilename = xml_file.GetMediaFile();
            ObtainAccessToURL(mediaFilename);
        }

        if (!mediaFilename.empty()) {
            wxString error;
            musicLength = mainSequencer->PanelWaveForm->OpenfileMedia(xml_file.GetMedia(), error);
            if (musicLength <= 0) {
                DisplayWarning(wxString::Format("Media File Missing or Corrupted %s.\n\nDetails: %s", mediaFilename, error).ToStdString());
            }
            else {
                sequenceVideoPanel->SetMediaPath(mediaFilename);
            }
        }
        else if (xml_file.GetSequenceType() == "Media") {
            DisplayWarning("Media File must be specified");
        }

        if (mMediaLengthMS == 0) {
            mMediaLengthMS = musicLength;
        }
    }

    mainSequencer->PanelTimeLine->SetTimeLength(std::max(mMediaLengthMS, _sequenceElements.GetMaxEffectEndTimeMS()));
    mainSequencer->PanelTimeLine->Initialize();
    int maxZoom = mainSequencer->PanelTimeLine->GetMaxZoomLevel();
    mainSequencer->PanelTimeLine->SetFitZoom();  // default: sequence fills the full viewport
    mainSequencer->PanelWaveForm->SetZoomLevel(maxZoom);
    mainSequencer->PanelTimeLine->RaiseChangeTimeline();  // force refresh when new media is loaded
    mainSequencer->PanelWaveForm->UpdatePlayMarker();
}

void xLightsFrame::LoadSequencer(SequenceFile& xml_file, pugi::xml_document& doc)
{


    spdlog::debug("Load sequence {}", (const char*)xml_file.GetFullPath().c_str());

    // LoadSequencerFile below clears and rebuilds every Element/Effect/SettingsMap.
    // A background render job spun up between CloseSequence's abort and now (e.g. the
    // converted-file RenderAll / settings-dialog paths) would still be reading those
    // objects while we free them -> heap corruption / crash (bucket d7ec0a8bbc).
    // Drain any in-flight render before touching _sequenceElements. LoadSequencerFile
    // itself does not pump the event loop, so no new render can start mid-rebuild.
    AbortRender();

    PushTraceContext();
    AddTraceMessage("loading");

    // The shared, wx-free load: frequency, views manager, LoadSequencerFile,
    // AdjustEffectSettingsForVersion, CheckForValidModels (overridden below for
    // the interactive remap dialog), PrepareViews / PopulateRowInformation, mark
    // loaded, ValueCurve wiring — the steps every host runs in this order. See
    // xLightsShowContext::LoadSequenceElements.
    mainSequencer->ResetSeqFilter();
    if (!LoadSequenceElements(xml_file, doc)) {
        spdlog::warn("LoadSequencer: failed to load {}", (const char*)xml_file.GetFullPath().c_str());
        PopTraceContext();
        return;
    }

    // Loading adds rows for models the saved view lists but the sequence lacks.
    // Nobody edited anything, so that alone does not show the unsaved dot. Set
    // here, because the dialogs below can edit the sequence.
    if (mSavedChangeCount == _matchedChangeCount) {
        _selectionChangeCount = _sequenceElements.GetChangeCount();
    }

    // Desktop UI on top of the shared load:
    SetFrequency(xml_file.GetFrequency()); // also refreshes the timeline/waveform panels
    mainSequencer->PanelTimeLine->SyncTagsFrom(_sequenceElements);

    // Sync jukebox UI from sequence data
    if (GetJukeboxPanel()) {
        GetJukeboxPanel()->SyncFromData(xml_file.GetJukeboxButtons());
    }

    Menu_Settings_Sequence->Enable(true);

    spdlog::debug("Loading the audio data");
    LoadAudioData(xml_file);

    mainSequencer->PanelEffectGrid->SetSequenceElements(&_sequenceElements);
    mainSequencer->PanelEffectGrid->SetTimeline(mainSequencer->PanelTimeLine);

    spdlog::debug("Updating the timeline");
    mainSequencer->PanelTimeLine->SetSequenceEnd(CurrentSeqXmlFile->GetSequenceDurationMS());

    spdlog::debug("Updating the house preview");
    _housePreviewPanel->SetDurationFrames(CurrentSeqXmlFile->GetSequenceDurationMS() / CurrentSeqXmlFile->GetFrameMS());
    _sequenceElements.SetSequenceEnd(CurrentSeqXmlFile->GetSequenceDurationMS());
    ResizeAndMakeEffectsScroll();
    ResizeMainSequencer();
    mainSequencer->PanelEffectGrid->Refresh();
    _modelPreviewPanel->Refresh();
    _housePreviewPanel->Refresh();
    m_mgr->Update();

    _coloursPanel->UpdateColourButtons(true, this);

    spdlog::debug("Sequence all loaded.");

    // Runs every time, including during a batch render where the popups it may
    // show are suppressed (_promptBatchRenderIssues false) - it still needs to
    // report into the progress dialog's Issues column (see ValidateEffectAssets).
    // The Batch Render dialog can turn it off for a batch (it stats every
    // referenced file, which is slow on network/cloud show folders).
    if (!_checkSequenceMode && (!_renderMode || _batchRenderValidateAssets)) {
        ValidateEffectAssets();
    }

    PopTraceContext();
}

void xLightsFrame::Zoom(wxCommandEvent& event)
{
    if (event.GetInt() == ZOOM_IN) {
        mainSequencer->PanelTimeLine->ZoomIn();
    }
    else {
        mainSequencer->PanelTimeLine->ZoomOut();
    }
}

void xLightsFrame::Scrub(wxCommandEvent& event)
{
    if (CurrentSeqXmlFile == nullptr || _seqData.FrameTime() == 0 || _seqData.NumFrames() == 0) {
        return;
    }

    // stop any playing so we can scrub
    playType = PLAY_TYPE_STOPPED;

    const int ms = std::clamp(event.GetInt(), 0, CurrentSeqXmlFile->GetSequenceDurationMS());
    const int frame = std::min(ms / static_cast<int>(_seqData.FrameTime()), static_cast<int>(_seqData.NumFrames()) - 1);
    RenderScrubFrame(ms, frame);
}

void xLightsFrame::StepSequenceFrame(int direction)
{
    if (CurrentSeqXmlFile == nullptr || mRendering || playType == PLAY_TYPE_MODEL) {
        return;
    }

    const int frameMS = static_cast<int>(_seqData.FrameTime());
    const int frameCount = static_cast<int>(_seqData.NumFrames());
    if (frameMS <= 0 || frameCount <= 0) {
        return;
    }

    auto* timeline = mainSequencer->PanelTimeLine;
    const bool paused = playType == PLAY_TYPE_MODEL_PAUSED;
    const int markerMS = timeline->GetCurrentPlayMarkerMS();
    const int currentMS = paused && markerMS >= 0 ? markerMS : timeline->GetSelectedPositionStartMS();
    const int frame = std::clamp(std::max(0, currentMS) / frameMS + direction, 0, frameCount - 1);
    SeekToFrame(frame * frameMS, false);
}

void xLightsFrame::RenderScrubFrame(int ms, int frame, bool sendOutput)
{
    for (auto &f : _fps) {
        f = -1;
    }
    playCurFrame = -1;
    mainSequencer->UpdateTimeDisplay(ms, _fps);

    sequenceVideoPanel->UpdateVideo(ms);

    // have the frame, copy from SeqData. The output timer isn't running, so send it from here.
    if (sendOutput) {
        const bool outputting = _outputManager.IsOutputting();
        if (outputting) {
            _outputManager.StartFrame(GetPlaybackClockMS());
        }
        TimerOutput(frame);
        if (outputting) {
            _outputManager.EndFrame();
        }
    }
    if (playModel != nullptr && !AllModels.IsModelValid(playModel)) {
        playModel = nullptr;
    }
    if (playModel != nullptr) {
        playModel->SetNodeColorsFromFrame(&_seqData[frame][0], _seqData.NumChannels());
        _modelPreviewPanel->setCurrentFrameTime(ms);
        ReplayPreviewFrames(*playModel, *_modelPreviewPanel, _seqData, ms,
                            [this](uint32_t t) { _modelPreviewPanel->setCurrentFrameTime(t); });
        playModel->DisplayEffectOnWindow(_modelPreviewPanel, mPointSize);
    }
    _housePreviewPanel->GetModelPreview()->Render(ms, _seqData, frame);
    for (const auto& it : PreviewWindows) {
        ModelPreview* preview = it;
        if (preview->GetActive()) {
            preview->Render(ms, _seqData, frame);
        }
    }
}

void xLightsFrame::Scroll( wxCommandEvent& event)
{
    int position = mainSequencer->ScrollBarEffectsHorizontal->GetThumbPosition();
    int ts = mainSequencer->ScrollBarEffectsHorizontal->GetThumbSize() / 10;
    if (ts ==0) {
        ts = 1;
    }
    if(event.GetInt() == SCROLL_LEFT)
    {
        if (position > 0) {
            position -= ts;
        }
    }
    else
    {
        position += ts;
        if (position >= mainSequencer->ScrollBarEffectsHorizontal->GetRange()) {
            position = mainSequencer->ScrollBarEffectsHorizontal->GetRange() - 1;
        }
    }
    mainSequencer->ScrollBarEffectsHorizontal->SetThumbPosition(position);
    wxCommandEvent eventScroll(EVT_HORIZ_SCROLL);
    mainSequencer->HorizontalScrollChanged(eventScroll);
    mainSequencer->PanelEffectGrid->HorizontalScrolled();
}

void xLightsFrame::TimeSelected( wxCommandEvent& event)
{
    auto* timeline = mainSequencer->PanelTimeLine;
    const auto* source = event.GetEventObject();
    if (source == timeline || source == mainSequencer->PanelWaveForm) {
        SeekToFrame(event.GetInt(), true);
        return;
    }

    timeline->SetSelectedPositionStartMS(event.GetInt());
    // timing marks are added at a parked playhead, so it has to follow the selection
    if (playType != PLAY_TYPE_MODEL && playType != PLAY_TYPE_MODEL_PAUSED && timeline->GetCurrentPlayMarkerMS() >= 0) {
        timeline->SetPlayMarkerMS(event.GetInt());
    }
    mainSequencer->PanelWaveForm->Refresh();
}

// Parks the playhead on the nearest frame and shows it, pausing playback if it is running.
// newStart makes that frame the playback start and clears the selected range.
void xLightsFrame::SeekToFrame(int timeMS, bool newStart, bool sendOutput)
{
    const int frameMS = static_cast<int>(_seqData.FrameTime());
    const int frameCount = static_cast<int>(_seqData.NumFrames());
    if (CurrentSeqXmlFile == nullptr || frameMS <= 0 || frameCount <= 0) {
        return;
    }

    if (playType == PLAY_TYPE_MODEL) {
        wxCommandEvent pauseEvent(EVT_PAUSE_SEQUENCE);
        PauseSequence(pauseEvent);
    } else if (playType == PLAY_TYPE_EFFECT || playType == PLAY_TYPE_EFFECT_PAUSED) {
        // selecting an effect loops its preview, which would draw over this frame
        SetPlayStatus(PLAY_TYPE_STOPPED);
        SetAudioControls();
    }

    auto* timeline = mainSequencer->PanelTimeLine;
    const bool paused = playType == PLAY_TYPE_MODEL_PAUSED;
    const int frame = std::min((std::max(0, timeMS) + frameMS / 2) / frameMS, frameCount - 1);
    const int targetMS = frame * frameMS;

    if (paused) {
        if (newStart) {
            playStartTime = targetMS;
            playEndTime = CurrentSeqXmlFile->GetSequenceDurationMS();
        }
        playOffsetTime = targetMS - playStartTime;
        playStartMS = GetPlaybackClockMS() - playOffsetTime;
        steppedPastPlayEnd = targetMS >= playEndTime;
        if (CurrentSeqXmlFile->GetSequenceType() == "Media") {
            AudioManager* playAudio = GetPlaybackAudio();
            if (playAudio != nullptr && SeekPlaybackAudio(playAudio, targetMS)) {
                playAudio->Pause(); // so that resuming plays it, even if it was stopped past its end
            }
        }
    }
    if (newStart) {
        timeline->SetPlayRangeStartMS(paused ? targetMS : -1);
    }
    if (!paused || newStart) {
        const int endMS = timeline->GetSelectedPositionEndMS();
        timeline->SetSelectedPositionStartMS(targetMS);
        const bool keepRange = !newStart && endMS > targetMS;
        if (keepRange) {
            timeline->SetSelectedPositionEndMS(endMS);
        }
        mainSequencer->UpdateSelectedDisplay(keepRange ? endMS - targetMS : 0);
        playSelectionStartMS = timeline->GetSelectedPositionStartMS();
        playSelectionEndMS = timeline->GetSelectedPositionEndMS();
    }

    timeline->EnsureTimeVisible(targetMS, targetMS);
    timeline->SetPlayMarkerMS(targetMS);
    mainSequencer->PanelWaveForm->UpdatePlayMarker();
    mainSequencer->PanelEffectGrid->ForceRefresh();
    _housePreviewPanel->SetPositionFrames(frame);
    if (mRendering) {
        mainSequencer->UpdateTimeDisplay(targetMS, _fps);
    } else {
        RenderScrubFrame(targetMS, frame, sendOutput);
    }
}

// Audio ignores a seek past its end. There it is stopped instead, and the clock drives playback.
bool xLightsFrame::SeekPlaybackAudio(AudioManager* audio, int ms)
{
    if (ms >= audio->LengthMS()) {
        audio->Stop();
        return false;
    }
    audio->Seek(ms);
    return true;
}

void xLightsFrame::MousePositionUpdated( wxCommandEvent& event)
{
    if (mainSequencer) {
        TimeLine* timeline = mainSequencer->PanelTimeLine;
        const int drawnPosition = timeline->GetMousePosition();
        timeline->SetMousePositionMS(event.GetInt());
        if (timeline->GetMousePosition() == drawnPosition && mainSequencer->PanelWaveForm->IsSelectedEffectDrawn()) {
            // painting the waveform also moves the zoom marker to the mouse, and a click may have moved it away since
            if (_timelineZooming == 1) {
                timeline->SetZoomMarkerMS(timeline->GetAbsoluteTimeMSfromPosition(drawnPosition));
            }
            return;
        }
        timeline->Update(); // only paints if a drag has just changed the selection
        mainSequencer->PanelWaveForm->Refresh();
        mainSequencer->PanelWaveForm->Update();
    }
}

void xLightsFrame::RowHeadingsChanged( wxCommandEvent& event)
{
    wxString s = event.GetString();
    if ("" != s) {
        for (const auto& it : AllModels) {
            if (it.second->GetDisplayAs() == DisplayAsType::ModelGroup && s == it.first) {
                ModelGroup* mg = dynamic_cast<ModelGroup*>(it.second);
                if (mg != nullptr) {
                    const auto& names = mg->ModelNames();
                    std::string modelString;
                    for (size_t i = 0; i < names.size(); i++) {
                        if (i > 0) modelString += ',';
                        modelString += names[i];
                    }
                    _sequenceElements.AddMissingModelsToSequence(modelString, false);
                }
            }
        }
    }
    displayElementsPanel->RowsChanged();
    DoForceSequencerRefresh();
}

void xLightsFrame::WindowResized( wxCommandEvent& event)
{
    ResizeAndMakeEffectsScroll();
    ResizeMainSequencer();
}

void xLightsFrame::ResizeAndMakeEffectsScroll()
{
    wxSize s;

    int w = effectsPnl->GetSize().GetWidth();
    int h = effectsPnl->GetSize().GetHeight();
    if(w>10 && h>50)
    {
        // Below the row of buttons, whose height depends on the scaling. Same margin at the bottom as on the left.
        effectsPnl->Layout();
        const wxPoint pos = EffectsPanel1->GetPosition();
        s = wxSize(std::max(w - 2 * pos.x, 1), std::max(h - pos.y - pos.x, 1));
    }
    else
    {
        s = wxSize(200,200);
    }

    EffectsPanel1->SetSize(s);
    EffectsPanel1->SetMinSize(s);
    EffectsPanel1->SetMaxSize(s);


    EffectsPanel1->EffectChoicebook->SetSize(s);
    EffectsPanel1->EffectChoicebook->SetMinSize(s);
    EffectsPanel1->EffectChoicebook->SetMaxSize(s);

    // TopEffectsPanel::OnResize does not skip the size event, so nothing else
    // places the row of buttons again once the panel has its real size.
    effectsPnl->Layout();

    EffectsPanel1->Refresh();
    EffectsPanel1->EffectChoicebook->Refresh();

    // Make effects window scroll by updating its container size
    wxScrolledWindow* sw = (wxScrolledWindow*)EffectsPanel1->EffectChoicebook->GetPage(EffectsPanel1->EffectChoicebook->GetSelection());
    sw->FitInside();
    sw->SetScrollRate(5, 5);
    sw->Refresh();

}

void xLightsFrame::ResizeMainSequencer()
{
    // Set max rows to determine correct row information size
    _sequenceElements.SetMaxRowsDisplayed(mainSequencer->PanelRowHeadings->GetMaxRows());
    // Also refills the visible rows, and pulls the first one back if more rows now fit
    int scroll = _sequenceElements.SetFirstVisibleModelRow(_sequenceElements.GetFirstVisibleModelRow());
    mainSequencer->PanelEffectGrid->ScrollBy(scroll);

    mainSequencer->PanelWaveForm->Refresh();
    mainSequencer->PanelTimeLine->Refresh();
    mainSequencer->PanelRowHeadings->Refresh();
    mainSequencer->ScrollBarEffectsHorizontal->Refresh();
    mainSequencer->ScrollBarEffectsVertical->Refresh();

    colorPanel->Refresh();
    mainSequencer->UpdateEffectGridVerticalScrollBar();
}

void xLightsFrame::OnPanelSequencerPaint(wxPaintEvent& event)
{
    if (mainSequencer != nullptr) {
        mainSequencer->ScrollBarEffectsHorizontal->Update();
    }
    // wxAuiManager now Bind()s its own OnPaint on the managed window (PanelSequencer)
    // instead of PushEventHandler()ing itself ahead of it. Skip so the paint event
    // still reaches wxAuiManager::OnPaint, which draws the pane captions/borders/buttons.
    event.Skip();
}

void xLightsFrame::UnselectedEffect(wxCommandEvent& event) {
    UnselectEffect();
}

void xLightsFrame::UnselectEffect(){
    if (playType != PLAY_TYPE_MODEL && playType != PLAY_TYPE_MODEL_PAUSED) {
        SetPlayStatus(PLAY_TYPE_STOPPED);
        playStartTime = -1;
        playEndTime = -1;
        playStartMS = -1;
        _outputManager.AllOff(); // Force clear all outputs just in case we are sending data
    }
    sEffectAssist->SetPanel(nullptr);
    selectedEffect = nullptr;
    _panelEditCoalescer.EndBurst();
    selectedEffectName = "";
    selectedEffectString = "";
    selectedEffectPalette = "";
    _selectedEffectTextIncomplete = false;
    _panelsNeedSaving = false;
    _modelPreviewPanel->Refresh();
    _housePreviewPanel->Refresh();
    mainSequencer->PanelEffectGrid->UnselectEffect(false);
}

void xLightsFrame::ClearEffectSelectionForDocumentChange() {
    if (selectedEffect == nullptr) {
        return;
    }
    _panelEditCoalescer.EndBurst();
    sEffectAssist->SetPanel(nullptr);
    selectedEffect = nullptr;
    selectedEffectName = "";
    selectedEffectString = "";
    selectedEffectPalette = "";
    _selectedEffectTextIncomplete = false;
    _panelsNeedSaving = false;
    // ClearSelection, not UnselectEffect: that one's event would land in
    // UnselectEffect above and stop playback.
    if (mainSequencer != nullptr) {
        mainSequencer->PanelEffectGrid->ClearSelection();
    }
}

void xLightsFrame::ClearEffectSelectionIfRemoved() {
    if (selectedEffect == nullptr || _sequenceElements.IsValidEffect(selectedEffect)) {
        return;
    }
    // IsValidEffect leaves timing tracks out.
    for (size_t i = 0; i < _sequenceElements.GetElementCount(); ++i) {
        Element* e = _sequenceElements.GetElement(i);
        if (e->GetType() == ElementType::ELEMENT_TYPE_TIMING && e->IsEffectValid(selectedEffect)) {
            return;
        }
    }
    ClearEffectSelectionForDocumentChange();
}

void xLightsFrame::ReloadSelectedEffectPanels() {
    if (selectedEffect == nullptr || !_sequenceElements.IsValidEffect(selectedEffect)) {
        return;
    }
    // The panels still show the effect as it was; their next edit would write
    // all of it back over whatever changed it.
    _panelEditCoalescer.EndBurst();
    Effect* effect = selectedEffect;
    SetEffectControls(effect->GetParentEffectLayer()->GetParentElement()->GetFullName(),
                      effect->GetEffectName(), effect->GetSettings(), effect->GetPaletteMap(),
                      effect->GetStartTimeMS(), effect->GetEndTimeMS(), true);
    selectedEffectName = effect->GetEffectName();
    NoteSelectedEffectText();
    if (m_mgr->GetPane("EffectAssist").IsShown()) {
        sEffectAssist->ForceRefresh();
    }
}

// False in AC mode, during Render All and without a sequence, for example. The
// panels' text then lacks most settings: never write it into an effect.
bool xLightsFrame::AreEffectPanelsEnabled() const {
    return blendingPanel->BitmapButton_CheckBox_LayerMorph->IsEnabled();
}

// Keeps the panels' text, so the settings timer can see what is edited.
void xLightsFrame::NoteSelectedEffectText() {
    selectedEffectString = GetEffectTextFromWindows(selectedEffectPalette);
    _selectedEffectTextIncomplete = !AreEffectPanelsEnabled();
    _panelsNeedSaving = false;
}

void xLightsFrame::SavePanelsOnceEnabled(const Effect* effect) {
    // Only the selected effect: the settings timer saves the panels into that one.
    if (effect != nullptr && effect == selectedEffect && !AreEffectPanelsEnabled()) {
        _selectedEffectTextIncomplete = false;
        _panelsNeedSaving = true;
    }
}

void xLightsFrame::ReloadAndSettleSelectedEffectPanels() {
    if (selectedEffect == nullptr || !_sequenceElements.IsValidEffect(selectedEffect)) {
        return;
    }
    ReloadSelectedEffectPanels();
    // Both of these are otherwise only posted. The panels must settle before
    // their text is taken as the baseline: validating can clear or disable
    // controls, and the settings timer would save that as an edit.
    SetEffectControlsApplyLast(selectedEffect->GetSettings());
    auto* panel = dynamic_cast<xlEffectPanel*>(EffectsPanel1->GetSelectedPanel());
    if (panel != nullptr) {
        panel->ValidateWindow();
    }
    NoteSelectedEffectText();
}

void xLightsFrame::RefreshPanelsAfterBulkEdit() {
    // Deferred: a reload can rebuild the control whose menu handler called this.
    CallAfter([this]() {
        if (EffectsPanel1 == nullptr || CurrentSeqXmlFile == nullptr) {
            return;
        }
        auto* panel = dynamic_cast<xlEffectPanel*>(EffectsPanel1->GetSelectedPanel());
        if (panel == nullptr || !panel->ReloadAfterBulkEdit() ||
            selectedEffect == nullptr || !_sequenceElements.IsValidEffect(selectedEffect)) {
            ValidatePanels();
            return;
        }
        ReloadAndSettleSelectedEffectPanels();
    });
}

void xLightsFrame::EffectChanged(wxCommandEvent& event)
{
    Effect* effect = (Effect*)event.GetClientData();
    // Effect Assist can lag behind the selection: its effect may be gone, or
    // not be the selected one.
    if (!_sequenceElements.IsValidEffect(effect)) {
        return;
    }
    if (effect != selectedEffect) {
        // The panels are saved into the selected effect: don't load another one.
        if (!_suspendRender) {
            RenderEffectForModel(effect->GetParentEffectLayer()->GetParentElement()->GetModelName(),
                                 effect->GetStartTimeMS(), effect->GetEndTimeMS());
        }
        return;
    }
    SetEffectControls(effect->GetParentEffectLayer()->GetParentElement()->GetFullName(),
                      effect->GetEffectName(), effect->GetSettings(), effect->GetPaletteMap(),
                      effect->GetStartTimeMS(), effect->GetEndTimeMS(), true);
    selectedEffectString = "";  // force update to effect rendering
    SavePanelsOnceEnabled(effect);
}

// flags something has changed in an effect but does not send the effect
void xLightsFrame::EffectUpdated(wxCommandEvent& event)
{
    if (selectedEffect != nullptr) {
        // For canvas mode the timing panel needs to know how many layers are under this effect
        int layers = selectedEffect->GetParentEffectLayer()->GetParentElement()->GetEffectLayerCount();
        int start = selectedEffect->GetParentEffectLayer()->GetLayerNumber() + 1;
		std::vector<int> effectLayers = selectedEffect->GetParentEffectLayer()->GetParentElement()->GetLayersWithEffectsByTime(selectedEffect->GetStartTimeMS(), selectedEffect->GetEndTimeMS());
        if (start > layers) start = -1;
        blendingPanel->SetLayersBelow(start, layers, effectLayers, _sequenceElements.SupportsModelBlending());
    }
}

void xLightsFrame::SelectedEffectChanged(SelectedEffectChangedEvent& event)
{
    EffectSettingsTimer.Start(25);

    // prevent re-entry notification of effect selected changed
    static bool reentry = false;
    if (reentry) {
        return;
    }
    reentry = true;

    if (event.effect != nullptr) {
        _panelEditCoalescer.EndBurst();
    }

    

    bool OnlyChoiceBookPage = event.effect==nullptr?true:false;
    Effect* effect = nullptr;
    if(OnlyChoiceBookPage)
    {
        // Switching the effect *type* in the choicebook doesn't change which
        // grid effect (and therefore which model/group) is selected, so keep
        // resolving Buffer/Blending styles against that model rather than
        // resetting them to the modelless defaults.
        Model* model = selectedEffect != nullptr
            ? GetModel(selectedEffect->GetParentEffectLayer()->GetParentElement()->GetModelName())
            : nullptr;

        int pageIndex = event.GetInt();
        // Dont change page if it is already on correct page
        if (EffectsPanel1->EffectChoicebook->GetSelection()!=pageIndex) {
            EffectsPanel1->SetEffectType(pageIndex);
            wxString effectName = EffectsPanel1->EffectChoicebook->GetChoiceCtrl()->GetStringSelection();
            ResetPanelDefaultSettings(effectName, model, true);
            EffectsPanel1->SetEffectPanelStatus(model, effectName, 0, 0);
        } else {
            const wxString eff = EffectsPanel1->EffectChoicebook->GetChoiceCtrl()->GetStringSelection();
            // updateBtn=true means the event came from the choicebook dropdown
            // (wxEVT_CHOICEBOOK_PAGE_CHANGED only fires on an actual change), so
            // a reset is appropriate. When updateBtn=false the source is the
            // toolbar button — clicking/dragging the SAME effect that is already
            // selected should NOT wipe the user's current panel settings.
            if (event.updateBtn || eff == "Moving Head") {
                ResetPanelDefaultSettings(eff, model, true);
            }
            // Populate dynamic choices (timing tracks, effect-driven options) whenever
            // the panel switches, even when no grid effect is selected.
            EffectsPanel1->SetEffectPanelStatus(model, eff, 0, 0);
            event.updateUI = false;
        }
    }
    else
    {
        Element* element = _sequenceElements.GetElement(event._elementName);
        if (element != nullptr)
        {
            if (event._node != -1)
            {
                StrandElement* se = (StrandElement*)element;
                NodeLayer* nodeLayer = se->GetNodeLayer(event._node - 1); // not sure why -2
                if (nodeLayer != nullptr)
                {
                    // The +1 guarantees we get the right one
                    effect = nodeLayer->GetEffectAtTime(event._startTime + 1);
                }
                else
                {
                    spdlog::error("SelectedEffectChanged ... node layer no longer exists {} {}", event._elementName, event._node);
                }
            }
            else
            {
                EffectLayer* effectLayer = element->GetEffectLayer(event._layer - 1);
                if (effectLayer != nullptr)
                {
                    // The +1 guarantees we get the right one
                    effect = effectLayer->GetEffectAtTime(event._startTime + 1);
                }
                else
                {
                    spdlog::error("SelectedEffectChanged ... element layer no longer exists {} {}", event._elementName, event._layer);
                }
            }
        }
        else
        {
            spdlog::error("SelectedEffectChanged ... element no longer exists {}", event._elementName);
        }

        //effect = event.effect;
        wxASSERT(event.effect == effect);

        if (effect == nullptr)
        {
            spdlog::error("SelectedEffectChanged ... effect no longer exists {} {} {}ms", event._elementName, event._layer, event._startTime);
        }
        else
        {
            if (effect->GetParentEffectLayer()->GetParentElement()->GetType() != ElementType::ELEMENT_TYPE_TIMING) {
                if (event.effect != effect) {
                    spdlog::warn("SelectedEffectChanged ... effect didnt match");
                }

                // For canvas mode the timing panel needs to know how many layers are under this effect
                int layers = effect->GetParentEffectLayer()->GetParentElement()->GetEffectLayerCount();
                int start = effect->GetParentEffectLayer()->GetLayerNumber() + 1;
                std::vector<int> effectLayers = effect->GetParentEffectLayer()->GetParentElement()->GetLayersWithEffectsByTime(effect->GetStartTimeMS(), effect->GetEndTimeMS());
                if (start > layers) start = -1;
                blendingPanel->SetLayersBelow(start, layers, effectLayers, _sequenceElements.SupportsModelBlending());

                bool resetStrings = false;
                if ("Random" == effect->GetEffectName()) {
                    std::string settings, palette;
                    std::string effectName = CreateEffectStringRandom(settings, palette);
                    _sequenceElements.GetCommandExecutor().EditEffect(effect, [&](Effect& e) {
                        e.SetPalette(palette);
                        e.SetSettings(settings, false);
                        e.SetEffectName(effectName);
                        e.SetEffectIndex(effectManager.GetEffectIndex(effectName));
                    }, false);
                    resetStrings = true;
                }
                // A new effect without a palette takes the colours of the Colors panel. The reset
                // below unticks them, so hand them to the effect first and they are loaded back.
                const bool needsPalette = effect->GetPaletteMap().empty();
                if (NewEffectNeedsPanelPalette(event.isNew, *effect)) {
                    const std::string panelPalette = ToStdString(colorPanel->GetColorString());
                    _sequenceElements.GetCommandExecutor().EditEffect(effect, [&](Effect& e) {
                        e.SetPalette(panelPalette);
                    }, false);
                }
                // Always reset first: settings at their default aren't stored, so without it the
                // panels keep the last effect's values and they get written into this one.
                SetEffectControls(effect->GetParentEffectLayer()->GetParentElement()->GetFullName(),
                    effect->GetEffectName(), effect->GetSettings(), effect->GetPaletteMap(),
                    effect->GetStartTimeMS(), effect->GetEndTimeMS(), true);
                NoteSelectedEffectText();
                selectedEffect = effect;
                NoteTextOfSettledPanels(effect);

                const bool panelsEnabled = AreEffectPanelsEnabled();
                if (needsPalette || resetStrings || (panelsEnabled && effect->SettingsChanged(selectedEffectString))) { // the settings changed is necessary because there are some situations where a new effect wont render because somehow the selectedEffectString changes without triggering a render. I think it relates to effects that auto-set certain values based on the model such as faces and states
                    // Disabled panels give only part of the settings, and a linked
                    // effect passes the change on: those are real changes.
                    const bool onlySelecting = !HasSequenceEdits() && !effect->IsLinkedToSymbol() && panelsEnabled;
                    _sequenceElements.GetCommandExecutor().EditEffect(effect, [&](Effect& e) {
                        if (panelsEnabled || needsPalette) {
                            e.SetPalette(selectedEffectPalette);
                        }
                        if (panelsEnabled) {
                            e.SetSettings(selectedEffectString, true);
                        }
                    }, false);
                    if (onlySelecting) {
                        _selectionChangeCount = _sequenceElements.GetChangeCount();
                    }
                    if (!_suspendRender) {
                        RenderEffectForModel(effect->GetParentEffectLayer()->GetParentElement()->GetModelName(),
                            effect->GetStartTimeMS(),
                            effect->GetEndTimeMS());
                    }
                }

                if (playType == PLAY_TYPE_MODEL_PAUSED) {
                    DoStopSequence();
                }

                if (playType != PLAY_TYPE_MODEL) {
                    SetPlayStatus(PLAY_TYPE_EFFECT);
                    playStartTime = effect->GetStartTimeMS();
                    playEndTime = effect->GetEndTimeMS();
                    playStartMS = -1;
                    playModel = GetModel(effect->GetParentEffectLayer()->GetParentElement()->GetModelName());
                    ResetModelPreviewIfModelChanged();
                    SetAudioControls();
                }
            }
        }
    }
    if (event.updateUI || event.updateBtn) {
        RenderableEffect *eff = effectManager[EffectsPanel1->EffectChoicebook->GetSelection()];
        effectsPnl->SetDragIconBuffer(EffectIconCache::GetEffectIcon(eff));
        effectsPnl->BitmapButtonSelectedEffect->SetEffect(eff, mIconSize);
        if( effect != nullptr ) {
            UpdateEffectAssistWindow(effect, eff);
        }
        mainSequencer->PanelEffectGrid->SetFocus();
    }

    reentry = false;
}

void xLightsFrame::SelectedRowChanged(wxCommandEvent& event)
{
    mainSequencer->PanelRowHeadings->SetSelectedRow(_sequenceElements.GetVisibleRow(event.GetInt()));
    playModel = GetModel(event.GetString().ToStdString());
    ResetModelPreviewIfModelChanged();
}

void xLightsFrame::ResetModelPreviewIfModelChanged()
{
    if (playModel != _lastPlayModel) {
        _lastPlayModel = playModel;
        _modelPreviewPanel->Reset();
    }
}

void xLightsFrame::EffectDroppedOnGrid(wxCommandEvent& event)
{
    int effectIndex = EffectsPanel1->EffectChoicebook->GetSelection();
    _sequenceElements.UnSelectAllEffects();
    std::string name = EffectsPanel1->EffectChoicebook->GetPageText(effectIndex).ToStdString();
    std::string palette;
    std::string settings = GetEffectTextFromWindows(palette);
    selectedEffect = nullptr;
    Effect* last_effect_created = nullptr;

    _sequenceElements.get_undo_mgr().CreateUndoStep();
    for(size_t i=0;i<_sequenceElements.GetSelectedRangeCount();i++)
    {
        EffectLayer* el = _sequenceElements.GetSelectedRange(i)->Layer;
        if (el->GetParentElement()->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
            continue;
        }
        // Delete Effects that are in same time range as dropped effect
        el->SelectEffectsInTimeRange(_sequenceElements.GetSelectedRange(i)->StartTime,
                                     _sequenceElements.GetSelectedRange(i)->EndTime);
        el->DeleteSelectedEffects(_sequenceElements.get_undo_mgr());
        // Add dropped effect
        Effect* effect = _sequenceElements.GetCommandExecutor().AddEffect(el, name, settings, palette,
                                                                         _sequenceElements.GetSelectedRange(i)->StartTime,
                                                                         _sequenceElements.GetSelectedRange(i)->EndTime,
                                                                         EFFECT_SELECTED, false);

        // Change render buffer to Per Model for models that need it
        Model* m = AllModels[el->GetParentElement()->GetModelName()];
        if (m != nullptr && m->GetDisplayAs() == DisplayAsType::ModelGroup) {
            auto mg = dynamic_cast<ModelGroup*>(m);
            if (mg != nullptr) {
                // see if all models in the group match the desired model types
                bool all_good = true;
                for (const auto& it : mg->GetFlatModels(true, false)) {
                    if (it->GetDisplayAs() != DisplayAsType::DmxMovingHeadAdv && it->GetDisplayAs() != DisplayAsType::DmxMovingHead) {
                        all_good = false;
                        break;
                    }
                }
                if( all_good ) {
                    // Part of the add: undoing the add removes the effect.
                    _sequenceElements.GetCommandExecutor().SetEffectSetting(effect, "B_CHOICE_BufferStyle", std::string("Per Model Default"), false);
                }
            }
        }

        last_effect_created = effect;

        mainSequencer->PanelEffectGrid->ProcessDroppedEffect(effect);

        // need to do this otherwise they dont update when we drop the model
        bufferPanel->UpdateBufferStyles(AllModels[el->GetParentElement()->GetFullName()]);
        bufferPanel->UpdateCamera(AllModels[el->GetParentElement()->GetModelName()]); //need the full model, not submodel, for the camera

        if (playType == PLAY_TYPE_MODEL_PAUSED) {
            DoStopSequence();
			SetAudioControls();
		}

        if (playType != PLAY_TYPE_MODEL) {
            SetPlayStatus(PLAY_TYPE_EFFECT);
            playStartTime = _sequenceElements.GetSelectedRange(i)->StartTime;
            playEndTime = _sequenceElements.GetSelectedRange(i)->EndTime;
            playStartMS = -1;
            if (!_suspendRender)
            {
                RenderEffectForModel(el->GetParentElement()->GetModelName(), playStartTime, playEndTime);
            }

            playModel = GetModel(el->GetParentElement()->GetModelName());
            ResetModelPreviewIfModelChanged();

			SetAudioControls();
        }
    }

    if (playType != PLAY_TYPE_MODEL && last_effect_created != nullptr)
    {
        SetEffectControls(last_effect_created->GetParentEffectLayer()->GetParentElement()->GetFullName(),
                          last_effect_created->GetEffectName(), last_effect_created->GetSettings(),
                          last_effect_created->GetPaletteMap(), last_effect_created->GetStartTimeMS(),
                          last_effect_created->GetEndTimeMS(), false);
        NoteSelectedEffectText();
        selectedEffect = last_effect_created;
    }

	RenderableEffect *eff = effectManager[EffectsPanel1->EffectChoicebook->GetSelection()];

	if( last_effect_created != nullptr ) {
        UpdateEffectAssistWindow(last_effect_created, eff);
	}

    mainSequencer->PanelRowHeadings->Refresh(false);
    mainSequencer->PanelEffectGrid->Refresh(false);
}

void xLightsFrame::EffectFileDroppedOnGrid(wxCommandEvent& event)
{
    auto parms = wxSplit(event.GetString(), '|');

    if (parms.size() != 2) return;

    std::string effectName = parms[0].ToStdString();
    std::string filename = parms[1].ToStdString();

    // Check if the file is outside the show/media directories
    wxFileName fn(filename);
    std::optional<MediaEntryState> embedState;
    bool isVideo = (effectName == "Video");
    bool isGlediator = (effectName == "Glediator");
    bool canEmbed = !isVideo && !isGlediator;
    bool isOutside = !IsInShowOrMediaFolder(filename);

    if (isOutside && fn.FileExists()) {
        // Build the list of copy-target directories: show directory first,
        // then any additional user-configured media folders.
        const std::string sep(1, wxFileName::GetPathSeparator());
        std::string subdir;
        if (effectName == "Pictures")       subdir = sep + "Images";
        else if (effectName == "Shader")    subdir = sep + "Shaders";
        else if (effectName == "Video")     subdir = sep + "Videos";
        else if (effectName == "Glediator") subdir = sep + "Glediator";

        // Collect copy-target directories (show dir + extra media dirs, deduped)
        std::vector<std::string> copyTargets;
        copyTargets.push_back(showDirectory);
        for (const auto& md : GetMediaFolders()) {
            if (md != showDirectory)
                copyTargets.push_back(md);
        }

        wxArrayString choices;
        if (canEmbed)
            choices.Add("Embed in sequence");
        for (const auto& dir : copyTargets)
            choices.Add("Copy to: " + wxString(dir));

        wxSingleChoiceDialog dlg(this,
            wxString::Format("'%s' is outside the show/media folder(s).\nChoose where to place it:",
                             fn.GetFullName()),
            "File Outside Show/Media Folder", choices);
        if (dlg.ShowModal() == wxID_CANCEL) return;

        int choice = dlg.GetSelection();
        const wxString& chosen = choices[choice];

        if (chosen == "Embed in sequence") {
            // Read the file now; it is embedded in the same undo step as the
            // effects it is dropped onto.
            SequenceMedia& media = _sequenceElements.GetSequenceMedia();
            std::string filePath = fn.GetFullPath().ToStdString();

            if (effectName == "Pictures") {
                std::string embeddedName = "Images/" + fn.GetFullName().ToStdString();
                int suffix = 1;
                std::string candidate = embeddedName;
                while (media.HasImage(candidate)) {
                    candidate = "Images/" + fn.GetName().ToStdString() +
                                "_" + std::to_string(suffix++) + "." + fn.GetExt().Lower().ToStdString();
                }
                embeddedName = candidate;
                embedState = MediaEntryState::EmbeddedFromFile(embeddedName, MediaType::Image, filePath);
                filename = embeddedName;
            } else if (effectName == "Shader") {
                embedState = MediaEntryState::EmbeddedFromFile(filePath, MediaType::Shader, filePath);
                filename = filePath;
            }
        } else {
            // One of the "Copy to: <dir>" choices — adjust index for the
            // "Embed in sequence" entry that precedes the copy targets.
            int copyIdx = canEmbed ? choice - 1 : choice;
            std::string targetDir = copyTargets[copyIdx];
            // Use MoveToShowFolder only when the target is the show directory;
            // for extra media folders, copy directly into the folder (+ subdir).
            std::string newPath;
            if (targetDir == showDirectory) {
                newPath = MoveToShowFolder(filename, subdir);
            } else {
                wxString dest = wxString(targetDir);
                if (!subdir.empty()) {
                    dest += wxString(subdir);
                    if (!wxDirExists(dest)) wxMkdir(dest);
                }
                dest += wxString(sep) + fn.GetFullName();
                if (wxCopyFile(fn.GetFullPath(), dest, false))
                    newPath = dest.ToStdString();
            }
            if (newPath.empty()) {
                wxMessageBox("Failed to copy file to the selected folder.", "Error", wxICON_ERROR | wxOK, this);
                return;
            }
            filename = newPath;
        }
    }

    // For external images inside a show/media folder, store the relative path
    {
        std::string rel = MakeRelativePath(filename);
        if (!rel.empty()) filename = rel;
    }

    int effectIndex = 0;
    for (size_t i = 0; i < EffectsPanel1->EffectChoicebook->GetChoiceCtrl()->GetCount(); i++) {
        if (EffectsPanel1->EffectChoicebook->GetChoiceCtrl()->GetString(i) == effectName) {
            // SetEffectType (not SetSelection) so the deferred
            // SelectedEffectChangedEvent is suppressed. The deferred event
            // would otherwise fire ResetPanelDefaultSettings, clear the file
            // picker the sync handler just populated, then EffectSettingsTimer
            // would diff the cleared panel against selectedEffectString and
            // call eff->SetSettings(...) — wiping the dropped filename.
            EffectsPanel1->SetEffectType(i);
            effectIndex = i;
            break;
        }
    }

    wxASSERT(effectIndex != 0);

    _sequenceElements.UnSelectAllEffects();
    std::string palette;
    std::string settings = GetEffectTextFromWindows(palette);
    selectedEffect = nullptr;
    Effect* last_effect_created = nullptr;

    _sequenceElements.get_undo_mgr().CreateUndoStep();
    if (embedState) {
        _sequenceElements.GetCommandExecutor().ExecuteInStep(std::make_unique<PutMediaCommand>(std::move(*embedState)));
    }
    for (size_t i = 0; i < _sequenceElements.GetSelectedRangeCount(); i++) {
        EffectLayer* el = _sequenceElements.GetSelectedRange(i)->Layer;
        if (el->GetParentElement()->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
            continue;
        }
        // Delete Effects that are in same time range as dropped effect
        el->SelectEffectsInTimeRange(_sequenceElements.GetSelectedRange(i)->StartTime,
            _sequenceElements.GetSelectedRange(i)->EndTime);
        el->DeleteSelectedEffects(_sequenceElements.get_undo_mgr());
        // Add dropped effect
        CommandExecutor& exec = _sequenceElements.GetCommandExecutor();
        Effect* effect = exec.AddEffect(el, effectName, settings, palette,
            _sequenceElements.GetSelectedRange(i)->StartTime,
            _sequenceElements.GetSelectedRange(i)->EndTime,
            EFFECT_SELECTED, false);

        // Now set the filename and register with SequenceMedia
        // (adjustSettings is not called for drag-and-drop created effects).
        // Part of the add, so no undo of its own.
        SequenceMedia& media = _sequenceElements.GetSequenceMedia();
        if (effectName == "Video") {
            exec.SetEffectSetting(effect, "E_FILEPICKERCTRL_Video_Filename", filename, false);
            media.GetVideo(filename);
        } else if (effectName == "Pictures") {
            exec.SetEffectSetting(effect, "E_TEXTCTRL_Pictures_Filename", filename, false);
            media.GetImage(filename);
        } else if (effectName == "Glediator") {
            exec.SetEffectSetting(effect, "E_FILEPICKERCTRL_Glediator_Filename", filename, false);
            media.GetBinaryFile(filename, "glediator");
        } else if (effectName == "Shader") {
            exec.SetEffectSetting(effect, "E_0FILEPICKERCTRL_IFS", filename, false);
            media.GetShader(filename);
        }

        last_effect_created = effect;

        mainSequencer->PanelEffectGrid->ProcessDroppedEffect(effect);

        if (playType == PLAY_TYPE_MODEL_PAUSED) {
            DoStopSequence();
            SetAudioControls();
        }

        if (playType != PLAY_TYPE_MODEL) {
            SetPlayStatus(PLAY_TYPE_EFFECT);
            playStartTime = _sequenceElements.GetSelectedRange(i)->StartTime;
            playEndTime = _sequenceElements.GetSelectedRange(i)->EndTime;
            playStartMS = -1;
            if (!_suspendRender)
            {
                RenderEffectForModel(el->GetParentElement()->GetModelName(), playStartTime, playEndTime);
            }

            playModel = GetModel(el->GetParentElement()->GetModelName());
            ResetModelPreviewIfModelChanged();

            SetAudioControls();
        }
    }

    if (playType != PLAY_TYPE_MODEL && last_effect_created != nullptr)
    {
        SetEffectControls(last_effect_created->GetParentEffectLayer()->GetParentElement()->GetFullName(),
            last_effect_created->GetEffectName(), last_effect_created->GetSettings(),
            last_effect_created->GetPaletteMap(), last_effect_created->GetStartTimeMS(),
            last_effect_created->GetEndTimeMS(), false);
        NoteSelectedEffectText();
        selectedEffect = last_effect_created;
    }

    RenderableEffect *eff = effectManager[EffectsPanel1->EffectChoicebook->GetSelection()];

    if (last_effect_created != nullptr) {
        UpdateEffectAssistWindow(last_effect_created, eff);
    }

    mainSequencer->PanelRowHeadings->Refresh(false);
    mainSequencer->PanelEffectGrid->Refresh(false);
}

void xLightsFrame::PlayModel(wxCommandEvent& event)
{
    std::string model = event.GetString().ToStdString();
    playModel = GetModel(model);
    ResetModelPreviewIfModelChanged();
    if (playModel != nullptr
        && playType != PLAY_TYPE_MODEL) {
        wxCommandEvent playEvent(EVT_PLAY_SEQUENCE);
        wxPostEvent(this, playEvent);
    }
}

void xLightsFrame::CutModelEffects(wxCommandEvent& event)
{
    mainSequencer->PanelEffectGrid->CutModelEffects(event.GetInt(), event.GetString() == "All");
    UnselectEffect();
}

void xLightsFrame::CopyModelEffects(wxCommandEvent& event)
{
    mainSequencer->PanelEffectGrid->CopyModelEffects(event.GetInt(), event.GetString().StartsWith("All"), event.GetString() == "AllInclSub");
}

void xLightsFrame::CopyModelEffectsToModels(wxCommandEvent& event)
{
    mainSequencer->PanelEffectGrid->CopyModelEffectsToModels(event.GetInt());
}

void xLightsFrame::PasteModelEffects(wxCommandEvent& event)
{
    mainSequencer->PanelEffectGrid->PasteModelEffects(event.GetInt(), event.GetString() == "All");
}

void xLightsFrame::PasteModelEffectsWithSubModelLayers(wxCommandEvent& event)
{
    mainSequencer->PanelEffectGrid->PasteModelEffectsWithSubModelLayers(event.GetInt());
}

void xLightsFrame::ModelSelected(wxCommandEvent& event)
{
    if (playType == PLAY_TYPE_MODEL)
    {
        playModel = GetModel(event.GetString().ToStdString());
        ResetModelPreviewIfModelChanged();
    }
}

void xLightsFrame::AutoShowHouse()
{
    if (m_mgr == nullptr || IsExiting()) return;

    if (_autoShowHousePreview)
    {
        // Playback state changes reach here from queued events, so this can run
        // with the sequencer never initialised (Layout/Setup tab), where GetPane
        // hands back the shared null pane. Showing that and calling Update()
        // relayouts against a pane the manager does not own.
        auto& hp = m_mgr->GetPane("HousePreview");
        if (!hp.IsOk()) return;

        bool visible = hp.IsShown();
        if (playType == PLAY_TYPE_MODEL || playType == PLAY_TYPE_MODEL_PAUSED)
        {
            if (!visible)
            {
                hp.Show();
                if (_wasMaximised)
                {
                    m_mgr->MaximizePane(hp);
                }
                m_mgr->Update();
            }
        }
        else
        {
            _wasMaximised = false;
            if (visible)
            {
                if (hp.IsMaximized() && hp.IsDocked())
                {
                    _wasMaximised = true;
                    m_mgr->RestoreMaximizedPane();
                }
                hp.Hide();
                m_mgr->Update();
            }
        }
    }
    UpdateViewMenu();
}

void xLightsFrame::DoPlaySequence()
{
	if (CurrentSeqXmlFile != nullptr) {
        if (playType == PLAY_TYPE_EFFECT_PAUSED) {
            SetPlayStatus(PLAY_TYPE_EFFECT);
			playStartMS = -1;
        } else {
            SetPlayStatus(PLAY_TYPE_MODEL);
			playStartMS = -1;
			playStartTime = mainSequencer->PanelTimeLine->GetNewStartTimeMS();
			playEndTime = mainSequencer->PanelTimeLine->GetNewEndTimeMS();
			playSelectionStartMS = mainSequencer->PanelTimeLine->GetSelectedPositionStartMS();
			playSelectionEndMS = mainSequencer->PanelTimeLine->GetSelectedPositionEndMS();
			bool audioHasStart = true;
			if (CurrentSeqXmlFile->GetSequenceType() == "Media") {
				AudioManager* playAudio = GetPlaybackAudio();
				if (playAudio != nullptr) {
					xlCrashHandler::TraceNote("audio seek", std::to_string(playStartTime));
					audioHasStart = SeekPlaybackAudio(playAudio, playStartTime);
					xlCrashHandler::TraceNote("audio seek done");
				}
			}
			if (playEndTime == -1 || playEndTime > CurrentSeqXmlFile->GetSequenceDurationMS()) {
				playEndTime = CurrentSeqXmlFile->GetSequenceDurationMS();
			}
			mainSequencer->PanelTimeLine->PlayStarted();
			if (CurrentSeqXmlFile->GetSequenceType() == "Media") {
				AudioManager* playAudio = GetPlaybackAudio();
				if (playAudio != nullptr && audioHasStart) {
					xlCrashHandler::TraceNote("audio play");
					playAudio->Play();
					xlCrashHandler::TraceNote("audio play done");
				}
			}
		}
	}
	SetAudioControls();
    AutoShowHouse();
}

void xLightsFrame::PlaySequence(wxCommandEvent& event)
{
	mLoopAudio = false;
	DoPlaySequence();
}

void xLightsFrame::PauseSequence(wxCommandEvent& event)
{
    if (CurrentSeqXmlFile == nullptr) return;

    SyncPausedPlaybackClock();

    if( CurrentSeqXmlFile->GetSequenceType() == "Media" ) {
        AudioManager* playAudio = GetPlaybackAudio();
        if (playAudio != nullptr) {
			if (playAudio->GetPlayingState() == MEDIAPLAYINGSTATE::PLAYING) {
				playAudio->Pause();
            } else if (playAudio->GetPlayingState() == MEDIAPLAYINGSTATE::PAUSED) {
				playAudio->Play();
			}
		}
	}

    if (playType == PLAY_TYPE_MODEL) {
        SetPlayStatus(PLAY_TYPE_MODEL_PAUSED);
    } else if (playType == PLAY_TYPE_MODEL_PAUSED) {
        mainSequencer->PanelTimeLine->CheckNeedToScrollToPlayStart(true);
        if (steppedPastPlayEnd && !mLoopAudio) {
            playEndTime = CurrentSeqXmlFile->GetSequenceDurationMS();
        }
        SetPlayStatus(PLAY_TYPE_MODEL);
    } else if (playType == PLAY_TYPE_EFFECT_PAUSED) {
        SetPlayStatus(PLAY_TYPE_EFFECT);
    } else {
        SetPlayStatus(PLAY_TYPE_EFFECT_PAUSED);
    }
	SetAudioControls();
    AutoShowHouse();
}

void xLightsFrame::SetAudioControls()
{
    if (_housePreviewPanel == nullptr) return;

    if (Notebook1->GetSelection() != NEWSEQUENCER)
    {
        if (playType == PLAY_TYPE_MODEL)
        {
            EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_STOP, true);
        }
        else
        {
            EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_STOP, false);
        }
        EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_PLAY_NOW, false);
        EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_PAUSE, false);
        EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_REPLAY_SECTION, false);
        EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_FIRST_FRAME, false);
        EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_LAST_FRAME, false);
    }
    else if (CurrentSeqXmlFile == nullptr || mRendering)
	{
		EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_STOP, false);
		EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_PLAY_NOW, false);
		EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_PAUSE, false);
		EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_REPLAY_SECTION, false);
		EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_FIRST_FRAME, false);
		EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_LAST_FRAME, false);
        _housePreviewPanel->EnablePlayControls("Play", false);
        _housePreviewPanel->EnablePlayControls("Pause", false);
        _housePreviewPanel->EnablePlayControls("Stop", false);
        _housePreviewPanel->EnablePlayControls("Rewind", false);
        _housePreviewPanel->EnablePlayControls("Rewind10", false);
        _housePreviewPanel->EnablePlayControls("FForward10", false);
        _housePreviewPanel->EnablePlayControls("Position", false);
	}
	else if (CurrentSeqXmlFile->GetSequenceType() != "Media")
	{
		if (playType == PLAY_TYPE_EFFECT_PAUSED || playType == PLAY_TYPE_MODEL_PAUSED)
		{
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_STOP, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_PLAY_NOW, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_PAUSE, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_REPLAY_SECTION, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_FIRST_FRAME, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_LAST_FRAME, true);
            _housePreviewPanel->EnablePlayControls("Play", true);
            _housePreviewPanel->EnablePlayControls("Pause", true);
            _housePreviewPanel->EnablePlayControls("Stop", true);
            _housePreviewPanel->EnablePlayControls("Rewind", true);
            _housePreviewPanel->EnablePlayControls("Rewind10", false);
            _housePreviewPanel->EnablePlayControls("FForward10", false);
            _housePreviewPanel->EnablePlayControls("Position", true);
        }
		else if (playType == PLAY_TYPE_EFFECT || playType == PLAY_TYPE_MODEL)
		{
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_STOP, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_PLAY_NOW, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_PAUSE, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_REPLAY_SECTION, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_FIRST_FRAME, false);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_LAST_FRAME, false);
            _housePreviewPanel->EnablePlayControls("Play", true);
            _housePreviewPanel->EnablePlayControls("Pause", true);
            _housePreviewPanel->EnablePlayControls("Stop", true);
            _housePreviewPanel->EnablePlayControls("Rewind", false);
            _housePreviewPanel->EnablePlayControls("Rewind10", true);
            _housePreviewPanel->EnablePlayControls("FForward10", true);
            _housePreviewPanel->EnablePlayControls("Position", true);
        }
		else
		{
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_STOP, false);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_PLAY_NOW, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_PAUSE, false);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_REPLAY_SECTION, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_FIRST_FRAME, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_LAST_FRAME, true);
            _housePreviewPanel->EnablePlayControls("Play", true);
            _housePreviewPanel->EnablePlayControls("Pause", false);
            _housePreviewPanel->EnablePlayControls("Stop", false);
            _housePreviewPanel->EnablePlayControls("Rewind", true);
            _housePreviewPanel->EnablePlayControls("Rewind10", false);
            _housePreviewPanel->EnablePlayControls("FForward10", false);
            _housePreviewPanel->EnablePlayControls("Position", true);
        }
	}
	else
	{
		if (CurrentSeqXmlFile->GetMedia() == nullptr)
		{
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_STOP, false);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_PLAY_NOW, false);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_PAUSE, false);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_REPLAY_SECTION, false);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_FIRST_FRAME, false);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_LAST_FRAME, false);
            _housePreviewPanel->EnablePlayControls("Play", false);
            _housePreviewPanel->EnablePlayControls("Pause", false);
            _housePreviewPanel->EnablePlayControls("Stop", false);
            _housePreviewPanel->EnablePlayControls("Rewind", false);
            _housePreviewPanel->EnablePlayControls("Rewind10", false);
            _housePreviewPanel->EnablePlayControls("FForward10", false);
            _housePreviewPanel->EnablePlayControls("Position", false);
        }
		else if (playType == PLAY_TYPE_STOPPED)
		{
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_STOP, false);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_PLAY_NOW, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_PAUSE, false);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_REPLAY_SECTION, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_FIRST_FRAME, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_LAST_FRAME, true);
            _housePreviewPanel->EnablePlayControls("Play", true);
            _housePreviewPanel->EnablePlayControls("Pause", false);
            _housePreviewPanel->EnablePlayControls("Stop", false);
            _housePreviewPanel->EnablePlayControls("Rewind", true);
            _housePreviewPanel->EnablePlayControls("Rewind10", false);
            _housePreviewPanel->EnablePlayControls("FForward10", false);
            _housePreviewPanel->EnablePlayControls("Position", true);
        }
		else if (playType == PLAY_TYPE_EFFECT || playType == PLAY_TYPE_MODEL)
		{
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_STOP, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_PLAY_NOW, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_PAUSE, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_REPLAY_SECTION, false);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_FIRST_FRAME, false);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_LAST_FRAME, false);
            _housePreviewPanel->EnablePlayControls("Play", true);
            _housePreviewPanel->EnablePlayControls("Pause", true);
            _housePreviewPanel->EnablePlayControls("Stop", true);
            _housePreviewPanel->EnablePlayControls("Rewind", false);
            _housePreviewPanel->EnablePlayControls("Rewind10", true);
            _housePreviewPanel->EnablePlayControls("FForward10", true);
            _housePreviewPanel->EnablePlayControls("Position", true);
        }
		else if (playType == PLAY_TYPE_EFFECT_PAUSED || playType == PLAY_TYPE_MODEL_PAUSED)
		{
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_STOP, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_PLAY_NOW, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_PAUSE, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_REPLAY_SECTION, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_FIRST_FRAME, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_LAST_FRAME, true);
            _housePreviewPanel->EnablePlayControls("Play", true);
            _housePreviewPanel->EnablePlayControls("Pause", true);
            _housePreviewPanel->EnablePlayControls("Stop", true);
            _housePreviewPanel->EnablePlayControls("Rewind", true);
            _housePreviewPanel->EnablePlayControls("Rewind10", false);
            _housePreviewPanel->EnablePlayControls("FForward10", false);
            _housePreviewPanel->EnablePlayControls("Position", true);
        }
		else
		{
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_STOP, false);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_PLAY_NOW, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_PAUSE, false);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_REPLAY_SECTION, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_FIRST_FRAME, true);
			EnableToolbarButton(PlayToolBar, ID_AUITOOLBAR_LAST_FRAME, true);
            _housePreviewPanel->EnablePlayControls("Play", true);
            _housePreviewPanel->EnablePlayControls("Pause", false);
            _housePreviewPanel->EnablePlayControls("Stop", false);
            _housePreviewPanel->EnablePlayControls("Rewind", true);
            _housePreviewPanel->EnablePlayControls("Rewind10", false);
            _housePreviewPanel->EnablePlayControls("FForward10", false);
            _housePreviewPanel->EnablePlayControls("Position", true);
        }
	}
}

void xLightsFrame::TogglePlay(wxCommandEvent& event)
{
    if (playType == PLAY_TYPE_MODEL && !IsClickToPlay() && CurrentSeqXmlFile != nullptr && playEndTime != 0) {
        auto* timeline = mainSequencer->PanelTimeLine;
        const int selectedStart = timeline->GetSelectedPositionStartMS();
        const int selectedEnd = timeline->GetSelectedPositionEndMS();

        // return to the start of what was played, unless something else was selected meanwhile
        int startTime = playStartTime;
        int endTime = playEndTime < CurrentSeqXmlFile->GetSequenceDurationMS() ? playEndTime : -1;
        const bool selectionChanged = selectedStart != playSelectionStartMS || selectedEnd != playSelectionEndMS;
        if ((selectionChanged && selectedStart >= 0) || (endTime == -1 && selectedStart == startTime)) {
            startTime = selectedStart;
            endTime = selectedEnd;
        }

        DoStopSequence();
        // stopping has just turned the lights off, so only the previews show this frame
        SeekToFrame(startTime, true, false);
        const int parkedMS = timeline->GetSelectedPositionStartMS();
        if (endTime > parkedMS) {
            timeline->SetSelectedPositionEndMS(endTime);
            mainSequencer->UpdateSelectedDisplay(endTime - parkedMS);
            mainSequencer->PanelWaveForm->Refresh(false);
        }
    }
    else if( playType == PLAY_TYPE_MODEL )
    {
        // click to play mode, or already reached the end and about to stop
        wxCommandEvent playEvent(EVT_STOP_SEQUENCE);
        wxPostEvent(this, playEvent);
    }
    else if( playType == PLAY_TYPE_MODEL_PAUSED )
    {
        wxCommandEvent playEvent(EVT_PAUSE_SEQUENCE);
        wxPostEvent(this, playEvent);
    }
    else
    {
        wxCommandEvent playEvent(EVT_PLAY_SEQUENCE);
        wxPostEvent(this, playEvent);
    }
}

void xLightsFrame::DoStopSequence()
{
    if (CurrentSeqXmlFile == nullptr) return;

    for (auto &f : _fps) {
        f = -1;
    }
    playCurFrame = -1;
	mLoopAudio = false;
    if( playType == PLAY_TYPE_MODEL || playType == PLAY_TYPE_MODEL_PAUSED ) {
        if( CurrentSeqXmlFile->GetSequenceType() == "Media" ) {
			AudioManager* playAudio = GetPlaybackAudio();
			if (playAudio != nullptr) {
				playAudio->Stop();
				playAudio->Seek(playStartTime);
			}
        }
        mainSequencer->PanelTimeLine->PlayStopped();
        mainSequencer->PanelWaveForm->UpdatePlayMarker();
        mainSequencer->PanelEffectGrid->ForceRefresh();
        mainSequencer->UpdateTimeDisplay(playStartTime, _fps);
    }
    SetPlayStatus(PLAY_TYPE_STOPPED);
    if( CheckBoxLightOutput->IsChecked()) {
        _outputManager.AllOff();
    }
	SetAudioControls();
    AutoShowHouse();
}

void xLightsFrame::StopSequence(wxCommandEvent& event)
{
    DoStopSequence();
}

void xLightsFrame::SequenceFirstFrame(wxCommandEvent& event)
{
    if (CurrentSeqXmlFile == nullptr) return;

    for (auto &f : _fps) {
        f = -1;
    }
    playCurFrame = -1;
    if( playType == PLAY_TYPE_EFFECT_PAUSED || playType == PLAY_TYPE_EFFECT ) {
        playStartMS = -1;
    }
    else
    {
        mainSequencer->ScrollBarEffectsHorizontal->SetThumbPosition(0);
        wxCommandEvent eventScroll(EVT_HORIZ_SCROLL);
        mainSequencer->HorizontalScrollChanged(eventScroll);

        mainSequencer->PanelTimeLine->ResetMarkers(0);
        mainSequencer->PanelWaveForm->UpdatePlayMarker();
        mainSequencer->PanelEffectGrid->ForceRefresh();
        mainSequencer->UpdateTimeDisplay(0, _fps);
    }
}

void xLightsFrame::SequenceLastFrame(wxCommandEvent& event)
{
    if (CurrentSeqXmlFile == nullptr) return;

    for (auto &f : _fps) {
        f = -1;
    }
    playCurFrame = -1;
    int limit = mainSequencer->ScrollBarEffectsHorizontal->GetRange();
    mainSequencer->ScrollBarEffectsHorizontal->SetThumbPosition(limit-1);
    wxCommandEvent eventScroll(EVT_HORIZ_SCROLL);
    mainSequencer->HorizontalScrollChanged(eventScroll);

    int end_ms = CurrentSeqXmlFile->GetSequenceDurationMS();
    mainSequencer->PanelTimeLine->ResetMarkers(end_ms);
    mainSequencer->PanelWaveForm->UpdatePlayMarker();
    mainSequencer->PanelEffectGrid->ForceRefresh();
    mainSequencer->UpdateTimeDisplay(end_ms, _fps);
}

void xLightsFrame::SequenceRewind10(wxCommandEvent& event)
{
    if (CurrentSeqXmlFile == nullptr) return;
    SyncPausedPlaybackClock();

    int current_play_time;
    {
        AudioManager* playAudio = GetPlaybackAudio();
        if (CurrentSeqXmlFile->GetSequenceType() == "Media" && playAudio != nullptr)
        {
            current_play_time = playAudio->Tell();
        }
        else
        {
            wxTimeSpan ts = wxDateTime::UNow() - starttime;
            long curtime = ts.GetMilliseconds().ToLong();
            int msec;
            if (playAnimation) {
                msec = curtime * playSpeed;
            }
            else {
                msec = curtime;
            }

            current_play_time = (playStartTime + msec - playStartMS);
        }
    }

    long origtime = current_play_time;
    current_play_time -= 10000;
    if (current_play_time < 0) current_play_time = 0;

    if (CurrentSeqXmlFile->GetSequenceType() == "Media") {
        AudioManager* playAudio = GetPlaybackAudio();
        if (playAudio != nullptr)
        {
            playAudio->Seek(current_play_time);
        }
    }
    else
    {
        MovePlaybackClock(origtime, current_play_time);
    }

    mainSequencer->PanelWaveForm->UpdatePlayMarker();
    mainSequencer->PanelEffectGrid->ForceRefresh();
    mainSequencer->UpdateTimeDisplay(current_play_time, _fps);
}

void xLightsFrame::SequenceFForward10(wxCommandEvent& event)
{
    if (CurrentSeqXmlFile == nullptr) return;
    SyncPausedPlaybackClock();

    int current_play_time;
    {
        AudioManager* playAudio = GetPlaybackAudio();
        if (CurrentSeqXmlFile->GetSequenceType() == "Media" && playAudio != nullptr)
        {
            current_play_time = playAudio->Tell();
        }
        else
        {
            wxTimeSpan ts = wxDateTime::UNow() - starttime;
            long curtime = ts.GetMilliseconds().ToLong();
            int msec;
            if (playAnimation) {
                msec = curtime * playSpeed;
            }
            else {
                msec = curtime;
            }

            current_play_time = (playStartTime + msec - playStartMS);
        }
    }

    long origtime = current_play_time;
    current_play_time += 10000;
    int end_ms = CurrentSeqXmlFile->GetSequenceDurationMS();
    if (current_play_time > end_ms) current_play_time = end_ms;

    if (CurrentSeqXmlFile->GetSequenceType() == "Media") {
        AudioManager* playAudio = GetPlaybackAudio();
        if (playAudio != nullptr)
        {
            playAudio->Seek(current_play_time);
        }
    }
    else
    {
        MovePlaybackClock(origtime, current_play_time);
    }

    mainSequencer->PanelWaveForm->UpdatePlayMarker();
    mainSequencer->PanelEffectGrid->ForceRefresh();
    mainSequencer->UpdateTimeDisplay(current_play_time, _fps);
}

void xLightsFrame::SequencePriorTag(wxCommandEvent& event) {
    if (CurrentSeqXmlFile == nullptr)
        return;

    steppedPastPlayEnd = false;
    SyncPausedPlaybackClock();

    int current_play_time;
    {
        AudioManager* playAudio = GetPlaybackAudio();
        if (CurrentSeqXmlFile->GetSequenceType() == "Media" && playAudio != nullptr) {
            current_play_time = playAudio->Tell();
        } else {
            wxTimeSpan ts = wxDateTime::UNow() - starttime;
            long curtime = ts.GetMilliseconds().ToLong();
            int msec;
            if (playAnimation) {
                msec = curtime * playSpeed;
            } else {
                msec = curtime;
            }
            current_play_time = (playStartTime + msec - playStartMS);
        }
    }

    long origtime = current_play_time;
    current_play_time = mainSequencer->PanelTimeLine->GetPriorTag(origtime - 500);

    int end_ms = CurrentSeqXmlFile->GetSequenceDurationMS();
    if (current_play_time > end_ms)
        current_play_time = end_ms;

    if (CurrentSeqXmlFile->GetSequenceType() == "Media") {
        AudioManager* playAudio = GetPlaybackAudio();
        if (playAudio != nullptr) {
            playAudio->Seek(current_play_time);
        }
    } else {
        MovePlaybackClock(origtime, current_play_time);
    }

    mainSequencer->PanelWaveForm->UpdatePlayMarker();
    mainSequencer->PanelEffectGrid->ForceRefresh();
    mainSequencer->UpdateTimeDisplay(current_play_time, _fps);
}

void xLightsFrame::SequenceNextTag(wxCommandEvent& event) {
    if (CurrentSeqXmlFile == nullptr)
        return;

    steppedPastPlayEnd = false;
    SyncPausedPlaybackClock();

    int current_play_time;
    {
        AudioManager* playAudio = GetPlaybackAudio();
        if (CurrentSeqXmlFile->GetSequenceType() == "Media" && playAudio != nullptr) {
            current_play_time = playAudio->Tell();
        } else {
            wxTimeSpan ts = wxDateTime::UNow() - starttime;
            long curtime = ts.GetMilliseconds().ToLong();
            int msec;
            if (playAnimation) {
                msec = curtime * playSpeed;
            } else {
                msec = curtime;
            }

            current_play_time = (playStartTime + msec - playStartMS);
        }
    }

    long origtime = current_play_time;
    current_play_time = mainSequencer->PanelTimeLine->GetNextTag(origtime);
    int end_ms = CurrentSeqXmlFile->GetSequenceDurationMS();
    if (current_play_time > end_ms)
        current_play_time = end_ms;

    if (CurrentSeqXmlFile->GetSequenceType() == "Media") {
        AudioManager* playAudio = GetPlaybackAudio();
        if (playAudio != nullptr) {
            playAudio->Seek(current_play_time);
        }
    } else {
        MovePlaybackClock(origtime, current_play_time);
    }

    mainSequencer->PanelWaveForm->UpdatePlayMarker();
    mainSequencer->PanelEffectGrid->ForceRefresh();
    mainSequencer->UpdateTimeDisplay(current_play_time, _fps);
}

void xLightsFrame::SequenceSeekTo(wxCommandEvent& event)
{
    if (CurrentSeqXmlFile == nullptr) return;

    steppedPastPlayEnd = false;
    SyncPausedPlaybackClock();

    int pos = event.GetInt();
    int current_play_time;
    {
        AudioManager* playAudio = GetPlaybackAudio();
        if (CurrentSeqXmlFile->GetSequenceType() == "Media" && playAudio != nullptr) {
            current_play_time = playAudio->Tell();
        } else {
            wxTimeSpan ts = wxDateTime::UNow() - starttime;
            long curtime = ts.GetMilliseconds().ToLong();
            int msec;
            if (playAnimation) {
                msec = curtime * playSpeed;
            } else {
                msec = curtime;
            }

            current_play_time = (playStartTime + msec - playStartMS);
        }
    }

    long origtime = current_play_time;
    current_play_time += (pos - current_play_time);
    int end_ms = CurrentSeqXmlFile->GetSequenceDurationMS();
    if (current_play_time > end_ms) {
        current_play_time = end_ms;
    }

    if (CurrentSeqXmlFile->GetSequenceType() == "Media") {
        AudioManager* playAudio = GetPlaybackAudio();
        if (playAudio != nullptr) {
            playAudio->Seek(current_play_time);
        }
    } else {
        MovePlaybackClock(origtime, current_play_time);
    }

    mainSequencer->PanelWaveForm->UpdatePlayMarker();
    mainSequencer->PanelEffectGrid->ForceRefresh();
    mainSequencer->UpdateTimeDisplay(current_play_time, _fps);
}

void xLightsFrame::SequenceReplaySection(wxCommandEvent& event)
{
	mLoopAudio = true;
	DoPlaySequence();
}

void xLightsFrame::PlayModelEffect(wxCommandEvent& event)
{
    if( playType != PLAY_TYPE_MODEL && playType != PLAY_TYPE_MODEL_PAUSED)
    {
        EventPlayEffectArgs* args = (EventPlayEffectArgs*)event.GetClientData();
        if (args == nullptr || args->effect == nullptr || !_sequenceElements.IsValidEffect(args->effect)) return;
        playModel = GetModel(args->element->GetModelName());
        ResetModelPreviewIfModelChanged();
        if (playModel != nullptr) {
            SetPlayStatus(PLAY_TYPE_EFFECT);
            playStartTime = (int)(args->effect->GetStartTimeMS());
            playEndTime = (int)(args->effect->GetEndTimeMS());
            if(args->renderEffect && !_suspendRender)
            {
                RenderEffectForModel(args->element->GetModelName(),playStartTime,playEndTime);
            }

            playStartMS = -1;
        } else {
            SetPlayStatus(PLAY_TYPE_STOPPED);
        }
    }
}

void xLightsFrame::UpdateEffectPalette(wxCommandEvent& event) {

    // Get only the colours from the colour panel ... ignore all the other settings
    std::string palette = colorPanel->GetColorString(true);
    bool keepCheckboxes = event.GetInt() == 1;

    _sequenceElements.get_undo_mgr().CreateUndoStep();
    ScopedCommandBatch batch(_sequenceElements.GetCommandExecutor(), "Effect(s) Modified");
    for (int i = 0; i < (int)_sequenceElements.GetRowInformationSize(); i++) {
        Element* element = _sequenceElements.GetRowInformation(i)->element;
        if (element->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
            continue;
        }
        EffectLayer* el = _sequenceElements.GetEffectLayer(i);

        int startms = 99999999;
        int endms = -1;
        for (int j = 0; j < el->GetEffectCount(); j++) {
            if (el->GetEffect(j)->GetSelected() != EFFECT_NOT_SELECTED) {
                Effect* ef = el->GetEffect(j);
                // only set the colours ... not other settings like sparkles
                _sequenceElements.GetCommandExecutor().EditEffect(ef, [&](Effect& e) {
                    e.SetColourOnlyPalette(palette, false, keepCheckboxes);
                });
                startms = std::min(startms, ef->GetStartTimeMS());
                endms = std::max(endms, ef->GetEndTimeMS());
            }
        }
        if (startms <= endms) {
            SetPlayStatus(PLAY_TYPE_EFFECT);
            playStartMS = -1;
            if (!_suspendRender) {
                RenderEffectForModel(element->GetModelName(), startms, endms);
            }
        }

    }
    mainSequencer->PanelEffectGrid->ForceRefresh();
}

void xLightsFrame::UpdateEffect(wxCommandEvent& event)
{
    if (!AreEffectPanelsEnabled()) {
        return;
    }

    std::string palette;
    std::string effectText = GetEffectTextFromWindows(palette);
    int effectIndex = EffectsPanel1->EffectChoicebook->GetSelection();
    std::string effectName = EffectsPanel1->EffectChoicebook->GetPageText(EffectsPanel1->EffectChoicebook->GetSelection()).ToStdString();

    _sequenceElements.get_undo_mgr().CreateUndoStep();
    ScopedCommandBatch batch(_sequenceElements.GetCommandExecutor(), "Effect(s) Modified");

    for(size_t i=0;i<_sequenceElements.GetVisibleRowInformationSize();i++) {
        Element* element = _sequenceElements.GetVisibleRowInformation(i)->element;
        if (element->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
            continue;
        }
        EffectLayer* el = _sequenceElements.GetVisibleEffectLayer(i);

        int startms = 99999999;
        int endms = -1;

        for(int j=0;j< el->GetEffectCount();j++) {
            if(el->GetEffect(j)->GetSelected() != EFFECT_NOT_SELECTED) {
                Effect *ef = el->GetEffect(j);
                _sequenceElements.GetCommandExecutor().EditEffect(ef, [&](Effect& e) {
                    e.SetSettings(effectText, true);
                    e.SetEffectIndex(effectIndex);
                    e.SetEffectName(effectName);
                    e.SetPalette(palette);
                });

                startms = std::min(startms, el->GetEffect(j)->GetStartTimeMS());
                endms = std::max(endms, el->GetEffect(j)->GetEndTimeMS());
            }
        }

        if(startms <= endms) {
            SetPlayStatus(PLAY_TYPE_EFFECT);
            playStartMS = -1;
            if (!_suspendRender) {
                RenderEffectForModel(element->GetModelName(), startms, endms);
            }
        }
    }
    mainSequencer->PanelEffectGrid->ForceRefresh();
}

void xLightsFrame::RandomizeEffect(wxCommandEvent& event)
{
    _sequenceElements.get_undo_mgr().CreateUndoStep();
    ScopedCommandBatch batch(_sequenceElements.GetCommandExecutor(), "Effect(s) Modified");
    Effect* lastRandomized = nullptr;

    for(size_t i=0;i<_sequenceElements.GetVisibleRowInformationSize();i++) {
        Element* element = _sequenceElements.GetVisibleRowInformation(i)->element;
        if (element->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
            continue;
        }
        EffectLayer* el = _sequenceElements.GetVisibleEffectLayer(i);

        int startms = 99999999;
        int endms = -1;

        for(int j=0;j< el->GetEffectCount();j++) {
            if(el->GetEffect(j)->GetSelected() != EFFECT_NOT_SELECTED) {
                std::string effectName = el->GetEffect(j)->GetEffectName();
                int effectIndex = el->GetEffect(j)->GetEffectIndex();

                SettingsMap newSettings = el->GetEffect(j)->GetSettings();

                // The choices and the colors come from the panels, so they have to show this effect
                SetEffectControls(el->GetParentElement()->GetFullName(), effectName, newSettings,
                                  el->GetEffect(j)->GetPaletteMap(),
                                  el->GetEffect(j)->GetStartTimeMS(),
                                  el->GetEffect(j)->GetEndTimeMS(),
                                  true);

                SettingsMap randomSettings;
                randomSettings.Parse(nullptr, EffectsPanel1->GetRandomEffectString(effectIndex, true).ToStdString(), "");
                std::string palette = colorPanel->GetRandomColorString().ToStdString();

                for (const auto& it : randomSettings)
                {
                    newSettings[it.first] = it.second;
                    // A value curve would override the new value of its slider
                    for (const std::string prefix : { "E_SLIDER_", "E_TEXTCTRL_" })
                    {
                        if (StartsWith(it.first, prefix))
                        {
                            newSettings.erase("E_VALUECURVE_" + it.first.substr(prefix.size()));
                        }
                    }
                }
                const std::string settings = newSettings.AsString();

                _sequenceElements.GetCommandExecutor().EditEffect(el->GetEffect(j), [&](Effect& e) {
                    e.SetSettings(settings, true);
                    e.SetEffectIndex(effectIndex);
                    e.SetEffectName(effectName);
                    e.SetPalette(palette);
                });

                SetEffectControls(el->GetEffect(j)->GetParentEffectLayer()->GetParentElement()->GetFullName(),
                                  el->GetEffect(j)->GetEffectName(),
                                  el->GetEffect(j)->GetSettings(),
                                  el->GetEffect(j)->GetPaletteMap(),
                                  el->GetEffect(j)->GetStartTimeMS(),
                                  el->GetEffect(j)->GetEndTimeMS(),
                                  true);
                lastRandomized = el->GetEffect(j);
                startms = std::min(startms, el->GetEffect(j)->GetStartTimeMS());
                endms = std::max(endms, el->GetEffect(j)->GetEndTimeMS());
            }
        }

        if(startms <= endms) {
            SetPlayStatus(PLAY_TYPE_EFFECT);
            playStartMS = -1;
            if (!_suspendRender) {
                RenderEffectForModel(element->GetModelName(), startms, endms);
            }
        }
    }

    if (lastRandomized != nullptr) {
        if (selectedEffect == nullptr || !_sequenceElements.IsValidEffect(selectedEffect)) {
            // Effect Assist stays empty: the grid may have no selected effect,
            // and then nothing would clear it when this one is deleted.
            sEffectAssist->SetPanel(nullptr);
            selectedEffect = lastRandomized;
        }
        // The panels show the effect randomized last. Load the selected one
        // again: the grid and Effect Assist still show it.
        ReloadAndSettleSelectedEffectPanels();
    }

    mainSequencer->PanelEffectGrid->ForceRefresh();
}

// Selecting an effect posts the last updates of its panels (EVT_APPLYLAST to
// the frame, then EVT_VALIDATEWINDOW to the panel). The settings timer writes
// what they changed into the effect; keep that text, taken before any input is
// handled, so the write can be told from an edit.
void xLightsFrame::NoteTextOfSettledPanels(Effect* effect)
{
    _settledPanelText.reset();
    // Validating a Moving Head can link it to the next effect: a real change.
    if (effect->IsLinkedToSymbol() || effect->GetEffectIndex() == EffectManager::eff_MOVINGHEAD) {
        return;
    }
    CallAfter([this, effect] {
        wxWindow* panel = EffectsPanel1->GetSelectedPanel();
        if (panel == nullptr) {
            return;
        }
        panel->CallAfter([this, effect] {
            if (selectedEffect != effect) {
                return;
            }
            std::string palette;
            std::string settings = GetEffectTextFromWindows(palette);
            if (settings != selectedEffectString || palette != selectedEffectPalette) {
                _settledPanelText.emplace(std::move(settings), std::move(palette));
            }
        });
    });
}

void xLightsFrame::OnEffectSettingsTimerTrigger(wxTimerEvent& event)
{
    if (CurrentSeqXmlFile == nullptr) {
        return;
    }

    PushTraceContext();
    AddTraceMessage("In OnEffectSettingsTimerTrigger");
    if (Notebook1->GetSelection() != NEWSEQUENCER) {
        PopTraceContext();
        return;
    }

    // grab a copy of the pointer in case user clicks off the effect
    Effect* eff = selectedEffect;

    // This should not be necessary but i have seen enough crashes where accessing the eff at this point bombs out that I want to check it is valid
    if (eff != nullptr)
    {
        if (!_sequenceElements.IsValidEffect(eff))
        {
            AddTraceMessage("Effect not null but when we checked validity it failed. THIS WOULD HAVE CRASHED.");
            wxASSERT(false);
            eff = nullptr;
            spdlog::error("OnEffectSettingsTimerTrigger went to use the selectedEffect but the pointer did not point to a valid effect!!!");
        }
    }

    if (eff != nullptr && AreEffectPanelsEnabled()) {
        _panelsNeedSaving = false;
        AddTraceMessage("Effect not null and enabled");

        std::string palette;
        std::string effectText = GetEffectTextFromWindows(palette);
        AddTraceMessage("Selected Effect text: " + selectedEffectString);
        AddTraceMessage("Effect text         : " + effectText);
        AddTraceMessage("Selected Effect palette: " + selectedEffectPalette);
        AddTraceMessage("Effect palette         : " + palette);
        if (effectText != selectedEffectString
            || palette != selectedEffectPalette
            || eff->GetEffectIndex() != EffectsPanel1->EffectChoicebook->GetSelection()) {

            AddTraceMessage("  Something changed");
            int effectIndex = EffectsPanel1->EffectChoicebook->GetSelection();
            wxString name = EffectsPanel1->EffectChoicebook->GetPageText(effectIndex);
            std::optional<std::string> newName;
            if (name != eff->GetEffectName()) {
                AddTraceMessage("  Effect name changed");
                newName = name.ToStdString();
            }
            AddTraceMessage("  Effect name " + name);

            EffectLayer* el = eff->GetParentEffectLayer();

            // TEMPORARY - THIS SHOULD BE REMOVED BUT I WANT TO SEE WHAT IS CAUSING SOME RANDOM CRASHES - KW - 2017.7
            if (el == nullptr)
            {
                spdlog::critical("OnEffectSettingsTimerTrigger el is nullptr ... this is going to crash.");
                wxASSERT(false);
            }

            Element *elem = el->GetParentElement();

            // TEMPORARY - THIS SHOULD BE REMOVED BUT I WANT TO SEE WHAT IS CAUSING SOME RANDOM CRASHES - KW - 2017.7
            if (elem == nullptr)
            {
                spdlog::critical("OnEffectSettingsTimerTrigger elem is nullptr ... this is going to crash.");
                wxASSERT(false);
            }

            // A burst of panel edits to one effect is one undo step that
            // restores the effect's whole type, settings and palette.
            if (el->GetParentElement()->GetType() != ElementType::ELEMENT_TYPE_TIMING) {
                const bool onlySelecting = !newName.has_value() && !HasSequenceEdits() && _settledPanelText == std::pair(effectText, palette);
                _settledPanelText.reset();
                _panelEditCoalescer.Apply(_sequenceElements, eff, std::move(newName),
                                          EffectEditCoalescer::ReplaceSettingsKeepingX(*eff, effectText),
                                          SettingsChange::ReplaceWith(palette));
                if (onlySelecting) {
                    _selectionChangeCount = _sequenceElements.GetChangeCount();
                }
                AddTraceMessage("  Effect settings updated");

                selectedEffectName = eff->GetEffectName();
                selectedEffectString = effectText;
                selectedEffectPalette = palette;
                AddTraceMessage("  SEN: " + selectedEffectName);
            } else if (newName.has_value()) {
                _panelEditCoalescer.Apply(_sequenceElements, eff, std::move(newName), SettingsChange{}, SettingsChange{});
            }

            playStartTime = eff->GetStartTimeMS();
            playEndTime = eff->GetEndTimeMS();
            playStartMS = -1;

            // Update if effect has been modified
            if (m_mgr->GetPane("EffectAssist").IsShown()) {
                AddTraceMessage("  EffectAssist was shown");
                sEffectAssist->ForceRefresh();
                AddTraceMessage("   and refreshed");
            }

            if (!_suspendRender) {
                AddTraceMessage("  Triggering a render\n");
                RenderEffectForModel(elem->GetModelName(), playStartTime, playEndTime);
            }
            AddTraceMessage("  Triggering a refresh\n");
            mainSequencer->PanelEffectGrid->ForceRefresh();

            // This ensures colour curves which can be dependent on effect settings are correct
            RenderableEffect *ef = GetEffectManager().GetEffect(selectedEffectName);
            if (ef != nullptr) {
                AddTraceMessage("  Resetting color panel\n");
                colorPanel->SetSupports(ef->SupportsLinearColorCurves(eff->GetSettings()), ef->SupportsRadialColorCurves(eff->GetSettings()));
            }
        } else {
            AddTraceMessage("  Nothing changed");
        }
    }
    PopTraceContext();
}

int xLightsFrame::GetCurrentPlayTime()
{
    wxTimeSpan ts = wxDateTime::UNow() - starttime;
    long msec = ts.GetMilliseconds().ToLong();

    // record current time
    int curt = (playStartTime + msec - playStartMS);

    if (playType == PLAY_TYPE_MODEL) {

        AudioManager* playAudio = GetPlaybackAudio();
        if (CurrentSeqXmlFile->GetSequenceType() == "Media" && playAudio != nullptr && playAudio->GetPlayingState() == MEDIAPLAYINGSTATE::PLAYING)
        {
            curt = playAudio->Tell();
        }
    }

    return curt;
}

long xLightsFrame::GetPlaybackClockMS() const
{
    const long elapsed = (wxDateTime::UNow() - starttime).GetMilliseconds().ToLong();
    return playAnimation ? static_cast<long>(elapsed * playSpeed) : elapsed;
}

// The clock keeps running while paused but the output timer doesn't, so playStartMS
// has to be brought up to date before it is used again. -1 means start over.
void xLightsFrame::SyncPausedPlaybackClock()
{
    if ((playType == PLAY_TYPE_MODEL_PAUSED || playType == PLAY_TYPE_EFFECT_PAUSED) && playStartMS != -1) {
        playStartMS = GetPlaybackClockMS() - playOffsetTime;
    }
}

void xLightsFrame::MovePlaybackClock(int fromMS, int toMS)
{
    if (playType == PLAY_TYPE_MODEL_PAUSED || playType == PLAY_TYPE_EFFECT_PAUSED) {
        playOffsetTime = toMS - playStartTime;
        SyncPausedPlaybackClock();
    } else {
        starttime += wxTimeSpan(0, 0, (fromMS - toMS) / 1000, (fromMS - toMS) % 1000);
    }
}

void xLightsFrame::SetPlayStatus(int status) {
    playType = status;
    steppedPastPlayEnd = false;
    if (playType != PLAY_TYPE_STOPPED) {
        RemoteRendersPlaybackStarted();
        StartOutputTimer();
        //printf("Timer started - SetPlayStatus %d\n", status);
    } else {
        RemoteRendersPlaybackStopped();
    }
}
void xLightsFrame::StartOutputTimer() {
    GPURenderUtils::prioritizeGraphics(true);
    playCurFrame = -1;
    OutputTimer.Start(_seqData.FrameTime(), wxTIMER_CONTINUOUS);
}
void xLightsFrame::StopOutputTimer() {
    OutputTimer.Stop();
    playCurFrame = -1;
    GPURenderUtils::prioritizeGraphics(false);
}

#ifdef XL_DRAWING_WITH_METAL
static bool NeedToRenderFrame(wxMetalCanvas *w, const xLightsTimer& t, std::vector<bool> &didRender) {
    int i = w->getScreenIndex();
    if (i >= 0) {
        if (i >= didRender.size()) {
            didRender.resize(i + 1);
        }
        double f = t.presentTimeForScreen(i);
        if (f > 0) {
            bool b = w->startFrameForTime(f);
            if (!b) {
                return false;
            }
        }
        didRender[i] = true;
        return true;
    }
    return false;
}
#else
static bool NeedToRenderFrame(wxWindow *w, const xLightsTimer& t, std::vector<bool> &didRender) {
    didRender[0] = true;
    return true;
}
#endif

bool xLightsFrame::TimerRgbSeq(long msec)
{
    //

    // Models that depend on timing tracks or similar need re-rendering. Ask for
    // it, never wait for it. RenderEffectForModel does not block on the render
    // itself - the jobs go to the pool with a completion callback - but the
    // setup before the dispatch is real work on the calling thread, and doing it
    // here put it inside the frame budget, where overrunning costs the whole
    // next tick (see xLightsTimer::DoSendTimer). The preview is what this app is
    // for, so nothing on the drawing path waits for a render.
    //
    // GetElementsToRender clears the dirty set under its lock, so posting cannot
    // re-fire the same model or pile up; the frame that follows simply draws the
    // data it already has, one frame stale, until the render lands.
    std::vector<Element *> elsToRender;
    if (_sequenceElements.GetElementsToRender(elsToRender)) {
        for (const auto& it : elsToRender) {
            int ss, es;
            it->GetDirtyRange(ss, es);
            RequestRenderForModel(it->GetModelName(), ss, es);
        }
    }

    // return if play is stopped; other participants' edits that are waiting
    // for a quiet moment keep the timer going until they have been rendered
    if (playType == PLAY_TYPE_STOPPED || CurrentSeqXmlFile == nullptr) {
        // msec is the playback position, which Stop resets; the quiet
        // period needs a clock that only goes forward.
        return RemoteRendersIdle((uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(
                                     std::chrono::steady_clock::now().time_since_epoch())
                                     .count());
    }

    // return if paused
    if (playType == PLAY_TYPE_EFFECT_PAUSED || playType == PLAY_TYPE_MODEL_PAUSED) {
        playStartMS = msec - playOffsetTime;  // maintain offset so we can restart where we paused
        return false;
    }

    // return if we have reset play times
    if (playEndTime == 0) {
        return false;
    }

    // capture start time if necessary
    if (playStartMS == -1) {
        playStartMS = msec;
        for (auto &f : fpsEvents) {
            f.clear();
        }
    }

    // record current time
    int curt = (playStartTime + msec - playStartMS);
    playOffsetTime = msec - playStartMS;

    // repeat loop if in play effect mode
    if (curt >= playEndTime && playType == PLAY_TYPE_EFFECT) {
        playStartMS = msec;
        curt = playStartTime;
    }

    // reset all if current time is invalid
    if (curt < 0) {
        playStartMS = -1;
        if (playType == PLAY_TYPE_MODEL) {
            playStartTime = playEndTime = 0;
            playType = PLAY_TYPE_STOPPED;
            return false;
        }
        return true;
    }

    int current_play_time = 0;
    if (playType == PLAY_TYPE_MODEL) {
        {
            AudioManager* playAudio = GetPlaybackAudio();
            if (CurrentSeqXmlFile->GetSequenceType() == "Media" && playAudio != nullptr && playAudio->GetPlayingState() == MEDIAPLAYINGSTATE::PLAYING) {
                current_play_time = playAudio->Tell();
                curt = current_play_time;
            } else {
                current_play_time = curt;
            }
        }

        // see if its time to stop model play
        if (curt >= playEndTime) {
            if (mLoopAudio) {
                DoPlaySequence();
                curt = playStartTime;
                current_play_time = curt;
                for (auto &f : fpsEvents) {
                    f.clear(); // we need to clear FPS data
                }
                // return true;
            } else {
                playStartTime = playEndTime = 0;
                playStartMS = -1;
                wxCommandEvent playEvent(EVT_STOP_SEQUENCE);
                wxPostEvent(this, playEvent);
                //spdlog::debug("Stopping play");
                return true;
            }
        }
    }
    
    int frame = curt / _seqData.FrameTime();
    if (frame == playCurFrame) {
        // same frame as before, no need to update anything
        return true;
    }
    playCurFrame = frame;
    
    if (_outputManager.IsOutputting()) {
        _outputManager.StartFrame(msec);
    }
    std::vector<bool> didRender(8);
    if (frame < (int)_seqData.NumFrames()) {
        //spdlog::debug("Outputting Frame {}", frame);
        // have the frame, copy from SeqData
        TimerOutput(frame);
        // playModel is a cached raw pointer set on row selection; if the model it
        // points to has since been freed, drop it rather than call into freed memory
        if (playModel != nullptr && !AllModels.IsModelValid(playModel)) {
            spdlog::warn("TimerRgbSeq: playModel no longer exists, clearing it.");
            playModel = nullptr;
        }
        if (playModel != nullptr && NeedToRenderFrame(_modelPreviewPanel, OutputTimer, didRender)) {
            playModel->SetNodeColorsFromFrame(&_seqData[frame][0], _seqData.NumChannels());
            _modelPreviewPanel->setCurrentFrameTime(curt);
            ReplayPreviewFrames(*playModel, *_modelPreviewPanel, _seqData, curt,
                                [this](uint32_t t) { _modelPreviewPanel->setCurrentFrameTime(t); });
            playModel->DisplayEffectOnWindow(_modelPreviewPanel, mPointSize);
        }
        if (!_presetRendering && NeedToRenderFrame(_housePreviewPanel->GetModelPreview(), OutputTimer, didRender)) {
            _housePreviewPanel->GetModelPreview()->Render(curt, _seqData, frame);
        }

        for (const auto& it : PreviewWindows) {
            if (!_presetRendering && it->GetActive() && NeedToRenderFrame(it, OutputTimer, didRender)) {
                it->Render(curt, _seqData, frame);
            }
        }
    }

    if (playType == PLAY_TYPE_MODEL) {
        wxASSERT(_seqData.FrameTime() != 0);
        if (NeedToRenderFrame(mainSequencer->PanelEffectGrid, OutputTimer, didRender)) {
            bool reRender = mainSequencer->UpdateTimeDisplay(current_play_time, _fps, false);
            if (reRender) {
                GRAPHICS_BASE_CLASS *td = (GRAPHICS_BASE_CLASS*)mainSequencer->timeDisplay;
                if (NeedToRenderFrame(td, OutputTimer, didRender)) {
                    td->render();
                }
            }
            if (mainSequencer->PanelTimeLine->SetPlayMarkerMS(current_play_time)) {
                if (NeedToRenderFrame(mainSequencer->PanelWaveForm, OutputTimer, didRender)) {
                    mainSequencer->PanelWaveForm->UpdatePlayMarker();
                    mainSequencer->PanelWaveForm->CheckNeedToScroll();
                    mainSequencer->PanelEffectGrid->ForceRefresh();
                }
                wxASSERT(CurrentSeqXmlFile->GetFrameMS() != 0);
                _housePreviewPanel->SetPositionFrames(current_play_time / CurrentSeqXmlFile->GetFrameMS());
            }
        }
        sequenceVideoPanel->UpdateVideo( current_play_time );
    }
// #define DO_FPS
#ifdef DO_FPS
    for (int x = 0; x < didRender.size(); x++) {
        if (didRender[x]) {
            if (x >= _fps.size()) {
                fpsEvents.resize(x + 1);
                _fps.resize(x + 1);
            }
            fpsEvents[x].push_back(FPSEvent(frame));
            size_t fpsSize = fpsEvents[x].size();
            while (fpsSize > (2000 / _seqData.FrameTime())) {
                fpsEvents[x].pop_front();
                fpsSize--;
            }
            if (!fpsEvents[x].empty()) {
                FPSEvent b = fpsEvents[x].front();
                FPSEvent e = fpsEvents[x].back();
                if (e.when == b.when) {
                    _fps[x] = 0;
                } else {
                    _fps[x] = (float)((double)(fpsSize-1) * 1000.0) / ((e.when - b.when).GetMilliseconds().ToDouble());
                }
            }

        }
    }
#endif
    if (_outputManager.IsOutputting()) {
        _outputManager.EndFrame();
    }
    return true;
}

void xLightsFrame::SetEffectControls(const std::string &modelName, const std::string &effectName,
                                     const SettingsMap &settings, const SettingsMap &palette,
                                     int startTimeMs, int endTimeMs, bool setDefaults) {
    
    if (CurrentSeqXmlFile == nullptr) return;
    //blendingPanel->Freeze();
    //bufferPanel->Freeze();
    //colorPanel->Freeze();
    SetChoicebook(EffectsPanel1->EffectChoicebook, effectName);
    //wxWindow* p = EffectsPanel1->GetSelectedPanel();
    //p->Freeze();
    Model *model = GetModel(modelName);
    if (setDefaults) {
        ResetPanelDefaultSettings(effectName, model, false);
    }

    EffectsPanel1->SetEffectPanelStatus(model, effectName, startTimeMs, endTimeMs);
    SetEffectControls(settings);
    SetEffectControls(palette);
    RenderableEffect *ef = GetEffectManager().GetEffect(effectName);
    if (ef != nullptr) {
        colorPanel->SetColorCount(ef->GetColorSupportedCount());
        colorPanel->SetSupports(ef->SupportsLinearColorCurves(settings), ef->SupportsRadialColorCurves(settings));
    } else {
        colorPanel->SetColorCount(8);
        spdlog::warn("Setting effect controls for unknown effect type: {}", effectName);
    }
    //p->Thaw();
    //blendingPanel->Thaw();
    //bufferPanel->Thaw();
    //colorPanel->Thaw();
}

static wxString NormalizeFloatForControl(BESLIDERTYPE type, const wxString& value) {
    double d;
    if (!value.ToCDouble(&d)) return value;
    switch (type) {
        case BE_FLOAT1:
            return wxString::Format("%.1f", d);
        case BE_FLOAT2:
        case BE_FLOAT360:
            return wxString::Format("%.2f", d);
        default:
            return value;
    }
}

bool xLightsFrame::ApplySetting(wxString name, const wxString &value, int count)
{

    bool res = true;
    auto orig = name;
    wxWindow* ContextWin = nullptr;
	if (name.StartsWith("E_")) {
		ContextWin = EffectsPanel1;
	} else if (name.StartsWith("T_")) {
        // Layers selected is not stored in a control so we handle it here
        if (name == "T_LayersSelected") {
            blendingPanel->SetLayersSelected(value.ToStdString());
            return res;
        }

	    if (name == "T_CHECKBOX_OverlayBkg") {
			//temporary until this key is remapped
			ContextWin = bufferPanel;
		} else {
			ContextWin = blendingPanel;
		}
	} else if (name.StartsWith("B_")) {
	    ContextWin = bufferPanel;
	} else if (name.StartsWith("C_")) {
		ContextWin = colorPanel;
	} else if (name.StartsWith("X_")) {
        // This is used for properties that are not displayed on a panel ... but are typically accessed via the right click menu on an effect
        return res;
    } else {
        spdlog::error("ApplySetting: Unable to panel type for: {}", (const char*)name.c_str());
        return false;
	}

    name = "ID_" + name.Mid(2);
	wxWindow *CtrlWin = wxWindow::FindWindowByName(name, ContextWin);

    if (CtrlWin != nullptr) {
		if (name.StartsWith("ID_SLIDER")) {
			wxSlider* ctrl = (wxSlider*)CtrlWin;
            long tempLong;
			if (value.ToLong(&tempLong)) {
				ctrl->SetValue(tempLong);

				wxScrollEvent event(wxEVT_SLIDER, ctrl->GetId());
				event.SetEventObject(ctrl);
				event.SetInt(tempLong);
				ctrl->ProcessWindowEvent(event);
			}
        } else if (name.StartsWith("ID_TEXTCTRL")) {
			wxTextCtrl* ctrl = dynamic_cast<wxTextCtrl*>(CtrlWin);
            if (ctrl != nullptr) {
                wxString v = value;
                if (auto* beCtrl = dynamic_cast<BulkEditTextCtrl*>(ctrl)) {
                    v = NormalizeFloatForControl(beCtrl->GetBESliderType(), v);
                }
                ctrl->SetValue(v);
            } else {
                // some text ctrls have been replaced with combo boxes ... maybe this is one of those
                wxComboBox* comboCtrl = dynamic_cast<wxComboBox*>(CtrlWin);
                if (comboCtrl != nullptr) {
                    wxString v = value;
                    if (auto* beCombo = dynamic_cast<BulkEditComboBox*>(comboCtrl)) {
                        v = NormalizeFloatForControl(beCombo->GetBESliderType(), v);
                    }
                    comboCtrl->SetValue(v);
                } else {
                    wxASSERT(false);
                }
            }
		} else if (name.StartsWith("ID_SPINCTRL")) {
			wxSpinCtrl* ctrl = (wxSpinCtrl*)CtrlWin;
			ctrl->SetValue(wxAtoi(value));
		} else if (name.StartsWith("ID_CHOICE")) {
			// A choice paired with a radio (State/Faces: state or phoneme vs timing
			// track) only selects its radio when it holds a value. Effects can store
			// the unused source as an empty key (e.g. E_CHOICE_State_TimingTrack=),
			// which would otherwise flip the panel to that source and write it back.
			wxString nn = "IDD_RADIOBUTTON" + name.SubString(9, name.size());
			wxRadioButton *b = value.empty() ? nullptr : (wxRadioButton*)wxWindow::FindWindowByName(nn, ContextWin);
			if (b != nullptr) {
				b->SetValue(true);
				wxCommandEvent evt(wxEVT_RADIOBUTTON, b->GetId());
				evt.SetEventObject(b);
                b->ProcessWindowEvent(evt); // dont post ... if we post it gets processed in the wrong order
			}

			wxChoice* ctrl = (wxChoice*)CtrlWin;
            if (!ctrl->SetStringSelection(value) && value.StartsWith("**")) {
                ctrl->Append(value);
                ctrl->SetStringSelection(value);
            }
            if (ctrl->GetStringSelection() != value && count < 10) {
                // if did not take ... possibly because it has not loaded the values yet
                // If it doesn't take after 10 attempts, the "value" is not in the list of possible values
                // so we'll just use whatever the default/last value is to prevent an infinite loop
                // waiting for the value to to be added
                wxCommandEvent event(EVT_SETEFFECTCHOICE);
                event.SetString(orig + "|" + value);
                event.SetInt(count + 1);
                wxPostEvent(this, event);
            } else {
                wxCommandEvent event(wxEVT_CHOICE, ctrl->GetId());
                event.SetEventObject(ctrl);
                event.SetString(ctrl->GetStringSelection());
                ctrl->ProcessWindowEvent(event);
            }
        } else if (name.StartsWith("ID_BUTTON")) {
            if (name.StartsWith("ID_BUTTON_Palette")) {
                colorPanel->SetButtonColor((ColorCurveButton*)CtrlWin, value.ToStdString());
            }
		} else if (name.StartsWith("ID_CHECKBOX")) {
			wxCheckBox* ctrl = (wxCheckBox*)CtrlWin;
            long tempLong;
			if (value.ToLong(&tempLong)) {
				ctrl->SetValue(tempLong != 0);
				wxCommandEvent evt(wxEVT_COMMAND_CHECKBOX_CLICKED, ctrl->GetId());
				evt.SetEventObject(ctrl);
				evt.SetInt(tempLong != 0);
				ctrl->ProcessWindowEvent(evt);
			}
		} else if (name.StartsWith("ID_NOTEBOOK")) {
			wxNotebook* ctrl = (wxNotebook*)CtrlWin;
			for (size_t z = 0; z < ctrl->GetPageCount(); z++) {
				if (value == ctrl->GetPageText(z)) {
					ctrl->SetSelection(z);
				}
			}
		} else if (name.StartsWith("ID_FILEPICKER") || name.StartsWith("ID_0FILEPICKER")) {
			wxFilePickerCtrl *picker = (wxFilePickerCtrl*)CtrlWin;
			picker->SetPath(value);  // SetPath bypasses wxFLP_FILE_MUST_EXIST so empty paths clear the control correctly

			wxFileDirPickerEvent evt(wxEVT_FILEPICKER_CHANGED, picker, picker->GetId(), value);
			evt.SetEventObject(picker);
			picker->ProcessWindowEvent(evt);
		} else if (name.StartsWith("ID_FONTPICKER")) {
			wxFontPickerCtrl *picker = (wxFontPickerCtrl*)CtrlWin;
			wxFont oldfont;
			oldfont.SetNativeFontInfoUserDesc(value);
			picker->SetSelectedFont(oldfont);
		} else if (name.StartsWith("ID_COLOURPICKER")) {
            wxColour c(value);
            // BulkEditColourPickerCtrl (used by JsonEffectPanel) extends
            // xlColourPickerButton → wxPanel, NOT wxColourPickerCtrl.  Both
            // types share the same name prefix and both expose SetColour(), so
            // check via dynamic_cast to avoid calling into the wrong vtable.
            xlColourPickerButton* pickerBtn = dynamic_cast<xlColourPickerButton*>(CtrlWin);
            if (pickerBtn != nullptr) {
                pickerBtn->SetColour(c);
            } else {
                wxColourPickerCtrl* picker = dynamic_cast<wxColourPickerCtrl*>(CtrlWin);
                if (picker != nullptr) {
                    picker->SetColour(c);
                }
            }
        } else if (name.StartsWith("ID_CUSTOM")) {
            xlCustomControl *custom = dynamic_cast<xlCustomControl *>(CtrlWin);
            if (custom != nullptr) {
                custom->SetValue(value.ToStdString());
            }
        } else if (name.StartsWith("ID_VALUECURVE")) {
            ValueCurveButton *vcb = dynamic_cast<ValueCurveButton *>(CtrlWin);
            if (vcb != nullptr) {
                vcb->SetValue(value.ToStdString());
                vcb->GetValue()->SetId(vcb->GetName().ToStdString());
            }
        } else if (name.StartsWith("ID_TOGGLEBUTTON")) {
            wxToggleButton *vcb = dynamic_cast<wxToggleButton *>(CtrlWin);
            if (vcb != nullptr) {
                vcb->SetValue(wxAtoi(value) != 0);
            }
        } else {
			spdlog::error("ApplySetting: Unknown type: {}", (const char*)name.c_str());
            res = false;
            wxASSERT(false);
        }
    } else {
		if (name.StartsWith("ID_")) {
			//check if the control has been renamed to be ignored
			wxString nn = "IDD_" + name.SubString(3, name.size());
			CtrlWin = wxWindow::FindWindowByName(nn, ContextWin);
		}
		if (CtrlWin == nullptr) {
            spdlog::error("ApplySetting: Unable to find: {}", (const char*)name.c_str());
            res = false;
            wxASSERT(false);
        }
	}
    return res;
}

void xLightsFrame::SetEffectChoice(wxCommandEvent& event)
{
    auto v = wxSplit(event.GetString(), '|');
    if (v.size() == 2) {
        ApplySetting(v[0], v[1], event.GetInt());
    } else {
        wxASSERT(false);
    }
}

void xLightsFrame::TipOfDayReady(wxCommandEvent& event)
{
    // Any nested event loop can deliver this, so only note that the content is
    // here; ShowStartupTip decides when it goes up.
#ifdef __WXMSW__
    _tod.SetTODXMLFile(event.GetString());
#else
    _tod->SetTODXMLFile(event.GetString());
#endif
    _startupTipReady = true;
    ShowStartupTip();
}

void xLightsFrame::ShowStartupTip()
{
    if (!_startupTipReady || !_showStartupTip) {
        return;
    }
    // A show or sequence may be loading, or a question may be up.
    // Quitting can be cancelled and a batch render ends, so those wait too.
    // A progress dialog disables the frame without being modal. The tip page downloads
    // on this thread, which would stall the lights during playback or output.
    // Drag and drop does not capture the mouse, hence the button check. The tip takes
    // the keyboard focus, so not while somebody types or draws a model either. An empty
    // text field may just have the focus since startup.
    auto* text = dynamic_cast<wxTextEntry*>(wxWindow::FindFocus());
    const char* waitingFor = nullptr;
    if (!IsEnabled() || IsModalDialogOpen()) {
        waitingFor = "a dialog is open";
    } else if (IsSequenceBusy() || _inSetDir > 0 || _inCloseSequence > 0) {
        waitingFor = "a show or sequence is loading or closing";
    } else if (_renderMode) {
        waitingFor = "a batch render is running";
    } else if (IsExiting()) {
        waitingFor = "xLights is closing";
    } else if (wxGetMouseState().LeftIsDown()) {
        waitingFor = "the mouse button is down";
    } else if (LayoutEditInProgress()) {
        waitingFor = "a model is being drawn";
    } else if (text != nullptr && text->IsEditable() && !text->IsEmpty()) {
        waitingFor = "a text field has the focus";
    } else if (playType != PLAY_TYPE_STOPPED) {
        waitingFor = "something is playing or paused";
    } else if (_outputManager.IsOutputting()) {
        waitingFor = "lights are on";
    }
    if (waitingFor != nullptr) {
        // After two minutes it is no longer a startup tip; leave it for the next launch.
        if (++_startupTipRetries < 240) {
            _startupTipTimer.StartOnce(500);
        } else {
            _startupTipReady = false;
            spdlog::debug("No startup tip this time, still waiting: {}.", waitingFor);
        }
        return;
    }
    _startupTipReady = false;
    // only show tip of the day if show directory is set
    if (CurrentDir != "") {
#ifdef __WXMSW__
        _tod.DoTipOfDay(false);
#else
        _tod->DoTipOfDay(false);
#endif
    }
}

void xLightsFrame::SetEffectDuration(wxCommandEvent& event)
{
    mainSequencer->SetEffectDuration(event.GetString(), event.GetInt());
}

void xLightsFrame::ApplyLast(wxCommandEvent& event)
{
    // Handle the EVT_APPLYLAST event
    SettingsMap* pSettingsMap = (SettingsMap*)event.GetClientData();
    SetEffectControlsApplyLast(*pSettingsMap);
    delete pSettingsMap;

    ValidatePanels();
}

void xLightsFrame::SetEffectControlsApplyLast(const SettingsMap &settings) {
    // Now Apply those settings with APPLYLAST in their name ... last
    for (const auto& it : settings) {
        if (it.first.find("APPLYLAST") != std::string::npos)
        {
            ApplySetting(wxString(it.first.c_str()), ToWXString(it.second));
        }
    }

    ValidatePanels();
}

void xLightsFrame::ResetPanelDefaultSettings(const std::string& effect, const Model* model, bool optionbased)
{
    // Same hazard as ResetAllPanelDefaultSettings below: reachable (e.g. via
    // key-bound effect actions) before the sequencer tab is built, when these
    // panel pointers are still null.
    if (EffectsPanel1 == nullptr || blendingPanel == nullptr || bufferPanel == nullptr || colorPanel == nullptr) {
        return;
    }
    SetChoicebook(EffectsPanel1->EffectChoicebook, effect);
    blendingPanel->SetDefaultControls(model, optionbased);
    bufferPanel->SetDefaultControls(model, optionbased);
    colorPanel->SetDefaultSettings(optionbased);

    // do the effect setting last as it may want to override some of the above
    // this should be used sparingly ...
    EffectsPanel1->SetDefaultEffectValues(effect);
}
void xLightsFrame::ResetAllPanelDefaultSettings() {
    // At app exit the reset is pointless (every panel is about to be
    // destroyed) and it has crashed inside SetDefaultEffectValues on
    // partially torn-down panels — the panels only need defaults when
    // another sequence can still be opened.
    if (IsExiting()) {
        return;
    }
    // CloseSequence() runs on paths (e.g. show-folder setup) that fire before
    // the sequencer tab is built, leaving these panel pointers null. Calling
    // through a null EffectsPanel1 faults inside SetDefaultEffectValues (its
    // own guard can't help once 'this' is null) — guard at the call site, as
    // the rest of CloseSequence() already does for its panels.
    if (EffectsPanel1 == nullptr || blendingPanel == nullptr || bufferPanel == nullptr || colorPanel == nullptr) {
        return;
    }
    EffectsPanel1->SetDefaultEffectValues(); // set ALL the panel defaults
    
    // Now do the explicits to set to what we want for the default state
    SetChoicebook(EffectsPanel1->EffectChoicebook, "Off");
    blendingPanel->SetDefaultControls(nullptr, false);
    bufferPanel->SetDefaultControls(nullptr, false);
    colorPanel->SetDefaultSettings(false);
    EffectsPanel1->SetDefaultEffectValues("Off");
}


void xLightsFrame::SetEffectControls(const SettingsMap &settings) {

    bool applylast = false;

    for (const auto& it : settings) {
        if (it.first.find("APPLYLAST") == std::string::npos &&
            it.first.find("Definition") != std::string::npos) {
            ApplySetting(it.first, ToWXString(it.second));
        }
    }

	// Apply those settings without APPLYLAST in their name first
    for (const auto& it : settings) {
		if (it.first.find("APPLYLAST") == std::string::npos) {
            if (it.first.find("Definition") == std::string::npos) {
                ApplySetting(it.first, ToWXString(it.second));
            }
        } else {
            applylast = true;
        }
    }

    MixTypeChanged = true;
    FadesChanged = true;

    if (applylast) {
        // we do this asynchronously as we tyically need other events to process first
        wxCommandEvent event(EVT_APPLYLAST);
        event.SetClientData(new SettingsMap(settings));
        wxPostEvent(this, event);
    } else {
        ValidatePanels();
    }
}

void xLightsFrame::ValidatePanels()
{
    blendingPanel->ValidateWindow();
    bufferPanel->ValidateWindow();
    colorPanel->ValidateWindow();
    wxCommandEvent e(EVT_VALIDATEWINDOW);
    wxPostEvent(EffectsPanel1->GetSelectedPanel(), e);
}

std::string xLightsFrame::GetEffectTextFromWindows(std::string &palette) const
{
    int selection = EffectsPanel1->EffectChoicebook->GetSelection();
    wxString effectText = EffectsPanel1->GetEffectString(selection);
    auto appendWithComma = [&effectText](const wxString& part) {
        if (part.IsEmpty()) return;
        if (!effectText.IsEmpty() && effectText.Last() != ',') {
            effectText += ",";
        }
        effectText += part;
    };
    appendWithComma(blendingPanel->GetBlendingString());
    appendWithComma(bufferPanel->GetBufferString());
    palette = colorPanel->GetColorString();
    return ToStdString(effectText);
}

void xLightsFrame::ForceSequencerRefresh(wxCommandEvent& event)
{
    DoForceSequencerRefresh();
}

void xLightsFrame::DoForceSequencerRefresh()
{
    _sequenceElements.PopulateRowInformation();
    ResizeMainSequencer();
}

void xLightsFrame::CapturePerspectiveViewSettings(Perspective& p) const
{
    if (p.gridSpacing != mGridSpacing) {
        p.gridSpacing = mGridSpacing;
        p.gridSpacingPixels = 0;
    }
    p.iconSize = mIconSize;
}

void xLightsFrame::ViewSizePreferencesChanged()
{
    mGridSpacingPreference = mGridSpacing;
    mIconSizePreference = mIconSize;

    if (mCurrentPerpective != nullptr &&
        (mCurrentPerpective->gridSpacing != mGridSpacing || mCurrentPerpective->iconSize != mIconSize)) {
        CapturePerspectiveViewSettings(*mCurrentPerpective);
        MarkPerspectivesUnsaved();
    }
}

void xLightsFrame::ApplyPerspectiveViewSettings(const Perspective& p)
{
    static const std::set<int> validGridSpacing = { 12, 16, 24, 32, 48 };
    static const std::set<int> validIconSize = { 16, 24, 32, 48 };

    bool changed = false;
    if (p.gridSpacing != mGridSpacing && validGridSpacing.contains(p.gridSpacing)) {
        SetGridSpacing(p.gridSpacing);
        changed = true;
    }
    if (p.iconSize != mIconSize && validIconSize.contains(p.iconSize)) {
        SetToolIconSize(p.iconSize);
        changed = true;
    }
    if (changed) {
        ResizeMainSequencer();
    }
}

// A perspective's settings string carries the arrangement of both AUI managers:
// the sequencer tab's m_mgr, then this separator, then the layout tab's
// layout_mgr.  The separator's leading '|' lands directly after the sequencer
// string's own trailing '|', producing an empty pane part -- which is exactly
// where wxAuiManager::LoadPerspective stops parsing.  So an older xLights build
// that knows nothing about the layout half still loads the sequencer half
// correctly instead of choking on the tail.  Each half ends with the display
// scaling it was saved at (see WithDisplayScale), which works the same way.
static const wxString PERSPECTIVE_LAYOUT_SEP = "|@@XLLAYOUT@@|";

void xLightsFrame::SplitPerspectiveSettings(const wxString& combined, wxString& sequencer, wxString& layout)
{
    int pos = combined.Find(PERSPECTIVE_LAYOUT_SEP);
    if (pos == wxNOT_FOUND) {
        sequencer = combined;
        layout.clear();
        return;
    }
    sequencer = combined.Left(pos);
    layout = combined.Mid(pos + PERSPECTIVE_LAYOUT_SEP.length());
}

wxString xLightsFrame::SaveSequencerPerspective()
{
    if (savedPaneShown.empty()) {
        return WithDisplayScale(m_mgr->SavePerspective(), this);
    }
    // Off the Sequencer tab, ShowHideAllSequencerWindows(false) marks the
    // stashed floating panes hidden in their own pane info, so a plain
    // SavePerspective would record them as hidden and they would never come
    // back.  Put the recorded visibility back just long enough to serialize --
    // no Update() runs in between, so nothing is drawn.
    wxAuiPaneInfoArray& info = m_mgr->GetAllPanes();
    std::vector<size_t> restored;
    for (size_t x = 0; x < info.size(); x++) {
        if (!info[x].IsOk() || info[x].IsShown()) continue;
        auto it = savedPaneShown.find(info[x].name);
        if (it != savedPaneShown.end() && it->second) {
            info[x].Show();
            restored.push_back(x);
        }
    }
    wxString p = WithDisplayScale(m_mgr->SavePerspective(), this);
    for (size_t x : restored) {
        info[x].Hide();
    }
    return p;
}

wxString xLightsFrame::BuildPerspectiveSettings()
{
    // Until the Sequencer tab has been arranged, m_mgr only holds the sizes from
    // a window that was not at its real size yet.  Keep that half as the current
    // perspective has it, or empty: DoLoadPerspective then uses the default.
    wxString sequencer;
    if (_sequencerArranged) {
        sequencer = SaveSequencerPerspective();
    } else if (mCurrentPerpective != nullptr) {
        wxString unused;
        SplitPerspectiveSettings(mCurrentPerpective->settings, sequencer, unused);
    }
    wxString layout = layoutPanel != nullptr ? layoutPanel->GetLayoutPerspective() : wxString();
    if (layout.empty()) {
        return sequencer;
    }
    if (!sequencer.empty() && !sequencer.EndsWith("|")) {
        sequencer += "|";
    }
    return sequencer + PERSPECTIVE_LAYOUT_SEP + layout;
}

void xLightsFrame::RestoreLayoutPerspective()
{
    if (mCurrentPerpective == nullptr || layoutPanel == nullptr) {
        return;
    }
    wxString sequencer;
    wxString layout;
    SplitPerspectiveSettings(mCurrentPerpective->settings, sequencer, layout);
    if (!layout.empty()) {
        layoutPanel->ApplyLayoutPerspective(layout);
    }
}

void xLightsFrame::DoLoadPerspective(Perspective* perspective)
{

    if (perspective == nullptr) {
        spdlog::warn("xLightsFrame::LoadPerspective Null perspective.");
        return;
    }

    wxString name = perspective->name;
    wxString settings;
    wxString layoutSettings;
    SplitPerspectiveSettings(perspective->settings, settings, layoutSettings);
    if (name.ToStdString() != _currentPerspectiveName) {
        _currentPerspectiveName = name.ToStdString();
        MarkPerspectivesUnsaved();
        mCurrentPerpective = perspective;
    }
    if (perspective->settings.empty()) {
        SyncFloatingPanePositions();
        wxString combined = BuildPerspectiveSettings();
        SplitPerspectiveSettings(combined, settings, layoutSettings);
        perspective->settings = combined.ToStdString();
        perspective->version = "3.0";
        CapturePerspectiveViewSettings(*perspective);
        spdlog::debug("Saved perspective.");
        LogPerspective(settings);
    }
    if (settings.empty()) {
        settings = DefaultSequencerPerspective();
    }
    spdlog::debug("Loading perspective {}", name.ToStdString());
    PushTraceContext();
    AddTraceMessage(settings);
    LogPerspective(settings);
    m_mgr->LoadPerspective(ToDisplayScale(settings, this), true);
    _sequencerArranged = true;
    PopTraceContext();
    RestoreSequencerPaneTitles();

    //perspectives may have been saved without the maximize button flag, we'll
    //make sure it's turned on.  Make sure Dockable state matches menu options/configuration
    m_mgr->GetPane("ModelPreview").MaximizeButton(true).Dockable(IsDockable("MP"));
    m_mgr->GetPane("HousePreview").MaximizeButton(true).Dockable(IsDockable("HP"));
    m_mgr->GetPane("DisplayElements").MaximizeButton(true);

    ShowHideAllSequencerWindows(true);

    if (perspective->version == "1.0" || perspective->version.empty()) {
        //did not have the layer settings panel
        m_mgr->GetPane("LayerSettings").Dock().Left().Show();

        _modelPreviewPanel->Refresh(false);
        _housePreviewPanel->Refresh(false);
        m_mgr->Update();

        perspective->version = "3.0";
        SyncFloatingPanePositions();
        wxString p = BuildPerspectiveSettings();
        perspective->settings = p.ToStdString();
        CapturePerspectiveViewSettings(*perspective);
        spdlog::debug("Saved perspective.");
        LogPerspective(p);
    } else {
        _modelPreviewPanel->Refresh(false);
        _housePreviewPanel->Refresh(false);
        m_mgr->Update();
    }

    ApplyPerspectiveViewSettings(*perspective);
    if (!layoutSettings.empty() && layoutPanel != nullptr) {
        layoutPanel->ApplyLayoutPerspective(layoutSettings);
    }

    // After a perspective load creates a floating House Preview / Model Preview
    // frame, the embedded Metal canvas comes up gray until the user manually
    // docks and re-floats the pane. The exact root cause is in MTKView /
    // CAMetalLayer state set up during AUI's initial reparent, but the user
    // workaround is reliable, so apply it programmatically: dock the pane and
    // re-float it at the same position. The original perspective string is
    // untouched — only the live layout cycles.
    {
        std::vector<std::string> recoverNames;
        std::vector<wxPoint> recoverPos;
        std::vector<wxSize> recoverSize;
        wxAuiPaneInfoArray& panes = m_mgr->GetAllPanes();
        for (size_t x = 0; x < panes.size(); ++x) {
            if (!panes[x].IsFloating() || !panes[x].IsShown() || panes[x].frame == nullptr) continue;
            std::string name = panes[x].name.ToStdString();
            if (name != "HousePreview" && name != "ModelPreview") continue;
            recoverNames.push_back(name);
            // Use AUI's stored floating_pos/floating_size rather than the live
            // native frame position, which on macOS may already be shifted by
            // Cocoa after a Hide()/Show() cycle.
            recoverPos.push_back(panes[x].floating_pos);
            recoverSize.push_back(panes[x].floating_size);
        }
        if (!recoverNames.empty()) {
            for (const auto& nm : recoverNames) {
                wxAuiPaneInfo& pane = m_mgr->GetPane(nm);
                if (pane.IsOk()) pane.Dock();
            }
            m_mgr->Update();
            for (size_t i = 0; i < recoverNames.size(); ++i) {
                wxAuiPaneInfo& pane = m_mgr->GetPane(recoverNames[i]);
                if (pane.IsOk()) {
                    pane.Float().FloatingPosition(recoverPos[i]).FloatingSize(recoverSize[i]);
                }
            }
            m_mgr->Update();
        }
    }

    if (m_mgr->GetPane("EffectPresets").IsShown() && !_effectPresetsInitialized && EffectTreeDlg != nullptr) {
        EffectTreeDlg->InitItems(_effectPresetManager);
        _effectPresetsInitialized = true;
    }

    if (tempEffectAssistMode == EFFECT_ASSIST_ALWAYS_OFF) {
        SetEffectAssistWindowState(false);
    } else if (tempEffectAssistMode == EFFECT_ASSIST_ALWAYS_ON) {
        bool visible = m_mgr->GetPane("EffectAssist").IsShown();
        if (!visible) {
            tempEffectAssistMode = EFFECT_ASSIST_NOT_IN_PERSPECTIVE;
        }
    }

    for (int i = 0; i < 10; i++) {
        if (perspectives[i].p != nullptr) {
            MenuItemPerspectives->Check(perspectives[i].id, perspectives[i].p == perspective);
        }
    }
    UpdateLayoutSave();
    UpdateViewMenu();
}

void xLightsFrame::LoadPerspective(wxCommandEvent& event)
{
    Perspective* perspective = (Perspective*)(event.GetClientData());
    mCurrentPerpective = perspective;
    DoLoadPerspective(mCurrentPerpective);
}

void xLightsFrame::OnMenuItemViewSavePerspectiveSelected(wxCommandEvent& event)
{
    // Perspectives are kept in the layout file, which is not written during a session.
    if (RefuseIfLayoutLocked() || RefuseIfCollabHostOnly("save perspectives")) {
        return;
    }

    if (mCurrentPerpective != nullptr)
    {
        wxMessageDialog confirm(this, _("Are you sure you want to save the current view as perspective \"") + mCurrentPerpective->name + "\"?", _("Confirm"), wxYES | wxNO);
        if (confirm.ShowModal() == wxID_YES)
        {
            SaveCurrentPerspective();
        }
    }
}

void xLightsFrame::SaveCurrentPerspective()
{
    SyncFloatingPanePositions();
    wxString p = BuildPerspectiveSettings();
    mCurrentPerpective->settings = p.ToStdString();
    mCurrentPerpective->version = "3.0";
    CapturePerspectiveViewSettings(*mCurrentPerpective);
    // Kept, the pixels would give another size at the next start on a screen with another scaling.
    mCurrentPerpective->gridSpacingPixels = 0;
    _currentPerspectiveName = mCurrentPerpective->name;
    spdlog::debug("Saved perspective.");
    LogPerspective(p);
    MarkPerspectivesUnsaved();
    SavePerspectives();
}

void xLightsFrame::OnMenuItemViewSaveAsPerspectiveSelected(wxCommandEvent& event)
{
    if (RefuseIfLayoutLocked() || RefuseIfCollabHostOnly("save perspectives")) {
        return;
    }
    wxString name = wxGetTextFromUser("Enter name of perspective", "Perspective Name");
    if (name.size() > 0) {
        for (const auto& p : _perspectives)
        {
            if (p.name == name.ToStdString())
            {
                int answer = wxMessageBox("Enter new name?", "Duplicate Name", wxYES_NO);
                if (answer == wxYES) {
                    OnMenuItemViewSaveAsPerspectiveSelected(event);
                }
                return;
            }
        }

        Perspective pv;
        pv.name = name.ToStdString();
        pv.settings = "";
        pv.version = "3.0";
        _perspectives.push_back(pv);
        mCurrentPerpective = &_perspectives.back();
        SaveCurrentPerspective();
        perspectivePanel->SetPerspectives(this);
        LoadPerspectivesMenu();
        DoLoadPerspective(mCurrentPerpective);
    }
}

void xLightsFrame::TurnOnOutputToLights(wxCommandEvent& event)
{
    EnableOutputs(true);
}

void xLightsFrame::PlayJukeboxItem(wxCommandEvent& event)
{
    jukeboxPanel->PlayItem(event.GetInt());
}

void xLightsFrame::PerspectivesChanged(wxCommandEvent& event)
{
    LoadPerspectivesMenu();
    if (event.GetEventType() == EVT_PERSPECTIVES_CHANGED) {
        MarkPerspectivesUnsaved();
    } else {
        UnsavedRgbEffectsChanges = true; // EVT_RGBEFFECTS_CHANGED: views and others
    }
    UpdateLayoutSave();
    UpdateViewMenu();
}

void xLightsFrame::ShowDisplayElements(wxCommandEvent& event)
{
    displayElementsPanel->Initialize();
    wxAuiPaneInfo & info = m_mgr->GetPane("DisplayElements");
    info.Show();
    m_mgr->Update();
    UpdateViewMenu();
}

void xLightsFrame::ShowHideSelectEffectsWindow(wxCommandEvent& event)
{
    TogglePaneVisibility("SelectEffect", true);
}

void xLightsFrame::OnMenuDockAllSelected(wxCommandEvent& event)
{
    if (Notebook1->GetSelection() == LAYOUTTAB) {
        layoutPanel->DockAll();
    } else {
        ResetAllSequencerWindows();
    }
}

void xLightsFrame::ShowHideBufferSettingsWindow(wxCommandEvent& event)
{
    TogglePaneVisibility("LayerSettings", true);
}

void xLightsFrame::ShowHideDisplayElementsWindow(wxCommandEvent& event)
{
    TogglePaneVisibility("DisplayElements", true);
}

void xLightsFrame::ShowHideEffectSettingsWindow(wxCommandEvent& event)
{
    TogglePaneVisibility("Effect", true);
}

void xLightsFrame::ShowHideColorWindow(wxCommandEvent& event)
{
    TogglePaneVisibility("Color", true);
}

void xLightsFrame::ShowHideLayerBlendingWindow(wxCommandEvent& event)
{
    TogglePaneVisibility("LayerTiming", true);
}

void xLightsFrame::ShowHideModelPreview(wxCommandEvent& event)
{
    TogglePaneVisibility("ModelPreview", true);
}

void xLightsFrame::ShowHideHousePreview(wxCommandEvent& event)
{
    TogglePaneVisibility("HousePreview", true);
}

void xLightsFrame::ShowHideEffectDropper(wxCommandEvent& event)
{
    TogglePaneVisibility("EffectDropper", true);
}

void xLightsFrame::ShowHidePerspectivesWindow(wxCommandEvent& event)
{
    TogglePaneVisibility("Perspectives", true);
}

void xLightsFrame::ShowHideEffectAssistWindow(wxCommandEvent& event)
{
    bool nowShown = false;
    if (!TogglePaneVisibility("EffectAssist", true, &nowShown)) {
        return;
    }
    // tempEffectAssistMode, not mEffectAssistMode: this toggle is a session
    // override and must not rewrite the saved preference.
    tempEffectAssistMode = nowShown ? EFFECT_ASSIST_ALWAYS_ON : EFFECT_ASSIST_ALWAYS_OFF;
}

TimingElement* xLightsFrame::AddTimingElement(const std::string& name, const std::string &subType)
{
    std::string n = RemoveUnsafeXmlChars(name);
    int nn = 1;

    // make sure the name is unique ... adding a sequence number if it isnt
    while (_sequenceElements.GetElement(n) != nullptr) {
        n = wxString::Format("%s_%d", name.c_str(), nn++).ToStdString();
    }

    // Its own undo step unless it is part of a larger recorded edit.
    if (NewElementsRecorder::Active(_sequenceElements) == nullptr && !_sequenceElements.GetCommandExecutor().InBatch()) {
        _sequenceElements.get_undo_mgr().CreateUndoStep();
    }
    TimingElement* e = ElementEdits::AddTimingTrack(_sequenceElements, -1, n, subType);
    if (e == nullptr) {
        return nullptr;
    }
    // Deactivate active timing mark so new one is selected;
    _sequenceElements.DeactivateAllTimingElements(true);
    e->SetActive(true);
    _sequenceElements.AddTimingToCurrentView(n);
    wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
    wxPostEvent(this, eventRowHeaderChanged);
    return e;
}

void xLightsFrame::DeleteTimingElement(const std::string& name)
{
    displayElementsPanel->RemoveModelFromLists(name);
    _sequenceElements.get_undo_mgr().CreateUndoStep();
    ElementEdits::DeleteElement(_sequenceElements, name);
    wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
    wxPostEvent(this, eventRowHeaderChanged);
}

void xLightsFrame::RenameTimingElement(const std::string& old_name, const std::string& new_name)
{
    _sequenceElements.get_undo_mgr().CreateUndoStep();
    ElementEdits::RenameTimingTrack(_sequenceElements, old_name, new_name);
    wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
    wxPostEvent(this, eventRowHeaderChanged);
    CurrentSeqXmlFile->SetTimingSectionName(old_name, new_name);

    // Refresh timing track choices on effect panels that use them
    wxCommandEvent evt(EVT_SETTIMINGTRACKS);
    std::string timingtracks;
    for (size_t i = 0; i < _sequenceElements.GetElementCount(); i++) {
        Element* e = _sequenceElements.GetElement(i);
        if (e->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
            if (!timingtracks.empty()) timingtracks += "|";
            timingtracks += e->GetName();
        }
    }
    evt.SetString(timingtracks);
    for (int i = 0; i < (int)effectManager.size(); i++) {
        auto panel = effectPanelManager.GetPanel(i, nullptr);
        if (panel) wxPostEvent(panel, evt);
    }
}

int LowerTS(float t, int intervalMS)
{
    int res = t * 1000;
    res += intervalMS / 2;
    res /= intervalMS;
    res *= intervalMS;
    return res;
}

int UpperTS(float t, int intervalMS)
{
    int res = t * 1000;
    res += intervalMS / 2;
    res /= intervalMS;
    res *= intervalMS;
    return res;
}

void PTProgress(int p)
{
    // Update progress callback
}

std::map<int, std::vector<float>> xLightsFrame::LoadPolyphonicTranscription(AudioManager* audio, int intervalMS)
{
    std::map<int, std::vector<float>> res;

    if (audio != nullptr) {
        try {
            if (!audio->IsPolyphonicTranscriptionDone()) {
                spdlog::info("Processing Polyphonic Transcription to produce notes");
                audio->DoPolyphonicTranscription(&PTProgress);
                spdlog::info("Processing Polyphonic Transcription - DONE");
            }
        } catch (...) {
            spdlog::warn("Exception caught processing Polyphonic Transcription");
        }

        spdlog::debug("Interval {}.", intervalMS);

        int frames = audio->LengthMS() / intervalMS;

        for (int i = 0; i < frames; i++) {
            auto pdata = audio->GetFrameData(i, "", true);
            if (pdata != nullptr) {
                res[i*intervalMS] = pdata->notes;
            }
        }

        //if (logger_pianodata.isDebugEnabled()) {
        //    logger_pianodata.debug("Note data calculated:");
        //    logger_pianodata.debug("Time MS, Keys");
        //    for (auto it = res.begin(); it != res.end(); ++it)
        //    {
        //        std::string keys = "";
        //        for (auto it2 = it->second.begin(); it2 != it->second.end(); ++it2)
        //        {
        //            keys += " " + std::string(wxString::Format("%f", *it2).c_str());
        //        }
        //        logger_pianodata.debug("%d,%s", it->first, (const char *)keys.c_str());
        //    }
        //}

    }
    else
    {
        spdlog::warn("Polyphonic Transcription requires a media file to scan.");
    }

    return res;
}

std::map<int, std::vector<float>> xLightsFrame::LoadAudacityFile(std::string file, int intervalMS)
{
    std::map<int, std::vector<float>> res;

    spdlog::debug("Processing audacity file " + file);
    spdlog::debug("Interval {}.", intervalMS);
    spdlog::debug("Start,End,midinote");

    wxTextFile f(file);

    if (f.Open())
    {
        wxString l = f.GetFirstLine();
        while (!f.Eof())
        {
            if (l != "") // skip blank lines
            {
                std::vector<float> components = NoteImportDialog::Parse(l);
                if (components.size() != 3)
                {
                    // this is a problem ... there should be 3 floating point numbers
                    spdlog::warn("Invalid data in audacity file - 3 tab separated floating point values expected: '" + l.ToStdString() + "'");
                    break;
                }
                else
                {
                    int start = LowerTS(components[0], intervalMS);
                    int end = UpperTS(components[1], intervalMS);
                    spdlog::debug("{},{},{} -> {},{}", components[0], components[1], components[2], start, end);
                    for (int i = start; i < end; i += intervalMS)
                    {
                        if (res.find(i) == res.end())
                        {
                            std::vector<float> ff;
                            ff.push_back(components[2]);
                            res[i] = ff;
                        }
                        else
                        {
                            bool found = false;
                            for (auto it = res[i].begin(); it != res[i].end(); ++it)
                            {
                                if (*it == components[2])
                                {
                                    found = true;
                                    break;
                                }
                            }
                            if (!found)
                            {
                                res[i].push_back(components[2]);
                            }
                        }
                    }
                }
            }
            l = f.GetNextLine();
        }

        //if (logger_pianodata.isDebugEnabled())
        //{
        //    logger_pianodata.debug("Note data calculated:");
        //    logger_pianodata.debug("Time MS, Keys");
        //    for (auto it = res.begin(); it != res.end(); ++it)
        //    {
        //        std::string keys = "";
        //        for (auto it2 = it->second.begin(); it2 != it->second.end(); ++it2)
        //        {
        //            keys += " " + std::string(wxString::Format("%f", *it2).c_str());
        //        }
        //        logger_pianodata.debug("%d,%s", it->first, (const char *)keys.c_str());
        //    }
        //}
    }

    return res;
}

std::map<int, std::vector<float>> xLightsFrame::LoadMusicXMLFile(std::string file, int intervalMS, int speedAdjust, int startAdjustMS, std::string track)
{
    std::map<int, std::vector<float>> res;

    float speedadjust = speedAdjust / 100.0;

    MusicXML musicXML(file);

    if (musicXML.IsOk())
    {
        std::list<MusicXmlNote> notes = musicXML.GetNotes(track);

        for (auto it = notes.begin(); it != notes.end(); ++it)
        {
            if (!it->IsRest())
            {
                float startt = (float)startAdjustMS / 100.0 + (float)it->startMS / 1000.0 * speedadjust;
                float endt= (float)startAdjustMS / 100.0 + ((float)it->startMS + (float)it->durationMS) / 1000.0 * speedadjust;
                int start = LowerTS(startt, intervalMS);
                int end = UpperTS(endt, intervalMS);

                for (int i = start; i < end; i += intervalMS)
                {
                    if (i >= 0)
                    {
                        if (res.find(i) == res.end())
                        {
                            std::vector<float> ff;
                            ff.push_back(it->midi);
                            res[i] = ff;
                        }
                        else
                        {
                            bool found = false;
                            for (auto it2 = res[i].begin(); it2 != res[i].end(); ++it2)
                            {
                                if (*it2 == it->midi)
                                {
                                    found = true;
                                    break;
                                }
                            }
                            if (!found)
                            {
                                res[i].push_back(it->midi);
                            }
                        }
                    }
                }
            }
        }

        //if (logger_pianodata.isDebugEnabled())
        //{
        //    logger_pianodata.debug("Note data calculated:");
        //    logger_pianodata.debug("Time MS, Keys");
        //    for (auto it = res.begin(); it != res.end(); ++it)
        //    {
        //        std::string keys = "";
        //        for (auto it2 = it->second.begin(); it2 != it->second.end(); ++it2)
        //        {
        //            keys += " " + std::string(wxString::Format("%f", *it2).c_str());
        //        }
        //        logger_pianodata.debug("%d,%s", it->first, (const char *)keys.c_str());
        //    }
        //}
    }
    else
    {
        spdlog::warn("Invalid MusicXML file " + file);
    }

    return res;
}

std::map<int, std::vector<float>> xLightsFrame::LoadMIDIFile(std::string file, int intervalMS, int speedAdjust, int startAdjustMS, std::string track)
{
    std::map<int, std::vector<float>> res;

    float speedadjust = speedAdjust / 100.0;

    int notestate[128] = {0};
//    for (int i = 0; i <= 127; ++i) {
//        notestate[i] = 0;
//    }

    spdlog::debug("Processing midi file " + file);
    spdlog::debug("Interval {}.", intervalMS);
    spdlog::debug("SpeedAdjust {}.", speedAdjust);
    spdlog::debug("StartAdjustMS {}.", startAdjustMS);

    smf::MidiFile midifile;
    float lasttime = -1;
    if (midifile.read(file) != 0) {
        int ntrack = 0;
        if (track == "All" || track == "") {
            midifile.joinTracks();
        } else {
            ntrack = wxAtoi(track) - 1;
            if (ntrack >= midifile.getNumTracks()) {
                ntrack = 0;
            }
        }
        midifile.doTimeAnalysis();

        spdlog::debug("Processing midi track {}.", ntrack);
        spdlog::debug("Event,time(s)->ms,adjustedtime(s)->ms,isnote,isnoteon,isnoteoff,midinote");

        // process each event
        for (int i = 0; i < midifile.getNumEvents(ntrack); ++i) {
            smf::MidiEvent e = midifile.getEvent(ntrack, i);

            if (e.isNote()) {
                float time = (float)startAdjustMS / 100.0 + midifile.getTimeInSeconds(ntrack, i) * speedadjust;

                //if (logger_pianodata.isDebugEnabled()) {
                //    logger_pianodata.debug("%d,%f->%d,%f->%d,%d,%d,%d,%d", i, midifile.getTimeInSeconds(ntrack, i), LowerTS(midifile.getTimeInSeconds(ntrack, i), intervalMS), time, LowerTS(time, intervalMS), e.isNote(), e.isNoteOn(), e.isNoteOff(), e.getKeyNumber());
                //}
                if (time != lasttime) {
                    if (lasttime >= 0) {
                        // we can update things now
                        int start = LowerTS(lasttime, intervalMS);
                        int end = UpperTS(time, intervalMS);

                        for (int j = start; j < end; j += intervalMS) {
                            std::vector<float> f;
                            for (int k = 0; k <= 127; ++k) {
                                if (notestate[k] > 0) {
                                    f.push_back(k);
                                }
                            }
                            res.insert({j, f});
                        }
                    }

                    lasttime = time;
                }

                if (e.isNoteOn()) {
                    notestate[e.getKeyNumber()]++;
                } else if (e.isNoteOff()) {
                    notestate[e.getKeyNumber()]--;
                    if (notestate[e.getKeyNumber()] < 0) {
                        notestate[e.getKeyNumber()] = 0;
                    }
                    int frame = LowerTS(time, intervalMS);
                    if (frame >= 0) {
                        std::vector<float> f;
                        for (int k = 0; k <= 127; ++k) {
                            if (notestate[k] > 0) {
                                f.push_back(k);
                            }
                        }
                        res[frame] = f;
                    }
                }
            }
        }

        //if (logger_pianodata.isDebugEnabled()) {
        //    logger_pianodata.debug("Note data calculated:");
        //    logger_pianodata.debug("Time MS, Keys");
        //    for (auto it = res.begin(); it != res.end(); ++it) {
        //        std::string keys = "";
        //        for (auto it2 = it->second.begin(); it2 != it->second.end(); ++it2) {
        //            keys += " " + std::string(wxString::Format("%f", *it2).c_str());
        //        }
        //        logger_pianodata.debug("%d,%s", it->first, (const char*)keys.c_str());
        //    }
        //}
    } else {
        spdlog::warn("Invalid MIDI file " + file);
    }

    return res;
}

void xLightsFrame::ExecuteImportNotes(wxCommandEvent& command)
{
    NoteImportDialog dlgNoteImport(this, _sequenceElements, (CurrentSeqXmlFile->GetMedia() != nullptr));

    if (dlgNoteImport.ShowModal() == wxID_OK) {
        wxString name = dlgNoteImport.TextCtrl_TimingName->GetValue();
        NewElementsRecorder recorder(_sequenceElements, "Import Notes");
        _sequenceElements.DeactivateAllTimingElements(true);
        Element* element = AddTimingElement(std::string(name.ToStdString()));
        if (element == nullptr) {
            return;
        }
        EffectLayer* effectLayer = element->GetEffectLayer(0);
        // _sequenceElements.AddTimingToCurrentView(name.ToStdString()); I dont think this is necessary

        int interval = CurrentSeqXmlFile->GetFrameMS();
        wxString type = dlgNoteImport.Choice_Piano_Notes_Source->GetStringSelection();
        std::map<int, std::vector<float>> notes;
        if (type == "Audacity Timing File") {
            notes = LoadAudacityFile(dlgNoteImport.TextCtrl_Piano_File->GetValue().ToStdString(), interval);
        } else if (type == "Music XML File") {
            notes = LoadMusicXMLFile(dlgNoteImport.TextCtrl_Piano_File->GetValue().ToStdString(), interval, dlgNoteImport.Slider_Piano_MIDI_Speed->GetValue(), dlgNoteImport.Slider_Piano_MIDI_Start->GetValue(), dlgNoteImport.Choice_Piano_MIDITrack_APPLYLAST->GetStringSelection().ToStdString());
        } else if (type == "MIDI File") {
            notes = LoadMIDIFile(dlgNoteImport.TextCtrl_Piano_File->GetValue().ToStdString(), interval, dlgNoteImport.Slider_Piano_MIDI_Speed->GetValue(), dlgNoteImport.Slider_Piano_MIDI_Start->GetValue(), dlgNoteImport.Choice_Piano_MIDITrack_APPLYLAST->GetStringSelection().ToStdString());
        } else if (type == "Polyphonic Transcription") {
            notes = LoadPolyphonicTranscription(CurrentSeqXmlFile->GetMedia(), interval);
        }

        CreateNotes(effectLayer, notes, interval, CurrentSeqXmlFile->GetSequenceDurationMS() / interval);

        wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
        wxPostEvent(this, eventRowHeaderChanged);
    }
}

std::string xLightsFrame::CreateNotesLabel(const std::vector<float>& notes) const
{
    std::string res;

    for (auto f : notes) {
        if (res != "") {
            res += ",";
        }
        res += DecodeMidi(f);
    }

    return res;
}

void xLightsFrame::CreateNotes(EffectLayer* el, std::map<int, std::vector<float>>& notes, int interval, int frames)
{
    size_t last = 0;
    std::string lastLabel = "";
    for (int i = 0; i <= frames; ++i) {
        std::string label = "";
        if (notes.find((float)(i * interval)) != notes.end()) {
            label = CreateNotesLabel(notes[i * interval]);
        }

        if (label == lastLabel) {
            // do nothing
        } else {
            if (i != 0) {
                el->AddEffect(0, lastLabel, "", "", last * interval, i * interval, EFFECT_NOT_SELECTED, false);
            }
            last = i;
            lastLabel = label;
        }
    }
    el->AddEffect(0, lastLabel, "", "", last * interval, frames * interval, EFFECT_NOT_SELECTED, false);
}

void xLightsFrame::ExecuteImportTimingElement(wxCommandEvent& command)
{
    ImportTimingElement();
}

void xLightsFrame::ImportTimingElement()
{
    wxFileDialog* OpenDialog = new wxFileDialog(this, "Choose Timing file(s)", wxEmptyString, wxEmptyString,
                                                "Timing files (*.xtiming)|*.xtiming|Papagayo files (*.pgo)|*.pgo|Subrip Subtitle File (*.srt)|*.srt|Text files (*.txt)|*.txt|Vixen 3 (*.tim)|*.tim|LOR (*.lms)|*.lms|LOR (*.las)|*.las|LSP (*.msq)|*.msq|xLights (*.xsq)|*.xsq|Old xLights (*.xml)|*.xml|Eleven Labs (*.json)|*.json",
                                                wxFD_OPEN | wxFD_MULTIPLE, wxDefaultPosition);
    if (OpenDialog->ShowModal() == wxID_OK) {
        wxArrayString wxFilenames;
        OpenDialog->GetPaths(wxFilenames);
        std::vector<std::string> filenames;
        for (size_t i = 0; i < wxFilenames.size(); ++i) filenames.push_back(wxFilenames[i].ToStdString());
        if (filenames.size() > 0) {
            SequenceEditCapture capture(_sequenceElements, "Import Timing");
            wxFileName file1(filenames[0]);
            if (file1.GetExt().Lower() == "lms" || file1.GetExt().Lower() == "las") {
                CurrentSeqXmlFile->ProcessLorTiming( filenames, this);
            } else if (file1.GetExt().Lower() == "xtiming") {
                CurrentSeqXmlFile->ProcessXTiming( filenames, this);
            } else if (file1.GetExt().Lower() == "pgo") {
                CurrentSeqXmlFile->ProcessPapagayo( filenames, this);
            } else if (file1.GetExt().Lower() == "srt") {
                CurrentSeqXmlFile->ProcessSRT( filenames, this);
            } else if (file1.GetExt().Lower() == "msq") {
                CurrentSeqXmlFile->ProcessLSPTiming( filenames, this);
            } else if (file1.GetExt().Lower() == "xml" || file1.GetExt().Lower() == "xsq") {
                for (const auto& fn : filenames) {
                    std::vector<std::string> trackNames = CurrentSeqXmlFile->GetXLightsTimingTrackNames(fn, this);
                    if (trackNames.empty()) continue;
                    wxArrayString choices;
                    for (const auto& n : trackNames) choices.Add(wxString(n));
                    wxMultiChoiceDialog dlg(this, "Select timing tracks to import", "Import Timing Tracks", choices);
                    if (dlg.ShowModal() == wxID_OK) {
                        wxArrayInt sel = dlg.GetSelections();
                        std::vector<int> indices;
                        for (size_t s = 0; s < sel.size(); ++s) indices.push_back(sel[s]);
                        CurrentSeqXmlFile->ProcessXLightsTiming(fn, indices, this);
                    }
                }
            } else if (file1.GetExt().Lower() == "tim") {
                for (const auto& fn : filenames) {
                    std::vector<std::string> trackNames = CurrentSeqXmlFile->GetVixen3TimingTrackNames(fn);
                    if (trackNames.empty()) continue;
                    wxArrayString choices;
                    for (const auto& n : trackNames) choices.Add(wxString(n));
                    wxMultiChoiceDialog dlg(this, "Select timing tracks to import", "Import Timing Tracks", choices);
                    if (dlg.ShowModal() == wxID_OK) {
                        wxArrayInt sel = dlg.GetSelections();
                        std::vector<int> indices;
                        for (size_t s = 0; s < sel.size(); ++s) indices.push_back(sel[s]);
                        CurrentSeqXmlFile->ProcessVixen3Timing(fn, indices, this);
                    }
                }
            } else if (file1.GetExt().Lower() == "json") {
                CurrentSeqXmlFile->ProcessElevenLabsTimingFiles(filenames, this);
            } else {
                CurrentSeqXmlFile->ProcessAudacityTimingFiles( filenames, this);
            }
            _sequenceElements.DeactivateAllTimingElements(true);
            int timingCount = _sequenceElements.GetNumberOfTimingElements();
            if (timingCount > 0) {
                TimingElement* te = _sequenceElements.GetTimingElement(timingCount - 1);
                if (te != nullptr) {
                    te->SetActive(true);
                }
            }
            wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
            wxPostEvent(this, eventRowHeaderChanged);
        }
    }

    OpenDialog->Destroy();
}

void xLightsFrame::OnMenuItemLoadEditPerspectiveSelected(wxCommandEvent& event)
{
    InitSequencer();
    m_mgr->GetPane(wxT("Perspectives")).Show(true);
    m_mgr->Update();
}

void xLightsFrame::DoConvertDataRowToEffects(EffectLayer* layer, xlColorVector& colors, int frameTime, bool eraseExisting)
{
    ::ConvertDataRowToEffects(layer, colors, frameTime, eraseExisting);
}

void xLightsFrame::ConvertDataRowToEffects(wxCommandEvent& event)
{
    Element* e = (Element*)event.GetClientData();
    ScopedCommandBatch batch(_sequenceElements.GetCommandExecutor(), "Convert Data To Effects");
    if (e->GetType() == ElementType::ELEMENT_TYPE_MODEL) {
        ModelElement* el = dynamic_cast<ModelElement*>(e);
        Model* model = GetModel(el->GetModelName());

        // we cant do this on model groups & submodels
        if (model->GetDisplayAs() != DisplayAsType::ModelGroup && model->GetDisplayAs() != DisplayAsType::SubModel) {
            for (int i = 0; i < el->GetStrandCount(); ++i) {
                StrandElement* se = el->GetStrand(i);
                for (int j = 0; j < se->GetNodeLayerCount(); ++j) {
                    EffectLayer* layer = se->GetNodeLayer(j);
                    xlColorVector colors;
                    colors.reserve(_seqData.NumFrames());
                    PixelBufferClass ncls(this);
                    if (model != nullptr) {
                        SingleLineModel* ssModel = new SingleLineModel(model->GetModelManager());
                        ssModel->Reset(1, *model, i, j);

                        for (size_t f = 0; f < _seqData.NumFrames(); ++f) {
                            ssModel->SetNodeColorsFromFrame(&_seqData[f][0], _seqData.NumChannels());
                            xlColor c = ssModel->GetNodeColor(0);
                            colors.push_back(c);
                        }
                        DoConvertDataRowToEffects(layer, colors, _seqData.FrameTime(), false);
                        delete ssModel;
                    }
                }
            }
        }
    } else if (e->GetType() == ElementType::ELEMENT_TYPE_STRAND) {
        StrandElement* el = dynamic_cast<StrandElement*>(e);
        Model* model = GetModel(el->GetModelName());
        int node = event.GetInt() & 0xFFFF;
        int strand = (event.GetInt() >> 16) & 0xFFFF;

        if (node == 0xFFFF) {
            // this is a strand
            for (int i = 0; i < el->GetNodeLayerCount(); ++i) {
                EffectLayer* layer = el->GetNodeLayer(i);
                xlColorVector colors;
                colors.reserve(_seqData.NumFrames());
                PixelBufferClass ncls(this);
                if (model != nullptr) {
                    SingleLineModel* ssModel = new SingleLineModel(model->GetModelManager());
                    ssModel->Reset(1, *model, strand, i);

                    for (size_t f = 0; f < _seqData.NumFrames(); ++f) {
                        ssModel->SetNodeColorsFromFrame(&_seqData[f][0], _seqData.NumChannels());
                        xlColor c = ssModel->GetNodeColor(0);
                        colors.push_back(c);
                    }
                    DoConvertDataRowToEffects(layer, colors, _seqData.FrameTime(), false);
                    delete ssModel;
                }
            }
        } else {
            EffectLayer* layer = el->GetNodeLayer(node);
            xlColorVector colors;
            colors.reserve(_seqData.NumFrames());
            PixelBufferClass ncls(this);
            if (model != nullptr) {
                SingleLineModel* ssModel = new SingleLineModel(model->GetModelManager());
                ssModel->Reset(1, *model, strand, node);

                for (size_t f = 0; f < _seqData.NumFrames(); ++f) {
                    ssModel->SetNodeColorsFromFrame(&_seqData[f][0], _seqData.NumChannels());
                    xlColor c = ssModel->GetNodeColor(0);
                    colors.push_back(c);
                }
                DoConvertDataRowToEffects(layer, colors, _seqData.FrameTime(), false);
                delete ssModel;
            }
        }
    }
}

EffectPreset* xLightsFrame::CreateEffectPreset(EffectPresetGroup* parent, const std::string& name, bool relativeMode)
{
    wxString copy_data;
    mainSequencer->GetPresetData(copy_data, relativeMode);
    return _effectPresetManager.AddPreset(parent, name,
                                          copy_data.ToStdString(),
                                          XLIGHTS_RGBEFFECTS_VERSION,
                                          xlights_version_string);
}

void xLightsFrame::UpdateEffectPreset(EffectPreset* preset, bool relativeMode)
{
    wxString copy_data;
    mainSequencer->GetSelectedEffectsData(copy_data, false, true, relativeMode);
    _effectPresetManager.UpdatePresetSettings(preset,
                                              copy_data.ToStdString(),
                                              xlights_version_string);
}

std::vector<std::string> xLightsFrame::GetPresets() const
{
    return _effectPresetManager.GetAllPresetPaths("\\");
}

Effect* xLightsFrame::ApplyEffectsPreset(const std::string& presetName)
{
    Effect* res = nullptr;

    EffectPreset* preset = _effectPresetManager.FindPresetByPath(presetName, '\\');

    if (preset != nullptr) {
        res = mainSequencer->PanelEffectGrid->Paste(preset->GetSettings(), preset->GetXLightsVersion());
    }

    return res;
}

void xLightsFrame::ApplyEffectsPreset(wxString& data, const wxString& pasteDataVersion, bool layerMode)
{
    mainSequencer->PanelEffectGrid->Paste(data, pasteDataVersion, false, layerMode);
}

void xLightsFrame::PromoteEffects(wxCommandEvent& command)
{
    ModelElement* el = dynamic_cast<ModelElement*>((Element*)command.GetClientData());
    DoPromoteEffects(el);
}

void xLightsFrame::DoPromoteEffects(ModelElement* element)
{
    PromoteNodeEffects(_sequenceElements, element);
}

void xLightsFrame::OnAuiToolBarItemShowHideEffects(wxCommandEvent& event)
{
    TogglePaneVisibility("EffectDropper", true);
}

void xLightsFrame::UpdateSequenceVideoPanel(const wxString& path)
{
    if (sequenceVideoPanel != nullptr) {
        std::string spath(path.ToStdString());
        ObtainAccessToURL(spath);
        sequenceVideoPanel->SetMediaPath(spath);
    }
}


void xLightsFrame::CallOnEffectBeforeSelected(std::function<bool(Effect *)> &&cb) {
    if (selectedEffect != nullptr) {
        Effect *ef = selectedEffect->GetParentEffectLayer()->GetEffectAtTime(selectedEffect->GetStartTimeMS() - 1);
        if (ef != nullptr) {
            // Only what the callback actually changed is recorded, so a callback
            // that changes nothing leaves no undo entry. The neighbour's change
            // and the panel change that follows it are one undo step.
            _sequenceElements.get_undo_mgr().CreateUndoStep();
            if (_sequenceElements.GetCommandExecutor().EditEffect(ef, [&](Effect& e) { cb(&e); })) {
                JoinNextPanelEditToLastStep();
            }
        }
    }
}
void xLightsFrame::CallOnEffectAfterSelected(std::function<bool(Effect *)> &&cb) {
    if (selectedEffect != nullptr) {
        Effect *ef = selectedEffect->GetParentEffectLayer()->GetEffectAtTime(selectedEffect->GetEndTimeMS() + 1);
        if (ef != nullptr) {
            // Only what the callback actually changed is recorded, so a callback
            // that changes nothing leaves no undo entry. The neighbour's change
            // and the panel change that follows it are one undo step.
            _sequenceElements.get_undo_mgr().CreateUndoStep();
            if (_sequenceElements.GetCommandExecutor().EditEffect(ef, [&](Effect& e) { cb(&e); })) {
                JoinNextPanelEditToLastStep();
            }
        }
    }
}

void xLightsFrame::GenerateAILyrics(wxCommandEvent& /* command*/) {
    if (CurrentSeqXmlFile->GetMedia() != nullptr) {
        auto services = GetAIServices(aiType::SPEECH2TEXT);
        if (services.empty()) {
            wxMessageBox("No speech-to-text AI service is configured. Configure one under Preferences → Services.",
                         "Error", wxICON_ERROR);
            return;
        }

        // Same pattern as PicturesPanel's AI image flow: use the
        // single registered service when there's only one, prompt
        // when there are multiple.
        aiBase* service = services[0];
        if (services.size() > 1) {
            wxArrayString choices;
            for (auto* s : services) {
                choices.push_back(s->GetLLMName());
            }
            wxSingleChoiceDialog pick(this, "Choose Speech-to-Text Service",
                                       "Generate Lyrics from Audio", choices);
            if (pick.ShowModal() == wxID_CANCEL) return;
            service = services[pick.GetSelection()];
        }

        // Use whichever audio the user currently has selected in the
        // waveform. That's a combination of two things: which track
        // (main or one of the alt tracks attached under the audio-
        // track manager) and which filter/stem (RAW, STEM_VOCALS, a
        // band-passed filter, etc.). The track picks the AudioManager;
        // the filter is reflected in that AudioManager's selection
        // buffers (SwitchTo fills _selected[0]/_selected[1] each time
        // the user changes filter/stem). WriteCurrentToTempWav serializes
        // those buffers to a temp WAV so the recogniser sees exactly
        // what the user is hearing — including HTDemucs-isolated
        // vocals, which are dramatically cleaner for speech-to-text
        // than the full mix.
        AudioManager* media = CurrentSeqXmlFile->GetMedia();
        if (GetMainSequencer() != nullptr) {
            int trackIdx = GetMainSequencer()->GetActiveAudioTrackIndex();
            if (trackIdx > 0) {
                int altTrackIdx = trackIdx - 1;
                if (altTrackIdx < CurrentSeqXmlFile->GetAltTrackCount()) {
                    AudioManager* alt = CurrentSeqXmlFile->GetAltTrackMedia(altTrackIdx);
                    if (alt != nullptr) {
                        media = alt;
                    }
                }
            }
        }
        std::string tempAudioPath = media->WriteCurrentToTempWav();
        // Fall back to the original file if we couldn't materialise the
        // current selection (e.g. audio not yet fully loaded). Note
        // that the fallback path is owned by the AudioManager and
        // must NOT be deleted on cleanup.
        std::string audioPath = tempAudioPath.empty() ? media->FileName() : tempAudioPath;
        auto cleanupTemp = [&]() {
            if (!tempAudioPath.empty()) {
                std::error_code ec;
                std::filesystem::remove(tempAudioPath, ec);
            }
        };

        // Run the recognition on a worker thread so the main thread
        // stays free to service the OS speech-permission prompt and
        // the recognizer's main-thread callbacks. Pumping wxYield in
        // the wait loop is what lets those callbacks reach the
        // framework — blocking main directly here deadlocks against
        // SFSpeechRecognizer's prompt UI.
        wxProgressDialog dlg("Generating Lyrics",
                              "Transcribing audio. This can take a minute…",
                              100, this,
                              wxPD_APP_MODAL | wxPD_AUTO_HIDE);
        dlg.Show();
        dlg.Pulse();

        aiBase::AILyricTrack lyrics;
        std::atomic<bool> recognitionDone{false};
        std::thread worker([&]() {
            lyrics = service->GenerateLyricTrack(audioPath);
            recognitionDone = true;
        });

        while (!recognitionDone) {
            wxYield();
            wxMilliSleep(50);
            dlg.Pulse();
        }
        worker.join();

        cleanupTemp();

        if (!lyrics.error.empty()) {
            wxMessageBox("Failed to generate lyrics.\n\n" + wxString::FromUTF8(lyrics.error), "Error", wxICON_ERROR);
            return;
        }

        std::vector<LyricMark> words;
        words.reserve(lyrics.lyrics.size());
        for (auto const& lyric : lyrics.lyrics) {
            words.push_back({ lyric.word, lyric.startMS, lyric.endMS });
        }
        auto const marks = PlaceLyricMarks(words, CurrentSeqXmlFile->GetFrequency());
        if (marks.empty()) {
            wxMessageBox("No words were found in the audio. Try again with the vocals stem or a clearer audio source.", "Generate Lyrics", wxICON_INFORMATION);
            return;
        }

        std::string track_name = GetUniqueTimingName("AutoGen");

        NewElementsRecorder recorder(_sequenceElements, "Generate AI Lyrics");
        Element* element = AddTimingElement(track_name);
        if (element == nullptr) {
            return;
        }
        EffectLayer* effectLayer = element->GetEffectLayer(0);

        for (auto const& mark : marks) {
            effectLayer->AddEffect(0, mark.text, "", "", mark.startMS, mark.endMS, EFFECT_NOT_SELECTED, false);
        }

        wxCommandEvent eventRowHeaderChanged(EVT_ROW_HEADINGS_CHANGED);
        wxPostEvent(this, eventRowHeaderChanged);
    } else {
        wxMessageBox("No media file associated with this sequence. Please add a media file and try again.", "Error", wxICON_ERROR);
    }

}
