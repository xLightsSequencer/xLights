import SwiftUI
import UniformTypeIdentifiers

/// Dynamic UTType lookup for `.xsq`. Resolves to the
/// `org.xlights.sequence` UTType exported by the iPad app's
/// Info.plist; `.xml` is a defensive fallback so the file
/// exporter never no-ops if the lookup ever fails.
let kXSQFileType: UTType =
    UTType(filenameExtension: "xsq") ?? .xml

/// EFX-1 — UTType for CSV files (Effects report export).
let kCSVFileType: UTType = UTType(filenameExtension: "csv") ?? .commaSeparatedText

/// EFX-1 — FileDocument wrapper for the Effects report (.csv).
/// Bridge writes the CSV to a temp path; this hands the bytes to
/// SwiftUI's `.fileExporter` (same pattern as `ModelsReportExportDoc`).
struct EffectsExportDoc: FileDocument {
    static var readableContentTypes: [UTType] { [kCSVFileType] }
    static var writableContentTypes: [UTType] { [kCSVFileType] }
    let sourcePath: String
    init(sourcePath: String) { self.sourcePath = sourcePath }
    init(configuration: ReadConfiguration) throws { sourcePath = "" }
    func fileWrapper(configuration: WriteConfiguration) throws -> FileWrapper {
        if !sourcePath.isEmpty,
           let data = try? Data(contentsOf: URL(fileURLWithPath: sourcePath)) {
            return FileWrapper(regularFileWithContents: data)
        }
        return FileWrapper(regularFileWithContents: Data())
    }
}

/// `FileDocument` for the Save-As flow. Wraps the on-disk bytes
/// of an already-saved sequence so iOS's `.fileExporter` can
/// copy them to the user-picked destination. The sequence must
/// have been written to `sourcePath` before the exporter
/// presents; for new-but-unsaved sequences the caller saves to
/// the current path first (or falls back to empty XML so the
/// exporter still produces a file).
struct XLSequenceExportDoc: FileDocument {
    static var readableContentTypes: [UTType] { [kXSQFileType] }
    static var writableContentTypes: [UTType] { [kXSQFileType] }

    let sourcePath: String

    init(sourcePath: String) { self.sourcePath = sourcePath }

    init(configuration: ReadConfiguration) throws { sourcePath = "" }

    func fileWrapper(configuration: WriteConfiguration) throws -> FileWrapper {
        if !sourcePath.isEmpty,
           let data = try? Data(contentsOf: URL(fileURLWithPath: sourcePath)) {
            return FileWrapper(regularFileWithContents: data)
        }
        return FileWrapper(regularFileWithContents: Data())
    }
}

/// F-2 / F-3 — responsive layout classification for the sequencer
/// shell. Derived from `horizontalSizeClass` + measured width so we
/// can distinguish "11" fullscreen or narrow Stage Manager" from
/// "12.9" fullscreen" even though both report `.regular`.
enum PreviewLayoutMode {
    /// Slide Over / very narrow Stage Manager split. Inspector
    /// collapses to a sheet; a single preview is docked at a time
    /// with a swap picker to change it. Detach controls hidden —
    /// Stage Manager is the escape hatch for moving panels out.
    case compact
    /// 11" iPad fullscreen or medium Stage Manager (roughly
    /// 1024-1200 pt wide). Inspector stays as sidebar; one preview
    /// docked with a swap picker; the other can detach via the
    /// View menu.
    case regularNarrow
    /// 12.9"+ fullscreen or wide Stage Manager (≥1200 pt).
    /// Side-by-side House + Model previews above the grid,
    /// matching the desktop layout intent.
    case regularWide
}

/// F-3 — which preview sits in the single-preview slot on the
/// narrow / compact layouts. Persisted as a user preference so the
/// last selection is remembered across launches.
enum DockedPreviewKind: String, CaseIterable {
    case house
    case model
}

struct SequencerView: View {
    @Environment(SequencerViewModel.self) var viewModel
    @Environment(\.openWindow) private var openWindow
    @Environment(\.horizontalSizeClass) private var horizontalSizeClass
    // Shared with SequencerGridV2View so toolbar zoom and in-grid
    // pinch-to-zoom drive the same state.
    @State private var timeline = TimelineState()
    // Persisted preview-pane height. Default of 280 reads well on a
    // 10" iPad; 13" users can drag up to 360-380 pt. Clamp range is
    // intentionally wide — the drag handle constrains it, and we
    // also clamp against the live viewport so the grid never gets
    // squeezed out of view.
    @AppStorage("previewPaneHeight") private var previewPaneHeight: Double = 280
    private static let previewMinHeight: Double = 160
    private static let previewMaxHeight: Double = 800

    // Persisted inspector-pane width. 340 fits all four segmented
    // tabs ("Effect | Colors | Blending | Buffer") on first launch;
    // users can drag wider for cramped controls or narrower to give
    // the grid more room. Like the preview height we also clamp
    // against the live viewport so the grid never gets squeezed.
    @AppStorage("inspectorPaneWidth") private var inspectorPaneWidth: Double = 340
    private static let inspectorMinWidth: Double = 280
    private static let inspectorMaxWidth: Double = 720

    // F-3 narrow-mode docked-preview selection. @AppStorage until
    // F-5 lifts this to @SceneStorage.
    @AppStorage("dockedPreview") private var dockedPreviewRaw: String = DockedPreviewKind.house.rawValue
    private var dockedPreview: Binding<DockedPreviewKind> {
        Binding(
            get: { DockedPreviewKind(rawValue: dockedPreviewRaw) ?? .house },
            set: { dockedPreviewRaw = $0.rawValue }
        )
    }

    // F-2 / F-3 layout breakpoints. sizeClass `.compact` covers
    // Slide Over and the narrowest Stage Manager splits; inside
    // `.regular`, 1200 pt separates "11" narrow" from "12.9" wide".
    private func layoutMode(for width: CGFloat) -> PreviewLayoutMode {
        if horizontalSizeClass == .compact { return .compact }
        if width < 1200 { return .regularNarrow }
        return .regularWide
    }

    var body: some View {
        GeometryReader { geo in
            // Cap the preview at roughly 2/3 of the viewport so the grid
            // + palette always have room even after an over-eager drag.
            // The drag handler also clamps, but honoring the viewport
            // here keeps stored values sensible across device rotations
            // and size classes.
            let cap = max(Self.previewMinHeight,
                          min(Self.previewMaxHeight,
                              geo.size.height * 0.65))
            let effectiveH = min(max(previewPaneHeight,
                                     Self.previewMinHeight), cap)
            let mode = layoutMode(for: geo.size.width)
            // Inspector width: clamp against viewport so the grid
            // always retains at least ~40% of the window even after
            // an over-eager drag.
            let inspectorCap = max(Self.inspectorMinWidth,
                                   min(Self.inspectorMaxWidth,
                                       geo.size.width * 0.6))
            let effectiveInspectorW = min(max(inspectorPaneWidth,
                                              Self.inspectorMinWidth),
                                          inspectorCap)
            // In landscape on a regular-width iPad with the inspector
            // visible, give the settings panel the full vertical span
            // by tucking the preview band above just the grid column.
            // Portrait and compact keep the previews stretching the
            // full window width above the grid+sidebar row.
            let inspectorFullHeight = mode != .compact
                && viewModel.showInspector
                && geo.size.width > geo.size.height
            VStack(spacing: 0) {
                toolbar
                Divider()

                if inspectorFullHeight {
                    HStack(spacing: 0) {
                        VStack(spacing: 0) {
                            if viewModel.showPreview {
                                previewBand(mode: mode, effectiveH: effectiveH)
                                previewResizeHandle(cap: cap)
                            }
                            SequencerGridV2View(timeline: timeline)
                                .frame(maxWidth: .infinity, maxHeight: .infinity)
                        }
                        inspectorResizeHandle(cap: inspectorCap)
                        EffectSettingsView()
                            .frame(width: effectiveInspectorW)
                    }
                } else {
                    if viewModel.showPreview {
                        previewBand(mode: mode, effectiveH: effectiveH)
                        previewResizeHandle(cap: cap)
                    }

                    HStack(spacing: 0) {
                        SequencerGridV2View(timeline: timeline)
                            .frame(maxWidth: .infinity, maxHeight: .infinity)
                        // F-2: inspector stays as a resizable sidebar
                        // on regular widths. In compact mode the
                        // sidebar is dropped and the inspector is
                        // presented as a sheet instead (see the
                        // `.sheet(...)` modifier further down).
                        if mode != .compact, viewModel.showInspector {
                            inspectorResizeHandle(cap: inspectorCap)
                            EffectSettingsView()
                                .frame(width: effectiveInspectorW)
                        }
                    }
                }

                EffectPaletteView()
            }
            // F-2 compact inspector — same toggle (viewModel.showInspector),
            // but presented as a sheet instead of inline so the grid keeps
            // its full width.
            .sheet(isPresented: compactInspectorBinding(mode: mode)) {
                EffectSettingsView()
                    .environment(viewModel)
            }
        }
        .confirmationDialog("Unsaved Changes",
                            isPresented: $showingUnsavedPrompt,
                            titleVisibility: .visible) {
            Button("Save and Close") {
                if viewModel.saveSequence() {
                    Task { await viewModel.closeSequence() }
                }
            }
            Button("Discard Changes", role: .destructive) {
                Task { await viewModel.closeSequence() }
            }
            Button("Cancel", role: .cancel) { }
        } message: {
            Text("This sequence has unsaved changes.")
        }
        .confirmationDialog("Revert to Last Saved?",
                            isPresented: $showingRevertPrompt,
                            titleVisibility: .visible) {
            Button("Revert", role: .destructive) {
                Task { await viewModel.revertToLastSaved() }
            }
            Button("Cancel", role: .cancel) { }
        } message: {
            Text("All unsaved changes will be lost.")
        }
        .fileExporter(
            isPresented: $showingSaveAsExporter,
            document: saveAsDoc,
            contentType: kXSQFileType,
            defaultFilename: saveAsDefaultName
        ) { result in
            if case .success(let url) = result {
                if viewModel.saveSequenceAs(path: url.path) {
                    // LIFE-1 — the file is already written by the exporter, so
                    // this is an informational guard: warn (non-blocking) when
                    // the new location is outside the show / media folders, so
                    // the user knows it won't be auto-managed with the show.
                    if !viewModel.document.pathIs(inShowOrMediaFolder: url.path) {
                        saveAsOutsideWarning = url.path
                    }
                }
            }
            saveAsDoc = nil
        }
        .alert("Save-As Failed",
               isPresented: Binding(
                get: { saveAsError != nil },
                set: { if !$0 { saveAsError = nil } }
               )) {
            Button("OK", role: .cancel) { saveAsError = nil }
        } message: {
            Text(saveAsError ?? "")
        }
        .alert("Saved Outside Show Folder",
               isPresented: Binding(
                get: { saveAsOutsideWarning != nil },
                set: { if !$0 { saveAsOutsideWarning = nil } }
               )) {
            Button("OK", role: .cancel) { saveAsOutsideWarning = nil }
        } message: {
            Text("The sequence was saved outside the show folder and configured media folders. It won't be automatically found or packaged with the show. Consider saving it inside the show folder.")
        }
        .alert("Output to Lights",
               isPresented: Binding(
                get: { outputAlertMessage != nil },
                set: { if !$0 { outputAlertMessage = nil } }
               )) {
            Button("OK", role: .cancel) { outputAlertMessage = nil }
        } message: {
            Text(outputAlertMessage ?? "")
        }
        .sheet(isPresented: Bindable(viewModel).showingSequenceSettings) {
            SequenceSettingsSheet()
                .environment(viewModel)
        }
        .sheet(isPresented: Bindable(viewModel).showingImportEffects) {
            ImportEffectsView(viewModel: viewModel) {
                viewModel.showingImportEffects = false
            }
            .presentationSizing(.page)
        }
        // F-4 menu routing — one-shot tokens bumped by the
        // WindowGroup's `.commands` block. Save As and Close involve
        // file-exporter / dirty-prompt flows that live here on the
        // view; observing a monotonic counter makes the command
        // invocation idempotent w.r.t. SwiftUI state resets.
        .onChange(of: viewModel.saveAsRequestToken) { _, _ in
            startSaveAs()
        }
        .onChange(of: viewModel.closeRequestToken) { _, _ in
            if viewModel.checkDirtyNow() {
                showingUnsavedPrompt = true
            } else {
                Task { await viewModel.closeSequence() }
            }
        }
        // EFX-1 — Export Effects token: build the CSV then hand to fileExporter.
        .onChange(of: viewModel.exportEffectsRequestToken) { _, _ in
            startExportEffects()
        }
        .fileExporter(
            isPresented: $showingEffectsExporter,
            document: effectsExportDoc,
            contentType: kCSVFileType,
            defaultFilename: effectsExportDefaultName
        ) { _ in
            effectsExportDoc = nil
        }
        .alert("Export Effects Failed",
               isPresented: Binding(
                get: { effectsExportError != nil },
                set: { if !$0 { effectsExportError = nil } }
               )) {
            Button("OK", role: .cancel) { effectsExportError = nil }
        } message: {
            Text(effectsExportError ?? "")
        }
        // AI-2 — standalone AI Image sheet. Same AIImageGenerationSheet,
        // but the commit closure is a no-op (file is already in the show
        // folder; the sheet's commitImage() already staged it there).
        .sheet(isPresented: Bindable(viewModel).showingStandaloneAIImage) {
            AIImageGenerationSheet { _ in }
                .environment(viewModel)
        }
        .onChange(of: viewModel.revertRequestToken) { _, _ in
            showingRevertPrompt = true
        }
        // #6258 — command palette (⌘⇧K). Presented as a sheet; the
        // view-owned timeline is passed in so zoom commands can run.
        .sheet(isPresented: Bindable(viewModel).commandPalettePresented) {
            CommandPaletteSheet(timeline: timeline)
                .environment(viewModel)
                .presentationDetents([.medium, .large])
        }
        // F-4: expose the live timeline to menu-bar commands (zoom).
        // `SequencerScene`-level Commands use `@FocusedValue(\.timeline)`.
        // For the whole scene: the grid never takes SwiftUI focus, so a
        // plain focusedValue leaves the zoom commands disabled.
        .focusedSceneValue(\.timeline, timeline)
    }

    // MARK: - Export Effects (EFX-1)

    @State private var showingEffectsExporter = false
    @State private var effectsExportDoc: EffectsExportDoc? = nil
    @State private var effectsExportDefaultName: String = "Effects.csv"
    @State private var effectsExportError: String? = nil

    private func startExportEffects() {
        guard viewModel.isSequenceLoaded else { return }
        let tempPath = FileManager.default.temporaryDirectory
            .appendingPathComponent("Effects-\(UUID().uuidString).csv").path
        guard viewModel.document.exportEffectsReport(toPath: tempPath) else {
            effectsExportError = "Couldn't build the effects report."
            return
        }
        effectsExportDoc = EffectsExportDoc(sourcePath: tempPath)
        effectsExportDefaultName = "Effects.csv"
        showingEffectsExporter = true
    }

    // MARK: - Save As (E-1)

    @State private var showingSaveAsExporter = false
    @State private var saveAsDoc: XLSequenceExportDoc? = nil
    @State private var saveAsDefaultName: String = "Sequence.xsq"
    @State private var saveAsError: String? = nil
    // LIFE-1 — non-nil holds the path of a Save-As that landed outside the
    // show / media folders, driving an informational warning alert.
    @State private var saveAsOutsideWarning: String? = nil
    @State private var outputAlertMessage: String? = nil

    // MARK: - Sequence Settings (E-3)
    //
    // State moved to `SequencerViewModel.showingSequenceSettings` so
    // the F-4 menu command can flip it alongside the gear toolbar
    // button. No local @State here.

    /// Persist the current in-memory state to the existing path
    /// (so the bytes are up-to-date), then present the system
    /// file exporter. The exporter copies those bytes to the
    /// user-picked URL, and the completion handler updates the
    /// internal sequence path via `saveSequenceAs` so subsequent
    /// saves write to the new location.
    private func startSaveAs() {
        guard viewModel.isSequenceLoaded else {
            saveAsError = "No sequence is open."
            return
        }
        if viewModel.collab.blocksPlainSave {
            // A collaboration client's sequence lives in a private session
            // file; bring it up to date, then export that.
            _ = viewModel.document.saveSequence()
        } else if viewModel.isDirty {
            // Not interactive: Save As is about to write the edits
            // elsewhere, so a sequence someone else changed is left
            // alone rather than asked about here.
            _ = viewModel.saveSequence(interactive: false)
        }
        let path = viewModel.document.currentSequencePath()
        if path.isEmpty {
            saveAsError = "Cannot Save As — the sequence hasn't been saved yet. Use the New wizard to establish a first location."
            return
        }
        saveAsDoc = XLSequenceExportDoc(sourcePath: path)
        // Seed the exporter's default filename from the current
        // basename so the system picker opens on a sensible name.
        let base = (path as NSString).lastPathComponent
        saveAsDefaultName = base.isEmpty ? "Sequence.xsq" : base
        showingSaveAsExporter = true
    }

    /// Draggable divider below the preview pane. Vertical drag
    /// updates the persisted `previewPaneHeight`; the `cap` comes
    /// from the enclosing `GeometryReader` so the handle can never
    /// let the stored value exceed the current viewport.
    private func previewResizeHandle(cap: Double) -> some View {
        PreviewResizeHandle(
            height: Binding(
                get: { previewPaneHeight },
                set: { previewPaneHeight = min(max($0, Self.previewMinHeight), cap) }
            )
        )
    }

    /// Draggable divider on the leading edge of the inspector.
    /// Horizontal drag updates the persisted `inspectorPaneWidth`,
    /// clamped against the viewport-derived `cap`.
    private func inspectorResizeHandle(cap: Double) -> some View {
        InspectorResizeHandle(
            width: Binding(
                get: { inspectorPaneWidth },
                set: { inspectorPaneWidth = min(max($0, Self.inspectorMinWidth), cap) }
            )
        )
    }

    // MARK: - Toolbar

    @State private var showingUnsavedPrompt = false
    @State private var showingRevertPrompt = false
    /// Tracks whether the scene fills the device screen. When true,
    /// no Stage Manager / Slide Over close-pill is overlaying the
    /// top-left corner so the toolbar can hug the leading edge.
    @State private var sceneIsFullScreen: Bool = true
    @State private var showingVolume = false

    /// What the toolbar leaves out when the window is too narrow for
    /// everything, least used first. Each case adds to the one before it;
    /// what is left out is in the More menu, but for the position slider: the
    /// timeline seeks too.
    private enum ToolbarSize: CaseIterable, Comparable {
        case full
        /// Settings, 10 second jumps, replay; the volume slider opens from
        /// the speaker button.
        case medium
        case noName
        case noPositionSlider
        case noPaneToggles
        /// Save, play, render, undo and redo stay.
        case minimal
    }

    private var toolbar: some View {
        ViewThatFits(in: .horizontal) {
            ForEach(ToolbarSize.allCases, id: \.self) { toolbarRow($0) }
        }
        // Always as wide as the window: a wider toolbar would widen the
        // stack and push everything below it to the side.
        .frame(minWidth: 0, maxWidth: .infinity, alignment: .leading)
        .padding(.horizontal)
        .padding(.vertical, 8)
        // F-1: iPadOS 26 Stage Manager / Slide Over renders a
        // close/-/fullscreen pill (~75pt wide) at the window's
        // top-left as an overlay — it's NOT reported via safe-area
        // insets. `safeAreaPadding` is a no-op here, so hard-code
        // the clearance only when the pill is actually present.
        // `WindowingModeProbe` reports whether the scene fills the
        // device screen; in fullscreen the toolbar hugs the leading
        // edge, in windowed modes it clears the pill.
        .padding(.leading, sceneIsFullScreen ? 0 : 80)
        .background(.bar)
        // As wide as the toolbar, so that it reports again when the window
        // gets another size.
        .background(WindowingModeProbe(isFullScreen: $sceneIsFullScreen))
    }

    private func toolbarRow(_ size: ToolbarSize) -> some View {
        HStack(spacing: 12) {
            Button(action: {
                // Prompt if the user has unsaved edits; otherwise
                // close immediately.
                if viewModel.checkDirtyNow() {
                    showingUnsavedPrompt = true
                } else {
                    Task { await viewModel.closeSequence() }
                }
            }) {
                Image(systemName: "xmark")
            }

            // Save button — enabled when the sequence is dirty.
            // Long-press or the sibling arrow exposes Save As.
            Menu {
                if viewModel.collab.blocksPlainSave {
                    // A collaboration client's copy belongs to the host.
                    Button {
                        startSaveAs()
                    } label: {
                        Label("Save a Copy…", systemImage: "square.and.arrow.down.on.square")
                    }
                } else {
                    Button {
                        _ = viewModel.saveSequence()
                    } label: {
                        Label("Save", systemImage: "square.and.arrow.down")
                    }
                    .disabled(!viewModel.isDirty || viewModel.isReadOnly)
                }

                Button {
                    startSaveAs()
                } label: {
                    Label("Save As…", systemImage: "square.and.arrow.down.on.square")
                }
                .disabled(!viewModel.isSequenceLoaded)
            } label: {
                ZStack(alignment: .topTrailing) {
                    Image(systemName: viewModel.isReadOnly
                          ? "lock" : "square.and.arrow.down")
                    if viewModel.isDirty && !viewModel.isReadOnly {
                        Circle()
                            .fill(Color.orange)
                            .frame(width: 6, height: 6)
                            .offset(x: 3, y: -2)
                    }
                }
            } primaryAction: {
                // Read-only opens the menu (Save As) rather than a
                // no-op Save.
                if viewModel.collab.blocksPlainSave {
                    startSaveAs()
                } else if !viewModel.isReadOnly {
                    _ = viewModel.saveSequence()
                }
            }
            .disabled(!viewModel.isSequenceLoaded)

            if size < .medium { settingsButton }

            Divider().frame(height: 24)

            // Playback controls — always shown, works with or without audio.
            // Rewind-to-start / back-10s / play-pause / forward-10s layout
            // mirrors desktop `HousePreviewPanel`'s transport strip.
            if size < .minimal { rewindButton }
            if size < .medium { back10Button }
            if size < .minimal { stopButton }
            Button(action: { viewModel.togglePlayPause() }) {
                Image(systemName: viewModel.isPlaying ? "pause.fill" : "play.fill")
            }
            if size < .medium {
                forward10Button
                replayButton
            }

            // Shown only when a sequence is open.
            if size < .noPositionSlider,
               viewModel.isSequenceLoaded, viewModel.sequenceDurationMS > 0 {
                PositionSlider()
            }

            Divider().frame(height: 24)

            // Stays in sight while the lights are on.
            if size < .minimal || viewModel.isOutputting { outputButton }

            // Play position + duration already appear under the
            // view picker (SequencerGridV2View.topLeftCorner). The
            // redundant toolbar copy ate ~170pt of horizontal room
            // and forced the "Show Preview" label into a second line
            // in narrow / portrait layouts, so it's gone now.

            // Render-all button. Tier 1 memory-pressure handling
            // aborts in-flight renders, so users need a manual
            // restart path. Shows a spinner while rendering, the
            // `paintpalette` icon when idle (mirrors desktop).
            // Tapping during a render aborts the current pass and
            // starts a fresh one; a tap while it is still being set
            // up is ignored (`requestRenderAll`).
            Button(action: {
                viewModel.requestRenderAll()
            }) {
                if viewModel.isRendering {
                    // Determinate overall-progress gauge with percent.
                    // The bridge's renderProgressFraction can read 0
                    // right at kickoff (before any job reports a frame),
                    // so fall back to an indeterminate spinner until
                    // progress actually moves.
                    if viewModel.renderProgress > 0 {
                        Gauge(value: viewModel.renderProgress) {
                            EmptyView()
                        } currentValueLabel: {
                            Text("\(Int(viewModel.renderProgress * 100))")
                                .font(.system(size: 8))
                        }
                        .gaugeStyle(.accessoryCircularCapacity)
                        .scaleEffect(0.55)
                        .frame(width: 24, height: 24)
                    } else {
                        ProgressView()
                            .controlSize(.small)
                    }
                } else {
                    Image(systemName: "paintpalette")
                }
            }
            .disabled(!viewModel.isSequenceLoaded)
            .help("Render all effects")
            // Desktop opens its per-model progress dialog by double-
            // clicking the status gauge; long-press is the touch
            // equivalent on the control that carries the same gauge.
            .onLongPressGesture {
                viewModel.showingRenderProgress = true
            }

            // The session's status is always in sight. When it is narrow it
            // drops its text and replaces the button: a tap on it opens the
            // same window.
            if viewModel.collab.isVisible {
                if size < .minimal || hasCollabStatus { Divider().frame(height: 24) }
                if size < (hasCollabStatus ? .noPositionSlider : .minimal) { collaborateButton }
                if hasCollabStatus { CollabStatusChip(short: size >= .noPositionSlider) }
            }

            Spacer()

            if size < .noName {
                Text(viewModel.sequenceName ?? "")
                    .font(.headline)
                    .lineLimit(1)
                    .truncationMode(.middle)
                    // Room for a readable part of a long name, however
                    // long it is; it gets what the buttons leave free.
                    .frame(idealWidth: 70)
                    .layoutPriority(1)

                Spacer()
            }

            // Undo / Redo — shortcuts live in the F-4 `.commands`
            // block (XLightsCommands.swift); these toolbar buttons
            // are now tap-only.
            Button(action: { viewModel.undo() }) {
                Image(systemName: "arrow.uturn.backward")
            }
            .disabled(!viewModel.undoManager.canUndo)

            Button(action: { viewModel.redo() }) {
                Image(systemName: "arrow.uturn.forward")
            }
            .disabled(!viewModel.undoManager.canRedo)

            if size < .noPaneToggles {
                Divider().frame(height: 24)
                inspectorButton
                Divider().frame(height: 24)
                previewButton
            }

            if size < .minimal {
                Divider().frame(height: 24)
                HStack(spacing: 4) {
                    zoomOutButton
                    zoomInButton
                }
            }

            if viewModel.hasAudio, size < .minimal {
                if size < .medium {
                    Image(systemName: "speaker.fill")
                        .foregroundStyle(.secondary)
                    volumeSlider.frame(width: 80)
                } else {
                    volumeButton
                        .popover(isPresented: $showingVolume, arrowEdge: .top) { volumePopover }
                }
            }

            if size >= .medium {
                moreMenu(size)
                    .popover(isPresented: size == .minimal ? $showingVolume : .constant(false),
                             arrowEdge: .top) {
                        volumePopover
                    }
            }
        }
        .labelStyle(.iconOnly)
    }

    private var hasCollabStatus: Bool {
        viewModel.collab.isVisible && viewModel.collab.role != .none && viewModel.collab.state != .idle
    }

    /// Everything that `toolbarRow` leaves out at this size.
    private func moreMenu(_ size: ToolbarSize) -> some View {
        Menu {
            Section(viewModel.sequenceName ?? "") {
                settingsButton
            }
            Section {
                if size == .minimal {
                    rewindButton
                    stopButton
                }
                back10Button
                forward10Button
                replayButton
            }
            if size >= .noPaneToggles {
                Section {
                    inspectorButton
                    previewButton
                }
            }
            if size == .minimal {
                Section {
                    zoomOutButton
                    zoomInButton
                }
                .menuActionDismissBehavior(.disabled)
                Section {
                    outputButton
                    if viewModel.hasAudio { volumeButton }
                    if viewModel.collab.isVisible { collaborateButton }
                }
            }
        } label: {
            Label("More", systemImage: "ellipsis.circle")
        }
    }

    // Buttons that are in the toolbar or, when it is narrow, in its More menu.

    // Sequence Settings (E-3)
    private var settingsButton: some View {
        Button {
            viewModel.showingSequenceSettings = true
        } label: {
            Label("Sequence Settings…", systemImage: "gearshape")
        }
        .disabled(!viewModel.isSequenceLoaded)
    }

    private var rewindButton: some View {
        Button { viewModel.seekTo(ms: 0) } label: {
            Label("Rewind to Start", systemImage: "backward.end.fill")
        }
    }

    private var back10Button: some View {
        Button { viewModel.seekTo(ms: max(0, viewModel.playPositionMS - 10_000)) } label: {
            Label("Back 10 Seconds", systemImage: "gobackward.10")
        }
    }

    private var stopButton: some View {
        Button { viewModel.stop() } label: {
            Label("Stop", systemImage: "stop.fill")
        }
    }

    private var forward10Button: some View {
        Button {
            viewModel.seekTo(ms: min(viewModel.sequenceDurationMS,
                                     viewModel.playPositionMS + 10_000))
        } label: {
            Label("Forward 10 Seconds", systemImage: "goforward.10")
        }
    }

    // Replay Section (desktop ID_AUITOOLBAR_REPLAY_SECTION):
    // loops the selected time range via the existing loop-region
    // plumbing. Enabled only when a selection exists.
    private var replayButton: some View {
        Button { viewModel.replaySection() } label: {
            Label("Replay Section", systemImage: "repeat")
        }
        .disabled(!viewModel.hasReplaySectionSelection)
        .help("Replay selected section (loop)")
    }

    // Output to lights toggle — desktop's lightbulb. Yellow tint
    // when on so the active output state is hard to miss; a tap
    // while off that returns an error (no controllers, network
    // unreachable) routes through `outputAlertMessage` because
    // a silently-failing icon would just confuse testers.
    private var outputButton: some View {
        Button {
            if let err = viewModel.toggleOutput() {
                outputAlertMessage = err
            }
        } label: {
            if viewModel.isOutputting {
                Label("Stop Output to Lights", systemImage: "lightbulb.fill")
                    .foregroundStyle(Color.yellow)
            } else {
                Label("Output to Lights", systemImage: "lightbulb")
            }
        }
        .help(viewModel.isOutputting
              ? "Stop output to lights"
              : "Output to lights")
    }

    private var collaborateButton: some View {
        Button {
            viewModel.collab.sheetMode = viewModel.collab.role == .client ? .join : .host
            viewModel.collab.showingSheet = true
        } label: {
            Label("Collaborate", systemImage: viewModel.collab.inSession ? "person.2.fill" : "person.2")
        }
        .disabled(!viewModel.isSequenceLoaded)
        .help("Collaborate")
    }

    private var inspectorButton: some View {
        Button { viewModel.showInspector.toggle() } label: {
            Label(viewModel.showInspector ? "Hide Inspector" : "Show Inspector",
                  systemImage: "sidebar.trailing")
        }
    }

    // House icon stands in for the preview panes; filled = panes
    // shown, outline = hidden.
    private var previewButton: some View {
        Button { viewModel.togglePreview() } label: {
            Label(viewModel.showPreview ? "Hide Preview" : "Show Preview",
                  systemImage: viewModel.showPreview ? "house.fill" : "house")
        }
        .help(viewModel.showPreview ? "Hide Preview" : "Show Preview")
    }

    // Zoom — shares state with pinch-to-zoom on the grid.
    // Keyboard shortcuts for zoom live in the F-4 `.commands`
    // block, reading the timeline via `@FocusedValue`.
    private var zoomOutButton: some View {
        Button { timeline.zoom(to: timeline.pixelsPerMS / 1.5) } label: {
            Label("Zoom Out", systemImage: "minus.magnifyingglass")
        }
    }

    private var zoomInButton: some View {
        Button { timeline.zoom(to: timeline.pixelsPerMS * 1.5) } label: {
            Label("Zoom In", systemImage: "plus.magnifyingglass")
        }
    }

    private var volumeButton: some View {
        Button { showingVolume = true } label: {
            Label("Volume", systemImage: "speaker.wave.2")
        }
    }

    private var volumeSlider: some View {
        Slider(value: Binding(
            get: { Double(viewModel.volume) },
            set: { viewModel.setVolume(Int($0)) }
        ), in: 0...100) {
            Text("Volume")
        }
    }

    private var volumePopover: some View {
        HStack {
            Image(systemName: "speaker.fill")
            volumeSlider.frame(width: 200)
            Image(systemName: "speaker.wave.3.fill")
        }
        .foregroundStyle(.secondary)
        .padding()
        .presentationCompactAdaptation(.popover)
        // Gone with its button when the window gets another size: don't
        // open it again when the button comes back.
        .onDisappear { showingVolume = false }
    }

    // MARK: - Preview band (F-2 / F-3)

    /// Builds the preview region. In `regularWide` we stack House
    /// and Model side-by-side (the existing layout). In
    /// `compact` (Slide Over / very narrow Stage Manager) shows one
    /// preview at a time with a segmented picker to swap between
    /// them — there just isn't horizontal room for two. Every
    /// `.regular` width (narrow or wide) keeps the previews
    /// side-by-side since users prefer seeing both at once; the
    /// hidden preview in compact can still be opened in its own
    /// window via the View menu (F-4) or by swapping to it first
    /// and tapping Detach.
    @ViewBuilder
    private func previewBand(mode: PreviewLayoutMode,
                             effectiveH: Double) -> some View {
        switch mode {
        case .regularWide, .regularNarrow:
            HStack(spacing: 0) {
                embeddedModelPreview
                    .frame(maxWidth: .infinity)
                Divider()
                embeddedHousePreview
                    .frame(maxWidth: .infinity)
            }
            .frame(height: effectiveH)

        case .compact:
            VStack(spacing: 0) {
                HStack {
                    Picker("Preview", selection: dockedPreview) {
                        Text("House").tag(DockedPreviewKind.house)
                        Text("Model").tag(DockedPreviewKind.model)
                    }
                    .pickerStyle(.segmented)
                    .frame(maxWidth: 220)
                    Spacer()
                }
                .padding(.horizontal, 8)
                .padding(.top, 4)

                Group {
                    switch dockedPreview.wrappedValue {
                    case .house: embeddedHousePreview
                    case .model: embeddedModelPreview
                    }
                }
                .frame(maxWidth: .infinity, maxHeight: .infinity)
            }
            .frame(height: effectiveH)
        }
    }

    /// F-1 embedded House Preview with detach-on-tap placeholder
    /// swap. Factored so both layout branches reuse it.
    @ViewBuilder
    private var embeddedHousePreview: some View {
        if viewModel.housePreviewDetached {
            HousePreviewDockedPlaceholder()
        } else {
            HousePreviewView(onDetach: {
                viewModel.pendingDetachTokens.insert("house-preview")
                openWindow(id: "house-preview")
            })
        }
    }

    @ViewBuilder
    private var embeddedModelPreview: some View {
        if viewModel.modelPreviewDetached {
            ModelPreviewDockedPlaceholder()
        } else {
            ModelPreviewView(onDetach: {
                viewModel.pendingDetachTokens.insert("model-preview")
                openWindow(id: "model-preview")
            })
        }
    }

    /// F-2 compact inspector binding. Only presents as a sheet when
    /// the sizeClass is compact AND the user has asked for the
    /// inspector (same flag the sidebar branches check). Setting
    /// false dismisses and flips the view-model flag back.
    private func compactInspectorBinding(mode: PreviewLayoutMode) -> Binding<Bool> {
        Binding(
            get: { mode == .compact && viewModel.showInspector },
            set: { newValue in
                if !newValue { viewModel.showInspector = false }
            }
        )
    }
}

/// Position / seek slider of the toolbar (desktop HousePreview
/// SliderPosition): coarse one-gesture scrub across the whole sequence.
/// A view of its own because it follows `playPositionMS`: read in
/// `SequencerView`, that rebuilds the whole toolbar on every frame while
/// playing, and a busy iPad then misses taps in an open menu.
private struct PositionSlider: View {
    @Environment(SequencerViewModel.self) var viewModel
    /// While dragging we hold the scrub value locally so live playback
    /// `playPositionMS` updates don't fight the user's thumb, scrub-seek
    /// for audible feedback, and commit a final seek on release.
    @State private var isDragging = false
    @State private var dragMS: Double = 0

    var body: some View {
        Slider(
            value: Binding(
                get: { isDragging ? dragMS : Double(viewModel.playPositionMS) },
                set: { dragMS = $0 }
            ),
            in: 0...Double(viewModel.sequenceDurationMS),
            onEditingChanged: { editing in
                if editing {
                    isDragging = true
                    dragMS = Double(viewModel.playPositionMS)
                } else {
                    viewModel.seekTo(ms: Int(dragMS))
                    isDragging = false
                }
            }
        )
        .frame(width: 120)
        .onChange(of: dragMS) { _, newValue in
            if isDragging {
                viewModel.scrubSeekTo(ms: Int(newValue))
            }
        }
        .help("Seek position")
    }
}

/// Thin draggable divider that sits under the preview pane and
/// resizes it via a vertical drag. Wider hit strip than the visible
/// divider so it's a comfortable touch target; a three-dot grip
/// indicator in the middle makes the affordance visible.
private struct PreviewResizeHandle: View {
    @Binding var height: Double
    @State private var dragStartH: Double? = nil

    var body: some View {
        // Layered as three overlays on a fixed-height rectangle.
        // Earlier this was a ZStack with a VStack + `Spacer()` inside
        // it — the Spacer made the ZStack greedy and the handle blew
        // up to ~1/3 of the screen on first render. Overlays inherit
        // the Color.clear's height, so the handle stays 14pt tall
        // regardless of the siblings' layout priority.
        Color.clear
            .frame(height: 14)
            .overlay(alignment: .top) {
                // Top hairline matches the original fixed Divider.
                Rectangle()
                    .fill(Color(white: 0.25))
                    .frame(height: 0.5)
            }
            .overlay {
                HStack(spacing: 3) {
                    ForEach(0..<3, id: \.self) { _ in
                        Circle()
                            .fill(Color.secondary.opacity(0.6))
                            .frame(width: 3, height: 3)
                    }
                }
            }
            .contentShape(Rectangle())
            .gesture(
                DragGesture()
                    .onChanged { value in
                        if dragStartH == nil { dragStartH = height }
                        if let start = dragStartH {
                            height = start + value.translation.height
                        }
                    }
                    .onEnded { _ in dragStartH = nil }
            )
    }
}

/// Thin draggable divider on the leading edge of the inspector
/// sidebar. Horizontal drag resizes the panel — leftward widens it
/// (handle is on the panel's leading edge), rightward narrows it.
/// Mirrors `PreviewResizeHandle`'s overlay-on-Color.clear pattern
/// to keep the strip a fixed 14pt wide regardless of siblings.
private struct InspectorResizeHandle: View {
    @Binding var width: Double
    @State private var dragStartW: Double? = nil

    var body: some View {
        Color.clear
            .frame(width: 14)
            .overlay(alignment: .leading) {
                Rectangle()
                    .fill(Color(white: 0.25))
                    .frame(width: 0.5)
            }
            .overlay {
                VStack(spacing: 3) {
                    ForEach(0..<3, id: \.self) { _ in
                        Circle()
                            .fill(Color.secondary.opacity(0.6))
                            .frame(width: 3, height: 3)
                    }
                }
            }
            .contentShape(Rectangle())
            .gesture(
                DragGesture()
                    .onChanged { value in
                        if dragStartW == nil { dragStartW = width }
                        if let start = dragStartW {
                            width = start - value.translation.width
                        }
                    }
                    .onEnded { _ in dragStartW = nil }
            )
    }
}

