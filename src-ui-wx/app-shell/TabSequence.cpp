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

#include <wx/stopwatch.h>
#include <wx/utils.h>
#include <wx/tokenzr.h>
#include <wx/clipbrd.h>
#include "settings/XLightsConfigAdapter.h"
#include <wx/wfstream.h>
#include <wx/sstream.h>
#include <wx/xml/xml.h>
#include <wx/progdlg.h>
#include <wx/dirdlg.h>
#include <wx/filename.h>
#include <wx/filedlg.h>
#include <wx/stdpaths.h>

#include <pugixml.hpp>
#include <nlohmann/json.hpp>

#include <set>
#include <thread>

#ifdef __APPLE__
#include <copyfile.h>
#endif

#include "xLightsApp.h"
#include "xLightsMain.h"
#include "app-shell/Collaboration.h"
#include "collab/CollabManifest.h"
#include "utils/FileUtils.h"
#include "media/JukeboxPanel.h"
#include "sequencer/SeqSettingsDialog.h"
#include "sequencer/BatchRenderProgressDialog.h"
#include "render/SequenceFile.h"
#include "render/SongStructureManager.h"
#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "media/AudioManager.h"
#include "effects/RenderableEffect.h"
#include "models/ModelGroup.h"
#include "models/SubModel.h"
#include "render/SequenceViewManager.h"
#include "layout/LayoutPanel.h"
#include "UtilFunctions.h"
#include "shared/utils/wxUtilities.h"
#include "utils/ExternalHooks.h"
#include "utils/ShowAutosave.h"
#include "utils/ShowSaveMerge.h"
#include "render/ShowMergeApply.h"
#include "app-shell/ShowFileMergeDialog.h"
#include "utils/ShowFileGuard.h"
#include "utils/ShowPresence.h"
#include "utils/string_utils.h"
#include "utils/LayoutObjectId.h"
#include "utils/ModelEditorHelpers.h"
#include "sequencer/BufferPanel.h"
#include "sequencer/EffectIconPanel.h"
#include "media/JukeboxPanel.h"
#include "diagnostics/FindDataPanel.h"
#include "sequencer/EffectsPanel.h"
#include "effectpanels/EffectPanelUtils.h"
#include "shared/controls/ValueCurveButton.h"
#include "sequencer/BlendingPanel.h"
#include "color/ColorPanel.h"
#include "layout/LayoutGroup.h"
#include "layout/ModelPreview.h"
#include "layout/ViewsModelsPanel.h"
#include "sequencer/PerspectivesPanel.h"
#include "shared/controls/ValueCurvesPanel.h"
#include "color/ColoursPanel.h"
#include "sequencer/MainSequencer.h"
#include "layout/HousePreviewPanel.h"
#include "utils/ExternalHooks.h"
#include "XmlSerializer/LayoutRecordPatch.h"
#include "XmlSerializer/XmlNodeKeys.h"
#include "XmlSerializer/XmlSerializer.h"
#include "XmlSerializer/StringSerializingVisitor.h"

#include "xLightsVersion.h"
#include "sequencer/TopEffectsPanel.h"

#include <log.h>

#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#pragma comment(lib, "psapi.lib")
#endif

static void LogMemoryUsage(const std::string& label)
{
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX pmc;
    if (GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&pmc, sizeof(pmc))) {
        spdlog::debug("Memory [{}]: WorkingSet={}MB, Private={}MB",
            label,
            pmc.WorkingSetSize / (1024 * 1024),
            pmc.PrivateUsage / (1024 * 1024));
    }
#endif
}

void xLightsFrame::DisplayXlightsFilename(const wxString& filename) const
{
    xlightsFilename = filename;
    FileNameText->SetLabel(filename);
}

std::string xLightsFrame::BuildEffectsXml()
{
    XmlSerializer serializer;
    StringSerializingVisitor visitor;
    visitor.WriteOpenTag("xrgb");
    serializer.SerializeAllModels(AllModels, visitor);
    serializer.SerializeAllObjects(AllObjects, visitor);
    std::vector<LayoutGroupData> lgData;
    lgData.reserve(LayoutGroups.size());
    for (const auto& [name, lg] : LayoutGroups) {
        lgData.push_back({lg->GetName(), lg->GetBackgroundImage(),
                          lg->GetBackgroundBrightness(), lg->GetBackgroundAlpha(),
                          lg->GetBackgroundScaled(),
                          lg->GetPosX(), lg->GetPosY(),
                          lg->GetPaneWidth(), lg->GetPaneHeight(),
                          lg->GetObjectId()});
    }
    serializer.SerializeAllLayoutGroups(lgData, visitor);
    SerializePerspectives(visitor);
    SerializeSettings(visitor);
    SerializeModelSets(visitor);
    _sequenceViewManager.Save(visitor);
    color_mgr.Save(visitor);
    viewpoint_mgr.Save(visitor);
    CollectRenameHints();
    _renameHints.Serialize(visitor);
    visitor.WriteCloseTag();
    
    return visitor.GetResult();
}

void xLightsFrame::SerializeSettings(BaseSerializingVisitor &visitor)
{
    visitor.WriteOpenTag("settings");
    for (const auto& kv : _xmlSettings) {
        BaseSerializingVisitor::AttrCollector attr;
        attr.Add("value", kv.second);
        visitor.WriteOpenTag(kv.first, attr, true);
    }
    visitor.WriteCloseTag();
}

void xLightsFrame::ReadPerspectiveViewSettings(pugi::xml_node node, Perspective& p) const
{
    p.gridSpacing = node.attribute("gridSpacingDIP").as_int(0);
    p.gridSpacingPixels = p.gridSpacing > 0 ? 0 : node.attribute("gridSpacing").as_int(0);
    if (p.gridSpacingPixels > 0) {
        // once, so that the size does not change with the screen the window is on later
        p.gridSpacing = GridSpacingFromPixels(p.gridSpacingPixels);
    }
    p.iconSize = node.attribute("iconSize").as_int(0);
}

void xLightsFrame::SerializePerspectives(BaseSerializingVisitor &visitor)
{
    BaseSerializingVisitor::AttrCollector attr;
    attr.Add("current", _currentPerspectiveName);
    visitor.WriteOpenTag("perspectives", attr);
    for (const auto& p : _perspectives) {
        BaseSerializingVisitor::AttrCollector attr;
        attr.Add("name", p.name);
        attr.Add("settings", p.settings);
        attr.Add("version", p.version.empty() ? "2.0" : p.version);
        if (p.gridSpacingPixels > 0) {
            attr.Add("gridSpacing", std::to_string(p.gridSpacingPixels));
        } else if (p.gridSpacing > 0) {
            attr.Add("gridSpacingDIP", std::to_string(p.gridSpacing));
        }
        if (p.iconSize > 0) {
            attr.Add("iconSize", std::to_string(p.iconSize));
        }
        if (!p.objectId.empty()) {
            attr.Add(LayoutObjectId::ATTRIBUTE, p.objectId);
        }
        visitor.WriteOpenTag("perspective", attr, true);
    }
    visitor.WriteCloseTag();
}

void xLightsFrame::SerializeModelSets(BaseSerializingVisitor &visitor)
{
    XmlSerializer::SerializeAllModelSets(AllModels.GetSetManager(), visitor);
}

void xLightsFrame::OnBitmapButtonOpenSeqClick(wxCommandEvent& event)
{
    if (readOnlyMode) {
        DisplayError("Sequences cannot be opened in read only mode!", this);
        return;
    }
    OpenSequence("", nullptr);
}

void xLightsFrame::OnButtonNewSequenceClick(wxCommandEvent& event)
{
    NewSequence();
	EnableSequenceControls(true);
}

void xLightsFrame::ResetEffectsXml()
{
    // Before anything is freed: the layout panel's selection can point at a model
    // or a view object, and must not be inspected once either is gone.
    if (layoutPanel != nullptr) {
        layoutPanel->ClearViewObjects();
    }
    AllModels.clear();
    AllObjects.clear();
    _sequenceViewManager.Reset();
    // The presets tree holds raw pointers into the preset manager; drop them before it frees its items
    if (EffectTreeDlg != nullptr) {
        EffectTreeDlg->ClearItems();
    }
    _effectPresetsInitialized = false;
    _effectPresetManager.Reset();
    _xmlSettings.clear();
}

void xLightsFrame::LoadEffectsFile()
{
    wxStopWatch sw; // start a stopwatch timer

    // ResetEffectsXml clears AllModels and LoadModels repopulates it, freeing
    // every Model* a render job may still hold. SetDir reaches here after a
    // checked CloseSequence, which drains - but this is the entry point that
    // owns the requirement, so it states it rather than inheriting it.
    if (!AbortRender()) {
        spdlog::error("xLightsFrame::LoadEffectsFile: render would not drain; not reloading the models.");
        return;
    }

    ResetEffectsXml();
    wxFileName effectsFile;
    effectsFile.AssignDir(CurrentDir);
    effectsFile.SetFullName(_(XLIGHTS_RGBEFFECTS_FILE));
    UnsavedRgbEffectsChanges = false;

    pugi::xml_document effectsXml;

    if (!FileExists(effectsFile)) {
        // file does not exist, so create an empty xml doc
        ShowFileGuard::Instance().RecordFromDisk(effectsFile.GetFullPath().ToStdString());
        CreateDefaultEffectsXml(effectsXml);
    }
    else {
        if (!_renderMode && !_checkSequenceMode) {
            const std::string realPath = effectsFile.GetFullPath().ToStdString();
            const std::string showDir = CurrentDir.ToStdString();
            if (!OfferAutosaveRecovery(realPath, ShowAutosave::LayoutAutosavePath(showDir, XLIGHTS_RGBEFFECTS_FILE), "the layout", true)) {
                OfferAutosaveRecovery(realPath, ShowAutosave::LegacyLayoutAutosavePath(showDir, XLIGHTS_RGBEFFECTS_FILE), "the layout", true);
            }
        }
        ShowFileGuard::Instance().RecordFromDisk(effectsFile.GetFullPath().ToStdString());
        pugi::xml_parse_result result = effectsXml.load_file(effectsFile.GetFullPath().ToStdString().c_str());
        if (!result) {
            DisplayError(wxString::Format("Unable to load RGB effects File ... Creating a Default One.\nError at offset: %td Error '%s'", result.offset, result.description()), this);
            CreateDefaultEffectsXml(effectsXml);
        }
    }

    pugi::xml_node root = effectsXml.document_element();
    if (std::string_view(root.name()) != "xrgb") {
        DisplayError("Invalid RGB effects file ... creating a default one.", this);
        CreateDefaultEffectsXml(effectsXml);
        root = effectsXml.document_element();
    }


    pugi::xml_node modelsNode = root.child("models");
    pugi::xml_node viewObjectsNode = root.child("view_objects");
    pugi::xml_node modelGroupsNode = root.child("modelGroups");
    pugi::xml_node effectsNode = root.child("effects");
    pugi::xml_node viewsNode = root.child("views");
    pugi::xml_node colorsNode = root.child("colors");
    pugi::xml_node viewpointsNode = root.child("Viewpoints");
    pugi::xml_node layoutGroupsNode = root.child("layoutGroups");
    pugi::xml_node perspectivesNode = root.child("perspectives");
    pugi::xml_node settingsNode = root.child("settings");
    if (settingsNode) {
        // An iPad save from an earlier build put the background on <settings> itself.
        LayoutRecordPatch::RepairSettingsBackground(settingsNode);
        for (pugi::xml_node s = settingsNode.first_child(); s; s = s.next_sibling()) {
            _xmlSettings[s.name()] = s.attribute("value").as_string();
        }
    }
    _renameHints.Load(root.child(LayoutRenameHints::SECTION));

    // If this file was last saved by an xLights version before 2026.04, make a versioned backup
    // before we potentially migrate anything. String comparison works because versions are "YYYY.MM.x".
    std::string savedVersion = GetXmlSetting("xlightsVersion", "");
    if (!IsReadOnlyMode() && (savedVersion.empty() || savedVersion < "2026.04")) {
        wxFileName backupFn;
        backupFn.AssignDir(CurrentDir);
        if (savedVersion.empty()) {
            savedVersion = "pre2026.04";
        }
        backupFn.SetFullName(wxString::Format("xlights_rgbeffects_%s.xml", savedVersion));
        wxCopyFile(effectsFile.GetFullPath(), backupFn.GetFullPath(), true);
        spdlog::info("Backed up rgbeffects file to {} (was saved by version {})", backupFn.GetFullPath().ToStdString(), savedVersion);
    }

    // This is the earliest we can do the backup as now the settings node will be populated
    _backupDirectory = GetXmlSetting("backupDir", showDirectory);
    ObtainAccessToURL(_backupDirectory, true);
    if (!wxDir::Exists(_backupDirectory)) {
        spdlog::warn("Backup Directory not Found ... switching to Show Directory.");
        _backupDirectory = showDirectory;
        SetXmlSetting("backupDir", showDirectory);
        UnsavedRgbEffectsChanges = { true, "backup folder not found, reset to show folder" };
    }
    
    if (_xmlSettings.empty()) {
        SetXmlSetting("previewWidth", "1280");
        SetXmlSetting("previewHeight", "720");
        SetXmlSetting("LayoutMode3D", "0");
        UnsavedRgbEffectsChanges = { true, "default layout settings added" };
    }

    // Identifies the show -- not the machine or the user -- so submitted crash
    // reports can be counted once per show rather than once per crash. It has to
    // live with the show rather than in app settings: one user commonly has
    // several shows, and the same show gets opened from more than one machine and
    // from the iPad. Random, and never rewritten once present.
    if (GetXmlSetting("ShowGUID", "").empty() && !IsReadOnlyMode() && !_renderMode && !_checkSequenceMode) {
        SetXmlSetting("ShowGUID", GenerateGuid());
    }
    // Also logged, not just stored: reports do carry xlights_rgbeffects.xml, but
    // reading the id then means parsing show XML, and there is no id at all in a
    // report whose show folder could not be read. One line makes it greppable
    // and says plainly when there isn't one.
    {
        const std::string showGuid = GetXmlSetting("ShowGUID", "");
        if (showGuid.empty()) {
            spdlog::info("Show id: none (read-only, render or check-sequence mode, or the show folder is not writable)");
        } else {
            spdlog::info("Show id: {}", showGuid);
        }
    }

    // Load presets: try separate JSON file first, fall back to XML for migration
    ReportLoadStatus(_("Loading effect presets..."), 52);
    {
        wxFileName presetsFile;
        presetsFile.AssignDir(CurrentDir);
        presetsFile.SetFullName(_(XLIGHTS_PRESETS_FILE));

        if (!_renderMode && !_checkSequenceMode) {
            const std::string realPath = presetsFile.GetFullPath().ToStdString();
            const std::string showDir = CurrentDir.ToStdString();
            if (!OfferAutosaveRecovery(realPath, ShowAutosave::LayoutAutosavePath(showDir, XLIGHTS_PRESETS_FILE), "the effect presets", false)) {
                OfferAutosaveRecovery(realPath, ShowAutosave::LegacyLayoutAutosavePath(showDir, XLIGHTS_PRESETS_FILE), "the effect presets", false);
            }
        }

        if (_effectPresetManager.LoadJsonFile(presetsFile.GetFullPath().ToStdString())) {
            spdlog::debug("Loaded effect presets from {}", presetsFile.GetFullPath().ToStdString());
        } else {
            // Migrate from XML effects node
            _effectPresetManager.Load(effectsNode);
            if (!_effectPresetManager.GetRoot().GetChildren().empty()) {
                spdlog::info("Migrated effect presets from xlights_rgbeffects.xml to JSON");
                UnsavedRgbEffectsChanges = { true, "effect presets migrated to new file format" }; // trigger save to create the new JSON file
                UnsavedPresetChanges = { true, "effect presets migrated to new file format" };
            }
        }
    }
    if (_effectPresetManager.GetVersion().empty()) {
        _effectPresetManager.SetVersion(XLIGHTS_RGBEFFECTS_VERSION);
    }
    // check version, do we need to convert?
    wxString effectsVersion = _effectPresetManager.GetVersion();
    if (effectsVersion < "0004") {
        wxMessageBox("Loading of xLights v3 rgbeffects is no longer supported.", "Error", wxOK | wxCENTRE |wxICON_ERROR, xLightsFrame::GetFrame());
    }
    if (effectsVersion < "0005") {
        //flip to AntiAlias=1 by default
        for (pugi::xml_node el = modelsNode.first_child(); el; el = el.next_sibling()) {
            if (std::string_view(el.attribute("Antialias").as_string("1")) == "0") {
                el.remove_attribute("Antialias");
                el.append_attribute("Antialias") = "1";
                UnsavedRgbEffectsChanges = { true, "older layout file upgraded (antialias)" };
            }
        }
    }
    if (effectsVersion < "0006") {
        // need to convert models/groups to remove MyDisplay and add preview assignments
        for (pugi::xml_node model = modelsNode.first_child(); model; model = model.next_sibling()) {
            if (std::string_view(model.name()) == "model") {
                std::string my_display = model.attribute("MyDisplay").as_string();
                std::string layout_group = "Unassigned";
                if (my_display == "1") {
                    layout_group = "Default";
                }
                model.remove_attribute("MyDisplay");
                model.remove_attribute("LayoutGroup");
                model.append_attribute("LayoutGroup") = layout_group;
            }
        }
        // parse groups once to figure out if any of them are selected
        bool groups_are_selected = false;
        for (pugi::xml_node group = modelGroupsNode.first_child(); group; group = group.next_sibling()) {
            if (std::string_view(group.name()) == "modelGroup") {
                std::string selected = group.attribute("selected").as_string();
                if (selected == "1") {
                    groups_are_selected = true;
                    break;
                }
            }
        }
        // if no groups are selected then models remain as set above and all groups goto Default
        if (!groups_are_selected) {
            for (pugi::xml_node group = modelGroupsNode.first_child(); group; group = group.next_sibling()) {
                if (std::string_view(group.name()) == "modelGroup") {
                    group.remove_attribute("selected");
                    group.remove_attribute("LayoutGroup");
                    group.append_attribute("LayoutGroup") = "Default";
                }
            }
        }
        else { // otherwise need to set models in unchecked groups to unassigned
            std::set<std::string> modelsAdded;
            for (pugi::xml_node group = modelGroupsNode.first_child(); group; group = group.next_sibling()) {
                if (std::string_view(group.name()) == "modelGroup") {
                    std::string selected = group.attribute("selected").as_string();
                    std::string layout_group = "Unassigned";
                    if (selected == "1") {
                        wxArrayString mn = wxSplit(wxString(group.attribute("models").as_string()), ',');
                        for (int x = 0; x < (int)mn.size(); x++) {
                            std::string name = mn[x].Trim(true).Trim(false).ToStdString();
                            if (modelsAdded.find(name) == modelsAdded.end()) {
                                modelsAdded.insert(mn[x].Trim(true).Trim(false).ToStdString());
                            }
                        }
                        layout_group = "Default";
                    }
                    group.remove_attribute("selected");
                    group.remove_attribute("LayoutGroup");
                    group.append_attribute("LayoutGroup") = layout_group;
                }
            }
            // now move models back to unassigned that were not part of a checked group
            for (pugi::xml_node model = modelsNode.first_child(); model; model = model.next_sibling()) {
                if (std::string_view(model.name()) == "model") {
                    std::string mn = model.attribute("name").as_string();
                    if (modelsAdded.find(mn) == modelsAdded.end()) {
                        model.remove_attribute("LayoutGroup");
                        model.append_attribute("LayoutGroup") = "Unassigned";
                    }
                }
            }
        }
        UnsavedRgbEffectsChanges = { true, "older layout file upgraded (layout groups)" };
    }

    if (effectsVersion < "0007") {
        // fix any no longer supported smart remote settings *A*->*B*->*C* and a->*B*->*C*
        for (pugi::xml_node model = modelsNode.first_child(); model; model = model.next_sibling()) {
            if (std::string_view(model.name()) == "model") {
                for (pugi::xml_node cc = model.first_child(); cc; cc = cc.next_sibling()) {
                    std::string_view sr = cc.attribute("SmartRemote").as_string("0");
                    if (sr == "4") {
                        cc.remove_attribute("SmartRemote");
                        cc.append_attribute("SmartRemote") = "1";
                        cc.append_attribute("SRMaxCascade") = "3";
                    }
                    else if (sr == "5") {
                        cc.remove_attribute("SmartRemote");
                        cc.append_attribute("SmartRemote") = "2";
                        cc.append_attribute("SRMaxCascade") = "2";
                    }
                }
            }
        }
    }

    if (!modelsNode) {
        modelsNode = root.append_child("models");
    }
    if (!viewObjectsNode) {
        viewObjectsNode = root.append_child("view_objects");
        pugi::xml_node node = viewObjectsNode.append_child("view_object");
        node.append_attribute("DisplayAs") = "Gridlines";
        node.append_attribute("LayoutGroup") = "Default";
        node.append_attribute("name") = "Gridlines";
        node.append_attribute("GridLineSpacing") = "50";
        node.append_attribute("GridWidth") = "2000.0";
        node.append_attribute("GridHeight") = "1000.0";
        node.append_attribute("WorldPosX") = "0.0000";
        node.append_attribute("WorldPosY") = "0.0000";
        node.append_attribute("WorldPosZ") = "0.0000";
        node.append_attribute("ScaleX") = "1.0000";
        node.append_attribute("ScaleY") = "1.0000";
        node.append_attribute("ScaleZ") = "1.0000";
        node.append_attribute("RotateX") = "90.0";
        node.append_attribute("RotateY") = "0";
        node.append_attribute("RotateZ") = "0";
        node.append_attribute("versionNumber") = "3";
        node.append_attribute("Active") = "1";
        UnsavedRgbEffectsChanges = { true, "missing default 3D gridlines added" };
    }


    if (!viewsNode) {
        UnsavedRgbEffectsChanges = { true, "missing views section added" };
    } else {
        _sequenceViewManager.Load(viewsNode, _sequenceElements.GetCurrentView());
    }

    _defaultSeqView = GetXmlSetting("defaultSeqView", "");

    if (_sequenceViewManager.GetViewIndex(_defaultSeqView) == -1 && _defaultSeqView != "") {
        spdlog::warn("View Not Found ... clearing");
        _defaultSeqView.clear();
        SetXmlSetting("defaultSeqView", _defaultSeqView);
        UnsavedRgbEffectsChanges = { true, "default sequencer view not found, cleared" };
    }

    if (colorsNode) {
        color_mgr.Load(colorsNode);
    }

    if (viewpointsNode) {
        viewpoint_mgr.Load(viewpointsNode);
        layoutPanel->GetMainPreview()->RestoreDefaultCameraPosition();
        _housePreviewPanel->GetModelPreview()->RestoreDefaultCameraPosition();
    }

    if (!modelGroupsNode) {
        modelGroupsNode = root.append_child("modelGroups");
    }

    // perspectivesNode is used locally to load _perspectives, then discarded
    _perspectives.clear();
    mCurrentPerpective = nullptr;
    _currentPerspectiveName = "";
    if (perspectivesNode) {
        _currentPerspectiveName = perspectivesNode.attribute("current").as_string();
        for (pugi::xml_node p = perspectivesNode.first_child(); p; p = p.next_sibling()) {
            if (std::string_view(p.name()) == "perspective") {
                Perspective pv;
                pv.name = p.attribute("name").as_string();
                pv.settings = p.attribute("settings").as_string();
                pv.version = p.attribute("version").as_string("2.0");
                ReadPerspectiveViewSettings(p, pv);
                pv.objectId = LayoutObjectId::Read(p);
                _perspectives.push_back(pv);
            }
        }
    }
    // Layout ids: a missing one is assigned and the later of two repeats is
    // replaced. Neither marks the layout as changed; they are written on the
    // next real save.
    {
        std::unordered_set<std::string> usedIds;
        for (auto& pv : _perspectives) {
            LayoutObjectId::Claim(pv.objectId, usedIds);
        }
    }

    int previewWidth = (int)std::strtol(GetXmlSetting("previewWidth", "1280").c_str(), nullptr, 10);
    int previewHeight = (int)std::strtol(GetXmlSetting("previewHeight", "720").c_str(), nullptr, 10);
    if (previewWidth == 0 || previewHeight == 0) {
        previewWidth = 1280;
        previewHeight = 720;
    }
    SetPreviewSize(previewWidth, previewHeight);

    const std::string storedBackgroundImage = GetXmlSetting("backgroundImage", "");
    mBackgroundImage = FileUtils::FixFile(GetShowDirectory(), storedBackgroundImage);
    ObtainAccessToURL(mBackgroundImage);
    if (!mBackgroundImage.empty() && (!FileExists(mBackgroundImage) || !wxIsReadable(mBackgroundImage))) {
        //image doesn't exist there, lets look for it in media directories
        std::string bgImg = GetXmlSetting("backgroundImage", "");
        for (auto &dir : mediaDirectories) {
            wxString fn = FileUtils::FixFile(dir, bgImg);
            ObtainAccessToURL(fn.ToStdString());
            if (FileExists(fn) && wxIsReadable(fn)) {
                mBackgroundImage = fn.ToStdString();
                break;
            }
        }
        if (!FileExists(mBackgroundImage) || !wxIsReadable(mBackgroundImage)) {
            wxFileName name(mBackgroundImage);
            name.SetPath(CurrentDir);
            if (name.Exists()) {
                mBackgroundImage = name.GetFullPath().ToStdString();
                ObtainAccessToURL(mBackgroundImage);
            }
        }
    }
    SetPreviewBackgroundImage(mBackgroundImage);
    // A stored path that already names the file, as given or relative to the
    // show or a media folder, is kept as is. Only a path that had to be found
    // somewhere else is a repair worth saving, and it is saved relative so the
    // show stays portable.
    if (!mBackgroundImage.empty() && mBackgroundImage != storedBackgroundImage && FileExists(mBackgroundImage, false)) {
        const std::string repaired = FileUtils::MakeRelativeFileOrOriginal(mBackgroundImage);
        std::string stored = storedBackgroundImage;
        std::replace(stored.begin(), stored.end(), '\\', '/');
        if (repaired != stored) {
            SetXmlSetting("backgroundImage", repaired);
        }
    }

    SetDisplay2DBoundingBox(GetXmlSetting("Display2DBoundingBox", "0") == "1");
    layoutPanel->SetDisplay2DBoundingBox(GetDisplay2DBoundingBox());
    SetDisplay2DCenter0(GetXmlSetting("Display2DCenter0", "0") == "1");
    layoutPanel->SetDisplay2DCenter0(GetDisplay2DCenter0());
    SetDisplay2DGrid(GetXmlSetting("Display2DGrid", "0") == "1");
    SetDisplay2DGridSpacing(std::strtol(GetXmlSetting("Display2DGridSpacing", "100").c_str(), nullptr, 10));
    layoutPanel->SetDisplay2DGridSpacing(GetDisplay2DGrid(), GetDisplay2DGridSpacing());

    //Load FSEQ and Backup directory settings
    fseqDirectory = GetXmlSetting("fseqDir", showDirectory);
    if (wxDir::Exists(fseqDirectory) && !ObtainAccessToURL(fseqDirectory, true)) {
        std::string orig = fseqDirectory;
        PromptForDirectorySelection("Reselect FSEQ Directory", fseqDirectory);
        if (fseqDirectory != orig) {
            SetXmlSetting("fseqDir", fseqDirectory);
            UnsavedRgbEffectsChanges = { true, "FSEQ folder reselected" };
        }
    }
    if (!wxDir::Exists(fseqDirectory)) {
        spdlog::warn("FSEQ Directory not Found ... switching to Show Directory.");
        fseqDirectory = showDirectory;
        SetXmlSetting("fseqDir", showDirectory);
        UnsavedRgbEffectsChanges = { true, "FSEQ folder not found, reset to show folder" };
    }
    FseqDir = fseqDirectory;
    renderCacheDirectory = GetXmlSetting("renderCacheDir", fseqDirectory); // we user fseq directory if no setting is present
    if (wxDir::Exists(renderCacheDirectory) && !ObtainAccessToURL(renderCacheDirectory, true)) {
        std::string orig = renderCacheDirectory;
        PromptForDirectorySelection("Reselect RenderCache Directory", renderCacheDirectory);
        if (orig != renderCacheDirectory) {
            SetXmlSetting("renderCacheDir", renderCacheDirectory);
            UnsavedRgbEffectsChanges = { true, "render cache folder reselected" };
        }
    }
    if (!wxDir::Exists(renderCacheDirectory)) {
        spdlog::warn("Render Cache Directory not Found ... switching to Show Directory.");
        renderCacheDirectory = showDirectory;
        SetXmlSetting("renderCacheDir", showDirectory);
        UnsavedRgbEffectsChanges = { true, "render cache folder not found, reset to show folder" };
    }
    _renderCache.SetRenderCacheFolder(renderCacheDirectory);

    mStoredLayoutGroup = GetXmlSetting("storedLayoutGroup", "Default");

    // validate stored preview exists and load LayoutGroups from XML
    bool found_saved_preview = false;
    LayoutGroups.clear();
    layoutPanel->Reset();
    if (layoutGroupsNode) {
        std::unordered_set<std::string> usedLayoutGroupIds;
        for (pugi::xml_node e = layoutGroupsNode.first_child(); e; e = e.next_sibling()) {
            if (std::string_view(e.name()) == "layoutGroup") {
                std::string grp_name = e.attribute("name").as_string();
                if (!grp_name.empty()) {
                    if (grp_name == mStoredLayoutGroup) {
                        found_saved_preview = true;
                    }
                    auto grp = std::make_unique<LayoutGroup>(grp_name, this);
                    grp->SetFromXml(e);
                    std::string lgId = grp->GetObjectId();
                    if (LayoutObjectId::Claim(lgId, usedLayoutGroupIds)) {
                        grp->SetObjectId(lgId);
                    }
                    AddPreviewOption(grp.get());
                    LayoutGroups.emplace(grp_name, std::move(grp));
                    layoutPanel->AddPreviewChoice(grp_name);
                }
            }
        }
    }
    if (!found_saved_preview) {
        mStoredLayoutGroup = "Default";
    }
    // layoutPanel->Reset() above seeded the current group from the raw,
    // unvalidated setting (before LayoutGroups was even populated), so any
    // correction just made above never reached the panel or its dropdown.
    // Re-sync both now that mStoredLayoutGroup is known-good.
    layoutPanel->SyncCurrentLayoutGroupFromStored();

    mBackgroundBrightness = (int)std::strtol(GetXmlSetting("backgroundBrightness", "100").c_str(), nullptr, 10);
    mBackgroundAlpha = (int)std::strtol(GetXmlSetting("backgroundAlpha", "100").c_str(), nullptr, 10);
    SetPreviewBackgroundBrightness(mBackgroundBrightness, mBackgroundAlpha);
    mScaleBackgroundImage = std::strtol(GetXmlSetting("scaleImage", "0").c_str(), nullptr, 10) > 0;
    SetPreviewBackgroundScaled(mScaleBackgroundImage);

    std::string group = layoutPanel->GetCurrentLayoutGroup();
    if (group != "Default" && group != "All Models" && group != "Unassigned") {
        modelPreview->SetBackgroundBrightness(layoutPanel->GetBackgroundBrightnessForSelectedPreview(), layoutPanel->GetBackgroundAlphaForSelectedPreview());
        modelPreview->SetScaleBackgroundImage(layoutPanel->GetBackgroundScaledForSelectedPreview());
    }
    
    auto* config = GetXLightsConfig();
    bool is_3d = config->ReadBool("LayoutMode3D", false);
    is_3d = GetXmlSetting("LayoutMode3D", is_3d ? "1" : "0") == "1";
    modelPreview->Set3D(is_3d);
    _housePreviewPanel->Set3d(is_3d);
    layoutPanel->Set3d(is_3d);

    UpdateLayoutSave();

    // update version
    _effectPresetManager.SetVersion(XLIGHTS_RGBEFFECTS_VERSION);
    // Not SetXmlSetting: a newer xLights opening the show is not a change to save.
    // The next save writes this version.
    _xmlSettings["xlightsVersion"] = xlights_version_string;

    // Handle upgrade of networks file to the controller/output structure
    bool converted = _outputManager.ConvertModelStartChannels(modelsNode);

    displayElementsPanel->SetSequenceElementsModelsViews(&_seqData, &_sequenceElements, &_sequenceViewManager);
    layoutPanel->ClearUndo();

    // Merge base show folder models into the XML nodes before building the objects
    if (_outputManager.IsAutoUpdateFromBaseShowDir() && !_outputManager.GetBaseShowDir().empty()) {
        if (NeedsBaseRgbEffectsUpdate()) {
            bool changed = false;
            bool loadedOk = AllModels.MergeBaseXml(_outputManager.GetBaseShowDir(), modelsNode, modelGroupsNode, &changed);
            loadedOk = AllObjects.MergeBaseXml(_outputManager.GetBaseShowDir(), viewObjectsNode, &changed) && loadedOk;
            if (changed) {
                UnsavedRgbEffectsChanges = { true, "models updated from base show folder" };
            }
            // Only record the checkpoint if the base file actually loaded; a failed
            // load leaves it unset so the merge is retried on the next open.
            if (loadedOk) {
                MarkBaseRgbEffectsSynced(changed);
            }
        }
    }
    ReportLoadStatus(_("Loading models..."), 56);
    LoadModels(modelsNode, modelGroupsNode, viewObjectsNode);

    mSequencerInitialize = false;
    _sequencerArranged = false;

    // load the perspectives
    CheckForAndCreateDefaultPerpective();
    perspectivePanel->SetPerspectives(this);
    LoadPerspectivesMenu();

    // The sequencer half of a perspective is applied by DoLoadPerspective from
    // InitSequencer, which does not run until the Sequencer tab is first
    // visited.  The layout half has to be applied here instead, deferred so the
    // frame is up before floating panes are created.
    CallAfter([this]() { RestoreLayoutPerspective(); });

    if (EffectTreeDlg != nullptr && m_mgr->GetPane("EffectPresets").IsShown()) {
        EffectTreeDlg->InitItems(_effectPresetManager);
        _effectPresetsInitialized = true;
    }

    float elapsedTime = sw.Time() / 1000.0; //msec => sec
    SetStatusText(wxString::Format(_("'%s' loaded in %4.3f sec."), effectsFile.GetFullPath(), elapsedTime));

    UpdateLayoutSave();

    if (converted) {
        UnsavedRgbEffectsChanges = { true, "older layout file converted" };
        wxMessageBox("Your setup tab data has been converted to the new controller centric format.\nIf you choose to save either the Controller (Setup) or Layout Tab data it is critical you save both or some of your model start channels will break.\nIf this happens you can either repair them manually or roll back to a backup copy.");
    }
}

void xLightsFrame::LoadPerspectivesMenu()
{
    // Clear old menu items
    int menuCount = MenuItemPerspectives->GetMenuItemCount();
    int first = menuCount - 1;
    wxMenuItem* current_menuitem = MenuItemPerspectives->FindItemByPosition(first);
    while (current_menuitem != nullptr && !current_menuitem->IsSeparator()) {
        first--;
        current_menuitem = MenuItemPerspectives->FindItemByPosition(first);
    }
    first++;
    current_menuitem = first < menuCount ? MenuItemPerspectives->FindItemByPosition(first) : nullptr;
    while (current_menuitem != nullptr) {
        MenuItemPerspectives->Delete(current_menuitem);
        menuCount--;
        current_menuitem = first < menuCount ? MenuItemPerspectives->FindItemByPosition(first) : nullptr;
    }

    for (auto& entry : perspectives) {
        entry = PerspectiveId(); // its menu item was just deleted
    }
    int pCount = 0;
    for (auto& p : _perspectives) {
        if (!p.name.empty()) {
            int id = wxNewId();
            MenuItemPerspectives->AppendCheckItem(id, p.name);
            if (mCurrentPerpective != nullptr && p.name == mCurrentPerpective->name)
                MenuItemPerspectives->Check(id, true);
            PerspectiveId pmenu;
            pmenu.id = id;
            pmenu.p = &p;
            perspectives[pCount] = pmenu;
            Connect(id, wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&xLightsFrame::OnMenuItemLoadPerspectiveSelected);
            pCount++;
            if (pCount >= 10) {
                return;
            }
        }
    }
}

void xLightsFrame::OnMenuItemLoadPerspectiveSelected(wxCommandEvent& event)
{
    Notebook1->SetSelection(Notebook1->GetPageIndex(PanelSequencer));
    for (size_t i = 0; i < 10; ++i) {
        if (perspectives[i].id == event.GetId()) {
            DoLoadPerspective(perspectives[i].p);
            return;
        }
    }
}

void xLightsFrame::SaveModelsFile()
{
    wxLogNull logNo; // kludge: avoid "error 0" message from wxWidgets after new file is written
    

    std::string filename = CurrentDir.ToStdString() + "/xScheduleData/GetModels.dat";

    if (!wxDir::Exists(CurrentDir + "/xScheduleData")) {
        spdlog::debug("Creating xScheduleData folder.");
        wxDir sd(CurrentDir);
        sd.Make(CurrentDir + "/xScheduleData");
    }

    spdlog::debug("Creating models JSON file: {}.", (const char*)filename.c_str());

    wxFile modelsJSON;
    if (!modelsJSON.Create(filename, true) || !modelsJSON.IsOpened()) {
        spdlog::error("Unable to create file: {}.", (const char*)filename.c_str());
        return;
    }

    modelsJSON.Write("{\"models\":[");

    bool first = true;
    for (auto m = AllModels.begin(); m != AllModels.end(); ++m) {
        Model* model = m->second;
        if (model->GetDisplayAs() == DisplayAsType::ModelGroup) {
            // Dont export model groups ... they arent useful

            // if (!first)
            //{
            //     modelsJSON.Write(",");
            // }
            // first = false;

            // ModelGroup* mg = static_cast<ModelGroup*>(model);
            // modelsJSON.Write("{\"name\":\"" + mg->name +
            //     "\",\"type\":\"" + mg->GetDisplayAs() +
            //     "\",\"startchannel\":\"" + wxString::Format("%i", mg->NodeStartChannel(0) + 1) +
            //     "\",\"channels\":\"" + wxString::Format("%i", mg->GetChanCount()) +
            //     "\",\"stringtype\":\"\"}");
        } else if (model->GetDisplayAs() == DisplayAsType::SubModel) {
            // Dont export SubModels ... they arent useful

            // if (!first)
            //{
            //     modelsJSON.Write(",");
            // }
            // first = false;

            // SubModel* sm = static_cast<SubModel*>(model);
            // int ch = sm->GetNumberFromChannelString(sm->ModelStartChannel);
            // modelsJSON.Write("{\"name\":\"" + sm->name +
            //     "\",\"type\":\"" + sm->GetDisplayAs() +
            //     "\",\"startchannel\":\"" + wxString::Format("%i", ch) +
            //     "\",\"channels\":\"" + wxString::Format("%i", sm->GetChanCount()) +
            //     "\",\"stringtype\":\"" + sm->GetStringType() + "\"}");
        } else {
            if (!first) {
                modelsJSON.Write(",");
            }
            first = false;

            long ch = model->GetNumberFromChannelString(model->ModelStartChannel);
            modelsJSON.Write("{\"name\":\"" + model->name +
                             "\",\"type\":\"" + DisplayAsTypeToString(model->GetDisplayAs()) +
                             "\",\"startchannel\":\"" + wxString::Format("%ld", (long)ch) +
                             "\",\"channels\":\"" + wxString::Format("%ld", (long)model->GetChanCount()) +
                             "\",\"stringtype\":\"" + model->GetStringType() + "\"}");
        }
    }

    modelsJSON.Write("]}");

    spdlog::debug("     models JSON file done.");
}

bool xLightsFrame::IsNonInteractiveSave() const
{
    return _renderMode || _checkSequenceMode || _automationDepth > 0;
}

void xLightsFrame::UpdatePresence()
{
    auto& presence = ShowPresencePublisher::Instance();
    if (!presence.IsEnabled() || IsExiting()) {
        return;
    }
    // A packaged sequence opens in a temporary show folder nobody shares.
    const std::string showDir = readOnlyMode ? std::string() : showDirectory;
    ShowPresenceState state;
    if (CurrentSeqXmlFile != nullptr) {
        state.sequencePath = CurrentSeqXmlFile->GetFullPath();
    }
    state.editingLayout = UnsavedRgbEffectsChanges;
    state.editingControllers = UnsavedNetworkChanges;
    const bool wantHint = _presenceHint != nullptr;

    // The previous update is still stuck on the show folder: skip this tick.
    std::shared_ptr<PresenceWorkerLink> link = _presenceLink;
    if (link->busy.exchange(true)) {
        return;
    }
    std::thread worker([this, link, showDir, state, wantHint]() {
        try {
            xlCrashHandler::SetupCrashHandlerForNonWxThread();
            auto& pub = ShowPresencePublisher::Instance();
            pub.Update(showDir, state);
            std::string hint;
            if (wantHint && !showDir.empty()) {
                hint = ShowPresence::EditingHint(ShowPresence::FreshOthers(showDir, pub.InstallId(), ShowPresence::Now()));
            }
            link->busy = false;
            std::lock_guard<std::mutex> l(link->lock);
            if (link->alive && wantHint) {
                CallAfter([this, hint]() { ShowPresenceHint(hint); });
            }
        } catch (...) {
            link->busy = false;
            if (wxTheApp != nullptr) {
                wxTheApp->OnUnhandledException();
            }
        }
    });
    worker.detach();
}

void xLightsFrame::ShowPresenceHint(const std::string& hint)
{
    if (_presenceHint == nullptr || IsExiting()) {
        return;
    }
    const wxString label(hint);
    if (label != _presenceHint->GetLabel() || _presenceHint->IsShown() == label.empty()) {
        _presenceHint->SetLabel(label);
        _presenceHint->SetToolTip(label.empty() ? wxString() : label + ".\nSaving changes to the same files at the same time can lose one of them.");
        _presenceHint->Show(!label.empty());
        AUIStatusBar->Layout();
    }
}

bool xLightsFrame::ConfirmOpenSequenceOpenElsewhere(const wxString& sequencePath)
{
    auto& presence = ShowPresencePublisher::Instance();
    if (IsNonInteractiveSave() || readOnlyMode || !presence.IsEnabled() || sequencePath.empty()) {
        return true;
    }
    wxFileName fn(sequencePath);
    if (fn.GetExt().Lower() == "fseq") {
        fn.SetExt("xsq");
    }
    const int64_t now = ShowPresence::Now();
    auto holders = ShowPresence::WhoHasSequenceOpen(showDirectory, fn.GetFullPath().ToStdString(), presence.InstallId(), now);
    if (holders.empty()) {
        return true;
    }
    spdlog::info("Opening {}: also open on {} other install(s) sharing the show folder.", fn.GetFullPath().ToStdString(), holders.size());
    wxMessageDialog dlg(this, wxString(ShowPresence::SequenceOpenWarning(holders, now)),
                        "Sequence Open Elsewhere", wxYES_NO | wxNO_DEFAULT | wxICON_WARNING);
    dlg.SetYesNoLabels("Open Anyway", "Cancel");
    return dlg.ShowModal() == wxID_YES;
}

xLightsFrame::ShowFileConflict xLightsFrame::AskShowFileConflict(const std::vector<std::string>& paths, bool canMerge, wxWindow* parent)
{
    if (parent == nullptr) {
        parent = this;
    }
    wxString names;
    for (const auto& p : paths) {
        if (!names.empty()) {
            names += " and ";
        }
        names += wxFileName(wxString::FromUTF8(p)).GetFullName();
    }
    const wxString verb = paths.size() == 1 ? "was" : "were";
    if (!canMerge) {
        wxMessageDialog dlg(parent,
                            names + " " + verb + " changed by someone else (or another app) since you opened it, and the version you opened "
                                                 "is not known, so the changes cannot be merged.\n\nSaving now would overwrite their changes.",
                            "File Changed by Someone Else",
                            wxYES_NO | wxCANCEL | wxCANCEL_DEFAULT | wxICON_WARNING);
        dlg.SetYesNoCancelLabels("Overwrite", "Save Mine as a Copy", "Cancel");
        switch (dlg.ShowModal()) {
        case wxID_YES: return ShowFileConflict::Overwrite;
        case wxID_NO: return ShowFileConflict::SavedCopy;
        default: return ShowFileConflict::Cancel;
        }
    }
    wxMessageDialog dlg(parent,
                        names + " " + verb + " changed by someone else (or another app) since you opened it.\n\n"
                                             "Merge keeps their changes and yours; if you both changed the same thing you choose which to keep. "
                                             "Overwrite replaces their changes with yours.",
                        "File Changed by Someone Else",
                        wxYES_NO | wxCANCEL | wxHELP | wxYES_DEFAULT | wxICON_WARNING);
    dlg.SetYesNoCancelLabels("Merge", "Save Mine as a Copy", "Cancel");
    dlg.SetHelpLabel("Overwrite");
    switch (dlg.ShowModal()) {
    case wxID_YES: return ShowFileConflict::Merge;
    case wxID_HELP: return ShowFileConflict::Overwrite;
    case wxID_NO: return ShowFileConflict::SavedCopy;
    default: return ShowFileConflict::Cancel;
    }
}

xLightsFrame::ShowSaveResult xLightsFrame::SaveShowFiles(const std::vector<ShowSaveMerge::FileToSave>& files,
                                                         const std::function<bool(const ShowSaveMerge::FileToSave&, const std::string&)>& writeCopy,
                                                         wxWindow* parent)
{
    using namespace ShowSaveMerge;
    if (parent == nullptr) {
        parent = this;
    }
    // The layout and controller files are not written while a collaboration
    // session holds the layout lock, nor by anyone but the session's host
    // (whose layout it is); their unsaved changes stay pending. The rest of
    // the save still goes ahead.
    const bool writesLayout = std::any_of(files.begin(), files.end(), [](const FileToSave& f) { return f.write && HeldWithLayout(f.kind); });
    if (writesLayout) {
        bool held = false;
        if (IsLayoutLocked()) {
            RefusesLayoutWrite("saving the layout or controller files");
            RefuseIfLayoutLocked(parent);
            held = true;
        } else if (RefuseIfCollabHostOnly("save the layout and controllers", parent)) {
            held = true;
        }
        if (held) {
            HeldSplit split = SplitHeldWithLayout(files);
            for (const auto& p : split.held) {
                spdlog::info("Not saving {} during the collaboration session; its changes stay pending.", p);
            }
            const bool writesRest = std::any_of(split.writable.begin(), split.writable.end(), [](const FileToSave& f) { return f.write; });
            if (writesRest) {
                ShowSaveResult rest = SaveShowFiles(split.writable, writeCopy, parent);
                if (rest != ShowSaveResult::Saved) {
                    return rest;
                }
            }
            return ShowSaveResult::LayoutHeld;
        }
    }
    auto& guard = ShowFileGuard::Instance();
    ShowFileMerge::Options options;
    options.modelRenames = &AllModels.GetRenameLog();
    options.viewObjectRenames = &AllObjects.GetRenameLog();
    options.controllerRenames = &_outputManager.GetRenameLog();
    Plan plan = Plan::Prepare(files, options, guard, ShowMergeApply::SequenceUseOf(*this));
    const bool unattended = IsNonInteractiveSave();

    if (plan.ExternalChanges()) {
        if (unattended) {
            if (!CanSaveUnattended(plan)) {
                for (const auto& p : plan.ChangedPaths()) {
                    spdlog::warn("{} was changed by someone else since it was opened here and does not merge without decisions; "
                                 "a batch, command line or automation save does not overwrite it.", p);
                }
                for (const auto& ref : plan.Conflicts()) {
                    auto t = plan.Describe(ref);
                    spdlog::warn("    {} in {}: {}", t.record, t.fileName, t.what);
                }
                return ShowSaveResult::Cancelled;
            }
            spdlog::info("Merging the changes someone else saved without asking: nothing conflicts (unattended save).");
        } else {
            switch (AskShowFileConflict(plan.ChangedPaths(), plan.CanMerge(), parent)) {
            case ShowFileConflict::Cancel:
            case ShowFileConflict::NoConflict:
                spdlog::info("Save cancelled: the file was changed by someone else.");
                return ShowSaveResult::Cancelled;
            case ShowFileConflict::SavedCopy: {
                wxString saved;
                wxString originals;
                const auto changed = plan.ChangedPaths();
                for (const auto& f : files) {
                    if (!f.write || std::find(changed.begin(), changed.end(), f.path) == changed.end()) {
                        continue;
                    }
                    const std::string copy = ShowFileGuard::MakeCopyPath(f.path);
                    if (!(writeCopy ? writeCopy(f, copy) : ShowFileGuard::WriteFileAtomically(copy, f.mine))) {
                        DisplayError("Unable to save a copy to " + copy, parent);
                        return ShowSaveResult::Cancelled;
                    }
                    spdlog::info("{} was changed by someone else; saved this session's version to {} instead.", f.path, copy);
                    saved += wxString::FromUTF8(copy) + "\n";
                    if (!originals.empty()) originals += " and ";
                    originals += wxFileName(wxString::FromUTF8(f.path)).GetFullName();
                }
                wxMessageBox(wxString::Format("Your version was saved as:\n%s\n%s was left as the other person saved it. "
                                              "Your changes are still open here and are still marked as unsaved.",
                                              saved, originals),
                             "Saved a Copy", wxOK | wxICON_INFORMATION, parent);
                return ShowSaveResult::SavedCopy;
            }
            case ShowFileConflict::Overwrite: {
                std::unique_lock<std::mutex> lock(saveLock, std::try_to_lock);
                if (!lock.owns_lock()) {
                    return ShowSaveResult::Cancelled;
                }
                for (const auto& f : files) {
                    if (!f.write) continue;
                    spdlog::info("Overwriting {} at the user's request (it was changed by someone else).", f.path);
                    if (!guard.SaveFile(f.path, f.mine)) {
                        DisplayError("Unable to save " + f.path, parent);
                        return ShowSaveResult::Failed;
                    }
                }
                ClearRenameLogs(plan, &AllModels.GetRenameLog(), &AllObjects.GetRenameLog(), &_outputManager.GetRenameLog());
                return ShowSaveResult::Saved;
            }
            case ShowFileConflict::Merge:
                if (plan.HasConflicts()) {
                    ShowFileMergeDialog dlg(parent, plan);
                    if (dlg.ShowModal() != wxID_OK || !plan.AllResolved()) {
                        spdlog::info("Merge cancelled; nothing was saved.");
                        return ShowSaveResult::Cancelled;
                    }
                }
                break;
            }
        }
    }

    // Anything merged in has to reach memory too, which frees models a render
    // may hold: stop rendering before writing, or the next save would write
    // the old state back over what was just merged.
    std::vector<std::string> checksBefore;
    bool checked = false;
    for (int attempt = 0;; ++attempt) {
        bool memoryChanges = false;
        for (size_t i = 0; i < plan.FileCount(); ++i) {
            memoryChanges |= plan.Writes(i) && plan.ResultDiffersFromMine(i);
        }
        if (memoryChanges) {
            if (!AbortRender()) {
                DisplayError("A render is still running. Nothing was saved; try saving again in a moment.", parent);
                return ShowSaveResult::Cancelled;
            }
            if (!checked) {
                checksBefore = ShowMergeApply::ModelCheckMessages(*this);
                checked = true;
            }
        }
        std::string error;
        WriteResult wr;
        {
            std::unique_lock<std::mutex> lock(saveLock, std::try_to_lock);
            if (!lock.owns_lock()) {
                return ShowSaveResult::Cancelled;
            }
            wr = plan.Write(guard, &error);
        }
        if (wr == WriteResult::Written) {
            break;
        }
        if (wr == WriteResult::ChangedAgain && attempt < 3) {
            Plan again = Plan::Prepare(files, options, guard, ShowMergeApply::SequenceUseOf(*this));
            again.AdoptResolutions(plan);
            plan = std::move(again);
            if (!plan.CanMerge()) {
                DisplayError("The file changed again while saving and can no longer be merged. Nothing was saved.", parent);
                return ShowSaveResult::Cancelled;
            }
            if (!plan.AllResolved()) {
                if (unattended) {
                    spdlog::warn("The file changed again while saving and now needs decisions; nothing was saved.");
                    return ShowSaveResult::Cancelled;
                }
                ShowFileMergeDialog dlg(parent, plan);
                if (dlg.ShowModal() != wxID_OK || !plan.AllResolved()) {
                    return ShowSaveResult::Cancelled;
                }
            }
            continue;
        }
        if (wr == WriteResult::Failed) {
            DisplayError("Unable to save: " + error, parent);
            return ShowSaveResult::Failed;
        }
        DisplayError("Nothing was saved: " + error, parent);
        return ShowSaveResult::Cancelled;
    }

    SaveReport report = plan.Report();
    ApplyMergedShowFiles(plan, report);
    if (checked) {
        report.checks = ShowMergeApply::NewMessages(checksBefore, ShowMergeApply::ModelCheckMessages(*this));
    }
    ClearRenameLogs(plan, &AllModels.GetRenameLog(), &AllObjects.GetRenameLog(), &_outputManager.GetRenameLog());
    if (!report.mergedFiles.empty()) {
        spdlog::info("Save merged with someone else's changes:\n{}", report.Text());
        if (report.HasSomethingToSay() && !unattended) {
            ShowShowFileSaveReport(parent, report.Text());
        }
    }
    return ShowSaveResult::Saved;
}

void xLightsFrame::ApplyMergedShowFiles(const ShowSaveMerge::Plan& plan, ShowSaveMerge::SaveReport& report)
{
    using ShowSaveMerge::FileKind;
    // The sequence side of the deletions goes first, as one undo step, so the
    // layout's own deletes find no rows left to take effects with.
    if (auto changes = plan.SequenceChanges(); !changes.empty()) {
        if (int dropped = ShowMergeApply::ApplySequenceChanges(*this, changes); dropped > 0) {
            report.warnings.push_back(std::to_string(dropped) + " effects on submodel or strand rows the new model does not have were dropped.");
        }
        _sequenceElements.PopulateRowInformation();
        if (mainSequencer != nullptr) {
            mainSequencer->PanelEffectGrid->Refresh();
            mainSequencer->PanelRowHeadings->Refresh();
        }
    }
    for (size_t i = 0; i < plan.FileCount(); ++i) {
        if (!plan.Writes(i) || !plan.ResultDiffersFromMine(i)) {
            continue;
        }
        switch (plan.Kind(i)) {
        case FileKind::RgbEffects: {
            pugi::xml_document mine;
            pugi::xml_document result;
            const std::string resultText = plan.Result(i);
            if (!mine.load_string(plan.Mine(i).c_str()) || !result.load_string(resultText.c_str())) {
                spdlog::error("ApplyMergedShowFiles: the layout does not parse; not reloading it");
                break;
            }
            if (layoutPanel != nullptr) {
                layoutPanel->UnSelectAllModels();
            }
            auto changes = ShowMergeApply::ApplyLayout(*this, mine, result);
            ClearEffectSelectionIfRemoved();
            ReloadMergedLayoutSections(result.document_element(), changes.otherSections);
            if (changes.viewsReloaded) {
                displayElementsPanel->SetSequenceElementsModelsViews(&_seqData, &_sequenceElements, &_sequenceViewManager);
                displayElementsPanel->Initialize();
            } else if (!changes.modelsRenamed.empty() || !changes.modelsRemoved.empty()) {
                displayElementsPanel->UpdateModelsForSelectedView();
            }
            auto describe = changes.Describe();
            report.changes.insert(report.changes.end(), describe.begin(), describe.end());
            auto warn = changes.Warnings();
            report.warnings.insert(report.warnings.end(), warn.begin(), warn.end());
            if (changes.Any()) {
                for (uint32_t work : { OutputModelManager::WORK_RGBEFFECTS_CHANGE, OutputModelManager::WORK_RELOAD_MODELLIST,
                                       OutputModelManager::WORK_RELOAD_OBJECTLIST, OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW,
                                       OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, OutputModelManager::WORK_CALCULATE_START_CHANNELS }) {
                    _outputModelManager.AddASAPWork(work, "SaveShowFiles-merge");
                }
            }
            break;
        }
        case FileKind::Networks:
            ShowMergeApply::ReloadControllers(*this);
            report.changes.push_back("Controllers reloaded");
            for (uint32_t work : { OutputModelManager::WORK_UPDATE_NETWORK_LIST, OutputModelManager::WORK_CALCULATE_START_CHANNELS,
                                   OutputModelManager::WORK_NETWORK_CHANNELSCHANGE, OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER }) {
                _outputModelManager.AddASAPWork(work, "SaveShowFiles-merge");
            }
            break;
        case FileKind::Presets: {
            nlohmann::json j = nlohmann::json::parse(plan.Result(i), nullptr, false);
            if (j.is_discarded()) {
                spdlog::error("ApplyMergedShowFiles: the presets do not parse; not reloading them");
                break;
            }
            if (EffectTreeDlg != nullptr) {
                EffectTreeDlg->ClearItems();
            }
            _effectPresetsInitialized = false;
            _effectPresetManager.LoadFromJson(j);
            if (EffectTreeDlg != nullptr && m_mgr->GetPane("EffectPresets").IsShown()) {
                EffectTreeDlg->InitItems(_effectPresetManager);
                _effectPresetsInitialized = true;
            }
            report.changes.push_back("Effect presets reloaded");
            break;
        }
        }
    }
}

void xLightsFrame::ReloadMergedLayoutSections(pugi::xml_node root, const std::set<std::string>& sections)
{
    if (sections.count("settings")) {
        const std::string mode = GetXmlSetting("LayoutMode3D", "");
        LayoutRecordPatch::RepairSettingsBackground(root.child("settings"));
        _xmlSettings.clear();
        for (pugi::xml_node s = root.child("settings").first_child(); s; s = s.next_sibling()) {
            _xmlSettings[s.name()] = s.attribute("value").as_string();
        }
        ApplyLayoutSettingsToPreviews(mode != GetXmlSetting("LayoutMode3D", ""));
    }
    if (sections.count("colors") && root.child("colors")) {
        color_mgr.Load(root.child("colors"));
    }
    if (sections.count("perspectives")) {
        _perspectives.clear();
        pugi::xml_node perspectivesNode = root.child("perspectives");
        _currentPerspectiveName = perspectivesNode.attribute("current").as_string();
        for (pugi::xml_node p = perspectivesNode.first_child(); p; p = p.next_sibling()) {
            if (std::string_view(p.name()) == "perspective") {
                Perspective pv;
                pv.name = p.attribute("name").as_string();
                pv.settings = p.attribute("settings").as_string();
                pv.version = p.attribute("version").as_string("2.0");
                ReadPerspectiveViewSettings(p, pv);
                pv.objectId = LayoutObjectId::Read(p);
                _perspectives.push_back(pv);
            }
        }
        RepointCurrentPerspective();
        perspectivePanel->SetPerspectives(this);
        LoadPerspectivesMenu();
    }
    if (sections.count("layoutGroups")) {
        std::set<std::string> seen;
        for (pugi::xml_node e = root.child("layoutGroups").first_child(); e; e = e.next_sibling()) {
            if (std::string_view(e.name()) != "layoutGroup") continue;
            const std::string name = e.attribute("name").as_string();
            if (name.empty()) continue;
            seen.insert(name);
            auto it = LayoutGroups.find(name);
            if (it != LayoutGroups.end()) {
                it->second->SetFromXml(e);
                it->second->RefreshPreviewBackground();
                continue;
            }
            auto grp = std::make_unique<LayoutGroup>(name, this);
            grp->SetFromXml(e);
            AddPreviewOption(grp.get());
            LayoutGroups.emplace(name, std::move(grp));
            layoutPanel->AddPreviewChoice(name);
        }
        for (auto it = LayoutGroups.begin(); it != LayoutGroups.end();) {
            if (seen.count(it->first)) {
                ++it;
                continue;
            }
            const std::string name = it->first;
            RemovePreviewOption(it->second.get());
            it = LayoutGroups.erase(it);
            layoutPanel->RemovePreviewChoice(name);
        }
        layoutPanel->ReloadPreviewBackground();
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "SaveShowFiles-merge");
    }
}

void xLightsFrame::ApplyLayoutSettingsToPreviews(bool modeChanged)
{
    int w = (int)std::strtol(GetXmlSetting("previewWidth", "1280").c_str(), nullptr, 10);
    int h = (int)std::strtol(GetXmlSetting("previewHeight", "720").c_str(), nullptr, 10);
    if (w <= 0 || h <= 0) {
        w = 1280;
        h = 720;
    }
    modelPreview->SetCanvasSize(w, h);
    _housePreviewPanel->GetModelPreview()->SetVirtualCanvasSize(w, h);

    std::string image = GetXmlSetting("backgroundImage", "");
    if (!image.empty()) {
        image = FileUtils::FixFile(GetShowDirectory(), image);
        ObtainAccessToURL(image);
    }
    mBackgroundImage = image;
    mBackgroundBrightness = (int)std::strtol(GetXmlSetting("backgroundBrightness", "100").c_str(), nullptr, 10);
    mBackgroundAlpha = (int)std::strtol(GetXmlSetting("backgroundAlpha", "100").c_str(), nullptr, 10);
    mScaleBackgroundImage = std::strtol(GetXmlSetting("scaleImage", "0").c_str(), nullptr, 10) > 0;
    ModelPreview* house = _housePreviewPanel->GetModelPreview();
    house->SetbackgroundImage(mBackgroundImage);
    house->SetBackgroundBrightness(mBackgroundBrightness, mBackgroundAlpha);
    house->SetScaleBackgroundImage(mScaleBackgroundImage);

    if (modeChanged) {
        const bool is3d = GetXmlSetting("LayoutMode3D", "0") == "1";
        modelPreview->Set3D(is3d);
        _housePreviewPanel->Set3d(is3d);
        layoutPanel->Set3d(is3d);
    }
    layoutPanel->ReloadPreviewBackground();
    modelPreview->Refresh();
    _housePreviewPanel->Refresh();
}

bool xLightsFrame::OfferAutosaveRecovery(const std::string& realPath, const std::string& backupPath,
                                         const wxString& what, bool backupFirst)
{
    const AutosaveCheck check = ShowAutosave::Check(realPath, backupPath);
    if (check.offer == AutosaveOffer::None) {
        return false;
    }
    if (check.offer == AutosaveOffer::Stale) {
        spdlog::info("Removing autosave {}: {} already holds the same contents.", backupPath, realPath);
        ShowAutosave::Remove(backupPath);
        return false;
    }

    const wxString name = wxFileName(realPath).GetFullName();
    const int64_t when = (check.hasInfo && check.info.savedAt > 0) ? check.info.savedAt : check.backupTime;
    const wxString whenStr = when > 0 ? wxDateTime((time_t)when).Format("%Y-%m-%d %H:%M:%S") : wxString("an unknown time");
    wxDateTime realTime = wxFileName(realPath).GetModificationTime();
    const wxString realStr = realTime.IsValid() ? realTime.Format("%Y-%m-%d %H:%M:%S") : wxString("missing");

    auto runBackup = [this, backupFirst]() {
        if (!backupFirst) {
            return;
        }
        // Equivalent of F10. The backup folder setting may not have been read yet.
        const bool noBackupDir = _backupDirectory.empty();
        if (noBackupDir) {
            _backupDirectory = showDirectory;
        }
        DoBackup(false, false, true);
        if (noBackupDir) {
            _backupDirectory = "";
        }
    };
    auto restore = [&](bool keepCurrentAsCopy) {
        runBackup();
        std::string kept;
        if (!ShowAutosave::Restore(realPath, backupPath, keepCurrentAsCopy, ShowFileGuard::Instance(), &kept)) {
            DisplayError("Unable to restore the autosave " + backupPath + " to " + realPath, this);
            return false;
        }
        if (!kept.empty()) {
            wxMessageBox(wxString::Format("The autosave was restored to %s.\n\nThe version it replaced was kept as:\n%s",
                                          name, wxString(kept)),
                         "Autosave Restored", wxOK | wxICON_INFORMATION, this);
        }
        return true;
    };

    if (check.offer == AutosaveOffer::Offer) {
        wxString msg = wxString::Format("An autosave of %s from %s has changes that were never saved.\n\n"
                                        "Current file:  %s\n"
                                        "Autosave:      %s\n\n"
                                        "Would you like to use the autosave instead?",
                                        what, whenStr, realStr, whenStr);
        if (wxMessageBox(msg, "Unsaved Changes Found", wxYES_NO | wxICON_QUESTION, this) == wxYES) {
            return restore(false);
        }
        ShowAutosave::Decline(backupPath);
        return false;
    }

    if (check.offer == AutosaveOffer::OfferConflict) {
        // The autosave keeps the version it was built on beside it, so it can
        // be merged with what someone else saved since.
        const auto kind = wxFileName(realPath).GetExt().Lower() == "json" ? ShowSaveMerge::FileKind::Presets : ShowSaveMerge::FileKind::RgbEffects;
        auto merge = ShowSaveMerge::PrepareAutosaveMerge(kind, realPath, backupPath);
        if (merge && merge->CanMerge()) {
            wxMessageDialog dlg(this,
                                wxString::Format("An autosave of %s from %s has changes that were never saved, but %s "
                                                 "was changed by someone else (or another app) since then.\n\n"
                                                 "Merge keeps their changes and the autosaved ones; Restore Anyway replaces theirs.",
                                                 what, whenStr, name),
                                "Autosave and Someone Else's Changes",
                                wxYES_NO | wxCANCEL | wxHELP | wxYES_DEFAULT | wxICON_WARNING);
            dlg.SetYesNoCancelLabels("Merge", "Save Autosave as a Copy", "Ignore");
            dlg.SetHelpLabel("Restore Anyway");
            switch (dlg.ShowModal()) {
            case wxID_YES: {
                if (merge->HasConflicts()) {
                    ShowFileMergeDialog mdlg(this, *merge);
                    if (mdlg.ShowModal() != wxID_OK || !merge->AllResolved()) {
                        return false;
                    }
                }
                runBackup();
                std::string error;
                if (merge->Write(ShowFileGuard::Instance(), &error) != ShowSaveMerge::WriteResult::Written) {
                    DisplayError("Unable to merge the autosave " + backupPath + " into " + realPath + ": " + error, this);
                    return false;
                }
                spdlog::info("Merged autosave {} into {}, which someone else changed.", backupPath, realPath);
                ShowAutosave::Remove(backupPath);
                auto report = merge->Report();
                if (report.HasSomethingToSay()) {
                    ShowShowFileSaveReport(this, report.Text());
                }
                return true;
            }
            case wxID_HELP:
                spdlog::info("Restoring autosave {} over {}, which someone else changed, at the user's request.", backupPath, realPath);
                return restore(true);
            case wxID_NO: {
                const std::string copy = ShowAutosave::SaveAsCopy(realPath, backupPath);
                if (copy.empty()) {
                    DisplayError("Unable to save the autosave " + backupPath + " as a copy", this);
                } else {
                    wxMessageBox(wxString::Format("Your autosaved changes were saved as:\n%s\n\n%s was left as it is.", wxString(copy), name),
                                 "Saved a Copy", wxOK | wxICON_INFORMATION, this);
                }
                return false;
            }
            default:
                ShowAutosave::Decline(backupPath);
                return false;
            }
        }
        wxMessageDialog dlg(this,
                            wxString::Format("An autosave of %s from %s has changes that were never saved, but %s "
                                             "was changed by someone else (or another app) since then.\n\n"
                                             "Restoring the autosave would replace their changes.",
                                             what, whenStr, name),
                            "Autosave and Someone Else's Changes",
                            wxYES_NO | wxCANCEL | wxYES_DEFAULT | wxICON_WARNING);
        dlg.SetYesNoCancelLabels("Save Autosave as a Copy", "Restore Anyway", "Ignore");
        switch (dlg.ShowModal()) {
        case wxID_YES: {
            const std::string copy = ShowAutosave::SaveAsCopy(realPath, backupPath);
            if (copy.empty()) {
                DisplayError("Unable to save the autosave " + backupPath + " as a copy", this);
            } else {
                wxMessageBox(wxString::Format("Your autosaved changes were saved as:\n%s\n\n%s was left as it is.", wxString(copy), name),
                             "Saved a Copy", wxOK | wxICON_INFORMATION, this);
            }
            return false;
        }
        case wxID_NO:
            spdlog::info("Restoring autosave {} over {}, which someone else changed, at the user's request.", backupPath, realPath);
            return restore(true);
        default:
            ShowAutosave::Decline(backupPath);
            return false;
        }
    }

    // OfferLegacy
    wxString msg = wxString::Format("An autosave of %s was found that is newer than the file.\n\n"
                                    "Current file:  %s\n"
                                    "Autosave:      %s\n\n"
                                    "It was written by an older version of xLights, so if this show folder is shared "
                                    "it may be someone else's.\n\n"
                                    "Would you like to use the autosave instead? The current file is kept as a copy.",
                                    what, realStr, whenStr);
    if (wxMessageBox(msg, "Older Autosave Found", wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION, this) == wxYES) {
        return restore(true);
    }
    ShowAutosave::Decline(backupPath);
    return false;
}

// returns true on success
bool xLightsFrame::SaveEffectsFile(bool backup)
{
    wxFileName effectsFile;
    effectsFile.AssignDir(CurrentDir);
    effectsFile.SetFullName(_(XLIGHTS_RGBEFFECTS_FILE));
    const std::string realPath = effectsFile.GetFullPath().ToStdString();

    if (backup) {
        const std::string path = ShowAutosave::PrepareLayoutAutosavePath(CurrentDir.ToStdString(), XLIGHTS_RGBEFFECTS_FILE);
        if (path.empty()) {
            spdlog::warn("Unable to save backup of RGB effects file: no autosave folder");
            return false;
        }
        std::unique_lock<std::mutex> lock(saveLock, std::try_to_lock);
        if (!lock.owns_lock())
            return false;
        if (!ShowFileGuard::WriteFileAtomically(path, BuildEffectsXml())) {
            spdlog::warn("Unable to save backup of RGB effects file");
            return false;
        }
        ShowAutosave::WriteSidecarAndBase(path, realPath, ShowFileGuard::Instance());
        UpdateLayoutSave();
        return true;
    }

    // When someone else changed the controllers file, it goes along unwritten
    // so the layout merge follows the controller renames they saved. Only
    // when there are no controller edits here: serializing the controllers
    // marks them saved. Asked before taking saveLock: the dialogs run an
    // event loop, and SaveSequence() refuses to save while that lock is taken.
    std::vector<ShowSaveMerge::FileToSave> files;
    files.push_back({ ShowSaveMerge::FileKind::RgbEffects, realPath, BuildEffectsXml(), true });
    const std::string networksPath = _outputManager.GetNetworksFilePath();
    if (!networksPath.empty() && !UnsavedNetworkChanges && !_outputManager.IsDirty() && ShowFileGuard::Instance().HasChangedOnDisk(networksPath)) {
        files.push_back({ ShowSaveMerge::FileKind::Networks, networksPath, _outputManager.SaveToString(), false });
    }
    const ShowSaveResult result = SaveShowFiles(files, nullptr);
    if (result == ShowSaveResult::LayoutHeld) {
        // The presets are a file of their own that the session doesn't hold.
        SavePresetsFile();
        return false;
    }
    if (result != ShowSaveResult::Saved) {
        return false;
    }

    ShowAutosave::RemoveIfMine(ShowAutosave::LayoutAutosavePath(CurrentDir.ToStdString(), XLIGHTS_RGBEFFECTS_FILE));
    SavePresetsFile();
    UnsavedRgbEffectsChanges = false;
    UpdateLayoutSave();
    return true;
}

void xLightsFrame::MarkPerspectivesUnsaved(const std::string& reason)
{
    const bool only = !UnsavedRgbEffectsChanges || UnsavedRgbEffectsChanges.Generation() == _perspectivesOnlyGeneration;
    UnsavedRgbEffectsChanges = { true, reason };
    if (only) {
        _perspectivesOnlyGeneration = UnsavedRgbEffectsChanges.Generation();
    }
}

static pugi::xml_node FindPerspective(pugi::xml_node list, const std::string& id, const std::string& name)
{
    pugi::xml_node found;
    if (!id.empty()) {
        found = list.find_child_by_attribute("perspective", LayoutObjectId::ATTRIBUTE, id.c_str());
    }
    return found ? found : list.find_child_by_attribute("perspective", "name", name.c_str());
}

// What the user would lose; ids and the format version do not count.
static std::string PerspectiveContent(pugi::xml_node perspective)
{
    std::string content;
    for (const char* attr : { "name", "settings", "gridSpacing", "gridSpacingDIP", "iconSize" }) {
        content += perspective.attribute(attr).as_string();
        content += '\n';
    }
    return content;
}

bool xLightsFrame::SavePerspectives(const std::string& replaceable)
{
    if (RefuseIfLayoutLocked() || RefuseIfCollabHostOnly("save perspectives")) {
        UpdateLayoutSave();
        return false;
    }

    wxFileName effectsFile;
    effectsFile.AssignDir(CurrentDir);
    effectsFile.SetFullName(_(XLIGHTS_RGBEFFECTS_FILE));
    const std::string realPath = effectsFile.GetFullPath().ToStdString();
    auto& guard = ShowFileGuard::Instance();

    const auto onDisk = guard.ReadFile(realPath);
    if (onDisk && !onDisk->second.exists) {
        // A new show, or the file was deleted: there is nothing to patch.
        return SaveEffectsFile();
    }

    StringSerializingVisitor visitor;
    SerializePerspectives(visitor);
    pugi::xml_document mine;
    pugi::xml_document doc;
    pugi::xml_node root;
    if (onDisk && mine.load_string(visitor.GetResult().c_str()) &&
        doc.load_buffer(onDisk->first.data(), onDisk->first.size(), pugi::parse_default | pugi::parse_declaration | pugi::parse_comments)) {
        root = doc.child("xrgb");
    }

    const bool changedByOthers = guard.HasChangedOnDisk(realPath);
    bool saved = false;
    std::string own;
    if (root) {
        pugi::xml_node myList = mine.document_element();
        pugi::xml_node list = root.child("perspectives");
        if (!list) {
            root.append_copy(myList);
        } else if (!changedByOthers) {
            root.insert_copy_before(myList, list);
            root.remove_child(list);
        } else if (mCurrentPerpective != nullptr) {
            // Someone else saved the layout since it was loaded here: add only
            // this perspective, so that theirs are not undone.
            const pugi::xml_node my = myList.find_child_by_attribute("perspective", "name", mCurrentPerpective->name.c_str());
            const pugi::xml_node theirs = FindPerspective(list, mCurrentPerpective->objectId, mCurrentPerpective->name);
            if (theirs) {
                const std::string content = PerspectiveContent(theirs);
                pugi::xml_document base;
                base.load_string(guard.RecordedText(realPath).value_or("").c_str());
                const pugi::xml_node before = FindPerspective(base.child("xrgb").child("perspectives"), LayoutObjectId::Read(theirs), theirs.attribute("name").as_string());
                if (content != PerspectiveContent(my) && content != replaceable && !_ownSavedPerspectives.contains(content) && (!before || content != PerspectiveContent(before))) {
                    wxMessageDialog ask(this,
                                        wxString::Format(_("Someone else saved the perspective \"%s\" in this show folder since you opened it. "
                                                           "Replace theirs with yours?\n\n"
                                                           "If you keep theirs, yours stays open here and is marked as unsaved."),
                                                         wxString(theirs.attribute("name").as_string())),
                                        _("Perspective Changed by Someone Else"), wxYES_NO | wxNO_DEFAULT | wxICON_WARNING);
                    ask.SetYesNoLabels(_("Replace"), _("Keep Theirs"));
                    if (ask.ShowModal() != wxID_YES) {
                        UpdateLayoutSave();
                        return false;
                    }
                    // The file may have changed again while the question was open.
                    return SavePerspectives(content);
                }
                list.insert_copy_before(my, theirs);
                list.remove_child(theirs);
            } else {
                list.append_copy(my);
            }
            own = PerspectiveContent(my);
        }

        std::ostringstream out;
        doc.save(out, "  ");
        std::unique_lock<std::mutex> lock(saveLock, std::try_to_lock);
        saved = lock.owns_lock() && guard.SavePatchedFile(realPath, out.str());
    }
    if (!saved) {
        DisplayError("Unable to save the perspective to " + realPath, this);
        UpdateLayoutSave();
        return false;
    }
    if (!own.empty()) {
        _ownSavedPerspectives.insert(own);
    }

    const std::string autosave = ShowAutosave::LayoutAutosavePath(CurrentDir.ToStdString(), XLIGHTS_RGBEFFECTS_FILE);
    if (!changedByOthers && UnsavedRgbEffectsChanges.Generation() == _perspectivesOnlyGeneration) {
        ShowAutosave::RemoveIfMine(autosave);
        UnsavedRgbEffectsChanges = false;
    } else if (!changedByOthers && FileExists(autosave)) {
        // The autosave of the other changes was based on the file as it was before.
        SaveEffectsFile(true);
    }
    UpdateLayoutSave();
    return true;
}

void xLightsFrame::SavePresetsFile(bool backup)
{
    wxFileName presetsFile;
    presetsFile.AssignDir(CurrentDir);
    presetsFile.SetFullName(_(XLIGHTS_PRESETS_FILE));
    const std::string realPath = presetsFile.GetFullPath().ToStdString();

    if (backup) {
        const std::string path = ShowAutosave::PrepareLayoutAutosavePath(CurrentDir.ToStdString(), XLIGHTS_PRESETS_FILE);
        if (path.empty()) {
            spdlog::warn("Unable to save backup of effect presets file: no autosave folder");
            return;
        }
        if (!_effectPresetManager.SaveJsonFile(path)) {
            spdlog::warn("Unable to save backup of effect presets file");
            return;
        }
        ShowAutosave::WriteSidecarAndBase(path, realPath, ShowFileGuard::Instance());
        return;
    }

    // Saving the layout always rewrites the presets too. With no preset
    // edits here, rewriting a file someone else changed would only undo theirs.
    if (!UnsavedPresetChanges && ShowFileGuard::Instance().HasChangedOnDisk(realPath)) {
        spdlog::info("Not rewriting {}: it was changed by someone else and there are no preset changes here to save.", realPath);
        return;
    }
    const std::string text = _effectPresetManager.SaveToText();
    if (text.empty()) {
        DisplayError("Unable to save effect presets file", this);
        return;
    }
    if (SaveShowFiles({ { ShowSaveMerge::FileKind::Presets, realPath, text, true } }, nullptr) != ShowSaveResult::Saved) {
        return;
    }
    ShowAutosave::RemoveIfMine(ShowAutosave::LayoutAutosavePath(CurrentDir.ToStdString(), XLIGHTS_PRESETS_FILE));
    UnsavedPresetChanges = false;
    UpdateLayoutSave();
}

void xLightsFrame::CreateDefaultEffectsXml(pugi::xml_document& doc)
{
    doc.reset();
    doc.append_child("xrgb");
    UnsavedRgbEffectsChanges = { true, "new layout file created" };
    UpdateLayoutSave();
}

// This ensures submodels are in the right order in the sequence elements after the user
// reorders them in the ssubmodel dialog
bool xLightsFrame::EnsureSequenceElementsAreOrderedCorrectly(const std::string ModelName, std::vector<std::string>& submodelOrder)
{
    ModelElement* elementToCheck = dynamic_cast<ModelElement*>(_sequenceElements.GetElement(ModelName));

    if (elementToCheck != nullptr) {
        // Check if they are already right and in the right order
        bool identical = true;
        if ((size_t)elementToCheck->GetSubModelCount() == submodelOrder.size()) {
            for (int i = 0; i < elementToCheck->GetSubModelCount(); i++) {
                if (elementToCheck->GetSubModel(i)->GetName() != submodelOrder[i]) {
                    identical = false;
                    break;
                }
            }
        } else {
            identical = false;
        }

        if (identical) {
            // no changes we can exit
            return false;
        }

        // Grab the existing elements
        std::list<SubModelElement*> oldList;
        for (int i = 0; i < elementToCheck->GetSubModelCount(); i++) {
            oldList.push_back(elementToCheck->GetSubModel(i));
        }

        // remove but dont delete all submodels
        elementToCheck->RemoveAllSubModels();

        // Now add them back in the right order
        for (auto msm = submodelOrder.begin(); msm != submodelOrder.end(); ++msm) {
            bool found = false;
            for (auto it = oldList.begin(); it != oldList.end(); ++it) {
                if ((*it)->GetName() == *msm) {
                    elementToCheck->AddSubModel(*it);
                    oldList.erase(it);
                    found = true;
                    break;
                }
            }

            if (!found) {
                // add the submodel as it didnt previously exist
                elementToCheck->GetSubModel(*msm, true);
            }
        }

        // delete any that are no longer there
        for (auto it = oldList.begin(); it != oldList.end(); ++it) {
            delete *it;
        }

        return true;
    }

    return false;
}

bool xLightsFrame::RenameModel(const std::string OldName, const std::string& NewName)
{
    
    bool internalsChanged = false;

    if (OldName == NewName || RefuseIfLayoutLocked()) {
        return false;
    }
    AbortRender();

    spdlog::debug("Renaming model '{}' to '{}'.", (const char*)OldName.c_str(), (const char*)NewName.c_str());

    if (std::find(OldName.begin(), OldName.end(), '/') != OldName.end()) {
        internalsChanged = AllModels.RenameSubModel(OldName, NewName);
    } else {
        internalsChanged = AllModels.Rename(OldName, NewName);
    }

    RenameModelInViews(OldName, NewName);
    _sequenceElements.RenameModelInViews(OldName, NewName);
    displayElementsPanel->UpdateModelsForSelectedView();

    UnsavedRgbEffectsChanges = true;
    UpdateLayoutSave();
    return internalsChanged;
}

// The model has the new names already.
void xLightsFrame::RenameSubModels(const std::string& model, const ModelEditors::SubModelNameChanges& changes)
{
    if (changes.renamed.empty() || RefuseIfLayoutLocked()) {
        return;
    }
    AbortRender();

    AllModels.RenameSubModels(model, changes);
    _sequenceViewManager.SubModelsRenamed(changes.FullNames(model));
    displayElementsPanel->UpdateModelsForSelectedView();
    ClearEffectSelectionIfRemoved();
    ReloadSelectedEffectPanels(); // or a selected Duplicate effect gets its old source back with the next edit

    UnsavedRgbEffectsChanges = true;
    UpdateLayoutSave();
}

void xLightsFrame::RenameModelInViews(const std::string old_name, const std::string& new_name)
{
	_sequenceViewManager.RenameModel(old_name, new_name);
}

void xLightsFrame::SetChoicebook(wxChoicebook* cb, const wxString& PageName)
{
    if (cb->GetChoiceCtrl()->GetStringSelection() == PageName)
        return; // no need to change

    RenderableEffect* reff = effectManager.GetEffect(PageName.ToStdString());
    if (reff != nullptr) {
        for (size_t i = 0; i < cb->GetPageCount(); i++) {
            if (cb->GetPageText(i) == reff->ToolTip()) {
                cb->ChangeSelection(i);
                return;
            }
        }
    }
}

bool xLightsFrame::RenameObject(const std::string OldName, const std::string& NewName)
{
    
    bool internalsChanged = false;

    if (OldName == NewName) {
        return false;
    }

    spdlog::debug("Renaming object '{}' to '{}'.", (const char*)OldName.c_str(), (const char*)NewName.c_str());

    Element* elem_to_rename = _sequenceElements.GetElement(OldName);
    if (elem_to_rename != nullptr) {
        elem_to_rename->SetName(NewName);
    }

    internalsChanged = AllObjects.Rename(OldName, NewName);

    UnsavedRgbEffectsChanges = true;
    UpdateLayoutSave();
    return internalsChanged;
}

void xLightsFrame::OnBitmapButtonSaveSeqClick(wxCommandEvent& event)
{
    SaveCurrentTab();
}

static std::string chooseNewName(xLightsFrame* parent, std::vector<std::string>& names,
                                 const std::string& msg, const std::string curval)
{
    wxTextEntryDialog dialog(parent, _("Enter new name"), msg, curval);
    int DlgResult;
    do {
        DlgResult = dialog.ShowModal();
        if (DlgResult == wxID_OK) {
            // validate inputs
            std::string NewName = dialog.GetValue().Trim(true).Trim(false);
            if (std::find(names.begin(), names.end(), NewName) == names.end()) {
                return NewName;
            }
        }
    } while (DlgResult == wxID_OK);
    return curval;
}

static void AddModelsToPreview(ModelGroup* grp, std::vector<Model*>& PreviewModels)
{
    for (auto it2 = grp->Models().begin(); it2 != grp->Models().end(); ++it2) {
        Model* model = dynamic_cast<Model*>(*it2);
        ModelGroup* g2 = dynamic_cast<ModelGroup*>(*it2);
        SubModel* sm = dynamic_cast<SubModel*>(*it2);

        if (sm != nullptr) {
            model = sm->GetParent();
        }
        if (g2 != nullptr) {
            AddModelsToPreview(g2, PreviewModels);
        } else if (model != nullptr) {
            if (std::find(PreviewModels.begin(), PreviewModels.end(), model) == PreviewModels.end()) {
                PreviewModels.push_back(model);
            }
        }
    }
}

void xLightsFrame::LoadModels(pugi::xml_node modelsNode,
                              pugi::xml_node modelGroupsNode,
                              pugi::xml_node viewObjectsNode)
{
    auto logger_work = spdlog::get("work");
    logger_work->debug("        LoadModels.");

    playModel = nullptr;
    PreviewModels.clear();
    {
        FileUtils::BulkLookupScope bulkLookup;
        AllModels.LoadModels(modelsNode,
            modelPreview->GetVirtualCanvasWidth(),
            modelPreview->GetVirtualCanvasHeight());

        AllObjects.LoadViewObjects(viewObjectsNode);
    }

    std::vector<std::string> current;
    for (const auto& it : AllModels) {
        current.push_back(it.first);
    }
    for (pugi::xml_node e = modelGroupsNode.first_child(); e; e = e.next_sibling()) {
        if (std::string_view(e.name()) == "modelGroup") {
            wxString nameStr = e.attribute("name").as_string();
            std::string name = nameStr.Trim(true).Trim(false).ToStdString();
            current.push_back(name);
        }
    }
    {
        pugi::xml_node e = modelGroupsNode.first_child();
        while (e) {
            pugi::xml_node nextE = e.next_sibling();
            if (std::string_view(e.name()) == "modelGroup") {
                wxString nameStr = e.attribute("name").as_string();
                std::string name = nameStr.Trim(true).Trim(false).ToStdString();
                Model* model = AllModels[name];
                if (model != nullptr) {
                    wxArrayString choices;
                    choices.push_back("Rename Model");
                    choices.push_back("Delete Model");
                    choices.push_back("Rename Group");
                    choices.push_back("Delete Group");

                    wxString msg = "A model of name \'" + name + "\' already exists.  What action should we take?";
                    wxSingleChoiceDialog dlg(this, msg, "Model/Group Name Conflict", choices, (void**)nullptr,
                        wxDEFAULT_DIALOG_STYLE | wxOK | wxCENTRE | wxRESIZE_BORDER, wxDefaultPosition);
                    bool done = false;
                    do {
                        dlg.ShowModal();
                        int sel = dlg.GetSelection();
                        switch (sel) {
                        case 0:
                        case 1:
                            for (pugi::xml_node e2 = modelsNode.first_child(); e2; e2 = e2.next_sibling()) {
                                if (std::string_view(e2.name()) == "model") {
                                    wxString mnameStr = e2.attribute("name").as_string();
                                    std::string mname = mnameStr.Trim(true).Trim(false).ToStdString();
                                    if (mname == name) {
                                        UnsavedRgbEffectsChanges = true;
                                        if (sel == 1) {
                                            modelsNode.remove_child(e2);
                                            done = true;
                                        }
                                        else {
                                            //rename
                                            std::string newName = chooseNewName(this, current, "Rename Model", mname);
                                            if (newName != mname) {
                                                current.push_back(newName);
                                                e2.remove_attribute("name");
                                                e2.append_attribute("name") = newName;
                                                done = true;
                                            }
                                        }
                                        AllModels.LoadModels(modelsNode,
                                            modelPreview->GetVirtualCanvasWidth(),
                                            modelPreview->GetVirtualCanvasHeight());
                                        break; // node may have been removed; stop iterating
                                    }
                                }
                            }
                            break;
                        case 2: {
                            std::string newName = chooseNewName(this, current, "Rename Model Group", name);
                            if (newName != name) {
                                current.push_back(newName);
                                e.remove_attribute("name");
                                e.append_attribute("name") = newName;
                                done = true;
                            }
                        }
                              break;
                        case 3:
                            modelGroupsNode.remove_child(e);
                            nextE = modelGroupsNode.first_child(); // restart from beginning
                            UnsavedRgbEffectsChanges = true;
                            done = true;
                            break;
                        default:
                            break;
                        }
                    } while (!done);
                }
            }
            e = nextE;
        }
    }
    ReportLoadStatus(_("Loading model groups..."), 70);
    AllModels.LoadGroups(modelGroupsNode,
        modelPreview->GetVirtualCanvasWidth(),
        modelPreview->GetVirtualCanvasHeight());

    // Load Model Sets (translation-only links between models). Lives in a
    // <modelSets> sibling element under <xrgb>. See ModelSetManager.h.
    pugi::xml_node modelSetsNode = modelGroupsNode.parent().child(XmlNodeKeys::ModelSetsNodeName);
    AllModels.GetSetManager().Load(modelSetsNode);

    // Add all models to default House Preview that are set to Default or All Previews
    for (const auto& it : AllModels) {
        Model* model = it.second;
        if (model->GetDisplayAs() != DisplayAsType::ModelGroup) {
            if (model->GetLayoutGroup() == "Default" || model->GetLayoutGroup() == "All Previews") {
                PreviewModels.push_back(model);
            }
        }
    }

    // Now add all models to default House Preview that are in groups set to Default or All Previews
    for (const auto& it : AllModels) {
        Model* model = it.second;
        if (model->GetDisplayAs() == DisplayAsType::ModelGroup) {
            ModelGroup* grp = (ModelGroup*)model;
            if (model->GetLayoutGroup() == "All Previews" || model->GetLayoutGroup() == "Default") {
                AddModelsToPreview(grp, PreviewModels);
            }
        }
    }
    PreviewModelsGeneration = AllModels.GetModelGeneration();

    ReportLoadStatus(_("Building the model list..."), 80);
    layoutPanel->UpdateModelList(true);
    displayElementsPanel->UpdateModelsForSelectedView();


    UpdateLayoutSave();
}


void xLightsFrame::UpdateModelsList(bool updateLayoutLists)
{
    auto logger_work = spdlog::get("work");
    logger_work->debug("        UpdateModelsList.");

    if (modelPreview == nullptr) return; // this happens when xlights is first loaded

    //abort any render as it will crash if the model changes
    AbortRender();

    playModel = nullptr;
    PreviewModels.clear();
    UnselectEffect();
    modelsChangeCount++;

    // Refresh model group pointer vectors before accessing them. Submodel add/remove operations
    // (e.g. SubModelsDialog Join) delete and recreate SubModel objects without going through
    // RecalcStartChannels, leaving group models vectors with dangling pointers.
    AllModels.ResetModelGroups();

    // Add all models to default House Preview that are set to Default or All Previews
    for (const auto& it : AllModels) {
        Model* model = it.second;
        if (model->GetDisplayAs() != DisplayAsType::ModelGroup) {
            if (model->GetLayoutGroup() == "Default" || model->GetLayoutGroup() == "All Previews") {
                PreviewModels.push_back(model);
            }
        }
    }

    // Now add all models to default House Preview that are in groups set to Default or All Previews
    for (const auto& it : AllModels) {
        Model* model = it.second;
        if (model->GetDisplayAs() == DisplayAsType::ModelGroup) {
            ModelGroup* grp = (ModelGroup*)model;
            if (model->GetLayoutGroup() == "All Previews" || model->GetLayoutGroup() == "Default") {
                AddModelsToPreview(grp, PreviewModels);
            }
        }
    }
    PreviewModelsGeneration = AllModels.GetModelGeneration();

    if (updateLayoutLists) {
        layoutPanel->UpdateModelList(true);
    } else {
        layoutPanel->UnSelectAllModels(false); // while a custom preview still has the models that are leaving it
        std::vector<Model*> models;
        layoutPanel->UpdatePreviewModels(models);
        PreviewModels = models;
    }
    displayElementsPanel->UpdateModelsForSelectedView();

    UpdateLayoutSave();
}

static const std::string FSEQ_ONLY_REASON = "Only FSEQ data was found, there is no sequence to check.";

std::string xLightsFrame::OpenAndCheckSequence(const std::string& origFilename, std::string* why)
{
    

    std::string file;

    if (origFilename != "") {

        EnableSequenceControls(false);

        wxString seq = origFilename;

        printf("Processing file %s\n", (const char*)seq.c_str());
        spdlog::debug("Batch Check sequence processing file {}\n", (const char*)seq.c_str());
        if (!OpenSequence(seq, nullptr, "", false, why) || CurrentSeqXmlFile == nullptr) {
            // Don't check (or close) whatever the failed open left open instead.
            CloseHalfOpenedSequence();
            _checkSequenceMode = false;
            EnableSequenceControls(true);
            return file;
        }
        if (!CurrentSeqXmlFile->GetSequenceLoaded()) {
            // An .fseq with no sequence beside it opens, but on an empty stand-in.
            if (why != nullptr) {
                *why = FSEQ_ONLY_REASON;
            }
            CloseHalfOpenedSequence();
            _checkSequenceMode = false;
            EnableSequenceControls(true);
            return file;
        }
        EnableSequenceControls(false);

        // if the fseq directory is not the show directory then ensure the fseq folder is set right
        if (fseqDirectory != showDirectory) {
            if (!ObtainAccessToURL(fseqDirectory)) {
                // The check doesn't need the FSEQ folder; don't hold an automation request on a box.
                if (why != nullptr) {
                    spdlog::warn("Check Sequence: could not obtain read/write access to FSEQ directory {}.", fseqDirectory);
                } else {
                    wxMessageBox("Could not obtain read/write access to FSEQ directory " + fseqDirectory + ". " + "Try re-selecting the FSEQ directory in Preferences.", "Error",
                                 wxOK | wxICON_ERROR);
                }
            }
            wxFileName fn(xlightsFilename);
            fn.SetPath(fseqDirectory);
            xlightsFilename = fn.GetFullPath();
        }

        SetStatusText(_("Checking sequence ") + xlightsFilename + _("."));

        file = CheckSequence(false, true, why);

        EnableSequenceControls(true);
        spdlog::debug("Check sequence done.");
        // Still in check mode: opening can mark the sequence changed, and the
        // close would ask about that.
        CloseSequence();
        _checkSequenceMode = false;
    }

    return file;
}

void xLightsFrame::OpenAndCheckSequence(const wxArrayString& origFilenames, bool exitOnDone)
{
    if (IsSequenceBusy()) {
        spdlog::info("Batch check sequence deferred: {} is in progress.", SequenceBusyReason());
        RunWhenSequenceNotBusy([this, origFilenames, exitOnDone]() {
            OpenAndCheckSequence(origFilenames, exitOnDone);
        });
        return;
    }

    if (origFilenames.IsEmpty()) {
        _checkSequenceMode = false;
        EnableSequenceControls(true);
        spdlog::debug("Batch check sequence done.");
        printf("Done All Files\n");
        if (exitOnDone) {
            Destroy();
        }
        else {
            CloseSequence();
        }
        return;
    }

    if (wxGetKeyState(WXK_ESCAPE)) {
        spdlog::debug("Batch check sequence cancelled.");
        _checkSequenceMode = false;
        EnableSequenceControls(true);
        printf("Batch check sequence cancelled.\n");

        auto* config = GetXLightsConfig();
        if (config != nullptr) {
            auto selectGridIcon = config->ReadBool("BatchRendererGridIconBackgrounds", false);
            if (selectGridIcon) {
                SetGridIconBackgrounds(selectGridIcon);
            }
            auto selectGroupEffect = config->ReadBool("BatchRendererGroupEffectBackgrounds", false);
            if (selectGroupEffect) {
                SetShowGroupEffectIndicator(selectGroupEffect);
            }
        }

        if (exitOnDone) {
            xLightsApp::exitCode = 1;
            Destroy();
        }
        else {
            CloseSequence();
            SetStatusText(_("Batch Check Sequence Cancelled."));
        }
        return;
    }

    EnableSequenceControls(false);

    wxArrayString fileNames = origFilenames;
    wxString seq = fileNames[0];
    fileNames.RemoveAt(0);

    printf("Processing file %s\n", (const char*)seq.c_str());
    spdlog::debug("Batch Check sequence processing file {}\n", (const char*)seq.c_str());
    auto notChecked = [&](const std::string& reason) {
        spdlog::error("Batch check sequence: {} was not checked. {}", seq.ToStdString(), reason);
        printf("Not checked %s: %s\n", (const char*)seq.c_str(), reason.c_str());
        if (exitOnDone) {
            xLightsApp::exitCode = 1;
        }
    };
    std::string why;
    const bool opened = OpenSequence(seq, nullptr, "", false, &why) && CurrentSeqXmlFile != nullptr;
    if (!opened || !CurrentSeqXmlFile->GetSequenceLoaded()) {
        // A failed open can leave nothing open, the previous sequence (a close that was
        // refused) or an empty stand-in; an .fseq with no sequence beside it opens on an
        // empty stand-in too. Checking any of those would report on the wrong sequence,
        // so say why and carry on with the rest.
        notChecked(opened ? FSEQ_ONLY_REASON : (why.empty() ? std::string("could not be opened") : why));
        CloseHalfOpenedSequence();
        CallAfter(&xLightsFrame::OpenAndCheckSequence, fileNames, exitOnDone);
        return;
    }
    EnableSequenceControls(false);

    // if the fseq directory is not the show directory then ensure the fseq folder is set right
    if (fseqDirectory != showDirectory) {
        if (!ObtainAccessToURL(fseqDirectory)) {
            // The check doesn't need the FSEQ folder; don't hold the batch on a box.
            spdlog::warn("Check Sequence: could not obtain read/write access to FSEQ directory {}.", fseqDirectory);
        }
        wxFileName fn(xlightsFilename);
        fn.SetPath(fseqDirectory);
        xlightsFilename = fn.GetFullPath();
    }

    SetStatusText(_("Checking sequence ") + xlightsFilename + _("."));

    CheckSequence(true, true, &why);
    if (!why.empty()) {
        notChecked(why);
    }
    CallAfter(&xLightsFrame::OpenAndCheckSequence, fileNames, exitOnDone);
}

void xLightsFrame::OpenRenderAndSaveSequencesF(const wxArrayString& origFileNames, int flags)
{
    if (!_commandLineFseqDir.empty()) {
        // -r --outputdir override. The show (and its configured fseqDir) has
        // loaded by the time this deferred render runs, so apply it here rather
        // than in OnInit where the show load would clobber it. Set the member
        // directly (not SetFseqDirectory) so it isn't persisted to the show.
        fseqDirectory = _commandLineFseqDir;
    }
    OpenRenderAndSaveSequences(origFileNames, flags & RENDER_EXIT_ON_DONE, flags & RENDER_ALREADY_RETRIED);
}

void xLightsFrame::OpenRenderAndSaveSequences(const wxArrayString &origFilenames, bool exitOnDone, bool alreadyRetried) {
    if (IsSequenceBusy()) {
        // Queued (CallAfter) work can be dispatched inside a modal loop that is
        // working on the open sequence; run the batch once that finishes.
        spdlog::info("Batch render deferred: {} is in progress.", SequenceBusyReason());
        RunWhenSequenceNotBusy([this, origFilenames, exitOnDone, alreadyRetried]() {
            OpenRenderAndSaveSequences(origFilenames, exitOnDone, alreadyRetried);
        });
        return;
    }

    if (origFilenames.IsEmpty()) {
        _lowDefinitionRender = _saveLowDefinitionRender;
        _renderMode = false;
        _batchRenderValidateAssets = true;
        EnableSequenceControls(true);
        spdlog::debug("Batch render done.");
        _batchRenderShowProgress = false;
        if (_batchRenderStarted) {
            FinishBatchRenderDialog(_batchRenderStopRequested);
            spdlog::info("Batch render total time: {:.3f} seconds.", _batchRenderStopWatch.Time() / 1000.0);
            _batchRenderStarted = false;
        }
        printf("Done All Files\n");
        if (exitOnDone && !_batchRenderFailures.empty()) {
            xLightsApp::exitCode = 1;
        }
        wxBell();

        auto* config = GetXLightsConfig();
        if (config != nullptr) {
            auto selectGridIcon = config->ReadBool("BatchRendererGridIconBackgrounds", false);
            if (selectGridIcon) {
                SetGridIconBackgrounds(selectGridIcon);
            }
            auto selectGroupEffect = config->ReadBool("BatchRendererGroupEffectBackgrounds", false);
            if (selectGroupEffect) {
                SetShowGroupEffectIndicator(selectGroupEffect);
            }
        }

        if (exitOnDone) {
            Destroy();
        } else {
            CloseSequence();
            SetStatusText(_("Batch Render Done."));
        }
        return;
    }

    if (wxGetKeyState(WXK_ESCAPE) || _batchRenderStopRequested)
    {
        spdlog::debug("Batch render cancelled.");
        _lowDefinitionRender = _saveLowDefinitionRender;
        _renderMode = false;
        _batchRenderValidateAssets = true;
        EnableSequenceControls(true);
        if (_batchRenderStarted) {
            FinishBatchRenderDialog(true);
            spdlog::info("Batch render total time: {:.3f} seconds (cancelled).", _batchRenderStopWatch.Time() / 1000.0);
            _batchRenderStarted = false;
        }
        printf("Batch render cancelled.\n");

        auto* config = GetXLightsConfig();
        if (config != nullptr) {
            auto selectGridIcon = config->ReadBool("BatchRendererGridIconBackgrounds", false);
            if (selectGridIcon) {
                SetGridIconBackgrounds(selectGridIcon);
            }
            auto selectGroupEffect = config->ReadBool("BatchRendererGroupEffectBackgrounds", false);
            if (selectGroupEffect) {
                SetShowGroupEffectIndicator(selectGroupEffect);
            }
        }

        if (exitOnDone) {
            Destroy();
        }
        else {
            CloseSequence();
            SetStatusText(_("Batch Render Cancelled."));
        }
        return;
    }

    EnableSequenceControls(false);

    if (!_batchRenderStarted) {
        _batchRenderStarted = true;
        _batchRenderFailures.clear();
        _batchRenderIncomplete.clear();
        _batchRenderStopWatch.Start();
        _batchRenderStopRequested = false;
        if (_batchRenderDialog != nullptr) {
            _batchRenderDialog->Destroy();
            _batchRenderDialog = nullptr;
        }
        const bool showProgress = _batchRenderShowProgress && !exitOnDone;
        _batchRenderShowProgress = false;
        if (showProgress) {
            _batchRenderDialog = new BatchRenderProgressDialog(
                this, origFilenames, showDirectory,
                [this]() {
                    // Don't wait for the abort here; the render-done callback sees the flag and moves on.
                    _batchRenderStopRequested = true;
                    _renderEngine->SignalAbort();
                },
                [this]() { return ProgressBar != nullptr ? ProgressBar->GetValue() : 0; },
                [this]() { _batchRenderDialog = nullptr; });
            _batchRenderDialog->Show();
        }
    }

    wxArrayString fileNames = origFilenames;
    wxString seq = fileNames[0];
    wxStopWatch sw; // start a stopwatch timer

    auto b = _renderMode;
    _renderMode = false;

    wxString seqDisplay = seq;
    if ((seq.length() > 100) && seq.StartsWith(showDirectory)) {
        seqDisplay.Replace(showDirectory, "[Show Folder]", false);
    }

    if (fileNames.size() == 1) {
        SetStatusText("Batch Rendering " + seqDisplay + ". Last sequence.");
    } else {
        SetStatusText("Batch Rendering " + seqDisplay + ". " + wxString::Format("%d", (int)fileNames.size() - 1) + " sequences left to render.");
    }
    _renderMode = b;

    printf("Processing file %s\n", (const char *)seq.c_str());
    spdlog::info("=== Batch Render [{} remaining] HWAccel={} GPU={} File: {}",
             fileNames.size(), _hwVideoAccleration ? "ON" : "OFF", UseGPURendering() ? "ON" : "OFF", seq.ToStdString());
    LogMemoryUsage("batch-render sequence start: " + seq.ToStdString());
    if (_batchRenderDialog != nullptr) {
        // Still holds the previous sequence's 100, which the window would show while this one loads.
        ProgressBar->SetValue(0);
        _batchRenderDialog->SetRendering(seq);
    }
    std::string openFailure;
    const bool opened = OpenSequence(seq, nullptr, "", true, &openFailure);

    // A failed open can leave nothing open, the previous sequence (a close that
    // was refused) or an empty stand-in for a sequence whose XML did not load.
    // Rendering any of those would write the wrong fseq, so skip this entry and
    // carry on with the batch.
    if (!opened || CurrentSeqXmlFile == nullptr) {
        spdlog::error("Batch render: {} could not be opened - skipping. {}", seq.ToStdString(), openFailure);
        _batchRenderFailures.push_back(wxFileName(seq).GetFullName().ToStdString() + ": " + (openFailure.empty() ? std::string("could not be opened") : openFailure));
        if (_batchRenderDialog != nullptr) {
            _batchRenderDialog->SetResult(seq, BatchRenderProgressDialog::Result::Failed, _("could not be opened"));
        }
        // The end of the batch closes with render mode off, which would ask to save the stand-in.
        CloseHalfOpenedSequence();
        AdvanceBatchRender(fileNames, exitOnDone);
        return;
    }

    // A Stop clicked while the previous sequence was saving may only be handled once this one is open.
    if (_batchRenderStopRequested) {
        spdlog::info("Batch render stopped by the user before {} was rendered.", seq.ToStdString());
        SkipStoppedBatchSequence(fileNames, exitOnDone);
        return;
    }

    if (const std::string problem = RenderProblem(); !problem.empty()) {
        spdlog::error("Batch render: {} was not rendered - skipping. {}", seq.ToStdString(), problem);
        SetStatusTextWarning(seq + ": " + problem);
        _batchRenderFailures.push_back(wxFileName(seq).GetFullName().ToStdString() + ": " + problem);
        if (_batchRenderDialog != nullptr) {
            _batchRenderDialog->SetResult(seq, BatchRenderProgressDialog::Result::Failed, wxString::FromUTF8(problem));
        }
        // As in SkipStoppedBatchSequence: don't let CloseSequence offer to save it.
        mSavedChangeCount = _sequenceElements.GetChangeCount();
        mLastAutosaveCount = mSavedChangeCount;
        AdvanceBatchRender(fileNames, exitOnDone);
        return;
    }

    EnableSequenceControls(false);

    // if the fseq directory is not the show directory then ensure the fseq folder is set right
    if (fseqDirectory != showDirectory) {
        if (!ObtainAccessToURL(fseqDirectory)) {
            wxMessageBox("Could not obtain read/write access to FSEQ directory " + fseqDirectory + ". "
                         + "Try re-selecting the FSEQ directory in Preferences.", "Error",
                         wxOK | wxICON_ERROR);
        }
        wxFileName fn(xlightsFilename);
        fn.SetPath(fseqDirectory);
        xlightsFilename = fn.GetFullPath();
    }

    SetStatusText(_("Saving ") + xlightsFilename + _(" ... Rendering."));
    ProgressBar->Show();
    GaugeSizer->Layout();
    spdlog::info("Rendering on save.");
    const bool clear = RenderIseqData(true, nullptr); // render ISEQ layers below the Nutcracker layer
    spdlog::info("   iseq below effects done.");
    ProgressBar->SetValue(10);
    RenderGridToSeqData(clear, [this, sw, fileNames, exitOnDone, alreadyRetried] (bool aborted) {
        const bool retry = aborted && !alreadyRetried;
        const bool editsRendered = retry || (aborted && _lastBatchStopped) || _wholeRenderPending || WaitForRenderedEdits(60000);

        spdlog::info("   Effects done.");
        ProgressBar->SetValue(90);
        RenderIseqData(false, nullptr);  // render ISEQ layers above the Nutcracker layer
        spdlog::info("   iseq above effects done. Render complete.");
        ProgressBar->SetValue(100);
        ProgressBar->Hide();
        _appProgress->SetValue(0);
        _appProgress->Reset();
        GaugeSizer->Layout();

        // A Stop that lands after the render already finished keeps the complete render;
        // the next pass through the loop ends the batch.
        if (_batchRenderStopRequested && aborted) {
            spdlog::info("Batch render stopped by the user; {} was not saved.", xlightsFilename.ToStdString());
            SkipStoppedBatchSequence(fileNames, exitOnDone);
            return;
        }

        if (!aborted || alreadyRetried) {
            _fseqProblem.clear();
            bool written = false;
            if (_wholeRenderPending || KeepSavedRender()) {
                _fseqProblem = _framesIncomplete ? "The render did not finish, so the FSEQ file was not written."
                                                 : "The FSEQ file was not written. " + DataLayerProblem();
            } else if (!editsRendered) {
                _fseqProblem = "The FSEQ file was not written, because the last edits are still rendering.";
            } else {
                spdlog::info("Saving fseq file.");
                LogMemoryUsage("batch-render fseq save: " + xlightsFilename.ToStdString());
                SetStatusText(_("Saving ") + xlightsFilename + _(" ... Writing fseq."));
                written = WriteSavedRender();
            }
            if (!written) {
                spdlog::error("Batch render: {}: {}", xlightsFilename.utf8_string(), _fseqProblem);
                SetStatusTextWarning(fileNames[0] + ": " + _fseqProblem);
                _batchRenderFailures.push_back(wxFileName(fileNames[0]).GetFullName().ToStdString() + ": " + _fseqProblem);
                if (_batchRenderDialog != nullptr) {
                    _batchRenderDialog->SetResult(fileNames[0], BatchRenderProgressDialog::Result::Failed, wxString::FromUTF8(_fseqProblem));
                }
                // As in SkipStoppedBatchSequence: don't let CloseSequence offer to save it.
                mSavedChangeCount = _sequenceElements.GetChangeCount();
                mLastAutosaveCount = mSavedChangeCount;
                AdvanceBatchRender(fileNames, exitOnDone);
                return;
            }
            spdlog::info("fseq file done.");
            if (aborted || !_fseqProblem.empty()) {
                _batchRenderIncomplete.push_back({ wxFileName(fileNames[0]).GetFullName().ToStdString(), RowsLeftOutOfRender(),
                                                   _fseqProblem.empty() ? "Some models may be dark or out of date. Render the sequence again." : _fseqProblem });
            }
            if (_batchRenderDialog != nullptr) {
                _batchRenderDialog->SetResult(fileNames[0], BatchRenderProgressDialog::Result::Rendered,
                                              aborted ? _("aborted twice, may be incomplete") : wxString::FromUTF8(_fseqProblem));
            }
            DisplayXlightsFilename(xlightsFilename);
            float elapsedTime = sw.Time() / 1000.0; // now stop stopwatch timer and get elapsed time. change into seconds from ms
            wxString displayBuff = wxString::Format(_("%s     Updated in %7.3f seconds"), xlightsFilename, elapsedTime);
            spdlog::info("{}", displayBuff.utf8_string());
            CallAfter(&xLightsFrame::SetStatusText, displayBuff, 0);
            mSavedChangeCount = _sequenceElements.GetChangeCount();
            mLastAutosaveCount = mSavedChangeCount;

            AdvanceBatchRender(fileNames, exitOnDone);
        } else {
            spdlog::info("Render was aborted, retrying.");
            CallAfter(&xLightsFrame::OpenRenderAndSaveSequencesF, fileNames, (exitOnDone ? RENDER_EXIT_ON_DONE : 0) | RENDER_ALREADY_RETRIED);
        }
    } );
}

void xLightsFrame::AdvanceBatchRender(const wxArrayString& fileNames, bool exitOnDone)
{
    auto nFileNames = fileNames;
    nFileNames.RemoveAt(0);
    CallAfter(&xLightsFrame::OpenRenderAndSaveSequencesF, nFileNames, (exitOnDone ? RENDER_EXIT_ON_DONE : 0));
}

void xLightsFrame::SkipStoppedBatchSequence(const wxArrayString& fileNames, bool exitOnDone)
{
    if (_batchRenderDialog != nullptr) {
        _batchRenderDialog->SetResult(fileNames[0], BatchRenderProgressDialog::Result::Stopped);
    }
    // Missing models were dropped while opening; without this CloseSequence would offer to save that.
    mSavedChangeCount = _sequenceElements.GetChangeCount();
    mLastAutosaveCount = mSavedChangeCount;
    AdvanceBatchRender(fileNames, exitOnDone);
}

void xLightsFrame::FinishBatchRenderDialog(bool stopped)
{
    _batchRenderStopRequested = false;
    if (_batchRenderDialog != nullptr) {
        _batchRenderDialog->Finished(stopped);
        _batchRenderDialog->Show();
        _batchRenderDialog->Raise();
    }
}

std::unique_lock<std::mutex> xLightsFrame::LockForSave()
{
    std::unique_lock<std::mutex> lock(saveLock, std::try_to_lock);
    if (!lock.owns_lock()) {
        spdlog::warn("Not saving: another save is still running.");
        SetStatusTextWarning(_("Not saved, because another save is still running. Try again when it is done."));
    }
    return lock;
}

bool xLightsFrame::SaveSequence()
{
    std::unique_lock<std::mutex> lock = LockForSave();
    if (!lock) {
        return false;
    }
    // This save can handle events, in its dialogs and while a render stops: nothing may close the sequence then.
    SequenceBusyScope busy(this, "Save Sequence");
    // A collaboration client's copy of the session sequence lives in a
    // temporary folder; saving it means saving a copy somewhere chosen.
    if (_collab && _collab->IsClientDocument()) {
        if (IsNonInteractiveSave()) {
            // Save As is a dialog; a script or batch save must not wait on one.
            spdlog::error("Not saving: {}", SequenceSaveRefusal(CurrentSeqXmlFile != nullptr ? wxString::FromUTF8(CurrentSeqXmlFile->GetFullPath()) : wxString()));
            return false;
        }
        lock.unlock();
        return SaveAsSequence();
    }
    LogMemoryUsage("SaveSequence start: " + xlightsFilename.ToStdString());

    wxString currentPath;
    if (!xlightsFilename.IsEmpty() && CurrentSeqXmlFile != nullptr) {
        currentPath = CurrentSeqXmlFile->GetFullPath();
    }
    if (std::string refusal = SequenceSaveRefusal(currentPath); !refusal.empty()) {
        if (!currentPath.IsEmpty() && !IsSequenceInShowDir(currentPath)) {
            refusal += "\n\nPlease use Save As to save this sequence inside the show directory.";
        }
        DisplayError(refusal, this);
        return false;
    }

    if (!xlightsFilename.IsEmpty() && CurrentSeqXmlFile != nullptr) {
        const std::string seqPath = CurrentSeqXmlFile->GetFullPath();
        if (ShowFileGuard::Instance().HasChangedOnDisk(seqPath)) {
            if (IsNonInteractiveSave()) {
                spdlog::warn("{} was changed by someone else since it was opened here; a batch, command line or automation save does not overwrite it.", seqPath);
                return false;
            }
            wxMessageDialog dlg(this,
                                wxFileName(seqPath).GetFullName() + " was changed by someone else (or another app) since you opened it.\n\n"
                                                                    "Saving now would overwrite their changes.",
                                "Sequence Changed by Someone Else",
                                wxYES_NO | wxCANCEL | wxCANCEL_DEFAULT | wxICON_WARNING);
            dlg.SetYesNoCancelLabels("Overwrite", "Save As...", "Cancel");
            const int choice = dlg.ShowModal();
            if (choice == wxID_NO) {
                lock.unlock();
                return SaveAsSequence();
            }
            if (choice != wxID_YES) {
                spdlog::info("Save of {} cancelled: the file was changed by someone else.", seqPath);
                return false;
            }
            spdlog::info("Overwriting {}, which was changed by someone else, at the user's request.", seqPath);
        }
    }

    wxCommandEvent playEvent(EVT_STOP_SEQUENCE);
    wxPostEvent(this, playEvent);

    _fseqProblem.clear();
    _fseqProblemShown = false;

    if (xlightsFilename.IsEmpty()) {
        wxString NewFilename;

        wxString startname;
        if (!CurrentSeqXmlFile->GetMediaFile().empty()) {
            startname = wxFileName(CurrentSeqXmlFile->GetMediaFile()).GetName();
        }

        wxFileDialog fd(this,
                        "Choose filename to Save Sequence:",
                        CurrentDir,
                        startname,
                        strSequenceSaveAsFileTypes,
                        wxFD_SAVE | wxFD_OVERWRITE_PROMPT);

        bool ok;
        do {
            if (fd.ShowModal() != wxID_OK) {
                return false;
            }
            // validate inputs
            NewFilename=fd.GetPath();
            NewFilename.Trim();
            ok=true;
            if (NewFilename.IsEmpty()) {
                ok=false;
                DisplayError("File name cannot be empty", this);
            }
            if (ok) {
                if (!IsSequenceInShowDir(NewFilename)) {
                    ok = false;
                    wxFileName fnDir(CurrentDir, "");
                    fnDir.Normalize(wxPATH_NORM_DOTS | wxPATH_NORM_TILDE | wxPATH_NORM_ABSOLUTE | wxPATH_NORM_LONG | wxPATH_NORM_SHORTCUT);
                    wxString showPath = fnDir.GetPath(wxPATH_GET_VOLUME | wxPATH_GET_SEPARATOR);
                    DisplayError("Sequence files must be saved within the current show directory:\n" + showPath +
                                 "\n\nPlease choose a location inside the show directory.", this);
                    fd.SetDirectory(CurrentDir);
                }
            }
        }
        while (!ok);
        wxFileName xmlFileName(NewFilename);//set XML Path based on user input
        _renderCache.SetSequence(renderCacheDirectory, xmlFileName.GetName());
        xmlFileName.SetExt("xsq");
        CurrentSeqXmlFile->SetFullPath(ToStdString(xmlFileName.GetFullPath()));
        _savedRenderHasOldName = true; // an fseq that is already there is not from this sequence

        AddToMRU(xmlFileName.GetFullPath());
        UpdateRecentFilesList(false);

        wxFileName fseqFileName(NewFilename);//create FSEQ file name in seq folder
        fseqFileName.SetExt("fseq");
        DisplayXlightsFilename(fseqFileName.GetFullPath());
    }

    // if the fseq directory is not the show directory then ensure the fseq folder is set right
	// Only Change FSEQ save folder if the FSEQ Folder Setting is NOT the Show Dir
    if (fseqDirectory != showDirectory) {
        if (!ObtainAccessToURL(fseqDirectory)) {
            wxMessageBox("Could not obtain read/write access to FSEQ directory " + fseqDirectory + ". "
                         + "Try re-selecting the FSEQ directory in Preferences.", "Error",
                         wxOK | wxICON_ERROR);
        }
        wxFileName fn(xlightsFilename);
        fn.SetPath(fseqDirectory);
        xlightsFilename = fn.GetFullPath();
    }

    EnableSequenceControls(false);
    wxStopWatch sw; // start a stopwatch timer

    if (wxString(CurrentSeqXmlFile->GetExt()).Lower() == "xml") {
        // Remove the old xml file as we are about to save it as an xsq
        wxRemoveFile(CurrentSeqXmlFile->GetFullPath());
        CurrentSeqXmlFile->SetExt("xsq");
    } else if (wxString(CurrentSeqXmlFile->GetExt()).Lower() == "xbkp") {
        CurrentSeqXmlFile->SetExt("xsq");
    }
    // Sync jukebox UI state to sequence data before saving
    if (GetJukeboxPanel()) {
        GetJukeboxPanel()->SyncToData(CurrentSeqXmlFile->GetJukeboxButtons());
    }
    if (!mRenderOnSave) {
        // Without Render on Save the fseq is written from whatever has been
        // rendered so far; start other participants' waiting renders now so
        // they at least get the xsq save's head start. Render on Save renders
        // every row itself.
        FlushRemoteRenders();
    }
    SetStatusText(_("Saving ") + CurrentSeqXmlFile->GetFullPath() + _(" ... Saving xsq."));
    spdlog::info("Saving XSQ file.");
    const bool xsqSaved = CurrentSeqXmlFile->Save(_sequenceElements);
    // Effects can be edited while Render on Save renders; those edits are not in the file.
    const auto savedChangeCount = _sequenceElements.GetChangeCount();
    if (!xsqSaved) {
        wxMessageDialog msgDlg(this, "Error Saving Sequence to " + CurrentSeqXmlFile->GetFullPath(),
                               "Error Saving Sequence", wxOK | wxCENTRE);
        msgDlg.ShowModal();
    } else {
        ShowAutosave::RemoveIfMine(ShowAutosave::SequenceAutosavePath(CurrentSeqXmlFile->GetFullPath()));
    }
    spdlog::info("XSQ file done.");

    if (mBackupOnSave) {
        DoBackup(false);
    }

    if (mRenderOnSave) {

        // make sure any pending layout work is done before rendering
        while (!DoAllWork()) {}

        SetStatusText(_("Saving ") + xlightsFilename + _(" ... Rendering."));

        // If number of channels is wrong then lets just dump and reallocate before render
        if ((_seqData.NumChannels() != roundTo4(GetMaxNumChannels())) ||
            (_seqData.FrameTime() != (unsigned int)CurrentSeqXmlFile->GetFrameMS()) )
        {
            spdlog::info("Render on Save: Number of channels was wrong ... reallocating sequence data memory before rendering and saving.");

            //need to abort any render going on in order to change the SeqData size
            // AbortRender is best-effort and returns false if it times out (e.g. a
            // render job wedged in a video decode). Reinitialising seqData while a job
            // is still live frees the channel blocks out from under it -> use-after-free
            // in GetColors/SetColors (crash sig 25e8b06bcc / a14ee11b9c). Only resize
            // once the renders are confirmed stopped, matching the guarded pattern in
            // xLightsMain.cpp (RenderTree rebuild path).
            if (AbortRender()) {
                wxString mss = CurrentSeqXmlFile->GetSequenceTiming();
                int ms = wxAtoi(mss);

                ReinitSeqData(GetMaxNumChannels(), CurrentSeqXmlFile->GetSequenceDurationMS() / ms, ms);
            } else {
                spdlog::error("Render on Save: could not abort the in-flight render; skipping the seqData resize to avoid a use-after-free.");
            }
        }

        if (const std::string problem = RenderProblem(); !problem.empty()) {
            spdlog::error("Render on Save: the sequence was saved but not rendered, {} was not written. {}", xlightsFilename.utf8_string(), problem);
            _fseqProblem = "The FSEQ file was not updated. " + problem + CarryOverSavedRender();
            EnableControlsAfterRender();
            CallAfter(&xLightsFrame::SetStatusTextWarning, wxString::FromUTF8(_fseqProblem));
            if (xsqSaved && CurrentSeqXmlFile != nullptr) {
                mSavedChangeCount = savedChangeCount;
                mLastAutosaveCount = mSavedChangeCount;
            }
            if (!IsNonInteractiveSave()) {
                _fseqProblemShown = true;
                lock.unlock(); // the dialog runs an event loop
                DisplayWarning((xsqSaved ? "The sequence was saved. " : "") + _fseqProblem, this);
            }
            return xsqSaved;
        }

        ProgressBar->Show();
        GaugeSizer->Layout();
        spdlog::info("Rendering on save.");
        ++_savesRendering;
        const bool clear = RenderIseqData(true, nullptr); // render ISEQ layers below the Nutcracker layer
        spdlog::info("   iseq below effects done.");
        ProgressBar->SetValue(10);
        EnableSequenceControls(false); // the callback of a render stopped above enables them
        RenderGridToSeqData(clear, [this, sw, xsqSaved, savedChangeCount] (bool aborted) {
            --_savesRendering;
            _fseqProblem.clear();
            _fseqProblemShown = false;
            // A stopped render holds a mix of new, old and dark frames, so the last complete
            // fseq stays. One that left rows out is written: rendering again may leave them out too.
            const bool stopped = aborted && _lastBatchStopped;
            // An edit made meanwhile blanks its frames until it is rendered.
            const bool editsRendered = stopped || _wholeRenderPending || WaitForRenderedEdits(60000);

            spdlog::info("   Effects done.");
            ProgressBar->SetValue(90);
            RenderIseqData(false, nullptr);  // render ISEQ layers above the Nutcracker layer
            spdlog::info("   iseq above effects done. Render complete.");
            ProgressBar->SetValue(100);
            _appProgress->SetValue(0);
            _appProgress->Reset();
            if (!_wholeRenderPending) {
                ProgressBar->Hide();
                GaugeSizer->Layout();
            }

            // A whole render that started since then is still running or was stopped, or a data layer is missing.
            const bool notComplete = !stopped && (_wholeRenderPending || KeepSavedRender());
            bool keepFseq = stopped || !editsRendered || notComplete;
            if (keepFseq) {
                _fseqProblem = (stopped ? "The render was stopped, so the FSEQ file was not updated. Save again to update it."
                                : notComplete ? "The FSEQ file was not updated. " + FramesOrLayerProblem()
                                        : "The last edits are still rendering, so the FSEQ file was not updated. Save again when they are done.") +
                               CarryOverSavedRender();
                spdlog::warn("{} was not written. {}", xlightsFilename.utf8_string(), _fseqProblem);
            } else {
                spdlog::info("Saving fseq file.");
                LogMemoryUsage("SaveSequence fseq save: " + xlightsFilename.ToStdString());
                SetStatusText(_("Saving ") + xlightsFilename + _(" ... Writing fseq."));
                keepFseq = !WriteSavedRender();
                if (!keepFseq) {
                    spdlog::info("fseq file done.");
                }
            }
            DisplayXlightsFilename(xlightsFilename);
            float elapsedTime = sw.Time()/1000.0; // now stop stopwatch timer and get elapsed time. change into seconds from ms
            wxString displayBuff = wxString::Format(_("%s     Updated in %7.3f seconds"),xlightsFilename,elapsedTime);
            if (!keepFseq) {
                spdlog::info("{}", displayBuff.utf8_string());
            }
            if (!_fseqProblem.empty()) {
                CallAfter(&xLightsFrame::SetStatusTextWarning, wxString::FromUTF8(_fseqProblem));
            } else if (aborted) {
                spdlog::warn("The render did not complete; {} may have models missing or out of date.", xlightsFilename.utf8_string());
                _fseqProblem = "The render did not complete, so some models may be dark or out of date in the FSEQ file. Render All and save again.";
                CallAfter(&xLightsFrame::SetStatusTextWarning,
                          wxString::Format(_("%s     Render incomplete, some models may be dark or out of date. Render All and save again."), xlightsFilename));
            } else {
                CallAfter(&xLightsFrame::SetStatusText, displayBuff, 0);
            }
            EnableControlsAfterRender();
            if (xsqSaved) {
                mSavedChangeCount = savedChangeCount;
                mLastAutosaveCount = mSavedChangeCount;
            }
        } );
        return xsqSaved;
    }
    if (_wholeRenderPending) {
        UpdateRenderStatus(); // it may be done since the timer last looked
        _fseqProblem.clear();
    }
    wxString display_name;
    if (mSaveFseqOnSave && (_wholeRenderPending || KeepSavedRender())) {
        _fseqProblem = "The FSEQ file was not updated. " + FramesOrLayerProblem() + CarryOverSavedRender();
        spdlog::warn("{} was not written. {}", xlightsFilename.utf8_string(), _fseqProblem);
        display_name = CurrentSeqXmlFile->GetFullPath();
    } else if (mSaveFseqOnSave && !WaitForRenderedEdits(60000)) {
        _fseqProblem = "The last edits are still rendering, so the FSEQ file was not updated. Save again when they are done." + CarryOverSavedRender();
        spdlog::warn("{} was not written. {}", xlightsFilename.utf8_string(), _fseqProblem);
        display_name = CurrentSeqXmlFile->GetFullPath();
    } else if (mSaveFseqOnSave) {
        LogMemoryUsage("SaveSequence fseq save (no render): " + xlightsFilename.ToStdString());
        SetStatusText(_("Saving ") + xlightsFilename + _(" ... Writing fseq."));
        if (WriteSavedRender()) {
            if (const auto rows = RowsLeftOutOfRender(); _fseqProblem.empty() && !rows.empty()) {
                constexpr size_t MAX_NAMED = 3;
                std::string names;
                for (size_t i = 0; i < std::min(rows.size(), MAX_NAMED); ++i) {
                    names += (i == 0 ? "" : ", ") + rows[i];
                }
                if (rows.size() > MAX_NAMED) {
                    names += " and " + std::to_string(rows.size() - MAX_NAMED) + " more";
                }
                _fseqProblem = "The FSEQ file lacks changes that could not be rendered, on " + names + ". Render All, then save again.";
                spdlog::warn("{}: {}", xlightsFilename.utf8_string(), _fseqProblem);
            }
            spdlog::info("fseq file done.");
        }
        DisplayXlightsFilename(xlightsFilename);
        display_name = xlightsFilename;
    } else {
        display_name = CurrentSeqXmlFile->GetFullPath();
    }
    float elapsedTime = sw.Time() / 1000.0; // now stop stopwatch timer and get elapsed time. change into seconds from ms
    wxString displayBuff = wxString::Format(_("%s     Updated in %7.3f seconds"), display_name, elapsedTime);
    spdlog::info("{}", displayBuff.utf8_string());
    if (_fseqProblem.empty()) {
        CallAfter(&xLightsFrame::SetStatusText, displayBuff, 0);
    } else {
        CallAfter(&xLightsFrame::SetStatusTextWarning, wxString::FromUTF8(_fseqProblem));
    }
    EnableControlsAfterRender();
    if (xsqSaved) {
        mSavedChangeCount = _sequenceElements.GetChangeCount();
        mLastAutosaveCount = mSavedChangeCount;
    }
    return xsqSaved;
}

void xLightsFrame::SetSequenceTiming(int timingMS)
{
    if (CurrentSeqXmlFile == nullptr)
        return;

    if (_seqData.FrameTime() != (unsigned int)timingMS) {
        // Only resize seqData once renders are confirmed stopped; a bare AbortRender()
        // can time out and reinitialising under a live job is a use-after-free
        // (crash sig 25e8b06bcc / a14ee11b9c). See the render-on-save path above.
        if (AbortRender()) {
            ReinitSeqData(GetMaxNumChannels(), CurrentSeqXmlFile->GetSequenceDurationMS() / timingMS, timingMS);
        } else {
            spdlog::error("SetSequenceTiming: could not abort the in-flight render; deferring the seqData reinit to avoid a use-after-free.");
        }
    }
}

wxString xLightsFrame::GetLastSequenceDialogDir() const
{
    wxString dir;
    GetXLightsConfig()->Read("xLightsLastSequenceDir", &dir, "");
    if (dir.IsEmpty() || !wxDirExists(dir)) {
        return CurrentDir;
    }
    // The remembered dir may be left over from a previous show folder. If it is
    // not within the current show directory, fall back to the show directory.
    wxFileName fnDir(dir, "");
    fnDir.Normalize(wxPATH_NORM_DOTS | wxPATH_NORM_TILDE | wxPATH_NORM_ABSOLUTE | wxPATH_NORM_LONG | wxPATH_NORM_SHORTCUT);
    wxFileName fnShow(CurrentDir, "");
    fnShow.Normalize(wxPATH_NORM_DOTS | wxPATH_NORM_TILDE | wxPATH_NORM_ABSOLUTE | wxPATH_NORM_LONG | wxPATH_NORM_SHORTCUT);
    if (!fnDir.GetPath(wxPATH_GET_VOLUME | wxPATH_GET_SEPARATOR).StartsWith(fnShow.GetPath(wxPATH_GET_VOLUME | wxPATH_GET_SEPARATOR))) {
        return CurrentDir;
    }
    return dir;
}

void xLightsFrame::SetLastSequenceDialogDir(const wxString& dir)
{
    GetXLightsConfig()->Write("xLightsLastSequenceDir", dir);
    GetXLightsConfig()->Flush();
}

bool xLightsFrame::IsSequenceInShowDir(const wxString& filename) const
{
    if (filename.IsEmpty()) return false;
    wxFileName fnFile(filename);
    fnFile.Normalize(wxPATH_NORM_DOTS | wxPATH_NORM_TILDE | wxPATH_NORM_ABSOLUTE | wxPATH_NORM_LONG | wxPATH_NORM_SHORTCUT);
    wxFileName fnDir(CurrentDir, "");
    fnDir.Normalize(wxPATH_NORM_DOTS | wxPATH_NORM_TILDE | wxPATH_NORM_ABSOLUTE | wxPATH_NORM_LONG | wxPATH_NORM_SHORTCUT);
    wxString filePath = fnFile.GetPath(wxPATH_GET_VOLUME | wxPATH_GET_SEPARATOR);
    wxString showPath = fnDir.GetPath(wxPATH_GET_VOLUME | wxPATH_GET_SEPARATOR);
#ifdef __WXMSW__
    return filePath.StartsWith(showPath) || filePath.Lower().StartsWith(showPath.Lower());
#else
    return filePath.StartsWith(showPath);
#endif
}

std::string xLightsFrame::SequenceSaveRefusal(const wxString& path) const
{
    if (_seqData.NumFrames() == 0) {
        return "You must open a sequence first!";
    }
    if (readOnlyMode) {
        return "Sequences cannot be saved in read only mode!";
    }
    if (_collab != nullptr) {
        if (!path.IsEmpty()) {
            if (std::string r = Collab::SessionSaveRefusal(path.utf8_string(), _collab->TemporaryFolders()); !r.empty()) {
                return r;
            }
        }
        // The show folder is a temporary copy of the host's: the sequence
        // is kept anywhere else the user picks.
        if (_collab->OnSessionCopy()) {
            return "";
        }
    }
    if (!path.IsEmpty() && !IsSequenceInShowDir(path)) {
        wxFileName fnDir(CurrentDir, "");
        fnDir.Normalize(wxPATH_NORM_DOTS | wxPATH_NORM_TILDE | wxPATH_NORM_ABSOLUTE | wxPATH_NORM_LONG | wxPATH_NORM_SHORTCUT);
        return "Sequence files must be saved within the current show directory:\n" +
               fnDir.GetPath(wxPATH_GET_VOLUME | wxPATH_GET_SEPARATOR).utf8_string();
    }
    return "";
}

bool xLightsFrame::SaveAsSequence()
{
    if (!LockForSave()) {
        return false;
    }
    if (readOnlyMode) {
		DisplayError("Sequences cannot be saved in read only mode!", this);
		return false;
	}

    if (_seqData.NumFrames() == 0) {
        DisplayError("You must open a sequence first!", this);
        return false;
    }
    wxString initialDir = GetLastSequenceDialogDir();
    std::vector<std::string> temporary = _collab != nullptr ? _collab->TemporaryFolders() : std::vector<std::string>();
    if (_collab != nullptr && _collab->OnSessionCopy()) {
        // Never start in the session's folders, which go when it ends.
        std::string start = Collab::SessionSaveStartFolder({ initialDir.utf8_string(), _collab->OriginalShowFolder(),
                                                             wxStandardPaths::Get().GetDocumentsDir().utf8_string() },
                                                           temporary);
        initialDir = wxString::FromUTF8(start);
    } else {
        wxFileName fnInit(initialDir, "");
        fnInit.Normalize(wxPATH_NORM_DOTS | wxPATH_NORM_TILDE | wxPATH_NORM_ABSOLUTE | wxPATH_NORM_LONG | wxPATH_NORM_SHORTCUT);
        wxFileName fnShow(CurrentDir, "");
        fnShow.Normalize(wxPATH_NORM_DOTS | wxPATH_NORM_TILDE | wxPATH_NORM_ABSOLUTE | wxPATH_NORM_LONG | wxPATH_NORM_SHORTCUT);
        if (!fnInit.GetPath(wxPATH_GET_VOLUME | wxPATH_GET_SEPARATOR).StartsWith(fnShow.GetPath(wxPATH_GET_VOLUME | wxPATH_GET_SEPARATOR))) {
            initialDir = CurrentDir;
        }
    }
    wxString newFilename;
    wxFileDialog fd(this,
                    "Choose filename to Save Sequence:",
                    initialDir,
                    CurrentSeqXmlFile->GetName(),
                    strSequenceSaveAsFileTypes,
                    wxFD_SAVE | wxFD_OVERWRITE_PROMPT);

    bool ok;
    do {
        if (fd.ShowModal() != wxID_OK) {
            return false;
        }
        // validate inputs
        newFilename = fd.GetPath();
        newFilename.Trim();
        ok = true;
        if (newFilename.IsEmpty()) {
            ok = false;
            DisplayError("File name cannot be empty", this);
        }
        if (ok && !temporary.empty()) {
            if (std::string r = Collab::SessionSaveRefusal(newFilename.utf8_string(), temporary); !r.empty()) {
                ok = false;
                DisplayWarning(r, this);
                fd.SetDirectory(initialDir);
            }
        }
        if (ok && !(_collab != nullptr && _collab->OnSessionCopy())) {
            if (!IsSequenceInShowDir(newFilename)) {
                ok = false;
                wxFileName fnDir(CurrentDir, "");
                fnDir.Normalize(wxPATH_NORM_DOTS | wxPATH_NORM_TILDE | wxPATH_NORM_ABSOLUTE | wxPATH_NORM_LONG | wxPATH_NORM_SHORTCUT);
                wxString showPath = fnDir.GetPath(wxPATH_GET_VOLUME | wxPATH_GET_SEPARATOR);
                DisplayError("Sequence files must be saved within the current show directory:\n" + showPath +
                             "\n\nPlease choose a location inside the show directory.", this);
                fd.SetDirectory(CurrentDir);
            }
        }
    } while (!ok);

    SetLastSequenceDialogDir(wxFileName(newFilename).GetPath());
    return SaveAsSequence(ToStdString(newFilename));
}

bool xLightsFrame::SaveAsSequence(const std::string& filename)
{
    // Refuse before the open sequence is switched to the new name: SaveSequence()
    // refuses the same cases, but only after the rename below.
    if (!LockForSave()) {
        return false;
    }
    if (std::string refusal = SequenceSaveRefusal(wxString(filename)); !refusal.empty()) {
        DisplayError(refusal, this);
        return false;
    }

    wxFileName oName(filename);
    oName.SetExt("fseq");
    DisplayXlightsFilename(oName.GetFullPath());

    SetPanelSequencerLabel(ToStdString(oName.GetName()));

    oName.SetExt("xsq");
    wxFileName oldName(CurrentSeqXmlFile->GetFullPath());
    oldName.SetExt("xsq"); // it can be an .xml or a backup
    if (oldName != oName) {
        _savedRenderHasOldName = true;
    }
    CurrentSeqXmlFile->SetFullPath(ToStdString(oName.GetFullPath()));
    _renderCache.SetSequence(renderCacheDirectory, oName.GetName());
    const bool saved = SaveSequence();
    SetTitle(xlights_base_name + xlights_qualifier + " - " + filename);
    AddToMRU(filename);
    UpdateRecentFilesList(false);
    return saved;
}

void xLightsFrame::NoteSavedRender()
{
    _savedRenderFile = xlightsFilename;
    _savedRenderHasOldName = false;
    _savedRenderIncomplete = false;
    _savedRenderLacksLayer = false;
    _wholeRenderUnsaved = false;
}

std::string xLightsFrame::CarryOverSavedRender()
{
    // Not after a Save As, the FSEQ folder was changed, and what is there belongs to this sequence.
    if (_savedRenderFile == xlightsFilename || (!_savedRenderHasOldName && FileUtils::FileExistsNoDownload(xlightsFilename.utf8_string()))) {
        return "";
    }
    if (!_savedRenderFile.IsEmpty() && FileExists(_savedRenderFile)) { // the copy needs it downloaded
        // Beside it first, so a copy that fails leaves nothing half written.
        const wxString copy = xlightsFilename + ".tmp";
        wxLogNull noDialogs;
        ObtainAccessToURL(xlightsFilename.utf8_string(), true);
        wxRemoveFile(copy);
#ifdef __APPLE__
        // A clone takes no space, which there may not be.
        const bool copied = copyfile(_savedRenderFile.utf8_str(), copy.utf8_str(), nullptr, COPYFILE_CLONE) == 0;
#else
        const bool copied = wxCopyFile(_savedRenderFile, copy);
#endif
        if (copied && wxRenameFile(copy, xlightsFilename, true)) {
            spdlog::info("{} is a copy of {}, the saved render of this sequence.", xlightsFilename.utf8_string(), _savedRenderFile.utf8_string());
            _savedRenderFile = xlightsFilename;
            _savedRenderHasOldName = false;
            return "";
        }
        wxRemoveFile(copy);
        spdlog::error("Could not copy {} to {}.", _savedRenderFile.utf8_string(), xlightsFilename.utf8_string());
    }
    const std::string name = wxFileName(xlightsFilename).GetFullName().utf8_string();
    return FileUtils::FileExistsNoDownload(xlightsFilename.utf8_string()) ? " " + name + " does not belong to this sequence." : " There is no " + name + " yet.";
}

bool xLightsFrame::RenderAll(std::string* why)
{
    if (mRendering) {
        // the wxYield() below pumps the event queue, so a queued second
        // toolbar click can re-enter before the controls are disabled
        return true;
    }
    // CurrentSeqXmlFile can be null while _seqData is still valid during
    // CloseSequence teardown; a toolbar click landing in that window
    // passed the guard and faulted on the model-blending check below
    if (!_seqData.IsValidData() || CurrentSeqXmlFile == nullptr) {
        spdlog::warn("Aborting render all because sequence data has not been initialised.");
        if (why != nullptr) {
            *why = "The sequence has no data to render into.";
        }
        return false;
    }
    // Before the controls are disabled.
    if (const std::string problem = RenderProblem(); !problem.empty()) {
        spdlog::error("Render all not started. {}", problem);
        SetStatusTextWarning(problem);
        if (why != nullptr) {
            *why = problem;
        } else if (!IsNonInteractiveSave()) {
            DisplayWarning(problem, this);
        }
        return false;
    }

    mRendering = true;
    EnableSequenceControls(false);
    wxYield();      // ensure all controls are disabled.
    wxStopWatch sw; // start a stopwatch timer
    _sequenceElements.GetSequenceMedia().MarkAllUnused();
    ProgressBar->Show();
    GaugeSizer->Layout();
    SetStatusText(_("Rendering all layers"));
    SuspendAutoSave(true); // no need to auto save during render all
    spdlog::debug("Rendering all.");
    spdlog::debug("Model blending: {}", CurrentSeqXmlFile->supportsModelBlending() ? "On" : "Off");
    const bool clear = RenderIseqData(true, nullptr); // render ISEQ layers below the Nutcracker layer
    spdlog::info("   iseq below effects done.");
    ProgressBar->SetValue(10);
    RenderGridToSeqData(clear, [this, sw] (bool aborted) {
        spdlog::info("   Effects done.");
        ProgressBar->SetValue(90);
        RenderIseqData(false, nullptr); // render ISEQ layers above the Nutcracker layer
        spdlog::info("   iseq above effects done. Render all complete.");
        ProgressBar->SetValue(100);
        float elapsedTime = sw.Time() / 1000.0; // now stop stopwatch timer and get elapsed time. change into seconds from ms
        if (_wholeRenderPending) {
            spdlog::info("Another render has taken over from this render all.");
        } else if (aborted) {
            spdlog::warn("Render all did not complete; some models may be dark or out of date.");
            CallAfter(&xLightsFrame::SetStatusTextWarning, wxString(_("Render incomplete, some models may be dark or out of date. Render All again.")));
        } else if (const std::string problem = DataLayerProblem(); !problem.empty()) {
            CallAfter(&xLightsFrame::SetStatusTextWarning, wxString::FromUTF8(problem));
        } else {
            wxString displayBuff = wxString::Format(_("Rendered in %7.3f seconds"), elapsedTime);
            CallAfter(&xLightsFrame::SetStatusText, displayBuff, 0);
        }
        mRendering = false;
        SuspendAutoSave(false);
        EnableControlsAfterRender();
        if (!_wholeRenderPending) {
            ProgressBar->Hide();
        }
        _appProgress->SetValue(0);
        _appProgress->Reset();
        GaugeSizer->Layout();
    });
    return true;
}

static void enableChildControls(wxWindow* parent, bool enable, std::vector<ValueCurveButton*>& valueCurves)
{
    for (const auto& it : parent->GetChildren()) {
        it->Enable(enable);
        enableChildControls(it, enable, valueCurves);
        if (enable && it->GetName().StartsWith("ID_VALUECURVE")) {
            if (auto* vcb = dynamic_cast<ValueCurveButton*>(it)) {
                valueCurves.push_back(vcb);
            }
        }
    }
}

static void enableAllChildControls(wxWindow* parent, bool enable)
{
    std::vector<ValueCurveButton*> valueCurves;
    enableChildControls(parent, enable, valueCurves);

    // Sync once the sweep is done, not inline: the walk enables every control it
    // visits, so a slider a value curve had just disabled would be re-enabled by a
    // later sibling. This used to be deferred with a posted EVT_VC_CHANGED naming
    // the button, but that queued a raw pointer, and a panel that rebuilds its
    // controls (ShaderPanel drops its per-shader rows via wxSizer::Clear(true))
    // frees the button before the queue drains.
    for (auto* vcb : valueCurves) {
        EffectPanelUtils::SyncValueCurveControls(vcb);
    }
}

static void enableAllToolbarControls(wxAuiToolBar* parent, bool enable)
{
    enableAllChildControls((wxWindow*)parent, enable);
    for (int x = 0; x < (int)parent->GetToolCount(); x++) {
        wxAuiToolBarItem* item = parent->FindToolByIndex(x);
        parent->EnableTool(item->GetId(), enable);
    }
    parent->Refresh();
}

static void enableAllMenubarControls(wxMenuBar* parent, bool enable)
{
    for (int x = 0; x < (int)parent->GetMenuCount(); x++) {
        wxMenu* menu = parent->GetMenu(x);
        for (int y = 0; y < (int)menu->GetMenuItemCount(); y++) {
            wxMenuItem* item = menu->FindItemByPosition(y);
            menu->Enable(item->GetId(), enable);
        }
    }
    parent->Refresh();
}

// Applies the current sequence-editing gate to the Effects toolbar. Split out of
// EnableSequenceControls because RebuildEffectsToolbar (Preferences > Toolbars)
// creates fresh buttons that would otherwise come up enabled.
void xLightsFrame::EnableEffectsToolbar()
{
    enableAllToolbarControls(EffectsToolBar, _sequenceControlsEnabled && _seqData.NumFrames() > 0 && !IsACActive());
}

void xLightsFrame::EnableControlsAfterRender()
{
    // Another render that is starting or running enables them in its own callback.
    EnableSequenceControls(!_wholeRenderPending && !mRendering);
}

void xLightsFrame::EnableSequenceControls(bool enable)
{
    _sequenceControlsEnabled = enable;
    enableAllToolbarControls(MainToolBar, enable);
    enableAllToolbarControls(ToolsToolBar, enable);
    //enableAllToolbarControls(PlayToolBar, enable && SeqData.NumFrames() > 0);
    SetAudioControls();
    bool enableSeq = enable && _seqData.NumFrames() > 0;
    bool enableSeqNotAC = enable && _seqData.NumFrames() > 0 && !IsACActive();
    enableAllToolbarControls(WindowMgmtToolbar, enableSeq);
    EnableEffectsToolbar();
    enableAllToolbarControls(EditToolBar, enableSeq);
    enableAllToolbarControls(ACToolbar, enableSeq);
    mainSequencer->CheckBox_SuspendRender->Enable(enableSeq);
    enableAllToolbarControls(ViewToolBar, enable);
    PlayToolBar->EnableTool(ID_CHECKBOX_LIGHT_OUTPUT, enable);

    effectsPnl->ButtonUpdateEffect->Enable(enableSeqNotAC);
    effectsPnl->BitmapButtonRandomize->Enable(enableSeq);
    effectsPnl->BitmapButtonSelectedEffect->Enable(enableSeqNotAC);

    enableAllChildControls(EffectsPanel1, enableSeqNotAC);
    if (enableSeqNotAC) EffectsPanel1->ValidateWindow();
    enableAllChildControls(blendingPanel, enableSeqNotAC);
    if (enableSeqNotAC) blendingPanel->ValidateWindow();
    enableAllChildControls(bufferPanel, enableSeqNotAC);
    if (enableSeqNotAC) bufferPanel->ValidateWindow();
    enableAllChildControls(perspectivePanel, enableSeq);
    //if (enableSeq) perspectivePanel->ValidateWindow();
    enableAllChildControls(colorPanel, enableSeqNotAC);
    if (enableSeqNotAC) { colorPanel->ValidateWindow(); }
    enableAllChildControls(effectPalettePanel, enableSeqNotAC);
    //if (enableSeqNotAC) effectPalettePanel->ValidateWindow();
    enableAllChildControls(_valueCurvesPanel, enableSeqNotAC);
    //if (enableSeqNotAC) _valueCurvesPanel->ValidateWindow();
    enableAllChildControls(_coloursPanel, enableSeqNotAC);
    //if (enableSeqNotAC) _coloursPanel->ValidateWindow();
    enableAllChildControls(jukeboxPanel, enableSeqNotAC);
    enableAllChildControls(_findDataPanel, enableSeq);
    // if (enableSeqNotAC) jukeboxPanel->ValidateWindow();
    if (enableSeqNotAC && _panelsNeedSaving) {
        // Changed from code while they were disabled: the settings timer saves them.
        EffectSettingsTimer.StartOnce(25);
    } else if (enableSeqNotAC && _selectedEffectTextIncomplete) {
        // An effect was selected while the panels were disabled. Load it again,
        // or the settings timer takes the difference for an edit.
        ReloadAndSettleSelectedEffectPanels();
    }
    UpdateACToolbar(enable);

    enableAllMenubarControls(MenuBar, enable);

    if (enable && _seqData.NumFrames() == 0) {
        //no file is loaded, disable save/render buttons
        EnableToolbarButton(MainToolBar, ID_AUITOOLBAR_SAVEAS, false);
        EnableToolbarButton(MainToolBar, ID_AUITOOLBAR_RENDERALL, false);
        Menu_Settings_Sequence->Enable(false);
        MenuItem_File_SaveAs_Sequence->Enable(false);
        MenuItem_File_Close_Sequence->Enable(false);
        MenuItem_File_Export_Video->Enable(false);
        MenuItem_PackageSequence->Enable(false);
        MenuItem_GenerateLyrics->Enable(false);
        MenuItem_ExportEffects->Enable(false);
        MenuItem_PurgeRenderCache->Enable(false);
        MenuItem_ImportEffects->Enable(false);
        MenuItemShiftEffects->Enable(false);
        MenuItemShiftSelectedEffects->Enable(false);
        MenuItemShiftEffectsAndTiming->Enable(false);
        MenuItem_ColorReplace->Enable(false);
        if (revertToMenuItem) revertToMenuItem->Enable(false);
    }
    UpdateSaveCommands();
    if (!enable && _seqData.NumFrames() > 0) {
        //file is loaded, but we're doing something that requires controls disabled (such as rendering)
        //we need to also disable the quit button
        QuitMenuItem->Enable(false);
    } else {
        QuitMenuItem->Enable(true);
    }

    if (MenuItem_CrashXLights != nullptr) {
        MenuItem_CrashXLights->Enable();
    }
    if (MenuItem_LogRenderState != nullptr) {
        MenuItem_LogRenderState->Enable();
    }

    MenuItem_ViewLog->Enable(true);

    // Donor re-import is available only when this sequence recorded one.
    UpdateImportFromOriginalMenu();
}

//modified for partially random -DJ
std::string xLightsFrame::CreateEffectStringRandom(std::string& settings, std::string& palette)
{
    int eff1 = ChooseRandomEffect();
    settings = EffectsPanel1->GetRandomEffectString(eff1);
    palette = colorPanel->GetRandomColorString();
    return effectManager[eff1]->Name();
}

int xLightsFrame::ChooseRandomEffect()
{
    if (_randomEffectsToUse.size() == 0) return 0;

    const int select = rand() % _randomEffectsToUse.size();
    const wxString effect = _randomEffectsToUse[select];
    const int index = effectManager.GetEffectIndex(effect);
    return index != -1 ? index : 0;
}
void xLightsFrame::VCChanged(wxCommandEvent& event)
{
    _valueCurvesPanel->Freeze();
    if (event.GetInt() == -1) {
        _valueCurvesPanel->UpdateValueCurveButtons(true);
    }
    enableAllChildControls(_valueCurvesPanel, true); // enable and disable otherwise if anything has been added while disabled wont be disabled.
    enableAllChildControls(_valueCurvesPanel, _seqData.NumFrames() > 0 && !IsACActive());
    _valueCurvesPanel->Thaw();
}

void xLightsFrame::ColourChanged(wxCommandEvent& event)
{
    _coloursPanel->Freeze();
    if (event.GetInt() == -1) {
        _coloursPanel->UpdateColourButtons(true, this);
    }
    enableAllChildControls(_coloursPanel, true); // enable and disable otherwise if anything has been added while disabled wont be disabled.
    enableAllChildControls(_coloursPanel, _seqData.NumFrames() > 0 && !IsACActive());
    _coloursPanel->Thaw();
}

// ============================================================================
// Song Structure Region Export
// ============================================================================

#include <unordered_map>
#include <algorithm>
#include <vector>

namespace {

using StringIntMap_local = std::unordered_map<std::string, int>;

// Helper to add a child XML node with optional text content
wxXmlNode* AddXmlChild(wxXmlNode* parent, const wxString& name, const wxString& content = wxEmptyString) {
    wxXmlNode* node = new wxXmlNode(wxXML_ELEMENT_NODE, name);
    if (!content.empty()) {
        new wxXmlNode(node, wxXML_TEXT_NODE, "", content);
    }
    parent->AddChild(node);
    return node;
}

// Write effects from a layer that overlap [regionStart, regionEnd), shifting times so regionStart becomes 0
void WriteRegionEffects(wxXmlNode* layerNode, EffectLayer* layer, int regionStart, int regionEnd, int timeOffset,
                        StringIntMap_local& colorPalettes, wxXmlNode* paletteNode,
                        StringIntMap_local& effectStrings, wxXmlNode* effectDBNode, bool isTiming) {
    std::vector<Effect*> effects = layer->GetAllEffectsByTime(regionStart, regionEnd);
    for (Effect* effect : effects) {
        int effStart = effect->GetStartTimeMS();
        int effEnd = effect->GetEndTimeMS();

        int clippedStart = std::max(effStart, regionStart);
        int clippedEnd = std::min(effEnd, regionEnd);

        int newStart = clippedStart - timeOffset;
        int newEnd = clippedEnd - timeOffset;

        if (isTiming) {
            wxXmlNode* effectNode = AddXmlChild(layerNode, "Effect", effect->GetSettingsAsString());
            effectNode->AddAttribute("label", effect->GetEffectName());
            if (effect->GetProtected()) {
                effectNode->AddAttribute("protected", "1");
            }
            effectNode->AddAttribute("startTime", wxString::Format("%d", newStart));
            effectNode->AddAttribute("endTime", wxString::Format("%d", newEnd));
        } else {
            std::string effectString = effect->GetSettingsAsString();
            int size = (int)effectStrings.size();
            int ref = effectStrings[effectString] - 1;
            if (ref == -1) {
                ref = size;
                effectStrings[effectString] = ref + 1;
                AddXmlChild(effectDBNode, "Effect", effectString);
            }

            wxXmlNode* effectNode = AddXmlChild(layerNode, "Effect");
            effectNode->AddAttribute("ref", wxString::Format("%d", ref));
            effectNode->AddAttribute("name", XmlSafe(effect->GetEffectName()));
            if (effect->GetProtected()) {
                effectNode->AddAttribute("protected", "1");
            }
            effectNode->AddAttribute("startTime", wxString::Format("%d", newStart));
            effectNode->AddAttribute("endTime", wxString::Format("%d", newEnd));

            std::string paletteStr = effect->GetPaletteAsString();
            int colorIndex = colorPalettes[paletteStr] - 1;
            if (colorIndex == -1) {
                colorIndex = (int)colorPalettes.size() - 1;
                colorPalettes[paletteStr] = colorIndex + 1;
                AddXmlChild(paletteNode, "ColorPalette", paletteStr);
            }
            effectNode->AddAttribute("palette", wxString::Format("%d", colorIndex));
        }
    }
}

bool ElementHasEffectsInRegion(Element* element, int startMS, int endMS) {
    for (int j = 0; j < element->GetEffectLayerCount(); ++j) {
        EffectLayer* layer = element->GetEffectLayer(j);
        if (!layer->GetAllEffectsByTime(startMS, endMS).empty()) {
            return true;
        }
    }
    if (element->GetType() == ElementType::ELEMENT_TYPE_MODEL) {
        ModelElement* me = dynamic_cast<ModelElement*>(element);
        for (int s = 0; s < me->GetSubModelAndStrandCount(); ++s) {
            SubModelElement* se = me->GetSubModel(s);
            for (int j = 0; j < se->GetEffectLayerCount(); ++j) {
                EffectLayer* layer = se->GetEffectLayer(j);
                if (!layer->GetAllEffectsByTime(startMS, endMS).empty()) {
                    return true;
                }
            }
            StrandElement* strEl = dynamic_cast<StrandElement*>(se);
            if (strEl != nullptr) {
                for (int n = 0; n < strEl->GetNodeLayerCount(); n++) {
                    NodeLayer* nlayer = strEl->GetNodeLayer(n);
                    if (!nlayer->GetAllEffectsByTime(startMS, endMS).empty()) {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

wxString SanitizeFilename(const wxString& name) {
    wxString safe = name;
    safe.Replace("/", "_");
    safe.Replace("\\", "_");
    safe.Replace(":", "_");
    safe.Replace("*", "_");
    safe.Replace("?", "_");
    safe.Replace("\"", "_");
    safe.Replace("<", "_");
    safe.Replace(">", "_");
    safe.Replace("|", "_");
    return safe;
}

} // namespace

std::string xLightsFrame::DoExportSongRegion(int startMS, int endMS, const std::string& regionLabel, const wxString& outputPath) {
    int regionDurationMS = endMS - startMS;
    if (regionDurationMS <= 0) {
        return "Invalid song region.";
    }

    wxFileName outputFile(outputPath);
    wxString outputDir = outputFile.GetPath();
    wxString outputBaseName = outputFile.GetName();

    spdlog::info("ExportSongRegion: region '{}' from {} ms to {} ms -> '{}'",
                 regionLabel, startMS, endMS, (const char*)outputPath.c_str());

    // Step 1: Export trimmed audio
    wxString newAudioPath;
    AudioManager* audio = CurrentSeqXmlFile->GetMedia();
    if (audio != nullptr) {
        long rate = audio->GetRate();
        long trackSize = audio->GetTrackSize();

        long startSample = (long)((double)startMS * rate / 1000.0);
        long endSample = (long)((double)endMS * rate / 1000.0);

        if (startSample < 0) startSample = 0;
        if (endSample > trackSize) endSample = trackSize;
        if (startSample >= endSample) {
            return "Audio region is empty.";
        }

        long numSamples = endSample - startSample;

        float* leftData = audio->GetRawLeftDataPtr(startSample);
        float* rightData = audio->GetRawRightDataPtr(startSample);

        if (leftData == nullptr || rightData == nullptr) {
            return "Audio data is not loaded.";
        }

        std::vector<float> leftRegion(leftData, leftData + numSamples);
        std::vector<float> rightRegion(rightData, rightData + numSamples);

        newAudioPath = outputDir + wxFileName::GetPathSeparator() + outputBaseName + ".m4a";

        if (!AudioManager::EncodeAudio(leftRegion, rightRegion, rate, newAudioPath.ToStdString(), audio)) {
            return "Failed to export audio file.";
        }
    }

    // Step 2: Build new .xsq XML
    wxXmlDocument doc;
    wxXmlNode* root = new wxXmlNode(wxXML_ELEMENT_NODE, "xsequence");
    root->AddAttribute("BaseChannel", "0");
    root->AddAttribute("ChanCtrlBasic", "0");
    root->AddAttribute("ChanCtrlColor", "0");
    root->AddAttribute("FixedPointTiming", "1");
    root->AddAttribute("ModelBlending", _sequenceElements.SupportsModelBlending() ? "true" : "false");
    doc.SetRoot(root);

    wxXmlNode* head = AddXmlChild(root, "head");
    AddXmlChild(head, "version", xlights_version_string);
    AddXmlChild(head, "author", CurrentSeqXmlFile->GetHeaderInfo(HEADER_INFO_TYPES::AUTHOR));
    AddXmlChild(head, "author-email", CurrentSeqXmlFile->GetHeaderInfo(HEADER_INFO_TYPES::AUTHOR_EMAIL));
    AddXmlChild(head, "author-website", CurrentSeqXmlFile->GetHeaderInfo(HEADER_INFO_TYPES::WEBSITE));
    AddXmlChild(head, "song", wxString(regionLabel.empty() ? CurrentSeqXmlFile->GetHeaderInfo(HEADER_INFO_TYPES::SONG) : regionLabel));
    AddXmlChild(head, "artist", CurrentSeqXmlFile->GetHeaderInfo(HEADER_INFO_TYPES::ARTIST));
    AddXmlChild(head, "album", CurrentSeqXmlFile->GetHeaderInfo(HEADER_INFO_TYPES::ALBUM));
    AddXmlChild(head, "MusicURL", CurrentSeqXmlFile->GetHeaderInfo(HEADER_INFO_TYPES::URL));
    AddXmlChild(head, "comment", wxString::Format("Exported from song region: %s", wxString::FromUTF8(regionLabel)));
    AddXmlChild(head, "sequenceTiming", CurrentSeqXmlFile->GetSequenceTiming());
    AddXmlChild(head, "sequenceType", CurrentSeqXmlFile->GetSequenceType());

    if (!newAudioPath.empty()) {
        wxFileName audioRelative(newAudioPath);
        audioRelative.MakeRelativeTo(outputDir);
        AddXmlChild(head, "mediaFile", audioRelative.GetFullPath());
    } else {
        AddXmlChild(head, "mediaFile", wxEmptyString);
    }

    AddXmlChild(head, "sequenceDuration", wxString::Format("%.3f", (double)regionDurationMS / 1000.0));
    AddXmlChild(head, "imageDir", wxEmptyString);

    AddXmlChild(root, "DataLayers");

    StringIntMap_local colorPalettes;
    wxXmlNode* paletteNode = AddXmlChild(root, "ColorPalettes");
    StringIntMap_local effectStrings;
    wxXmlNode* effectDBNode = AddXmlChild(root, "EffectDB");

    wxXmlNode* displayNode = AddXmlChild(root, "DisplayElements");
    wxXmlNode* elementsNode = AddXmlChild(root, "ElementEffects");

    size_t numElements = _sequenceElements.GetElementCount();
    for (size_t i = 0; i < numElements; ++i) {
        Element* element = _sequenceElements.GetElement(i);
        if (element == nullptr) continue;

        bool include = false;
        if (element->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
            include = true;
        } else {
            include = ElementHasEffectsInRegion(element, startMS, endMS);
        }
        if (!include) continue;

        wxXmlNode* displayElemNode = AddXmlChild(displayNode, "Element");
        displayElemNode->AddAttribute("collapsed", wxString::Format("%d", element->GetCollapsed()));
        if (element->IsRenderDisabled()) {
            displayElemNode->AddAttribute("RenderDisabled", "1");
        }
        bool isTiming = (element->GetType() == ElementType::ELEMENT_TYPE_TIMING);
        displayElemNode->AddAttribute("type", isTiming ? "timing" : "model");
        displayElemNode->AddAttribute("name", element->GetName());
        if (isTiming) {
            TimingElement* te = dynamic_cast<TimingElement*>(element);
            displayElemNode->AddAttribute("visible", wxString::Format("%d", te->GetMasterVisible()));
            displayElemNode->AddAttribute("views", te->GetViews());
            displayElemNode->AddAttribute("active", wxString::Format("%d", te->GetActive()));
            if (!te->GetSubType().empty()) {
                displayElemNode->AddAttribute("subType", te->GetSubType());
            }
        } else {
            displayElemNode->AddAttribute("visible", wxString::Format("%d", element->GetVisible()));
        }

        wxXmlNode* elemEffectsNode = AddXmlChild(elementsNode, "Element");
        elemEffectsNode->AddAttribute("type", isTiming ? "timing" : "model");
        elemEffectsNode->AddAttribute("name", element->GetName());

        if (isTiming) {
            TimingElement* tm = dynamic_cast<TimingElement*>(element);
            if (tm->GetFixedTiming()) {
                elemEffectsNode->AddAttribute("fixed", wxString::Format("%d", tm->GetFixedTiming()));
                AddXmlChild(elemEffectsNode, "EffectLayer");
            } else {
                for (int j = 0; j < tm->GetEffectLayerCount(); ++j) {
                    EffectLayer* layer = tm->GetEffectLayer(j);
                    wxXmlNode* layerNode = AddXmlChild(elemEffectsNode, "EffectLayer");
                    WriteRegionEffects(layerNode, layer, startMS, endMS, startMS,
                                       colorPalettes, paletteNode, effectStrings, effectDBNode, true);
                }
            }
        } else if (element->GetType() == ElementType::ELEMENT_TYPE_MODEL) {
            ModelElement* me = dynamic_cast<ModelElement*>(element);

            for (int j = 0; j < me->GetEffectLayerCount(); ++j) {
                EffectLayer* layer = me->GetEffectLayer(j);
                wxXmlNode* layerNode = AddXmlChild(elemEffectsNode, "EffectLayer");
                if (!layer->GetLayerName().empty()) {
                    layerNode->AddAttribute("layerName", layer->GetLayerName());
                }
                WriteRegionEffects(layerNode, layer, startMS, endMS, startMS,
                                   colorPalettes, paletteNode, effectStrings, effectDBNode, false);
            }

            for (int strand = 0; strand < me->GetSubModelAndStrandCount(); ++strand) {
                SubModelElement* se = me->GetSubModel(strand);
                StrandElement* strEl = dynamic_cast<StrandElement*>(se);
                wxXmlNode* strandLayerNode = nullptr;

                for (int j = 0; j < se->GetEffectLayerCount(); ++j) {
                    EffectLayer* layer = se->GetEffectLayer(j);
                    if (layer->GetAllEffectsByTime(startMS, endMS).empty() && layer->GetLayerName().empty()) {
                        continue;
                    }

                    wxXmlNode* eln = AddXmlChild(elemEffectsNode, strEl == nullptr ? "SubModelEffectLayer" : "Strand");
                    if (strEl != nullptr) {
                        eln->AddAttribute("index", wxString::Format("%d", strEl->GetStrand()));
                        if (j == 0) strandLayerNode = eln;
                    }
                    if (!layer->GetLayerName().empty()) {
                        eln->AddAttribute("layerName", layer->GetLayerName());
                    }
                    if (j > 0) {
                        eln->AddAttribute("layer", wxString::Format("%d", j));
                    }
                    if (!se->GetName().empty()) {
                        eln->AddAttribute("name", se->GetName());
                    }
                    WriteRegionEffects(eln, layer, startMS, endMS, startMS,
                                       colorPalettes, paletteNode, effectStrings, effectDBNode, false);
                }

                if (strEl != nullptr) {
                    for (int n = 0; n < strEl->GetNodeLayerCount(); n++) {
                        NodeLayer* nlayer = strEl->GetNodeLayer(n);
                        if (nlayer->GetAllEffectsByTime(startMS, endMS).empty()) continue;

                        if (strandLayerNode == nullptr) {
                            strandLayerNode = AddXmlChild(elemEffectsNode, "Strand");
                            strandLayerNode->AddAttribute("index", wxString::Format("%d", strEl->GetStrand()));
                            if (!se->GetName().empty()) {
                                strandLayerNode->AddAttribute("name", se->GetName());
                            }
                        }
                        wxXmlNode* nodeLayerNode = AddXmlChild(strandLayerNode, "Node");
                        nodeLayerNode->AddAttribute("index", wxString::Format("%d", n));
                        if (!nlayer->GetNodeName().empty()) {
                            nodeLayerNode->AddAttribute("name", nlayer->GetNodeName());
                        }
                        WriteRegionEffects(nodeLayerNode, nlayer, startMS, endMS, startMS,
                                           colorPalettes, paletteNode, effectStrings, effectDBNode, false);
                    }
                }
            }
        }
    }

    AddXmlChild(root, "TimingTags");
    AddXmlChild(root, "lastView", "0");
    AddXmlChild(root, "nextid", "1");

    wxFileOutputStream fout(outputPath);
    if (!fout.IsOk()) {
        return "Failed to create output file.";
    }
    wxBufferedOutputStream* bout = new wxBufferedOutputStream(fout, 2 * 1024 * 1024);
    if (!doc.Save(*bout)) {
        delete bout;
        return "Failed to write sequence file.";
    }
    delete bout;

    spdlog::info("ExportSongRegion: successfully exported to '{}'", (const char*)outputPath.c_str());
    return "";
}

void xLightsFrame::ExportSongRegion(int startMS, int endMS, const std::string& regionLabel) {
    if (CurrentSeqXmlFile == nullptr) {
        DisplayError("No sequence is open.", this);
        return;
    }

    wxString defaultName = SanitizeFilename(regionLabel);
    if (defaultName.empty()) {
        defaultName = "exported_region";
    }

    wxFileDialog fd(this,
                    "Export Song Region as New Sequence",
                    CurrentDir,
                    defaultName,
                    "xLights Sequence (*.xsq)|*.xsq",
                    wxFD_SAVE | wxFD_OVERWRITE_PROMPT);

    if (fd.ShowModal() != wxID_OK) {
        return;
    }

    wxString outputPath = fd.GetPath();
    if (!outputPath.Lower().EndsWith(".xsq")) {
        outputPath += ".xsq";
    }

    std::string err = DoExportSongRegion(startMS, endMS, regionLabel, outputPath);
    if (!err.empty()) {
        DisplayError(err, this);
    } else {
        SetStatusText(wxString::Format("Exported song region '%s' to %s", wxString::FromUTF8(regionLabel), outputPath));
    }
}

void xLightsFrame::ExportAllSongRegions() {
    if (CurrentSeqXmlFile == nullptr) {
        DisplayError("No sequence is open.", this);
        return;
    }

    SongStructureManager& ssm = _sequenceElements.GetSongStructureManager();
    if (!ssm.HasRegions()) {
        DisplayError("No song structure regions defined.", this);
        return;
    }

    int namedCount = 0;
    for (size_t i = 0; i < ssm.GetRegionCount(); ++i) {
        if (!ssm.GetRegion(i).name.empty()) {
            namedCount++;
        }
    }
    if (namedCount == 0) {
        DisplayError("No named song regions to export.", this);
        return;
    }

    wxDirDialog dd(this,
                   "Select Folder for Exported Sequences",
                   CurrentDir,
                   wxDD_DEFAULT_STYLE);

    if (dd.ShowModal() != wxID_OK) {
        return;
    }

    wxString outputDir = dd.GetPath();

    wxProgressDialog progress("Exporting Song Regions",
                              "Starting export...",
                              namedCount,
                              this,
                              wxPD_APP_MODAL | wxPD_AUTO_HIDE | wxPD_CAN_ABORT | wxPD_ELAPSED_TIME);
    progress.Show();

    int exported = 0;
    int failed = 0;

    for (size_t i = 0; i < ssm.GetRegionCount(); ++i) {
        const SongStructureRegion& region = ssm.GetRegion(i);
        if (region.name.empty()) continue;

        wxString safeName = SanitizeFilename(region.name);
        if (safeName.empty()) {
            safeName = wxString::Format("region_%zu", i + 1);
        }

        wxFileName outFile(outputDir, safeName + ".xsq");
        int suffix = 2;
        while (outFile.FileExists()) {
            outFile.SetName(safeName + wxString::Format("_%d", suffix++));
        }

        wxString outputPath = outFile.GetFullPath();

        progress.Update(exported, wxString::Format("Exporting: %s", wxString::FromUTF8(region.name)));
        if (progress.WasCancelled()) {
            break;
        }

        std::string err = DoExportSongRegion(region.startTimeMS, region.endTimeMS, region.name, outputPath);
        if (!err.empty()) {
            spdlog::error("ExportAllSongRegions: failed to export '{}': {}", region.name, err);
            failed++;
        } else {
            exported++;
        }
    }

    progress.Update(namedCount);

    if (failed > 0) {
        DisplayError(wxString::Format("Exported %d regions, %d failed. Check log for details.", exported, failed).ToStdString(), this);
    } else {
        SetStatusText(wxString::Format("Exported %d song regions to %s", exported, outputDir));
    }
}
