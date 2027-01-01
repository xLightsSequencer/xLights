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

// iPadRenderContext — RenderContext for loading, rendering, and displaying
// sequences on iPad.  Includes RenderEngine for effect rendering.

#include <functional>
#include "render/RenderContext.h"
#include "render/xLightsShowContext.h"
#include "render/SequenceData.h"
#include "render/SequenceElements.h"
#include "render/SequenceFile.h"
#include "render/SequenceViewManager.h"
#include "render/RenderEngine.h"
#include "render/RenderCache.h"
#include "render/IRenderProgressSink.h"
#include "render/ViewpointMgr.h"
#include "collab/CollabLayout.h"
#include "utils/LayoutDirt.h"
#include "utils/LayoutObjectId.h"
#include "utils/ShowAutosave.h"
#include "utils/ShowConflictedCopies.h"
#include "utils/ShowSaveMerge.h"
#include "utils/ShowFileWatcher.h"
#include "render/ShowFileLiveMerge.h"
#include "effects/EffectManager.h"
#include "effects/EffectPresetManager.h"
#include "outputs/OutputManager.h"
#include "models/Model.h"
#include "models/ModelManager.h"
#include "models/OutputModelManager.h"
#include "models/ViewObjectManager.h"
#include "utils/JobPool.h"
#include "lyrics/PhonemeDictionary.h"
#include "utils/xlImage.h"
#include "XmlSerializer/LayoutRecordPatch.h"

#include <array>
#include <atomic>
#include <list>
#include <map>
#include <chrono>
#include <memory>
#include <mutex>
#include <optional>
#include <deque>
#include <set>
#include <string>
#include <vector>

class iPadModelPreview;

class iPadRenderContext : public xLightsShowContext {
public:
    iPadRenderContext();
    ~iPadRenderContext() override;

    // Hold one of these for the whole of any operation that tears down, rebuilds
    // or merges AllModels / AllObjects. It blocks new renders from starting for
    // its entire lifetime and drains the ones already running, which a bare
    // AbortRender cannot do - that only empties the queue at one instant, and
    // every such operation runs for seconds afterwards with the main run loop
    // free to start another. `ok()` is false when the gate or the drain timed
    // out; the caller MUST NOT touch the managers in that case, because live
    // render workers still hold Model* into them.
    class ModelMutationScope {
    public:
        explicit ModelMutationScope(iPadRenderContext& ctx, int maxWaitMs = 5000);
        bool ok() const { return _ok; }
        ModelMutationScope(const ModelMutationScope&) = delete;
        ModelMutationScope& operator=(const ModelMutationScope&) = delete;
    private:
        std::unique_lock<std::timed_mutex> _lock;
        std::unique_lock<std::timed_mutex> _lifetime;
        bool _ok = false;
    };

    // Hold one of these while walking or drawing the models from outside a
    // render: no ModelMutationScope can free them until it goes. With no wait
    // (the main thread), `ok()` is false when the models are being changed and
    // the caller must leave them alone.
    // Not the mutation gate: a render only tries that one, so a draw holding it
    // for a whole frame would make renders skip their pass.
    // Never wait for the gate while holding this; a mutation takes them in the
    // other order.
    class ModelReadScope {
    public:
        explicit ModelReadScope(iPadRenderContext& ctx, int maxWaitMs = 0);
        bool ok() const { return _lock.owns_lock(); }
        ModelReadScope(const ModelReadScope&) = delete;
        ModelReadScope& operator=(const ModelReadScope&) = delete;
    private:
        std::unique_lock<std::timed_mutex> _lock;
    };

    // Show folder management
    bool LoadShowFolder(const std::string& showDir);
    // `progress` is called on the loading thread with a phase name and 0-100.
    using LoadProgress = std::function<void(const std::string& status, int percent)>;
    bool LoadShowFolder(const std::string& showDir,
                        const std::list<std::string>& mediaFolders,
                        const LoadProgress& progress = {});

    // Sequence management
    bool OpenSequence(const std::string& path);

    // RenderAll resizes _seqData and walks the elements on the render-setup queue,
    // before AbortRender has a pass to drain. These hide the base versions to hold
    // the gate it holds. Not for a caller that has the gate already.
    [[nodiscard]] bool CloseSequence();
    void EnsureSequenceDataSized(bool waitForStorage = false);
    // Returns false, with nothing changed, when a render would not let go in time.
    bool SetSequenceDuration(int ms);

    // Shared-open hook: convert iOS-undecodable animated-GIF Video effects to
    // Pictures effects (base default is a no-op).
    void OnSequenceElementsLoaded(SequenceFile& file) override;
    // Rewrites Video effects whose file (as stored) is an animated GIF iOS
    // can't decode into Pictures effects. Returns the number rewritten.
    int ConvertUnplayableGifVideoEffects(const std::vector<std::string>& videoFiles);

    // Write the rendered sequence to a v2/zstd/sparse .fseq file matching
    // desktop's `xLightsFrame::WriteFalconPiFile` format. Sparse ranges come
    // from the master view (each ELEMENT_TYPE_MODEL row contributes its
    // channel range, ModelGroups expand to their children). Embeds 'mf' (media
    // filename), 'sp' (source), and FE/FC (FPP Effects/Commands) variable
    // headers when applicable. Returns false on I/O failure or if no sequence
    // is loaded; returns true even if `_sequenceData` is empty (writes a
    // header-only file) — callers should ensure a render has completed first.
    bool WriteFseq(const std::string& path);

    // Try to short-circuit a render by loading frame data from `path`. Returns
    // true only if the file opens, the fseq's mtime is >= the xsq's mtime, and
    // the channel/frame/step shape matches the currently-loaded sequence.
    // On success `_sequenceData` is populated and the caller can skip
    // `RenderAll`. On any mismatch returns false and leaves `_sequenceData`
    // untouched so a normal render can proceed.
    bool TryLoadFseq(const std::string& fseqPath, const std::string& xsqPath);
    // The frames a canvas mode sequence renders over, however old the fseq is.
    // False, loading nothing, for a sequence in erase mode.
    bool LoadCanvasFrames(const std::string& fseqPath);
    // Call before a full render. Loads those frames again if the last full render was stopped,
    // or none has finished since they were allocated: from the fseq the sequence was opened with
    // or last written to, as a Save As doesn't make one under the new name. Black when that fails,
    // but left as they are when the file is not on this device. Does nothing after a finished
    // render, as the next one draws on that.
    void ReloadLostCanvasFrames();
    // True when WriteFseq(path) refuses, because the file there, or after a Save As the one
    // under the old name, holds the only copy of what a canvas mode sequence draws on.
    bool KeepsCanvasFseq(const std::string& path) const;
    // The fseq the sequence was opened with or last written to.
    std::string CanvasFramesFile() const;

    // RenderContext implementation. IsInShow*Folder, MakeRelativePath,
    // IsSequenceLoaded, GetCurrentMediaManager, AbortRender and CloseSequence
    // are provided by the base (xLightsShowContext).
    // Copy `file` into `<showDir>/<subdirectory>`, returning the final
    // absolute path. Appends `_N` on name collision unless `reuse` and
    // the existing file's contents already match. Returns `file`
    // unchanged on failure (no show folder configured, copy error) —
    // matches desktop's xLightsFrame::MoveToShowFolder contract, since
    // callers store the result as the new reference.
    std::string MoveToShowFolder(const std::string& file,
                                  const std::string& subdirectory,
                                  bool reuse) override;

    // Same as MoveToShowFolder but the destination root is one of the
    // configured media folders (`mediaFolderPath` must appear in
    // `_mediaFolders` or we refuse). Used by the iPad fileImporter
    // "destination: Media Folder X" branch.
    std::string CopyToMediaFolder(const std::string& file,
                                   const std::string& mediaFolderPath,
                                   const std::string& subdirectory);
    // Also resolve media against `folder` (files a collaboration session
    // received) until the next show-folder load.
    void AddSessionMediaFolder(const std::string& folder);
    SequenceViewManager& GetSequenceViewManager() { return _sequenceViewManager; }
    const std::string& GetHeaderInfo(HEADER_INFO_TYPES type) const override;

    // B43: alt audio track selection. -1 = main, 0..N-1 = alt index.
    // Drives both the waveform display and playback, matching desktop
    // (`xLightsFrame::GetPlaybackAudio` returns the selected track's
    // AudioManager). Falls back to the main track when the requested
    // alt index is out of range or its AudioManager hasn't loaded.
    int GetWaveformTrackIndex() const { return _waveformTrackIndex; }
    void SetWaveformTrackIndex(int idx);
    AudioManager* GetWaveformMedia() const;
    // Audio the transport should drive. Same resolution as
    // GetWaveformMedia — named separately because the two are distinct
    // concepts on desktop and callers should say which they mean.
    AudioManager* GetPlaybackMedia() const { return GetWaveformMedia(); }
    int GetAltTrackCount() const;
    std::string GetAltTrackDisplayName(int idx) const;

    Model* GetModel(const std::string& name) const override;

    // PRE-1 — persistent effect preset library. Mirrors
    // xLightsFrame::_effectPresetManager. Loaded at show-folder load
    // (JSON file with XML-effects-node fallback) and saved back to
    // `<showDir>/xlights_effectpresets.json` (+ .jbkp backup) so
    // presets round-trip with the desktop format. The bridge funnels
    // every preset mutation through this manager.
    EffectPresetManager& GetEffectPresetManager() { return _effectPresetManager; }
    // Persist the preset library to disk. Writes the backup copy first
    // (best-effort), then the main JSON file. Returns false on write
    // failure of the main file, or -- unless overwriteExternalChanges --
    // when someone else changed the main file since it was loaded.
    bool SaveEffectPresets(bool overwriteExternalChanges = false);
    std::string GetEffectPresetsPath() const;

    // #6450 — read-only preset library loaded from the base show
    // folder's `xlights_effectpresets.json`, surfaced as the desktop's
    // "From Base" section. Apply-only on iPad: never mutated or saved.
    EffectPresetManager& GetBasePresetManager() { return _basePresetManager; }
    // (Re)load the base preset library from the configured base show
    // directory. Clears the manager when no base folder is set or it has
    // no presets file. Returns true when at least one base preset loaded.
    bool LoadBasePresets();

    void RenderEffectForModel(const std::string& model, int startms, int endms, bool clear) override;

    // Render-dependency sweep. An effect can depend on a timing track
    // or on another model (Kaleidoscope, Shockwave's timing-track
    // trigger, per-model canvas reads); when the thing it depends on
    // changes, core records the dependent model in
    // `SequenceElements::modelsToRender`. Desktop drains that set on
    // every output tick (tabSequencer.cpp:2757-2767) — nothing drained
    // it here, so a dependent model kept its stale render until the
    // next Render All. Returns the number of models it kicked off.
    int RenderDependentModels();
    // Render a single model over the whole sequence and BLOCK until the
    // render workers finish (or maxTimeMs elapses). Used by the
    // Convert-To-Effect bridge, which must read fully-rendered
    // `_sequenceData` node values immediately after. Returns true if the
    // render completed within the timeout.
    bool RenderModelAndWait(const std::string& model, int maxTimeMs = 60000);
    TimingElement* AddTimingElement(const std::string& name,
                                    const std::string& subType = "") override;
    void SuspendAutoSave(bool) override {}
    // Set by XLSequenceDocument to tell the SwiftUI layer the layout lock
    // changed; runs on the thread that changed it.
    std::function<void()> _layoutLockChanged;
    void OnLayoutLockChanged() override {
        if (_layoutLockChanged) _layoutLockChanged();
    }
    // Set by XLSequenceDocument to tell the SwiftUI layer a command changed
    // the duration or the alternate audio tracks (apply, undo, redo, a
    // collaborator); runs on the thread that applied it.
    std::function<void()> _sequenceSettingsChanged;
    void OnSequenceSettingsChanged(bool duration, bool altTracks) override {
        if (duration && _sequenceFile) {
            _sequenceElements.SetSequenceEnd(_sequenceFile->GetSequenceDurationMS());
            EnsureSequenceDataSized();
        }
        if (altTracks && GetWaveformTrackIndex() >= GetAltTrackCount()) SetWaveformTrackIndex(-1);
        if (_sequenceSettingsChanged) _sequenceSettingsChanged();
    }
    // Opt-in app preference (default OFF = full-definition render). See the
    // .cpp — reads the `render.lowDefinition` UserDefaults key the SwiftUI
    // toggle writes. Defaulting off matches desktop and keeps final FSEQ output
    // full-resolution; on is a deliberate memory-relief escape hatch.
    bool IsLowDefinitionRender() const override;

    // Rendering
    // Returns true when a render pass was actually registered with the
    // engine. Returns false when the pass was skipped — the model-mutation
    // gate is held (a base-show merge or show-folder load is in flight), the
    // previous render would not drain, or there is no valid sequence data.
    // A false return means `_seqData` was NOT re-rendered, so callers must
    // not treat the (immediately true) render-done flag as completion, and
    // must never persist the buffer.
    bool RenderAll();
    // Main thread, before RenderAll on another one: the preview draws the
    // models that the groups' nodes are made from. False when RenderAll would
    // skip the pass too: the models are being rebuilt, or no sequence is open.
    bool PrepareGroupsForRender();
    // Makes a group's nodes for the Model Preview pane. False while the show's
    // models are being rebuilt.
    bool EnsureModelNodes(const std::string& name);
    // Where the render cache keeps its files: a folder on this iPad, never the
    // show folder, whose cache belongs to the desktop.
    void SetRenderCacheFolder(const std::string& folder, const std::string& build) {
        _renderCacheFolder = folder;
        _renderCacheBuild = build;
    }
    std::string GetRenderCacheMode() const { return ReadRenderCacheMode(); }
    // TOOLS-1b: drop all on-disk render-cache items for this sequence
    // (mirrors desktop xLightsFrame::OnMenuItem_PurgeRenderCacheSelected).
    void PurgeRenderCache() { _renderCache.Purge(&_sequenceElements, true); }
    // TOOLS-1: drop the shared downloaded-file cache (vendor catalog,
    // palette/model images, shader/model downloads). Frees disk/iCloud
    // quota; the next catalog/download repopulates. Defined in the .cpp
    // so the CachedFileDownloader header stays out of this header.
    void PurgeDownloadCache();
    // Only the models the House Preview draws (GetModelsForActivePreview), or
    // the one the Model Preview shows: colouring every group too made up most of
    // the time of a draw.
    // False when a render is starting or the models are changing: the nodes
    // still have the colours of an earlier frame.
    // `preview` is about to draw them at frameMS: after a seek, models that
    // remember earlier frames replay them for it, and its frame time is set.
    // On false it keeps its old time, to match the colours.
    bool SetHousePreviewColors(int frameMS, const std::vector<Model*>& models, iPadModelPreview& preview);
    bool SetModelPreviewColors(int frameMS, const std::string& name, iPadModelPreview& preview);
    SequenceData& GetSequenceData() { return _seqData; }

    // Set while a house-preview video export renders offscreen on a background
    // thread. The live on-screen preview skips drawing so it doesn't race the
    // export over per-model node colours (both call SetHousePreviewColors).
    void SetExportInProgress(bool v) { _exportInProgress.store(v); }
    bool IsExportInProgress() const { return _exportInProgress.load(); }

    // Live house-preview camera snapshot. The on-screen house-preview bridge
    // publishes its 2D/3D cameras + active mode + canvas size here on every
    // draw; the offscreen video exporter reads the latest so the rendered
    // movie matches the user's current pan / rotation / 2D-3D framing (the
    // 2D pan is in window pixels, so the exporter rescales it to the export
    // resolution — see XLHousePreviewVideoExporter). canvasW/H are the live
    // pane's drawable size at snapshot time. _hpCamValid stays false until the
    // first house-preview draw, in which case the exporter falls back to a
    // reset/fit camera.
    void SetHousePreviewCamera(const PreviewCamera& cam2d, const PreviewCamera& cam3d,
                               bool is3d, int canvasW, int canvasH) {
        _hpCamera2d = cam2d;
        _hpCamera3d = cam3d;
        _hpCameraIs3d = is3d;
        _hpCameraCanvasW = canvasW;
        _hpCameraCanvasH = canvasH;
        _hpCamValid = true;
    }
    bool GetHousePreviewCamera(PreviewCamera& cam2d, PreviewCamera& cam3d,
                               bool& is3d, int& canvasW, int& canvasH) const {
        if (!_hpCamValid) return false;
        cam2d = _hpCamera2d;
        cam3d = _hpCamera3d;
        is3d = _hpCameraIs3d;
        canvasW = _hpCameraCanvasW;
        canvasH = _hpCameraCanvasH;
        return true;
    }

    // True when the frames may be partly blank: no full render has finished
    // (and no fseq was loaded) since the sequence was opened, its frames were
    // reallocated, or the last RenderAll started — or the most recent render
    // had a job aborted (via SignalAbort; that counter resets at every
    // Render() start).
    bool WasRenderAborted() const;
    void OnSequenceDataReinitialized() override {
        _fullRenderIncomplete = true;
        _fullRenderStopped = true;
        _canvasFramesLost = true;
    }

    // Coarse fraction (0..1) of the in-flight Render() call's frame work
    // that has completed. Walks every active RenderProgressInfo's per-row
    // job and sums each `IRenderJobStatus::GetCurrentFrame()` against the
    // total frame range. Returns 1.0 when no render is active so a UI
    // can use this directly without racing IsRenderDone().
    float GetRenderProgressFraction() const;

    // Per-model render progress — the data behind desktop's
    // RenderProgressDialog (one gauge + status tooltip per job,
    // RenderUI.cpp:44-56). Desktop pushes it through an
    // IRenderProgressSink because its gauges are wx windows built at
    // job-setup time; there is nothing to pre-build here, so the same
    // job list is read straight off RenderProgressInfo, exactly as
    // GetRenderProgressFraction does. Empty when no render is active.
    struct RenderJobProgress {
        std::string model;
        int percent = 0;
        std::string status;
    };
    std::vector<RenderJobProgress> GetRenderJobProgress() const;

    // === Preset model / preview rendering =================================
    // Mirrors xLightsFrame's standalone preset-render scaffolding: a 64×64
    // RGB `MatrixModel` owned by its own `ModelManager`, plus a dedicated
    // `SequenceElements` / `SequenceData` pair. Used to render an effect
    // in isolation for media-picker thumbnails (shader previews, future
    // preset GIFs, etc.) without touching the user's real sequence.
    void EnsurePresetModel();
    Model* GetPresetModel() { EnsurePresetModel(); return _presetModel; }
    SequenceElements& GetPresetSequenceElements() { return _presetSequenceElements; }
    SequenceData& GetPresetSequenceData() { return _presetSequenceData; }

    // Render an effect sitting in `seqElements` on `matrixModel` for
    // `numFrames` frames at `frameTimeMs`. Returns the per-frame RGBA
    // rasterisation as `xlImage`s (same layout `ShaderPreviewGenerator`
    // stores via `MediaCacheEntry::SetPreviewFrames`). Synchronously
    // blocks the calling thread until the render completes (iPad path:
    // call from a utility queue, not the main thread). Ports
    // `xLightsFrame::RenderEffectToFrames` from
    // `src-ui-wx/app-shell/TabConvert.cpp:856`.
    std::vector<std::shared_ptr<xlImage>> RenderEffectToFrames(
        Model* matrixModel,
        SequenceData& seqData,
        SequenceElements& seqElements,
        size_t numFrames,
        int frameTimeMs);

    // Fill a `ShaderMediaCacheEntry`'s preview-frame strip by rendering
    // the shader on the preset matrix model at default parameter
    // values. No-op if the entry already has a preview cached. Ports
    // `GenerateShaderPreview` from
    // `src-ui-wx/media/ShaderPreviewGenerator.cpp`. Synchronous; call
    // from a utility-priority thread.
    void GenerateShaderPreview(class ShaderMediaCacheEntry* entry);

    // Memory-pressure response, called from Swift when the system signals a
    // memory warning or critical. A warning has rows render one frame at a
    // time for a minute and give back spare frame copies; it stops the render
    // only when xLights is over its own hard memory limit. Critical stops it.
    // Critical also drops the render cache's frames.
    bool HandleMemoryWarning(); // true when it stopped the render
    void HandleMemoryCritical();

    // Accessors
    OutputManager& GetOutputManager() { return _outputManager; }
    ModelManager& GetModelManager() { return AllModels; }
    ViewObjectManager& GetAllObjects() { return AllObjects; }
    // J-7 — null-safe checks. `GetModelManager()` / `GetAllObjects()`
    // dereference the unique_ptr without guarding, so callers that
    // can run before `LoadShowFolder` must check via these first.
    // `GetModelsForActivePreview()` does this internally; methods
    // that call `GetModels()` direct do not.
    // The model / view-object managers are now the base's eager value members
    // (always constructed). "Has…" therefore means "a show has been loaded",
    // which the show directory being set indicates.
    bool HasModelManager() const { return !showDirectory.empty(); }
    bool HasViewObjectManager() const { return !showDirectory.empty(); }
    SequenceFile* GetSequenceFile() { return _sequenceFile.get(); }
    // B49: expose the render engine so the export-model bridge can
    // call `RenderEngine::ExportModelData` without creating a
    // second engine. Engine may be null before `EnsureRenderEngine`
    // has been called.
    RenderEngine* GetRenderEngine() { EnsureRenderEngine(); return _renderEngine.get(); }

    // B85 — lazy-loaded phoneme dictionary. First call loads
    // `standard_dictionary` / `extended_dictionary` /
    // `user_dictionary` / `phoneme_mapping` from the bundled
    // `dictionaries/` resource folder (+ the show dir for
    // user overrides). Thread-safe is NOT required — callers are
    // on the main thread.
    PhonemeDictionary& GetPhonemeDictionary(bool showErrors = true);
    // Drop the cached dictionary so the next GetPhonemeDictionary()
    // re-reads the show folder's `user_dictionary` — used after the
    // User Lyric Dictionary editor rewrites that file.
    void ReloadPhonemeDictionary() { _phonemeDict.reset(); }
    // Virtual preview canvas size from <settings><previewWidth/Height>
    // in xlights_rgbeffects.xml, defaulted to desktop's 1280×720 when
    // absent. Consumed by iPadModelPreview in House Preview mode so the
    // 2D ortho projection maps world coords onto pixel coords the same
    // way desktop does.
    int GetPreviewWidth() const { return _previewWidth; }
    int GetPreviewHeight() const { return _previewHeight; }

    // <settings><Display2DCenter0 value="1"/>. When set, desktop places
    // world X=0 at the horizontal centre of the preview (shows with
    // models laid out around a centered origin, e.g. -600..+600 rather
    // than 0..1200). Ignoring this flag was the cause of the House
    // Preview rendering blank for center-origin shows.
    bool GetDisplay2DCenter0() const { return _display2DCenter0; }

    // Layout-editor display toggles (Phase J-0). Read from <settings>
    // in xlights_rgbeffects.xml; default off / 100-unit grid spacing.
    // Read-only on iPad in J-0 — setters land alongside layout-editor
    // mutation in J-1+.
    bool GetDisplay2DGrid() const { return _display2DGrid; }
    long GetDisplay2DGridSpacing() const { return _display2DGridSpacing; }
    bool GetDisplay2DBoundingBox() const { return _display2DBoundingBox; }

    // <settings><ShowGUID value="..."/>. Random id identifying the show
    // itself -- not the device or the user -- minted by whichever client
    // opens the show first and never rewritten after that. Lets submitted
    // crash reports be counted once per show instead of once per crash, and
    // is what ties the same show together across Mac, Windows and iPad.
    // Empty when the show folder was not writable at load.
    const std::string& GetShowGuid() const { return _showGuid; }

    // Mints a replacement id and writes it back. For the one case where an
    // existing id is wrong rather than missing: a show folder copied to make a
    // base show directory carries the original's id, so two shows claim to be
    // one. Returns false if the folder cannot be written, leaving the id alone.
    bool RegenerateShowGuid();

    // <settings><LayoutMode3D value="1"/>. Desktop's last-used 3D vs 2D
    // preference for the House Preview, read at show-folder load.
    // iPad uses this as the initial value for House Preview's is3D
    // toggle (the user can still flip it per-session via the overlay
    // picker; we don't write back since layout editing is desktop-only).
    bool GetLayoutMode3D() const { return _layoutMode3D; }

    // House Preview background image + brightness/alpha/scale — values
    // come from `<settings>` in xlights_rgbeffects.xml and are read-only
    // on iPad (editing lives in the desktop Layout panel, out of iPad
    // scope). Path is FixFile-resolved against the show directory; empty
    // string means "no background".
    //
    // These are the DEFAULT-group values. Use GetActiveBackground*()
    // below to pick between these and the named-group overrides when a
    // non-Default layout group is active.
    const std::string& GetBackgroundImage() const { return _backgroundImage; }
    int GetBackgroundBrightness() const { return _backgroundBrightness; }
    int GetBackgroundAlpha() const { return _backgroundAlpha; }
    bool GetScaleBackgroundImage() const { return _scaleBackgroundImage; }

    // Named layout groups from <layoutGroups> in rgbeffects.xml. Each
    // carries its own background settings and scopes the House Preview
    // to a filtered set of models (those whose `layout_group` matches
    // the group name, plus any marked "All Previews"). The "Default"
    // group is implicit (driven by the top-level <settings> values
    // above) — it is NOT listed in GetNamedLayoutGroups().
    struct NamedLayoutGroup {
        std::string name;
        std::string backgroundImage;
        int backgroundBrightness = 100;
        int backgroundAlpha = 100;
        bool scaleBackgroundImage = false;
        // Permanent layout record id (utils/LayoutObjectId.h). A new group gets
        // one here; a loaded one takes the file's. Kept through a rename.
        std::string objectId = LayoutObjectId::Generate();
    };
    const std::vector<NamedLayoutGroup>& GetNamedLayoutGroups() const { return _namedLayoutGroups; }

    // Append a brand-new empty layout group. Returns true if the
    // group was added; false if `name` is empty, equals "Default",
    // collides with an existing entry, or is one of the reserved
    // sentinels desktop disallows ("All Models" / "Unassigned").
    // Marks the background-group dirty set so the next
    // SaveLayoutChanges writes a `<layoutGroups><layoutGroup name=…/>`
    // entry.
    bool AddNamedLayoutGroup(const std::string& name);

    // Delete a named layout group. Models assigned to it are moved to
    // "Unassigned" rather than left pointing at a group that no longer
    // exists — desktop does the same (LayoutPanel.cpp:11854-11860).
    // Refuses "Default", which is implicit and has no entry to remove.
    // Returns false if the name isn't a known group.
    bool DeleteNamedLayoutGroup(const std::string& name);

    // Rename a named layout group, carrying its models with it. Same
    // reserved-name and collision rules as AddNamedLayoutGroup.
    bool RenameNamedLayoutGroup(const std::string& oldName, const std::string& newName);

    // Layout groups removed since the last save. SaveLayoutChanges
    // drops their `<layoutGroup>` entries; without this a deleted group
    // would come back on the next load.
    const std::set<std::string>& GetDeletedLayoutGroups() const { return _layoutDirt.DeletedLayoutGroups(); }

    // Active House-Preview layout group. "Default" means the implicit
    // default preview (models with layout_group == "Default" or
    // "All Previews"); other values must match a named group from
    // GetNamedLayoutGroups(). Unknown names fall back to "Default".
    const std::string& GetActiveLayoutGroup() const { return _activeLayoutGroup; }
    void SetActiveLayoutGroup(const std::string& name);

    // Active-group view of the background settings. Picks the correct
    // source (Default vs. a named group) so callers don't need to
    // switch on GetActiveLayoutGroup() themselves.
    const std::string& GetActiveBackgroundImage() const;
    int GetActiveBackgroundBrightness() const;
    int GetActiveBackgroundAlpha() const;
    bool GetActiveScaleBackgroundImage() const;

    // J-8 (2D Background pseudo-object) — write through to the
    // correct storage (default <settings> or named group) and
    // record the group name as a dirty background. The save
    // patcher rewrites the matching XML attributes in place. Each
    // setter returns YES iff the value actually changed (matching
    // the layout-property setter convention).
    bool SetActiveBackgroundImage(const std::string& path);
    bool SetActiveBackgroundBrightness(int brightness);
    bool SetActiveBackgroundAlpha(int alpha);
    bool SetActiveScaleBackgroundImage(bool scale);

    // Expanded list of models to render for the active layout group.
    // Filters by layout_group and expands ModelGroup children exactly
    // like desktop UpdateModelsList (TabSequence.cpp:1209), minus
    // duplicate suppression. Call once per frame and pass the list on.
    std::vector<Model*> GetModelsForActivePreview() const;

    // Whether the active group draws view objects. Only "Default"
    // draws them (matching desktop — view objects are hard-coded to
    // layout_group "Default").
    bool ActivePreviewShowsViewObjects() const { return _activeLayoutGroup == "Default"; }

    // Saved camera views (viewpoints). Loaded from the `<Viewpoints>`
    // node in xlights_rgbeffects.xml; each camera is flagged 2D or 3D
    // and named. UI filters by the preview's current mode before
    // showing them.
    ViewpointMgr& GetViewpointMgr() { return viewpoint_mgr; }
    const ViewpointMgr& GetViewpointMgr() const { return viewpoint_mgr; }
    void GetRenderPreviewSize(int& w, int& h) const override {
        w = _previewWidth;
        h = _previewHeight;
    }

    // Check-Sequence per-check disable flags (desktop parity with the
    // CheckSequence preferences panel). The bridge populates this set
    // from @AppStorage before running a sequence check; both the
    // SequenceChecker callbacks and the model/effect-level checks
    // (CustomModel / SketchEffect, which route through GetUICallbacks)
    // consult it. Option ids match desktop: "DupUniv", "NonContigChOnPort",
    // "PreviewGroup", "DupNodeMG", "TransTime", "CustomSizeCheck",
    // "SketchImage".
    void SetDisabledCheckOptions(const std::set<std::string>& options) { _disabledCheckOptions = options; }
    bool IsCheckOptionDisabled(const std::string& option) const { return _disabledCheckOptions.count(option) > 0; }
    UICallbacks* GetUICallbacks() override;

    // Rewrite just the `<Viewpoints>` subtree of the on-disk
    // xlights_rgbeffects.xml so saved-as / delete survive app restart.
    // Preserves every other node (models, layoutGroups, settings, …)
    // by re-reading the file, replacing the Viewpoints child, and
    // writing back. Returns false if the file couldn't be read /
    // serialized. Heavy-ish (one disk round-trip per save), but
    // viewpoint edits are a rare user action.
    bool SaveViewpoints();

    // Rewrite just the `<views>` subtree of the on-disk
    // xlights_rgbeffects.xml, same load-modify-write shape as
    // SaveViewpoints(). View definitions (name + ordered model list)
    // live in the show file, not the sequence, so a view edit is only
    // durable once this runs.
    bool SaveViews();

    // Mark a model as having dirty in-memory <stateInfo> so the next
    // SaveModelStates() call rewrites its on-disk entry. DMX state
    // saves are the current caller; future model-edit flows can
    // tag the same path.
    void MarkModelStateDirty(const std::string& modelName) {
        if (!modelName.empty()) _dirtyStateModels.insert(modelName);
    }

    // For each model in `_dirtyStateModels`, locate its `<model>` node
    // in xlights_rgbeffects.xml, drop the existing `<stateInfo>` children,
    // and rewrite them from the live `Model::GetStateInfo()` map via
    // `Model::WriteStateInfo`. One disk round-trip per call. Clears
    // the dirty set on success. Returns false on read/write failure;
    // missing model nodes are skipped with a warning but don't fail
    // the save.
    bool SaveModelStates();

    // Layout edits. Every edit marks what it changed; a save patches those
    // records from memory into the file (see utils/LayoutDirt.h), and the
    // marks move LayoutGeneration(), which a live session watches.
    // Many edits write straight to the model's screen location, which leaves its
    // change count alone; the groups containing it only rebuild when that moves.
    void MarkLayoutModelDirty(const std::string& modelName) {
        _layoutDirt.MarkModel(modelName);
        if (Model* m = AllModels.GetModel(modelName)) m->IncrementChangeCount();
    }
    void MarkLayoutViewObjectDirty(const std::string& objectName) { _layoutDirt.MarkViewObject(objectName); }
    void MarkViewObjectCreated(const std::string& objectName) { _layoutDirt.MarkViewObjectCreated(objectName); }
    void MarkViewObjectDeleted(const std::string& objectName) { _layoutDirt.MarkViewObjectDeleted(objectName); }
    void MarkViewObjectRenamed(const std::string& oldName, const std::string& newName) { _layoutDirt.MarkViewObjectRenamed(oldName, newName); }
    void MarkModelRenamed(const std::string& oldName, const std::string& newName) { _layoutDirt.MarkModelRenamed(oldName, newName); }
    // A model (not a group) was deleted from the manager.
    void MarkModelDeleted(const std::string& modelName) { _layoutDirt.MarkModelDeleted(modelName); }
    void MarkGroupCreated(const std::string& groupName) { _layoutDirt.MarkGroupCreated(groupName); }
    void MarkGroupDeleted(const std::string& groupName) { _layoutDirt.MarkGroupDeleted(groupName); }
    void MarkGroupRenamed(const std::string& oldName, const std::string& newName) { _layoutDirt.MarkGroupRenamed(oldName, newName); }
    bool HasDirtyLayoutModels() const { return _layoutDirt.HasChanges(); }
    // xlights_networks.xml is always rewritten whole.
    void MarkControllersDirty() { _layoutDirt.MarkControllers(); }
    bool AreControllersDirty() const { return _layoutDirt.Controllers(); }
    // Refuses (returns false, edits stay pending) to overwrite
    // xlights_rgbeffects.xml or xlights_networks.xml when someone else
    // changed it since it was loaded, unless overwriteExternalChanges.
    bool SaveLayoutChanges(bool overwriteExternalChanges = false);
    // Paths of the files the next SaveLayoutChanges() has edits for that
    // were changed on disk by someone else.
    std::vector<std::string> LayoutFilesChangedOnDisk() const;
    // Writes this session's version of each file in LayoutFilesChangedOnDisk()
    // to a timestamped copy beside it, leaving the changed files alone, and
    // saves the rest as usual. Returns the copies written.
    std::vector<std::string> SaveLayoutChangesAsCopies();
    // Layout autosave: write the pending edits to this install's
    // autosave folder (ShowAutosave::LayoutAutosavePath) without touching
    // the real file or clearing the dirty sets, so unsaved layout work
    // survives a crash or a force-quit. Desktop's equivalent is
    // `SaveWorkingLayout()` → `SaveEffectsFile(true)`; it can rebuild
    // the whole file from memory, whereas this patches a copy of the
    // live file, which is why the two share only the location.
    // Returns false when there is nothing pending or the write fails.
    bool AutosaveLayoutChanges();
    // Whether a layout autosave from an earlier session should be offered
    // back: this install's (checked first), else one an older version left
    // in the show folder. A stale one of ours is removed. The checked
    // autosave is what the calls below act on.
    AutosaveCheck CheckLayoutAutosave();
    // Writes the checked autosave over the rgbeffects file (keeping the
    // current file as a copy first when keepCurrentAsCopy). Reload the show
    // afterwards.
    bool RestoreLayoutAutosave(bool keepCurrentAsCopy, std::string* keptCopyPath = nullptr);
    // Writes the checked autosave beside the rgbeffects file as a copy.
    std::string SaveLayoutAutosaveAsCopy();
    // Keeps the checked autosave but stops offering it.
    void DeclineLayoutAutosave();
    // Restore Backup replaced these files: their earlier autosaves are no
    // longer offered (ShowAutosave::RetireAutosavesOf).
    void RetireAutosavesOf(const std::vector<std::string>& restoredFiles);

    // Merging with what someone else saved (the files LayoutFilesChangedOnDisk()
    // names, or the effect presets). This session's side of the layout is the
    // version that was loaded with this session's edits applied, so an item
    // both sides edited is a conflict rather than silently patched over.
    enum class ShowFileSet { Layout, Presets };
    // Builds the merge; it stays pending until committed or cancelled. False
    // when a changed file cannot be merged (its loaded version is not known).
    bool PrepareShowFileMerge(ShowFileSet which);
    ShowSaveMerge::Plan* PendingShowFileMerge() {
        return _pendingMergeLive && _pendingIncoming ? &_pendingIncoming->Plan() : _pendingMerge.get();
    }
    // Writes the merged files once every conflict is resolved, brings memory
    // up to them and clears the edits it saved. On success *report holds the
    // save report when it has something to say (else empty). When a file
    // changed again meanwhile and the new merge needs decisions, returns false
    // with *needsDecisions set and the new merge pending.
    bool CommitShowFileMerge(std::string* report, std::string* error, bool* needsDecisions);
    void CancelShowFileMerge() {
        if (_pendingMergeLive) {
            _pendingMergeLive = false;
            return;
        }
        _pendingMerge.reset();
        _pendingCopy.reset();
    }

    // Someone else's changes to the shared show files, brought into the open
    // show as soon as they land (iPadShowFileWatch.cpp). Main thread, on a
    // timer. No edits here to a changed file: it is reloaded in place. Edits
    // here: merged in memory (the edits stay unsaved on top of their file).
    // Conflicts: nothing changes until ReviewIncomingShowChanges and the
    // conflict sheet decide them; until then a save merges as usual.
    enum class IncomingShowChanges {
        None,           // nothing new
        Applied,        // brought in; *banner says what
        NeedsDecisions, // *banner says how many; offer Review
        CannotMerge,    // *banner says so; the save asks what to do
        Cleared,        // pending changes were settled by a save
    };
    IncomingShowChanges CheckShowFilesOnDisk(std::string* banner);
    // Merges the pending incoming changes again (memory may have changed) and,
    // when they still need decisions, makes them the merge the conflict sheet
    // shows (PendingShowFileMerge, IsShowFileMergeLive); CommitShowFileMerge
    // then brings them into memory without writing anything. They may also
    // have been applied (nothing to decide any more) or cleared.
    IncomingShowChanges ReviewIncomingShowChanges(std::string* banner);
    bool IsShowFileMergeLive() const { return _pendingMergeLive; }
    void StopWatchingShowFiles();

    // Conflicted copies a sync client left of the show files
    // (ShowConflictedCopies), offered after the show loads. Preparing one
    // makes its merge the pending merge: the same conflict list, then
    // CommitShowFileMerge writes it, moves the copy to the backup folder and
    // brings memory up to the merged file.
    std::vector<ShowConflictedCopies::Found> FindConflictedCopies() const;
    bool IgnoreConflictedCopy(const std::string& copyPath);
    bool PrepareConflictedCopyMerge(const std::string& copyPath, std::string* error);
    bool PendingMergeIsConflictedCopy() const { return _pendingCopy.has_value(); }

    // ---- Collaboration sessions ----
    // Set by the collaboration bridge whenever the session changes.
    // liveLayout: the session edits the layout together; host: this
    // device hosts it.
    void SetCollabSession(bool inSession, bool liveLayout, bool host);
    bool InCollabSession() const { return _collabInSession; }
    bool InLiveLayoutSession() const { return _collabInSession && _collabLiveLayout; }
    bool IsCollabHost() const { return _collabInSession && _collabHost; }
    // The sequence settings (header, media, timing, type, render mode,
    // alternate tracks) stay frozen for the whole session, whether or not
    // the layout is live. True (and logged) when `what` is refused.
    bool RefusesSequenceSettingsWrite(const char* what) const;
    // In a live layout session only the host writes the layout and
    // controller files; a client keeps its edits in memory, where the
    // session carries them to the host. True (and logged) when refused.
    bool RefusesLayoutFileWrite(const char* what) const;
    // A live layout session: changes that are normally written straight to
    // the layout file (views, viewpoints, model states) are kept as edits
    // instead, so they travel with the layout and only the host saves them.
    bool DefersLayoutWrites() const { return InLiveLayoutSession(); }
    // Bringing changes others saved on disk into memory: a client in a
    // live layout session leaves that to the host.
    bool HoldsIncomingShowChanges() const { return InLiveLayoutSession() && !_collabHost; }

    // Moves whenever the layout or controllers in memory may have changed:
    // every marked edit, NoteLayoutEdit, a model added / replaced / removed,
    // and the recorded layout files changing (a save or a merge). Main
    // thread.
    uint64_t LayoutGeneration();
    // A layout editor action is about to change memory (called by the
    // bridges' layout-edit gate), so the generation moves even for an edit
    // that marks nothing.
    void NoteLayoutEdit();
    // A touch gesture that moves or resizes layout objects is under way.
    void SetLayoutGestureActive(bool active) { _layoutGestureActive = active; }
    bool IsLayoutGestureActive() const { return _layoutGestureActive; }
    // Layout objects (by name) someone else in the session has open in a
    // modal editor: read-only here until they close it.
    void SetCollabReadOnlyObjects(std::set<std::string> names) { _collabReadOnly = std::move(names); }
    bool IsCollabReadOnly(const std::string& name) const { return _collabReadOnly.count(name) != 0; }
    // Edits are still arriving: a gesture is active, or the layout changed
    // within the last `quietMs`.
    bool LayoutEditRecentlyActive(int quietMs);
    // xlights_rgbeffects.xml and xlights_networks.xml as memory holds them
    // (what a save would write). Writes nothing and leaves the edits
    // pending. False when no loaded version of the layout file is known.
    bool SerializeLayoutFiles(std::string& rgbEffects, std::string& networks);
    // Brings memory from `currentRgb` (SerializeLayoutFiles now) to
    // `targetRgb` and, when `networksDiffer`, the controllers to
    // `targetNetworks`. Stops rendering first and returns false when it
    // could not (try again). The applied layout stays an unsaved change, so
    // a host's next save writes it.
    bool ApplyLiveLayout(const std::string& currentRgb, const std::string& targetRgb, bool rgbDiffers,
                         const std::string& targetNetworks, bool networksDiffer, ShowMergeApply::LayoutChanges& changes);
    // Deletes a model or group and marks it, and the groups and chained
    // models the delete changes, for the save.
    bool DeleteModelMarked(const std::string& name);
    // ModelManager reports its own layout changes (a delete) here.
    void MarkRgbEffectsChanged() override { NoteLayoutEdit(); }

private:
    bool _collabInSession = false;
    bool _collabLiveLayout = false;
    bool _collabHost = false;
    uint64_t _layoutGeneration = 0;
    uint64_t _layoutEditNotes = 0;
    uint64_t _seenDirtGeneration = 0;
    uint64_t _seenEditNotes = 0;
    unsigned int _seenModelGeneration = 0;
    uint64_t _seenRecordedHash = 0;
    bool _layoutGestureActive = false;
    std::set<std::string> _collabReadOnly;
    std::chrono::steady_clock::time_point _layoutChangedAt{};
    // This session's xlights_rgbeffects.xml: the base memory is patched
    // from, with the edits applied. nullopt when the base is unknown.
    std::optional<std::string> MemoryLayoutText();
    // Reloads what this app keeps of the layout sections only the host's
    // editors handle (settings, layoutGroups, colors) from `root`.
    void ReloadHostLayoutSections(pugi::xml_node root, const std::set<std::string>& sections);
    void LoadLayoutSettings(pugi::xml_node settingsNode);
    void LoadNamedLayoutGroups(pugi::xml_node root);
    void LoadPalette(pugi::xml_node root);
    void WriteViewsTo(pugi::xml_node root);
    void WriteViewpointsTo(pugi::xml_node root);

    std::vector<ShowFileLiveMerge::LocalFile> LiveShowFiles();
    void KeepLiveSessionBase(const ShowFileLiveMerge::Applied& applied);
    // userInitiated (Review) may wait for the render to stop; the timer only
    // tries briefly and backs off, since it runs on the main actor.
    IncomingShowChanges HandleIncomingShowChanges(std::string* banner, bool userInitiated = false);
    bool CommitIncomingShowChanges(std::string* report, std::string* error, bool* needsDecisions);
    std::unique_ptr<ShowFileWatcher> _showFileWatcher;
    std::chrono::steady_clock::time_point _incomingRetryAt{};
    int _incomingRetries = 0;
    std::unique_ptr<ShowFileLiveMerge::Incoming> _pendingIncoming;
    bool _pendingMergeLive = false;
    std::vector<ShowSaveMerge::FileToSave> ShowFilesToMerge(ShowFileSet which);
    void ClearLayoutDirt();
    std::unique_ptr<ShowSaveMerge::Plan> _pendingMerge;
    ShowFileSet _pendingMergeSet = ShowFileSet::Layout;
    std::optional<ShowConflictedCopies::Found> _pendingCopy;
    ShowConflictedCopies::BaseChoice _pendingCopyBase;
    bool CommitConflictedCopyMerge(std::string* report, std::string* error, bool* needsDecisions);
    std::string _checkedLayoutAutosavePath;
    // Shared body of SaveLayoutChanges / AutosaveLayoutChanges. Empty
    // targetPath means the real rgbeffects file.
    bool SaveLayoutChangesTo(const std::string& targetPath, bool clearDirty, bool overwriteExternalChanges = false);
    bool PatchLayoutDocument(pugi::xml_document& doc);
    bool HasLayoutDirt() const;
    // Writes every in-memory layout id into a patched rgbeffects document
    // before it goes to disk. Every rgbeffects write calls this.
    void StampLayoutIds(pugi::xml_node root) const;

public:
    // Clear the dirty set without writing to disk — used after a
    // Discard Changes that has rolled back every in-memory edit
    // through the undo stack. The undo restores re-marked every
    // model dirty; without this clear, hasUnsavedLayoutChanges()
    // reports true and the Save button stays enabled.
    void ClearDirtyLayoutModels() {
        // A layout a live session brought in is still not on disk.
        if (_layoutDirt.Base()) {
            _layoutDirt.AdoptBase(*_layoutDirt.Base());
        } else {
            _layoutDirt.ClearLayout();
        }
        _layoutDirt.ClearControllers();
    }

    // Phase J-2 — layout undo. Snapshot the common-properties
    // surface (centre, dimensions, rotation, locked, layoutGroup,
    // controllerName) of `modelName` onto an in-memory undo stack.
    // Caller is expected to push BEFORE making the edit. UndoLast
    // pops the most recent snapshot and reapplies its values
    // through the regular setters, which marks the model dirty
    // again so the change persists on next save. Each stack entry
    // is one step (one user gesture) holding a snapshot per model it
    // touched, so one undo reverts the whole gesture. Stack is capped
    // at 100 steps (oldest dropped on overflow).
    // J-17 — undo entry now discriminated. Models capture
    // hcenter/vcenter/dcenter + width/height/depth + rotation +
    // locked + layoutGroup + controllerName. View objects use
    // world-pos + scale matrix instead of width/height/depth.
    // Heightmap entries snapshot just the PointData string.
    enum class UndoTarget : uint8_t {
        Model,
        // Centre only. A Model Set peer is translated by a move of
        // another member but nothing else about it changes, so undo
        // must not touch its size / controller / group either.
        ModelPosition,
        ViewObject,
        ViewObjectHeightmap,
        // The whole layout files (an automation layout edit), restored
        // through ApplyLiveLayout.
        LayoutFiles,
    };
    struct LayoutUndoEntry {
        UndoTarget target = UndoTarget::Model;
        std::string modelName;          // Model name OR VO name.
        // Common transform fields (used by Model + VO entries).
        float hcenter = 0, vcenter = 0, dcenter = 0;
        float width = 0, height = 0, depth = 0;   // Model only.
        float scaleX = 1, scaleY = 1, scaleZ = 1; // VO only.
        float rotateX = 0, rotateY = 0, rotateZ = 0;
        bool  locked = false;
        std::string layoutGroup;
        std::string controllerName;     // Model only.
        // Heightmap snapshot — comma-delimited point data string.
        std::string pointData;
        // LayoutFiles: the layout before and after the step.
        std::string rgbEffects;
        std::string networks;
        std::string afterRgbEffects;
        std::string afterNetworks;
        // The networks file is the same before and after; kept once in `networks`.
        bool sharedNetworks = false;
    };
    using LayoutUndoStep = std::vector<LayoutUndoEntry>;
    void PushLayoutUndoSnapshotForModel(const std::string& modelName);
    // One undo step covering every named model. With
    // `includeSetPeers`, the other members of each model's Model Set
    // get a position-only entry too - pass it for the operations that
    // translate Set peers (body drag, align, distribute).
    void PushLayoutUndoSnapshotForModels(const std::vector<std::string>& modelNames,
                                         bool includeSetPeers);
    // J-17 — capture a view-object's common transform + locked
    // state. Caller pushes BEFORE the edit.
    void PushLayoutUndoSnapshotForViewObject(const std::string& objectName);
    // J-17 — capture a terrain VO's heightmap data. Called once
    // per edit-tap so undo rolls back individual brushes.
    void PushTerrainHeightmapUndoSnapshot(const std::string& terrainName);
    // One step that takes back an automation layout change, keeping later edits.
    void PushLayoutFilesUndo(const Collab::LayoutFiles& before, const Collab::LayoutFiles& after);
    bool UndoLastLayoutChange();
    // Why the last UndoLastLayoutChange did not apply ("" when it did or had no reason to give).
    const std::string& LayoutUndoMessage() const { return _layoutUndoMessage; }
    bool CanUndoLayoutChange() const { return !_layoutUndoStack.empty(); }
    size_t LayoutUndoDepth() const { return _layoutUndoStack.size(); }

    // Model pixel data for a given frame — returns (x, y, r, g, b) tuples
    struct PixelData {
        float x, y;
        uint8_t r, g, b;
    };
    std::vector<PixelData> GetModelPixels(const std::string& modelName, int frameMS);
    std::vector<PixelData> GetAllModelPixels(int frameMS);

    // Per-state effect bracket colours, sourced from the show folder's
    // <colors> palette in xlights_rgbeffects.xml. Falls back to desktop
    // defaults (xLights_color[] in ColorManager.h) when a key is absent —
    // so a fresh show with no palette customisations gets the same look
    // as desktop xLights, and a customised palette round-trips between
    // the two clients.
    enum class EffectBracketState {
        Default = 0,
        Selected,
        Locked,
        Disabled,
    };
    struct PaletteColor {
        uint8_t r = 0, g = 0, b = 0;
    };
    PaletteColor GetEffectBracketColor(EffectBracketState state) const;

private:
    // Show state (managers, sequence, render engine, directories, seq data,
    // modelsChangeCount) is inherited from xLightsShowContext. Only iPad-specific
    // members live here.

    // Guards the invariant that no render may START while AllModels/AllObjects
    // are being rebuilt or merged. AbortRender only drains the jobs already in
    // flight; a show-folder load then spends seconds in ObtainAccessToURL,
    // OutputManager::Load and the rgbeffects parse before AllModels.clear(),
    // and the main run loop keeps ticking throughout - the 0.5s dirty poll
    // (SequencerViewModel.startDirtyPolling -> RenderDependentModels) lands
    // squarely in that window and starts a fresh render whose workers then
    // resolve names out of the ModelManager being cleared. Take it through
    // ModelMutationScope to mutate, and via try_lock in every render kickoff.
    // It also guards reallocating _seqData and closing the sequence.
    std::timed_mutex _modelMutationGate;
    // See ModelReadScope. Taken after _modelMutationGate.
    std::timed_mutex _modelLifetimeLock;
    // No full render has finished, and no fseq was loaded, since the sequence was
    // opened, its frames were reallocated, or the last full render started:
    // frames may be blank. The engine's
    // aborted job count can't tell, as any later Render() resets it.
    std::atomic<bool> _fullRenderIncomplete{ false };
    // The last full render was stopped rather than leaving rows out, or there was none since
    // the frames were reallocated.
    std::atomic<bool> _fullRenderStopped{ false };
    // The frames a canvas mode sequence draws on were not loaded from its fseq, or are gone or
    // partly drawn on. A render over them must not replace that file (see WriteFseq).
    std::atomic<bool> _canvasFramesLost{ false };
    // The fseq ReloadLostCanvasFrames loads. Locked, as saves set it on the main thread.
    std::string _canvasFramesFile;
    mutable std::mutex _canvasFramesFileLock;
    void SetCanvasFramesFile(const std::string& fseqPath);
    // Edit renders that lost the _modelMutationGate try_lock. Dropping one lost
    // the edit's render outright: nothing marks the element dirty on that path,
    // so SequenceElements::modelsToRender never sees it and the 0.5s
    // RenderDependentModels sweep has nothing to retry. Deferred here instead,
    // merged per model, and drained by the next sweep that wins the gate.
    std::mutex _deferredEditRenderLock;
    struct DeferredEditRender {
        int startMs = 0;
        int endMs = 0;
        bool clear = false;
    };
    std::map<std::string, DeferredEditRender> _deferredEditRenders;
    void DeferEditRender(const std::string& model, int startms, int endms, bool clear);
    // Sets node colours with the gate already held by the caller — lets the
    // pixel getters take it once for the colour refresh and their own walk
    // (std::timed_mutex is not recursive).
    void SetModelColorsUnlocked(int frameMS);
    void SetModelColorsUnlocked(int frameMS, const std::vector<Model*>& models, iPadModelPreview* preview = nullptr);

    // Read-only "From Base" preset library (the shared _effectPresetManager is
    // in the base).
    EffectPresetManager _basePresetManager;

    // Virtual preview canvas size — desktop defaults.
    int _previewWidth = 1280;
    int _previewHeight = 720;
    bool _display2DCenter0 = false;
    bool _display2DGrid = false;
    long _display2DGridSpacing = 100;
    bool _display2DBoundingBox = false;
    bool _layoutMode3D = true;
    std::string _showGuid;
    std::atomic<bool> _exportInProgress{false};

    // Live house-preview camera snapshot (see SetHousePreviewCamera). Published
    // by the on-screen house-preview bridge, read by the offscreen exporter.
    PreviewCamera _hpCamera2d{false};
    PreviewCamera _hpCamera3d{true};
    bool _hpCameraIs3d = false;
    int _hpCameraCanvasW = 0;
    int _hpCameraCanvasH = 0;
    bool _hpCamValid = false;

    std::string _backgroundImage;
    int _backgroundBrightness = 100;
    int _backgroundAlpha = 100;
    bool _scaleBackgroundImage = false;

    std::vector<NamedLayoutGroup> _namedLayoutGroups;
    std::string _activeLayoutGroup = "Default";

    // B85 phoneme dictionary, lazy-loaded.
    std::unique_ptr<PhonemeDictionary> _phonemeDict;


    // Models whose in-memory <stateInfo> map has diverged from the
    // on-disk xlights_rgbeffects.xml. SaveModelStates() reads + drains
    // this set.
    std::set<std::string> _dirtyStateModels;

    // Layout and controller edits not saved yet.
    LayoutDirt _layoutDirt;

    // J-2 — undo stack for layout edits. Bounded to 100 steps.
    std::deque<LayoutUndoStep> _layoutUndoStack;
    std::string _layoutUndoMessage;
    bool _layoutUndoNeverApplies = false;
    static constexpr size_t kLayoutUndoMaxDepth = 100;
    static constexpr size_t kLayoutUndoMaxFileBytes = 64u * 1024 * 1024;
    bool CaptureModelUndoEntry(const std::string& modelName, LayoutUndoEntry& e) const;
    bool ApplyLayoutUndoEntry(const LayoutUndoEntry& e);
    void PushLayoutUndoStep(LayoutUndoStep&& step);

    // Cache of the show folder's <colors> palette so per-frame bracket
    // queries don't re-scan XML. Populated on every LoadShowFolder.
    // Empty entries fall through to ColorManager defaults at lookup
    // time (see GetEffectBracketColor).
    std::map<std::string, PaletteColor> _palette;

    // B43: -1 = main sequence audio, 0..N-1 = alt track index.
    int _waveformTrackIndex = -1;

    // Check-Sequence per-check disable flags + the lazily-created
    // UICallbacks adapter that surfaces them to CustomModel / SketchEffect.
    std::set<std::string> _disabledCheckOptions;
    std::unique_ptr<UICallbacks> _checkUICallbacks;

    // Preset model scaffolding — lazily built on first preview render.
    Model* _presetModel = nullptr;
    std::unique_ptr<ModelManager> _presetModelManager;
    SequenceElements _presetSequenceElements{ this };
    SequenceData _presetSequenceData;

    // Ensures the render engine + its pool are ready before using them
    // from a preview render path (before `RenderAll` has been called).
    void EnsureRenderEngine();

    // Gives the render cache the open sequence's folder and the current mode and size. Only when
    // a sequence opens, so nothing it holds changes under a render.
    void AttachRenderCache(const std::string& path);
    std::string RenderCacheSignature();
    std::string RenderCacheSequenceInfo() const;
    // Call with the gate held, before a render starts.
    void DropOutdatedRenderCache();
    std::string _renderCacheFolder;
    std::string _renderCacheBuild;
    // Counters that move when something other than effect settings changes what is drawn.
    std::array<uint64_t, 7> RenderCacheInputs() const;
    std::array<uint64_t, 7> _renderCacheInputs{};

    // Reads the `render.cacheMode` app preference (written by the Folder
    // Config → Rendering picker via @AppStorage) and returns one of the
    // RenderCache::Enable values: "Disabled" | "Locked Only" | "Enabled".
    // Defaults to "Disabled": the render cache trades memory + disk to
    // speed re-renders, and both are scarce on iPad — desktop defaults to
    // the milder "Locked Only", but iPad starts fully off.
    std::string ReadRenderCacheMode() const;

    // Reads the `render.cacheMaxMB` app preference (Folder Config →
    // Rendering "Maximum Render Cache Size" picker, stored in MB; 0 =
    // Unlimited). Absent key → 50 MB, the iPad default. Fed to
    // RenderCache::SetMaximumSizeMB when a sequence opens.
    size_t ReadRenderCacheMaxMB() const;

    // FSEQ-1 — FSEQ export format preferences, written by the Folder
    // Config → Rendering pickers via @AppStorage. Compression returns
    // one of "zstd" | "zlib" | "none" (default "zstd"); level is the
    // zstd compression level 1..22 (default 2, ignored for zlib/none).
    std::string ReadFseqCompression() const;
    int ReadFseqCompressionLevel() const;

    // Re-allocates `_sequenceData` only when the sequence's shape
    // (numChannels / numFrames / frameTime) has actually changed.
    // Normally a no-op — OpenSequence pre-allocates once and
    // subsequent RenderAll passes reuse. Triggers a fresh init
    // after duration / frame-rate / channel-count mutations.
};
