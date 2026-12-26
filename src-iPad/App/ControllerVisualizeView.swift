import SwiftUI
import UniformTypeIdentifiers

// J-32.5 — Transferable payload for Visualize drag-drop. Uses
// a String ProxyRepresentation so the transferred bytes are
// just the model name. NOT Codable — Swift's combined
// Codable+Transferable conformance auto-registers a custom
// UTType derived from the bundle ID + struct name ("org.
// xlights.iPad.visualizeModelDrag"), which then trips the
// "Type Declaration Issues" plist warning. ProxyRepresentation
// alone routes everything through `public.utf8-plain-text`.
//
// The bridge refuses any model name it doesn't recognise, so a
// stray text drop from outside the sheet is a no-op rather
// than a corruption hazard.
struct VisualizeModelDrag: Transferable {
    let name: String
    static var transferRepresentation: some TransferRepresentation {
        ProxyRepresentation(
            exporting: { $0.name },
            importing: { VisualizeModelDrag(name: $0) })
    }
}

// J-32.1 — Controllers Visualize (read-only wiring view).
//
// Renders the per-port model assignment graph for a single
// controller as a scrollable list. Source data is the bridge's
// `wiringForController:` which mirrors `UDController` on the
// C++ side (the same data the desktop Visualize dialog draws,
// and the same `UDController::Check` validity decisions).
// Subsequent J-32 sub-phases will layer in port property edits,
// smart-remote assignment, and drag-drop model assignment.

struct ControllerVisualizePayload: Identifiable {
    let id = UUID()
    let controllerName: String
}

struct ControllerVisualizeView: View {
    let controllerName: String
    let viewModel: SequencerViewModel
    let onTapModel: (String) -> Void
    let onDismiss: () -> Void

    @State private var wiring: [String: Any] = [:]
    @State private var loadToken: Int = 0
    @State private var checkMessagesExpanded: Bool = false
    @State private var protocolPickerTarget: PortProtocolTarget? = nil
    @State private var portEditError: String? = nil
    @State private var modelPropertiesTarget: ModelPropertiesTarget? = nil
    @State private var smartRemoteTarget: SmartRemoteTarget? = nil
    @State private var moveToPortTarget: MoveToPortTarget? = nil
    @State private var startChannelTarget: StartChannelTarget? = nil
    @State private var availableFilter: String = ""
    @State private var showOnlyUnassigned: Bool = true
    // Port-level bulk actions (desktop's port context menu).
    @State private var srTypeTarget: PortActionTarget? = nil
    @State private var srIdTarget: PortActionTarget? = nil
    @State private var removeAllTarget: PortActionTarget? = nil
    @State private var moveAllTarget: PortActionTarget? = nil
    @State private var moveAllDestination: String = ""

    struct PortActionTarget: Identifiable {
        let kind: String
        let port: Int
        let displayName: String
        var id: String { "\(kind)-\(port)" }
    }

    /// Smart-remote capabilities of this controller, read once per
    /// render — the menu is gated on them the way desktop gates on
    /// `_caps->SupportsSmartRemotes()`.
    private var smartRemoteCaps: [String: Any] {
        (viewModel.document.smartRemoteCapabilities(forController: controllerName)
            as? [String: Any]) ?? [:]
    }
    private var smartRemoteSupported: Bool {
        (smartRemoteCaps["supportsSmartRemotes"] as? NSNumber)?.boolValue ?? false
    }
    private var smartRemoteTypes: [String] {
        smartRemoteCaps["types"] as? [String] ?? []
    }
    private var smartRemoteMax: Int {
        (smartRemoteCaps["maxRemotes"] as? NSNumber)?.intValue ?? 0
    }
    private var smartRemoteUsesNumbers: Bool {
        (smartRemoteCaps["useNumbersForRemotes"] as? NSNumber)?.boolValue ?? false
    }
    /// Desktop appends "(All Ports In Block)" when the controller
    /// requires one type per 4-port block, so the user knows the write
    /// is wider than the port they clicked.
    private var smartRemoteTypeLabel: String {
        let allSame = (smartRemoteCaps["allTypesPerPortMustBeSame"] as? NSNumber)?.boolValue ?? false
        return allSame ? "Set Smart Remote Type (All Ports In Block)…"
                       : "Set Smart Remote Type…"
    }

    private func reload() { loadToken &+= 1 }

    var body: some View {
        NavigationStack {
            content
                .navigationTitle("Visualize")
                .navigationBarTitleDisplayMode(.inline)
                .toolbar {
                    ToolbarItem(placement: .cancellationAction) {
                        Button("Done") { onDismiss() }
                    }
                    ToolbarItem(placement: .principal) {
                        Text(controllerName).font(.headline)
                    }
                    ToolbarItem(placement: .primaryAction) {
                        exportMenu
                    }
                }
        }
        .task(id: loadToken) {
            wiring = (viewModel.document.wiring(forController: controllerName)
                      as? [String: Any]) ?? [:]
        }
        .modifier(PortBulkActionsModifier(
            srTypeTarget: $srTypeTarget,
            srIdTarget: $srIdTarget,
            removeAllTarget: $removeAllTarget,
            moveAllTarget: $moveAllTarget,
            moveAllDestination: $moveAllDestination,
            smartRemoteTypes: smartRemoteTypes,
            smartRemoteMax: smartRemoteMax,
            smartRemoteUsesNumbers: smartRemoteUsesNumbers,
            onSetType: { target, type in
                _ = viewModel.document.setSmartRemoteType(onController: controllerName,
                                                            port: Int32(target.port),
                                                            type: type)
                reload()
            },
            onSetId: { target, startId in
                _ = viewModel.document.setSmartRemoteAndIncrement(onController: controllerName,
                                                                    port: Int32(target.port),
                                                                    startId: Int32(startId))
                reload()
            },
            onRemoveAll: { target in
                _ = viewModel.document.removeAllModels(fromController: controllerName,
                                                        kind: target.kind,
                                                        port: Int32(target.port))
                reload()
            },
            onMoveAll: { target, destPort in
                _ = viewModel.document.moveAllModels(onController: controllerName,
                                                      kind: target.kind,
                                                      fromPort: Int32(target.port),
                                                      toPort: Int32(destPort))
                reload()
            }))
        .confirmationDialog(
            "Set Protocol",
            isPresented: Binding(get: { protocolPickerTarget != nil },
                                  set: { if !$0 { protocolPickerTarget = nil } }),
            titleVisibility: .visible,
            presenting: protocolPickerTarget
        ) { target in
            ForEach(target.options, id: \.self) { proto in
                Button(proto) {
                    applyPortProtocol(target: target, protocol: proto)
                }
            }
            Button("Cancel", role: .cancel) { }
        } message: { target in
            Text("\(target.displayName) — currently \(target.currentProtocol.isEmpty ? "—" : target.currentProtocol)")
        }
        .alert("Couldn't apply",
               isPresented: Binding(get: { portEditError != nil },
                                    set: { if !$0 { portEditError = nil } })) {
            Button("OK", role: .cancel) { }
        } message: {
            Text(portEditError ?? "")
        }
        .sheet(item: $modelPropertiesTarget, onDismiss: { viewModel.endCollabLayoutLock() }) { target in
            ModelControllerPropertiesSheet(
                modelName: target.modelName,
                portKind: target.portKind,
                viewModel: viewModel,
                onCommit: { loadToken &+= 1 },
                onDismiss: { modelPropertiesTarget = nil })
        }
        .sheet(item: $smartRemoteTarget) { target in
            ModelSmartRemoteSheet(
                modelName: target.modelName,
                controllerName: controllerName,
                viewModel: viewModel,
                onCommit: { loadToken &+= 1 },
                onDismiss: { smartRemoteTarget = nil })
        }
        .sheet(item: $moveToPortTarget) { target in
            MoveToPortSheet(
                modelName: target.modelName,
                controllerName: controllerName,
                viewModel: viewModel,
                onCommit: { loadToken &+= 1 },
                onDismiss: { moveToPortTarget = nil })
        }
        .sheet(item: $startChannelTarget) { target in
            SetStartChannelSheet(
                modelName: target.modelName,
                viewModel: viewModel,
                onCommit: { loadToken &+= 1 },
                onDismiss: { startChannelTarget = nil })
        }
    }

    private func applyPortProtocol(target: PortProtocolTarget, protocol proto: String) {
        let ok = viewModel.document.setPortProtocol(onController: controllerName,
                                                     kind: target.kind,
                                                     port: Int32(target.port),
                                                     protocol: proto)
        if ok {
            loadToken &+= 1
        } else {
            portEditError = "The bridge refused to set \(proto) on \(target.displayName)."
        }
    }

    @ViewBuilder
    private var content: some View {
        if wiring.isEmpty {
            ContentUnavailableView(
                "Controller not found",
                systemImage: "exclamationmark.triangle",
                description: Text("No wiring data is available for '\(controllerName)'.")
            )
        } else {
            HStack(alignment: .top, spacing: 0) {
                wiringList
                Divider()
                availableModelsList
                    .frame(width: 300)
            }
        }
    }

    @ViewBuilder
    private var wiringList: some View {
        VStack(spacing: 0) {
            summaryStrip
            Divider()
            List {
                ForEach(portSections) { section in
                    portSection(section)
                }
                if !noConnectionEntries.isEmpty {
                    noConnectionSection
                }
            }
            .listStyle(.insetGrouped)
        }
    }

    @ViewBuilder
    private var noConnectionSection: some View {
        Section {
            ForEach(noConnectionEntries) { entry in
                modelRow(entry, showInvalidIcon: true)
                    .draggable(VisualizeModelDrag(name: entry.name)) {
                        modelDragPreview(entry.name)
                    }
                    .contextMenu {
                        Button {
                            moveToPortTarget = MoveToPortTarget(modelName: entry.name)
                        } label: {
                            Label("Assign to Port…",
                                  systemImage: "arrow.right.circle")
                        }
                        Button {
                            startChannelTarget = StartChannelTarget(modelName: entry.name)
                        } label: {
                            Label("Set Start Channel…",
                                  systemImage: "number.circle")
                        }
                    }
            }
        } header: {
            Label("No Connection (\(noConnectionEntries.count))",
                  systemImage: "exclamationmark.circle")
                .dropDestination(for: VisualizeModelDrag.self) { payloads, _ in
                    guard let drop = payloads.first else { return false }
                    let ok = viewModel.document.removeModelFromController(drop.name)
                    if ok { loadToken &+= 1 }
                    return ok
                }
                .foregroundStyle(.orange)
        } footer: {
            Text("Models claim this controller but aren't assigned to a port. Set the port + smart-remote in the model's Controller Connection properties.")
                .font(.caption)
        }
    }

    @State private var availableDropHover: Bool = false

    @ViewBuilder
    private var availableModelsList: some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack(spacing: 6) {
                Image(systemName: "rectangle.stack")
                    .foregroundStyle(.secondary)
                Text("Available Models")
                    .font(.headline)
                Spacer()
                Text("\(filteredAvailableEntries.count)")
                    .font(.caption.monospacedDigit())
                    .foregroundStyle(.secondary)
                    .padding(.horizontal, 6)
                    .padding(.vertical, 2)
                    .background(Color.secondary.opacity(0.15), in: Capsule())
            }
            .padding(.horizontal, 12)
            .padding(.top, 12)
            .padding(.bottom, 6)

            Toggle(isOn: $showOnlyUnassigned) {
                Text("Unassigned only (\(unassignedCount))")
                    .font(.caption)
            }
            .toggleStyle(.switch)
            .controlSize(.mini)
            .padding(.horizontal, 12)
            .padding(.bottom, 6)

            TextField("Filter…", text: $availableFilter)
                .textFieldStyle(.roundedBorder)
                .textInputAutocapitalization(.never)
                .autocorrectionDisabled()
                .padding(.horizontal, 12)
                .padding(.bottom, 8)

            if availableEntries.isEmpty {
                Spacer()
                Text("Every model is already on this controller.")
                    .font(.callout)
                    .foregroundStyle(.secondary)
                    .multilineTextAlignment(.center)
                    .padding(.horizontal, 18)
                    .frame(maxWidth: .infinity)
                Spacer()
            } else if filteredAvailableEntries.isEmpty {
                Spacer()
                Text("No matches for '\(availableFilter)'.")
                    .font(.callout)
                    .foregroundStyle(.secondary)
                    .frame(maxWidth: .infinity)
                Spacer()
            } else {
                List {
                    ForEach(filteredAvailableEntries) { entry in
                        availableModelRow(entry)
                            .draggable(VisualizeModelDrag(name: entry.name)) {
                                modelDragPreview(entry.name)
                            }
                            .contextMenu {
                                Button {
                                    moveToPortTarget = MoveToPortTarget(modelName: entry.name)
                                } label: {
                                    Label("Assign to Port…",
                                          systemImage: "arrow.right.circle")
                                }
                            }
                    }
                }
                .listStyle(.plain)
            }
        }
        .frame(maxHeight: .infinity)
        .background(availableDropHover
                     ? Color.accentColor.opacity(0.18)
                     : Color(.secondarySystemBackground))
        .overlay(alignment: .top) {
            if availableDropHover {
                Label("Drop to remove from controller",
                      systemImage: "minus.circle.fill")
                    .font(.caption.weight(.semibold))
                    .padding(.horizontal, 10)
                    .padding(.vertical, 5)
                    .background(.regularMaterial, in: Capsule())
                    .padding(.top, 8)
            }
        }
        .contentShape(Rectangle())
        .dropDestination(for: VisualizeModelDrag.self) { payloads, _ in
            guard let drop = payloads.first else { return false }
            let ok = viewModel.document.removeModelFromController(drop.name)
            if ok { loadToken &+= 1 }
            return ok
        } isTargeted: { hovering in
            availableDropHover = hovering
        }
    }

    @ViewBuilder
    private func availableModelRow(_ entry: AvailableModelEntry) -> some View {
        HStack(alignment: .firstTextBaseline, spacing: 8) {
            Image(systemName: "rectangle.connected.to.line.below")
                .foregroundStyle(.secondary)
                .frame(width: 18)
            VStack(alignment: .leading, spacing: 2) {
                Text(entry.name)
                if !entry.currentLocation.isEmpty {
                    Text(entry.currentLocation)
                        .font(.caption2)
                        .foregroundStyle(.secondary)
                }
            }
            Spacer()
            Text("\(entry.channels)ch")
                .font(.caption.monospacedDigit())
                .foregroundStyle(.tertiary)
        }
    }

    // MARK: - Check messages

    // The errors before the warnings, so that a long list of warnings can't hide one.
    // A line without a prefix belongs to the message before it.
    private func splitCheckMessages(_ text: String) -> (errors: String, warnings: String) {
        var errors: [Substring] = []
        var warnings: [Substring] = []
        var inWarning = false
        for line in text.split(separator: "\n") {
            if line.contains("WARN:") {
                inWarning = true
            } else if line.contains("ERR:") {
                inWarning = false
            }
            if inWarning {
                warnings.append(line)
            } else {
                errors.append(line)
            }
        }
        return (errors.joined(separator: "\n"), warnings.joined(separator: "\n"))
    }

    @ViewBuilder
    private func checkMessageLabels(_ text: String) -> some View {
        let messages = splitCheckMessages(text)
        VStack(alignment: .leading, spacing: 2) {
            if !messages.errors.isEmpty {
                Label(messages.errors, systemImage: "xmark.octagon.fill")
                    .foregroundStyle(.red)
            }
            if !messages.warnings.isEmpty {
                Label(messages.warnings, systemImage: "exclamationmark.triangle.fill")
                    .foregroundStyle(.orange)
            }
        }
        .font(.caption2)
        .lineLimit(checkMessagesExpanded ? nil : 2)
        .frame(maxWidth: .infinity, alignment: .leading)
    }

    @ViewBuilder
    private func checkMessages(_ text: String) -> some View {
        Button {
            checkMessagesExpanded.toggle()
        } label: {
            if checkMessagesExpanded {
                ViewThatFits(in: .vertical) {
                    checkMessageLabels(text)
                    ScrollView { checkMessageLabels(text) }
                }
                .frame(maxHeight: 240)
            } else {
                checkMessageLabels(text)
            }
        }
        .buttonStyle(.plain)
        .accessibilityHint(checkMessagesExpanded ? "Shows fewer lines" : "Shows all messages")
    }

    // MARK: - Summary strip

    @ViewBuilder
    private var summaryStrip: some View {
        let vendor  = stringValue("vendor")
        let model   = stringValue("model")
        let variant = stringValue("variant")
        let vm      = [vendor, model].filter { !$0.isEmpty }.joined(separator: " ")
        let descriptor = variant.isEmpty
            ? vm
            : (vm.isEmpty ? variant : "\(vm) (\(variant))")
        let ip = stringValue("ip")

        let totalsLine: String? = {
            guard let totals = wiring["totals"] as? [String: Any] else { return nil }
            let m = totals["models"]   as? Int ?? 0
            let c = totals["channels"] as? Int ?? 0
            let mLabel = "\(m) model\(m == 1 ? "" : "s")"
            let cLabel = "\(c.formatted(.number)) channels"
            return "\(mLabel) · \(cLabel)"
        }()

        // Also set for a valid controller that only has warnings
        let errorMsg = wiring["errorMessage"] as? String ?? ""

        VStack(alignment: .leading, spacing: 2) {
            HStack(alignment: .firstTextBaseline, spacing: 8) {
                if !descriptor.isEmpty {
                    Text(descriptor)
                        .font(.caption.weight(.semibold))
                        .lineLimit(1)
                        .truncationMode(.middle)
                }
                Spacer(minLength: 8)
                if !ip.isEmpty {
                    Text(ip)
                        .font(.caption.monospacedDigit())
                        .foregroundStyle(.secondary)
                        .textSelection(.enabled)
                }
            }
            if let totalsLine {
                Text(totalsLine)
                    .font(.caption2.monospacedDigit())
                    .foregroundStyle(.secondary)
            }
            if !errorMsg.isEmpty {
                checkMessages(errorMsg)
            }
        }
        .padding(.horizontal, 14)
        .padding(.vertical, 6)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(Color(uiColor: .secondarySystemBackground))
    }

    // MARK: - Port sections

    @ViewBuilder
    private func portSection(_ section: PortSection) -> some View {
        Section {
            ForEach(section.modelEntries) { entry in
                modelRow(entry, showInvalidIcon: !section.valid)
                    .draggable(VisualizeModelDrag(name: entry.name)) {
                        modelDragPreview(entry.name)
                    }
                    .modifier(ModelRowDropTarget { name, before in
                        handleRowDrop(name, on: entry, section: section, before: before)
                    })
                    .contextMenu {
                        Button {
                            onTapModel(entry.name)
                        } label: {
                            Label("Go to Model on Canvas",
                                  systemImage: "scope")
                        }
                        Button {
                            if viewModel.beginCollabLayoutLock(on: entry.name, what: "controller connection") {
                                modelPropertiesTarget = ModelPropertiesTarget(
                                    modelName: entry.name,
                                    portKind: section.kind)
                            }
                        } label: {
                            Label("Edit Controller Properties…",
                                  systemImage: "slider.horizontal.3")
                        }
                        if section.kind == "pixel" {
                            Button {
                                smartRemoteTarget = SmartRemoteTarget(
                                    modelName: entry.name)
                            } label: {
                                Label("Set Smart Remote…",
                                      systemImage: "antenna.radiowaves.left.and.right.circle")
                            }
                        }
                        Button {
                            moveToPortTarget = MoveToPortTarget(modelName: entry.name)
                        } label: {
                            Label("Move to Port…",
                                  systemImage: "arrow.right.circle")
                        }
                        if let first = frontModel(for: entry, in: section) {
                            Button {
                                assign(entry.name, section: section, beforeModel: first)
                            } label: {
                                Label("Move to Front",
                                      systemImage: "arrow.up.to.line")
                            }
                        }
                        Button {
                            startChannelTarget = StartChannelTarget(modelName: entry.name)
                        } label: {
                            Label("Set Start Channel…",
                                  systemImage: "number.circle")
                        }
                        Button(role: .destructive) {
                            unassignModel(entry.name)
                        } label: {
                            Label("Remove from Controller",
                                  systemImage: "minus.circle")
                        }
                    }
            }
            if section.modelEntries.isEmpty {
                Text("Drop a model here to assign it to this port")
                    .font(.callout)
                    .foregroundStyle(.secondary)
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .contentShape(Rectangle())
                    .dropDestination(for: VisualizeModelDrag.self) { payloads, _ in
                        return handleDrop(payloads: payloads,
                                           section: section,
                                           afterModel: nil)
                    }
            }
        } header: {
            portHeader(section)
                .dropDestination(for: VisualizeModelDrag.self) { payloads, _ in
                    return handleDrop(payloads: payloads,
                                       section: section,
                                       afterModel: nil)
                }
        } footer: {
            if !section.invalidReason.isEmpty {
                Label(section.invalidReason, systemImage: "exclamationmark.triangle")
                    .font(.caption)
                    .foregroundStyle(.orange)
            }
        }
    }

    @ViewBuilder
    private func modelDragPreview(_ name: String) -> some View {
        HStack(spacing: 6) {
            Image(systemName: "rectangle.connected.to.line.below")
                .foregroundStyle(.tint)
            Text(name).font(.body)
        }
        .padding(.horizontal, 10)
        .padding(.vertical, 6)
        .background(.thinMaterial, in: Capsule())
    }

    private func handleDrop(payloads: [VisualizeModelDrag],
                             section: PortSection,
                             afterModel: String?) -> Bool {
        guard let drop = payloads.first else { return false }
        // Drop on itself or on the model immediately after it
        // (which would be the destination's "after") is a no-op.
        if drop.name == afterModel { return false }
        let ok = viewModel.document.assignModel(
            drop.name,
            toController: controllerName,
            kind: section.kind,
            port: Int32(section.port),
            afterModel: afterModel,
            smartRemote: -1)
        if ok {
            loadToken &+= 1
            return true
        }
        portEditError = "Couldn't move \(drop.name) onto \(section.displayName)."
        return false
    }

    /// A drop on a model row: the top half lands before that model,
    /// the bottom half after it (desktop's left/right-half drop). A
    /// later string of a multi-string model can't be split from its
    /// first, so only "after" applies there.
    private func handleRowDrop(_ name: String, on entry: ModelEntry,
                               section: PortSection, before: Bool) {
        if before && entry.string <= 0 {
            assign(name, section: section, beforeModel: entry.name)
        } else {
            _ = handleDrop(payloads: [VisualizeModelDrag(name: name)],
                           section: section,
                           afterModel: entry.name)
        }
    }

    private func assign(_ name: String, section: PortSection, beforeModel: String) {
        if name == beforeModel { return }
        let ok = viewModel.document.assignModel(
            name,
            toController: controllerName,
            kind: section.kind,
            port: Int32(section.port),
            beforeModel: beforeModel,
            smartRemote: -1)
        if ok {
            loadToken &+= 1
        } else {
            portEditError = "Couldn't move \(name) onto \(section.displayName)."
        }
    }

    /// The model at the head of `entry`'s chain — the first on its port
    /// sharing its smart remote — or nil when `entry` is already there.
    private func frontModel(for entry: ModelEntry, in section: PortSection) -> String? {
        guard let first = section.modelEntries.first(where: { $0.smartRemote == entry.smartRemote }),
              first.name != entry.name else { return nil }
        return first.name
    }

    private func unassignModel(_ name: String) {
        if viewModel.document.removeModelFromController(name) {
            loadToken &+= 1
        } else {
            portEditError = "Couldn't remove \(name) from the controller."
        }
    }

    @ViewBuilder
    private var exportMenu: some View {
        Menu {
            if let csv = viewModel.document.exportWiringCSV(forController: controllerName) {
                ShareLink(item: csv,
                          preview: SharePreview("\(controllerName) wiring.csv")) {
                    Label("Export as CSV", systemImage: "tablecells")
                }
            }
            if let json = viewModel.document.exportWiringJSON(forController: controllerName) {
                ShareLink(item: json,
                          preview: SharePreview("\(controllerName) wiring.json")) {
                    Label("Export as JSON",
                          systemImage: "curlybraces.square")
                }
            }
        } label: {
            Image(systemName: "square.and.arrow.up")
        }
    }

    @ViewBuilder
    private func portHeader(_ section: PortSection) -> some View {
        let isEditable = section.kind == "pixel" || section.kind == "serial"
        if isEditable {
            Menu {
                Button {
                    openProtocolPicker(section: section)
                } label: {
                    Label("Set Protocol…",
                          systemImage: "antenna.radiowaves.left.and.right")
                }
                // Desktop's port menu (ControllerModelDialog.cpp:653-668).
                // The smart-remote entries only apply to pixel ports on
                // a controller whose caps advertise remotes.
                if section.kind == "pixel", smartRemoteSupported {
                    Divider()
                    if smartRemoteTypes.count > 1 {
                        Button {
                            srTypeTarget = PortActionTarget(kind: section.kind,
                                                             port: section.port,
                                                             displayName: section.displayName)
                        } label: {
                            Label(smartRemoteTypeLabel, systemImage: "dot.radiowaves.right")
                        }
                    }
                    Button {
                        srIdTarget = PortActionTarget(kind: section.kind,
                                                       port: section.port,
                                                       displayName: section.displayName)
                    } label: {
                        Label("Set Smart Remote ID and Increment…",
                              systemImage: "number")
                    }
                    Button(role: .destructive) {
                        _ = viewModel.document.removeSmartRemote(onController: controllerName,
                                                                  port: Int32(section.port))
                        reload()
                    } label: {
                        Label("Remove Smart Remote", systemImage: "minus.circle")
                    }
                }
                Divider()
                Button(role: .destructive) {
                    removeAllTarget = PortActionTarget(kind: section.kind,
                                                        port: section.port,
                                                        displayName: section.displayName)
                } label: {
                    Label("Remove All Models From Port", systemImage: "trash")
                }
                Button {
                    moveAllTarget = PortActionTarget(kind: section.kind,
                                                      port: section.port,
                                                      displayName: section.displayName)
                } label: {
                    Label("Move All Models To Port…", systemImage: "arrow.right.square")
                }
            } label: {
                portHeaderRow(section, asMenu: true)
            }
        } else {
            portHeaderRow(section, asMenu: false)
        }
    }

    @ViewBuilder
    private func portHeaderRow(_ section: PortSection, asMenu: Bool) -> some View {
        HStack(alignment: .firstTextBaseline) {
            Text(section.displayName)
                .font(.headline)
            if !section.proto.isEmpty {
                Text(section.proto)
                    .font(.caption.weight(.semibold))
                    .padding(.horizontal, 6)
                    .padding(.vertical, 2)
                    .background(Color.accentColor.opacity(0.15),
                                in: Capsule())
                    .foregroundStyle(Color.accentColor)
            }
            if asMenu {
                Image(systemName: "ellipsis.circle")
                    .font(.caption)
                    .foregroundStyle(.secondary)
            }
            Spacer()
            if section.channels > 0 {
                Text("ch \(section.startChannel)–\(section.endChannel) · \(section.channels)ch")
                    .font(.caption.monospacedDigit())
                    .foregroundStyle(.secondary)
            }
        }
        .textCase(nil)
    }

    private func openProtocolPicker(section: PortSection) {
        let options = viewModel.document.availableProtocols(forController: controllerName,
                                                             kind: section.kind)
        guard !options.isEmpty else {
            portEditError = "No protocols are available for this port."
            return
        }
        protocolPickerTarget = PortProtocolTarget(
            kind: section.kind,
            port: section.port,
            displayName: section.displayName,
            currentProtocol: section.proto,
            options: options)
    }

    @ViewBuilder
    private func modelRow(_ entry: ModelEntry, showInvalidIcon: Bool) -> some View {
        Button {
            onTapModel(entry.name)
        } label: {
            HStack(alignment: .firstTextBaseline, spacing: 8) {
                if !entry.valid {
                    Image(systemName: "exclamationmark.triangle.fill")
                        .foregroundStyle(.orange)
                } else if entry.smartRemoteLetter.isEmpty == false {
                    Text(entry.smartRemoteLetter)
                        .font(.caption.weight(.bold).monospaced())
                        .frame(width: 18, height: 18)
                        .background(Color.accentColor.opacity(0.2),
                                    in: Circle())
                        .foregroundStyle(Color.accentColor)
                } else {
                    Image(systemName: "circle.fill")
                        .font(.system(size: 6))
                        .foregroundStyle(.secondary)
                        .frame(width: 18)
                }
                VStack(alignment: .leading, spacing: 2) {
                    HStack {
                        Text(entry.name)
                            .font(.body)
                        if entry.string > 0 {
                            Text("string \(entry.string + 1)")
                                .font(.caption2)
                                .foregroundStyle(.secondary)
                        }
                    }
                    if !entry.invalidReason.isEmpty {
                        Text(entry.invalidReason)
                            .font(.caption2)
                            .foregroundStyle(.orange)
                    }
                }
                Spacer()
                VStack(alignment: .trailing, spacing: 2) {
                    Text("\(entry.startChannel)–\(entry.endChannel)")
                        .font(.caption.monospacedDigit())
                        .foregroundStyle(.secondary)
                    Text("\(entry.channels)ch")
                        .font(.caption2.monospacedDigit())
                        .foregroundStyle(.tertiary)
                }
            }
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
    }

    // MARK: - Data shaping

    private struct PortSection: Identifiable {
        let id = UUID()
        let kind: String
        let port: Int
        let displayName: String
        let proto: String
        let valid: Bool
        let invalidReason: String
        let startChannel: Int
        let endChannel: Int
        let channels: Int
        let modelEntries: [ModelEntry]
    }

    private struct ModelPropertiesTarget: Identifiable {
        let id = UUID()
        let modelName: String
        let portKind: String
    }

    private struct SmartRemoteTarget: Identifiable {
        let id = UUID()
        let modelName: String
    }

    private struct MoveToPortTarget: Identifiable {
        let id = UUID()
        let modelName: String
    }

    private struct StartChannelTarget: Identifiable {
        let id = UUID()
        let modelName: String
    }

    private struct AvailableModelEntry: Identifiable {
        let id = UUID()
        let name: String
        let channels: Int
        let currentLocation: String  // e.g. "On FalconF16, Pixel 3" or ""
        let isUnassigned: Bool
    }

    private struct PortProtocolTarget: Identifiable {
        let id = UUID()
        let kind: String   // "pixel" / "serial"
        let port: Int
        let displayName: String
        let currentProtocol: String
        let options: [String]
    }

    private struct ModelEntry: Identifiable {
        let id = UUID()
        let name: String
        let string: Int
        let startChannel: Int
        let endChannel: Int
        let channels: Int
        let smartRemote: Int
        let smartRemoteLetter: String
        let valid: Bool
        let invalidReason: String
    }

    private var portSections: [PortSection] {
        guard let ports = wiring["ports"] as? [[String: Any]] else { return [] }
        return ports.map { p in
            let kind  = p["kind"]  as? String ?? ""
            let port  = p["port"]  as? Int ?? 0
            let name  = p["name"]  as? String ?? ""
            let proto = p["protocol"] as? String ?? ""
            let valid = p["valid"] as? Bool ?? true
            let reason = p["invalidReason"] as? String ?? ""
            let sc = p["startChannel"] as? Int ?? 0
            let ec = p["endChannel"]   as? Int ?? 0
            let ch = p["channels"]     as? Int ?? 0
            let modelDicts = p["models"] as? [[String: Any]] ?? []
            return PortSection(
                kind: kind, port: port, displayName: name,
                proto: proto, valid: valid, invalidReason: reason,
                startChannel: sc, endChannel: ec, channels: ch,
                modelEntries: modelDicts.map(makeEntry))
        }
    }

    private var noConnectionEntries: [ModelEntry] {
        guard let arr = wiring["noConnection"] as? [[String: Any]] else { return [] }
        return arr.map(makeEntry)
    }

    private var availableEntries: [AvailableModelEntry] {
        guard let arr = wiring["availableModels"] as? [[String: Any]] else { return [] }
        return arr.compactMap { d in
            let name = d["name"] as? String ?? ""
            if name.isEmpty { return nil }
            let ch = d["channels"] as? Int ?? 0
            let curCtrl = d["controllerName"] as? String ?? ""
            let curPort = d["controllerPort"] as? Int ?? 0
            let isUnassigned = curCtrl.isEmpty || curCtrl == "No Controller"
            var loc = ""
            if !isUnassigned {
                loc = curPort > 0
                    ? "Currently on \(curCtrl), port \(curPort)"
                    : "Assigned to \(curCtrl)"
            }
            return AvailableModelEntry(name: name, channels: ch,
                                        currentLocation: loc,
                                        isUnassigned: isUnassigned)
        }
        .sorted { $0.name.localizedCaseInsensitiveCompare($1.name) == .orderedAscending }
    }

    private var filteredAvailableEntries: [AvailableModelEntry] {
        let needle = availableFilter.trimmingCharacters(in: .whitespaces)
        return availableEntries.filter { entry in
            if showOnlyUnassigned && !entry.isUnassigned { return false }
            if !needle.isEmpty,
               !entry.name.localizedCaseInsensitiveContains(needle) { return false }
            return true
        }
    }

    private var unassignedCount: Int {
        availableEntries.reduce(0) { $0 + ($1.isUnassigned ? 1 : 0) }
    }

    private func makeEntry(_ d: [String: Any]) -> ModelEntry {
        ModelEntry(
            name: d["name"] as? String ?? "",
            string: d["string"] as? Int ?? 0,
            startChannel: d["startChannel"] as? Int ?? 0,
            endChannel: d["endChannel"] as? Int ?? 0,
            channels: d["channels"] as? Int ?? 0,
            smartRemote: d["smartRemote"] as? Int ?? 0,
            smartRemoteLetter: d["smartRemoteLetter"] as? String ?? "",
            valid: d["valid"] as? Bool ?? true,
            invalidReason: d["invalidReason"] as? String ?? "")
    }

    private func stringValue(_ key: String) -> String {
        wiring[key] as? String ?? ""
    }
}


/// Port-level bulk actions from the visualizer's port menu. Bundled in
/// one modifier so the view's chain doesn't grow four links.
private struct PortBulkActionsModifier: ViewModifier {
    @Binding var srTypeTarget: ControllerVisualizeView.PortActionTarget?
    @Binding var srIdTarget: ControllerVisualizeView.PortActionTarget?
    @Binding var removeAllTarget: ControllerVisualizeView.PortActionTarget?
    @Binding var moveAllTarget: ControllerVisualizeView.PortActionTarget?
    @Binding var moveAllDestination: String
    let smartRemoteTypes: [String]
    let smartRemoteMax: Int
    let smartRemoteUsesNumbers: Bool
    let onSetType: (ControllerVisualizeView.PortActionTarget, String) -> Void
    let onSetId: (ControllerVisualizeView.PortActionTarget, Int) -> Void
    let onRemoveAll: (ControllerVisualizeView.PortActionTarget) -> Void
    let onMoveAll: (ControllerVisualizeView.PortActionTarget, Int) -> Void

    func body(content: Content) -> some View {
        content
            .confirmationDialog(
                "Smart Remote Type",
                isPresented: Binding(get: { srTypeTarget != nil },
                                      set: { if !$0 { srTypeTarget = nil } }),
                titleVisibility: .visible,
                presenting: srTypeTarget
            ) { target in
                ForEach(smartRemoteTypes, id: \.self) { type in
                    Button(type) { onSetType(target, type) }
                }
                Button("Cancel", role: .cancel) {}
            } message: { target in
                Text(target.displayName)
            }
            // Desktop offers the id as a list rather than free entry, so
            // an out-of-range remote can't be typed in.
            .confirmationDialog(
                "Start Smart Remote At",
                isPresented: Binding(get: { srIdTarget != nil },
                                      set: { if !$0 { srIdTarget = nil } }),
                titleVisibility: .visible,
                presenting: srIdTarget
            ) { target in
                ForEach(0..<max(smartRemoteMax, 0), id: \.self) { i in
                    Button(remoteLabel(i)) { onSetId(target, i) }
                }
                Button("Cancel", role: .cancel) {}
            } message: { target in
                Text("\(target.displayName) — each model takes the next remote in turn.")
            }
            .alert("Remove All Models From Port?",
                   isPresented: Binding(get: { removeAllTarget != nil },
                                         set: { if !$0 { removeAllTarget = nil } }),
                   presenting: removeAllTarget) { target in
                Button("Remove", role: .destructive) { onRemoveAll(target) }
                Button("Cancel", role: .cancel) {}
            } message: { target in
                Text("Models on \(target.displayName) are unassigned from this controller. They are not deleted.")
            }
            .alert("Move All Models",
                   isPresented: Binding(get: { moveAllTarget != nil },
                                         set: { if !$0 { moveAllTarget = nil } }),
                   presenting: moveAllTarget) { target in
                TextField("Destination port", text: $moveAllDestination)
                    .keyboardType(.numberPad)
                Button("Move") {
                    if let dest = Int(moveAllDestination.trimmingCharacters(in: .whitespaces)),
                       dest > 0, dest != target.port {
                        onMoveAll(target, dest)
                    }
                    moveAllDestination = ""
                }
                Button("Cancel", role: .cancel) { moveAllDestination = "" }
            } message: { target in
                Text("Move every model on \(target.displayName) to another port on this controller.")
            }
    }

    /// HinksPix numbers its remotes from 0; everyone else letters them
    /// from A. Which one is a caps fact, so it comes from the bridge
    /// rather than being inferred here.
    private func remoteLabel(_ index: Int) -> String {
        smartRemoteUsesNumbers ? String(index) : String(UnicodeScalar(UInt8(65 + index)))
    }
}

/// Drop target for a model row in a port section. The top half of the
/// row means "before this model", the bottom half "after it", and a
/// line on that edge shows which while a drag hovers.
private struct ModelRowDropTarget: ViewModifier {
    let onDrop: @MainActor (_ modelName: String, _ before: Bool) -> Void
    @State private var height: CGFloat = 0
    @State private var hoverEdge: VerticalEdge? = nil

    func body(content: Content) -> some View {
        content
            .onGeometryChange(for: CGFloat.self) { $0.size.height } action: { height = $0 }
            .overlay(alignment: hoverEdge == .top ? .top : .bottom) {
                if let hoverEdge {
                    Rectangle()
                        .fill(Color.accentColor)
                        .frame(height: 3)
                        .offset(y: hoverEdge == .top ? -4 : 4)
                        .allowsHitTesting(false)
                }
            }
            .onDrop(of: [UTType.plainText],
                    delegate: Delegate(height: height, hoverEdge: $hoverEdge, onDrop: onDrop))
    }

    private struct Delegate: DropDelegate {
        let height: CGFloat
        @Binding var hoverEdge: VerticalEdge?
        let onDrop: @MainActor (String, Bool) -> Void

        private func side(of info: DropInfo) -> VerticalEdge {
            info.location.y < height / 2 ? .top : .bottom
        }
        func dropEntered(info: DropInfo) { hoverEdge = side(of: info) }
        func dropUpdated(info: DropInfo) -> DropProposal? {
            hoverEdge = side(of: info)
            return DropProposal(operation: .move)
        }
        func dropExited(info: DropInfo) { hoverEdge = nil }
        func performDrop(info: DropInfo) -> Bool {
            let before = side(of: info) == .top
            hoverEdge = nil
            guard let provider = info.itemProviders(for: [UTType.plainText]).first else { return false }
            let onDrop = self.onDrop
            _ = provider.loadTransferable(type: VisualizeModelDrag.self) { result in
                guard case .success(let drop) = result else { return }
                let name = drop.name
                Task { @MainActor in onDrop(name, before) }
            }
            return true
        }
    }
}
