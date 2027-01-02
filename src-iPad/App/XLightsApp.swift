import SwiftUI
import UIKit

/// F-5 — destroys any persisted scene sessions iPadOS would
/// otherwise restore from a previous launch. iPadOS 26's default
/// state restoration conflates geometry across our multiple
/// `WindowGroup`s — closing the main sequencer with a detached
/// preview open can result in the main coming back at a detached
/// pane's position/size on the next launch (see
/// `plans/phase-f-window-system.md` § F-5 carryover).
///
/// We do this in `configurationForConnecting`, not
/// `didFinishLaunchingWithOptions`, because the connecting
/// session is *itself* in `openSessions` at that early stage —
/// destroying it leaves iPadOS with no scene to display and the
/// app immediately exits ("Finished Running…" on first cold
/// launch, fine on the second). Skipping the actively-connecting
/// session preserves the main window while still wiping the
/// stale auxiliary sessions.
///
/// Tradeoff: the main window no longer remembers its size between
/// launches. Predictability wins — every launch starts at the
/// main WindowGroup's `.defaultSize`, which is a vastly better
/// experience than "small thumbnail surprise" on reopen.
class XLAppDelegate: NSObject, UIApplicationDelegate {
    private var didCleanStaleSessions = false

    func application(_ application: UIApplication,
                     configurationForConnecting connectingSceneSession: UISceneSession,
                     options: UIScene.ConnectionOptions) -> UISceneConfiguration {
        if !didCleanStaleSessions {
            didCleanStaleSessions = true
            let live = ObjectIdentifier(connectingSceneSession)
            for session in UIApplication.shared.openSessions
            where ObjectIdentifier(session) != live {
                UIApplication.shared.requestSceneSessionDestruction(
                    session, options: nil, errorHandler: nil)
            }
        }
        return UISceneConfiguration(name: nil,
                                     sessionRole: connectingSceneSession.role)
    }
}

@main
struct XLightsApp: App {
    @UIApplicationDelegateAdaptor(XLAppDelegate.self) private var appDelegate
    @State private var viewModel: SequencerViewModel
    @Environment(\.scenePhase) private var scenePhase

    init() {
        // Must initialize xLights core (sets FileUtils::GetResourcesDir) BEFORE
        // creating the view model, since SequencerViewModel constructs an
        // iPadRenderContext whose EffectManager needs the resources directory
        // to load effectmetadata JSON files.
        LaunchTiming.begin()
        XLiPadInit.initialize()
        XLDiagnosticUploader.shared.bootstrap()
        LaunchTiming.mark("uploader-bootstrap")
        // Constructing the view model builds XLSequenceDocument ->
        // iPadRenderContext -> EffectManager, which creates every effect and
        // parses ~57 effectmetadata JSON files off the bundle. All of it is on
        // the pre-first-frame path, so it is timed separately.
        let vm = SequencerViewModel()
        LaunchTiming.mark("viewmodel+effectmanager")
        // Desktop "Other ▸ Purge Download Cache at Startup" (default OFF).
        if UserDefaults.standard.bool(forKey: "purgeDownloadCacheAtStartup") {
            vm.purgeDownloadCache()
        }
        vm.startMemoryMonitoring()
        vm.startLayoutLockMonitoring()
        _viewModel = State(initialValue: vm)
        LaunchTiming.mark("app-init-done")
        // restorePersistedShowFolder is deliberately NOT called here.
        // It triggers ObtainAccessToURL + xlights_rgbeffects.xml parse +
        // model construction + per-model FileExists, all synchronous. When
        // the show folder lives in iCloud Drive that chain can wall-clock
        // past iOS's 20-second launch watchdog (0x8BADF00D), killing the
        // app before the first frame ever draws. The restore now runs from
        // ContentView's `.task` modifier so launch completes first.
    }

    var body: some Scene {
        WindowGroup("xLights", id: "sequencer") {
            ContentView()
                .environment(viewModel)
                .modifier(AutomationPromptModifier(viewModel: viewModel))
                // F-5: declare a content-size minimum so iPadOS is
                // forced to resize main up to at least this on
                // launch. Without it, iPadOS inherits the
                // last-active scene's size (often a detached
                // pane's small thumbnail) and main opens tiny in a
                // corner. The floor must fit the smallest supported
                // iPad portrait width (iPad Mini ~744 pt) — anything
                // larger forces content to overflow the screen edges
                // in portrait, clipping row headings and list views.
                .frame(minWidth: 700, minHeight: 700)
                // A file from outside goes to the open main window; iPadOS
                // makes a new one for each file otherwise. The windows below
                // have no `onOpenURL`, so they must not get one.
                .handlesExternalEvents(preferring: ["*"], allowing: ["*"])
        }
        .handlesExternalEvents(matching: ["*"])
        .windowResizability(.contentSize)
        .commands {
            XLSequencerCommands(viewModel: viewModel)
        }
        .onChange(of: scenePhase) { _, newPhase in
            switch newPhase {
            case .inactive:
                // Temporary suspension (app switcher, incoming call,
                // Control Center). Pause playback + scrub so the
                // frame timers and audio stop burning energy;
                // keep render state so returning to .active is
                // instant. `.background` follows if the app really
                // goes away — that's handled below.
                viewModel.quiesceForInactive()
            case .background:
                // May precede termination; iOS can kill the process
                // without further notice. Pause playback, stop scrub,
                // then abort the render and block briefly so worker
                // threads exit cleanly before the teardown race —
                // otherwise they crash mid-frame on freed
                // SequenceElements / SequenceData.
                XLDiagnosticUploader.shared.endCurrentSession()
                viewModel.automationSuspend()
                viewModel.shutdownForBackground()
            case .active:
                viewModel.automationPreferencesChanged()
                XLDiagnosticUploader.shared.beginCurrentSession()
                XLDiagnosticUploader.shared.kickoffOnForegroundReturn()
            @unknown default:
                break
            }
        }

        // F-1 — detachable House Preview. Opened via
        // `openWindow(id: "house-preview")` from the embedded
        // preview's controls overlay or the View menu. The scene
        // root flips `viewModel.housePreviewDetached` via its
        // onAppear / onDisappear so the embedded version in
        // SequencerView swaps for a dock placeholder while the
        // detached window is alive. Stage Manager on iPadOS 26
        // lets users drag this to an external display without us
        // routing screens directly.
        //
        // `WindowGroup` (not `Window`) because `Window` is macOS-
        // only. The Detach button on the embedded overlay is
        // suppressed when the placeholder is showing, which keeps
        // the WindowGroup from spawning a second instance.
        // iPadOS doesn't expose `.defaultLaunchBehavior(.suppressed)`
        // / `.restorationBehavior(.disabled)` (those are macOS-only),
        // so the "don't auto-restore detached scenes" behaviour is
        // implemented in the scene roots via a token check on
        // `onAppear`: an explicit user detach sets a token, the
        // detached scene's onAppear consumes it and proceeds;
        // absence of a token means the scene was system-restored
        // on launch and the root dismisses itself immediately. That
        // fixes the "relaunch restores the last-closed scene as
        // the main window's geometry" bug without losing genuine
        // user-opened scenes.

        WindowGroup("House Preview", id: "house-preview") {
            DetachedHousePreviewRoot()
                .environment(viewModel)
                .handlesExternalEvents(preferring: [], allowing: [])
        }
        .handlesExternalEvents(matching: [])
        .defaultSize(width: 560, height: 360)
        .windowResizability(.contentSize)

        // F-1 — detachable Model Preview. Same pattern as House.
        WindowGroup("Model Preview", id: "model-preview") {
            DetachedModelPreviewRoot()
                .environment(viewModel)
                .handlesExternalEvents(preferring: [], allowing: [])
        }
        .handlesExternalEvents(matching: [])
        .defaultSize(width: 420, height: 320)
        .windowResizability(.contentSize)

        // F-1c — detachable inspector tabs. Keyed by `InspectorTab`
        // so each of the four tabs (Effect / Colors / Blending /
        // Buffer) opens as its own scene window. Opening the same
        // tab twice focuses the existing window in Stage Manager.
        // The scene root flips an entry in
        // `viewModel.detachedInspectorTabs` so the embedded sidebar
        // swaps to a dock placeholder.
        WindowGroup(id: "inspector-tab", for: InspectorTab.self) { $tab in
            DetachedInspectorRoot(tab: tab ?? .effect)
                .environment(viewModel)
                .handlesExternalEvents(preferring: [], allowing: [])
        }
        .handlesExternalEvents(matching: [])
        .defaultSize(width: 380, height: 620)
        .windowResizability(.contentSize)

        // J-0 — Layout Editor scene. Opened from Tools → Edit Layout.
        // Same token-guarded auto-restore protection as the F-1
        // detached previews; see `LayoutEditorWindowRoot`.
        WindowGroup("Edit Layout", id: "layout-editor") {
            LayoutEditorWindowRoot()
                .environment(viewModel)
                .modifier(AutomationPromptModifier(viewModel: viewModel))
                .handlesExternalEvents(preferring: [], allowing: [])
        }
        .handlesExternalEvents(matching: [])
        .defaultSize(width: 1100, height: 720)
        .windowResizability(.contentSize)
    }
}

struct ContentView: View {
    @Environment(SequencerViewModel.self) var viewModel
    @Environment(\.scenePhase) private var scenePhase
    @Environment(\.dismissWindow) private var dismissWindow
    @Environment(\.openWindow) private var openWindow
    @State private var showFolderConfig = false

    @State private var showMediaManager = false

    /// This window among `viewModel.mainWindows`.
    @State private var windowID = UUID()

    private var isInFront: Bool { viewModel.mainWindows.front == windowID }

    // F-5 detach-state persistence. iPadOS's native scene restoration
    // is disabled (sessions destroyed at launch to avoid geometry
    // conflation), so we record which panes were detached at the
    // moment of main-close and re-open them explicitly on the next
    // launch. Flags persist across launches; geometry does not.
    @AppStorage("f5.houseDetachedOnClose")
    private var houseDetachedOnClose: Bool = false
    @AppStorage("f5.modelDetachedOnClose")
    private var modelDetachedOnClose: Bool = false
    @AppStorage("f5.inspectorTabsDetachedOnClose")
    private var inspectorTabsDetachedCSV: String = ""

    private var isReadyForStartupTip: Bool {
        viewModel.isShowFolderLoaded && !viewModel.isBusyLoading && viewModel.mainWindows.waitingURL == nil && scenePhase == .active
    }

    private var isUserBusy: Bool {
        viewModel.isPlaying || viewModel.isPaused || viewModel.isOutputting || viewModel.isScrubbing || viewModel.activeDrag != nil ||
            viewModel.layoutEditorOpen || viewModel.showFolderBackupInProgress || viewModel.showFolderBackupResult != nil
    }

    fileprivate static var isPresentingAnything: Bool {
        UIApplication.shared.connectedScenes
            .compactMap { $0 as? UIWindowScene }
            .filter { $0.activationState != .background }
            .flatMap(\.windows)
            .contains { $0.rootViewController?.presentedViewController != nil }
    }

    var body: some View {
        VStack(spacing: 0) {
            if viewModel.memoryWarning {
                MemoryWarningBanner()
            }
            if viewModel.isSequenceLoaded && viewModel.brokenMediaCount > 0 {
                MissingMediaBanner(
                    count: viewModel.brokenMediaCount,
                    onReview: { showMediaManager = true })
            }
            if let msg = viewModel.warningBannerMessage {
                FseqSkippedBanner(message: msg) {
                    viewModel.warningBannerMessage = nil
                }
            }
            if viewModel.isSequenceLoaded && viewModel.isReadOnly {
                ReadOnlyBanner { viewModel.saveAsRequestToken &+= 1 }
            }
            if let update = viewModel.showFileUpdate {
                ShowFileUpdateBanner(update: update,
                                     onReview: {
                                         if viewModel.reviewIncomingShowChanges() {
                                             viewModel.showFileMergeSheet = true
                                         }
                                     },
                                     onDismiss: { viewModel.showFileUpdate = nil })
            }
            if let offer = viewModel.collab.groupOfferToAnnounce {
                CollabGroupOfferBanner(offer: offer,
                                       onJoin: { viewModel.showJoinForGroupOffer() },
                                       onDismiss: { viewModel.collab.dismissedOfferId = offer.id })
            }
            AutomationAgentBar(viewModel: viewModel)
            if viewModel.collab.isVisible, let toast = viewModel.collab.rejectToast {
                CollabRejectBanner(toast: toast,
                                   onNewLayer: { viewModel.putRejectedOnNewLayer(toast) },
                                   onDismiss: { viewModel.collab.rejectToast = nil })
            }
            if viewModel.collab.isVisible, let notice = viewModel.collab.layoutNotice {
                CollabLayoutNoticeBanner(notice: notice,
                                         onDismiss: { viewModel.collab.layoutNotice = nil })
            }
            if viewModel.collab.isVisible, let notice = viewModel.collab.hostNotice {
                CollabLayoutNoticeBanner(notice: notice,
                                         onDismiss: { viewModel.collab.hostNotice = nil })
            }
            if viewModel.collab.isVisible, let ended = viewModel.collab.endNotice {
                CollabEndedBanner(message: ended,
                                  showSaveCopy: viewModel.collab.endedAsClient && viewModel.isSequenceLoaded
                                      && viewModel.collab.clientDocument,
                                  onSaveCopy: { viewModel.saveCollabCopy() },
                                  onDismiss: { viewModel.collab.endNotice = nil })
            }
            Group {
                if !viewModel.isShowFolderLoaded {
                    ShowFolderSetupView(showFolderConfig: $showFolderConfig)
                } else if !viewModel.isSequenceLoaded {
                    SequencePickerView(showFolderConfig: $showFolderConfig)
                } else {
                    SequencerView()
                        .id(viewModel.closedSequences)
                }
            }
            .frame(maxWidth: .infinity, maxHeight: .infinity)
            .overlay {
                if let message = viewModel.loadingMessage {
                    LoadingOverlay(message: message)
                }
            }
        }
        .sheet(isPresented: $showMediaManager) {
            MediaManagerSheet()
                .environment(viewModel)
        }
        // Live collaboration: hosting from the sequencer toolbar, joining
        // from the sequence list. Root-hosted so a join that opens the
        // sequence keeps the sheet up.
        .sheet(isPresented: Bindable(viewModel.collab).showingSheet) {
            CollaborationSheet()
                .environment(viewModel)
        }
        .onAppear { viewModel.ensureCollabSession() }
        .sheet(isPresented: $showFolderConfig) {
            FolderConfigView()
                .environment(viewModel)
                .modifier(AutomationPromptModifier(viewModel: viewModel))
        }
        .sheet(isPresented: Binding(
            get: { viewModel.showingAbout },
            set: { viewModel.showingAbout = $0 }
        )) {
            AboutSheet()
        }
        .sheet(isPresented: Binding(
            get: { viewModel.showingKeyBindings },
            set: { viewModel.showingKeyBindings = $0 }
        )) {
            KeyBindingsSheet()
        }
        .sheet(isPresented: Binding(
            get: { viewModel.showingTipOfDay },
            set: { viewModel.showingTipOfDay = $0 }
        )) {
            TipOfDaySheet()
        }
        .sheet(isPresented: Binding(
            get: { viewModel.showingMusicBrowser },
            set: { viewModel.showingMusicBrowser = $0 }
        )) {
            MusicBrowserSheet(showFolder: viewModel.showFolderPath ?? "",
                              onDownloaded: { _ in })
        }
        .sheet(isPresented: Binding(
            get: { viewModel.showingCheckSequence },
            set: { viewModel.showingCheckSequence = $0 }
        )) {
            CheckSequenceSheet()
                .environment(viewModel)
        }
        .sheet(isPresented: Binding(
            get: { viewModel.showingLightTest },
            set: { viewModel.showingLightTest = $0 }
        )) {
            LightTestSheet()
                .environment(viewModel)
        }
        .sheet(isPresented: Binding(
            get: { viewModel.showingRestoreBackup },
            set: { viewModel.showingRestoreBackup = $0 }
        )) {
            RestoreBackupSheet()
                .environment(viewModel)
        }
        // File → Back Up Show Folder: pre-flight confirmation (desktop's
        // DoBackup prompt) then a completion alert with the run name.
        // Hoisted into a modifier to keep the view body type-checkable.
        .modifier(ShowFolderBackupAlertsModifier(viewModel: viewModel))
        .sheet(isPresented: Binding(
            get: { viewModel.showingEffectSymbols },
            set: { viewModel.showingEffectSymbols = $0 }
        )) {
            EffectSymbolsSheet(viewModel: viewModel)
        }
        .sheet(isPresented: Binding(
            get: { viewModel.showingRenderProgress },
            set: { viewModel.showingRenderProgress = $0 }
        )) {
            RenderProgressSheet(viewModel: viewModel)
        }
        .modifier(LayoutAutosaveRecoveryModifier(viewModel: viewModel))
        .sheet(isPresented: Binding(
            get: { viewModel.showingAIServices },
            set: { viewModel.showingAIServices = $0 }
        )) {
            AIServicesSettingsSheet()
        }
        // Find Effect Data — root-hosted so it survives navigation,
        // like Check Sequence. Walks the loaded SequenceElements.
        .sheet(isPresented: Binding(
            get: { viewModel.showingFindEffectData },
            set: { viewModel.showingFindEffectData = $0 }
        )) {
            FindEffectDataSheet()
                .environment(viewModel)
        }
        // Search for Show Folders — independent of any open sequence.
        .sheet(isPresented: Binding(
            get: { viewModel.showingSearchShowFolders },
            set: { viewModel.showingSearchShowFolders = $0 }
        )) {
            SearchShowFoldersSheet()
                .environment(viewModel)
        }
        // User Lyric Dictionary — edits the show folder's
        // `user_dictionary` consumed by the core lyric breakdown.
        .sheet(isPresented: Binding(
            get: { viewModel.showingUserLyricDictionary },
            set: { viewModel.showingUserLyricDictionary = $0 }
        )) {
            UserLyricDictionarySheet()
                .environment(viewModel)
        }
        // CLN-1 Tools → Cleanup File Locations. Preview + execute
        // sheet; hosted at the root so it survives navigation.
        .sheet(isPresented: Binding(
            get: { viewModel.showingCleanupFileLocations },
            set: { viewModel.showingCleanupFileLocations = $0 }
        )) {
            CleanupFileLocationsSheet()
                .environment(viewModel)
        }
        // EX-11 Tools → Package Sequence. Hosted here (not on the
        // sequencer view) so the option sheet survives navigation
        // and so the result hand-off to `XLPresentShareSheet`
        // runs against the root scene's window scene.
        .sheet(isPresented: Binding(
            get: { viewModel.showingPackageSequence },
            set: { viewModel.showingPackageSequence = $0 }
        )) {
            PackageSequenceSheet()
                .environment(viewModel)
        }
        // Tools → Export House Preview. Hosted at the root (like Package
        // Sequence) so the option + progress sheet survives navigation and
        // the final save hand-off runs against the root scene.
        .sheet(isPresented: Binding(
            get: { viewModel.showingExportHousePreview },
            set: { viewModel.showingExportHousePreview = $0 }
        )) {
            ExportHousePreviewSheet()
                .environment(viewModel)
        }
        // Tools → Export Audio. Hosted at the root like the other Tools
        // sheets so the format chooser + share hand-off survive navigation.
        .sheet(isPresented: Binding(
            get: { viewModel.showingExportAudio },
            set: { viewModel.showingExportAudio = $0 }
        )) {
            ExportAudioSheet()
                .environment(viewModel)
        }
        // H-6 / T-2 Tools → View Log. Same hosting rationale as
        // Package Sequence; the viewer is independent of any
        // particular open sequence.
        .sheet(isPresented: Binding(
            get: { viewModel.showingLogViewer },
            set: { viewModel.showingLogViewer = $0 }
        )) {
            LogViewerSheet()
        }
        // EX-4 Tools → FPP Connect. Hosted at the root so the
        // sheet survives sequence reloads (discovery isn't tied to
        // the open sequence) and so the upload progress flow stays
        // present even if the user backgrounds the sequencer.
        .sheet(isPresented: Binding(
            get: { viewModel.showingFPPConnect },
            set: { viewModel.showingFPPConnect = $0 }
        )) {
            FPPConnectSheet()
                .environment(viewModel)
        }
        // Unified Add Timing Track sheet. Driven by
        // viewModel.showingAddTimingTrack so all call sites
        // (Display Elements sheet, Settings → Timings tab, the
        // row-heading long-press menus, the empty-space long-press
        // below the last row) flip the same flag and present the
        // same sheet.
        .sheet(isPresented: Binding(
            get: { viewModel.showingAddTimingTrack },
            set: { viewModel.showingAddTimingTrack = $0 }
        )) {
            AddTimingTrackSheet()
                .environment(viewModel)
        }
        // Phase A re-prompt UX. When a persisted security-scoped
        // bookmark goes stale (iCloud eviction, iOS aging out the
        // bookmark) `SequencerViewModel` queues an
        // `AccessRepromptRequest` here instead of silently degrading
        // to empty models / missing media. Bind `item:` to the
        // observable so swipe-down ⇒ cancelReprompt (drains queue +
        // surfaces the next stale path).
        .sheet(item: Binding(
            get: { viewModel.accessReprompt },
            set: { newValue in
                if newValue == nil { viewModel.cancelReprompt() }
            })) { req in
            AccessRepromptSheet(
                request: req,
                onPicked: { url in viewModel.acceptReprompt(pickedURL: url) },
                onCancel: { viewModel.cancelReprompt() })
        }
        // Phase E follow-up — missing-model reconciliation. After
        // `openSequence` succeeds, the bridge reports any model
        // elements whose target model isn't in the show layout;
        // surface the per-name prompt sheet here so the user can
        // rename-with-alias (auto-remap future sequences) or delete
        // each orphan. Swipe-down cancels without applying
        // decisions.
        .sheet(item: Binding(
            get: { viewModel.missingModelPrompt },
            set: { newValue in
                if newValue == nil { viewModel.cancelMissingModelPrompt() }
            })) { prompt in
            MissingModelAliasSheet(
                prompt: prompt,
                availableModels: (viewModel.document.modelsAvailableInShowLayout() as [String]),
                onCommit: { viewModel.applyMissingModelDecisions($0) },
                onCancel: { viewModel.cancelMissingModelPrompt() })
        }
        .modifier(MainWindowModifier(windows: viewModel.mainWindows, windowID: windowID))
        .onAppear {
            guard viewModel.mainWindows.claimFirstWindowWork() else { return }
            // Auto-open the dialog on first launch when nothing is configured.
            if !viewModel.isShowFolderLoaded && FolderConfig.showFolder == nil {
                showFolderConfig = true
            }
            // F-5: re-open detached scenes that were open at the
            // last main-close, honouring the user's working layout
            // without relying on iPadOS's broken auto-restoration.
            restoreDetachedScenes()
        }
        // Show-folder restore is deferred to here (instead of running
        // synchronously in `XLightsApp.init`) so the first frame draws
        // before we touch potentially-slow iCloud paths. The heavy work
        // inside `restorePersistedShowFolder` (obtainAccess pre-flight,
        // the C++ load, the recursive .xsq scan) now detaches onto a
        // background task so this `.task` returns quickly even with a
        // fully-evicted iCloud show folder — the launch UI stays
        // responsive and `isShowFolderLoaded` flips when the background
        // load completes.
        .task {
            guard !viewModel.didTryRestore else { return }
            // First `.task` after the initial render: this is the closest we
            // get to "first frame drawn" from inside the app, and it is the
            // boundary MXAppLaunchDiagnostic measures to.
            LaunchTiming.mark("first-frame")
            // restorePersistedShowFolder returns immediately (the load
            // detaches), so flush here to capture the boot phases even when
            // there is no show folder to load — applyLoadResult re-flushes
            // with the post-launch marks appended.
            _ = viewModel.restorePersistedShowFolder()
            LaunchTiming.flushSidecar()
        }
        // Mirrors desktop's startup TipOfTheDayDialog. Loading that starts
        // meanwhile cancels the task, and it runs again when that is done.
        // After two minutes it is no longer a startup tip.
        .task(id: isReadyForStartupTip) {
            guard isReadyForStartupTip else { return }
            let deadline = TipOfDayPrefs.startupDeadline ?? ContinuousClock.now + .seconds(120)
            TipOfDayPrefs.startupDeadline = deadline
            repeat {
                guard !TipOfDayPrefs.shownThisLaunch else { return }
                guard ContinuousClock.now < deadline else {
                    TipOfDayPrefs.shownThisLaunch = true
                    return
                }
                try? await Task.sleep(for: .milliseconds(600))
                guard !Task.isCancelled else { return }
            } while !isReadyForStartupTip || isUserBusy || Self.isPresentingAnything
            guard !TipOfDayPrefs.shownThisLaunch else { return }
            TipOfDayPrefs.shownThisLaunch = true
            if TipOfDayPrefs.showAtStartup {
                viewModel.showingTipOfDay = true
            }
        }
        // G-3 — handle "Open in xLights" from Files / share sheets /
        // AirDrop. The system delivers a `file://` URL to the
        // app's registered .xsq UTI; we obtain security-scoped
        // access to it (so subsequent reads / writes work even
        // after the app restarts) and route into the existing
        // openSequence flow. If the app is mid-launch and the
        // show folder isn't loaded yet, defer until it is. `.xsqz`
        // support is intentionally deferred — SequencePackage
        // extraction isn't plumbed into the iPad bridge yet.
        .onOpenURL { url in
            viewModel.mainWindows.shown(windowID, inFront: true)
            handleIncomingSequenceURL(url)
        }
        .onChange(of: viewModel.isSequenceLoaded) { _, loaded in
            if loaded {
                checkAutosaveRecovery()
                // `.onAppear` opens the folder-config sheet for
                // fresh-install cases (no show folder configured).
                // When an `.xsqz` Files-tap races the launch and
                // opens a packaged sequence first, the auto-open
                // sheet is still visible on top of the sequencer —
                // the user has to manually tap Cancel. Detecting
                // isSequenceLoaded true is the clean signal that
                // the setup prompt is no longer needed; dismiss it
                // so the App-Store-review flow is a single tap.
                if showFolderConfig {
                    showFolderConfig = false
                }
            } else {
                viewModel.mainWindows.autosaveOffer = nil
                viewModel.mainWindows.autosaveCheckedPath = ""
            }
        }
        // G-3 — replay any deferred Open-in-xLights once the show
        // folder finishes loading (typical on cold-launch via Files
        // tap, where the URL arrives before bookmarks restore).
        // `.xsqz` taps only defer while a load or open is in progress,
        // since the package brings its own show folder.
        .onChange(of: viewModel.isShowFolderLoaded) { _, loaded in
            guard loaded, let url = viewModel.mainWindows.waitingURL else { return }
            viewModel.mainWindows.waitingURL = nil
            handleIncomingSequenceURL(url)
        }
        .onChange(of: viewModel.isBusyLoading) { _, busy in
            guard !busy, let url = viewModel.mainWindows.waitingURL else { return }
            viewModel.mainWindows.waitingURL = nil
            handleIncomingSequenceURL(url)
        }
        // F-1 runtime coupling — when the main window is about to
        // close, dismiss the detached preview / inspector scenes
        // and wipe their persisted sessions BEFORE main commits
        // its own close, so iPadOS doesn't carry a detached's
        // geometry forward as "the app state".
        //
        // We hook `.active → .inactive` (first step of the close
        // sequence), not `.background` — by the time `.background`
        // fires, main is already gone and iPadOS has persisted
        // whatever it was going to persist.
        //
        // Differentiating close-this-window from app-wide
        // background / Control Center: when the user taps the
        // pill X on main, main alone transitions; the detached
        // scenes stay `.foregroundActive`. In app-wide
        // backgrounding, all scenes go `.inactive` simultaneously
        // so no sibling stays `.foregroundActive`. Using "another
        // scene is foregroundActive" as the predicate narrows to
        // the window-close case.
        //
        // Dirty handling: Stage Manager's pill close is not
        // interceptable — any confirmation alert we'd present is
        // torn down with the scene. Follow the iPad-native pattern
        // (Notes / Pages / Numbers) and silently save-on-close so
        // no work is lost. Users who want explicit save/discard
        // can still use the toolbar X, which prompts via
        // `showingUnsavedPrompt` as before.
        .onChange(of: scenePhase) { _, newPhase in
            guard newPhase == .inactive else { return }
            let siblingsActive = UIApplication.shared.connectedScenes.contains { scene in
                scene.activationState == .foregroundActive
            }
            guard siblingsActive else { return }
            // Another main window still shows the sequence and its panes, and
            // would be one of the scenes destroyed below.
            guard !viewModel.mainWindows.hasOtherOnScreen(than: windowID) else { return }

            if viewModel.isDirty {
                _ = viewModel.saveSequence(interactive: false)
            }
            // F-5: snapshot detach state before auto-dismiss so
            // next launch restores the user's exit layout. Must
            // come BEFORE the dismissWindow calls below — those
            // flip the live flags to false as each scene
            // disappears.
            snapshotDetachState()

            dismissWindow(id: "house-preview")
            dismissWindow(id: "model-preview")
            for tab in InspectorTab.allCases {
                dismissWindow(id: "inspector-tab", value: tab)
            }
            // Destroy the foreground-active scene sessions (the
            // detached panes). Running synchronously here, during
            // main's `.inactive` window, gets them torn down
            // before main commits its close — iPadOS then sees
            // main as the last-used scene and persists its
            // geometry, not a detached pane's.
            for scene in UIApplication.shared.connectedScenes
                where scene.activationState == .foregroundActive {
                UIApplication.shared.requestSceneSessionDestruction(
                    scene.session, options: nil, errorHandler: nil)
            }
        }
        // F-5 fix: the `.inactive` handler above only fires for
        // the "pill-close main while detached is alive" case. For
        // every other exit path (home button, swipe-up from the
        // app switcher, force-quit from memory pressure), scene
        // phase eventually reaches `.background` — snapshot there
        // too so the AppStorage flags reflect the actual exit
        // state regardless of how the user left the app.
        //
        // The snapshot is idempotent: if `.inactive` already ran
        // it, the flags are already current. If `.inactive` was
        // skipped (because sibling check failed), this catches it.
        .onChange(of: scenePhase) { _, newPhase in
            guard newPhase == .background else { return }
            snapshotDetachState()
        }
        .modifier(OpenFromOutsideModifier(
            viewModel: viewModel, windowID: windowID,
            onOpen: { handleIncomingSequenceURL($0.url, answered: $0.answered) },
            onFailure: {
                // That backup is not open.
                viewModel.mainWindows.backupNoticeName = nil
                // The setup prompt would keep the message waiting.
                if !viewModel.isShowFolderLoaded { showFolderConfig = false }
            }))
        .alert("Opened a Backup File",
               isPresented: Binding(
                get: { isInFront && viewModel.mainWindows.backupNoticeName != nil },
                set: { if !$0 && isInFront { viewModel.mainWindows.backupNoticeName = nil } }
               )) {
            Button("Save As…") {
                viewModel.mainWindows.backupNoticeName = nil
                viewModel.saveAsRequestToken &+= 1
            }
            Button("Keep Editing Backup", role: .cancel) {
                viewModel.mainWindows.backupNoticeName = nil
            }
        } message: {
            Text("\(viewModel.mainWindows.backupNoticeName ?? "This file") is an xLights autosave backup (.xbkp), not a normal sequence. Use Save As to write your changes to a regular .xsq file.")
        }
        .showFileConflictAlert(
            Binding(get: { viewModel.saveConflict },
                    set: { viewModel.saveConflict = $0 }),
            notice: Binding(get: { viewModel.saveCopyNotice },
                            set: { viewModel.saveCopyNotice = $0 }),
            onOverwrite: { viewModel.overwriteAfterConflict($0) },
            onSaveCopy: { viewModel.saveCopyAfterConflict($0) },
            onMerge: { viewModel.mergeAfterConflict($0) })
        .modifier(ShowFileMergeFlow(document: viewModel.document,
                                    showSheet: Binding(get: { viewModel.showFileMergeSheet },
                                                       set: { viewModel.showFileMergeSheet = $0 }),
                                    report: Binding(get: { viewModel.showFileMergeReport },
                                                    set: { viewModel.showFileMergeReport = $0 }),
                                    onFinished: {
                                        viewModel.reloadPresets()
                                        viewModel.finishIncomingShowChangesReview()
                                    }))
        .modifier(SequenceAutosaveRecoveryModifier(viewModel: viewModel, windowID: windowID))
        .modifier(ShowFolderNoticesModifier(viewModel: viewModel))
        // F-1 scene title — propagates to the iPadOS 26 Window menu's
        // "Open Windows" listing. Without this, the nested
        // `SequencePickerView` NavigationStack title ("Sequences")
        // leaks up to the scene title and sticks even after a
        // sequence is loaded. Prefer the active sequence's name
        // when one is open, otherwise fall back to the app name.
        .navigationTitle(mainSceneTitle)
    }

    /// Current title for the main sequencer scene. Used by
    /// iPadOS's Window menu and Stage Manager chrome.
    private var mainSceneTitle: String {
        if viewModel.isSequenceLoaded,
           let name = viewModel.sequenceName,
           !name.isEmpty {
            return name
        }
        return "xLights"
    }

    /// F-5 — write the current live detach state (view model
    /// flags + detached-inspector-tabs set) into AppStorage so the
    /// next launch can restore the same layout. Called from both
    /// the `.inactive` handler (pill-close path, before auto-
    /// dismiss clears the flags) and the `.background` handler
    /// (home / swipe-up / force-quit path). Idempotent.
    private func snapshotDetachState() {
        houseDetachedOnClose = viewModel.housePreviewDetached
        modelDetachedOnClose = viewModel.modelPreviewDetached
        inspectorTabsDetachedCSV = viewModel.detachedInspectorTabs
            .sorted()
            .joined(separator: ",")
    }

    /// G-3 — open a sequence file the system handed us (Files-app
    /// "Open in xLights", AirDrop accept, share-sheet target).
    /// Obtains security-scoped access via the bridge so subsequent
    /// reads/writes work after the app relaunches, then routes
    /// into the standard `openSequence` flow. If the show folder
    /// isn't loaded yet, or a load or open is in progress, we wait —
    /// the open is queued in `waitingURL` and re-tried when that
    /// ends.
    ///
    /// `.xsqz` (sequence package) taps route to the packaged-open
    /// path instead. Packages carry their own temp show folder, so
    /// they don't need `isShowFolderLoaded` and can open immediately
    /// even on first launch before any show folder is configured —
    /// this is the primary review/self-service flow (reviewer
    /// downloads an `.xsqz`, taps it, the app opens it end-to-end).
    ///
    /// Opening it closes the open sequence, so unsaved changes are asked
    /// about first. `answered` says which of them were, and `closed` that
    /// the open sequence or session was closed for this file.
    private func handleIncomingSequenceURL(_ url: URL,
                                           answered: Set<IncomingFile.Question> = [],
                                           closed: Bool = false) {
        let path = url.path
        guard !path.isEmpty else { return }
        let file = IncomingFile(url: url, answered: answered)
        let windows = viewModel.mainWindows
        // The newest file replaces one that is still waiting. When it needs a
        // question too, the one on the screen is then about this file.
        windows.waitingURL = nil
        windows.held = nil
        viewModel.dropWaitingOpens()
        defer { if windows.held == nil { windows.withdrawQuestion() } }
        // A load or open in progress would drop this one (after a package
        // was already copied into the sandbox for it). Replayed when it ends.
        if viewModel.isBusyLoading {
            windows.waitingURL = url
            return
        }
        let overPackage = viewModel.isSequenceLoaded && viewModel.document.isPackagedSequence()
        if !file.isPackage && overPackage && !viewModel.hasShowFolderAfterPackage {
            // Closing the package would leave no show folder to open it with.
            viewModel.openErrorMessage =
                "Couldn't open \(url.lastPathComponent). It needs a show folder, and none is set up. "
                + "Close the open sequence and choose a show folder first."
            return
        }
        if file.question(viewModel) != nil {
            windows.held = file
            return
        }
        // A session ends with its sequence, and a session or package can have
        // its own show folder. Close puts ours back; the file is opened once
        // that has loaded. A package closes the open sequence itself, after
        // checking the file, so here only when our folder must come back.
        let collab = viewModel.collab
        let closeFirst = file.isPackage
            ? collab.restoreShowFolderOnClose || (collab.inSession && !viewModel.isSequenceLoaded)
            : collab.inSession || collab.clientDocument || overPackage
        if closeFirst && !closed {
            Task {
                await viewModel.closeSequence()
                if let newer = windows.waitingURL {
                    handleIncomingSequenceURL(newer)
                } else {
                    handleIncomingSequenceURL(url, answered: answered, closed: true)
                }
            }
            return
        }

        if file.isPackage {
            // `.xsqz` on iOS: the URL typically points at
            // `~/Library/Mobile Documents/...` (iCloud Drive) or
            // another Files-provider location outside our sandbox.
            // Security scope grants URL-based read access, but the
            // bridge's minizip-backed extract uses path-based POSIX
            // syscalls which the sandbox rejects with EPERM for those
            // locations (unless the app holds iCloud-documents
            // entitlements, which we don't). Copy the package into
            // our app sandbox using NSFileCoordinator + URL-based
            // FileManager APIs — both of which honour the temporary
            // security scope — and hand the sandboxed path to the
            // extractor. On save, we copy the freshly-repacked
            // package back to the original URL (also URL-based, same
            // scope mechanism) so the user's edits land in the
            // original `.xsqz` they tapped.
            // Off the main actor: the copy waits for an iCloud download.
            viewModel.prepareToOpen(path)
            Task {
                defer { viewModel.endPreparing(path) }
                let sandboxURL = await Task.detached {
                    copyPackageToSandbox(originalURL: url)
                }.value
                guard let sandboxURL else {
                    viewModel.openErrorMessage =
                        "Couldn't open \(url.lastPathComponent). "
                        + "xLights was unable to read the file from its source — if it lives in iCloud Drive, "
                        + "make sure the item is downloaded and try again."
                    return
                }
                // A show folder chosen during the copy loads first. The package
                // loads its own, and the two must not overlap.
                if viewModel.isLoadingFirstShowFolder {
                    try? FileManager.default.removeItem(at: sandboxURL.deletingLastPathComponent())
                    windows.waitingURL = windows.waitingURL ?? url
                    return
                }
                viewModel.openPackagedSequence(sandboxPath: sandboxURL.path,
                                                originalURL: url,
                                                discardingChanges: answered.contains(.sequence),
                                                discardingLayout: answered.contains(.layout))
            }
            return
        }

        // Non-package (.xsq) path — obtain access normally. iCloud
        // Drive .xsq taps have the same sandbox limitation in
        // theory, but in practice .xsq files almost always live
        // inside an already-bookmarked show folder whose ancestor
        // bookmark covers the child path. Leaving that branch as-is.
        let scopeStarted = url.startAccessingSecurityScopedResource()
        _ = XLSequenceDocument.obtainAccess(toPath: path,
                                             enforceWritable: true)
        if scopeStarted {
            url.stopAccessingSecurityScopedResource()
        }

        // A `.xbkp` is an autosave snapshot in `.xsq` (XML) form — the desktop
        // Open wildcard accepts it directly. Open it like an `.xsq`, then sheet
        // a "this is a backup" notice offering Save As so the user lands on a
        // real `.xsq` rather than editing the backup in place.
        if url.pathExtension.lowercased() == "xbkp" {
            windows.backupNoticeName = url.lastPathComponent
        }

        if viewModel.isShowFolderLoaded {
            viewModel.openSequence(path: path)
        } else {
            windows.waitingURL = url
        }
    }

    /// Run once per open, whatever the number of windows: surface the
    /// recovery alert when the `.xbkp` beside the `.xsq` should be
    /// offered back.
    private func checkAutosaveRecovery() {
        let path = viewModel.document.currentSequencePath()
        let windows = viewModel.mainWindows
        guard !path.isEmpty, path != windows.autosaveCheckedPath else { return }
        // Reopened after a failed restore, and that alert is still up.
        // The next open asks again.
        guard viewModel.autosaveRecoveryError == nil else { return }
        windows.autosaveCheckedPath = path
        windows.autosaveOffer = viewModel.recoverableBackup()
    }

    /// F-5 — re-opens any detached scenes that the user had open
    /// at the last main-close, except those still on the screen.
    ///
    /// Deferred to the next run loop so SwiftUI has finished
    /// constructing the main scene before we try to open siblings
    /// — opening during the main's own `onAppear` is racy with
    /// the scene session hand-off.
    private func restoreDetachedScenes() {
        DispatchQueue.main.async {
            if houseDetachedOnClose && !viewModel.housePreviewDetached {
                viewModel.pendingDetachTokens.insert("house-preview")
                openWindow(id: "house-preview")
            }
            if modelDetachedOnClose && !viewModel.modelPreviewDetached {
                viewModel.pendingDetachTokens.insert("model-preview")
                openWindow(id: "model-preview")
            }
            let tabs = inspectorTabsDetachedCSV
                .split(separator: ",")
                .map(String.init)
                .compactMap(InspectorTab.init(rawValue:))
            for tab in tabs where !viewModel.detachedInspectorTabs.contains(tab.rawValue) {
                viewModel.pendingDetachTokens.insert("inspector-tab:\(tab.rawValue)")
                openWindow(id: "inspector-tab", value: tab)
            }
        }
    }

}

struct MemoryWarningBanner: View {
    var body: some View {
        HStack(spacing: 8) {
            Image(systemName: "exclamationmark.triangle.fill")
            Text("Low memory — rendering may slow down or stop")
                .font(.caption)
            Spacer()
        }
        .padding(.horizontal, 12)
        .padding(.vertical, 6)
        .foregroundStyle(.white)
        .background(Color.orange)
    }
}

/// Banner shown after `saveSequence` skipped its fseq companion
/// because the render had been aborted (memory pressure or an
/// explicit cancel) before completing. The `.xsq` save itself still
/// succeeded — the message just nudges the user to re-render +
/// re-save once memory recovers so the fseq lands on disk.
struct FseqSkippedBanner: View {
    let message: String
    let onDismiss: () -> Void

    var body: some View {
        HStack(spacing: 8) {
            Image(systemName: "exclamationmark.triangle.fill")
            Text(message)
                .font(.caption)
            Spacer()
            Button {
                onDismiss()
            } label: {
                Image(systemName: "xmark")
                    .font(.caption.weight(.semibold))
            }
            .accessibilityLabel("Dismiss")
        }
        .padding(.horizontal, 12)
        .padding(.vertical, 6)
        .foregroundStyle(.white)
        .background(Color.orange.opacity(0.9))
    }
}

/// Banner shown at the top of the app when the just-opened
/// sequence references media files that don't resolve on this
/// device (missing files, evicted-from-iCloud, revoked bookmarks).
/// Tapping "Review" opens the sequence-wide `MediaManagerSheet` so
/// the user can see which files are missing. Actual relocation UI
/// lands with G30 (rename-with-reference-update) in a later pass.
struct MissingMediaBanner: View {
    let count: Int
    let onReview: () -> Void

    var body: some View {
        HStack(spacing: 8) {
            Image(systemName: "exclamationmark.triangle.fill")
            // "Has issues" covers both shapes: missing files (FileExists
            // false) and codec-incompatible videos (AVFoundation can't
            // decode — VP9, AV1, etc.). The Media Manager review sheet
            // shows the per-entry `brokenReason` so the user knows
            // which is which.
            Text(count == 1
                 ? "1 media file has issues"
                 : "\(count) media files have issues")
                .font(.caption)
            Spacer()
            Button("Review", action: onReview)
                .font(.caption.weight(.semibold))
                .foregroundStyle(.white)
        }
        .padding(.horizontal, 12)
        .padding(.vertical, 6)
        .foregroundStyle(.white)
        .background(Color.red.opacity(0.85))
    }
}

/// Banner shown when the open sequence lives at a non-writable
/// location (write-protected provider, locked iCloud item, read-only
/// download). Desktop shows a "read only" guard
/// (`xLightsMain.cpp:9119`); here Save is disabled and the user is
/// nudged toward Save As to a writable spot.
struct ReadOnlyBanner: View {
    let onSaveAs: () -> Void

    var body: some View {
        HStack(spacing: 8) {
            Image(systemName: "lock.fill")
            Text("Opened read-only — Save is disabled. Use Save As to edit a copy.")
                .font(.caption)
            Spacer()
            Button("Save As…", action: onSaveAs)
                .font(.caption.weight(.semibold))
                .foregroundStyle(.white)
        }
        .padding(.horizontal, 12)
        .padding(.vertical, 6)
        .foregroundStyle(.white)
        .background(Color.gray)
    }
}

/// Copy a Files-provider `.xsqz` into the app sandbox so the
/// bridge's path-based extract APIs work. iCloud Drive items are
/// downloaded on demand by NSFileCoordinator; non-iCloud items
/// are just byte-copied. Returns the sandboxed URL on success.
private func copyPackageToSandbox(originalURL: URL) -> URL? {
    let scopeStarted = originalURL.startAccessingSecurityScopedResource()
    defer {
        if scopeStarted {
            originalURL.stopAccessingSecurityScopedResource()
        }
    }

    // Use a per-open subdirectory so closeSequence can wipe just
    // this session's copy without disturbing any concurrent open.
    let sandboxDir = FileManager.default.temporaryDirectory
        .appendingPathComponent("xsqz-incoming", isDirectory: true)
        .appendingPathComponent(UUID().uuidString, isDirectory: true)
    do {
        try FileManager.default.createDirectory(at: sandboxDir,
                                                 withIntermediateDirectories: true)
    } catch {
        return nil
    }
    let dest = sandboxDir.appendingPathComponent(originalURL.lastPathComponent)

    var coordErr: NSError?
    var copyErr: Error?
    let coordinator = NSFileCoordinator()
    coordinator.coordinate(readingItemAt: originalURL,
                            options: [],
                            error: &coordErr) { readURL in
        do {
            try FileManager.default.copyItem(at: readURL, to: dest)
        } catch {
            copyErr = error
        }
    }
    if coordErr != nil || copyErr != nil {
        try? FileManager.default.removeItem(at: sandboxDir)
        return nil
    }
    return dest
}

/// Covers the main screen, and takes its touches, while a show folder or
/// sequence is loading.
struct LoadingOverlay: View {
    let message: String

    var body: some View {
        ZStack {
            Rectangle()
                .fill(.ultraThinMaterial)
                .ignoresSafeArea()
            VStack(spacing: 16) {
                ProgressView()
                    .controlSize(.large)
                Text(message)
                    .font(.headline)
                    .multilineTextAlignment(.center)
            }
            .padding(24)
        }
        .contentShape(Rectangle())
        .accessibilityElement(children: .combine)
        .accessibilityAddTraits(.isModal)
    }
}

struct ShowFolderSetupView: View {
    @Environment(SequencerViewModel.self) private var viewModel
    @Binding var showFolderConfig: Bool

    /// True while the show folder is loading, including before the
    /// deferred launch restore has started. We show a
    /// "Loading…" affordance instead of the configure prompt so the
    /// user understands the app is materializing their iCloud-backed
    /// folder, not waiting on them to pick one.
    private var isRestoring: Bool {
        viewModel.isLoadingFirstShowFolder
    }

    var body: some View {
        if isRestoring {
            ShowLoadingCard(status: viewModel.showLoadStatus, percent: viewModel.showLoadPercent)
        } else {
            VStack(spacing: 20) {
                Text("xLights™")
                    .font(.largeTitle)
                Text("Select your show folder to get started")
                    .font(.headline)
                    .foregroundStyle(.secondary)
                Button("Set Up Show Folder…") {
                    showFolderConfig = true
                }
                .buttonStyle(.borderedProminent)
            }
        }
    }
}

/// G-2 — iCloud download state for a sequence file. Surfaced as an
/// inline icon in the picker so users see at a glance which
/// sequences are available offline vs. still materializing from
/// iCloud.
enum UbiquityStatus {
    /// Not an iCloud file, or can't be classified — no icon shown.
    case local
    /// Is in iCloud and fully downloaded + current. Small cloud-
    /// check icon, purely informative.
    case downloaded
    /// Is in iCloud but not yet downloaded to this device. Tap
    /// should trigger a download before attempting to open.
    case notDownloaded
    /// Is in iCloud and actively downloading right now.
    case downloading
}

/// Query the iCloud state for a file URL. Returns `.local` for
/// non-ubiquitous or unreadable URLs, `.downloaded` /
/// `.notDownloaded` / `.downloading` per Apple's
/// `ubiquitousItemDownloadingStatus` + `ubiquitousItemIsDownloading`
/// resource values.
func ubiquityStatus(for url: URL) -> UbiquityStatus {
    let keys: Set<URLResourceKey> = [
        .isUbiquitousItemKey,
        .ubiquitousItemDownloadingStatusKey,
        .ubiquitousItemIsDownloadingKey,
    ]
    guard let values = try? url.resourceValues(forKeys: keys),
          values.isUbiquitousItem == true else {
        return .local
    }
    if values.ubiquitousItemIsDownloading == true {
        return .downloading
    }
    switch values.ubiquitousItemDownloadingStatus {
    case .current, .downloaded:
        return .downloaded
    case .notDownloaded:
        return .notDownloaded
    default:
        return .downloaded
    }
}

/// G-2 — small icon reflecting a file's `UbiquityStatus`. Suppressed
/// for `.local` so non-iCloud files read as normal.
struct UbiquityBadge: View {
    let status: UbiquityStatus
    var body: some View {
        Group {
            switch status {
            case .local:
                EmptyView()
            case .downloaded:
                Image(systemName: "icloud")
                    .foregroundStyle(.secondary)
            case .downloading:
                Image(systemName: "icloud.and.arrow.down")
                    .foregroundStyle(.blue)
            case .notDownloaded:
                Image(systemName: "icloud.and.arrow.down")
                    .foregroundStyle(.secondary)
            }
        }
        .font(.caption)
        .imageScale(.small)
    }
}

/// How a sequence list is ordered. Used by the picker's In-This-Show-Folder
/// section and the Batch Render sheet's sequence list. Persisted per
/// surface via the `Storage` keys — they have independent state so a user
/// can sort the picker by Name while sorting Batch Render by Modified.
enum SequenceSortOrder: String, CaseIterable, Identifiable {
    case name
    case modifiedDescending
    case renderedDescending
    case outOfDateFirst

    var id: String { rawValue }

    var label: String {
        switch self {
        case .name: return "Name"
        case .modifiedDescending: return "Modified (Newest First)"
        case .renderedDescending: return "Rendered (Newest First)"
        case .outOfDateFirst: return "Out of Date First"
        }
    }

    enum Storage: String {
        case picker = "xl.sequencePickerSortOrder"
        case batchRender = "xl.batchRenderSortOrder"
    }

    static func load(_ storage: Storage) -> SequenceSortOrder {
        let raw = UserDefaults.standard.string(forKey: storage.rawValue) ?? ""
        return SequenceSortOrder(rawValue: raw) ?? .name
    }

    static func save(_ value: SequenceSortOrder, to storage: Storage) {
        UserDefaults.standard.set(value.rawValue, forKey: storage.rawValue)
    }

    func apply(_ entries: [SequenceEntry]) -> [SequenceEntry] {
        switch self {
        case .name:
            return entries.sorted {
                $0.relativePath.localizedStandardCompare($1.relativePath) == .orderedAscending
            }
        case .modifiedDescending:
            return entries.sorted {
                ($0.modificationDate ?? .distantPast) > ($1.modificationDate ?? .distantPast)
            }
        case .renderedDescending:
            return entries.sorted {
                ($0.fseqModificationDate ?? .distantPast) > ($1.fseqModificationDate ?? .distantPast)
            }
        case .outOfDateFirst:
            return entries.sorted { lhs, rhs in
                if lhs.isFseqUpToDate != rhs.isFseqUpToDate {
                    return !lhs.isFseqUpToDate
                }
                return lhs.relativePath.localizedStandardCompare(rhs.relativePath) == .orderedAscending
            }
        }
    }
}

struct SequencePickerView: View {
    @Environment(SequencerViewModel.self) var viewModel
    @Binding var showFolderConfig: Bool

    @State private var recent: [RecentSequences.Entry] = []
    @State private var showingNewWizard: Bool = false
    @State private var showingBatchRender: Bool = false
    @State private var openErrorMessage: String? = nil
    @State private var sortOrder: SequenceSortOrder = SequenceSortOrder.load(.picker)
    // Row metadata is synchronous file-system / iCloud-metadata I/O, so it is
    // gathered once per list change off the main actor rather than per row
    // inside `body` — recomputing it on every body evaluation pegged the main
    // thread on show folders backed by iCloud Drive.
    @State private var ubiquityCache: [String: UbiquityStatus] = [:]
    @State private var recentStats: [String: SequenceEntry] = [:]

    /// Identity of the row set the caches were built for; changing it restarts
    /// the gather task. Sort order deliberately isn't part of it — reordering
    /// the same files needs no new metadata.
    private var rowMetadataKey: [String] {
        recent.map(\.path) + viewModel.sequenceFiles.map(\.fullPath)
    }

    var body: some View {
        NavigationStack {
            sequenceList
            .navigationTitle("Sequences")
            .toolbar {
                ToolbarItem(placement: .topBarTrailing) {
                    HStack(spacing: 10) {
                        Button {
                            showingNewWizard = true
                        } label: {
                            Image(systemName: "plus")
                        }
                        Button {
                            showingBatchRender = true
                        } label: {
                            Image(systemName: "square.stack.3d.up")
                        }
                        .disabled(viewModel.sequenceFiles.isEmpty)
                        if viewModel.collab.isVisible {
                            Button {
                                viewModel.collab.sheetMode = .join
                                viewModel.collab.showingSheet = true
                            } label: {
                                Image(systemName: "person.2.badge.plus")
                            }
                            .help("Join a collaboration session")
                            .accessibilityLabel("Join Session")
                        }
                        Button {
                            showFolderConfig = true
                        } label: {
                            Image(systemName: "folder.badge.gearshape").accessibilityLabel("Settings")
                        }
                    }
                }
                ToolbarItem(placement: .topBarLeading) {
                    Menu {
                        Picker("Sort By", selection: $sortOrder) {
                            ForEach(SequenceSortOrder.allCases) { order in
                                Text(order.label).tag(order)
                            }
                        }
                        if !recent.isEmpty {
                            Divider()
                            Button(role: .destructive) {
                                RecentSequences.clear(forShowFolder: viewModel.showFolderPath)
                                recent = []
                            } label: {
                                Label("Clear Recent", systemImage: "clock.badge.xmark")
                            }
                        }
                    } label: {
                        Image(systemName: "ellipsis.circle")
                    }
                }
            }
            .onAppear {
                recent = RecentSequences.load(forShowFolder: viewModel.showFolderPath)
            }
            .task(id: rowMetadataKey) {
                let recentPaths = recent.map(\.path)
                let result = await Self.gatherRowMetadata(
                    recentPaths: recentPaths,
                    sequencePaths: viewModel.sequenceFiles.map(\.fullPath),
                    showFolder: viewModel.showFolderPath)
                ubiquityCache = result.ubiquity
                recentStats = result.stats
            }
            .onChange(of: sortOrder) { _, newValue in
                SequenceSortOrder.save(newValue, to: .picker)
            }
            .onChange(of: viewModel.showFolderPath) { _, _ in
                // Show-folder change via the folder-config sheet —
                // swap the picker's recent list to the new show's
                // entries so users don't see stale cross-show paths.
                recent = RecentSequences.load(forShowFolder: viewModel.showFolderPath)
            }
            .sheet(isPresented: $showingNewWizard) {
                NewSequenceWizardView()
                    .environment(viewModel)
                    .onDisappear {
                        recent = RecentSequences.load(forShowFolder: viewModel.showFolderPath)
                    }
            }
            .sheet(isPresented: $showingBatchRender) {
                BatchRenderSheet()
                    .environment(viewModel)
            }
            .alert("Cannot Open Sequence",
                   isPresented: Binding(
                    get: { openErrorMessage != nil },
                    set: { if !$0 { openErrorMessage = nil } }
                   )) {
                Button("OK", role: .cancel) { openErrorMessage = nil }
            } message: {
                Text(openErrorMessage ?? "")
            }
        }
    }

    /// The two list sections. Split out of `body`, along with the row
    /// builders below, so the picker stays inside the Swift type-checker's
    /// complexity budget.
    @ViewBuilder
    private var sequenceList: some View {
        List {
            if !recent.isEmpty {
                Section("Recent") {
                    ForEach(recent) { entry in
                        let status: UbiquityStatus = ubiquityCache[entry.path] ?? .local
                        let seqEntry: SequenceEntry? = recentStats[entry.path]
                        Button {
                            openWithDownloadIfNeeded(path: entry.path)
                        } label: {
                            recentRowLabel(entry, status: status, stat: seqEntry)
                        }
                        .swipeActions(edge: .trailing) {
                            Button(role: .destructive) {
                                RecentSequences.remove(path: entry.path,
                                                        forShowFolder: viewModel.showFolderPath)
                                recent = RecentSequences.load(forShowFolder: viewModel.showFolderPath)
                            } label: {
                                Label("Remove", systemImage: "xmark.bin")
                            }
                        }
                    }
                }
            }
            Section(recent.isEmpty ? "Sequences" : "In This Show Folder") {
                ForEach(sortOrder.apply(viewModel.sequenceFiles)) { entry in
                    let status: UbiquityStatus = ubiquityCache[entry.fullPath] ?? .local
                    Button {
                        openWithDownloadIfNeeded(path: entry.fullPath)
                    } label: {
                        sequenceRowLabel(entry, status: status)
                    }
                }
            }
        }
    }

    @ViewBuilder
    private func recentRowLabel(_ entry: RecentSequences.Entry,
                                 status: UbiquityStatus,
                                 stat: SequenceEntry?) -> some View {
        HStack(spacing: 8) {
            VStack(alignment: .leading, spacing: 2) {
                Text(entry.displayName)
                    .font(.body)
                    .foregroundStyle(.primary)
                Text(entry.parentFolder)
                    .font(.caption2)
                    .foregroundStyle(.secondary)
                    .lineLimit(1)
                    .truncationMode(.middle)
                if let stat {
                    SequenceDatesLabel(entry: stat)
                }
            }
            Spacer()
            UbiquityBadge(status: status)
        }
    }

    /// Show-folder row contents — see `recentRowLabel` for why it's split out.
    @ViewBuilder
    private func sequenceRowLabel(_ entry: SequenceEntry,
                                   status: UbiquityStatus) -> some View {
        HStack(spacing: 8) {
            VStack(alignment: .leading, spacing: 2) {
                Text(entry.displayName)
                    .font(.body)
                    .foregroundStyle(.primary)
                if !entry.parentRelativePath.isEmpty {
                    Text(entry.parentRelativePath)
                        .font(.caption2)
                        .foregroundStyle(.secondary)
                        .lineLimit(1)
                        .truncationMode(.middle)
                }
                SequenceDatesLabel(entry: entry)
            }
            Spacer()
            UbiquityBadge(status: status)
        }
    }

    /// Gather each visible row's iCloud state (and, for Recent rows, the
    /// xsq/fseq timestamps) off the main actor and publish it in one go.
    /// Every one of these is a synchronous `resourceValues` call, so doing
    /// them per row inside `body` re-ran the whole set on each re-render.
    /// `nonisolated` so the file I/O runs on the generic executor, not the
    /// main actor that awaits it.
    private nonisolated static func gatherRowMetadata(recentPaths: [String],
                                                       sequencePaths: [String],
                                                       showFolder: String?)
        async -> (ubiquity: [String: UbiquityStatus], stats: [String: SequenceEntry]) {
        var statuses: [String: UbiquityStatus] = [:]
        for path in recentPaths + sequencePaths where statuses[path] == nil {
            statuses[path] = ubiquityStatus(for: URL(fileURLWithPath: path))
        }
        var stats: [String: SequenceEntry] = [:]
        for path in recentPaths {
            stats[path] = SequenceEntry.stat(path: path, relativeTo: showFolder)
        }
        return (statuses, stats)
    }

    /// G-2 — open a sequence, starting a download first when the
    /// file is in iCloud but not yet materialized on this device.
    /// `FileExists()` already triggers an iCloud download as a side
    /// effect (per Phase A), but the download is synchronous and
    /// can be slow; calling
    /// `startDownloadingUbiquitousItem` proactively lets iCloud
    /// run it in the background, and the poll below attempts the
    /// open once it's local. For `.downloading` / `.downloaded`
    /// cases we just open immediately.
    private func openWithDownloadIfNeeded(path: String) {
        // The loading overlay covers the picker, so this is a second tap
        // before it appears, or a keyboard / VoiceOver activation under it.
        guard !viewModel.isBusyLoading else {
            AccessibilityNotification.Announcement("Still loading. Try again when it finishes.").post()
            return
        }
        viewModel.prepareToOpen(path)
        Task {
            // Read fresh rather than trusting the row cache — the cache exists to
            // keep `body` off the file system, and a stale `.local` here would send
            // an evicted iCloud file down the "no longer exists" path below.
            // Off the main actor: on a network share these can block for seconds.
            let (status, exists) = await Task.detached {
                (ubiquityStatus(for: URL(fileURLWithPath: path)),
                 FileManager.default.fileExists(atPath: path))
            }.value
            open(path: path, status: status, exists: exists)
        }
    }

    private func open(path: String, status: UbiquityStatus, exists: Bool) {
        // Race guard for files deleted between display and tap
        // (e.g. a recent entry whose source vanished while the
        // picker was on screen). Skip the iCloud branch — those
        // files don't have to be locally present yet.
        if status != .notDownloaded && !exists {
            viewModel.endPreparing(path)
            let name = (path as NSString).lastPathComponent
            openErrorMessage = "\"\(name)\" no longer exists. It has been removed from Recent."
            RecentSequences.remove(path: path, forShowFolder: viewModel.showFolderPath)
            recent = RecentSequences.load(forShowFolder: viewModel.showFolderPath)
            return
        }
        guard status == .notDownloaded else {
            viewModel.openSequence(path: path)
            return
        }
        let url = URL(fileURLWithPath: path)
        try? FileManager.default.startDownloadingUbiquitousItem(at: url)
        // Poll briefly for the file to land (up to ~5s). This is a
        // best-effort UX — if the download is slow we just open what's
        // there; openSequence itself calls FileExists() which kicks
        // the download and can block.
        waitForDownload(url: url, attemptsRemaining: 10) { [weak viewModel] in
            viewModel?.openSequence(path: path)
        }
    }

    private func waitForDownload(url: URL,
                                  attemptsRemaining: Int,
                                  then complete: @escaping () -> Void) {
        let status = ubiquityStatus(for: url)
        if status != .notDownloaded || attemptsRemaining <= 0 {
            complete()
            return
        }
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.5) {
            waitForDownload(url: url,
                             attemptsRemaining: attemptsRemaining - 1,
                             then: complete)
        }
    }
}


/// File → Back Up Show Folder alerts: the pre-flight confirmation
/// (desktop's DoBackup prompt) and the completion/result alert. A
/// modifier rather than inline chain so the root view body stays
/// within the type-checker's complexity budget.
private struct ShowFolderBackupAlertsModifier: ViewModifier {
    let viewModel: SequencerViewModel

    func body(content: Content) -> some View {
        content
            .alert("Back Up Show Folder?", isPresented: Binding(
                get: { viewModel.showingShowFolderBackupConfirm },
                set: { viewModel.showingShowFolderBackupConfirm = $0 }
            )) {
                Button("Back Up") { runBackup() }
                Button("Cancel", role: .cancel) { }
            } message: {
                Text("All sequence and configuration files under 30 MB in the show folder will be copied to a new folder under Backup.")
            }
            .alert("Show Folder Backup", isPresented: Binding(
                get: { viewModel.showFolderBackupResult != nil },
                set: { if !$0 { viewModel.showFolderBackupResult = nil } }
            )) {
                Button("OK", role: .cancel) { viewModel.showFolderBackupResult = nil }
            } message: {
                Text(viewModel.showFolderBackupResult ?? "")
            }
    }

    private func runBackup() {
        Task { @MainActor in
            guard let result = await viewModel.backUpShowFolder() else {
                viewModel.showFolderBackupResult = "Backup failed."
                return
            }
            if result.errors.isEmpty {
                viewModel.showFolderBackupResult =
                    "Backed up \(result.fileCount) files to Backup/\(result.runName)."
            } else {
                viewModel.showFolderBackupResult =
                    "Backed up to Backup/\(result.runName) with errors:\n"
                    + result.errors.joined(separator: "\n")
            }
        }
    }
}

/// A file from outside the app (Files, AirDrop).
struct IncomingFile {
    /// Unsaved changes that opening it can drop.
    enum Question { case sequence, layout }

    let id = UUID()
    let url: URL
    var answered: Set<Question> = []

    /// True iff the URL's pathExtension marks it as a sequence
    /// package the iPad bridge can unpack. Matches
    /// `SequencePackage`'s constructor detection on the core side.
    var isPackage: Bool {
        let ext = url.pathExtension.lowercased()
        return ext == "xsqz" || ext == "zip" || ext == "piz"
    }

    /// What to ask before opening it, or nil when it can be opened.
    @MainActor func question(_ viewModel: SequencerViewModel) -> Question? {
        if !answered.contains(.sequence) && viewModel.checkDirtyNow() { return .sequence }
        // A package loads its own show folder over ours.
        if isPackage && !answered.contains(.layout) && viewModel.hasUnsavedLayoutOfOwnShow { return .layout }
        return nil
    }
}

/// The main windows and what they share. They show one document, so a file
/// from outside is asked about once, in the window in front, and the answer
/// counts for all of them.
@Observable @MainActor
final class MainWindows {
    /// The window that shows what is below.
    private(set) var front: UUID?
    /// The open windows, and whether each is on the screen.
    @ObservationIgnored private var open: [UUID: Bool] = [:]
    @ObservationIgnored private var didFirstWindowWork = false

    /// A file to open when the running load or open ends.
    var waitingURL: URL?
    /// A file to ask about, until the question is on the screen.
    var held: IncomingFile?
    private(set) var asked: IncomingFile?
    private(set) var question: IncomingFile.Question = .sequence
    var asking = false

    /// The `.xbkp` that was opened as a sequence.
    var backupNoticeName: String?
    /// The autosave to offer back for the open sequence.
    var autosaveOffer: XLAutosaveOffer?
    @ObservationIgnored var autosaveCheckedPath = ""

    func shown(_ id: UUID, inFront: Bool) {
        open[id] = true
        if inFront || front.map({ open[$0] != true }) ?? true { bringToFront(id) }
    }

    func hidden(_ id: UUID) {
        if open[id] != nil { open[id] = false }
        passFrontOn(from: id)
    }

    func closed(_ id: UUID) {
        open[id] = nil
        passFrontOn(from: id)
        guard open.isEmpty else { return }
        didFirstWindowWork = false
        waitingURL = nil
        held = nil
        withdrawQuestion()
        backupNoticeName = nil
    }

    func hasOtherOnScreen(than id: UUID) -> Bool {
        open.contains { $0.key != id && $0.value }
    }

    /// True for the first window: a window opened beside it must not show the
    /// setup prompt or bring back the detached panes again.
    func claimFirstWindowWork() -> Bool {
        defer { didFirstWindowWork = true }
        return !didFirstWindowWork
    }

    func ask(_ question: IncomingFile.Question, about file: IncomingFile) {
        asked = file
        self.question = question
        asking = true
    }

    func withdrawQuestion() {
        asking = false
        asked = nil
    }

    private func passFrontOn(from id: UUID) {
        if front == id, let other = open.first(where: { $0.value })?.key { bringToFront(other) }
    }

    private func bringToFront(_ id: UUID) {
        guard front != id else { return }
        front = id
        // The question moves along, once nothing else is in its way there.
        if asking {
            held = held ?? asked
            withdrawQuestion()
        }
    }
}

/// Keeps `MainWindows` up to date about one window.
private struct MainWindowModifier: ViewModifier {
    let windows: MainWindows
    let windowID: UUID
    @Environment(\.scenePhase) private var scenePhase
    // False for a window that is on the screen beside the one in use.
    @Environment(\.appearsActive) private var appearsActive

    func body(content: Content) -> some View {
        content
            .onAppear { windows.shown(windowID, inFront: false) }
            .onDisappear { windows.closed(windowID) }
            .onChange(of: scenePhase) { _, phase in
                if phase == .background {
                    windows.hidden(windowID)
                } else {
                    windows.shown(windowID, inFront: false)
                }
            }
            .onChange(of: scenePhase == .active && appearsActive, initial: true) { _, inFront in
                if inFront { windows.shown(windowID, inFront: true) }
            }
    }
}

/// What a file from outside the app can need: the question Close asks
/// (`SequencerView`) when the open sequence has unsaved changes, and the
/// alert saying that a file was not opened. Both wait until no sheet or
/// other question is on the screen, which could keep them from appearing.
private struct OpenFromOutsideModifier: ViewModifier {
    let viewModel: SequencerViewModel
    let windowID: UUID
    let onOpen: (IncomingFile) -> Void
    let onFailure: () -> Void

    @State private var showingError = false

    private var windows: MainWindows { viewModel.mainWindows }
    private var isInFront: Bool { windows.front == windowID }

    func body(content: Content) -> some View {
        content
            .task(id: isInFront ? windows.held?.id : nil) {
                guard isInFront, windows.held != nil,
                      await screenIsFree(afterError: true), let file = windows.held else { return }
                windows.held = nil
                // The sequence may be saved or closed by now, or closing.
                guard !viewModel.isBusyLoading, let needed = file.question(viewModel) else {
                    onOpen(file)
                    return
                }
                windows.ask(needed, about: file)
            }
            .onChange(of: viewModel.openErrorMessage, initial: true) { _, message in
                if message != nil { onFailure() }
            }
            .task(id: isInFront ? viewModel.openErrorMessage : nil) {
                guard isInFront, viewModel.openErrorMessage != nil else {
                    showingError = false
                    return
                }
                guard await screenIsFree(afterError: false), viewModel.openErrorMessage != nil else { return }
                showingError = true
            }
            .confirmationDialog(windows.question == .layout ? "Unsaved Layout Changes" : "Unsaved Changes",
                                isPresented: Binding(
                                    get: { windows.asking && isInFront },
                                    set: { if isInFront { windows.asking = $0 } }),
                                titleVisibility: .visible) {
                if windows.question == .sequence {
                    Button("Save and Close") { saveThenOpen() }
                }
                Button("Discard Changes", role: .destructive) { discardThenOpen() }
                Button("Cancel", role: .cancel) { if isInFront { windows.held = nil } }
            } message: {
                Text(windows.question == .layout
                     ? "Opening this package drops the unsaved changes to the layout and controllers. To keep them, cancel and save them in the Edit Layout window."
                     : "This sequence has unsaved changes.")
            }
            .alert("Cannot Open Sequence",
                   isPresented: Binding(
                    get: { showingError },
                    set: {
                        guard !$0 else { return }
                        showingError = false
                        if isInFront { viewModel.openErrorMessage = nil }
                    })) {
                Button("OK", role: .cancel) { }
            } message: {
                Text(viewModel.openErrorMessage ?? "")
            }
    }

    /// False when a newer file or message took over.
    private func screenIsFree(afterError: Bool) async -> Bool {
        while windows.asking || ContentView.isPresentingAnything || (afterError && viewModel.openErrorMessage != nil) {
            try? await Task.sleep(for: .milliseconds(300))
            if Task.isCancelled { return false }
        }
        return !Task.isCancelled
    }

    /// The newest file: one that came while the question was up is in `held`.
    private func takeFile() -> IncomingFile? {
        defer { windows.held = nil }
        return windows.held ?? windows.asked
    }

    private func discardThenOpen() {
        guard var file = takeFile() else { return }
        file.answered.formUnion(windows.asked?.answered ?? [])
        file.answered.insert(windows.question)
        onOpen(file)
    }

    private func saveThenOpen() {
        guard let file = takeFile() else { return }
        if !viewModel.checkDirtyNow() || viewModel.saveSequence() {
            onOpen(file)
        } else if viewModel.saveConflict == nil && !viewModel.collab.blocksPlainSave {
            // For those two, saveSequence already shows something.
            viewModel.openErrorMessage = "The open sequence could not be saved, so \(file.url.lastPathComponent) was not opened."
        }
    }
}

/// Wording shared by the layout and sequence autosave recovery prompts.
private enum AutosaveRecoveryText {
    static func when(_ offer: XLAutosaveOffer) -> String {
        guard let d = offer.savedAt else { return "" }
        return " from \(d.formatted(date: .abbreviated, time: .shortened))"
    }

    static func title(_ offer: XLAutosaveOffer) -> String {
        switch offer.kind {
        case .conflict: return "Autosave and Someone Else's Changes"
        case .legacy: return "Older Autosave Found"
        default: return "Unsaved Changes Found"
        }
    }

    static func message(_ offer: XLAutosaveOffer, what: String, file: String) -> String {
        switch offer.kind {
        case .conflict:
            return "An autosave of \(what)\(when(offer)) has changes that were never saved, but \(file) was changed by someone else (or another app) since then. Restoring the autosave would replace their changes."
        case .legacy:
            return "An autosave of \(what)\(when(offer)) is newer than \(file). It was written by an older version of xLights, so if this show folder is shared it may be someone else's. Use it instead? The current file is kept as a copy."
        default:
            return "An autosave of \(what)\(when(offer)) has changes that were never saved. Use the autosave instead?"
        }
    }
}

/// Layout autosave recovery prompt — this device's autosave (or an
/// older version's) holding layout edits a previous session never
/// saved. Its own modifier so the app shell's modifier chain stays
/// inside the Swift type-checker's complexity budget.
private struct LayoutAutosaveRecoveryModifier: ViewModifier {
    let viewModel: SequencerViewModel

    func body(content: Content) -> some View {
        let offer = viewModel.pendingLayoutAutosave
        // Carried here rather than on the app shell's chain, which is at
        // the type-checker's limit.
        content.modifier(PresenceOpenWarningModifier(viewModel: viewModel))
               .alert(offer.map { AutosaveRecoveryText.title($0) } ?? "",
                      isPresented: Binding(
                        get: { viewModel.pendingLayoutAutosave != nil },
                        set: { if !$0 { viewModel.pendingLayoutAutosave = nil } }),
                      presenting: offer) { o in
            switch o.kind {
            case .conflict:
                Button("Save Autosave as a Copy") { viewModel.saveLayoutAutosaveAsCopy() }
                Button("Restore Anyway", role: .destructive) { viewModel.acceptLayoutAutosave(keepingCurrent: true) }
                Button("Ignore", role: .cancel) { viewModel.declineLayoutAutosave() }
            case .legacy:
                Button("Use Autosave") { viewModel.acceptLayoutAutosave(keepingCurrent: true) }
                Button("Ignore", role: .cancel) { viewModel.declineLayoutAutosave() }
            default:
                Button("Use Autosave") { viewModel.acceptLayoutAutosave(keepingCurrent: false) }
                Button("Ignore", role: .cancel) { viewModel.declineLayoutAutosave() }
            }
        } message: { o in
            Text(AutosaveRecoveryText.message(o, what: "the layout", file: "the show's layout file"))
        }
    }
}

/// Sequence autosave recovery prompt, shown once per open when the
/// `.xbkp` beside the `.xsq` should be offered back.
private struct SequenceAutosaveRecoveryModifier: ViewModifier {
    let viewModel: SequencerViewModel
    let windowID: UUID

    private var isInFront: Bool { viewModel.mainWindows.front == windowID }
    private var offer: XLAutosaveOffer? {
        get { viewModel.mainWindows.autosaveOffer }
        nonmutating set { viewModel.mainWindows.autosaveOffer = newValue }
    }

    func body(content: Content) -> some View {
        content.alert(offer.map { AutosaveRecoveryText.title($0) } ?? "",
                      isPresented: Binding(
                        get: { isInFront && offer != nil },
                        set: { if !$0 && isInFront { offer = nil } }),
                      presenting: offer) { o in
            switch o.kind {
            case .conflict:
                Button("Save Autosave as a Copy") {
                    viewModel.saveAutosaveBackupAsCopy()
                    offer = nil
                }
                Button("Restore Anyway", role: .destructive) {
                    Task { await viewModel.applyAutosaveBackup(keepingCurrent: true) }
                    offer = nil
                }
                Button("Ignore", role: .cancel) {
                    viewModel.declineAutosaveBackup()
                    offer = nil
                }
            case .legacy:
                Button("Recover") {
                    Task { await viewModel.applyAutosaveBackup(keepingCurrent: true) }
                    offer = nil
                }
                Button("Ignore", role: .cancel) {
                    viewModel.declineAutosaveBackup()
                    offer = nil
                }
            default:
                Button("Recover") {
                    Task { await viewModel.applyAutosaveBackup(keepingCurrent: false) }
                    offer = nil
                }
                Button("Ignore", role: .cancel) {
                    viewModel.declineAutosaveBackup()
                    offer = nil
                }
            }
        } message: { o in
            Text(AutosaveRecoveryText.message(o, what: "this sequence", file: "the sequence file"))
        }
        .alert("Autosave Not Recovered",
               isPresented: Binding(
                get: { isInFront && viewModel.autosaveRecoveryError != nil },
                set: { if !$0 && isInFront { viewModel.autosaveRecoveryError = nil } })) {
            Button("OK", role: .cancel) { viewModel.autosaveRecoveryError = nil }
        } message: {
            Text(viewModel.autosaveRecoveryError ?? "")
        }
    }
}
