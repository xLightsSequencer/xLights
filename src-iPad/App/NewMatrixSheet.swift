import SwiftUI

/// Values asked for when a new matrix is placed. Mirrors the desktop
/// `NewMatrixDialog` (src-ui-wx/layout/NewMatrixDialog.cpp).
struct NewMatrixSize {
    var width: Int
    var height: Int
    var vertical: Bool
    var strings: Int
    /// Filled in only when each port is wired separately, which needs a custom model.
    var portStarts: [MatrixPortStart] = []
}

/// Where a port feeds in: the 1-based row (column if vertical) from the top
/// (left), and whether it enters at the right (bottom).
struct MatrixPortStart: Equatable {
    var strand: Int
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
    @State private var separatePorts = false
    @State private var portStarts: [MatrixPortStart] = []
    let onApply: (NewMatrixSize) -> Void
    let onCancel: () -> Void

    private static let range = 1...10000
    /// MatrixModel::MAX_CUSTOM_MODEL_PORTS.
    private static let maxCustomPorts = 100

    private var strands: Int { max(1, vertical ? width : height) }

    /// Mirrors MatrixModel::CanChoosePortStarts.
    private var canChoosePortStarts: Bool {
        strings > 1 && strings <= Self.maxCustomPorts && strings <= strands && strands % strings != 0
    }

    private var wantsCustomModel: Bool { canChoosePortStarts && separatePorts }

    /// Mirrors MatrixModel::ArePortStartsValid.
    private var portStartsValid: Bool {
        let used = Set(portStarts.map(\.strand))
        return portStarts.count == strings && used.count == strings && used.contains(1)
            && used.allSatisfy { (1...strands).contains($0) }
    }

    private func resetPortStarts() {
        portStarts = canChoosePortStarts
            ? (0..<strings).map { MatrixPortStart(strand: $0 * strands / strings + 1) } : []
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
                Text("Number of controller ports feeding the matrix. Adjust where each one starts under Start Nodes.")
                    .font(.footnote)
                    .foregroundStyle(.secondary)
                if canChoosePortStarts {
                    Picker("Wiring", selection: $separatePorts) {
                        Text("One continuous zig-zag").tag(false)
                        Text("Each port wired separately (custom model)").tag(true)
                    }
                }
                if wantsCustomModel {
                    portSection
                }
            }
            .onAppear(perform: resetPortStarts)
            .onChange(of: [strands, strings, vertical ? 1 : 0]) { resetPortStarts() }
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
                    Stepper(value: $portStarts[i].strand, in: 1...strands) {
                        Text("Port \(i + 1): \(vertical ? "column" : "row") \(portStarts[i].strand)")
                    }
                    Picker("From", selection: $portStarts[i].farEnd) {
                        Text(vertical ? "Top" : "Left").tag(false)
                        Text(vertical ? "Bottom" : "Right").tag(true)
                    }
                    .labelsHidden()
                }
            }
        } header: {
            Text("Where each port starts")
        } footer: {
            Text(vertical
                 ? "Each port needs its own starting column, and one port has to start at column 1. A port runs on until the next column where a port starts."
                 : "Each port needs its own starting row, and one port has to start at row 1. A port runs on until the next row where a port starts.")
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
