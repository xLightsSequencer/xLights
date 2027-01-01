import SwiftUI
import UniformTypeIdentifiers

// E-2 — New Sequence wizard. Multi-step sheet that mirrors the
// desktop SeqSettingsDialog "Wizard" mode. Three pages:
//
//   1. Type picker — Musical / Animation / Effect. Drives which
//      inputs appear on step 2.
//   2. Content — Musical asks for a media file (routed through
//      `MediaRelocation` so the file lands under the show folder
//      or a configured media folder); Animation / Effect ask for
//      a duration. All three ask for the frame rate.
//   3. Save — pick a destination under the show folder. Presents
//      the system file exporter with a suggested filename.
//
// On completion the view model's `newSequence(...)` call creates
// the on-disk `.xsq` via the bridge and hands off to the normal
// open path so the sequence is live immediately.
//
// Timing-track import is intentionally deferred to post-wizard
// (users can add timing tracks through the already-shipped
// row-header actions).

struct NewSequenceWizardView: View {
    @Environment(\.dismiss) private var dismiss
    @Environment(\.dynamicTypeSize) private var typeSize
    @Environment(SequencerViewModel.self) var viewModel

    @State private var step: Step = .type
    @State private var type: SequenceType = .musical
    @State private var mediaPath: String = ""
    @State private var durationText = "30"
    // The iPad saves no default frame interval, so it starts like a desktop without one.
    @State private var frameRate: FrameRate = .standard
    @State private var customIntervalText = "33"
    @ScaledMetric private var fieldWidth: CGFloat = 90
    @State private var showingSaveExporter = false
    @State private var saveDoc: XLSequenceExportDoc? = nil
    @State private var defaultSaveName: String = "New Sequence.xsq"
    @State private var errorMessage: String? = nil
    @State private var isCreating = false

    // Picked-but-unresolved media URL passed through MediaRelocation
    @State private var pickedMediaURL: URL? = nil
    @State private var pickingMediaFile: Bool = false

    private enum Step: Int, Hashable { case type, content, save }

    private enum SequenceType: String, CaseIterable, Identifiable {
        case musical, animation, effect
        var id: String { rawValue }
        var label: String {
            switch self {
            case .musical:   return "Musical sequence"
            case .animation: return "Animation"
            case .effect:    return "Effect sequence"
            }
        }
        var note: String {
            switch self {
            case .musical:   return "Lights in time with a song"
            case .animation: return "No music, a length you choose"
            case .effect:    return "An overlay to play over other sequences"
            }
        }
        var picture: String {
            switch self {
            case .musical:   return "WizardMusical"
            case .animation: return "WizardAnimation"
            case .effect:    return "WizardEffect"
            }
        }
        var color: Color {
            switch self {
            case .musical:   return .wizardRed
            case .animation: return .wizardGreen
            case .effect:    return .wizardBlue
            }
        }
        var bridgeString: String {
            switch self {
            case .musical:   return "Media"
            case .animation: return "Animation"
            case .effect:    return "Effect"
            }
        }
    }

    private enum FrameRate: String, CaseIterable, Identifiable {
        case smooth, standard, custom
        var id: String { rawValue }
        var label: String {
            switch self {
            case .smooth:   return "40 fps (25 ms)"
            case .standard: return "20 fps (50 ms)"
            case .custom:   return "Custom"
            }
        }
        var note: String {
            switch self {
            case .smooth:   return "For smooth movement"
            case .standard: return "Good for most sequences"
            case .custom:   return "Any frame interval from 10 to 1000 ms"
            }
        }
        var picture: String {
            switch self {
            case .smooth:   return "Wizard40fps"
            case .standard: return "Wizard20fps"
            case .custom:   return "WizardCustom"
            }
        }
        var color: Color {
            switch self {
            case .smooth:   return .wizardRed
            case .standard: return .wizardGreen
            case .custom:   return .wizardBlue
            }
        }
    }

    private static let customIntervals = 10...1000
    private static let customIntervalID = "customInterval"

    /// Nil while the custom interval is not a whole number in range.
    private var frameMS: Int? {
        switch frameRate {
        case .smooth:   return 25
        case .standard: return 50
        case .custom:
            guard let ms = Int(customIntervalText.trimmingCharacters(in: .whitespaces)),
                  Self.customIntervals.contains(ms) else { return nil }
            return ms
        }
    }

    // The desktop warns above an hour: longer sequences can run out of memory.
    private static let durations = 0.05...3600.0
    /// For a musical sequence whose audio file can't be read; `audioNotReadMessage` tells it.
    private static let noAudioMS = 30000

    /// Nil while the duration is not a number in range.
    private var durationSeconds: Double? {
        guard let seconds = try? Double(durationText.trimmingCharacters(in: .whitespaces), format: .number),
              Self.durations.contains(seconds) else { return nil }
        return seconds
    }

    private var durationMS: Int? {
        durationSeconds.map { Int(($0 * 1000).rounded()) }
    }

    /// A sequence without one whole frame can't be saved. Only for a typed duration: that of an
    /// audio file is not known here.
    private var shorterThanFrame: Bool {
        guard type != .musical, let durationMS, let frameMS else { return false }
        return durationMS < frameMS
    }

    private static func fpsText(_ ms: Int) -> String {
        let fps = 1000 / Double(ms)
        return fps.formatted(.number.precision(.fractionLength(0...1))
            .rounded(rule: .toNearestOrAwayFromZero)) + " fps"
    }

    private static func secondsText(_ seconds: Double) -> String {
        seconds.formatted(.number.precision(.fractionLength(0...3))
            .rounded(rule: .toNearestOrAwayFromZero)) + " s"
    }

    var body: some View {
        NavigationStack {
            VStack(spacing: 0) {
                stepIndicator
                Divider()
                ScrollViewReader { proxy in
                    ScrollView {
                        Group {
                            switch step {
                            case .type:    typePage
                            case .content: contentPage
                            case .save:    savePage
                            }
                        }
                        .padding()
                    }
                    .id(step)
                    .scrollDismissesKeyboard(.interactively)
                    .onChange(of: frameRate) { _, new in
                        guard new == .custom else { return }
                        withAnimation { proxy.scrollTo(Self.customIntervalID, anchor: .bottom) }
                    }
                }
                Divider()
                bottomBar
            }
            .disabled(isCreating)
            .overlay {
                if isCreating {
                    LoadingOverlay(message: "Creating sequence…")
                }
            }
            .interactiveDismissDisabled(isCreating)
            .navigationTitle("New Sequence")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .cancellationAction) {
                    Button("Cancel") { dismiss() }
                        .disabled(isCreating)
                }
            }
            .alert("Couldn't Create Sequence",
                   isPresented: Binding(
                    get: { errorMessage != nil },
                    set: { if !$0 { errorMessage = nil } }
                   )) {
                Button("OK", role: .cancel) { errorMessage = nil }
            } message: {
                Text(errorMessage ?? "")
            }
            .fileImporter(isPresented: $pickingMediaFile,
                          allowedContentTypes: [.audio]) { result in
                if case .success(let url) = result {
                    pickedMediaURL = url
                }
            }
            .mediaRelocationPrompt(
                picked: $pickedMediaURL,
                subdirectory: ""  // Music lives at show root by convention
            ) { storedPath in
                mediaPath = storedPath
            }
            .fileExporter(
                isPresented: $showingSaveExporter,
                document: saveDoc,
                contentType: kXSQFileType,
                defaultFilename: defaultSaveName
            ) { result in
                if case .success(let url) = result {
                    finishWizard(with: url.path)
                } else {
                    saveDoc = nil
                }
            }
            // Sequences belong in the show folder, not wherever the
            // media file was sourced from. The system file picker
            // would otherwise default to the directory of the most
            // recently picked file (the music) — which on this app
            // is often a configured media folder, not the show
            // folder. Pin the picker to the show folder so the
            // default location matches user expectations.
            .fileDialogDefaultDirectory(showFolderURL)
        }
    }

    // MARK: - Step indicator

    private var stepIndicator: some View {
        HStack(spacing: 8) {
            stepPill("Type", isActive: step == .type, isDone: step.rawValue > Step.type.rawValue)
            connector
            stepPill("Content", isActive: step == .content, isDone: step.rawValue > Step.content.rawValue)
            connector
            stepPill("Save", isActive: step == .save, isDone: false)
        }
        .font(.caption)
        .lineLimit(1)
        // The page itself needs the room at the largest text sizes.
        .dynamicTypeSize(...DynamicTypeSize.accessibility2)
        .padding(.horizontal)
        .padding(.vertical, 6)
        .frame(maxWidth: .infinity)
    }

    private var connector: some View {
        Rectangle()
            .fill(Color.secondary.opacity(0.3))
            .frame(height: 1)
            .frame(maxWidth: 40)
    }

    private func stepPill(_ label: String, isActive: Bool, isDone: Bool) -> some View {
        let tint: Color = isActive ? .accentColor : (isDone ? .green : .secondary)
        return HStack(spacing: 4) {
            Image(systemName: isDone ? "checkmark.circle.fill" : "circle")
                .foregroundStyle(tint)
            Text(label)
                .foregroundStyle(isActive ? .primary : .secondary)
        }
    }

    // MARK: - Type

    private var typePage: some View {
        VStack(alignment: .leading, spacing: 14) {
            Text("What kind of sequence?")
                .font(.title3.bold())
                .accessibilityAddTraits(.isHeader)
            ForEach(SequenceType.allCases) { t in
                WizardChoiceButton(picture: t.picture, title: t.label, note: t.note,
                                   color: t.color, isSelected: type == t) {
                    type = t
                }
            }
        }
    }

    // MARK: - Content

    @ViewBuilder
    private var contentPage: some View {
        VStack(alignment: .leading, spacing: 14) {
            if type == .musical {
                Text("Choose media file")
                    .font(.title3.bold())
                    .accessibilityAddTraits(.isHeader)
                Text("The sequence's duration will be inferred from the picked audio file. Copy the file into your show folder if it isn't already there.")
                    .font(.caption)
                    .foregroundStyle(.secondary)
                HStack {
                    Text(mediaPath.isEmpty ? "(none)" : mediaPath)
                        .font(.caption)
                        .foregroundStyle(.secondary)
                        .lineLimit(1)
                        .truncationMode(.middle)
                        .frame(maxWidth: .infinity, alignment: .leading)
                    Button {
                        pickingMediaFile = true
                    } label: {
                        Text("Browse…")
                            .frame(minHeight: 30)
                    }
                    .buttonStyle(.bordered)
                }
            } else {
                Text("Duration")
                    .font(.title3.bold())
                    .accessibilityAddTraits(.isHeader)
                let row = fieldLayout()
                row {
                    VStack(alignment: .leading, spacing: 2) {
                        Text("Duration (seconds)")
                        if durationSeconds == nil {
                            Text("Enter a number from 0.05 to 3600.")
                                .font(.caption)
                        } else if shorterThanFrame {
                            Text("Shorter than one frame. Enter a longer duration or choose a higher frame rate.")
                                .font(.caption)
                        }
                    }
                    Spacer(minLength: 0)
                    TextField("30", text: $durationText)
                        .keyboardType(.decimalPad)
                        .multilineTextAlignment(.trailing)
                        .frame(width: fieldWidth)
                        .textFieldStyle(.roundedBorder)
                        .accessibilityLabel("Duration (seconds)")
                }
            }
            Text("Frame rate")
                .font(.title3.bold())
                .accessibilityAddTraits(.isHeader)
                .padding(.top, 6)
            ForEach(FrameRate.allCases) { rate in
                WizardChoiceButton(picture: rate.picture, title: rate.label, note: rate.note,
                                   color: rate.color, isSelected: frameRate == rate,
                                   isDefault: rate == .standard) {
                    frameRate = rate
                }
            }
            if frameRate == .custom {
                customIntervalRow
                    .id(Self.customIntervalID)
            }
        }
    }

    private var customIntervalRow: some View {
        // Lined up at the bottom: the keyboard only keeps the field itself in view.
        let row = fieldLayout(.bottom)
        return row {
            VStack(alignment: .leading, spacing: 2) {
                Text("Frame interval (ms)")
                Text(frameMS.map { Self.fpsText($0) } ?? "Enter a whole number from 10 to 1000.")
                    .font(.caption)
            }
            Spacer(minLength: 0)
            HStack(spacing: 10) {
                TextField("33", text: $customIntervalText)
                    .keyboardType(.numberPad)
                    .multilineTextAlignment(.trailing)
                    .frame(width: fieldWidth)
                    .textFieldStyle(.roundedBorder)
                    .accessibilityLabel("Frame interval (ms)")
                Stepper("Frame interval (ms)", value: customIntervalStep, in: Self.customIntervals)
                    .labelsHidden()
            }
        }
    }

    private var customIntervalStep: Binding<Int> {
        // A number out of range steps on from the nearest end.
        let typed = Int(customIntervalText.trimmingCharacters(in: .whitespaces)) ?? 33
        let ms = min(max(typed, Self.customIntervals.lowerBound), Self.customIntervals.upperBound)
        return Binding(get: { ms }, set: { customIntervalText = String($0) })
    }

    /// Label and field side by side, or below each other at the largest text sizes.
    private func fieldLayout(_ alignment: VerticalAlignment = .center) -> AnyLayout {
        typeSize.isAccessibilitySize
            ? AnyLayout(VStackLayout(alignment: .leading, spacing: 6))
            : AnyLayout(HStackLayout(alignment: alignment))
    }

    // MARK: - Save

    private var savePage: some View {
        VStack(alignment: .leading, spacing: 12) {
            Text("Save the new sequence")
                .font(.title3.bold())
                .accessibilityAddTraits(.isHeader)
            Text("The next tap opens the system file picker so you can pick a destination under your show folder.")
                .font(.caption)
                .foregroundStyle(.secondary)
            summaryView
        }
    }

    private var summaryView: some View {
        VStack(alignment: .leading, spacing: 4) {
            summaryRow("Type", type.label)
            if type == .musical {
                summaryRow("Media", mediaPath.isEmpty ? "—" : (mediaPath as NSString).lastPathComponent)
            } else if let durationSeconds {
                summaryRow("Duration", Self.secondsText(durationSeconds))
            }
            if let ms = frameMS {
                summaryRow("Frame rate", "\(Self.fpsText(ms)) (\(ms) ms)")
            }
        }
        .padding(10)
        .background(
            RoundedRectangle(cornerRadius: 8)
                .fill(Color.secondary.opacity(0.08))
        )
    }

    private func summaryRow(_ label: String, _ value: String) -> some View {
        HStack {
            Text(label)
                .font(.caption)
                .foregroundStyle(.secondary)
            Spacer()
            Text(value)
                .font(.caption)
                .fontWeight(.semibold)
        }
    }

    // MARK: - Bottom bar

    private var bottomBar: some View {
        HStack(spacing: 10) {
            Button {
                if step.rawValue > 0 {
                    step = Step(rawValue: step.rawValue - 1)!
                }
            } label: {
                Text("Back")
                    .frame(minWidth: 44, minHeight: 44, alignment: .leading)
                    .contentShape(Rectangle())
            }
            .disabled(step == .type)

            Spacer()

            Button {
                advance()
            } label: {
                Text(step == .save ? "Save…" : "Next")
                    .frame(minHeight: 30)
            }
            .buttonStyle(.borderedProminent)
            .disabled(!canAdvance)
        }
        .dynamicTypeSize(...DynamicTypeSize.accessibility2)
        .padding(.horizontal)
        .padding(.vertical, 8)
    }

    private var canAdvance: Bool {
        switch step {
        case .type: return true
        case .content:
            guard frameMS != nil else { return false }
            return type == .musical ? !mediaPath.isEmpty : durationSeconds != nil && !shorterThanFrame
        case .save: return true
        }
    }

    private func advance() {
        switch step {
        case .type:
            step = .content
        case .content:
            step = .save
        case .save:
            // Present the system file exporter. FileDocument writes
            // an empty placeholder; we call the bridge after the
            // user picks a URL (finishWizard) to actually build the
            // sequence on disk at that location.
            saveDoc = XLSequenceExportDoc(sourcePath: "")
            defaultSaveName = suggestedName + ".xsq"
            showingSaveExporter = true
        }
    }

    // Show folder as a URL for `.fileDialogDefaultDirectory`. Returns
    // nil if the user hasn't picked a show folder yet — the picker
    // then falls back to its system default location.
    private var showFolderURL: URL? {
        guard let path = viewModel.showFolderPath, !path.isEmpty else { return nil }
        return URL(fileURLWithPath: path, isDirectory: true)
    }

    private var suggestedName: String {
        if type == .musical, !mediaPath.isEmpty {
            let base = (mediaPath as NSString).lastPathComponent
            return (base as NSString).deletingPathExtension
        }
        switch type {
        case .musical:   return "New Sequence"
        case .animation: return "New Animation"
        case .effect:    return "New Effect"
        }
    }

    private func finishWizard(with path: String) {
        guard let frameMS else { return }
        // A musical sequence gets the length of its audio file, not the one typed
        // for another type.
        guard let durationMS = type == .musical ? Self.noAudioMS : self.durationMS else { return }
        isCreating = true
        Task { @MainActor in
            defer { isCreating = false }
            let outcome = await viewModel.newSequence(
                type: type.bridgeString,
                mediaPath: mediaPath,
                durationMS: durationMS,
                frameMS: frameMS,
                savePath: path)
            switch outcome {
            case .created:
                if type == .musical && viewModel.document.audioLengthMS() <= 0 {
                    viewModel.warningBannerMessage = SequencerViewModel.audioNotReadMessage
                }
                dismiss()
            case .busy:
                errorMessage = "Another sequence or the show folder is still loading. Try again when it finishes."
            case .failed:
                errorMessage = "The sequence couldn't be created at the selected location. Check file permissions and try again."
            }
            saveDoc = nil
        }
    }
}

private extension Color {
    // The desktop wizard's colors. White text on each has a contrast of at least 4.5:1.
    static let wizardRed = Color(red: 0xC6 / 255, green: 0x28 / 255, blue: 0x28 / 255)
    static let wizardGreen = Color(red: 0x1D / 255, green: 0x86 / 255, blue: 0x46 / 255)
    static let wizardBlue = Color(red: 0x1F / 255, green: 0x5F / 255, blue: 0xBF / 255)
}

/// One filled choice of the wizard: a picture, a name and a note. A ring marks the chosen one.
private struct WizardChoiceButton: View {
    let picture: String
    let title: String
    let note: String
    let color: Color
    let isSelected: Bool
    var isDefault = false
    let action: () -> Void

    @Environment(\.dynamicTypeSize) private var typeSize
    @ScaledMetric(relativeTo: .headline) private var pictureScale: CGFloat = 1

    var body: some View {
        let layout = typeSize.isAccessibilitySize
            ? AnyLayout(VStackLayout(alignment: .leading, spacing: 8))
            : AnyLayout(HStackLayout(spacing: 14))
        Button(action: action) {
            layout {
                Image(decorative: picture)
                    .resizable()
                    .scaledToFit()
                    .frame(width: 64 * min(pictureScale, 1.6))
                VStack(alignment: .leading, spacing: 2) {
                    Text(title)
                        .font(.headline)
                    Text(note)
                        .font(.subheadline)
                }
                .multilineTextAlignment(.leading)
                .frame(maxWidth: .infinity, alignment: .leading)
                if isDefault {
                    Text("Default")
                        .font(.caption.weight(.semibold))
                        .foregroundStyle(Color(white: 0.13))
                        .padding(.horizontal, 9)
                        .padding(.vertical, 3)
                        .background(.white.opacity(0.94), in: Capsule())
                        .fixedSize()
                }
            }
            .foregroundStyle(.white)
            .padding(.horizontal, 14)
            .padding(.vertical, 9)
            .frame(maxWidth: .infinity)
            .background(color, in: RoundedRectangle(cornerRadius: 13))
            .contentShape(RoundedRectangle(cornerRadius: 13))
        }
        .buttonStyle(.plain)
        .overlay {
            if isSelected {
                RoundedRectangle(cornerRadius: 18)
                    .strokeBorder(Color.accentColor, lineWidth: 3)
                    .padding(-5)
            }
        }
        .accessibilityAddTraits(isSelected ? .isSelected : [])
    }
}
