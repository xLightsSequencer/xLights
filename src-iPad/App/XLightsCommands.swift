import SwiftUI

// F-4 — iPadOS 26 menu bar.
//
// Attached to the main `WindowGroup` in `XLightsApp.swift` via
// `.commands { XLSequencerCommands(viewModel: viewModel) }`. Each
// item calls the same code path the pre-F-4 visible / hidden
// toolbar shortcut buttons did, but now surfaces in the hardware-
// keyboard menu bar for discoverability.
//
// Actions that need view-owned state (Save As file exporter,
// Sequence Settings sheet, Close dirty-prompt, Display Elements
// sheet) flip flags / bump tokens on `SequencerViewModel`; the
// owning view observes and performs the actual presentation (see
// `.onChange(of: viewModel.saveAsRequestToken)` et al in
// `SequencerView`).
//
// Zoom commands depend on the timeline state which is view-owned,
// so they read it via `@FocusedValue(\.timeline)` exposed by
// `SequencerView.focusedValue(\.timeline, timeline)`.

struct XLSequencerCommands: Commands {
    let viewModel: SequencerViewModel

    /// Builds an Undo/Redo menu title that appends the pending action
    /// name when one is set (e.g. "Undo Move Effect"), falling back to
    /// the bare verb when nothing is undoable or no name was assigned.
    private func undoMenuTitle(_ verb: String, _ enabled: Bool, _ actionName: String) -> String {
        guard enabled, !actionName.isEmpty else { return verb }
        return "\(verb) \(actionName)"
    }

    var body: some Commands {
        // File menu — replacing the default "New Item" / "Save Item"
        // groups so our items live where users expect them on iPadOS.
        CommandGroup(replacing: .newItem) { }   // clear "New Window"
        CommandGroup(replacing: .saveItem) {
            Button("Close") {
                viewModel.closeRequestToken &+= 1
            }
            .keyboardShortcut("w", modifiers: [.command])
            .disabled(!viewModel.isSequenceLoaded || viewModel.isBusyLoading)

            Divider()

            Button("Save") { _ = viewModel.saveSequence() }
                .keyboardShortcut("s", modifiers: [.command])
                .disabled(!viewModel.isDirty || viewModel.isReadOnly || viewModel.isBusyLoading)

            Button("Save As…") {
                viewModel.saveAsRequestToken &+= 1
            }
            .keyboardShortcut("s", modifiers: [.command, .shift])
            .disabled(!viewModel.isSequenceLoaded || viewModel.isBusyLoading)

            Button("Revert to Last Saved…") {
                viewModel.revertRequestToken &+= 1
            }
            .disabled(!viewModel.isDirty || !viewModel.isSequenceLoaded || viewModel.isBusyLoading)

            Button("Back Up Show Folder…") {
                viewModel.showingShowFolderBackupConfirm = true
            }
            .disabled(!viewModel.isShowFolderLoaded || viewModel.showFolderBackupInProgress
                       || viewModel.isBusyLoading)

            Button("Restore Backup…") {
                viewModel.showingRestoreBackup = true
            }
            .disabled(!viewModel.isShowFolderLoaded || viewModel.isBusyLoading)

            Divider()

            Button("Sequence Settings…") {
                viewModel.showingSequenceSettings = true
            }
            .disabled(!viewModel.isSequenceLoaded || viewModel.isBusyLoading)
        }

        // Edit menu — Undo / Redo replace the system defaults;
        // Pasteboard group gets Cut / Copy / Paste / Duplicate / Delete.
        CommandGroup(replacing: .undoRedo) {
            // Surface the descriptive action name (set at the ~26
            // setActionName call sites) so the menu reads "Undo Move
            // Effect" rather than a bare "Undo" — matches desktop and
            // the platform convention. Falls back to the bare verb
            // when no named action is pending.
            Button(undoMenuTitle("Undo", viewModel.undoManager.canUndo,
                                  viewModel.undoManager.undoActionName)) {
                viewModel.undo()
            }
                .keyboardShortcut("z", modifiers: [.command])
                .disabled(!viewModel.undoManager.canUndo)

            Button(undoMenuTitle("Redo", viewModel.undoManager.canRedo,
                                  viewModel.undoManager.redoActionName)) {
                viewModel.redo()
            }
                .keyboardShortcut("z", modifiers: [.command, .shift])
                .disabled(!viewModel.undoManager.canRedo)
        }
        CommandGroup(replacing: .pasteboard) {
            Button("Cut") { viewModel.cutSelectedEffects() }
                .keyboardShortcut("x", modifiers: [.command])
                .disabled(viewModel.selectedEffect == nil
                           && viewModel.selectedEffects.isEmpty)

            Button("Copy") { viewModel.copySelectedEffects() }
                .keyboardShortcut("c", modifiers: [.command])
                .disabled(viewModel.selectedEffect == nil
                           && viewModel.selectedEffects.isEmpty)

            Button("Paste") {
                let rowIdx = viewModel.selectedEffect?.rowIndex
                    ?? viewModel.rows.firstIndex(where: { $0.timing == nil })
                    ?? 0
                viewModel.pasteEffect(rowIndex: rowIdx,
                                       startMS: viewModel.playPositionMS)
            }
            .keyboardShortcut("v", modifiers: [.command])
            .disabled(!viewModel.hasClipboard)

            // #5064 — paste copied effects back at their original
            // absolute timeline positions (row + ms), ignoring the
            // play head. Only enabled when the clipboard carries the
            // copy-time anchor.
            Button("Paste at Original Time") { viewModel.pasteAtOriginalTime() }
                .keyboardShortcut("v", modifiers: [.command, .option])
                .disabled(!viewModel.clipboardHasOriginalTime)

            Button("Duplicate") { viewModel.duplicateSelectedEffect() }
                .keyboardShortcut("d", modifiers: [.command])
                .disabled(viewModel.selectedEffect == nil)

            Divider()

            // SEQ-3 — select every effect across all model rows. ⌘A
            // yields to text-field select-all while a field is first
            // responder, so this only fires in the grid context.
            Button("Select All") { viewModel.selectAllEffects() }
                .keyboardShortcut("a", modifiers: [.command])
                .disabled(!viewModel.hasAnyEffectToSelect)

            Button("Delete") { viewModel.deleteSelectedEffects() }
                .keyboardShortcut(.delete, modifiers: [])
                .disabled(viewModel.selectedEffect == nil
                           && viewModel.selectedEffects.isEmpty)

            Button("Clear Selection") { viewModel.clearSelection() }
                .keyboardShortcut(.escape, modifiers: [])
                .disabled(viewModel.selectedEffect == nil
                           && viewModel.selectedEffects.isEmpty)

            Divider()

            // Desktop KeyBindings LOCK_EFFECT=l / UNLOCK_EFFECT=u —
            // explicit states, not a toggle, so a mixed multi-selection
            // ends up all locked (or all unlocked).
            Button("Lock Effect") { viewModel.setLockOnSelectedEffects(true) }
                .keyboardShortcut("l", modifiers: [])
                .disabled(viewModel.selectedEffect == nil
                           && viewModel.selectedEffects.isEmpty)

            Button("Unlock Effect") { viewModel.setLockOnSelectedEffects(false) }
                .keyboardShortcut("u", modifiers: [])
                .disabled(viewModel.selectedEffect == nil
                           && viewModel.selectedEffects.isEmpty)

            Divider()

            // Desktop KeyBindings TIMING_ADD=t / TIMING_SPLIT=s. Both
            // act on the active timing track at the play marker and are
            // meant to be used *during* playback — tapping out beats as
            // the audio runs is the workflow they exist for.
            Button("Add Timing Mark") { viewModel.addTimingMarkAtPlayMarker() }
                .keyboardShortcut("t", modifiers: [])
                .disabled(!viewModel.canAddTimingMarkAtPlayMarker)

            Button("Split Timing Mark") { viewModel.splitTimingMarkAtPlayMarker() }
                .keyboardShortcut("s", modifiers: [])
                .disabled(!viewModel.canSplitTimingMarkAtPlayMarker)

            Divider()

            // Desktop INSERT_LAYER_ABOVE=⇧i / INSERT_LAYER_BELOW=⇧a /
            // TOGGLE_ELEMENT_EXPAND=⇧x. All three act on the selected
            // effect's row — the keyboard route to the row-header
            // context-menu entries.
            Button("Insert Layer Above") {
                viewModel.insertLayerRelativeToSelection(above: true)
            }
            .keyboardShortcut("i", modifiers: [.shift])
            .disabled(viewModel.selectedEffect == nil)

            Button("Insert Layer Below") {
                viewModel.insertLayerRelativeToSelection(above: false)
            }
            .keyboardShortcut("a", modifiers: [.shift])
            .disabled(viewModel.selectedEffect == nil)

            Button("Toggle Element Expand") {
                viewModel.toggleElementExpandForSelection()
            }
            .keyboardShortcut("x", modifiers: [.shift])
            .disabled(viewModel.selectedEffect == nil)

            Divider()

            // B4 modified-arrow editing — Shift stretches end, Ctrl
            // fine-nudges start+end (1 ms), Option(Alt) nudges by one
            // frame interval. Duration preserved for the nudges;
            // stretch is end-only. All clamped against the selected
            // effect's neighbours. Mirrors desktop's convention.
            Menu("Nudge Selection") {
                Button("Stretch End Back") {
                    viewModel.stretchSelectedEffectEnd(by: -viewModel.frameIntervalMS)
                }
                .keyboardShortcut(.leftArrow, modifiers: [.shift])
                .disabled(viewModel.selectedEffect == nil)

                Button("Stretch End Forward") {
                    viewModel.stretchSelectedEffectEnd(by: viewModel.frameIntervalMS)
                }
                .keyboardShortcut(.rightArrow, modifiers: [.shift])
                .disabled(viewModel.selectedEffect == nil)

                Divider()

                Button("Nudge Back 1 ms") {
                    viewModel.nudgeSelectedEffect(by: -1)
                }
                .keyboardShortcut(.leftArrow, modifiers: [.control])
                .disabled(viewModel.selectedEffect == nil)

                Button("Nudge Forward 1 ms") {
                    viewModel.nudgeSelectedEffect(by: 1)
                }
                .keyboardShortcut(.rightArrow, modifiers: [.control])
                .disabled(viewModel.selectedEffect == nil)

                Divider()

                Button("Nudge Back One Frame") {
                    viewModel.nudgeSelectedEffect(by: -viewModel.frameIntervalMS)
                }
                .keyboardShortcut(.leftArrow, modifiers: [.option])
                .disabled(viewModel.selectedEffect == nil)

                Button("Nudge Forward One Frame") {
                    viewModel.nudgeSelectedEffect(by: viewModel.frameIntervalMS)
                }
                .keyboardShortcut(.rightArrow, modifiers: [.option])
                .disabled(viewModel.selectedEffect == nil)

                Divider()

                // B13: stretch the effect's start / end to butt
                // the adjacent neighbour. Keyboard-only on desktop;
                // handy when tidying a sequence after edits.
                Button("Extend to Previous Effect") {
                    viewModel.extendSelectedEffectToPrevious()
                }
                .keyboardShortcut(.leftArrow, modifiers: [.shift, .command])
                .disabled(viewModel.selectedEffect == nil)

                Button("Extend to Next Effect") {
                    viewModel.extendSelectedEffectToNext()
                }
                .keyboardShortcut(.rightArrow, modifiers: [.shift, .command])
                .disabled(viewModel.selectedEffect == nil)

                Divider()

                // B6: hop to adjacent active timing mark. Uses
                // Ctrl+PageUp / Ctrl+PageDown (the iPad keyboard
                // can produce PageUp/PageDown with Fn+Arrow on a
                // Magic Keyboard), matching desktop's binding.
                Button("Nudge to Previous Timing Mark") {
                    viewModel.nudgeSelectedEffectToTimingMark(direction: -1)
                }
                .keyboardShortcut(.pageUp, modifiers: [.control])
                .disabled(viewModel.selectedEffect == nil)

                Button("Nudge to Next Timing Mark") {
                    viewModel.nudgeSelectedEffectToTimingMark(direction: 1)
                }
                .keyboardShortcut(.pageDown, modifiers: [.control])
                .disabled(viewModel.selectedEffect == nil)
            }
            .disabled(viewModel.selectedEffect == nil)

            // A second group placed after .pasteboard is dropped once this
            // one replaces it, so these belong in here.
            XLFindAndPresetCommands(viewModel: viewModel)
        }

        // View menu — iPadOS 26 provides a default View menu for
        // system items (Enter Full Screen, etc). Using
        // `CommandMenu("View")` creates a duplicate next to it; the
        // correct path is `CommandGroup(after: .sidebar)` which
        // appends our items into the existing menu.
        CommandGroup(after: .sidebar) {
            Button(viewModel.showPreview ? "Hide Preview" : "Show Preview") {
                viewModel.togglePreview()
            }
            .keyboardShortcut("1", modifiers: [.command])
            .disabled(!viewModel.isSequenceLoaded)

            Button(viewModel.showInspector ? "Hide Inspector" : "Show Inspector") {
                viewModel.showInspector.toggle()
            }
            .keyboardShortcut("2", modifiers: [.command])
            .disabled(!viewModel.isSequenceLoaded)

            Divider()

            XLZoomCommands(viewModel: viewModel)

            Divider()

            // F-1 — open / dismiss the dedicated House / Model
            // Preview scenes + each of the four inspector tabs.
            // `openWindow` / `dismissWindow` live in Environment
            // and must be read inside a View body, so the actions
            // are funnelled through helper views.
            XLPreviewDetachCommands(viewModel: viewModel)

            Divider()

            XLInspectorDetachCommands(viewModel: viewModel)

            Divider()

            XLDockAllCommands(viewModel: viewModel)

            Divider()

            Button("Edit Display Elements…") {
                viewModel.showingDisplayElements = true
            }
            .keyboardShortcut("d", modifiers: [.command, .shift])
            .disabled(!viewModel.isSequenceLoaded)

            Button("Jukebox…") {
                viewModel.showingJukebox = true
            }
            .disabled(!viewModel.isSequenceLoaded)
        }

        // Tools menu — placeholder for the long list of desktop Tools
        // entries that will land on iPad over time. v1 has just Import
        // Effects, but the menu is here so future items (Test Lights,
        // Convert, Package Sequence, Color Manager, Effects Settings
        // Search, Generate Custom Model, …) can drop in without menu
        // reshuffling.
        CommandMenu("Tools") {
            Button("Import Effects…") {
                viewModel.showingImportEffects = true
            }
            .disabled(!viewModel.isSequenceLoaded)

            Button("Check Sequence…") {
                viewModel.showingCheckSequence = true
            }
            .disabled(!viewModel.isSequenceLoaded)

            // Tools → Test (desktop PixelTestDialog). Show-setup task, so
            // it stays enabled with no sequence open.
            Button("Test Lights…") {
                viewModel.showingLightTest = true
            }

            // Desktop Tools ▸ "Effect Symbols" + "Convert All Symbols to
            // Effects" (xLightsMain.cpp). Creating / linking is on the
            // grid's effect menu, matching desktop's right-click.
            Button("Effect Symbols…") {
                viewModel.showingEffectSymbols = true
            }
            .disabled(!viewModel.isSequenceLoaded)

            // Find Effect Data (desktop View ▸ Windows ▸ Find Effect
            // Data). Query effects by type / settings-text / model and
            // jump to a result.
            Button("Find Effect Data…") {
                viewModel.showingFindEffectData = true
            }
            .disabled(!viewModel.isSequenceLoaded)

            // CLN-1 — Tools → Cleanup File Locations. Sweeps every
            // referenced external media file into the show folder and
            // rewrites effect references. Non-undoable (the sheet warns).
            Button("Cleanup File Locations…") {
                viewModel.showingCleanupFileLocations = true
            }
            .disabled(!viewModel.isSequenceLoaded)

            // Tools → Search for Show Folders. Scans a user-picked
            // folder tree for directories containing
            // xlights_rgbeffects.xml and offers to switch to one.
            Button("Search for Show Folders…") {
                viewModel.showingSearchShowFolders = true
            }

            // Tools → User Lyric Dictionary. Edits the show folder's
            // `user_dictionary` (word → phoneme list) consumed by the
            // core lyric breakdown.
            Button("User Lyric Dictionary…") {
                viewModel.showingUserLyricDictionary = true
            }
            .disabled(!viewModel.isShowFolderLoaded)

            // Tools → Download Sequences/Lyrics (desktop
            // VendorMusicDialog). Browses the music-vendor catalog and
            // downloads sequences (.zip) / lyrics (.xtiming) into the
            // show folder. Needs a show folder to download into.
            Button("Download Sequences / Lyrics…") {
                viewModel.showingMusicBrowser = true
            }
            .disabled(!viewModel.isShowFolderLoaded)

            Divider()

            // J-0 — Layout Editor (read-only in J-0; mutation lands in
            // J-1+). Opens its own WindowGroup so the user can keep
            // the sequencer visible alongside it on a 13" iPad.
            // Disabled until a show folder loads — there's nothing to
            // edit before models exist.
            EditLayoutMenuItem(viewModel: viewModel)

            Divider()

            // EFX-1 — Tools → Export Effects. Writes the per-effect CSV
            // (same columns as desktop ExportEffects.cpp). Triggers a
            // fileExporter flow observed in SequencerView.
            Button("Export Effects…") {
                viewModel.exportEffectsRequestToken &+= 1
            }
            .disabled(!viewModel.isSequenceLoaded)

            Divider()

            // AI-2 — Tools → Generate AI Image. Presents
            // AIImageGenerationSheet in standalone mode (saves to show
            // folder, no effect context required).
            Button("Generate AI Image…") {
                viewModel.showingStandaloneAIImage = true
            }
            .disabled(!XLAIServices.shared().hasEnabledService(forCapability: XLAICapabilityImages))

            Divider()

            Button("AI Services…") {
                viewModel.showingAIServices = true
            }

            Divider()

            // Package Logs — bundles xLights logs, MetricKit
            // diagnostics, the active show folder XML, the open
            // sequence, and a device-info sidecar into a single
            // zip and hands it to the system share sheet. Always
            // enabled; useful even with no sequence loaded
            // (TestFlight crash debugging).
            Button("Package Logs…") {
                Task { @MainActor in
                    if let url = await viewModel.packageLogs() {
                        XLPresentShareSheet(items: [url])
                    }
                }
            }

            // EX-11 — Tools → Package Sequence. Builds a `.xsqz`
            // of the current sequence + media for sharing (mirrors
            // desktop). Disabled until a sequence is loaded since
            // there's nothing to package otherwise.
            Button("Package Sequence…") {
                viewModel.showingPackageSequence = true
            }
            .disabled(!viewModel.isSequenceLoaded)

            // Tools → Export House Preview. Renders the whole house
            // preview offscreen at a chosen resolution (default 1080p)
            // and encodes it to .mp4 — independent of the on-screen
            // preview size.
            Button("Export House Preview…") {
                viewModel.showingExportHousePreview = true
            }
            .disabled(!viewModel.isSequenceLoaded)

            // Tools → Export Audio. Encodes the currently-displayed
            // audio (mix / stem / filtered band) to WAV or M4A and
            // shares it.
            Button("Export Audio…") {
                viewModel.showingExportAudio = true
            }
            .disabled(!viewModel.hasExportableAudio)

            Divider()

            // EX-4 — Tools → FPP Connect. Discover FPP instances and
            // upload batch-rendered .fseq files. Show folder must be
            // loaded so the sheet has fseqs to enumerate. The sheet is
            // hosted on the sequencer window only, so pull that window
            // to the front before flipping the flag — otherwise the
            // menu fires from the Layout Editor window and the sheet
            // never appears.
            FPPConnectMenuItem(viewModel: viewModel)

            Divider()

            // H-6 / T-2 — Tools → View Log. Live log viewer for
            // troubleshooting without leaving the device.
            Button("View Log…") {
                viewModel.showingLogViewer = true
            }

            Divider()

            // TOOLS-1b — Purge Render Cache. Frees disk/iCloud quota;
            // the next render repopulates.
            Button("Purge Render Cache") {
                viewModel.purgeRenderCache()
            }
            .disabled(!viewModel.isSequenceLoaded)

            // TOOLS-1 — Purge Download Cache. Vendor catalog, palette/model
            // images, shader/model downloads live in the shared file cache.
            // Independent of any open sequence.
            Button("Purge Download Cache") {
                viewModel.purgeDownloadCache()
            }
        }

        // Playback menu.
        CommandMenu("Playback") {
            Button(viewModel.isPlaying ? "Pause" : "Play") {
                viewModel.togglePlayPause()
            }
            .keyboardShortcut(.space, modifiers: [])
            .disabled(!viewModel.isSequenceLoaded)

            Button("Stop") { viewModel.stop() }
                .disabled(!viewModel.isSequenceLoaded)

            // Desktop ID_AUITOOLBAR_REPLAY_SECTION: loop the selected
            // time range. Sets the loop region to the selection's
            // bounds and starts loop playback. ⇧Space matches no
            // desktop key but reads naturally next to Play (Space).
            Button("Replay Section") { viewModel.replaySection() }
                .keyboardShortcut(.space, modifiers: [.shift])
                .disabled(!viewModel.isSequenceLoaded || !viewModel.hasReplaySectionSelection)

            Divider()

            // Kick off a fresh full-sequence render. Mirrors the
            // toolbar render button — useful when the Tier 1
            // memory-warning handler aborted an in-flight render
            // and the user wants to restart without reopening
            // the sequence. ⌘R matches the desktop shortcut.
            // Remains enabled during a render; the view model
            // aborts-then-restarts safely.
            Button("Render All") { viewModel.requestRenderAll() }
                .keyboardShortcut("r", modifiers: [.command])
                .disabled(!viewModel.isSequenceLoaded)

            // Desktop TOGGLE_RENDER — defer per-edit background renders
            // while editing heavily; resuming renders the deferred range.
            Button(viewModel.renderSuspended
                   ? "Resume Background Render"
                   : "Suspend Background Render") {
                viewModel.toggleRenderSuspended()
            }
            .keyboardShortcut("r", modifiers: [.command, .shift])
            .disabled(!viewModel.isSequenceLoaded)

            Divider()

            Button("Rewind to Start") { viewModel.seekTo(ms: 0) }
                .keyboardShortcut(.home, modifiers: [])
                .disabled(!viewModel.isSequenceLoaded)

            Button("Jump to End") {
                viewModel.seekTo(ms: viewModel.sequenceDurationMS)
            }
            .keyboardShortcut(.end, modifiers: [])
            .disabled(!viewModel.isSequenceLoaded)

            // ⌥← / ⌥→ are claimed by the Edit > Nudge Selection
            // submenu (B4 nudge-by-frame). "Back / Forward 10 Seconds"
            // stay as menu items without shortcuts — the toolbar
            // buttons still provide one-tap access.
            Button("Back 10 Seconds") {
                viewModel.seekTo(ms: max(0, viewModel.playPositionMS - 10_000))
            }
            .disabled(!viewModel.isSequenceLoaded)

            Button("Forward 10 Seconds") {
                viewModel.seekTo(ms: min(viewModel.sequenceDurationMS,
                                          viewModel.playPositionMS + 10_000))
            }
            .disabled(!viewModel.isSequenceLoaded)

            Divider()

            Menu("Speed") {
                // Desktop's 8-option set from
                // xLightsMain.cpp:SetPlaySpeed. Current speed gets a
                // checkmark by rendering with a Label that includes a
                // checkmark image when it matches playSpeed.
                ForEach(XLPlaybackSpeeds.options, id: \.rate) { opt in
                    Button {
                        viewModel.setPlaybackSpeed(opt.rate)
                    } label: {
                        if abs(viewModel.playSpeed - opt.rate) < 0.001 {
                            Label(opt.label, systemImage: "checkmark")
                        } else {
                            Text(opt.label)
                        }
                    }
                }
            }
            .disabled(!viewModel.isSequenceLoaded)

            Divider()

            Button("Previous Frame") {
                viewModel.seekTo(ms: viewModel.playPositionMS
                                      - viewModel.frameIntervalMS)
            }
            .keyboardShortcut(",", modifiers: [])
            .disabled(!viewModel.isSequenceLoaded)

            Button("Next Frame") {
                viewModel.seekTo(ms: viewModel.playPositionMS
                                      + viewModel.frameIntervalMS)
            }
            .keyboardShortcut(".", modifiers: [])
            .disabled(!viewModel.isSequenceLoaded)

            Divider()

            // Arrow-key effect navigation. Disabled when no effect is
            // selected; the same keys are used for "Back/Forward 10
            // seconds" with `.option` so only the modifier-less form
            // is gated on selection.
            Button("Previous Effect") { viewModel.selectPreviousEffect() }
                .keyboardShortcut(.leftArrow, modifiers: [])
                .disabled(viewModel.selectedEffect == nil)

            Button("Next Effect") { viewModel.selectNextEffect() }
                .keyboardShortcut(.rightArrow, modifiers: [])
                .disabled(viewModel.selectedEffect == nil)

            Button("Effect Above") { viewModel.selectEffectAbove() }
                .keyboardShortcut(.upArrow, modifiers: [])
                .disabled(viewModel.selectedEffect == nil)

            Button("Effect Below") { viewModel.selectEffectBelow() }
                .keyboardShortcut(.downArrow, modifiers: [])
                .disabled(viewModel.selectedEffect == nil)

            // Desktop Up/Down arrows move the effect between layers;
            // iPad arrows are taken by selection nav, so layer moves
            // ride ⌥↑ / ⌥↓ (mirrors the ⌥←/→ frame nudges).
            Button("Move Effect Up a Layer") {
                viewModel.moveSelectedEffectToAdjacentLayer(-1)
            }
                .keyboardShortcut(.upArrow, modifiers: [.option])
                .disabled(viewModel.selectedEffect == nil)

            Button("Move Effect Down a Layer") {
                viewModel.moveSelectedEffectToAdjacentLayer(1)
            }
                .keyboardShortcut(.downArrow, modifiers: [.option])
                .disabled(viewModel.selectedEffect == nil)

            // B3 — Tab / Shift+Tab navigate next / previous effect
            // in row order. Mirrors the arrow-key bindings for
            // hardware-keyboard users who expect Tab to advance.
            // Desktop's `EffectsGrid` binds these via accelerator
            // table; iPad surfaces them here for menu-bar discovery.
            Button("Tab: Next Effect") { viewModel.selectNextEffect() }
                .keyboardShortcut(.tab, modifiers: [])
                .disabled(viewModel.selectedEffect == nil)

            Button("Shift+Tab: Previous Effect") { viewModel.selectPreviousEffect() }
                .keyboardShortcut(.tab, modifiers: [.shift])
                .disabled(viewModel.selectedEffect == nil)

            Divider()

            // B34 / B35 numbered tags — desktop parity. Ctrl+N jumps
            // to tag N; Ctrl+Shift+N sets tag N at the play head.
            // Single flat submenu (one Menu per direction) so every
            // binding surfaces in Menu Bar > Keyboard Shortcuts.
            Menu("Go To Tag") {
                ForEach(0..<10, id: \.self) { i in
                    Button("Tag \(i)") { viewModel.goToTag(i) }
                        .keyboardShortcut(XLSequencerCommands.digitKey(i),
                                           modifiers: [.control])
                        .disabled(viewModel.tagPositions[safe: i] ?? -1 < 0)
                }
            }
            .disabled(!viewModel.isSequenceLoaded)

            Menu("Set Tag at Play Head") {
                ForEach(0..<10, id: \.self) { i in
                    Button("Tag \(i)") {
                        viewModel.setTag(i, atMS: viewModel.playPositionMS)
                    }
                    .keyboardShortcut(XLSequencerCommands.digitKey(i),
                                       modifiers: [.control, .shift])
                }
            }
            .disabled(!viewModel.isSequenceLoaded)

            Button("Clear All Tags") { viewModel.clearAllTags() }
                .disabled(!viewModel.isSequenceLoaded
                           || !viewModel.tagPositions.contains(where: { $0 >= 0 }))
        }

        // Help menu — replaces the system default so About + the
        // five external link items live where iPadOS users expect.
        // URLs mirror desktop's `Help_*` handlers in xLightsMain.cpp;
        // each opens via `UIApplication.shared.open` (system Safari)
        // to match desktop's `wxLaunchDefaultBrowser` behaviour.
        CommandGroup(replacing: .help) {
            Button("About xLights…") {
                viewModel.showingAbout = true
            }
            Button("Key Bindings…") {
                viewModel.showingKeyBindings = true
            }
            // Help → Tip of the Day (desktop TipOfTheDayDialog).
            // Renders the same shared tod.xml tip set; "show at
            // startup" pref lives in the sheet.
            Button("Tip of the Day…") {
                TipOfDayPrefs.shownThisLaunch = true
                viewModel.showingTipOfDay = true
            }

            Divider()

            Button("xLights Manual") {
                XLOpenURL("https://manual.xlights.org/")
            }
            // Help → Content (desktop F1). No F1 on iPad keyboards;
            // points at the manual landing page like desktop's
            // Content handler.
            Button("Help Contents") {
                XLOpenURL("https://manual.xlights.org/")
            }
            Button("Tutorial Videos") {
                XLOpenURL("https://videos.xlights.org")
            }
            Button("Release Notes") {
                Task { await openReleaseNotes() }
            }

            Divider()

            Button("xLights Forum") {
                XLOpenURL("https://falconchristmas.com/forum/index.php?board=26.0")
            }
            Button("Facebook Group") {
                XLOpenURL("https://www.facebook.com/groups/628061113896314/")
            }

            Divider()

            Button("Issue Tracker") {
                XLOpenURL("https://github.com/xLightsSequencer/xLights/issues")
            }
            Button("xLights Website") {
                XLOpenURL("https://xlights.org")
            }

            Divider()

            // TOOL-8 — Help-menu parity: the two desktop support links
            // that were missing (Help_Zoom / Help_Donate handlers).
            Button("Zoom Room Help") {
                XLOpenURL("https://zoom.us/j/175801909?pwd=ZU1hNzM5bjJpOGZ1d1BOb1BzMUFndz09")
            }
            Button("Donate…") {
                XLOpenURL("https://www.paypal.com/donate/?hosted_button_id=BB6366BT755H6")
            }
        }
    }

    /// KeyEquivalent for a single digit 0..9. Used by the numbered-
    /// tag shortcuts so both `Go To Tag` and `Set Tag` can share the
    /// same binding table.
    static func digitKey(_ i: Int) -> KeyEquivalent {
        let s = String(i)
        return KeyEquivalent(s.first ?? "0")
    }
}

private extension Array {
    subscript(safe index: Int) -> Element? {
        return indices.contains(index) ? self[index] : nil
    }
}

// Desktop's eight Playback menu speed options, mirrored for the
// iPad Playback Speed submenu. Order matches the on-screen order:
// slow speeds ascending, then 1x Full, then fast speeds ascending.
enum XLPlaybackSpeeds {
    struct Option {
        let rate: Float
        let label: String
    }
    static let options: [Option] = [
        Option(rate: 0.25, label: "1/4x"),
        Option(rate: 0.5,  label: "1/2x"),
        Option(rate: 0.75, label: "3/4x"),
        Option(rate: 1.0,  label: "Full Speed"),
        Option(rate: 1.5,  label: "1.5x"),
        Option(rate: 2.0,  label: "2x"),
        Option(rate: 3.0,  label: "3x"),
        Option(rate: 4.0,  label: "4x"),
    ]
}

// The end of the Edit menu, a view of its own to keep the group above
// within the type-checker's budget.
private struct XLFindAndPresetCommands: View {
    let viewModel: SequencerViewModel

    var body: some View {
        Divider()
        Button("Find / Replace…") {
            viewModel.findReplacePresented = true
        }
        .keyboardShortcut("f", modifiers: [.command])
        .disabled(!viewModel.isSequenceLoaded)

        // SEQ-2 — whole-sequence Color Replace.
        Button("Color Replace…") {
            viewModel.colorReplacePresented = true
        }
        .disabled(!viewModel.isSequenceLoaded)

        // Shift Effects — mirrors desktop's three Menu3 items. Each
        // opens the same sheet with the scope preselected.
        Divider()
        Button("Shift Effects…") {
            viewModel.shiftEffectsInitialScope = .allEffects
            viewModel.shiftEffectsPresented = true
        }
        .disabled(!viewModel.isSequenceLoaded)

        Button("Shift Effects And Timing…") {
            viewModel.shiftEffectsInitialScope = .allEffectsAndTiming
            viewModel.shiftEffectsPresented = true
        }
        .disabled(!viewModel.isSequenceLoaded)

        Button("Shift Selected Effects…") {
            viewModel.shiftEffectsInitialScope = .selectedOnly
            viewModel.shiftEffectsPresented = true
        }
        .disabled(!viewModel.isSequenceLoaded || !viewModel.canShiftSelectedEffects)

        // PRE-1 — persistent effect preset library.
        Button("Effect Presets…") {
            viewModel.presetBrowserPresented = true
        }
        .keyboardShortcut("p", modifiers: [.command, .shift])
        .disabled(!viewModel.isSequenceLoaded)

        // #6258 — command palette (fuzzy command/effect launcher).
        // ⌘⇧K matches desktop's `OnCommandPalette` accelerator.
        Button("Command Palette…") {
            viewModel.commandPalettePresented = true
        }
        .keyboardShortcut("k", modifiers: [.command, .shift])
        .disabled(!viewModel.isSequenceLoaded)
    }
}

// Zoom In / Zoom Out need `TimelineState`, which is owned by
// `SequencerView`. `@FocusedValue` only resolves inside a `View`
// body, so the zoom commands live in this helper view injected
// into the View menu.
private struct XLZoomCommands: View {
    let viewModel: SequencerViewModel
    @FocusedValue(\.timeline) private var timeline
    // Desktop View ▸ "Timeline Zooming" (`ViewSettingsPanel.cpp:97`):
    // when ON, zoom keeps the play marker pixel-anchored; when OFF it
    // anchors to the viewport's left edge (the prior behavior).
    @AppStorage("zoomToPlayMarker") private var zoomToPlayMarker: Bool = true

    /// Re-derive the scroll offset after a pixels-per-ms change so the
    /// play marker stays at the same on-screen pixel (when enabled).
    private func applyZoom(_ t: TimelineState, newPPMS: CGFloat) {
        guard zoomToPlayMarker else {
            t.pixelsPerMS = newPPMS
            return
        }
        let playMS = viewModel.playPositionMS
        let oldScreenX = t.x(forTimeMS: playMS) - t.hScrollOffsetPx
        t.pixelsPerMS = newPPMS
        t.hScrollOffsetPx = max(0, t.x(forTimeMS: playMS) - oldScreenX)
    }

    /// B38 — zoom preset stops. Each label describes the rough span
    /// that fits in a 1000-pt viewport at that pixels-per-ms; picked
    /// to give a geometric progression that feels useful on both
    /// long (song-length) and short (single-frame) zooms. Desktop's
    /// 19-step ladder is overkill on touch; these 8 cover the same
    /// range.
    private static let zoomPresets: [(label: String, ppms: CGFloat)] = [
        ("Fit ~10 min",    0.0017),
        ("Fit ~3 min",     0.0055),
        ("Fit ~1 min",     0.0167),
        ("Fit ~30 s",      0.0333),
        ("Fit ~10 s",      0.1),
        ("Fit ~3 s",       0.333),
        ("Fit ~1 s",       1.0),
        ("Fit ~0.5 s",     2.0),
    ]

    var body: some View {
        Button("Zoom Out") {
            if let t = timeline {
                applyZoom(t, newPPMS: max(0.005, t.pixelsPerMS / 1.5))
            }
        }
        .keyboardShortcut("-", modifiers: [.command])
        .disabled(timeline == nil)

        Button("Zoom In") {
            if let t = timeline {
                applyZoom(t, newPPMS: min(2.0, t.pixelsPerMS * 1.5))
            }
        }
        .keyboardShortcut("=", modifiers: [.command])
        .disabled(timeline == nil)

        Menu("Zoom To…") {
            ForEach(Array(Self.zoomPresets.enumerated()), id: \.offset) { _, preset in
                Button(preset.label) {
                    if let t = timeline { applyZoom(t, newPPMS: preset.ppms) }
                }
            }
        }
        .disabled(timeline == nil)

        Toggle("Zoom To Play Marker", isOn: $zoomToPlayMarker)
    }
}

// F-1 — menu-bar entries for detaching previews into their own
// Window scenes. `@Environment(\.openWindow)` and `\.dismissWindow`
// resolve only inside a View body, so the commands live here and
// the viewModel is passed in explicitly (Commands can't inject via
// environment on their own).
private struct XLPreviewDetachCommands: View {
    let viewModel: SequencerViewModel
    @Environment(\.openWindow) private var openWindow
    @Environment(\.dismissWindow) private var dismissWindow

    var body: some View {
        if viewModel.housePreviewDetached {
            Button("Dock House Preview") {
                dismissWindow(id: "house-preview")
            }
        } else {
            Button("Detach House Preview") {
                viewModel.pendingDetachTokens.insert("house-preview")
                openWindow(id: "house-preview")
            }
            .disabled(!viewModel.isSequenceLoaded)
        }

        if viewModel.modelPreviewDetached {
            Button("Dock Model Preview") {
                dismissWindow(id: "model-preview")
            }
        } else {
            Button("Detach Model Preview") {
                viewModel.pendingDetachTokens.insert("model-preview")
                openWindow(id: "model-preview")
            }
            .disabled(!viewModel.isSequenceLoaded)
        }
    }
}

// F-1c — menu entries to open each inspector tab in its own scene
// window. Each tab has a keyboard shortcut parallel to desktop:
// ⌥⌘E effect, ⌥⌘C colors, ⌥⌘B blending, ⌥⌘U buffer. Already-open
// tabs flip to a "Dock …" entry that dismisses the detached scene.
private struct XLInspectorDetachCommands: View {
    let viewModel: SequencerViewModel
    @Environment(\.openWindow) private var openWindow
    @Environment(\.dismissWindow) private var dismissWindow

    var body: some View {
        ForEach(InspectorTab.allCases) { tab in
            if viewModel.detachedInspectorTabs.contains(tab.rawValue) {
                Button("Dock \(tab.label)") {
                    dismissWindow(id: "inspector-tab", value: tab)
                }
            } else {
                Button("Open \(tab.label) in New Window") {
                    viewModel.pendingDetachTokens.insert("inspector-tab:\(tab.rawValue)")
                    openWindow(id: "inspector-tab", value: tab)
                }
                .keyboardShortcut(tab.menuShortcut.key,
                                   modifiers: tab.menuShortcut.modifiers)
                .disabled(!viewModel.isSequenceLoaded)
            }
        }
    }
}

// VIEW-3 — "Dock All Windows" docks every detached preview / inspector
// scene in one action; "Reset Pane Sizes" clears the persisted
// preview-height / inspector-width so the panes return to their default
// proportions (the @AppStorage bindings in SequencerView observe the
// keys and re-lay-out when they're removed).
private struct XLDockAllCommands: View {
    let viewModel: SequencerViewModel
    @Environment(\.dismissWindow) private var dismissWindow

    private var anythingDetached: Bool {
        viewModel.housePreviewDetached
            || viewModel.modelPreviewDetached
            || !viewModel.detachedInspectorTabs.isEmpty
    }

    var body: some View {
        Button("Dock All Windows") {
            if viewModel.housePreviewDetached {
                dismissWindow(id: "house-preview")
            }
            if viewModel.modelPreviewDetached {
                dismissWindow(id: "model-preview")
            }
            for tab in InspectorTab.allCases
            where viewModel.detachedInspectorTabs.contains(tab.rawValue) {
                dismissWindow(id: "inspector-tab", value: tab)
            }
        }
        .disabled(!anythingDetached)

        Button("Reset Pane Sizes") {
            UserDefaults.standard.removeObject(forKey: "previewPaneHeight")
            UserDefaults.standard.removeObject(forKey: "inspectorPaneWidth")
        }
    }
}

private extension InspectorTab {
    /// ⌥⌘+letter bindings for "Open <tab> in New Window" menu items.
    var menuShortcut: (key: KeyEquivalent, modifiers: EventModifiers) {
        switch self {
        case .effect:   return ("e", [.command, .option])
        case .colors:   return ("c", [.command, .option])
        case .blending: return ("b", [.command, .option])
        case .buffer:   return ("u", [.command, .option])
        }
    }
}

/// J-0 — Tools → Edit Layout menu entry. Wrapped in its own View so
/// it can read `@Environment(\.openWindow)` (only resolvable inside
/// a View body, not directly in `Commands`). Insert + open follows
/// the F-1 token pattern so iPadOS scene auto-restore doesn't pop
/// the editor open on a launch the user didn't ask for.
struct EditLayoutMenuItem: View {
    let viewModel: SequencerViewModel
    @Environment(\.openWindow) private var openWindow

    var body: some View {
        Button("Edit Layout…") {
            viewModel.pendingDetachTokens.insert("layout-editor")
            openWindow(id: "layout-editor")
        }
        .disabled(!viewModel.isShowFolderLoaded || viewModel.layoutEditorOpen)
    }
}

/// Tools → FPP Connect menu entry. The sheet is hosted only in the
/// sequencer WindowGroup, so when the Layout Editor window is in
/// front we need to swap focus before flipping the flag. But
/// `openWindow(id: "sequencer")` on iPadOS multi-instance WindowGroups
/// spawns a second sequencer scene when one is already foreground
/// (the SwiftUI API for "activate existing" is unreliable here), so
/// we gate the openWindow call on `viewModel.layoutEditorOpen` — that
/// flag is only true while a Layout Editor scene is alive. When no
/// Layout Editor is open the sequencer must be the front window
/// already, so we skip the switch and just flip the flag.
struct FPPConnectMenuItem: View {
    let viewModel: SequencerViewModel
    @Environment(\.openWindow) private var openWindow

    var body: some View {
        Button("FPP Connect…") {
            if viewModel.layoutEditorOpen {
                openWindow(id: "sequencer")
            }
            if let refusal = viewModel.collabUploadRefusal {
                viewModel.showCollabLayoutNotice(refusal)
            } else {
                viewModel.showingFPPConnect = true
            }
        }
        .disabled(!viewModel.isShowFolderLoaded)
    }
}

/// Help → Release Notes. Desktop probes the version-tagged `README.txt`
/// on GitHub and falls back to the tag with the patch component stripped
/// when that file doesn't exist, because a patch release doesn't always
/// get its own tag (`xLightsFrame::OnMenuItem_Help_ReleaseNotesSelected`,
/// the `__WXOSX__` branch). Without the fallback the link 404s for every
/// untagged patch build.
@MainActor
func openReleaseNotes() async {
    let base = "https://raw.githubusercontent.com/xLightsSequencer/xLights/"
    let version = XLSequenceDocument.appVersion()
    let tagged = base + version + "/README.txt"

    if await urlExists(tagged) {
        XLOpenURL(tagged)
        return
    }
    if let dot = version.lastIndex(of: ".") {
        XLOpenURL(base + String(version[version.startIndex..<dot]) + "/README.txt")
    } else {
        XLOpenURL(tagged)
    }
}

/// HEAD probe with a short timeout. Any failure answers "not there" so
/// the caller falls back rather than opening a link that 404s; a
/// genuinely offline device gets the stripped-version URL, which is no
/// worse than the tagged one it couldn't have loaded either.
private func urlExists(_ url: String) async -> Bool {
    guard let u = URL(string: url) else { return false }
    var req = URLRequest(url: u)
    req.httpMethod = "HEAD"
    req.timeoutInterval = 5
    guard let (_, response) = try? await URLSession.shared.data(for: req),
          let http = response as? HTTPURLResponse else { return false }
    return http.statusCode == 200
}
