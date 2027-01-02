import SwiftUI
import UIKit
import AudioToolbox

// XLSequenceDocument is the Objective-C bridge over the C++ render
// context. It's main-actor-owned for normal mutation but several
// flows deliberately hand it to background work (`renderAll` runs
// on a serial setup queue, `openPackagedSequence` and `abortRenderAndWait`
// dispatch off main, the stem-separation pipeline does CoreML on a
// utility queue). The bridge serialises that access internally —
// this conformance is the type-system promise that mirrors the
// runtime contract so Swift 6 stops flagging the captures.
extension XLSequenceDocument: @retroactive @unchecked Sendable {}

/// One full render's setup on `renderSetupQueue`. The main actor cancels it;
/// the setup queue reads it, so its state is behind a lock.
private final class RenderSetupToken: @unchecked Sendable {
    private enum Phase { case queued, settingUp, finished }
    private let lock = NSLock()
    private var phase = Phase.queued
    private var cancelled = false

    func cancel() { lock.withLock { cancelled = true } }

    /// Not started yet: a request made now would see everything this setup sees.
    var isQueued: Bool { lock.withLock { phase == .queued && !cancelled } }
    /// Queued or still being set up.
    var isPending: Bool { lock.withLock { phase != .finished && !cancelled } }

    /// On the setup queue, before `renderAll()`. False if it was cancelled first.
    func begin() -> Bool {
        lock.withLock {
            phase = .settingUp
            return !cancelled
        }
    }

    /// On the setup queue, after `renderAll()`. True if it was cancelled
    /// meanwhile; the canceller's abort may have run before the pass existed.
    func finish() -> Bool {
        lock.withLock {
            phase = .finished
            return cancelled
        }
    }
}

@Observable @MainActor
class SequencerViewModel {
    var document = XLSequenceDocument()
    /// Live collaboration (Collaboration.swift).
    var collab = CollabState()
    let mainWindows = MainWindows()
    var automation = AutomationState()
    @ObservationIgnored var collabVisibleRange: (Int, Int) = (-1, -1)
    @ObservationIgnored var collabPresencePending = false
    @ObservationIgnored var collabLayoutSelectionPending = false
    @ObservationIgnored let undoActivity = UndoActivity()
    var undoManager: UndoManager { undoActivity.manager }
    /// Inspector edits of one setting on one effect that follow each
    /// other closely (a slider drag, typing a value) share one undo
    /// step: the first edit registers an undo that restores the value
    /// from before the burst; later edits register nothing. A burst ends
    /// after `settingEditBurstWindow` without an edit, on any other undo
    /// activity, or when a different effect or key is edited.
    private struct SettingEditBurst {
        let rowIndex: Int
        let effectIndex: Int
        let key: String
        var lastEdit: Date
        let undoSerial: Int
    }
    @ObservationIgnored private var settingEditBurst: SettingEditBurst?
    static let settingEditBurstWindow: TimeInterval = 1.0
    var showFolderPath: String?
    var mediaFolderPaths: [String] = []
    var sequenceName: String?
    var isShowFolderLoaded = false
    var isSequenceLoaded = false
    /// True while `openPackagedSequence` is unzipping an `.xsqz`
    /// off the main queue. UI shells can show a progress overlay
    /// on this; extraction of a multi-MB package with embedded
    /// media takes long enough (seconds) to warrant a spinner.
    var isExtractingPackage = false {
        didSet { if oldValue && !isExtractingPackage { runPendingLoadIfIdle() } }
    }
    /// For iOS packages opened from iCloud Drive / external Files
    /// providers: the original URL the user tapped. We copy the
    /// package into the app sandbox before extract (path-based ops
    /// can't read `~/Library/Mobile Documents` without iCloud
    /// entitlements) and copy the repacked package back to this URL
    /// on save so edits land in the original file. Nil for packages
    /// opened from inside the sandbox already.
    @ObservationIgnored var packageOriginalURL: URL?
    /// Sandbox directory holding the incoming-copy of an opened
    /// `.xsqz`. Wiped in closeSequence so repeated opens don't leak
    /// tmp dirs.
    @ObservationIgnored var packageSandboxDir: URL?

    /// The unpacked package that took the place of the show folder, and what
    /// closing it puts back, as the bridge does.
    private struct PackageShow {
        let folder: String
        let replacedFolder: String?
        let replacedWasLoaded: Bool
    }
    @ObservationIgnored private var packageShow: PackageShow?
    /// The loaded show folder is an unpacked package, which nobody shares.
    private var showFolderIsPackage: Bool {
        packageShow != nil && showFolderPath == packageShow?.folder
    }
    /// Whether a show folder is loaded once the open package is closed.
    var hasShowFolderAfterPackage: Bool {
        showFolderIsPackage ? packageShow?.replacedWasLoaded == true : isShowFolderLoaded
    }

    /// The last save reached the sandbox copy, which the bridge counts as
    /// saved, but not `packageOriginalURL`: there are still changes to save.
    @ObservationIgnored private var packageCopyBackFailed = false

    /// Dirty marker mirrored from `XLSequenceDocument.isSequenceDirty`.
    /// Updated by the dirty-poll timer (500ms) while a sequence is
    /// loaded — toolbar Save / close-with-prompt key off it. Poll
    /// rather than observer so every mutation path (bridge + core)
    /// updates it without having to hook each entry individually.
    var isDirty: Bool = false
    /// True when the currently-open sequence lives at a location we
    /// can't write back to (non-writable file / security scope read
    /// granted but not write). Desktop's `readOnlyMode` analogue
    /// (`xLightsMain.cpp:9119`). Disables Save (the user can still
    /// Save As / export to a writable location) and shows a banner.
    var isReadOnly: Bool = false
    /// Count of referenced media files that couldn't be resolved on
    /// the current device (file not present, no iCloud copy, etc.).
    /// Populated on sequence open via the media-inventory bridge.
    /// Drives the missing-media banner + Media Manager badge.
    var brokenMediaCount: Int = 0
    var sequenceDurationMS: Int = 0
    /// How far the timeline is drawn: `max(duration, last effect end)`. A
    /// sequence whose duration was shortened (or that was imported from a
    /// longer one) keeps effects past the end, and the ruler + horizontal
    /// scrollbar have to reach them. Desktop does the same (#6528/#6598).
    /// Refreshed on load / duration change, like desktop's timeline length.
    var timelineExtentMS: Int = 0
    var frameIntervalMS: Int = 50
    var rows: [RowInfo] = []
    /// `rows` split into the timing band and the model band, recomputed only
    /// when `rows` is (via `setRows`). `SequencerGridV2View.body` needs both
    /// halves on every evaluation, and that body is re-run on any of the
    /// view's ~60 `@State` changes — drag offsets, menu/sheet flags, text
    /// buffers. Deriving the split there cost an ObjC++ `timingRowIndices()`
    /// call plus two O(rows) filters per keystroke and per drag frame, which
    /// is what the sustained-CPU reports on `body.get` were burning.
    /// `row.timing != nil` is the same predicate `timingRowIndices()` gives:
    /// `reloadRows` populates `timing` exactly for the indices in that list.
    private(set) var timingRows: [RowInfo] = []
    private(set) var modelRows: [RowInfo] = []
    var sequenceFiles: [SequenceEntry] = []

    // Audio state
    var hasAudio = false
    var isPlaying = false {
        didSet { if oldValue != isPlaying { KeepAwake.set(.playing, isPlaying) } }
    }
    var isPaused = false
    var playPositionMS: Int = 0
    var volume: Int = 100
    /// B43: -1 = main sequence audio, 0..N-1 = alt track index. Only
    /// affects the waveform display — playback always uses the main
    /// track. Mirrored from the bridge so SwiftUI can refresh on
    /// sequence load. `altAudioTrackNames` is sized to the alt-track
    /// count and surfaces in the waveform long-press menu.
    var activeWaveformTrack: Int = -1
    var altAudioTrackNames: [String] = []

    /// B40: timestamp (CFAbsoluteTime) of the last audio scrub burst
    /// fired from `scrubSeekTo`. Used to throttle bursts to ~50ms.
    @ObservationIgnored var lastScrubAudioBurstAt: TimeInterval = 0
    /// A scrub burst was the last thing the audio played, so it is stopped
    /// somewhere near the playhead instead of on it.
    @ObservationIgnored private var audioScrubbed = false

    /// Phase A re-prompt UX. When `obtainAccess(toPath:)` fails for a
    /// persisted bookmark (show folder, media folder, sequence file),
    /// the affected operation enqueues an `AccessRepromptRequest` here
    /// and ContentView surfaces a `UIDocumentPickerViewController` so
    /// the user can re-grant access. `accessRepromptQueue` lets a
    /// single `loadShowFolder` call surface stale show-folder + media
    /// folders one at a time; `afterAccessQueueEmpty` runs the
    /// deferred operation (the real `document.loadShowFolder` /
    /// `document.openSequence`) once the queue drains.
    var accessReprompt: AccessRepromptRequest?
    @ObservationIgnored private var accessRepromptQueue: [AccessRepromptRequest] = []
    @ObservationIgnored private var afterAccessQueueEmpty: (() -> Void)?
    /// The sequence to open once access to its folder is granted again.
    @ObservationIgnored private var sequenceAwaitingAccess: String?

    /// True while a `loadShowFolder` call is between its initial entry
    /// and its terminal `applyLoadResult` / `queueStaleRepromptsThenReload`
    /// resolution. Because the heavy work runs on `Task.detached` (cooperative
    /// pool) and `iPadRenderContext::LoadShowFolder` rebuilds the
    /// `ModelManager` / `ViewObjectManager` unique_ptrs in place, two
    /// overlapping calls race on those owners and the in-flight call ends up
    /// dereferencing a freed ViewObjectManager from inside
    /// `LoadViewObjects`. We serialize at the VM layer: a second request
    /// while a load is in flight is coalesced into `pendingLoadRequest`
    /// (latest wins) and fired when the current load terminates.
    private(set) var loadInFlight = false
    /// Until the launch restore has started, a configured folder counts as loading.
    private(set) var didTryRestore = false
    /// A load stopped to ask the user to re-grant access to its folders; it
    /// resumes once the re-prompt queue drains.
    private var awaitingShowFolderAccess = false
    var isLoadingFirstShowFolder: Bool {
        loadInFlight || awaitingShowFolderAccess || (!didTryRestore && FolderConfig.showFolder != nil)
    }
    /// The phase and 0-100 progress of the running show-folder load.
    private(set) var showLoadStatus = "Loading show folder…"
    private(set) var showLoadPercent = 5

    private func setShowLoadProgress(_ status: String, _ percent: Int) {
        // Updates hop to the main actor one task each; never step back.
        guard percent >= showLoadPercent else { return }
        showLoadStatus = status
        showLoadPercent = min(percent, 100)
    }

    /// Non-nil while a show folder is loaded *temporarily* — i.e. via
    /// "Switch Temporarily", which loads a folder without persisting it
    /// as the default or pushing it onto the Recent list. Holds the
    /// previously-persisted default so the UI can show what we'll snap
    /// back to. Desktop analogue: `Button_CheckShowFolderTemporarily`
    /// (`xLightsMain.cpp:894`). The persisted `FolderConfig.showFolder`
    /// is left untouched, so the next app launch restores the default.
    var temporaryShowFolderActive: Bool = false
    @ObservationIgnored private var suppressRecentRecording = false
    @ObservationIgnored private var pendingLoadRequest: (path: String, mediaFolders: [String])?
    // Backup-on-open runs once per app session (desktop backs up once
    // at launch), not on every reload/folder switch.
    @ObservationIgnored private var didBackupOnOpen = false

    /// Set while `performOpenSequence` has a detached `document.openSequence`
    /// task in flight. Blocks re-entrant opens (e.g. a stray double-tap or
    /// a URL-handler racing the row tap) until the current open finishes
    /// and `applyOpenResult` has applied state on the main actor.
    private(set) var openInFlight = false {
        didSet { if oldValue && !openInFlight { runPendingLoadIfIdle() } }
    }

    /// A load, open, create, close or package extract is using the document,
    /// or a show folder load is about to: the one at launch, or one that waits
    /// for access to its folders.
    var isBusyLoading: Bool {
        isLoadingFirstShowFolder || openInFlight || isExtractingPackage || loadingMessage != nil
    }

    /// What `LoadingOverlay` shows over the main screen. Loads and opens run
    /// off the main actor, so without it nothing changes after a tap.
    var loadingMessage: String? {
        if let path = openingPath ?? preparingPath {
            let name = ((path as NSString).lastPathComponent as NSString).deletingPathExtension
            return "Opening \u{201C}\(name)\u{201D}…"
        }
        if isExtractingPackage { return "Opening package…" }
        if isClosingSequence { return "Closing sequence…" }
        // The first load has its own message, in ShowFolderSetupView.
        if (loadInFlight || awaitingShowFolderAccess) && isShowFolderLoaded { return showLoadStatus }
        return nil
    }
    /// The sequence being checked or downloaded before it is opened.
    private(set) var preparingPath: String?
    /// The sequence `performOpenSequence` is opening.
    private var openingPath: String?
    private var isClosingSequence = false

    func prepareToOpen(_ path: String) { preparingPath = path }
    func endPreparing(_ path: String) {
        if preparingPath == path { preparingPath = nil }
    }

    /// The identity of the sequencer view: goes up with each close, so that a
    /// window in the background can't keep the Close question for the next
    /// sequence.
    private(set) var closedSequences = 0

    /// Why a sequence or package was not opened; the app shell shows it.
    var openErrorMessage: String?

    private static func openFailedMessage(_ path: String) -> String {
        "Couldn't open \((path as NSString).lastPathComponent). "
            + "Try again. If it still fails, the file may be damaged or have no xLights sequence in it."
    }

    /// Post-load "missing model" reconciliation prompt. Populated by
    /// `performOpenSequence` after a successful open whenever the
    /// bridge reports at least one model element referenced by the
    /// sequence isn't in the show's `ModelManager`. Mirrors desktop's
    /// `CheckForValidModels` per-name prompt loop. nil ⇒ no
    /// outstanding prompt; flip back to nil after the user commits or
    /// cancels so the sheet dismisses.
    var missingModelPrompt: MissingModelPrompt?
    /// Rows the open renamed from the layout's rename hints when nothing
    /// else needs asking ("Old → New" lines); nil when there is nothing
    /// to tell.
    var renamedModelsNotice: String?

    /// B97: Find / Replace state. Search is over timing-mark labels
    /// only (matches desktop's intentional restriction in
    /// `EffectsGrid::Find`). `findResults` caches `(rowIndex,
    /// markIndex)` for every visible timing-row mark whose name
    /// contains `findText`; navigation cycles through these.
    var findText: String = ""
    var findCaseSensitive: Bool = false
    struct FindMatch: Equatable, Hashable {
        let rowIndex: Int
        let markIndex: Int
    }
    var findResults: [FindMatch] = []
    var currentFindIndex: Int = -1
    /// Toggled by ⌘F (XLightsCommands) and by `Done` in the sheet.
    var findReplacePresented: Bool = false
    /// Find Possible Source Effects — populated + presented by the
    /// node-row menu item; cleared by the results sheet's Done.
    struct SourceEffectMatch: Identifiable {
        let id = UUID()
        let label: String
        let startMS: Int
        let endMS: Int
        let visibleRow: Int
        let effectIndex: Int
        let modelName: String
        let effectName: String
        let layerIndex: Int
    }
    var sourceEffectMatches: [SourceEffectMatch] = []
    var sourceEffectsPresented: Bool = false
    /// SEQ-2 — toggled by the Edit ▸ Color Replace menu item.
    var colorReplacePresented: Bool = false
    /// Toggled by the Edit ▸ Shift Effects… menu items. The accompanying
    /// `shiftEffectsInitialScope` preselects the sheet's scope picker to
    /// match the chosen menu item (mirroring desktop's three entries).
    var shiftEffectsPresented: Bool = false
    var shiftEffectsInitialScope: ShiftScope = .allEffects
    /// PRE-1 — toggled by the Effects ▸ Presets… command and the
    /// effect context-menu "Manage Presets…" entry; cleared by the
    /// browser sheet's Done button.
    var presetBrowserPresented: Bool = false
    // F-4 playback speed. Desktop exposes 0.25/0.5/0.75/1.0/1.5/2/3/4x
    // — we match that set in the Playback menu. Applied to the
    // AVAudioEngine time-pitch unit via the bridge on `play()`, and
    // also used to scale the wall-clock elapsed for no-audio
    // sequences in `startPlaybackTimer`.
    var playSpeed: Float = 1.0

    // B32 loop region: when `hasLoopRegion`, playback (B33 Play
    // Loop mode) wraps from `loopEndMS` back to `loopStartMS`, and
    // B44 Render Selected Region operates on this range.
    // `loopStartMS == loopEndMS` means cleared; UI also treats 0..0
    // as "no loop."
    var loopStartMS: Int = 0
    var loopEndMS: Int = 0
    /// B33 Play Loop mode — when on + hasLoopRegion, the playback
    /// timer wraps at `loopEndMS` back to `loopStartMS`.
    var loopPlayEnabled: Bool = false
    var hasLoopRegion: Bool { loopEndMS > loopStartMS }

    /// B34 — 10 numbered tag positions. -1 = unset. Mirrored from
    /// the bridge's `SequenceElements::_tagPositions` so SwiftUI can
    /// observe + render tags on the ruler. `reloadTagPositions()`
    /// pulls from the bridge on sequence load and after any mutating
    /// op; tag writes go through `setTag(_:atMS:)` which updates
    /// both sides.
    var tagPositions: [Int] = Array(repeating: -1, count: 10)

    /// #6268 Song Structure regions for the active view, mirrored from
    /// the bridge's `SongStructureManager` so the Metal ruler can draw
    /// translucent named bands and the SwiftUI menus can list/edit
    /// them. Pulled via `reloadSongStructure()` on sequence load and
    /// after any region mutation. Region edits are not undoable —
    /// matching desktop, where name/color/boundary edits go straight
    /// to the manager (TimeLine.cpp) without an undo step.
    struct SongRegion: Identifiable, Equatable {
        let id: Int
        let startMS: Int
        let endMS: Int
        let name: String
        let colorARGB: UInt32
    }
    var songRegions: [SongRegion] = []
    var songViewNames: [String] = []
    var songActiveViewIndex: Int = -1
    /// Bumped whenever the region set changes so the Metal ruler redraws.
    var songStructureRevision: Int = 0
    /// Bumped when an undo/redo changes the sequence face definitions so
    /// an open Faces editor reloads.
    var sequenceFacesRevision: Int = 0
    // True while a selection-scoped preview loop is advancing
    // `playPositionMS`. Observed by the preview panes so they keep their
    // MTKView display link running during scrub (not just real playback).
    var isScrubbing = false

    // Waveform cache
    var waveformPeaks: [Float] = []
    var waveformStartMS: Int = 0
    var waveformEndMS: Int = 0

    // B41 waveform filter type. Matches the bridge's filterType
    // parameter (0=RAW, 1=BASS, 2=TREBLE, 3=ALTO, 4=NONVOCALS,
    // 5=CUSTOM). A9.1 adds `.custom`; the low/high MIDI notes live in
    // `customBandLowNote` / `customBandHighNote` on the view model so
    // the enum stays a plain `Int` for the confirmationDialog ForEach.
    // Observed so the ruler right-click menu's radio state stays in
    // sync and a zoom-triggered reload keeps the filter.
    enum WaveformFilter: Int, CaseIterable {
        case raw = 0, bass = 1, treble = 2, alto = 3, nonVocals = 4, custom = 5, lufs = 6, vocals = 7
        case stemDrums = 8, stemBass = 9, stemOther = 10, stemVocals = 11
        var displayName: String {
            switch self {
            case .raw:        return "Full Range"
            case .bass:       return "Bass"
            case .treble:     return "Treble"
            case .alto:       return "Alto"
            case .nonVocals:  return "Non-Vocals"
            case .custom:     return "Custom Band…"
            case .lufs:       return "Perceptual (LUFS)"
            case .vocals:     return "Vocals (center-extract)"
            case .stemDrums:  return "Stem — Drums"
            case .stemBass:   return "Stem — Bass"
            case .stemOther:  return "Stem — Other"
            case .stemVocals: return "Stem — Vocals (ML)"
            }
        }
        /// True when this filter depends on the HTDemucs stem cache
        /// being populated.
        var requiresStems: Bool {
            switch self {
            case .stemDrums, .stemBass, .stemOther, .stemVocals: return true
            default: return false
            }
        }
    }
    var waveformFilter: WaveformFilter = .raw {
        didSet { if oldValue != waveformFilter { reloadWaveformCurrent() } }
    }
    /// A9.1: MIDI note bounds for `WaveformFilter.custom`. Defaults
    /// roughly cover "vocal" (C3–C5). Changing either while `custom`
    /// is active re-samples the waveform through the new band.
    var customBandLowNote: Int = 48 {
        didSet {
            if customBandLowNote != oldValue { scheduleCustomBandReload() }
        }
    }
    var customBandHighNote: Int = 72 {
        didSet {
            if customBandHighNote != oldValue { scheduleCustomBandReload() }
        }
    }
    @ObservationIgnored private var customBandReloadTask: Task<Void, Never>?
    // Peak count used to build the current `waveformPeaks`. Compared against
    // the target-for-current-zoom to decide whether to re-sample.
    @ObservationIgnored private var waveformSampleCount: Int = 0
    // Debounce task for zoom-driven waveform re-sampling so rapid pinches
    // don't swamp the main actor with redundant bridge calls.
    @ObservationIgnored private var waveformReloadTask: Task<Void, Never>?

    // A2 onset detection. `onsetTimesMS` is populated by
    // `computeOnsets()` (spectral-flux detector in the bridge);
    // `showOnsets` flips the overlay on the waveform strip. Cached
    // per-sequence — we invalidate when a new sequence loads.
    var onsetTimesMS: [Int] = []
    var showOnsets: Bool = false
    @ObservationIgnored var isComputingOnsets: Bool = false
    @ObservationIgnored private var onsetsComputed: Bool = false

    // A5 pitch contour overlay. `pitchContour` is per-frame
    // (timeMS, frequency Hz, confidence) triples from the bridge's
    // detector. `showPitchContour` toggles the overlay on the Metal
    // waveform. Unvoiced frames keep frequency=0 — the Metal view
    // breaks the polyline across them so silence doesn't produce a
    // spurious slope.
    var pitchContour: [Float] = []   // flat [t,f,c, t,f,c, ...]
    var showPitchContour: Bool = false
    @ObservationIgnored var isComputingPitch: Bool = false
    @ObservationIgnored private var pitchComputed: Bool = false

    // A6 spectrogram view mode. When `showSpectrogram` is true, the
    // waveform strip renders the STFT magnitude spectrum (log-
    // frequency y-axis, dB-scaled colormap) instead of the peak
    // polygons. Compute is lazy + cached in the bridge.
    var showSpectrogram: Bool = false
    @ObservationIgnored var spectrogramReady: Bool = false

    // A8 HTDemucs stem separation state.
    enum StemPhase { case idle, pickingRoot, downloading, separating, ready }
    var stemsPhase: StemPhase = .idle
    var stemsProgressPct: Int = 0
    var stemsAvailable: Bool = false
    /// Pending filter that triggered the install flow — switched to
    /// once `stemsAvailable` becomes true.
    @ObservationIgnored var stemsPendingFilter: WaveformFilter? = nil
    /// Root the user picked in the installer sheet. Non-nil while
    /// the install is running so cancellation can clean up.
    @ObservationIgnored var stemsInstallRoot: String? = nil

    // A7 SoundAnalysis classification. `soundClasses` maps class
    // identifier ("music.drums" etc.) to a per-`soundClassTimeStep`
    // confidence array. `selectedSoundClass` selects one for gating
    // the waveform — each bucket's peaks are multiplied by the
    // class's interpolated confidence at that time, so picking
    // "Drums" produces a waveform that's tall where drums dominate
    // and near-zero elsewhere.
    var soundClasses: [String: [Float]] = [:]
    var selectedSoundClass: String? = nil {
        didSet {
            if oldValue != selectedSoundClass { reloadWaveformCurrent() }
        }
    }
    var isClassifyingSound: Bool = false
    @ObservationIgnored var soundClassTimeStep: Float = 1.0

    // Controller output
    var isOutputting = false

    /// Collaboration-session layout lock (mirrors `document.isLayoutLocked()`).
    /// While set, the layout editor, controller setup and sequence settings
    /// are read-only and show `layoutLockReason`.
    var isLayoutLocked = false
    var layoutLockReason = ""
    /// Sequence settings stay frozen for a whole collaboration session
    /// (live layout or not); the reason, empty when they can be edited.
    var sequenceSettingsFrozenReason = ""
    var isSequenceSettingsFrozen: Bool { isLayoutLocked || !sequenceSettingsFrozenReason.isEmpty }
    /// Why this device can't write the layout files (a client in a live
    /// layout session), empty when it can.
    var layoutSaveRefusal = ""
    @ObservationIgnored private var layoutLockObserver: NSObjectProtocol?
    @ObservationIgnored private var sequenceSettingsObserver: NSObjectProtocol?

    // Rendering (background)
    var isRendering = false {
        didSet { if oldValue != isRendering { KeepAwake.set(.rendering, isRendering) } }
    }
    var isRenderDone = false {
        didSet { if !isRenderDone { KeepAwake.set(.rendered, false) } }
    }
    /// Overall render-all progress fraction (0...1) while
    /// `isRendering`. Driven from the poll in `beginFreshRender` off
    /// the bridge's `renderProgressFraction`. Surfaced as a small
    /// determinate gauge in the toolbar (mirrors desktop's per-job
    /// RenderProgressDialog at an overall granularity).
    var renderProgress: Double = 0
    /// Bumped whenever a render kickoff has completed. Observed by
    /// the effect grid so `DrawEffectBackground` picks up newly
    /// populated `xlDisplayList`s — setting changes (e.g. a
    /// SingleStrand palette swap) redraw the background the moment
    /// the render finishes instead of the user having to scroll or
    /// zoom to force a redraw.
    var renderedBackgroundsRevision: Int = 0
    /// Bumped once a second while a full render runs, so the previews show
    /// the frames as they fill in.
    private(set) var renderingPreviewRevision: Int = 0
    /// The latest full render's setup. Replaced when another full render is
    /// requested and cancelled when the render is cancelled, so a pass that
    /// was still being set up doesn't start polling (or rendering) afterwards.
    @ObservationIgnored private var renderSetupToken: RenderSetupToken?
    /// Serial, so a render requested while another is still being set up waits
    /// for it and replaces it, instead of being refused by the model gate.
    private static let renderSetupQueue = DispatchQueue(label: "org.xlights.render-setup", qos: .userInitiated)
    /// Coalesces multiple render kickoffs into one poll. Set while
    /// `trackRenderCompletion()` has an asyncAfter chain in flight.
    @ObservationIgnored private var renderPollInFlight: Bool = false {
        didSet {
            if oldValue != renderPollInFlight { KeepAwake.set(.partialRender, renderPollInFlight) }
        }
    }
    /// Desktop `TOGGLE_RENDER` keybind + `_suspendRender`: when true,
    /// per-edit background re-renders are deferred. Edit-driven range
    /// renders accumulate into `suspendedDirtyRange` instead of
    /// kicking the renderer; toggling back off renders the union of the
    /// deferred ranges in one pass. Lets power users batch heavy edits
    /// on large shows without each tweak triggering a render.
    var renderSuspended = false
    /// Union (per affected row) of model time-ranges whose re-render was
    /// deferred while `renderSuspended`. `-1` rowIndex means "all rows"
    /// (e.g. a render-all kick arrived while suspended). Drained on resume.
    @ObservationIgnored private var suspendedDirtyRange: (rowIndex: Int, startMS: Int, endMS: Int)?

    // Preview
    var showPreview = false
    /// Name of the model currently shown in the Model Preview pane, or nil
    /// when no model is selected. Set via `selectPreviewModel(rowIndex:)`
    /// when a row is tapped in the effects grid.
    var previewModelName: String? = nil

    // Selection & editing
    var selectedEffect: EffectSelection? {
        didSet { scheduleCollabPresence() }
    }
    /// Full set of selected effects. Always mirrors `selectedEffect`:
    /// single-select sets it to `[primary]`, multi-select via marquee
    /// fills it with N, clear empties it. When multi-selected, the
    /// inspector and scrub are suppressed (selectedEffect == nil) but
    /// the grid highlights every member. Bulk ops (delete, lock,
    /// disable) iterate this set; single-effect ops fall back to
    /// selectedEffect.
    var selectedEffects: Set<EffectSelection> = [] {
        didSet { scheduleCollabPresence() }
    }
    var selectedEffectSettings: [String: String] = [:]     // legacy: raw key/value map
    var availableEffects: [String] = []
    var selectedPaletteEffect: String?
    var showInspector = false {
        didSet { scheduleCollabPresence() }
    }

    // Command palette (⌘⇧K) — fuzzy command/effect launcher. The
    // sheet is presented by `SequencerView`; flipping this flag from
    // the menu-bar command opens it.
    var commandPalettePresented = false

    // F-1 scene-level routing. Set to true when the corresponding
    // preview is showing in its own Window scene. The embedded
    // version in `SequencerView` swaps for a "docked elsewhere"
    // placeholder so the user can't accidentally drive two copies.
    // Flipped by the detached scene's `.onAppear` / `.onDisappear`.
    var housePreviewDetached: Bool = false
    var modelPreviewDetached: Bool = false

    // J-0 layout editor — independent selection state so the editor's
    // model-list highlight doesn't clobber `previewModelName` (which
    // drives the Model Preview's single-model render mode and the
    // effect grid's row-tap state). Empty / nil = nothing selected.
    // `layoutEditorSelectedModel` is the "primary" / most-recently-
    // selected model — used by single-model UI (inline action bar,
    // property panel, drag origin). The full selection set lives in
    // `layoutEditorSelection`; the primary is conventionally
    // `selection.first` of insertion order (the last model added).
    var layoutEditorSelectedModel: String? = nil {
        didSet { if oldValue != layoutEditorSelectedModel { scheduleCollabLayoutSelection() } }
    }
    /// Phase J-4 (multi-select) — full selection set. Empty when
    /// nothing's selected. Contains exactly `layoutEditorSelectedModel`
    /// for single-select; multiple entries when the user has
    /// activated edit mode and tapped / marqueed multiple models.
    /// Align / distribute / multi-delete operate on this set.
    var layoutEditorSelection: Set<String> = [] {
        didSet { if oldValue != layoutEditorSelection { scheduleCollabLayoutSelection() } }
    }
    /// Phase J-4 (multi-select) — when true, taps on the canvas
    /// toggle a model's membership in the selection set instead of
    /// replacing the selection. Driven by a "Select" toggle in the
    /// Layout Editor toolbar (Photos-style). Cleared on editor
    /// close and on "Done" / explicit exit.
    var layoutEditMode: Bool = false

    /// Phase J-6 (sidebar canvas sync) — Group / ViewObject picks
    /// in the sidebar. Independent of `layoutEditorSelectedModel`
    /// so flipping tabs doesn't lose the model pick. The canvas
    /// reads these via PreviewPaneView and tints / draws handles
    /// accordingly.
    var layoutEditorSelectedGroup: String? = nil {
        didSet { if oldValue != layoutEditorSelectedGroup { scheduleCollabLayoutSelection() } }
    }
    var layoutEditorSelectedObject: String? = nil {
        didSet { if oldValue != layoutEditorSelectedObject { scheduleCollabLayoutSelection() } }
    }
    /// J-31 — Controllers tab selection. Drives the canvas tint
    /// (via `XLMetalBridge.setSelectedController:`) so every
    /// model assigned to this controller renders in the group-
    /// member colour. Cleared when switching to a non-controllers
    /// sidebar tab.
    var layoutEditorSelectedController: String? = nil

    /// J-20.6 — active sidebar tab in the Layout Editor, mirrored
    /// from `LayoutEditorView`'s `@State sidebarTab`. Lives on the
    /// view model so the canvas / preview pane can gate picking
    /// behaviour (e.g. don't fall through to view-object picks
    /// when the user is on the Models tab — desktop only lets
    /// you select objects from the Layout panel's object list).
    /// String-typed to avoid pulling `LayoutSidebarTab` into the
    /// view model module.
    var layoutEditorActiveTab: String = "models"

    /// J-13 — name of the Terrain view object currently in
    /// heightmap edit mode. When non-nil, canvas taps modify
    /// the terrain's PointData rather than selecting models.
    var terrainEditTarget: String? = nil
    /// J-13 — magnitude of the per-tap height change in world
    /// units. Sign comes from `terrainEditRaise`.
    var terrainEditDelta: Float = 1.0
    /// J-13 — brush radius in screen points. 0 = single-point;
    /// >0 applies a cosine falloff to neighbour grid points.
    var terrainEditBrushPoints: CGFloat = 24.0
    /// J-13 — true → tap-to-raise; false → tap-to-lower.
    var terrainEditRaise: Bool = true

    /// Set both primary + selection set to a single model (or
    /// clear them both for nil/empty). All single-select call
    /// sites should use this to keep the two fields in sync —
    /// the primary IS the only entry of the selection set in
    /// single-select mode.
    func layoutSelectSingle(_ name: String?) {
        if let n = name, !n.isEmpty {
            layoutEditorSelectedModel = n
            layoutEditorSelection = [n]
        } else {
            layoutEditorSelectedModel = nil
            layoutEditorSelection.removeAll()
        }
    }
    /// Phase J-3 (touch UX) — when non-nil, the Layout Editor is
    /// in "creation mode": the next tap on the canvas creates a
    /// new model of this type at the touch point. Cleared on
    /// creation, on Cancel, or when the editor closes.
    var layoutPendingNewModelType: String? = nil
    /// Phase J-3 (touch UX) — when non-nil, a polyline-style model
    /// (Poly Line / MultiPoint) is mid-creation and each follow-on
    /// tap appends a vertex. Cleared by an explicit Done, Esc /
    /// Return key, or when the editor closes. Set after the first
    /// vertex of a polyline is placed; mutually exclusive with
    /// `layoutPendingNewModelType` (which only governs the first
    /// vertex / fresh-model placement).
    var layoutPolylineInProgress: String? = nil
    /// Phase J-4 (import) — file path of a pending .xmodel import.
    /// When non-nil the Layout Editor is in placement mode; the
    /// next tap on the canvas calls `bridge.importXmodelFromPath:`
    /// with the touch as the placement target. Cleared after a
    /// successful import or Cancel.
    var layoutPendingImportPath: String? = nil
    /// Phase J-4 (import) — optional layout-group override applied
    /// to the pending import. Multi-model `.xmodel` files prompt
    /// the user for a destination group via `LayoutGroupPickerSheet`
    /// and stash the choice here; the bridge picks it up when
    /// placement commits. nil = use the active layout group
    /// (single-model imports never set this).
    var layoutPendingImportTargetGroup: String? = nil
    /// GDTF mode picker — chosen DMX mode for a pending .gdtf import.
    /// When the fixture defines multiple modes the editor presents a
    /// chooser before placement and stashes the pick here; the canvas-
    /// tap routes through `importGdtf(...mode:...)` when set. nil = no
    /// forced mode (single-mode fixtures / non-GDTF imports).
    var layoutPendingImportGdtfMode: String? = nil
    /// True when the standalone Layout Editor scene is open. The
    /// Tools menu entry disables itself on a second press so we
    /// don't fight `WindowGroup`'s "focus existing instance"
    /// behaviour with a redundant token push.
    var layoutEditorOpen: Bool = false
    // F-1c: set of inspector tabs currently open in their own
    // `inspector-tab` scene windows. The sidebar swaps to a
    // placeholder for any tab in this set.
    var detachedInspectorTabs: Set<String> = []

    // F-1 restoration guard. iPadOS restores any WindowGroup that
    // was alive at shutdown, so closing everything and relaunching
    // can re-spawn a detached preview without the main sequencer.
    // An explicit user detach inserts the scene's id / tab rawValue
    // here, and the detached scene's `onAppear` removes it. If the
    // token is absent when `onAppear` fires, the scene was system-
    // restored, not user-requested — the root dismisses itself.
    //
    // `@ObservationIgnored` because this is ephemeral control flow,
    // not observable state — we don't want views re-rendering on
    // token churn.
    @ObservationIgnored
    var pendingDetachTokens: Set<String> = []

    // F-4 menu-bar routing. The WindowGroup's `.commands { }` block
    // lives at app level, but several actions (Save As file exporter
    // + alerts, Sequence Settings sheet, Display Elements sheet) are
    // owned by `SequencerView`. Flipping a flag here lets the
    // SwiftUI view observe and present the appropriate UI without
    // hard-coupling the command handler to view internals.
    var showingSequenceSettings = false
    var showingRestoreBackup = false
    // File → Back Up Show Folder (desktop's F10 DoBackup). The confirm
    // flag drives the pre-flight alert; the result string drives the
    // completion alert (nil = no alert showing).
    var showingShowFolderBackupConfirm = false
    var showFolderBackupResult: String? = nil
    var showFolderBackupInProgress = false
    // Per-model render progress (desktop's RenderProgressDialog).
    // Opened by long-pressing the toolbar render button — desktop
    // double-clicks its status-bar gauge for the same thing.
    var showingRenderProgress = false
    var showingDisplayElements = false
    // View → Jukebox (desktop's JukeboxPanel pane, F8). Sheet is
    // presented from the grid view alongside Display Elements.
    var showingJukebox = false
    // Phase I-2 — Tools → Import Effects sheet. Reset to false after
    // the user dismisses the sheet (Apply or Cancel).
    var showingImportEffects = false
    // Help → About xLights. Sheet is presented at ContentView level
    // so it works regardless of show-folder / sequence load state.
    var showingAbout = false
    var showingKeyBindings = false
    // Help → Tip of the Day. Sheet at ContentView level (works with
    // no show folder loaded). Also auto-shown at launch when the
    // "show at startup" pref is on.
    var showingTipOfDay = false
    // Tools → Download Sequences/Lyrics (music-vendor catalog).
    // ContentView-level sheet; downloads land in the show folder.
    var showingMusicBrowser = false
    // Tools → Check Sequence. Sheet is presented at ContentView
    // level (gated on `isSequenceLoaded` because it walks the
    // currently-loaded SequenceElements via the bridge).
    var showingCheckSequence = false
    // Tools → Effect Symbols. Rename / delete symbols and the
    // convert-all-to-effects escape hatch; creating and linking live on
    // the grid's effect menu. Sheet at ContentView level.
    var showingEffectSymbols = false
    // Tools → AI Services. Sheet at ContentView level so the user
    // can configure API keys / models even before opening a sequence.
    var showingAIServices = false
    // Tools → Test. Drives controllers with the shared core test engine.
    // Not gated on isSequenceLoaded — testing lights is a show-setup task
    // that has nothing to do with having a sequence open.
    var showingLightTest = false
    // CLN-1 — Tools → Cleanup File Locations. Sheet previews the
    // external media files that would be swept into the show folder,
    // then executes (non-undoable, matching desktop). Gated on
    // isSequenceLoaded — it walks the loaded sequence's media.
    var showingCleanupFileLocations = false
    // Tools → Find Effect Data (desktop View ▸ Windows ▸ Find Effect
    // Data). Query sheet that walks the loaded SequenceElements for
    // effects matching a type / settings-text / model filter and
    // jumps to the picked result. Gated on isSequenceLoaded.
    var showingFindEffectData = false
    // Tools → Search for Show Folders. Scans a user-picked folder tree
    // for directories containing xlights_rgbeffects.xml and lets the
    // user switch to one. Independent of any open sequence.
    var showingSearchShowFolders = false
    // Tools → User Lyric Dictionary. Editor for the show folder's
    // `user_dictionary` (word → phoneme list) consumed by the core
    // lyric breakdown. Gated on a loaded show folder.
    var showingUserLyricDictionary = false
    // Color Dropper (desktop View ▸ Windows ▸ Color Dropper). When
    // armed, the next tap on a preview samples the node colour under
    // the touch into Recent Colours (one-shot). The eyedropper toolbar
    // button in PreviewControlsOverlay toggles this.
    var colorDropperActive = false
    // Transient banner shown after a dropper sample / miss so the user
    // gets feedback on a surface with no persistent colour-well.
    var colorDropperStatus: String? = nil
    // Node Inspect (desktop layout hover tooltip — node # / channel /
    // controller-port under the cursor). When armed, the next tap on
    // a preview surfaces the node info under the touch as a banner
    // (one-shot). Toolbar button toggles it.
    var nodeInspectActive = false
    var nodeInspectStatus: String? = nil
    // Unified Add Timing Track sheet — replaces the per-call-site
    // confirmationDialogs that used to live in DisplayElementsSheet
    // and the view-selection menu. Any call site that wants to add
    // a timing track flips this; the sheet (presented at
    // ContentView level) handles all the option branches: Empty,
    // fixed interval, metronome, FPP, audio analysis (Onsets /
    // Tempo / Chords), and AI Lyrics.
    var showingAddTimingTrack = false
    /// AUTO-3: set when "Speech to Lyrics…" is chosen from a timing row's
    /// context menu, so the Add-Timing sheet opens pre-selected on AI Lyrics.
    var pendingSpeechToLyricsRowIndex: Int?
    // Tools → Package Sequence. Two-toggle option sheet (Include
    // Audio / Include Videos) then `SequencePackage::Pack` on a
    // background queue; result handed to the system share sheet.
    var showingPackageSequence = false
    // Tools → Export House Preview. Renders the house preview offscreen at a
    // chosen resolution and encodes it to .mp4 (see ExportHousePreviewSheet).
    var showingExportHousePreview = false
    // Tools → Export Audio. Encodes the currently-displayed audio to a
    // user-chosen format (WAV / M4A) and shares it (see ExportAudioSheet).
    var showingExportAudio = false
    // Tools → View Log. Reads the rotating spdlog file in
    // Library/Logs/xLights.log; level + logger + text filters
    // with optional follow-tail.
    var showingLogViewer = false
    // Tools → FPP Connect. Discover FPP instances on the network and
    // upload pre-rendered .fseq files. Gated on show-folder loaded so
    // there's something to render against.
    var showingFPPConnect = false
    // EFX-1 — Tools → Export Effects. Flip to trigger the file-exporter
    // flow in SequencerView. Gated on isSequenceLoaded.
    var exportEffectsRequestToken: Int = 0
    // AI-2 — Tools → Generate AI Image. Flip to present
    // AIImageGenerationSheet in standalone mode.
    var showingStandaloneAIImage = false

    /// Run Check Sequence on a background queue and report progress
    /// while it walks. The bridge's `SequenceChecker` calls back from
    /// the worker thread; the callback hops to MainActor so SwiftUI
    /// state updates happen on the right thread.
    ///
    /// Returns an empty array when no sequence is loaded.
    /// Push the per-check disable flags (desktop CheckSequence prefs)
    /// into the bridge so the next run honours them.
    func setCheckSequenceDisabledOptions(_ options: [String]) {
        document.setCheckSequenceDisabledOptions(options)
    }

    func runSequenceCheckAsync(
        progress: @escaping @MainActor (Int, String) -> Void
    ) async -> [XLCheckSequenceIssue] {
        let doc = document
        return await Task.detached(priority: .userInitiated) {
            return doc.runSequenceCheck { percent, step in
                Task { @MainActor in progress(Int(percent), step) }
            }
        }.value
    }

    /// Move the playhead to `startTimeMS`, locate the row whose model
    /// name matches `modelName` (switching to Master View when not
    /// already showing it — Master is the only view guaranteed to
    /// contain every model), and select the effect at that time on
    /// that row. The grid's `onChange(of: selectedEffect)` then
    /// scrolls the row + timeline into view automatically.
    ///
    /// Returns `true` when an effect was selected. Returns `false`
    /// (caller should fall back to a plain `seekTo`) when:
    /// - `modelName` is empty or no matching row exists in any view;
    /// - no effect at that time matches `effectName` on the row.
    ///
    /// Color Dropper handlers are grouped here too since they share the
    /// preview-interaction surface.

    // Color Dropper — a node colour was sampled under the touch.
    // Push it to Recent Colours, show a brief banner, and disarm the
    // eyedropper (one-shot, matching the desktop dropper).
    func colorDropperSampled(hex: String) {
        XLRecentColors.push(hex)
        colorDropperActive = false
        showColorDropperStatus("Sampled \(hex.uppercased()) → Recent Colors")
    }

    // Color Dropper — the tap missed every node. Keep the eyedropper
    // armed so the user can try again, but tell them what happened.
    func colorDropperMissed() {
        showColorDropperStatus("No model under tap — try again")
    }

    private func showColorDropperStatus(_ text: String) {
        colorDropperStatus = text
        let token = text
        Task { @MainActor in
            try? await Task.sleep(for: .seconds(2))
            if colorDropperStatus == token {
                colorDropperStatus = nil
            }
        }
    }

    // Node Inspect — a node was hit under the tap. Show its number,
    // absolute channel, and controller/port as a banner. Stays armed
    // so the user can probe several nodes; toggle off to dismiss.
    func nodeInspectHit(model: String, node: Int, channel: Int,
                        controller: String, port: String) {
        var text = "\(model) · Node \(node) · Ch \(channel)"
        if !controller.isEmpty {
            text += " · \(controller)"
            if !port.isEmpty { text += " \(port)" }
        }
        showNodeInspectStatus(text)
    }

    func nodeInspectMissed() {
        showNodeInspectStatus("No node under tap — try again")
    }

    private func showNodeInspectStatus(_ text: String) {
        nodeInspectStatus = text
        let token = text
        Task { @MainActor in
            try? await Task.sleep(for: .seconds(4))
            if nodeInspectStatus == token {
                nodeInspectStatus = nil
            }
        }
    }

    @discardableResult
    func jumpToEffect(modelName: String?,
                       effectName: String?,
                       startTimeMS: Int,
                       layerIndex: Int) -> Bool {
        let cleanModel = (modelName ?? "").trimmingCharacters(in: .whitespaces)
        guard !cleanModel.isEmpty else {
            seekTo(ms: max(0, startTimeMS))
            return false
        }

        // Pass 1: try the current view. Submodel / strand rows return
        // their parent model name from `rowModelName`, so a top-level
        // model match catches both. Prefer top-level (lowest nestDepth)
        // to avoid landing on a strand row when the issue is anchored
        // to the model itself.
        if let hit = findEffectRow(matchingModel: cleanModel,
                                    effectName: effectName,
                                    startTimeMS: startTimeMS,
                                    layerIndex: layerIndex) {
            applyEffectSelection(hit)
            return true
        }

        // Pass 2: jump to Master View (index 0) and retry. Master
        // contains every model in the layout; if it's still not
        // there, the sequence references a model that doesn't exist
        // in the current show — surface to the caller.
        if document.currentViewIndex() != 0 {
            document.setCurrentViewIndex(0)
            reloadRows()
            if let hit = findEffectRow(matchingModel: cleanModel,
                                        effectName: effectName,
                                        startTimeMS: startTimeMS,
                                        layerIndex: layerIndex) {
                applyEffectSelection(hit)
                return true
            }
        }

        // Couldn't find the row / effect — at least move the playhead.
        seekTo(ms: max(0, startTimeMS))
        return false
    }

    private struct EffectLocation {
        let rowIndex: Int
        let effectIndex: Int
    }

    private func findEffectRow(matchingModel modelName: String,
                                 effectName: String?,
                                 startTimeMS: Int,
                                 layerIndex: Int) -> EffectLocation? {
        // Prefer the top-level model row (smallest nestDepth) so the
        // selection lands on the canonical row rather than a strand /
        // node child. Within the matching rows, prefer one whose
        // `layerIndex` matches the issue's: when an effect type
        // appears on multiple layers of the same model only one of
        // them is anchored to a real check-sequence issue, and the
        // layer is the only signal that disambiguates them.
        var candidates: [Int] = []
        for row in rows {
            guard row.timing == nil else { continue }
            let rowName = (document.rowModelName(at: Int32(row.id)) as String?) ?? ""
            if rowName == modelName {
                candidates.append(row.id)
            }
        }
        if candidates.isEmpty { return nil }
        candidates.sort { (a, b) in
            let rowA = rows.first(where: { $0.id == a })
            let rowB = rows.first(where: { $0.id == b })
            // 1) shallower nest first (top-level model row before
            //    strands / nodes).
            let nestA = rowA?.nestDepth ?? Int.max
            let nestB = rowB?.nestDepth ?? Int.max
            if nestA != nestB { return nestA < nestB }
            // 2) exact-layer match wins. -1 means the issue isn't
            //    anchored to a layer (rare; treat all layers equal).
            if layerIndex >= 0 {
                let matchA = (rowA?.layerIndex == layerIndex) ? 0 : 1
                let matchB = (rowB?.layerIndex == layerIndex) ? 0 : 1
                if matchA != matchB { return matchA < matchB }
            }
            // 3) deterministic fall-through: earlier-numbered row wins.
            return a < b
        }
        for rowId in candidates {
            guard let row = rows.first(where: { $0.id == rowId }) else { continue }
            // If the issue is anchored to a specific layer, only
            // accept rows on that layer. We leave the candidate
            // sort above in place (instead of pre-filtering) so the
            // diagnostic at the end of the function — fall-back to
            // any matching row — still has something to work with
            // when the layerIndex didn't survive the round trip.
            if layerIndex >= 0 && row.layerIndex != layerIndex { continue }
            // Try to match the exact (effectName, startTimeMS) pair
            // first; fall back to "effect at startTimeMS" if the name
            // is empty or doesn't line up.
            if let name = effectName, !name.isEmpty {
                if let idx = row.effects.firstIndex(where: {
                    $0.startTimeMS == startTimeMS && $0.name == name
                }) {
                    return EffectLocation(rowIndex: rowId, effectIndex: idx)
                }
            }
            if let idx = row.effects.firstIndex(where: { $0.startTimeMS == startTimeMS }) {
                return EffectLocation(rowIndex: rowId, effectIndex: idx)
            }
        }

        // Layer-strict pass found nothing: try again ignoring the
        // layer. Better to land on a same-time / same-name effect on
        // a sibling layer than to silently fail.
        if layerIndex >= 0 {
            for rowId in candidates {
                guard let row = rows.first(where: { $0.id == rowId }) else { continue }
                if let name = effectName, !name.isEmpty {
                    if let idx = row.effects.firstIndex(where: {
                        $0.startTimeMS == startTimeMS && $0.name == name
                    }) {
                        return EffectLocation(rowIndex: rowId, effectIndex: idx)
                    }
                }
                if let idx = row.effects.firstIndex(where: { $0.startTimeMS == startTimeMS }) {
                    return EffectLocation(rowIndex: rowId, effectIndex: idx)
                }
            }
        }
        return nil
    }

    private func applyEffectSelection(_ loc: EffectLocation) {
        selectEffect(rowIndex: loc.rowIndex, effectIndex: loc.effectIndex)
    }

    // Build the Package Logs zip on a background queue. Returned URL
    // points into NSTemporaryDirectory and the caller (share sheet)
    // owns its lifecycle — iOS cleans up tmp anyway, but explicit
    // deletion after the share completes is preferable.
    func packageLogs() async -> URL? {
        let doc = document
        return await Task.detached(priority: .utility) { () -> URL? in
            do {
                return try XLLogPackager.packageLogs(for: doc)
            } catch {
                return nil
            }
        }.value
    }

    // EX-11 Package Sequence. Walks the in-memory sequence + media
    // and emits a self-contained `.xsqz` for sharing with support
    // or another user. Mirrors desktop's Tools → Package Sequence;
    // `SequencePackage::Pack` is shared core.
    struct PackageSequenceResult {
        let url: URL
        let warnings: [String]
    }
    func packageSequence(excludeAudio: Bool,
                         excludeVideos: Bool) async -> PackageSequenceResult? {
        let doc = document
        return await Task.detached(priority: .utility) { () -> PackageSequenceResult? in
            var warningsObj: NSArray? = nil
            do {
                let url = try XLSequencePackager.packageSequence(
                    for: doc,
                    excludeAudio: excludeAudio,
                    excludeVideos: excludeVideos,
                    warnings: &warningsObj)
                let warnings = (warningsObj as? [String]) ?? []
                return PackageSequenceResult(url: url, warnings: warnings)
            } catch {
                return nil
            }
        }.value
    }
    // Save As is a multi-step flow (persist, open exporter, handle
    // errors). The menu command bumps this counter; the SequencerView
    // `.onChange` reacts exactly once per command invocation even if
    // the user hits ⇧⌘S twice back-to-back.
    var saveAsRequestToken: Int = 0
    // Same pattern for Close — surfaces the existing dirty-prompt
    // flow from the view without duplicating the logic.
    var closeRequestToken: Int = 0
    // Same pattern for Revert To → Last Saved. Bumped by the menu
    // command; SequencerView.onChange shows the confirmation dialog.
    var revertRequestToken: Int = 0

    // Active drag snapshot, set by the grid's gesture handlers and
    // consumed by any view that needs to render live drag feedback
    // (cross-row ghost, drag-pill label, live position of the
    // dragged effect). Moving this out of the UIKit canvas lets
    // the Metal grid draw identical feedback during migration.
    var activeDrag: ActiveDrag?

    /// Rendering-relevant subset of what happens during a drag. All
    /// the gesture-internal machinery (scroll suppression, auto-
    /// scroll display link, drag high-water marks for invalidation,
    /// pan translation origin) stays inside the gesture-handling
    /// UIView; only the fields both paths want to paint live show
    /// up here.
    struct ActiveDrag: Equatable {
        enum Kind: Equatable {
            case move, resizeLeft, resizeRight, fadeIn, fadeOut
        }
        let kind: Kind
        let srcRowId: Int
        let effectIndex: Int
        let origStartMS: Int
        let origEndMS: Int
        var liveStartMS: Int
        var liveEndMS: Int
        var liveFadeInSec: Float
        var liveFadeOutSec: Float
        /// `nil` when the drag is hovering over its source row. A
        /// non-nil row id flags a cross-row move; the ghost should
        /// render at that row instead of the source.
        var liveRowId: Int?
        /// True when a cross-row drop would collide with an effect
        /// in the target row — the ghost shows a red tint and
        /// `.ended` cancels the move rather than committing it.
        var liveDropInvalid: Bool
    }

    /// Bumps every time an inspector edit writes a setting. Observed
    /// by the Metal grid so fade-bar widths, bracket colours, etc.
    /// redraw when the user changes a setting without moving /
    /// resizing the effect.
    var inspectorRevision: Int = 0

    // Metadata for the currently selected effect and shared panels.
    // Keys in `blendingMetadata` serialize with the T_ prefix (the panel was
    // historically called "Timing" — desktop renamed it "Blending" without
    // changing the on-disk prefix).
    var selectedEffectMetadata: EffectMetadata?
    var bufferMetadata: EffectMetadata?
    var colorMetadata: EffectMetadata?
    var blendingMetadata: EffectMetadata?

    // Parsed metadata cache per effect name — avoids re-parsing JSON on every selection.
    private var metadataCache: [String: EffectMetadata] = [:]

    // Memory pressure
    /// True when available memory is below the low-memory threshold.
    /// Drives the low-memory banner in the UI.
    var memoryWarning = false
    /// Low memory, or the app going to the background, hit a full render.
    /// Cleared if that render finishes anyway.
    @ObservationIgnored private var renderInterrupted = false {
        didSet {
            if oldValue != renderInterrupted { KeepAwake.set(.renderInterrupted, renderInterrupted) }
        }
    }
    /// The interruption was low memory, which counts toward `maxRenderRestarts`;
    /// going to the background doesn't.
    @ObservationIgnored private var interruptedByMemory = false
    /// Low memory stopped the current full render. It only counts as an
    /// interruption if the render then ends aborted.
    @ObservationIgnored private var memoryHitRender = false
    /// Restarts gave up; a waiting fseq is kept for the user's Render All.
    @ObservationIgnored private var renderGaveUp = false
    /// Memory restarts since a full render last finished, so a show that
    /// doesn't fit isn't retried forever.
    @ObservationIgnored private var renderRestarts = 0
    private static let maxRenderRestarts = 3
    /// How long this sequence's last finished full render took; nil until one
    /// has. Loading its fseq doesn't count, so a re-render could be long.
    @ObservationIgnored private var fullRenderSeconds: TimeInterval?
    @ObservationIgnored private var fullRenderStart: TimeInterval = 0
    /// Renders quicker than this are not worth keeping the iPad awake for.
    private static let quickRenderSeconds: TimeInterval = 30
    @ObservationIgnored private var exportsRunning = 0 {
        didSet { KeepAwake.set(.exporting, exportsRunning > 0) }
    }
    /// The banner saying the sequence doesn't fit the free storage, to take
    /// down once it renders.
    @ObservationIgnored private var storageBannerMessage: String?
    /// The duration that the render started by storageNeedChanged() is for,
    /// until it finishes.
    @ObservationIgnored private var storageRenderMS: Int?
    private static let renderGaveUpMessage =
        "The render keeps being interrupted, most likely by low memory, so some props may stay dark. Close other apps, then tap Render All."

    /// Non-nil when the most recent save skipped the fseq companion
    /// because the in-flight render had been aborted (typically by
    /// memory pressure — `_renderEngine->SignalAbort()` runs from
    /// `HandleMemoryWarning`). Drives a tap-to-dismiss banner the
    /// user can clear once they re-render and re-save.
    var warningBannerMessage: String?

    /// Names an .xmodel import had to change (characters a name
    /// can't have). Shown as a tap-to-dismiss banner in the Layout
    /// Editor window, which doesn't show `warningBannerMessage`.
    var layoutImportNotice: String?
    private static let memoryWarningThresholdMB: Int64 = 256
    private static let memoryRecoveredThresholdMB: Int64 = 384  // hysteresis
    /// Where the fseq goes that a save skipped because the frames were
    /// incomplete. Written when the full render finishes.
    @ObservationIgnored private var pendingFseqPath: String?
    private var memoryPressureSource: DispatchSourceMemoryPressure?
    private var memoryPollTimer: Timer?
    private var memoryWarningObserver: NSObjectProtocol?

    struct EffectSelection: Hashable {
        let rowIndex: Int
        let effectIndex: Int
        let name: String
        let startTimeMS: Int
        let endTimeMS: Int
    }

    private var playbackTimer: Timer?
    private var scrubTimer: Timer?
    private var scrubStartMS: Int = 0
    private var scrubEndMS: Int = 0
    private var renderPollTimer: Timer?
    private var dirtyPollTimer: Timer?
    private var autosaveTimer: Timer?
    /// Change-count snapshot at the last autosave write. Skips
    /// repeat writes when nothing changed between ticks.
    private var lastAutosaveChangeCount: UInt64 = 0
    /// Autosave interval in minutes. 0 disables autosave.
    /// Persisted via `@AppStorage("autosaveIntervalMinutes")`; the
    /// settings UI writes that key and the view model restores it
    /// here so the choice survives relaunch (absent key = 5 min).
    var autosaveIntervalMinutes: Int = {
        UserDefaults.standard.object(forKey: "autosaveIntervalMinutes") == nil
            ? 5 : UserDefaults.standard.integer(forKey: "autosaveIntervalMinutes")
    }()
    private var playbackStartTime: CFAbsoluteTime = 0  // wall clock when play started
    private var playbackStartMS: Int = 0                // sequence position when play started
    /// The wall clock moves the play head instead of the audio: there is no
    /// audio, or the play head was put past the end of it.
    @ObservationIgnored private var clockDrivesPlayhead = false
    // One-shot end-of-range stop for a non-looping jukebox button:
    // the playback timer stops (and blanks outputs) when the head
    // reaches this. Cleared by play()/stop() so it never outlives
    // the playback it was armed for.
    private var playbackStopAtMS: Int? = nil

    struct RowInfo: Identifiable, Equatable {
        let id: Int
        let displayName: String
        let layerIndex: Int
        let isCollapsed: Bool
        let effects: [EffectInfo]
        /// Non-nil iff this row is a timing-element row. Layers inside a
        /// single timing element share the same element name + color index;
        /// only the first layer (layerIndex == 0) renders the active dot
        /// and the element name. Higher layers show "[N] layerName".
        let timing: TimingRowInfo?
        /// Mirror of `Row_Information_Struct.submodel` — true for rows
        /// that live underneath a parent model via ShowStrands().
        let isSubmodel: Bool
        /// Visual indentation depth (0 = top-level model, 1 = direct
        /// submodel / strand, 2 = node row). Matches desktop's
        /// `nestDepth`.
        let nestDepth: Int
        /// -1 for non-strand rows; else the strand index within the
        /// parent model.
        let strandIndex: Int
        /// -1 for non-node rows; else the node index within the parent
        /// strand.
        let nodeIndex: Int
        /// True iff the element has any effects on any of its layers.
        /// Drives the yellow has-effects stripe on the row heading.
        /// Always false for timing / sub-layer rows.
        let hasEffects: Bool
        /// Tag-colour hex string (e.g. "#RRGGBB") or empty when unset.
        /// Drives the small tag-colour chip on the row heading.
        let tagColor: String
        /// Single-colour model mask-colour hex string (e.g. "#RRGGBB") or
        /// empty when the model is not a single-colour string type. Drives
        /// the trailing single-colour swatch chip on the row heading.
        let nodeMaskColor: String
        // The row heading used to ask the document for the six values below on
        // every SwiftUI body evaluation. Two of them take the model manager's
        // mutex and trim strings to look the model up, so a scroll over a large
        // show turned into sustained CPU. They only change when the row list is
        // rebuilt, which is exactly when this struct is built.
        /// True iff this row's element is a ModelGroup.
        let isModelGroup: Bool
        /// Effect-layer count for the row's element (0 for node rows).
        let layerCount: Int
        /// Element-level collapsed flag (distinct from `isCollapsed`, which
        /// mirrors the row struct's own flag).
        let isElementCollapsed: Bool
        /// True iff the row can disclose submodels/strands.
        let canToggleSubmodels: Bool
        /// True iff the row can disclose nodes.
        let canToggleNodes: Bool
        /// Current disclosure state for whichever of the two above applies.
        let showsChildren: Bool
    }

    struct TimingRowInfo: Equatable {
        /// Desktop ColorManager maps colorIndex%5 → cyan/red/green/blue/yellow.
        let colorIndex: Int
        let elementName: String
        /// e.g. "Phrases", "Words", "Phonemes" for lyric layers.
        let layerName: String
        /// Mirror of `TimingElement::GetActive()`. Stored in the
        /// RowInfo diff so a toggle on the header row flips the
        /// equality and propagates through SwiftUI body invalidation —
        /// otherwise the grid's `collectActiveTimingMarkTimes()` would
        /// stay pinned to its stale result until the next scroll/zoom
        /// happened to re-evaluate the body for other reasons.
        let isActive: Bool
    }

    struct EffectInfo: Identifiable, Equatable {
        let id: Int
        let name: String
        let startTimeMS: Int
        let endTimeMS: Int
    }

    // MARK: - Show Folder

    func loadShowFolder(url: URL) {
        loadShowFolder(path: url.path, mediaFolders: mediaFolderPaths)
    }

    /// Load a show folder *temporarily*: same load as `loadShowFolder`,
    /// but the folder is not recorded in the Recent list and the caller
    /// (FolderConfigView) does not write it to `FolderConfig.showFolder`,
    /// so the persisted default and MRU ordering are unchanged. The next
    /// launch restores the previous default. Mirrors desktop's
    /// "Change Temporarily" (`xLightsMain.cpp:894`).
    func loadShowFolderTemporarily(path: String, mediaFolders: [String]) {
        suppressRecentRecording = true
        loadShowFolder(path: path, mediaFolders: mediaFolders)
    }

    /// Load a show folder with optional media folders. Both show folder and
    /// each media folder have their security-scoped bookmarks refreshed via
    /// iPadRenderContext::LoadShowFolder (which calls ObtainAccessToURL for
    /// each) before reading files.
    ///
    /// Phase A re-prompt UX: a stale persisted bookmark (iCloud eviction,
    /// iOS aging out the security-scoped bookmark) silently fails inside
    /// `ObtainAccessToURL`, leaving every subsequent file open broken.
    /// Pre-check here from Swift; any path whose access we can't refresh
    /// is queued for an `AccessRepromptRequest` so the user gets a
    /// `UIDocumentPickerViewController` to re-grant. The C++ load is
    /// deferred until the queue drains; media folders we still can't
    /// access after the re-grant pass are dropped (matches the previous
    /// silent-drop behavior in `iPadRenderContext::LoadShowFolder`).
    ///
    /// The actual work — obtainAccess pre-flight, the C++
    /// iPadRenderContext::LoadShowFolder call, and the recursive .xsq scan
    /// — runs on a detached task. Each step does synchronous file I/O that
    /// blocks on iCloud download for evicted folders; on the main actor
    /// (this method is called from the Done button in FolderConfigView and
    /// from the launch-time .task in XLightsApp), the cumulative time was
    /// exceeding the 5-second 0x8BADF00D watchdog deadline and getting
    /// the app killed. The detach keeps the main actor free while the
    /// load runs, then we hop back to apply state. The method returns
    /// immediately; observers should watch `isShowFolderLoaded`.
    func loadShowFolder(path: String, mediaFolders: [String]) {
        // An open, close or package extract also rebuilds what a load does
        // (the context's models, the open sequence), so wait for those too.
        if loadInFlight || openInFlight || isExtractingPackage {
            print("loadShowFolder: deferring request for \(path) until the current load or open completes")
            pendingLoadRequest = (path, mediaFolders)
            return
        }
        loadInFlight = true
        showLoadStatus = "Loading show folder…"
        showLoadPercent = 5
        // Belt and braces alongside iPadRenderContext's ModelMutationScope: the
        // detached load rebuilds every Model the open sequence references, so a
        // render-dependency sweep against the old ones is wrong on its own
        // terms, not just unsafe. Restarted in finishLoad().
        stopDirtyPolling()
        showFolderPath = path
        mediaFolderPaths = mediaFolders

        Task.detached { [document, weak self] in
            let showOK = XLSequenceDocument.obtainAccess(toPath: path, enforceWritable: false)
            var stale: [(path: String, label: String)] = []
            if !showOK {
                stale.append((path, "show folder"))
            }
            for folder in mediaFolders where !XLSequenceDocument.obtainAccess(toPath: folder, enforceWritable: false) {
                stale.append((folder, "media folder"))
            }

            if stale.isEmpty {
                let loaded = document.loadShowFolder(path, mediaFolders: mediaFolders) { status, percent in
                    Task { @MainActor in self?.setShowLoadProgress(status, Int(percent)) }
                }
                if loaded {
                    // Every bulb lights here: the loading card goes away as soon as this phase ends.
                    await self?.setShowLoadProgress("Finding sequences…", 100)
                }
                let scanned: [SequenceEntry] = loaded ? SequenceScanner.scan(showFolder: path) : []
                await self?.applyLoadResult(loaded: loaded, sequenceFiles: scanned, path: path)
                return
            }

            await self?.queueStaleRepromptsThenReload(stale: stale, path: path, mediaFolders: mediaFolders)
        }
    }

    /// MainActor-side completion handler for a successful (or failed)
    /// detached show-folder load. Lives separately from `loadShowFolder`
    /// so the Task closure only needs to send Sendable values across the
    /// actor boundary.
    private func applyLoadResult(loaded: Bool, sequenceFiles: [SequenceEntry], path: String) async {
        self.isShowFolderLoaded = loaded
        refreshLayoutLock()
        self.sequenceFiles = sequenceFiles
        if loaded {
            // The show load runs detached so it is off the first-frame path,
            // but it is what the user actually waits for before the app is
            // usable — record it separately, and stamp the show's size so a
            // slow report can be correlated against it.
            LaunchTiming.markPostLaunch("show-folder-loaded")
            document.writeShowStatsSidecar()
            LaunchTiming.flushSidecar()
            // Temporary switches don't pollute the MRU or the persisted
            // default — only ordinary loads do.
            if suppressRecentRecording {
                temporaryShowFolderActive = true
            } else {
                RecentShowFolders.record(path: path)
                temporaryShowFolderActive = false
            }
            await maybeAutoUpdateFromBaseShowFolder()
            // A layout autosave this device wrote that differs from the
            // show file means a previous session ended with unsaved
            // layout edits. Offer it back, as desktop does at load.
            // Checked after the load because the check needs the show
            // directory; accepting reloads with the recovered file.
            let layoutOffer = document.checkLayoutAutosave()
            pendingLayoutAutosave = layoutOffer.kind == .noOffer ? nil : layoutOffer
            // Conflicted copies a sync client left of the show files. Not
            // while the autosave question is up; the next load offers them.
            conflictedCopyOffers = pendingLayoutAutosave == nil ? ConflictedCopyOffer.load(document) : []
            showConflictedCopies = !conflictedCopyOffers.isEmpty
            // Layout edits can happen with no sequence open, so the
            // autosave timer starts with the show folder, not the .xsq.
            startAutosaveTimer()
            startPresenceTimer()
            // Desktop's backup-on-launch (TabSetup.cpp DoBackup(false, true)),
            // opt-in here. Fire-and-forget off the main actor; the _OnStart
            // suffix marks the run just as desktop does.
            if !didBackupOnOpen && UserDefaults.standard.bool(forKey: "backupOnLaunch") {
                didBackupOnOpen = true
                Task.detached {
                    _ = XLSequenceDocument.obtainAccess(toPath: path, enforceWritable: true)
                    _ = try? ShowFolderBackup.createBackup(showFolder: path, forceAllFiles: false, onStart: true)
                }
            }
        }
        suppressRecentRecording = false
        finishLoad()
    }

    private func maybeAutoUpdateFromBaseShowFolder() async {
        // In a collaboration session the layout is the session's, not the
        // base folder's.
        guard document.autoUpdateFromBaseShowDirectory(),
              document.baseShowDirectory() != nil,
              !document.isLayoutLocked(),
              !collab.inSession else { return }
        setShowLoadProgress("Updating from base show folder…", 100)
        // updateFromBaseShowDirectory does heavy synchronous C++ work —
        // OutputManager/ModelManager/ViewObjectManager::MergeFromBase plus
        // security-scoped access on the base folder and every referenced mesh
        // file (which can stall on iCloud). Running it on the main actor blew
        // the 0x8BADF00D watchdog (crash buckets eadd8ba5e8 / b9698800b5), so
        // detach it the same way loadShowFolder detaches the initial load. The
        // load's in-flight guard is still held (applyLoadResult awaits us), so
        // a coalesced reload can't race this on the C++ context. Unpack the
        // result dictionary and save inside the detached task so only a
        // Sendable tuple crosses back to the main actor.
        let outcome = await Task.detached { [document] () -> (error: String?, needsReselect: Bool) in
            // skippingUnchanged: the base folder is usually untouched
            // between opens, so the controller merge is skipped when its
            // base file hasn't moved. The bridge saves what it merged,
            // including the checkpoint that makes the skip work.
            let result = document.updateFromBaseShowDirectory(skippingUnchanged: true)
            if let error = result["error"] as? String {
                return (error, result["needsReselect"] as? Bool ?? false)
            }
            return (nil, false)
        }.value
        if let error = outcome.error {
            // No UI context to prompt from here — defer to FolderConfigView via FolderConfig so the user can recover on next open.
            if outcome.needsReselect {
                FolderConfig.pendingBaseDirReselectMessage = error
            }
            print("auto base-folder update skipped: \(error)")
        }
    }

    /// Flip the in-flight guard off and fire any pending coalesced request.
    /// Called at the terminal points of the load flow: a successful or
    /// failed `applyLoadResult`, or `queueStaleRepromptsThenReload` (where
    /// the C++ load never ran because we detected a stale bookmark before
    /// touching `iPadRenderContext`). The re-prompt branch's eventual
    /// re-call into `loadShowFolder` is a fresh request, so it's safe to
    /// release the guard here.
    private func finishLoad() {
        loadInFlight = false
        if isSequenceLoaded {
            startDirtyPolling()
        }
        runPendingLoadIfIdle()
    }

    /// Fire the coalesced `pendingLoadRequest` once no load, open or package
    /// extract holds the document.
    private func runPendingLoadIfIdle() {
        guard !loadInFlight, !openInFlight, !isExtractingPackage,
              let pending = pendingLoadRequest else { return }
        pendingLoadRequest = nil
        loadShowFolder(path: pending.path, mediaFolders: pending.mediaFolders)
    }

    /// MainActor-side handler for the stale-bookmark branch: surfaces the
    /// re-prompt sheets, then on completion re-enters `loadShowFolder` so
    /// the second pass picks up the freshly-granted bookmarks (and detaches
    /// again for its own heavy work).
    private func queueStaleRepromptsThenReload(
        stale: [(path: String, label: String)],
        path: String,
        mediaFolders: [String]
    ) {
        for entry in stale {
            enqueueAccessReprompt(label: entry.label, originalPath: entry.path, pickPath: entry.path)
        }
        awaitingShowFolderAccess = true
        afterAccessQueueEmpty = { [weak self] in
            guard let self else { return }
            // After the re-grant pass: if the show folder is still not
            // accessible (user skipped, picked a different folder),
            // leave the app un-loaded so ContentView keeps showing the
            // setup affordance. Otherwise re-enter loadShowFolder, which
            // detaches the heavy work again. Media folders the user
            // still hasn't granted are dropped to match the previous
            // silent-drop behavior in iPadRenderContext::LoadShowFolder.
            guard XLSequenceDocument.obtainAccess(toPath: path, enforceWritable: false) else {
                self.isShowFolderLoaded = false
                return
            }
            let surviving = mediaFolders.filter {
                XLSequenceDocument.obtainAccess(toPath: $0, enforceWritable: false)
            }
            self.loadShowFolder(path: path, mediaFolders: surviving)
        }
        runNextAccessReprompt()
        // The C++ side never ran on this branch (stale paths blocked the
        // detached task before reaching `document.loadShowFolder`), so the
        // guard can be released now. The re-prompt callback's eventual
        // `loadShowFolder` re-entry will set it again.
        finishLoad()
    }

    /// Attempt to load the persisted show folder at app startup, once per
    /// launch: a second main window must not load it again over the changes
    /// made since.
    /// Returns true if a show folder is configured (and a load is being
    /// kicked off). Since the load itself runs on a detached task,
    /// `isShowFolderLoaded` is generally still false at the moment this
    /// returns — callers should observe `viewModel.isShowFolderLoaded`
    /// with `.onChange` to react to completion.
    @discardableResult
    func restorePersistedShowFolder() -> Bool {
        guard !didTryRestore else { return false }
        didTryRestore = true
        guard let path = FolderConfig.showFolder else { return false }
        let mediaFolders = FolderConfig.mediaFolders
        loadShowFolder(path: path, mediaFolders: mediaFolders)
        return true
    }

    // MARK: - Access re-prompt queue

    private func enqueueAccessReprompt(label: String, originalPath: String, pickPath: String) {
        accessRepromptQueue.append(AccessRepromptRequest(
            label: label,
            originalPath: originalPath,
            pickPath: pickPath))
    }

    private func runNextAccessReprompt() {
        if accessReprompt != nil { return }   // sheet still showing
        if let next = accessRepromptQueue.first {
            accessRepromptQueue.removeFirst()
            accessReprompt = next
        } else {
            // Cleared here rather than in the load's callback, which a
            // sequence-file re-prompt can replace.
            awaitingShowFolderAccess = false
            let cb = afterAccessQueueEmpty
            afterAccessQueueEmpty = nil
            cb?()
        }
    }

    /// Called by `AccessRepromptSheet` when the user picks a folder.
    /// We register a fresh bookmark for the picked URL via
    /// `obtainAccess(toPath:)` (which writes the persisted bookmark
    /// keyed by path), then advance the queue. The deferred operation
    /// (in `afterAccessQueueEmpty`) re-checks access for its original
    /// paths and proceeds with whatever now resolves.
    func acceptReprompt(pickedURL: URL) {
        // Picker URL carries an active security scope; calling
        // obtainAccess records a persistent bookmark so future launches
        // can resolve it. iOS grants children of a picked folder
        // transitively, so picking the parent restores access to a
        // previously-stale sequence file as well.
        _ = XLSequenceDocument.obtainAccess(toPath: pickedURL.path,
                                             enforceWritable: false)
        FolderConfig.registerBookmark(from: pickedURL)
        accessReprompt = nil
        runNextAccessReprompt()
    }

    /// Called when the user dismisses the re-grant sheet (Skip /
    /// swipe-down). The deferred operation runs anyway and decides
    /// what to do with the still-stale path — typically log + drop or
    /// leave the app un-loaded so ContentView keeps showing the setup
    /// affordance.
    func cancelReprompt() {
        accessReprompt = nil
        runNextAccessReprompt()
    }

    // MARK: - Sequence

    enum NewSequenceOutcome {
        case created
        /// Another load, open or close holds the document; nothing was written.
        case busy
        case failed
    }

    /// Create a fresh sequence on disk and load it as the active
    /// document (E-2). Matches the desktop New wizard's output —
    /// `type` is one of "Media" / "Animation" / "Effect";
    /// `mediaPath` is used for Media sequences only.
    @discardableResult
    func newSequence(type: String,
                      mediaPath: String,
                      durationMS: Int,
                      frameMS: Int,
                      savePath: String) async -> NewSequenceOutcome {
        if isBusyLoading {
            print("newSequence: ignoring create of \(savePath) while the document is busy")
            return .busy
        }
        openInFlight = true
        defer { openInFlight = false }
        // Heavy: the bridge closes the current sequence (AbortRender can
        // block up to 60s draining in-flight render jobs), saves the new
        // .xsq, then runs the full open chain. On the main actor this was
        // blowing the 0x8BADF00D watchdog. Detach it; the guard above is
        // held across the await so an open can't race the C++ context.
        let ok = await Task.detached { [document] in
            document.newSequence(
                atPath: savePath,
                type: type,
                mediaPath: mediaPath,
                durationMS: Int32(clamping: durationMS),
                frameMS: Int32(clamping: frameMS))
        }.value
        if ok {
            isSequenceLoaded = true
            isDirty = false
            isReadOnly = false
            sequenceName = document.sequenceName()
            sequenceDurationMS = Int(document.sequenceDurationMS())
            refreshTimelineExtent()
            frameIntervalMS = Int(document.frameIntervalMS())
            hasAudio = document.hasAudio()
            reloadAltTracks()
            reloadRows()
            reloadTagPositions()
            syncClipboardFromPasteboard()   // B99
            loadAvailableEffects()
            loadWaveform(startMS: 0, endMS: sequenceDurationMS)
            startBackgroundRender()
            startDirtyPolling()
            scheduleBrokenMediaScan()
            RecentSequences.record(path: savePath, forShowFolder: showFolderPath)
        }
        return ok ? .created : .failed
    }

    /// `checkPresence: false` for reopening the sequence that was just
    /// open here (revert, restore), which should not ask again.
    func openSequence(path: String, forceRender: Bool = false, checkPresence: Bool = true) {
        // Phase A re-prompt UX: pre-check the sequence file's
        // security-scoped bookmark from Swift. Stale bookmark =>
        // queue a re-pick of the parent folder (iOS grants child
        // access transitively). The actual `document.openSequence`
        // call is deferred until the user re-grants.
        //
        // `obtainAccess` resolves the bookmark synchronously and can stall
        // (e.g. right after an iCloud download settles) long enough to trip
        // the 0x8BADF00D main-thread watchdog, so run the pre-check off the
        // main actor and branch back on main. Mirrors performOpenSequence's
        // detach.
        prepareToOpen(path)
        Task { [weak self] in
            guard let self else { return }
            defer { self.endPreparing(path) }
            let granted = await Task.detached {
                XLSequenceDocument.obtainAccess(toPath: path, enforceWritable: false)
            }.value
            if !granted {
                let parent = (path as NSString).deletingLastPathComponent
                self.enqueueAccessReprompt(label: "sequence file",
                                            originalPath: path,
                                            pickPath: parent)
                self.sequenceAwaitingAccess = path
                self.afterAccessQueueEmpty = { [weak self] in
                    guard let self, self.sequenceAwaitingAccess == path else { return }
                    self.sequenceAwaitingAccess = nil
                    self.prepareToOpen(path)
                    Task {
                        defer { self.endPreparing(path) }
                        let ok = await Task.detached {
                            XLSequenceDocument.obtainAccess(toPath: path, enforceWritable: false)
                        }.value
                        guard ok else {
                            self.openErrorMessage = "Couldn't open \((path as NSString).lastPathComponent). "
                                + "xLights has no access to its folder."
                            return
                        }
                        self.performOpenSequence(path: path, forceRender: forceRender)
                    }
                }
                self.runNextAccessReprompt()
                return
            }
            // Someone else sharing the show folder has it open: ask first.
            // Batch render (forceRender) never prompts.
            if checkPresence && !forceRender, let show = self.showFolderPath, !show.isEmpty {
                let warning = await Task.detached {
                    XLSequenceDocument.presenceSequenceOpenWarning(showFolder: show, sequencePath: path)
                }.value
                if let warning {
                    self.pendingPresenceOpen = PresenceOpenWarning(path: path, message: warning)
                    return
                }
            }
            self.performOpenSequence(path: path, forceRender: forceRender)
        }
    }

    /// A newer file takes the place of a sequence that waits for an answer.
    func dropWaitingOpens() {
        pendingPresenceOpen = nil
        sequenceAwaitingAccess = nil
    }

    /// The user chose to open a sequence someone else has open.
    func openDespitePresence(_ warning: PresenceOpenWarning, readOnly: Bool) {
        pendingPresenceOpen = nil
        performOpenSequence(path: warning.path, forceRender: false, forceReadOnly: readOnly)
    }

    private func performOpenSequence(path: String, forceRender: Bool, forceReadOnly: Bool = false) {
        if openInFlight || isExtractingPackage {
            print("performOpenSequence: ignoring concurrent open of \(path)")
            return
        }
        openInFlight = true
        openingPath = path
        closedSequences += 1

        // The bridge's openSequence closes the current sequence first, on the
        // detached thread below — which destroys the Elements and reallocates
        // the seq data that everything here still points at. Quiesce the
        // readers first, exactly as closeSequence() does: playback/output and
        // the poll timers run on the main runloop and call into the document,
        // and the grid's body reads it unconditionally. Dropping
        // isSequenceLoaded swaps the sequencer out for the picker until
        // applyOpenResult sets it back, so no view can reach a half-closed
        // document. It also leaves the UI honest when the open fails — the old
        // sequence is gone by then either way.
        if isOutputting { toggleOutput() }
        stopPlayback()
        stopDirtyPolling()
        stopAutosaveTimer()
        cancelBackgroundRender()
        isRenderDone = false
        isSequenceLoaded = false
        dropAudioNotReadBanner()
        dropPendingFseq(Self.fseqClosedMessage)
        resetRenderInterruption()
        setRows([])

        // Heavy: full .xsq XML parse + audio decode in the bridge.
        // On the main actor this was tripping the 0x8BADF00D
        // scene-update watchdog when `handleIncomingSequenceURL`
        // delivered a file URL during a SwiftUI scene phase change.
        // Detach the parse; apply state on the main hop. Mirrors the
        // existing `loadShowFolder` detach pattern.
        Task.detached { [document, weak self] in
            let opened = document.openSequence(path)
            // Resolved here rather than in applyOpenResult: obtainAccess blocks
            // on bookmark resolution (and can wait on an iCloud materialisation),
            // which tripped the 0x8BADF00D watchdog once applyOpenResult had
            // hopped back to the main actor.
            let readOnly = opened ? (forceReadOnly || SequencerViewModel.detectReadOnly(path: path)) : false
            // FSEQ short-circuit: if the user has the feature on and a
            // matching .fseq exists, skip the render and load frame data
            // straight from disk. On any mismatch (stale, wrong shape,
            // missing) we fall through to the normal background render.
            // `forceRender` (used by Batch Render) bypasses the
            // short-circuit so we always re-render against the current
            // layout regardless of any cached fseq. Done here, not on the
            // main actor: reading every frame of a large fseq tripped the
            // 0x8BADF00D watchdog.
            var fseqLoaded = false
            if opened, !forceRender, let fseqPath = FolderConfig.fseqPath(forXsq: path) {
                fseqLoaded = document.tryLoadFseq(fseqPath: fseqPath, xsqPath: path)
            }
            // Canvas mode renders over the frames in the fseq, so it needs them
            // even when a render is coming.
            if opened, !fseqLoaded, let fseqPath = FolderConfig.fseqPath(forXsq: path) {
                _ = document.loadCanvasFrames(fseqPath: fseqPath)
            }
            await self?.applyOpenResult(opened: opened, path: path, readOnly: readOnly, fseqLoaded: fseqLoaded)
        }
    }

    /// Decide whether a just-opened sequence is read-only. We ask for
    /// writable access (refreshes the persistent bookmark with a
    /// write-scope) and fall back to FileManager's writability check.
    /// A sequence opened from a write-protected provider, a locked
    /// iCloud item, or a download that only granted read scope lands
    /// here and Save is disabled until the user Saves As elsewhere.
    /// `nonisolated` so the open path can resolve this off the main actor —
    /// it touches no instance state.
    private nonisolated static func detectReadOnly(path: String) -> Bool {
        guard !path.isEmpty else { return false }
        let writable = XLSequenceDocument.obtainAccess(toPath: path, enforceWritable: true)
        if !writable { return true }
        return !FileManager.default.isWritableFile(atPath: path)
    }

    private func applyOpenResult(opened: Bool, path: String, readOnly: Bool, fseqLoaded: Bool) {
        defer {
            openInFlight = false
            openingPath = nil
        }
        guard opened else {
            // performOpenSequence has already closed the one before it.
            isDirty = false
            sequenceName = nil
            hasAudio = false
            openErrorMessage = Self.openFailedMessage(path)
            return
        }

        isSequenceLoaded = true
        isDirty = false
        isReadOnly = readOnly
        sequenceName = document.sequenceName()
        sequenceDurationMS = Int(document.sequenceDurationMS())
        refreshTimelineExtent()
        frameIntervalMS = Int(document.frameIntervalMS())
        hasAudio = document.hasAudio()
        reloadAltTracks()
        reloadRows()
        reloadTagPositions()
        reloadSongStructure()           // #6268
        reloadPresets()                 // PRE-1
        syncClipboardFromPasteboard()   // B99
        loadAvailableEffects()
        // Initial load uses a modest sample count; grid re-requests
        // a higher-resolution waveform once it knows the zoom level
        // via `refreshWaveformForZoom`.
        loadWaveform(startMS: 0, endMS: sequenceDurationMS)
        if fseqLoaded {
            isRendering = false
            isRenderDone = true
        } else {
            startBackgroundRender()
        }
        startDirtyPolling()
        // Scan for missing media on open — the full render pass
        // populates the media cache which the scan walks. We run
        // the scan on a utility queue after a short delay so the
        // cache has settled, then hop back to main to update the
        // banner count. Keeps the open path from blocking on I/O.
        scheduleBrokenMediaScan()
        // E-5 — push to the Recent list (scoped to the current
        // show folder) so the next visit to the picker surfaces
        // it. Different show folders keep independent lists.
        RecentSequences.record(path: path, forShowFolder: showFolderPath)
        // E-6 — begin autosave writes for this session. The
        // recovery prompt (when the `.xbkp` is newer than the
        // `.xsq`) is presented by the UI shell after open.
        startAutosaveTimer()
        checkMissingModelsAfterOpen()
    }

    /// Mirrors desktop `CheckForValidModels` — after a sequence
    /// loads, look for ELEMENT_TYPE_MODEL elements whose target
    /// model isn't in the show's `ModelManager`. If any carry
    /// effects, raise a prompt so the user can rename-with-alias or
    /// delete each one. Models that auto-remap via an existing
    /// "oldname:" alias are already filtered out by the bridge.
    private func checkMissingModelsAfterOpen() {
        let missing = document.missingModelNamesWithEffects() as [String]
        let autoMapped = document.autoMappedModelRenames() as [String]
        if missing.isEmpty {
            if !autoMapped.isEmpty {
                renamedModelsNotice = "Some models in this sequence were renamed in the layout since it was saved. Their rows were renamed to match:\n\n"
                    + autoMapped.joined(separator: "\n") + "\n\nSave the sequence to keep the new names."
            }
            return
        }
        missingModelPrompt = MissingModelPrompt(originalNames: missing, autoMapped: autoMapped)
    }

    /// Apply each user decision from `MissingModelAliasSheet`. Renames
    /// that opt into "add alias" also persist the alias to the show
    /// layout via the bridge's `MarkLayoutModelDirty` plumbing; we
    /// call `saveLayoutChanges` once at the end so the rgbeffects XML
    /// is rewritten atomically.
    func applyMissingModelDecisions(_ decisions: [(originalName: String, action: MissingModelDecision)]) {
        var aliasAdded = false
        for entry in decisions {
            switch entry.action {
            case .rename(let target, let addAlias):
                _ = document.resolveMissingModel(entry.originalName,
                                                byRenameTo: target,
                                                addAlias: addAlias)
                if addAlias { aliasAdded = true }
            case .delete:
                _ = document.resolveMissingModel(entry.originalName,
                                                byDelete: true)
            }
        }
        if aliasAdded {
            _ = document.saveLayoutChanges()
        }
        missingModelPrompt = nil
        reloadRows()
    }

    /// Dismiss the prompt without applying any decisions — the
    /// sequence stays in its as-loaded state, so the affected rows
    /// stay visible but with no resolvable model. Matches desktop's
    /// behaviour when the user cancels the mismatch dialog.
    func cancelMissingModelPrompt() {
        missingModelPrompt = nil
    }

    /// Open an `.xsqz` / `.zip` / `.piz` sequence package. The bridge
    /// extracts into a temp dir, swaps the show folder to it, and opens
    /// the inner `.xsq`. On save, the bridge re-packs the temp dir
    /// back into the original `.xsqz` — see
    /// `XLSequenceDocument.openPackagedSequence(atPath:)` for the
    /// lifecycle details.
    ///
    /// Extraction is dispatched off the main queue because even
    /// modest packages with embedded media can take seconds to
    /// unzip, and the main queue is the SwiftUI update thread.
    /// `isExtractingPackage` flips to true for the duration so UI
    /// shells can show a progress affordance.
    ///
    /// `sandboxPath` is a copy in a scratch folder made for this open;
    /// closing the sequence, or failing to open it, removes that folder.
    /// `originalURL` is the user-tapped URL we
    /// should copy back to on save — iCloud Drive / external items
    /// need this round-trip because their path-based filesystem
    /// access is denied without special entitlements.
    /// `discardingChanges`: the user chose to drop those of the open sequence,
    /// and `discardingLayout` those of the layout and controllers.
    func openPackagedSequence(sandboxPath: String, originalURL: URL?,
                              discardingChanges: Bool = false, discardingLayout: Bool = false) {
        let incomingDir = URL(fileURLWithPath: sandboxPath).deletingLastPathComponent()
        guard !isExtractingPackage, !openInFlight else {
            print("openPackagedSequence: ignoring \(sandboxPath) while the document is busy")
            try? FileManager.default.removeItem(at: incomingDir)
            return
        }
        isExtractingPackage = true

        Task {
            // Before the open sequence is closed, so that a package that
            // can't be read leaves it as it is.
            let extracted = await Task.detached(priority: .userInitiated) { [document] in
                document.extractPackage(atPath: sandboxPath)
            }.value
            // Another window or someone in the session can have changed the
            // open sequence or the layout meanwhile.
            var changed: String?
            if extracted && !discardingChanges && checkDirtyNow() {
                changed = "the open sequence was changed"
            } else if extracted && !discardingLayout && hasUnsavedLayoutOfOwnShow {
                changed = "the layout or controllers were changed"
            }
            guard extracted, changed == nil else {
                document.dropExtractedPackage()
                try? FileManager.default.removeItem(at: incomingDir)
                isExtractingPackage = false
                openErrorMessage = changed.map {
                    "\((sandboxPath as NSString).lastPathComponent) was not opened, because \($0) in the meantime. "
                        + "Open it again to choose what to do with the changes."
                } ?? Self.openFailedMessage(sandboxPath)
                return
            }
            // Playback, the timers and the grid read the open sequence, which
            // the bridge would close on another thread.
            if isSequenceLoaded { await closeSequence() }
            openExtractedPackage(sandboxPath: sandboxPath, originalURL: originalURL)
        }
    }

    private func openExtractedPackage(sandboxPath: String, originalURL: URL?) {
        // Remember the book-ending info so `saveSequence` can copy
        // the freshly-repacked sandbox file back to the original URL
        // and `closeSequence` can wipe the sandbox scratch dir.
        packageOriginalURL = originalURL
        packageCopyBackFailed = false
        packageSandboxDir = URL(fileURLWithPath: sandboxPath).deletingLastPathComponent()

        let doc = document
        let path = sandboxPath
        DispatchQueue.global(qos: .userInitiated).async { [weak self] in
            let ok = doc.openPackagedSequence(atPath: path)
            if ok, let fseqPath = FolderConfig.fseqPath(forXsq: doc.currentSequencePath()) {
                _ = doc.loadCanvasFrames(fseqPath: fseqPath)
            }
            DispatchQueue.main.async { [weak self] in
                guard let self else { return }
                if !ok {
                    Task {
                        // Nothing is open now; this removes the incoming copy.
                        await self.closeSequence()
                        self.isExtractingPackage = false
                        self.openErrorMessage = Self.openFailedMessage(path)
                    }
                    return
                }
                self.isRenderDone = false
                self.dropPendingFseq(Self.fseqClosedMessage)
                self.resetRenderInterruption()

                // Same post-open wire-up as `openSequence` —
                // identical semantics once the bridge has the
                // inner `.xsq` loaded. If the two paths ever
                // grow more shared work than differs, refactor
                // the body into a `finishSequenceLoaded` helper.
                //
                // Flip `isShowFolderLoaded` true here even when the
                // user hadn't configured a show folder yet (fresh
                // install / App-Store-review case). The bridge's
                // context is now pointing at the extracted temp
                // dir, which is a valid self-contained show folder.
                // Without this the ContentView keeps rendering
                // ShowFolderSetupView forever because the sequencer
                // branch is gated behind isShowFolderLoaded.
                // Mirror the bridge's show-dir path into
                // showFolderPath so any UI that displays the
                // current show folder shows something sensible
                // during the package session.
                let folder = self.document.showFolderPath()
                self.packageShow = PackageShow(folder: folder,
                                               replacedFolder: self.showFolderPath,
                                               replacedWasLoaded: self.isShowFolderLoaded)
                self.showFolderPath = folder
                self.isShowFolderLoaded = true
                self.isSequenceLoaded = true
                self.isDirty = false
                self.isReadOnly = false
                self.sequenceName = self.document.sequenceName()
                self.sequenceDurationMS = Int(self.document.sequenceDurationMS())
                self.refreshTimelineExtent()
                self.frameIntervalMS = Int(self.document.frameIntervalMS())
                self.hasAudio = self.document.hasAudio()
                self.reloadAltTracks()
                self.reloadRows()
                self.reloadTagPositions()
                self.syncClipboardFromPasteboard()
                self.loadAvailableEffects()
                self.loadWaveform(startMS: 0, endMS: self.sequenceDurationMS)
                self.startBackgroundRender()
                self.startDirtyPolling()
                self.scheduleBrokenMediaScan()
                // Packaged sequences are deliberately NOT added to
                // recents. They're typically one-shot vendor /
                // downloaded `.xsqz` files outside the user's show
                // folder, the sandbox copy is wiped on close, and
                // the original Files-provider URL's bookmark is not
                // reliably reusable cold. Cluttering "Recent" with
                // entries that can't be re-opened is worse than
                // making the user re-tap from Files.
                self.startAutosaveTimer()
                self.checkMissingModelsAfterOpen()
                // Last: this starts a show folder load that was waiting, which
                // changes the folders read above.
                self.isExtractingPackage = false
            }
        }
    }

    /// Schedule a media-inventory walk to populate `brokenMediaCount`.
    /// Runs 750 ms after call so the initial render has populated
    /// every referenced entry's cache slot (GetAllMediaPaths reads
    /// the cache, not the settings map).
    private func scheduleBrokenMediaScan() {
        brokenMediaCount = 0
        let doc = document
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.75) { [weak self] in
            guard let self, self.isSequenceLoaded else { return }
            DispatchQueue.global(qos: .utility).async {
                let inv = doc.mediaInventoryInSequence()
                let broken = inv.reduce(0) { acc, dict -> Int in
                    let b = (dict["isBroken"] as? NSNumber)?.boolValue ?? false
                    return acc + (b ? 1 : 0)
                }
                DispatchQueue.main.async { [weak self] in
                    self?.brokenMediaCount = broken
                }
            }
        }
    }

    // MARK: - Save / dirty tracking (E-1)

    /// Attempt to write the sequence to its current on-disk path.
    /// Returns true on success. Failed writes leave `isDirty`
    /// alone — the user keeps their unsaved changes and can retry.
    @discardableResult
    /// Change the sequence's frame interval, then run desktop's
    /// save / close / reopen cycle (`SeqSettingsDialog.cpp:2064-2072`).
    /// The reopen is not cosmetic: `SequenceElements` rounds every
    /// effect's start and end to the frame period as it loads
    /// (`SequenceElements.cpp:689-692`) and drops any that collapse, so
    /// this is what actually moves effects onto the new grid. Without
    /// it the sequence keeps off-grid effect times that disagree with
    /// its own declared interval.
    func changeFrameInterval(to frameMS: Int) async -> Bool {
        guard isSequenceLoaded, !isReadOnly else { return false }
        let path = document.currentSequencePath()
        guard !path.isEmpty else { return false }
        guard document.setFrameIntervalMS(Int32(frameMS)) else { return false }

        // Packaged (`.xsqz`) sequences can't be reopened by their
        // `currentSequencePath()`: that is the extracted `.xsq` inside
        // the package sandbox dir, which `closeSequence` deletes. Stash
        // the just-repacked package somewhere the teardown doesn't
        // reach and reopen from there, the same way a Files tap does.
        if document.isPackagedSequence() {
            let originalURL = packageOriginalURL
            guard saveSequence() else { return false }
            let pkgPath = document.packagePath()
            guard !pkgPath.isEmpty,
                  let stashed = stashPackageForReopen(atPath: pkgPath) else { return false }
            await closeSequence()
            openPackagedSequence(sandboxPath: stashed.path, originalURL: originalURL)
            return true
        }

        guard saveSequence() else { return false }
        await closeSequence()
        openSequence(path: path)
        return true
    }

    /// Copy a package out of the sandbox dir `closeSequence` wipes into
    /// a fresh scratch dir, so a close/reopen cycle has something to
    /// reopen. The new dir becomes the package sandbox dir on reopen
    /// and is cleaned up by the next close.
    private func stashPackageForReopen(atPath pkgPath: String) -> URL? {
        let fm = FileManager.default
        let dir = fm.temporaryDirectory
            .appendingPathComponent("xsqz-reopen-\(UUID().uuidString)", isDirectory: true)
        let dest = dir.appendingPathComponent((pkgPath as NSString).lastPathComponent)
        do {
            try fm.createDirectory(at: dir, withIntermediateDirectories: true)
            try fm.copyItem(at: URL(fileURLWithPath: pkgPath), to: dest)
        } catch {
            print("changeFrameInterval: could not stage \(pkgPath) for reopen: \(error)")
            try? fm.removeItem(at: dir)
            return nil
        }
        return dest
    }

    /// `interactive: false` is for saves nobody asked for (the scene
    /// closing). Those never overwrite a sequence someone else changed:
    /// the edits go to the autosave backup and the next explicit save
    /// asks. An interactive save raises `saveConflict` instead.
    func saveSequence(interactive: Bool = true) -> Bool {
        guard isSequenceLoaded else { return false }
        // Read-only sequences can't be written back; the user must
        // Save As to a writable location. Mirrors desktop's
        // readOnlyMode gate on the Save path.
        if isReadOnly { return false }
        // A collaboration client's copy came from the host, who saves the
        // sequence; the client can only save a copy.
        if collab.blocksPlainSave {
            if interactive { saveAsRequestToken &+= 1 }
            return false
        }
        if let changed = document.changedSequenceFileName() {
            if interactive {
                saveConflict = ShowFileSaveConflict(kind: .sequence, fileNames: [changed])
            } else {
                print("saveSequence: \(changed) was changed by someone else; automatic save wrote the autosave backup instead")
                _ = document.writeAutosaveBackup()
            }
            return false
        }
        return writeSequence(overwritingExternalChanges: false)
    }

    private func writeSequence(overwritingExternalChanges: Bool) -> Bool {
        guard isSequenceLoaded else { return false }
        // Playback + scrub mutate state the writer reads; pause
        // before writing so the XML snapshot is stable.
        if isPlaying { pause() }
        if isScrubbing { stopScrub() }
        let path = document.currentSequencePath()
        // The core does the write as one NSFileCoordinator-coordinated
        // replace (ShowFileGuard). Don't wrap it in another coordination of
        // the same file: a nested coordinated write on one thread hangs.
        let ok = overwritingExternalChanges
            ? document.saveSequenceOverwritingExternalChanges()
            : document.saveSequence()
        if ok {
            // For Files-provider `.xsqz` opens: the bridge just
            // repacked the sandbox copy. Copy it back to the
            // original URL (iCloud Drive / external provider) so
            // the user's edits land in the file they actually
            // tapped. Uses URL-based APIs + NSFileCoordinator so
            // the security scope on the original URL (re-resolved
            // from the persistent bookmark) is honoured. A failure
            // here is a genuine save failure — surface it by
            // flipping `ok` false so isDirty stays set and the
            // caller knows.
            if let originalURL = packageOriginalURL,
               document.isPackagedSequence() {
                let sandboxPkgPath = document.packagePath()
                if sandboxPkgPath.isEmpty { return false }
                let sandboxURL = URL(fileURLWithPath: sandboxPkgPath)
                if !copySandboxBackToOriginal(sandboxURL: sandboxURL,
                                               originalURL: originalURL) {
                    packageCopyBackFailed = true
                    return false
                }
            }
            packageCopyBackFailed = false
            isDirty = false
            XLSequenceDocument.removeSequenceAutosaveIfMine(forPath: path)
            // Lightweight Backup-On-Save: snapshot the just-saved .xsq
            // into an in-show Backup/ dir. Default OFF (absent key).
            if UserDefaults.standard.bool(forKey: "backupOnSave") {
                writeSaveBackup(ofSequenceAt: path)
            }
            // FSEQ companion write: when the user has the feature enabled,
            // emit a v2/zstd/sparse fseq next to (or in the configured fseq
            // folder for) the sequence so FPP / Falcon Connect / Batch
            // Render can pick it up without re-rendering. We only do this
            // on user-initiated saves — autosave goes through
            // writeAutosaveBackup which doesn't touch the fseq.
            // Desktop "Render on Save" pref gates the fseq write; default
            // ON (absent key) preserves the prior always-write behavior.
            let renderOnSave = UserDefaults.standard.object(forKey: "renderOnSave") == nil
                || UserDefaults.standard.bool(forKey: "renderOnSave")
            if renderOnSave, let fseqPath = FolderConfig.fseqPath(forXsq: path) {
                if isRendering || renderInterrupted || !document.isRenderDone() {
                    // The frames are still being filled in. An fseq written now
                    // would be newer than the .xsq and load dark next time.
                    print("saveSequence: skipping fseq write — still rendering")
                    pendingFseqPath = fseqPath
                    warningBannerMessage = Self.fseqPendingMessage
                    if !isRendering { trackRenderCompletion() }
                } else if document.wasRenderAborted() {
                    // No full render has finished since the sequence was
                    // opened, its frames were reallocated, or the last
                    // Render All started: it was cancelled (memory
                    // pressure, another render, going to the background)
                    // or never ran. SequenceData is partly blank, so a
                    // fseq written from it would play back wrong. Skip the
                    // fseq write; the banner says to Render All and save.
                    print("saveSequence: skipping fseq write — the full render did not finish")
                    if document.renderStorageProblem != nil {
                        // Written by the Render All that follows once there
                        // is room; nothing is left to save by then.
                        pendingFseqPath = fseqPath
                        showStorageProblem()
                    } else {
                        warningBannerMessage = Self.fseqAbortedMessage
                    }
                } else {
                    _ = XLSequenceDocument.obtainAccess(toPath: fseqPath,
                                                        enforceWritable: true)
                    if !document.writeFseq(toPath: fseqPath) {
                        print("saveSequence: fseq write to \(fseqPath) failed; .xsq save still succeeded.")
                        warningBannerMessage = fseqNotWrittenMessage(fseqPath)
                    } else {
                        // Success path — clear any stale banner from
                        // a prior aborted save.
                        warningBannerMessage = nil
                        KeepAwake.set(.rendered, false)
                    }
                }
            }
            // Tier 1 memory mitigation — post-save is a safe
            // checkpoint to drop the undo / redo history.
            // Per-step snapshots (settings + palette strings for
            // every captured effect) add up in long editing
            // sessions. Users expect undo within a session, not
            // across save-close-reopen.
            document.clearUndoHistory()
        }
        return ok
    }

    /// Copy a freshly-repacked sandbox `.xsqz` back to the Files-
    /// provider URL the user originally tapped. Uses
    /// NSFileCoordinator for write coordination and URL-based
    /// FileManager APIs so iCloud Drive writes propagate properly.
    private func copySandboxBackToOriginal(sandboxURL: URL, originalURL: URL) -> Bool {
        // Re-activate scope via the persistent bookmark minted at
        // open time. `obtainAccess(toPath:)` resolves the bookmark
        // and starts a fresh scope on a resolved URL that backs the
        // subsequent file-coordinator call.
        _ = XLSequenceDocument.obtainAccess(toPath: originalURL.path,
                                             enforceWritable: true)
        let scopeStarted = originalURL.startAccessingSecurityScopedResource()
        defer {
            if scopeStarted {
                originalURL.stopAccessingSecurityScopedResource()
            }
        }
        var coordErr: NSError?
        var writeErr: Error?
        let coordinator = NSFileCoordinator()
        coordinator.coordinate(writingItemAt: originalURL,
                                options: .forReplacing,
                                error: &coordErr) { writeURL in
            do {
                // .forReplacing hands us a scratch URL to write
                // into; the coordinator atomically swaps it for the
                // real item when the block returns successfully.
                if FileManager.default.fileExists(atPath: writeURL.path) {
                    try FileManager.default.removeItem(at: writeURL)
                }
                try FileManager.default.copyItem(at: sandboxURL, to: writeURL)
            } catch {
                writeErr = error
            }
        }
        if coordErr != nil || writeErr != nil {
            return false
        }
        return true
    }

    /// Lightweight Backup-On-Save: copy the just-saved sequence file
    /// (or package) into `<showFolder>/Backup/` with a timestamped
    /// name, keeping only the most recent `backupKeepCount` snapshots.
    /// A best-effort safety net — failures are logged, never surfaced,
    /// since the primary save already succeeded.
    private static let backupKeepCount = 20
    private func writeSaveBackup(ofSequenceAt path: String) {
        guard let showFolder = FolderConfig.showFolder, !showFolder.isEmpty else { return }
        // Back up the user-facing artifact: the package for packaged
        // sequences, otherwise the .xsq we just wrote.
        var sourcePath = path
        if document.isPackagedSequence() {
            let pkg = document.packagePath()
            if !pkg.isEmpty { sourcePath = pkg }
        }
        let fm = FileManager.default
        guard fm.fileExists(atPath: sourcePath) else { return }
        let backupDir = (showFolder as NSString).appendingPathComponent("Backup")
        _ = XLSequenceDocument.obtainAccess(toPath: showFolder, enforceWritable: true)
        do {
            try fm.createDirectory(atPath: backupDir, withIntermediateDirectories: true)
        } catch {
            print("writeSaveBackup: could not create \(backupDir): \(error)")
            return
        }
        let src = sourcePath as NSString
        let base = src.deletingPathExtension as NSString
        let ext = src.pathExtension
        let fmt = DateFormatter()
        // Without en_US_POSIX, a 12-hour region rewrites HH to hh plus a
        // localised AM/PM marker, putting non-ASCII bytes in the backup name.
        fmt.locale = Locale(identifier: "en_US_POSIX")
        fmt.dateFormat = "yyyyMMdd-HHmmss"
        let stamp = fmt.string(from: Date())
        let name = base.lastPathComponent + "-" + stamp + (ext.isEmpty ? "" : "." + ext)
        let dest = (backupDir as NSString).appendingPathComponent(name)
        do {
            if fm.fileExists(atPath: dest) { try fm.removeItem(atPath: dest) }
            try fm.copyItem(atPath: sourcePath, toPath: dest)
        } catch {
            print("writeSaveBackup: copy to \(dest) failed: \(error)")
            return
        }
        pruneSaveBackups(inDir: backupDir, baseName: base.lastPathComponent)
    }

    private func pruneSaveBackups(inDir backupDir: String, baseName: String) {
        let fm = FileManager.default
        guard let entries = try? fm.contentsOfDirectory(atPath: backupDir) else { return }
        let prefix = baseName + "-"
        let mine = entries.filter { $0.hasPrefix(prefix) }.sorted()
        if mine.count <= Self.backupKeepCount { return }
        for stale in mine.prefix(mine.count - Self.backupKeepCount) {
            try? fm.removeItem(atPath: (backupDir as NSString).appendingPathComponent(stale))
        }
    }

    /// Save to a new path. Caller is responsible for invoking a
    /// `UIDocumentPicker` / `.fileExporter` to get the destination
    /// URL. The path must end in `.xsq`; security-scoped access is
    /// obtained via `XLSequenceDocument.obtainAccessToPath`.
    @discardableResult
    func saveSequenceAs(path: String) -> Bool {
        guard isSequenceLoaded else { return false }
        if isPlaying { pause() }
        if isScrubbing { stopScrub() }
        XLSequenceDocument.obtainAccess(toPath: path, enforceWritable: true)
        let ok = document.saveSequence(as: path)
        if ok {
            packageCopyBackFailed = false
            isDirty = false
            // Save-As writes to a freshly-picked, writable location —
            // the new working file is no longer read-only.
            isReadOnly = false
            // Tier 1 memory mitigation — same rationale as
            // `saveSequence`: drop undo/redo on a successful
            // save-as.
            document.clearUndoHistory()
            // The bridge updates the underlying SequenceFile's
            // path; refresh the display name so the toolbar picks
            // up the new sequence name.
            sequenceName = document.sequenceName()
            // A collaboration client's copy now lives where the user put
            // it; once the session is over it saves like any sequence.
            if !collab.inSession { collab.clientDocument = false }
        }
        return ok
    }

    /// Present-time dirty-state check from SwiftUI views that
    /// haven't already observed `isDirty`. Reads through the bridge
    /// for the freshest value — the poll timer updates the
    /// observable at 500ms cadence, which may lag a very recent
    /// mutation for a few hundred milliseconds otherwise.
    func checkDirtyNow() -> Bool {
        guard isSequenceLoaded else { return false }
        let dirty = hasUnsavedSequenceChanges
        if dirty != isDirty {
            isDirty = dirty
        }
        return dirty
    }

    private var hasUnsavedSequenceChanges: Bool {
        document.isSequenceDirty() || packageCopyBackFailed
    }

    /// Opening a package would drop these: it loads its own show folder
    /// over the user's.
    var hasUnsavedLayoutOfOwnShow: Bool {
        isShowFolderLoaded && !showFolderIsPackage && !collab.restoreShowFolderOnClose
            && document.hasUnsavedLayoutChanges()
    }

    private func startDirtyPolling() {
        stopDirtyPolling()
        dirtyPollTimer = Timer.scheduledTimer(withTimeInterval: 0.5,
                                               repeats: true) { [weak self] _ in
            // Timer was scheduled on the main runloop from a @MainActor
            // method, so it always fires here on main; assumeIsolated
            // is the type-system bridge to that runtime contract.
            MainActor.assumeIsolated {
                guard let self else { return }
                let dirty = self.hasUnsavedSequenceChanges
                if dirty != self.isDirty {
                    self.isDirty = dirty
                }
                // Render-dependency sweep. An effect that reads a timing
                // track or another model goes stale when the thing it
                // depends on changes; core records the dependent model
                // and desktop drains that set on every output tick
                // (tabSequencer.cpp:2757-2767). This poll is the iPad's
                // equivalent — skipped while a full render is in flight
                // so the two don't fight over the same rows.
                if !self.isRendering {
                    // The count leaves out collab renders the sweep started
                    // (RemoteRendersIdle), so also track any render still running.
                    if self.document.renderDependentModels() > 0 || !self.document.isRenderDone() {
                        self.trackRenderCompletion()
                    }
                }
            }
        }
    }

    private func stopDirtyPolling() {
        dirtyPollTimer?.invalidate()
        dirtyPollTimer = nil
    }

    // MARK: - Autosave (E-6)

    /// Start the `.xbkp` autosave timer. Fires every
    /// `autosaveIntervalMinutes`; each tick asks the bridge to
    /// serialise the current in-memory sequence to
    /// `<basename>.xbkp` alongside the `.xsq`. Skips writes when
    /// playback / scrub is active (consumer of CPU) or when the
    /// dirty count hasn't advanced since the last successful
    /// autosave — matches desktop's `OnTimer_AutoSaveTrigger`
    /// gate behaviour in `xLightsMain.cpp:4635-4682`.
    func startAutosaveTimer() {
        stopAutosaveTimer()
        guard autosaveIntervalMinutes > 0 else { return }
        let interval = TimeInterval(autosaveIntervalMinutes * 60)
        autosaveTimer = Timer.scheduledTimer(withTimeInterval: interval,
                                              repeats: true) { [weak self] _ in
            MainActor.assumeIsolated {
                self?.tickAutosave()
                self?.tickLayoutAutosave()
            }
        }
    }

    // MARK: - Presence (shared show folders)

    /// "Sam on Office-PC is editing the layout" while someone else
    /// sharing the show folder has unsaved layout or controller edits.
    var presenceHint: String? = nil
    /// Set when the sequence being opened is open somewhere else.
    var pendingPresenceOpen: PresenceOpenWarning? = nil
    @ObservationIgnored private var presenceTimer: Timer?

    /// Changes someone else saved to the shared show files (ShowFileWatch.swift).
    var showFileUpdate: ShowFileUpdate? = nil
    /// Bumped when their changes were brought into the open show.
    var showFilesReloadToken = 0
    @ObservationIgnored var showFileUpdateHideAt: Date?
    @ObservationIgnored var showFileWatchTimer: Timer?
    @ObservationIgnored var reviewingIncomingShowChanges = false

    func startPresenceTimer() {
        startShowFileWatch()
        if presenceTimer == nil {
            presenceTimer = Timer.scheduledTimer(withTimeInterval: 10, repeats: true) { [weak self] _ in
                MainActor.assumeIsolated { self?.tickPresence() }
            }
        }
        tickPresence()
    }

    /// Publishes what this device is doing (the core only rewrites the
    /// file when that changed or the heartbeat is due) and refreshes
    /// the hint. File I/O runs off the main actor: the show folder may
    /// be in iCloud.
    func tickPresence() {
        // Mid-load or mid-open the document is being rebuilt on another thread.
        guard isShowFolderLoaded, let show = showFolderPath, !show.isEmpty,
              !loadInFlight, !openInFlight, !isExtractingPackage else { return }
        if showFolderIsPackage {
            // A file written there would be packed with the sequence.
            applyPresenceHint(nil)
            Task.detached { XLSequenceDocument.clearPresence() }
            return
        }
        let sequence = isSequenceLoaded ? document.currentSequencePath() : ""
        let layout = layoutEditorOpen || document.hasUnsavedLayoutChanges()
        let controllers = document.hasUnsavedControllerChanges()
        Task.detached { [weak self] in
            XLSequenceDocument.updatePresence(showFolder: show, sequencePath: sequence,
                                              editingLayout: layout, editingControllers: controllers)
            let hint = XLSequenceDocument.presenceEditingHint(showFolder: show)
            await self?.applyPresenceHint(hint)
        }
    }

    private func applyPresenceHint(_ hint: String?) {
        if presenceHint != hint { presenceHint = hint }
    }

    func stopAutosaveTimer() {
        autosaveTimer?.invalidate()
        autosaveTimer = nil
    }

    private func tickAutosave() {
        guard isSequenceLoaded else { return }
        // Read-only source folder — the sibling .xbkp write would just
        // fail; skip it. The user recovers via Save As.
        if isReadOnly { return }
        if collab.clientDocument { return }
        if isPlaying || isScrubbing { return }
        // Only write when there's something dirty to protect —
        // matches desktop's "skip autosave when no changes since
        // last save" branch.
        if !document.isSequenceDirty() { return }
        // Coordinated inside the core, like the main sequence save.
        _ = document.writeAutosaveBackup()
    }

    /// Set at show-folder load when a layout autosave outlived the
    /// session that wrote it. The UI shell presents the recovery
    /// choice; every answer clears it.
    var pendingLayoutAutosave: XLAutosaveOffer? = nil
    /// Why an autosave the user asked for could not be restored or
    /// saved as a copy. It is still on disk.
    var autosaveRecoveryError: String?
    /// Conflicted copies of the show files found at load, and whether
    /// their sheet is up.
    var conflictedCopyOffers: [ConflictedCopyOffer] = []
    var showConflictedCopies = false

    /// Adopt the recovered layout: the bridge writes the autosave over
    /// the show file (keeping the current one as a copy first when
    /// someone else changed it), then we reload so the in-memory
    /// managers come from the recovered file rather than the one we
    /// just replaced.
    func acceptLayoutAutosave(keepingCurrent: Bool) {
        pendingLayoutAutosave = nil
        guard document.restoreLayoutAutosave(keepingCurrent: keepingCurrent) else {
            autosaveRecoveryError = "The autosaved layout could not be restored. xlights_rgbeffects.xml was not replaced, and the autosave was kept."
            return
        }
        if keepingCurrent {
            saveCopyNotice = "The autosaved layout was restored. The version it replaced was kept as a copy beside xlights_rgbeffects.xml."
        }
        guard let path = showFolderPath, !path.isEmpty else { return }
        loadShowFolder(path: path, mediaFolders: mediaFolderPaths)
    }

    /// Keep the other person's show file and write the autosave
    /// beside it as a copy.
    func saveLayoutAutosaveAsCopy() {
        pendingLayoutAutosave = nil
        if let copy = document.saveLayoutAutosaveAsCopy() {
            saveCopyNotice = "Your autosaved layout was saved as \((copy as NSString).lastPathComponent). xlights_rgbeffects.xml was left as it is."
        } else {
            autosaveRecoveryError = "The autosaved layout could not be saved as a copy. The autosave was kept."
        }
    }

    func declineLayoutAutosave() {
        pendingLayoutAutosave = nil
        document.declineLayoutAutosave()
    }

    /// Layout autosave. Separate from the sequence autosave above
    /// because layout edits live in the show file, not the `.xsq`, and
    /// are protected only by an explicit Save — a crash between saves
    /// lost them. Desktop autosaves both on the same timer.
    private func tickLayoutAutosave() {
        guard isShowFolderLoaded else { return }
        _ = document.autosaveLayoutChanges()
    }

    /// Path of the `.xbkp` that sits alongside the current
    /// sequence. Empty when no sequence is open.
    var autosaveBackupPath: String {
        let p = document.currentSequencePath()
        if p.isEmpty { return "" }
        return (p as NSString).deletingPathExtension + ".xbkp"
    }

    /// The autosave beside the current sequence that should be
    /// offered back: this device's when it differs from the `.xsq`,
    /// or an older version's that is newer than it. Nil otherwise.
    func recoverableBackup() -> XLAutosaveOffer? {
        let xsqPath = document.currentSequencePath()
        if xsqPath.isEmpty { return nil }
        let offer = XLSequenceDocument.checkSequenceAutosave(forPath: xsqPath)
        return offer.kind == .noOffer ? nil : offer
    }

    /// Write the autosave over the `.xsq` (atomically, recorded so the
    /// next save's conflict check is right), then reopen. Desktop
    /// takes a forced show-folder backup first; so do we. With
    /// `keepingCurrent` the `.xsq` it replaces is also kept as a copy
    /// beside it -- used when someone else saved it since.
    func applyAutosaveBackup(keepingCurrent: Bool) async {
        let xsqPath = document.currentSequencePath()
        if xsqPath.isEmpty { return }
        // Busy from here on; the openSequence below ends it.
        prepareToOpen(xsqPath)
        if let show = showFolderPath, !show.isEmpty {
            _ = XLSequenceDocument.obtainAccess(toPath: show, enforceWritable: true)
            _ = await Task.detached {
                try? ShowFolderBackup.createBackup(showFolder: show, forceAllFiles: true)
            }.value
        }
        await closeSequence()
        _ = XLSequenceDocument.obtainAccess(toPath: xsqPath, enforceWritable: true)
        let ok = XLSequenceDocument.restoreSequenceAutosave(forPath: xsqPath, keepingCurrent: keepingCurrent)
        if !ok {
            autosaveRecoveryError = "The autosave could not be restored. \((xsqPath as NSString).lastPathComponent) was not replaced, and the autosave was kept."
        } else if keepingCurrent {
            saveCopyNotice = "The autosave was restored. The version it replaced was kept as a copy beside \((xsqPath as NSString).lastPathComponent)."
        }
        // Re-open so in-memory state matches the file on disk.
        openSequence(path: xsqPath, checkPresence: false)
    }

    /// Keep the `.xsq` someone else saved and write the autosave
    /// beside it as a copy.
    func saveAutosaveBackupAsCopy() {
        let xsqPath = document.currentSequencePath()
        if xsqPath.isEmpty { return }
        if let copy = XLSequenceDocument.saveSequenceAutosaveAsCopy(forPath: xsqPath) {
            saveCopyNotice = "Your autosaved changes were saved as \((copy as NSString).lastPathComponent). \((xsqPath as NSString).lastPathComponent) was left as it is."
        } else {
            autosaveRecoveryError = "The autosaved changes could not be saved as a copy. The autosave was kept."
        }
    }

    /// Keep the autosave on disk but stop offering it.
    func declineAutosaveBackup() {
        let xsqPath = document.currentSequencePath()
        if xsqPath.isEmpty { return }
        XLSequenceDocument.declineSequenceAutosave(forPath: xsqPath)
    }

    /// Drop this device's autosave of the current sequence so it is
    /// not offered on the next open. Someone else's autosave of the
    /// same sequence is left alone. Called when edits are discarded
    /// or the sequence is restored from a backup.
    func suppressAutosaveBackup() {
        let xsqPath = document.currentSequencePath()
        if xsqPath.isEmpty { return }
        XLSequenceDocument.removeSequenceAutosaveIfMine(forPath: xsqPath)
    }

    /// A single timestamped snapshot in `<show>/Backup/` for the
    /// currently-open sequence. Surfaced by the Restore Backup sheet.
    struct BackupSnapshot: Identifiable, Hashable {
        let path: String
        let modified: Date
        let sizeBytes: Int64
        var id: String { path }
        var fileName: String { (path as NSString).lastPathComponent }
    }

    /// Enumerate the Backup-On-Save snapshots that belong to the
    /// currently-open sequence (`<show>/Backup/<base>-<timestamp>.<ext>`,
    /// written by `writeSaveBackup`). MRU first. Empty when there is no
    /// show folder, no Backup dir, or no matching snapshots.
    func availableBackupSnapshots() -> [BackupSnapshot] {
        guard isSequenceLoaded,
              let showFolder = FolderConfig.showFolder, !showFolder.isEmpty else { return [] }
        let seqPath = document.currentSequencePath()
        guard !seqPath.isEmpty else { return [] }
        // The snapshot basename matches the user-facing artifact: the
        // package basename for packages, otherwise the .xsq basename.
        var artifact = seqPath
        if document.isPackagedSequence() {
            let pkg = document.packagePath()
            if !pkg.isEmpty { artifact = pkg }
        }
        let base = ((artifact as NSString).lastPathComponent as NSString).deletingPathExtension
        let backupDir = (showFolder as NSString).appendingPathComponent("Backup")
        let fm = FileManager.default
        guard let entries = try? fm.contentsOfDirectory(atPath: backupDir) else { return [] }
        let prefix = base + "-"
        var result: [BackupSnapshot] = []
        for name in entries where name.hasPrefix(prefix) {
            let full = (backupDir as NSString).appendingPathComponent(name)
            let attrs = (try? fm.attributesOfItem(atPath: full)) ?? [:]
            let modified = (attrs[.modificationDate] as? Date) ?? Date.distantPast
            let size = (attrs[.size] as? NSNumber)?.int64Value ?? 0
            result.append(BackupSnapshot(path: full, modified: modified, sizeBytes: size))
        }
        return result.sorted { $0.modified > $1.modified }
    }

    /// Restore a chosen Backup-On-Save snapshot over the current working
    /// file. Safety-snapshots the current state first (a fresh
    /// timestamped entry in `<show>/Backup/`), closes the sequence,
    /// copies the snapshot over the working file, then reopens. Only
    /// supports non-packaged `.xsq` sequences; returns false otherwise.
    @discardableResult
    func restoreBackup(_ snapshot: BackupSnapshot) async -> Bool {
        guard isSequenceLoaded, !document.isPackagedSequence() else { return false }
        let target = document.currentSequencePath()
        guard !target.isEmpty,
              (target as NSString).pathExtension.lowercased() == "xsq" else { return false }
        let fm = FileManager.default
        guard fm.fileExists(atPath: snapshot.path) else { return false }

        // Safety net: flush any unsaved edits, then snapshot the
        // current on-disk state before we overwrite it so an unwanted
        // restore is itself recoverable.
        if isDirty { _ = saveSequence() }
        writeSaveBackup(ofSequenceAt: target)

        suppressAutosaveBackup()
        await closeSequence()

        _ = XLSequenceDocument.obtainAccess(toPath: target, enforceWritable: true)
        do {
            if fm.fileExists(atPath: target) { try fm.removeItem(atPath: target) }
            try fm.copyItem(atPath: snapshot.path, toPath: target)
        } catch {
            print("restoreBackup: copy \(snapshot.path) -> \(target) failed: \(error)")
            // Reopen whatever survived so the user isn't left empty-handed.
            openSequence(path: target, checkPresence: false)
            return false
        }
        openSequence(path: target, checkPresence: false)
        return true
    }

    /// Desktop's F10 Backup: copy the show tree's sequence and
    /// configuration files into a fresh `Backup/<date>-<time>/` run
    /// directory, in desktop's format so desktop's Restore Backup
    /// dialog can consume iPad-made backups (and vice versa).
    func backUpShowFolder(force: Bool = false, onStart: Bool = false) async -> ShowFolderBackup.CreateResult? {
        guard isShowFolderLoaded, let show = showFolderPath, !show.isEmpty else { return nil }
        _ = XLSequenceDocument.obtainAccess(toPath: show, enforceWritable: true)
        showFolderBackupInProgress = true
        defer { showFolderBackupInProgress = false }
        return await Task.detached {
            try? ShowFolderBackup.createBackup(showFolder: show, forceAllFiles: force, onStart: onStart)
        }.value
    }

    /// Restore selected files (run-relative paths) from a show-folder
    /// backup run. Saves and closes any open sequence first (restored
    /// config files reload from disk, and a restored sequence may be
    /// the open one), takes a forced safety backup so the restore is
    /// itself recoverable, copies the files, then reloads the show
    /// folder. Returns error strings; empty means success.
    func restoreShowFolderBackup(run: ShowFolderBackup.BackupRun, files: [String]) async -> [String] {
        guard isShowFolderLoaded, let show = showFolderPath, !show.isEmpty else {
            return ["No show folder is loaded."]
        }
        guard !showFolderIsPackage else {
            // Closing the package deletes the folder this would restore into.
            return ["Close the open package first, then restore the backup."]
        }
        guard !files.isEmpty else { return [] }
        _ = XLSequenceDocument.obtainAccess(toPath: show, enforceWritable: true)
        if isSequenceLoaded {
            if isDirty { _ = saveSequence() }
            await closeSequence()
        }
        // The layout autosave timer writes this device's layout autosave
        // from in-memory state; letting it fire across the restore
        // would leave a "recover unsaved changes" offer holding the
        // pre-restore layout. Stop it; the autosaves already on disk are
        // retired after the copy.
        stopAutosaveTimer()
        let runPath = run.path

        // A restore that can't be undone is not one we should start.
        // The safety backup failing (or partially failing) means the
        // pre-restore state isn't recoverable, so bail with the error
        // rather than overwriting the show folder anyway.
        let safetyErrors = await Task.detached { () -> [String] in
            do {
                return try ShowFolderBackup.createBackup(showFolder: show, forceAllFiles: true).errors
            } catch {
                return [error.localizedDescription]
            }
        }.value
        if !safetyErrors.isEmpty {
            startAutosaveTimer()
            return ["Restore cancelled: the pre-restore safety backup did not complete."] + safetyErrors
        }

        let result = await Task.detached { () -> (errors: [String], restored: [String]) in
            ShowFolderBackup.restore(files: files, fromRun: runPath, toShowFolder: show)
        }.value
        // An autosave made before the restore must not be offered over
        // the files it just put back.
        document.retireAutosaves(ofRestoredFiles: result.restored)
        pendingLayoutAutosave = nil
        startAutosaveTimer()
        // Reload so OutputManager/ModelManager/presets pick up the
        // restored files (desktop's SetDir(showDirectory, true)).
        loadShowFolder(path: show, mediaFolders: mediaFolderPaths)
        return result.errors
    }

    /// Discard all in-memory edits and reload the sequence from the
    /// canonical `.xsq` on disk. Deletes the autosave `.xbkp` first so
    /// the re-open does not immediately offer "recover unsaved changes"
    /// on a file the user just chose to revert.
    func revertToLastSaved() async {
        guard isSequenceLoaded else { return }
        let path = document.currentSequencePath()
        guard !path.isEmpty else { return }
        suppressAutosaveBackup()
        await closeSequence()
        openSequence(path: path, checkPresence: false)
    }

    /// Called when the app scene moves to `.background` — iOS may kill
    /// the process at any time from that point. Abort all in-flight
    /// render jobs and wait briefly so the workers unwind before we
    /// (or the system) tear down the sequence data they're reading.
    /// Also pause playback / scrub so the 30fps UI timers, audio
    /// playback, and preview display-links (which key off `isPlaying`
    /// / `isScrubbing`) all stop burning energy in the background.
    /// Pauses rather than stops so the playhead position is preserved
    /// if the user returns without the app being killed.
    func shutdownForBackground() {
        quiesceForInactive()
        // G-4: stop controller output cleanly. iOS throttles
        // backgrounded apps' network traffic, so an active
        // sACN/ArtNet/DDP stream becomes unreliable; better to
        // halt it than send partial frames. User re-enables on
        // foreground via the existing output toggle.
        if isOutputting {
            document.stopOutput()
            isOutputting = false
        }
        guard isSequenceLoaded else { return }
        if isRendering, renderPollTimer != nil, renderSetupToken?.isPending != true, document.isRenderDone() {
            // It finished since the poll last looked: keep the result.
            renderPollTimer?.invalidate()
            finishFullRender(aborted: document.wasRenderAborted())
        }
        if isRendering && (renderSetupToken?.isPending == true || !document.isRenderDone()) {
            renderInterrupted = true
        }
        cancelBackgroundRender()
        if !document.abortRenderAndWait(3.0) {
            // Still unwinding: keep the dirty poll's renders off its rows
            // until it has.
            isRendering = true
            pollFullRender()
        }
        renderedBackgroundsRevision &+= 1
        if !renderInterrupted { dropPendingFseq(Self.fseqBackgroundMessage) }
    }

    /// Called on `.inactive` (multitasking switcher, incoming call,
    /// Control Center pulled down, etc.) — temporary suspension. Stop
    /// anything that drives continuous work but keep the render state
    /// intact so a return to `.active` doesn't have to rebuild it.
    /// `.background` follows `.inactive` if the app goes away for
    /// real; that path also calls this via `shutdownForBackground()`.
    func quiesceForInactive() {
        if isPlaying {
            pause()
        }
        if isScrubbing {
            stopScrub()
        }
    }

    func closeSequence() async {
        if openInFlight {
            print("closeSequence: ignoring close while an open/close is in flight")
            return
        }
        openInFlight = true
        isClosingSequence = true
        closedSequences += 1
        defer {
            openInFlight = false
            isClosingSequence = false
        }

        // The document a session edits is going away.
        automationSequenceClosed()
        if collab.inSession {
            if collab.role == .host { endCollabSession() } else { leaveCollabSession() }
        }

        if isOutputting { toggleOutput() }
        stopPlayback()
        stopDirtyPolling()
        stopAutosaveTimer()
        cancelBackgroundRender()

        let sandbox = packageSandboxDir
        packageSandboxDir = nil
        packageOriginalURL = nil
        packageCopyBackFailed = false

        // The bridge's closeSequence wipes the unpacked package and loads
        // the show folder it replaced again. With none loaded before, such
        // as on a fresh install, this goes back to the setup screen.
        if showFolderIsPackage, let replaced = packageShow {
            showFolderPath = replaced.replacedFolder
            isShowFolderLoaded = replaced.replacedWasLoaded
        }
        packageShow = nil

        // Drop the UI's view of the sequence BEFORE the teardown starts, not
        // after. The main actor keeps servicing SwiftUI across the await below,
        // and SequencerGridV2View's body reads the bridge unconditionally
        // (timingRowIndices walks RowInformation.element on entry) — so leaving
        // isSequenceLoaded true across the await let a body evaluation walk
        // Elements that the detached close was destroying. Clearing first swaps
        // SequencerView out for SequencePickerView, so nothing in the view tree
        // can reach the document while it is being torn down.
        isSequenceLoaded = false
        dropAudioNotReadBanner()
        dropPendingFseq(Self.fseqClosedMessage)
        resetRenderInterruption()
        isDirty = false
        isRenderDone = false
        isRendering = false
        sequenceName = nil
        hasAudio = false
        setRows([])
        waveformPeaks = []
        onsetTimesMS = []
        showOnsets = false
        onsetsComputed = false
        soundClasses = [:]
        selectedSoundClass = nil
        isClassifyingSound = false
        pitchContour = []
        showPitchContour = false
        pitchComputed = false
        isComputingPitch = false
        showSpectrogram = false
        spectrogramReady = false
        stemsPhase = .idle
        stemsProgressPct = 0
        stemsAvailable = false
        stemsPendingFilter = nil
        stemsInstallRoot = nil

        // Tear down off the main actor: abortRenderAndWait blocks up to
        // 5s draining render workers (they hold pointers into
        // SequenceElements / SequenceData), and the bridge close aborts
        // again and can re-load the show folder after a packaged open.
        // Run synchronously on the main actor this was blowing the
        // 0x8BADF00D watchdog. `openInFlight` is held across the await
        // so an open can't race the teardown; the sandbox scratch dir
        // (the "incoming copy" dir for Files-provider `.xsqz` opens —
        // the bridge wipes the separate *extraction* dir) is removed
        // only after the C++ close is done with it.
        await Task.detached { [document] in
            _ = document.abortRenderAndWait(5.0)
            document.closeSequence()
            if let sandbox {
                try? FileManager.default.removeItem(at: sandbox)
            }
        }.value

        collab.clientDocument = false
        collab.overlay = CollabOverlay()
        if collab.restoreShowFolderOnClose {
            // The join switched to a copy of the host's show.
            collab.restoreShowFolderOnClose = false
            if let own = FolderConfig.showFolder {
                loadShowFolder(path: own, mediaFolders: FolderConfig.mediaFolders)
            }
        }

        // Others sharing the show folder shouldn't see the sequence as open
        // here until the next heartbeat (or for 5 minutes once the show is gone).
        let show = isShowFolderLoaded ? (showFolderPath ?? "") : ""
        let layout = !show.isEmpty && (layoutEditorOpen || document.hasUnsavedLayoutChanges())
        let controllers = !show.isEmpty && document.hasUnsavedControllerChanges()
        Task.detached {
            if show.isEmpty {
                XLSequenceDocument.clearPresence()
            } else {
                XLSequenceDocument.updatePresence(showFolder: show, sequencePath: "",
                                                  editingLayout: layout, editingControllers: controllers)
            }
        }
    }

    // MARK: - Memory Pressure

    /// Register for memory-pressure signals and start polling
    /// `os_proc_available_memory()`. Call once at app startup.
    func startMemoryMonitoring() {
        guard memoryPressureSource == nil else { return }

        let source = DispatchSource.makeMemoryPressureSource(
            eventMask: [.warning, .critical],
            queue: .main
        )
        source.setEventHandler { [weak self, weak source] in
            guard let self, let source else { return }
            let event = source.data
            var stopped = false
            if event.contains(.critical) {
                stopped = true
                self.document.handleMemoryCritical()
            } else if event.contains(.warning) {
                stopped = self.document.handleMemoryWarning()
            }
            if stopped && self.isRendering { self.memoryHitRender = true }
            // Tier 1 memory mitigation — XLGridMetalBridge and any
            // other Swift-side observers subscribe to this
            // notification to drop their caches. Posted after the
            // C++ handlers so the core has already trimmed what it
            // can before the UI layer starts rebuilding textures.
            NotificationCenter.default.post(
                name: NSNotification.Name("XLMemoryWarning"), object: nil)
            self.memoryWarning = true
        }
        source.activate()
        memoryPressureSource = source

        memoryWarningObserver = NotificationCenter.default.addObserver(
            forName: UIApplication.didReceiveMemoryWarningNotification,
            object: nil,
            queue: .main
        ) { [weak self] _ in
            // queue: .main pins the observer block to the main thread.
            MainActor.assumeIsolated {
                if self?.document.handleMemoryWarning() == true && self?.isRendering == true {
                    self?.memoryHitRender = true
                }
                NotificationCenter.default.post(
                    name: NSNotification.Name("XLMemoryWarning"), object: nil)
                self?.memoryWarning = true
            }
        }

        memoryPollTimer = Timer.scheduledTimer(withTimeInterval: 5.0, repeats: true) { [weak self] _ in
            MainActor.assumeIsolated {
                guard let self else { return }
                let mb = XLSequenceDocument.availableMemoryMB()
                if self.memoryWarning {
                    // Clear once we're comfortably above the threshold (hysteresis).
                    if mb >= Self.memoryRecoveredThresholdMB {
                        self.memoryWarning = false
                    }
                } else if mb < Self.memoryWarningThresholdMB {
                    self.memoryWarning = true
                }
                self.resumeInterruptedRender()
            }
        }
    }

    /// Keeps `isLayoutLocked` in step with the document. Call once at app startup.
    func startLayoutLockMonitoring() {
        refreshLayoutLock()
        if sequenceSettingsObserver == nil {
            sequenceSettingsObserver = NotificationCenter.default.addObserver(
                forName: .XLSequenceSettingsChanged,
                object: nil,
                queue: .main
            ) { [weak self] _ in
                MainActor.assumeIsolated {
                    self?.sequenceSettingsChangedByCommand()
                }
            }
        }
        guard layoutLockObserver == nil else { return }
        layoutLockObserver = NotificationCenter.default.addObserver(
            forName: .XLLayoutLockChanged,
            object: nil,
            queue: .main
        ) { [weak self] _ in
            MainActor.assumeIsolated {
                self?.refreshLayoutLock()
            }
        }
    }

    /// A command (automation, undo/redo, a collaborator) or Sequence
    /// Settings changed the duration or the audio; a splice also moves tags
    /// and song-structure regions.
    func sequenceSettingsChangedByCommand() {
        guard isSequenceLoaded else { return }
        sequenceDurationMS = Int(document.sequenceDurationMS())
        refreshTimelineExtent()
        hasAudio = document.hasAudio()
        reloadAltTracks()
        reloadTagPositions()
        reloadSongStructure()
        loadWaveform(startMS: 0, endMS: sequenceDurationMS)
        storageNeedChanged()
    }

    func refreshLayoutLock() {
        isLayoutLocked = document.isLayoutLocked()
        if isLayoutLocked {
            // Disarm model placement: every tap would be refused. A
            // polyline being extended is already in the layout and stays.
            layoutPendingNewModelType = nil
            layoutPolylineInProgress = nil
            layoutPendingImportPath = nil
            layoutPendingImportTargetGroup = nil
            layoutPendingImportGdtfMode = nil
        }
        layoutLockReason = document.layoutLockReason()
        sequenceSettingsFrozenReason = document.sequenceSettingsRefusal()
        layoutSaveRefusal = document.layoutSaveRefusal()
    }

    func stopMemoryMonitoring() {
        memoryPressureSource?.cancel()
        memoryPressureSource = nil
        memoryPollTimer?.invalidate()
        memoryPollTimer = nil
        if let obs = memoryWarningObserver {
            NotificationCenter.default.removeObserver(obs)
            memoryWarningObserver = nil
        }
    }

    // MARK: - Playback Controls

    func play() {
        stopScrub()
        playbackStopAtMS = nil
        // The audio isn't parked at the play head after either of these.
        if audioScrubbed || clockDrivesPlayhead { seekTo(ms: playPositionMS) }
        clockDrivesPlayhead = isPastAudio(playPositionMS)
        // Remote edits still waiting to render start before the first frame
        // plays (every play path comes through here).
        document.remoteRendersPlaybackStarted(fromMS: -1, toMS: -1)
        if !clockDrivesPlayhead {
            // Apply current rate before starting — AVAudioEngine
            // reads the time-pitch unit's rate at Play time and
            // applies it to the about-to-start playback.
            document.setAudioPlaybackRate(playSpeed)
            document.audioPlay()
        }
        // Record wall clock reference for timer-driven playback
        playbackStartTime = CFAbsoluteTimeGetCurrent()
        playbackStartMS = playPositionMS
        isPlaying = true
        isPaused = false
        startPlaybackTimer()
    }

    func pause() {
        if hasAudio {
            document.audioPause()
        }
        isPlaying = false
        isPaused = true
        stopPlaybackTimer()
    }

    func stop() {
        playbackStopAtMS = nil
        if hasAudio {
            document.audioStop()
        }
        isPlaying = false
        isPaused = false
        playPositionMS = 0
        stopPlaybackTimer()
        document.blankOutputs()
    }

    func togglePlayPause() {
        if isPlaying {
            pause()
        } else {
            if !isPaused { seekTo(ms: playPositionMS) }
            play()
        }
    }

    func seekTo(ms: Int) {
        // The selected effect's preview loop would pull the play head back.
        stopScrub()
        let clamped = max(0, min(ms, sequenceDurationMS))
        playPositionMS = clamped
        placeAudio(atMS: clamped)
    }

    private func isPastAudio(_ ms: Int) -> Bool {
        !hasAudio || ms >= document.audioLengthMS()
    }

    /// Move whatever drives the play head to `ms`. The audio ignores a seek
    /// past its end, so there it is paused and the wall clock takes over.
    private func placeAudio(atMS ms: Int) {
        endAudioScrub()
        let wasOnClock = clockDrivesPlayhead
        clockDrivesPlayhead = isPastAudio(ms)
        if clockDrivesPlayhead {
            if isPlaying, hasAudio, !wasOnClock { document.audioPause() }
            playbackStartTime = CFAbsoluteTimeGetCurrent()
            playbackStartMS = ms
        } else {
            document.audioSeek(toMS: ms)
            if isPlaying, wasOnClock {
                document.setAudioPlaybackRate(playSpeed)
                document.audioPlay()
            }
        }
    }

    /// Pause the track a scrub burst left marked as playing. A seek or a
    /// filter switch on a track in that state plays on from there.
    private func endAudioScrub() {
        guard audioScrubbed else { return }
        audioScrubbed = false
        if !isPlaying { document.audioPause() }
    }

    /// B40: variant of `seekTo` for ruler drag-to-scrub. Plays a tiny
    /// audio window (~50 ms) at the new position so the user can hear
    /// where they are. Throttled to 50 ms between bursts so a fast
    /// drag doesn't fire dozens of overlapping plays — the burst length
    /// matches the throttle so back-to-back calls cover the swept range
    /// continuously without piling up.
    func scrubSeekTo(ms: Int) {
        stopScrub()
        let clamped = max(0, min(ms, sequenceDurationMS))
        playPositionMS = clamped
        guard hasAudio, !isPlaying else { return }
        let now = Date().timeIntervalSinceReferenceDate
        if now - lastScrubAudioBurstAt >= 0.050 {
            document.audioPlaySegment(fromMS: Int(clamped), lengthMS: 50)
            lastScrubAudioBurstAt = now
            audioScrubbed = true
        }
    }

    func stopPlayback() {
        stop()
    }

    // MARK: - Loop region (B32 / B33 / B44)

    /// B32: set the loop region to `[startMS, endMS]`, clamped to
    /// the sequence bounds. If the range collapses (end <= start)
    /// the region is cleared.
    func setLoopRegion(startMS: Int, endMS: Int) {
        let lo = max(0, min(sequenceDurationMS, min(startMS, endMS)))
        let hi = max(0, min(sequenceDurationMS, max(startMS, endMS)))
        if hi <= lo {
            clearLoopRegion()
            return
        }
        loopStartMS = lo
        loopEndMS = hi
    }

    /// B32: clear the loop region + turn off play-loop mode.
    func clearLoopRegion() {
        loopStartMS = 0
        loopEndMS = 0
        loopPlayEnabled = false
    }

    /// B33: toggle play-loop. When enabled and `hasLoopRegion`, the
    /// playback timer wraps `playPositionMS` back to `loopStartMS`
    /// each time it crosses `loopEndMS`. No-op when the region is
    /// cleared.
    func toggleLoopPlay() {
        guard hasLoopRegion else { loopPlayEnabled = false; return }
        loopPlayEnabled.toggle()
    }

    /// B92: set the loop region to the given timing-mark bounds
    /// and start looping playback from the mark's start. Used by
    /// double-tap on a timing mark — gives users a quick way to
    /// preview one phrase / word / phoneme in isolation without
    /// hand-dragging the loop region.
    func playLoopForTimingMark(rowIndex: Int, markIndex: Int) {
        // Desktop pref mTimingPlayOnDClick (default ON). When off,
        // double-tapping a mark just selects it without starting playback.
        if UserDefaults.standard.object(forKey: "timingPlayOnDoubleTap") != nil,
           !UserDefaults.standard.bool(forKey: "timingPlayOnDoubleTap") {
            return
        }
        guard rowIndex >= 0, rowIndex < rows.count else { return }
        let row = rows[rowIndex]
        guard markIndex >= 0, markIndex < row.effects.count else { return }
        let mark = row.effects[markIndex]
        setLoopRegion(startMS: mark.startTimeMS, endMS: mark.endTimeMS)
        loopPlayEnabled = true
        seekTo(ms: mark.startTimeMS)
        if !isPlaying { togglePlayPause() }
    }

    /// True when there is a selection whose time bounds can drive
    /// Replay Section — i.e. at least one selected effect / timing
    /// mark. Gates the Replay-Section menu + toolbar entry.
    var hasReplaySectionSelection: Bool {
        !selectedEffects.isEmpty
    }

    /// Desktop `ID_AUITOOLBAR_REPLAY_SECTION`: set the loop region to
    /// the current selection's combined time bounds (min start / max
    /// end across every selected effect or timing mark) and start
    /// loop playback. Reuses the existing B32/B33 loop-region + play
    /// plumbing — no second loop mechanism.
    func replaySection() {
        guard !selectedEffects.isEmpty else { return }
        let lo = selectedEffects.map { $0.startTimeMS }.min() ?? 0
        let hi = selectedEffects.map { $0.endTimeMS }.max() ?? 0
        setLoopRegion(startMS: lo, endMS: hi)
        guard hasLoopRegion else { return }
        loopPlayEnabled = true
        seekTo(ms: loopStartMS)
        if !isPlaying { togglePlayPause() }
    }

    /// Time span (start, end in ms) of the currently-selected effects
    /// that live on the model element containing `rowIndex`. Used by
    /// "Export Selected Model Effects" (desktop RowHeading.cpp:585).
    /// Returns nil when no selected effect belongs to that model.
    func selectedEffectsSpanForModel(rowIndex: Int) -> (start: Int, end: Int)? {
        guard rowIndex >= 0, rowIndex < rows.count else { return nil }
        let base = (document.rowModelName(at: Int32(rowIndex)) as String?) ?? ""
        if base.isEmpty { return nil }
        var lo = Int.max
        var hi = Int.min
        for sel in selectedEffects {
            let name = (document.rowModelName(at: Int32(sel.rowIndex)) as String?) ?? ""
            if name != base { continue }
            lo = min(lo, sel.startTimeMS)
            hi = max(hi, sel.endTimeMS)
        }
        if lo == Int.max || hi <= lo { return nil }
        return (lo, hi)
    }

    /// Models that `selectedEffectsSpanForModel` would return a span for,
    /// found in one pass over the selection. The row headings need this for
    /// every row, and asking per row walked the whole selection once per row.
    func modelsWithSelectedEffects() -> Set<String> {
        var spans: [String: (lo: Int, hi: Int)] = [:]
        for sel in selectedEffects {
            let name = (document.rowModelName(at: Int32(sel.rowIndex)) as String?) ?? ""
            if name.isEmpty { continue }
            let cur = spans[name] ?? (Int.max, Int.min)
            spans[name] = (min(cur.lo, sel.startTimeMS), max(cur.hi, sel.endTimeMS))
        }
        return Set(spans.compactMap { $0.value.hi > $0.value.lo ? $0.key : nil })
    }

    // MARK: - Jukebox (desktop's JukeboxPanel)

    /// One Swift-side jukebox button, mirroring the core
    /// `JukeboxButtonData` fields (`layer` is 1-based, as stored).
    struct JukeboxButtonInfo: Identifiable, Hashable {
        let number: Int
        let type: String          // "DESCRIPTION" | "MLT"
        let linkDescription: String
        let element: String
        let layer: Int
        let time: Int
        let tooltip: String
        let loop: Bool
        var id: Int { number }
    }

    /// All configured buttons keyed by button number.
    func jukeboxButtons() -> [Int: JukeboxButtonInfo] {
        guard isSequenceLoaded else { return [:] }
        var out: [Int: JukeboxButtonInfo] = [:]
        for dict in document.jukeboxButtons() {
            guard let d = dict as? [String: Any],
                  let number = d["number"] as? Int, number > 0 else { continue }
            out[number] = JukeboxButtonInfo(
                number: number,
                type: d["type"] as? String ?? "MLT",
                linkDescription: d["description"] as? String ?? "",
                element: d["element"] as? String ?? "",
                layer: d["layer"] as? Int ?? -1,
                time: d["time"] as? Int ?? -1,
                tooltip: d["tooltip"] as? String ?? "",
                loop: d["loop"] as? Bool ?? true)
        }
        return out
    }

    func setJukeboxButton(_ info: JukeboxButtonInfo) {
        guard isSequenceLoaded else { return }
        _ = document.setJukeboxButton(Int32(info.number),
                                      type: info.type,
                                      description: info.linkDescription,
                                      element: info.element,
                                      layer: Int32(info.layer),
                                      time: Int32(info.time),
                                      tooltip: info.tooltip,
                                      loop: info.loop)
    }

    func clearJukeboxButton(_ number: Int) {
        guard isSequenceLoaded else { return }
        _ = document.clearJukeboxButton(Int32(number))
    }

    /// Desktop's `JukeboxPanel::PlayItem`: resolve the button to its
    /// effect, reveal + select it, and play its time range — looped
    /// when the button's loop flag is set, once otherwise. An
    /// unconfigured or no-longer-matching button stops playback
    /// (which also blanks outputs).
    func playJukeboxButton(_ number: Int) {
        guard isSequenceLoaded else { return }
        guard let raw = document.jukeboxResolveButton(Int32(number)) as? [String: Any],
              let startMS = raw["startMS"] as? Int,
              let endMS = raw["endMS"] as? Int, endMS > startMS else {
            stop()
            clearSelection()
            return
        }
        let element = raw["element"] as? String ?? ""
        let effectName = raw["name"] as? String
        let layer = raw["layer"] as? Int ?? -1
        let loop = raw["loop"] as? Bool ?? true
        jumpToEffect(modelName: element, effectName: effectName,
                     startTimeMS: startMS, layerIndex: layer)
        if isPlaying { pause() }
        setLoopRegion(startMS: startMS, endMS: endMS)
        loopPlayEnabled = loop
        seekTo(ms: startMS)
        play()
        if !loop {
            // Desktop's non-looping button still plays only the
            // effect's range — it just plays it once (mLoopAudio
            // false → EVT_STOP_SEQUENCE at playEndTime).
            playbackStopAtMS = endMS
        }
    }

    /// Loop-play the selected effect's time range (iPad idiom for
    /// desktop's double-click → RaisePlayModelEffect).
    func playSelectedEffect() {
        guard let sel = selectedEffect else { return }
        setLoopRegion(startMS: sel.startTimeMS, endMS: sel.endTimeMS)
        guard hasLoopRegion else { return }
        loopPlayEnabled = true
        seekTo(ms: loopStartMS)
        if !isPlaying { togglePlayPause() }
    }

    /// Loop-play the span of every effect on the clicked row's element
    /// — the row plus its contiguous layer rows (iPad idiom for
    /// desktop's ID_ROW_MNU_PLAY_MODEL). No-op when the element has no
    /// effects.
    func playModel(rowIndex: Int) {
        guard rowIndex >= 0, rowIndex < rows.count,
              rows[rowIndex].timing == nil else { return }
        var first = rowIndex
        while first > 0, rows[first].layerIndex > 0,
              rows[first - 1].layerIndex == rows[first].layerIndex - 1 {
            first -= 1
        }
        var last = rowIndex
        while last + 1 < rows.count,
              rows[last + 1].layerIndex == rows[last].layerIndex + 1 {
            last += 1
        }
        let effects = rows[first...last].flatMap { $0.effects }
        guard let lo = effects.map({ $0.startTimeMS }).min(),
              let hi = effects.map({ $0.endTimeMS }).max() else { return }
        setLoopRegion(startMS: lo, endMS: hi)
        guard hasLoopRegion else { return }
        loopPlayEnabled = true
        seekTo(ms: loopStartMS)
        if !isPlaying { togglePlayPause() }
    }

    // MARK: - Tags (B34 / B35)

    /// Pull the 10 tag positions from the bridge into the observable
    /// `tagPositions` array. Call on sequence open / post-save.
    func reloadTagPositions() {
        var out: [Int] = []
        out.reserveCapacity(10)
        for i in 0..<10 {
            out.append(Int(document.tagPosition(at: Int32(i))))
        }
        tagPositions = out
    }

    /// B34 — set tag `idx` (0..9) to `atMS`. Passing -1 clears the
    /// tag (but callers should use `clearTag(_:)` for readability).
    /// Marks the sequence dirty via the bridge write.
    /// Each tag edit is one undoable step.
    func setTag(_ idx: Int, atMS: Int) {
        guard idx >= 0 && idx < 10 else { return }
        performCoreUndoableEdit(atMS < 0 ? "Clear Tag" : "Set Tag", refresh: Self.refreshTags) {
            document.setTagPosition(at: Int32(idx), positionMS: Int32(atMS))
        }
        reloadTagPositions()
    }

    /// B34 — clear tag `idx` (sets position to -1).
    func clearTag(_ idx: Int) {
        setTag(idx, atMS: -1)
    }

    /// B35 — clear all tags at once (desktop "Delete All").
    func clearAllTags() {
        performCoreUndoableEdit("Delete All Tags", refresh: Self.refreshTags) {
            document.clearAllTags()
        }
        reloadTagPositions()
    }

    private static let refreshTags: (SequencerViewModel) -> Void = { $0.reloadTagPositions() }

    // MARK: - #6268 Song Structure Regions

    /// Pull the active view's regions + the view list from the bridge.
    /// `ifChanged` leaves the ruler alone when they are the same: each new
    /// revision builds it again.
    func reloadSongStructure(ifChanged: Bool = false) {
        let raw = document.songStructureRegions()
        var out: [SongRegion] = []
        out.reserveCapacity(raw.count)
        for d in raw {
            guard let id = d["id"] as? Int,
                  let s = d["startMS"] as? Int,
                  let e = d["endMS"] as? Int else { continue }
            let name = d["name"] as? String ?? ""
            let color = (d["colorARGB"] as? NSNumber)?.uint32Value ?? 0x40808080
            out.append(SongRegion(id: id, startMS: s, endMS: e, name: name, colorARGB: color))
        }
        let names = document.songStructureViewNames()
        let active = document.songStructureActiveViewIndex()
        if ifChanged && out == songRegions && names == songViewNames && active == songActiveViewIndex { return }
        songRegions = out
        songViewNames = names
        songActiveViewIndex = active
        songStructureRevision &+= 1
    }

    var hasSongRegions: Bool { !songRegions.isEmpty }

    func songRegionIndexAtMS(_ ms: Int) -> Int? {
        songRegions.firstIndex { ms >= $0.startMS && ms < $0.endMS }
    }

    /// 8-color palette used by the swatch picker (0xAARRGGBB).
    func songPaletteColor(_ index: Int) -> UInt32 {
        document.songStructurePaletteColor(at: Int32(index))
    }

    /// Region bulk ops (#6268). The bridge ops register their own undo
    /// step and skip occupied ranges; the VM just re-renders the
    /// affected region span and refreshes rows.
    private func renderSongRegionRange(_ idx: Int) {
        guard idx >= 0, idx < songRegions.count else { return }
        let r = songRegions[idx]
        for (rowIdx, row) in rows.enumerated() where row.timing == nil {
            renderRangeAndTrack(rowIndex: rowIdx, startMS: r.startMS,
                                 endMS: r.endMS, clear: false)
        }
        reloadRows()
    }

    func copySongRegionEffects(from sourceIdx: Int, to targetIdx: Int) {
        let n = Int(document.copyEffects(fromRegion: Int32(sourceIdx),
                                          toRegion: Int32(targetIdx)))
        if n > 0 { renderSongRegionRange(targetIdx) }
    }

    func applySelectedPaletteToSongRegion(at idx: Int) {
        guard let sel = selectedEffect else { return }
        let palette = document.effectPaletteString(forRow: Int32(sel.rowIndex),
                                                    at: Int32(sel.effectIndex))
        let n = Int(document.applyPalette(palette, toRegionAtIndex: Int32(idx)))
        if n > 0 { renderSongRegionRange(idx) }
    }

    /// Per-region .xsq export (desktop DoExportSongRegion). Writes
    /// `<folder>/<sanitized name>.xsq` (plus a trimmed `.m4a` sibling
    /// when the sequence has audio) via the bridge. Returns a
    /// user-facing success/error message.
    func exportSongRegion(_ region: SongRegion, toFolder folder: String) -> String {
        let safe = sanitizedFilename(region.name.isEmpty ? "Region" : region.name)
        let dest = (folder as NSString).appendingPathComponent("\(safe).xsq")
        let err = document.exportSongRegion(toPath: dest,
                                             startMS: Int32(region.startMS),
                                             endMS: Int32(region.endMS),
                                             name: region.name)
        if err.isEmpty {
            return "Exported \"\(safe).xsq\"."
        }
        return err
    }

    /// Export every song region as its own `.xsq` (+ trimmed `.m4a`)
    /// into `folder`, looping the per-region bridge. Mirrors desktop's
    /// Export-All (TabSequence.cpp). Returns a summary message.
    func exportAllSongRegions(toFolder folder: String) -> String {
        let regions = songRegions
        if regions.isEmpty { return "No song regions to export." }
        var ok = 0
        var firstError: String? = nil
        for region in regions {
            let safe = sanitizedFilename(region.name.isEmpty ? "Region" : region.name)
            let dest = (folder as NSString).appendingPathComponent("\(safe).xsq")
            let err = document.exportSongRegion(toPath: dest,
                                                 startMS: Int32(region.startMS),
                                                 endMS: Int32(region.endMS),
                                                 name: region.name)
            if err.isEmpty {
                ok += 1
            } else if firstError == nil {
                firstError = err
            }
        }
        if let e = firstError {
            return "Exported \(ok) of \(regions.count) region(s). First error: \(e)"
        }
        return "Exported \(ok) region(s)."
    }

    private func sanitizedFilename(_ name: String) -> String {
        let bad = CharacterSet(charactersIn: "/\\:*?\"<>|")
        return String(name.unicodeScalars.map { bad.contains($0) ? "_" : Character($0) })
    }

    func fillSongRegionFromTimingMarks() {
        guard let sel = selectedEffect else { return }
        let n = Int(document.fillRegionFromTimingMarks(sourceRow: Int32(sel.rowIndex),
                                                        sourceIndex: Int32(sel.effectIndex)))
        if n > 0 {
            if let idx = songRegionIndexAtMS(sel.startTimeMS) {
                renderSongRegionRange(idx)
            } else {
                reloadRows()
            }
            registerCoreUndo("Fill Region From Timing Marks")
        }
    }

    /// Song-structure edits are one undoable step each; undo/redo
    /// reload the regions and view list.
    private static let refreshSongStructure: (SequencerViewModel) -> Void = { $0.reloadSongStructure() }

    @discardableResult
    private func editSongStructure<T>(_ actionName: String, _ edit: () -> T) -> T {
        let result = performCoreUndoableEdit(actionName, refresh: Self.refreshSongStructure, edit)
        reloadSongStructure()
        return result
    }

    func addSongBoundary(atMS ms: Int) {
        editSongStructure("Add Song Boundary") {
            document.addSongStructureBoundary(atMS: Int32(ms))
        }
    }

    func deleteSongBoundary(nearMS ms: Int) {
        editSongStructure("Delete Song Boundary") {
            document.deleteSongStructureBoundary(nearMS: Int32(ms))
        }
    }

    func moveSongBoundary(fromMS oldMS: Int, toMS newMS: Int) {
        editSongStructure("Move Song Boundary") {
            document.moveSongStructureBoundary(fromMS: Int32(oldMS), toMS: Int32(newMS))
        }
    }

    /// Boundary drag (desktop TimeLine): the boundary moves live while
    /// the finger moves and the whole gesture is one undo step.
    /// `begin` returns the grabbed boundary's time or nil when none is
    /// within `toleranceMS`; `update` returns where it landed. The
    /// regions published to the views are only reloaded at the end, so
    /// the drag source keeps its own live copy meanwhile.
    func beginSongBoundaryDrag(nearMS ms: Int, toleranceMS: Int) -> Int? {
        let t = Int(document.beginSongStructureBoundaryDrag(nearMS: Int32(ms),
                                                            toleranceMS: Int32(toleranceMS)))
        return t >= 0 ? t : nil
    }

    func updateSongBoundaryDrag(toMS ms: Int) -> Int? {
        let t = Int(document.updateSongStructureBoundaryDrag(toMS: Int32(ms)))
        return t >= 0 ? t : nil
    }

    func endSongBoundaryDrag() {
        editSongStructure("Move Song Boundary") {
            document.endSongStructureBoundaryDrag()
        }
    }

    func cancelSongBoundaryDrag() {
        document.cancelSongStructureBoundaryDrag()
        reloadSongStructure()
    }

    func nearestSongBoundary(toMS ms: Int, toleranceMS: Int) -> Int {
        Int(document.nearestSongStructureBoundary(toMS: Int32(ms), toleranceMS: Int32(toleranceMS)))
    }

    func setSongRegionName(id: Int, name: String) {
        editSongStructure("Rename Song Region") {
            document.setSongStructureRegionName(forID: Int32(id), name: name)
        }
    }

    func setSongRegionColor(id: Int, colorARGB: UInt32) {
        editSongStructure("Recolor Song Region") {
            document.setSongStructureRegionColor(forID: Int32(id), colorARGB: colorARGB)
        }
    }

    /// The region editor's Done: name and color as one undo step.
    func editSongRegion(id: Int, name: String, colorARGB: UInt32) {
        editSongStructure("Edit Song Region") {
            document.beginCommandBatch("Edit Song Region")
            document.setSongStructureRegionName(forID: Int32(id), name: name)
            document.setSongStructureRegionColor(forID: Int32(id), colorARGB: colorARGB)
            document.endCommandBatch()
        }
    }

    func setActiveSongView(index: Int) {
        document.setSongStructureActiveView(index: index)
        reloadSongStructure()
    }

    @discardableResult
    func addSongView(name: String) -> Int {
        let idx = editSongStructure("Add Song View") {
            Int(document.addSongStructureView(name: name))
        }
        document.setSongStructureActiveView(index: idx)
        reloadSongStructure()
        return idx
    }

    @discardableResult
    func duplicateSongView(at index: Int, name: String) -> Int {
        let idx = editSongStructure("Duplicate Song View") {
            Int(document.duplicateSongStructureView(at: index, name: name))
        }
        document.setSongStructureActiveView(index: idx)
        reloadSongStructure()
        return idx
    }

    func renameSongView(at index: Int, name: String) {
        editSongStructure("Rename Song View") {
            document.renameSongStructureView(at: index, name: name)
        }
    }

    func deleteSongView(at index: Int) {
        editSongStructure("Delete Song View") {
            document.deleteSongStructureView(at: index)
        }
    }

    /// Build regions from the timing marks on `rowIndex` (desktop
    /// "Create Song Regions from Timing Track"). Returns regions created.
    @discardableResult
    func createSongRegionsFromTimingRow(_ rowIndex: Int) -> Int {
        editSongStructure("Create Song Regions") {
            Int(document.createSongRegionsFromTimingRow(Int32(rowIndex)))
        }
    }

    /// Sequence-face edits (Sequence Settings > Faces): one undo step
    /// each. Undo and redo re-render the Faces effects that use `names`
    /// and bump `sequenceFacesRevision`.
    @discardableResult
    func editSequenceFaces<T>(_ actionName: String, touching names: [String], _ edit: () -> T) -> T {
        performCoreUndoableEdit(actionName, refresh: { vm in
            vm.sequenceFacesRevision &+= 1
            vm.document.reRenderSequenceFaceEffects(names)
        }, edit)
    }

    /// B34 — jump the play head to tag `idx` (no-op if unset).
    func goToTag(_ idx: Int) {
        guard idx >= 0 && idx < 10 else { return }
        let pos = tagPositions[idx]
        if pos >= 0 { seekTo(ms: pos) }
    }

    /// Desktop GoToNextTag / GoToPriorTag: jump to the nearest set
    /// tag after/before the play head, wrapping around like desktop.
    func goToNextTag() {
        let set = tagPositions.filter { $0 >= 0 }.sorted()
        guard !set.isEmpty else { return }
        let next = set.first(where: { $0 > playPositionMS }) ?? set[0]
        seekTo(ms: next)
    }

    func goToPriorTag() {
        let set = tagPositions.filter { $0 >= 0 }.sorted()
        guard !set.isEmpty else { return }
        let prior = set.last(where: { $0 < playPositionMS }) ?? set[set.count - 1]
        seekTo(ms: prior)
    }

    /// B44: render only the loop region. Uses the existing
    /// per-model render primitive; touches every row so the output
    /// buffer gets refreshed across the range.
    func renderLoopRegion() {
        guard hasLoopRegion else { return }
        for (idx, row) in rows.enumerated() {
            if row.timing != nil { continue }
            renderRangeAndTrack(rowIndex: idx,
                                startMS: loopStartMS,
                                endMS: loopEndMS,
                                clear: false)
        }
    }

    func setVolume(_ vol: Int) {
        volume = max(0, min(100, vol))
        document.setAudioVolume(Int32(volume))
    }

    // F-4 playback speed. Applies the new rate to the audio engine
    // (if audible) and rebases the wall-clock reference so the
    // no-audio timer path keeps advancing from the current position
    // without an instantaneous jump.
    func setPlaybackSpeed(_ speed: Float) {
        let clamped = max(0.1, min(speed, 8.0))
        if abs(clamped - playSpeed) < 0.001 { return }
        playSpeed = clamped
        // Always push to the audio engine — it's a no-op when no
        // sequence is loaded and harmless to set ahead of a play().
        document.setAudioPlaybackRate(clamped)
        // Rebase the wall-clock anchor so the tick keeps advancing
        // from the current position at the new rate.
        if isPlaying && clockDrivesPlayhead {
            playbackStartTime = CFAbsoluteTimeGetCurrent()
            playbackStartMS = playPositionMS
        }
    }

    // MARK: - Playback Timer

    private func startPlaybackTimer() {
        // Not stopPlaybackTimer(): that would tell the remote-render
        // scheduler playback stopped just after play() said it started.
        playbackTimer?.invalidate()
        playbackTimer = nil
        let interval = Double(frameIntervalMS) / 1000.0
        playbackTimer = Timer.scheduledTimer(withTimeInterval: interval, repeats: true) { [weak self] _ in
            MainActor.assumeIsolated {
                guard let self else { return }

                if self.hasAudio && !self.clockDrivesPlayhead {
                    // Audio-driven: poll audio position
                    let pos = self.document.audioTellMS()
                    self.playPositionMS = Int(pos)

                    // One-shot range end (non-looping jukebox button).
                    if let stopAt = self.playbackStopAtMS, self.playPositionMS >= stopAt {
                        self.playbackStopAtMS = nil
                        self.playPositionMS = min(stopAt, self.sequenceDurationMS)
                        self.document.audioStop()
                        self.isPlaying = false
                        self.isPaused = false
                        self.stopPlaybackTimer()
                        self.document.blankOutputs()
                        return
                    }

                    let state = self.document.audioPlayingState()
                    // Audio naturally ending past the sequence length doesn't
                    // always flip _media_state to STOPPED — the backend only does
                    // that on explicit Stop(). Treat "past end" as end-of-playback.
                    if state == 2 || self.playPositionMS >= self.sequenceDurationMS {
                        self.playPositionMS = self.sequenceDurationMS
                        self.document.audioStop()
                        self.isPlaying = false
                        self.isPaused = false
                        self.stopPlaybackTimer()
                        self.document.blankOutputs()
                        return
                    }
                    // B33 play-loop: wrap back to loopStart when the
                    // head crosses loopEnd.
                    if self.loopPlayEnabled, self.hasLoopRegion,
                       self.playPositionMS >= self.loopEndMS {
                        self.seekTo(ms: self.loopStartMS)
                    }
                } else {
                    // Timer-driven: use wall clock elapsed since play
                    // started, scaled by the current playback speed
                    // (no audio, or past its end, so there is no
                    // audio engine time-pitch unit to ride).
                    let wallElapsed = CFAbsoluteTimeGetCurrent() - self.playbackStartTime
                    let elapsedMS = Int(wallElapsed * 1000.0 * Double(self.playSpeed))
                    let pos = self.playbackStartMS + elapsedMS
                    if pos >= self.sequenceDurationMS {
                        self.playPositionMS = self.sequenceDurationMS
                        self.isPlaying = false
                        self.isPaused = false
                        self.stopPlaybackTimer()
                        self.document.blankOutputs()
                        return
                    }
                    self.playPositionMS = pos
                    // One-shot range end (non-looping jukebox button).
                    if let stopAt = self.playbackStopAtMS, self.playPositionMS >= stopAt {
                        self.playbackStopAtMS = nil
                        self.playPositionMS = min(stopAt, self.sequenceDurationMS)
                        self.isPlaying = false
                        self.isPaused = false
                        self.stopPlaybackTimer()
                        self.document.blankOutputs()
                        return
                    }
                    // B33 play-loop: the audio takes over again when the
                    // loop starts inside it.
                    if self.loopPlayEnabled, self.hasLoopRegion,
                       self.playPositionMS >= self.loopEndMS {
                        self.seekTo(ms: self.loopStartMS)
                    }
                }

                self.sendOutputFrame()
            }
        }
    }

    private func stopPlaybackTimer() {
        playbackTimer?.invalidate()
        playbackTimer = nil
        document.remoteRendersPlaybackStopped()
    }

    // MARK: - Selection-scoped Preview Scrub

    /// Start a preview loop over `[startMS, endMS]`. Advances
    /// `playPositionMS` at frame rate; wraps back to `startMS` on
    /// reaching `endMS`. Audio isn't played. Silently skips if audio
    /// is playing — desktop parity: real playback wins.
    func startScrub(startMS: Int, endMS: Int) {
        guard endMS > startMS else { return }
        guard !isPlaying else { return }
        stopScrub()
        scrubStartMS = startMS
        scrubEndMS = endMS
        playPositionMS = startMS
        isScrubbing = true
        let interval = Double(frameIntervalMS) / 1000.0
        scrubTimer = Timer.scheduledTimer(withTimeInterval: interval, repeats: true) { [weak self] _ in
            MainActor.assumeIsolated {
                guard let self else { return }
                let next = self.playPositionMS + self.frameIntervalMS
                self.playPositionMS = (next >= self.scrubEndMS) ? self.scrubStartMS : next
            }
        }
    }

    func stopScrub() {
        scrubTimer?.invalidate()
        scrubTimer = nil
        isScrubbing = false
    }

    // MARK: - Background Rendering

    /// TOOLS-1b — drop the on-disk render cache for this sequence.
    func purgeRenderCache() {
        guard isSequenceLoaded else { return }
        document.purgeRenderCache()
    }

    /// TOOLS-1 — drop the shared downloaded-file cache. Independent of any
    /// loaded sequence (vendor catalog, images, model/shader downloads).
    func purgeDownloadCache() {
        document.purgeDownloadCache()
    }

    private static let fseqPendingMessage =
        "The sequence is saved. Its FSEQ is written when the render finishes."
    private static let fseqInterruptedMessage =
        "The sequence is saved, but the render was interrupted. It starts again when memory allows, or tap Render All. The FSEQ is written when it finishes."
    private static let fseqAbortedMessage =
        "FSEQ not written — the full render didn't finish. Render All and save again to write it."
    private static let fseqSkippedMessage =
        "FSEQ not written — the render couldn't start. Render All and save again to write it."
    private static let fseqCanvasMessage =
        "The sequence is saved, but its FSEQ was left as it was. This canvas mode sequence draws on the frames in it, which aren't loaded or no longer fit. Open the sequence again to load them. If that doesn't help, restore the file or the old length, or delete the file to start from black."
    private static let fseqWriteFailedMessage =
        "The sequence is saved, but its FSEQ couldn't be written. Check that the FSEQ folder is still available and that there is enough free storage, then save again."

    private static let fseqClosedMessage =
        "The sequence is saved. Its FSEQ was not written because the sequence was closed before the render finished."
    private static let fseqBackgroundMessage =
        "FSEQ not written — the render stopped when xLights went to the background. Render All and save again to write it."

    /// For a new musical sequence, until it is closed or gets an audio file that can be read.
    static let audioNotReadMessage =
        "The audio file couldn't be read, so the new sequence is 30 seconds long. You can change both in Sequence Settings."

    func dropAudioNotReadBanner() {
        if warningBannerMessage == Self.audioNotReadMessage { warningBannerMessage = nil }
    }

    private func dropPendingFseq(_ message: String) {
        guard pendingFseqPath != nil else { return }
        pendingFseqPath = nil
        warningBannerMessage = message
    }

    private func fseqNotWrittenMessage(_ fseqPath: String) -> String {
        guard document.keepsCanvasFseq(atPath: fseqPath) else { return Self.fseqWriteFailedMessage }
        let source = document.canvasFramesPath()
        if source.isEmpty || source == fseqPath { return Self.fseqCanvasMessage }
        // Saved under a new name: opening it again would not find the frames.
        let name = (source as NSString).lastPathComponent
        return "The sequence is saved, but no FSEQ was written for it. This canvas mode sequence draws on the frames in \(name), which aren't loaded or no longer fit. Restore that file, open the original sequence and use Save As again, or delete the file to start from black."
    }

    /// Write the fseq a save had to skip, now that the render is complete.
    private func writePendingFseq() {
        guard let fseqPath = pendingFseqPath else { return }
        if renderInterrupted || renderGaveUp {
            // The render that starts again (or the user's Render All) writes
            // it. Only the save's own banner is replaced, so a dismissed one
            // doesn't come back on every edit.
            if renderInterrupted && warningBannerMessage == Self.fseqPendingMessage {
                warningBannerMessage = Self.fseqInterruptedMessage
            }
            return
        }
        // Out of storage: it stays queued for the Render All that then fits.
        if document.wasRenderAborted() && showStorageProblem() { return }
        pendingFseqPath = nil
        if document.wasRenderAborted() {
            warningBannerMessage = Self.fseqAbortedMessage
            return
        }
        if warningBannerMessage == Self.fseqPendingMessage
            || warningBannerMessage == Self.fseqInterruptedMessage { warningBannerMessage = nil }
        // With edits since that save the frames no longer match the .xsq; the
        // next save writes it.
        guard isSequenceLoaded, !document.isSequenceDirty(),
              FolderConfig.fseqPath(forXsq: document.currentSequencePath()) == fseqPath else { return }
        _ = XLSequenceDocument.obtainAccess(toPath: fseqPath, enforceWritable: true)
        if !document.writeFseq(toPath: fseqPath) {
            print("writePendingFseq: fseq write to \(fseqPath) failed")
            warningBannerMessage = fseqNotWrittenMessage(fseqPath)
        } else {
            KeepAwake.set(.rendered, false)
        }
    }

    /// Render again from the start after an interruption. Waits while the frames
    /// are in use, since a full render blanks them first.
    private func resumeInterruptedRender() {
        guard renderInterrupted, isSequenceLoaded, !isRendering, !memoryWarning,
              !renderSuspended, !isBusyLoading, !layoutEditorOpen,
              !isPlaying, !isScrubbing, !isOutputting, !document.isExportInProgress(),
              UIApplication.shared.applicationState == .active else { return }
        if interruptedByMemory {
            guard renderRestarts < Self.maxRenderRestarts else {
                // A waiting fseq stays queued for that Render All.
                renderInterrupted = false
                interruptedByMemory = false
                renderGaveUp = true
                warningBannerMessage = Self.renderGaveUpMessage
                return
            }
            renderRestarts += 1
        }
        beginFreshRender()
    }

    /// The document changed (opened, closed, replaced): an interruption of the
    /// previous one's render says nothing about this one.
    func resetRenderInterruption() {
        renderInterrupted = false
        interruptedByMemory = false
        memoryHitRender = false
        renderGaveUp = false
        renderRestarts = 0
        fullRenderSeconds = nil
        dropStorageBanner()
        storageRenderMS = nil
    }

    /// The frames in memory are not in an fseq: stay awake so they aren't lost,
    /// unless rendering them again is quick.
    private func keepAwakeForUnsavedRender() {
        if let seconds = fullRenderSeconds, seconds < Self.quickRenderSeconds { return }
        KeepAwake.set(.rendered, true)
    }

    /// Say so when the sequence doesn't fit the free storage, so can't render.
    @discardableResult
    func showStorageProblem() -> Bool {
        guard var problem = document.renderStorageProblem else {
            dropStorageBanner()
            return false
        }
        storageRenderMS = nil
        if pendingFseqPath != nil { problem += " The FSEQ is written when the render finishes." }
        warningBannerMessage = problem
        storageBannerMessage = problem
        return true
    }

    private func dropStorageBanner() {
        if storageBannerMessage != nil && warningBannerMessage == storageBannerMessage {
            warningBannerMessage = nil
        }
        storageBannerMessage = nil
    }

    /// The duration changed, so the sequence may fit the free storage now, or no
    /// longer. The render that was refused starts once it fits, and starts again
    /// if another change stops it. The change itself looked at the storage only
    /// once, so a refusal is left to the render setup, which can wait for space
    /// to come back and shows the banner if it doesn't.
    func storageNeedChanged() {
        // Resized frames are blank, so there is no render left to keep.
        if document.wasRenderAborted() { KeepAwake.set(.rendered, false) }
        let refused = document.renderStorageNeeded() > 0
        if refused && renderSuspended {
            showStorageProblem()
            return
        }
        let wasRefused = storageBannerMessage != nil
        if !refused { dropStorageBanner() }
        guard refused || wasRefused
            || (storageRenderMS != nil && storageRenderMS != Int(sequenceDurationMS)) else { return }
        if renderSuspended {
            noteSuspendedDirty(rowIndex: -1, startMS: 0, endMS: Int(sequenceDurationMS))
        } else {
            storageRenderMS = Int(sequenceDurationMS)
            startBackgroundRender()
        }
    }

    func startBackgroundRender() {
        guard isSequenceLoaded else { return }
        renderRestarts = 0
        // A setup that hasn't started yet will see everything this request
        // would, so let it stand rather than queue a second full setup.
        if let token = renderSetupToken, token.isQueued { return }
        // Already rendering → RenderAll aborts the running pass and waits for
        // its workers before it reallocates anything (on the setup queue, so
        // the spinner keeps spinning meanwhile). The per-model progress sheet
        // has to come down first: its timer walks the jobs that abort destroys.
        if isRendering { showingRenderProgress = false }
        beginFreshRender()
    }

    /// Render All from the toolbar, a menu or the command palette. While the
    /// last one is still being set up a repeat would only queue another full
    /// setup behind it, so it's ignored.
    func requestRenderAll() {
        if let token = renderSetupToken, token.isPending { return }
        startBackgroundRender()
    }

    private func beginFreshRender() {
        isRendering = true
        fullRenderStart = ProcessInfo.processInfo.systemUptime
        let hadUnsavedRender = KeepAwake.isOn(.rendered)
        isRenderDone = false
        renderProgress = 0
        let wasInterrupted = renderInterrupted
        let wasByMemory = interruptedByMemory
        renderInterrupted = false
        interruptedByMemory = false
        memoryHitRender = false
        renderGaveUp = false
        renderPollTimer?.invalidate()
        renderPollTimer = nil
        renderSetupToken?.cancel()
        let token = RenderSetupToken()
        renderSetupToken = token
        let doc = document
        Self.renderSetupQueue.async { [weak self] in
            // Replaced or cancelled while it waited: whoever did that owns the
            // render state now.
            guard token.begin() else { return }
            // Here and not before queuing: an earlier setup still running on
            // this queue would hold the models. The main thread never waits
            // for this queue. The previous render stops first, as preparing can
            // resize a group it is using.
            let prepared = doc.abortRenderAndWait(5.0) && DispatchQueue.main.sync { doc.prepareGroupsForRender() }
            // A canvas mode sequence can't draw over what a stopped render has drawn
            // already. Not when cancelled: another sequence can be opening then.
            if prepared && token.isPending { doc.reloadLostCanvasFrames() }
            let started = prepared && doc.renderAll()
            if token.finish() {
                // Cancelled while it was being set up. The canceller's abort
                // can have run before this pass existed, so stop it here.
                if started { _ = doc.abortRenderAndWait(3.0) }
                return
            }
            DispatchQueue.main.async {
                MainActor.assumeIsolated {
                    guard let self, self.renderSetupToken === token else { return }
                    if started {
                        // Until the pass is registered `isRenderDone()` reads
                        // true, so only start polling now. Setup can take
                        // seconds on a large show.
                        self.pollFullRender()
                        return
                    }
                    // No pass was registered (models being rebuilt, previous
                    // render still draining, or no valid sequence data).
                    // `isRenderDone()` reads true immediately, so polling would
                    // flip the UI to "rendered" with nothing rendered — clear
                    // the state instead.
                    print("SequencerViewModel: render pass skipped; nothing was rendered")
                    self.isRendering = false
                    self.isRenderDone = false
                    // The last render's frames may still be there, unsaved.
                    if hadUnsavedRender && !doc.wasRenderAborted() { KeepAwake.set(.rendered, true) }
                    self.renderProgress = 0
                    if self.showStorageProblem() {
                        // Trying again by itself wouldn't help. A waiting fseq
                        // stays queued for the Render All that then fits.
                        self.memoryHitRender = false
                        return
                    }
                    if (wasInterrupted || self.renderInterrupted || self.memoryHitRender) && self.isSequenceLoaded {
                        self.renderInterrupted = true
                        self.interruptedByMemory = self.interruptedByMemory || wasByMemory || self.memoryHitRender
                        self.memoryHitRender = false
                    } else {
                        self.dropPendingFseq(Self.fseqSkippedMessage)
                    }
                }
            }
        }
    }

    /// Poll for completion + progress fraction
    private func pollFullRender() {
        let doc = document
        renderPollTimer?.invalidate()
        var polls = 0
        let timer = Timer(timeInterval: 0.25, repeats: true) { [weak self] timer in
            // Timer isn't Sendable, so we can't reference `timer` from
            // inside the assumeIsolated body — invalidate it out here
            // before crossing into main-actor land.
            let done = doc.isRenderDone()
            let fraction = Double(doc.renderProgressFraction())
            if done { timer.invalidate() }
            MainActor.assumeIsolated {
                guard let self else { return }
                if done {
                    // A memory warning (or a cancel whose abort timed out)
                    // stops the pass early; that isn't a finished render.
                    let aborted = doc.wasRenderAborted()
                    self.finishFullRender(aborted: aborted)
                    // Desktop "Bell on Render Completion" pref (default OFF).
                    if !aborted && UserDefaults.standard.bool(forKey: "bellOnRenderComplete") {
                        AudioServicesPlaySystemSound(1057)
                    }
                } else {
                    self.renderProgress = fraction
                    polls += 1
                    if polls % 4 == 0 { self.renderingPreviewRevision &+= 1 }
                }
            }
        }
        // .common, so progress and the previews keep updating while the grid
        // is being scrolled or pinched (a scheduledTimer pauses in .tracking).
        RunLoop.main.add(timer, forMode: .common)
        renderPollTimer = timer
    }

    /// The full render's pass is done: take its result.
    private func finishFullRender(aborted: Bool) {
        renderPollTimer = nil
        isRendering = false
        renderedBackgroundsRevision &+= 1
        isRenderDone = !aborted
        if aborted {
            // Low memory stopped it: start again once memory recovers.
            if memoryHitRender && isSequenceLoaded {
                renderInterrupted = true
                interruptedByMemory = true
            }
        } else {
            fullRenderSeconds = ProcessInfo.processInfo.systemUptime - fullRenderStart
            keepAwakeForUnsavedRender()
            renderInterrupted = false
            interruptedByMemory = false
            renderRestarts = 0
            if warningBannerMessage == Self.renderGaveUpMessage {
                warningBannerMessage = nil
            }
            dropStorageBanner()
            storageRenderMS = nil
        }
        memoryHitRender = false
        renderProgress = aborted ? 0 : 1
        writePendingFseq()
    }

    /// Stop following the full render and drop its state. The caller aborts
    /// the render itself (or closes the sequence, which does).
    private func cancelBackgroundRender() {
        renderSetupToken?.cancel()
        renderSetupToken = nil
        renderPollTimer?.invalidate()
        renderPollTimer = nil
        isRendering = false
        renderProgress = 0
        // The per-model progress sheet polls the batch list on its own
        // 0.25s main-loop timer. Anything that goes on to abort/drain
        // the batch has to take the sheet down first, or that timer
        // keeps walking jobs that are being destroyed underneath it.
        showingRenderProgress = false
    }

    /// Start (or reuse) a short poll that bumps
    /// `renderedBackgroundsRevision` once `isRenderDone()` returns
    /// true. Call this after any render kickoff (per-effect edit,
    /// range re-render, move/delete) so the effect grid redraws once
    /// the renderer finishes populating effect background geometry.
    /// Multiple concurrent render kickoffs coalesce into a single
    /// running poll via `renderPollInFlight`. Uses
    /// `DispatchQueue.main.asyncAfter` rather than `Timer` because
    /// Timers schedule on RunLoop `.default` only — during pinch /
    /// scroll interactions the RunLoop is in `.tracking` mode and
    /// the timer pauses. asyncAfter fires in all RunLoop modes.
    @MainActor
    func trackRenderCompletion() {
        guard !renderPollInFlight else { return }
        renderPollInFlight = true
        scheduleRenderPoll()
    }

    @MainActor
    private func scheduleRenderPoll() {
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.15) { [weak self] in
            guard let self = self else { return }
            if self.document.isRenderDone() {
                self.renderPollInFlight = false
                self.renderedBackgroundsRevision &+= 1
                if !self.isRendering {
                    self.writePendingFseq()
                    // An edit's frames are newer than the fseq.
                    if self.isSequenceLoaded, self.document.isSequenceDirty(),
                       !self.document.wasRenderAborted() {
                        self.keepAwakeForUnsavedRender()
                    }
                }
            } else {
                self.scheduleRenderPoll()
            }
        }
    }

    /// Wrappers around the two `document.render…` entry points that
    /// always start a completion-tracking poll. Every render-triggering
    /// call site in this file goes through one of these so the grid
    /// stays in sync with the renderer.
    private func renderEffectAndTrack(rowIndex: Int, effectIndex: Int) {
        if renderSuspended {
            noteSuspendedDirty(rowIndex: rowIndex, startMS: 0, endMS: Int(sequenceDurationMS))
            return
        }
        document.renderEffect(forRow: Int32(rowIndex), at: Int32(effectIndex))
        trackRenderCompletion()
    }
    private func renderRangeAndTrack(rowIndex: Int,
                                      startMS: Int, endMS: Int,
                                      clear: Bool) {
        if renderSuspended {
            noteSuspendedDirty(rowIndex: rowIndex, startMS: startMS, endMS: endMS)
            return
        }
        document.renderRange(forRow: Int32(rowIndex),
                              startMS: Int32(startMS),
                              endMS: Int32(endMS),
                              clear: clear)
        trackRenderCompletion()
    }

    /// Re-render what a collaboration change touched: the one place remote
    /// changes reach the renderer, following the core's plan
    /// (Collab::PlanRender, the desktop's rule too). Rows go through the
    /// core's visible-range-first scheduler (rendered now when on screen or
    /// while playing, otherwise when scrolled to, at playback, when idle, or
    /// before an fseq write); a layout change renders the models it changed;
    /// media changes and arriving files render everything, since effects on
    /// any row may use them. All defer while background render is
    /// suspended, like a local edit.
    func markCollabChangeForRender(_ change: XLCollabChange) {
        guard isSequenceLoaded else { return }
        let start = change.startMS < 0 ? 0 : change.startMS
        let end = change.endMS < 0 ? sequenceDurationMS : change.endMS
        switch change.renderKind {
        case .nothing:
            return
        case .rows:
            if renderSuspended {
                noteSuspendedDirty(rowIndex: -1, startMS: start, endMS: end)
                return
            }
            document.markRemoteChange(rows: change.rows,
                                      fromMS: Int32(change.startMS),
                                      toMS: Int32(change.endMS))
            trackRenderCompletion()
        case .models:
            if renderSuspended {
                noteSuspendedDirty(rowIndex: -1, startMS: 0, endMS: sequenceDurationMS)
                return
            }
            for name in change.modelNames {
                collab.session?.renderModel(named: name, startMS: -1, endMS: -1)
            }
            trackRenderCompletion()
        case .everything:
            if renderSuspended {
                noteSuspendedDirty(rowIndex: -1, startMS: 0, endMS: sequenceDurationMS)
                return
            }
            startBackgroundRender()
        @unknown default:
            return
        }
    }

    /// A joined sequence is about to replace the open one (called
    /// synchronously by the bridge): stop everything that reads it, as
    /// opening a sequence does.
    func quiesceForCollabSequenceReplace() {
        if isOutputting { _ = toggleOutput() }
        stopPlayback()
        stopDirtyPolling()
        stopAutosaveTimer()
        cancelBackgroundRender()
        isRenderDone = false
        clearSelection()
        isSequenceLoaded = false
        dropPendingFseq(Self.fseqClosedMessage)
        resetRenderInterruption()
        setRows([])
    }

    func startCollabDirtyPolling() {
        startDirtyPolling()
        scheduleBrokenMediaScan()
    }

    /// Accumulate a deferred re-render while `renderSuspended`. Multiple
    /// rows collapse to a whole-sequence render-all on resume (rowIndex
    /// -1); a single repeatedly-edited row keeps its widened range so a
    /// focused resume render stays cheap.
    private func noteSuspendedDirty(rowIndex: Int, startMS: Int, endMS: Int) {
        guard let cur = suspendedDirtyRange else {
            suspendedDirtyRange = (rowIndex, startMS, endMS)
            return
        }
        if cur.rowIndex == rowIndex {
            suspendedDirtyRange = (rowIndex, min(cur.startMS, startMS), max(cur.endMS, endMS))
        } else {
            suspendedDirtyRange = (-1, 0, Int(sequenceDurationMS))
        }
    }

    /// Toggle the desktop-style background-render suspend. On enable,
    /// per-edit re-renders stop firing (edits still mutate the sequence;
    /// they just don't trigger the renderer). On disable, any deferred
    /// dirty range is rendered in one pass so the grid + output catch up.
    func toggleRenderSuspended() {
        renderSuspended.toggle()
        if renderSuspended { return }
        guard let dirty = suspendedDirtyRange else { return }
        suspendedDirtyRange = nil
        if dirty.rowIndex < 0 {
            beginFreshRender()
        } else {
            renderRangeAndTrack(rowIndex: dirty.rowIndex,
                                startMS: dirty.startMS,
                                endMS: dirty.endMS,
                                clear: true)
        }
    }

    func togglePreview() {
        showPreview.toggle()
    }

    /// Set the model shown in the Model Preview pane to the model at the given
    /// grid row. Tapping the same row again clears the selection. Non-model
    /// rows (e.g. timings) are ignored.
    func selectPreviewModel(rowIndex: Int) {
        let name = document.rowModelName(at: Int32(rowIndex))
        if name.isEmpty { return }
        if previewModelName == name {
            previewModelName = nil
        } else {
            previewModelName = name
        }
    }

    /// Set the Model Preview's model without toggling — used when effect
    /// selection should drive the preview and repeated selections on the
    /// same row must not deselect.
    func setPreviewModel(rowIndex: Int) {
        let name = document.rowModelName(at: Int32(rowIndex))
        if name.isEmpty { return }
        previewModelName = name
    }

    // MARK: - Controller Output

    /// Toggle controller output. Returns nil on success (either
    /// successfully started, or successfully stopped); returns a
    /// user-facing error message when a start attempt fails so the
    /// caller can surface it. The two failure modes — no controllers
    /// configured vs. controllers configured but none reachable — get
    /// distinct messages because the remediation differs (set up
    /// controllers vs. check the network).
    @discardableResult
    func toggleOutput() -> String? {
        if isOutputting {
            document.stopOutput()
            isOutputting = false
            return nil
        }
        if let refusal = collabOutputRefusal {
            return refusal
        }
        if document.outputCount() == 0 {
            return "No controllers are configured for this show. Set up controllers in desktop xLights and copy the show folder to the iPad."
        }
        isOutputting = document.startOutput()
        if !isOutputting {
            return "Couldn't reach any of the configured controllers. Check that the iPad is on the same network as the controllers."
        }
        return nil
    }

    private func sendOutputFrame() {
        if isOutputting {
            document.outputFrame(Int32(playPositionMS))
        }
    }

    // MARK: - Effect Selection & Editing

    func selectEffect(rowIndex: Int, effectIndex: Int) {
        let row = rows[rowIndex]
        let effect = row.effects[effectIndex]
        let sel = EffectSelection(
            rowIndex: rowIndex,
            effectIndex: effectIndex,
            name: effect.name,
            startTimeMS: effect.startTimeMS,
            endTimeMS: effect.endTimeMS
        )
        selectedEffect = sel
        selectedEffects = [sel]
        showInspector = true
        // Route the Model Preview to this effect's model so the scrub
        // loop below is visible in the pane.
        setPreviewModel(rowIndex: rowIndex)
        startScrub(startMS: effect.startTimeMS, endMS: effect.endTimeMS)

        // Merge settings map (E_/B_/T_) and palette map (C_) into a single
        // observed dictionary so the SwiftUI controls re-render on change.
        var merged: [String: String] = [:]
        let settings = document.effectSettings(forRow: Int32(rowIndex), at: Int32(effectIndex))
        for (k, v) in settings { merged[k] = v }
        let palette = document.effectPalette(forRow: Int32(rowIndex), at: Int32(effectIndex))
        for (k, v) in palette { merged[k] = v }
        selectedEffectSettings = merged

        // Load (and cache) the effect-specific metadata.
        selectedEffectMetadata = loadEffectMetadata(effect.name)

        // canvasMode auto-enable (desktop JsonEffectPanel.cpp:2187):
        // effects flagged canvasMode (Adjust/Kaleidoscope/Warp) need the
        // Canvas layer mode; turn it on when the setting is still absent
        // so an explicit user un-check is respected.
        if selectedEffectMetadata?.canvasMode == true,
           merged["T_CHECKBOX_Canvas"] == nil {
            if document.setEffectSettingValue("1", forKey: "T_CHECKBOX_Canvas",
                                               inRow: Int32(rowIndex), at: Int32(effectIndex)) {
                selectedEffectSettings["T_CHECKBOX_Canvas"] = "1"
            }
        }

        // Shared metadata is the same for every effect; load once and reuse.
        if bufferMetadata == nil { bufferMetadata = loadSharedMetadata("Buffer") }
        if colorMetadata == nil { colorMetadata = loadSharedMetadata("Color") }
        if blendingMetadata == nil { blendingMetadata = loadSharedMetadata("Blending") }
    }

    func clearSelection() {
        selectedEffect = nil
        selectedEffects = []
        selectedEffectSettings = [:]
        selectedEffectMetadata = nil
        stopScrub()
    }

    /// Re-read the selected effect's settings + palette map from the
    /// document and kick the SwiftUI observables. Used when a bulk
    /// write happens outside the usual per-setting `setSettingValue`
    /// path — e.g. applying a saved palette file replaces all 8
    /// `C_BUTTON_Palette*` at once on the native side.
    /// The effect may also have another type now (linked to a symbol,
    /// converted, or either undone), so the names and the panel follow too.
    func refreshSelectedEffectSettings() {
        refreshSelectedEffectTypes()
        guard let sel = selectedEffect else { return }
        var merged: [String: String] = [:]
        let settings = document.effectSettings(forRow: Int32(sel.rowIndex),
                                                at: Int32(sel.effectIndex))
        for (k, v) in settings { merged[k] = v }
        let palette = document.effectPalette(forRow: Int32(sel.rowIndex),
                                              at: Int32(sel.effectIndex))
        for (k, v) in palette { merged[k] = v }
        selectedEffectSettings = merged
        renderEffectAndTrack(rowIndex: sel.rowIndex, effectIndex: sel.effectIndex)
    }

    private func refreshSelectedEffectTypes() {
        func current(_ s: EffectSelection) -> EffectSelection {
            let name = document.effectName(forRow: Int32(s.rowIndex), at: Int32(s.effectIndex))
            guard !name.isEmpty, name != s.name else { return s }
            return EffectSelection(rowIndex: s.rowIndex, effectIndex: s.effectIndex,
                                   name: name, startTimeMS: s.startTimeMS, endTimeMS: s.endTimeMS)
        }
        let all = Set(selectedEffects.map(current))
        if all != selectedEffects { selectedEffects = all }
        if let sel = selectedEffect {
            let now = current(sel)
            if now != sel {
                selectedEffect = now
                selectedEffectMetadata = loadEffectMetadata(now.name)
            }
        }
    }

    /// Reset the selected effect's settings panel back to the effect's
    /// defaults — desktop parity for the per-panel right-click "Reset
    /// panel" action (each effect panel's reset clears its controls to
    /// the effect default). On iPad there's one combined inspector, so
    /// this clears the whole effect settings string (E_/B_/T_) and the
    /// palette back to defaults in a single undoable step. Captures the
    /// prior settings + palette strings so Cmd+Z restores them verbatim.
    func resetSelectedEffectToDefaults() {
        guard let sel = selectedEffect else { return }
        let r = Int32(sel.rowIndex)
        let i = Int32(sel.effectIndex)
        let prevSettings = document.effectSettingsString(forRow: r, at: i)
        let prevPalette = document.effectPaletteString(forRow: r, at: i)
        // Empty settings string resets to effect defaults (SetSettings("")).
        // A two-colour default palette mirrors a freshly-dropped effect.
        let defaultPalette = "C_BUTTON_Palette1=#FF0000,C_CHECKBOX_Palette1=1,C_BUTTON_Palette2=#00FF00,C_CHECKBOX_Palette2=1"
        guard document.replaceEffectSettings("", palette: defaultPalette,
                                             inRow: r, atIndex: i) else { return }
        refreshSelectedEffectSettings()
        inspectorRevision &+= 1
        undoManager.registerUndo(withTarget: self) { vm in
            vm.restoreEffectSettingsString(prevSettings, palette: prevPalette,
                                           rowIndex: sel.rowIndex, effectIndex: sel.effectIndex)
        }
        undoManager.setActionName("Reset Panel to Defaults")
    }

    /// Undo/redo helper for `resetSelectedEffectToDefaults`: restores a
    /// captured settings + palette string pair and re-registers the
    /// inverse so the reset can be repeatedly toggled.
    func restoreEffectSettingsString(_ settings: String, palette: String,
                                     rowIndex: Int, effectIndex: Int) {
        let r = Int32(rowIndex)
        let i = Int32(effectIndex)
        let curSettings = document.effectSettingsString(forRow: r, at: i)
        let curPalette = document.effectPaletteString(forRow: r, at: i)
        // replaceEffectSettings skips an empty palette; pass a sentinel so
        // a previously-empty palette still round-trips on undo.
        let pal = palette.isEmpty ? "C_BUTTON_Palette1=#FFFFFF" : palette
        guard document.replaceEffectSettings(settings, palette: pal,
                                             inRow: r, atIndex: i) else { return }
        if selectedEffect?.rowIndex == rowIndex
            && selectedEffect?.effectIndex == effectIndex {
            refreshSelectedEffectSettings()
        } else {
            renderEffectAndTrack(rowIndex: rowIndex, effectIndex: effectIndex)
        }
        inspectorRevision &+= 1
        undoManager.registerUndo(withTarget: self) { vm in
            vm.restoreEffectSettingsString(curSettings, palette: curPalette,
                                           rowIndex: rowIndex, effectIndex: effectIndex)
        }
    }

    /// Replace the full selection set (marquee result). If `newSet` is
    /// empty, acts like `clearSelection`. If size 1, promotes that
    /// effect to the single-select path so inspector + scrub + drag
    /// handles all work normally. For N > 1 (G41): `preferredAnchor`
    /// when it is in `newSet`, or else the top-left effect (smallest
    /// row, then smallest effectIndex), drives the inspector. Individual property
    /// controls read the anchor's values; the header chrome counts the
    /// full set so bulk operations (G11/G14) can target every member.
    /// Scrub is suppressed — the scrub loop is single-effect only.
    func setMultiSelection(_ newSet: Set<EffectSelection>,
                           preferredAnchor: EffectSelection? = nil) {
        if newSet.isEmpty {
            clearSelection()
            return
        }
        if newSet.count == 1, let only = newSet.first {
            selectEffect(rowIndex: only.rowIndex, effectIndex: only.effectIndex)
            return
        }
        stopScrub()

        // Default anchor = top-left: smallest rowIndex, then smallest
        // effectIndex. Matches desktop's "first selected" in the
        // common marquee case. Falls back to the raw first on ties
        // (won't happen — (row,idx) tuples are unique).
        let anchor = preferredAnchor.flatMap({ newSet.contains($0) ? $0 : nil }) ?? newSet.min(by: { a, b in
            if a.rowIndex != b.rowIndex { return a.rowIndex < b.rowIndex }
            return a.effectIndex < b.effectIndex
        })!

        selectedEffect = anchor
        selectedEffects = newSet
        showInspector = true
        setPreviewModel(rowIndex: anchor.rowIndex)

        // Load anchor's merged settings + metadata so the inspector
        // renders current values. Identical to the single-select
        // path except scrub is skipped.
        var merged: [String: String] = [:]
        let settings = document.effectSettings(forRow: Int32(anchor.rowIndex),
                                                at: Int32(anchor.effectIndex))
        for (k, v) in settings { merged[k] = v }
        let palette = document.effectPalette(forRow: Int32(anchor.rowIndex),
                                              at: Int32(anchor.effectIndex))
        for (k, v) in palette { merged[k] = v }
        selectedEffectSettings = merged
        selectedEffectMetadata = loadEffectMetadata(anchor.name)
        if bufferMetadata == nil { bufferMetadata = loadSharedMetadata("Buffer") }
        if colorMetadata == nil { colorMetadata = loadSharedMetadata("Color") }
        if blendingMetadata == nil { blendingMetadata = loadSharedMetadata("Blending") }
    }

    /// Whether the inspector is in multi-effect mode. True when more
    /// than one effect is selected; drives the "N effects selected"
    /// header chrome (G41) and gates bulk context-menu entries
    /// (G11/G14).
    var isMultiEffectSelection: Bool {
        selectedEffects.count > 1
    }

    private func effectSelection(rowIndex: Int, effectIndex: Int) -> EffectSelection? {
        guard rowIndex >= 0, rowIndex < rows.count,
              effectIndex >= 0, effectIndex < rows[rowIndex].effects.count else { return nil }
        let e = rows[rowIndex].effects[effectIndex]
        return EffectSelection(rowIndex: rowIndex, effectIndex: effectIndex,
                               name: e.name, startTimeMS: e.startTimeMS, endTimeMS: e.endTimeMS)
    }

    /// ⌘/Ctrl-tap additive toggle (desktop `EffectsGrid` Ctrl-click).
    /// Adds the effect to the multi-selection if absent, removes it if
    /// present. Routes through `setMultiSelection` so the inspector +
    /// anchor bookkeeping stays in one place.
    func toggleSelectEffect(rowIndex: Int, effectIndex: Int) {
        guard let sel = effectSelection(rowIndex: rowIndex, effectIndex: effectIndex) else { return }
        var set = selectedEffects
        if set.contains(sel) { set.remove(sel) } else { set.insert(sel) }
        setMultiSelection(set)
    }

    /// ⇧-tap extend (desktop `EffectsGrid` Shift-click). Extends the
    /// selection from the current anchor (`selectedEffect`, or the
    /// tapped effect when nothing is selected yet) to the tapped
    /// effect: every effect on the rows spanned by the two, whose time
    /// range overlaps the anchor→target time span, joins the set.
    func extendSelectEffect(rowIndex: Int, effectIndex: Int) {
        guard let target = effectSelection(rowIndex: rowIndex, effectIndex: effectIndex) else { return }
        guard let saved = selectedEffect else {
            selectEffect(rowIndex: rowIndex, effectIndex: effectIndex)
            return
        }
        // Re-read it so the set doesn't also get the saved copy when its
        // times are out of date (EffectSelection hashes on them too).
        let anchor = effectSelection(rowIndex: saved.rowIndex, effectIndex: saved.effectIndex) ?? saved
        let rowLo = min(anchor.rowIndex, target.rowIndex)
        let rowHi = max(anchor.rowIndex, target.rowIndex)
        let timeLo = min(anchor.startTimeMS, target.startTimeMS)
        let timeHi = max(anchor.endTimeMS, target.endTimeMS)
        var set: Set<EffectSelection> = []
        for r in rowLo...rowHi {
            guard r >= 0, r < rows.count, rows[r].timing == nil else { continue }
            for (eIdx, e) in rows[r].effects.enumerated() {
                if e.endTimeMS >= timeLo && e.startTimeMS <= timeHi {
                    set.insert(EffectSelection(rowIndex: r, effectIndex: eIdx,
                                                name: e.name,
                                                startTimeMS: e.startTimeMS,
                                                endTimeMS: e.endTimeMS))
                }
            }
        }
        set.insert(anchor)
        set.insert(target)
        // Keep the anchor as the inspector anchor rather than letting
        // `setMultiSelection` pick top-left, so repeated shift-taps
        // extend from the same origin (desktop behaviour).
        setMultiSelection(set, preferredAnchor: anchor)
    }

    // MARK: - Metadata Loading

    func loadEffectMetadata(_ effectName: String) -> EffectMetadata? {
        if let cached = metadataCache[effectName] { return cached }
        let json = document.metadataJson(forEffectNamed: effectName)
        guard let md = parseEffectMetadata(json) else { return nil }
        metadataCache[effectName] = md
        return md
    }

    private func loadSharedMetadata(_ name: String) -> EffectMetadata? {
        let json = document.sharedMetadataJsonNamed(name)
        return parseEffectMetadata(json)
    }

    // MARK: - Effect Setting Access (by key)

    /// Read a single setting value, falling back to the metadata default if the
    /// effect hasn't explicitly stored a value for this key. Reads from the
    /// observed selectedEffectSettings dict so SwiftUI tracks the dependency
    /// and re-renders controls when values change.
    func settingValue(forKey key: String, defaultValue: String) -> String {
        if let cached = selectedEffectSettings[key], !cached.isEmpty {
            return cached
        }
        return defaultValue
    }

    static let stateDefinitionKey = "E_CHOICE_State_StateDefinition"
    static let stateNameKey = "E_CHOICE_State_State"

    /// The states of the definition the selected State effect uses,
    /// with <ALL> first. The "states" dynamic source lists definitions.
    func stateNamesForSelectedEffect() -> [String] {
        guard let sel = selectedEffect else { return [] }
        return document.stateNames(
            forRow: Int32(sel.rowIndex),
            definition: settingValue(forKey: Self.stateDefinitionKey, defaultValue: ""))
    }

    /// Resolve a JSON metadata `dynamicOptions` source to an option list.
    /// Mirrors desktop's JsonEffectPanel repopulate lambdas. Returns [] if
    /// no effect is selected (state/face/node sources need the effect's
    /// parent element's model) or if the source is unknown.
    /// `propertyId` is only consulted for `source == "effect"`, where it
    /// becomes the setting id passed to `RenderableEffect::GetSettingOptions`.
    func dynamicOptions(source: String, propertyId: String) -> [String] {
        switch source {
        case "timingTracks":
            return document.timingTrackNames()
        case "lyricTimingTracks":
            return document.lyricTimingTrackNames()
        case "cameras":
            // PerPreviewCamera: "2D" plus every 3D camera defined in
            // the show's ViewpointMgr. Populated by Phase D-3's
            // ViewpointMgr bridging at show-load time.
            return document.perPreviewCameraNames()
        case "audioTracks":
            // FX-3: alt audio tracks (e.g. HTDemucs stems) the VU Meter
            // / Music effects can analyze. Sequence-level, so resolved
            // without a selected effect. Index -1 (the main track) is
            // implicit in the effect's own default; the choice lists the
            // named alternates.
            let n = document.altTrackCount()
            guard n > 0 else { return [] }
            return (0..<n).map { document.altTrackDisplayName(at: $0) }
        default:
            break
        }

        guard let sel = selectedEffect else { return [] }
        let row = Int32(sel.rowIndex)
        let idx = Int32(sel.effectIndex)
        switch source {
        case "states":
            return document.states(forRow: row, at: idx)
        case "bufferStyles":
            return document.bufferStyles(forRow: row, at: idx)
        case "faces":
            return document.faces(forRow: row, at: idx)
        case "modelNodeNames":
            return document.modelNodeNames(forRow: row, at: idx)
        case "elementsWithEffects":
            return document.elementNamesWithEffects(forRow: row)
        case "goboSlots1", "goboSlots2":
            // the Moving Head Beam tab's gobo choice: slot names of that wheel
            return document.goboSlotNames(forRow: row, wheel: source == "goboSlots1" ? 0 : 1)
        case "prismSlots":
            return document.prismSlotNames(forRow: row)
        case "effect":
            return document.effectSettingOptions(forRow: row,
                                                  at: idx,
                                                  settingId: propertyId)
        default:
            return []
        }
    }

    /// range if the value actually changed. When `suppressIfDefault` is
    /// non-nil and the new value equals that default, the settings map
    /// entry is removed instead of written — matches the desktop
    /// `suppressIfDefault:true` JSON metadata flag so we don't persist
    /// redundant defaults in the effect string. Registers an undo step
    /// so Cmd+Z reverts the inspector change; the undo re-writes the
    /// previous value via `setSettingValueAt` even if the forward action
    /// was a remove.
    func setSettingValue(_ value: String,
                          forKey key: String,
                          suppressIfDefault: String? = nil) {
        guard let sel = selectedEffect else { return }

        // Capture the previous value BEFORE writing so the undo closure
        // restores exactly what was stored (empty string if the key
        // wasn't set yet — the bridge treats "" as "remove").
        let prev = document.effectSettingValue(forKey: key,
                                                inRow: Int32(sel.rowIndex),
                                                at: Int32(sel.effectIndex))
        guard prev != value else { return }

        let shouldSuppress = (suppressIfDefault != nil && value == suppressIfDefault!)
        let changed: Bool
        if shouldSuppress {
            changed = document.removeEffectSetting(forKey: key,
                                                    inRow: Int32(sel.rowIndex),
                                                    at: Int32(sel.effectIndex))
            if changed || selectedEffectSettings[key] != nil {
                selectedEffectSettings.removeValue(forKey: key)
            }
        } else {
            changed = document.setEffectSettingValue(value,
                                                      forKey: key,
                                                      inRow: Int32(sel.rowIndex),
                                                      at: Int32(sel.effectIndex))
            if changed {
                selectedEffectSettings[key] = value
            }
        }

        if changed {
            if key == Self.stateDefinitionKey && sel.name == "State" {
                // As desktop's StatePanel::PopulateStates: a state the new
                // definition doesn't have becomes <ALL>. Its undo lands in
                // the same run-loop undo group.
                let state = settingValue(forKey: Self.stateNameKey, defaultValue: "")
                setSettingValue(document.state(state, forDefinition: value,
                                               onRow: Int32(sel.rowIndex)),
                                forKey: Self.stateNameKey)
            }
            // Picking another face brings its outline state along. Written
            // through here so it undoes together with the face.
            if key == "E_CHOICE_Faces_FaceDefinition" {
                let state = document.effectSettingValue(forKey: "E_CHOICE_Faces_UseState",
                                                        inRow: Int32(sel.rowIndex),
                                                        at: Int32(sel.effectIndex))
                for (k, v) in document.outlineSettings(forFace: value, useState: state,
                                                       onRow: Int32(sel.rowIndex)) {
                    setSettingValue(v, forKey: k)
                }
            }
            if key == "E_CHECKBOX_MHLinkToNext" && sel.name == "Moving Head" {
                // Link is a destructive rewrite of the head settings —
                // it strips whatever was driving Pan/Tilt — so the
                // checkbox's own undo can't put them back. Snapshot the
                // fixture strings and restore them alongside it; both
                // registrations land in the same run-loop undo group.
                registerMovingHeadFixtureUndo(rowIndex: sel.rowIndex,
                                               effectIndex: sel.effectIndex)
            }
            syncMovingHeadCommands(forKey: key,
                                    rowIndex: sel.rowIndex,
                                    effectIndex: sel.effectIndex)
            if key == "E_CHECKBOX_MHLinkToNext" && sel.name == "Moving Head" {
                if value == "1" {
                    syncMovingHeadLinkToNext(registerUndo: false)
                } else {
                    movingHeadLinkResult = nil
                }
            }

            renderEffectAndTrack(rowIndex: sel.rowIndex, effectIndex: sel.effectIndex)
            // Tell the effects canvas that something on this effect
            // changed so it redraws the selected slot (fade bars,
            // colour pickers reflected in brackets, etc.). The render
            // result lands asynchronously; this invalidation covers the
            // UI-derived visuals that don't need the pixel data.
            inspectorRevision &+= 1
            let rowIndex = sel.rowIndex
            let effectIndex = sel.effectIndex
            let now = Date()
            if let burst = settingEditBurst,
               burst.rowIndex == rowIndex, burst.effectIndex == effectIndex,
               burst.key == key, burst.undoSerial == undoActivity.serial,
               undoManager.canUndo,
               now.timeIntervalSince(burst.lastEdit) < Self.settingEditBurstWindow {
                // The undo registered at the start of the burst already
                // puts back the value from before it.
                settingEditBurst?.lastEdit = now
            } else {
                undoManager.registerUndo(withTarget: self) { vm in
                    vm.setSettingValueAt(rowIndex: rowIndex,
                                         effectIndex: effectIndex,
                                         key: key,
                                         value: prev)
                }
                undoManager.setActionName("Edit \(key)")
                settingEditBurst = SettingEditBurst(rowIndex: rowIndex,
                                                    effectIndex: effectIndex,
                                                    key: key,
                                                    lastEdit: now,
                                                    undoSerial: undoActivity.serial)
            }
        }
    }

    /// Moving Head post-write sync (G3 — C7). The renderer reads the
    /// per-fixture `MH*_Settings` command strings, never the JSON-backed
    /// controls, so every write to a Moving Head panel key has to be
    /// re-fanned into them. Shared by the forward edit and the undo
    /// restore — the bridge calls no-op when the effect isn't a Moving
    /// Head, and the key tests are already MH-specific.
    private func syncMovingHeadCommands(forKey key: String,
                                         rowIndex: Int, effectIndex: Int) {
        if Self.isMovingHeadPositionKey(key) {
            _ = document.syncMovingHeadPosition(forRow: Int32(rowIndex),
                                                 at: Int32(effectIndex))
        }
        // Link strips the pattern block while it's on and hands it back
        // when it's off, so its checkbox re-fans the pattern too.
        if Self.isMovingHeadPatternKey(key) || key == "E_CHECKBOX_MHLinkToNext" {
            _ = document.syncMovingHeadPattern(forRow: Int32(rowIndex),
                                                atIndex: Int32(effectIndex))
        }
        if key == "E_CHECKBOX_MHShutterEnable" || key == "E_CHECKBOX_AUTO_SHUTTER" {
            _ = document.syncMovingHeadShutter(forRow: Int32(rowIndex),
                                                atIndex: Int32(effectIndex))
        }
        if Self.isMovingHeadBeamKey(key) {
            _ = document.syncMovingHeadBeam(forRow: Int32(rowIndex),
                                             atIndex: Int32(effectIndex))
        }
    }

    /// Beam-tab keys: each feature's enable checkbox, slider and value curve.
    private static func isMovingHeadBeamKey(_ key: String) -> Bool {
        for slot in ["Gobo1", "Gobo2", "Prism"]
            where key == "E_CHECKBOX_MH\(slot)Enable" || key == "E_TEXTCTRL_MH\(slot)" {
            return true
        }
        for name in ["Zoom", "Iris", "Focus", "Frost", "Strobe",
                     "Gobo1Rotate", "Gobo1Shake", "Gobo2Rotate", "Gobo2Shake",
                     "PrismRotate", "ColorScroll"] {
            if key == "E_CHECKBOX_MH\(name)Enable" || key == "E_SLIDER_MH\(name)"
                || key == "E_VALUECURVE_MH\(name)" {
                return true
            }
        }
        return false
    }

    /// Snapshot the eight `MH<n>_Settings` strings and register an undo
    /// that puts them back verbatim. For operations that rewrite them
    /// destructively (Link), where replaying the panel key alone can't
    /// reconstruct what was there.
    private func registerMovingHeadFixtureUndo(rowIndex: Int, effectIndex: Int) {
        let keys = (1...8).map { "E_TEXTCTRL_MH\($0)_Settings" }
        let before = keys.map {
            document.effectSettingValue(forKey: $0,
                                         inRow: Int32(rowIndex),
                                         at: Int32(effectIndex))
        }
        undoManager.registerUndo(withTarget: self) { vm in
            vm.registerMovingHeadFixtureUndo(rowIndex: rowIndex,
                                              effectIndex: effectIndex)
            for (k, v) in zip(keys, before) {
                _ = vm.document.setEffectSettingValue(v, forKey: k,
                                                       inRow: Int32(rowIndex),
                                                       at: Int32(effectIndex))
            }
            vm.refreshSelectedEffectSettings()
            vm.movingHeadLinkResult = nil
            vm.inspectorRevision &+= 1
            vm.renderEffectAndTrack(rowIndex: rowIndex, effectIndex: effectIndex)
        }
    }

    /// Keys the Moving Head bridge sync needs to re-fan into
    /// `MH*_Settings`. Covers the float-slider TEXTCTRL storage,
    /// the int-slider SLIDER storage, and the value-curve sibling
    /// for each of the six position commands.
    private static func isMovingHeadPositionKey(_ key: String) -> Bool {
        let cmds = ["Pan", "Tilt", "PanOffset", "TiltOffset",
                    "Groupings", "Cycles", "PathScale", "TimeOffset"]
        for cmd in cmds {
            if key == "E_TEXTCTRL_MH\(cmd)" { return true }
            if key == "E_SLIDER_MH\(cmd)" { return true }
            if key == "E_VALUECURVE_MH\(cmd)" { return true }
        }
        return false
    }

    /// Pattern-tab keys — the enable gate, the shape choice, the eleven
    /// int sliders and the Rotation value curve. All of them re-fan
    /// through `syncMovingHeadPattern`.
    private static func isMovingHeadPatternKey(_ key: String) -> Bool {
        return key == "E_CHECKBOX_MHPatternEnable"
            || key == "E_CHOICE_MHPattern"
            || key.hasPrefix("E_SLIDER_MHPattern")
            || key.hasPrefix("E_VALUECURVE_MHPattern")
    }

    /// Outcome of the most recent Moving Head Link sync, surfaced by
    /// `MovingHeadLinkRowView` (desktop shows the same text in
    /// `StaticText_MHLinkPreview`). Carries the effect it describes so a
    /// stale result never bleeds onto the next selection — the panel is
    /// rebuilt on selection change but this value outlives it.
    struct MovingHeadLinkResult {
        let rowIndex: Int
        let effectIndex: Int
        let status: String
        let lines: [String]
    }
    var movingHeadLinkResult: MovingHeadLinkResult? = nil

    /// Run the Link sync against the current selection and stash the
    /// preview. Shared by the Link checkbox — which has already taken
    /// its own fixture snapshot, hence `registerUndo: false` — and the
    /// row's Re-sync button.
    @discardableResult
    func syncMovingHeadLinkToNext(registerUndo: Bool = true) -> MovingHeadLinkResult? {
        guard let sel = selectedEffect else { return nil }
        if registerUndo {
            registerMovingHeadFixtureUndo(rowIndex: sel.rowIndex,
                                           effectIndex: sel.effectIndex)
            undoManager.setActionName("Link Moving Head")
        }
        let raw = document.syncMovingHeadLinkToNext(forRow: Int32(sel.rowIndex),
                                                     atIndex: Int32(sel.effectIndex))
        let result = MovingHeadLinkResult(
            rowIndex: sel.rowIndex,
            effectIndex: sel.effectIndex,
            status: raw["status"] as? String ?? "none",
            lines: raw["lines"] as? [String] ?? [])
        movingHeadLinkResult = result
        refreshSelectedEffectSettings()
        inspectorRevision &+= 1
        return result
    }

    // MARK: - Multi-effect bulk edit (G11 / G14)

    /// Rule for whether `key` is safe to propagate from the anchor
    /// effect to `targetName`. Shared prefixes (B_/C_/T_) apply to
    /// every effect; E_-prefixed keys are effect-specific and only
    /// safe when the target is the same effect type or already has
    /// that key in its settings map.
    private func bulkKeyAppliesTo(_ key: String,
                                   target: EffectSelection,
                                   anchorName: String) -> Bool {
        if key.hasPrefix("B_") || key.hasPrefix("C_") || key.hasPrefix("T_") {
            return true
        }
        if key.hasPrefix("E_") {
            if target.name == anchorName { return true }
            // Allow override when the target already has the same
            // key set (carried over from an earlier edit) — otherwise
            // an E_ key from "On" would pollute a "Text" effect.
            let existing = document.effectSettingValue(
                forKey: key,
                inRow: Int32(target.rowIndex),
                at: Int32(target.effectIndex))
            return !existing.isEmpty
        }
        return false
    }

    /// Apply `value` at `key` to every effect in `selectedEffects`
    /// other than the anchor (already has `value`). Skips targets
    /// where the rule above rejects the key. Collects previous values
    /// into a single undo step so Cmd+Z reverts the whole batch.
    /// Called from the per-control "Apply to all selected" context
    /// menu entry (G11).
    func applyValueToAllSelected(_ value: String, forKey key: String) {
        guard let anchor = selectedEffect,
              selectedEffects.count > 1 else { return }

        struct Prev {
            let rowIndex: Int
            let effectIndex: Int
            let key: String
            let value: String
        }
        var prevValues: [Prev] = []
        var changedCount = 0

        for sel in selectedEffects {
            if sel.rowIndex == anchor.rowIndex
                && sel.effectIndex == anchor.effectIndex { continue }
            if !bulkKeyAppliesTo(key, target: sel, anchorName: anchor.name) {
                continue
            }
            let prev = document.effectSettingValue(forKey: key,
                                                    inRow: Int32(sel.rowIndex),
                                                    at: Int32(sel.effectIndex))
            if prev == value { continue }

            let changed = document.setEffectSettingValue(
                value, forKey: key,
                inRow: Int32(sel.rowIndex),
                at: Int32(sel.effectIndex))
            if changed {
                prevValues.append(Prev(rowIndex: sel.rowIndex,
                                        effectIndex: sel.effectIndex,
                                        key: key, value: prev))
                if key == Self.stateDefinitionKey && sel.name == "State" {
                    let state = document.effectSettingValue(forKey: Self.stateNameKey,
                                                            inRow: Int32(sel.rowIndex),
                                                            at: Int32(sel.effectIndex))
                    let kept = document.state(state, forDefinition: value,
                                              onRow: Int32(sel.rowIndex))
                    if kept != state,
                       document.setEffectSettingValue(kept, forKey: Self.stateNameKey,
                                                      inRow: Int32(sel.rowIndex),
                                                      at: Int32(sel.effectIndex)) {
                        prevValues.append(Prev(rowIndex: sel.rowIndex,
                                                effectIndex: sel.effectIndex,
                                                key: Self.stateNameKey, value: state))
                    }
                }
                if key == "E_CHOICE_Faces_FaceDefinition" {
                    let state = document.effectSettingValue(forKey: "E_CHOICE_Faces_UseState",
                                                            inRow: Int32(sel.rowIndex),
                                                            at: Int32(sel.effectIndex))
                    for (k, v) in document.outlineSettings(forFace: value, useState: state,
                                                           onRow: Int32(sel.rowIndex)) {
                        let old = document.effectSettingValue(forKey: k,
                                                              inRow: Int32(sel.rowIndex),
                                                              at: Int32(sel.effectIndex))
                        if document.setEffectSettingValue(v, forKey: k,
                                                          inRow: Int32(sel.rowIndex),
                                                          at: Int32(sel.effectIndex)) {
                            prevValues.append(Prev(rowIndex: sel.rowIndex,
                                                    effectIndex: sel.effectIndex,
                                                    key: k, value: old))
                        }
                    }
                }
                renderEffectAndTrack(rowIndex: sel.rowIndex,
                                     effectIndex: sel.effectIndex)
                changedCount += 1
            }
        }

        if changedCount > 0 {
            inspectorRevision &+= 1
            undoManager.registerUndo(withTarget: self) { vm in
                vm.restoreBulkSettings(prevValues.map {
                    ($0.rowIndex, $0.effectIndex, $0.key, $0.value)
                })
            }
            undoManager.setActionName("Apply \(key) to \(changedCount) Effects")
        }
    }

    /// Copy every inspector value (settings + palette) from the
    /// anchor effect to every other selected effect (G14 — "Update
    /// all like this"). Keys apply through the same
    /// `bulkKeyAppliesTo` filter so E_ keys don't leak across effect
    /// types. One compound undo step.
    /// Mutually exclusive source keys (each listed both ways): the desktop panels and
    /// the custom source rows store only one of each pair.
    static let exclusiveSourceKeyPairs: [(String, String)] = [
        ("E_CHOICE_State_State", "E_CHOICE_State_TimingTrack"),
        ("E_CHOICE_State_TimingTrack", "E_CHOICE_State_State"),
        ("E_CHOICE_Faces_Phoneme", "E_CHOICE_Faces_TimingTrack"),
        ("E_CHOICE_Faces_TimingTrack", "E_CHOICE_Faces_Phoneme"),
    ]

    func updateAllLikeAnchor() {
        guard let anchor = selectedEffect,
              selectedEffects.count > 1 else { return }

        var anchorValues: [(String, String)] = []
        let settings = document.effectSettings(
            forRow: Int32(anchor.rowIndex),
            at: Int32(anchor.effectIndex))
        for (k, v) in settings { anchorValues.append((k, v)) }
        let palette = document.effectPalette(
            forRow: Int32(anchor.rowIndex),
            at: Int32(anchor.effectIndex))
        for (k, v) in palette { anchorValues.append((k, v)) }

        struct Prev {
            let rowIndex: Int
            let effectIndex: Int
            let key: String
            let value: String
        }
        var prevValues: [Prev] = []
        var affectedTargets = Set<String>()

        for sel in selectedEffects {
            if sel.rowIndex == anchor.rowIndex
                && sel.effectIndex == anchor.effectIndex { continue }
            var anyChange = false
            for (key, value) in anchorValues {
                if !bulkKeyAppliesTo(key, target: sel, anchorName: anchor.name) {
                    continue
                }
                let prev = document.effectSettingValue(forKey: key,
                                                        inRow: Int32(sel.rowIndex),
                                                        at: Int32(sel.effectIndex))
                if prev == value { continue }
                let changed = document.setEffectSettingValue(
                    value, forKey: key,
                    inRow: Int32(sel.rowIndex),
                    at: Int32(sel.effectIndex))
                if changed {
                    prevValues.append(Prev(rowIndex: sel.rowIndex,
                                            effectIndex: sel.effectIndex,
                                            key: key, value: prev))
                    anyChange = true
                }
            }
            // State / Faces store exactly one of a pair of source keys. Copying the
            // anchor's key onto a target in the other mode would leave both, and the
            // non-timing key wins at render time while the panel shows the timing one.
            for (key, partner) in Self.exclusiveSourceKeyPairs {
                guard let anchorValue = settings[key], !anchorValue.isEmpty,
                      (settings[partner] ?? "").isEmpty,
                      bulkKeyAppliesTo(partner, target: sel, anchorName: anchor.name) else { continue }
                let prev = document.effectSettingValue(forKey: partner,
                                                        inRow: Int32(sel.rowIndex),
                                                        at: Int32(sel.effectIndex))
                if document.removeEffectSetting(forKey: partner,
                                                 inRow: Int32(sel.rowIndex),
                                                 at: Int32(sel.effectIndex)) {
                    prevValues.append(Prev(rowIndex: sel.rowIndex,
                                            effectIndex: sel.effectIndex,
                                            key: partner, value: prev))
                    anyChange = true
                }
            }
            if anyChange {
                renderEffectAndTrack(rowIndex: sel.rowIndex,
                                     effectIndex: sel.effectIndex)
                affectedTargets.insert("\(sel.rowIndex):\(sel.effectIndex)")
            }
        }

        if !prevValues.isEmpty {
            inspectorRevision &+= 1
            let rollback = prevValues.map {
                ($0.rowIndex, $0.effectIndex, $0.key, $0.value)
            }
            undoManager.registerUndo(withTarget: self) { vm in
                vm.restoreBulkSettings(rollback)
            }
            undoManager.setActionName("Update \(affectedTargets.count) Effects")
        }
    }

    /// Apply the anchor effect's 8-slot palette (C_BUTTON_PaletteN /
    /// C_CHECKBOX_PaletteN) to every other selected effect as one
    /// undo step, through the same core `SetColourOnlyPalette` desktop's
    /// UpdateEffectPalette uses, so the targets' sparkles / brightness /
    /// other colour settings are kept. `colorsOnly` also keeps each
    /// target's checkboxes (desktop ID_MNU_UPDATE_COLORS).
    func updatePaletteOnAllSelected(colorsOnly: Bool = false) {
        guard let anchor = selectedEffect,
              selectedEffects.count > 1 else { return }

        var rollback: [(Int, Int, String)] = []
        for sel in selectedEffects {
            if sel.rowIndex == anchor.rowIndex
                && sel.effectIndex == anchor.effectIndex { continue }
            let prev = document.effectPaletteString(forRow: Int32(sel.rowIndex),
                                                    at: Int32(sel.effectIndex))
            if document.applyColourOnlyPalette(fromRow: Int32(anchor.rowIndex),
                                               at: Int32(anchor.effectIndex),
                                               toRow: Int32(sel.rowIndex),
                                               at: Int32(sel.effectIndex),
                                               keepCheckboxes: colorsOnly) {
                rollback.append((sel.rowIndex, sel.effectIndex, prev))
                renderEffectAndTrack(rowIndex: sel.rowIndex,
                                     effectIndex: sel.effectIndex)
            }
        }

        if !rollback.isEmpty {
            inspectorRevision &+= 1
            undoManager.registerUndo(withTarget: self) { vm in
                vm.restoreBulkPalettes(rollback)
            }
            undoManager.setActionName("Update \(colorsOnly ? "Colors" : "Palette") on \(rollback.count) Effects")
        }
    }

    /// Undo/redo for `updatePaletteOnAllSelected`: puts back each
    /// effect's captured palette string and registers the inverse.
    func restoreBulkPalettes(_ entries: [(Int, Int, String)]) {
        var forward: [(Int, Int, String)] = []
        for (r, i, palette) in entries {
            let curr = document.effectPaletteString(forRow: Int32(r), at: Int32(i))
            if curr == palette { continue }
            if document.setEffectPaletteString(palette, inRow: Int32(r), at: Int32(i)) {
                forward.append((r, i, curr))
                if selectedEffect?.rowIndex == r && selectedEffect?.effectIndex == i {
                    refreshSelectedEffectSettings()
                } else {
                    renderEffectAndTrack(rowIndex: r, effectIndex: i)
                }
            }
        }
        if !forward.isEmpty {
            inspectorRevision &+= 1
            undoManager.registerUndo(withTarget: self) { vm in
                vm.restoreBulkPalettes(forward)
            }
        }
    }

    /// Undo restore for bulk writes — re-applies the captured
    /// previous values as a single compound step, registering a
    /// redo that re-writes the current values back.
    func restoreBulkSettings(_ entries: [(Int, Int, String, String)]) {
        struct Curr {
            let rowIndex: Int
            let effectIndex: Int
            let key: String
            let value: String
        }
        var forwardValues: [Curr] = []
        for (r, i, k, v) in entries {
            let curr = document.effectSettingValue(forKey: k,
                                                    inRow: Int32(r),
                                                    at: Int32(i))
            if curr == v { continue }
            // Redo of a source-key removal: remove again rather than storing "k=".
            let isExclusiveRemoval = v.isEmpty && Self.exclusiveSourceKeyPairs.contains { $0.0 == k }
            let applied = isExclusiveRemoval
                ? document.removeEffectSetting(forKey: k, inRow: Int32(r), at: Int32(i))
                : document.setEffectSettingValue(v, forKey: k,
                                                 inRow: Int32(r), at: Int32(i))
            if applied {
                forwardValues.append(Curr(rowIndex: r, effectIndex: i,
                                           key: k, value: curr))
                if selectedEffect?.rowIndex == r
                    && selectedEffect?.effectIndex == i {
                    if isExclusiveRemoval {
                        selectedEffectSettings.removeValue(forKey: k)
                    } else {
                        selectedEffectSettings[k] = v
                    }
                }
                renderEffectAndTrack(rowIndex: r, effectIndex: i)
            }
        }
        if !forwardValues.isEmpty {
            inspectorRevision &+= 1
            let redo = forwardValues.map {
                ($0.rowIndex, $0.effectIndex, $0.key, $0.value)
            }
            undoManager.registerUndo(withTarget: self) { vm in
                vm.restoreBulkSettings(redo)
            }
        }
    }

    /// Undo-redirect entry: writes a setting on a specific effect by
    /// row/index rather than via the current selection. Used as the
    /// undo target for `setSettingValue` so the change still applies
    /// if the user has deselected between change and undo.
    private func setSettingValueAt(rowIndex: Int, effectIndex: Int,
                                    key: String, value: String) {
        let prev = document.effectSettingValue(forKey: key,
                                                inRow: Int32(rowIndex),
                                                at: Int32(effectIndex))
        guard prev != value else { return }
        let changed = document.setEffectSettingValue(value,
                                                      forKey: key,
                                                      inRow: Int32(rowIndex),
                                                      at: Int32(effectIndex))
        if changed {
            if selectedEffect?.rowIndex == rowIndex
                && selectedEffect?.effectIndex == effectIndex {
                selectedEffectSettings[key] = value
            }
            // Restoring a Moving Head panel key has to re-fan the same
            // way the forward edit did, or undo leaves the control and
            // the fixture command strings the renderer reads disagreeing.
            syncMovingHeadCommands(forKey: key,
                                    rowIndex: rowIndex,
                                    effectIndex: effectIndex)
            renderEffectAndTrack(rowIndex: rowIndex, effectIndex: effectIndex)
            inspectorRevision &+= 1
            undoManager.registerUndo(withTarget: self) { vm in
                vm.setSettingValueAt(rowIndex: rowIndex, effectIndex: effectIndex,
                                     key: key, value: prev)
            }
            undoManager.setActionName("Edit \(key)")
        }
    }

    func deleteSelectedEffect() {
        guard let sel = selectedEffect else { return }
        deleteEffect(rowIndex: sel.rowIndex, effectIndex: sel.effectIndex)
    }

    /// Delete every effect in `selectedEffects` as one undo step. Groups
    /// by row and deletes effects in descending `effectIndex` order
    /// within each row so earlier deletions don't shift indices of
    /// later ones. Falls through to the single-select path when the
    /// set is size 0 or 1.
    func deleteSelectedEffects() {
        if selectedEffects.count <= 1 {
            deleteSelectedEffect()
            return
        }
        undoManager.beginUndoGrouping()
        let byRow = Dictionary(grouping: selectedEffects, by: { $0.rowIndex })
        let count = selectedEffects.count
        for (_, effects) in byRow {
            let sortedDesc = effects.sorted { $0.effectIndex > $1.effectIndex }
            for sel in sortedDesc {
                deleteEffect(rowIndex: sel.rowIndex, effectIndex: sel.effectIndex)
            }
        }
        undoManager.endUndoGrouping()
        undoManager.setActionName("Delete \(count) Effects")
        clearSelection()
    }

    /// Lock/unlock every effect in `selectedEffects` (multi-select bulk
    /// op). If the set is mixed (some locked, some not), the bulk
    /// action locks all of them; if all are already locked it unlocks
    /// all.
    /// Desktop binds Lock (L) and Unlock (U) to explicit states rather than
    /// a toggle, so a multi-selection in mixed states lands all one way.
    func setLockOnSelectedEffects(_ locked: Bool) {
        let targets = selectedEffects.isEmpty
            ? (selectedEffect.map { [$0] } ?? [])
            : Array(selectedEffects)
        guard !targets.isEmpty else { return }
        undoManager.beginUndoGrouping()
        for sel in targets {
            if document.effectIsLocked(inRow: Int32(sel.rowIndex),
                                        at: Int32(sel.effectIndex)) != locked {
                toggleLock(rowIndex: sel.rowIndex, effectIndex: sel.effectIndex)
            }
        }
        undoManager.endUndoGrouping()
        undoManager.setActionName(locked ? "Lock Effects" : "Unlock Effects")
    }

    /// Insert an effect layer above / below the selected effect's row — the
    /// keyboard path to the row-header context-menu entries.
    func insertLayerRelativeToSelection(above: Bool) {
        guard let sel = selectedEffect else { return }
        let ok = above
            ? document.insertEffectLayerAbove(at: Int32(sel.rowIndex))
            : document.insertEffectLayerBelow(at: Int32(sel.rowIndex))
        if ok { reloadRows() }
    }

    /// Collapse / expand the element owning the selected effect's row.
    func toggleElementExpandForSelection() {
        guard let sel = selectedEffect else { return }
        document.toggleElementCollapsed(at: Int32(sel.rowIndex))
        reloadRows()
    }

    func toggleLockSelectedEffects() {
        if selectedEffects.count <= 1 {
            toggleLockSelected()
            return
        }
        let allLocked = selectedEffects.allSatisfy {
            document.effectIsLocked(inRow: Int32($0.rowIndex), at: Int32($0.effectIndex))
        }
        let targetLocked = !allLocked
        undoManager.beginUndoGrouping()
        for sel in selectedEffects {
            let cur = document.effectIsLocked(inRow: Int32(sel.rowIndex), at: Int32(sel.effectIndex))
            if cur != targetLocked {
                toggleLock(rowIndex: sel.rowIndex, effectIndex: sel.effectIndex)
            }
        }
        undoManager.endUndoGrouping()
        undoManager.setActionName(targetLocked ? "Lock Effects" : "Unlock Effects")
    }

    // MARK: - Layer management (B48)

    /// Delete `count` layers starting at this layer row and moving
    /// down (desktop ID_ROW_MNU_DELETE_LAYERS). Never removes the
    /// element's last remaining layer. Like single Delete Layer,
    /// effects on the deleted layers are lost (not undoable).
    @discardableResult
    func deleteLayersBelow(rowIndex: Int, count: Int) -> Int {
        guard rowIndex >= 0, rowIndex < rows.count, count > 0 else { return 0 }
        let layerIndex = rows[rowIndex].layerIndex
        let available = Int(document.rowLayerCount(at: Int32(rowIndex))) - layerIndex
        let target = min(count, layerIndex == 0 ? available - 1 : available)
        var deleted = 0
        while deleted < target, document.removeEffectLayer(at: Int32(rowIndex)) {
            deleted += 1
        }
        if deleted > 0 { reloadRows() }
        return deleted
    }

    /// B48: remove every empty layer on the row's element (keeping
    /// the ≥ 1 layer invariant). Returns the count removed so the
    /// caller can flip to a "no unused layers" toast when zero.
    @discardableResult
    func deleteUnusedLayers(rowIndex: Int) -> Int {
        let n = Int(document.deleteUnusedLayers(onElementAt: Int32(rowIndex)))
        if n > 0 { reloadRows() }
        return n
    }

    /// #6507 parity: drag-reorder a top-level row (model / group /
    /// timing track). `srcRowIndex` / `destBeforeRowIndex` are visible
    /// row indices; the source element lands immediately before the
    /// destination element (`destBeforeRowIndex == rows.count` drops at
    /// the end). In the master view the move is one core undo step; in
    /// other views the order is per-user, like desktop, and not undoable.
    func moveTopLevelRow(from srcRowIndex: Int, toBefore destBeforeRowIndex: Int) {
        guard srcRowIndex >= 0, srcRowIndex < rows.count else { return }
        let moved = performCoreUndoableEdit("Move Row") {
            document.moveTopLevelRow(from: Int32(srcRowIndex),
                                     toBefore: Int32(destBeforeRowIndex))
        }
        if moved { reloadRows() }
    }

    /// B55: convert effects on the row's element from "Per Preview" /
    /// "Default" / "Single Line" buffer styles to their "Per Model …"
    /// counterparts. `allLayers == true` walks every layer of the
    /// element (model-scope menu); false touches only the row's layer.
    /// Returns the number of effects whose style was rewritten so the
    /// caller can show a result toast / no-op feedback.
    @discardableResult
    func convertEffectsToPerModel(rowIndex: Int, allLayers: Bool) -> Int {
        let n = Int(document.convertEffectsToPerModel(onRow: Int32(rowIndex),
                                                        acrossAllLayers: allLayers))
        if n > 0 {
            // Re-render is kicked off by the bridge; refresh rows
            // so the effect bars repaint with their new buffer style.
            reloadRows()
            registerCoreUndo("Convert to Per-Model")
        }
        return n
    }

    /// B56: collapse identical node / strand effects up to the model
    /// level. Returns count of effects promoted. Only meaningful on
    /// `ModelElement` rows that have strand+node layers — typical
    /// targets are sequences imported with strand-level data.
    @discardableResult
    func promoteNodeEffects(rowIndex: Int) -> Int {
        let n = Int(document.promoteNodeEffects(onRow: Int32(rowIndex)))
        if n > 0 {
            reloadRows()
            registerCoreUndo("Promote Node Effects")
        }
        return n
    }

    /// B47: insert `count` empty layers immediately below the row's
    /// own layer. Returns the number actually inserted.
    @discardableResult
    func insertLayersBelow(rowIndex: Int, count: Int) -> Int {
        guard count > 0 else { return 0 }
        let clamped = min(count, 32)  // sanity cap
        let n = Int(document.insertEffectLayersBelow(at: Int32(rowIndex),
                                                       count: Int32(clamped)))
        if n > 0 { reloadRows() }
        return n
    }

    // MARK: - Description (B20)

    /// B20: read the `X_Effect_Description` value off the effect
    /// at `(row, idx)`. Empty string when no description is set.
    func effectDescription(rowIndex: Int, effectIndex: Int) -> String {
        return document.effectDescription(forRow: Int32(rowIndex),
                                           atIndex: Int32(effectIndex))
    }

    /// B20: update an effect's description. Empty string clears.
    /// Undo-able; tracks the previous value and restores it.
    func setEffectDescription(rowIndex: Int, effectIndex: Int,
                               _ description: String) {
        let before = effectDescription(rowIndex: rowIndex, effectIndex: effectIndex)
        if before == description { return }
        _ = document.setEffectDescription(description,
                                            forRow: Int32(rowIndex),
                                            atIndex: Int32(effectIndex))
        undoManager.registerUndo(withTarget: self) { vm in
            vm.setEffectDescription(rowIndex: rowIndex,
                                     effectIndex: effectIndex,
                                     before)
        }
        undoManager.setActionName("Edit Description")
    }

    // MARK: - Effect presets (PRE-1, persistent)

    /// One node in the persistent preset tree, mirroring the bridge's
    /// `presetTree()` dictionaries. `path` is the backslash-separated
    /// key every mutating call uses; `name` is the trailing component
    /// for display; `depth` (group nesting level) drives indentation in
    /// the browser. Leaf presets carry `layerCount` / `durationMS`.
    struct PresetTreeItem: Identifiable, Hashable {
        let path: String
        let isGroup: Bool
        let layerCount: Int
        let durationMS: Int

        var id: String { path }
        var name: String {
            if let last = path.split(separator: "\\").last { return String(last) }
            return path
        }
        var depth: Int {
            path.isEmpty ? 0 : path.filter { $0 == "\\" }.count
        }
    }

    /// Backing store for the persistent preset library, rebuilt from
    /// the bridge whenever the tree changes. SwiftUI views read this;
    /// every mutation funnels through the methods below so the on-disk
    /// JSON + this snapshot stay in sync.
    var presetTree: [PresetTreeItem] = []

    /// Backslash-separated group paths only (for "save into group"
    /// pickers). Always includes the empty-string root, presented as
    /// "(Top Level)" by the UI.
    var presetGroupPaths: [String] {
        [""] + presetTree.filter { $0.isGroup }.map { $0.path }
    }

    /// #6450 — read-only "From Base" preset library loaded from the
    /// base show folder. Apply-only on iPad; never mutated here.
    var basePresetTree: [PresetTreeItem] = []

    var hasBasePresets: Bool { !basePresetTree.isEmpty }

    private func decodePresetTree(_ raw: [[AnyHashable: Any]]) -> [PresetTreeItem] {
        raw.compactMap { dict in
            guard let path = dict["path"] as? String,
                  let isGroup = dict["isGroup"] as? NSNumber else { return nil }
            let layers = (dict["layerCount"] as? NSNumber)?.intValue ?? 0
            let dur = (dict["durationMS"] as? NSNumber)?.intValue ?? 0
            return PresetTreeItem(path: path, isGroup: isGroup.boolValue,
                                   layerCount: layers, durationMS: dur)
        }
    }

    /// Rebuild `presetTree` (and the base library) from the bridge.
    /// Called after every preset mutation and at sequence open.
    func reloadPresets() {
        presetTree = decodePresetTree(document.presetTree())
        basePresetTree = decodePresetTree(document.basePresetTree())
    }

    /// Reload only the base preset library (after the base show folder
    /// changes).
    func reloadBasePresets() {
        document.reloadBasePresets()
        basePresetTree = decodePresetTree(document.basePresetTree())
    }

    /// Persist the in-memory preset tree to disk, then refresh the
    /// snapshot. Called by every mutating preset op.
    private func commitPresets() {
        if let changed = document.changedPresetsFileName() {
            saveConflict = ShowFileSaveConflict(kind: .presets, fileNames: [changed])
        } else {
            _ = document.savePresets()
        }
        reloadPresets()
    }

    // MARK: - Files changed by someone else

    /// Set when a save found its file rewritten by someone else since
    /// it was opened; ContentView asks Overwrite / Save a Copy / Cancel.
    /// Layout saves are asked about in the layout editor's own window.
    var saveConflict: ShowFileSaveConflict?
    /// Where "Save a Copy" put this session's version.
    var saveCopyNotice: String?
    /// The presets merge's conflict list, and its save report.
    var showFileMergeSheet = false
    var showFileMergeReport: String?

    func mergeAfterConflict(_ conflict: ShowFileSaveConflict) {
        guard conflict.kind == .presets else { return }
        switch ShowFileMergeStart.start(document: document, presets: true) {
        case .needsDecisions:
            showFileMergeSheet = true
        case .committed(let report):
            reloadPresets()
            if !report.isEmpty { showFileMergeReport = report }
        case .failed(let message):
            warningBannerMessage = message
        }
    }

    func overwriteAfterConflict(_ conflict: ShowFileSaveConflict) {
        switch conflict.kind {
        case .sequence:
            _ = writeSequence(overwritingExternalChanges: true)
        case .presets:
            _ = document.savePresetsOverwritingExternalChanges()
            reloadPresets()
        case .layout:
            break
        }
    }

    func saveCopyAfterConflict(_ conflict: ShowFileSaveConflict) {
        var copy: String?
        switch conflict.kind {
        case .sequence:
            copy = document.saveSequenceCopy()
        case .presets:
            copy = document.savePresetsCopy()
        case .layout:
            return
        }
        if let copy {
            saveCopyNotice = ShowFileSaveConflict.copyNotice(copies: [copy], originals: conflict.fileNames)
        } else {
            warningBannerMessage = "Couldn't save a copy of \(conflict.fileNames.joined(separator: " and ")). Check the Tools → Package Logs output for details."
        }
    }

    /// Capture the current selection (single or multi) as a named
    /// preset under `groupPath` (empty = top level). Serializes to the
    /// desktop CopyFormat1 blob so the preset round-trips with desktop.
    /// No-ops if nothing is selected or the name is blank.
    @discardableResult
    func saveSelectedEffectAsPreset(name: String, groupPath: String = "") -> Bool {
        let trimmed = name.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else { return false }
        let targets: [EffectSelection]
        if selectedEffects.count > 1 {
            targets = Array(selectedEffects)
        } else if let one = selectedEffect {
            targets = [one]
        } else { return false }
        let rows = targets.map { NSNumber(value: $0.rowIndex) }
        let idxs = targets.map { NSNumber(value: $0.effectIndex) }
        guard document.savePreset(fromRows: rows, effectIndices: idxs,
                                  groupPath: groupPath, name: trimmed) else {
            return false
        }
        commitPresets()
        return true
    }

    /// Whether the preset at `path` carries layer structure — used to
    /// seed the Relative vs Using Layers picker default, mirroring
    /// desktop's `\tLAYER:` auto-detect.
    func presetUsesLayers(atPath path: String) -> Bool {
        document.presetUsesLayers(atPath: path)
    }

    /// Apply the preset at `path` to every selected effect, anchoring
    /// it at each target's start. Registered as a single undo step.
    /// Returns false if the path isn't a preset or nothing is selected.
    /// `usingLayers` mirrors desktop's Relative vs Using Layers paste
    /// mode (defaults to Relative).
    @discardableResult
    func applyPreset(atPath path: String, usingLayers: Bool = false) -> Bool {
        var targets: [EffectSelection]
        if selectedEffects.count > 1 {
            targets = Array(selectedEffects)
        } else if let one = selectedEffect {
            targets = [one]
        } else { return false }
        // Delete + re-apply per target. Process high index first within
        // each row so a delete doesn't shift the indices of targets we
        // haven't handled yet. startMS comes from the selection snapshot
        // (not re-read), so the apply anchors at the right time.
        targets.sort {
            if $0.rowIndex != $1.rowIndex { return $0.rowIndex > $1.rowIndex }
            return $0.effectIndex > $1.effectIndex
        }
        undoManager.beginUndoGrouping()
        var any = false
        for sel in targets {
            let startMS = sel.startTimeMS
            deleteEffect(rowIndex: sel.rowIndex, effectIndex: sel.effectIndex)
            if document.applyPreset(atPath: path,
                                     toRow: Int32(sel.rowIndex),
                                     atStartMS: Int32(startMS),
                                     usingLayers: usingLayers) {
                any = true
            }
        }
        undoManager.endUndoGrouping()
        undoManager.setActionName("Apply Preset")
        refreshSelectedEffectSettings()
        reloadRows()
        return any
    }

    /// Apply the preset at `path` onto a specific cell (used by the
    /// browser's "apply to play position" affordance). Single undo
    /// step. Does not require a current selection.
    @discardableResult
    func applyPreset(atPath path: String, toRow rowIndex: Int, startMS: Int, usingLayers: Bool = false) -> Bool {
        undoManager.beginUndoGrouping()
        let ok = document.applyPreset(atPath: path,
                                       toRow: Int32(rowIndex),
                                       atStartMS: Int32(startMS),
                                       usingLayers: usingLayers)
        undoManager.endUndoGrouping()
        undoManager.setActionName("Apply Preset")
        reloadRows()
        return ok
    }

    /// Layer auto-detect for a base preset path.
    func basePresetUsesLayers(atPath path: String) -> Bool {
        document.basePresetUsesLayers(atPath: path)
    }

    /// Apply a read-only base preset to the current selection. Same
    /// delete-and-reapply flow as `applyPreset`, reading from the base
    /// library.
    @discardableResult
    func applyBasePreset(atPath path: String, usingLayers: Bool = false) -> Bool {
        var targets: [EffectSelection]
        if selectedEffects.count > 1 {
            targets = Array(selectedEffects)
        } else if let one = selectedEffect {
            targets = [one]
        } else { return false }
        targets.sort {
            if $0.rowIndex != $1.rowIndex { return $0.rowIndex > $1.rowIndex }
            return $0.effectIndex > $1.effectIndex
        }
        undoManager.beginUndoGrouping()
        var any = false
        for sel in targets {
            let startMS = sel.startTimeMS
            deleteEffect(rowIndex: sel.rowIndex, effectIndex: sel.effectIndex)
            if document.applyBasePreset(atPath: path,
                                        toRow: Int32(sel.rowIndex),
                                        atStartMS: Int32(startMS),
                                        usingLayers: usingLayers) {
                any = true
            }
        }
        undoManager.endUndoGrouping()
        undoManager.setActionName("Apply Preset")
        refreshSelectedEffectSettings()
        reloadRows()
        return any
    }

    /// Create an empty preset group named `name` under `parentPath`
    /// (empty = top level).
    @discardableResult
    func addPresetGroup(named name: String, inGroupPath parentPath: String = "") -> Bool {
        let trimmed = name.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else { return false }
        guard document.addPresetGroup(named: trimmed, inGroupPath: parentPath) else {
            return false
        }
        commitPresets()
        return true
    }

    /// Rename the preset / group at `path` to `newName`.
    @discardableResult
    func renamePreset(atPath path: String, to newName: String) -> Bool {
        let trimmed = newName.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else { return false }
        guard document.renamePreset(atPath: path, to: trimmed) else { return false }
        commitPresets()
        return true
    }

    /// Delete the preset / group (recursive) at `path`.
    @discardableResult
    func deletePreset(atPath path: String) -> Bool {
        guard document.deletePreset(atPath: path) else { return false }
        commitPresets()
        return true
    }

    /// Move the item at `fromPath` into the group at `toGroupPath`
    /// (empty = top level).
    @discardableResult
    func movePreset(fromPath: String, toGroupPath: String) -> Bool {
        guard document.movePreset(fromPath: fromPath, toGroupPath: toGroupPath) else {
            return false
        }
        commitPresets()
        return true
    }

    /// Move the item at `fromPath` into `toGroupPath` at child slot
    /// `index` (within-group reorder or cross-group drop).
    @discardableResult
    func movePreset(fromPath: String, toGroupPath: String, toIndex index: Int) -> Bool {
        guard document.movePreset(fromPath: fromPath, toGroupPath: toGroupPath,
                                  toIndex: index) else {
            return false
        }
        commitPresets()
        return true
    }

    /// Overwrite the preset at `path` with the single selected effect's
    /// current settings (desktop "Update Preset"). No-ops without a
    /// single-effect selection.
    @discardableResult
    func updatePreset(atPath path: String) -> Bool {
        guard let sel = selectedEffect, selectedEffects.count <= 1 else { return false }
        guard document.updatePreset(atPath: path, fromRow: Int32(sel.rowIndex),
                                    effectIndex: Int32(sel.effectIndex)) else {
            return false
        }
        commitPresets()
        return true
    }

    /// Import a desktop effects-tree XML (rgbeffects.xml or an
    /// exported `<effects>` fragment) into `groupPath`.
    @discardableResult
    func importPresets(fromPath xmlPath: String, intoGroupPath groupPath: String = "") -> Bool {
        guard document.importPresets(fromPath: xmlPath, intoGroupPath: groupPath) else {
            return false
        }
        commitPresets()
        return true
    }

    /// Export the whole preset library to a JSON file (desktop format).
    @discardableResult
    func exportPresets(toPath path: String) -> Bool {
        document.exportPresets(toPath: path)
    }

    /// Export in the desktop's `.xpreset` interchange format. Empty
    /// `presetPath` exports the whole library, matching desktop's
    /// export-with-the-root-selected branch.
    func exportPresetsAsXPreset(toPath path: String, presetPath: String = "") -> Bool {
        document.exportPreset(atPath: presetPath, toXPresetFile: path)
    }

    // MARK: - Randomize / Reset (B15)

    /// B15: reset every `E_*` setting on the selected effect(s) back
    /// to type defaults. Preserves the palette (C_*) and shared
    /// Buffer / Blending settings (B_* / T_*) so Fade, blending mode,
    /// and colour choices survive. Registered as a single undo step.
    func resetSelectedEffectsToDefaults() {
        let targets: [EffectSelection]
        if selectedEffects.count > 1 {
            targets = Array(selectedEffects)
        } else if let one = selectedEffect {
            targets = [one]
        } else { return }
        undoManager.beginUndoGrouping()
        for sel in targets {
            applySettingsTransform(selection: sel) { current, _ in
                var out = current
                out.removeAll { $0.key.hasPrefix("E_") }
                return out
            }
        }
        undoManager.endUndoGrouping()
        undoManager.setActionName(targets.count > 1
                                   ? "Reset \(targets.count) Effects"
                                   : "Reset Effect")
        refreshSelectedEffectSettings()
    }

    /// Retype every selected effect — desktop
    /// `EffectsGrid::ConvertSelectedEffectsTo` (reached from the Effects
    /// panel's right-click "Convert selected effects to"). The `E_*`
    /// settings describe the *old* type, so they're dropped; the palette
    /// and the shared Buffer / Blending panels (`C_` / `B_` / `T_`)
    /// survive, and timing is untouched.
    ///
    /// Desktop additionally writes the new type's panel defaults into the
    /// settings string. iPad deliberately leaves `E_` empty instead,
    /// which is the same thing to the renderer (an absent key reads as
    /// its default) and is exactly the state a freshly-dropped effect of
    /// that type has here — so a converted effect and a new one are
    /// indistinguishable, and the `.xsq` stays smaller.
    ///
    /// One undo step covers the whole selection. A symbol-linked effect
    /// keeps its link: `restoreEffect` unlinks before writing so the
    /// retype can't propagate out to every sibling, then re-links.
    func convertSelectedEffects(to newEffectName: String) {
        let targets: [EffectSelection]
        if selectedEffects.count > 1 {
            targets = Array(selectedEffects)
        } else if let one = selectedEffect {
            targets = [one]
        } else { return }

        undoManager.beginUndoGrouping()
        var converted = 0
        for sel in targets {
            let before = captureForSymbolUndo(sel)
            guard before.type != newEffectName else { continue }
            var pairs = Self.parseSettingsString(before.settings)
            pairs.removeAll { $0.key.hasPrefix("E_") }
            guard document.restoreEffect(inRow: before.row, at: before.idx,
                                          type: newEffectName,
                                          settings: Self.encodeSettingsString(pairs),
                                          palette: before.palette,
                                          symbolId: before.symbolId) else { continue }
            registerSymbolUndo(before)
            renderEffectAndTrack(rowIndex: sel.rowIndex, effectIndex: sel.effectIndex)
            converted += 1
        }
        undoManager.endUndoGrouping()
        guard converted > 0 else { return }
        undoManager.setActionName(converted > 1
                                   ? "Convert \(converted) Effects"
                                   : "Convert Effect")
        reloadRows()
        refreshSelectedEffectSettings()
        inspectorRevision &+= 1
    }

    /// B15: randomise the `E_*` settings on each selected effect by
    /// walking the effect's metadata and picking a random value in
    /// range per control type. Sliders / spinners pick an int in
    /// [min, max]; choices pick a random option; lockable
    /// checkboxes flip a 50/50 coin. Each selected effect gets independent
    /// random values. Preserves palette + shared panels, and settings without
    /// a random value (text, files, fonts, checkboxes without a lock).
    func randomizeSelectedEffects() {
        let targets: [EffectSelection]
        if selectedEffects.count > 1 {
            targets = Array(selectedEffects)
        } else if let one = selectedEffect {
            targets = [one]
        } else { return }
        undoManager.beginUndoGrouping()
        for sel in targets {
            applySettingsTransform(selection: sel) { [self] current, effectName in
                let metadata = loadEffectMetadata(effectName)
                return randomizedSettings(current: current, metadata: metadata)
            }
        }
        undoManager.endUndoGrouping()
        undoManager.setActionName(targets.count > 1
                                   ? "Randomize \(targets.count) Effects"
                                   : "Randomize Effect")
        refreshSelectedEffectSettings()
    }

    /// Helper: snapshot current settings, let `transform` produce a
    /// new list, write it back via the bridge, register an undo that
    /// restores the snapshot. `transform` receives the parsed current
    /// settings and the effect name; returns the new settings.
    private func applySettingsTransform(
        selection sel: EffectSelection,
        transform: (_ current: [(key: String, value: String)],
                     _ effectName: String) -> [(key: String, value: String)]
    ) {
        let row = Int32(sel.rowIndex)
        let idx = Int32(sel.effectIndex)
        let beforeSettings = document.effectSettingsString(forRow: row, at: idx)
        let beforePalette  = document.effectPaletteString(forRow: row, at: idx)
        let effectName = document.effectName(forRow: row, at: idx)

        let parsed = Self.parseSettingsString(beforeSettings)
        let newPairs = transform(parsed, effectName)
        let afterSettings = Self.encodeSettingsString(newPairs)

        guard document.replaceEffectSettings(afterSettings,
                                              palette: beforePalette,
                                              inRow: row, atIndex: idx) else {
            return
        }
        undoManager.registerUndo(withTarget: self) { vm in
            _ = vm.document.replaceEffectSettings(beforeSettings,
                                                    palette: beforePalette,
                                                    inRow: row, atIndex: idx)
            vm.refreshSelectedEffectSettings()
        }
    }

    /// Walk `metadata` and produce a new settings list with random
    /// values for the `E_*` properties that can have one. All other
    /// entries (B_ / T_ / X_, text, files) are kept from `current`. When
    /// `metadata` is nil, the input is returned unchanged so the
    /// caller's undo / snapshot logic still exercises the same code
    /// path.
    private func randomizedSettings(
        current: [(key: String, value: String)],
        metadata: EffectMetadata?
    ) -> [(key: String, value: String)] {
        guard let md = metadata else { return current }
        let prefix = md.settingKeyPrefix
        // Only randomise E-prefixed panels; shared panels have B_/T_/C_.
        guard prefix == "E_" else { return current }
        var random: [(key: String, value: String)] = []
        var replaced: Set<String> = []
        let props = md.properties ?? []
        for prop in props {
            guard prop.isForIPad else { continue }
            let key = prop.settingKey(prefix: prefix)
            guard let randomValue = randomValueFor(property: prop) else { continue }
            random.append((key: key, value: randomValue))
            replaced.insert(key)
            // A value curve would override the new value of its slider.
            replaced.insert(prop.valueCurveKey(prefix: prefix))
        }
        return current.filter { !replaced.contains($0.key) } + random
    }

    /// Pick a single random value appropriate for `prop.controlType`.
    /// Returns nil for control types we don't randomise (custom
    /// canvases, file pickers, etc.) — those are left at their
    /// current / default value.
    private func randomValueFor(property prop: PropertyMetadata) -> String? {
        switch prop.controlType {
        case "slider", "spin":
            // Slider/spin ranges are inclusive integer ticks. Float
            // sliders still store the int tick value — the divisor
            // is applied at display time, so we don't need to know it.
            let lo = Int((prop.min ?? 0).rounded())
            let hi = Int((prop.max ?? 100).rounded())
            if hi <= lo { return "\(lo)" }
            return "\(Int.random(in: lo...hi))"
        case "checkbox", "togglebutton":
            // As on the desktop, where only a control with a lock button is randomised.
            guard prop.lockable == true else { return nil }
            return Bool.random() ? "1" : "0"
        case "choice", "combobox":
            let opts = prop.options ?? []
            guard !opts.isEmpty else { return nil }
            return opts.randomElement()
        default:
            return nil
        }
    }

    /// Parse the `key=value,key=value` settings string that
    /// `Effect::GetSettingsAsString` emits. Values are un-escaped
    /// (`&amp;` → `&`, `&comma;` → `,`) so callers see the raw
    /// stored strings.
    static func parseSettingsString(_ s: String) -> [(key: String, value: String)] {
        guard !s.isEmpty else { return [] }
        var out: [(key: String, value: String)] = []
        for pair in s.split(separator: ",", omittingEmptySubsequences: true) {
            guard let eq = pair.firstIndex(of: "=") else { continue }
            let k = String(pair[..<eq])
            var v = String(pair[pair.index(after: eq)...])
            v = v.replacingOccurrences(of: "&comma;", with: ",")
            v = v.replacingOccurrences(of: "&amp;", with: "&")
            out.append((key: k, value: v))
        }
        return out
    }

    /// Inverse of `parseSettingsString`: escapes commas + ampersands
    /// in values so the resulting string round-trips cleanly through
    /// `SettingsMap::Parse`.
    static func encodeSettingsString(_ pairs: [(key: String, value: String)]) -> String {
        var parts: [String] = []
        for (k, rawV) in pairs {
            var v = rawV
            v = v.replacingOccurrences(of: "&", with: "&amp;")
            v = v.replacingOccurrences(of: ",", with: "&comma;")
            parts.append("\(k)=\(v)")
        }
        return parts.joined(separator: ",")
    }

    // MARK: - Timing tracks & marks (B67 / B69 / B73)

    /// B81: whether every timing track is currently hidden.
    var allTimingTracksHidden: Bool {
        // Walks RowInformation.element in the bridge, so it must not run while
        // the sequence is being torn down (crash sig bb9b42a7c2).
        guard isSequenceLoaded else { return true }
        return document.allTimingTracksHidden()
    }

    /// B81: toggle the visibility of every timing track at once.
    /// Desktop equivalent: right-click any timing row →
    /// "Hide All Timing Tracks" / "Show All Timing Tracks".
    func setAllTimingTracksHidden(_ hidden: Bool) {
        document.setAllTimingTracksHidden(hidden)
        reloadRows()
    }

    /// B82: ensure every visible timing track appears in every
    /// non-master view. Returns the number of timing-tracks added.
    @discardableResult
    func addAllTimingTracksToAllViews() -> Int {
        let n = Int(document.addAllTimingTracksToAllViews())
        if n > 0 { reloadRows() }
        return n
    }

    /// AI-driven lyric timing track. Fires off SFSpeech (or whichever
    /// service is configured) on a background queue against the audio
    /// track selected in the waveform, and on success creates a populated timing track named "AutoGen" (uniquified
    /// by the bridge if there's a collision).
    ///
    /// `serviceName` picks which SPEECH2TEXT-capable service to use.
    /// Pass `nil` to auto-select the first available one (the
    /// caller's UI is responsible for prompting when multiple are
    /// configured — we don't want a silent default to surprise
    /// users).
    ///
    /// Always calls `completion` on the main queue with `nil` on
    /// success or an error string on failure. The view-model side
    /// handles the row reload + undo registration so the sheet just
    /// surfaces UI state.
    func generateAILyricTrack(name: String = "AutoGen",
                                serviceName: String?,
                                completion: @escaping @Sendable @MainActor (String?) -> Void) {
        let speechServices = XLAIServices.shared().allServices()
            .filter { $0.available && $0.capabilities.contains(XLAICapabilitySpeech2Text) }
        let service: XLAIServiceInfo?
        if let name = serviceName, !name.isEmpty {
            service = speechServices.first(where: { $0.name == name })
        } else {
            service = speechServices.first
        }
        guard let service = service else {
            completion("No speech-to-text AI service is configured. Open Tools → AI Services… and enable one.")
            return
        }

        let doc = self.document

        // Use whichever audio track the user currently has selected
        // in the waveform display. -1 = main sequence audio;
        // 0..altTrackCount-1 = an attached alt track. That lets the
        // user point the recogniser at a Moises-generated vocals
        // stem, an HTDemucs export, or whatever else they've added
        // under Settings → Audio Tracks. Beats us second-guessing
        // which track is cleanest.
        let active = doc.activeWaveformTrack()
        let altPath: String = active >= 0 ? doc.altTrackPath(at: Int(active)) : ""
        let audioPath: String = !altPath.isEmpty
            ? altPath
            : (doc.sequenceAudioFilePath() ?? "")
        guard !audioPath.isEmpty else {
            completion("No audio file is loaded for this sequence.")
            return
        }

        XLAIServices.shared().generateLyricTrack(audioPath: audioPath,
                                                   forService: service.name) { words, starts, ends, error in

            // The bridge dispatches every completion path to the
            // main queue (XLAIServices.mm:371-418). Convert the
            // bridged NSArrays into Sendable Swift value types
            // *before* entering the MainActor isolation so Swift 6
            // strict concurrency doesn't flag the closure capture
            // as a data-race risk. NSArray<NSNumber> isn't Sendable
            // under strict mode; [Int] / [String] are.
            let safeWords: [String]? = words
            let safeStarts: [Int]? = starts?.map { $0.intValue }
            let safeEnds: [Int]? = ends?.map { $0.intValue }
            let safeError: String? = error

            MainActor.assumeIsolated {
                if let error = safeError {
                    completion(error)
                    return
                }
                guard let words = safeWords, let starts = safeStarts, let ends = safeEnds,
                      !words.isEmpty else {
                    completion("Recognizer returned no words. Try again with the vocals stem (Tools → Stem Separation) or a clearer audio source.")
                    return
                }

                let trackName = self.performCoreUndoableEdit("Generate AI Lyrics") {
                    doc.addLyricTimingTrack(
                        named: name,
                        words: words,
                        startMS: starts.map { NSNumber(value: $0) },
                        endMS: ends.map { NSNumber(value: $0) })
                }
                if trackName.isEmpty {
                    completion("Couldn't create the lyric timing track.")
                    return
                }

                self.reloadRows()
                completion(nil)
            }
        }
    }

    /// Fixed-interval timing track (Empty when intervalMS == 0,
    /// otherwise marks every `intervalMS` from 0 to sequence end).
    /// Reloads rows + registers undo. Returns the actual track name
    /// the bridge committed (may be uniquified on name collision)
    /// or nil if nothing was added.
    @discardableResult
    func addFixedIntervalTimingTrack(name: String, intervalMS: Int) -> String? {
        let trimmed = name.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else { return nil }
        let actual = performCoreUndoableEdit(intervalMS > 0 ? "Add Fixed Timing Track" : "Add Timing Track") {
            document.addFixedIntervalTimingTrack(named: trimmed, intervalMS: Int32(intervalMS))
        }
        guard !actual.isEmpty else { return nil }
        reloadRows()
        return actual
    }

    /// Metronome timing track. Marks are placed every `intervalMS`
    /// (or randomised in `[minIntervalMS, intervalMS]` when
    /// `minIntervalMS > 0`); each gets a label cycled from `tags`
    /// (or "1"–"10" when tags is empty), randomised when `randomize`
    /// is true.
    @discardableResult
    func addMetronomeTimingTrack(name: String,
                                  intervalMS: Int,
                                  tags: [String] = [],
                                  minIntervalMS: Int = -1,
                                  randomize: Bool = false) -> String? {
        let trimmed = name.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty, intervalMS > 0 else { return nil }
        let actual = performCoreUndoableEdit("Add Metronome") {
            document.addMetronomeTimingTrack(named: trimmed,
                                             intervalMS: Int32(intervalMS),
                                             tags: tags,
                                             minIntervalMS: Int32(minIntervalMS),
                                             randomize: randomize)
        }
        guard !actual.isEmpty else { return nil }
        reloadRows()
        return actual
    }

    /// FPP Commands / FPP Effects timing track. `subType` must be
    /// "FPP Commands" or "FPP Effects" — anything else is rejected
    /// by the bridge.
    @discardableResult
    func addFPPTimingTrack(name: String, subType: String) -> String? {
        let trimmed = name.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else { return nil }
        let actual = performCoreUndoableEdit("Add FPP Timing") {
            document.addFPPTimingTrack(named: trimmed, subType: subType)
        }
        guard !actual.isEmpty else { return nil }
        reloadRows()
        return actual
    }

    /// Import Notes: build a note-labelled timing track from a MIDI /
    /// MusicXML / Audacity-timing file (desktop "Import Notes" parity).
    /// `format` is "midi" / "musicxml" / "audacity". Returns the final
    /// track name on success, nil on failure.
    @discardableResult
    func importNotes(fromPath path: String,
                     format: String,
                     name: String,
                     track: String,
                     speedAdjustPct: Int,
                     startAdjustMS: Int) -> String? {
        let trimmed = name.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else { return nil }
        _ = XLSequenceDocument.obtainAccess(toPath: path, enforceWritable: false)
        let actual = performCoreUndoableEdit("Import Notes") {
            document.importNotes(fromPath: path,
                                 format: format,
                                 name: trimmed,
                                 track: track,
                                 speedAdjustPct: Int32(speedAdjustPct),
                                 startAdjustMS: Int32(startAdjustMS))
        }
        guard !actual.isEmpty else { return nil }
        reloadRows()
        return actual
    }

    /// Track/part names for a note-import file (MIDI/MusicXML), used to
    /// populate the picker in the import sheet.
    func noteImportTracks(fromPath path: String, format: String) -> [String] {
        _ = XLSequenceDocument.obtainAccess(toPath: path, enforceWritable: false)
        return document.noteImportTracks(fromPath: path, format: format)
    }

    /// B73: add a new variable timing track. On success the new track
    /// is made active and the rows are reloaded. Undo-able.
    @discardableResult
    func addTimingTrack(name: String) -> Bool {
        let trimmed = name.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else { return false }
        if !performCoreUndoableEdit("Add Timing Track", { document.addTimingTrackNamed(trimmed) }) { return false }
        reloadRows()
        return true
    }

    /// B67: add a timing mark to the given timing row. `startMS` /
    /// `endMS` must be a non-zero range that doesn't overlap an
    /// existing mark on the same layer. Returns true on success.
    @discardableResult
    func addTimingMark(rowIndex: Int, startMS: Int, endMS: Int, label: String = "") -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        guard rows[rowIndex].timing != nil else { return false }
        let idx = Int(document.addTimingMark(atRow: Int32(rowIndex),
                                              startMS: Int32(startMS),
                                              endMS: Int32(endMS),
                                              label: label))
        if idx < 0 { return false }
        reloadRows()
        undoManager.registerUndo(withTarget: self) { vm in
            vm.deleteTimingMark(rowIndex: rowIndex, markIndex: idx)
        }
        undoManager.setActionName("Add Timing Mark")
        return true
    }

    // MARK: - Cell range (desktop EffectsGrid mCellRangeSelected)

    /// A rectangle of rows × timing-mark columns. Desktop's grid keeps
    /// the same thing in `mRangeStartRow/EndRow` + `mRangeStartCol/EndCol`
    /// (EffectsGrid.h:419-425) and uses it as the target for paste,
    /// Create Random Effects, and the empty-cell menu — none of which
    /// have anywhere to land without it.
    ///
    /// Columns index marks on the *active* timing track, which is why a
    /// range can only exist while one is active: a "cell" is the
    /// intersection of a row and a timing interval. `startMS`/`endMS`
    /// are the resolved span of those columns, cached so consumers
    /// don't re-derive it.
    struct CellRange: Equatable {
        var startRow: Int
        var endRow: Int
        var startCol: Int
        var endCol: Int
        var startMS: Int
        var endMS: Int
    }

    var cellRange: CellRange? = nil

    /// Establish a cell range from a dragged region. Returns false (and
    /// clears any existing range) when no timing track is active or the
    /// drag misses every mark — desktop falls back to plain time-range
    /// effect selection in exactly that case, which the marquee already
    /// does on its own.
    @discardableResult
    func establishCellRange(rowStart: Int, rowEnd: Int,
                             startMS: Int, endMS: Int) -> Bool {
        guard let timingRow = activeTimingRowIndex else {
            cellRange = nil
            return false
        }
        let marks = rows[timingRow].effects
        guard !marks.isEmpty else { cellRange = nil; return false }

        // Columns are the marks the drag's two edges land in. A drag
        // that starts or ends outside any mark clamps to the nearest,
        // so dragging past the end of the track still selects to it.
        func column(containing ms: Int) -> Int? {
            if let i = marks.firstIndex(where: { ms >= $0.startTimeMS && ms < $0.endTimeMS }) {
                return i
            }
            if ms < marks[0].startTimeMS { return 0 }
            if ms >= marks[marks.count - 1].endTimeMS { return marks.count - 1 }
            // Between two marks — take the next one starting after ms.
            return marks.firstIndex(where: { $0.startTimeMS >= ms })
        }
        guard let c1 = column(containing: startMS),
              let c2 = column(containing: endMS) else {
            cellRange = nil
            return false
        }
        let lo = min(c1, c2), hi = max(c1, c2)
        let r1 = max(0, min(rowStart, rowEnd))
        let r2 = min(rows.count - 1, max(rowStart, rowEnd))
        guard r1 <= r2 else { cellRange = nil; return false }

        cellRange = CellRange(startRow: r1, endRow: r2,
                               startCol: lo, endCol: hi,
                               startMS: marks[lo].startTimeMS,
                               endMS: marks[hi].endTimeMS)
        return true
    }

    /// Desktop's "Create Random Effects" over a cell range
    /// (EffectsGrid.cpp:1524 `FillRandomEffects`): for every model row ×
    /// timing column in the range, drop a random effect into the cell —
    /// but only where the cell is empty, so an existing effect is never
    /// overwritten. Returns how many were created.
    ///
    /// Desktop composes the random effect from its wx panels
    /// (`CreateEffectStringRandom`), which don't exist here; the
    /// equivalent is this app's own metadata-driven randomiser, already
    /// proven by the Randomize Settings command.
    @discardableResult
    func createRandomEffectsInCellRange() -> Int {
        guard let range = cellRange else { return 0 }
        guard let timingRow = activeTimingRowIndex else { return 0 }
        let marks = rows[timingRow].effects
        guard range.startCol >= 0, range.endCol < marks.count else { return 0 }
        let names = availableEffects.filter { !$0.isEmpty && $0 != "Off" }
        guard !names.isEmpty else { return 0 }

        let targetRows = cellRangeModelRows()
        guard !targetRows.isEmpty else { return 0 }

        undoManager.beginUndoGrouping()
        var created = 0
        for rowIndex in targetRows {
            for col in range.startCol...range.endCol {
                let mark = marks[col]
                let startMS = mark.startTimeMS
                let endMS = mark.endTimeMS
                guard endMS > startMS else { continue }
                // Skip occupied cells — desktop gates on
                // GetRangeIsClearMS for the same reason.
                let occupied = rows[rowIndex].effects.contains {
                    $0.endTimeMS > startMS && $0.startTimeMS < endMS
                }
                if occupied { continue }

                guard let name = names.randomElement() else { continue }
                let settings = Self.encodeSettingsString(
                    randomizedSettings(current: [], metadata: loadEffectMetadata(name)))
                let idx = addEffectWithSettings(rowIndex: rowIndex, name: name,
                                                 settings: document.applyFaceStateOutline(settings, forEffect: name,
                                                                                          onRow: Int32(rowIndex)),
                                                 palette: Self.defaultPaletteString,
                                                 startMS: startMS, endMS: endMS)
                if idx >= 0 { created += 1 }
            }
        }
        undoManager.endUndoGrouping()
        if created > 0 {
            undoManager.setActionName("Create Random Effects")
            reloadRows()
        }
        return created
    }

    /// Paste the clipboard into the cell range's first cell, which is
    /// what desktop's paste targets when a range exists
    /// (EffectsGrid.cpp:467, enabled only with a cell range at :475-477)
    /// rather than the play marker.
    @discardableResult
    func pasteIntoCellRange() -> Bool {
        guard let range = cellRange, hasClipboard else { return false }
        let targetRows = cellRangeModelRows()
        guard let firstRow = targetRows.first else { return false }
        pasteEffect(rowIndex: firstRow, startMS: range.startMS)
        return true
    }

    /// Create an effect from a media file dropped on the grid
    /// (desktop `EffectsGrid::OnDropFiles`). The file decides the effect
    /// type; the drop point decides the row and start time, and the
    /// effect runs to the next effect on that row or a default length,
    /// whichever comes first. Returns false when the file isn't one the
    /// grid can use.
    @discardableResult
    func createEffectFromDroppedFile(path: String, rowIndex: Int, atMS: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        guard rows[rowIndex].timing == nil else { return false }
        let effectName = XLSequenceDocument.effectNameForDroppedFile(path)
        guard !effectName.isEmpty else { return false }
        _ = XLSequenceDocument.obtainAccess(toPath: path, enforceWritable: false)

        let row = rows[rowIndex]
        // Landing inside an existing effect is a no-op rather than an
        // overwrite — same as a palette tap there.
        if row.effects.contains(where: { atMS >= $0.startTimeMS && atMS < $0.endTimeMS }) {
            return false
        }
        var startMS = atMS
        var endMS = min(atMS + 5000, sequenceDurationMS)
        var prevEnd = 0
        var nextStart = sequenceDurationMS
        for e in row.effects {
            if e.endTimeMS <= atMS { prevEnd = max(prevEnd, e.endTimeMS) }
            if e.startTimeMS >= atMS { nextStart = min(nextStart, e.startTimeMS) }
        }
        // An active timing track wins, matching the palette-drop rule.
        if let cell = activeTimingCell(forMS: atMS) {
            startMS = max(prevEnd, cell.startMS)
            endMS = min(nextStart, cell.endMS)
        } else {
            startMS = max(prevEnd, startMS)
            endMS = min(nextStart, endMS)
        }
        guard endMS > startMS + 10 else { return false }

        // A dropped file is nearly always an inbox temp copy iOS purges
        // shortly after the drop, so referencing it where it landed
        // gives the sequence a path that stops resolving. Copy it into
        // the show folder first, under desktop's per-type subfolder
        // (tabSequencer.cpp's drop handler), and reference the copy.
        var sourcePath = path
        if !isUnderShowOrMediaFolder(sourcePath) {
            guard let copied = document.moveFile(toShowFolder: sourcePath,
                                                  subdirectory: Self.showSubfolder(forEffect: effectName)),
                  copied != sourcePath else {
                // `warningBannerMessage` drives the app's generic
                // dismissible warning banner; it is the only surface
                // the grid can reach for a non-modal error like this.
                warningBannerMessage =
                    "Couldn't copy \"\((path as NSString).lastPathComponent)\" into the show folder, so no effect was created."
                return false
            }
            sourcePath = copied
            _ = XLSequenceDocument.obtainAccess(toPath: sourcePath, enforceWritable: false)
        }

        // The file goes in as the effect's own filename setting; which
        // key that is depends on the effect, so ask the metadata rather
        // than hardcoding four spellings.
        let stored = document.makeRelativePath(sourcePath)
        let settings = fileSettingKey(forEffect: effectName).map { "\($0)=\(stored)" } ?? ""
        let idx = addEffectWithSettings(rowIndex: rowIndex, name: effectName,
                                         settings: settings,
                                         palette: Self.defaultPaletteString,
                                         startMS: startMS, endMS: endMS)
        if idx >= 0 {
            selectEffect(rowIndex: rowIndex, effectIndex: idx)
            undoManager.setActionName("Add \(effectName) Effect")
            return true
        }
        return false
    }

    /// Show-folder subfolder a dropped file of this effect's type is
    /// filed under. Same mapping desktop's grid drop handler uses
    /// (`tabSequencer.cpp`), so a show edited on both looks the same.
    private static func showSubfolder(forEffect name: String) -> String {
        switch name {
        case "Pictures": return "Images"
        case "Shader": return "Shaders"
        case "Video": return "Videos"
        case "Glediator": return "Glediator"
        default: return ""
        }
    }

    /// Whether a path already lives under the show folder or one of the
    /// configured media folders, in which case a dropped file needs no
    /// copy. Prefix comparison on standardised paths — the drop case
    /// this guards is an inbox temp path, nowhere near either root.
    private func isUnderShowOrMediaFolder(_ path: String) -> Bool {
        let target = (path as NSString).standardizingPath
        var roots = mediaFolderPaths
        if let show = showFolderPath { roots.append(show) }
        for root in roots where !root.isEmpty {
            let base = (root as NSString).standardizingPath
            if target == base || target.hasPrefix(base.hasSuffix("/") ? base : base + "/") {
                return true
            }
        }
        return false
    }

    /// The `E_*` setting a file-backed effect stores its path in, taken
    /// from the effect's metadata so the four file effects don't need
    /// their key names spelled out here.
    private func fileSettingKey(forEffect name: String) -> String? {
        guard let md = loadEffectMetadata(name) else { return nil }
        let prefix = md.settingKeyPrefix
        for prop in md.properties ?? [] {
            if prop.controlType.lowercased() == "filepicker" {
                return prop.settingKey(prefix: prefix)
            }
        }
        return nil
    }

    func clearCellRange() {
        cellRange = nil
    }

    /// Model rows covered by the range (timing rows are skipped — they
    /// hold marks, not effects, so nothing fills into them).
    func cellRangeModelRows() -> [Int] {
        guard let r = cellRange else { return [] }
        return (r.startRow...r.endRow).filter { idx in
            idx >= 0 && idx < rows.count && rows[idx].timing == nil
        }
    }

    /// Row index of the first active timing track, or nil. Desktop
    /// enforces single-active through its keyboard path, so "the active
    /// track" is well-defined for these commands.
    private var activeTimingRowIndex: Int? {
        rows.firstIndex { $0.timing?.isActive == true }
    }

    /// Desktop's "t" — drop a timing mark at the play marker on the
    /// active timing track, filling the gap to its neighbours
    /// (MainSequencer.cpp:1821, point mode :1875-1911). Works during
    /// playback, which is the whole point: tap out the beats live.
    @discardableResult
    func addTimingMarkAtPlayMarker() -> Bool {
        guard let rowIndex = activeTimingRowIndex else { return false }
        let row = rows[rowIndex]
        let atMS = playPositionMS
        // Inside an existing mark → nothing to add.
        if row.effects.contains(where: { atMS >= $0.startTimeMS && atMS < $0.endTimeMS }) {
            return false
        }
        var prevEnd = 0
        var nextStart = sequenceDurationMS
        for e in row.effects {
            if e.endTimeMS <= atMS { prevEnd = max(prevEnd, e.endTimeMS) }
            if e.startTimeMS >= atMS { nextStart = min(nextStart, e.startTimeMS) }
        }
        let startMS = max(prevEnd, atMS)
        let endMS = nextStart
        guard endMS > startMS + 10 else { return false }
        return addTimingMark(rowIndex: rowIndex, startMS: startMS, endMS: endMS)
    }

    /// Desktop's "s" — split the mark under the play marker on the
    /// active timing track (MainSequencer.cpp:1924).
    @discardableResult
    func splitTimingMarkAtPlayMarker() -> Bool {
        guard let rowIndex = activeTimingRowIndex else { return false }
        let row = rows[rowIndex]
        let atMS = playPositionMS
        guard let markIndex = row.effects.firstIndex(where: {
            atMS > $0.startTimeMS && atMS < $0.endTimeMS
        }) else { return false }
        return splitTimingMark(rowIndex: rowIndex, markIndex: markIndex, atMS: atMS)
    }

    /// True when a timing track is active and the play marker sits
    /// somewhere a mark could be added / split — gates the menu items
    /// so the shortcuts don't look broken when they can't apply.
    var canAddTimingMarkAtPlayMarker: Bool {
        guard let rowIndex = activeTimingRowIndex else { return false }
        let atMS = playPositionMS
        return !rows[rowIndex].effects.contains { atMS >= $0.startTimeMS && atMS < $0.endTimeMS }
    }

    var canSplitTimingMarkAtPlayMarker: Bool {
        guard let rowIndex = activeTimingRowIndex else { return false }
        let atMS = playPositionMS
        return rows[rowIndex].effects.contains { atMS > $0.startTimeMS && atMS < $0.endTimeMS }
    }

    /// B71: split a timing mark at `atMS`. The left half keeps the
    /// original label and runs `[origStart, atMS]`; the right half
    /// is a fresh mark with an empty label running `[atMS, origEnd]`.
    /// No-op if `atMS` isn't strictly inside the mark. Single undo
    /// group rolls up the delete + two adds.
    @discardableResult
    func splitTimingMark(rowIndex: Int, markIndex: Int, atMS: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        let row = rows[rowIndex]
        guard row.timing != nil,
              markIndex >= 0, markIndex < row.effects.count else { return false }
        let mark = row.effects[markIndex]
        guard atMS > mark.startTimeMS, atMS < mark.endTimeMS else { return false }
        let origStart = mark.startTimeMS
        let origEnd = mark.endTimeMS
        let origLabel = mark.name
        undoManager.beginUndoGrouping()
        _ = deleteTimingMark(rowIndex: rowIndex, markIndex: markIndex)
        _ = addTimingMark(rowIndex: rowIndex,
                           startMS: origStart, endMS: atMS, label: origLabel)
        _ = addTimingMark(rowIndex: rowIndex,
                           startMS: atMS, endMS: origEnd, label: "")
        undoManager.endUndoGrouping()
        undoManager.setActionName("Split Timing Mark")
        return true
    }

    /// B72: merge a timing mark with its right-neighbor on the same
    /// row. The merged mark spans `[leftStart, rightEnd]` and its
    /// label joins the two labels with a space (or the left label
    /// alone if the right was empty). Leaves a gap between the
    /// original marks intact (merging across a gap is desktop
    /// behavior too — they just stitch together).
    @discardableResult
    func mergeTimingMarkWithNext(rowIndex: Int, markIndex: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        let row = rows[rowIndex]
        guard row.timing != nil,
              markIndex >= 0, markIndex + 1 < row.effects.count else { return false }
        let left = row.effects[markIndex]
        let right = row.effects[markIndex + 1]
        let newStart = left.startTimeMS
        let newEnd = right.endTimeMS
        let newLabel: String
        if left.name.isEmpty { newLabel = right.name }
        else if right.name.isEmpty { newLabel = left.name }
        else { newLabel = "\(left.name) \(right.name)" }
        undoManager.beginUndoGrouping()
        // Delete right first (higher index) so the left index stays
        // stable for the next delete.
        _ = deleteTimingMark(rowIndex: rowIndex, markIndex: markIndex + 1)
        _ = deleteTimingMark(rowIndex: rowIndex, markIndex: markIndex)
        _ = addTimingMark(rowIndex: rowIndex,
                           startMS: newStart, endMS: newEnd, label: newLabel)
        undoManager.endUndoGrouping()
        undoManager.setActionName("Merge Timing Marks")
        return true
    }

    /// B80: subdivision modes — positive values split each source
    /// mark into N equal sub-marks; negative values combine every
    /// |N| consecutive source marks into one.
    enum SubdivisionMode: Int {
        case half = 2, third = 3, quarter = 4, sixth = 6, eighth = 8
        case combine2 = -2, combine4 = -4, combine8 = -8
        var suffix: String {
            switch self {
            case .half:     return " - 1/2"
            case .third:    return " - 1/3"
            case .quarter:  return " - 1/4"
            case .sixth:    return " - 1/6"
            case .eighth:   return " - 1/8"
            case .combine2: return " - 2x"
            case .combine4: return " - 4x"
            case .combine8: return " - 8x"
            }
        }
    }

    /// B80: for each source mark, subdivide / combine and populate
    /// a new timing track whose name is `sourceName + suffix`.
    /// Collides silently (returns false) if the target name already
    /// exists — matches desktop's "Skipping" behaviour which is
    /// friendlier than the user losing work.
    @discardableResult
    func generateSubdividedTimingTrack(sourceRowIndex: Int,
                                        mode: SubdivisionMode) -> Bool {
        guard sourceRowIndex >= 0, sourceRowIndex < rows.count else { return false }
        let src = rows[sourceRowIndex]
        guard let t = src.timing, !src.effects.isEmpty else { return false }
        let newName = t.elementName + mode.suffix
        // Build planned marks in Swift first so we can bail
        // without mutating on collision / empty result.
        var plannedMarks: [(Int, Int)] = []
        let divisor = mode.rawValue
        for (j, m) in src.effects.enumerated() {
            let start = m.startTimeMS
            let end = m.endTimeMS
            let dur = end - start
            if divisor > 0 {
                let sub = Double(dur) / Double(divisor)
                for k in 0..<divisor {
                    let s = start + Int(sub * Double(k))
                    let e = (k == divisor - 1) ? end
                                                : start + Int(sub * Double(k + 1))
                    if e > s { plannedMarks.append((s, e)) }
                }
            } else {
                let mul = -divisor
                if j % mul != 0 { continue }
                var groupEnd = end
                for extra in 1..<mul where j + extra < src.effects.count {
                    groupEnd = src.effects[j + extra].endTimeMS
                }
                plannedMarks.append((start, groupEnd))
            }
        }
        if plannedMarks.isEmpty { return false }
        // Add the new timing track: one undo step, which also takes
        // the marks added to the new track below.
        if !performCoreUndoableEdit("Subdivide Timing Track", { document.addTimingTrackNamed(newName) }) { return false }
        reloadRows()
        // Find the just-added row by name (bridge uniquifies on
        // collision but the addTimingTrack call would have failed
        // at our pre-check if there was a user-visible collision).
        guard let newRowIdx = rows.firstIndex(where: {
            $0.timing?.elementName == newName
        }) else { return false }
        for (s, e) in plannedMarks {
            _ = document.addTimingMark(atRow: Int32(newRowIdx),
                                       startMS: Int32(s), endMS: Int32(e), label: "")
        }
        reloadRows()
        return true
    }

    /// B89: label every mark on the given timing row with an
    /// incrementing integer in `[startNum, endNum]`, wrapping back
    /// to `startNum` when it rolls past `endNum`. `overwrite=false`
    /// preserves any mark that already has a non-empty label
    /// (matches desktop `EffectsGrid::AUTOLABEL`). Undo is wired
    /// via the existing per-mark `renameTimingMark` path.
    @discardableResult
    func autoLabelTimingMarks(rowIndex: Int, startNum: Int, endNum: Int,
                               overwrite: Bool) -> Int {
        guard rowIndex >= 0, rowIndex < rows.count else { return 0 }
        let row = rows[rowIndex]
        guard row.timing != nil else { return 0 }
        if row.effects.isEmpty { return 0 }
        let increment = startNum <= endNum ? 1 : -1
        var current = startNum
        undoManager.beginUndoGrouping()
        var count = 0
        for (idx, mark) in row.effects.enumerated() {
            if !overwrite && !mark.name.isEmpty { continue }
            _ = renameTimingMark(rowIndex: rowIndex, markIndex: idx,
                                  label: "\(current)")
            count += 1
            current += increment
            if increment == 1 && current > endNum {
                current = startNum
            } else if increment == -1 && current < endNum {
                current = startNum
            }
        }
        undoManager.endUndoGrouping()
        undoManager.setActionName("Auto-Label Marks")
        return count
    }

    /// B78: populate a timing row with phrase marks from raw lyrics
    /// text (one line per phrase). Replaces all existing layers on
    /// the target row. `startMS`/`endMS` default to the full sequence
    /// range if zero. Returns the number of marks added.
    @discardableResult
    func importLyrics(rowIndex: Int, lyrics: String,
                       startMS: Int = 0, endMS: Int = 0) -> Int {
        let lines = lyrics.components(separatedBy: .newlines)
        document.beginEditCapture("Import Lyrics")
        let added = Int(document.importLyrics(atRow: Int32(rowIndex),
                                                phrases: lines,
                                                startMS: Int32(startMS),
                                                endMS: Int32(endMS)))
        if document.endEditCapture() { registerCoreUndo("Import Lyrics") }
        if added > 0 { reloadRows() }
        return added
    }

    // MARK: - xtiming I/O (B74 / B75)

    /// Runs one bridge timing importer as one undoable step and reloads
    /// the rows when it added anything. Returns the tracks added.
    private func importTiming(_ run: () -> Int32) -> Int {
        let added = Int(performCoreUndoableEdit("Import Timing", run))
        if added > 0 { reloadRows() }
        return added
    }

    /// B74: import an `.xtiming` file. Returns the number of tracks
    /// added (0 on parse failure). Caller must ensure security-scoped
    /// access to `path` before calling.
    @discardableResult
    func importXTiming(path: String) -> Int {
        let added = importTiming { document.importXTiming(fromPath: path) }
        return added
    }

    /// LOR `.lms` timing import — Phase E follow-up. Same return
    /// semantics as `importXTiming(path:)`.
    @discardableResult
    func importLorTiming(path: String) -> Int {
        let added = importTiming { document.importLorTiming(fromPath: path) }
        return added
    }

    /// Papagayo `.pgo` lyric-sync import — Phase E follow-up.
    @discardableResult
    func importPapagayoTiming(path: String) -> Int {
        let added = importTiming { document.importPapagayoTiming(fromPath: path) }
        return added
    }

    /// IE-1 additional timing-import formats. Each forwards to the
    /// matching bridge method (which runs the shared core processor)
    /// and reloads rows on success. Same return semantics as the LOR /
    /// Papagayo importers above.
    @discardableResult
    func importSRTTiming(path: String) -> Int {
        let added = importTiming { document.importSRTTiming(fromPath: path) }
        return added
    }

    @discardableResult
    func importAudacityTiming(path: String) -> Int {
        let added = importTiming { document.importAudacityTiming(fromPath: path) }
        return added
    }

    @discardableResult
    func importElevenLabsTiming(path: String) -> Int {
        let added = importTiming { document.importElevenLabsTiming(fromPath: path) }
        return added
    }

    @discardableResult
    func importVixen3Timing(path: String) -> Int {
        let added = importTiming { document.importVixen3Timing(fromPath: path) }
        return added
    }

    @discardableResult
    func importLSPTiming(path: String) -> Int {
        let added = importTiming { document.importLSPTiming(fromPath: path) }
        return added
    }

    @discardableResult
    func importXLightsSequenceTiming(path: String) -> Int {
        let added = importTiming { document.importXLightsSequenceTiming(fromPath: path) }
        return added
    }

    /// Timing-track names available in a Vixen3 (.tim) file, for the
    /// multi-select import picker. Vixen3/xLights imports support choosing
    /// which tracks to bring in (mirrors the desktop wxMultiChoiceDialog).
    func vixen3TimingTrackNames(path: String) -> [String] {
        return document.vixen3TimingTrackNames(fromPath: path)
    }

    @discardableResult
    func importVixen3Timing(path: String, selectedIndices: [Int]) -> Int {
        let added = importTiming {
            document.importVixen3Timing(fromPath: path,
                                        selectedIndices: selectedIndices.map { NSNumber(value: $0) })
        }
        return added
    }

    /// Timing-track names available in an xLights (.xsq/.xml) sequence, for
    /// the multi-select import picker.
    func xLightsTimingTrackNames(path: String) -> [String] {
        return document.xLightsTimingTrackNames(fromPath: path)
    }

    @discardableResult
    func importXLightsSequenceTiming(path: String, selectedIndices: [Int]) -> Int {
        let added = importTiming {
            document.importXLightsSequenceTiming(fromPath: path,
                                                 selectedIndices: selectedIndices.map { NSNumber(value: $0) })
        }
        return added
    }

    /// B75: export the given timing row to `path` as `.xtiming`.
    @discardableResult
    func exportTimingTrack(rowIndex: Int, path: String) -> Bool {
        return document.exportTimingTrack(atRow: Int32(rowIndex), toPath: path)
    }

    /// TIM-3: export multiple timing rows to one `.xtiming` (`<timings>`).
    @discardableResult
    func exportTimingTracks(rowIndices: [Int], path: String) -> Bool {
        return document.exportTimingTracks(atRows: rowIndices.map { NSNumber(value: $0) },
                                           toPath: path)
    }

    /// B49: export the model at `rowIndex` as a Falcon Player v2
    /// compressed sub-sequence (`.eseq`). When `startMS`/`endMS` is
    /// nil, the whole sequence is exported; when both are provided,
    /// only that [startMS, endMS] window is written.
    @discardableResult
    func exportModelAsFSEQ(rowIndex: Int, path: String,
                           startMS: Int? = nil, endMS: Int? = nil) -> Bool {
        return document.exportModelAsFSEQ(
            atRow: Int32(rowIndex),
            toPath: path,
            startMS: Int32(startMS ?? -1),
            endMS: Int32(endMS ?? -1))
    }

    /// Export the model or group at `rowIndex` as a full `.fseq` sparse to
    /// just its channels. Window semantics match `exportModelAsFSEQ`.
    @discardableResult
    func exportModelAsSparseFSEQ(rowIndex: Int, path: String,
                                 startMS: Int? = nil, endMS: Int? = nil) -> Bool {
        return document.exportModelAsSparseFSEQ(
            atRow: Int32(rowIndex),
            toPath: path,
            startMS: Int32(startMS ?? -1),
            endMS: Int32(endMS ?? -1))
    }

    /// Export the model at `rowIndex` as a video file. The codec is chosen by
    /// the flags (see `XLSequenceDocument.exportModelAsVideo`): plain compressed
    /// H.264 .mp4, `highQuality` HEVC .mp4, `forceProRes` ProRes 4444 .mov, or
    /// (all false, .mov) lossless RGB. `startMS`/`endMS` nil => whole sequence.
    /// The encode runs on a background queue; `completion` arrives on the main
    /// actor (so the UI doesn't hang and AVAssetWriter doesn't invert the main
    /// thread's priority).
    func exportModelAsVideo(rowIndex: Int, path: String,
                            compressed: Bool, highQuality: Bool, forceProRes: Bool,
                            startMS: Int? = nil, endMS: Int? = nil,
                            exportWidth: Int = 0, exportHeight: Int = 0,
                            completion: @escaping @Sendable @MainActor (Bool) -> Void) {
        exportsRunning += 1
        if exportWidth > 0 && exportHeight > 0 {
            document.exportModelAsVideo(
                atRow: Int32(rowIndex),
                toPath: path,
                compressed: compressed,
                highQuality: highQuality,
                forceProRes: forceProRes,
                startMS: Int32(startMS ?? -1),
                endMS: Int32(endMS ?? -1),
                exportWidth: Int32(exportWidth),
                exportHeight: Int32(exportHeight),
                completion: { ok in MainActor.assumeIsolated { self.exportsRunning -= 1; completion(ok) } })
        } else {
            document.exportModelAsVideo(
                atRow: Int32(rowIndex),
                toPath: path,
                compressed: compressed,
                highQuality: highQuality,
                forceProRes: forceProRes,
                startMS: Int32(startMS ?? -1),
                endMS: Int32(endMS ?? -1),
                completion: { ok in MainActor.assumeIsolated { self.exportsRunning -= 1; completion(ok) } })
        }
    }

    /// Export the model at `rowIndex` as an animated GIF (wx-free core encoder,
    /// gif-h). `startMS`/`endMS` nil => whole sequence. The encode runs on a
    /// background queue; `completion` arrives on the main actor.
    func exportModelAsGif(rowIndex: Int, path: String,
                          startMS: Int? = nil, endMS: Int? = nil,
                          completion: @escaping @Sendable @MainActor (Bool) -> Void) {
        exportsRunning += 1
        document.exportModelAsGIF(
            atRow: Int32(rowIndex),
            toPath: path,
            startMS: Int32(startMS ?? -1),
            endMS: Int32(endMS ?? -1),
            completion: { ok in MainActor.assumeIsolated { self.exportsRunning -= 1; completion(ok) } })
    }

    /// Layout preview canvas size (rgbeffects previewWidth × previewHeight) —
    /// the "Match preview" option for house-preview video export.
    func layoutPreviewSize() -> (width: Int, height: Int) {
        return (Int(document.layoutPreviewWidth()), Int(document.layoutPreviewHeight()))
    }

    /// Export the house preview to `path` (.mp4) at `width`×`height`, rendered
    /// offscreen at that exact size. The encode runs on a background queue;
    /// `progress` (0..1) and `completion` arrive on the main actor.
    func exportHousePreview(path: String, width: Int, height: Int, highQuality: Bool,
                            progress: @escaping (Double) -> Void,
                            completion: @escaping @Sendable @MainActor (Bool) -> Void) {
        exportsRunning += 1
        document.exportHousePreviewVideo(toPath: path,
                                         width: Int32(width), height: Int32(height),
                                         highQuality: highQuality,
                                         startMS: -1, endMS: -1,
                                         progress: progress,
                                         completion: { ok in MainActor.assumeIsolated { self.exportsRunning -= 1; completion(ok) } })
    }

    /// B76: convert a fixed-interval timing track to variable
    /// (user-editable). Existing marks are kept in place; only the
    /// fixed-period flag is cleared. Not undo-able for first cut.
    @discardableResult
    func makeTimingTrackVariable(rowIndex: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        if !performCoreUndoableEdit("Make Timing Track Variable", {
            document.makeTimingTrackVariable(atRow: Int32(rowIndex))
        }) {
            return false
        }
        reloadRows()
        return true
    }

    /// Rename a timing track (effects that name it follow). One undo
    /// step. NO when the name is taken or the row isn't a timing track.
    @discardableResult
    func renameTimingTrack(rowIndex: Int, to name: String) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        let ok = performCoreUndoableEdit("Rename Timing Track") {
            document.renameTimingTrack(at: Int32(rowIndex), newName: name)
        }
        if ok { reloadRows() }
        return ok
    }

    /// Delete a timing track with its marks. One undo step.
    @discardableResult
    func deleteTimingTrack(rowIndex: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        let ok = performCoreUndoableEdit("Delete Timing Track") {
            document.deleteTimingTrack(at: Int32(rowIndex))
        }
        if ok { reloadRows() }
        return ok
    }

    func timingTrackIsFixed(rowIndex: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        return document.timingTrackIsFixed(atRow: Int32(rowIndex))
    }

    /// B84: break every phrase mark on the given timing row into
    /// per-word sub-marks on layer 1. The timing element's existing
    /// word + phoneme layers are discarded first (matches desktop).
    /// Not currently undo-able: the op mutates layer structure and
    /// our undo plumbing only registers per-mark adds/deletes —
    /// adding layer-level undo is follow-up work.
    @discardableResult
    func breakdownPhrases(rowIndex: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        guard rows[rowIndex].timing != nil else { return false }
        if !document.breakdownPhrases(atRow: Int32(rowIndex)) { return false }
        reloadRows()
        return true
    }

    /// B85: break every word mark on layer 1 of the target timing
    /// element into per-phoneme sub-marks on layer 2. Uses the
    /// bundled `PhonemeDictionary` via the iPadRenderContext. Gated
    /// by `canBreakdownWords` (requires a Words layer). Not
    /// undo-able for first cut (mutates layer structure).
    @discardableResult
    func breakdownWords(rowIndex: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        guard rows[rowIndex].timing != nil else { return false }
        if !document.breakdownWords(atRow: Int32(rowIndex)) { return false }
        reloadRows()
        registerCoreUndo("Breakdown Words")
        return true
    }

    /// True iff the given timing row is layer 0 of an element with
    /// at least a Words layer (i.e. BreakdownPhrases already ran).
    func canBreakdownWords(rowIndex: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        let row = rows[rowIndex]
        guard row.timing != nil, row.layerIndex == 0 else { return false }
        return Int(document.rowLayerCount(at: Int32(rowIndex))) >= 2
    }

    /// Returns true if the given timing row is the phrase layer
    /// (layer 0) of an element that has at least one mark with a
    /// non-empty label — gate for the "Breakdown Phrases" menu.
    func canBreakdownPhrases(rowIndex: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        let row = rows[rowIndex]
        guard row.timing != nil, row.layerIndex == 0 else { return false }
        return row.effects.contains(where: { !$0.name.isEmpty })
    }

    /// AUTO-3: gates the timing-row "Speech to Lyrics…" menu entry — a timing
    /// row exists, audio is loaded, and a Speech-to-Text AI service is
    /// configured. Mirrors AddTimingTrackSheet's canOfferAILyrics guard.
    func canSpeechToLyrics(rowIndex: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        let row = rows[rowIndex]
        guard row.timing != nil, row.layerIndex == 0 else { return false }
        let audioPath = document.sequenceAudioFilePath() ?? ""
        guard !audioPath.isEmpty else { return false }
        return XLAIServices.shared().hasEnabledService(forCapability: XLAICapabilitySpeech2Text)
    }

    /// B84 (per-mark): break a single phrase mark into per-word
    /// sub-marks, leaving sibling phrases on the row alone. Gated by
    /// `canBreakdownPhrase(rowIndex:markIndex:)`.
    @discardableResult
    func breakdownPhrase(rowIndex: Int, markIndex: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        guard rows[rowIndex].timing != nil else { return false }
        if !document.breakdownPhrase(atRow: Int32(rowIndex),
                                       atIndex: Int32(markIndex)) { return false }
        reloadRows()
        registerCoreUndo("Breakdown Phrase")
        return true
    }

    /// Break a single word mark into phonemes (desktop's per-mark
    /// "Breakdown Word"). Only the phonemes under that word are
    /// replaced, so the rest of the track keeps its breakdown.
    @discardableResult
    func breakdownWord(rowIndex: Int, markIndex: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        guard rows[rowIndex].timing != nil else { return false }
        if !document.breakdownWord(atRow: Int32(rowIndex),
                                    atIndex: Int32(markIndex)) { return false }
        reloadRows()
        registerCoreUndo("Breakdown Word")
        return true
    }

    /// True iff the mark is on the Words layer (layer 1) and carries a
    /// label — gates the per-mark "Breakdown This Word" entry.
    func canBreakdownWord(rowIndex: Int, markIndex: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        let row = rows[rowIndex]
        guard row.timing != nil, row.layerIndex == 1 else { return false }
        guard markIndex >= 0, markIndex < row.effects.count else { return false }
        return !row.effects[markIndex].name.isEmpty
    }

    /// Indexes of the currently-selected marks on `rowIndex`, in the
    /// row's own ordering. Timing marks are ordinary effects, so the
    /// grid's effect selection is what "selected marks" means here.
    private func selectedMarkIndexes(rowIndex: Int) -> [Int] {
        selectedEffects
            .filter { $0.rowIndex == rowIndex }
            .map { $0.effectIndex }
            .sorted()
    }

    /// Desktop's "Breakdown Selected Phrases" / "Breakdown Selected
    /// Words". Returns the number broken down; 0 means nothing was
    /// eligible (or every candidate had a locked phoneme under it).
    @discardableResult
    func breakdownSelectedPhrases(rowIndex: Int) -> Int {
        let idxs = selectedMarkIndexes(rowIndex: rowIndex)
        guard !idxs.isEmpty else { return 0 }
        let n = Int(document.breakdownPhrases(atRow: Int32(rowIndex),
                                               atIndexes: idxs.map { NSNumber(value: $0) }))
        if n > 0 {
            reloadRows()
            registerCoreUndo("Breakdown Selected Phrases")
        }
        return n
    }

    @discardableResult
    func breakdownSelectedWords(rowIndex: Int) -> Int {
        let idxs = selectedMarkIndexes(rowIndex: rowIndex)
        guard !idxs.isEmpty else { return 0 }
        let n = Int(document.breakdownWords(atRow: Int32(rowIndex),
                                             atIndexes: idxs.map { NSNumber(value: $0) }))
        if n > 0 {
            reloadRows()
            registerCoreUndo("Breakdown Selected Words")
        }
        return n
    }

    /// More than one mark selected on this row — gates the
    /// selection-scoped breakdown entries, which are otherwise just a
    /// slower way to do the single-mark ones.
    func canBreakdownSelection(rowIndex: Int, layerIndex: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        let row = rows[rowIndex]
        guard row.timing != nil, row.layerIndex == layerIndex else { return false }
        return selectedMarkIndexes(rowIndex: rowIndex).count > 1
    }

    /// True iff the mark is on the phrase layer and has a non-empty
    /// label — gates the per-mark "Breakdown This Phrase" menu entry.
    func canBreakdownPhrase(rowIndex: Int, markIndex: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        let row = rows[rowIndex]
        guard row.timing != nil, row.layerIndex == 0 else { return false }
        guard markIndex >= 0, markIndex < row.effects.count else { return false }
        return !row.effects[markIndex].name.isEmpty
    }

    // MARK: - Find / Replace (B97)

    /// Recompute `findResults` against `findText` — searches every
    /// timing-row mark's `name`. Mirrors desktop's intentional
    /// timing-tracks-only restriction (`EffectsGrid::Find`).
    /// Resets `currentFindIndex` so the next `findNext()` selects
    /// the first match.
    func runFind() {
        guard !findText.isEmpty else {
            findResults = []
            currentFindIndex = -1
            return
        }
        let needle = findCaseSensitive ? findText : findText.lowercased()
        var matches: [FindMatch] = []
        for (rowIdx, row) in rows.enumerated() {
            guard row.timing != nil else { continue }
            for (mIdx, eff) in row.effects.enumerated() {
                if eff.name.isEmpty { continue }
                let hay = findCaseSensitive ? eff.name : eff.name.lowercased()
                if hay.contains(needle) {
                    matches.append(FindMatch(rowIndex: rowIdx, markIndex: mIdx))
                }
            }
        }
        findResults = matches
        currentFindIndex = -1
    }

    /// Advance `currentFindIndex` and select + seek to that match.
    /// No-op when there are no results. Wraps at the end.
    @discardableResult
    func findNext() -> Bool {
        guard !findResults.isEmpty else { return false }
        currentFindIndex = (currentFindIndex + 1) % findResults.count
        focusFindMatch()
        return true
    }

    @discardableResult
    func findPrevious() -> Bool {
        guard !findResults.isEmpty else { return false }
        currentFindIndex = (currentFindIndex - 1 + findResults.count) % findResults.count
        focusFindMatch()
        return true
    }

    /// Replace every current match's label with `replacement`. Returns
    /// the count actually changed. Bridge calls re-walk the timing
    /// element after each, so we re-run the search at the end to
    /// drain stale entries (e.g. when the replacement no longer
    /// matches `findText`).
    @discardableResult
    func replaceAllFindMatches(with replacement: String) -> Int {
        guard !findResults.isEmpty else { return 0 }
        var n = 0
        for match in findResults {
            if document.setTimingMarkLabel(atRow: Int32(match.rowIndex),
                                            at: Int32(match.markIndex),
                                            label: replacement) {
                n += 1
            }
        }
        if n > 0 {
            reloadRows()
            // Re-run the search since renamed marks may no longer match.
            runFind()
        }
        return n
    }

    /// Replace just the currently-focused match. Advances to the
    /// next match after the replace so the panel feels live.
    @discardableResult
    func replaceCurrentFindMatch(with replacement: String) -> Bool {
        guard currentFindIndex >= 0, currentFindIndex < findResults.count else { return false }
        let match = findResults[currentFindIndex]
        let ok = document.setTimingMarkLabel(atRow: Int32(match.rowIndex),
                                              at: Int32(match.markIndex),
                                              label: replacement)
        if ok {
            reloadRows()
            // Re-run the search and try to advance to the same
            // ordinal position — feels closer to the user's intent
            // than always jumping to result 0.
            let priorIndex = currentFindIndex
            runFind()
            if !findResults.isEmpty {
                currentFindIndex = min(priorIndex, findResults.count - 1) - 1
                findNext()
            }
        }
        return ok
    }

    private func focusFindMatch() {
        guard currentFindIndex >= 0, currentFindIndex < findResults.count else { return }
        let m = findResults[currentFindIndex]
        guard m.rowIndex < rows.count, m.markIndex < rows[m.rowIndex].effects.count else { return }
        let mark = rows[m.rowIndex].effects[m.markIndex]
        let centreMS = (mark.startTimeMS + mark.endTimeMS) / 2
        seekTo(ms: centreMS)
        // Selecting the timing mark is a no-op for selection state
        // (timing marks aren't EffectSelections), so just centre on
        // the mark; row scroll is handled by the seek + follow-
        // playhead path if enabled.
    }

    /// Returns true if the mark at the given index on the given row
    /// strictly contains `playPositionMS` — used to gate the split
    /// menu entry.
    func canSplitMarkAtPlayMarker(rowIndex: Int, markIndex: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        let row = rows[rowIndex]
        guard row.timing != nil,
              markIndex >= 0, markIndex < row.effects.count else { return false }
        let m = row.effects[markIndex]
        return playPositionMS > m.startTimeMS && playPositionMS < m.endTimeMS
    }

    /// Returns true if the mark has a right-neighbor on the same row
    /// — used to gate the merge menu entry.
    func canMergeMarkWithNext(rowIndex: Int, markIndex: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        let row = rows[rowIndex]
        guard row.timing != nil,
              markIndex >= 0, markIndex + 1 < row.effects.count else { return false }
        return true
    }

    /// B68: move / resize a timing mark. Routes through the same
    /// `moveEffect` bridge call used for ordinary effects (marks are
    /// Effects on a timing layer), which already validates overlap.
    @discardableResult
    func moveTimingMark(rowIndex: Int, markIndex: Int,
                         newStartMS: Int, newEndMS: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        let row = rows[rowIndex]
        guard row.timing != nil,
              markIndex >= 0, markIndex < row.effects.count else { return false }
        let prev = row.effects[markIndex]
        if prev.startTimeMS == newStartMS && prev.endTimeMS == newEndMS { return true }
        moveEffect(rowIndex: rowIndex, effectIndex: markIndex,
                    newStartMS: newStartMS, newEndMS: newEndMS)
        undoManager.setActionName("Move Timing Mark")
        return true
    }

    /// B91: halve every mark on a timing row — each mark becomes
    /// two by inserting a midpoint split. Walks the marks from
    /// last to first so each split doesn't shift the indices of
    /// the ones we haven't processed yet. Marks with < 2 ms span
    /// are skipped since splitTimingMark requires atMS strictly
    /// between start and end. Registers one undo step for the
    /// whole operation.
    @discardableResult
    func halveTimingMarks(rowIndex: Int) -> Int {
        guard rowIndex >= 0, rowIndex < rows.count else { return 0 }
        let row = rows[rowIndex]
        guard row.timing != nil else { return 0 }
        let count = row.effects.count
        guard count > 0 else { return 0 }
        undoManager.beginUndoGrouping()
        var split = 0
        for i in stride(from: count - 1, through: 0, by: -1) {
            let m = row.effects[i]
            let mid = (m.startTimeMS + m.endTimeMS) / 2
            guard mid > m.startTimeMS && mid < m.endTimeMS else { continue }
            if splitTimingMark(rowIndex: rowIndex, markIndex: i, atMS: mid) {
                split += 1
            }
        }
        undoManager.endUndoGrouping()
        undoManager.setActionName("Halve Timing Marks")
        return split
    }

    /// TIM-5 — divide every mark on a timing row into `divisor` equal pieces by
    /// inserting `divisor - 1` evenly-spaced splits. Generalizes
    /// `halveTimingMarks` (divisor 2). Walks marks in reverse so earlier index
    /// positions stay valid; marks too short to split that finely are skipped.
    /// One undo step for the whole operation.
    @discardableResult
    func divideTimingMarks(byN divisor: Int, rowIndex: Int) -> Int {
        guard divisor > 1 else { return 0 }
        guard rowIndex >= 0, rowIndex < rows.count else { return 0 }
        let row = rows[rowIndex]
        guard row.timing != nil else { return 0 }
        let count = row.effects.count
        guard count > 0 else { return 0 }
        undoManager.beginUndoGrouping()
        var split = 0
        for i in stride(from: count - 1, through: 0, by: -1) {
            let m = row.effects[i]
            let span = m.endTimeMS - m.startTimeMS
            // Need at least 1 ms per resulting piece for the splits to land
            // strictly between the mark's start and end.
            guard span >= divisor else { continue }
            let step = span / divisor
            // Insert from the last interior boundary backwards so the running
            // mark index `i` keeps referring to the head piece each time.
            for j in stride(from: divisor - 1, through: 1, by: -1) {
                let atMS = m.startTimeMS + step * j
                if atMS > m.startTimeMS && atMS < m.endTimeMS {
                    if splitTimingMark(rowIndex: rowIndex, markIndex: i, atMS: atMS) {
                        split += 1
                    }
                }
            }
        }
        undoManager.endUndoGrouping()
        undoManager.setActionName("Divide Timing Marks")
        return split
    }

    /// B90: toggle the `-shimmer` suffix on a timing mark's label.
    /// Convenience op — adds the suffix if missing, strips it if
    /// present. Passes through `renameTimingMark` so undo reuses
    /// the same inverse. Returns the new label (nil on failure).
    @discardableResult
    func toggleShimmerSuffixOnMark(rowIndex: Int, markIndex: Int) -> String? {
        guard rowIndex >= 0, rowIndex < rows.count else { return nil }
        let row = rows[rowIndex]
        guard row.timing != nil,
              markIndex >= 0, markIndex < row.effects.count else { return nil }
        let current = row.effects[markIndex].name
        let newLabel: String
        if current.hasSuffix("-shimmer") {
            newLabel = String(current.dropLast("-shimmer".count))
        } else {
            newLabel = current + "-shimmer"
        }
        return renameTimingMark(rowIndex: rowIndex, markIndex: markIndex,
                                 label: newLabel) ? newLabel : nil
    }

    /// B70: set a timing mark's label. Empty string clears it.
    /// Undo-able.
    @discardableResult
    func renameTimingMark(rowIndex: Int, markIndex: Int, label: String) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        let row = rows[rowIndex]
        guard row.timing != nil,
              markIndex >= 0, markIndex < row.effects.count else { return false }
        let origLabel = row.effects[markIndex].name
        if origLabel == label { return true }
        if !document.setTimingMarkLabel(atRow: Int32(rowIndex),
                                         at: Int32(markIndex),
                                         label: label) {
            return false
        }
        reloadRows()
        undoManager.registerUndo(withTarget: self) { vm in
            vm.renameTimingMark(rowIndex: rowIndex, markIndex: markIndex, label: origLabel)
        }
        undoManager.setActionName("Rename Timing Mark")
        return true
    }

    /// B69: delete a timing mark. Registers an inverse add so ⌘Z
    /// brings it back with the same start/end/label.
    @discardableResult
    func deleteTimingMark(rowIndex: Int, markIndex: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        let row = rows[rowIndex]
        guard row.timing != nil,
              markIndex >= 0, markIndex < row.effects.count else { return false }
        let e = row.effects[markIndex]
        let origStart = e.startTimeMS
        let origEnd = e.endTimeMS
        let origLabel = e.name
        if !document.deleteTimingMark(atRow: Int32(rowIndex), at: Int32(markIndex)) {
            return false
        }
        reloadRows()
        undoManager.registerUndo(withTarget: self) { vm in
            vm.addTimingMark(rowIndex: rowIndex,
                              startMS: origStart, endMS: origEnd,
                              label: origLabel)
        }
        undoManager.setActionName("Delete Timing Mark")
        return true
    }

    // MARK: - Select in row / column (B2)

    /// Select every effect on the given row. Entry point from
    /// `ModelRowHeader`'s long-press menu. No-op for rows with no
    /// effects. If the row is a timing row (mark-only), does nothing
    /// since timing-mark editing is deferred (B67-B72).
    func selectAllEffectsInRow(rowIndex: Int) {
        guard rowIndex >= 0, rowIndex < rows.count else { return }
        let row = rows[rowIndex]
        if row.timing != nil { return }
        let hits: Set<EffectSelection> = Set(
            row.effects.enumerated().map { (i, e) in
                EffectSelection(rowIndex: rowIndex, effectIndex: i,
                                 name: e.name,
                                 startTimeMS: e.startTimeMS,
                                 endTimeMS: e.endTimeMS)
            }
        )
        setMultiSelection(hits)
    }

    /// B52: select every effect on the given model row plus every
    /// row below it that belongs to the same model — sub-layers,
    /// submodels, strands, nodes. Walks back from `rowIndex` to
    /// find the model's top row (first row with `nestDepth == 0
    /// && layerIndex == 0 && !isSubmodel`), then forward until the
    /// next such row (or end of list), collecting effects on every
    /// non-timing row along the way.
    func selectAllEffectsInModel(rowIndex: Int) {
        guard rowIndex >= 0, rowIndex < rows.count else { return }
        // Walk back to find the top model row.
        var top = rowIndex
        while top > 0 {
            let r = rows[top]
            if r.timing == nil, r.nestDepth == 0, r.layerIndex == 0,
               !r.isSubmodel {
                break
            }
            top -= 1
        }
        // If the loop bailed at 0 but that row isn't a top model row,
        // nothing to do.
        let startRow = rows[top]
        if startRow.timing != nil || startRow.nestDepth != 0
            || startRow.layerIndex != 0 || startRow.isSubmodel {
            return
        }
        // Walk forward including every related row.
        var hits: Set<EffectSelection> = []
        var i = top
        while i < rows.count {
            let r = rows[i]
            // Stop at the next top model row (but include the start).
            if i > top, r.timing == nil, r.nestDepth == 0,
               r.layerIndex == 0, !r.isSubmodel {
                break
            }
            if r.timing != nil { i += 1; continue }
            for (eIdx, e) in r.effects.enumerated() {
                hits.insert(.init(rowIndex: i, effectIndex: eIdx,
                                   name: e.name,
                                   startTimeMS: e.startTimeMS,
                                   endTimeMS: e.endTimeMS))
            }
            i += 1
        }
        setMultiSelection(hits)
    }

    /// Select every effect across every non-timing row whose time
    /// range overlaps `[spanStartMS, spanEndMS]`. Entry point from
    /// the single-effect context menu ("Select All in Column") where
    /// the clicked effect's own range defines the column extent.
    func selectAllEffectsInColumn(spanStartMS: Int, spanEndMS: Int) {
        var hits: Set<EffectSelection> = []
        for (rIdx, row) in rows.enumerated() {
            if row.timing != nil { continue }
            for (eIdx, e) in row.effects.enumerated() {
                if e.endTimeMS < spanStartMS { continue }
                if e.startTimeMS > spanEndMS { break }
                hits.insert(.init(rowIndex: rIdx, effectIndex: eIdx,
                                   name: e.name,
                                   startTimeMS: e.startTimeMS,
                                   endTimeMS: e.endTimeMS))
            }
        }
        setMultiSelection(hits)
    }

    /// SEQ-3: select every effect on every non-timing (model/strand/
    /// submodel/node) row across the whole sequence. Timing-track marks
    /// are not effects and are excluded, so this is also the practical
    /// "Select All (no timing)". Bound to ⌘A in the Edit menu.
    func selectAllEffects() {
        var hits: Set<EffectSelection> = []
        for (rIdx, row) in rows.enumerated() {
            if row.timing != nil { continue }
            for (eIdx, e) in row.effects.enumerated() {
                hits.insert(.init(rowIndex: rIdx, effectIndex: eIdx,
                                   name: e.name,
                                   startTimeMS: e.startTimeMS,
                                   endTimeMS: e.endTimeMS))
            }
        }
        setMultiSelection(hits)
    }

    /// True when any non-timing row has at least one effect to select.
    var hasAnyEffectToSelect: Bool {
        rows.contains { $0.timing == nil && !$0.effects.isEmpty }
    }

    // MARK: - Color Replace (SEQ-2)

    /// The current effect selection as (row, effectIndex) pairs — the
    /// multi-select set, or the single selected effect when no multi
    /// selection is active. Empty when nothing is selected.
    private func currentSelectionPairs() -> [(row: Int, idx: Int)] {
        if !selectedEffects.isEmpty {
            return selectedEffects.map { ($0.rowIndex, $0.effectIndex) }
        }
        if let s = selectedEffect { return [(s.rowIndex, s.effectIndex)] }
        return []
    }

    /// True when at least one effect is selected (drives the Color
    /// Replace "selected only" toggle availability).
    var hasEffectSelection: Bool { !currentSelectionPairs().isEmpty }

    /// Distinct colours currently used, for the Color Replace "from"
    /// picker. `selectedOnly` scopes to the current selection via the
    /// bridge's sync-on-demand path.
    func usedColours(selectedOnly: Bool = false) -> [String] {
        guard selectedOnly else { return document.usedColours(selectedOnly: false) }
        let pairs = currentSelectionPairs()
        guard !pairs.isEmpty else { return [] }
        return document.usedColours(atRows: pairs.map { NSNumber(value: $0.row) },
                                    effectIndices: pairs.map { NSNumber(value: $0.idx) })
    }

    /// SEQ-2: replace `from` colour with `to`. `selectedOnly` scopes to
    /// the current selection via the bridge's sync-on-demand path (the
    /// iPad keeps selection in Swift, mirrored into the core flags only
    /// for the op, then cleared). The core `ReplaceColours` records one
    /// core undo step, which Cmd-Z undoes. Returns the number of effects
    /// changed.
    @discardableResult
    func replaceColour(from: String, to: String, selectedOnly: Bool = false) -> Int {
        guard !from.isEmpty, !to.isEmpty else { return 0 }
        let pairs = currentSelectionPairs()
        if selectedOnly && pairs.isEmpty { return 0 }
        let count = performCoreUndoableEdit("Replace Color") { () -> Int in
            if selectedOnly {
                return Int(document.replaceColour(from: from, to: to,
                                                  atRows: pairs.map { NSNumber(value: $0.row) },
                                                  effectIndices: pairs.map { NSNumber(value: $0.idx) }))
            }
            return Int(document.replaceColour(from: from, to: to, selectedOnly: false))
        }
        guard count > 0 else { return 0 }
        reloadRows()
        return count
    }

    // MARK: - Shift Effects (time-offset bulk move)

    /// Scope for the Shift Effects op, mirroring desktop's three
    /// `Menu3` items.
    enum ShiftScope {
        case allEffects          // Shift Effects (effects only)
        case allEffectsAndTiming // Shift Effects And Timing
        case selectedOnly        // Shift Selected Effects
    }

    /// True when at least one effect is selected — gates the
    /// "Selected Effects Only" scope.
    var canShiftSelectedEffects: Bool { hasEffectSelection }

    /// Bulk time-offset every effect (and optionally timing marks, or
    /// only the selection) by `ms`, mirroring desktop's Shift Effects /
    /// Shift Effects And Timing / Shift Selected Effects. The bridge
    /// rounds `ms` to the frame interval and applies the same 0-boundary
    /// clamp as desktop (truncate / delete). The shift is one core undo
    /// step, unwound on `Cmd+Z`. Triggers a full re-render since the
    /// whole sequence can move.
    func shiftEffects(byMS ms: Int, scope: ShiftScope) {
        guard isSequenceLoaded else { return }
        let token: Int
        switch scope {
        case .allEffects:
            token = document.shiftAllEffects(byMS: Int32(ms), includeTiming: false)
        case .allEffectsAndTiming:
            token = document.shiftAllEffects(byMS: Int32(ms), includeTiming: true)
        case .selectedOnly:
            let pairs = currentSelectionPairs()
            guard !pairs.isEmpty else { return }
            token = document.shiftSelectedEffects(
                byMS: Int32(ms),
                atRows: pairs.map { NSNumber(value: $0.row) },
                effectIndices: pairs.map { NSNumber(value: $0.idx) })
        }
        guard token > 0 else { return }
        selectedEffects.removeAll()
        selectedEffect = nil
        reloadRows()
        registerShiftUndo(actionName: shiftActionName(scope))
        startBackgroundRender()
    }

    private func shiftActionName(_ scope: ShiftScope) -> String {
        switch scope {
        case .allEffects:          return "Shift Effects"
        case .allEffectsAndTiming: return "Shift Effects And Timing"
        case .selectedOnly:        return "Shift Selected Effects"
        }
    }

    /// Register undo for a shift. The bridge records the shift as one
    /// core undo step; undo unwinds it and redo re-applies it.
    private func registerShiftUndo(actionName: String) {
        undoManager.registerUndo(withTarget: self) { vm in
            guard vm.document.undoLastCoreStep() else { return }
            vm.selectedEffects.removeAll()
            vm.selectedEffect = nil
            vm.reloadRows()
            vm.startBackgroundRender()
            vm.undoManager.registerUndo(withTarget: vm) { vm in
                guard vm.document.redoLastCoreStep() else { return }
                vm.selectedEffects.removeAll()
                vm.selectedEffect = nil
                vm.reloadRows()
                vm.startBackgroundRender()
                vm.registerShiftUndo(actionName: actionName)
            }
            vm.undoManager.setActionName(actionName)
        }
        undoManager.setActionName(actionName)
    }

    // MARK: - Split (B12)

    /// Returns true if the single selected effect spans the current
    /// `playPositionMS` (exclusive of the boundaries). Drives the
    /// enabled state of the "Split at Play Marker" context-menu item.
    var canSplitSelectedAtPlayMarker: Bool {
        guard let sel = selectedEffect else { return false }
        let m = playPositionMS
        return m > sel.startTimeMS && m < sel.endTimeMS
    }

    /// Split the single-selected effect at `playPositionMS`. The left
    /// half gets the original effect's settings + palette, range
    /// `[origStart, marker]`. The right half gets the same
    /// settings+palette, range `[marker, origEnd]`. Registers one
    /// undo group so ⌘Z reverses both halves.
    func splitSelectedEffectAtPlayMarker() {
        guard let sel = selectedEffect else { return }
        let marker = playPositionMS
        guard marker > sel.startTimeMS, marker < sel.endTimeMS else { return }
        let rowIndex = sel.rowIndex
        let effectIndex = sel.effectIndex
        let name = document.effectName(forRow: Int32(rowIndex), at: Int32(effectIndex))
        let settings = document.effectSettingsString(forRow: Int32(rowIndex), at: Int32(effectIndex))
        let palette = document.effectPaletteString(forRow: Int32(rowIndex), at: Int32(effectIndex))
        let origStart = sel.startTimeMS
        let origEnd = sel.endTimeMS
        undoManager.beginUndoGrouping()
        // Delete original, then add two halves. deleteEffect registers
        // its own undo (recreate original); addEffectWithSettings
        // registers its own (delete new). The group rolls them up.
        deleteEffect(rowIndex: rowIndex, effectIndex: effectIndex)
        let leftIdx = addEffectWithSettings(rowIndex: rowIndex, name: name,
                                              settings: settings, palette: palette,
                                              startMS: origStart, endMS: marker)
        _ = addEffectWithSettings(rowIndex: rowIndex, name: name,
                                    settings: settings, palette: palette,
                                    startMS: marker, endMS: origEnd)
        undoManager.endUndoGrouping()
        undoManager.setActionName("Split Effect")
        // Auto-select the left half — saves a tap for the common
        // "split then edit the first segment" flow. User can Tab /
        // right-arrow to the right half if needed.
        if leftIdx >= 0 {
            selectEffect(rowIndex: rowIndex, effectIndex: leftIdx)
        }
    }

    // MARK: - Align (B8)

    enum AlignMode {
        case startTimes       // all starts → anchor's start (ends stay, widen/narrow)
        case endTimes         // all ends   → anchor's end (starts stay, widen/narrow)
        case bothTimes        // all starts + ends → anchor's range
        case centerPoints     // all midpoints → anchor's midpoint
        case matchDuration    // each effect keeps its start, end = start + anchor.duration
        case startTimesShift  // B9: slide so start matches anchor.start, duration preserved
        case endTimesShift    // B9: slide so end matches anchor.end, duration preserved
    }

    /// Align every effect in `selectedEffects` to the anchor according
    /// to `mode`. Anchor selection rule:
    ///  - start/both/match/centers  → earliest-starting selected effect
    ///  - end                       → latest-ending selected effect
    ///
    /// Same-row aligns that would collide on an overlap are rejected
    /// by the bridge's validation per-effect (moves partially); users
    /// multi-selecting across rows is the common case and works
    /// straight through. Implemented as one undo group so a single
    /// `Cmd+Z` reverses the whole alignment.
    func alignSelectedEffects(_ mode: AlignMode) {
        guard selectedEffects.count >= 2 else { return }
        let anchor: EffectSelection
        switch mode {
        case .startTimes, .startTimesShift, .bothTimes, .matchDuration, .centerPoints:
            anchor = selectedEffects.min(by: { $0.startTimeMS < $1.startTimeMS })!
        case .endTimes, .endTimesShift:
            anchor = selectedEffects.max(by: { $0.endTimeMS < $1.endTimeMS })!
        }

        // Snapshot every target move up-front (rowIndex, origStartMS,
        // new start/end). `origStartMS` is used to re-find the effect
        // on each row after earlier moves in the iteration may have
        // shifted indices.
        struct AlignMove {
            let rowIndex: Int
            let origStartMS: Int
            let newStartMS: Int
            let newEndMS: Int
        }
        var moves: [AlignMove] = []
        let anchorDuration = anchor.endTimeMS - anchor.startTimeMS
        let anchorCenter = anchor.startTimeMS + anchorDuration / 2
        for sel in selectedEffects {
            if sel == anchor { continue }  // anchor stays put
            let dur = sel.endTimeMS - sel.startTimeMS
            let newStart: Int
            let newEnd: Int
            switch mode {
            case .startTimes:
                newStart = anchor.startTimeMS
                // Keep original end unless it would invert.
                newEnd = max(sel.endTimeMS, newStart + 1)
            case .endTimes:
                newEnd = anchor.endTimeMS
                newStart = min(sel.startTimeMS, newEnd - 1)
            case .bothTimes:
                newStart = anchor.startTimeMS
                newEnd = anchor.endTimeMS
            case .centerPoints:
                let selCenter = sel.startTimeMS + dur / 2
                let delta = anchorCenter - selCenter
                newStart = max(0, sel.startTimeMS + delta)
                newEnd = newStart + dur
            case .matchDuration:
                newStart = sel.startTimeMS
                newEnd = newStart + anchorDuration
            case .startTimesShift:
                // Slide, don't stretch. Duration preserved.
                newStart = anchor.startTimeMS
                newEnd = newStart + dur
            case .endTimesShift:
                newEnd = anchor.endTimeMS
                newStart = newEnd - dur
            }
            moves.append(AlignMove(rowIndex: sel.rowIndex,
                                    origStartMS: sel.startTimeMS,
                                    newStartMS: max(0, newStart),
                                    newEndMS: max(1, newEnd)))
        }
        if moves.isEmpty { return }

        undoManager.beginUndoGrouping()
        for m in moves {
            // Re-find the effect by its original startMS — earlier
            // moves in this loop may have shifted effectIndex on the
            // same row. Skips if the effect can't be found (would
            // only happen if a prior move collided and triggered
            // some external refresh).
            guard m.rowIndex >= 0, m.rowIndex < rows.count else { continue }
            let row = rows[m.rowIndex]
            guard let eIdx = row.effects.firstIndex(where: {
                $0.startTimeMS == m.origStartMS
            }) else { continue }
            moveEffect(rowIndex: m.rowIndex, effectIndex: eIdx,
                       newStartMS: m.newStartMS, newEndMS: m.newEndMS)
        }
        undoManager.endUndoGrouping()
        let action: String
        switch mode {
        case .startTimes:      action = "Align Start Times"
        case .endTimes:        action = "Align End Times"
        case .bothTimes:       action = "Align Both Times"
        case .centerPoints:    action = "Align Centers"
        case .matchDuration:   action = "Match Duration"
        case .startTimesShift: action = "Shift-Align Start"
        case .endTimesShift:   action = "Shift-Align End"
        }
        undoManager.setActionName(action)
    }

    /// B4: stretch the selected effect's end edge by `deltaMS`
    /// (positive extends right, negative shrinks). Clamped against
    /// the next effect on the same row and against `startMS + 1`
    /// as a minimum-duration floor. Routes through the existing
    /// `moveEffect` pipeline so undo works.
    func stretchSelectedEffectEnd(by deltaMS: Int) {
        guard let sel = selectedEffect else { return }
        guard sel.rowIndex < rows.count,
              sel.effectIndex < rows[sel.rowIndex].effects.count else { return }
        let row = rows[sel.rowIndex]
        var maxEnd = Int.max
        if sel.effectIndex + 1 < row.effects.count {
            maxEnd = row.effects[sel.effectIndex + 1].startTimeMS
        } else {
            maxEnd = sequenceDurationMS
        }
        let newEnd = max(sel.startTimeMS + 1,
                          min(maxEnd, sel.endTimeMS + deltaMS))
        if newEnd == sel.endTimeMS { return }
        moveEffect(rowIndex: sel.rowIndex, effectIndex: sel.effectIndex,
                    newStartMS: sel.startTimeMS, newEndMS: newEnd)
    }

    /// B4: slide the selected effect by `deltaMS` (positive forward,
    /// negative back). Duration preserved. Clamped against both
    /// neighbors on the same row. Routes through `moveEffect`.
    func nudgeSelectedEffect(by deltaMS: Int) {
        guard let sel = selectedEffect else { return }
        guard sel.rowIndex < rows.count,
              sel.effectIndex < rows[sel.rowIndex].effects.count else { return }
        let row = rows[sel.rowIndex]
        let prevEnd = sel.effectIndex > 0
            ? row.effects[sel.effectIndex - 1].endTimeMS : 0
        let nextStart = sel.effectIndex + 1 < row.effects.count
            ? row.effects[sel.effectIndex + 1].startTimeMS : sequenceDurationMS
        let dur = sel.endTimeMS - sel.startTimeMS
        let newStart = max(prevEnd,
                            min(nextStart - dur, sel.startTimeMS + deltaMS))
        if newStart == sel.startTimeMS { return }
        moveEffect(rowIndex: sel.rowIndex, effectIndex: sel.effectIndex,
                    newStartMS: newStart, newEndMS: newStart + dur)
    }

    /// B83: create a new variable timing track whose marks align
    /// with every effect's `[start, end]` on `modelRowIndex`. Walks
    /// every row that belongs to the same element (so sub-layer /
    /// submodel / strand / node effects all contribute) and
    /// de-duplicates identical ranges. Returns the number of marks
    /// added; 0 if the row has no effects or the track couldn't be
    /// created (name collision already uniquified by the bridge).
    @discardableResult
    func createTimingTrackFromEffects(modelRowIndex rowIndex: Int,
                                       trackName name: String) -> Int {
        guard rowIndex >= 0, rowIndex < rows.count else { return 0 }
        let base = (document.rowModelName(at: Int32(rowIndex)) as String?) ?? "Model"
        // Gather every row that forwards to the same element. The
        // bridge's `rowModelName` returns the element name, so rows
        // with a matching name belong to the same element tree.
        var ranges: Set<String> = []
        var pairs: [(start: Int, end: Int)] = []
        for row in rows {
            let rowName = (document.rowModelName(at: Int32(row.id)) as String?) ?? ""
            if rowName != base { continue }
            for (idx, e) in row.effects.enumerated() {
                // An SFX effect gives a mark for each of its cues.
                let cues = document.timingCues(forRow: Int32(row.id), at: Int32(idx)).map { $0.intValue }
                var spans: [(start: Int, end: Int)] = []
                var c = 0
                while c + 1 < cues.count {
                    spans.append((start: cues[c], end: cues[c + 1]))
                    c += 2
                }
                if spans.isEmpty {
                    spans.append((start: e.startTimeMS, end: e.endTimeMS))
                }
                for s in spans {
                    let key = "\(s.start)-\(s.end)"
                    if ranges.insert(key).inserted {
                        pairs.append(s)
                    }
                }
            }
        }
        guard !pairs.isEmpty else { return 0 }
        pairs.sort { $0.start < $1.start }

        let trimmed = name.trimmingCharacters(in: .whitespacesAndNewlines)
        let proposed = trimmed.isEmpty ? "\(base) Timing" : trimmed
        undoManager.beginUndoGrouping()
        if !addTimingTrack(name: proposed) {
            undoManager.endUndoGrouping()
            return 0
        }
        // `addTimingTrack` uniquifies names + reloads rows. Find
        // the track's row index by matching its element name.
        let addedName = addedTimingTrackName(prefix: proposed)
        let timingRowIdx = rows.firstIndex(where: {
            $0.timing?.elementName == addedName
        }) ?? -1
        guard timingRowIdx >= 0 else {
            undoManager.endUndoGrouping()
            return 0
        }
        var added = 0
        for p in pairs {
            if addTimingMark(rowIndex: timingRowIdx,
                              startMS: p.start, endMS: p.end,
                              label: "") {
                added += 1
            }
        }
        undoManager.endUndoGrouping()
        undoManager.setActionName("Create Timing From Effects")
        return added
    }

    /// Find the exact name the bridge settled on after
    /// `addTimingTrack` — `addTimingTrackNamed:` appends a suffix
    /// on name collisions. We scan timing rows for any name
    /// starting with `prefix` (taking the most-recently-added).
    private func addedTimingTrackName(prefix: String) -> String {
        let timingIdx = (document.timingRowIndices() as [NSNumber]).map { $0.intValue }
        var last: String? = nil
        for idx in timingIdx {
            guard idx < rows.count else { continue }
            if let name = rows[idx].timing?.elementName, name.hasPrefix(prefix) {
                last = name
            }
        }
        return last ?? prefix
    }

    /// B18: double-tap on empty area of a model row creates an
    /// effect spanning the gap between the previous and next
    /// neighbour (or an active timing cell if one brackets `atMS`).
    /// Requires an armed palette effect; no-op otherwise.
    func doubleTapCreateInCell(rowIndex: Int, atMS: Int) {
        guard selectedPaletteEffect != nil,
              rowIndex >= 0, rowIndex < rows.count else { return }
        let row = rows[rowIndex]
        guard row.timing == nil else { return }
        // Prefer the active timing cell if one brackets the tap —
        // matches `pasteEffect`'s cell-aware behaviour.
        let startMS: Int
        let endMS: Int
        if let cell = activeTimingCell(forMS: atMS) {
            startMS = cell.startMS
            endMS = min(cell.endMS, sequenceDurationMS)
        } else {
            // Fill the gap between neighbours on the row.
            var prevEnd = 0
            var nextStart = sequenceDurationMS
            for e in row.effects {
                if e.endTimeMS <= atMS { prevEnd = max(prevEnd, e.endTimeMS) }
                if e.startTimeMS > atMS, e.startTimeMS < nextStart {
                    nextStart = e.startTimeMS
                }
            }
            startMS = prevEnd
            endMS = nextStart
        }
        guard endMS > startMS else { return }
        addEffect(rowIndex: rowIndex, startMS: startMS, endMS: endMS)
    }

    /// B13: extend the selected effect's end to butt against the
    /// next effect on the same row (or the sequence end when it's
    /// the last one). Preserves start; grows duration. No-op when
    /// the end is already flush with the neighbour.
    func extendSelectedEffectToNext() {
        guard let sel = selectedEffect,
              sel.rowIndex >= 0, sel.rowIndex < rows.count,
              sel.effectIndex >= 0,
              sel.effectIndex < rows[sel.rowIndex].effects.count else { return }
        let row = rows[sel.rowIndex]
        let nextStart = sel.effectIndex + 1 < row.effects.count
            ? row.effects[sel.effectIndex + 1].startTimeMS
            : sequenceDurationMS
        if nextStart <= sel.endTimeMS { return }
        moveEffect(rowIndex: sel.rowIndex, effectIndex: sel.effectIndex,
                    newStartMS: sel.startTimeMS, newEndMS: nextStart)
    }

    /// B13: extend the selected effect's start back to butt against
    /// the previous effect on the same row (or sequence start).
    /// Preserves end; grows duration.
    func extendSelectedEffectToPrevious() {
        guard let sel = selectedEffect,
              sel.rowIndex >= 0, sel.rowIndex < rows.count,
              sel.effectIndex >= 0,
              sel.effectIndex < rows[sel.rowIndex].effects.count else { return }
        let row = rows[sel.rowIndex]
        let prevEnd = sel.effectIndex > 0
            ? row.effects[sel.effectIndex - 1].endTimeMS
            : 0
        if prevEnd >= sel.startTimeMS { return }
        moveEffect(rowIndex: sel.rowIndex, effectIndex: sel.effectIndex,
                    newStartMS: prevEnd, newEndMS: sel.endTimeMS)
    }

    /// B6: nudge the selected effect's start to the previous or
    /// next active timing-mark position (preserving duration).
    /// `direction` < 0 → previous mark; > 0 → next mark. Snaps to
    /// the effect's current neighbour range so the nudge still
    /// respects butted effects. No-op when there are no active
    /// timing marks or nothing is selected.
    func nudgeSelectedEffectToTimingMark(direction: Int) {
        guard let sel = selectedEffect, direction != 0 else { return }
        let marks = activeTimingMarkTimes().sorted()
        guard !marks.isEmpty else { return }
        let current = sel.startTimeMS
        let target: Int
        if direction < 0 {
            guard let prev = marks.last(where: { $0 < current }) else { return }
            target = prev
        } else {
            guard let next = marks.first(where: { $0 > current }) else { return }
            target = next
        }
        let dur = sel.endTimeMS - sel.startTimeMS
        guard sel.rowIndex < rows.count,
              sel.effectIndex < rows[sel.rowIndex].effects.count else { return }
        let row = rows[sel.rowIndex]
        let prevEnd = sel.effectIndex > 0
            ? row.effects[sel.effectIndex - 1].endTimeMS : 0
        let nextStart = sel.effectIndex + 1 < row.effects.count
            ? row.effects[sel.effectIndex + 1].startTimeMS : sequenceDurationMS
        let newStart = max(prevEnd, min(nextStart - dur, target))
        if newStart == current { return }
        moveEffect(rowIndex: sel.rowIndex, effectIndex: sel.effectIndex,
                    newStartMS: newStart, newEndMS: newStart + dur)
    }

    /// Union of every start/end from every row on an active timing
    /// track. Used by `nudgeSelectedEffectToTimingMark` and by the
    /// grid view's guide-line overlay.
    func activeTimingMarkTimes() -> [Int] {
        let timingIdx = (document.timingRowIndices() as [NSNumber]).map { $0.intValue }
        var out: Set<Int> = []
        for idx in timingIdx {
            guard document.timingRowIsActive(at: Int32(idx)) else { continue }
            guard let row = rows.first(where: { $0.id == idx }) else { continue }
            for e in row.effects {
                out.insert(e.startTimeMS)
                out.insert(e.endTimeMS)
            }
        }
        return Array(out)
    }

    /// B53: copy every effect on a given row into the clipboard
    /// (preserving relative timing). Selection is set to the copied
    /// set — mirrors desktop's "selection lingers after Copy."
    func copyRow(rowIndex: Int) {
        selectAllEffectsInRow(rowIndex: rowIndex)
        copySelectedEffects()
    }

    /// B53: cut every effect on a given row — copy then delete.
    func cutRow(rowIndex: Int) {
        copyRow(rowIndex: rowIndex)
        _ = deleteAllEffectsOnRow(rowIndex: rowIndex)
    }

    /// Returns the names of all non-group, non-timing model elements
    /// visible in the current sequencer row list.
    func sequencerModelNames() -> [String] {
        var seen = Set<String>()
        var result: [String] = []
        for row in rows {
            guard row.timing == nil, row.nestDepth == 0,
                  row.layerIndex == 0, !row.isSubmodel else { continue }
            let name = (document.rowModelName(at: Int32(row.id)) as String?) ?? ""
            if !name.isEmpty, !seen.contains(name) {
                seen.insert(name)
                result.append(name)
            }
        }
        return result
    }

    /// B-CL: fan-out copy of the source model's layers and submodels
    /// to each target model. Mirrors desktop RowHeading.cpp:594
    /// `CopyModelEffectsToModels` + `PasteModelEffectsWithSubModelLayers`.
    /// Steps: copy source model into a private clipboard, then for each
    /// target model's primary row call pasteAtRow (which auto-inserts
    /// extra layers when needed), then restore the prior clipboard so the
    /// user's copy/paste state is unchanged.
    func copyLayersSubmodelsToModels(sourceRowIndex: Int, targetModelNames: [String]) {
        guard !targetModelNames.isEmpty else { return }
        let saved = clipboardEntries
        copyModel(rowIndex: sourceRowIndex)
        let srcName = (document.rowModelName(at: Int32(sourceRowIndex)) as String?) ?? ""
        undoManager.beginUndoGrouping()
        for target in targetModelNames {
            if target == srcName { continue }
            guard let primaryRow = rows.firstIndex(where: { row in
                row.timing == nil && row.nestDepth == 0
                    && row.layerIndex == 0 && !row.isSubmodel
                    && ((document.rowModelName(at: Int32(row.id)) as String?) ?? "") == target
            }) else { continue }
            pasteAtRow(rowIndex: primaryRow)
        }
        undoManager.endUndoGrouping()
        undoManager.setActionName("Copy Layers/SubModels to Models")
        clipboardEntries = saved
    }

    /// B54: copy every effect across a model (layers + submodels +
    /// strands + nodes) into the clipboard.
    func copyModel(rowIndex: Int) {
        selectAllEffectsInModel(rowIndex: rowIndex)
        copySelectedEffects()
    }

    /// #5064 — desktop "Copy Effects incl SubModels"
    /// (RowHeading.cpp:593). Unlike `copyModel` (which only reaches
    /// effects on currently-visible rows), this walks the model's own
    /// layers then every submodel's layers directly through the
    /// bridge, so collapsed/hidden submodels are still captured.
    /// `rowOffset` is the 0-based layer position in that walk; entries
    /// are re-anchored to the earliest start so a later "Paste at
    /// Original Time" can restore absolute placement.
    func copyModelInclSubmodels(rowIndex: Int) {
        let raw = document.copyModelInclSubmodels(atRow: Int32(rowIndex))
        guard !raw.isEmpty else { return }
        // Visible top row of this model — used as the absolute row
        // anchor so Paste-at-Original-Time lands the model layer back
        // on its own row.
        var top = rowIndex
        while top > 0 {
            let r = rows[top]
            if r.timing == nil, r.nestDepth == 0, r.layerIndex == 0,
               !r.isSubmodel { break }
            top -= 1
        }
        let minStart = raw.compactMap { ($0["startMS"] as? NSNumber)?.intValue }.min() ?? 0
        var entries: [ClipboardEntry] = []
        for d in raw {
            guard let name = d["name"] as? String,
                  let settings = d["settings"] as? String,
                  let palette = d["palette"] as? String,
                  let rowOffset = (d["rowOffset"] as? NSNumber)?.intValue,
                  let startMS = (d["startMS"] as? NSNumber)?.intValue,
                  let endMS = (d["endMS"] as? NSNumber)?.intValue else { continue }
            entries.append(ClipboardEntry(
                rowOffset: rowOffset,
                startOffsetMS: startMS - minStart,
                endOffsetMS: endMS - minStart,
                name: name, settings: settings, palette: palette,
                anchorAbsRow: top, anchorAbsStartMS: minStart))
        }
        guard !entries.isEmpty else { return }
        clipboardEntries = entries
    }

    /// Find Possible Source Effects (EffectsGrid.cpp:476). Trace the
    /// node row's channel range back to the model-level effects that
    /// rendered onto it, at the current play head. Populates
    /// `sourceEffectMatches` and presents the results sheet.
    func findSourceEffects(rowIndex: Int) {
        let raw = document.findSourceEffects(forRow: Int32(rowIndex),
                                              atMS: Int32(playPositionMS))
        var matches: [SourceEffectMatch] = []
        for d in raw {
            guard let label = d["label"] as? String,
                  let startMS = (d["startMS"] as? NSNumber)?.intValue,
                  let endMS = (d["endMS"] as? NSNumber)?.intValue,
                  let visibleRow = (d["visibleRow"] as? NSNumber)?.intValue,
                  let effectIndex = (d["effectIndex"] as? NSNumber)?.intValue else { continue }
            matches.append(.init(label: label, startMS: startMS, endMS: endMS,
                                  visibleRow: visibleRow, effectIndex: effectIndex,
                                  modelName: d["modelName"] as? String ?? "",
                                  effectName: d["effectName"] as? String ?? "",
                                  layerIndex: (d["layerIndex"] as? NSNumber)?.intValue ?? -1))
        }
        sourceEffectMatches = matches
        sourceEffectsPresented = true
    }

    /// Jump to a Find-Source result: move the play head to its start
    /// and select the effect. A model that isn't in the current view is
    /// found in Master View, as on desktop.
    func jumpToSourceEffect(_ match: SourceEffectMatch) {
        if match.visibleRow >= 0, match.effectIndex >= 0,
           match.visibleRow < rows.count {
            seekTo(ms: match.startMS)
            selectEffect(rowIndex: match.visibleRow, effectIndex: match.effectIndex)
            return
        }
        seekTo(ms: match.startMS)
        jumpToEffect(modelName: match.modelName, effectName: match.effectName,
                     startTimeMS: match.startMS, layerIndex: match.layerIndex)
    }

    /// B54: cut every effect across a model — copy then delete on
    /// every participating row. Operates over the set copied above
    /// so rows shift without stranding references.
    func cutModel(rowIndex: Int) {
        copyModel(rowIndex: rowIndex)
        deleteSelectedEffects()
    }

    /// Desktop ID_ROW_MNU_DELETE_MODEL_EFFECTS: one-click delete of
    /// every effect on the element — all layers plus visible
    /// submodel/strand/node rows (same scope as Select All in Model).
    func deleteModelEffects(rowIndex: Int) {
        selectAllEffectsInModel(rowIndex: rowIndex)
        guard !selectedEffects.isEmpty || selectedEffect != nil else { return }
        deleteSelectedEffects()
        undoManager.setActionName("Delete Model Effects")
    }

    /// B50: delete every effect on a given row. Uses the existing
    /// `deleteEffect` pipeline (which re-renders cleared ranges +
    /// registers per-effect undo) wrapped in one undo group so ⌘Z
    /// reverses the whole bulk clear.
    @discardableResult
    func deleteAllEffectsOnRow(rowIndex: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        let row = rows[rowIndex]
        if row.effects.isEmpty { return false }
        let count = row.effects.count
        undoManager.beginUndoGrouping()
        // Descending index order so earlier deletes don't shift
        // later ones (same pattern as `deleteSelectedEffects`).
        for i in stride(from: count - 1, through: 0, by: -1) {
            deleteEffect(rowIndex: rowIndex, effectIndex: i)
        }
        undoManager.endUndoGrouping()
        undoManager.setActionName("Delete All Effects on Row")
        return true
    }

    /// B51: toggle the Element-level render-disabled flag. Rendering
    /// skips the whole element (model + submodels + strands + nodes)
    /// while disabled. Not undo-able in first cut.
    func toggleElementRenderDisabled(rowIndex: Int) {
        guard rowIndex >= 0, rowIndex < rows.count else { return }
        let cur = document.elementRenderDisabled(atRow: Int32(rowIndex))
        document.setElementRenderDisabled(!cur, atRow: Int32(rowIndex))
        reloadRows()
    }

    func isElementRenderDisabled(rowIndex: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        return document.elementRenderDisabled(atRow: Int32(rowIndex))
    }

    /// Clear the render-disabled flag on every element (desktop
    /// ID_ROW_MNU_RENDERENABLE_ALL). Like the per-element toggle,
    /// not undo-able.
    func enableRenderOnAllModels() {
        for idx in rows.indices where document.elementRenderDisabled(atRow: Int32(idx)) {
            document.setElementRenderDisabled(false, atRow: Int32(idx))
        }
        reloadRows()
    }

    /// B46: rename an effect layer in-place. Undo-able with the
    /// original name.
    @discardableResult
    func renameLayer(rowIndex: Int, name: String) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        let origName = document.rowLayerName(at: Int32(rowIndex))
        if !document.renameLayer(atRow: Int32(rowIndex), name: name) { return false }
        reloadRows()
        undoManager.registerUndo(withTarget: self) { vm in
            vm.renameLayer(rowIndex: rowIndex, name: origName)
        }
        undoManager.setActionName("Rename Layer")
        return true
    }

    /// B87: strip word + phoneme layers off a phrase timing row —
    /// inverse of `breakdownPhrases`. Not currently undo-able (the
    /// operation removes layer structure; layer-level undo is
    /// follow-up work).
    @discardableResult
    func removeWordsAndPhonemes(rowIndex: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        guard rows[rowIndex].timing != nil else { return false }
        if !document.removeWordsAndPhonemes(atRow: Int32(rowIndex)) { return false }
        reloadRows()
        return true
    }

    /// True when the given timing row is the phrase layer (layer 0)
    /// of an element that has extra layers to strip. Gates the
    /// "Remove Words / Phonemes" menu entry.
    func canRemoveWordsAndPhonemes(rowIndex: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        let row = rows[rowIndex]
        guard row.timing != nil, row.layerIndex == 0 else { return false }
        return Int(document.rowLayerCount(at: Int32(rowIndex))) > 1
    }

    /// TIM-9 — strip just the phoneme layer (layer 2+), keeping the phrase and
    /// word layers.
    @discardableResult
    func removePhonemes(rowIndex: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        guard rows[rowIndex].timing != nil else { return false }
        if !document.removePhonemes(atRow: Int32(rowIndex)) { return false }
        reloadRows()
        return true
    }

    /// True when the phrase row has a phoneme layer (3+ layers) to strip.
    /// Gates the "Remove Phonemes Only" menu entry.
    func canRemovePhonemes(rowIndex: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        let row = rows[rowIndex]
        guard row.timing != nil, row.layerIndex == 0 else { return false }
        return Int(document.rowLayerCount(at: Int32(rowIndex))) > 2
    }

    /// Papagayo `.pgo` export needs the full phrase/word/phoneme
    /// breakdown (exactly 3 effect layers), matching the desktop
    /// writer which bails on anything else.
    func canExportPapagayo(rowIndex: Int) -> Bool {
        guard rowIndex >= 0, rowIndex < rows.count else { return false }
        let row = rows[rowIndex]
        guard row.timing != nil, row.layerIndex == 0 else { return false }
        return Int(document.rowLayerCount(at: Int32(rowIndex))) == 3
    }

    /// Write the timing track at `rowIndex` to `path` as a Papagayo
    /// `.pgo` lipsync file. Returns true on success.
    func exportTimingTrackAsPapagayo(rowIndex: Int, path: String) -> Bool {
        _ = XLSequenceDocument.obtainAccess(toPath: path, enforceWritable: true)
        return document.exportTimingTrackAsPapagayo(atRow: Int32(rowIndex), toPath: path)
    }

    /// True when the loaded sequence has audio that can be exported.
    var hasExportableAudio: Bool {
        let p = document.sequenceAudioFilePath() ?? ""
        return !p.isEmpty
    }

    /// Encode the currently-displayed audio to a temp file with the
    /// given extension ("wav" / "m4a") and return its URL for sharing,
    /// or nil on failure.
    func exportCurrentAudio(ext: String) -> URL? {
        guard hasExportableAudio else { return nil }
        let base = document.audioTitle().isEmpty ? "audio" : document.audioTitle()
        let safe = base.components(separatedBy: CharacterSet(charactersIn: "/\\:")).joined(separator: "_")
        let tempDir = FileManager.default.temporaryDirectory
        let path = tempDir.appendingPathComponent("\(safe)-\(UUID().uuidString).\(ext)").path
        _ = XLSequenceDocument.obtainAccess(toPath: path, enforceWritable: true)
        guard document.exportCurrentAudio(toPath: path) else { return nil }
        return URL(fileURLWithPath: path)
    }

    /// B57: global expand / collapse. `collapseAllModels` folds
    /// every non-timing element to its first layer (hides sub-
    /// layers + submodels + nodes); `expandAll` undoes that across
    /// the sequence. Not undo-able for the first cut — users flip
    /// back via the opposite button.
    func collapseAllModels() {
        document.collapseAllElements()
        reloadRows()
    }
    func expandAllElements() {
        document.expandAllElements()
        reloadRows()
    }
    /// SEQ-15 — expand only model rows that have effects (collapse empty ones).
    func expandElementsWithEffects() {
        document.expandElementsWithEffects()
        reloadRows()
    }

    /// Desktop "Collapse All Models" — hide every model's strands +
    /// submodels (distinct from `collapseAllModels`, which collapses
    /// effect layers via SetCollapsed).
    func collapseAllModelSubrows() {
        document.collapseAllModels()
        reloadRows()
    }

    /// Convert To Effect (render-down): render the row's model and
    /// replace its rendered node output with On / Color Wash effects
    /// (desktop ConvertDataRowToEffects). Returns the number of effects
    /// created.
    @discardableResult
    func convertDataToEffects(rowIndex: Int) -> Int {
        let n = Int(document.convertDataToEffects(onRow: Int32(rowIndex)))
        if n > 0 { registerCoreUndo("Convert Data to Effects") }
        if n > 0 {
            clearSelection()
            reloadRows()
            undoManager.setActionName("Convert To Effects")
        }
        return n
    }

    /// Register a Foundation undo step that unwinds one step of the
    /// shared core UndoManager.
    ///
    /// A few bulk ops are implemented wholly in the bridge and capture
    /// their before-state on the core manager. Nothing on this side
    /// ever called `UndoLastStep`, so those ops were not undoable —
    /// their core steps only accumulated. Rather than run two stacks
    /// that can't be ordered against each other, Foundation's stays the
    /// single authority and the core step becomes an implementation
    /// detail of the op it belongs to.
    /// Run a bridge op that may record a step on the core UndoManager
    /// (a CommandExecutor batch, CreateUndoStep, …). When it did, that
    /// step becomes one Foundation undo step named `actionName`; when it
    /// changed nothing, or applied without undo (recordUndo=false),
    /// nothing is registered, so an unrelated core step is never popped.
    ///
    /// Undo and redo both clear the selection and reload the rows, then
    /// run `refresh` for any other state the step touched (tags, song
    /// structure, faces...).
    @discardableResult
    func performCoreUndoableEdit<T>(_ actionName: String,
                                    refresh: ((SequencerViewModel) -> Void)? = nil,
                                    _ edit: () -> T) -> T {
        let before = document.coreUndoStepSerial()
        let result = edit()
        if document.coreUndoStepSerial() != before {
            registerCoreUndo(actionName, refresh: refresh)
        }
        return result
    }

    func registerCoreUndo(_ actionName: String,
                          refresh: ((SequencerViewModel) -> Void)? = nil) {
        undoManager.registerUndo(withTarget: self) { vm in
            guard vm.document.undoLastCoreStep() else { return }
            vm.refreshAfterCoreUndoRedo(refresh)
            vm.undoManager.registerUndo(withTarget: vm) { vm in
                guard vm.document.redoLastCoreStep() else { return }
                vm.refreshAfterCoreUndoRedo(refresh)
                vm.registerCoreUndo(actionName, refresh: refresh)
            }
            vm.undoManager.setActionName(actionName)
        }
        undoManager.setActionName(actionName)
    }

    private func refreshAfterCoreUndoRedo(_ refresh: ((SequencerViewModel) -> Void)?) {
        clearSelection()
        reloadRows()
        refresh?(self)
    }

    /// Scoped effect deletes (desktop RowHeading.cpp:603-606). scope:
    /// 0 = submodels, 1 = strands, 2 = nodes.
    @discardableResult
    func deleteScopedEffects(rowIndex: Int, scope: Int, actionName: String) -> Int {
        let n = Int(document.deleteScopedEffects(atRow: Int32(rowIndex), scope: Int32(scope)))
        if n > 0 {
            clearSelection()
            reloadRows()
            registerCoreUndo(actionName)
        }
        return n
    }

    /// B10: snap every selected effect's start / end edges to the
    /// nearest active timing-track mark edge within ~1/2 of the
    /// effect's current duration (so a hugely-misaligned effect
    /// doesn't grab an irrelevant nearby mark). Duration is NOT
    /// preserved — each edge moves independently. Rejects when no
    /// timing rows are active.
    func alignSelectedEffectsToTimingMarks() {
        guard selectedEffects.count >= 1 else { return }
        let markTimes = collectActiveMarkTimes()
        if markTimes.isEmpty { return }

        struct AlignMove {
            let rowIndex: Int
            let origStartMS: Int
            let newStartMS: Int
            let newEndMS: Int
        }
        var moves: [AlignMove] = []
        for sel in selectedEffects {
            let dur = sel.endTimeMS - sel.startTimeMS
            // Snap each edge independently to its nearest mark,
            // threshold = half the duration (roughly matches
            // desktop's "snap within a reasonable window" for the
            // per-edge variant).
            let thresh = max(100, dur / 2)
            let newStart = nearest(markTimes, to: sel.startTimeMS, threshold: thresh)
                ?? sel.startTimeMS
            let newEnd = nearest(markTimes, to: sel.endTimeMS, threshold: thresh)
                ?? sel.endTimeMS
            if newStart == sel.startTimeMS && newEnd == sel.endTimeMS { continue }
            // Guard against collapsing to a 0-length effect.
            if newEnd <= newStart { continue }
            moves.append(AlignMove(rowIndex: sel.rowIndex,
                                    origStartMS: sel.startTimeMS,
                                    newStartMS: newStart,
                                    newEndMS: newEnd))
        }
        if moves.isEmpty { return }

        undoManager.beginUndoGrouping()
        for m in moves {
            guard m.rowIndex >= 0, m.rowIndex < rows.count else { continue }
            let row = rows[m.rowIndex]
            guard let eIdx = row.effects.firstIndex(where: {
                $0.startTimeMS == m.origStartMS
            }) else { continue }
            moveEffect(rowIndex: m.rowIndex, effectIndex: eIdx,
                       newStartMS: m.newStartMS, newEndMS: m.newEndMS)
        }
        undoManager.endUndoGrouping()
        undoManager.setActionName("Align to Timing Marks")
    }

    /// B11: slide every consecutive pair of selected same-row
    /// effects together (the later one moves back so its start =
    /// earlier's end). Pairs across rows are ignored since "close
    /// gap" only makes sense on one track. Rejects when no two
    /// selected effects share a row.
    func closeGapInSelectedEffects() {
        guard selectedEffects.count >= 2 else { return }
        // Group by row, sort each group by startMS ascending.
        let byRow = Dictionary(grouping: selectedEffects, by: { $0.rowIndex })
        var moves: [(rowIndex: Int, origStartMS: Int,
                     newStartMS: Int, newEndMS: Int)] = []
        for (rowIdx, effects) in byRow {
            let sorted = effects.sorted { $0.startTimeMS < $1.startTimeMS }
            guard sorted.count >= 2 else { continue }
            // For each consecutive pair, push the later effect's
            // start back to the earlier effect's end (preserving the
            // later effect's duration).
            var prevEnd = sorted[0].endTimeMS
            for i in 1..<sorted.count {
                let e = sorted[i]
                let dur = e.endTimeMS - e.startTimeMS
                if e.startTimeMS > prevEnd {
                    let newStart = prevEnd
                    let newEnd = newStart + dur
                    moves.append((rowIndex: rowIdx,
                                  origStartMS: e.startTimeMS,
                                  newStartMS: newStart,
                                  newEndMS: newEnd))
                    prevEnd = newEnd
                } else {
                    prevEnd = e.endTimeMS
                }
            }
        }
        if moves.isEmpty { return }

        undoManager.beginUndoGrouping()
        // Process each row's moves in order of original startMS so
        // later effects (which actually need to move) shift into
        // space we know is clear — moving them first would overlap
        // with earlier effects still at their old positions.
        let sortedMoves = moves.sorted { $0.origStartMS < $1.origStartMS }
        for m in sortedMoves {
            guard m.rowIndex >= 0, m.rowIndex < rows.count else { continue }
            let row = rows[m.rowIndex]
            guard let eIdx = row.effects.firstIndex(where: {
                $0.startTimeMS == m.origStartMS
            }) else { continue }
            moveEffect(rowIndex: m.rowIndex, effectIndex: eIdx,
                       newStartMS: m.newStartMS, newEndMS: m.newEndMS)
        }
        undoManager.endUndoGrouping()
        undoManager.setActionName("Close Gap")
    }

    /// True iff any pair of selected effects share a row with a
    /// positive gap between them — gates the Close Gap menu entry.
    var canCloseGapInSelection: Bool {
        guard selectedEffects.count >= 2 else { return false }
        let byRow = Dictionary(grouping: selectedEffects, by: { $0.rowIndex })
        for (_, effects) in byRow {
            let sorted = effects.sorted { $0.startTimeMS < $1.startTimeMS }
            for i in 1..<sorted.count {
                if sorted[i].startTimeMS > sorted[i - 1].endTimeMS { return true }
            }
        }
        return false
    }

    /// Gather all effect start+end times on every active timing
    /// row — used by B10 and the grid-internal drag snap. Sorted
    /// ascending; duplicates left in (cheap, hot-path doesn't care).
    private func collectActiveMarkTimes() -> [Int] {
        var out: [Int] = []
        for row in rows {
            guard let t = row.timing, t.isActive else { continue }
            for e in row.effects {
                out.append(e.startTimeMS)
                out.append(e.endTimeMS)
            }
        }
        return out.sorted()
    }

    private func nearest(_ times: [Int], to target: Int,
                          threshold: Int) -> Int? {
        guard !times.isEmpty else { return nil }
        var best: Int?
        var bestD = threshold + 1
        for t in times {
            let d = abs(t - target)
            if d < bestD { bestD = d; best = t }
        }
        return best
    }

    func toggleDisableSelectedEffects() {
        if selectedEffects.count <= 1 {
            toggleDisableSelected()
            return
        }
        let allDisabled = selectedEffects.allSatisfy {
            document.effectIsRenderDisabled(inRow: Int32($0.rowIndex), at: Int32($0.effectIndex))
        }
        let targetDisabled = !allDisabled
        undoManager.beginUndoGrouping()
        for sel in selectedEffects {
            let cur = document.effectIsRenderDisabled(inRow: Int32(sel.rowIndex), at: Int32(sel.effectIndex))
            if cur != targetDisabled {
                toggleDisable(rowIndex: sel.rowIndex, effectIndex: sel.effectIndex)
            }
        }
        undoManager.endUndoGrouping()
        undoManager.setActionName(targetDisabled ? "Disable Effects" : "Enable Effects")
    }

    /// Delete a specific effect, capturing its state for undo.
    func deleteEffect(rowIndex: Int, effectIndex: Int) {
        guard rowIndex < rows.count, effectIndex < rows[rowIndex].effects.count else { return }
        let prev = rows[rowIndex].effects[effectIndex]
        let name = document.effectName(forRow: Int32(rowIndex), at: Int32(effectIndex))
        let settings = document.effectSettingsString(forRow: Int32(rowIndex), at: Int32(effectIndex))
        let palette = document.effectPaletteString(forRow: Int32(rowIndex), at: Int32(effectIndex))
        let startMS = prev.startTimeMS
        let endMS = prev.endTimeMS

        if document.deleteEffect(inRow: Int32(rowIndex), at: Int32(effectIndex)) {
            // Clear the removed effect's output from SequenceData.
            renderRangeAndTrack(rowIndex: rowIndex,
                                 startMS: startMS, endMS: endMS,
                                 clear: true)
            if selectedEffect?.rowIndex == rowIndex && selectedEffect?.effectIndex == effectIndex {
                clearSelection()
            }
            reloadRows()
            undoManager.registerUndo(withTarget: self) { vm in
                vm.addEffectWithSettings(rowIndex: rowIndex, name: name,
                                          settings: settings, palette: palette,
                                          startMS: startMS, endMS: endMS)
            }
            undoManager.setActionName("Delete Effect")
        }
    }

    func addEffect(rowIndex: Int, startMS: Int, endMS: Int) {
        let name = selectedPaletteEffect ?? "On"
        let seed = seedsForNewEffect(ofType: name, rowIndex: rowIndex)
        addEffectWithSettings(rowIndex: rowIndex, name: name,
                               settings: seed.settings, palette: seed.palette,
                               startMS: startMS, endMS: endMS)
    }

    /// Pick the settings + palette strings to seed a brand-new effect
    /// placement with. Mirrors desktop's "the panels you're currently
    /// looking at become the next drop's starting point":
    /// - Palette (C_*): always inherit from the currently-selected
    ///   effect if there is one. Matches the persistent ColorPanel
    ///   sidebar — set up your colours once and drop several effects
    ///   against them.
    /// - Effect settings (E_/B_/T_): inherit only when the selected
    ///   effect is the same type as the one being dropped. Different
    ///   type → fall back to the effect's metadata defaults (empty
    ///   string means "use defaults" at render time).
    /// With nothing selected we emit a hardcoded 8-slot palette so
    /// `C_BUTTON_PaletteN` is always populated — otherwise flipping
    /// a `C_CHECKBOX_PaletteN` toggle on would parse as
    /// `xlColor("") == black`.
    private func seedsForNewEffect(ofType name: String,
                                    rowIndex: Int) -> (settings: String, palette: String) {
        // Choices whose value comes from a live list (a model's states,
        // the sequence's timing tracks) have no usable JSON default, so
        // desktop seeds them per-panel in `SetDefaultParameters`. Used
        // whenever we'd otherwise hand the new effect an empty settings
        // string — inheriting from a same-type selection already carries
        // a real value for these keys.
        let defaults = document.seedSettings(forEffect: name, onRow: Int32(rowIndex))
        guard let sel = selectedEffect else {
            return (document.applyFaceStateOutline(defaults, forEffect: name, onRow: Int32(rowIndex)),
                    Self.defaultPaletteString)
        }
        let palette: String = {
            let pal = document.effectPaletteString(forRow: Int32(sel.rowIndex),
                                                    at: Int32(sel.effectIndex))
            return pal.isEmpty ? Self.defaultPaletteString : pal
        }()
        let settings: String = (sel.name == name)
            ? (document.effectSettingsString(forRow: Int32(sel.rowIndex),
                                              at: Int32(sel.effectIndex)))
            : defaults
        return (document.applyFaceStateOutline(settings, forEffect: name, onRow: Int32(rowIndex)),
                palette)
    }

    /// Fallback palette used when no effect is currently selected at
    /// drop time. All eight `C_BUTTON_Palette*` entries are populated
    /// with the hex values the palette UI shows as swatch defaults,
    /// so flipping a `C_CHECKBOX_PaletteN` toggle on produces the
    /// expected colour instead of `xlColor("") == black`.
    ///
    /// Colours and enabled slots both match what an untouched desktop
    /// ColorPanel emits for a fresh effect: the default palette from
    /// `ColorPanel::SetDefaultPalette()` with slots 1 and 2 checked
    /// (`cb->SetValue(x < 2)` at construction, written out by
    /// `GetColorString`). Without the two checkbox entries the new
    /// effect renders with an empty colour list — `ParseColorMap`
    /// only collects slots whose checkbox is set.
    static let defaultPaletteString = [
        "C_BUTTON_Palette1=#FFFFFF",
        "C_BUTTON_Palette2=#FF0000",
        "C_BUTTON_Palette3=#00FF00",
        "C_BUTTON_Palette4=#0000FF",
        "C_BUTTON_Palette5=#FFFF00",
        "C_BUTTON_Palette6=#000000",
        "C_BUTTON_Palette7=#00FFFF",
        "C_BUTTON_Palette8=#FF00FF",
        "C_CHECKBOX_Palette1=1",
        "C_CHECKBOX_Palette2=1"
    ].joined(separator: ",")

    /// Tap-to-add flow from the grid: insert a new effect of the
    /// currently armed palette type at `atMS`, spanning to the next
    /// neighbor (or a default 1-second duration, whichever is shorter).
    /// Clamped against the previous neighbor's end so we never start
    /// inside another effect.
    func addEffectFromPaletteTap(rowIndex: Int, atMS: Int) {
        guard let paletteName = selectedPaletteEffect,
              rowIndex < rows.count else { return }
        let row = rows[rowIndex]

        // Scan the row's existing effects for the neighbors around
        // `atMS`. If the tap landed inside an existing effect, bail
        // (the user meant to tap that effect — hit-test catches it
        // normally, but rapid-tap edge cases can slip through).
        var prevEnd = 0
        var nextStart = Int.max
        for e in row.effects {
            if atMS >= e.startTimeMS && atMS < e.endTimeMS { return }
            if e.endTimeMS <= atMS {
                prevEnd = max(prevEnd, e.endTimeMS)
            } else if e.startTimeMS > atMS {
                nextStart = min(nextStart, e.startTimeMS)
            }
        }

        // If a timing track is active, snap the new effect's range to
        // the timing cell (the mark pair bracketing `atMS`). Desktop
        // does the same when an active timing track is selected —
        // you drop an effect and it fills the whole cell. Falls back
        // to the 1-second default when no track is active or the tap
        // lands outside any cell.
        let cell = activeTimingCell(forMS: atMS)
        let startMS: Int
        let endMS: Int
        if let cell = cell {
            startMS = max(prevEnd, cell.startMS)
            endMS = min(nextStart, cell.endMS)
        } else {
            startMS = max(prevEnd, atMS)
            let defaultLen = 1000
            endMS = min(nextStart, startMS + defaultLen)
        }
        guard endMS > startMS + 10 else { return } // too tight to fit

        let seed = seedsForNewEffect(ofType: paletteName, rowIndex: rowIndex)
        let newIdx = addEffectWithSettings(rowIndex: rowIndex,
                                            name: paletteName,
                                            settings: seed.settings, palette: seed.palette,
                                            startMS: startMS, endMS: endMS)
        // Drop-and-edit: select the freshly-placed effect so the
        // inspector opens immediately. Saves a round-trip tap the
        // user was almost certainly going to make.
        if newIdx >= 0 {
            selectEffect(rowIndex: rowIndex, effectIndex: newIdx)
        }
    }

    /// Drag-create (desktop parity): create an effect of the armed
    /// palette type spanning an explicit `[startMS, endMS]` dragged out
    /// over empty space. Shares `addEffectFromPaletteTap`'s creation +
    /// neighbour-clamp + select-on-create behaviour, but the caller
    /// supplies the range instead of deriving a default length.
    func createEffectFromPaletteDrag(rowIndex: Int, startMS: Int, endMS: Int) {
        guard let paletteName = selectedPaletteEffect,
              rowIndex >= 0, rowIndex < rows.count,
              endMS > startMS + 10 else { return }
        let row = rows[rowIndex]
        guard row.timing == nil else { return }

        // Clamp to the neighbours so the new effect never overlaps an
        // existing one (the canvas already clamps, but re-check here so
        // the view model stays the single source of truth).
        var clampedStart = startMS
        var clampedEnd = endMS
        for e in row.effects {
            if startMS < e.endTimeMS && endMS > e.startTimeMS { return }
            if e.endTimeMS <= startMS { clampedStart = max(clampedStart, e.endTimeMS) }
            else if e.startTimeMS >= endMS { clampedEnd = min(clampedEnd, e.startTimeMS) }
        }
        guard clampedEnd > clampedStart + 10 else { return }

        let seed = seedsForNewEffect(ofType: paletteName, rowIndex: rowIndex)
        let newIdx = addEffectWithSettings(rowIndex: rowIndex,
                                            name: paletteName,
                                            settings: seed.settings, palette: seed.palette,
                                            startMS: clampedStart, endMS: clampedEnd)
        if newIdx >= 0 {
            selectEffect(rowIndex: rowIndex, effectIndex: newIdx)
        }
    }

    /// Command-palette effect drop. Mirrors desktop's
    /// `OnCommandPalette` effect branch: place the chosen effect at the
    /// current play position on the active row (the selected effect's
    /// row, else the first model row), snapping to the active timing
    /// cell when one brackets the play head. Returns true if an effect
    /// was placed.
    @discardableResult
    func dropEffectFromCommandPalette(name: String) -> Bool {
        let targetRowId: Int
        if let sel = selectedEffect {
            targetRowId = sel.rowIndex
        } else if let first = rows.first(where: { $0.timing == nil }) {
            targetRowId = first.id
        } else {
            return false
        }
        guard let rowIndex = rows.firstIndex(where: { $0.id == targetRowId }),
              rows[rowIndex].timing == nil else { return false }

        let prior = selectedPaletteEffect
        selectedPaletteEffect = name
        defer { selectedPaletteEffect = prior }
        let before = rows[rowIndex].effects.count
        addEffectFromPaletteTap(rowIndex: rowIndex, atMS: playPositionMS)
        return rows[rowIndex].effects.count > before
    }

    /// Return the timing cell (mark pair) on the active timing track
    /// that brackets `atMS`, or nil if no timing track is active or
    /// the tap lands outside every cell on the active track.
    private func activeTimingCell(forMS atMS: Int) -> (startMS: Int, endMS: Int)? {
        // First active timing track wins. Desktop enforces single-
        // active so the first hit is the only hit, but we loop
        // defensively in case the invariant breaks.
        for r in rows {
            guard let t = r.timing, t.isActive else { continue }
            // Timing marks live as effects on the timing row. Find the
            // effect whose [start, end) brackets the tap time.
            for e in r.effects {
                if atMS >= e.startTimeMS && atMS < e.endTimeMS {
                    return (e.startTimeMS, e.endTimeMS)
                }
            }
        }
        return nil
    }

    /// Add an effect with pre-populated settings/palette (used for paste + undo-of-delete).
    /// Returns the new effect's index, or -1 on failure.
    @discardableResult
    func addEffectWithSettings(rowIndex: Int, name: String,
                               settings: String, palette: String,
                               startMS: Int, endMS: Int) -> Int {
        let idx = Int(document.addEffect(toRow: Int32(rowIndex),
                                          name: name,
                                          settings: settings,
                                          palette: palette,
                                          startMS: Int32(startMS),
                                          endMS: Int32(endMS)))
        if idx < 0 { return -1 }
        renderRangeAndTrack(rowIndex: rowIndex,
                             startMS: startMS, endMS: endMS,
                             clear: false)
        reloadRows()
        undoManager.registerUndo(withTarget: self) { vm in
            vm.deleteEffect(rowIndex: rowIndex, effectIndex: idx)
        }
        undoManager.setActionName("Add Effect")
        return idx
    }

    /// Pencil-Pro-squeeze shared-edge commit. Two adjacent effects
    /// on the same row, originally butted against each other, have
    /// their shared boundary moved to a new time. Both moves land
    /// in one undo group so ⌘Z reverses the whole operation. The
    /// `moveEffect` bridge call rejects overlaps, so we order the
    /// two moves so whichever side is shrinking goes first (making
    /// room for the other to grow).
    func resizeSharedEdge(rowIndex: Int,
                          leftIndex: Int, leftStartMS: Int, leftEndMS: Int,
                          rightIndex: Int, rightStartMS: Int, rightEndMS: Int) {
        document.beginCommandBatch("Resize Shared Edge")
        defer { document.endCommandBatch() }
        guard rowIndex >= 0, rowIndex < rows.count else { return }
        let row = rows[rowIndex]
        guard leftIndex < row.effects.count,
              rightIndex < row.effects.count else { return }
        let origLeftStart = row.effects[leftIndex].startTimeMS
        let origRightEnd = row.effects[rightIndex].endTimeMS
        let origLeftEnd = row.effects[leftIndex].endTimeMS
        let boundaryMovingRight = leftEndMS > origLeftEnd
        undoManager.beginUndoGrouping()
        if boundaryMovingRight {
            // Right effect shrinks first, then left grows into the
            // freed space. Re-find indices after each move since
            // `moveEffect` reloads rows.
            moveEffect(rowIndex: rowIndex, effectIndex: rightIndex,
                       newStartMS: rightStartMS, newEndMS: rightEndMS)
            if let newLeftIdx = rows[rowIndex].effects.firstIndex(where: {
                $0.startTimeMS == origLeftStart
            }) {
                moveEffect(rowIndex: rowIndex, effectIndex: newLeftIdx,
                           newStartMS: leftStartMS, newEndMS: leftEndMS)
            }
        } else {
            moveEffect(rowIndex: rowIndex, effectIndex: leftIndex,
                       newStartMS: leftStartMS, newEndMS: leftEndMS)
            if let newRightIdx = rows[rowIndex].effects.firstIndex(where: {
                $0.endTimeMS == origRightEnd
            }) {
                moveEffect(rowIndex: rowIndex, effectIndex: newRightIdx,
                           newStartMS: rightStartMS, newEndMS: rightEndMS)
            }
        }
        undoManager.endUndoGrouping()
        undoManager.setActionName("Resize Shared Edge")
    }

    func moveEffect(rowIndex: Int, effectIndex: Int, newStartMS: Int, newEndMS: Int) {
        guard rowIndex < rows.count, effectIndex < rows[rowIndex].effects.count else { return }
        let prev = rows[rowIndex].effects[effectIndex]
        let oldStart = prev.startTimeMS
        let oldEnd = prev.endTimeMS
        if document.moveEffect(inRow: Int32(rowIndex), at: Int32(effectIndex),
                               toStartMS: Int32(newStartMS), toEndMS: Int32(newEndMS)) {
            renderEffectAndTrack(rowIndex: rowIndex, effectIndex: effectIndex)
            reloadRows()
            if selectedEffect?.rowIndex == rowIndex && selectedEffect?.effectIndex == effectIndex {
                selectEffect(rowIndex: rowIndex, effectIndex: effectIndex)
            }
            undoManager.registerUndo(withTarget: self) { vm in
                vm.moveEffect(rowIndex: rowIndex, effectIndex: effectIndex,
                              newStartMS: oldStart, newEndMS: oldEnd)
            }
            undoManager.setActionName("Move Effect")
        }
    }

    /// Move the selected effect one layer up (-1) or down (+1) within
    /// its element (desktop MoveSelectedEffectUp/Down). No-op at the
    /// element's first/last layer; a collision on the target layer
    /// leaves the effect in place (moveEffectToRow restores it).
    func moveSelectedEffectToAdjacentLayer(_ delta: Int) {
        guard let sel = selectedEffect else { return }
        let src = sel.rowIndex
        let dst = src + delta
        guard dst >= 0, dst < rows.count,
              rows[src].timing == nil, rows[dst].timing == nil,
              rows[dst].layerIndex == rows[src].layerIndex + delta else { return }
        moveEffectToRow(srcRowIndex: src, effectIndex: sel.effectIndex,
                        dstRowIndex: dst,
                        newStartMS: sel.startTimeMS, newEndMS: sel.endTimeMS)
    }

    /// Move an effect from one row to another in a single action. On
    /// success, the effect is recreated on `dstRowIndex` at the
    /// requested range with the original settings+palette intact and
    /// the selection is repointed at the new slot. Registers a single
    /// undo step that reverses both ends.
    func moveEffectToRow(srcRowIndex: Int, effectIndex: Int,
                          dstRowIndex: Int, newStartMS: Int, newEndMS: Int) {
        document.beginCommandBatch("Move Effect")
        defer { document.endCommandBatch() }
        guard srcRowIndex != dstRowIndex else {
            moveEffect(rowIndex: srcRowIndex, effectIndex: effectIndex,
                       newStartMS: newStartMS, newEndMS: newEndMS)
            return
        }
        guard srcRowIndex < rows.count,
              effectIndex < rows[srcRowIndex].effects.count,
              dstRowIndex < rows.count else { return }

        // Snapshot the original effect so we can restore it on undo
        // and so the add-side preserves settings/palette/name/range.
        let prev = rows[srcRowIndex].effects[effectIndex]
        let name = document.effectName(forRow: Int32(srcRowIndex),
                                        at: Int32(effectIndex))
        let settings = document.effectSettingsString(
            forRow: Int32(srcRowIndex), at: Int32(effectIndex))
        let palette = document.effectPaletteString(
            forRow: Int32(srcRowIndex), at: Int32(effectIndex))
        let oldStart = prev.startTimeMS
        let oldEnd = prev.endTimeMS

        // Delete first so the target row has the original effect's
        // time range free — if the source and destination rows happen
        // to be the same this would matter, but we already bailed out
        // above. Then add on the destination row. If the add fails
        // (overlap in target row), restore the deleted effect so the
        // user isn't left with a hole.
        guard document.deleteEffect(inRow: Int32(srcRowIndex),
                                     at: Int32(effectIndex)) else { return }
        renderRangeAndTrack(rowIndex: srcRowIndex,
                             startMS: oldStart, endMS: oldEnd,
                             clear: true)

        let movedSettings = document.settings(forMovedEffect: settings, named: name,
                                              fromRow: Int32(srcRowIndex),
                                              toRow: Int32(dstRowIndex))
        let newIdx = Int(document.addEffect(toRow: Int32(dstRowIndex),
                                             name: name,
                                             settings: movedSettings,
                                             palette: palette,
                                             startMS: Int32(newStartMS),
                                             endMS: Int32(newEndMS)))
        if newIdx < 0 {
            // Target-row collision: re-insert on the source row so
            // the effect isn't lost. Same-row add at the old range.
            _ = document.addEffect(toRow: Int32(srcRowIndex),
                                    name: name,
                                    settings: settings,
                                    palette: palette,
                                    startMS: Int32(oldStart),
                                    endMS: Int32(oldEnd))
            renderEffectAndTrack(rowIndex: srcRowIndex,
                                  effectIndex: effectIndex)
            reloadRows()
            return
        }

        renderEffectAndTrack(rowIndex: dstRowIndex, effectIndex: newIdx)
        reloadRows()
        selectEffect(rowIndex: dstRowIndex, effectIndex: newIdx)
        undoManager.registerUndo(withTarget: self) { vm in
            vm.moveEffectToRow(srcRowIndex: dstRowIndex,
                                effectIndex: newIdx,
                                dstRowIndex: srcRowIndex,
                                newStartMS: oldStart,
                                newEndMS: oldEnd)
        }
        undoManager.setActionName("Move Effect")
    }

    /// Commit new fade-in / fade-out seconds for an effect. Either
    /// argument == -1 leaves that value unchanged. Registers a single
    /// undo step covering both edges. Triggers a targeted re-render.
    func adjustFade(rowIndex: Int, effectIndex: Int,
                    fadeInSec: Float, fadeOutSec: Float) {
        document.beginCommandBatch("Adjust Fade")
        defer { document.endCommandBatch() }
        guard rowIndex < rows.count, effectIndex < rows[rowIndex].effects.count else { return }
        let oldIn  = document.effectFadeInSeconds(forRow: Int32(rowIndex),
                                                    at: Int32(effectIndex))
        let oldOut = document.effectFadeOutSeconds(forRow: Int32(rowIndex),
                                                     at: Int32(effectIndex))
        var changed = false
        if fadeInSec >= 0, abs(fadeInSec - oldIn) > 1e-4 {
            if document.setEffectFadeInSeconds(fadeInSec,
                                                forRow: Int32(rowIndex),
                                                at: Int32(effectIndex)) {
                changed = true
            }
        }
        if fadeOutSec >= 0, abs(fadeOutSec - oldOut) > 1e-4 {
            if document.setEffectFadeOutSeconds(fadeOutSec,
                                                 forRow: Int32(rowIndex),
                                                 at: Int32(effectIndex)) {
                changed = true
            }
        }
        guard changed else { return }
        renderEffectAndTrack(rowIndex: rowIndex, effectIndex: effectIndex)
        // Don't reloadRows — fade changes don't affect rows[] geometry,
        // and we don't want to invalidate all tiles. The canvas reads
        // live fades via the fadeProvider closure, which hits the
        // document directly, so its next invalidate(xRanges:) picks up
        // the new values. Do bump the @Observable by nil-ing and
        // re-setting the selection so SwiftUI re-evaluates bodies that
        // depend on selected settings.
        undoManager.registerUndo(withTarget: self) { vm in
            vm.adjustFade(rowIndex: rowIndex, effectIndex: effectIndex,
                          fadeInSec: oldIn, fadeOutSec: oldOut)
        }
        undoManager.setActionName("Adjust Fade")
    }

    /// Resize one edge of an effect. `edge`: 0 = left/start, 1 = right/end.
    func resizeEffectEdge(rowIndex: Int, effectIndex: Int, edge: Int, newMS: Int) {
        guard rowIndex < rows.count, effectIndex < rows[rowIndex].effects.count else { return }
        let prev = rows[rowIndex].effects[effectIndex]
        let oldMS = edge == 0 ? prev.startTimeMS : prev.endTimeMS
        if document.resizeEffectEdge(inRow: Int32(rowIndex),
                                      at: Int32(effectIndex),
                                      edge: Int32(edge),
                                      toMS: Int32(newMS)) {
            renderEffectAndTrack(rowIndex: rowIndex, effectIndex: effectIndex)
            reloadRows()
            if selectedEffect?.rowIndex == rowIndex && selectedEffect?.effectIndex == effectIndex {
                selectEffect(rowIndex: rowIndex, effectIndex: effectIndex)
            }
            undoManager.registerUndo(withTarget: self) { vm in
                vm.resizeEffectEdge(rowIndex: rowIndex, effectIndex: effectIndex,
                                     edge: edge, newMS: oldMS)
            }
            undoManager.setActionName("Resize Effect")
        }
    }

    func undo() { undoManager.undo() }
    func redo() { undoManager.redo() }

    // MARK: - Clipboard (B98 multi-effect)

    /// One effect snapshot, relative to a paste anchor so a multi-
    /// effect copy preserves inter-effect timing + cross-row layout
    /// when pasted at a new cell.
    struct ClipboardEntry: Codable {
        let rowOffset: Int        // target = pasteRow + rowOffset
        let startOffsetMS: Int    // target = pasteStartMS + startOffsetMS
        let endOffsetMS: Int
        let name: String
        let settings: String
        let palette: String
        // #5064 — the copy anchor's absolute placement at copy time,
        // so "Paste at Original Time" can restore each effect to the
        // exact (row, ms) it came from. Optional for forward-compat
        // with clipboards written before this field existed.
        var anchorAbsRow: Int? = nil
        var anchorAbsStartMS: Int? = nil
    }

    /// B99 — custom UTI for effect clipboard data on `UIPasteboard`.
    /// Lowercase reverse-DNS matches Apple's convention for dynamic
    /// UTIs (no Info.plist declaration needed since nothing outside
    /// the app consumes it yet).
    static let effectClipboardUTI = "com.xlights.effectclip"

    private var clipboardEntries: [ClipboardEntry] = [] {
        didSet { publishClipboardToPasteboard() }
    }
    /// True when the in-memory buffer has entries or the system
    /// pasteboard carries xLights effect data written by another
    /// session / another device via Universal Clipboard.
    var hasClipboard: Bool {
        if !clipboardEntries.isEmpty { return true }
        // contains() checks the type without copying the clipboard's bytes over
        // from the pasteboard server, which data(forPasteboardType:) did on
        // every call - and the row headings ask on every redraw.
        return UIPasteboard.general.contains(pasteboardTypes: [Self.effectClipboardUTI])
    }

    /// Copy the current `clipboardEntries` to `UIPasteboard` so
    /// other processes / Universal Clipboard can pick them up.
    /// Clears the pasteboard entry when the local buffer empties.
    private func publishClipboardToPasteboard() {
        let pb = UIPasteboard.general
        if clipboardEntries.isEmpty {
            pb.items = pb.items.filter { !$0.keys.contains(Self.effectClipboardUTI) }
            return
        }
        do {
            let data = try JSONEncoder().encode(clipboardEntries)
            pb.setData(data, forPasteboardType: Self.effectClipboardUTI)
        } catch {
            // JSON encoding can't actually fail for these types;
            // swallow to keep the call-site noise-free.
        }
    }

    /// Inverse of `publishClipboardToPasteboard`. When the in-memory
    /// buffer is empty but the system pasteboard carries xLights
    /// data, rehydrate the local `clipboardEntries`. Called on
    /// sequence open + just-in-time from the paste paths so a fresh
    /// launch or drop-in-from-another-device surfaces the clipboard.
    @discardableResult
    func syncClipboardFromPasteboard() -> Bool {
        if !clipboardEntries.isEmpty { return true }
        let pb = UIPasteboard.general
        guard let data = pb.data(forPasteboardType: Self.effectClipboardUTI),
              let decoded = try? JSONDecoder().decode([ClipboardEntry].self, from: data),
              !decoded.isEmpty else {
            return false
        }
        // Assign directly to the backing storage so `didSet`'s re-
        // publish doesn't churn the pasteboard for a no-op round
        // trip.
        self.clipboardEntries = decoded
        return true
    }
    /// Shortcut for legacy callers: the duration of the first
    /// clipboard entry (0 if empty). Used by the inspector's
    /// "Duplicate" path which still expects a single-effect model.
    var clipboardDurationMS: Int {
        guard let first = clipboardEntries.first else { return 0 }
        return first.endOffsetMS - first.startOffsetMS
    }

    // MARK: - Arrow-key navigation

    /// Move selection to the previous effect in the same row. Wraps
    /// within the row at the ends so repeated presses cycle.
    func selectPreviousEffect() {
        guard let sel = selectedEffect,
              sel.rowIndex < rows.count else { return }
        let row = rows[sel.rowIndex]
        guard !row.effects.isEmpty else { return }
        let newIdx = sel.effectIndex > 0
            ? sel.effectIndex - 1
            : row.effects.count - 1
        selectEffect(rowIndex: sel.rowIndex, effectIndex: newIdx)
    }

    /// Move selection to the next effect in the same row. Wraps at
    /// the end.
    func selectNextEffect() {
        guard let sel = selectedEffect,
              sel.rowIndex < rows.count else { return }
        let row = rows[sel.rowIndex]
        guard !row.effects.isEmpty else { return }
        let newIdx = sel.effectIndex + 1 < row.effects.count
            ? sel.effectIndex + 1
            : 0
        selectEffect(rowIndex: sel.rowIndex, effectIndex: newIdx)
    }

    /// Move selection to the nearest model row above / below,
    /// preferring the effect whose time range most overlaps the
    /// current selection and falling back to the effect whose center
    /// is closest in time. Timing rows are skipped.
    func selectEffectAbove() { navigateRow(direction: -1) }
    func selectEffectBelow() { navigateRow(direction: 1) }

    private func navigateRow(direction: Int) {
        guard let sel = selectedEffect else { return }
        let currentRowId = sel.rowIndex
        let modelRows = rows.filter { $0.timing == nil }
        guard let curPos = modelRows.firstIndex(where: { $0.id == currentRowId })
        else { return }
        let targetPos = curPos + direction
        guard targetPos >= 0, targetPos < modelRows.count else { return }
        let targetRow = modelRows[targetPos]
        let selStart = sel.startTimeMS
        let selEnd = sel.endTimeMS
        var bestIdx: Int? = nil
        var bestOverlap: Int = 0
        var closestIdx: Int? = nil
        var closestDist: Int = Int.max
        for (i, e) in targetRow.effects.enumerated() {
            let overlap = max(0, min(selEnd, e.endTimeMS) - max(selStart, e.startTimeMS))
            if overlap > bestOverlap {
                bestOverlap = overlap
                bestIdx = i
            }
            let mid = (e.startTimeMS + e.endTimeMS) / 2
            let selMid = (selStart + selEnd) / 2
            let dist = abs(mid - selMid)
            if dist < closestDist {
                closestDist = dist
                closestIdx = i
            }
        }
        guard let newIdx = bestIdx ?? closestIdx else { return }
        selectEffect(rowIndex: targetRow.id, effectIndex: newIdx)
    }

    func copySelectedEffect() {
        guard let sel = selectedEffect else { return }
        let name = document.effectName(forRow: Int32(sel.rowIndex), at: Int32(sel.effectIndex))
        let settings = document.effectSettingsString(forRow: Int32(sel.rowIndex), at: Int32(sel.effectIndex))
        let palette = document.effectPaletteString(forRow: Int32(sel.rowIndex), at: Int32(sel.effectIndex))
        clipboardEntries = [ClipboardEntry(
            rowOffset: 0, startOffsetMS: 0,
            endOffsetMS: sel.endTimeMS - sel.startTimeMS,
            name: name, settings: settings, palette: palette,
            anchorAbsRow: sel.rowIndex, anchorAbsStartMS: sel.startTimeMS)]
    }

    /// B98: copy every effect in `selectedEffects` into the clipboard,
    /// preserving relative timing + row offsets. Anchor = min row
    /// (tiebreak: min start). If only one effect is selected, falls
    /// through to the single-effect path.
    func copySelectedEffects() {
        if selectedEffects.count <= 1 {
            copySelectedEffect()
            return
        }
        // Anchor: earliest-starting, lowest-rowIndex selected effect.
        guard let anchor = selectedEffects.min(by: { a, b in
            if a.rowIndex != b.rowIndex { return a.rowIndex < b.rowIndex }
            return a.startTimeMS < b.startTimeMS
        }) else { return }
        var entries: [ClipboardEntry] = []
        for sel in selectedEffects {
            let name = document.effectName(forRow: Int32(sel.rowIndex),
                                             at: Int32(sel.effectIndex))
            let settings = document.effectSettingsString(forRow: Int32(sel.rowIndex),
                                                           at: Int32(sel.effectIndex))
            let palette = document.effectPaletteString(forRow: Int32(sel.rowIndex),
                                                         at: Int32(sel.effectIndex))
            entries.append(ClipboardEntry(
                rowOffset: sel.rowIndex - anchor.rowIndex,
                startOffsetMS: sel.startTimeMS - anchor.startTimeMS,
                endOffsetMS: sel.endTimeMS - anchor.startTimeMS,
                name: name, settings: settings, palette: palette,
                anchorAbsRow: anchor.rowIndex,
                anchorAbsStartMS: anchor.startTimeMS))
        }
        clipboardEntries = entries
    }

    /// Cut = copy to clipboard + delete in one undoable action. The
    /// clipboard write itself is not undoable (matching Copy).
    func cutSelectedEffects() {
        guard selectedEffect != nil || !selectedEffects.isEmpty else { return }
        let count = max(selectedEffects.count, 1)
        copySelectedEffects()
        deleteSelectedEffects()
        undoManager.setActionName(count > 1 ? "Cut \(count) Effects" : "Cut Effect")
    }

    /// Duplicate the selected effect(s) immediately after the
    /// rightmost selection end. For single-select: paste at end of
    /// that effect. For multi-select: paste shifted forward so the
    /// anchor lands at (max-end of selection, same row as anchor).
    /// Undo-safe through the usual add path. Preserves the prior
    /// clipboard so an earlier Cmd+C isn't clobbered.
    func duplicateSelectedEffect() {
        let prevClipboard = clipboardEntries
        if selectedEffects.count > 1 {
            var maxEnd = 0
            for sel in selectedEffects { maxEnd = max(maxEnd, sel.endTimeMS) }
            copySelectedEffects()
            guard let anchor = selectedEffects.min(by: { a, b in
                if a.rowIndex != b.rowIndex { return a.rowIndex < b.rowIndex }
                return a.startTimeMS < b.startTimeMS
            }) else { return }
            pasteEffect(rowIndex: anchor.rowIndex, startMS: maxEnd)
        } else if let sel = selectedEffect {
            copySelectedEffect()
            pasteEffect(rowIndex: sel.rowIndex, startMS: sel.endTimeMS)
        }
        if !prevClipboard.isEmpty {
            clipboardEntries = prevClipboard
        }
    }

    /// Paste the clipboard onto `(rowIndex, startMS)`. Single-entry
    /// clipboards drop on the target cell; multi-entry clipboards
    /// apply each entry's `rowOffset`/`startOffsetMS` to produce the
    /// target position. Each entry goes through `addEffectWithSettings`
    /// so the bridge validates overlap per-effect; silent
    /// partial-paste on conflict.
    /// B100: true iff a paste at `(rowIndex, startMS)` would land
    /// on an existing effect. Looks at the clipboard's primary
    /// entry range (single-entry) or any of the multi-entry
    /// target ranges. Used by the UI to decide whether to surface
    /// an "overwrite?" confirmation before calling `pasteEffect`.
    func pasteWouldOverlap(rowIndex: Int, startMS: Int) -> Bool {
        guard !clipboardEntries.isEmpty,
              rowIndex >= 0, rowIndex < rows.count else { return false }
        for entry in clipboardEntries {
            let targetRow = rowIndex + entry.rowOffset
            if targetRow < 0 || targetRow >= rows.count { continue }
            if rows[targetRow].timing != nil { continue }
            let tStart = startMS + entry.startOffsetMS
            let tEnd = min(startMS + entry.endOffsetMS, sequenceDurationMS)
            guard tEnd > tStart else { continue }
            for e in rows[targetRow].effects {
                if e.startTimeMS < tEnd && e.endTimeMS > tStart {
                    return true
                }
            }
        }
        return false
    }

    /// B100: delete any effects the incoming paste would overlap,
    /// then call `pasteEffect`. Single undo group covers both the
    /// deletes and the paste so ⌘Z brings everything back. Caller
    /// should have already confirmed the overwrite with the user.
    func pasteEffectReplacingOverlaps(rowIndex: Int, startMS: Int) {
        document.beginCommandBatch("Paste")
        defer { document.endCommandBatch() }
        guard !clipboardEntries.isEmpty,
              rowIndex >= 0, rowIndex < rows.count else { return }
        undoManager.beginUndoGrouping()
        for entry in clipboardEntries {
            let targetRow = rowIndex + entry.rowOffset
            if targetRow < 0 || targetRow >= rows.count { continue }
            if rows[targetRow].timing != nil { continue }
            let tStart = startMS + entry.startOffsetMS
            let tEnd = min(startMS + entry.endOffsetMS, sequenceDurationMS)
            guard tEnd > tStart else { continue }
            // Collect overlaps first (indices shift after each delete).
            // Walk high-to-low so each delete leaves lower indices
            // valid for the next iteration.
            let overlaps = rows[targetRow].effects.enumerated()
                .filter { _, e in e.startTimeMS < tEnd && e.endTimeMS > tStart }
                .map { idx, _ in idx }
                .sorted(by: >)
            for idx in overlaps {
                deleteEffect(rowIndex: targetRow, effectIndex: idx)
            }
        }
        pasteEffect(rowIndex: rowIndex, startMS: startMS)
        undoManager.endUndoGrouping()
        undoManager.setActionName(clipboardEntries.count > 1
                                   ? "Replace & Paste \(clipboardEntries.count) Effects"
                                   : "Replace & Paste Effect")
    }

    func pasteEffect(rowIndex: Int, startMS: Int) {
        document.beginCommandBatch("Paste")
        defer { document.endCommandBatch() }
        // B99: pick up clipboard data written by a previous session
        // (or another device via Universal Clipboard) just before a
        // paste, so the user doesn't have to copy again post-launch.
        if clipboardEntries.isEmpty { syncClipboardFromPasteboard() }
        guard !clipboardEntries.isEmpty else { return }
        guard rowIndex >= 0 && rowIndex < rows.count else { return }
        // B14 paste-by-cell: with exactly one clipboard entry AND an
        // active timing cell bracketing `startMS`, stretch the
        // pasted effect to fill the cell rather than preserving the
        // copied duration. Matches desktop's "paste respects the
        // selected cell" semantic — the cell is defined by the
        // active timing track's marks. Multi-entry clipboards fall
        // through to the relative-offset layout (B98) since "fill
        // this cell with N effects" has no obvious extension.
        // Gated on the Paste Mode preference (By Cell default —
        // absent key reads as enabled, preserving the pre-toggle
        // behavior); By Time skips the stretch and falls through.
        let pasteByCell = UserDefaults.standard.object(forKey: "pasteByCell") == nil
            || UserDefaults.standard.bool(forKey: "pasteByCell")
        if pasteByCell,
           clipboardEntries.count == 1,
           let entry = clipboardEntries.first,
           rows[rowIndex].timing == nil,
           let cell = activeTimingCell(forMS: startMS) {
            let targetStart = cell.startMS
            let targetEnd = min(cell.endMS, sequenceDurationMS)
            if targetEnd > targetStart {
                undoManager.beginUndoGrouping()
                let newIdx = addEffectWithSettings(rowIndex: rowIndex,
                                                     name: entry.name,
                                                     settings: entry.settings,
                                                     palette: entry.palette,
                                                     startMS: targetStart,
                                                     endMS: targetEnd)
                undoManager.endUndoGrouping()
                undoManager.setActionName("Paste Effect in Cell")
                // Auto-select the freshly-pasted effect so the
                // inspector opens immediately.
                if newIdx >= 0 {
                    selectEffect(rowIndex: rowIndex, effectIndex: newIdx)
                }
                return
            }
        }

        // Single-paste: select the one effect on commit. Multi-paste:
        // capture the first successful (row, index) pair and select
        // that anchor — users almost always paste intending to
        // continue editing the primary entry.
        var anchorRow: Int = -1
        var anchorIdx: Int = -1
        undoManager.beginUndoGrouping()
        for entry in clipboardEntries {
            let targetRow = rowIndex + entry.rowOffset
            if targetRow < 0 || targetRow >= rows.count { continue }
            // Skip timing rows — pasting effects there isn't meaningful.
            if rows[targetRow].timing != nil { continue }
            let targetStart = startMS + entry.startOffsetMS
            let targetEnd = min(startMS + entry.endOffsetMS, sequenceDurationMS)
            guard targetEnd > targetStart else { continue }
            let newIdx = addEffectWithSettings(rowIndex: targetRow, name: entry.name,
                                                 settings: entry.settings,
                                                 palette: entry.palette,
                                                 startMS: targetStart, endMS: targetEnd)
            if newIdx >= 0, anchorRow < 0 {
                anchorRow = targetRow
                anchorIdx = newIdx
            }
        }
        undoManager.endUndoGrouping()
        undoManager.setActionName(clipboardEntries.count > 1
                                    ? "Paste \(clipboardEntries.count) Effects"
                                    : "Paste Effect")
        if anchorRow >= 0 {
            selectEffect(rowIndex: anchorRow, effectIndex: anchorIdx)
        }
    }

    /// #5064 — true iff the clipboard carries the absolute copy-time
    /// placement needed by "Paste at Original Time". Clipboards
    /// written before this field (or via a cell-stretch path) lack it.
    var clipboardHasOriginalTime: Bool {
        if clipboardEntries.isEmpty { syncClipboardFromPasteboard() }
        return clipboardEntries.first?.anchorAbsStartMS != nil
            && clipboardEntries.first?.anchorAbsRow != nil
    }

    /// #5064 — paste each clipboard entry back at the exact absolute
    /// (row, ms) it was copied from, ignoring the play head and any
    /// paste-by-cell stretch. Each entry's absolute target is
    /// `anchorAbsRow + rowOffset` / `anchorAbsStartMS + startOffsetMS`.
    /// Overlap handling matches `pasteEffect`: the per-effect add path
    /// silently skips a target whose range isn't clear (desktop only
    /// pastes into a clear range too). Single undo group.
    func pasteAtOriginalTime() {
        document.beginCommandBatch("Paste")
        defer { document.endCommandBatch() }
        if clipboardEntries.isEmpty { syncClipboardFromPasteboard() }
        guard !clipboardEntries.isEmpty,
              let baseRow = clipboardEntries.first?.anchorAbsRow,
              let baseStart = clipboardEntries.first?.anchorAbsStartMS else { return }
        var anchorRow = -1
        var anchorIdx = -1
        undoManager.beginUndoGrouping()
        for entry in clipboardEntries {
            let targetRow = baseRow + entry.rowOffset
            if targetRow < 0 || targetRow >= rows.count { continue }
            if rows[targetRow].timing != nil { continue }
            let targetStart = baseStart + entry.startOffsetMS
            let targetEnd = min(baseStart + entry.endOffsetMS, sequenceDurationMS)
            guard targetEnd > targetStart else { continue }
            let newIdx = addEffectWithSettings(rowIndex: targetRow, name: entry.name,
                                                 settings: entry.settings,
                                                 palette: entry.palette,
                                                 startMS: targetStart, endMS: targetEnd)
            if newIdx >= 0, anchorRow < 0 {
                anchorRow = targetRow
                anchorIdx = newIdx
            }
        }
        undoManager.endUndoGrouping()
        undoManager.setActionName(clipboardEntries.count > 1
                                    ? "Paste \(clipboardEntries.count) Effects at Original Time"
                                    : "Paste Effect at Original Time")
        if anchorRow >= 0 {
            selectEffect(rowIndex: anchorRow, effectIndex: anchorIdx)
        }
    }

    /// B53/B54 follow-up — paste the clipboard at the given row,
    /// auto-inserting layers when the clipboard spans more rows
    /// than the destination element currently has. Mirrors desktop
    /// `EffectsGrid::PasteModelEffectsWithLayers` (PR #6363): copy a
    /// multi-layer model, paste at another model with fewer layers,
    /// and the destination grows to fit. Uses `playPositionMS` as
    /// the time anchor — same convention as ⌘V.
    func pasteAtRow(rowIndex: Int) {
        document.beginCommandBatch("Paste")
        defer { document.endCommandBatch() }
        if clipboardEntries.isEmpty { syncClipboardFromPasteboard() }
        guard !clipboardEntries.isEmpty,
              rowIndex >= 0, rowIndex < rows.count else { return }

        let maxRowOffset = clipboardEntries.map { $0.rowOffset }.max() ?? 0
        if maxRowOffset > 0,
           let destModel = document.rowModelName(at: Int32(rowIndex)) as String?,
           !destModel.isEmpty {
            // Count consecutive rows after `rowIndex` that still
            // belong to the destination model. Submodels of the same
            // parent share `rowModelName` so they're counted in this
            // trail — desktop's smart-paste does the same.
            var existingTrail = 0
            var probe = rowIndex + 1
            while probe < rows.count,
                  ((document.rowModelName(at: Int32(probe)) as String?) ?? "") == destModel {
                existingTrail += 1
                probe += 1
            }
            let toInsert = maxRowOffset - existingTrail
            if toInsert > 0 {
                _ = insertLayersBelow(rowIndex: rowIndex, count: toInsert)
            }
        }

        pasteEffect(rowIndex: rowIndex, startMS: playPositionMS)
    }

    // MARK: - Lock / Disable

    func toggleLockSelected() {
        guard let sel = selectedEffect else { return }
        toggleLock(rowIndex: sel.rowIndex, effectIndex: sel.effectIndex)
    }

    func toggleLock(rowIndex: Int, effectIndex: Int) {
        let nowLocked = document.effectIsLocked(inRow: Int32(rowIndex), at: Int32(effectIndex))
        document.setEffectLocked(!nowLocked, inRow: Int32(rowIndex), at: Int32(effectIndex))
        undoManager.registerUndo(withTarget: self) { vm in
            vm.toggleLock(rowIndex: rowIndex, effectIndex: effectIndex)
        }
        undoManager.setActionName(nowLocked ? "Unlock Effect" : "Lock Effect")
        reloadRows()
    }

    func toggleDisableSelected() {
        guard let sel = selectedEffect else { return }
        toggleDisable(rowIndex: sel.rowIndex, effectIndex: sel.effectIndex)
    }

    func toggleDisable(rowIndex: Int, effectIndex: Int) {
        let nowDisabled = document.effectIsRenderDisabled(inRow: Int32(rowIndex), at: Int32(effectIndex))
        document.setEffectRenderDisabled(!nowDisabled, inRow: Int32(rowIndex), at: Int32(effectIndex))
        renderEffectAndTrack(rowIndex: rowIndex, effectIndex: effectIndex)
        undoManager.registerUndo(withTarget: self) { vm in
            vm.toggleDisable(rowIndex: rowIndex, effectIndex: effectIndex)
        }
        undoManager.setActionName(nowDisabled ? "Enable Effect" : "Disable Effect")
        reloadRows()
    }

    func isEffectLocked(rowIndex: Int, effectIndex: Int) -> Bool {
        document.effectIsLocked(inRow: Int32(rowIndex), at: Int32(effectIndex))
    }

    func isEffectRenderDisabled(rowIndex: Int, effectIndex: Int) -> Bool {
        document.effectIsRenderDisabled(inRow: Int32(rowIndex), at: Int32(effectIndex))
    }

    func selectPaletteEffect(_ name: String) {
        selectedPaletteEffect = (selectedPaletteEffect == name) ? nil : name
    }

    func loadAvailableEffects() {
        availableEffects = document.availableEffectNames().filter { !$0.isEmpty }
    }

    // MARK: - Waveform

    /// Roughly one min/max bucket per 2 pixels of rendered timeline. At
    /// `pixelsPerMS == 0.01` (start-zoomed-out) a 5-minute sequence is
    /// ~3k pixels -> ~1500 buckets; at `pixelsPerMS == 1.0` the same
    /// sequence is 300k pixels -> ~150k buckets. The bridge clamps
    /// `samplesPerBucket >= 1`, so asking for more buckets than raw
    /// audio samples is self-limiting.
    private static let waveformPixelsPerBucket: CGFloat = 2
    private static let waveformMinSamples: Int = 2000
    private static let waveformMaxSamples: Int = 400_000

    private func targetWaveformSamples(pixelsPerMS: CGFloat) -> Int {
        guard sequenceDurationMS > 0, pixelsPerMS > 0 else {
            return Self.waveformMinSamples
        }
        let width = CGFloat(sequenceDurationMS) * pixelsPerMS
        let ideal = Int((width / Self.waveformPixelsPerBucket).rounded())
        return max(Self.waveformMinSamples,
                   min(Self.waveformMaxSamples, ideal))
    }

    /// A7: run Apple's SNClassifySoundRequest over the audio track
    /// and populate `soundClasses`. Synchronous — a 3–4 minute track
    /// takes a couple of seconds on modern Apple Silicon. Idempotent.
    func classifySound() {
        guard hasAudio else { return }
        if isClassifyingSound { return }
        isClassifyingSound = true
        defer { isClassifyingSound = false }
        let dict = document.classifySound() as? [String: [NSNumber]] ?? [:]
        soundClassTimeStep = document.lastClassificationTimeStep
        var result: [String: [Float]] = [:]
        for (key, numbers) in dict {
            result[key] = numbers.map { $0.floatValue }
        }
        soundClasses = result
    }

    /// A7: linear-interpolated confidence lookup for the currently
    /// selected class at a given absolute track time (ms). Returns 1.0
    /// when no class is selected so the waveform passes through
    /// unchanged.
    func soundClassGate(atMS ms: Int) -> Float {
        guard let key = selectedSoundClass, let arr = soundClasses[key], !arr.isEmpty else {
            return 1.0
        }
        let step = max(0.001, Float(soundClassTimeStep))
        let t = Float(ms) / (step * 1000.0)
        let i0 = max(0, min(arr.count - 1, Int(floor(t))))
        let i1 = max(0, min(arr.count - 1, i0 + 1))
        let frac = t - Float(i0)
        return arr[i0] + (arr[i1] - arr[i0]) * max(0, min(1, frac))
    }

    /// A2: compute percussive onsets via the bridge's spectral-flux
    /// detector. Idempotent — skips the work if already computed for
    /// this sequence. Synchronous; 3–4 minute tracks finish in tens
    /// of milliseconds on modern iPad hardware, so the main-thread
    /// stall is imperceptible. (A `Task.detached` pass would need a
    /// Sendable bridge — cross that bridge later if profiling shows
    /// the block.)
    func computeOnsets(force: Bool = false) {
        guard hasAudio else { return }
        if isComputingOnsets { return }
        if onsetsComputed && !force { return }
        isComputingOnsets = true
        let arr = (document.detectOnsets(sensitivity: 1.5) as [NSNumber])
        onsetTimesMS = arr.map { $0.intValue }
        onsetsComputed = true
        isComputingOnsets = false
    }

    /// A2: toggle the onset-overlay on the waveform strip. First
    /// activation kicks off the detector if it hasn't run yet.
    func toggleShowOnsets() {
        showOnsets.toggle()
        if showOnsets && !onsetsComputed {
            computeOnsets()
        }
    }

    /// A9: detect chord progression + estimated key. Returns
    /// `(key, chords: [(startMS, endMS, name)])`. Synchronous —
    /// a 4-minute track finishes in well under a second.
    func detectChords() -> (key: String, chords: [(Int, Int, String)]) {
        guard hasAudio else { return ("", []) }
        let dict = document.detectChords() as? [String: Any] ?? [:]
        let key = (dict["key"] as? String) ?? ""
        let raw = (dict["chords"] as? [[String: Any]]) ?? []
        let chords: [(Int, Int, String)] = raw.compactMap { d in
            guard let s = (d["startMS"] as? NSNumber)?.intValue,
                  let e = (d["endMS"] as? NSNumber)?.intValue,
                  let n = d["name"] as? String else { return nil }
            return (s, e, n)
        }
        return (key, chords)
    }

    /// A9: create a variable timing track labelled with chord names
    /// at the detected segment boundaries. Track name carries the
    /// key so users can tell auto-generated tracks apart. Each mark's
    /// label is the chord name, matching the existing lyric / phoneme
    /// labelled-mark idiom so chord names render directly in the
    /// timeline.
    @discardableResult
    func generateChordTimingTrack() -> Int? {
        guard hasAudio else { return nil }
        let result = detectChords()
        if result.chords.isEmpty { return nil }
        let name = result.key.isEmpty
            ? "Chords"
            : "Chords in \(result.key)"
        // One undo step, which also takes the marks added below.
        guard performCoreUndoableEdit("Add Chord Timing Track", { document.addTimingTrackNamed(name) }) else { return nil }
        reloadRows()
        guard let rowIdx = rows.lastIndex(where: {
            guard let t = $0.timing else { return false }
            return t.elementName == name || t.elementName.hasPrefix(name + "_")
        }) else { return nil }
        let duration = sequenceDurationMS
        for (startMS, endMS, chordName) in result.chords {
            let s = max(0, startMS)
            let e = min(duration, endMS)
            if e <= s { continue }
            _ = document.addTimingMark(atRow: Int32(rowIdx),
                                        startMS: Int32(s),
                                        endMS: Int32(e),
                                        label: chordName)
        }
        reloadRows()
        return rowIdx
    }

    /// A8: ensure HTDemucs stem data is cached on the AudioManager
    /// for the current audio, triggering the first-run install flow
    /// if needed. `filter` is the filter the user tapped — we stash
    /// it as `stemsPendingFilter` so the UI can switch to it once
    /// separation finishes. Returns immediately after phase
    /// transition; subsequent callbacks drive the rest of the flow.
    func prepareStems(for filter: WaveformFilter) {
        guard hasAudio else { return }
        stemsPendingFilter = filter
        if stemsAvailable {
            applyPendingStemFilter()
            return
        }
        if stemsPhase != .idle { return }
        if let existing = document.findInstalledStemModelPath() {
            runStemSeparation(with: existing)
        } else {
            stemsPhase = .pickingRoot
        }
    }

    /// A8: user picked an install root in the sheet — kick off the
    /// download.
    func commitStemsInstall(toRoot root: String) {
        stemsInstallRoot = root
        stemsPhase = .downloading
        stemsProgressPct = 0
        let doc = document
        doc.installStemModel(toRoot: root,
                              progress: { [weak self] pct in
            // Bridge documents these callbacks fire on the main queue.
            MainActor.assumeIsolated {
                self?.stemsProgressPct = Int(pct)
            }
        },
                              completion: { [weak self] installedPath in
            MainActor.assumeIsolated {
                guard let self = self else { return }
                if let path = installedPath, !path.isEmpty {
                    self.runStemSeparation(with: path)
                } else {
                    self.stemsPhase = .idle
                    self.stemsPendingFilter = nil
                    self.stemsInstallRoot = nil
                }
            }
        })
    }

    /// A8: user cancelled the install picker.
    func cancelStemsInstall() {
        stemsPhase = .idle
        stemsPendingFilter = nil
        stemsInstallRoot = nil
        stemsProgressPct = 0
    }

    /// A8: kicks off stem separation. The bridge dispatches CoreML
    /// to a background queue internally; all callbacks here fire on
    /// the main queue, so we stay on the main actor.
    private func runStemSeparation(with modelPath: String) {
        stemsPhase = .separating
        stemsProgressPct = 0
        document.runStemSeparation(atPath: modelPath,
                                    progress: { [weak self] pct in
            MainActor.assumeIsolated {
                self?.stemsProgressPct = Int(pct)
            }
        },
                                    completion: { [weak self] ok in
            MainActor.assumeIsolated {
                guard let self = self else { return }
                if ok {
                    self.stemsAvailable = true
                    self.stemsPhase = .ready
                    self.applyPendingStemFilter()
                } else {
                    self.stemsPhase = .idle
                    self.stemsPendingFilter = nil
                }
            }
        })
    }

    private func applyPendingStemFilter() {
        guard let f = stemsPendingFilter else { return }
        stemsPendingFilter = nil
        waveformFilter = f
        // Reset the phase ribbon once the user sees the stem.
        stemsPhase = .idle
    }

    /// A6: toggle spectrogram view mode. First activation kicks the
    /// bridge's STFT so subsequent redraws just resample the cached
    /// magnitude buffer into a viewport-sized BGRA.
    func toggleShowSpectrogram() {
        showSpectrogram.toggle()
        if showSpectrogram && !spectrogramReady {
            spectrogramReady = document.ensureSpectrogramComputed()
            if !spectrogramReady {
                showSpectrogram = false
            }
        }
    }

    /// A6: fetch a rendered BGRA spectrogram image for the given
    /// time range at the given pixel size. Returns nil if the bridge
    /// doesn't have a spectrogram cached.
    func spectrogramBGRA(fromMS: Int, toMS: Int, width: Int, height: Int) -> Data? {
        guard spectrogramReady else { return nil }
        return document.spectrogramBGRA(fromMS: fromMS, toMS: toMS,
                                         width: Int32(width), height: Int32(height)) as Data?
    }

    /// A5: compute pitch contour via the bridge's FFT-ACF detector.
    /// Synchronous; a 4-minute track takes a second or so. Idempotent.
    func computePitchContour(force: Bool = false) {
        guard hasAudio else { return }
        if isComputingPitch { return }
        if pitchComputed && !force { return }
        isComputingPitch = true
        defer { isComputingPitch = false }
        guard let data = document.detectPitchContour() else {
            pitchContour = []
            pitchComputed = true
            return
        }
        let count = data.count / MemoryLayout<Float>.size
        var floats = [Float](repeating: 0, count: count)
        floats.withUnsafeMutableBufferPointer { buf in
            _ = data.copyBytes(to: buf)
        }
        pitchContour = floats
        pitchComputed = true
    }

    /// A5: toggle the pitch overlay. First activation computes the
    /// contour if needed.
    func toggleShowPitchContour() {
        showPitchContour.toggle()
        if showPitchContour && !pitchComputed {
            computePitchContour()
        }
    }

    /// A4: detect tempo + beat positions. Returns (bpm, confidence,
    /// beatMS). Synchronous; autocorrelation over a 4-minute track is
    /// comfortably sub-second on modern iPad hardware.
    func detectTempo() -> (bpm: Float, confidence: Float, beats: [Int]) {
        guard hasAudio else { return (0, 0, []) }
        let dict = document.detectTempo() as? [String: Any] ?? [:]
        let bpm = (dict["bpm"] as? NSNumber)?.floatValue ?? 0
        let conf = (dict["confidence"] as? NSNumber)?.floatValue ?? 0
        let beats = (dict["beats"] as? [NSNumber])?.map { $0.intValue } ?? []
        return (bpm, conf, beats)
    }

    /// A4: create a fixed timing track populated with marks at each
    /// detected beat. Track name carries the detected BPM so users
    /// can tell auto-generated tracks from hand-placed ones at a
    /// glance. Each mark is 20 ms wide (matches the onset track).
    @discardableResult
    func generateTempoTimingTrack() -> Int? {
        guard hasAudio else { return nil }
        let result = detectTempo()
        if result.beats.isEmpty { return nil }
        let name = "Tempo (\(Int(result.bpm.rounded())) BPM)"
        // One undo step, which also takes the marks added below.
        guard performCoreUndoableEdit("Add Tempo Timing Track", { document.addTimingTrackNamed(name) }) else { return nil }
        reloadRows()
        guard let rowIdx = rows.lastIndex(where: {
            guard let t = $0.timing else { return false }
            return t.elementName == name || t.elementName.hasPrefix(name + "_")
        }) else { return nil }
        let duration = sequenceDurationMS
        // Back-to-back marks: each beat region runs to the next beat
        // (last one to track end) so effects can snap to the full
        // bar segment.
        for (i, ms) in result.beats.enumerated() {
            let start = max(0, ms)
            let end = i + 1 < result.beats.count
                ? min(duration, result.beats[i + 1])
                : duration
            if end <= start { continue }
            _ = document.addTimingMark(atRow: Int32(rowIdx),
                                        startMS: Int32(start),
                                        endMS: Int32(end),
                                        label: "")
        }
        reloadRows()
        return rowIdx
    }

    /// A2: create a new variable timing track populated with marks at
    /// each detected onset. Marks are labelled empty (plain timing
    /// marks, not lyric words) and given a 20 ms nominal width so the
    /// existing overlap check doesn't reject adjacent onsets. Returns
    /// the row index of the new track, or nil if nothing was created.
    @discardableResult
    func generateTimingTrackFromOnsets(name: String = "Onsets") -> Int? {
        guard hasAudio else { return nil }
        if !onsetsComputed {
            // Synchronous fallback — the user just asked for this and
            // expects marks to appear. Still fast on modern iPads.
            let arr = (document.detectOnsets(sensitivity: 1.5) as [NSNumber])
            onsetTimesMS = arr.map { $0.intValue }
            onsetsComputed = true
        }
        if onsetTimesMS.isEmpty { return nil }
        // One undo step, which also takes the marks added below.
        guard performCoreUndoableEdit("Add Onset Timing Track", { document.addTimingTrackNamed(name) }) else { return nil }
        reloadRows()
        // The bridge's addTimingTrackNamed auto-uniquifies the name
        // on collision. Look up by prefix match, preferring the last
        // row that matches — the new track is the most recent one.
        guard let rowIdx = rows.lastIndex(where: {
            guard let t = $0.timing else { return false }
            return t.elementName == name || t.elementName.hasPrefix(name + "_")
        }) else { return nil }
        let duration = sequenceDurationMS
        // Back-to-back marks: each region runs from one onset to the
        // next (last one to track end).
        for (i, ms) in onsetTimesMS.enumerated() {
            let start = max(0, ms)
            let end = i + 1 < onsetTimesMS.count
                ? min(duration, onsetTimesMS[i + 1])
                : duration
            if end <= start { continue }
            _ = document.addTimingMark(atRow: Int32(rowIdx),
                                        startMS: Int32(start),
                                        endMS: Int32(end),
                                        label: "")
        }
        reloadRows()
        return rowIdx
    }

    func loadWaveform(startMS: Int, endMS: Int, numSamples: Int = 2000) {
        guard hasAudio else { return }
        guard let data = document.waveformData(fromMS: Int(startMS),
                                                toMS: Int(endMS),
                                                numSamples: Int32(numSamples),
                                                filterType: Int32(waveformFilter.rawValue),
                                                lowNote: Int32(customBandLowNote),
                                                highNote: Int32(customBandHighNote)) else { return }

        let count = data.count / MemoryLayout<Float>.size
        var floats = [Float](repeating: 0, count: count)
        floats.withUnsafeMutableBufferPointer { buf in
            _ = data.copyBytes(to: buf)
        }
        // A7: if a sound class is selected, multiply each bucket's
        // min/max/rms triplet by the class's confidence at the bucket
        // midpoint so the waveform visually collapses where the
        // selected class isn't present.
        if selectedSoundClass != nil, !soundClasses.isEmpty {
            let buckets = count / 3
            if buckets > 0 {
                let rangeMS = endMS - startMS
                for i in 0..<buckets {
                    let midMS = startMS + rangeMS * i / buckets
                    let gain = soundClassGate(atMS: midMS)
                    floats[i*3]   *= gain
                    floats[i*3+1] *= gain
                    floats[i*3+2] *= gain
                }
            }
        }
        waveformPeaks = floats
        waveformStartMS = startMS
        waveformEndMS = endMS
        waveformSampleCount = numSamples
    }

    /// B41: re-read the waveform for the currently-cached range +
    /// sample count, using whatever `waveformFilter` is now. Used
    /// by the `didSet` observer on the filter property.
    private func reloadWaveformCurrent() {
        guard hasAudio, waveformSampleCount > 0 else { return }
        let startMS = waveformStartMS
        let endMS = waveformEndMS > 0 ? waveformEndMS : sequenceDurationMS
        loadWaveform(startMS: startMS, endMS: endMS,
                      numSamples: waveformSampleCount)
        syncPlaybackToWaveformFilter()
    }

    /// Every note range means filtering the whole song, so wait for a
    /// slider drag to settle instead of filtering at each step.
    private func scheduleCustomBandReload() {
        customBandReloadTask?.cancel()
        guard waveformFilter == .custom else { return }
        customBandReloadTask = Task { @MainActor [weak self] in
            try? await Task.sleep(nanoseconds: 250_000_000)
            guard let self, !Task.isCancelled, self.waveformFilter == .custom else { return }
            self.reloadWaveformCurrent()
        }
    }

    /// B43: refresh `altAudioTrackNames` and `activeWaveformTrack`
    /// from the bridge. Called after every sequence load.
    func reloadAltTracks() {
        let count = Int(document.altTrackCount())
        altAudioTrackNames = (0..<count).map {
            document.altTrackDisplayName(at: $0)
        }
        activeWaveformTrack = Int(document.activeWaveformTrack())
        if activeWaveformTrack >= count { activeWaveformTrack = -1 }
    }

    /// B43: switch the waveform display source. -1 = main; 0..N-1 =
    /// alt track. Reloads the waveform peaks for the current view
    /// range. Playback follows the selection and keeps playing, as on
    /// desktop.
    func setActiveWaveformTrack(_ index: Int) {
        guard hasAudio else { return }
        let clamped = (index < -1 || index >= altAudioTrackNames.count) ? -1 : index
        guard clamped != activeWaveformTrack else { return }
        // Park the transport before the audio underneath it changes, then
        // seek the newly selected track to the current position — otherwise
        // the new stem would resume from wherever it happened to be left.
        let wasPlaying = isPlaying
        let stopAtMS = playbackStopAtMS
        if wasPlaying { pause() }
        endAudioScrub()
        document.setActiveWaveformTrack(clamped)
        activeWaveformTrack = clamped
        placeAudio(atMS: playPositionMS)
        reloadWaveformCurrent()
        if wasPlaying {
            play()
            playbackStopAtMS = stopAtMS
        }
    }

    /// Route the current `waveformFilter` through `AudioManager::
    /// SwitchTo` so playback plays the filtered / stem signal, not
    /// the raw audio. The bridge internally dispatches SwitchTo to
    /// a global queue, so this call returns immediately and the
    /// filter-cache build + PCM memcpy run in the background.
    private func syncPlaybackToWaveformFilter() {
        guard hasAudio else { return }
        document.applyPlaybackFilter(
            type: Int32(waveformFilter.rawValue),
            lowNote: Int32(customBandLowNote),
            highNote: Int32(customBandHighNote))
    }

    /// Re-sample the waveform when zoom changes enough that the current
    /// peak array no longer gives ~1 bucket per couple of pixels. Runs
    /// debounced so a continuous pinch gesture only does a single reload
    /// at the end.
    func refreshWaveformForZoom(pixelsPerMS: CGFloat) {
        guard hasAudio, isSequenceLoaded else { return }
        let target = targetWaveformSamples(pixelsPerMS: pixelsPerMS)
        // Skip if the current buffer is already within 1.5x of the target
        // in either direction -- the polygon will still look fine after
        // the x-scale stretch.
        if waveformSampleCount > 0 {
            let ratio = Double(target) / Double(max(1, waveformSampleCount))
            if ratio > 0.66 && ratio < 1.5 { return }
        }
        waveformReloadTask?.cancel()
        let startMS = waveformStartMS
        let endMS = waveformEndMS > 0 ? waveformEndMS : sequenceDurationMS
        waveformReloadTask = Task { @MainActor [weak self] in
            try? await Task.sleep(nanoseconds: 120_000_000) // 120ms debounce
            guard let self, !Task.isCancelled else { return }
            self.loadWaveform(startMS: startMS, endMS: endMS, numSamples: target)
        }
    }

    // MARK: - Rows

    // MARK: - Effect Symbols

    /// One reusable effect definition stored in the sequence. Editing any
    /// linked effect rewrites the symbol and every sibling linked to it.
    struct EffectSymbolInfo: Identifiable, Equatable {
        let id: String
        let name: String
        let effectType: String
        let linkedCount: Int
    }

    func effectSymbols() -> [EffectSymbolInfo] {
        document.effectSymbols().compactMap { entry in
            let d = entry as NSDictionary
            guard let id = d["id"] as? String, let name = d["name"] as? String else { return nil }
            return EffectSymbolInfo(id: id,
                                     name: name,
                                     effectType: d["effectType"] as? String ?? "",
                                     linkedCount: (d["linkedCount"] as? NSNumber)?.intValue ?? 0)
        }
    }

    /// Effects the symbol ops act on — the multi-selection when there is one,
    /// otherwise the single selected effect. Mirrors desktop, which folds the
    /// right-clicked effect into the selection.
    private var symbolOpTargets: [EffectSelection] {
        if selectedEffects.count > 1 { return Array(selectedEffects) }
        if let one = selectedEffect { return [one] }
        return []
    }

    var selectionHasSymbolLink: Bool {
        symbolOpTargets.contains {
            document.effectIsLinkedToSymbol(inRow: Int32($0.rowIndex), at: Int32($0.effectIndex))
        }
    }

    /// Capture everything a link/unlink can change, so undo can put it back.
    private func captureForSymbolUndo(_ sel: EffectSelection)
        -> (row: Int32, idx: Int32, type: String, settings: String, palette: String, symbolId: String) {
        let row = Int32(sel.rowIndex), idx = Int32(sel.effectIndex)
        return (row, idx,
                document.effectName(forRow: row, at: idx),
                document.effectSettingsString(forRow: row, at: idx),
                document.effectPaletteString(forRow: row, at: idx),
                document.linkedSymbolId(inRow: row, at: idx))
    }

    private func registerSymbolUndo(
        _ before: (row: Int32, idx: Int32, type: String, settings: String, palette: String, symbolId: String)
    ) {
        undoManager.registerUndo(withTarget: self) { vm in
            _ = vm.document.restoreEffect(inRow: before.row, at: before.idx,
                                           type: before.type,
                                           settings: before.settings,
                                           palette: before.palette,
                                           symbolId: before.symbolId)
            vm.renderEffectAndTrack(rowIndex: Int(before.row), effectIndex: Int(before.idx))
            vm.reloadRows()
            vm.refreshSelectedEffectSettings()
            vm.inspectorRevision &+= 1
        }
    }

    /// Create a symbol from the selected effect and link that effect to it.
    /// Returns nil on success, or a message when the name is empty/taken.
    func createSymbolFromSelectedEffect(named name: String) -> String? {
        guard let sel = selectedEffect else { return "Select a single effect first." }
        let trimmed = name.trimmingCharacters(in: .whitespacesAndNewlines)
        if trimmed.isEmpty { return "Symbol name cannot be empty." }
        guard performCoreUndoableEdit("Create Symbol", {
            document.createSymbolNamed(trimmed,
                                       fromEffectInRow: Int32(sel.rowIndex),
                                       at: Int32(sel.effectIndex)) != nil
        }) else {
            return "A symbol named “\(trimmed)” already exists."
        }
        reloadRows()
        return nil
    }

    /// Link every targeted effect to `symbolId`. Each effect takes the
    /// symbol's type, settings and palette (core `Effect::LinkToSymbol`).
    @discardableResult
    func linkSelectedEffectsToSymbol(id symbolId: String) -> Int {
        let targets = symbolOpTargets
        guard !targets.isEmpty else { return 0 }
        let actionName = targets.count > 1 ? "Link \(targets.count) Effects to Symbol" : "Link Effect to Symbol"
        undoManager.beginUndoGrouping()
        var n = 0
        for sel in targets {
            let render: (SequencerViewModel) -> Void = {
                $0.renderEffectAndTrack(rowIndex: sel.rowIndex, effectIndex: sel.effectIndex)
            }
            if performCoreUndoableEdit(actionName, refresh: render, {
                document.linkEffect(inRow: Int32(sel.rowIndex),
                                    at: Int32(sel.effectIndex),
                                    toSymbolId: symbolId)
            }) {
                render(self)
                n += 1
            }
        }
        undoManager.endUndoGrouping()
        if n > 0 {
            reloadRows()
            refreshSelectedEffectSettings()
            inspectorRevision &+= 1
        }
        return n
    }

    /// Break the link, leaving each effect with the settings it has now.
    @discardableResult
    func unlinkSelectedEffectsFromSymbol() -> Int {
        let targets = symbolOpTargets
        guard !targets.isEmpty else { return 0 }
        let actionName = targets.count > 1 ? "Unlink \(targets.count) Effects" : "Unlink Effect"
        undoManager.beginUndoGrouping()
        var n = 0
        for sel in targets {
            if performCoreUndoableEdit(actionName, {
                document.unlinkEffectFromSymbol(inRow: Int32(sel.rowIndex),
                                                at: Int32(sel.effectIndex))
            }) {
                n += 1
            }
        }
        undoManager.endUndoGrouping()
        if n > 0 { reloadRows() }
        return n
    }

    @discardableResult
    func renameEffectSymbol(id: String, to newName: String) -> Bool {
        let trimmed = newName.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty,
              performCoreUndoableEdit("Rename Symbol", { document.renameSymbolId(id, toName: trimmed) }) else { return false }
        reloadRows()
        return true
    }

    /// Delete a symbol; effects linked to it keep the settings they have.
    @discardableResult
    func deleteEffectSymbol(id: String) -> Bool {
        guard performCoreUndoableEdit("Delete Symbol", { document.deleteSymbolId(id) }) else { return false }
        reloadRows()
        return true
    }

    /// Desktop Tools ▸ "Convert All Symbols to Effects" — unlink everything and
    /// drop the symbol table so the sequence opens cleanly in older xLights.
    func convertAllSymbolsToEffects() -> (converted: Int, symbols: Int) {
        let d = performCoreUndoableEdit("Convert Symbols to Effects", { document.convertAllSymbolsToEffects() }) as NSDictionary
        reloadRows()
        return ((d["converted"] as? NSNumber)?.intValue ?? 0,
                (d["symbols"] as? NSNumber)?.intValue ?? 0)
    }

    /// Recompute how far the timeline reaches. Cheap (one bridge call that
    /// walks the effect layers), so it runs on load and whenever the
    /// sequence duration changes — not per frame.
    func refreshTimelineExtent() {
        timelineExtentMS = max(sequenceDurationMS, Int(document.maxEffectEndTimeMS()))
    }

    /// Single writer for `rows` — keeps the `timingRows`/`modelRows` partition
    /// in step with it. Assigning `rows` directly leaves the two stale.
    private func setRows(_ newRows: [RowInfo]) {
        rows = newRows
        timingRows = newRows.filter { $0.timing != nil }
        modelRows = newRows.filter { $0.timing == nil }
    }

    func reloadRows() {
        var newRows: [RowInfo] = []
        let count = Int(document.visibleRowCount())
        let timingIdxSet: Set<Int> = Set(
            (document.timingRowIndices() as [NSNumber]).map { $0.intValue }
        )

        for i in 0..<count {
            let idx = Int32(i)
            let rawDisplayName = document.rowDisplayName(at: idx)
            let layerIndex = Int(document.rowLayerIndex(at: idx))
            let isCollapsed = document.rowIsCollapsed(at: idx)
            let rowStrandIndex = Int(document.rowStrandIndex(at: idx))
            let rowNodeIndex = Int(document.rowNodeIndex(at: idx))
            let rowIsSubmodel = document.rowIsSubmodel(at: idx)

            let effectNames = document.effectNames(forRow: idx)
            let effectStarts = document.effectStartTimes(forRow: idx)
            let effectEnds = document.effectEndTimes(forRow: idx)

            var effects: [EffectInfo] = []
            for j in 0..<effectNames.count {
                let name = effectNames[j]
                let start = effectStarts[j].intValue
                let end = effectEnds[j].intValue
                effects.append(EffectInfo(id: j, name: name, startTimeMS: start, endTimeMS: end))
            }

            let timingInfo: TimingRowInfo?
            let displayName: String
            if timingIdxSet.contains(i) {
                let elementName = document.timingRowElementName(at: idx)
                let layerName = document.rowLayerName(at: idx)
                timingInfo = TimingRowInfo(
                    colorIndex: Int(document.timingRowColorIndex(at: idx)),
                    elementName: elementName,
                    layerName: layerName,
                    isActive: document.timingRowIsActive(at: idx)
                )
                // Timing rows don't always populate displayName (multi-layer
                // non-collapsed rows leave it blank on the C++ side), so
                // fall back to the element name for layer 0 and a layer
                // label for subsequent layers.
                if layerIndex == 0 {
                    displayName = rawDisplayName.isEmpty ? elementName : rawDisplayName
                } else if !layerName.isEmpty {
                    displayName = "[\(layerIndex + 1)] \(layerName)"
                } else {
                    displayName = "[\(layerIndex + 1)]"
                }
            } else {
                timingInfo = nil
                // Strand / node rows may have no assigned name; mirror
                // desktop's "Strand N" / "Node N" fallback (RowHeading.cpp:
                // 2035-2039) so the header reads sensibly instead of blank.
                if rawDisplayName.isEmpty && rowNodeIndex >= 0 {
                    displayName = "Node \(rowNodeIndex + 1)"
                } else if rawDisplayName.isEmpty && rowStrandIndex >= 0 {
                    displayName = "Strand \(rowStrandIndex + 1)"
                } else {
                    displayName = rawDisplayName
                }
            }

            let isToplevelModel = timingInfo == nil && layerIndex == 0
                && rowStrandIndex < 0 && rowNodeIndex < 0 && !rowIsSubmodel

            // Same gating the row heading applied inline, so the cached values
            // match what body used to compute per evaluation.
            let isSubLayer = layerIndex > 0
            let isNodeRow = rowNodeIndex >= 0
            let isModelGroup = !isSubLayer && !rowIsSubmodel
                && document.rowIsModelGroup(at: idx)
            let layerCount = isNodeRow ? 0 : Int(document.rowLayerCount(at: idx))
            let isElementCollapsed = !isSubLayer && !isNodeRow
                && document.rowIsElementCollapsed(at: idx)
            let canToggleSubmodels = !isSubLayer && !isNodeRow
                && document.rowHasSubmodels(at: idx)
            let canToggleNodes = !isSubLayer && rowStrandIndex >= 0
                && document.rowHasNodes(at: idx)
            let showsChildren = canToggleNodes
                ? document.rowShowsNodes(at: idx)
                : document.rowShowsSubmodels(at: idx)

            newRows.append(RowInfo(
                id: i,
                displayName: displayName,
                layerIndex: layerIndex,
                isCollapsed: isCollapsed,
                effects: effects,
                timing: timingInfo,
                isSubmodel: rowIsSubmodel,
                nestDepth: Int(document.rowNestDepth(at: idx)),
                strandIndex: rowStrandIndex,
                nodeIndex: rowNodeIndex,
                hasEffects: isToplevelModel && document.rowHasEffects(at: idx),
                tagColor: isToplevelModel ? document.rowTagColor(at: idx) : "",
                nodeMaskColor: isToplevelModel ? document.rowNodeMaskColor(at: idx) : "",
                isModelGroup: isModelGroup,
                layerCount: layerCount,
                isElementCollapsed: isElementCollapsed,
                canToggleSubmodels: canToggleSubmodels,
                canToggleNodes: canToggleNodes,
                showsChildren: showsChildren
            ))
        }

        setRows(newRows)
        // Overlay positions are display-row indices.
        if collab.role != .none { refreshCollabOverlay() }
    }
}

/// A single .xsq surfaced by the picker / batch render scanners.
/// `relativePath` is the path under the show folder, with forward slashes
/// (e.g. "Halloween 2026/skeleton.xsq"); `parentRelativePath` is just the
/// directory portion ("Halloween 2026", or "" for sequences at the root).
/// `modificationDate` is the xsq's mtime; `fseqModificationDate` is the
/// companion fseq's mtime at the path `batchRenderFseqPath(forXsq:)` would
/// write to (nil when the fseq doesn't exist).
struct SequenceEntry: Hashable, Identifiable {
    let fullPath: String
    let relativePath: String
    let modificationDate: Date?
    let fseqModificationDate: Date?
    var id: String { fullPath }
    var displayName: String {
        (relativePath as NSString).lastPathComponent
    }
    var parentRelativePath: String {
        let parent = (relativePath as NSString).deletingLastPathComponent
        return parent
    }

    /// True when an fseq exists and is at least as new as the xsq. False
    /// when the fseq is missing or older — i.e. the sequence needs a
    /// (re-)render before upload.
    var isFseqUpToDate: Bool {
        guard let fseq = fseqModificationDate else { return false }
        guard let xsq = modificationDate else { return true }
        return fseq >= xsq
    }

    /// Build a SequenceEntry by stat()ing a known xsq path. Used by the
    /// Recent rows in the picker so they can share `SequenceDatesLabel`
    /// with the show-folder scan results. `relativePath` falls back to the
    /// basename when the file isn't under any known show folder.
    static func stat(path: String, relativeTo showFolder: String? = nil) -> SequenceEntry {
        let url = URL(fileURLWithPath: path)
        let mtime = (try? url.resourceValues(forKeys: [.contentModificationDateKey]))?.contentModificationDate
        let fseqURL = URL(fileURLWithPath: batchRenderFseqPath(forXsq: path))
        let fseqMtime = (try? fseqURL.resourceValues(forKeys: [.contentModificationDateKey]))?.contentModificationDate
        let rel: String = {
            if let showFolder, !showFolder.isEmpty,
               path.hasPrefix(showFolder + "/") {
                return String(path.dropFirst(showFolder.count + 1))
            }
            return url.lastPathComponent
        }()
        return SequenceEntry(fullPath: path,
                              relativePath: rel,
                              modificationDate: mtime,
                              fseqModificationDate: fseqMtime)
    }
}

/// Recursive show-folder walker shared by the picker and the batch render
/// sheet. Skips directories named "Backup" (case-insensitive) and any
/// dot-folder so iOS / iCloud / xLights metadata doesn't clutter the list.
/// Returns entries sorted by relative path so subfolder mates cluster.
enum SequenceScanner {
    /// BR-1: `recursiveSubfolders` controls scope — `true` (default) walks the
    /// whole tree under the show folder; `false` lists only the show folder's
    /// own `.xsq` files (subfolders are not descended into).
    static func scan(showFolder: String, recursiveSubfolders: Bool = true) -> [SequenceEntry] {
        guard !showFolder.isEmpty else { return [] }
        let root = URL(fileURLWithPath: showFolder)
        let fm = FileManager.default
        var results: [SequenceEntry] = []
        var stack: [URL] = [root]
        while let dir = stack.popLast() {
            guard let children = try? fm.contentsOfDirectory(
                at: dir,
                includingPropertiesForKeys: [.isDirectoryKey, .contentModificationDateKey],
                options: [.skipsHiddenFiles]
            ) else { continue }
            for child in children {
                let name = child.lastPathComponent
                if name.hasPrefix(".") { continue }
                let resourceValues = try? child.resourceValues(forKeys: [.isDirectoryKey, .contentModificationDateKey])
                let isDir = resourceValues?.isDirectory ?? false
                if isDir {
                    if name.caseInsensitiveCompare("Backup") == .orderedSame { continue }
                    if recursiveSubfolders { stack.append(child) }
                } else if name.lowercased().hasSuffix(".xsq") {
                    let rel = relativePath(of: child, under: root)
                    let mtime = resourceValues?.contentModificationDate
                    let fseqPath = batchRenderFseqPath(forXsq: child.path)
                    let fseqURL = URL(fileURLWithPath: fseqPath)
                    let fseqMtime = (try? fseqURL.resourceValues(forKeys: [.contentModificationDateKey]))?.contentModificationDate
                    results.append(SequenceEntry(fullPath: child.path,
                                                  relativePath: rel,
                                                  modificationDate: mtime,
                                                  fseqModificationDate: fseqMtime))
                }
            }
        }
        results.sort { $0.relativePath.localizedStandardCompare($1.relativePath) == .orderedAscending }
        return results
    }

    private static func relativePath(of file: URL, under root: URL) -> String {
        let rootComps = root.standardizedFileURL.pathComponents
        let fileComps = file.standardizedFileURL.pathComponents
        guard fileComps.count > rootComps.count,
              Array(fileComps.prefix(rootComps.count)) == rootComps else {
            return file.lastPathComponent
        }
        return fileComps.dropFirst(rootComps.count).joined(separator: "/")
    }
}

extension XLSequenceDocument {
    /// Why the last render couldn't start, when the iPad is short of storage.
    var renderStorageProblem: String? {
        let needed = renderStorageNeeded()
        guard needed > 0 else { return nil }
        let size = { (bytes: UInt64) in
            ByteCountFormatter.string(fromByteCount: Int64(clamping: bytes), countStyle: .file)
        }
        return "Not enough free storage to render this sequence. It needs \(size(needed)) and this iPad has \(size(renderStorageAvailable())) free. Free up space in Settings > General > iPad Storage, then tap Render All."
    }
}
