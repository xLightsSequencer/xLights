import SwiftUI

/// Values asked for when a new matrix is placed. Mirrors the desktop
/// `NewMatrixDialog` (src-ui-wx/layout/NewMatrixDialog.cpp).
struct NewMatrixSize {
    var width: Int
    var height: Int
    var vertical: Bool
    var strings: Int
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
    let onApply: (NewMatrixSize) -> Void
    let onCancel: () -> Void

    private static let range = 1...10000

    var body: some View {
        NavigationStack {
            Form {
                numberRow("Pixels wide", value: $width)
                numberRow("Pixels tall", value: $height)
                Picker("Direction", selection: $vertical) {
                    Text("Horizontal").tag(false)
                    Text("Vertical").tag(true)
                }
                numberRow("# Strings", value: $strings)
                Text("Strings are the controller ports feeding the matrix. Adjust where each one starts under Start Nodes.")
                    .font(.footnote)
                    .foregroundStyle(.secondary)
            }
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
                                              vertical: vertical, strings: strings))
                    }
                }
            }
        }
        .presentationDetents([.medium])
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
