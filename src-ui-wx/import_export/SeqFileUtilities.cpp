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
#include "settings/XLightsConfigAdapter.h"
#include <wx/regex.h>
#include <wx/tokenzr.h>
#include <wx/wxcrt.h> // wxAtoi — MSVC needs it explicitly (macOS PCH masks the miss)
#include <wx/uri.h>
#include <wx/wfstream.h>
#include <wx/zipstrm.h>

#include <pugixml.hpp>

#include "sequencer/BufferPanel.h"
#include "import_export/ConvertLogDialog.h"
#include "render/DataLayer.h"
#include "effects/EffectAssist.h"
#include "utils/ExternalHooks.h"
#include "import_export/FileConverter.h"
#include "render/FontManager.h"
#include "layout/HousePreviewPanel.h"
#include "import_export/LMSImportChannelMapDialog.h"
#include "import_export/LOREdit.h"
#include "layout/ModelPreview.h"
#include "app-shell/SaveChangesDialog.h"
#include "diagnostics/SearchPanel.h"
#include "sequencer/SelectPanel.h"
#include "sequencer/SeqSettingsDialog.h"
#include "media/SequenceVideoPanel.h"
#include "import_export/SuperStarImportDialog.h"
#include "UtilFunctions.h"
#include "shared/utils/wxUtilities.h"
#include "import_export/VSAFile.h"
#include "layout/ViewsModelsPanel.h"
#include "import_export/VsaImportDialog.h"
#include "import_export/xLightsImportChannelMapDialog.h"
#include "render/SequenceMedia.h"
#include "render/SequenceElementCommands.h"
#include "automation/AutomationConsent.h"
#include "render/SeqMediaMigration.h"
#include "media/MediaCompatibility.h"
#include "media/VideoTranscoder.h"
#include "utils/FileUtils.h"
#include <set>
#include <utility>
#include <wx/textdlg.h>
#include <wx/richmsgdlg.h>
#include <wx/checkbox.h>
#include <wx/textctrl.h>
#include <wx/progdlg.h>
#include <wx/filename.h>
#include "xLightsVersion.h"
#include "utils/ShowAutosave.h"
#include "utils/Parallel.h"
#include "models/DMX/DmxModel.h"
#include "models/ModelGroup.h"
#include "sequencer/MainSequencer.h"

#include "render/SequencePackage.h"
#include "import_export/Vixen3.h"
#include "effects/BarsEffect.h"
#include "effects/ButterflyEffect.h"
#include "effects/CurtainEffect.h"
#include "effects/FireEffect.h"
#include "effects/GarlandsEffect.h"
#include "effects/MeteorsEffect.h"
#include "effects/PinwheelEffect.h"
#include "effects/SnowflakesEffect.h"
#include "effects/SpiralsEffect.h"

#include "xLightsApp.h"
#include "xLightsMain.h"
#include "app-shell/Collaboration.h"
#include "shared/utils/wxUtilities.h"

#include <log.h>
void xLightsFrame::AddAllModelsToSequence()
{
    // No view was picked in the New Sequence wizard or preferences, so give
    // the master view a more useful starting order than raw name order:
    // whole-house/large groups first (biggest first), then individual models
    // by name -- the same as Display Elements' "By Name But Groups At Top by
    // Size" sort.
    wxArrayString groups;
    wxArrayString modelsOnly;
    for (auto& it : AllModels) {
        Model* model = it.second;
        if (_sequenceElements.ElementExists(model->GetName(), 0)) {
            continue;
        }
        if (model->GetDisplayAs() == DisplayAsType::ModelGroup) {
            groups.push_back(model->GetName());
        } else {
            modelsOnly.push_back(model->GetName());
        }
    }

    std::sort(groups.begin(), groups.end(), [this](const wxString& s1, const wxString& s2) {
        ModelGroup* mg1 = dynamic_cast<ModelGroup*>(AllModels.GetModel(s1.ToStdString()));
        ModelGroup* mg2 = dynamic_cast<ModelGroup*>(AllModels.GetModel(s2.ToStdString()));
        size_t count1 = mg1 != nullptr ? mg1->ModelNames().size() : 0;
        size_t count2 = mg2 != nullptr ? mg2->ModelNames().size() : 0;
        return count1 > count2;
    });
    modelsOnly.Sort(wxStringNumberAwareStringCompare);

    std::string models_to_add;
    bool first_model = true;
    for (const auto& arr : { groups, modelsOnly }) {
        for (const auto& name : arr) {
            if (!first_model) {
                models_to_add += ",";
            }
            models_to_add += name.ToStdString();
            first_model = false;
        }
    }

    _sequenceElements.AddMissingModelsToSequence(models_to_add);
}

bool xLightsFrame::NewSequence(const std::string& media, uint32_t durationMS, uint32_t frameMS, const std::string& defView, std::string* why)
{
    auto fail = [why](const std::string& reason, bool userCancelled = false) {
        spdlog::log(userCancelled ? spdlog::level::info : spdlog::level::warn, "Sequence not created: {}", reason);
        if (why != nullptr) {
            *why = reason;
        }
        return false;
    };
    if (readOnlyMode) {
        DisplayError("Sequences cannot be created in read only mode!", this);
        return fail("Sequences cannot be created in read only mode.");
    }

    // close any open sequences
    if (!CloseSequence()) {
        return fail("The sequence that is open could not be closed (see the log).");
    }

    bool wizardactive;
    if (media.empty() && durationMS == 0) {
        wizardactive = true;
    } else {
        wizardactive = false;
    }

    // assign global xml file object
    CurrentSeqXmlFile = new SequenceFile(ToStdString(CurrentDir), frameMS);
    WatchSequenceAudio(CurrentSeqXmlFile);

    if (_modelBlendDefaultOff) {
        CurrentSeqXmlFile->setSupportsModelBlending(false);
    }

    if (wizardactive) {
        CurrentSeqXmlFile->SetSequenceDuration(GetDefaultSeqDurationSeconds());
        // Timing becomes the frame interval and is divided by, so a stored 0
        // would be worse than a bad duration.
        if (const int ms = GetDefaultSeqTimingMS(); ms > 0) {
            CurrentSeqXmlFile->SetSequenceTiming(std::to_string(ms) + " ms");
        }
    }

    SeqSettingsDialog setting_dlg(this, CurrentSeqXmlFile, &_sequenceElements, mediaDirectories, wxT(""), _defaultSeqView, wizardactive, media, durationMS);
    int ret_code = wxID_ANY;
    if(wizardactive) {
        setting_dlg.Fit();
        // The wizard edits CurrentSeqXmlFile in place; an automation request or queued
        // batch render serviced by its modal loop must not close/replace it underneath us.
        SequenceBusyScope busy(this, "New Sequence");
        ret_code = setting_dlg.ShowModal();
    }
    if (wizardactive && ret_code == wxID_CANCEL) {
        delete CurrentSeqXmlFile;
        CurrentSeqXmlFile = nullptr;
        return fail("Cancelled in the new sequence wizard.", true);
    } else {
        if (CurrentSeqXmlFile->GetMedia() != nullptr) {
            if (CurrentSeqXmlFile->GetMedia()->GetFrameInterval() < 0) {
                CurrentSeqXmlFile->GetMedia()->SetFrameInterval(CurrentSeqXmlFile->GetFrameMS());
            }
        }
    }
    // Flip to sequencer tab
    Notebook1->SetSelection(Notebook1->GetPageIndex(PanelSequencer));

    // load media if available
    if (CurrentSeqXmlFile->GetSequenceType() == "Media" && CurrentSeqXmlFile->HasAudioMedia()) {
        SetMediaFilename(CurrentSeqXmlFile->GetMedia()->FileName());
    }

    wxString mss = CurrentSeqXmlFile->GetSequenceTiming();
    int ms = atoi(mss.c_str());

    spdlog::info("New sequence created Type {} Timing {}ms.", CurrentSeqXmlFile->GetSequenceType(), ms);

    // Build a minimal empty document for LoadSequencer (new sequence has no XML to load)
    pugi::xml_document emptyDoc;
    auto root = emptyDoc.append_child("xsequence");
    root.append_attribute("FixedPointTiming") = "1";
    root.append_attribute("ModelBlending") = CurrentSeqXmlFile->supportsModelBlending() ? "true" : "false";
    root.append_child("DisplayElements");
    root.append_child("ElementEffects");

    LoadSequencer(*CurrentSeqXmlFile, emptyDoc);
    CurrentSeqXmlFile->SetSequenceLoaded(true);
    {
        // Part of creating the document, not an edit to undo.
        NewElementsRecorder recorder(_sequenceElements, "New Sequence", false);
        CurrentSeqXmlFile->ApplyPendingTimings(this);
        if (_sequenceElements.GetNumberOfTimingElements() == 0) {
            std::string new_timing = "New Timing";
            CurrentSeqXmlFile->AddNewTimingSection(new_timing, this);
            _sequenceElements.AddTimingToAllViews(new_timing);
        }
    }
    if (_sequenceElements.GetNumberOfTimingElements() > 0) {
        _sequenceElements.GetTimingElement(0)->SetActive(true);
    }
    MenuItem_File_SaveAs_Sequence->Enable(true);
    UpdateSaveCommands();
    MenuItem_File_Close_Sequence->Enable(true);
    MenuItem_File_Export_Video->Enable(true);
    MenuItem_PackageSequence->Enable(true);
    MenuItem_GenerateLyrics->Enable(true);
    MenuItem_ExportEffects->Enable(true);
    MenuItem_ImportEffects->Enable(true);
    MenuItem_PurgeRenderCache->Enable(true);
    if (revertToMenuItem) revertToMenuItem->Enable(true);

    unsigned int max = GetMaxNumChannels();
    size_t memRequired = std::max(CurrentSeqXmlFile->GetSequenceDurationMS(), mMediaLengthMS) / ms;
    memRequired *= max;
    memRequired /= 1024; // ->kb
    memRequired /= 1024; // ->mb
    if (memRequired > (GetPhysicalMemorySizeMB() - 1024) && (_promptBatchRenderIssues || (!_renderMode && !_checkSequenceMode))) {
        DisplayWarning(wxString::Format("The setup requires a large amount of memory (%lu MB) which could result in performance issues.", (unsigned long)memRequired), this);
    }

    if ((max > _seqData.NumChannels()) ||
        (CurrentSeqXmlFile->GetSequenceDurationMS() / ms) > (long)_seqData.NumFrames()) {
        ReinitSeqData(max, mMediaLengthMS / ms, ms);
    } else {
        ReinitSeqData(max, CurrentSeqXmlFile->GetSequenceDurationMS() / ms, ms);
    }
    _framesIncomplete = false; // a new sequence has nothing to render yet

    // we can render now the sequence data buffers are initialised
    if (ret_code == NEEDS_RENDER) {
        RenderAll();
    }

    StartOutputTimer();
    displayElementsPanel->Initialize();
    std::string view = setting_dlg.GetView();
    if (defView != "" && (defView == "All Models" || defView == "Empty" || displayElementsPanel->HasView(defView))) {
        view = defView;
    }
    bool isEffect = CurrentSeqXmlFile->GetSequenceType() == "Effect";
    if (isEffect) {
        displayElementsPanel->SelectView("Master View");
    } else if (view == "All Models") {
        AddAllModelsToSequence();
        displayElementsPanel->SelectView("Master View");
    } else if (view != "Empty") {
        displayElementsPanel->SelectView(view);
    }
    mainSequencer->ViewChoice->Show(!isEffect);
    mainSequencer->ViewLabel->Show(!isEffect);
    mainSequencer->Layout();
    displayElementsPanel->SetEffectSequenceMode(isEffect);

    SetAudioControls();
    Notebook1->SetSelection(Notebook1->GetPageIndex(PanelSequencer));

    if (isEffect) {
        // Auto-open Display Elements panel so user can add models
        wxCommandEvent evt;
        ShowDisplayElements(evt);
    }
    return true;
}

static wxFileName mapFileName(const wxFileName& orig)
{
    if (orig.GetDirCount() == 0) {
        // likely a filename from windows on Mac/Linux or vice versa
        int idx = orig.GetFullName().Last('\\');
        if (idx == -1) {
            idx = orig.GetFullName().Last('/');
        }
        if (idx != -1) {
            return wxFileName(orig.GetFullName().Left(idx),
                              orig.GetFullName().Right(orig.GetFullName().Length() - idx - 1));
        }
    }
    return orig;
}

void xLightsFrame::SetPanelSequencerLabel(const std::string& sequence)
{
    PanelSequencer->SetLabel("XLIGHTS_SEQUENCER_TAB:" + sequence);
}

bool xLightsFrame::OpenSequence(const wxString& passed_filename, ConvertLogDialog* plog, const wxString &rp, bool skipFseqData, std::string* why)
{
    auto fail = [why](const std::string& reason, bool userCancelled = false) {
        spdlog::log(userCancelled ? spdlog::level::info : spdlog::level::warn, "Sequence not opened: {}", reason);
        if (why != nullptr) {
            *why = reason;
        }
        return false;
    };
    if (why != nullptr) {
        why->clear();
    }
    _openingSequence = nullptr;
    FileUtils::ClearNonExistentFiles();
    _sequenceElements.GetSequenceMedia().ClearRelocations();

    bool loaded_fseq = false;
    wxString filename;
    wxString wildcards = "xLights Sequence files (*.xsq;*.xml)|*.xsq;*.xml|Old xLights Sequence files (*.xml)|*.xml|FSEQ files (*.fseq)|*.fseq|Sequence Backups (*.xbkp)|*.xbkp";
    if (passed_filename.IsEmpty()) {
        filename = wxFileSelector("Choose sequence file to open", GetLastSequenceDialogDir(), wxEmptyString, "*.xsq", wildcards, wxFD_OPEN | wxFD_FILE_MUST_EXIST);
        if (!filename.empty()) {
            SetLastSequenceDialogDir(wxFileName(filename).GetPath());
        }
    } else {
        filename = passed_filename;
    }
    spdlog::debug("Opening File: {}", ToStdString(filename));
    if (!filename.empty()) {
        if (filename.Contains(XLIGHTS_RGBEFFECTS_FILE) || filename.Contains(XLIGHTS_NETWORK_FILE) || filename.Contains(XLIGHTS_KEYBINDING_FILE)) {
            if ((!_renderMode && !_checkSequenceMode) || _promptBatchRenderIssues) {
                wxMessageBox("the 'xlights_rgbeffects.xml', 'xlights_networks.xml' or 'xlights_keybindings.xml' files are not valid sequence files", "Error");
            }
            return fail("The 'xlights_rgbeffects.xml', 'xlights_networks.xml' or 'xlights_keybindings.xml' files are not sequence files.");
        }

        if (!ConfirmOpenSequenceOpenElsewhere(rp.IsEmpty() ? filename : rp)) {
            return fail("Cancelled: the sequence is open on another install sharing the show folder.", true);
        }

        // close any open sequences
        // The file to open may be the autosave of the one being closed, which discarding
        // its changes would otherwise remove.
        _autosaveToKeep = filename;
        if (!CloseSequence()) {
            return fail("The sequence that is open could not be closed (see the log).");
        }

        // The prompts below (missing models, media, old versions) run nested event
        // loops while the elements are being loaded, and on macOS the menu bar stays
        // live in them; a File > Close there would free the sequence under this open.
        SequenceBusyScope busy(this, "Open Sequence");

        if (wxFileName(filename).GetExt().Lower() == "xbkp" && ((!_renderMode && !_checkSequenceMode) || _promptBatchRenderIssues)) {
            wxMessageBox("NOTE: When you save this .xbkp file it will save as a .xsq file overwriting any existing sequence .xsq file", "Warning");
        }

        if (rp.IsEmpty()) {
            // check if there is a autosave backup file which is newer than the file we have been asked to open
            if (!_renderMode && !_checkSequenceMode && wxFileName(filename).GetExt().Lower() != "xbkp" && wxFileName(filename).GetExt().Lower() != "fseq") {
                const wxFileName xx(filename);
                const wxFileName autosave(ShowAutosave::SequenceAutosavePath(xx.GetLongPath().ToStdString()));
                OfferAutosaveRecovery(filename.ToStdString(), autosave.GetFullPath().ToStdString(), "this sequence", true);
            }
        }
        wxStopWatch sw; // start a stopwatch timer

        wxFileName selected_file(filename);
        SetPanelSequencerLabel(selected_file.GetName().ToStdString());
        wxFileName xml_file = selected_file;
        
        if (rp.IsEmpty()) {
            // A backup asked for by name is opened even when its .xsq is there too.
            const bool openBackup = xml_file.GetExt().Lower() == "xbkp" && FileExists(xml_file);
            if (xml_file.GetExt() != "xml" && !openBackup) {
                xml_file.SetExt("xsq");
                // maybe the filename has not changed
                if (!FileExists(xml_file)) {
                    // xsq not found ... maybe it is xbkp
                    xml_file.SetExt("xbkp");
                    if (!FileExists(xml_file)) {
                        xml_file.SetExt("xml");
                    }
                }
            }
        }
        wxFileName media_file;

        wxFileName fseq_file = selected_file;
        fseq_file.SetExt("fseq");

        wxFileName fseq_file_SEQ_fold = selected_file;
        fseq_file_SEQ_fold.SetExt("fseq");

        // Only Look for FSEQ file in FSEQ FOLDER, if folder are unlinked
        if (wxFileName(fseqDirectory) != wxFileName(showDirectory)) {
            ObtainAccessToURL(fseqDirectory);
            fseq_file.SetPath(fseqDirectory);
            if (!FileExists(fseq_file)) {
                // no FSEQ file found in FSEQ Folder, look for it next to the SEQ File
                if (FileExists(fseq_file_SEQ_fold)) {
                    // if found, move file to fseq folder
                    spdlog::debug("Moving FSEQ File: '{}' to '{}'", ToStdString(fseq_file_SEQ_fold.GetPath()), ToStdString(fseq_file.GetPath()));
                    wxRenameFile(fseq_file_SEQ_fold.GetFullPath(), fseq_file.GetFullPath());
                }
            } else {
                // if FSEQ File is Found in FSEQ Folder, remove old file next to the Seq File
                /***************************/
                // TODO: Maybe remove this if Keith/Gil/Dan think it's bad - Scott
                if (FileExists(fseq_file_SEQ_fold)) {
                    // remove FSEQ file next to seg file
                    spdlog::debug("Deleting old FSEQ File: '{}'", ToStdString(fseq_file_SEQ_fold.GetPath()));
                    wxRemoveFile(fseq_file_SEQ_fold.GetFullPath()); //
                }
            }
        }

        xlightsFilename = fseq_file.GetFullPath(); // this need to be set , as it is checked when saving is triggered

        // skipFrameData still reads the header, so _seqData ends up sized exactly as a
        // full read would leave it -- only the frame decompression is skipped.
        auto readFseqData = [&](bool skipFrameData) {
            spdlog::debug("Opening FSEQ File at: '{}'{}", fseq_file.GetFullPath().ToStdString(),
                          skipFrameData ? " (header only, frames are about to be re-rendered)" : "");
            if (plog != nullptr) {
                plog->Show(true);
            }
            std::string mf;
            ConvertParameters read_params(xlightsFilename,                        // input filename
                                          _seqData,                               // sequence data object
                                          &_outputManager,                        // global network info
                                          ConvertParameters::READ_MODE_LOAD_MAIN, // file read mode
                                          this,                                   // xLights main frame
                                          nullptr,
                                          plog,
                                          &mf); // media filename
            read_params.skip_frame_data = skipFrameData;

            FileConverter::ReadFalconFile(read_params);
            NoteSavedRender();
            _fseqLoadProblem = read_params.load_problem;
            _framesIncomplete = skipFrameData || !_fseqLoadProblem.empty();
            if (!_fseqLoadProblem.empty()) {
                ShowProblem(_fseqLoadProblem);
            }
            if (mf != "") {
                media_file = mapFileName(wxFileName::FileName(mf));
            }
            DisplayXlightsFilename(xlightsFilename);
            SeqBaseChannel = 1;
            SeqChanCtrlBasic = false;
            SeqChanCtrlColor = false;
            loaded_fseq = true;

            spdlog::debug("    Fseq file loaded.");
            spdlog::debug("        Channels {}", _seqData.NumChannels());
            spdlog::debug("        Frame Time {}", _seqData.FrameTime());
            spdlog::debug("        Frames {}", _seqData.NumFrames());
            spdlog::debug("        Length {}", _seqData.TotalTime());
        };

        // load the fseq data file if it exists
        const bool fseq_exists = FileExists(fseq_file);
        if (!FileExists(xml_file)) {
            // These frames are all there is, no render can replace them.
            skipFseqData = false;
        }
        if (fseq_exists) {
            // The whole buffer is cleared before the re-render, so the frame
            // data would be discarded. Canvas mode is the exception -- it augments the
            // existing fseq -- but the render mode isn't known until the xml is parsed
            // below, so that case reads the frames there instead.
            readFseqData(skipFseqData);
        } else {
            spdlog::debug("Could not Find FSEQ File at: '{}'", ToStdString(fseq_file.GetFullPath()));
        }
        
        wxFileName realPath = rp;
        if (rp.IsEmpty()) {
            realPath = xml_file;
        }

        // assign global xml file object
        CurrentSeqXmlFile = new SequenceFile(ToStdString(xml_file.GetFullPath()));
        _openingSequence = CurrentSeqXmlFile;
        WatchSequenceAudio(CurrentSeqXmlFile);

        // open the xml file so we can see if it has media
        auto loadDoc = CurrentSeqXmlFile->Open(GetShowDirectory(), false, ToStdString(realPath.GetFullPath()));

        // Check if sequence was created with a very old version of xLights
        if (loadDoc.has_value() && !CurrentSeqXmlFile->GetVersion().empty() &&
            IsVersionOlder("2020.01", CurrentSeqXmlFile->GetVersion())) {
            spdlog::warn("Sequence '{}' was last saved with xLights {} which is no longer directly supported.",
                         CurrentSeqXmlFile->GetName(), CurrentSeqXmlFile->GetVersion());
            if ((!_renderMode && !_checkSequenceMode) || _promptBatchRenderIssues) {
                if (wxMessageBox(
                    wxString::Format("This sequence was last saved with xLights %s which is no longer directly supported.\n\n"
                                     "To properly migrate this sequence, please first open and save it using a version of xLights from 2025.\n\n"
                                     "If you continue loading, effects may render very differently than expected.\n\n"
                                     "Do you want to continue loading anyway?",
                                     CurrentSeqXmlFile->GetVersion()),
                    "Old Sequence Version",
                    wxYES_NO | wxNO_DEFAULT | wxICON_WARNING) == wxNO) {
                    const std::string oldVersion = CurrentSeqXmlFile->GetVersion();
                    delete CurrentSeqXmlFile;
                    CurrentSeqXmlFile = nullptr;
                    return fail("Cancelled: the sequence was last saved with xLights " + oldVersion + ", which is no longer directly supported.", true);
                }
            }
        }

        // Canvas mode renders on top of the existing fseq rather than erasing it
        // (see RenderIseqData), so it needs the frame data the skip above passed over.
        if (skipFseqData && fseq_exists && CurrentSeqXmlFile->IsCanvasMode()) {
            spdlog::debug("Sequence is canvas mode, loading the FSEQ frame data after all.");
            readFseqData(false);
        }

        // A save left this fseq as it was: its frames are shown until a render replaces them,
        // but not saved or exported as those of the sequence.
        const bool fseqOutdated = loaded_fseq && CurrentSeqXmlFile->IsFseqOutdated(xlightsFilename.utf8_string());
        if (fseqOutdated) {
            _framesIncomplete = true;
        } else if (loaded_fseq && !_framesIncomplete) {
            CurrentSeqXmlFile->SetOutdatedFseqs({}); // it was written again since
        }

        _renderCache.SetSequence(renderCacheDirectory, CurrentSeqXmlFile->GetName());

        // if fseq didn't have media check xml
        if (CurrentSeqXmlFile->GetMediaFile() != "") {
            media_file = mapFileName(wxString(CurrentSeqXmlFile->GetMediaFile()));
            ObtainAccessToURL(media_file.GetFullPath().ToStdString());
        }

        if (media_file.GetName() != "") {
            spdlog::debug("Media file from sequence: '{}'", media_file.GetFullPath().ToStdString());

            // double-check file existence
            if (!FileExists(media_file) || !wxFileName(media_file).IsFileReadable()) {
                wxFileName detect_media(media_file);

                // search media directory
                for (auto& mediaDirectory : mediaDirectories) {
                    detect_media.SetPath(mediaDirectory);
                    if (FileExists(detect_media)) {
                        media_file = detect_media;
                        ObtainAccessToURL(media_file.GetFullPath().ToStdString());
                        break;
                    } else {
                        // search selected file directory
                        detect_media.SetPath(selected_file.GetPath());
                        if (FileExists(detect_media)) {
                            media_file = detect_media;
                            ObtainAccessToURL(media_file.GetFullPath().ToStdString());
                            break;
                        }
                    }
                }
                spdlog::debug("    Did not exist, attepting to map to: '{}'", media_file.GetFullPath().ToStdString());
            }

            // search for missing media file in media directory and show directory
            if (!FileExists(media_file) || !wxFileName(media_file).IsFileReadable()) {
                wxFileName detect_media(selected_file);
                detect_media.SetExt("mp3");

                // search media directory
                for (auto& mediaDirectory : mediaDirectories) {
                    detect_media.SetPath(mediaDirectory);
                    if (FileExists(detect_media)) {
                        media_file = detect_media;
                        ObtainAccessToURL(media_file.GetFullPath().ToStdString());
                        break;
                    } else {
                        // search selected file directory
                        detect_media.SetPath(selected_file.GetPath());
                        if (FileExists(detect_media)) {
                            media_file = detect_media;
                            ObtainAccessToURL(media_file.GetFullPath().ToStdString());
                            break;
                        }
                    }
                }
                spdlog::debug("    Still did not exist, attepting to map to: '{}'", media_file.GetFullPath().ToStdString());
            }

            // search for missing media file in the show directory one folder deep
            if (!FileExists(media_file) || !wxFileName(media_file).IsFileReadable()) {
                wxFileName detect_audio(CurrentSeqXmlFile->GetMediaFile());
                wxDir audDirectory;
                wxString audFile;
                audDirectory.Open(GetShowDirectory());
                bool fcont = audDirectory.GetFirst(&audFile, wxEmptyString, wxDIR_DIRS);
                while (fcont) {
                    if (audFile != "Backup") {
                        // search directory
                        detect_audio.SetPath(GetShowDirectory() + GetPathSeparator() + audFile);
                        if (FileExists(detect_audio)) {
                            media_file = detect_audio;
                            ObtainAccessToURL(media_file.GetFullPath().ToStdString());
                            break;
                        }
                    }
                    fcont = audDirectory.GetNext(&audFile);
                }
                spdlog::debug("    Still did not exist, attepting to map to: '{}'", media_file.GetFullPath().ToStdString());
            }
        }

        // if fseq had media update xml
        wxString mfFP = media_file.GetFullPath();
        if (!mfFP.empty() && !CurrentSeqXmlFile->HasAudioMedia() && FileExists(mfFP) && media_file.IsFileReadable()) {
            CurrentSeqXmlFile->SetMediaFile(GetShowDirectory(), mfFP, true);
            int length_ms = CurrentSeqXmlFile->GetMedia()->LengthMS();
            CurrentSeqXmlFile->SetSequenceDurationMS(length_ms);
            playAnimation = false;
        } else {
            playAnimation = true;
        }

        if (CurrentSeqXmlFile->WasConverted()) {
            spdlog::debug("Loaded Sequence was Converted, need to check settings");
            // abort any in progress render ... as it may be using any already open media
            bool aborted = false;
            if (CurrentSeqXmlFile->GetMedia() != nullptr) {
                aborted = AbortRender();
            }

            SeqSettingsDialog setting_dlg(this, CurrentSeqXmlFile, &_sequenceElements, mediaDirectories, wxT("V3 file was converted. Please check settings!"), wxEmptyString);
            setting_dlg.Fit();
            int ret_code = setting_dlg.ShowModal();

            if (ret_code == NEEDS_RENDER || aborted) {
                RenderAll();
            }

            if (CurrentSeqXmlFile->GetMedia() != nullptr && CurrentSeqXmlFile->GetMedia()->GetFrameInterval() < 0) {
                CurrentSeqXmlFile->GetMedia()->SetFrameInterval(CurrentSeqXmlFile->GetFrameMS());
            }
            SetAudioControls();
        }

        wxString mss = CurrentSeqXmlFile->GetSequenceTiming();
        int ms = atoi(mss.c_str());
        spdlog::debug("Sequence Timing: {}", ms);
        Notebook1->SetSelection(Notebook1->GetPageIndex(PanelSequencer));
        bool loaded_xml = loadDoc.has_value() && SeqLoadXlightsFile(*CurrentSeqXmlFile, *loadDoc, true);

        unsigned int numChan = GetMaxNumChannels();
        size_t memRequired = std::max(CurrentSeqXmlFile->GetSequenceDurationMS(), mMediaLengthMS) / ms;
        memRequired *= numChan;
        memRequired /= 1024; // ->kb
        memRequired /= 1024; // ->mb
        if (memRequired > (GetPhysicalMemorySizeMB() - 1024) && (_promptBatchRenderIssues || (!_renderMode && !_checkSequenceMode))) {
            DisplayWarning(wxString::Format("The setup requires a large amount of memory (%lu MB) which could result in performance issues.", (unsigned long)memRequired), this);
        }

        spdlog::debug("Sequence Num Channels: {} or {}", numChan, _seqData.NumChannels());
        spdlog::debug("Sequence Num Frames: {}", (int)(CurrentSeqXmlFile->GetSequenceDurationMS() / ms));

        if ((roundTo4(numChan) != _seqData.NumChannels()) || (loaded_xml && _seqData.FrameTime() != (unsigned int)ms) ||
            (CurrentSeqXmlFile->GetSequenceDurationMS() / ms) > (long)_seqData.NumFrames()) {
            if (_seqData.NumChannels() > 0) {
                if (roundTo4(numChan) != _seqData.NumChannels()) {
                    spdlog::warn("Fseq file had {} channels but sequence has {} channels so dumping the fseq data.", _seqData.NumChannels(), numChan);
                } else if (loaded_xml && _seqData.FrameTime() != (unsigned int)ms) {
                    spdlog::warn("Fseq file had a frame every {} ms but sequence has one every {} ms so dumping the fseq data.", _seqData.FrameTime(), ms);
                } else {
                    if ((CurrentSeqXmlFile->GetSequenceDurationMS() / ms) > (long)_seqData.NumFrames()) {
                        spdlog::warn("Fseq file had {} frames but sequence has {} frames so dumping the fseq data.",
                                     _seqData.NumFrames(),
                                     CurrentSeqXmlFile->GetSequenceDurationMS() / ms);
                    }
                }
            }
            ReinitSeqData(numChan, mMediaLengthMS / ms, ms);
        } else if (!loaded_fseq) {
            ReinitSeqData(numChan, CurrentSeqXmlFile->GetSequenceDurationMS() / ms, ms);
        }

        spdlog::debug("Initializing Display Elements");
        displayElementsPanel->Initialize();

        // if we loaded the fseq but not the xml then we need to populate views
        if (!CurrentSeqXmlFile->IsOpen()) {
            // SeqLoadXlightsFile/LoadSequencer was never called, so _viewsManager may not be set
            _sequenceElements.SetViewsManager(GetViewsManager());
            NewElementsRecorder recorder(_sequenceElements, "New Sequence", false);
            std::string new_timing = "New Timing";
            CurrentSeqXmlFile->AddNewTimingSection(new_timing, this);
            _sequenceElements.AddTimingToAllViews(new_timing);
            AddAllModelsToSequence();
            displayElementsPanel->SelectView("Master View");
        }

        spdlog::debug("Starting timers");
        StartOutputTimer();
        if (loaded_fseq) {
            GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "LayoutPanel::HandleLayoutKey::OpenSequence");
        } else if (!loaded_xml) {
            SetStatusText(wxString::Format("Failed to load: '%s'.", filename));
            return fail(CurrentSeqXmlFile->GetLoadError().empty() ? std::string("The sequence could not be loaded (see the log).") : CurrentSeqXmlFile->GetLoadError());
        }

        float elapsedTime = sw.Time() / 1000.0; // msec => sec
        if (!_fseqLoadProblem.empty()) {
            SetStatusTextWarning(wxString::FromUTF8(_fseqLoadProblem));
        } else if (fseqOutdated) {
            SetStatusTextWarning(_("The FSEQ file is older than the sequence, so the lights show an earlier version. Render All and save to update it."));
        } else {
            SetStatusText(wxString::Format("'%s' loaded in %4.3f sec.", filename, elapsedTime));
        }
        SetTitle(xlights_base_name + xlights_qualifier + " - " + filename);

        // Check media compatibility with AVFoundation/AudioToolbox
        if (loaded_xml && !_renderMode && !_checkSequenceMode) {
            CheckMediaCompatibility(false);
        }

        bool isEffect = CurrentSeqXmlFile->GetSequenceType() == "Effect";
        mainSequencer->ViewChoice->Show(!isEffect);
        mainSequencer->ViewLabel->Show(!isEffect);
        mainSequencer->Layout();
        displayElementsPanel->SetEffectSequenceMode(isEffect);
        if (isEffect) {
            displayElementsPanel->SelectView("Master View");
        }

        EnableSequenceControls(true);
        Notebook1->SetSelection(Notebook1->GetPageIndex(PanelSequencer));

        AddToMRU(filename);
        UpdateRecentFilesList(false);
        UpdatePresence();

        if (!_renderMode && !_checkSequenceMode && CurrentSeqXmlFile != nullptr) {
            if (!IsSequenceInShowDir(CurrentSeqXmlFile->GetFullPath())) {
                wxMessageBox(_("This sequence is located outside the current show directory.\n\nYou will not be able to save changes directly using Save. You must use Save As to save it within the show directory."),
                             _("Sequence Outside Show Directory"), wxOK | wxICON_INFORMATION, this);
            }
        }

        if (CurrentSeqXmlFile == nullptr) {
            return fail("The sequence was closed while it was opening.");
        }
        // Only the FSEQ data loaded. That is the open that was asked for when it
        // is an .fseq with no sequence beside it; otherwise it is an empty
        // stand-in that a save would write over the real sequence.
        const bool xmlBesideFseq = xml_file.GetExt().Lower() != "fseq" && FileExists(xml_file);
        if (!loaded_xml && (selected_file.GetExt().Lower() != "fseq" || xmlBesideFseq)) {
            return fail("The sequence could not be loaded, only its FSEQ data: " +
                        (CurrentSeqXmlFile->GetLoadError().empty() ? std::string("see the log.") : CurrentSeqXmlFile->GetLoadError()));
        }
        return true;
    }
    return fail("No sequence file was chosen.", true);
}

seqmedia::VideoConversionResult xLightsFrame::ConvertIncompatibleVideos(const std::vector<MediaCompatibilityIssue>& issues)
{
    // The transcode + effect-rewrite work lives in core so the automation API
    // can run it headlessly; this wrapper only supplies the progress dialog
    // and reports the outcome.
    bool userCancelled = false;
    wxProgressDialog progDlg("Converting video files",
                             "Preparing...", 1000, this,
                             wxPD_APP_MODAL | wxPD_AUTO_HIDE | wxPD_CAN_ABORT |
                             wxPD_ELAPSED_TIME | wxPD_ESTIMATED_TIME);
    progDlg.SetSize(wxSize(520, -1));
    wxString baseMsg;

    auto onFile = [&](size_t index, size_t count, const std::string& source) -> bool {
        baseMsg = wxString::Format("Converting %s (%zu of %zu)...",
                                   std::filesystem::path(source).filename().string(),
                                   index + 1, count);
        bool cont = progDlg.Update(0, baseMsg);
        if (!cont) userCancelled = true;
        return cont;
    };
    auto onFrame = [&](int frame, int total) -> bool {
        if (userCancelled) return false;
        int pct = 0;
        if (total > 0) {
            pct = (int)((double)frame / total * 1000.0);
            if (pct > 999) pct = 999;
        } else {
            pct = (frame % 1000);
        }
        bool cont = progDlg.Update(pct, baseMsg + wxString::Format(" frame %d", frame));
        if (!cont) userCancelled = true;
        return cont;
    };

    auto result = seqmedia::ConvertIncompatibleVideos(_sequenceElements, issues, onFile, onFrame);
    progDlg.Update(1000);

    if (result.gifEffectsConverted > 0 && mainSequencer != nullptr && mainSequencer->PanelEffectGrid != nullptr) {
        mainSequencer->PanelEffectGrid->ForceRefresh();
    }

    if (result.cancelled) {
        wxMessageBox("Conversion cancelled. Any files already completed were left in place but the sequence was not updated.",
                     "Cancelled", wxOK | wxICON_INFORMATION, this);
        return result;
    }

    if (result.attempted == 0) {
        if (result.gifEffectsConverted > 0) {
            wxMessageBox(wxString::Format(
                            "Converted %d animated GIF Video effect(s) to Pictures effects.\n"
                            "Remember to save the sequence to persist the changes.",
                            result.gifEffectsConverted),
                         "GIF effect conversion results",
                         wxOK | wxICON_INFORMATION, this);
        }
        return result;
    }

    wxString msg = wxString::Format("Converted %d of %d file(s). %d video effect(s) updated.",
                                    result.converted, result.attempted, result.effectsUpdated);
    if (result.gifEffectsConverted > 0) {
        msg += wxString::Format("\n%d animated GIF Video effect(s) converted to Pictures effects.",
                                result.gifEffectsConverted);
    }
    if (!result.failures.empty()) {
        msg += "\n\nFailures:\n";
        for (const auto& f : result.failures) msg += "  " + f + "\n";
    }
    if (result.converted > 0 || result.gifEffectsConverted > 0) {
        msg += "\nRemember to save the sequence to persist the updated file references.";
    }
    wxMessageBox(msg, "Video conversion results",
                 wxOK | (result.failures.empty() ? wxICON_INFORMATION : wxICON_WARNING),
                 this);
    return result;
}

int xLightsFrame::ConvertGifVideoEffectsToPictures(const std::vector<MediaCompatibilityIssue>& gifIssues)
{
    int rewritten = seqmedia::ConvertGifVideoEffectsToPictures(_sequenceElements, gifIssues);
    if (rewritten > 0 && mainSequencer != nullptr && mainSequencer->PanelEffectGrid != nullptr) {
        mainSequencer->PanelEffectGrid->ForceRefresh();
    }
    return rewritten;
}

void xLightsFrame::CheckMediaCompatibility(bool manual)
{
    if (CurrentSeqXmlFile == nullptr) return;

    // The automatic post-open check is silenceable per-version; a manual
    // "Check Media..." click should always run regardless of that setting.
    if (!manual) {
        wxString suppressedVersion;
        GetXLightsConfig()->Read("xLightsSuppressMediaCompatWarnVersion", &suppressedVersion, "");
        if (suppressedVersion == xlights_version_string) return;
    }

    std::string audioFile = CurrentSeqXmlFile->GetMediaFile();
    std::vector<std::string> videoFiles = _sequenceElements.GetSequenceMedia().GetVideoFilePaths();
    auto issues = MediaCompatibility::CheckSequenceMedia(audioFile, videoFiles);
    if (issues.empty()) {
        if (manual) {
            wxMessageBox("No media compatibility issues were found.", "Check Media",
                         wxOK | wxICON_INFORMATION, this);
        }
        return;
    }
    ShowMediaCompatibilityIssues(issues, !manual);
}

seqmedia::VideoConversionResult xLightsFrame::ShowMediaCompatibilityIssues(const std::vector<MediaCompatibilityIssue>& issues, bool offerSuppress)
{
    // Build the file list once for the monospace box and the log.
    wxString fileList;
    for (const auto& issue : issues) {
        wxString type = issue.isVideo ? "Video" : "Audio";
        std::string basename = std::filesystem::path(issue.filePath).filename().string();
        fileList += wxString::Format("  %s: %s\n    Reason: %s\n", type, basename, issue.reason);
    }
    if (!fileList.empty() && fileList.Last() == '\n') {
        fileList.RemoveLast();
    }
    spdlog::warn("Media compatibility warning:\n{}", fileList.ToStdString());

    // Custom dialog: wxRichMessageDialog (=NSAlert on macOS) collapses
    // blank lines and is fixed-width, which made the multi-paragraph
    // guidance unreadable. This dialog uses system-font wxStaticText
    // for prose, a scrollable monospace wxTextCtrl for the file list
    // (in case there are many files), and a one-line monospace text
    // ctrl for the ffmpeg command so the user can copy it.
    constexpr int kWrapWidth = 660;
    wxDialog dlg(this, wxID_ANY, "Media Compatibility Warning",
                 wxDefaultPosition, wxSize(720, 560),
                 wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    wxBoxSizer* topSizer = new wxBoxSizer(wxVERTICAL);

    auto* intro = new wxStaticText(&dlg, wxID_ANY,
        "The following media files are in a format that will not render on upcoming versions of xLights:");
    intro->Wrap(kWrapWidth);
    topSizer->Add(intro, 0, wxALL, 12);

    wxTextCtrl* fileListCtrl = new wxTextCtrl(&dlg, wxID_ANY, fileList,
        wxDefaultPosition, wxSize(-1, 160),
        wxTE_MULTILINE | wxTE_READONLY | wxTE_DONTWRAP | wxBORDER_SUNKEN);
    fileListCtrl->SetFont(wxFont(wxFontInfo(11).Family(wxFONTFAMILY_TELETYPE)));
    fileListCtrl->SetInsertionPoint(0);
    // proportion=1 → grows to fill any extra vertical space when resized
    topSizer->Add(fileListCtrl, 1, wxLEFT | wxRIGHT | wxBOTTOM | wxEXPAND, 12);

    auto* advice1 = new wxStaticText(&dlg, wxID_ANY,
        "Consider re-encoding with Handbrake using H.264/H.265 (video) or AAC/MP3 (audio) for maximum compatibility and performance.");
    advice1->Wrap(kWrapWidth);
    topSizer->Add(advice1, 0, wxLEFT | wxRIGHT | wxBOTTOM, 12);

    auto* advice2 = new wxStaticText(&dlg, wxID_ANY,
        "If you need pixel-perfect lossless RGB video (the original reason for using uncompressed AVI), "
        "re-encode the source as an uncompressed RGB MOV — support for the legacy QuickTime lossless "
        "codecs (Animation/qtrle, PNG, etc.) is being dropped, so uncompressed RGB in a mov container "
        "is the recommended bit-exact format going forward. With ffmpeg:");
    advice2->Wrap(kWrapWidth);
    topSizer->Add(advice2, 0, wxLEFT | wxRIGHT | wxBOTTOM, 12);

    wxTextCtrl* cmdCtrl = new wxTextCtrl(&dlg, wxID_ANY,
        "ffmpeg -i input.avi -c:v rawvideo -pix_fmt rgb24 output.mov",
        wxDefaultPosition, wxDefaultSize,
        wxTE_READONLY | wxBORDER_SUNKEN);
    cmdCtrl->SetFont(wxFont(wxFontInfo(11).Family(wxFONTFAMILY_TELETYPE)));
    topSizer->Add(cmdCtrl, 0, wxLEFT | wxRIGHT | wxBOTTOM | wxEXPAND, 12);

    auto* note = new wxStaticText(&dlg, wxID_ANY,
        "xLights' model export dialog can also write this format directly via \"Video, lossless RGB (.mov)\".");
    note->Wrap(kWrapWidth);
    topSizer->Add(note, 0, wxLEFT | wxRIGHT | wxBOTTOM, 12);

    // If any flagged file is an animated GIF, mention that those
    // are handled by switching the owning Video effect to a
    // Pictures effect (which already plays GIFs natively) — no
    // ffmpeg transcode needed for those.
    bool anyGif = false;
    for (const auto& issue : issues) {
        if (issue.isAnimatedGif() && issue.canConvert()) {
            anyGif = true;
            break;
        }
    }
    if (anyGif) {
        auto* gifNote = new wxStaticText(&dlg, wxID_ANY,
            "Animated GIFs above will be converted from Video effects to Pictures effects "
            "(which natively play GIF animation) — no file conversion is performed for those.");
        gifNote->Wrap(kWrapWidth);
        topSizer->Add(gifNote, 0, wxLEFT | wxRIGHT | wxBOTTOM, 12);
    }

    // The suppress-until-next-version checkbox only makes sense for the
    // automatic post-open check - a manual "Check Media..." click is an
    // explicit request, so don't offer to silence future automatic checks
    // from inside it.
    wxCheckBox* suppressCheck = nullptr;
    if (offerSuppress) {
        suppressCheck = new wxCheckBox(&dlg, wxID_ANY,
            wxString::Format("Don't show this warning again for xLights %s", xlights_version_string));
        topSizer->Add(suppressCheck, 0, wxLEFT | wxRIGHT | wxBOTTOM, 12);
    }

    // Figure out how many flagged entries are videos — only
    // videos can be auto-converted here (audio would need a
    // separate AudioToolbox-compatible path).
    int videoIssueCount = 0;
    for (const auto& issue : issues) {
        if (issue.isVideo && issue.canConvert()) ++videoIssueCount;
    }

    // Custom ID so we can tell OK apart from "Convert Now".
    const int ID_CONVERT_NOW = wxID_HIGHEST + 1;

    wxBoxSizer* btnRow = new wxBoxSizer(wxHORIZONTAL);
    btnRow->AddStretchSpacer(1);
    if (videoIssueCount > 0) {
        wxButton* convertBtn = new wxButton(&dlg, ID_CONVERT_NOW,
            videoIssueCount == 1 ? "Convert Video Now..."
                                 : wxString::Format("Convert %d Videos Now...", videoIssueCount));
        btnRow->Add(convertBtn, 0, wxRIGHT, 8);
        convertBtn->Bind(wxEVT_BUTTON, [&dlg, ID_CONVERT_NOW](wxCommandEvent&) {
            dlg.EndModal(ID_CONVERT_NOW);
        });
    }
    wxButton* okBtn = new wxButton(&dlg, wxID_OK, "OK");
    btnRow->Add(okBtn, 0);
    topSizer->Add(btnRow, 0, wxALIGN_RIGHT | wxLEFT | wxRIGHT | wxBOTTOM, 12);

    dlg.SetSizer(topSizer);
    dlg.SetMinSize(wxSize(600, 480));
    dlg.Layout();
    int dlgResult = dlg.ShowModal();
    if (suppressCheck != nullptr && suppressCheck->IsChecked()) {
        GetXLightsConfig()->Write("xLightsSuppressMediaCompatWarnVersion", wxString(xlights_version_string));
        GetXLightsConfig()->Flush();
    }

    if (dlgResult == ID_CONVERT_NOW) {
        return ConvertIncompatibleVideos(issues);
    }
    return {};
}

void xLightsFrame::AddToMRU(const std::string& filename)
{
    if (!_renderMode) {
        if (mruFiles.Index(filename) != wxNOT_FOUND) {
            mruFiles.Remove(filename);
        }
        if (mruFiles.empty()) {
            mruFiles.push_back(filename);
        } else {
            mruFiles.Insert(filename, 0);
        }
    }
}

xLightsFrame::SequenceBusyScope::SequenceBusyScope(xLightsFrame* frame, const std::string& what) :
    _frame(frame)
{
    _frame->_sequenceBusy.push_back(what);
}

xLightsFrame::SequenceBusyScope::~SequenceBusyScope()
{
    _frame->_sequenceBusy.pop_back();
    if (_frame->_sequenceBusy.empty() && !_frame->_runWhenSequenceNotBusy.empty()) {
        // Not inline: the scope is released deep inside the operation's stack.
        xLightsFrame* frame = _frame;
        frame->CallAfter([frame]() {
            auto pending = std::move(frame->_runWhenSequenceNotBusy);
            frame->_runWhenSequenceNotBusy.clear();
            for (auto& fn : pending) {
                frame->RunWhenSequenceNotBusy(std::move(fn));
            }
        });
    }
}

void xLightsFrame::RunWhenSequenceNotBusy(std::function<void()> fn)
{
    if (IsSequenceBusy()) {
        _runWhenSequenceNotBusy.push_back(std::move(fn));
        return;
    }
    fn();
}

void xLightsFrame::CloseHalfOpenedSequence()
{
    // Only the sequence the failed open created, if it didn't load: a refused
    // close keeps the previous one open, and that one may be FSEQ-only too.
    if (CurrentSeqXmlFile == nullptr || CurrentSeqXmlFile != _openingSequence || CurrentSeqXmlFile->GetSequenceLoaded()) {
        return;
    }
    _openingSequence = nullptr;
    spdlog::info("Closing '{}', which did not load.", CurrentSeqXmlFile->GetFullPath());
    mSavedChangeCount = _sequenceElements.GetChangeCount();
    mLastAutosaveCount = mSavedChangeCount;
    AskCloseSequence();
}

void xLightsFrame::DiscardSequenceChanges(const wxString& autosaveToKeep)
{
    if (CurrentSeqXmlFile != nullptr) {
        // The changes were discarded, so their autosave is not offered back.
        const std::string autosave = ShowAutosave::SequenceAutosavePath(CurrentSeqXmlFile->GetFullPath());
        if (!autosave.empty() && (autosaveToKeep.empty() || !wxFileName(autosave).SameAs(wxFileName(autosaveToKeep)))) {
            ShowAutosave::RemoveIfMine(autosave);
        }
    }
    // The rest of the close can yield, and an autosave then would write the changes out again.
    mSavedChangeCount = _sequenceElements.GetChangeCount();
}

bool xLightsFrame::CloseSequence()
{
    wxRecursionGuard inCloseSequence(_inCloseSequence);
    spdlog::debug("Closing sequence.");

    // For this close only, whether or not it goes ahead.
    const bool discardChanges = std::exchange(_discardChangesOnClose, false);
    const wxString autosaveToKeep = std::exchange(_autosaveToKeep, wxString());

    // Something that arrived through a nested event loop (an automation request,
    // a queued batch render) must not free the sequence from under the operation
    // that is running that loop.
    if (IsSequenceBusy()) {
        spdlog::info("Close refused: {} is in progress.", SequenceBusyReason());
        return false;
    }

    // Stem separation runs a worker thread holding raw PCM pointers into the
    // sequence's AudioManager for the whole run, and its progress dialog pumps
    // the event queue (wxApp::Yield) — so a close dispatched during that pump
    // lands here and would delete CurrentSeqXmlFile, and with it the audio the
    // worker is still reading (crash sig 0b727679d7). Don't rely on
    // EnableSequenceControls having disabled the close path: QuitMenuItem is
    // global UI state that any render completion delivered by the same pump can
    // re-enable. Ask the run to stop and refuse this close; the pump joins the
    // worker and unlocks the UI, and the user can close again once it winds down.
    if (mainSequencer != nullptr && mainSequencer->PanelWaveForm != nullptr &&
        mainSequencer->PanelWaveForm->IsStemSeparationActive()) {
        spdlog::info("Close refused: stem separation in progress; cancelling it.");
        mainSequencer->PanelWaveForm->RequestStemSeparationCancel();
        return false;
    }

    // In a live session closing ends it (host) or leaves it (client): ask now,
    // end it once nothing below can keep the sequence open.
    if (_collab && !_collab->AllowCloseSequence()) {
        return false;
    }

    if (_autoSavePerspecive && CurrentSeqXmlFile != nullptr && m_mgr != nullptr) {
        // save perspective on this machine so we can restore it next time
        auto* config = GetXLightsConfig();
        wxString machinePerspective = SaveSequencerPerspective();
        config->Write("xLightsMachinePerspective", machinePerspective);
        spdlog::debug("AutoSave perspective");
        LogPerspective(machinePerspective);
    }

    const bool unsavedChanges = mSavedChangeCount != (unsigned int)_sequenceElements.GetChangeCount();
    if (unsavedChanges && discardChanges) {
        DiscardSequenceChanges(autosaveToKeep);
    } else if (unsavedChanges && !_renderMode && !_checkSequenceMode) {
        SaveChangesDialog dlg(this, CurrentSeqXmlFile != nullptr ? ToWXString(CurrentSeqXmlFile->GetFullName()) : wxString());
        if (dlg.ShowModal() == wxID_CANCEL) {
            return false;
        }
        if (dlg.GetSaveChanges()) {
            const auto waitForRender = [this]() {
                while (!_renderEngine->IsRenderDone()) {
                    wxMilliSleep(10);
                    wxYield();
                }
            };
            if (mSaveFseqOnSave && !mRenderOnSave) {
                // The save would skip the FSEQ (or stop waiting for a slow edit), and the frames go with the sequence.
                SequenceBusyScope busy(this, "Close Sequence");
                waitForRender();
            }
            // A refused or cancelled save (the file changed on disk, no name
            // chosen, a write error) keeps the sequence open rather than
            // dropping the changes.
            if (!SaveSequence()) {
                return false;
            }
            // must wait for the rendering to complete; Render on Save writes the FSEQ at the end of it
            waitForRender();
            if (!_fseqProblem.empty()) {
                // The FSEQ was not written or lacks something, and closing would drop the frames.
                // The changes are saved, so closing again goes ahead.
                spdlog::info("Not closed: {}", _fseqProblem);
                if (!_fseqProblemShown && !IsNonInteractiveSave()) {
                    _fseqProblemShown = true;
                    DisplayWarning("The sequence was saved, but it is still open. " + _fseqProblem + "\n\nClose it again to go on without that.", this);
                }
                return false;
            }
        } else {
            DiscardSequenceChanges(autosaveToKeep);
        }
    }

    if (_collab) {
        _collab->EndForClose();
    }
    if (_automationConsent) {
        _automationConsent->SequenceClosed();
    }

    // just in case there is still rendering going on
    AbortRender();
    if (_renderEngine) {
        _renderEngine->ReleaseSetupMemory();
        _renderEngine->ClearSkippedRows();
    }
    // One that would not stop says nothing about the next sequence.
    ++_wholeRenders;
    _wholeRenderPending = false;
    _lastFullRenderIncomplete = false;
    _fseqLoadProblem.clear();
    _savedRenderFile.clear();
    _savedRenderHasOldName = false;
    _savedRenderIncomplete = false;
    _savedRenderLacksLayer = false;
    _wholeRenderUnsaved = false;
    _bottomLayerProblem.clear();
    _topLayerProblem.clear();

    _renderCache.CleanupCache(&_sequenceElements);
    _renderCache.SetSequence(renderCacheDirectory, "");

    // clear everything to prepare for new sequence
    if (displayElementsPanel != nullptr)
        displayElementsPanel->Clear();
    if (sEffectAssist != nullptr)
        sEffectAssist->SetPanel(nullptr);
    if (sequenceVideoPanel != nullptr)
        sequenceVideoPanel->SetMediaPath("");
    // The waveform holds a raw AudioManager* (and one per cached WaveView) owned by
    // CurrentSeqXmlFile, and its paint handler reads through it. Drop that before the
    // sequence is deleted below, not after: anything that repaints in between - a
    // panel reset, a queued WM_PAINT - would read freed audio.
    if (mainSequencer != nullptr && mainSequencer->PanelWaveForm != nullptr) {
        mainSequencer->PanelWaveForm->CloseMedia();
    }
    xlightsFilename = "";
    mediaFilename = "";
    previewLoaded = false;
    previewPlaying = false;
    playType = 0;
    selectedEffect = nullptr;
    _selectedEffectTextIncomplete = false;
    _panelsNeedSaving = false;
    if (CurrentSeqXmlFile) {
        delete CurrentSeqXmlFile;
        CurrentSeqXmlFile = nullptr;
    }

    // Skip the selection reset while exiting: the grid is being torn down, so its
    // SetRCToolTip would touch a half-destroyed window/peer (crash on app close).
    if (!IsExiting() && mainSequencer != nullptr) {
        if (mainSequencer->PanelEffectGrid != nullptr)
            mainSequencer->PanelEffectGrid->ClearSelection();
    }

    ResetAllPanelDefaultSettings();
    _sequenceElements.Clear();
    _selectionChangeCount = 0; // the count starts again
    mSavedChangeCount = _sequenceElements.GetChangeCount();
    mLastAutosaveCount = mSavedChangeCount;

    SetPanelSequencerLabel("");

    if (_selectPanel != nullptr) {
        _selectPanel->ClearData();
    }
    if (_searchPanel != nullptr) {
        _searchPanel->ClearData();
    }
    if (mainSequencer != nullptr) {
        if (mainSequencer->ViewChoice != nullptr) {
            mainSequencer->ViewChoice->Clear();
            mainSequencer->ViewChoice->Show();
        }
        if (mainSequencer->ViewLabel != nullptr)
            mainSequencer->ViewLabel->Show();
        if (!IsExiting() && mainSequencer->PanelTimeLine != nullptr)
            mainSequencer->PanelTimeLine->SyncTagsFrom(_sequenceElements);
    }
    if (displayElementsPanel != nullptr)
        displayElementsPanel->SetEffectSequenceMode(false);
    ReinitSeqData(0, 0, 50);
    EnableSequenceControls(true); // let it re-evaluate menu state
    SetStatusText("");
    SetStatusText(CurrentDir, true);
    if (_modelPreviewPanel != nullptr)
        _modelPreviewPanel->Refresh();
    if (_housePreviewPanel != nullptr)
        _housePreviewPanel->Refresh();

    SetTitle(xlights_base_name + xlights_qualifier + " (Ver " + GetDisplayVersionString() + ") " + xlights_build_date);
    UpdatePresence();
    if (_collab) {
        _collab->AfterSequenceClosed();
    }
    return true;
}

bool xLightsFrame::SeqLoadXlightsFile(const wxString& filename, bool ChooseModels)
{
    delete xLightsFrame::CurrentSeqXmlFile;
    xLightsFrame::CurrentSeqXmlFile = new SequenceFile(filename.ToStdString());
    WatchSequenceAudio(xLightsFrame::CurrentSeqXmlFile);
    auto loadDoc = CurrentSeqXmlFile->Open(GetShowDirectory(), false, filename.ToStdString());
    if (!loadDoc) return false;
    return SeqLoadXlightsFile(*xLightsFrame::CurrentSeqXmlFile, *loadDoc, ChooseModels);
}

// Load the xml file containing effects for a particular sequence
// Returns true if file exists and was read successfully
bool xLightsFrame::SeqLoadXlightsFile(SequenceFile& xml_file, pugi::xml_document& doc, bool ChooseModels)
{
    LoadSequencer(xml_file, doc);
    xml_file.SetSequenceLoaded(true);
    return true;
}

void xLightsFrame::ClearSequenceData()
{
    wxASSERT(_seqData.IsValidData());
    // Zeros stored in a file-backed sequence would all be written to the disk.
    if (!_seqData.ZeroFileBackedBlocks()) {
        parallel_for(0, (int)_seqData.NumFrames(), [this](int frame) { _seqData[frame].Zero(); }, 16);
    }
    _seqData.MarkChanged();
}

bool xLightsFrame::RenderIseqData(bool bottom_layers, ConvertLogDialog* plog)
{
    spdlog::debug("xLightsFrame::RenderIseqData bottom_layers {}", bottom_layers);

    if (CurrentSeqXmlFile == nullptr) {
        return false;
    }

    auto layerUnderEffects = [this]() {
        DataLayerSet& layers = CurrentSeqXmlFile->GetDataLayers();
        const int bottom = layers.GetNumLayers() - 1;
        return bottom >= 0 && layers.GetDataLayer(bottom)->GetName() != "Nutcracker";
    };
    if (bottom_layers && layerUnderEffects()) {
        // A render still running would write over the layer loaded below.
        if (!AbortRender()) {
            spdlog::error("RenderIseqData: could not stop the running render; it may write over the data layers.");
        }
        // The wait can handle events.
        if (CurrentSeqXmlFile == nullptr) {
            return false;
        }
    }

    std::string& layerProblem = bottom_layers ? _bottomLayerProblem : _topLayerProblem;
    layerProblem.clear();

    DataLayerSet& data_layers = CurrentSeqXmlFile->GetDataLayers();
    ConvertParameters::ReadMode read_mode;
    bool clearInRender = false;
    if (bottom_layers && CurrentSeqXmlFile->IsCanvasMode()) {
        // Don't clear, v3 workflow of augmenting the existing fseq file. A layer under
        // the effects goes over those frames, so its black must not erase them.
        read_mode = ConvertParameters::READ_MODE_IGNORE_BLACK;
    } else if (bottom_layers) {
        // The render clears faster than this can, and off the main thread, but it
        // would also wipe a layer loaded here first.
        clearInRender = !layerUnderEffects();
        if (!clearInRender) {
            spdlog::debug("xLightsFrame::RenderIseqData clearing sequence data.");
            ClearSequenceData();
        }
        read_mode = ConvertParameters::READ_MODE_NORMAL;
    } else {
        read_mode = ConvertParameters::READ_MODE_IGNORE_BLACK;
    }

    int layers_rendered = 0;
    bool start_rendering = bottom_layers;
    for (int i = data_layers.GetNumLayers() - 1; i >= 0; --i) // build layers bottom up
    {
        DataLayer* data_layer = data_layers.GetDataLayer(i);
        if (data_layer->GetName() != "Nutcracker") {
            if (start_rendering) {
                spdlog::debug("xLightsFrame::RenderIseqData rendering {}.", (const char*)data_layer->GetDataSource().c_str());
                if (plog != nullptr) {
                    plog->Show(true);
                }
                ConvertParameters read_params(data_layer->GetDataSource(), // input filename
                                              _seqData,                    // sequence data object
                                              &_outputManager,             // global network info
                                              read_mode,                   // file read mode
                                              this,                        // xLights main frame
                                              nullptr,
                                              plog,
                                              nullptr,     // filename not needed
                                              data_layer); // provide data layer for channel offsets

                FileConverter::ReadFalconFile(read_params);
                if (!read_params.load_problem.empty()) {
                    spdlog::error("Data layer {}: {}", data_layer->GetName(), read_params.load_problem);
                    layerProblem = "A data layer could not be loaded: " + read_params.load_problem +
                                   " Restore its file or remove it in the sequence settings, then render again.";
                    if (IsNonInteractiveSave()) {
                        ShowProblem(read_params.load_problem);
                    } else {
                        // Later: this can run in the callback of a render, and none could finish while a dialog is open there.
                        CallAfter(&xLightsFrame::ShowProblem, read_params.load_problem);
                    }
                }
                read_mode = ConvertParameters::READ_MODE_IGNORE_BLACK;
                ++layers_rendered;
            }
        } else {
            if (bottom_layers)
                break; // exit after Nutcracker layer if rendering bottom layers only
            start_rendering = true;
        }
    }
    if (layers_rendered > 0) {
        _seqData.MarkChanged();
    }
    return clearInRender;
}

void xLightsFrame::SetSequenceEnd(int ms)
{
    mainSequencer->PanelTimeLine->SetSequenceEnd(CurrentSeqXmlFile->GetSequenceDurationMS());
    _sequenceElements.SetSequenceEnd(CurrentSeqXmlFile->GetSequenceDurationMS());
    _housePreviewPanel->SetDurationFrames(CurrentSeqXmlFile->GetSequenceDurationMS() / CurrentSeqXmlFile->GetFrameMS());
}

