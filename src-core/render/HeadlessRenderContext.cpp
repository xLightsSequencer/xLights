/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "HeadlessRenderContext.h"

#include "render/RenderEngine.h"
#include "render/RenderProgressInfo.h"
#include "render/IRenderProgressSink.h"
#include "render/FSEQFileIO.h"
#include "render/ValueCurve.h"
#include "models/ModelManager.h"
#include "models/ViewObjectManager.h"
#include "outputs/OutputManager.h"
#include "utils/FileUtils.h"
#include "utils/ExternalHooks.h"
#include "utils/UtilFunctions.h"

#include <spdlog/spdlog.h>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <system_error>
#include <thread>

HeadlessRenderContext::~HeadlessRenderContext() {
    // Drain any in-flight render while this (fully-constructed) object's vtable
    // is still valid — the base dtor destroys _renderEngine afterwards.
    if (_renderEngine) {
        AbortRender(3000);
    }
    (void)CloseSequence();
}

bool HeadlessRenderContext::LoadShowFolder(const std::string& showDir,
                                           const std::list<std::string>& mediaFolders) {
    showDirectory = showDir;
    fseqDirectory = showDir;
    mediaDirectories = mediaFolders;

    // Re-resolve saved (possibly cross-machine) asset paths against this show.
    FileUtils::SetFixFileShowDir(showDir);
    FileUtils::SetFixFileDirectories(mediaDirectories);
    FileUtils::ClearNonExistentFiles();

    if (!_outputManager.Load(showDir)) {
        spdlog::warn("HeadlessRenderContext: failed to load xlights_networks.xml from {}", showDir);
    }

    _sequenceViewManager.SetModelManager(&AllModels);

    const std::string rgbPath = showDir + "/xlights_rgbeffects.xml";
    if (!FileExists(rgbPath)) {
        spdlog::error("HeadlessRenderContext: {} not found", rgbPath);
        return false;
    }

    pugi::xml_document doc;
    if (!doc.load_file(rgbPath.c_str())) {
        spdlog::error("HeadlessRenderContext: failed to parse {}", rgbPath);
        return false;
    }

    auto root = doc.child("xrgb");
    if (!root) root = doc.child("xlights");
    if (!root) {
        spdlog::error("HeadlessRenderContext: no <xrgb>/<xlights> root in {}", rgbPath);
        return false;
    }

    if (auto settings = root.child("settings")) {
        for (auto s = settings.first_child(); s; s = s.next_sibling()) {
            const std::string name = s.name();
            const char* v = s.attribute("value").as_string();
            if (name == "previewWidth") {
                int w = (int)std::strtol(v, nullptr, 10);
                if (w > 0) _previewWidth = w;
            } else if (name == "previewHeight") {
                int h = (int)std::strtol(v, nullptr, 10);
                if (h > 0) _previewHeight = h;
            } else if (name == "fseqDir") {
                // Match the desktop: render into the show's configured fseq folder
                // (TabSequence.cpp reads GetXmlSetting("fseqDir")). Fall back to the
                // show dir if the stored (possibly cross-machine) path is gone.
                if (v && *v) {
                    std::error_code ec;
                    if (std::filesystem::exists(v, ec)) {
                        fseqDirectory = v;
                    } else {
                        spdlog::warn("HeadlessRenderContext: configured fseqDir '{}' not found; writing to show dir", v);
                    }
                }
            }
        }
    }

    _renameHints.Load(root.child(LayoutRenameHints::SECTION));

    auto modelsNode = root.child("models");
    if (!modelsNode) {
        spdlog::error("HeadlessRenderContext: no <models> element in {}", rgbPath);
        return false;
    }
    // Nothing renders before the show folder loads today, but LoadModels frees
    // whatever AllModels already holds, so state the requirement here too.
    if (!AbortRender(3000)) {
        spdlog::error("HeadlessRenderContext: render would not drain; not loading models");
        return false;
    }
    FileUtils::BulkLookupScope bulkLookup;
    AllModels.LoadModels(modelsNode, _previewWidth, _previewHeight);

    if (auto groupsNode = root.child("modelGroups")) {
        AllModels.LoadGroups(groupsNode, _previewWidth, _previewHeight);
    }
    if (auto viewObjectsNode = root.child("view_objects")) {
        AllObjects.LoadViewObjects(viewObjectsNode);
    }
    if (auto viewsNode = root.child("views")) {
        _sequenceViewManager.Load(viewsNode, 0);
    }
    // 3D viewpoints/cameras — so "Per Preview" effects render in 3D via
    // GetNamedCamera3D, matching desktop.
    if (auto viewpointsNode = root.child("Viewpoints")) {
        viewpoint_mgr.Load(viewpointsNode);
    }

    // Mirrors xLightsFrame::RecalcModels: when the recalc moved anything, the
    // desktop queues WORK_MODELS_REWORK_STARTCHANNELS, which normalizes each
    // controller port's model chain and can rewrite start channels.  Nothing
    // drains the work queue here, so run it inline - and because the rewrite
    // only sets ModelStartChannel (the desktop resolves it via the queued
    // WORK_CALCULATE_START_CHANNELS), resolve the new strings a second time.
    if (AllModels.RecalcStartChannels()) {
        if (AllModels.ReworkStartChannel()) {
            AllModels.RecalcStartChannels();
        }
    }

    spdlog::info("HeadlessRenderContext: loaded {} models ({}x{}) from {}",
                 AllModels.GetModels().size(), _previewWidth, _previewHeight, showDir);
    return true;
}

bool HeadlessRenderContext::OpenSequence(const std::string& path) {
    // Rendering a glob opens each sequence over the last one; if the previous
    // render did not drain, loading over the top corrupts the storage its
    // workers still read.
    if (!CloseSequence()) {
        spdlog::warn("HeadlessRenderContext: refusing to open {} - the previous sequence is still rendering", path);
        return false;
    }

    const bool profileLoad = std::getenv("XL_LOAD_PROFILE") != nullptr;
    auto openStart = std::chrono::steady_clock::now();
    _canvasProblem.clear();
    _sequenceFile = std::make_unique<SequenceFile>(path);
    _sequenceDoc = _sequenceFile->Open(showDirectory, false, path);
    if (!_sequenceDoc) {
        spdlog::warn("HeadlessRenderContext: failed to open sequence {}", path);
        _sequenceFile.reset();
        return false;
    }
    const auto xmlOpenEnd = std::chrono::steady_clock::now();

    // Shared load steps (frequency, views manager, LoadSequencerFile, settings
    // migration, CheckForValidModels [base logs missing models], view prep). See
    // xLightsShowContext::LoadSequenceElements.
    if (!LoadSequenceElements(*_sequenceFile, *_sequenceDoc)) {
        spdlog::warn("HeadlessRenderContext: LoadSequencerFile failed for {}", path);
        _sequenceFile.reset();
        _sequenceDoc.reset();
        return false;
    }
    const auto elementsEnd = std::chrono::steady_clock::now();

    EnsureSequenceDataSized();
    if (_sequenceFile->IsCanvasMode()) {
        const std::string fseq = (std::filesystem::path(fseqDirectory) / std::filesystem::path(path).stem()).string() + ".fseq";
        if (!FSEQFileIO::ReadFrames(fseq, _seqData)) {
            if (FileExists(fseq)) {
                _canvasProblem = "This canvas mode sequence draws on " + fseq + ", which could not be loaded or has another length or timing. "
                                 "Render it in xLights, or delete the file to start from black.";
            } else {
                spdlog::warn("HeadlessRenderContext: {} is in canvas mode but there is no {}; rendering over black", path, fseq);
            }
        }
    }
    const auto sequenceDataEnd = std::chrono::steady_clock::now();

    auto openMS = std::chrono::duration_cast<std::chrono::milliseconds>(sequenceDataEnd - openStart).count();
    if (profileLoad) {
        const auto ms = [](const auto& from, const auto& to) {
            return std::chrono::duration_cast<std::chrono::milliseconds>(to - from).count();
        };
        spdlog::info("XL_LOAD_PROFILE phase=xml-open file={} ms={}", path, ms(openStart, xmlOpenEnd));
        spdlog::info("XL_LOAD_PROFILE phase=shared-load file={} ms={}", path, ms(xmlOpenEnd, elementsEnd));
        spdlog::info("XL_LOAD_PROFILE phase=sequence-data file={} ms={}", path, ms(elementsEnd, sequenceDataEnd));
        spdlog::info("XL_LOAD_PROFILE phase=total file={} ms={}", path, openMS);
    }
    spdlog::info("HeadlessRenderContext: opened {} ({} elements, {} ms long) in {} ms",
                 path, _sequenceElements.GetElementCount(),
                 _sequenceFile->GetSequenceDurationMS(), (long long)openMS);
    return true;
}

void HeadlessRenderContext::EnsureRenderEngine() {
    if (!_renderEngine) {
        // The GUI configures the render cache from the user preference
        // (RenderCache::Enable()/SetSequence(), both only called in src-ui-wx);
        // the headless path never did, so RenderCache::_mode kept its hardcoded
        // Enabled default with an empty cache folder — RenderEngine still ran the
        // GetFrame/AddFrame cache path in the frame-parallel workers with nowhere
        // to persist to.  A one-shot headless render has nothing to reuse a cache
        // for, so disable it.  XL_HEADLESS_RENDERCACHE=1 opts back in.
        if (getenv("XL_HEADLESS_RENDERCACHE") == nullptr) {
            _renderCache.Enable("Disabled");
        }
        jobPool.Start(RenderEngine::RecommendedPoolSize());
        _renderEngine = std::make_unique<RenderEngine>(*this, jobPool, _renderCache);
    }
}

bool HeadlessRenderContext::RenderAndWait(int timeoutMs) {
    _storageProblem.clear();
    _renderStopped = true;
    if (!IsSequenceLoaded()) {
        spdlog::error("HeadlessRenderContext: RenderAndWait with no sequence loaded");
        return false;
    }
    EnsureSequenceDataSized();
    const unsigned int numFrames = _seqData.NumFrames();
    if (numFrames == 0) {
        spdlog::error("HeadlessRenderContext: sequence has zero frames");
        return false;
    }
    if (const auto storage = _seqData.StorageToWrite(0, numFrames - 1, true); !storage.Enough()) {
        _storageProblem = "Not enough free disk space to render. " + storage.Text();
        spdlog::error("HeadlessRenderContext: {}", _storageProblem);
        return false;
    }
    if (!_canvasProblem.empty()) {
        // Effects over black would be saved over the only copy of what is under them.
        spdlog::error("HeadlessRenderContext: not rendered. {}", _canvasProblem);
        return false;
    }

    EnsureRenderEngine();
    _renderEngine->BuildRenderTree(_sequenceElements, modelsChangeCount);

    auto models = _renderEngine->GetRenderTree().GetModels();
    std::list<Model*> empty;
    // Shared: after a timeout the batch can still finish, and call this, later.
    auto incomplete = std::make_shared<std::atomic<bool>>(false);
    const uint32_t layoutEdits = _seqData.LayoutEdits();
    _renderEngine->Render(_sequenceElements, _seqData, models, empty,
                          0, (int)numFrames - 1, nullptr, !_sequenceFile->IsCanvasMode(),
                          [this, incomplete, layoutEdits](bool aborted) {
                              *incomplete = aborted;
                              _renderStopped = aborted && _lastBatchStopped;
                              if (!aborted) _seqData.RenderedLayoutEdits(layoutEdits);
                          });

    spdlog::info("HeadlessRenderContext: rendering {} frames x {} channels...",
                 numFrames, _seqData.NumChannels());

    const auto start = std::chrono::steady_clock::now();
    while (!IsRenderDone()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        // Headless had no drain-loop watchdog at all, so a render that wedged
        // just hung silently with no way to ask what it was waiting on.  This
        // is the same poll the UI does (self-throttled to once a second).
        _renderEngine->CheckForStalledRender();
        if (timeoutMs > 0
            && std::chrono::steady_clock::now() - start > std::chrono::milliseconds(timeoutMs)) {
            spdlog::warn("HeadlessRenderContext: render timed out after {} ms", timeoutMs);
            return false;
        }
    }
    if (*incomplete) {
        spdlog::error("HeadlessRenderContext: the render is incomplete");
        return false;
    }
    return true;
}

void HeadlessRenderContext::RenderEffectForModel(const std::string& model, int startms, int endms, bool clear) {
    if (_renderEngine) {
        _renderEngine->RenderEffectForModel(model, startms, endms,
                                            _sequenceElements, _seqData,
                                            false /*suspendRender*/, modelsChangeCount, clear);
    }
}

bool HeadlessRenderContext::WriteFseq(const std::string& path) {
    if (!IsSequenceLoaded()) return false;
    FSEQFileIO::WriteOptions opts;
    opts.source = "xLights Headless";
    if (_sequenceFile) opts.mediaFile = _sequenceFile->GetMediaFile();

    // Embed the current on-disk show config + sequence so the .fseq is
    // self-describing, matching desktop's XR/XN/XS headers. Headless has no
    // unsaved edits, so the disk files are authoritative.
    const std::string sep = GetPathSeparator();
    opts.embedded.push_back({{'X', 'R'}, showDirectory + sep + "xlights_rgbeffects.xml", ""});
    opts.embedded.push_back({{'X', 'N'}, showDirectory + sep + "xlights_networks.xml", ""});
    if (_sequenceFile) {
        opts.embedded.push_back({{'X', 'S'}, _sequenceFile->GetFullPath(), ""});
    }

    return FSEQFileIO::Write(path, _seqData, &_sequenceElements, this, opts);
}

const std::string& HeadlessRenderContext::GetHeaderInfo(HEADER_INFO_TYPES type) const {
    static const std::string empty;
    return _sequenceFile ? _sequenceFile->GetHeaderInfo(type) : empty;
}
