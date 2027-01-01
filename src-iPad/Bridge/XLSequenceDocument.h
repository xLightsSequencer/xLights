#pragma once

#import <Foundation/Foundation.h>
#import <CoreGraphics/CGBase.h>

// ObjC bridge for iPadRenderContext — callable from Swift.
// Manages show folder loading and sequence access.

@class XLCheckSequenceIssue;
@class XLFindEffectResult;
@class XLLightTest;

NS_ASSUME_NONNULL_BEGIN

// Posted (main queue) when the layout lock turns on or off or changes its reason.
extern NSString* const XLLayoutLockChangedNotification;
// Posted (main queue) when a command changed the sequence duration or the
// alternate audio tracks (an edit, its undo/redo, or a collaborator's).
extern NSString* const XLSequenceSettingsChangedNotification;

// FPP Connect upload progress callback. Single protocol used by both
// the per-FPP config / finalize phases (where there's only one
// target) and the parallel multi-target sequence upload (where
// frames fan out to every selected FPP at once). Callers route
// per-FPP progress by supplying the FPP's IP address; the config
// callers just pass their one IP.
//
// All methods are called from background threads — the Swift
// implementation must guard mutable state. `setProgress:forIPAddress:`
// fires repeatedly from the bridge's per-frame loop and from libcurl's
// transfer callbacks; `isCancelled` is polled between frames and on
// each curl pump iteration so the user can stop a fan-out mid-flight.
@protocol XLFPPUploadProgress <NSObject>
- (void)setProgress:(int)value forIPAddress:(NSString*)ipAddress;
- (BOOL)isCancelled;
@end

// An autosave left by an earlier session that could be offered back
// (core ShowAutosave). mine: this device wrote it and the real file is
// as it was based on. conflict: this device wrote it, but the real
// file was changed since (someone else saved). legacy: written by an
// older version, so it may be someone else's.
typedef NS_ENUM(NSInteger, XLAutosaveOfferKind) {
    XLAutosaveOfferKindNoOffer = 0,
    XLAutosaveOfferKindMine = 1,
    XLAutosaveOfferKindConflict = 2,
    XLAutosaveOfferKindLegacy = 3,
};

@interface XLAutosaveOffer : NSObject
@property (nonatomic, readonly) XLAutosaveOfferKind kind;
@property (nonatomic, readonly, nullable) NSDate* savedAt;
// Device that wrote it; empty for a legacy autosave.
@property (nonatomic, readonly) NSString* device;
@end

@interface XLChangedModelRange : NSObject
@property (nonatomic, readonly) NSString* modelName;
@property (nonatomic, readonly) int startMS;
@property (nonatomic, readonly) int endMS;
@end

// What applying a preset changed.
@interface XLPresetApplyResult : NSObject
@property (nonatomic, readonly) BOOL applied; // any effect was added
@property (nonatomic, readonly) NSArray<XLChangedModelRange*>* changedRanges;
@end

@interface XLSequenceDocument : NSObject

// Show folder
- (BOOL)loadShowFolder:(NSString*)path;
- (BOOL)loadShowFolder:(NSString*)path mediaFolders:(NSArray<NSString*>*)mediaFolders;
// `progress` runs on the loading thread with the phase name and 0-100.
- (BOOL)loadShowFolder:(NSString*)path
          mediaFolders:(NSArray<NSString*>*)mediaFolders
              progress:(nullable void (^)(NSString* _Nonnull status, int percent))progress;

// Register/refresh a persistent security-scoped bookmark for a folder path.
// Call this whenever the user picks a folder via UIDocumentPicker so the
// bookmark is stored in UserDefaults and access survives app restart.
+ (BOOL)obtainAccessToPath:(NSString*)path enforceWritable:(BOOL)enforceWritable;

// Convert an SVG file into the Sketch effect's SketchDef string
// (normalised 0..1 paths). Returns an empty string when the file
// can't be parsed. Shares the desktop assist panel's nanosvg
// conversion via src-core/effects/SketchSVGImport.
+ (NSString*)sketchDefFromSVGFile:(NSString*)path NS_SWIFT_NAME(sketchDef(fromSVGFile:));

// Show / media folder accessors — needed by the file-relocation logic
// so Swift can tell whether a picked URL is already inside the
// enforced roots.
- (NSString*)showFolderPath;
- (NSArray<NSString*>*)mediaFolderPaths;

// Write Library/Logs/xlShowStats.txt — model/group/node counts and the
// rgbeffects/networks file sizes for the loaded show. Counts and sizes
// only, never names or paths, so it is safe to include in the automatic
// diagnostic upload (which deliberately excludes user content). Lets a
// slow-launch or slow-load report be correlated against show size
// without shipping the user's show. Call after a show folder loads.
- (void)writeShowStatsSidecar;

// Copy `sourcePath` into `<showFolder>/<subdirectory>`, appending `_N`
// to the basename on collision. Returns the destination absolute path
// on success, nil on failure (no show folder loaded, copy error).
- (nullable NSString*)moveFileToShowFolder:(NSString*)sourcePath
                                 subdirectory:(NSString*)subdirectory;

// Copy `sourcePath` into `<mediaFolderPath>/<subdirectory>`.
// `mediaFolderPath` must already be in `mediaFolderPaths`; unknown
// paths are rejected so the "media always lives in a configured root"
// invariant isn't broken.
- (nullable NSString*)copyFileToMediaFolder:(NSString*)sourcePath
                                mediaFolderPath:(NSString*)mediaFolderPath
                                 subdirectory:(NSString*)subdirectory;

// True iff `path` is under the show folder or any configured media
// folder. Used to decide whether a picked file needs copying.
- (BOOL)pathIsInShowOrMediaFolder:(NSString*)path;

// Compute a show-folder-relative path (e.g. `Images/foo.png`). Absolute
// paths outside the show folder round-trip unchanged so media-folder
// files aren't clobbered.
- (NSString*)makeRelativePath:(NSString*)path;

// Sequence
- (BOOL)openSequence:(NSString*)path;
- (void)closeSequence;
- (BOOL)isSequenceLoaded;

// xsqz open: `pkgPath` is a `.xsqz` / `.zip` / `.piz` package.
// Extracts it to a temp dir (via `SequencePackage`), swaps the
// show folder to that temp dir, and opens the inner `.xsq`.
// On a subsequent `-saveSequence`, the bridge re-packs the
// temp dir back into `pkgPath` atomically — see
// `-[saveSequence]`. `-closeSequence` wipes the temp dir and
// restores whatever show folder was active before the open.
//
// May take a noticeable time for large packages (disk I/O on
// many-MB zips); Swift callers should dispatch this off the
// main queue and show a progress affordance.
//
// Returns NO if extraction fails, the package has no `.xsq`
// inside, or the internal open fails.
- (BOOL)openPackagedSequence:(NSString*)pkgPath NS_SWIFT_NAME(openPackagedSequence(atPath:));

// YES iff the currently-open sequence was opened via
// `-openPackagedSequence:` and hasn't been closed yet. The
// Swift UI uses this to skip "Save As to new xsq" affordances
// that would break out of the package.
- (BOOL)isPackagedSequence;

// Absolute path of the `.xsqz` the current session was opened
// from. Empty when the current sequence isn't packaged.
- (NSString*)packagePath;

// E-2 — create a fresh sequence on disk at `savePath` and
// immediately open it as the active document. `type` is one of
// "Media" / "Animation" / "Effect"; `mediaPath` is required for
// Media and ignored otherwise (paths are resolved through the
// show folder). `durationMS` and `frameMS` write the XML head
// attributes matching the desktop wizard's output; a Media
// sequence gets the length of its audio instead, if that can
// be read. Returns NO on failure; closes any previously-open
// sequence before starting.
- (BOOL)newSequenceAtPath:(NSString*)savePath
                       type:(NSString*)type
                  mediaPath:(NSString*)mediaPath
                 durationMS:(int)durationMS
                    frameMS:(int)frameMS;

// Save the currently-open sequence back to its on-disk path. Returns
// NO if there's no sequence loaded, the path is empty, the XML
// write fails, or someone else changed the file on disk since it was
// opened (see `changedSequenceFileName`). Marks the sequence clean on
// success.
- (BOOL)saveSequence;
// The same save, made after the user chose to overwrite a file someone
// else changed.
- (BOOL)saveSequenceOverwritingExternalChanges NS_SWIFT_NAME(saveSequenceOverwritingExternalChanges());
// File name of the open sequence when someone else (or another app)
// rewrote it since it was opened or last saved here; nil otherwise.
- (nullable NSString*)changedSequenceFileName NS_SWIFT_NAME(changedSequenceFileName());
// Write this session's sequence to a timestamped copy beside the
// original (`<name>_mine_<stamp>.xsq`), leaving the original and the
// dirty state alone. Returns the copy's path, nil on failure.
- (nullable NSString*)saveSequenceCopy NS_SWIFT_NAME(saveSequenceCopy());

/// Groups the edits made until the matching `endCommandBatch` into one
/// labelled change for command observers (one paste, one drag commit).
/// Calls nest; only the outermost end delivers the batch. Undo stays with
/// the caller's own undo registration.
- (void)beginCommandBatch:(NSString*)label NS_SWIFT_NAME(beginCommandBatch(_:));
- (void)endCommandBatch NS_SWIFT_NAME(endCommandBatch());

// TOOLS-1b — Purge Render Cache (Tools menu): drop all on-disk
// render-cache items for the current sequence. Frees disk/iCloud
// quota; the next render repopulates. No-op if no sequence is open.
- (void)purgeRenderCache NS_SWIFT_NAME(purgeRenderCache());

// TOOLS-1 — Purge Download Cache (Tools menu): drop the shared
// downloaded-file cache (vendor catalog, images, model/shader
// downloads). Independent of any loaded sequence.
- (void)purgeDownloadCache NS_SWIFT_NAME(purgeDownloadCache());

// Save to a new path (Save As / Export). `path` must end in `.xsq`;
// the caller is responsible for obtaining security-scoped access
// to the destination via `-obtainAccessToPath:…` before calling.
// On success updates the sequence's internal path so subsequent
// `-saveSequence` writes to the new location.
- (BOOL)saveSequenceAs:(NSString*)path;

// Per-region .xsq export (desktop DoExportSongRegion,
// TabSequence.cpp:2114). Writes a standalone sequence at `path`
// containing only the effects in [startMS,endMS), offset to start at
// 0, with the duration trimmed to the region and (when the sequence
// has audio) a trimmed `.m4a` written alongside and referenced as the
// new mediaFile. Built wx-free by post-windowing the document
// `SequenceFile::BuildDocument` produces — no SequenceElements
// deep-copy needed. Returns an empty string on success, else a short
// human-readable error.
- (NSString*)exportSongRegionToPath:(NSString*)path
                            startMS:(int)startMS
                              endMS:(int)endMS
                               name:(NSString*)regionName
    NS_SWIFT_NAME(exportSongRegion(toPath:startMS:endMS:name:));

// Absolute on-disk path the sequence was opened from (or last
// saved to). Empty when no sequence is loaded.
- (NSString*)currentSequencePath;

// Dirty tracking (E-1). `SequenceElements` increments a change
// counter on every mutation; the bridge records the counter
// snapshot taken at load / save, and `isSequenceDirty` compares the
// live counter against that snapshot. Call `markSequenceClean`
// after a save-via-non-bridge-path (e.g. a save-as through Swift
// that writes out-of-band).
- (BOOL)isSequenceDirty;
- (void)markSequenceClean;

// E-4 — version metadata. `sequenceFileVersion` is the xLights
// version string recorded in the on-disk `.xsq` at the time it
// was last saved; `currentAppVersion` is the running build's
// `xlights_version_string`. Differ → the sequence was authored
// in a different build, so the inspector shows the migration
// banner. Both are empty when no sequence is loaded.
- (NSString*)sequenceFileVersion;
- (NSString*)currentAppVersion;

// Media-file hash (desktop SeqSettings Info-tab TextCtrl_Hash —
// `GetMedia()->Hash()`); "N/A" when no audio is attached.
- (NSString*)mediaFileHash;

// About-screen helpers. `appVersion` (without an instance) and
// `licenseText` are both static — same value across the whole app
// lifetime — so they're class methods so the About sheet doesn't
// need a document handle. `licenseText` is the GPL preamble +
// upstream credit text from `XLIGHTS_LICENSE` in `globals.h`,
// shared with desktop's About dialog.
+ (NSString*)appVersion;
+ (NSString*)licenseText;

// E-6 — autosave / `.xbkp` recovery. Write the current in-memory
// sequence to `<basename>.xbkp` alongside the `.xsq` without
// touching the canonical file or the dirty flag, plus the sidecar
// saying this device wrote it. Temporarily swaps the SequenceFile's
// `mFilePath` (matching desktop's `SaveWorking` pattern), writes,
// then restores. Returns NO if no sequence is open or the
// current path is empty (new-unsaved sequences have nowhere to
// put the backup yet).
- (BOOL)writeAutosaveBackup;
// Recovery of `<basename>.xbkp` beside the sequence at xsqPath. Only
// this device's autosave (or an older version's) that differs from
// the sequence is offered; a stale one of ours is removed.
+ (XLAutosaveOffer*)checkSequenceAutosaveForPath:(NSString*)xsqPath NS_SWIFT_NAME(checkSequenceAutosave(forPath:));
// Writes the autosave over the sequence (keeping the current file as
// a copy first when keepingCurrent). Reopen the sequence afterwards.
+ (BOOL)restoreSequenceAutosaveForPath:(NSString*)xsqPath keepingCurrent:(BOOL)keep NS_SWIFT_NAME(restoreSequenceAutosave(forPath:keepingCurrent:));
// Writes the autosave beside the sequence as a copy; nil on failure.
+ (nullable NSString*)saveSequenceAutosaveAsCopyForPath:(NSString*)xsqPath NS_SWIFT_NAME(saveSequenceAutosaveAsCopy(forPath:));
// Keeps the autosave but stops offering it.
+ (void)declineSequenceAutosaveForPath:(NSString*)xsqPath NS_SWIFT_NAME(declineSequenceAutosave(forPath:));
// Removes the autosave when this device wrote it (after a save, or
// when the changes are discarded). Someone else's is left alone.
+ (void)removeSequenceAutosaveIfMineForPath:(NSString*)xsqPath NS_SWIFT_NAME(removeSequenceAutosaveIfMine(forPath:));

// Presence in a shared show folder: `.xlights/presence/<install-id>.json`
// says which sequence this device has open and whether it is editing the
// layout or controllers. Safe to call off the main thread (touches only the
// presence files). Writes only when something changed or the heartbeat is due.
+ (void)updatePresenceForShowFolder:(NSString*)showFolder
                       sequencePath:(NSString*)sequencePath
                      editingLayout:(BOOL)editingLayout
                 editingControllers:(BOOL)editingControllers
    NS_SWIFT_NAME(updatePresence(showFolder:sequencePath:editingLayout:editingControllers:));
// Removes this device's presence file.
+ (void)clearPresence;
// The warning to show before opening sequencePath when someone else
// sharing the show folder has it open; nil when nobody does.
+ (nullable NSString*)presenceSequenceOpenWarningForShowFolder:(NSString*)showFolder
                                                  sequencePath:(NSString*)sequencePath
    NS_SWIFT_NAME(presenceSequenceOpenWarning(showFolder:sequencePath:));
// "Sam on Office-PC is editing the layout", or nil when nobody else is
// editing the layout or controllers.
+ (nullable NSString*)presenceEditingHintForShowFolder:(NSString*)showFolder
    NS_SWIFT_NAME(presenceEditingHint(showFolder:));

// E-3 — Sequence Settings. Info tab (read-only) + Metadata tab
// (header text fields) + Media file swap + Render Mode /
// blending toggle. All setters mark the sequence dirty via the
// normal `SequenceElements::IncrementChangeCount` path.
//
// Metadata keys accepted by `headerInfoForKey:` /
// `setHeaderInfo:forKey:`: "song", "artist", "album", "author",
// "email", "website", "url", "comment". Other keys return
// empty / no-op.
- (NSString*)headerInfoForKey:(NSString*)key;
- (BOOL)setHeaderInfo:(NSString*)value forKey:(NSString*)key;

// Media file getters/setters. `setMediaFilePath:` routes
// through `SequenceFile::SetMediaFile` with `overwrite_tags=NO`
// so existing song / artist metadata isn't clobbered when the
// user is swapping the audio track on a sequence that already
// has populated header fields. Pass empty to clear the media
// file (turns a Musical sequence into an Animation — matches
// desktop behaviour).
- (NSString*)currentMediaFilePath;
- (BOOL)setMediaFilePath:(NSString*)path;

// ID3-style tags from the loaded audio track. Empty strings when
// no media is loaded or the file has no metadata. Used to
// pre-populate the AI palette generator's "Song" mode.
- (NSString*)audioTitle;
- (NSString*)audioArtist;
- (NSString*)audioAlbum;

// Sequence type (see `newSequenceAtPath:…`): "Media" /
// "Animation" / "Effect". Writes flow through
// `SequenceFile::SetSequenceType` which clears media file +
// audio when switching to Animation / Effect.
- (NSString*)sequenceType;
- (BOOL)setSequenceType:(NSString*)type;

// Per-frame interval in ms (the sequence's tick). Changes to
// this require a full re-render; callers should abort any
// in-flight render before calling.
- (BOOL)setFrameIntervalMS:(int)frameMS;

// Model-blending toggle (global blend mode).
- (BOOL)sequenceSupportsModelBlending;
- (BOOL)setSequenceSupportsModelBlending:(BOOL)enabled;

// Render mode (desktop SeqSettings `RenderModeChoice`): "Erase" or
// "Canvas". Stored on the sequence's Nutcracker data layer. "Canvas"
// renders over the frames already in the fseq; "Erase" (default) clears
// them first. Changing requires a re-render on save.
- (NSString*)renderMode;
- (BOOL)setRenderMode:(NSString*)mode;

// Read-only summary for the Info tab.
- (int)sequenceModelCount;

// Sequence metadata
- (int)sequenceDurationMS;
// Editable duration override (desktop SeqSettings Info-tab
// TextCtrl_Xml_Seq_Duration). Resizes the render data; effects past
// the new end stay in the XML but won't render. Returns NO when
// unchanged/invalid.
- (BOOL)setSequenceDurationMS:(int)ms;
// End time (ms) of the latest effect anywhere in the sequence, which can sit
// past the sequence/media end (shortened duration, imported sequence). The
// timeline is drawn to max(duration, this) so those effects stay reachable,
// matching the desktop (#6528/#6598). 0 when nothing is loaded.
- (int)maxEffectEndTimeMS;
- (int)frameIntervalMS;
- (NSString*)sequenceName;

// Elements & rows
- (int)visibleRowCount;
- (NSString*)rowDisplayNameAtIndex:(int)index;
- (int)rowLayerIndexAtIndex:(int)index;
- (BOOL)rowIsCollapsedAtIndex:(int)index;
// Model name for a row (element->GetName()). Empty for non-model rows (e.g. timings).
- (NSString*)rowModelNameAtIndex:(int)index;
// True iff the row's Element has any effects on any of its layers.
// Matches desktop RowHeading.cpp effectNotice stripe logic. Only
// meaningful on ELEMENT_TYPE_MODEL rows; returns NO for timing / sub-layer rows.
- (BOOL)rowHasEffectsAtIndex:(int)index NS_SWIFT_NAME(rowHasEffects(at:));
// Tag-colour hex string (e.g. "#RRGGBB") for the row's model, or
// empty string when the tag colour is black (unset). Matches
// desktop RowHeading.cpp:2547-2553 GetTagColour draw.
// Only meaningful on ELEMENT_TYPE_MODEL rows; returns "" for others.
- (NSString*)rowTagColorAtIndex:(int)index NS_SWIFT_NAME(rowTagColor(at:));
// Single-colour model mask-colour hex string (e.g. "#RRGGBB") for the
// row's model, or empty string when the model is not a single-colour
// string type (or has no nodes). Matches desktop RowHeading.cpp:2668-2688
// GetNodeMaskColor(0) swatch draw for "Single Color"/"Node Single Color"
// models. Only meaningful on ELEMENT_TYPE_MODEL rows; returns "" for others.
- (NSString*)rowNodeMaskColorAtIndex:(int)index NS_SWIFT_NAME(rowNodeMaskColor(at:));

// Timing-row queries (rows whose Element is TIMING). Returns indices into
// the visible-row list used by effectCountForRow: and friends.
- (NSArray<NSNumber*>*)timingRowIndices;
- (BOOL)timingRowIsActiveAtIndex:(int)rowIndex;
- (void)setTimingRowActive:(BOOL)active atIndex:(int)rowIndex;
// B81: hide or show every timing track in the sequence (master
// view). `allTimingTracksHidden` returns YES when none are
// currently in the row-information list, i.e. all have been
// hidden. Caller should `reloadRows` after flipping the state.
- (void)setAllTimingTracksHidden:(BOOL)hidden;
- (BOOL)allTimingTracksHidden;
// Hide or show submodels/strands that have no effects, sequence-wide.
// Mirrors desktop's row right-click "Hide Unused Submodels" /
// "Show All Submodels". State lives on SequenceElements; caller
// should reloadRows after flipping it.
- (void)setHideUnusedSubmodels:(BOOL)hide;
- (BOOL)hideUnusedSubmodels;
// B82: add every visible timing track to every non-master view.
- (int)addAllTimingTracksToAllViews;
// Color index assigned sequentially to each timing element (0..4, cycles).
// Layers within the same timing element share the same color index.
- (int)timingRowColorIndexAtIndex:(int)rowIndex;
// Name of the timing element the row belongs to (stable across layers).
- (NSString*)timingRowElementNameAtIndex:(int)rowIndex;
// Effect layer's own label, e.g. "Phrases", "Words", "Phonemes" for
// lyric tracks. Empty if the layer has no explicit name.
- (NSString*)rowLayerNameAtIndex:(int)rowIndex;

// Model-row queries used by row headers.
- (BOOL)rowIsModelGroupAtIndex:(int)rowIndex;
- (int)rowLayerCountAtIndex:(int)rowIndex;
// B48: number of empty layers on the row's element. Use to gate
// the "Delete Unused Layers" row-menu entry + label its count.
- (int)unusedLayerCountAtRow:(int)rowIndex
    NS_SWIFT_NAME(unusedLayerCount(atRow:));
- (BOOL)rowIsElementCollapsedAtIndex:(int)rowIndex;
- (void)toggleElementCollapsedAtIndex:(int)rowIndex;

// Submodel / strand / node row metadata (mirrors
// `Row_Information_Struct.submodel`, `nestDepth`, `strandIndex`,
// `nodeIndex`). `nestDepth` drives visual indent on the left
// column; `strandIndex >= 0` and `nodeIndex >= 0` identify
// strand/node rows for the disclosure affordances below.
- (BOOL)rowIsSubmodelAtIndex:(int)rowIndex;
- (int)rowNestDepthAtIndex:(int)rowIndex;
- (int)rowStrandIndexAtIndex:(int)rowIndex;
- (int)rowNodeIndexAtIndex:(int)rowIndex;

// Submodel / strand disclosure. A row "has submodels" if its
// element is a ModelElement with strand/submodel children (desktop
// `ModelElement::ShowStrands` target); a row "has nodes" if it's a
// StrandElement with at least one node layer
// (`StrandElement::ShowNodes` target). Toggle helpers flip the
// state and repopulate row information so the caller only needs to
// refresh its row cache afterwards.
- (BOOL)rowHasSubmodelsAtIndex:(int)rowIndex;
- (BOOL)rowShowsSubmodelsAtIndex:(int)rowIndex;
- (void)toggleRowShowSubmodelsAtIndex:(int)rowIndex;
- (BOOL)rowHasNodesAtIndex:(int)rowIndex;
- (BOOL)rowShowsNodesAtIndex:(int)rowIndex;
- (void)toggleRowShowNodesAtIndex:(int)rowIndex;

// Layer management on a model / submodel / strand row. Mirrors
// the "Insert Layer Above/Below" and "Delete Layer" entries in
// desktop's `RowHeading` right-click menu
// (`RowHeading.cpp:751-801`). `insertAbove` / `insertBelow` key
// off the row's own `layerIndex`; `remove` returns NO if the
// element is down to its last layer (desktop disables the item in
// that case too). Repopulates row info on success.
- (BOOL)insertEffectLayerAboveAtIndex:(int)rowIndex;
- (BOOL)insertEffectLayerBelowAtIndex:(int)rowIndex;
// B47: insert `count` empty layers below the row's layerIndex.
- (int)insertEffectLayersBelowAtIndex:(int)rowIndex count:(int)count
    NS_SWIFT_NAME(insertEffectLayersBelow(at:count:));
- (BOOL)removeEffectLayerAtIndex:(int)rowIndex;

// #6507 parity: drag-reorder a top-level row (model / group / timing
// track) in the master view. `srcRowIndex` / `destBeforeRowIndex` are
// *visible* row indices; both are resolved to their owning element's
// MASTER_VIEW element index (matching desktop's
// `RowHeading::mouseLeftUp` → `MoveSequenceElement`), and the source
// element is moved so it lands immediately *before* the destination
// element (pass `visibleRowCount` to drop at the very end). Returns NO
// when either row isn't a top-level element or the move is a no-op.
// Repopulates row info on success. A move in the master view is one
// core undo step (register it with performCoreUndoableEdit); a move in
// any other view is per-user and records none.
- (BOOL)moveTopLevelRowFrom:(int)srcRowIndex toBefore:(int)destBeforeRowIndex
    NS_SWIFT_NAME(moveTopLevelRow(from:toBefore:));
// Name-based variant (Display Elements sheet; records no core undo
// step): move the element
// named `modelName` so it lands immediately before the element named
// `beforeModelName` in the master view; pass an empty `beforeModelName`
// to drop it at the very end. Returns NO on a no-op / missing element.
// Repopulates row info on success.
- (BOOL)moveTopLevelElementNamed:(NSString*)modelName
                     beforeNamed:(NSString*)beforeModelName
    NS_SWIFT_NAME(moveTopLevelElement(named:beforeNamed:));
// The MASTER_VIEW element name immediately following `modelName`
// (its successor in master order), or nil when `modelName` is the
// last top-level element / not found. Used to snapshot the undo
// landing spot before a reorder.
- (NSString* _Nullable)topLevelElementNameAfter:(NSString*)modelName
    NS_SWIFT_NAME(topLevelElementName(after:));

// B55: rewrite each effect's `B_CHOICE_BufferStyle` setting from
// "Per Preview" / "Default" / "Single Line" / "" to the matching
// "Per Model …" variant. When `acrossAllLayers` is YES, walks every
// layer of the row's element (model-scope menu); otherwise only
// the row's own layer (layer-scope menu, mirrors desktop's two
// menu entries). Returns the count of effects whose setting was
// updated so the UI can show "N converted" if it wants. Triggers a
// re-render of the affected model on success.
- (int)convertEffectsToPerModelOnRow:(int)rowIndex acrossAllLayers:(BOOL)allLayers
    NS_SWIFT_NAME(convertEffectsToPerModel(onRow:acrossAllLayers:));

// Convert To Effect (render-down): renders the row's model over the
// whole sequence, then walks each strand's node layers reading the
// rendered node colours frame-by-frame and emits "On" / "Color Wash"
// effects describing that output (mirrors desktop
// xLightsFrame::ConvertDataRowToEffects + DoConvertDataRowToEffects).
// Works on a MODEL row (all strands/nodes) or a STRAND row (its node
// layers, or a single node row). No-op for ModelGroup / SubModel.
// Returns the number of effects created; triggers a model re-render
// on success. Caller should reloadRows afterward.
- (int)convertDataToEffectsOnRow:(int)rowIndex
    NS_SWIFT_NAME(convertDataToEffects(onRow:));

// B56: promote node-level "On" / "Color Wash" effects up the
// strand → model hierarchy when every node carries an identical
// copy at the same time range. Two-pass: nodes → strand layer 0,
// then strand layer 0 → model layer 0 (only when there's > 1
// strand). No-op for ModelGroup / SubModel rows. Returns the
// number of effects coalesced; on success a model re-render is
// triggered automatically.
- (int)promoteNodeEffectsOnRow:(int)rowIndex
    NS_SWIFT_NAME(promoteNodeEffects(onRow:));

// B48: delete every layer on the row's element that has zero
// effects (keeps the element's ≥ 1 layer invariant). Returns the
// number of layers removed. Caller should `reloadRows` afterward.
- (int)deleteUnusedLayersOnElementAtRow:(int)rowIndex
    NS_SWIFT_NAME(deleteUnusedLayers(onElementAt:));

// B57: global collapse / expand. `collapseAllElements` sets
// `SetCollapsed(true)` on every non-timing Element; `expandAll` does
// the opposite. Repopulates row info so the caller just needs to
// reloadRows afterwards.
- (void)collapseAllElements;
- (void)expandAllElements;
// SEQ-15: expand model elements that have effects (collapse the empty ones).
- (void)expandElementsWithEffects;
// Desktop "Collapse All Models" — hide every ModelElement's strands +
// submodels (distinct from "Collapse All Layers" = collapseAllElements).
- (void)collapseAllModels;

// Scoped effect delete. `scope`: 0 = submodels, 1 = strands, 2 = nodes.
// Clears every effect on the matching layers under the row's
// ModelElement. Mirrors desktop RowHeading.cpp
// ID_ROW_MNU_DELETE_MODEL_{SUBMODEL,STRAND,NODE}_EFFECTS. Returns the
// number of layers cleared; triggers a model re-render on success.
- (int)deleteScopedEffectsAtRow:(int)rowIndex scope:(int)scope
    NS_SWIFT_NAME(deleteScopedEffects(atRow:scope:));

// B46: in-place rename of an effect layer's name (`EffectLayer::
// SetLayerName`). Empty string clears the name. Returns NO if the
// row doesn't resolve to an EffectLayer.
- (BOOL)renameLayerAtRow:(int)rowIndex
                    name:(NSString*)newName
    NS_SWIFT_NAME(renameLayer(atRow:name:));

// B51: Element-level render-disabled toggle. Disables rendering for
// the whole element (model + submodels + strands + nodes). Reads via
// `elementRenderDisabled` / writes via `setElementRenderDisabled`.
- (BOOL)elementRenderDisabledAtRow:(int)rowIndex
    NS_SWIFT_NAME(elementRenderDisabled(atRow:));
- (void)setElementRenderDisabled:(BOOL)disabled atRow:(int)rowIndex
    NS_SWIFT_NAME(setElementRenderDisabled(_:atRow:));

// B50: return the count of effects on the given row's layer. Used
// to gate the "Delete All Effects" menu entry and report "N effects
// will be deleted" in the confirm alert.
- (int)effectCountOnRow:(int)rowIndex
    NS_SWIFT_NAME(effectCountOnRow(_:));

// B87: drop any word + phoneme layers (layers 1 and 2) from the
// timing element the given row belongs to. Rejected if the element
// has no sub-layers, or if any word/phoneme mark is locked. Matches
// desktop's implicit "empty layer when user doesn't need it" cleanup;
// no explicit desktop menu entry — it's an inverse of
// BreakdownPhrases.
- (BOOL)removeWordsAndPhonemesAtRow:(int)rowIndex
    NS_SWIFT_NAME(removeWordsAndPhonemes(atRow:));

// TIM-9: drop just the phoneme layer (layer 2+), keeping the phrase
// (0) and word (1) layers. Rejected if the element has fewer than 3
// layers (no phoneme layer to strip) or if any phoneme mark is locked.
- (BOOL)removePhonemesAtRow:(int)rowIndex
    NS_SWIFT_NAME(removePhonemes(atRow:));

// B76: timing-track fixed-vs-variable accessors. Fixed tracks carry
// a non-zero `mFixed` interval (milliseconds-per-mark) that
// prevents per-mark editing. `makeTimingTrackVariable` calls
// `SetFixedTiming(0)` which unlocks user editing while leaving the
// existing fixed-period marks in place. Returns NO if the row isn't
// a timing element.
//
// Undo: every timing-track op below that adds, renames, deletes or
// unfixes a track (the importers, add*TimingTrack*, importNotes,
// rename/delete, makeTimingTrackVariable) records one core undo step;
// the caller registers it (SequencerViewModel.performCoreUndoableEdit).
- (BOOL)timingTrackIsFixedAtRow:(int)rowIndex
    NS_SWIFT_NAME(timingTrackIsFixed(atRow:));
- (BOOL)makeTimingTrackVariableAtRow:(int)rowIndex
    NS_SWIFT_NAME(makeTimingTrackVariable(atRow:));

// B74 import: read an `.xtiming` file (single `<timing>` or
// multi-`<timings>` wrapper) and add each entry as a new timing
// track. Names uniquified on collision (same rule as
// `addTimingTrack`). Returns the number of tracks added (0 on
// parse failure). Routes through
// `SequenceFile::ProcessXTiming({path}, iPadRenderContext)`.
- (int)importXTimingFromPath:(NSString*)path
    NS_SWIFT_NAME(importXTiming(fromPath:));

// LOR `.lms` timing import. Routes through `SequenceFile::
// ProcessLorTiming({path}, iPadRenderContext)` which handles both
// "regular" and "musical" LOR timings. Returns the number of
// tracks added.
- (int)importLorTimingFromPath:(NSString*)path
    NS_SWIFT_NAME(importLorTiming(fromPath:));

// Papagayo `.pgo` lyric-sync import. Routes through
// `SequenceFile::ProcessPapagayo({path}, iPadRenderContext)` which
// builds Phrase / Word / Phoneme layers. Returns the number of
// tracks added.
- (int)importPapagayoTimingFromPath:(NSString*)path
    NS_SWIFT_NAME(importPapagayoTiming(fromPath:));

// IE-1 additional timing-import formats. Each routes through the
// matching `SequenceFile::Process*({path}, iPadRenderContext)` core
// processor (already wx-free and shared with desktop) and follows the
// same post-import "activate the newest track" behavior as the LOR /
// Papagayo importers above. Each returns the number of tracks added
// (0 on parse failure).
- (int)importSRTFromPath:(NSString*)path
    NS_SWIFT_NAME(importSRTTiming(fromPath:));
- (int)importAudacityTimingFromPath:(NSString*)path
    NS_SWIFT_NAME(importAudacityTiming(fromPath:));
- (int)importElevenLabsTimingFromPath:(NSString*)path
    NS_SWIFT_NAME(importElevenLabsTiming(fromPath:));
- (int)importVixen3TimingFromPath:(NSString*)path
    NS_SWIFT_NAME(importVixen3Timing(fromPath:));
- (int)importLSPTimingFromPath:(NSString*)path
    NS_SWIFT_NAME(importLSPTiming(fromPath:));
- (int)importXLightsSequenceTimingFromPath:(NSString*)path
    NS_SWIFT_NAME(importXLightsSequenceTiming(fromPath:));

// Vixen3 (.tim) and xLights (.xsq/.xml) imports support per-track
// selection. The …TrackNames query enumerates the importable timing
// tracks (so the caller can present a multi-select sheet); the matching
// import-with-selectedIndices then imports just those (empty = all).
// The no-selection variants above delegate to these with an empty list.
- (NSArray<NSString*>*)vixen3TimingTrackNamesFromPath:(NSString*)path
    NS_SWIFT_NAME(vixen3TimingTrackNames(fromPath:));
- (int)importVixen3TimingFromPath:(NSString*)path selectedIndices:(NSArray<NSNumber*>*)indices
    NS_SWIFT_NAME(importVixen3Timing(fromPath:selectedIndices:));
- (NSArray<NSString*>*)xLightsTimingTrackNamesFromPath:(NSString*)path
    NS_SWIFT_NAME(xLightsTimingTrackNames(fromPath:));
- (int)importXLightsSequenceTimingFromPath:(NSString*)path selectedIndices:(NSArray<NSNumber*>*)indices
    NS_SWIFT_NAME(importXLightsSequenceTiming(fromPath:selectedIndices:));

// B78 import lyrics: replace the target timing element's layers
// with a single phrase layer populated from `phrases`. Each non-
// empty phrase gets one mark spanning its slice of
// [startMS, endMS], end times snapped to the sequence's frame
// period. `phrases` should already have whitespace trimmed per
// line; this method still strips a few common illegal XML chars
// and smart-quote unicode variants. Returns the number of marks
// added (0 on failure / empty input).
- (int)importLyricsAtRow:(int)rowIndex
                 phrases:(NSArray<NSString*>*)phrases
                 startMS:(int)startMS
                   endMS:(int)endMS
    NS_SWIFT_NAME(importLyrics(atRow:phrases:startMS:endMS:));

// B75 export: write the timing element at `rowIndex` to `path` as a
// self-contained `.xtiming` XML document (wraps
// `TimingElement::GetExport()` with the standard `<?xml ...?>` +
// `<timing name=... subType=... SourceVersion=...>` envelope).
// Returns NO if the row isn't a timing row or the write failed.
// Caller is responsible for obtaining security-scoped access to
// `path` before calling.
- (BOOL)exportTimingTrackAtRow:(int)rowIndex toPath:(NSString*)path
    NS_SWIFT_NAME(exportTimingTrack(atRow:toPath:));

// TIM-3: multi-track export. Writes the timing tracks at the given row
// indices into one `.xtiming` document using the `<timings>` wrapper
// (each track a `<timing>` child) — mirrors desktop SelectTimingsDialog
// multi-export. Non-timing / invalid rows are skipped. Returns YES if
// at least one track was written.
- (BOOL)exportTimingTracksAtRows:(NSArray<NSNumber*>*)rowIndices toPath:(NSString*)path
    NS_SWIFT_NAME(exportTimingTracks(atRows:toPath:));

// Export the timing element at `rowIndex` as a Papagayo `.pgo`
// lipsync file (mirrors desktop RowHeading `GetPapagayoExport`).
// Routes through `TimingElement::GetPapagayoExport(frequency)`.
// Returns NO if the row isn't a timing row or the write failed.
// Caller must `ObtainAccessToURL` on `path` first.
- (BOOL)exportTimingTrackAsPapagayoAtRow:(int)rowIndex toPath:(NSString*)path
    NS_SWIFT_NAME(exportTimingTrackAsPapagayo(atRow:toPath:));

// B49: export the rendered channel data for the row's model as a
// compressed FSEQ v2 `.eseq` sub-sequence — the format Falcon
// Player uses to play back per-model data. Uses the current render
// state in `_seqData`, so the caller should ensure a full render
// has completed first (the render engine runs continuously on
// iPad, but a fresh render can be forced by kicking off the
// toolbar render button). When `startMS` >= 0 and `endMS` > 0 the
// exported file only covers the [startMS, endMS] frame range;
// otherwise the whole sequence is written. Returns NO if the row
// isn't a model row, the sequence has no rendered data, or the
// write failed. Caller must call `ObtainAccessToURL` on `path`
// beforehand.
- (BOOL)exportModelAsFSEQAtRow:(int)rowIndex toPath:(NSString*)path
                       startMS:(int)startMS endMS:(int)endMS
    NS_SWIFT_NAME(exportModelAsFSEQ(atRow:toPath:startMS:endMS:));

// Export the row's model or model group as a full FSEQ v2 `.fseq` that is
// sparse to just its channels (a group's member models), at their absolute
// channel numbers — it plays on the real controllers like the sequence fseq.
// Same frame-window and render-currency semantics as exportModelAsFSEQ; the
// media file is recorded only when the whole sequence is written. Returns NO
// for timing rows, when there's no rendered data, or the write failed.
- (BOOL)exportModelAsSparseFSEQAtRow:(int)rowIndex toPath:(NSString*)path
                             startMS:(int)startMS endMS:(int)endMS
    NS_SWIFT_NAME(exportModelAsSparseFSEQ(atRow:toPath:startMS:endMS:));

// Export the model at `rowIndex` as a video file (`path`'s extension picks
// the container). The codec flags mirror desktop's DoExportModel:
//   compressed=YES  -> H.264 .mp4 (lossy)        [highQuality NO, forceProRes NO]
//   highQuality=YES -> HEVC .mp4 (constant-quality, near-lossless)
//   forceProRes=YES -> ProRes 4444 .mov (4:4:4 near-lossless)
//   all NO + .mov   -> Lossless RGB (rawvideo / ProRes by width)
// Frame-range and render-currency semantics match exportModelAsFSEQ. Returns
// NO for timing/group rows, when there's no rendered data, or on write
// failure. Caller must `ObtainAccessToURL` on `path` first.
- (BOOL)exportModelAsVideoAtRow:(int)rowIndex toPath:(NSString*)path
                     compressed:(BOOL)compressed highQuality:(BOOL)highQuality
                    forceProRes:(BOOL)forceProRes
                        startMS:(int)startMS endMS:(int)endMS
    NS_SWIFT_NAME(exportModelAsVideo(atRow:toPath:compressed:highQuality:forceProRes:startMS:endMS:));

// Async variant of the above. The (fast) per-model data slice happens on the
// calling thread; the encode runs on a background queue so the UI doesn't hang
// and AVAssetWriter's writer-thread wait doesn't invert the main thread's
// priority. `completion` (success) is delivered on the main queue. Caller
// must `ObtainAccessToURL` on `path` first.
- (void)exportModelAsVideoAtRow:(int)rowIndex toPath:(NSString*)path
                     compressed:(BOOL)compressed highQuality:(BOOL)highQuality
                    forceProRes:(BOOL)forceProRes
                        startMS:(int)startMS endMS:(int)endMS
                     completion:(nullable void (^)(BOOL success))completion
    NS_SWIFT_NAME(exportModelAsVideo(atRow:toPath:compressed:highQuality:forceProRes:startMS:endMS:completion:));

// HD-upscale variant — same as the async form above but scales the output to
// `exportWidth`×`exportHeight` (nearest-neighbour integer upscale, black bars
// fill unused space). Pass 0/0 to use the model's native pixel dimensions.
// Mirrors desktop #6506 "HD ProRes Video" which passes 1920×1080.
- (void)exportModelAsVideoAtRow:(int)rowIndex toPath:(NSString*)path
                     compressed:(BOOL)compressed highQuality:(BOOL)highQuality
                    forceProRes:(BOOL)forceProRes
                        startMS:(int)startMS endMS:(int)endMS
                    exportWidth:(int)exportWidth exportHeight:(int)exportHeight
                     completion:(nullable void (^)(BOOL success))completion
    NS_SWIFT_NAME(exportModelAsVideo(atRow:toPath:compressed:highQuality:forceProRes:startMS:endMS:exportWidth:exportHeight:completion:));

// Export the model at `rowIndex` as an animated GIF (wx-free core encoder,
// gif-h). The encode runs on a background queue; `completion` (success) is
// delivered on the main queue. Frame-range and render-currency semantics match
// exportModelAsFSEQ. Returns NO for timing/group rows, when there's no rendered
// data, or on write failure. Caller must `ObtainAccessToURL` on `path` first.
- (void)exportModelAsGIFAtRow:(int)rowIndex toPath:(NSString*)path
                      startMS:(int)startMS endMS:(int)endMS
                   completion:(nullable void (^)(BOOL success))completion
    NS_SWIFT_NAME(exportModelAsGIF(atRow:toPath:startMS:endMS:completion:));

// Export the house preview (all models of the active layout group) as an
// H.264 / HEVC `.mp4` rendered offscreen at exactly `width`×`height` —
// independent of any on-screen preview size. The 2D/3D projection follows the
// show's saved layout mode. The encode runs on a background queue; `progress`
// (0..1) and `completion` are delivered on the main queue. `startMS`/`endMS`
// < 0 => whole sequence. Caller must `ObtainAccessToURL` on `path` first and
// should present a blocking progress UI so nothing else renders the preview
// (the model node colours are mutated per frame on the export thread).
- (void)exportHousePreviewVideoToPath:(NSString*)path
                                width:(int)width
                               height:(int)height
                          highQuality:(BOOL)highQuality
                              startMS:(int)startMS
                                endMS:(int)endMS
                             progress:(nullable void (^)(double fraction))progress
                           completion:(nullable void (^)(BOOL success))completion
    NS_SWIFT_NAME(exportHousePreviewVideo(toPath:width:height:highQuality:startMS:endMS:progress:completion:));

// Layout preview canvas size (xlights_rgbeffects previewWidth/previewHeight) —
// the coordinate space models are laid out in. The "Match preview" option for
// house-preview video export uses these. 0 when no show is loaded.
- (int)layoutPreviewWidth NS_SWIFT_NAME(layoutPreviewWidth());
- (int)layoutPreviewHeight NS_SWIFT_NAME(layoutPreviewHeight());

// Write the rendered sequence to `path` as a v2/zstd/sparse FSEQ matching
// the format produced by desktop's xLightsFrame::WriteFalconPiFile. Returns
// NO if no sequence is loaded, the path is empty, or the underlying write
// fails. Caller must call `ObtainAccessToURL` on `path` beforehand.
- (BOOL)writeFseqToPath:(NSString*)path NS_SWIFT_NAME(writeFseq(toPath:));

// Try to populate sequence frame data from a previously-saved FSEQ file at
// `fseqPath`, allowing the caller to skip an immediate render. Returns NO if
// the file is missing, older than `xsqPath`, or its shape (frame count, step
// time, channel count) doesn't match the loaded sequence. `xsqPath` may be
// empty to skip the staleness check (not recommended in normal flows).
- (BOOL)tryLoadFseqFromPath:(NSString*)fseqPath xsqPath:(NSString*)xsqPath
    NS_SWIFT_NAME(tryLoadFseq(fseqPath:xsqPath:));
// When the sequence is in canvas mode, load the frames its render draws over
// from `fseqPath`. Call before the first render when tryLoadFseq was not used
// or failed. Does nothing and returns NO in erase mode.
- (BOOL)loadCanvasFramesFromPath:(NSString*)fseqPath
    NS_SWIFT_NAME(loadCanvasFrames(fseqPath:));
// Call off the main thread before each later `renderAll`, once no earlier one is
// still running: loads those frames again when a stopped render has drawn on
// them or they were resized. Uses the fseq from the calls above or the last one
// written, whatever the sequence is called now; black without one. Does nothing in
// erase mode, when the last render finished, or while the file is only in iCloud.
- (void)reloadLostCanvasFrames;
// YES when writeFseqToPath: refuses, because the sequence is in canvas mode and
// the frames it draws on are not loaded from its fseq (that failed, or a
// stopped render replaced or drew on them) or no longer fit.
- (BOOL)keepsCanvasFseqAtPath:(NSString*)path NS_SWIFT_NAME(keepsCanvasFseq(atPath:));
/// The fseq with those frames: under the old name after a Save As, until one is written.
- (NSString*)canvasFramesPath;

// Timing track rename / delete. `renameTiming…` wires through
// `SequenceElements::RenameTimingTrack` so effect references to
// the old name update in-place. `deleteTiming…` goes through
// `SequenceElements::DeleteElement` (which repopulates row info).
// Both return NO if the row isn't a timing row. `renameTiming…`
// also returns NO if `newName` collides with an existing timing
// track.
- (BOOL)renameTimingTrackAtIndex:(int)rowIndex newName:(NSString*)newName;
- (BOOL)deleteTimingTrackAtIndex:(int)rowIndex;

// B73: add a new variable (user-editable) timing track with the given
// name. The new track is made active (`DeactivateAllTimingElements` +
// active=true on the new one). Returns NO if `name` is empty; a
// unique suffix is auto-appended (Timing -> Timing_1) if the name
// collides with an existing track.
- (BOOL)addTimingTrackNamed:(NSString*)name;

// Fixed-interval timing track. `intervalMS = 0` creates an empty
// track (no marks); any positive value creates a fixed-interval
// track with marks at multiples of `intervalMS` from 0 to the
// sequence end. Mirrors the desktop's
// `SequenceFile::AddFixedTimingSection(name, intervalMS, ctx)`.
//
// Returns the (possibly uniquified) track name on success or empty
// string on failure (no sequence loaded, etc).
- (NSString*)addFixedIntervalTimingTrackNamed:(NSString*)name
                                    intervalMS:(int)intervalMS
    NS_SWIFT_NAME(addFixedIntervalTimingTrack(named:intervalMS:));

// Metronome with tags. Each generated mark gets one of `tags` as
// its label, cycled in order (or randomised when `randomize` is
// true and tags has 2+ entries). Empty `tags` defaults to "1"–"10".
// `minIntervalMS = -1` means "fixed interval"; positive means
// "random interval between minIntervalMS and intervalMS per mark"
// (matches the desktop's "random metronome" behaviour). Wraps
// `SequenceFile::AddMetronomeLabelTimingSection`.
- (NSString*)addMetronomeTimingTrackNamed:(NSString*)name
                                intervalMS:(int)intervalMS
                                      tags:(NSArray<NSString*>*)tags
                             minIntervalMS:(int)minIntervalMS
                                 randomize:(BOOL)randomize
    NS_SWIFT_NAME(addMetronomeTimingTrack(named:intervalMS:tags:minIntervalMS:randomize:));

// FPP Commands / FPP Effects timing track. `subType` should be
// "FPP Commands" or "FPP Effects" — those are the only values the
// renderer/exporter recognises. Wraps
// `SequenceFile::AddNewTimingSection(name, ctx, subType)`.
- (NSString*)addFPPTimingTrackNamed:(NSString*)name
                              subType:(NSString*)subType
    NS_SWIFT_NAME(addFPPTimingTrack(named:subType:));

// AI-lyrics flow: create a new timing track and bulk-populate it with
// word entries from `aiBase::GenerateLyricTrack`'s output. Times are
// rounded to the sequence's frame interval; whitespace-only words are
// skipped. Returns the final, possibly-uniquified track name on
// success or an empty string on failure (no sequence loaded, no words).
//
// `words` / `startMS` / `endMS` are parallel arrays — element i forms
// a single word entry. Mismatched lengths return empty.
- (NSString*)addLyricTimingTrackNamed:(NSString*)name
                                 words:(NSArray<NSString*>*)words
                              startMS:(NSArray<NSNumber*>*)startMS
                                endMS:(NSArray<NSNumber*>*)endMS
    NS_SWIFT_NAME(addLyricTimingTrack(named:words:startMS:endMS:));

// True when the loaded audio's HTDemucs vocals stem has been
// computed. The AI-lyrics flow can use this to decide whether to
// offer "use isolated vocals" as a UI affordance, but doesn't need
// it as a precondition — `writeCurrentToTempWav` always writes
// whatever the user has currently selected on the waveform.
- (BOOL)hasVocalsStems;

// Import Notes: build a note-labelled timing track from a MIDI /
// MusicXML / Audacity-timing file (mirrors the desktop
// `ExecuteImportNotes`). `format` is one of "midi", "musicxml",
// "audacity". For MIDI/MusicXML, `track` selects a part/track ("All"
// or "" merges everything), `speedAdjustPct` (100 = unchanged) and
// `startAdjustMS` (in hundredths of a second, matching the desktop
// sliders' scale) tweak timing. Marks are quantised to the sequence
// frame interval. Returns the (possibly uniquified) track name on
// success or empty string on failure. Caller must `ObtainAccessToURL`
// on `path` first. The zipped `.mxl` MusicXML container is not
// supported here (desktop-only).
- (NSString*)importNotesFromPath:(NSString*)path
                          format:(NSString*)format
                            name:(NSString*)name
                           track:(NSString*)track
                  speedAdjustPct:(int)speedAdjustPct
                   startAdjustMS:(int)startAdjustMS
    NS_SWIFT_NAME(importNotes(fromPath:format:name:track:speedAdjustPct:startAdjustMS:));

// Track/part names for a note-import file (for the picker). `format`
// is "midi" or "musicxml". MIDI returns "1".."N"; MusicXML returns
// part names. Empty array if unreadable / unsupported format.
- (NSArray<NSString*>*)noteImportTracksFromPath:(NSString*)path
                                         format:(NSString*)format
    NS_SWIFT_NAME(noteImportTracks(fromPath:format:));

// Encode the currently-displayed audio to `path`; the container/codec
// is chosen by the file extension (.wav / .m4a). Routes through
// `AudioManager::WriteCurrentAudioToFile`. Returns NO if no audio is
// loaded or the encode failed. Caller must `ObtainAccessToURL` on
// `path` first.
- (BOOL)exportCurrentAudioToPath:(NSString*)path
    NS_SWIFT_NAME(exportCurrentAudio(toPath:));

// Write whatever audio the user currently has selected on the
// waveform (RAW, STEM_VOCALS, a band-passed filter, etc.) to a
// temporary stereo float32 WAV and return its absolute path (or nil
// on failure / no audio loaded). Caller owns the file — delete
// after use.
- (nullable NSString*)writeCurrentToTempWav
    NS_SWIFT_NAME(writeCurrentToTempWav());

// Audio-file path for the sequence's currently-loaded audio, or nil
// if no audio is loaded.
- (nullable NSString*)sequenceAudioFilePath
    NS_SWIFT_NAME(sequenceAudioFilePath());

// B67 / B69: timing-mark primitives. Marks are stored as `Effect`
// entries on the timing row's `EffectLayer`; these wrap the existing
// `addEffectToRow:...` / `deleteEffectInRow:atIndex:` but add a
// rowIsTiming guard and a range-overlap check. `addTimingMark` sets
// the effect name to `label` (the phrase/word/phoneme text on
// lyric tracks; empty string for plain timing marks). Returns the
// new mark's index, or -1 on failure (row isn't a timing row,
// overlap, or sequence end overlap).
- (int)addTimingMarkAtRow:(int)rowIndex
                  startMS:(int)startMS
                    endMS:(int)endMS
                    label:(NSString*)label;
// `uid` is the id of the deleted mark this puts back, 0 for a new one.
- (int)addTimingMarkAtRow:(int)rowIndex
                  startMS:(int)startMS
                    endMS:(int)endMS
                    label:(NSString*)label
                      uid:(uint64_t)uid;
- (BOOL)deleteTimingMarkAtRow:(int)rowIndex atIndex:(int)markIndex;

// B70: rename a timing mark's label in-place. `label` may be empty
// (clearing the label). Returns NO if the row isn't a timing row
// or the index is out of range. No overlap/validation — labels are
// free text.
- (BOOL)setTimingMarkLabelAtRow:(int)rowIndex
                        atIndex:(int)markIndex
                          label:(NSString*)label
    NS_SWIFT_NAME(setTimingMarkLabel(atRow:at:label:));

// B84: break every phrase mark on a timing element into per-word
// sub-marks on layer 1. Rejects rows that aren't the phrase layer
// (layer 0) of a timing element. Discards any existing word + phoneme
// layers on the element and adds a fresh word layer. Rejects when
// any existing word/phoneme effect is locked (matches desktop
// safety check in RowHeading::BreakdownTimingPhrases).
// Returns NO on rejection.
- (BOOL)breakdownPhrasesAtRow:(int)rowIndex
    NS_SWIFT_NAME(breakdownPhrases(atRow:));

// B84 (per-mark): break a single phrase into per-word sub-marks
// without touching the other phrases on the row. Creates the words
// layer if missing; otherwise wipes any existing words + phonemes
// that fall inside the target phrase's [start, end] range and
// substitutes the fresh per-word marks. Rejects rows that aren't
// the phrase layer (layer 0) and rejects when a locked
// word/phoneme mark sits inside the range. Returns NO on rejection.
- (BOOL)breakdownPhraseAtRow:(int)rowIndex atIndex:(int)phraseIndex
    NS_SWIFT_NAME(breakdownPhrase(atRow:atIndex:));

// B85: break every word mark on the Words layer (layer 1) into
// per-phoneme sub-marks on a fresh Phonemes layer (layer 2). Uses
// the phoneme dictionary owned by `iPadRenderContext` (lazy-loaded
// from the bundled `dictionaries/` resource folder on first call).
// Rejects when the element doesn't yet have a Words layer (caller
// should Breakdown Phrases first) or when a locked phoneme mark
// is in the way. Returns NO on rejection.
- (BOOL)breakdownWordsAtRow:(int)rowIndex
    NS_SWIFT_NAME(breakdownWords(atRow:));

// Break one word mark on the Words layer into phonemes — desktop's
// per-mark "Breakdown Word". Replaces only the phonemes inside that
// word's window, so the rest of the track's breakdown survives.
// Rejects when a locked phoneme is in the way.
- (BOOL)breakdownWordAtRow:(int)rowIndex atIndex:(int)wordIndex
    NS_SWIFT_NAME(breakdownWord(atRow:atIndex:));

// Selection-scoped breakdowns — desktop's "Breakdown Selected
// Phrases" / "Breakdown Selected Words". `indexes` are marks on the
// row's own layer. Each mark is processed independently, so one
// rejected by a locked phoneme doesn't stop the others. Returns the
// number broken down.
- (int)breakdownPhrasesAtRow:(int)rowIndex atIndexes:(NSArray<NSNumber*>*)indexes
    NS_SWIFT_NAME(breakdownPhrases(atRow:atIndexes:));
- (int)breakdownWordsAtRow:(int)rowIndex atIndexes:(NSArray<NSNumber*>*)indexes
    NS_SWIFT_NAME(breakdownWords(atRow:atIndexes:));

// B34 / B35 — 10 numbered tags (0..9) anchored to absolute sequence
// times. -1 = unset. Desktop's `SequenceElements::_tagPositions`
// already persists via the `<TimingTags>` node in the .xsq so
// save/load round-trips automatically. Setting one tag, and clearing
// all, are one core undo step each.
- (int)tagPositionAtIndex:(int)index
    NS_SWIFT_NAME(tagPosition(at:));
- (void)setTagPositionAtIndex:(int)index positionMS:(int)position
    NS_SWIFT_NAME(setTagPosition(at:positionMS:));
- (void)clearAllTags;

// Views (view picker).
- (NSArray<NSString*>*)availableViews;
- (int)currentViewIndex;
- (void)setCurrentViewIndex:(int)viewIndex;

// MARK: - Display Elements editor (F-6)
//
// View lifecycle + per-view model membership + global element visibility
// + per-timing-track view membership. Each mutation marks the sequence
// dirty via `SequenceElements::IncrementChangeCount` and posts
// `XLViewsChanged` on NotificationCenter so the sequencer view picker
// and any open Display Elements sheet refresh. When a mutation touches
// the *current* view, row information is repopulated so a subsequent
// `reloadRows()` sees the new set.

// Views — CRUD + reorder. `addViewNamed:` / `cloneViewAtIndex:as:`
// reject empty names and collisions. `deleteViewAtIndex:` refuses the
// Master View (index 0); callers should disable the delete affordance
// for that row. `moveView…` operates on the user-view portion of the
// list — attempting to move the Master View is rejected; moving into
// index 0 is rejected.
// Whether `name` is usable as a view name — the shared core rule
// (`SequenceViewManager::IsValidViewName`): letters, digits, spaces,
// underscores and hyphens. Exposed so the UI can say why a name was
// rejected without keeping its own copy of the rule.
+ (BOOL)isValidViewName:(NSString*)name
    NS_SWIFT_NAME(isValidViewName(_:));

- (BOOL)addViewNamed:(NSString*)name
    NS_SWIFT_NAME(addView(named:));
- (BOOL)deleteViewAtIndex:(int)idx
    NS_SWIFT_NAME(deleteView(atIndex:));
- (BOOL)renameViewAtIndex:(int)idx to:(NSString*)newName
    NS_SWIFT_NAME(renameView(atIndex:to:));
- (BOOL)cloneViewAtIndex:(int)idx as:(NSString*)newName
    NS_SWIFT_NAME(cloneView(atIndex:as:));
- (BOOL)moveViewUpAtIndex:(int)idx
    NS_SWIFT_NAME(moveViewUp(atIndex:));
- (BOOL)moveViewDownAtIndex:(int)idx
    NS_SWIFT_NAME(moveViewDown(atIndex:));

// Model list for the view at `idx`. Master View (0) returns every
// model Element in the sequence; user views return their
// `SequenceView` members in stored order.
- (NSArray<NSString*>*)modelsInViewAtIndex:(int)idx
    NS_SWIFT_NAME(modelsInView(atIndex:));

// Add / remove / reorder a model in the user view at `idx`. Position
// is 0-based; `-1` means "end of list". `addModel:` requires the
// model to already be in the show's Master-View element set (pick
// from `allModelNamesInShow`); fails with NO otherwise. `moveModel:`
// removes then re-inserts at the requested position. All three reject
// index 0 (Master View membership is derived, not stored).
- (BOOL)addModel:(NSString*)name toViewAtIndex:(int)idx atPosition:(int)pos
    NS_SWIFT_NAME(addModel(_:toViewAtIndex:atPosition:));
- (BOOL)removeModel:(NSString*)name fromViewAtIndex:(int)idx
    NS_SWIFT_NAME(removeModel(_:fromViewAtIndex:));
- (BOOL)moveModel:(NSString*)name inViewAtIndex:(int)idx toPosition:(int)pos
    NS_SWIFT_NAME(moveModel(_:inViewAtIndex:toPosition:));

// Copy the user view at `idx`'s ordered model list into the Master
// View (desktop `DoMakeMaster` / Copy To Master). Adds any of the
// view's models that aren't yet Master Elements, reorders the Master
// to match the view, and drops Master models absent from the view
// that have no effects. Models with effects are kept and their names
// returned (desktop shows them in a warning). Rejects the Master View
// itself (idx 0). Returns nil on failure.
- (nullable NSArray<NSString*>*)copyViewToMasterAtIndex:(int)idx
    NS_SWIFT_NAME(copyViewToMaster(atIndex:));

// Import view configuration from another .xsq sequence file: reads its
// <DisplayElements> model + timing lists and creates one new view
// ("Imported Master", uniquified) containing the models that resolve
// in this show's layout, joined to the resolvable timing tracks.
// Mirrors desktop `ImportSequenceMasterView` + `ImportViewData`.
// Returns the created view's name, or nil on parse failure / no
// importable elements.
- (nullable NSString*)importViewConfigFromSequencePath:(NSString*)path
    NS_SWIFT_NAME(importViewConfig(fromSequencePath:));

// Roster for the "members" pane of the editor — Master-View *Elements*
// (models the sequence has opted in, plus every timing track). A model
// being in the show's `ModelManager` does NOT imply it's in the
// sequence; Effect Sequences start with zero models here.
- (NSArray<NSString*>*)allModelNamesInShow;   // Master-View model Elements
- (NSArray<NSString*>*)allTimingTrackNames;   // every TimingElement

// Models that live in the show layout (`ModelManager`) but are not
// yet Elements in this sequence. Drives the "Available" pane when the
// Master View is selected — picking one adds it to the sequence via
// `addModelToMasterView:`. Empty if no show folder is loaded.
- (NSArray<NSString*>*)modelsAvailableInShowLayout;

// Add a show-layout model to the sequence's Master View. Creates a
// new `Element` with one fresh effect layer, matching desktop
// `ViewsModelsPanel::AddSelectedModels` for the MASTER_VIEW branch.
// Fails if the name isn't in `ModelManager` or already exists as an
// Element. Rebuilds row information and fires `XLViewsChanged`.
- (BOOL)addModelToMasterView:(NSString*)name;

// True iff the named Element has any effects on any of its effect
// layers. Used by the remove-confirmation dialog to warn users
// before a `removeElementFromMasterView:` delete (which destroys
// effects and layers along with the Element).
- (BOOL)elementHasEffects:(NSString*)name;

// Remove an Element from the sequence entirely (delegates to
// `SequenceElements::DeleteElement`). Aborts in-flight render jobs
// first so workers don't dereference the about-to-be-deleted
// pointers (matches desktop issue #4134). Silently drops any
// effects on the element. Also removes the element from every user
// view's model-name list. Returns NO if no such Element exists.
- (BOOL)removeElementFromMasterView:(NSString*)name;

// Sequence-load "missing model" reconciliation, mirroring desktop's
// `xLightsFrame::CheckForValidModels` post-open pass. Names returned
// here are ELEMENT_TYPE_MODEL elements whose `GetModelName()` doesn't
// resolve in the current `ModelManager` AND that carry at least one
// effect (no effects = silently drop, no user prompt needed). Names
// that already match an "oldname:" alias on some existing model are
// filtered out — they auto-remap and don't need user input.
- (NSArray<NSString*>*)missingModelNamesWithEffects;

// Rows the last sequence open renamed on its own because the layout's
// rename hints say which model their old name became ("Old → New"), so
// the open can say so instead of asking. Empty when none were.
- (NSArray<NSString*>*)autoMappedModelRenames;

// Rename a missing model-element to an existing model name. When
// `addAlias` is YES, also call `Model::AddAlias("oldname:" +
// originalName)` on the target so future sequences referencing the
// old name auto-remap (mirrors desktop's new "Add as alias"
// checkbox in `SeqElementMismatchDialog`). The alias add marks the
// target model dirty so `saveLayoutChanges` persists it. Returns NO
// if either name is empty, the original element isn't present, or
// the target model can't be resolved.
- (BOOL)resolveMissingModel:(NSString*)originalName
                 byRenameTo:(NSString*)existingName
                   addAlias:(BOOL)addAlias
    NS_SWIFT_NAME(resolveMissingModel(_:byRenameTo:addAlias:));

// Delete a missing model-element from the sequence outright (the
// other branch of desktop's mismatch dialog). Pass YES for
// `delete_` to actually delete; NO is a no-op (keeps the symmetric
// shape with the rename method). Returns NO if no such element
// exists or the flag is NO.
- (BOOL)resolveMissingModel:(NSString*)originalName
                   byDelete:(BOOL)delete_
    NS_SWIFT_NAME(resolveMissingModel(_:byDelete:));

// Global element visibility. Models drive `Element::SetVisible`; for
// timings this toggles `TimingElement::SetMasterVisible` (visibility
// in the Master View). Per-non-Master-view timing visibility is
// stored in the timing's `views` CSV — see
// `addTiming:toViewNamed:` below.
- (BOOL)elementVisible:(NSString*)name;
- (BOOL)setElementVisible:(NSString*)name visible:(BOOL)visible;

// Bulk Master-View visibility / membership ops mirroring desktop
// ViewsModelsPanel's right-click menu (ViewsModelsPanel.cpp:1659-1668).
// Operate over every element in the sequence (the Master View's
// members). Each posts a single views-changed broadcast.
//
// `setAllElementsVisible:` is desktop Show All (YES) / Hide All (NO).
// `hideUnusedElements` clears visibility on elements with no effects
// (desktop Hide Unused). `removeUnusedElements` deletes every element
// with no effects from the sequence (desktop Select Unused + Remove
// Unused); returns the number removed.
- (BOOL)setAllElementsVisible:(BOOL)visible
    NS_SWIFT_NAME(setAllElementsVisible(_:));
- (BOOL)hideUnusedElements
    NS_SWIFT_NAME(hideUnusedElements());
- (NSInteger)removeUnusedElements
    NS_SWIFT_NAME(removeUnusedElements());

// Per-view membership for a timing track, via
// `TimingElement::mViews` (comma-separated view names). An entry in
// the CSV means "this timing is visible when that view is active".
// The Master-Visible flag (above) governs Master-View visibility
// separately.
- (NSArray<NSString*>*)viewsContainingTiming:(NSString*)timingName;
- (BOOL)addTiming:(NSString*)timingName toViewNamed:(NSString*)viewName;
- (BOOL)removeTiming:(NSString*)timingName fromViewNamed:(NSString*)viewName;
// B82 — add a timing track to every non-Master view in one call.
- (BOOL)addTimingToAllViews:(NSString*)timingName;

// dynamicOptions sources for JSON `choice` properties. Mirrors the desktop
// repopulate lambdas in JsonEffectPanel (file:1777-1884). Empty arrays on
// lookup failure — never nil. See EffectPropertyView for dispatch.

// All timing tracks in the sequence with <= 1 effect layer (i.e. not lyric).
- (NSArray<NSString*>*)timingTrackNames;
// Timing tracks with exactly 3 layers (phrase / word / phoneme).
- (NSArray<NSString*>*)lyricTimingTrackNames;

// Per-preview cameras available for `B_CHOICE_PerPreviewCamera`:
// always starts with "2D", followed by each 3D camera name from the
// show's `ViewpointMgr` (loaded from `<Viewpoints>` in
// `xlights_rgbeffects.xml` during Phase D-3). Mirrors desktop's
// `BufferPanel::OnBufferStyleChoiceSelect` population.
- (NSArray<NSString*>*)perPreviewCameraNames;

// Per-effect ColorCurve mode availability (G16 — C5). Some
// effects only make sense with linear time-curves, others only
// radial, a handful support both. Desktop calls
// `RenderableEffect::SupportsLinearColorCurves` /
// `SupportsRadialColorCurves` with the current effect's settings
// map; iPad's ColorCurve editor uses the same flags to grey out
// unavailable mode groups in the time/spatial picker.
//
// Returns @{@"linear": NSNumber (BOOL), @"radial": NSNumber (BOOL)}
// for the selected effect. Nil (empty dict) when no effect is
// selected. Always returns linear+radial true for now on iPad
// because the iPad doesn't track an "active palette slot" yet.
- (NSDictionary<NSString*, NSNumber*>*)colorCurveModeSupportForRow:(int)rowIndex
                                                            atIndex:(int)effectIndex;

// Palette save / load / import / export (G17 — C5). Palette files
// are plain-text `.xpalette` under `<showFolder>/Palettes/` plus
// any bundled-in-resources `palettes/` folder. The serialised
// format is the 8-slot comma-separated string that desktop's
// `ColorPanel::GetCurrentPalette` produces: each slot is either a
// `#RRGGBB` hex colour or an `Active=TRUE|…` ColorCurve blob.
// Round-trips byte-for-byte with desktop.

// List every saved palette visible to the app. Each entry is
// @{@"filename": <basename>.xpalette, @"palette": <8-slot string>}.
// Scans `<showFolder>/Palettes/` first, then app-bundled
// `palettes/` in Resources. Duplicates (same palette string
// already loaded) are dropped.
- (NSArray<NSDictionary<NSString*, NSString*>*>*)savedPalettes;

// Write `paletteString` to `<showFolder>/Palettes/<name>.xpalette`.
// `name` is sanitized for filesystem safety. Pass nil / empty to
// auto-generate `PAL001.xpalette` (incrementing to avoid collisions).
// Returns the on-disk filename on success, nil on failure (no
// show folder, unwritable, invalid input).
- (nullable NSString*)savePaletteString:(NSString*)paletteString
                                  asName:(nullable NSString*)name;

// Remove a previously-saved palette file. `filename` is the
// basename returned by `savedPalettes`. Only removes files under
// the show folder — bundled palettes are read-only. Returns YES
// on successful delete.
- (BOOL)deleteSavedPalette:(NSString*)filename;

// Assemble the current 8-slot palette for the effect at row/index
// into the desktop-compatible serialised string
// ("#RRGGBB,#RRGGBB,...," or with `Active=TRUE|…` blobs for curve
// slots). Reads directly from the effect's settings map so the
// output matches what the renderer sees. Empty string if no effect
// is selected.
- (NSString*)currentPaletteStringForRow:(int)rowIndex
                                atIndex:(int)effectIndex;

// Apply a serialised palette string to the effect at row/index:
// parses slots and writes `C_BUTTON_Palette1..8` — mirrors
// desktop's `LoadColorsToButtons`. Leaves the per-slot enable
// checkboxes (`C_CHECKBOX_Palette1..8`) untouched, same as desktop.
// Returns YES on successful parse + apply.
- (BOOL)applyPaletteString:(NSString*)paletteString
                     toRow:(int)rowIndex
                   atIndex:(int)effectIndex;

// SEQ-2 Color Replace. `usedColours…` returns the distinct colours
// currently in use (desktop-serialised "#RRGGBB" strings) for the
// "replace from" picker (mirrors `SequenceElements::GetUsedColours`).
// `replaceColourFrom:to:selectedOnly:` rewrites every matching colour
// across effect palettes and returns the number of effects changed
// (`SequenceElements::ReplaceColours`). The replace records undo in
// the CORE undo manager (separate from the iPad's Foundation undo), so
// the Swift caller registers its own palette-snapshot undo.
// NOTE: `selectedOnly` uses the CORE effect-Selected flags; the iPad
// passes NO (whole sequence) because iPad selection isn't synced to
// those flags yet.
- (NSArray<NSString*>*)usedColoursSelectedOnly:(BOOL)selectedOnly
    NS_SWIFT_NAME(usedColours(selectedOnly:));
- (int)replaceColourFrom:(NSString*)fromColour
                      to:(NSString*)toColour
            selectedOnly:(BOOL)selectedOnly
    NS_SWIFT_NAME(replaceColour(from:to:selectedOnly:));

// SEQ-2 selected-scope variants. Because the iPad keeps selection in
// Swift (not the core Effect Selected flags), these take the selected
// (row, effectIndex) pairs and mirror them into the core flags only for
// the duration of the op (sync-on-demand), clearing them afterward —
// so a later whole-sequence op is never silently scoped. Safe: the grid
// draws selection from the Swift set and SetSelected doesn't dirty the
// document.
- (NSArray<NSString*>*)usedColoursAtRows:(NSArray<NSNumber*>*)rows
                            effectIndices:(NSArray<NSNumber*>*)indices
    NS_SWIFT_NAME(usedColours(atRows:effectIndices:));
- (int)replaceColourFrom:(NSString*)fromColour
                      to:(NSString*)toColour
                  atRows:(NSArray<NSNumber*>*)rows
           effectIndices:(NSArray<NSNumber*>*)indices
    NS_SWIFT_NAME(replaceColour(from:to:atRows:effectIndices:));

// Shift Effects (time-offset bulk move), running the core tool the desktop
// `OnMenuItemShiftEffects(AndTiming)Selected` uses: every effect on every
// layer of every master-view element is offset by `ms` (signed). Effects
// whose shifted start would go below 0 are truncated to start at 0;
// effects pushed entirely below 0 are deleted. Locked effects never move.
// `includeTiming==NO` skips timing-track elements (the desktop "Shift
// Effects" item); `YES` shifts their marks too ("Shift Effects And
// Timing"). `ms` is rounded to the sequence frame interval, like
// desktop. The change is one core undo step (-undoLastCoreStep /
// -redoLastCoreStep). Returns 1 if anything changed, else 0.
- (NSInteger)shiftAllEffectsByMS:(int)ms
                    includeTiming:(BOOL)includeTiming
    NS_SWIFT_NAME(shiftAllEffects(byMS:includeTiming:));

// Selected-scope shift (desktop Shift Selected Effects): only the effects
// at the given (row, effectIndex) pairs move, and a move is rejected when
// the shifted range would clash with another effect on the same layer.
// Because the iPad keeps selection in Swift, the pairs are mirrored into
// the core Selected flags just for the op, then cleared. One core undo
// step; returns 1 if anything changed, else 0.
- (NSInteger)shiftSelectedEffectsByMS:(int)ms
                               atRows:(NSArray<NSNumber*>*)rows
                        effectIndices:(NSArray<NSNumber*>*)indices
    NS_SWIFT_NAME(shiftSelectedEffects(byMS:atRows:effectIndices:));

// Value-curve preset load / save (G36 — C6). `.xvc` files are the
// same XML format desktop reads/writes
// (`<valuecurve data="<serialised>"/>`), stored under
// `<showFolder>/valuecurves/` plus any bundled `valuecurves/` in
// app resources.

// List every saved value curve visible to the app. Each entry is
// @{@"filename": <basename>.xvc, @"serialised": <VC string>}.
// Duplicates (same serialised body already loaded) are dropped.
- (NSArray<NSDictionary<NSString*, NSString*>*>*)savedValueCurves;

// Write `serialised` (a ValueCurve::Serialise() string) into an
// `.xvc` under `<showFolder>/valuecurves/<name>.xvc`. Name is
// sanitised to alphanumerics; pass nil / empty to auto-generate
// `VC001.xvc`. Returns the on-disk filename, or nil on failure.
- (nullable NSString*)saveValueCurveSerialised:(NSString*)serialised
                                         asName:(nullable NSString*)name;

// Delete a saved value curve by basename. Only removes files
// under `<showFolder>/valuecurves/`; bundled presets are read-
// only. Returns YES on success.
- (BOOL)deleteSavedValueCurve:(NSString*)filename;

// Build the full `.xvc` XML document text for `serialised` (same
// bytes desktop's ValueCurve::SaveXVC writes, including the limit /
// scale normalisation), so the SwiftUI `.fileExporter` can save a
// value curve to an arbitrary location. Returns nil if `serialised`
// is empty.
- (nullable NSString*)valueCurveXvcDocument:(NSString*)serialised;

// Color-curve preset load / save / export. `.xcc` files are the
// same XML format desktop reads/writes
// (`<colorcurve data="<serialised>" SourceVersion="..."/>`), stored
// under `<showFolder>/colorcurves/` plus any bundled `colorcurves/`
// in app resources. Mirrors the `savedValueCurves` trio above.

// List every saved color curve visible to the app. Each entry is
// @{@"filename": <basename>.xcc, @"serialised": <CC string>}.
// Duplicates (same serialised body already loaded) are dropped.
- (NSArray<NSDictionary<NSString*, NSString*>*>*)savedColorCurves;

// Write `serialised` (a ColorCurve::Serialise() string) into an
// `.xcc` under `<showFolder>/colorcurves/<name>.xcc`. Name is
// sanitised to alphanumerics; pass nil / empty to auto-generate
// `CC001.xcc`. Returns the on-disk filename, or nil on failure.
- (nullable NSString*)saveColorCurveSerialised:(NSString*)serialised
                                         asName:(nullable NSString*)name;

// Delete a saved color curve by basename. Only removes files
// under `<showFolder>/colorcurves/`; bundled presets are read-
// only. Returns YES on success.
- (BOOL)deleteSavedColorCurve:(NSString*)filename;

// Build the full `.xcc` XML document text for `serialised` (same
// bytes desktop's ColorCurveDialog::OnButtonExportClick writes), so
// the SwiftUI `.fileExporter` can save a color curve to an arbitrary
// location. Returns nil if `serialised` is empty.
- (nullable NSString*)colorCurveXccDocument:(NSString*)serialised;

// Model-scoped sources. Uses the effect's parent element's ModelName to
// resolve a Model; ModelGroups are unwrapped to their first contained
// model, matching desktop (JsonEffectPanel.cpp:1815-1818). Empty on
// unresolvable model.
- (NSArray<NSString*>*)statesForRow:(int)rowIndex atIndex:(int)effectIndex;
// `statesForRow:` lists the model's state definitions. This lists the states
// of one of them, with <ALL> first (StateEffect::StateChoices).
- (NSArray<NSString*>*)stateNamesForRow:(int)rowIndex definition:(NSString*)definition
    NS_SWIFT_NAME(stateNames(forRow:definition:));
// `state` when `definition` has it, otherwise <ALL>. An empty state stays empty.
- (NSString*)state:(NSString*)state forDefinition:(NSString*)definition onRow:(int)rowIndex
    NS_SWIFT_NAME(state(_:forDefinition:onRow:));

// Gobo slot names of wheel `wheel` (0 or 1) across the moving heads in the
// row's model or group (MovingHeadEffect::GoboSlotNames), for the Moving
// Head Beam tab's gobo choice.
- (NSArray<NSString*>*)goboSlotNamesForRow:(int)rowIndex wheel:(int)wheel
    NS_SWIFT_NAME(goboSlotNames(forRow:wheel:));

// Prism slot names across the moving heads in the row's model or group
// (MovingHeadEffect::PrismSlotNames), for the Beam tab's prism choice.
- (NSArray<NSString*>*)prismSlotNamesForRow:(int)rowIndex
    NS_SWIFT_NAME(prismSlotNames(forRow:));

// Render styles the row's own model (or submodel / group) offers, from
// Model::GetBufferStyles — the same list desktop's BufferPanel shows
// (BufferPanel::UpdateBufferStyles). Empty on unresolvable model.
- (NSArray<NSString*>*)bufferStylesForRow:(int)rowIndex atIndex:(int)effectIndex;

// Settings a freshly-created effect of `effectName` should start with
// on `rowIndex`, as a comma-separated settings string ("" for most
// effects). Desktop does this in each panel's `SetDefaultParameters`;
// only choices whose value comes from a live list need it, since
// static defaults resolve from the JSON metadata on both platforms.
- (NSString*)seedSettingsForEffect:(NSString*)effectName onRow:(int)rowIndex
    NS_SWIFT_NAME(seedSettings(forEffect:onRow:));

// The settings for an effect being moved onto another row.
- (NSString*)settingsForMovedEffect:(NSString*)settings
                              named:(NSString*)effectName
                            fromRow:(int)fromRow
                              toRow:(int)toRow
    NS_SWIFT_NAME(settings(forMovedEffect:named:fromRow:toRow:));

// For a newly placed Faces effect only: adds the face's saved outline state to
// `settings`. Returns `settings` unchanged otherwise.
- (NSString*)applyFaceStateOutline:(NSString*)settings forEffect:(NSString*)effectName onRow:(int)rowIndex
    NS_SWIFT_NAME(applyFaceStateOutline(_:forEffect:onRow:));
- (NSArray<NSString*>*)facesForRow:(int)rowIndex atIndex:(int)effectIndex;
- (NSArray<NSString*>*)modelNodeNamesForRow:(int)rowIndex atIndex:(int)effectIndex;
// The models, submodels and strands with effects, except the row's own: what
// a Duplicate effect on the row can copy (DuplicatePanel::SetPanelStatus).
- (NSArray<NSString*>*)elementNamesWithEffectsForRow:(int)rowIndex
    NS_SWIFT_NAME(elementNamesWithEffects(forRow:));

// Effect-scoped: RenderableEffect::GetSettingOptions(settingId). Returns
// {} for most effects; SingleStrand overrides it to return the WLED FX /
// palette name lists (SingleStrandEffect.cpp:100-131). Matches desktop's
// "effect" dynamicOptions source.
- (NSArray<NSString*>*)effectSettingOptionsForRow:(int)rowIndex
                                          atIndex:(int)effectIndex
                                         settingId:(NSString*)settingId;

// Effects for a given row
- (int)effectCountForRow:(int)rowIndex;

// Effect data — returns arrays parallel to each other
- (NSArray<NSString*>*)effectNamesForRow:(int)rowIndex;
- (NSArray<NSNumber*>*)effectStartTimesForRow:(int)rowIndex;
- (NSArray<NSNumber*>*)effectEndTimesForRow:(int)rowIndex;

// Opaque pointer to iPadRenderContext for Metal bridge
- (void*)renderContext;

// House Preview layout groups. "Default" (always first) + named groups
// from `<layoutGroups>` in xlights_rgbeffects.xml. Setting an unknown
// name falls back to "Default". Setter posts
// `XLLayoutGroupChanged` on NotificationCenter so preview panes can
// invalidate their background-texture caches.
- (NSArray<NSString*>*)layoutGroups;
- (NSString*)activeLayoutGroup;
- (void)setActiveLayoutGroup:(NSString*)name;

// Create a brand-new empty layout group ("preview"). Returns YES
// if the group was added (and the rgbeffects file is marked dirty
// so it persists on save). Rejects empty names, "Default", and
// the desktop-reserved sentinels "All Models" / "Unassigned" /
// "All Previews", matching the desktop's create-preview dialog.
- (BOOL)createLayoutGroup:(NSString*)name;

// Desktop's last-used House Preview 3D-vs-2D mode, read from
// `<settings><LayoutMode3D>` at show-folder load. Used as the initial
// value for the House Preview's is3D toggle; not written back since
// iPad layout editing stays desktop-only.
- (BOOL)layoutMode3D;

// MARK: - Layout Editor (Phase J-0, read-only)

// Names of every model visible in the active layout group, in the
// order desktop renders them (`iPadRenderContext::GetModelsForActivePreview`).
// ModelGroup children are expanded; duplicates are NOT suppressed —
// matches desktop's UpdateModelsList behaviour.
- (NSArray<NSString*>*)modelsInActiveLayoutGroup;

// Compact per-row metadata for the layout-group sidebar lists.
// Each entry is keyed by "name" (matches `modelsInActiveLayoutGroup`
// / `modelGroupsInActiveLayoutGroup` /
// `viewObjectsInActiveLayoutGroup`) and carries just the fields the
// sidebar renders inline, so the SwiftUI side can cache one dict
// per visible row instead of round-tripping the full
// `*LayoutSummary` per row. All entries include `isFromBase`
// (NSNumber BOOL) so the link badge can be drawn without a second
// bridge call.
//
// modelsListSummary keys:
//   "name"               — NSString
//   "displayAs"          — NSString (e.g. "Arches", "Tree", "Custom")
//   "startChannelString" — NSString (raw `ModelStartChannel`,
//                          e.g. "!FPPYard:2431" or "1234")
//   "firstChannel"       — NSNumber (uint32_t, computed)
//   "lastChannel"        — NSNumber (uint32_t, computed)
//   "controllerName"     — NSString (empty when unassigned)
//   "isFromBase"         — NSNumber (BOOL)
- (NSArray<NSDictionary<NSString*, id>*>*)modelsListSummary;

// modelGroupsListSummary keys:
//   "name"        — NSString
//   "modelCount"  — NSNumber (int, immediate children)
//   "layoutStyle" — NSString (`ModelGroup::GetLayout()` wire value,
//                  e.g. "grid", "horizontal", "Single Line")
//   "gridSize"    — NSNumber (int)
//   "isFromBase"  — NSNumber (BOOL)
- (NSArray<NSDictionary<NSString*, id>*>*)modelGroupsListSummary;

// viewObjectsListSummary keys:
//   "name"       — NSString
//   "displayAs"  — NSString (e.g. "Image", "Ruler", "Mesh", "Gridlines")
//   "isFromBase" — NSNumber (BOOL)
- (NSArray<NSDictionary<NSString*, id>*>*)viewObjectsListSummary;

// Read-only snapshot of one model's layout-relevant state. Returns
// nil for unknown names. Keys (all NSString unless noted):
//   "name"              — model's display name
//   "displayAs"         — model type string ("Arch", "Tree", "Custom", …)
//   "centerX"/"Y"/"Z"   — NSNumber (double) world-space centre
//   "width"/"height"/"depth" — NSNumber (double) world-space size
//   "rotateX"/"Y"/"Z"   — NSNumber (double) Euler rotation in degrees
//   "locked"            — NSNumber (BOOL)
//   "layoutGroup"       — NSString
//   "controllerName"    — NSString (empty if unassigned)
//   "startChannel"      — NSNumber (uint32)
//   "endChannel"        — NSNumber (uint32)
//   "stringCount"       — NSNumber (int)
//   "nodeCount"         — NSNumber (int)
- (nullable NSDictionary<NSString*, id>*)modelLayoutSummary:(NSString*)name;

// What the inline action bar reads on every display tick, where
// building the whole summary is too slow. 0 for unknown names.
typedef NS_OPTIONS(NSUInteger, XLLayoutActionBarState) {
    XLLayoutActionBarStateLocked = 1 << 0,
    // A line that isn't from the base show folder
    XLLayoutActionBarStateCanSwapStartEnd = 1 << 1,
};
- (XLLayoutActionBarState)layoutActionBarStateForModel:(NSString*)name
    NS_SWIFT_NAME(layoutActionBarState(forModel:));

// Mutate a single layout-relevant property on `name`. Returns YES
// if the value changed; NO if `name` was unknown, the property key
// was unsupported, the model is locked (for setters that respect
// the lock), or the value was already at the requested setting.
//
// The change is staged in memory and tracked in
// `_dirtyLayoutModels`; nothing hits disk until `saveLayoutChanges`
// is called. Property keys mirror the `modelLayoutSummary` keys
// (Phase J-1 v1, common-properties surface):
//
//   "centerX"/"centerY"/"centerZ"  — NSNumber (double)
//   "width"/"height"/"depth"       — NSNumber (double)
//   "rotateX"/"rotateY"/"rotateZ"  — NSNumber (double, degrees)
//   "locked"                       — NSNumber (BOOL)
//   "layoutGroup"                  — NSString
//   "controllerName"               — NSString
//
// Per-model-type properties (string count, custom-model matrix,
// DMX channel mapping, …) land in J-3.
- (BOOL)setLayoutModelProperty:(NSString*)name
                           key:(NSString*)key
                         value:(id)value;

// Flush every pending layout-property change to
// `xlights_rgbeffects.xml`. Returns YES if the write succeeded (or
// if nothing was dirty). One disk round-trip per call —
// SwiftUI callers should batch by editing in-memory and saving on
// commit / lose-focus / scene-close, not per-keystroke.
- (BOOL)saveLayoutChanges;
// `saveLayoutChanges` will not overwrite xlights_rgbeffects.xml or
// xlights_networks.xml when someone else changed it since it was
// loaded: it returns NO and the edits stay pending. These are the
// names of the files that would be skipped (empty when none).
- (NSArray<NSString*>*)layoutFilesChangedOnDisk NS_SWIFT_NAME(layoutFilesChangedOnDisk());
// Save after the user chose to overwrite. rgbeffects is still a
// load-modify-write, so other people's edits to items not changed here
// survive; the networks file is rewritten whole.
- (BOOL)saveLayoutChangesOverwritingExternalChanges NS_SWIFT_NAME(saveLayoutChangesOverwritingExternalChanges());
// Write this session's version of each changed file to a timestamped
// copy beside it and save the rest normally. Returns the copies' paths.
- (NSArray<NSString*>*)saveLayoutChangesAsCopies NS_SWIFT_NAME(saveLayoutChangesAsCopies());

// Merge with what someone else saved (Merge in the "changed by someone
// else" prompt). Prepare builds the merge of the layout files (presets: NO)
// or the effect presets (YES); NO when a changed file cannot be merged.
// The conflicts are dictionaries: file, record, what, base, mine, theirs
// (readable text), resolution (0 undecided, 1 mine, 2 theirs, 3 keep both,
// 4 map), keepBothAllowed, deletedWithEffects and mapTarget. Commit writes the merged files once every conflict
// is decided and brings the open show up to them; its result holds "ok",
// "report" (text worth showing, may be empty), "error", and
// "needsDecisions" (the files changed again and the new conflicts need
// choosing: show the list again).
- (BOOL)prepareShowFileMergeForPresets:(BOOL)presets NS_SWIFT_NAME(prepareShowFileMerge(presets:));
- (NSArray<NSDictionary<NSString*, id>*>*)showFileMergeConflicts NS_SWIFT_NAME(showFileMergeConflicts());
- (BOOL)resolveShowFileMergeConflict:(NSInteger)index resolution:(NSInteger)resolution NS_SWIFT_NAME(resolveShowFileMergeConflict(_:resolution:));
- (void)resolveAllShowFileMergeConflicts:(NSInteger)resolution NS_SWIFT_NAME(resolveAllShowFileMergeConflicts(_:));
// A conflict with "deletedWithEffects": someone else deleted a model or
// group the open sequence has effects on. Its choices are Keep (1),
// Delete with its effects (2) or Map (4, resolution "mapTarget"): the row
// goes to one of these models or groups, the same pool the missing-model
// mapping offers. Delete and Map are one undo step in the sequence.
- (NSArray<NSString*>*)showFileMergeMapTargets NS_SWIFT_NAME(showFileMergeMapTargets());
- (BOOL)resolveShowFileMergeConflict:(NSInteger)index mapTo:(NSString*)target NS_SWIFT_NAME(resolveShowFileMergeConflict(_:mapTo:));
- (NSDictionary<NSString*, id>*)commitShowFileMerge NS_SWIFT_NAME(commitShowFileMerge());
- (void)cancelShowFileMerge NS_SWIFT_NAME(cancelShowFileMerge());

// Changes someone else saved to the shared show files (layout, controllers,
// presets), brought into the open show as soon as they land. Call
// checkShowFilesOnDisk on a timer. Results: "state" (0 nothing new,
// 1 brought in, 2 some need a decision, 3 cannot be merged now - the save
// asks, 4 the pending ones were settled by a save) and "banner" (text).
// reviewIncomingShowChanges merges the pending ones again; state 2 means the
// conflict sheet can open on them: showFileMergeConflicts and the resolve
// calls work on them, and commitShowFileMerge brings them into memory
// without saving (isShowFileMergeLive is YES until it is committed or
// cancelled).
- (NSDictionary<NSString*, id>*)checkShowFilesOnDisk NS_SWIFT_NAME(checkShowFilesOnDisk());
- (NSDictionary<NSString*, id>*)reviewIncomingShowChanges NS_SWIFT_NAME(reviewIncomingShowChanges());
- (BOOL)isShowFileMergeLive NS_SWIFT_NAME(isShowFileMergeLive());
- (void)stopWatchingShowFiles NS_SWIFT_NAME(stopWatchingShowFiles());

// Conflicted copies a sync client (iCloud, Dropbox, OneDrive, Google
// Drive, Syncthing) left of the show-wide files in the show folder, checked
// after the show loads. Each is a dictionary: path, name, file (the file it
// is a copy of), client, sameAsCurrent. Preparing one makes its merge the
// pending show-file merge (showFileMergeConflicts / resolve / commit /
// cancel above), with "mine" the copy and "theirs" the current file; commit
// writes the merged file, moves the copy to the show's Backup folder and
// brings the open show up to it. Ignore remembers the copy (on this device)
// so it is not offered again.
- (NSArray<NSDictionary<NSString*, id>*>*)conflictedCopies NS_SWIFT_NAME(conflictedCopies());
- (BOOL)ignoreConflictedCopy:(NSString*)path NS_SWIFT_NAME(ignoreConflictedCopy(_:));
- (NSString* _Nullable)prepareConflictedCopyMerge:(NSString*)path NS_SWIFT_NAME(prepareConflictedCopyMerge(_:));
- (BOOL)showFileMergeIsConflictedCopy NS_SWIFT_NAME(showFileMergeIsConflictedCopy());

// Layout autosave — write pending layout edits to this device's
// autosave folder in the show folder without touching the real file or clearing
// the pending set, so unsaved layout work survives a crash. Mirrors
// desktop's `SaveWorkingLayout()`. NO when nothing is pending.
// Unwind one step of the shared core UndoManager — the stack a
// handful of bulk bridge ops (scoped delete, promote node effects,
// data-to-effects, per-model convert, word breakdown, the song-region
// ops) record onto. Those ops capture core steps but nothing here ever
// unwound them, so they were not undoable at all; the Swift layer now
// registers a Foundation undo that calls this, keeping Foundation's
// stack the single ordering authority. NO when the core stack is empty.
- (BOOL)undoLastCoreStep;
// Changes whenever a core undo step is recorded. Compare before and
// after a bridge op to know whether it left a step to unwind (see
// SequencerViewModel.performCoreUndoableEdit).
- (NSInteger)coreUndoStepSerial NS_SWIFT_NAME(coreUndoStepSerial());

// Re-applies the core step the last -undoLastCoreStep undid.
- (BOOL)redoLastCoreStep;

// Set while the app's undo manager undoes or redoes any step: the edits
// that makes then don't drop the core's redo steps, which stay next in line.
- (void)setHistoryReplaying:(BOOL)replaying;

// Records the sequence edits made until -endEditCapture (e.g. by an
// XLImportSession or XLSuperStarImport apply) as one core undo step named
// `label`. Captures don't nest; a second begin is ignored. -endEditCapture
// returns YES if an undo step was recorded, for the caller to register a
// Foundation undo that calls -undoLastCoreStep.
- (void)beginEditCapture:(NSString*)label;
- (BOOL)endEditCapture;

- (BOOL)autosaveLayoutChanges;
// Recovery: a layout autosave from an earlier session to offer back
// (this device's, else an older version's in the show folder). Call
// after the show folder loads; the calls below act on what it found.
- (XLAutosaveOffer*)checkLayoutAutosave;
// Adopt it (keeping the current file as a copy first when
// keepingCurrent); reload the show folder afterwards.
- (BOOL)restoreLayoutAutosaveKeepingCurrent:(BOOL)keep NS_SWIFT_NAME(restoreLayoutAutosave(keepingCurrent:));
// Write it beside the show file as a copy; nil on failure.
- (nullable NSString*)saveLayoutAutosaveAsCopy;
// Keep it but stop offering it.
- (void)declineLayoutAutosave;
// After Restore Backup replaced these files (full paths): stop offering
// the autosaves made from what they held before.
- (void)retireAutosavesOfRestoredFiles:(NSArray<NSString*>*)paths NS_SWIFT_NAME(retireAutosaves(ofRestoredFiles:));

// Phase J-2 (touch UX) — read / write the `axis_tool` member on
// the named model's screen location. Drives which descriptor
// handles `GetHandles` emits (translate arrows / rotate rings /
// scale cubes / etc.). Returns "translate" / "rotate" / "scale" /
// "xy_trans" / "elevate" / "none". Not part of the layout
// dirty / undo path — tool selection is a UI mode, not model
// state to be persisted.
- (NSString*)axisToolForModel:(NSString*)modelName;
- (BOOL)setAxisTool:(NSString*)tool forModel:(NSString*)modelName;

// Phase J-2 (touch UX) — vertex / curve operations on PolyLine /
// MultiPoint / Custom models. Mirror the desktop right-click
// menu entries (Delete Point / Add Point / Define Curve / Remove
// Curve). All push a layout-undo snapshot internally and mark the
// model dirty on success. Vertex / segment indices are 0-based;
// the bridge handles the legacy 1-based int conversion.
- (BOOL)deleteVertexAtIndex:(NSInteger)vertexIndex forModel:(NSString*)modelName;
- (BOOL)insertVertexInSegment:(NSInteger)segmentIndex forModel:(NSString*)modelName;
- (BOOL)setCurve:(BOOL)create onSegment:(NSInteger)segmentIndex forModel:(NSString*)modelName;

// Phase J-3 (touch UX) — model creation. The curated subset of
// model types the iPad's Add-Model picker exposes. Desktop's
// `ModelManager::CreateDefaultModel` accepts more types
// (DmxMovingHead, Spinner, etc.); J-3 lifts more in once the per-
// type property pages land.
- (NSArray<NSString*>*)availableModelTypesForCreation;

// Phase J-3 (touch UX) — delete a model from the active layout.
// Used both by Add-Model cancel ("the user tapped + then changed
// their mind") and by the inline action bar's future Delete
// affordance. Does NOT participate in the existing layout undo
// system (which only captures property changes); the action bar
// confirmation flow is the only safety net. Returns NO if the
// model isn't present.
- (BOOL)deleteModel:(NSString*)modelName;

// J-18 — rename a model. Calls `ModelManager::Rename` which
// updates the in-memory references (other groups containing
// this model fix their member-list vectors). The new name is
// sanitized via `Model::SafeModelName`. Returns NO if the new
// name is empty after sanitize, collides with an existing
// model/group, or `oldName` doesn't resolve. SubModels can't be
// renamed via this path.
- (BOOL)renameModel:(NSString*)oldName
                 to:(NSString*)newName;

// MARK: - Model Sets (desktop #3703)
//
// A Model Set is a persistent, name-based link that constrains
// *translation only*: drag any member and every member moves by the
// same delta. Geometry, properties, effects and Model Group membership
// are untouched, and a model belongs to at most one Set. Storage is the
// shared wx-free `ModelSetManager` hanging off `ModelManager`, persisted
// as `<modelSets>` in `xlights_rgbeffects.xml`, so Sets round-trip
// between the two apps. Rename / delete coherence is handled inside
// core `ModelManager::Rename` / `Delete`.

/// Every Set as `{"name": NSString, "models": NSArray<NSString*>}`,
/// in declaration order.
- (NSArray<NSDictionary*>*)modelSets;

/// The Set the named model belongs to, or nil when it's in none.
- (nullable NSString*)modelSetNameContainingModel:(NSString*)modelName;

/// Every member of the Set containing `modelName`, including it.
/// Empty when the model is in no Set — the drag path's "is this a Set
/// move?" test.
- (NSArray<NSString*>*)modelsInSetContainingModel:(NSString*)modelName;

/// Create a Set over `modelNames`. `suggestedName` may be empty for an
/// auto-generated "Set N". Returns the created Set's name (which may be
/// uniquified) or nil — a Set needs at least two members, and members
/// already in another Set are moved across (dissolving that Set if it
/// drops below two). Also nil when the members mix base-show-folder and
/// local models (see `modelsMixBaseAndLocal:`).
- (nullable NSString*)createModelSetWithModels:(NSArray<NSString*>*)modelNames
                                          named:(NSString*)suggestedName;

/// YES when `modelNames` holds both base-show-folder and local models,
/// which can't share a Set — the base merge moves base models without
/// moving the rest of the Set.
- (BOOL)modelsMixBaseAndLocal:(NSArray<NSString*>*)modelNames;

/// Name to pre-fill a "new Set" prompt with.
- (NSString*)suggestedModelSetName;

- (BOOL)renameModelSet:(NSString*)oldName to:(NSString*)newName;
- (BOOL)deleteModelSet:(NSString*)setName;
- (BOOL)addModel:(NSString*)modelName toModelSet:(NSString*)setName;
/// Drop the model from whatever Set holds it. Returns YES if it was in
/// one (the Set dissolves automatically if that leaves it under two).
- (BOOL)removeModelFromItsSet:(NSString*)modelName;

// J-18 pass 2 — wholesale-replace this model's alias list with
// `aliases`. Strings are trimmed + lowercased + de-duped on the
// way through (matches `Model::SetAliases` semantics). The
// model's own name is filtered out because `AddAlias` rejects
// it. Marks the model dirty so the save path re-serializes the
// `<model>` node — alias child elements come along automatically.
// Returns NO if the model can't be resolved.
- (BOOL)setModelAliases:(NSString*)modelName
                aliases:(NSArray<NSString*>*)aliases;

// J-18 pass 3 — wholesale-replace strand / node names for this
// model. Both store as comma-delimited strings on the Model
// (the delimiter is fixed, so any commas inside an entry are
// stripped on the way through). Empty slots are preserved —
// the desktop format relies on positional ordering so a missing
// label at index N stays an empty string rather than dropping
// the slot.
- (BOOL)setStrandNames:(NSString*)modelName
                 names:(NSArray<NSString*>*)names;
- (BOOL)setNodeNames:(NSString*)modelName
               names:(NSArray<NSString*>*)names;

// LAY-29: auto-generate node names for a DMX model (mirrors the desktop
// "Generate Node Names" action). Returns a valid, unique label per node, or
// an empty array if the model is unknown or not a DMX model. Does NOT
// commit — the caller fills the editor so the user can review/edit first.
- (NSArray<NSString*>*)generateNodeNamesForModel:(NSString*)modelName;

// J-18 pass 4 — remove a submodel by name from its parent.
// Routes through Model::RemoveSubModel which deletes the
// SubModel*; the next save re-serializes the parent without
// the submodel's `<subModel>` child. Group / effect references
// to the deleted submodel are NOT cleaned up — matches desktop
// behaviour. Returns NO if either name doesn't resolve.
- (BOOL)deleteSubModelNamed:(NSString*)submodelName
                    onModel:(NSString*)parentName;

// J-22 — rename a submodel on its parent model. Sanitizes via
// Model::SafeModelName. Refuses collisions with an existing
// submodel on the same parent. Returns NO on lookup / collide /
// empty-name failures.
- (BOOL)renameSubModelNamed:(NSString*)oldName
                    onModel:(NSString*)parentName
                         to:(NSString*)newName;

// J-23.3 — Submodel detail accessor. Returns an array of dicts
// (one per submodel) with all the editable fields:
//   "name"        — NSString
//   "isRanges"    — NSNumber bool (true = ranges/lines, false =
//                   sub-buffer)
//   "isVertical"  — NSNumber bool
//   "bufferStyle" — NSString ("Default", "Keep XY", "Stacked",
//                   "Stacked Right", "Stacked Left", "Stacked Up",
//                   "Stacked Down", "Stacked Vertical Concatenate")
//   "strands"     — NSArray<NSString*> (when isRanges)
//   "subBuffer"   — NSString             (when !isRanges)
- (NSArray<NSDictionary*>*)submodelDetailsForModel:(NSString*)parentName;

// J-23.3 — Wholesale-replace all submodels on `parentName`. The
// payload mirrors `submodelDetailsForModel:`. Internally calls
// `RemoveAllSubModels` then re-creates each entry via
// `new SubModel(...)` + `AddDefaultBuffer` / `AddRangeXY` /
// `AddSubbuffer`. Mirrors desktop SubModelsDialog::Save.
- (BOOL)replaceSubModelsOnModel:(NSString*)parentName
                    withEntries:(NSArray<NSDictionary*>*)entries;

// J-22 — add a new submodel to a parent. Type defaults to
// "ranges" (the most common form on desktop); the bridge
// creates a single placeholder "1-1" range so the new
// submodel is immediately valid. Returns the sanitized name
// on success, nil on failure (empty / colliding name or
// parent lookup miss).
- (nullable NSString*)addSubModelToModel:(NSString*)parentName
                                    name:(NSString*)submodelName;

// J-30 — Submodel editor support. Return the node count of the
// named (parent) model. Used by the SwiftUI editor to validate
// range numbers and animate playback through the full range.
- (NSInteger)nodeCountForModel:(NSString*)modelName
    NS_SWIFT_NAME(nodeCount(forModel:));

// The stored node names, "" where a node has none (DMX models: their
// default channel names). Entry N is node N+1, so a custom model with
// unused node numbers has more entries than nodes. Not in the summary
// itself, which is rebuilt on every property edit: a big model has
// thousands.
- (NSArray<NSString*>*)nodeNamesForModel:(NSString*)modelName
    NS_SWIFT_NAME(nodeNames(forModel:));

// Whether SubModels Symmetrize applies to this model's type (core
// SubModelSymmetrize::SupportsModel — same gate as the desktop menu).
- (BOOL)canSymmetrizeModel:(NSString*)modelName
    NS_SWIFT_NAME(canSymmetrize(model:));

// Submodel geometry toolbox — the desktop SubModelsPanel's node-grid
// operations, running the shared core `submodel_ops`.
//
// Pure by design: takes a strand list and returns the transformed one
// without touching the model, so the editor can preview, stack and undo
// operations locally and commit once via `replaceSubModelsOnModel:`.
//
// `strands[0]` is the BOTTOM row as the editor shows it, matching the core
// and the desktop panel. `displayRow` is a top-down row index and is only
// read by the per-row operations. `amount` is only read by "shift".
//
// Recognised `op` values:
//   "reverse"                 renumber n -> nodeCount+1-n
//   "shift"                   add `amount` to every node, wrapping
//   "flip-horizontal"         mirror each row left-to-right
//   "flip-vertical"           mirror the row order
//   "pivot"                   transpose rows and columns
//   "combine"                 concatenate every row into one
//   "uniform-distribute"      pad rows to equal length, nodes spread out
//   "uniform-front"           pad rows to equal length at the start
//   "uniform-rear"            pad rows to equal length at the end
//   "remove-duplicates-row"   de-dupe `displayRow`, shortening it
//   "suppress-duplicates-row" de-dupe `displayRow`, blanking in place
//   "remove-duplicates-lr"    de-dupe the grid column-major, shortening
//   "remove-duplicates-tb"    de-dupe the grid row-major, shortening
//   "suppress-duplicates-lr"  de-dupe the grid column-major, blanking
//   "suppress-duplicates-tb"  de-dupe the grid row-major, blanking
//   "expand" / "compress"     expand or compress every row's ranges
//   "blanks-to-zeros"         write empty cells as 0
//   "zeros-to-blanks"         write 0 cells as empty
//   "remove-blanks-zeros"     drop empty and 0 cells
//
// Returns nil for an unknown op so the caller can surface it rather than
// silently no-op.
- (nullable NSArray<NSString*>*)applySubmodelOperation:(NSString*)op
                                             toStrands:(NSArray<NSString*>*)strands
                                             nodeCount:(NSInteger)nodeCount
                                            displayRow:(NSInteger)displayRow
                                                amount:(NSInteger)amount
    NS_SWIFT_NAME(applySubmodelOperation(_:toStrands:nodeCount:displayRow:amount:));

// J-30 — Submodel editor support. Replace this model's alias
// list with `aliases` (mirrors `setModelAliases:` semantics but
// scoped to a SubModel). Strings are trimmed + lowercased +
// de-duped on the way through.
- (BOOL)setSubmodelAliasesOnParent:(NSString*)parentName
                          submodel:(NSString*)submodelName
                           aliases:(NSArray<NSString*>*)aliases
    NS_SWIFT_NAME(setSubmodelAliases(onParent:submodel:aliases:));

// J-30 — Submodel editor support. Read this submodel's alias
// list. Returns an empty array for missing / no-alias submodels.
- (NSArray<NSString*>*)submodelAliasesOnParent:(NSString*)parentName
                                      submodel:(NSString*)submodelName
    NS_SWIFT_NAME(submodelAliases(onParent:submodel:));

// SubModel import. Read submodel definitions from an external
// source and return them in the same dictionary shape as
// `submodelDetailsForModel:` (name / isRanges / isVertical /
// bufferStyle / strands / subBuffer). The caller merges these
// into the editor's working set and commits via
// `replaceSubModelsOnModel:`. Mirrors desktop
// SubModelsDialog::ImportSubModel / ImportCSVSubModel /
// import-from-another-model.
//
// From an .xmodel file (parses `<subModel>` children via
// XmlSerialize::LoadSubModelsFromXml, same as desktop's
// ImportSubModelXML). Returns an empty array on parse failure.
- (NSArray<NSDictionary*>*)submodelDetailsFromXmodelFile:(NSString*)path
    NS_SWIFT_NAME(submodelDetails(fromXmodelFile:));

// The submodels the model's type offers for its own parts (a light bar's
// White / Amber / UV / Strobe cells, a fountain's pumps and lights;
// Model::GetDefaultSubModels). Same
// dictionary shape; empty when the type offers none. Desktop: Import >
// Add Default SubModels.
- (NSArray<NSDictionary*>*)defaultSubmodelDetailsForModel:(NSString*)modelName
    NS_SWIFT_NAME(defaultSubmodelDetails(forModel:));

// From another model already in this show — copies its submodel
// defs. Returns an empty array if the source has none / missing.
- (NSArray<NSDictionary*>*)submodelDetailsFromModel:(NSString*)sourceModel
    NS_SWIFT_NAME(submodelDetails(fromSourceModel:));

// Names of non-group models (other than `excluded`) that have at
// least one submodel — the candidate sources for an
// import-from-another-model. Sorted ascending.
- (NSArray<NSString*>*)modelNamesWithSubmodelsExcluding:(NSString*)excluded
    NS_SWIFT_NAME(modelNamesWithSubmodels(excluding:));

// From a CSV file: each non-empty line is a node-range spec
// ("1-10,15,20-25"); lines are compressed via
// NodeUtils::CompressNodes and become the strands of a single
// ranges-type submodel named after the file stem. Mirrors
// desktop ImportCSVSubModel. Returns one entry (or empty on
// failure).
- (NSArray<NSDictionary*>*)submodelDetailsFromCSVFile:(NSString*)path
    NS_SWIFT_NAME(submodelDetails(fromCSVFile:));

// From Layout — list the model names declared in an external
// show's `xlights_rgbeffects.xml` (the `<models>/<model>` names).
// Mirrors desktop SubModelsDialog::ReadRGBEffectsFile model list.
// Sorted ascending; empty on parse failure / no models.
// Cross-show import (desktop Layout ▸ "Import Models From RGB Effects",
// `ImportPreviewsModelsDialog` + `LayoutPanel::ImportModelsFromPreview`).
//
// Read side: what another show's rgbeffects file offers, grouped as the
// desktop tree groups it. Returns
//   @"previews"   — [{ "name": NSString,
//                      "items": [{ "name": NSString,
//                                  "kind": "model" | "group" }] }]
//                   ("Default" and "Unassigned" first, then each named
//                   layoutGroup; groups sort ahead of models; previews
//                   with nothing in them are omitted)
//   @"viewpoints" — [{ "name": NSString, "is3D": NSNumber(BOOL) }]
- (NSDictionary*)importableContentsOfRGBEffectsFile:(NSString*)path
    NS_SWIFT_NAME(importableContents(ofRGBEffectsFile:));

// Merge side. `selection` maps preview name → chosen item names;
// everything lands in `layoutGroup` (the preview being viewed), which
// is what desktop does rather than recreating the source's previews.
// Models import first so the group pass can tell which members exist;
// a name collision imports under a generated name instead of
// overwriting, and a group that is empty in the source layout is
// skipped unless `includeEmptyGroups`. Returns
//   @"models" / @"groups" / @"viewpoints" — NSNumber counts
//   @"renamed"            — [NSString] "old → new"
//   @"skippedEmptyGroups" — [NSString]
- (NSDictionary*)importFromRGBEffectsFile:(NSString*)path
                                 selection:(NSDictionary<NSString*, NSArray<NSString*>*>*)selection
                            viewpointNames:(NSArray<NSString*>*)viewpointNames
                           intoLayoutGroup:(NSString*)layoutGroup
                        includeEmptyGroups:(BOOL)includeEmptyGroups
    NS_SWIFT_NAME(importFromRGBEffectsFile(_:selection:viewpointNames:intoLayoutGroup:includeEmptyGroups:));

- (NSArray<NSString*>*)modelNamesInRGBEffectsFile:(NSString*)path
    NS_SWIFT_NAME(modelNames(inRGBEffectsFile:));

// From Layout — copy a named model's submodel defs out of an
// external `xlights_rgbeffects.xml` (same LoadSubModelsFromXml
// parse as the .xmodel path). Mirrors desktop ImportSubModelXML
// from the chosen RGBeffects model. Empty if missing / no submodels.
- (NSArray<NSDictionary*>*)submodelDetailsFromRGBEffectsFile:(NSString*)path
                                                  modelName:(NSString*)modelName
    NS_SWIFT_NAME(submodelDetails(fromRGBEffectsFile:modelName:));

// Serialise a model's submodels to the CSV the desktop's "Export SubModels
// As CSV" writes, via shared core so the two platforms emit the same file.
// Returns nil for an unknown model.
- (nullable NSString*)exportSubmodelsCSVForModel:(NSString*)parentName
    NS_SWIFT_NAME(exportSubmodelsCSV(forModel:));

// Model export. Write the named model (with its submodels,
// faces, states, aliases, dimming curve) to a .xmodel file at
// `path`. Mirrors desktop ID_PREVIEW_MODEL_EXPORTXLIGHTSMODEL
// (XmlSerializer::SerializeModel(model, true) → save_file).
// Returns NO on missing model / write failure.
- (BOOL)exportModelToXmodelFile:(NSString*)modelName
                           path:(NSString*)path
    NS_SWIFT_NAME(exportModel(toXmodelFile:path:));

// Multi-model export — desktop writes a multi-selection into one
// `.xmodel` through `XmlSerializer::SerializeModels`
// (LayoutPanel.cpp:7977-8004). Groups in the list are skipped, as the
// single-model export refuses them. NO when nothing exportable is left.
- (BOOL)exportModelsToXmodelFile:(NSArray<NSString*>*)modelNames
                            path:(NSString*)path
    NS_SWIFT_NAME(exportModels(toXmodelFile:path:));

// Preview (layout group) lifecycle. Create already exists
// (`createLayoutGroup:`); these are the other two. Deleting reassigns
// the group's models to "Unassigned" rather than leaving them pointing
// at a group that no longer exists, and renaming carries them across —
// both matching `LayoutPanel::DeleteCurrentPreview` / `RenameCurrentPreview`.
// "Default" is implicit and can be neither renamed nor deleted.
- (BOOL)deleteLayoutGroup:(NSString*)name
    NS_SWIFT_NAME(deleteLayoutGroup(_:));
- (BOOL)renameLayoutGroup:(NSString*)oldName to:(NSString*)newName
    NS_SWIFT_NAME(renameLayoutGroup(_:to:));

// Make-start-channel commands (desktop LayoutPanel
// ID_MNU_MAKESCVALID / ID_MNU_MAKEALLSCVALID /
// ID_MNU_MAKEALLSCNOTOVERLAPPING). Each clears the controller
// name on the offending model(s) (NO_CONTROLLER) so the
// start-channel rework auto-assigns a fresh non-overlapping
// range, then recomputes. Returns the number of models touched.
- (NSInteger)makeStartChannelValidForModel:(NSString*)modelName
    NS_SWIFT_NAME(makeStartChannelValid(forModel:));
- (NSInteger)makeAllStartChannelsValid
    NS_SWIFT_NAME(makeAllStartChannelsValid());
- (NSInteger)makeAllStartChannelsNotOverlapping
    NS_SWIFT_NAME(makeAllStartChannelsNotOverlapping());

// J-18 pass 6 — clear any dimming curve set on this model.
// SetDimmingInfo({}) deletes the cached `modelDimmingCurve`
// and empties the `<dimmingCurve>` XML child block on save.
// Returns NO if the model doesn't resolve or there's
// nothing to clear.
- (BOOL)clearDimmingCurveOnModel:(NSString*)modelName;

// Node Layout / Wiring View support. Returns the named model's
// per-node geometry, mirroring the desktop ShowNodeLayout
// (ChannelLayoutHtml) + ShowWiring (WiringDialog) data: each
// node's buffer-screen X/Y, 1-based node number, string number
// and start channel. The returned dictionary has:
//   "name"           — NSString (model display name)
//   "width"          — NSNumber (int, buffer bounds width)
//   "height"         — NSNumber (int, buffer bounds height)
//   "supportsWiring" — NSNumber(BOOL)
//   "nodes"          — NSArray<NSDictionary> with keys:
//        "node"    NSNumber(int)    1-based node number
//        "string"  NSNumber(int)    0-based string number
//        "x"/"y"   NSNumber(double) buffer-screen coordinate of
//                                   the node's first coord,
//                                   origin-shifted + Y-flipped to
//                                   match the desktop wiring view
//        "channel" NSString         start channel in display format
// Returns nil for missing / group / submodel inputs (matching
// the desktop guard which excludes ModelGroup + SubModel).
- (nullable NSDictionary*)nodeLayoutForModel:(NSString*)modelName
    NS_SWIFT_NAME(nodeLayout(forModel:));

// J-22 — wholesale-replace a model's full face / state map.
// Value is NSDictionary<NSString*, NSDictionary<NSString*,
// NSString*>*>* mirroring the desktop's `FaceStateData`
// (map<faceOrStateName, map<attrName, attrValue>>). Routes
// through Model::SetFaceInfo / SetStateInfo, which also
// recomputes the derived node-list map. Marks the model
// dirty so save re-serializes the `<faceInfo>` / `<stateInfo>`
// child block. Returns NO if the model doesn't resolve.
- (BOOL)setFaceInfo:(NSString*)modelName
            entries:(NSDictionary<NSString*, NSDictionary<NSString*, NSString*>*>*)entries;
- (BOOL)setStateInfo:(NSString*)modelName
             entries:(NSDictionary<NSString*, NSDictionary<NSString*, NSString*>*>*)entries;

// J-22 — read the model's face / state map as a structured
// NSDictionary suitable for SwiftUI consumption. Format mirrors
// `setFaceInfo:`/`setStateInfo:`. Returns an empty dictionary
// if the model has no face / state data.
- (NSDictionary<NSString*, NSDictionary<NSString*, NSString*>*>*)
        faceInfoForModel:(NSString*)modelName;
- (NSDictionary<NSString*, NSDictionary<NSString*, NSString*>*>*)
        stateInfoForModel:(NSString*)modelName;
// Settings to write when the user picks another face on a Faces effect
// (value "" = remove the key).
- (NSDictionary<NSString*, NSString*>*)outlineSettingsForFace:(NSString*)face useState:(NSString*)useState onRow:(int)rowIndex
    NS_SWIFT_NAME(outlineSettings(forFace:useState:onRow:));
// States that can serve as a face's outline (node range with custom colours).
- (NSArray<NSString*>*)outlineStatesForModel:(NSString*)modelName;

// What the definition editor writes into a new face or state definition and the
// setting names it offers (core `ModelDefinitions`).
+ (NSDictionary<NSString*, NSString*>*)nodeRangeDefinition;
+ (NSArray<NSString*>*)faceDefinitionKeys;
+ (NSArray<NSString*>*)dimmingDefinitionKeys;
/// What a new dimming curve starts with: no change to the light.
+ (NSDictionary<NSString*, NSString*>*)newDimmingDefinition NS_SWIFT_NAME(neutralDimmingDefinition());
// NO for a name the State effect could not select, such as one with a space.
+ (BOOL)isStateName:(NSString*)name NS_SWIFT_NAME(isStateName(_:));
// `definition` with the state `name` added, still without nodes.
+ (NSDictionary<NSString*, NSString*>*)definition:(NSDictionary<NSString*, NSString*>*)definition
                                      addingState:(NSString*)name
    NS_SWIFT_NAME(definition(_:addingState:));

// J-23 — Custom-model grid data accessor / mutator. The editor
// works on the 3D `_locations` vector directly: each cell holds
// the 1-based pixel number that lights at that position, or 0
// for empty. Dictionary returned by `customModelDataForModel:`
// has these keys:
//   "width"     — NSNumber (int)
//   "height"    — NSNumber (int)
//   "depth"     — NSNumber (int)
//   "locations" — NSArray<NSArray<NSArray<NSNumber>>>
//                 indexed as [depth][height][width]
// `setCustomModelData:width:height:depth:locations:` wholesale-
// replaces both the dimensions and the grid. Locations must be
// rectangular and match the dimensions, else returns NO.
- (NSDictionary*)customModelDataForModel:(NSString*)modelName;
- (BOOL)setCustomModelData:(NSString*)modelName
                     width:(int)w
                    height:(int)h
                     depth:(int)d
                 locations:(NSArray<NSArray<NSArray<NSNumber*>*>*>*)locations;

// J-22 — wholesale-set the dimming curve for a model. `entries`
// mirrors desktop's `dimmingInfo` map<channel, map<attr,
// value>>. Channel keys are "all", "red", "green", "blue",
// "white". Empty dict clears (equivalent to
// clearDimmingCurveOnModel:). Returns NO on lookup failure.
- (BOOL)setDimmingInfo:(NSString*)modelName
               entries:(NSDictionary<NSString*, NSDictionary<NSString*, NSString*>*>*)entries;
- (NSDictionary<NSString*, NSDictionary<NSString*, NSString*>*>*)
        dimmingInfoForModel:(NSString*)modelName;

// Sequence-level (Matrix/image) face definitions — the Sequence
// Settings > Faces editor. Stored in SequenceFaces on the .xsq;
// shape is name -> (attr -> value), same as model faceInfo. Image
// keys are Mouth-<PHONEME>-EyesOpen/-EyesClosed; ImagePlacement
// holds the scaling mode. Matrix-only (node/Coro faces stay
// model-level). All mutators mark the sequence dirty so Save lights up,
// and each records one core undo step (a rename includes the effect
// references it repoints).
- (NSDictionary<NSString*, NSDictionary<NSString*, NSString*>*>*)sequenceFaces;
- (BOOL)addSequenceFace:(NSString*)name;
- (BOOL)removeSequenceFace:(NSString*)name;
// Renames the definition and repoints referencing Faces/CoroFaces effects
// (unless the effect's model defines the old name itself).
- (BOOL)renameSequenceFace:(NSString*)oldName to:(NSString*)newName;
// Set (or clear, with an empty path) one phoneme x eye-state image cell.
// Registers the image with SequenceMedia and flags it used-by-metadata.
- (BOOL)setSequenceFaceImage:(NSString*)name key:(NSString*)key path:(NSString*)path;
- (BOOL)setSequenceFacePlacement:(NSString*)name placement:(NSString*)placement;
// Models carrying a Matrix face, as {@"model", @"face"} pairs.
- (NSArray<NSDictionary<NSString*, NSString*>*>*)sequenceFaceImportSources;
// Copy a model's Matrix face definition into the sequence (images registered).
- (BOOL)importSequenceFaceFromModel:(NSString*)modelName face:(NSString*)faceName;
// Re-render models whose Faces/CoroFaces effects use any of `names`
// (or resolve via Default/empty) after their definitions were edited.
- (void)reRenderSequenceFaceEffects:(NSArray<NSString*>*)names;

// Phase J-5 (sidebar tabs) — ModelGroups visible in the active
// layout group. Names only, in the same order as
// `modelsInActiveLayoutGroup` (alphabetical by ModelManager map
// iteration). Excludes regular Models; only entries whose
// DisplayAs == ModelGroup land here.
- (NSArray<NSString*>*)modelGroupsInActiveLayoutGroup;

// Per-ModelGroup summary. Keys mirror `modelLayoutSummary` where
// the underlying BaseObject exposes the same field, plus group-
// specific entries. All keys NSString unless noted:
//   "name"           — NSString (display name)
//   "displayAs"      — NSString ("ModelGroup")
//   "layoutGroup"    — NSString
//   "modelCount"     — NSNumber (int, immediate child count)
//   "models"         — NSArray<NSString*> (immediate child names,
//                      in declared order)
//   "defaultCamera"  — NSString
//   "layout"         — NSString (group preview layout style)
//   "gridSize"       — NSNumber (int)
//   "centerX"/"centerY" — NSNumber (double, 2D group centre)
//   "centerDefined"  — NSNumber (BOOL)
//   "locked"         — NSNumber (BOOL)
- (nullable NSDictionary<NSString*, id>*)modelGroupLayoutSummary:(NSString*)name;

// Set a property on a ModelGroup. Supported keys (J-5 + J-9):
// "layoutGroup", "locked", "defaultCamera", "layout", "gridSize"
// (NSNumber int), "centerX"/"centerY" (NSNumber double),
// "tagColor" (NSString hex), "members" (NSArray<NSString*> —
// replaces the full member list, used for drag-to-reorder).
// Returns NO for unknown groups, unknown keys, or no-op writes.
// Mutations are staged + saved through the same path as models.
- (BOOL)setLayoutModelGroupProperty:(NSString*)name
                                key:(NSString*)key
                              value:(id)value;

// J-9 (group CRUD) — full submodel name list for `modelName`, in
// declared order. Returns names in the canonical "Parent/Sub"
// form (matches `ModelGroup::AddModel` membership conventions).
// Empty array for unknown / non-Model targets, or models with
// no submodels. Used by the Add Member sheet to surface
// submodels for selection alongside top-level models.
- (NSArray<NSString*>*)submodelsForModel:(NSString*)modelName;

// Phase J-5 (sidebar tabs) — ViewObjects visible in the active
// layout group. Names of every view object whose layout_group
// matches the active group (or "All Previews"), in
// ViewObjectManager iteration order.
- (NSArray<NSString*>*)viewObjectsInActiveLayoutGroup;

// The controller a view object is bound to, or nil if it isn't a controller
// placement box. Lets a canvas pick route the selection to the Controllers tab
// instead of the Objects tab, which never lists these.
- (nullable NSString*)controllerNameForViewObject:(NSString*)objectName
    NS_SWIFT_NAME(controllerName(forViewObject:));

// The inverse: a controller's placement box name, or nil if it has none. Used
// to make the box the canvas drag target while its controller is selected on
// the Controllers tab, without writing to `layoutEditorSelectedObject` (which
// would flip the sidebar via the tab mutex).
- (nullable NSString*)controllerObjectNameForController:(NSString*)controllerName
    NS_SWIFT_NAME(controllerObjectName(forController:));

// Per-ViewObject summary. Keys mirror `modelLayoutSummary` where
// the underlying BaseObject exposes the same field. All keys
// NSString unless noted:
//   "name"           — NSString
//   "displayAs"      — NSString (object type, e.g. "Mesh", "Image")
//   "layoutGroup"    — NSString
//   "centerX"/"Y"/"Z" — NSNumber (double)
//   "width"/"height"/"depth" — NSNumber (double)
//   "rotateX"/"Y"/"Z" — NSNumber (double, degrees)
//   "locked"         — NSNumber (BOOL)
// Editable in J-6 (view-object save patcher landed). Supported
// keys via `setLayoutViewObjectProperty:`:
//   "centerX"/"Y"/"Z", "rotateX"/"Y"/"Z", "locked", "layoutGroup",
//   "width"/"height"/"depth".
- (nullable NSDictionary<NSString*, id>*)viewObjectLayoutSummary:(NSString*)name;

// J-6 — mutate a single property on a view object. Returns YES
// iff the value changed. Marks the object dirty for save (the
// patcher rewrites WorldPos/Scale/Rotate/Locked/LayoutGroup
// attributes on the `<view_object>` XML element).
- (BOOL)setLayoutViewObjectProperty:(NSString*)name
                                key:(NSString*)key
                              value:(id)value;

// J-12 — view object lifecycle. Type strings accepted by
// `ViewObjectManager::CreateAndAddObject`: "Gridlines",
// "Image", "Mesh", "Terrain", "Ruler". Names are auto-generated
// by the manager (e.g. "Gridlines-1"). Returns the generated
// name on success, nil on failure (invalid type / Ruler when
// one already exists).
- (nullable NSString*)createViewObjectWithType:(NSString*)type;

// Delete a view object. Returns NO if the name doesn't resolve.
// Background pseudo-object is never deletable.
- (BOOL)deleteViewObject:(NSString*)name;

// J-17 — rename a view object. Calls `ViewObjectManager::Rename`
// (which updates the manager map). Sanitizes via
// `Model::SafeModelName` to match group rename semantics.
// Returns NO on collision / empty / 2D Background pseudo-object.
- (BOOL)renameViewObject:(NSString*)oldName
                      to:(NSString*)newName;

// J-17 — shallow-copy duplicate of a view object. Round-trips
// through `XmlSerializer::SerializeObject` → `CreateObject`,
// generates a unique name via `GenerateObjectName`, offsets
// world position by (+50, +50, 0). Returns the new name on
// success, nil for the background pseudo or other failure.
- (nullable NSString*)duplicateViewObject:(NSString*)name;

// J-12 — types accepted by `createViewObjectWithType:`. Ruler
// is filtered out when one already exists in the show (it's a
// singleton). Order matches desktop's Objects → Add menu.
- (NSArray<NSString*>*)availableViewObjectTypes;

// J-7 (group CRUD) — model group lifecycle. Each method returns
// YES on success, NO on validation failures (unknown names,
// duplicate names, attempts to add a model to its own ancestor
// group, …) and marks the group dirty / created / deleted as
// appropriate for the next `saveLayoutChanges`.

// Append `modelName` to `groupName`'s member list. No-op if the
// model is already a direct member. Does NOT recurse — adding a
// group to a group adds the group as a member, not its
// children. Returns NO for unknown group/model.
- (BOOL)addModel:(NSString*)modelName
         toGroup:(NSString*)groupName;

// Remove `modelName` from `groupName`'s member list. No-op if
// not a member.
- (BOOL)removeModel:(NSString*)modelName
          fromGroup:(NSString*)groupName;

// Create a new ModelGroup in the active layout group with the
// curated defaults (layout="minimalGrid", gridSize=400,
// DefaultCamera="2D"). Initial member list is `initialMembers`
// (may be empty). Returns NO if `groupName` collides with an
// existing model / group.
- (BOOL)createModelGroup:(NSString*)groupName
                  members:(nullable NSArray<NSString*>*)initialMembers;

// Delete a ModelGroup. Returns NO if `groupName` doesn't resolve
// to a ModelGroup. Any reference to the group elsewhere (other
// groups containing this one) is NOT cleaned up — Reset on the
// next layout reload handles it (matches desktop behaviour).
- (BOOL)deleteModelGroup:(NSString*)groupName;

// J-16 — rename a ModelGroup. `ModelManager::Rename` updates
// every in-memory reference (other groups containing this one
// get their member lists fixed); the save patcher uses the
// stored old name to locate the on-disk `<modelGroup>` element
// and rewrites its `name` attribute. The new name is sanitized
// via `Model::SafeModelName` (strips `, ~ ! ; < > " ' & : | @ /
// \ \t \r \n` + surrounding whitespace) before being applied,
// so passing a name with illegal characters won't fail —
// callers see the sanitized name take effect. Returns NO if
// the sanitized name is empty, equal to the old name, or
// collides with an existing model/group.
- (BOOL)renameModelGroup:(NSString*)oldName
                      to:(NSString*)newName;

// J-16 — preview of the sanitized form of `name`. Mirrors
// `Model::SafeModelName` so the SwiftUI sheets can show the
// user what their input will be reduced to before they submit
// (matches the desktop convention of silently stripping).
- (NSString*)sanitizedModelName:(NSString*)name;

// Phase J-6 (per-type properties) — descriptors for a model's
// type-specific surface (Tree branches, Matrix strings, Star
// points, etc.). Empty array if the model's type is unsupported
// in this build.
//
// Each entry is an NSDictionary with these keys:
//   "key"     — NSString stable id (matches desktop wxprop names
//                so the iPad and desktop XML stay in sync).
//   "label"   — NSString display name.
//   "kind"    — NSString one of "int" | "double" | "bool" |
//                "enum" | "string".
//   "value"   — NSNumber for int/double/bool/enum (enum carries
//                its option index); NSString for "string".
//   "min"/"max" — NSNumber (optional, for int/double).
//   "step"    — NSNumber (optional, for double).
//   "precision" — NSNumber (optional, decimal places for double).
//   "options" — NSArray<NSString*> (for enum).
//   "enabled" — NSNumber (BOOL, optional, defaults YES).
//   "help"    — NSString (optional one-liner).
//   "group"   — NSString (optional section header for grouping).
- (NSArray<NSDictionary*>*)perTypePropertiesForModel:(NSString*)modelName;

// Set a per-type property by `key` (one of the keys returned by
// `perTypePropertiesForModel:`). `value` is NSNumber for
// int/double/bool/enum (enum carries the index), NSString for
// "string". Returns YES iff the value changed. Triggers
// `Reinitialize()` on the model so geometry / node count updates
// reflect immediately, and marks the model dirty for save.
- (BOOL)setPerTypeProperty:(NSString*)key
                   onModel:(NSString*)modelName
                     value:(id)value;

// Collaboration-session layout lock (xLightsShowContext::SetCollaborationLock).
// While it is on, the layout, controllers and sequence settings are
// read-only: the layout/controller mutators here and in XLMetalBridge return
// NO / nil, and the layout and controller files are not written. Every change
// posts XLLayoutLockChangedNotification on the main queue.
- (BOOL)isLayoutLocked;
// Empty when not locked.
- (NSString*)layoutLockReason;
// `reason` nil or empty: the default "Locked during collaboration session".
- (void)setCollaborationLock:(BOOL)locked reason:(nullable NSString*)reason
    NS_SWIFT_NAME(setCollaborationLock(_:reason:));
// The gate every layout / controller mutator passes first: YES when the
// layout is locked (refuse). Otherwise notes that the layout is about to
// change, so a live collaboration session compares it again.
- (BOOL)refusesLayoutEdit;
// Same, for an edit of one model / group / view object, which is also
// refused while someone else in the session has it open in a modal editor.
- (BOOL)refusesLayoutEditOf:(nullable NSString*)name;
- (void)setCollabReadOnlyObjects:(NSArray<NSString*>*)names NS_SWIFT_NAME(setCollabReadOnlyObjects(_:));
// A touch gesture is moving, resizing or rotating layout objects.
- (void)setLayoutGestureActive:(BOOL)active NS_SWIFT_NAME(setLayoutGestureActive(_:));
// Live layout collaboration: a client never writes the layout files, and the
// sequence settings stay frozen for every participant. Empty when allowed.
- (NSString*)layoutSaveRefusal;
- (NSString*)sequenceSettingsRefusal;

// YES iff at least one layout-property edit is staged in memory
// and not yet persisted. The Layout Editor uses this to gate a
// "Save" button + warn-on-close.
- (BOOL)hasUnsavedLayoutChanges;
// YES while controller (networks) edits are waiting to be saved.
- (BOOL)hasUnsavedControllerChanges;

// Drop the dirty-layout set without writing to disk. Used after
// Discard Changes — every undo restore re-marked the model dirty
// even though the in-memory state now matches what's on disk.
- (void)clearDirtyLayoutChanges;

// Phase J-2 — layout undo. Snapshot the named model's common-
// properties surface (centre, dimensions, rotation, locked,
// layoutGroup, controllerName) before making an edit; the most
// recent snapshot is restored by `undoLastLayoutChange`. Stack is
// capped at 100 steps inside the render context. Multiple
// pushes for the same model just stack — undo walks them one at
// a time. The drag handler pushes once at gesture-began, so a
// single drag is one undo entry.
- (void)pushLayoutUndoSnapshotForModel:(NSString*)modelName;

// Snapshot several models as ONE undo step, so a multi-selection
// operation reverts with a single undo. `includingSetPeers` also
// captures the position of every other member of each model's
// Model Set - pass YES for operations that drag Set peers along
// (body drag, align, distribute).
- (void)pushLayoutUndoSnapshotForModels:(NSArray<NSString*>*)modelNames
                      includingSetPeers:(BOOL)includingSetPeers
    NS_SWIFT_NAME(pushLayoutUndoSnapshot(forModels:includingSetPeers:));

// J-17 — push a view-object snapshot onto the same unified
// undo stack the model path uses. UndoLast dispatches by entry
// kind so one button reverts whatever the user did last.
- (void)pushLayoutUndoSnapshotForViewObject:(NSString*)objectName;

// J-17 — push a terrain VO's heightmap data onto the undo
// stack. Heightmap edits are destructive (each tap mutates
// PointData in place), so the tap handler calls this BEFORE
// applying the brush.
- (void)pushTerrainHeightmapUndoSnapshot:(NSString*)terrainName;

// Pop and restore the most recent undo entry. Returns YES if a
// snapshot was applied (model still exists, dirty marked); NO if
// the stack was empty or the model has since been removed.
- (BOOL)undoLastLayoutChange;

// Why the last undoLastLayoutChange did not apply, or nil.
- (nullable NSString*)layoutUndoMessage;

// YES iff there's at least one layout-undo snapshot pending.
- (BOOL)canUndoLayoutChange;

// Read-only snapshot of layout-editor display state. Keys:
//   "backgroundImage"        — NSString (FixFile-resolved, "" if none)
//   "backgroundBrightness"   — NSNumber (int 0..100)
//   "backgroundAlpha"        — NSNumber (int 0..100)
//   "scaleBackgroundImage"   — NSNumber (BOOL)
//   "display2DGrid"          — NSNumber (BOOL)
//   "display2DGridSpacing"   — NSNumber (long, world units)
//   "display2DBoundingBox"   — NSNumber (BOOL)
//   "display2DCenter0"       — NSNumber (BOOL)
//   "previewWidth"/"previewHeight" — NSNumber (int) virtual canvas size
//   "layoutMode3D"           — NSNumber (BOOL)
- (NSDictionary<NSString*, id>*)layoutDisplayState;

// Effect editing
- (BOOL)addEffectToRow:(int)rowIndex
                  name:(NSString*)effectName
               startMS:(int)startMS
                 endMS:(int)endMS;
- (BOOL)deleteEffectInRow:(int)rowIndex atIndex:(int)effectIndex;
- (BOOL)moveEffectInRow:(int)rowIndex
                atIndex:(int)effectIndex
              toStartMS:(int)newStartMS
                toEndMS:(int)newEndMS;
- (NSArray<NSString*>*)availableEffectNames;

// An effect's id, which survives edits that move it to another index (0: none).
- (uint64_t)effectUidForRow:(int)rowIndex atIndex:(int)effectIndex NS_SWIFT_NAME(effectUid(forRow:at:));
// Where the effect with that id is now, as @[row, index], or nil when it is gone.
- (nullable NSArray<NSNumber*>*)locationOfEffectUid:(uint64_t)uid NS_SWIFT_NAME(location(ofEffectUid:));
// The same for a whole selection. `places` holds @[uid, row, index, nest depth]
// of each effect as it was; the answer holds @[row, index] for each, in the same
// order, with -1 for an effect that is gone or not shown.
- (NSArray<NSArray<NSNumber*>*>*)locationsOfEffects:(NSArray<NSArray<NSNumber*>*>*)places NS_SWIFT_NAME(locations(ofEffects:));
// For undo steps, which outlive the rows: @[element id, layer id] of the layer a
// row edits, and the row of that layer now. A layer that no row shows gets a
// number beyond all rows, which the calls that edit an effect accept as a row.
// -1 when the layer is gone.
- (nullable NSArray<NSNumber*>*)layerIdsForRow:(int)rowIndex NS_SWIFT_NAME(layerIds(forRow:));
- (int)rowOfLayer:(uint64_t)layer element:(uint64_t)element was:(int)rowIndex NS_SWIFT_NAME(row(ofLayer:element:was:));
// Index of the effect in the layer of that row, -1 when it is not there.
- (int)indexOfEffectUid:(uint64_t)uid inRow:(int)rowIndex NS_SWIFT_NAME(index(ofEffectUid:inRow:));
// @[start, end] in ms, nil when there is no such effect.
- (nullable NSArray<NSNumber*>*)effectTimesForRow:(int)rowIndex atIndex:(int)effectIndex NS_SWIFT_NAME(effectTimes(forRow:at:));

// Effect settings for selected effect
- (NSDictionary<NSString*, NSString*>*)effectSettingsForRow:(int)rowIndex atIndex:(int)effectIndex;
- (NSDictionary<NSString*, NSString*>*)effectPaletteForRow:(int)rowIndex atIndex:(int)effectIndex;

// Effect metadata — returns JSON string as loaded from resources/effectmetadata/<Name>.json
// Empty string if no metadata is available for the effect.
- (NSString*)metadataJsonForEffectNamed:(NSString*)effectName;

// Shader dynamic properties — parses the .fs file at `shaderPath` and
// returns a JSON-encoded array of property entries that drop into
// `EffectPropertyView` using the same schema as static metadata. Empty
// string if the file isn't a parseable shader or the path is empty.
- (NSString*)shaderDynamicPropertiesJsonForPath:(NSString*)shaderPath;

// Shared metadata — returns JSON string for Buffer/Color/Timing shared panels.
// name must be one of "Buffer", "Color", "Timing".
- (NSString*)sharedMetadataJsonNamed:(NSString*)name;

// Read a single effect setting value by key.
// Keys with C_ prefix come from palette map; everything else from settings map.
- (NSString*)effectSettingValueForKey:(NSString*)key
                                inRow:(int)rowIndex
                              atIndex:(int)effectIndex;

// Write a single effect setting value. Returns YES if the value changed.
// Does NOT trigger a re-render — caller should invoke renderEffectForRow after
// batching setting changes.
- (BOOL)setEffectSettingValue:(NSString*)value
                       forKey:(NSString*)key
                        inRow:(int)rowIndex
                      atIndex:(int)effectIndex;

// Remove a setting from the effect (used for properties with
// suppressIfDefault=true when the new value equals the default, so the
// settings map doesn't persist a redundant default). Returns YES if the
// key was present and was removed.
- (BOOL)removeEffectSettingForKey:(NSString*)key
                            inRow:(int)rowIndex
                          atIndex:(int)effectIndex;

// Fade in/out (seconds, stored as T_TEXTCTRL_Fadein / T_TEXTCTRL_Fadeout).
- (float)effectFadeInSecondsForRow:(int)rowIndex atIndex:(int)effectIndex;
- (float)effectFadeOutSecondsForRow:(int)rowIndex atIndex:(int)effectIndex;
- (BOOL)setEffectFadeInSeconds:(float)seconds
                          forRow:(int)rowIndex
                         atIndex:(int)effectIndex;
- (BOOL)setEffectFadeOutSeconds:(float)seconds
                           forRow:(int)rowIndex
                          atIndex:(int)effectIndex;

// Resize one edge of an effect. edge: 0 = left/start, 1 = right/end.
// Clamps to neighbors; returns NO if clamp would invert the range.
- (BOOL)resizeEffectEdgeInRow:(int)rowIndex
                       atIndex:(int)effectIndex
                          edge:(int)edge
                        toMS:(int)newMS;

// Lock / render-disable state.
- (BOOL)effectIsLockedInRow:(int)rowIndex atIndex:(int)effectIndex;
- (void)setEffectLocked:(BOOL)locked inRow:(int)rowIndex atIndex:(int)effectIndex;
- (BOOL)effectIsRenderDisabledInRow:(int)rowIndex atIndex:(int)effectIndex;
- (void)setEffectRenderDisabled:(BOOL)disabled inRow:(int)rowIndex atIndex:(int)effectIndex;

// Is this effect linked to an Effect Symbol? Editing it rewrites the symbol
// and every other effect linked to it (`Effect::IncrementChangeCount`), so the
// grid marks it — the desktop draws a corner triangle for the same reason
// (`EffectsGrid.cpp`). Read-only; the iPad has no link/unlink UI yet.
- (BOOL)effectIsLinkedToSymbolInRow:(int)rowIndex atIndex:(int)effectIndex;

// Effect Symbols — reusable effect definitions stored in the `.xsq`
// (`src-core/render/EffectSymbolManager`, shared with desktop). Editing any
// linked effect rewrites the symbol and every sibling; these are the
// management ops desktop exposes on the grid context menu + Tools menu.
//
// `effectSymbols` returns one dictionary per symbol: `id`, `name`,
// `effectType`, `linkedCount` (NSNumber). Sorted by name.
- (NSArray<NSDictionary*>*)effectSymbols;
// Empty string when the effect isn't linked. Used to restore a link on undo.
- (NSString*)linkedSymbolIdInRow:(int)rowIndex atIndex:(int)effectIndex;
// Create a symbol from an effect and link that effect to it. Returns the new
// symbol's id, or nil when the name is empty or already taken (desktop rejects
// both). The effect's own settings become the symbol's definition.
- (nullable NSString*)createSymbolNamed:(NSString*)name
                          fromEffectInRow:(int)rowIndex
                                  atIndex:(int)effectIndex;
// Link / unlink one effect. Linking overwrites the effect's type, settings and
// palette from the symbol (that is what `Effect::LinkToSymbol` does), so the
// caller must capture them first if it wants undo.
- (BOOL)linkEffectInRow:(int)rowIndex atIndex:(int)effectIndex toSymbolId:(NSString*)symbolId;
- (BOOL)unlinkEffectFromSymbolInRow:(int)rowIndex atIndex:(int)effectIndex;
// Put an effect back to a captured state. Linking can change an effect's type
// as well as its settings, so undo needs to restore all of it plus the link.
// Pass an empty `symbolId` to restore it unlinked. Unlinks before writing the
// settings so the restore can't propagate back into the symbol and clobber
// every sibling, then re-links last.
- (BOOL)restoreEffectInRow:(int)rowIndex
                   atIndex:(int)effectIndex
                      type:(NSString*)effectType
                  settings:(NSString*)settings
                   palette:(NSString*)palette
                  symbolId:(NSString*)symbolId;
- (BOOL)renameSymbolId:(NSString*)symbolId toName:(NSString*)newName;
// Deleting a symbol unlinks every effect that used it; the effects keep the
// settings they currently have.
- (BOOL)deleteSymbolId:(NSString*)symbolId;
// Desktop Tools ▸ "Convert All Symbols to Effects" — unlink everything and drop
// the symbol table, for sharing with older xLights. Returns
// `{converted: N, symbols: M}` counting what it did.
- (NSDictionary*)convertAllSymbolsToEffects;

// Copy: returns full settings string (xLights legacy format) and the effect's
// palette as a separate string. Empty strings on failure.
- (NSString*)effectSettingsStringForRow:(int)rowIndex atIndex:(int)effectIndex;
- (NSString*)effectPaletteStringForRow:(int)rowIndex atIndex:(int)effectIndex;
- (NSString*)effectNameForRow:(int)rowIndex atIndex:(int)effectIndex;
// Create Timing: the marks the effect asks for in place of one its own
// length (an SFX effect's cues), as start, end, start, end... in ms. Empty
// for every other effect.
- (NSArray<NSNumber*>*)timingCuesForRow:(int)rowIndex atIndex:(int)effectIndex NS_SWIFT_NAME(timingCues(forRow:at:));

// #5064 / Copy Effects incl SubModels — gather every effect on the
// model that owns `rowIndex`: the model's own layers followed by
// every submodel's layers, regardless of whether those rows are
// currently expanded/visible (mirrors desktop
// `EffectsGrid::CopyModelEffects(.., incSubModels=true)`). Each
// element is a dict with keys: name, settings, palette (NSString),
// rowOffset, startMS, endMS (NSNumber). `rowOffset` is the layer's
// 0-based position in the model→submodel layer walk. Returns an
// empty array if the row isn't model-backed or has no effects.
- (NSArray<NSDictionary*>*)copyModelInclSubmodelsAtRow:(int)rowIndex;

// Find Possible Source Effects (EffectsGrid.cpp:476). For a node /
// strand row, resolve the channel range the node occupies and return
// every model-/strand-/submodel-level effect active at `ms` that
// renders onto that channel range — i.e. the candidate sources that
// produced this node's data. Each result is a dict with keys:
// label (NSString, "<model> · <layer> · <effect>"), startMS, endMS
// (NSNumber), and visibleRow / effectIndex (NSNumber, -1 when the
// owning row isn't currently visible) so the UI can jump+select.
// Returns an empty array when the row isn't a node/strand row or
// the channel can't be resolved.
- (NSArray<NSDictionary*>*)findSourceEffectsForRow:(int)rowIndex atMS:(int)ms;

// Palette menu "Update Palette" / "Update Only Colors": push the source
// effect's C_BUTTON_PaletteN (and, unless keepCheckboxes, its
// C_CHECKBOX_PaletteN) onto the target via Effect::SetColourOnlyPalette,
// the same core call desktop's UpdateEffectPalette makes. Sparkles,
// brightness and the other colour-panel settings on the target are kept.
// Returns YES if the target's palette changed.
- (BOOL)applyColourOnlyPaletteFromRow:(int)srcRow
                              atIndex:(int)srcIndex
                                toRow:(int)rowIndex
                              atIndex:(int)effectIndex
                       keepCheckboxes:(BOOL)keepCheckboxes
    NS_SWIFT_NAME(applyColourOnlyPalette(fromRow:at:toRow:at:keepCheckboxes:));

// Replace an effect's whole palette map from a GetPaletteAsString-style
// string (an empty string clears it). Undo partner for the above.
- (BOOL)setEffectPaletteString:(NSString*)palette
                         inRow:(int)rowIndex
                       atIndex:(int)effectIndex
    NS_SWIFT_NAME(setEffectPaletteString(_:inRow:at:));

// B15: replace an effect's settings + palette wholesale. Used by
// Randomize / Reset bulk ops and (future) preset-apply. Empty
// palette string skips palette replacement.
- (BOOL)replaceEffectSettings:(NSString*)settings
                      palette:(NSString*)palette
                        inRow:(int)rowIndex
                      atIndex:(int)effectIndex
    NS_SWIFT_NAME(replaceEffectSettings(_:palette:inRow:atIndex:));

// B20: free-text description for an effect, stored in the
// `X_Effect_Description` settings key. The X_ prefix means
// `SetSettings(… keepxsettings=true)` preserves it across
// Randomise / Reset / preset-apply. Empty string clears the
// entry. Caller should call `renderEffectForRow` afterward if the
// effect is visible.
- (NSString*)effectDescriptionForRow:(int)rowIndex atIndex:(int)effectIndex
    NS_SWIFT_NAME(effectDescription(forRow:atIndex:));
- (BOOL)setEffectDescription:(NSString*)description
                        forRow:(int)rowIndex
                       atIndex:(int)effectIndex
    NS_SWIFT_NAME(setEffectDescription(_:forRow:atIndex:));

// ===== Jukebox (desktop: JukeboxPanel / LinkJukeboxButtonDialog) =====
// Button data is sequence-owned (SequenceFile::GetJukeboxButtons) and
// round-trips through the <Jukebox> node in the .xsq on both platforms.

// Every configured button as a dictionary: number(int), type("DESCRIPTION"
// or "MLT"), description, tooltip, element, layer(int, 1-based as stored),
// time(int ms), loop(bool). Unconfigured buttons are absent.
- (NSArray<NSDictionary*>*)jukeboxButtons;
// Upsert one button. type is "DESCRIPTION" or "MLT"; layer is 1-based
// (the stored form; lookups subtract 1, as desktop does).
- (BOOL)setJukeboxButton:(int)number
                    type:(NSString*)type
             description:(NSString*)description
                 element:(NSString*)element
                   layer:(int)layer
                    time:(int)time
                 tooltip:(NSString*)tooltip
                    loop:(BOOL)loop
    NS_SWIFT_NAME(setJukeboxButton(_:type:description:element:layer:time:tooltip:loop:));
- (BOOL)clearJukeboxButton:(int)number NS_SWIFT_NAME(clearJukeboxButton(_:));

// Link-dialog choice sources (core SequenceElements, shared with desktop).
- (NSArray<NSString*>*)jukeboxEffectDescriptions;
- (NSArray<NSString*>*)jukeboxElementNamesWithEffects;
// 1-based layer numbers that have effects on the element.
- (NSArray<NSNumber*>*)jukeboxLayersWithEffectsForElement:(NSString*)element
    NS_SWIFT_NAME(jukeboxLayersWithEffects(forElement:));
// Start times (ms) of the effects on a 1-based layer of the element.
- (NSArray<NSNumber*>*)jukeboxEffectStartTimesForElement:(NSString*)element
                                                   layer:(int)oneBasedLayer
    NS_SWIFT_NAME(jukeboxEffectStartTimes(forElement:layer:));

// Resolve a configured button to its effect (desktop's
// ButtonControl::SelectEffect lookup, selection side-effect included so
// the found effect highlights). Returns nil when the button is
// unconfigured or no longer matches; else: element, name, layer(int,
// 0-based), startMS(int), endMS(int), loop(bool).
- (nullable NSDictionary*)jukeboxResolveButton:(int)number
    NS_SWIFT_NAME(jukeboxResolveButton(_:));

// Paste / scripted add: insert a new effect with settings+palette pre-populated.
// Returns the index of the new effect, or -1 on failure. `uid` is 0, or for
// an effect put back by undo / redo the id it had (-effectUidForRow:atIndex:),
// so the core undo steps that name it still find it.
- (int)addEffectToRow:(int)rowIndex
                 name:(NSString*)effectName
             settings:(NSString*)settings
              palette:(NSString*)palette
              startMS:(int)startMS
                endMS:(int)endMS
                  uid:(uint64_t)uid;

// Kick off a background re-render for the range of a single effect's model.
- (void)renderEffectForRow:(int)rowIndex atIndex:(int)effectIndex;

// Re-render an arbitrary time range on a row's model (used after delete so
// the cleared output is refreshed).
- (void)renderRangeForRow:(int)rowIndex
                  startMS:(int)startMS
                    endMS:(int)endMS
                    clear:(BOOL)clear;

// Controller output
- (BOOL)startOutput;
- (void)stopOutput;
- (BOOL)isOutputting;
// Send an all-channels-zero frame so the lights don't hold the last
// rendered frame. No-op when output isn't running.
- (void)blankOutputs;
- (void)outputFrame:(int)frameMS;
- (NSInteger)outputCount;

// Light test (desktop's Tools > Test). Lazily created and owned by the
// document so the channel selection survives sheet dismissal. Runs the
// shared core engine against the show's controllers.
@property (nonatomic, readonly) XLLightTest* lightTest;

// Rendering
// YES if a render pass was actually registered with the engine. NO means the
// pass was skipped (models being rebuilt by a base-show merge or a show-folder
// load, the previous render would not drain, or no valid sequence data) and
// nothing was rendered — the render-done flag will read YES immediately, so
// callers must not treat that as completion or write the buffer out.
- (BOOL)renderAll;
/// Call on the main thread before `renderAll` on another one, once no earlier
/// `renderAll` is still running. NO means `renderAll` would skip the pass too.
- (BOOL)prepareGroupsForRender;
// Bytes of free storage the open sequence needs to render, and what there was,
// when the last attempt found too little; 0 otherwise.
- (uint64_t)renderStorageNeeded;
- (uint64_t)renderStorageAvailable;
- (BOOL)isRenderDone;

// YES if the most recent render had at least one job aborted before
// completion (a cancel, an edit, a critical memory signal, or a memory
// warning while over the hard limit — see HandleMemoryWarning). Counter
// resets at every render start, so this
// reflects only the latest pass. Callers about to persist
// `SequenceData` (fseq write, batch render) should consult it: an
// aborted render leaves the data buffer partly stale.
- (BOOL)wasRenderAborted;

// YES while a house preview video export is reading the rendered frames.
- (BOOL)isExportInProgress;

// Coarse render-progress fraction (0..1) for the in-flight render of the
// currently-loaded sequence. Aggregates per-row job frame counters against
// the sequence's frame range. Returns 1.0 when no render is active.
// Drain the render-dependency set: kick off a render for every model
// core has flagged as depending on something that changed (a timing
// track, another model's output). Returns how many were started; 0 is
// the common case. Cheap enough to call from a periodic poll — that's
// what desktop does on its output tick.
- (int)renderDependentModels;

- (float)renderProgressFraction;

// Per-model render progress — one entry per in-flight render job,
// `{model: NSString, percent: NSNumber 0-100, status: NSString}`. The
// data behind desktop's RenderProgressDialog. Empty when no render is
// running. Building each status string walks live effect state, so poll
// this only while the per-model list is actually on screen (desktop
// gates the same work on its dialog being shown).
- (NSArray<NSDictionary*>*)renderJobProgress;
// Signal all in-flight render jobs to abort and block until they've
// completed (or `timeoutSeconds` elapses). Returns YES if the render
// is fully quiesced by the time the call returns. Call on shutdown /
// sequence-close paths before tearing down `SequenceElements` et al —
// the render workers hold pointers into those structures and would
// crash otherwise.
- (BOOL)abortRenderAndWait:(NSTimeInterval)timeoutSeconds;

// Memory pressure
- (BOOL)handleMemoryWarning; // YES when it stopped the render
- (void)handleMemoryCritical;
+ (int64_t)availableMemoryMB;

// House preview pixel data at a given time
// Returns NSData containing packed float x, y and uint8 r, g, b per pixel
- (int)pixelCountAtMS:(int)frameMS;
- (nullable NSData*)pixelDataAtMS:(int)frameMS;

// Audio playback
- (BOOL)hasAudio;
- (void)audioPlay;
- (void)audioPause;
- (void)audioStop;
- (void)audioSeekToMS:(long)positionMS;

// B40: play a short audio window (`lengthMS` ms starting at
// `positionMS`) without disturbing the main play/pause state. Used
// to give an audible cue while the user drags the playhead. Safe
// to call rapidly — AudioManager::Play(pos, len) handles overlapping
// requests by re-seeking. No-op when audio isn't loaded. Don't call it
// during playback. The track counts as playing afterwards, so pause it
// before a seek or the seek plays on from there.
- (void)audioPlaySegmentFromMS:(long)positionMS lengthMS:(long)lengthMS
    NS_SWIFT_NAME(audioPlaySegment(fromMS:lengthMS:));
- (long)audioTellMS;
// Length of the track being played, which can be shorter than the sequence.
- (long)audioLengthMS;
- (int)audioPlayingState;  // 0=PLAYING, 1=PAUSED, 2=STOPPED
- (void)setAudioVolume:(int)volume;
- (int)audioVolume;

// F-4 playback speed. Mirrors desktop's 8 discrete speed options
// (0.25x / 0.5x / 0.75x / 1.0x / 1.5x / 2x / 3x / 4x) routed
// through `AudioManager::SetPlaybackRate`. On iOS this drives the
// AVAudioEngine time-pitch unit so audio stays audible at off-1x
// speeds without a pitch shift. No-audio sequences scale their
// timer tick in Swift instead — this call is a no-op there.
- (void)setAudioPlaybackRate:(float)rate;

// Waveform data — returns downsampled peaks for display
// Returns per-bucket float triples `{min, max, rms}` for the given
// time range. `peaks[i*3+0]` = bucket min (<=0), `peaks[i*3+1]` = max
// (>=0), `peaks[i*3+2]` = RMS (>=0, used by A10 RMS overlay).
- (nullable NSData*)waveformDataFromMS:(long)startMS
                         toMS:(long)endMS
                   numSamples:(int)numSamples;

// B41: same as above, with a filter type parameter matching
// `AUDIOSAMPLETYPE` (0=RAW, 1=BASS, 2=TREBLE, 3=ALTO, 4=NONVOCALS).
// A9.1 extends the id space with 5=CUSTOM — a parametric band filter
// whose MIDI-note range is taken from `lowNote` / `highNote` (see the
// `lowNote:highNote:` overload). If `GetFilteredAudioData` returns
// null (unfiltered source), the method falls back to the raw waveform
// rather than returning an empty buffer.
- (nullable NSData*)waveformDataFromMS:(long)startMS
                         toMS:(long)endMS
                   numSamples:(int)numSamples
                   filterType:(int)filterType
    NS_SWIFT_NAME(waveformData(fromMS:toMS:numSamples:filterType:));

// A9.1 parametric-band variant. `lowNote` / `highNote` are MIDI note
// numbers (0–127) and are only consulted for filterType=5 (CUSTOM);
// other filter types use their hardcoded ranges. Callers that don't
// need the custom band should use the 4-argument overload.
- (nullable NSData*)waveformDataFromMS:(long)startMS
                         toMS:(long)endMS
                   numSamples:(int)numSamples
                   filterType:(int)filterType
                      lowNote:(int)lowNote
                     highNote:(int)highNote
    NS_SWIFT_NAME(waveformData(fromMS:toMS:numSamples:filterType:lowNote:highNote:));

// B43: alternate audio tracks (vocal stems, etc.). Used to switch
// the *waveform* view between the main sequence audio and any of
// the alt tracks declared in the .xsq. Playback always uses the
// main track. -1 = main, 0..altTrackCount-1 = alt index.
- (NSInteger)altTrackCount;
- (NSString*)altTrackDisplayNameAtIndex:(NSInteger)index
    NS_SWIFT_NAME(altTrackDisplayName(at:));
- (NSInteger)activeWaveformTrack;
- (void)setActiveWaveformTrack:(NSInteger)index;

// Phase E follow-up — alt-track CRUD for the Sequence Settings
// Audio Tracks tab. `addAltTrack:` / `setAltTrackPath:` route the
// path through `SequenceFile::AddAltTrack` /
// `SequenceFile::SetAltTrackPath` which use the show folder as the
// FixFile root. `altTrackPath:` returns the resolved absolute path
// (empty when unresolved); `altTrackShortname:` returns the user
// label (may be empty — display fallback is "Track N"). All
// mutators mark the sequence dirty.
- (NSString*)altTrackPathAtIndex:(NSInteger)index
    NS_SWIFT_NAME(altTrackPath(at:));
- (NSString*)altTrackShortnameAtIndex:(NSInteger)index
    NS_SWIFT_NAME(altTrackShortname(at:));
- (BOOL)addAltTrackAtPath:(NSString*)path shortname:(NSString*)shortname
    NS_SWIFT_NAME(addAltTrack(atPath:shortname:));
- (BOOL)removeAltTrackAtIndex:(NSInteger)index
    NS_SWIFT_NAME(removeAltTrack(at:));
- (BOOL)setAltTrackPathAtIndex:(NSInteger)index path:(NSString*)path
    NS_SWIFT_NAME(setAltTrackPath(at:path:));
- (BOOL)setAltTrackShortnameAtIndex:(NSInteger)index shortname:(NSString*)shortname
    NS_SWIFT_NAME(setAltTrackShortname(at:shortname:));

// A2 onset detection. Runs the spectral-flux detector over the full
// audio track, returning onset positions in milliseconds (ascending).
// `sensitivity` is the adaptive-threshold multiplier: higher = fewer
// onsets. Blocks until audio is loaded — expect a few hundred ms for
// typical 3–4 minute tracks on modern iPad hardware.
- (NSArray<NSNumber*>*)detectOnsetsWithSensitivity:(float)sensitivity
    NS_SWIFT_NAME(detectOnsets(sensitivity:));

// A7 sound classification. Runs Apple's SNClassifySoundRequest over
// the entire audio track and returns the top-N sound classes with
// per-second confidence curves. Keys of the returned dictionary are
// class names ("music.drums", "music.vocals", …); values are
// `[NSNumber]` floats in [0, 1], one per `timeStepSeconds` (also
// reported). Blocks — typical 3–4 minute tracks take a few seconds
// on Apple Silicon.
- (nullable NSDictionary*)classifySound
    NS_SWIFT_NAME(classifySound());
// Time-step (seconds) for the last `classifySound` call. Set by the
// call above; 0 if classification has never been run on this track.
@property(nonatomic, readonly) float lastClassificationTimeStep;

// A4 tempo detection. Runs autocorrelation on the onset envelope
// to find the most likely period, then phase-locks a Dirac comb to
// produce beat positions. Returns a dictionary with:
//   "bpm"        — NSNumber(float)    — detected BPM, 0 on failure
//   "confidence" — NSNumber(float)    — 0..1 heuristic confidence
//   "beats"      — NSArray<NSNumber*> — ascending ms beat positions
// Blocks; a 3–4 minute track finishes in well under a second.
- (NSDictionary*)detectTempo
    NS_SWIFT_NAME(detectTempo());

// A5 pitch contour. Per-frame fundamental-frequency estimate from
// FFT-based autocorrelation. Returns a flat Float array laid out as
// (timeMS, frequency, confidence) triples (3 entries per sample).
// Unvoiced frames have frequency=0 but still carry a confidence.
- (nullable NSData*)detectPitchContour
    NS_SWIFT_NAME(detectPitchContour());

// Route the currently-picked waveform filter into the audio engine
// so playback follows the display. `filterType` matches the int
// convention of `waveformData(...)` (0 RAW, 1 BASS, …, 5 CUSTOM,
// 6 LUFS, 7 VOCALS, 8..11 STEM_*). `lowNote` / `highNote` are the
// MIDI bounds for CUSTOM; ignored otherwise. Internally dispatches
// through `AudioManager::SwitchTo` which blocks on audio load +
// filter build, so callers should prefer a background queue (e.g.
// `Task.detached`) rather than the main actor. No-op when no audio
// is loaded.
- (void)applyPlaybackFilterType:(int)filterType
                          lowNote:(int)lowNote
                         highNote:(int)highNote
    NS_SWIFT_NAME(applyPlaybackFilter(type:lowNote:highNote:));

// A9 chord + key detection via chromagram + 24 major/minor templates
// and Krumhansl–Schmuckler. Returns:
//   "key"    — NSString (e.g. "C major", "A minor"; empty on failure)
//   "chords" — NSArray<NSDictionary*> with {startMS, endMS, name}
- (NSDictionary*)detectChords
    NS_SWIFT_NAME(detectChords());

// A6 spectrogram computation. Runs the STFT once and retains the
// magnitude buffer on the bridge; returns YES on success. Subsequent
// `spectrogramBGRAForRangeMS:...` calls resample the cached buffer
// into viewport-sized BGRA images without recomputing the FFT.
- (BOOL)ensureSpectrogramComputed
    NS_SWIFT_NAME(ensureSpectrogramComputed());

// A8 stem separation (macOS 12+ / iOS 15+ only — ML model uses
// Float16 multi-arrays). All four methods no-op on older OS.

// Roots (show folder + configured media folders) where the model
// could be installed, in preference order. UI uses this to present
// a picker.
- (NSArray<NSString*>*)stemModelCandidateRoots
    NS_SWIFT_NAME(stemModelCandidateRoots());

// Scans candidate roots for an already-installed
// `HTDemucs_SourceSeparation_F32.mlpackage` (including nested-from-
// zip layouts which get lifted to the canonical path). Returns the
// absolute path, or nil if not present.
- (nullable NSString*)findInstalledStemModelPath
    NS_SWIFT_NAME(findInstalledStemModelPath());

// First-run installer. Downloads the model zip to
// `<root>/ai-models/`, unzips, lifts the nested `.mlpackage` up to
// the canonical location. `progress` fires on the main queue with
// 0..100. `completion` fires on the main queue with the final model
// path (nil on failure / cancel).
- (void)installStemModelToRoot:(NSString*)root
                        progress:(void(^)(int pct))progress
                      completion:(void(^)(NSString* _Nullable installedPath))completion
    NS_SWIFT_NAME(installStemModel(toRoot:progress:completion:));

// Asynchronous stem separation. Dispatches CoreML inference to a
// background queue (required — CoreML warns if called on main) and
// invokes `progress` / `completion` on the main queue. On success
// the result is stashed on the underlying AudioManager via
// `SetStemData` so subsequent `waveformData(...filterType:8..11)`
// queries serve the stems.
- (void)runStemSeparationAtPath:(NSString*)modelPath
                        progress:(void(^)(int pct))progress
                      completion:(void(^)(BOOL ok))completion
    NS_SWIFT_NAME(runStemSeparation(atPath:progress:completion:));

// Renders the cached spectrogram at [startMS, endMS] into an
// `outWidth × outHeight` BGRA buffer (length = w*h*4). Returns nil
// if the spectrogram hasn't been computed yet.
- (nullable NSData*)spectrogramBGRAForRangeMS:(long)startMS
                                toMS:(long)endMS
                               width:(int)outWidth
                              height:(int)outHeight
    NS_SWIFT_NAME(spectrogramBGRA(fromMS:toMS:width:height:));

// Effect-background batch append. Mirrors desktop's
// `EffectsGrid::DrawEffectBackground` helper — resolves the
// RenderableEffect + color mask, then calls
// `RenderableEffect::DrawEffectBackground` with the bridge's current
// effect-background accumulator. Caller must have wrapped the visible-
// effects loop in `-beginEffectBackgroundBatch` / `-flushEffectBackgroundBatch`
// on the bridge. Coordinates are in logical pixel space, top-left
// origin (matches the grid's coord system — desktop uses bottom-left
// but the accumulator just stores the numbers, so we stay consistent
// with the grid's other calls).
//
// Returns the draw-icon hint desktop uses:
//   0 — effect drew a full background, skip the icon
//   1 — show the normal-size icon
//   2 — show a smaller icon (leaves room for partial background)
// Bridge is declared `id` in the header so this file doesn't have to
// import `XLGridMetalBridge.h`; the .mm casts it back.
- (int)appendEffectBackgroundForRow:(int)rowIndex
                            atIndex:(int)effectIndex
                                 x1:(float)x1
                                 y1:(float)y1
                                 x2:(float)x2
                                 y2:(float)y2
                             bridge:(id)bridge
                          drawRamps:(BOOL)drawRamps;

// Media picker — sequence-wide enumeration + thumbnails.
// `mediaPathsInSequence` returns every media file referenced by effects
// in the currently-open sequence as a list of
// @{@"path": NSString, @"type": NSString (image|svg|shader|text|binary|video)}
// dictionaries. Backed by `SequenceMedia::GetAllMediaPaths()`, which
// walks the media cache — iPad renders once on sequence open, so every
// referenced file has landed there by the time the user opens a picker.
- (NSArray<NSDictionary<NSString*, NSString*>*>*)mediaPathsInSequence;

// Richer sequence-wide media inventory (G28 — C5). Every entry in
// the sequence's media cache with status flags + metadata the media
// manager view surfaces:
//
//   path         — the stored path (key used by settings maps)
//   type         — image|svg|shader|text|binary|video
//   resolvedPath — FixFile-resolved absolute path (empty if
//                  unresolvable)
//   isEmbedded   — NSNumber BOOL: data lives in the .xsq
//   isBroken     — NSNumber BOOL: not embedded AND resolved file
//                  doesn't exist on disk
//   widthPx      — NSNumber int, images only (0 otherwise)
//   heightPx     — NSNumber int, images only
//   frameCount   — NSNumber int, animated images / video (0 for
//                  single-frame / unknown)
//
// Missing entries (isBroken=YES) drive the E-4 open-time
// relocation sheet; the full list drives the media manager.
- (NSArray<NSDictionary<NSString*, id>*>*)mediaInventoryInSequence;

// Embed / extract for sequence-wide media management (G29 — C5).
// Embedding copies the file's binary content into the in-memory
// `MediaCacheEntry` so the next `saveSequence` writes base64 into
// the `.xsq`. Extracting writes the embedded data to disk at the
// entry's resolved path and flips the entry back to external.
// Videos and (on desktop) large binary files aren't embeddable —
// `IsEmbeddable()` on the base class gates both calls.
//
// Bumps the sequence dirty count so the toolbar Save affordance
// lights up. Returns YES if the operation actually changed the
// entry's embedded state.
- (BOOL)embedMediaAtPath:(NSString*)path;
- (BOOL)extractMediaAtPath:(NSString*)path;

// Embed an image straight into the sequence from a file on disk,
// keyed by `name` rather than by the source path — the AI image
// generator's path, matching desktop's
// `SequenceMedia::AddEmbeddedImage("AIImages/…")`. The source file is
// only read, never referenced afterwards, so the caller can stage to a
// temp file and delete it. Returns NO if the key was already cached or
// the bytes couldn't be read.
// Effect a dropped media file should become — "Video", "Pictures",
// "Glediator", "Shader", or "" when the file isn't usable as an effect.
// Uses the same core predicates the desktop grid's file drop uses, so
// both platforms accept exactly the same set.
+ (NSString*)effectNameForDroppedFile:(NSString*)path
    NS_SWIFT_NAME(effectNameForDroppedFile(_:));

- (BOOL)embedImageFromFile:(NSString*)sourcePath asName:(NSString*)name
    NS_SWIFT_NAME(embedImage(fromFile:asName:));

// Embed / extract every embeddable cache entry. `typeFilter` nil
// or empty operates on all types; specifying "image" / "svg" /
// "shader" / "text" / "binary" scopes to that type (match the
// strings returned by `mediaInventoryInSequence`). Videos are
// never touched — they're un-embeddable. Returns the count that
// actually changed state.
- (int)embedAllMediaOfType:(NSString*)typeFilter;
- (int)extractAllMediaOfType:(NSString*)typeFilter;

// Replace a missing / broken media file with a fresh pick from
// disk (E-4 — relocate). Copies the source file into the show
// folder at a path derived from the stored path's type + the
// picked file's basename, then either re-reads the cache entry
// in place (when the target path matches the stored path) or
// performs a full rename-with-reference-update (when the target
// path differs — typical when the stored path was an absolute
// cross-machine path).
//
// `sourcePath` must be an on-disk absolute path the caller has
// already obtained security-scoped access to. Returns the
// target show-relative path on success, nil on failure.
- (nullable NSString*)replaceMissingMediaAtPath:(NSString*)storedPath
                                  fromSourcePath:(NSString*)sourcePath;

// Rename a cache entry (G30 — C5). Works for both embedded
// entries (cache-key swap only) and external files (also moves
// the file on disk so the stored path resolves at the new
// location). For embedded entries the disk move is skipped.
// Walks every effect's settings + palette maps and rewrites
// values equal to `oldPath` to point at `newPath` so no effect
// ends up stranded.
//
// Fails if `newPath` already exists on disk (external) or in
// the media cache (either), if the on-disk rename fails, or if
// the old path isn't cached. Returns YES on success.
- (BOOL)renameMediaFromPath:(NSString*)oldPath
                      toPath:(NSString*)newPath;

// Remove cached media entries that aren't referenced by any
// effect in the sequence (G31 — C5). The set of "referenced"
// paths is computed by walking every effect's settings +
// palette map, so we don't have to wait for a full re-render
// the way `MarkAllUnused` + `RemoveUnusedMedia` would. Returns
// the count removed. Dirties the sequence when anything was
// removed.
- (int)removeUnusedMedia;
// MED-5: forget a single media entry by its stored path/value (even if still
// referenced — user re-sources or re-imports). Dirties the sequence.
- (BOOL)removeMediaAtPath:(NSString*)path NS_SWIFT_NAME(removeMedia(atPath:));

// Add a media file to the sequence inventory (MED-6 — parity with
// desktop ManageMediaPanel's "Add"). `storedPath` is the path the
// file already lives at after the caller has relocated it under the
// show / media folder (relative for show-folder files, absolute for
// media-folder files — the same convention the relocation prompt
// uses). The bridge derives the MediaType from the extension and
// force-inserts a fresh cache entry so the file shows up in the
// media manager even before any effect references it. Returns YES if
// a new entry was registered, NO on bad input or duplicate.
- (BOOL)addMediaAtPath:(NSString*)storedPath
    NS_SWIFT_NAME(addMedia(atPath:));

// Reload one / all non-embedded cache entries from disk (MED-7 —
// parity with desktop's internal ReloadMedia). Purges the cached
// pixels / frames / resolved-path for the entry so the next render
// re-reads the current file on disk — used after the user edits a
// referenced image / video externally. Embedded entries are skipped
// (their bytes live in the .xsq). `reloadAllMedia` returns the count
// reloaded.
- (BOOL)reloadMediaAtPath:(NSString*)path
    NS_SWIFT_NAME(reloadMedia(atPath:));
// Re-read an embedded text / SVG / shader / binary entry from its file on
// disk and keep it embedded. NO when the file can't be read.
- (BOOL)reembedMediaAtPath:(NSString*)path
    NS_SWIFT_NAME(reembedMedia(atPath:));
- (int)reloadAllMedia;

// Cleanup File Locations (CLN-1 — parity with desktop
// xLightsFrame::OnMenuItem_CleanupFileLocationsSelected). Sweeps
// every referenced external media file that lives OUTSIDE the show /
// media folders into the show folder (type-canonical subdirectory,
// `_N` suffix on collision) and rewrites every effect setting /
// palette value that pointed at the old location.
//
// `cleanupFileLocationsPreview` is a dry run: it returns one
// dictionary per file that WOULD move with keys `from` (current
// stored path) and `to` (proposed show-relative path), without
// touching anything. `performCleanupFileLocations` executes the
// sweep and returns the count actually moved. The operation is NOT
// undoable — matching desktop, which warns rather than registering
// an undo step.
- (NSArray<NSDictionary<NSString*, NSString*>*>*)cleanupFileLocationsPreview;
- (int)performCleanupFileLocations;

// Video compatibility check (G32 — C5). Wraps
// `MediaCompatibility::CheckVideoFile`: returns nil when the
// file is AVFoundation-decodable on iPad, or a human-readable
// reason string (e.g. "Unsupported video codec") when it isn't.
//
// iPad can't transcode — if AVFoundation can't decode the
// source, neither can the transcoder. The UI uses the reason
// in a warning alert pointing the user at Handbrake / ffmpeg
// on desktop. Desktop keeps its in-app convert flow via
// `VideoTranscoder`; that path is not exposed to iPad.
- (nullable NSString*)videoCompatibilityIssueForPath:(NSString*)path;

// Walk the loaded sequence and surface authoring issues. Goes
// through `src-core/diagnostics/SequenceChecker` so the iPad
// catches every check the desktop `xLightsFrame::CheckSequence`
// covers, minus the wx-only network / OS / preferences chunks
// (those don't apply on iPad anyway).
//
// `progress` (optional) is invoked from the checker thread —
// callers that update SwiftUI must hop to MainActor. Percent in
// [0, 100]; `step` is the human-readable section name. Returns
// an empty array when no sequence is loaded.
//
// Safe to call from a background queue: SequenceChecker only
// reads in-memory objects and the resulting NSArray is fully
// detached from any C++ state by the time it returns.
- (NSArray<XLCheckSequenceIssue*>*)runSequenceCheckWithProgress:
    (nullable void (^)(int percent, NSString* _Nonnull step))progress;

// Set the per-check disable flags consulted by the next sequence
// check. `options` holds desktop check-option ids ("DupUniv",
// "NonContigChOnPort", "PreviewGroup", "DupNodeMG", "TransTime",
// "CustomSizeCheck", "SketchImage"); any id present is suppressed.
// Persisted by the SwiftUI CheckSequence sheet via @AppStorage and
// pushed here before each run.
- (void)setCheckSequenceDisabledOptions:(nonnull NSArray<NSString*>*)options
    NS_SWIFT_NAME(setCheckSequenceDisabledOptions(_:));

// Find Effect Data (desktop View ▸ Windows ▸ Find Effect Data /
// FindDataPanel + SearchPanel). Walk the loaded SequenceElements for
// effects matching the query and return one XLFindEffectResult per
// hit (capped at `maxResults` to keep the UI responsive on large
// shows). An effect matches when ALL supplied filters hold:
//   * `effectType` (case-insensitive, empty = any) equals the
//     effect's name;
//   * `modelFilter` (case-insensitive substring, empty = any) is
//     contained in the parent model name;
//   * `settingsText` (case-insensitive substring, empty = any) is
//     contained in some "key=value" of the effect's settings or
//     palette map — the matched entry is returned in `matchedSetting`.
// Walks model, strand, submodel, and node layers (mirrors desktop's
// SearchPanel coverage). Safe to call from a background queue: it
// only reads in-memory objects and the result array is detached.
- (NSArray<XLFindEffectResult*>*)findEffectsMatchingType:(nonnull NSString*)effectType
                                            settingsText:(nonnull NSString*)settingsText
                                             modelFilter:(nonnull NSString*)modelFilter
                                              maxResults:(NSInteger)maxResults
    NS_SWIFT_NAME(findEffectsMatching(type:settingsText:modelFilter:maxResults:));

// Distinct effect names present in the loaded sequence, sorted — feeds
// the Find Effect Data sheet's effect-type picker so it only offers
// types that actually occur.
- (nonnull NSArray<NSString*>*)effectTypesInSequence;

// User Lyric Dictionary (desktop Tools → User Lyric Dictionary /
// LyricUserDictDialog). Read the show folder's `user_dictionary`
// (the file the core PhonemeDictionary loads with highest precedence)
// as an array of @{"word": NSString, "phonemes": NSString} where
// `phonemes` is the space-joined phoneme list. Returns an empty array
// when no show folder / file exists.
- (nonnull NSArray<NSDictionary<NSString*, NSString*>*>*)userLyricDictionaryEntries;

// Persist `entries` (same @{"word","phonemes"} shape) to the show
// folder's `user_dictionary` in the desktop line format
// (`WORD phoneme1 phoneme2 …`) and refresh the live PhonemeDictionary
// so the next lyric breakdown picks the edits up. Returns NO when
// there's no show folder or the write fails.
- (BOOL)saveUserLyricDictionaryEntries:(nonnull NSArray<NSDictionary<NSString*, NSString*>*>*)entries;

// Ensure a preview-frame bundle exists for `path` at the requested
// thumbnail bounds. Loads the entry if not yet loaded and calls
// `GeneratePreview`; subsequent calls with matching bounds re-use the
// cached frames. Returns the frame count (>= 1 on success, 0 if the
// path can't be resolved or has no preview support).
//
// `mediaType` must match the value returned for this path in
// `mediaPathsInSequence` ("image" / "video" / "svg" / "shader" /
// "text" / "binary"). The bridge uses the type to look up the right
// cache; without it, the per-type `Get…` accessors (which
// create-on-access) would otherwise mint a fresh cache entry of the
// wrong type for the path and corrupt the media inventory.
- (int)ensureThumbnailPreviewForPath:(NSString*)path
                            mediaType:(NSString*)mediaType
                            maxWidth:(int)maxWidth
                           maxHeight:(int)maxHeight;

// PNG-encoded pixel data for one frame of a path's preview strip.
// Caller must have called `ensureThumbnailPreviewForPath` first so the
// frame exists. Returns nil if the path / index is invalid or PNG
// encoding fails. `mediaType` disambiguates the cache lookup (see
// above).
- (nullable NSData*)thumbnailPNGForPath:(NSString*)path
                              mediaType:(NSString*)mediaType
                             frameIndex:(int)frameIndex;

// Duration of the frame at `frameIndex` in milliseconds. Driven by the
// underlying format: animated-GIF / WebP frame delays, video frame
// intervals from the container, SVG / still-image entries return 0
// (single-frame content).
- (long)thumbnailFrameTimeMSForPath:(NSString*)path
                          mediaType:(NSString*)mediaType
                         frameIndex:(int)frameIndex;

// Probe a video file's total duration in milliseconds. Resolves the
// path via `FileUtils::FixFile` (so relative / cross-machine paths
// relocate onto the current show/media folders) and goes through
// core `VideoReader::GetVideoLength` — the same code path the render
// engine uses successfully. Swift's direct `AVURLAsset` probe fails
// on iCloud-hosted files because it doesn't carry the security-
// scoped bookmark the show folder was opened with; routing through
// the bridge keeps everything on the sandboxed-access path that
// already works for playback. Returns 0 on failure.
- (long)videoDurationMSForPath:(NSString*)path;

// Effect icons. Returns BGRA-premultiplied pixel data (width*height*4
// bytes) plus the chosen bucket size — parsed directly from the
// RenderableEffect's compiled-in XPM data. `desiredSize` is rounded
// up to the nearest {16,24,32,48,64} bucket. Returns nil if the effect
// name is unknown or the XPM couldn't be parsed.
- (nullable NSData*)iconBGRAForEffectNamed:(NSString*)effectName
                               desiredSize:(int)desiredSize
                                outputSize:(int*)outputSize;

// MARK: - Moving Head fixture plumbing (G3 — C7)
//
// The Moving Head effect stores its actual renderable parameters
// as packed command strings in `E_TEXTCTRL_MH1_Settings` …
// `E_TEXTCTRL_MH8_Settings` (semicolon-separated `Key: value`
// pairs, with '@' as an escaped ';' inside VC blobs). A fixture
// is "active" iff its settings string is non-empty — desktop
// derives checkbox state the same way at open time
// (`MovingHeadPanel.cpp:1974-1985`).

/// Mask of which fixture slots (1..8) are active for the selected
/// Moving Head effect. Each bit: `1 << (fixture - 1)`. 0 when no
/// effect is selected, not a Moving Head effect, or no fixtures
/// are active.
- (int)movingHeadActiveFixturesForRow:(int)rowIndex
                               atIndex:(int)effectIndex;

/// Toggle a fixture slot active / inactive. Writes a seed
/// command string with the current slider values (Pan / Tilt /
/// offsets / groupings / cycles) when activating; clears
/// `E_TEXTCTRL_MH<fixture>_Settings` when deactivating. Also
/// rewrites every active fixture's `Heads:` list so it reflects
/// the new selection. Returns YES on change.
- (BOOL)setMovingHeadFixture:(int)fixture
                        active:(BOOL)active
                        forRow:(int)rowIndex
                       atIndex:(int)effectIndex;

/// Rewrite every active fixture's Pan / Tilt / offsets / groupings
/// / cycles commands from the current slider values, preserving
/// colour / path / dimmer / shutter settings untouched. Called
/// automatically by the view model whenever a slider the renderer
/// actually reads changes. Returns the count of fixtures updated.
- (int)syncMovingHeadPositionForRow:(int)rowIndex
                              atIndex:(int)effectIndex;

/// G3+ — read / write a packed MH command (e.g. "Color",
/// "Dimmer", "Path") on the effect's active fixtures. The reader
/// returns the value from the first active fixture (assumed
/// uniform across fixtures); the writer replaces the command on
/// every active fixture, or removes it when `value` is empty.
/// Triggers a model re-render on success so the preview updates
/// immediately. No-op when no fixtures are active or the row
/// isn't a Moving Head effect.
- (NSString*)movingHeadCommand:(NSString*)cmdName
                          forRow:(int)rowIndex
                         atIndex:(int)effectIndex
    NS_SWIFT_NAME(movingHeadCommand(_:forRow:atIndex:));
- (BOOL)setMovingHeadCommand:(NSString*)cmdName
                         value:(NSString*)value
                        forRow:(int)rowIndex
                       atIndex:(int)effectIndex
    NS_SWIFT_NAME(setMovingHeadCommand(_:value:forRow:atIndex:));

/// G3+ — color-wheel slot colours for the Moving Head effect's
/// target model, mirroring desktop's `MHColorWheelPanel` source.
/// Returns nil when the effect's first fixture model isn't a
/// colour-wheel type (RGB/CMYW fixtures use the generic colour
/// picker instead). Each entry is a dictionary with `hex`
/// (`#RRGGBB`), `hue` (0..360), `sat` (0..1) and `val` (0..1) so
/// the picker can both render the swatch and emit the `Wheel:`
/// HSV-triplet command the renderer reads.
- (nullable NSArray<NSDictionary*>*)movingHeadWheelColorsForRow:(int)rowIndex
                                                       atIndex:(int)effectIndex
    NS_SWIFT_NAME(movingHeadWheelColors(forRow:atIndex:));

/// Re-fan the Pattern tab's parametric-shape settings
/// (`E_CHECKBOX_MHPatternEnable`, `E_CHOICE_MHPattern`,
/// `E_SLIDER_MHPattern*`) into every active fixture's command string.
/// The renderer reads only `MH*_Settings`, so a slider edit is inert
/// until this runs. Removes the whole `Pattern*` block when the enable
/// checkbox is off (or while Link owns the position). Returns YES on
/// change.
- (BOOL)syncMovingHeadPatternForRow:(int)rowIndex
                             atIndex:(int)effectIndex
    NS_SWIFT_NAME(syncMovingHeadPattern(forRow:atIndex:));

/// Re-fan the Control tab's shutter checkboxes: `Shutter: On` while
/// `E_CHECKBOX_MHShutterEnable` is set, and `AutoShutter: true` while
/// `E_CHECKBOX_AUTO_SHUTTER` is set *and* the fixture has a `Wheel`
/// colour (desktop only emits it inside its wheel branch). Returns YES
/// on change.
- (BOOL)syncMovingHeadShutterForRow:(int)rowIndex
                             atIndex:(int)effectIndex
    NS_SWIFT_NAME(syncMovingHeadShutter(forRow:atIndex:));

/// Re-fan the Beam tab (`E_CHECKBOX_MH<feature>Enable`, `E_SLIDER_MH<feature>`,
/// `E_VALUECURVE_MH<feature>` for Zoom / Iris / Focus / Frost / Strobe) into
/// every active fixture's command string, matching desktop's Beam tab.
/// Returns YES on change.
- (BOOL)syncMovingHeadBeamForRow:(int)rowIndex
                          atIndex:(int)effectIndex
    NS_SWIFT_NAME(syncMovingHeadBeam(forRow:atIndex:));

/// Snap every active head's end position to where the next Moving Head
/// effect on this layer starts, forcing the Dimmer to 0 so the head
/// travels dark — desktop's Link tab (`MovingHeadPanel::SyncLinkToNext`).
/// Reads the next effect only; never mutates it. Returns
/// `{"status": ..., "lines": [...]}` where status is one of `none`,
/// `noNext`, `notMovingHead`, `noHeads`, `linked`, and `lines` holds the
/// per-head preview strings desktop shows in `StaticText_MHLinkPreview`.
- (NSDictionary*)syncMovingHeadLinkToNextForRow:(int)rowIndex
                                         atIndex:(int)effectIndex
    NS_SWIFT_NAME(syncMovingHeadLinkToNext(forRow:atIndex:));

// MARK: - DMX state + remap plumbing (G8 — C7)
//
// Model states live on the `Model` object's in-memory
// `stateInfo` map. Desktop's Save-State writes a new entry then
// fires `EVT_RGBEFFECTS_CHANGED` to persist `xlights_rgbeffects.xml`;
// iPad v1 keeps the save in-memory for the session and does NOT
// persist (documented in the banner on the DMX panel). Loading
// desktop-authored states works across restarts because the
// states were already read out of the XML at show-folder open.

/// True iff a state with `stateName` already exists on the
/// effect's target model. Used for the save-overwrite prompt.
- (BOOL)dmxStateExistsForRow:(int)rowIndex
                      atIndex:(int)effectIndex
                     stateName:(NSString*)stateName;

/// Copy the current effect's `E_SLIDER_DMX1..48` values into a
/// new (or existing) state on the model. Builds the attribute
/// map matching desktop's `DMXPanel::OnSaveAsStateClick`
/// (CustomColors=1, Type=SingleNode, s<n>-Color="#XXXXXX"). In-
/// memory only — not persisted to disk in v1.
///
/// `overwrite=NO` aborts when the state already exists.
/// Returns YES on successful save.
- (BOOL)dmxSaveStateForRow:(int)rowIndex
                    atIndex:(int)effectIndex
                   stateName:(NSString*)stateName
                   overwrite:(BOOL)overwrite;

/// Pull a saved state's channel values back into the effect's
/// `E_SLIDER_DMX1..N` settings. Matches desktop's
/// `DMXPanel::OnLoadFromStateClick`: validates `Type=SingleNode`
/// and `CustomColors=1`, reads `s<n>-Color` hex, extracts the
/// red channel as the DMX byte, writes it via the settings map
/// (so the UI sliders pick up the change through the normal
/// observable path). Returns YES on successful apply, NO if the
/// state isn't present or doesn't match the expected shape.
- (BOOL)dmxLoadStateForRow:(int)rowIndex
                    atIndex:(int)effectIndex
                   stateName:(NSString*)stateName;

/// Preset channel remappings for the DMX effect. Smaller scope
/// than desktop's `RemapDMXChannelsDialog` — iPad v1 exposes a
/// handful of common transforms via a menu instead of the full
/// 48-row grid editor (deferred to post-v1).
///
///   0 = Shift +1     (channel n value → channel n+1, wrap)
///   1 = Shift -1     (channel n value → channel n-1, wrap)
///   2 = Reverse      (1↔48, 2↔47, …)
///   3 = Invert All   (each channel value = 255 - old)
///   4 = Double       (each channel value × 2, clamp to 255)
///   5 = Half         (each channel value / 2)
///
/// Returns YES when anything changed.
- (BOOL)dmxRemapChannelsForRow:(int)rowIndex
                        atIndex:(int)effectIndex
                         preset:(int)preset;

/// Arbitrary per-channel remap — the touch-grid analogue of desktop's
/// `RemapDMXChannelsDialog`. `mapping` is a 48-element array of source
/// channel numbers (1..48); the value written to channel `i` (1-based)
/// becomes the *pre-remap* value of `mapping[i-1]`. A source of 0 (or
/// out of range) clears that target channel to 0, matching the desktop
/// "unmapped → off" convention. Reads all 48 channels into a snapshot
/// first so the permutation can't step on itself. Returns YES if any
/// channel value changed.
- (BOOL)dmxRemapChannelsForRow:(int)rowIndex
                        atIndex:(int)effectIndex
                        mapping:(NSArray<NSNumber*>*)mapping
    NS_SWIFT_NAME(dmxRemapChannels(forRow:atIndex:mapping:));

/// Snapshot the effect's current 48 DMX channel values (1-based,
/// index 0 unused → 49 entries) so the remap-grid editor can seed its
/// rows and preview the result. Each entry is 0..255.
- (NSArray<NSNumber*>*)dmxChannelValuesForRow:(int)rowIndex
                                       atIndex:(int)effectIndex
    NS_SWIFT_NAME(dmxChannelValues(forRow:atIndex:));

// Effect bracket palette — sourced from the show folder's <colors>
// node in xlights_rgbeffects.xml so user-customised desktop palettes
// round-trip to iPad. Falls back to ColorManager defaults when the
// show has no customised palette. Returns each component as a
// 0..1 CGFloat through out-params (kept as scalars rather than
// UIColor so the per-frame draw loop in EffectsMetalGridView can
// feed them straight into appendLineX1's r/g/b args).
typedef NS_ENUM(NSInteger, XLEffectBracketState) {
    XLEffectBracketStateDefault = 0,
    XLEffectBracketStateSelected,
    XLEffectBracketStateLocked,
    XLEffectBracketStateDisabled,
};
- (void)bracketColorForState:(XLEffectBracketState)state
                         outR:(CGFloat*)outR
                         outG:(CGFloat*)outG
                         outB:(CGFloat*)outB
    NS_SWIFT_NAME(bracketColor(forState:outR:outG:outB:));

#pragma mark - J-31 — Controllers (Layout Editor sidebar)

// Phase J-31 — list of every configured controller from the
// active output manager, in declared order. Each dictionary
// carries the canonical column data mirroring desktop's
// Controllers tab grid (Name / Type / IP / Channels / Vendor /
// Model / Variant / Active state) plus capability booleans the
// SwiftUI side uses to gate Upload / Visualize actions to
// open-source firmware controllers only.
//
// Each dictionary:
//   @"name"          — NSString
//   @"type"          — NSString (Column1: NULL, E1.31, ArtNet, …)
//   @"ip"            — NSString (resolved IP / device address)
//   @"universes"     — NSString (Column3: universe range string)
//   @"channels"      — NSString (Column4: "N [start-end]")
//   @"vendor"        — NSString
//   @"model"         — NSString
//   @"variant"       — NSString
//   @"active"        — NSString ("Active" / "Inactive" / "xLights Only")
//   @"autoLayout"    — NSNumber (BOOL)
//   @"autoSize"      — NSNumber (BOOL)
//   @"description"   — NSString
//   @"caps.openSourceFirmware" — NSNumber (BOOL); shows Visualize,
//                      and Upload with either of these two:
//   @"caps.supportsUpload", @"caps.supportsInputOnlyUpload"
//                    — NSNumber (BOOL). Without caps all are NO.
- (NSArray<NSDictionary*>*)controllersListSummary;

// Phase J-31 — full editable detail for a specific controller.
// Same shape as `controllersListSummary` rows; surfaces extra
// fields (`url` for Open action, `pingDescription`) that the
// detail pane reads. Returns nil when the controller doesn't
// exist.
- (nullable NSDictionary<NSString*, id>*)controllerDetailForName:(NSString*)name;

// Phase J-31 — model names assigned to `controllerName`. Used
// by the Controllers tab's detail pane (member list). Canvas-
// side tinting goes through `XLMetalBridge.setSelectedController:`
// instead, which mirrors the existing `setSelectedGroup:` path.
- (NSArray<NSString*>*)modelNamesForController:(NSString*)controllerName;

// Look up a configured Ethernet controller whose IP or resolved
// IP matches `host`. Used by the Map-From-Lights wizard so the
// generated CustomModel/MultiPointModel can bind to the user's
// existing xLights controller entry instead of being orphaned
// onto the "No Controller" bucket. Returns nil when no
// controller matches (or `host` is empty / no document loaded).
- (nullable NSString*)controllerNameForFPPHost:(NSString*)host
    NS_SWIFT_NAME(controllerNameForFPPHost(_:));

// Phase J-31 — editable property descriptors for a controller.
// Mirrors `perTypePropertiesForModel:` shape: NSArray<NSDictionary>
// where each entry is a descriptor dict with keys
// `key` / `label` / `kind` (int / double / bool / enum / string
// / header) plus kind-specific extras. Returns an empty array
// when the controller doesn't exist.
//
// Covers the base `ControllerPropertyAdapter` surface (Name,
// Description, Id, Active, AutoLayout/Upload/Size,
// FullxLightsControl, DefaultBrightness, SuppressDuplicates,
// Monitor, Vendor/Model/Variant cascade) plus Ethernet
// (Multicast, IP, FPPProxy, Protocol, ForceLocalIP, Priority,
// Managed) and Null (Channels). Serial-specific properties
// (Port / Speed / I2C / SPI / Prefix / Postfix) are deferred —
// they need a follow-up turn for the sub-protocol switches.
// `ControllerCaps::GetExtraPropertyDefs()` extras land as
// String / Enum descriptors at the tail with `ControllerExtra.`
// key prefix.
- (NSArray<NSDictionary*>*)controllerPropertiesForName:(NSString*)name;

// Phase J-31 — commit a single controller property. Returns NO
// for: unknown controller, validation failure (e.g. duplicate
// name), unknown key, or wrong value type. Marks the
// `_controllersDirty` flag on success so `SaveLayoutChanges()`
// rewrites `xlights_networks.xml`.
- (BOOL)setControllerProperty:(NSString*)key
                 onController:(NSString*)name
                        value:(id)value;

// Global output settings (desktop's "nothing selected" property
// grid): Controller Sync, E1.31 Sync Universe, Max Duplicate
// Frames To Suppress, Global Force Local IP, Global FPP Proxy.
// Returned as the same descriptor dicts `controllerPropertiesForName`
// uses so the Swift side renders them with `ControllerDescriptorRow`.
- (NSArray<NSDictionary*>*)globalOutputSettings;

// Commit one global output setting. Same key shapes as the
// descriptors above. Returns NO for unknown key / wrong type.
- (BOOL)setGlobalOutputSetting:(NSString*)key value:(id)value;

// Ping a controller. Runs the shared core `Controller::Ping()`
// (an HTTP reachability probe on non-Windows hosts — usable from
// iOS). Returns one of: "ok" / "webok" / "open" / "failed" /
// "unavailable" / "unknown" so the Swift status dot can colour-code.
- (NSString*)pingController:(NSString*)name;

// Validate the FPP proxy for a controller before upload (desktop
// calls `FPP::ValidateProxy` ahead of every upload). Returns:
//   { "hasProxy": BOOL, "valid": BOOL, "proxy": <ip>, "to": <ip> }
// When `hasProxy` is NO there is nothing to validate (valid = YES).
- (NSDictionary*)validateProxyForController:(NSString*)name;

// Bulk multi-controller upload. Uploads input + output to every
// active open-source-firmware controller that supports upload.
// `onProgress` is called on the calling thread before each
// controller starts (name, 0-based index, total). Returns an
// array of per-controller result dicts:
//   { "name", "success", "message", "log" }
- (NSArray<NSDictionary*>*)bulkUploadControllersWithProgress:(nullable void (^)(NSString* name, NSInteger index, NSInteger total))onProgress;

// Returns a non-nil warning string when `name` is an E1.31
// controller with AutoSize enabled but an uncommon universe size
// (not 170, 510, or 512). Mirrors desktop #4123 warning logic
// from `ControllerPropertyAdapter::HandlePropertyEvent("AutoSize")`.
// Call after enabling AutoSize to decide whether to show an alert.
- (nullable NSString*)controllerAutoSizeUniverseWarning:(NSString*)name
    NS_SWIFT_NAME(controllerAutoSizeUniverseWarning(name:));

// Phase J-31.3 — add a new controller. `type` is one of
// `"Ethernet"` / `"Serial"` / `"Null"`; mirrors the three
// `OnButtonAddController…Click` entry points on desktop's Setup
// tab. The OutputManager auto-assigns a unique name. Returns
// the new name on success; nil on bad `type` or no
// OutputManager.
- (nullable NSString*)addControllerOfType:(NSString*)type;

// Phase J-31.3 — delete by name. Returns YES on success, NO
// when the controller doesn't exist. Marks
// `_controllersDirty`.
- (BOOL)deleteController:(NSString*)name;

// Phase J-31.5 — reorder. Controller order determines auto-
// computed start channels, so drag-and-drop on the sidebar
// list calls this with the desired 0-indexed destination.
// Returns NO when the name doesn't exist or the destination
// is out of range. Marks `_controllersDirty` on success.
- (BOOL)moveController:(NSString*)name toIndex:(int)destIndex;

// Set the controller's active state. `state` is one of
// "Active", "xLights Only", or "Inactive" — the strings
// `Controller::SetActive` accepts. Returns NO if the
// controller doesn't exist, the string is bad, or the
// controller is FromBase (must be unlinked first). Marks
// `_controllersDirty` on success.
- (BOOL)setControllerActiveState:(NSString*)state
                    onController:(NSString*)name
    NS_SWIFT_NAME(setControllerActiveState(_:onController:));

// Clear the `FromBase` flag so subsequent base-folder merges
// won't overwrite local edits. Returns NO if the controller
// doesn't exist or isn't currently flagged.
- (BOOL)unlinkControllerFromBase:(NSString*)name
    NS_SWIFT_NAME(unlinkControllerFromBase(_:));

// Clear the `FromBase` flag on a model so subsequent base-folder
// merges won't overwrite local edits. Returns NO if the model
// doesn't exist or isn't currently flagged.
- (BOOL)unlinkModelFromBase:(NSString*)modelName
    NS_SWIFT_NAME(unlinkModelFromBase(_:));

// Clear the `FromBase` flag on a model group. Returns NO if the
// group doesn't exist or isn't currently flagged.
- (BOOL)unlinkGroupFromBase:(NSString*)groupName
    NS_SWIFT_NAME(unlinkGroupFromBase(_:));

// Promote to Base Show Folder — copy controllers / models / groups / view
// objects that live only in this show into the base show folder and link the
// local copies to it (the inverse of unlink). Dependencies come along: a
// model's controller, chained start channels, a group's members, a
// controller's layout box. Shared with desktop via BaseShowPromotion.
//
// Describe returns the confirmation text, or nil when no base folder is set
// or everything named is already in the base.
- (nullable NSString*)describeBaseShowPromotionForControllers:(NSArray<NSString*>*)controllers
                                                       models:(NSArray<NSString*>*)models
                                                      objects:(NSArray<NSString*>*)objects
    NS_SWIFT_NAME(describeBaseShowPromotion(controllers:models:objects:));

// Writes the base folder's networks / rgbeffects files and marks the local
// copies FromBase (dirty, so the next layout save persists the links).
// Returns nil on success, otherwise an error message.
- (nullable NSString*)promoteToBaseShowFolderControllers:(NSArray<NSString*>*)controllers
                                                  models:(NSArray<NSString*>*)models
                                                 objects:(NSArray<NSString*>*)objects
    NS_SWIFT_NAME(promoteToBaseShowFolder(controllers:models:objects:));

#pragma mark - Base Show Directory

// Path of the configured base show folder, or nil if none is
// set. Stored in OutputManager (`xlights_networks.xml`) — this
// is per-show, not a global preference.
- (nullable NSString*)baseShowDirectory NS_SWIFT_NAME(baseShowDirectory());

// Set or clear the base show folder. Pass nil/empty to clear.
// Marks `_controllersDirty`.
- (void)setBaseShowDirectory:(nullable NSString*)path
    NS_SWIFT_NAME(setBaseShowDirectory(_:));

// Auto-update-on-open flag.
- (BOOL)autoUpdateFromBaseShowDirectory
    NS_SWIFT_NAME(autoUpdateFromBaseShowDirectory());
- (void)setAutoUpdateFromBaseShowDirectory:(BOOL)enabled
    NS_SWIFT_NAME(setAutoUpdateFromBaseShowDirectory(_:));

// Pull controllers, models, model groups, and view objects
// from the base show folder. Returns a summary dictionary:
//   @"controllersChanged" — NSNumber (BOOL)
//   @"modelsChanged"      — NSNumber (BOOL)
//   @"objectsChanged"     — NSNumber (BOOL)
//   @"error"              — NSString (optional)
//   @"needsReselect"      — NSNumber BOOL (optional; YES when
//                            the bookmark is stale and the
//                            user should re-pick the folder)
// Both variants save what they merged before returning.
- (NSDictionary*)updateFromBaseShowDirectory
    NS_SWIFT_NAME(updateFromBaseShowDirectory());

// Same, but with `skipUnchanged` YES the controller merge is skipped
// when the base networks file hasn't changed since the last one — the
// show-open path, mirroring desktop's `NeedsBaseControllersUpdate()`
// gate. The explicit "Update From Base Now" action passes NO. The
// model / view-object passes always run; see the .mm for why.
- (NSDictionary*)updateFromBaseShowDirectorySkippingUnchanged:(BOOL)skipUnchanged
    NS_SWIFT_NAME(updateFromBaseShowDirectory(skippingUnchanged:));

// Phase J-31.6 — push the show's pixel-string / model
// configuration to a physical controller via its HTTP API.
// Mirrors desktop's `xLightsFrame::UploadOutputToController`:
// recalculates model start channels, constructs the
// vendor-specific `BaseController` via factory, verifies
// connection, calls `SetOutputs`. Blocking — call from a
// detached Task.
//
// Returns NSDictionary:
//   @"success"     — NSNumber (BOOL)
//   @"message"     — NSString (user-facing result string)
//   @"log"         — NSString (any messages the upload's UI
//                    callbacks captured along the way)
- (NSDictionary*)uploadOutputForController:(NSString*)name;

// Phase J-31.6 — push the show's universe-input configuration
// (which DMX universes the controller should listen on) to
// the device. Mirrors desktop's
// `xLightsFrame::UploadInputToController`. Same return shape
// as the output upload.
- (NSDictionary*)uploadInputForController:(NSString*)name;

// Phase J-31.4 — controller network discovery. Runs the cross-
// protocol scanner (FPP / ArtNet / Twinkly / Pixlite / DDP) on
// the **calling thread** — Swift wraps it in `Task.detached`
// to keep the UI responsive (typical run is 5–10s). Holds each
// freshly-discovered ethernet controller whose name + protocol +
// IP are all unique until `resolvePendingDiscoveredControllers:`;
// collects every other hit into a mismatches array the SwiftUI
// side resolves via `applyDiscoveryMismatch:action:`.
//
// Returns:
//   @"already"         — NSNumber (count whose IP + name matched an existing one)
//   @"pendingNames"    — NSArray<NSString> "name (ip)" of controllers awaiting confirmation
//   @"mismatches"      — NSArray<NSDictionary>; each entry self-contained
//                        with everything needed to apply a choice:
//     For kind="ip-update":
//       @"id", @"kind"="ip-update",
//       @"existingName", @"existingIP", @"discoveredIP",
//       @"protocol", @"vendor", @"model", @"variant",
//       @"discoveredName"     — fallback when user picks Add New
//     For kind="rename":
//       @"id", @"kind"="rename",
//       @"existingName", @"existingIP", @"discoveredName"
- (NSDictionary*)runControllerDiscovery;

// Adds (add=YES) or discards the controllers listed in the last
// runControllerDiscovery's `pendingNames`. Returns the added names.
- (NSArray<NSString*>*)resolvePendingDiscoveredControllers:(BOOL)add
    NS_SWIFT_NAME(resolvePendingDiscoveredControllers(add:));

// Phase J-31.7 — resolve a discovery mismatch. The `descriptor`
// is one of the dicts from `runControllerDiscovery`'s
// `mismatches` array; the action is one of:
//   "update"   — (ip-update) write discoveredIP onto the
//                existing controller named existingName.
//   "add-new"  — (ip-update) create a new ControllerEthernet
//                using the discovered scalars and add it
//                alongside the existing one. Name is auto-
//                uniquified.
//   "rename"   — (rename) write discoveredName onto the
//                existing controller named existingName,
//                and rewrite every model's controllerName
//                that referenced it.
//   "skip"     — leave everything as-is.
// Returns YES on success (including "skip", which is always
// successful by definition). Marks `_controllersDirty` when
// any state actually changed.
- (BOOL)applyDiscoveryMismatch:(NSDictionary*)descriptor
                         action:(NSString*)action;

// Phase J-32.1 — wiring view ("Visualize" on desktop).
// Constructs a `UDController` for the named controller and
// serializes its port-by-port model assignment graph into a
// nested NSDictionary the SwiftUI sheet renders directly.
// Returns nil if the controller doesn't exist.
//
// Returns NSDictionary:
//   @"name", @"ip", @"vendor", @"model", @"variant"   — controller identity
//   @"valid"          — NSNumber (BOOL) overall UDController::IsValid()
//   @"errorMessage"   — NSString (UDController::Check result, may be empty)
//   @"ports"          — NSArray<NSDictionary>; each entry:
//     @"kind"           — "pixel" | "serial" | "pwm" | "virtualMatrix" | "ledPanelMatrix"
//     @"port"           — NSNumber port index (1-based for pixel/serial)
//     @"name"           — NSString port label ("Pixel Port 3", "DMX Out 1", …)
//     @"protocol"       — NSString
//     @"valid"          — NSNumber BOOL
//     @"invalidReason"  — NSString (may be empty)
//     @"isSmartRemotePort" — NSNumber BOOL
//     @"smartRemoteCount" — NSNumber
//     @"startChannel"   — NSNumber (absolute show channel)
//     @"endChannel"     — NSNumber
//     @"channels"       — NSNumber
//     @"pixels"         — NSNumber (channels / channelsPerPixel)
//     @"models"         — NSArray<NSDictionary>; each entry:
//       @"name", @"label"
//       @"string"            — NSNumber (0 for primary string)
//       @"startChannel", @"endChannel", @"channels"  — NSNumber
//       @"smartRemote"       — NSNumber (0 = no SR, 1-N for A-…)
//       @"smartRemoteLetter" — NSString ("" or "A".."P")
//       @"smartRemoteType"   — NSString
//       @"universe"          — NSNumber
//       @"universeStartChannel" — NSNumber
//       @"protocol"          — NSString (per-model override)
//       @"valid"             — NSNumber BOOL
//       @"invalidReason"     — NSString
//   @"noConnection"    — NSArray<NSDictionary> of model-shape entries
//                        for models claiming this controller but having
//                        no port assignment (or unreachable port).
//   @"totals":
//     @"models", @"channels", @"pixelPorts", @"serialPorts"  — NSNumber
- (nullable NSDictionary*)wiringForController:(NSString*)name;

// Phase J-32.2 — protocols the user can choose for a port of
// `kind` ("pixel" / "serial") on the named controller. Filtered
// through `ControllerCaps` when available (falls back to the
// full type catalogue when the vendor/model has no caps entry).
// Used by the Visualize sheet's protocol picker.
- (NSArray<NSString*>*)availableProtocolsForController:(NSString*)name
                                                  kind:(NSString*)kind;

// Phase J-32.2 — write `protocol` onto every model on the
// specified port (1-based, matches UDController). When the caps
// don't allow simultaneous-different protocols across ports of
// the same kind, the protocol is applied to EVERY port of that
// kind (mirrors desktop's `SupportsMultipleSimultaneousOutputProtocols`
// branch in ControllerModelDialog::OnPopupCommand for
// CONTROLLER_PROTOCOL). Returns NO when:
//   - controller name doesn't exist
//   - kind isn't "pixel" / "serial"
//   - protocol is not in the caps-filtered list
//   - no models on the port (nothing to write — UI shouldn't
//     have offered the picker for an empty port anyway).
- (BOOL)setPortProtocolOnController:(NSString*)name
                                kind:(NSString*)kind
                                port:(int)port
                            protocol:(NSString*)protocol
    NS_SWIFT_NAME(setPortProtocol(onController:kind:port:protocol:));

// Phase J-32.3 — return the controller-connection state for the
// named model in the shape the Visualize "Edit Controller
// Properties" sheet edits. The "*Active" flags are CTRL_PROPS
// bits — when OFF, the corresponding value is ignored at upload
// time and the controller falls back to its own defaults.
//
// Returns NSDictionary:
//   @"brightnessActive"    — NSNumber BOOL
//   @"brightness"          — NSNumber Int (0..100)
//   @"gammaActive"         — NSNumber BOOL
//   @"gamma"               — NSNumber Float
//   @"colorOrderActive"    — NSNumber BOOL
//   @"colorOrderIndex"     — NSNumber Int (index into colorOrderOptions)
//   @"colorOrder"          — NSString (e.g. "RGB", "GRB")
//   @"colorOrderOptions"   — NSArray<NSString>
//   @"groupCountActive"    — NSNumber BOOL
//   @"groupCount"          — NSNumber Int
//   @"startNullsActive"    — NSNumber BOOL
//   @"startNulls"          — NSNumber Int
//   @"endNullsActive"      — NSNumber BOOL
//   @"endNulls"            — NSNumber Int
//   @"dmxChannel"          — NSNumber Int (serial-port only)
//   @"useSmartRemote"      — NSNumber BOOL (USE_SMART_REMOTE flag)
//   @"smartRemote"         — NSNumber Int (0=none, 1..N for A..)
//   @"smartRemoteType"     — NSString
//   @"smartRemoteTypeOptions" — NSArray<NSString>
//   @"srMaxCascade"        — NSNumber Int
//   @"srCascadeOnPort"     — NSNumber BOOL
// Returns nil if the model can't be resolved.
- (nullable NSDictionary*)controllerConnectionForModel:(NSString*)modelName;

// Phase J-32.4 — controller-level smart-remote capabilities for
// the named controller's caps. Used by the SR picker to know
// how many letters to show and which SR types are valid.
//
// Returns:
//   @"supportsSmartRemotes" — NSNumber BOOL
//   @"maxRemotes"           — NSNumber Int (1-based count, e.g. 16 for "A".."P")
//   @"types"                — NSArray<NSString>
// Smart-remote capabilities: @"supportsSmartRemotes" (BOOL),
// @"maxRemotes" (int), @"types" ([NSString]), and
// @"allTypesPerPortMustBeSame" (BOOL — a type applies to the whole
// 4-port block, so the UI must say so before writing).
- (NSDictionary*)smartRemoteCapabilitiesForController:(NSString*)name;

// Phase J-32.5 — assign a model to a port on a controller.
// Mirrors desktop's `DropModelFromModelsPaneOnModel` /
// `DropFromModels` chain-aware drop:
//   - Sets the model's controllerName / port / protocol
//     (auto-picked from caps when the port is empty, or
//     inherited from the existing model chain).
//   - Pixel ports: when `afterModel` is set, chains the model
//     immediately after it via `modelChain = ">{afterModel}"`
//     and reparents any model that had been chained off
//     `afterModel`. When `afterModel` is nil + the port is
//     non-empty, the model lands at the END of the chain.
//   - Serial ports: walks DMX-channel chain instead of the
//     `modelChain` string (matches desktop's rhs=true serial
//     branch). Drop-at-end picks the next channel past the
//     current last model.
//   - Smart-remote inheritance: when dropping after a model,
//     the new model picks up that model's smart-remote ID. When
//     dropping on an empty port, SR is preserved at 0 unless
//     the caller asks otherwise via `smartRemote >= 1`.
//   - `smartRemote == -1` means "inherit from afterModel or
//     leave alone"; `>= 0` overrides explicitly.
//   - Recalcs start channels at the end so the canvas + the
//     wiring sheet repaint with the new ranges.
// Returns NO when the model / controller doesn't exist or the
// port kind is unsupported.
- (BOOL)assignModelToController:(NSString*)modelName
                  controllerName:(NSString*)controllerName
                            kind:(NSString*)portKind
                            port:(int)port
                      afterModel:(nullable NSString*)afterModelName
                     smartRemote:(int)smartRemote
    NS_SWIFT_NAME(assignModel(_:toController:kind:port:afterModel:smartRemote:));

// Same, but lands the model immediately BEFORE `beforeModel` (which
// must already be on that port), like desktop's left-half drop: the
// model takes over `beforeModel`'s chain and smart remote and
// `beforeModel` chains off it. Before the port's first model is
// "move to front". A no-op returning YES when the model already sits
// directly before `beforeModel`.
- (BOOL)assignModelToController:(NSString*)modelName
                  controllerName:(NSString*)controllerName
                            kind:(NSString*)portKind
                            port:(int)port
                     beforeModel:(NSString*)beforeModelName
                     smartRemote:(int)smartRemote
    NS_SWIFT_NAME(assignModel(_:toController:kind:port:beforeModel:smartRemote:));

// Phase J-32.5 — remove a model's controller assignment so it
// returns to the "No Connection" bucket / models pane. Clears
// `controllerName`, `controllerPort`, `modelChain`, and any
// model chained off this one re-resolves to whichever model
// (if any) preceded the removed one on its port.
- (BOOL)removeModelFromController:(NSString*)modelName
    NS_SWIFT_NAME(removeModelFromController(_:));

// Port-level smart-remote operations — desktop's port menu
// (ControllerModelDialog.cpp:653-665). All act on every model on the
// port; a port's models share a remote, so per-model would be wrong.
//
// Assign `startId` (0-based) to the port's models and increment across
// them, honouring each model's cascade span and counting a multi-string
// model once. Returns models touched.
- (int)setSmartRemoteAndIncrementOnController:(NSString*)controllerName
                                          port:(int)port
                                       startId:(int)startId
    NS_SWIFT_NAME(setSmartRemoteAndIncrement(onController:port:startId:));
// Set the remote type. When the controller's caps say every port in a
// 4-port block must share a type, the whole block is written.
- (int)setSmartRemoteTypeOnController:(NSString*)controllerName
                                  port:(int)port
                                  type:(NSString*)type
    NS_SWIFT_NAME(setSmartRemoteType(onController:port:type:));
// Clear smart remotes across the port's 4-port block.
- (int)removeSmartRemoteOnController:(NSString*)controllerName port:(int)port
    NS_SWIFT_NAME(removeSmartRemote(onController:port:));

// Visualizer bulk operations — desktop's port and controller context
// menus (ControllerModelDialog.cpp:666-668, :4651). Each is built from
// the single-model ops above, so chain repair and start-channel rework
// behave identically whether one model moves or twenty.
//
// Models currently on one port, in port order.
- (NSArray<NSString*>*)modelNamesOnController:(NSString*)controllerName
                                          kind:(NSString*)kind
                                          port:(int)port
    NS_SWIFT_NAME(modelNames(onController:kind:port:));
// "Remove All Models From Port" / "…From Controller". Returns the count
// removed.
- (int)removeAllModelsFromController:(NSString*)controllerName
                                kind:(NSString*)kind
                                port:(int)port
    NS_SWIFT_NAME(removeAllModels(fromController:kind:port:));
- (int)removeAllModelsFromController:(NSString*)controllerName
    NS_SWIFT_NAME(removeAllModels(fromController:));
// "Move All Models To Port" — the moved block chains onto whatever
// already sits last on the destination port, as desktop does.
- (int)moveAllModelsOnController:(NSString*)controllerName
                             kind:(NSString*)kind
                         fromPort:(int)fromPort
                           toPort:(int)toPort
    NS_SWIFT_NAME(moveAllModels(onController:kind:fromPort:toPort:));

// Phase J-32.6 — caps-reported max port counts for the named
// controller. Used by the "Move to Port" picker to know how
// many pixel / serial ports to show. Falls back to {0, 0} when
// caps aren't available — the picker then hides itself.
//
// Returns:
//   @"maxPixelPort"  — NSNumber Int
//   @"maxSerialPort" — NSNumber Int
- (NSDictionary*)portCountsForController:(NSString*)name;

// Phase J-32.7 — wiring export. Wraps `UDController::ExportAsCSV`
// and `ExportAsJSON` from src-core/. Returns nil when the
// controller doesn't exist or the export fails.
//
// CSV: a single string with `\n`-separated rows, header line
// included. Cells that contain commas / quotes are
// double-quoted. Suitable to drop straight into a temp file +
// share via UIActivityViewController.
//
// JSON: the same JSON document desktop's "Export JSON" produces;
// the recipient is expected to be another JSON-aware tool, not
// xLights itself.
- (nullable NSString*)exportWiringCSVForController:(NSString*)name;
- (nullable NSString*)exportWiringJSONForController:(NSString*)name;

// Phase J — FPP Connect (Slice A: discover + sequence upload).
//
// Runs the same FPP discovery the Layout Editor Controllers tab uses,
// but instead of merging hits into the controller list, it builds an
// internal `std::list<FPP*>` keyed by IP and returns Swift-friendly
// descriptions of every FPP-compatible target. The list is retained
// by the document until `releaseFPPInstances` is called, so subsequent
// upload calls can reuse the authenticated handles.
//
// Returns NSArray of NSDictionary:
//   @"ipAddress"        — NSString
//   @"hostName"         — NSString
//   @"description"      — NSString (FPP description / location field)
//   @"platform"         — NSString (Pi 4 / BeagleBone / FalconV4 / ESPixelStick / …)
//   @"model"            — NSString (controller model, may be empty)
//   @"mode"             — NSString ("player", "remote", "bridge", "master")
//   @"version"          — NSString ("8.2.0")
//   @"uuid"             — NSString (FPP-reported UUID; falls back to ipAddress)
//   @"fppType"          — NSString ("FPP", "FalconV4V5", "ESPixelStick", "Genius", "PowerDMX")
//   @"supportedForFPPConnect" — NSNumber (BOOL)
//   @"playlists"        — NSArray<NSString> of playlist names hosted on
//                         the FPP (player/master mode only; otherwise [])
//   @"capeModel"        — NSString user-facing cape / hat model name
//                         (e.g. "K8-Pro", "F32-B", "PiHat - 64x32").
//                         Empty when the FPP has no cape worth
//                         configuring — the iPad sheet hides the Pixel
//                         Hat/Cape toggle in that case.
//   @"inShow"           — NSNumber (BOOL) true when the instance is one of
//                         the show's controllers, an FPP proxy, or a forced
//                         address (FPP::IsShowHost)
- (NSArray<NSDictionary*>*)discoverFPPInstances;
// CTL-5 — discovery seeded with user-entered forced IPs/hostnames (broadcast
// discovery still runs alongside). Empty array == plain broadcast discovery.
- (NSArray<NSDictionary*>*)discoverFPPInstancesWithForcedAddresses:(NSArray<NSString*>*)forcedIPs
    NS_SWIFT_NAME(discoverFPPInstances(withForcedAddresses:));

// Drop the internal `std::list<FPP*>` and free every instance. Call
// when the FPP Connect sheet dismisses so the next open re-discovers
// (FPP versions / modes / available pixels can change between sessions).
- (void)releaseFPPInstances;

// Register the handler called when an FPP returns 401 during
// discovery / probing. The bridge runs the prompt on the main
// thread and blocks the calling (background) discovery thread on
// a DispatchSemaphore until the completion fires.
//
// `host` is the FPP IP/hostname.
// `completion` must be invoked exactly once with the user's choice:
//   user/password nil  → user cancelled (login attempt fails)
//   user/password set  → retry the request with these credentials
//   savePassword       → if YES, persist to Keychain under
//                        "xLights/Discovery/<host>" + account=user
//
// Passing nil clears the handler (subsequent 401s won't prompt).
// Stored credentials are tried first regardless of whether a handler
// is registered.
- (void)setFPPAuthPromptHandler:(nullable void(^)(NSString* host,
                                                    void(^completion)(NSString* _Nullable user,
                                                                       NSString* _Nullable password,
                                                                       BOOL savePassword)))handler;

// Apply per-instance configuration to one FPP before any sequence
// uploads. Mirrors the per-FPP config loop in desktop's
// `FPPConnectDialog::doUpload` (lines 1148-1197). Settings dict keys:
//   @"uploadCape"    — NSNumber BOOL (triggers UploadPanelOutputs +
//                      UploadVirtualMatrixOutputs + UploadPixelOutputs
//                      + UploadSerialOutputs against the matched
//                      ControllerEthernet)
//   @"uploadProxies" — NSNumber BOOL (triggers UploadControllerProxies)
//   @"modelsMode"    — NSString "none" | "all" | "local". "all" uses
//                      the full channel range; "local" restricts to
//                      the matched ControllerEthernet's start/end.
//                      Triggers UploadModels + UploadDisplayMap +
//                      SetRestartFlag(true).
//   @"udpOutMode"    — NSString "none" | "all" | "proxied". "all"
//                      builds a universe file from every active
//                      controller and pushes via UploadUDPOut;
//                      "proxied" pushes only proxied controllers via
//                      UploadUDPOutputsForProxy. Both set the restart
//                      flag.
//   @"playlist"      — NSString. Non-empty triggers an initial
//                      `UploadPlaylist` setup call; the final
//                      "commit just-uploaded sequences" call is
//                      `finalizeFPP:playlist:` below.
// Each upload internally sets the FPP's restart flag where needed.
// After all settings are applied, this method calls `Restart(true)`
// (ifNeeded), so a clean run with no restart-flagging uploads is a
// no-op restart.
//
// Returns NSDictionary:
//   @"ok"        — NSNumber BOOL
//   @"cancelled" — NSNumber BOOL
//   @"message"   — NSString (first error / status line; empty on success)
- (NSDictionary*)applyConfigToFPP:(NSString*)ipAddress
                         settings:(NSDictionary*)settings
                         progress:(nullable id<XLFPPUploadProgress>)progress
    NS_SWIFT_NAME(applyConfig(toFPP:settings:progress:));

// Refresh the FPP's channel-range map after a config upload + restart.
// Mirrors the post-config `UpdateChannelRanges` loop at
// `FPPConnectDialog.cpp:1207-1212`. Safe to call when no config
// changed (the FPP just re-reports its current ranges).
- (BOOL)updateChannelRangesForFPP:(NSString*)ipAddress
    NS_SWIFT_NAME(updateChannelRanges(forFPP:));

// Call at the start of each FPP Connect run: forgets which discovered FPPs
// stopped answering in an earlier run (FPP::ResetUnreachable), so each is
// tried again.
- (void)resetFPPUnreachable NS_SWIFT_NAME(resetFPPUnreachable());

// xLights-generated overlay models on the FPP that no longer match the
// layout (FPP::FindOutdatedXLightsModels). fppd prefers them over the
// models it auto-creates from the string outputs, so stale ones drive
// Display Testing / overlays at old channels. Returns NSDictionary:
//   @"names" — NSArray<NSString*> (empty when nothing is outdated)
//   @"mode"  — @"local" / @"all": the models upload that refreshes them
- (NSDictionary*)outdatedXLightsModelsForFPP:(NSString*)ipAddress
    NS_SWIFT_NAME(outdatedXLightsModels(forFPP:));

// Post-sequence finalize step — calls UploadPlaylist (when playlist
// is non-empty) so the just-uploaded fseqs land in the configured
// playlist, then `Restart(true)` for the final commit. Mirrors
// `FPPConnectDialog.cpp:1427-1432`. Pass nil/@"" playlist to skip
// straight to the restart.
- (BOOL)finalizeFPP:(NSString*)ipAddress
            playlist:(nullable NSString*)playlist
    NS_SWIFT_NAME(finalize(fpp:playlist:));

// Resolve the on-disk media path referenced by an .xsq sequence.
// Reads the sequence's `mediaFile` attribute via the shared
// `ScanXsqFile` utility, then resolves through the show folder
// + every configured media folder (mirrors the desktop dialog's
// `LoadSequencesFromFolder` lookup at
// `FPPConnectDialog.cpp:878-895`). Returns nil when the sequence
// has no media reference or when the file can't be found on disk.
// Used by FPP Connect's per-instance Media toggle to feed the
// `mediaPath:` parameter of `uploadFseq:`.
- (nullable NSString*)mediaPathForXsq:(NSString*)xsqPath
    NS_SWIFT_NAME(mediaPath(forXsq:));

// Upload one .fseq to N previously-discovered FPP instances in
// parallel. `fseqPath` is an absolute path to a `.fseq` already on
// disk (caller is expected to have batch-rendered). `targets` is an
// NSArray of NSDictionary:
//   @"ipAddress" — NSString matching `discoverFPPInstances`
//   @"mediaPath" — NSString (audio companion path) or nil/@"" for none
//
// Mirrors desktop's `FPPConnectDialog::doUpload` frame-fanout
// (FPPConnectDialog.cpp:1283-1336). Open the source fseq once, call
// `PrepareUploadSequence` per target, then walk the source in
// FRAMES_TO_BUFFER batches, dispatching `AddFrameToUpload` to all
// targets concurrently via `dispatch_apply`. Each target's transcode
// runs on its own thread so an N-FPP rig is N× faster than serial.
// Curls are pumped (`CurlManager::INSTANCE.processCurls()`) between
// phases so the network transfer for one target's previous batch can
// flight while the CPU transcodes the next batch for others.
// `FinalizeUploadSequence` per target queues the bulk fseq upload;
// the bridge keeps pumping until every curl drains.
//
// The FSEQ codec is picked automatically per target (see
// `applyConfigToFPP:`): FPP → V2-Sparse-zstd (type 2), ESPixelStick →
// V2-Sparse-uncompressed (type 3). iPad only supports FPP 9+ and
// ESPixelStick (both open-source firmware).
//
// `progress` may be nil; when supplied, the bridge calls
// `setProgress:forIPAddress:` per-target (0..100) and polls
// `isCancelled` between frame batches and on each curl pump tick.
//
// Returns NSDictionary keyed by IP:
//   <ipAddress> → @{ @"ok": BOOL, @"cancelled": BOOL, @"message": NSString }
// Targets that don't appear in the result dict were skipped (no
// matching FPP in the discovered list); look at the top-level
// `@"globalError"` NSString for batch-level failures
// (e.g. source fseq couldn't be opened).
- (NSDictionary*)uploadFseq:(NSString*)fseqPath
              toFPPInstances:(NSArray<NSDictionary*>*)targets
                    progress:(nullable id<XLFPPUploadProgress>)progress
    NS_SWIFT_NAME(uploadFseq(_:toFPPInstances:progress:));

// IE-15 — write the Models report workbook (Models / Groups /
// Controllers / Totals sheets) to `path` as a .xlsx, using the
// document's ModelManager + OutputManager. Mirrors the desktop
// File > Export Models. Returns NO if the document has no models or
// the workbook couldn't be written. Caller should hand `path` a
// temp .xlsx URL and then share it.
- (BOOL)exportModelsReportToPath:(NSString*)path
    NS_SWIFT_NAME(exportModelsReport(toPath:));

// EFX-1 — Tools → Export Effects (CSV).
// Writes the effect-usage report CSV (same columns as the desktop
// ExportEffects.cpp output) to `path`. Returns YES on success.
// Returns NO when no sequence is loaded or the file can't be written.
- (BOOL)exportEffectsReportToPath:(NSString*)path
    NS_SWIFT_NAME(exportEffectsReport(toPath:));

// Theme-07 — Setup → Export Controller Connections (.xlsx).
// Writes one merged-header block per controller (port/model wiring,
// smart-remote shading) to `path`, mirroring the desktop
// OnMenuItem_ExportControllerConnectionsSelected. All export fields
// are included (the desktop prompts; the iPad takes the full set).
// Returns NO when there are no controllers or the workbook can't be
// written. Caller hands `path` a temp .xlsx URL then shares it.
- (BOOL)exportControllerConnectionsToPath:(NSString*)path
    NS_SWIFT_NAME(exportControllerConnections(toPath:));

// Theme-07 — Setup → Sort controllers. Reorders the OutputManager's
// controller list persistently (mirrors desktop's
// OutputManager::SortControllersby*). `mode` is one of: "name", "id",
// "ip", "proxy", "vendor", "protocol". Returns NO on an unknown mode.
- (BOOL)sortControllersByMode:(NSString*)mode
    NS_SWIFT_NAME(sortControllers(byMode:));

// MARK: - Song Structure Regions (#6268 — bulk actions)
//
// Region data is wx-free core (`SongStructureManager`, owned by
// `SequenceElements`) and already round-trips through save/load on
// iPad. These wrappers expose the desktop region bulk-mutation ops so
// a SwiftUI region menu can drive them. Each op runs under a single
// undo step and reports how many effects it touched (0 means nothing
// changed; the undo step is auto-cancelled in that case).

// Index of the region spanning `timeMS`, or -1 if none.
- (int)songStructureRegionIndexAtTimeMS:(int)timeMS;

// Copy every effect whose span falls inside the source region into the
// target region, offset by (targetStart - sourceStart) and snapped to
// the frame grid. Existing effects are never overwritten — a copy is
// skipped when its destination range isn't clear. Mirrors
// `TimeLine::CopyEffectsToRegion`. Returns effects copied.
- (int)copyEffectsFromRegion:(int)sourceRegionIndex
                    toRegion:(int)targetRegionIndex
    NS_SWIFT_NAME(copyEffects(fromRegion:toRegion:));

// Apply `paletteString` (a serialised palette, e.g. from the effect at
// the armed/selected slot via `currentPaletteStringForRow:atIndex:`)
// to every effect inside the region. Mirrors
// `TimeLine::ApplyPaletteToRegion`. Returns effects modified.
- (int)applyPaletteString:(NSString*)paletteString
          toRegionAtIndex:(int)regionIndex
    NS_SWIFT_NAME(applyPalette(_:toRegionAtIndex:));

// Fill the region containing the source effect (row/index) with copies
// of that effect, one per active-timing mark inside the region. Each
// copy keeps the source's duration, snapped to the grid and clamped to
// the region end; marks overlapping the source or an occupied range are
// skipped. Mirrors `EffectsGrid::FillRegionFromTimingMarks`. Returns
// effects created.
- (int)fillRegionFromTimingMarksWithSourceRow:(int)rowIndex
                                  sourceIndex:(int)effectIndex
    NS_SWIFT_NAME(fillRegionFromTimingMarks(sourceRow:sourceIndex:));

@end

// MARK: - Effect preset library (PRE-1)
//
// Persistent, hierarchical effect-preset store backed by the shared
// core EffectPresetManager owned by iPadRenderContext. Presets live in
// `<showFolder>/xlights_effectpresets.json` (desktop format) so they
// round-trip cross-platform. All mutating methods leave the in-memory
// tree updated but DO NOT write to disk — call `savePresets` to
// persist (the view model batches this after an undo-able op).
@interface XLSequenceDocument (EffectPresets)

// Pre-order flat snapshot of the preset tree. Each entry:
//   "path"       — NSString, backslash-separated full path (the key
//                  used by every other preset method).
//   "isGroup"    — NSNumber(BOOL).
//   "layerCount" — NSNumber(int), grid rows the preset spans (0 for groups).
//   "durationMS" — NSNumber(int), total ms covered (0 for groups).
- (NSArray<NSDictionary*>*)presetTree;

// Render a representative still thumbnail for the preset at `path` (the
// pragmatic alternative to the desktop animated GIF). Renders the
// preset's first/anchor effect on the standalone preset matrix model for
// a short span and returns the last frame as BGRA8 bytes
// (premultipliedFirst | byteOrder32Little, square, `outputSize` px per
// side) — the same layout `iconBGRA` returns, so Swift can wrap it in a
// CGImage with the existing helper. Returns nil for groups, missing
// presets, or presets whose first line isn't a renderable effect.
// Synchronous + render-blocking; call off the main thread.
- (nullable NSData*)presetThumbnailBGRAAtPath:(NSString*)path
                                   outputSize:(int*)outputSize
    NS_SWIFT_NAME(presetThumbnailBGRA(atPath:outputSize:));

// Capture the effects identified by parallel `rows` / `effectIndices`
// arrays into a new preset named `name` under `groupPath` (empty =
// root). Serializes to the desktop CopyFormat1 blob so the preset
// round-trips with desktop. Returns NO if the selection is empty, the
// name is blank, or `groupPath` doesn't resolve to a group.
- (BOOL)savePresetFromRows:(NSArray<NSNumber*>*)rows
             effectIndices:(NSArray<NSNumber*>*)effectIndices
                 groupPath:(NSString*)groupPath
                      name:(NSString*)name
    NS_SWIFT_NAME(savePreset(fromRows:effectIndices:groupPath:name:));

// Apply the preset at `path` (of the read-only base library if `base`)
// to every target: replace effect `effectIndices[i]` of row `rows[i]`
// (-1 = no effect to replace), anchoring the preset's earliest effect at
// `startTimes[i]`. Multi-effect / multi-row presets lay their remaining
// effects out relative to that anchor (same model trail as desktop
// paste). A locked effect stays and gets no preset. All of it is one
// core undo step (register it with performCoreUndoableEdit). Nothing is
// rendered: the caller renders `changedRanges`, also after undo and redo.
//
// `usingLayers` mirrors desktop EffectTreeDialog's Relative vs Using
// Layers radios: when NO (Relative), the preset's effects spread across
// successive grid rows relative to the drop row; when YES (Using
// Layers), every effect lands on the anchor row's element, stacked onto
// successive effect layers (added as needed) — preserving the preset's
// multi-layer structure on a single model.
- (XLPresetApplyResult*)applyPresetAtPath:(NSString*)path
                                 fromBase:(BOOL)base
                                   toRows:(NSArray<NSNumber*>*)rows
                            effectIndices:(NSArray<NSNumber*>*)effectIndices
                               startTimes:(NSArray<NSNumber*>*)startTimes
                              usingLayers:(BOOL)usingLayers
    NS_SWIFT_NAME(applyPreset(atPath:fromBase:toRows:effectIndices:startTimes:usingLayers:));

// Render a time range of a model by name, for changes whose row may be
// gone by now.
- (void)renderRangeForModel:(NSString*)modelName
                    startMS:(int)startMS
                      endMS:(int)endMS
                      clear:(BOOL)clear
    NS_SWIFT_NAME(renderRange(forModel:startMS:endMS:clear:));

// Whether the preset at `path` was authored with layer structure (its
// blob carries a `LAYER:` token). Mirrors desktop's auto-detect that
// seeds the Using Layers radio. Returns NO for groups / unknown paths.
- (BOOL)presetUsesLayersAtPath:(NSString*)path
    NS_SWIFT_NAME(presetUsesLayers(atPath:));

// Create an empty group named `name` under `parentGroupPath` (empty =
// root). Returns NO on blank name, missing parent, or name collision.
- (BOOL)addPresetGroupNamed:(NSString*)name
              inGroupAtPath:(NSString*)parentGroupPath
    NS_SWIFT_NAME(addPresetGroup(named:inGroupPath:));

// Rename the preset / group at `path`. Returns NO if the path doesn't
// resolve or the new name collides with a sibling.
- (BOOL)renamePresetItemAtPath:(NSString*)path
                            to:(NSString*)newName
    NS_SWIFT_NAME(renamePreset(atPath:to:));

// Delete the preset / group (recursive) at `path`. Returns NO if the
// path doesn't resolve.
- (BOOL)deletePresetItemAtPath:(NSString*)path
    NS_SWIFT_NAME(deletePreset(atPath:));

// Move the item at `fromPath` into the group at `toGroupPath` (empty =
// root). Returns NO if either path fails to resolve, the destination
// isn't a group, or the move would place a group inside itself.
- (BOOL)movePresetItemFromPath:(NSString*)fromPath
                   toGroupPath:(NSString*)toGroupPath
    NS_SWIFT_NAME(movePreset(fromPath:toGroupPath:));

// Move the item at `fromPath` into the group at `toGroupPath` and
// position it at child index `toIndex` (clamped to the sibling count).
// Supports within-group reordering as well as cross-group moves with an
// explicit drop slot. Returns NO under the same conditions as the
// two-arg variant, or when the item already lives at the target slot.
- (BOOL)movePresetItemFromPath:(NSString*)fromPath
                   toGroupPath:(NSString*)toGroupPath
                       toIndex:(NSInteger)toIndex
    NS_SWIFT_NAME(movePreset(fromPath:toGroupPath:toIndex:));

// Overwrite the preset at `path` with the effect at (`row`,
// `effectIndex`) — the iPad analogue of desktop `OnbtUpdateClick`.
// Reuses the same CopyFormat1 serializer as `savePreset`. Returns NO if
// the path isn't a preset or the effect can't be resolved.
- (BOOL)updatePresetAtPath:(NSString*)path
                   fromRow:(int)row
               effectIndex:(int)effectIndex
    NS_SWIFT_NAME(updatePreset(atPath:fromRow:effectIndex:));

// Import an effects-tree XML file (a desktop `xlights_rgbeffects.xml`
// or exported `<effects>` fragment) into `groupPath` (empty = root).
// Returns NO on parse failure or missing group.
- (BOOL)importPresetsFromPath:(NSString*)xmlPath
                  intoGroupAtPath:(NSString*)groupPath
    NS_SWIFT_NAME(importPresets(fromPath:intoGroupPath:));

// Export the whole preset library to a JSON file at `path` (desktop
// JSON format). Returns NO on write failure.
- (BOOL)exportPresetsToPath:(NSString*)path
    NS_SWIFT_NAME(exportPresets(toPath:));

// Export in the desktop's interchange format: a `.xpreset` XML file
// (root `<preset SourceVersion=…>`). `presetPath` is a backslash-
// separated preset or group path; pass an empty string to export the
// whole library, matching desktop's export-with-root-selected. Pairs
// with `importPresets(fromPath:…)`, which now also reads `<preset>`,
// so a preset written on either platform opens on the other.
- (BOOL)exportPresetAtPath:(NSString*)presetPath toXPresetFile:(NSString*)filePath
    NS_SWIFT_NAME(exportPreset(atPath:toXPresetFile:));

// Persist the in-memory preset tree to
// `<showFolder>/xlights_effectpresets.json` (+ .jbkp backup). Returns
// NO on write failure of the main file, or when someone else changed
// it since it was loaded (see `changedPresetsFileName`).
- (BOOL)savePresets;
- (BOOL)savePresetsOverwritingExternalChanges NS_SWIFT_NAME(savePresetsOverwritingExternalChanges());
// File name of the presets file when someone else changed it since it
// was loaded or last saved here; nil otherwise.
- (nullable NSString*)changedPresetsFileName NS_SWIFT_NAME(changedPresetsFileName());
// Write the in-memory presets to a timestamped copy beside the presets
// file. Returns the copy's path, nil on failure.
- (nullable NSString*)savePresetsCopy NS_SWIFT_NAME(savePresetsCopy());

#pragma mark - Song Structure Regions (#6268)

// Regions in the active view as an array of dictionaries with keys:
// @"id" (Int), @"startMS" (Int), @"endMS" (Int), @"name" (String),
// @"colorARGB" (UInt — 0xAARRGGBB). Sorted by start time.
- (NSArray<NSDictionary*>*)songStructureRegions;

// View management mirroring SongStructureManager.
- (NSArray<NSString*>*)songStructureViewNames;
- (NSInteger)songStructureActiveViewIndex;
- (void)setSongStructureActiveViewIndex:(NSInteger)index
    NS_SWIFT_NAME(setSongStructureActiveView(index:));
- (NSInteger)addSongStructureView:(NSString*)name
    NS_SWIFT_NAME(addSongStructureView(name:));
- (NSInteger)duplicateSongStructureViewAtIndex:(NSInteger)sourceIndex
                                       withName:(NSString*)name
    NS_SWIFT_NAME(duplicateSongStructureView(at:name:));
- (void)renameSongStructureViewAtIndex:(NSInteger)index
                               toName:(NSString*)name
    NS_SWIFT_NAME(renameSongStructureView(at:name:));
- (void)deleteSongStructureViewAtIndex:(NSInteger)index
    NS_SWIFT_NAME(deleteSongStructureView(at:));

// Boundary + region editing (operate on the active view). The 8-color
// palette is exposed for the swatch picker. Every song-structure edit
// (views, boundaries, regions) is one core undo step; the active view
// is per-user and records none.
- (void)addSongStructureBoundaryAtMS:(int)timeMS
    NS_SWIFT_NAME(addSongStructureBoundary(atMS:));
- (void)deleteSongStructureBoundaryNearMS:(int)timeMS
    NS_SWIFT_NAME(deleteSongStructureBoundary(nearMS:));
- (void)moveSongStructureBoundaryFromMS:(int)oldTimeMS
                                   toMS:(int)newTimeMS
    NS_SWIFT_NAME(moveSongStructureBoundary(fromMS:toMS:));
- (int)nearestSongStructureBoundaryToMS:(int)timeMS
                            toleranceMS:(int)toleranceMS
    NS_SWIFT_NAME(nearestSongStructureBoundary(toMS:toleranceMS:));
// Interactive boundary drag, recorded as one undo step per gesture (desktop
// TimeLine drag). Begin grabs the boundary within `toleranceMS` of `timeMS`
// and returns its time, or -1 when there is none. Update moves it live
// (snapped to the frame period, clamped between its neighbours; nothing
// recorded) and returns where it landed. End records the net move as one
// core undo step and returns YES if anything moved; Cancel puts it back.
- (int)beginSongStructureBoundaryDragNearMS:(int)timeMS
                                toleranceMS:(int)toleranceMS
    NS_SWIFT_NAME(beginSongStructureBoundaryDrag(nearMS:toleranceMS:));
- (int)updateSongStructureBoundaryDragToMS:(int)timeMS
    NS_SWIFT_NAME(updateSongStructureBoundaryDrag(toMS:));
- (BOOL)endSongStructureBoundaryDrag;
- (void)cancelSongStructureBoundaryDrag;
- (void)setSongStructureRegionNameForID:(int)regionID
                                  name:(NSString*)name
    NS_SWIFT_NAME(setSongStructureRegionName(forID:name:));
- (void)setSongStructureRegionColorForID:(int)regionID
                              colorARGB:(uint32_t)colorARGB
    NS_SWIFT_NAME(setSongStructureRegionColor(forID:colorARGB:));
- (uint32_t)songStructurePaletteColorAtIndex:(int)index
    NS_SWIFT_NAME(songStructurePaletteColor(at:));

// Replace all regions in the active view with one region per timing
// mark on the timing element at `rowIndex`, plus filler regions in the
// gaps (mirrors desktop "Create Song Regions from Timing Track").
// Returns the number of regions created (0 if the row isn't a timing
// track with marks).
- (NSInteger)createSongRegionsFromTimingRow:(int)rowIndex
    NS_SWIFT_NAME(createSongRegionsFromTimingRow(_:));

// MARK: From Base presets (#6450, read-only / apply-only)
//
// The base show folder's `xlights_effectpresets.json` surfaced as the
// desktop's "From Base" section. These presets are never mutated or
// saved from iPad — only browsed and applied (desktop handles save-back
// via PromptAndSaveBasePresets, which is intentionally out of scope on
// iPad). Reload after the base show directory changes.

// Whether the base show folder has a non-empty preset library.
- (BOOL)hasBasePresets;

// (Re)load the base preset library from the configured base show
// folder. Call after changing the base show directory.
- (void)reloadBasePresets;

// Pre-order flat snapshot of the base preset tree (same dictionary
// shape as `presetTree`). Empty when no base library is loaded.
- (NSArray<NSDictionary*>*)basePresetTree;

// Layer auto-detect for a base preset path (see `presetUsesLayers`).
- (BOOL)basePresetUsesLayersAtPath:(NSString*)path
    NS_SWIFT_NAME(basePresetUsesLayers(atPath:));

@end

NS_ASSUME_NONNULL_END
