import SwiftUI
import UniformTypeIdentifiers

// Import Effects > Moving Heads…: which head of the source each head of the
// layout follows. The conversion is core (src-core/import_export/MovingHeadImport.h).
struct MovingHeadImportSheet: View {
    let session: XLImportSession
    // An index into the source's heads for each head, or -1. Empty: not converted.
    let mapping: [Int]
    @Binding var oneRow: Bool
    @Binding var waits: Bool
    @Binding var report: Bool
    let onDone: ([Int]) -> Void

    @Environment(\.dismiss) private var dismiss
    @State private var scan: XLMovingHeadScan?
    @State private var choice: [Int] = []
    @State private var showingLayoutPicker = false
    @State private var layoutError: String?
    @State private var stops: [String] = []
    @State private var warnings: [String] = []

    private static let patterns: [(name: String, fill: XLMovingHeadFill)] = [
        ("Spread evenly", .spread),
        ("Mirror left and right", .mirror),
        ("Repeat left to right", .repeat),
        ("Use the outer heads", .ends),
        ("Use the middle heads", .center),
    ]
    private static let byHand = -1

    var body: some View {
        NavigationStack {
            Form {
                if let scan, scan.canConvert {
                    headSections(scan)
                } else if let scan {
                    problemSection(scan)
                }
            }
            .navigationTitle("Convert Moving Heads")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .cancellationAction) {
                    Button("Cancel") { dismiss() }
                }
                ToolbarItem(placement: .confirmationAction) {
                    Button("Done") { check() }
                        .disabled(!choice.contains { $0 >= 0 })
                }
            }
            .alert("Not compatible with your head setup.",
                   isPresented: Binding(get: { !stops.isEmpty }, set: { if !$0 { stops = [] } })) {
                Button("OK", role: .cancel) { stops = [] }
            } message: {
                Text(stops.joined(separator: "\n") + "\n\nFix this in the Layout tab, or choose None for that head. Nothing was changed.")
            }
            .alert("Check your head setup.",
                   isPresented: Binding(get: { !warnings.isEmpty }, set: { if !$0 { warnings = [] } })) {
                Button("Convert Anyway") { finish(choice) }
                Button("Cancel", role: .cancel) { warnings = [] }
            } message: {
                Text(warnings.joined(separator: "\n"))
            }
            .alert("Convert Moving Heads",
                   isPresented: Binding(get: { layoutError != nil }, set: { if !$0 { layoutError = nil } })) {
                Button("OK", role: .cancel) { layoutError = nil }
            } message: {
                Text(layoutError ?? "")
            }
            .fileImporter(isPresented: $showingLayoutPicker, allowedContentTypes: [.xml]) { result in
                loadLayout(result)
            }
        }
        .onAppear { refresh() }
    }

    @ViewBuilder
    private func headSections(_ scan: XLMovingHeadScan) -> some View {
        Section {
            Text("This sequence was made for other moving heads. Here you choose which of its heads each of your heads copies.")
        }
        Section {
            Picker("Pattern", selection: patternBinding) {
                ForEach(Self.patterns.indices, id: \.self) { i in
                    if session.movingHeadMapping(for: Self.patterns[i].fill) != nil {
                        Text(Self.patterns[i].name).tag(i)
                    }
                }
                Text("By hand").tag(Self.byHand)
            }
        } header: {
            Text("1. Pick a pattern. It matches all your heads at once. If you aren't sure, keep the one that is already chosen.")
                .textCase(nil)
        } footer: {
            Text(patternNote)
        }
        Section {
            ForEach(choice.indices, id: \.self) { i in
                Picker(scan.heads[i], selection: $choice[i]) {
                    Text("None").tag(-1)
                    ForEach(scan.sourceHeads.indices, id: \.self) { s in
                        Text(scan.sourceHeads[s]).tag(s)
                    }
                }
            }
        } header: {
            Text("2. Check the list. Your heads are in order from left to right. To change one, pick another head for it to copy, or None to leave it out.")
                .textCase(nil)
        }
        Section {
            VStack(alignment: .leading, spacing: 4) {
                Toggle("Put all moves on one row", isOn: $oneRow)
                if oneRow {
                    Text(session.movingHeadRowNote(for: numbers(choice)))
                        .font(.caption)
                        .foregroundStyle(.secondary)
                }
            }
            Toggle("Get heads in place while they are dark", isOn: $waits)
            Toggle("Show a report after the import", isOn: $report)
        } header: {
            Text("3. Tap Done, then finish on the import screen. Your sequence doesn't change until you tap Apply there.")
                .textCase(nil)
        } footer: {
            if !scan.notes.isEmpty {
                Text(scan.notes.joined(separator: "\n"))
            }
        }
        if !mapping.isEmpty {
            Section {
                Button("Don't Convert", role: .destructive) { finish([]) }
            }
        }
    }

    @ViewBuilder
    private func problemSection(_ scan: XLMovingHeadScan) -> some View {
        Section {
            if scan.needsLayout {
                Text("The sequence uses DMX effects. To convert moving head moves, xLights needs the layout they were made for: its xlights_rgbeffects.xml file.\n\nIf you took the sequence out of a package, import the package instead.")
                Button("Choose File…") { showingLayoutPicker = true }
            } else {
                Text(scan.problem)
            }
        } header: {
            if scan.needsLayout {
                Text("The layout of this sequence is missing")
            }
        }
    }

    private var matchingPattern: Int {
        Self.patterns.firstIndex { session.movingHeadMapping(for: $0.fill)?.map(\.intValue) == choice } ?? Self.byHand
    }

    private var patternNote: String {
        let i = matchingPattern
        return i >= 0 ? session.movingHeadNote(for: Self.patterns[i].fill) : "Match the heads yourself in the list below."
    }

    private var patternBinding: Binding<Int> {
        Binding(get: { matchingPattern }, set: { i in
            if i >= 0, let filled = session.movingHeadMapping(for: Self.patterns[i].fill) {
                choice = filled.map(\.intValue)
            }
        })
    }

    private func numbers(_ values: [Int]) -> [NSNumber] {
        values.map { NSNumber(value: $0) }
    }

    private func refresh() {
        scan = session.movingHeads()
        guard let scan, scan.canConvert else { return }
        choice = mapping.count == scan.heads.count ? mapping : scan.suggested.map(\.intValue)
    }

    private func loadLayout(_ result: Result<URL, Error>) {
        switch result {
        case .success(let url):
            let started = url.startAccessingSecurityScopedResource()
            defer { if started { url.stopAccessingSecurityScopedResource() } }
            layoutError = session.loadMovingHeadLayout(atPath: url.path)
            refresh()
        case .failure(let error):
            layoutError = error.localizedDescription
        }
    }

    private func check() {
        stops = session.movingHeadStops(for: numbers(choice))
        guard stops.isEmpty else { return }
        warnings = session.movingHeadWarnings(for: numbers(choice))
        if warnings.isEmpty { finish(choice) }
    }

    private func finish(_ mapping: [Int]) {
        onDone(mapping)
        dismiss()
    }
}

struct MovingHeadReport: Identifiable {
    let id = UUID()
    let summary: [String]
    let notes: [String]
    let missingMedia: String?
}

struct MovingHeadReportSheet: View {
    let report: MovingHeadReport
    @Environment(\.dismiss) private var dismiss

    var body: some View {
        NavigationStack {
            List {
                Section {
                    ForEach(report.summary, id: \.self) { Text($0) }
                }
                if let missingMedia = report.missingMedia {
                    Section("Missing media") { Text(missingMedia) }
                }
                if !report.notes.isEmpty {
                    Section("Details") {
                        ForEach(report.notes, id: \.self) { Text($0).font(.callout) }
                    }
                }
            }
            .navigationTitle("Convert Moving Heads")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .confirmationAction) {
                    Button("Done") { dismiss() }
                }
            }
        }
    }
}
