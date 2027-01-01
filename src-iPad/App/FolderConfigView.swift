import SwiftUI

/// The Settings sheet: the show folder on the first page, then one page per
/// topic.
///
/// Presented at startup when no show folder has been configured, and from
/// the sequence picker's toolbar via a gear button.
struct FolderConfigView: View {
    @Environment(SequencerViewModel.self) var viewModel
    @Environment(\.dismiss) var dismiss

    @State private var showFolderPath: String?
    @State private var mediaFolderPaths: [String]
    @State private var fseqEnabled: Bool
    @State private var fseqFolderPath: String?
    @State private var pickerMode: PickerMode?
    @State private var recentFolders: [RecentShowFolders.Entry] = []
    @State private var baseShowFolderPath: String?
    @State private var autoUpdateFromBase: Bool = false
    @State private var updateResult: BaseDirUpdateResult?
    @State private var reselectPrompt: ReselectPrompt?
    @State private var pendingShowFolder: PendingShowFolder?
    @State private var defaultFolderError: SimpleError?
    // App-wide render preference (default OFF = full-definition render). Not
    // per-sequence — `iPadRenderContext::IsLowDefinitionRender()` reads this
    // same `render.lowDefinition` key via CFPreferences.
    @AppStorage("render.lowDefinition") private var lowDefinitionRender: Bool = false
    // App-wide render-cache mode (default "Disabled"). Not per-sequence —
    // `iPadRenderContext::ReadRenderCacheMode()` reads this same `render.cacheMode`
    // key via CFPreferences and feeds it to `RenderCache::Enable`. Values must
    // match exactly: "Disabled" | "Locked Only" | "Enabled".
    @AppStorage("render.cacheMode") private var renderCacheMode: String = "Disabled"

    // FSEQ-1 — `iPadRenderContext::ReadFseqCompression()` /
    // `ReadFseqCompressionLevel()` read these same keys via CFPreferences and
    // feed `FSEQFile::createFSEQFile`. Compression values must match exactly:
    // "zstd" | "zlib" | "none"; level is the zstd level 1..22.
    @AppStorage("fseq.compression") private var fseqCompression: String = "zstd"
    @AppStorage("fseq.compressionLevel") private var fseqCompressionLevel: Int = 2

    // Maximum render-cache size in MB (0 = Unlimited). Read by
    // `iPadRenderContext::ReadRenderCacheMaxMB()`. Desktop choices are
    // Unlimited / 1 / 5 / 10 / 50 / 100 / 200 GB; iPad keeps smaller MB
    // caps too since disk + memory are scarce here. Default 50 MB.
    @AppStorage("render.cacheMaxMB") private var renderCacheMaxMB: Int = 50

    // Sequences prefs. Render on Save (default ON) gates the fseq write
    // on each save; Default Model Blending seeds new sequences (read by
    // the bridge `newSequenceAtPath:` via "sequence.defaultModelBlending").
    @AppStorage("renderOnSave") private var renderOnSave: Bool = true
    @AppStorage("sequence.defaultModelBlending") private var defaultModelBlending: String = "Enabled"

    // Other prefs. Bell on full-render completion (default OFF);
    // lightweight Backup-On-Save snapshot into <show>/Backup (default
    // OFF); purge the download cache at app startup (default OFF);
    // model-rename alias prompt default for the Missing-Model sheet.
    @AppStorage("bellOnRenderComplete") private var bellOnRenderComplete: Bool = false
    @AppStorage("backupOnSave") private var backupOnSave: Bool = false
    @AppStorage("backupOnLaunch") private var backupOnLaunch: Bool = false
    @AppStorage("autoReloadShowFiles") private var autoReloadShowFiles: Bool = true
    @AppStorage("purgeDownloadCacheAtStartup") private var purgeDownloadCacheAtStartup: Bool = false
    @AppStorage("hidePresetPreviews") private var hidePresetPreviews: Bool = false
    @AppStorage("modelRenameAliasMode") private var modelRenameAliasMode: String = "Always Prompt"
    // Optional contact email attached to uploaded diagnostic reports
    // (read by `XLDiagnosticUploader.buildMultipartBody`), matching the
    // desktop crash-report email field.
    @AppStorage("xLightsEmail") private var xLightsEmail: String = ""
    // Live collaboration (beta): shows Collaborate / Join and the session
    // indicators. Read by SequencerViewModel.collab.
    @AppStorage(CollabState.enabledKey) private var collaborationEnabled: Bool = false
    @AppStorage(CollabState.displayNameKey) private var collaborationName: String = ""
    @AppStorage(AutomationState.portKey) private var automationPort: Int = 0
    @AppStorage(AutomationState.approvalKey) private var automationApproval: Int = 0
    @AppStorage(AutomationState.networkKey) private var automationAllowNetwork: Bool = false

    enum PickerMode: Identifiable {
        case showFolder
        // Picks a show folder, loads it temporarily, and dismisses — no
        // persistence of default / MRU.
        case showFolderTemporary
        case addMediaFolder
        case fseqFolder
        case baseShowFolder
        // Picks a base show folder then immediately retries the merge — used by the stale-bookmark reselect flow.
        case baseShowFolderRetryUpdate
        var id: Int {
            switch self {
            case .showFolder: return 0
            case .showFolderTemporary: return 5
            case .addMediaFolder: return 1
            case .fseqFolder: return 2
            case .baseShowFolder: return 3
            case .baseShowFolderRetryUpdate: return 4
            }
        }
    }

    struct BaseDirUpdateResult: Identifiable {
        let id = UUID()
        let success: Bool
        let title: String
        let message: String
    }

    struct ReselectPrompt: Identifiable {
        let id = UUID()
        let message: String
    }

    /// A picked show folder that failed the "does this look like a show
    /// folder?" heuristic and needs the user to confirm.
    struct PendingShowFolder: Identifiable {
        let id = UUID()
        let path: String
        let message: String
    }

    struct SimpleError: Identifiable {
        let id = UUID()
        let message: String
    }

    init() {
        _showFolderPath = State(initialValue: FolderConfig.showFolder)
        _mediaFolderPaths = State(initialValue: FolderConfig.mediaFolders)
        _fseqEnabled = State(initialValue: FolderConfig.fseqEnabled)
        _fseqFolderPath = State(initialValue: FolderConfig.fseqFolder)
    }

    var body: some View {
        NavigationStack {
            Form {
                Section("Show Folder") {
                    if let path = showFolderPath {
                        Text(displayName(path))
                            .font(.body)
                        Text(path)
                            .font(.caption)
                            .foregroundStyle(.secondary)
                            .lineLimit(2)
                    } else {
                        Text("None selected")
                            .foregroundStyle(.secondary)
                    }
                    Button(showFolderPath == nil ? "Choose Show Folder…" : "Change Show Folder…") {
                        pickerMode = .showFolder
                    }
                    // Desktop's `xLightsFrame::OfferDefaultShowDirectory`
                    // (TabSetup.cpp:627) offers to create Documents/xLights
                    // rather than leaving a first-time user to find or
                    // invent a folder unaided. Same offer here, against the
                    // app's Documents container (the "xLights" folder the
                    // Files app shows), and only while nothing is set.
                    if showFolderPath == nil, let suggestion = defaultShowFolderPath {
                        Button("Use Default Show Folder") {
                            useDefaultShowFolder()
                        }
                        Text(suggestion)
                            .font(.caption)
                            .foregroundStyle(.secondary)
                            .lineLimit(2)
                    }
                    if showFolderPath != nil {
                        Button("Switch Temporarily…") {
                            pickerMode = .showFolderTemporary
                        }
                        if viewModel.temporaryShowFolderActive {
                            Text("Temporary show folder — the saved default is unchanged and will be restored on next launch.")
                                .font(.caption)
                                .foregroundStyle(.secondary)
                        }
                    }
                }

                if !recentsToShow.isEmpty {
                    Section {
                        ForEach(recentsToShow) { entry in
                            Button {
                                showFolderPath = entry.path
                            } label: {
                                VStack(alignment: .leading, spacing: 2) {
                                    Text(entry.displayName)
                                        .foregroundStyle(.primary)
                                    Text(entry.path)
                                        .font(.caption)
                                        .foregroundStyle(.secondary)
                                        .lineLimit(2)
                                }
                            }
                        }
                        .onDelete { indexSet in
                            for idx in indexSet {
                                RecentShowFolders.remove(path: recentsToShow[idx].path)
                            }
                            recentFolders = RecentShowFolders.load()
                        }
                    } header: {
                        Text("Recent Show Folders")
                    } footer: {
                        Text("Tap to switch — remember to press Done to confirm.")
                    }
                }

                Section("Show") {
                    settingsLink("Media Folders", "photo.on.rectangle", value: mediaFolderPaths.isEmpty ? "None" : "\(mediaFolderPaths.count)") { mediaPage }
                    if showFolderPath != nil {
                        settingsLink("Base Show Folder", "folder.badge.gearshape",
                                     value: selectedShowIsLoaded ? (baseShowFolderPath.map(displayName) ?? "None") : "Available once this show is loaded") { baseShowFolderSection }
                            .disabled(!selectedShowIsLoaded)
                    }
                    settingsLink("Backup", "externaldrive") { backupPage }
                }

                Section("Sequences") {
                    settingsLink("Saving and FSEQ Files", "square.and.arrow.down") { savingPage }
                    settingsLink("Rendering", "film") { renderingPage }
                }

                Section("App") {
                    settingsLink("Collaboration", "person.2") { sharingPage }
                    settingsLink("Automation", "wand.and.stars", value: automationPort == 0 ? "Off" : "On") { automationPage }
                    settingsLink("General", "gearshape") { generalPage }
                }
            }
            .navigationTitle("Settings")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .cancellationAction) {
                    Button("Cancel") { dismiss() }
                }
                ToolbarItem(placement: .confirmationAction) { doneButton }
            }
        }
        .onAppear {
            recentFolders = RecentShowFolders.load()
            baseShowFolderPath = viewModel.document.baseShowDirectory()
            autoUpdateFromBase = viewModel.document.autoUpdateFromBaseShowDirectory()
            if let deferred = FolderConfig.pendingBaseDirReselectMessage {
                FolderConfig.pendingBaseDirReselectMessage = nil
                reselectPrompt = ReselectPrompt(message: deferred)
            }
        }
        .sheet(item: $pickerMode) { mode in
            ShowFolderPicker { url in
                let path = url.path
                FolderConfig.registerBookmark(from: url)
                switch mode {
                case .showFolder:
                    if let warning = showFolderWarning(for: url) {
                        pendingShowFolder = PendingShowFolder(path: path,
                                                               message: warning)
                    } else {
                        showFolderPath = path
                    }
                case .showFolderTemporary:
                    // Load now without touching FolderConfig.showFolder
                    // or the Recent list, then close the sheet.
                    viewModel.loadShowFolderTemporarily(path: path, mediaFolders: mediaFolderPaths)
                    pickerMode = nil
                    dismiss()
                    return
                case .addMediaFolder:
                    if !mediaFolderPaths.contains(path) {
                        mediaFolderPaths.append(path)
                    }
                case .fseqFolder:
                    fseqFolderPath = path
                case .baseShowFolder:
                    baseShowFolderPath = path
                case .baseShowFolderRetryUpdate:
                    baseShowFolderPath = path
                    commitBaseShowDirectoryEdits()
                    performUpdateFromBase()
                }
                pickerMode = nil
            }
        }
        .alert(item: $updateResult) { result in
            Alert(title: Text(result.title),
                  message: Text(result.message),
                  dismissButton: .default(Text("OK")))
        }
        .alert(item: $pendingShowFolder) { pending in
            Alert(title: Text("Possibly Incorrect Folder"),
                  message: Text(pending.message),
                  primaryButton: .default(Text("Use Anyway")) {
                      showFolderPath = pending.path
                  },
                  secondaryButton: .cancel(Text("Choose Another…")) {
                      pickerMode = .showFolder
                  })
        }
        .alert(item: $defaultFolderError) { err in
            Alert(title: Text("Couldn't Create Show Folder"),
                  message: Text(err.message),
                  dismissButton: .default(Text("OK")))
        }
        .alert(item: $reselectPrompt) { prompt in
            Alert(title: Text("Reselect Base Show Folder"),
                  message: Text(prompt.message),
                  primaryButton: .default(Text("Reselect…")) {
                      pickerMode = .baseShowFolderRetryUpdate
                  },
                  secondaryButton: .cancel())
        }
    }

    private var doneButton: some View {
        Button("Done") {
            apply()
            dismiss()
        }
        .disabled(showFolderPath == nil)
    }

    /// A row on the first page that opens one group of settings.
    private func settingsLink<Page: View>(_ title: String, _ icon: String, value: String = "",
                                          @ViewBuilder page: @escaping () -> Page) -> some View {
        NavigationLink {
            Form { page() }
                .navigationTitle(title)
                .navigationBarTitleDisplayMode(.inline)
                .toolbar {
                    ToolbarItem(placement: .confirmationAction) { doneButton }
                }
        } label: {
            LabeledContent {
                Text(value)
            } label: {
                Label(title, systemImage: icon)
            }
        }
    }

    @ViewBuilder
    private var mediaPage: some View {
        Section {
            if mediaFolderPaths.isEmpty {
                Text("No media folders configured")
                    .foregroundStyle(.secondary)
            } else {
                ForEach(mediaFolderPaths, id: \.self) { path in
                    VStack(alignment: .leading, spacing: 2) {
                        Text(displayName(path))
                        Text(path)
                            .font(.caption)
                            .foregroundStyle(.secondary)
                            .lineLimit(2)
                    }
                }
                .onDelete { indexSet in
                    mediaFolderPaths.remove(atOffsets: indexSet)
                }
            }
            Button("Add Media Folder…") {
                pickerMode = .addMediaFolder
            }
        } footer: {
            Text("Media folders are searched for audio, shaders, and other assets referenced by sequences.")
        }
    }

    @ViewBuilder
    private var renderingPage: some View {
        Section {
            Toggle(isOn: $lowDefinitionRender) {
                VStack(alignment: .leading, spacing: 2) {
                    Text("Low Definition Render")
                    Text("When on, large matrix/sphere models render effects into reduced-resolution buffers (which look blocky on high-resolution props) to lower memory use. Leave OFF for full-resolution output — the default, matching the desktop. Turn it on only if very large shows run out of memory. Applies when a sequence is opened.")
                        .font(.caption2)
                        .foregroundStyle(.secondary)
                }
            }

            VStack(alignment: .leading, spacing: 6) {
                Picker("Render Cache", selection: $renderCacheMode) {
                    Text("Disabled").tag("Disabled")
                    Text("Locked Only").tag("Locked Only")
                    Text("Enabled").tag("Enabled")
                }
                Text("Caches rendered effect frames to disk so re-renders are faster. This costs both memory and disk, which are limited on iPad, so it's OFF by default. \"Locked Only\" caches just the effects you've locked (the desktop default); \"Enabled\" caches every supported effect. After replacing a picture, video or other file of an open sequence, use Purge Render Cache. Takes effect when a sequence is opened.")
                    .font(.caption2)
                    .foregroundStyle(.secondary)
            }

            VStack(alignment: .leading, spacing: 6) {
                Picker("Maximum Cache Size", selection: $renderCacheMaxMB) {
                    Text("Unlimited").tag(0)
                    Text("50 MB").tag(50)
                    Text("100 MB").tag(100)
                    Text("250 MB").tag(250)
                    Text("500 MB").tag(500)
                    Text("1 GB").tag(1024)
                    Text("5 GB").tag(5120)
                }
                Text("Caps the on-disk render cache; oldest entries are evicted past the limit, and an effect that needs more than half of it isn't cached. 50 MB is the iPad default — a long effect on a big matrix needs more. Nothing is added while less than 5 GB of storage is free. Takes effect when a sequence is opened.")
                    .font(.caption2)
                    .foregroundStyle(.secondary)
            }
            Toggle(isOn: $bellOnRenderComplete) {
                Text("Bell on Render Completion")
            }
        } footer: {
            Text("App-wide settings (not saved in the sequence).")
        }
    }

    @ViewBuilder
    private var savingPage: some View {
        Section {
            Toggle(isOn: $renderOnSave) {
                VStack(alignment: .leading, spacing: 2) {
                    Text("Render on Save")
                    Text("When on, saving also writes the FSEQ playback file from the rendered data (the current behavior). Turn off to skip the FSEQ write on save — faster saves when you don't need a fresh FSEQ each time.")
                        .font(.caption2)
                        .foregroundStyle(.secondary)
                }
            }
            Toggle("Save FSEQ on save", isOn: $fseqEnabled)
            if fseqEnabled {
                if let path = fseqFolderPath {
                    VStack(alignment: .leading, spacing: 2) {
                        Text(displayName(path))
                        Text(path)
                            .font(.caption)
                            .foregroundStyle(.secondary)
                            .lineLimit(2)
                    }
                    Button("Change FSEQ Folder…") {
                        pickerMode = .fseqFolder
                    }
                    Button("Use sequence's folder", role: .destructive) {
                        fseqFolderPath = nil
                    }
                } else {
                    Text("Next to sequence file")
                        .foregroundStyle(.secondary)
                    Button("Choose FSEQ Folder…") {
                        pickerMode = .fseqFolder
                    }
                }

                // FSEQ-1 — compression format for written FSEQ files.
                VStack(alignment: .leading, spacing: 6) {
                    Picker("Compression", selection: $fseqCompression) {
                        Text("Zstd (default)").tag("zstd")
                        Text("Zlib").tag("zlib")
                        Text("None").tag("none")
                    }
                    if fseqCompression == "zstd" {
                        Stepper(value: $fseqCompressionLevel, in: 1...22) {
                            Text("Zstd Level: \(fseqCompressionLevel)")
                        }
                    }
                    Text("Compression shrinks the FSEQ at some render-time cost. Zstd is fastest and the desktop default (level 1 = fast/larger, 22 = slow/smaller); Zlib is slightly smaller but slower; None is uncompressed. Takes effect on the next save/render.")
                        .font(.caption2)
                        .foregroundStyle(.secondary)
                }
            }
        } footer: {
            Text("FSEQ files are pre-rendered playback files used by Falcon Player and other controllers. When no folder is chosen, the FSEQ is written next to the sequence file.")
        }
        Section {
            Picker("Default Model Blending", selection: $defaultModelBlending) {
                Text("Enabled").tag("Enabled")
                Text("Disabled").tag("Disabled")
            }
        } footer: {
            Text("Applies when a new sequence is created; existing sequences keep their own setting (changed in Sequence Settings).")
        }
    }

    @ViewBuilder
    private var backupPage: some View {
        Section {
            Toggle(isOn: $backupOnSave) {
                VStack(alignment: .leading, spacing: 2) {
                    Text("Backup on Save")
                    Text("Snapshots the sequence into a Backup folder in the show folder on each save, keeping the 20 most recent.")
                        .font(.caption2)
                        .foregroundStyle(.secondary)
                }
            }
            Toggle(isOn: $backupOnLaunch) {
                VStack(alignment: .leading, spacing: 2) {
                    Text("Back Up Show Folder on Open")
                    Text("Copies the show's sequence and configuration files (under 30 MB) into a timestamped folder under Backup when the show folder is first opened.")
                        .font(.caption2)
                        .foregroundStyle(.secondary)
                }
            }
        }
    }

    @ViewBuilder
    private var sharingPage: some View {
        Section {
            Toggle(isOn: $collaborationEnabled) {
                VStack(alignment: .leading, spacing: 2) {
                    Text("Live collaboration (beta)")
                    Text("Edit a sequence together with other Macs and iPads on the same network. Adds Collaborate to the sequencer toolbar and Join Session to the sequence list.")
                        .font(.caption2)
                        .foregroundStyle(.secondary)
                }
            }
            if collaborationEnabled {
                TextField("Your name in sessions", text: $collaborationName,
                          prompt: Text(UIDevice.current.name))
                    .textInputAutocapitalization(.words)
                    .autocorrectionDisabled()
            }
        }
        .onChange(of: collaborationEnabled) { _, on in
            viewModel.collabPreferenceChanged(on)
        }
        Section {
            Toggle(isOn: $autoReloadShowFiles) {
                VStack(alignment: .leading, spacing: 2) {
                    Text("Bring In Others' Show Changes")
                    Text("When someone else sharing the show folder saves the layout, controllers or presets, load their changes right away. Off: they are merged when you save.")
                        .font(.caption2)
                        .foregroundStyle(.secondary)
                }
            }
        }
    }

    @ViewBuilder
    private var automationPage: some View {
        Section {
            Picker("Automation API", selection: $automationPort) {
                Text("Off").tag(0)
                Text("Port A (49913)").tag(1)
                Text("Port B (49914)").tag(2)
            }
        } footer: {
            Text("Lets an assistant such as Claude Desktop or Claude Code edit the open sequence live. Every change is one undo step, and it works only while xLights is on screen.")
        }
        .onChange(of: automationPort) { _, _ in viewModel.automationPreferencesChanged() }
        if automationPort != 0 {
            Section {
                Picker("Access from", selection: $automationAllowNetwork) {
                    Text("This iPad only").tag(false)
                    Text("Other computers too").tag(true)
                }
            } footer: {
                Text("With Other computers too, anything on the network can read the show and the sequence without asking. File paths are still limited to programs on this iPad.")
            }
            .onChange(of: automationAllowNetwork) { _, _ in viewModel.automationPreferencesChanged() }
            Section {
                Picker("Edit approval", selection: $automationApproval) {
                    Text("Auto (web pages and other computers)").tag(0)
                    Text("Always").tag(1)
                    Text("Never").tag(2)
                }
            } footer: {
                Text("Auto (recommended) asks before web pages and other computers do anything that changes the show, and before any program, including one on this iPad, edits the open sequence or layout live (an edit session).\n\nAlways asks before any client changes anything.\n\nNever turns the prompts off and trusts every caller, including web pages open in a browser on this iPad and, with Other computers too, other computers.")
            }
            .onChange(of: automationApproval) { _, _ in viewModel.automationPreferencesChanged() }
            Section("Connection") {
                Text(viewModel.automation.statusText)
                    .font(.caption)
                    .foregroundStyle(.secondary)
                AutomationAddressView(port: automationPort == 2 ? 49914 : 49913, network: automationAllowNetwork)
                if !viewModel.automation.activeClients.isEmpty {
                    VStack(alignment: .leading, spacing: 2) {
                        Text("Allowed to edit: \(viewModel.automation.activeClients.joined(separator: ", "))")
                            .font(.caption)
                        Button("End Automation Edit Sessions", role: .destructive) {
                            viewModel.endAutomationSessions()
                        }
                    }
                }
            }
        }
    }

    @ViewBuilder
    private var generalPage: some View {
        Section {
            Toggle(isOn: $purgeDownloadCacheAtStartup) {
                Text("Purge Download Cache at Startup")
            }
            Toggle(isOn: $hidePresetPreviews) {
                Text("Hide Preset Previews")
            }
        }
        Section {
            Picker("Model Rename Alias", selection: $modelRenameAliasMode) {
                Text("Always Prompt").tag("Always Prompt")
                Text("Always Yes").tag("Always Yes")
                Text("Always No").tag("Always No")
            }
        } footer: {
            Text("Sets the default for the \"Add alias\" choice when reconciling missing models on sequence open.")
        }
        Section {
            VStack(alignment: .leading, spacing: 2) {
                TextField("Contact eMail (optional)", text: $xLightsEmail)
                    .textInputAutocapitalization(.never)
                    .autocorrectionDisabled()
                    .keyboardType(.emailAddress)
                Text("Attached to diagnostic reports you upload so we can follow up.")
                    .font(.caption2)
                    .foregroundStyle(.secondary)
            }
        }
    }

    @ViewBuilder
    private var baseShowFolderSection: some View {
        Section {
            if let path = baseShowFolderPath {
                VStack(alignment: .leading, spacing: 2) {
                    Text(displayName(path))
                    Text(path)
                        .font(.caption)
                        .foregroundStyle(.secondary)
                        .lineLimit(2)
                }
                Button("Change Base Show Folder…") {
                    pickerMode = .baseShowFolder
                }
                Button("Clear Base Show Folder", role: .destructive) {
                    baseShowFolderPath = nil
                    autoUpdateFromBase = false
                }
                Toggle("Auto Update On Open", isOn: $autoUpdateFromBase)
                Button("Update From Base Now") {
                    performUpdateFromBase()
                }
                .disabled(path == showFolderPath)
            } else {
                Text("No base show folder")
                    .foregroundStyle(.secondary)
                Button("Choose Base Show Folder…") {
                    pickerMode = .baseShowFolder
                }
            }
        } footer: {
            Text("A base show folder lets this show pull in controllers, models, and view objects from a master folder. Turn on Auto Update to merge changes every time the show opens; tap Update From Base Now to merge on demand.")
        }
    }

    private func performUpdateFromBase() {
        if viewModel.isLayoutLocked {
            updateResult = BaseDirUpdateResult(
                success: false,
                title: "Update Failed",
                message: viewModel.layoutLockReason)
            return
        }
        // Flush pending edits before the merge so Update Now operates against the current path, not the previously-saved one.
        commitBaseShowDirectoryEdits()

        let result = viewModel.document.updateFromBaseShowDirectory()

        if let error = result["error"] as? String {
            let needsReselect = result["needsReselect"] as? Bool ?? false
            if needsReselect {
                reselectPrompt = ReselectPrompt(message: error)
            } else {
                updateResult = BaseDirUpdateResult(
                    success: false,
                    title: "Update Failed",
                    message: error)
            }
            return
        }

        let controllersChanged = result["controllersChanged"] as? Bool ?? false
        let modelsChanged = result["modelsChanged"] as? Bool ?? false
        let objectsChanged = result["objectsChanged"] as? Bool ?? false

        if !controllersChanged && !modelsChanged && !objectsChanged {
            updateResult = BaseDirUpdateResult(
                success: true,
                title: "Already Up To Date",
                message: "Nothing to merge — the base show folder hasn't changed anything since the last update.")
            return
        }

        var parts: [String] = []
        if controllersChanged { parts.append("controllers") }
        if modelsChanged { parts.append("models") }
        if objectsChanged { parts.append("view objects") }
        updateResult = BaseDirUpdateResult(
            success: true,
            title: "Updated From Base",
            message: "Merged " + parts.joined(separator: ", ") + " from the base show folder.")
    }

    /// The base folder is part of the loaded show, so it can only be shown,
    /// changed or merged while no other show is selected. The saved default
    /// counts as the loaded show: it stays selected here while a temporary
    /// show is open.
    private var selectedShowIsLoaded: Bool {
        viewModel.isShowFolderLoaded && !viewModel.loadInFlight &&
            (showFolderPath == FolderConfig.showFolder || showFolderPath == viewModel.showFolderPath)
    }

    private func commitBaseShowDirectoryEdits() {
        viewModel.document.setBaseShowDirectory(baseShowFolderPath)
        viewModel.document.setAutoUpdateFromBaseShowDirectory(autoUpdateFromBase)
        viewModel.reloadBasePresets()
    }

    private func displayName(_ path: String) -> String {
        (path as NSString).lastPathComponent
    }

    // MARK: - Show-folder default + sanity check

    /// `<Documents>/xLights` — the iPad analogue of desktop's
    /// `wxStandardPaths::GetDocumentsDir() + "/xLights"`. This container
    /// is the app's Files-visible folder, so a show created here shows up
    /// under "On My iPad ▸ xLights" and syncs with iCloud Drive when the
    /// user has it enabled.
    private var defaultShowFolderPath: String? {
        FileManager.default
            .urls(for: .documentDirectory, in: .userDomainMask)
            .first?
            .appendingPathComponent("xLights", isDirectory: true)
            .path
    }

    private func useDefaultShowFolder() {
        guard let path = defaultShowFolderPath else { return }
        var isDir: ObjCBool = false
        if !FileManager.default.fileExists(atPath: path, isDirectory: &isDir) {
            do {
                try FileManager.default.createDirectory(
                    atPath: path, withIntermediateDirectories: true)
            } catch {
                defaultFolderError = SimpleError(
                    message: "Unable to create \(path).\n\n\(error.localizedDescription)\n\nPlease choose a folder instead.")
                return
            }
        } else if !isDir.boolValue {
            defaultFolderError = SimpleError(
                message: "\(path) already exists and isn't a folder. Please choose a folder instead.")
            return
        }
        showFolderPath = path
    }

    /// Desktop's `PromptForShowDirectory` sanity check (TabSetup.cpp:605):
    /// a folder holding `xlights_networks.xml` or `xlights_rgbeffects.xml`
    /// is a show folder, an empty one is a fine place to start a new show,
    /// and anything else is probably a mis-pick worth querying. Returns
    /// the warning text, or nil when the folder passes.
    private func showFolderWarning(for url: URL) -> String? {
        let fm = FileManager.default
        for marker in ["xlights_networks.xml", "xlights_rgbeffects.xml"] {
            if fm.fileExists(atPath: url.appendingPathComponent(marker).path) {
                return nil
            }
        }
        // Security scope was already obtained by the picker, so this
        // listing is allowed. If it fails outright, don't block the user.
        guard let contents = try? fm.contentsOfDirectory(atPath: url.path) else {
            return nil
        }
        let visible = contents.filter { !$0.hasPrefix(".") }
        if visible.isEmpty { return nil }
        return "“\(url.lastPathComponent)” has no xLights show files in it and isn't empty. Are you sure this is the right folder?"
    }

    /// Recents minus whatever is currently selected — no point listing
    /// the show folder we're already on.
    private var recentsToShow: [RecentShowFolders.Entry] {
        guard let current = showFolderPath else { return recentFolders }
        return recentFolders.filter { $0.path != current }
    }

    private func apply() {
        guard let path = showFolderPath else { return }
        let priorShowFolder = FolderConfig.showFolder
        let editsLoadedShow = selectedShowIsLoaded // before the default changes below

        FolderConfig.showFolder = path
        FolderConfig.mediaFolders = mediaFolderPaths
        FolderConfig.fseqEnabled = fseqEnabled
        FolderConfig.fseqFolder = fseqEnabled ? fseqFolderPath : nil

        if editsLoadedShow {
            commitBaseShowDirectoryEdits()
            _ = viewModel.document.saveLayoutChanges()
        }
        if path != priorShowFolder {
            viewModel.loadShowFolder(path: path, mediaFolders: mediaFolderPaths)
        }
    }
}

/// Where a client connects: the MCP URL on each of the iPad's addresses
/// (or on 127.0.0.1 when only this iPad may connect). Text can be selected
/// to copy it.
private struct AutomationAddressView: View {
    let port: Int
    let network: Bool
    @State private var addresses: [String] = []

    var body: some View {
        VStack(alignment: .leading, spacing: 2) {
            if !network {
                Text(verbatim: "MCP: http://127.0.0.1:\(port)/mcp (this iPad only)")
            } else if addresses.isEmpty {
                Text("No network address: connect to Wi-Fi to use it from a computer.")
            } else {
                ForEach(addresses, id: \.self) { ip in
                    Text(verbatim: "MCP: http://\(ip):\(port)/mcp")
                }
            }
        }
        .font(.caption.monospaced())
        .textSelection(.enabled)
        .foregroundStyle(.secondary)
        .onAppear { addresses = XLAutomationServer.localAddresses() }
        .onChange(of: network) { _, _ in addresses = XLAutomationServer.localAddresses() }
    }
}
