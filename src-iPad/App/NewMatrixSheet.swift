import SwiftUI

/// Values asked for when a new matrix is placed. Mirrors the desktop
/// `NewMatrixDialog` (src-ui-wx/layout/NewMatrixDialog.cpp).
struct NewMatrixSize {
    var width: Int
    var height: Int
    var vertical: Bool
    var strings: Int
    /// Filled in only when the ports aren't equally spaced, which makes a custom model.
    var portStarts: [MatrixPortStart] = []
}

/// Where a port feeds in: its first pixel, counted from 1 along the rows from
/// the top (columns from the left if vertical), and whether it enters at the
/// right (bottom).
struct MatrixPortStart: Equatable {
    var pixel: Int
    var farEnd = false
}

/// Zero-size host so the sheet hangs off the canvas rather than the
/// Layout Editor's top-level modifier chain.
struct NewMatrixHost: View {
    @Environment(SequencerViewModel.self) var viewModel
    let onApply: (String, NewMatrixSize) -> Void

    var body: some View {
        Color.clear
            .frame(width: 0, height: 0)
            .sheet(isPresented: Binding(
                get: { viewModel.layoutNewMatrixToSize != nil },
                set: { if !$0 { viewModel.layoutNewMatrixToSize = nil } })) {
                if let name = viewModel.layoutNewMatrixToSize {
                    NewMatrixSheet(onApply: { size in
                        onApply(name, size)
                        viewModel.layoutNewMatrixToSize = nil
                    }, onCancel: {
                        viewModel.layoutNewMatrixToSize = nil
                    })
                }
            }
    }
}

struct NewMatrixSheet: View {
    @AppStorage("NewMatrixWidth") private var width = 50
    @AppStorage("NewMatrixHeight") private var height = 16
    @AppStorage("NewMatrixVertical") private var vertical = false
    @AppStorage("NewMatrixStrings") private var strings = 1
    @State private var equallySpaced = true
    @State private var portStarts: [MatrixPortStart] = []
    let onApply: (NewMatrixSize) -> Void
    let onCancel: () -> Void

    private static let range = 1...10000
    /// MatrixModel::MAX_CUSTOM_MODEL_PORTS.
    private static let maxCustomPorts = 100

    private var strands: Int { (vertical ? width : height).clamped(to: Self.range) }

    private var pixels: Int { width.clamped(to: Self.range) * height.clamped(to: Self.range) }

    /// Mirrors MatrixModel::CanSplitEqually.
    private var canSplitEqually: Bool { strings > 0 && strands % strings == 0 }

    private var wantsCustomModel: Bool { strings > 1 && !(equallySpaced && canSplitEqually) }

    /// Mirrors MatrixModel::ArePortStartsValid.
    private var portStartsValid: Bool {
        let used = Set(portStarts.map(\.pixel))
        return portStarts.count == strings && used.count == strings && used.contains(1)
            && used.allSatisfy { (1...pixels).contains($0) }
    }

    /// Mirrors MatrixModel::DefaultPortStarts.
    private func resetPortStarts() {
        guard strings > 1, strings <= Self.maxCustomPorts else {
            portStarts = []
            return
        }
        let unit = strings <= strands ? pixels / strands : 1
        let units = pixels / unit
        portStarts = (0..<strings).map { MatrixPortStart(pixel: $0 * units / strings * unit + 1) }
    }

    var body: some View {
        NavigationStack {
            Form {
                numberRow("Pixels wide", value: $width)
                numberRow("Pixels tall", value: $height)
                Picker("Direction", selection: $vertical) {
                    Text("Horizontal").tag(false)
                    Text("Vertical").tag(true)
                }
                numberRow("Number of ports", value: $strings)
                Text("Number of controller ports feeding the matrix.")
                    .font(.footnote)
                    .foregroundStyle(.secondary)
                if strings > 1 {
                    Picker("Equally spaced", selection: Binding(
                        get: { !wantsCustomModel }, set: { equallySpaced = $0 })) {
                        Text("Yes").tag(true)
                        Text("No").tag(false)
                    }
                    .disabled(!canSplitEqually)
                    if !canSplitEqually {
                        Text("\(strands) \(vertical ? "columns" : "rows") don't divide evenly across \(strings) ports.")
                            .font(.footnote)
                            .foregroundStyle(.secondary)
                    }
                }
                if wantsCustomModel {
                    portSection
                }
            }
            .onAppear(perform: resetPortStarts)
            .onChange(of: [width, height, strings, vertical ? 1 : 0]) { resetPortStarts() }
            .navigationTitle("New Matrix")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .cancellationAction) {
                    Button("Cancel", action: onCancel)
                }
                ToolbarItem(placement: .confirmationAction) {
                    Button("Done") {
                        width = width.clamped(to: Self.range)
                        height = height.clamped(to: Self.range)
                        strings = strings.clamped(to: Self.range)
                        onApply(NewMatrixSize(width: width, height: height,
                                              vertical: vertical, strings: strings,
                                              portStarts: wantsCustomModel ? portStarts : []))
                    }
                    .disabled(wantsCustomModel && !portStartsValid)
                }
            }
        }
        .presentationDetents([.medium, .large])
    }

    private var portSection: some View {
        Section {
            ForEach(portStarts.indices, id: \.self) { i in
                HStack {
                    Text("Port \(i + 1)")
                    TextField("Starting pixel", value: $portStarts[i].pixel, format: .number)
                        .keyboardType(.numberPad)
                        .multilineTextAlignment(.trailing)
                    Picker("From", selection: $portStarts[i].farEnd) {
                        Text(vertical ? "Top" : "Left").tag(false)
                        Text(vertical ? "Bottom" : "Right").tag(true)
                    }
                    .labelsHidden()
                }
            }
        } header: {
            Text("Starting pixel of each port")
        } footer: {
            Text(strings > Self.maxCustomPorts
                 ? "More than \(Self.maxCustomPorts) ports have to be equally spaced."
                 : "This makes a custom model. Pixels are counted \(vertical ? "down the columns, starting from the left" : "along the rows, starting from the top"). Each port needs its own starting pixel, and one port has to start at pixel 1.")
        }
    }

    private func numberRow(_ label: String, value: Binding<Int>) -> some View {
        Stepper(value: value, in: Self.range) {
            HStack {
                Text(label)
                Spacer()
                TextField(label, value: value, format: .number)
                    .keyboardType(.numberPad)
                    .multilineTextAlignment(.trailing)
                    .frame(width: 80)
            }
        }
    }
}

private extension Int {
    func clamped(to r: ClosedRange<Int>) -> Int { Swift.min(Swift.max(self, r.lowerBound), r.upperBound) }
}
