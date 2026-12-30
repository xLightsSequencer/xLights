/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

import SwiftUI

/// The automation API (XLAutomationServer): settings, who may edit, and
/// the approval prompt. It listens only while the app is in the foreground.
@Observable @MainActor
final class AutomationState {
    /// 0 off, 1 port A (49913), 2 port B (49914).
    static let portKey = "AutomationPort"
    /// 0 Auto (other computers and web pages), 1 Always, 2 Never.
    static let approvalKey = "AutomationEditApproval"
    /// Listen on the network, not just 127.0.0.1.
    static let networkKey = "AutomationAllowNetwork"

    @ObservationIgnored var server: XLAutomationServer?
    /// The selected effects' ids, taken just before each request runs, so
    /// the selection can follow them after an edit moves them.
    @ObservationIgnored var selectionUids: [UInt64] = []
    @ObservationIgnored var primaryUid: UInt64 = 0

    /// How many undo / redo steps in a row on the sequencer's undo stack are the
    /// automation's own, and the undo-history serial right after the last of them.
    /// Anything the user does moves the serial, which drops both to nothing.
    @ObservationIgnored var undoCount = 0
    @ObservationIgnored var redoCount = 0
    @ObservationIgnored var undoSerial = -1

    /// When the alert last came up; a tap in its first moments is ignored (a
    /// queued prompt appears where the last one was answered).
    @ObservationIgnored var promptShownAt = Date.distantPast
    static let promptGuardSeconds = 0.5

    var listening = false
    var statusText = "Off"
    var activeClients: [String] = []
    /// Clients with a session or steps on the open sequence ("Claude is editing").
    var agents: [XLAutomationAgent] = []
    /// The agent bar's rows: one per client, however many sessions it used.
    var agentClients: [XLAutomationAgentClient] = []
    /// Why the last Undo from the agent bar did not (fully) happen.
    var agentNotice: String?
    /// The request on screen, waiting for the user.
    var prompt: XLAutomationRequest?
    /// Shown non-modally until dismissed (a request expired, sessions ended).
    var notice: String?

    static var port: Int { UserDefaults.standard.integer(forKey: portKey) }
    static var approval: Int { UserDefaults.standard.integer(forKey: approvalKey) }
    static var allowNetwork: Bool {
        // Off by default, as on the desktop: once the port listens on the
        // network, anything there can read the show without asking.
        UserDefaults.standard.object(forKey: networkKey) as? Bool ?? false
    }
}

extension XLAutomationRequest: @retroactive Identifiable {
    public var id: String { requestId }
}

extension SequencerViewModel {
    private func ensureAutomationServer() -> XLAutomationServer {
        if let s = automation.server { return s }
        let s = XLAutomationServer(document: document)
        s.eventHandler = { [weak self] event, payload in
            MainActor.assumeIsolated {
                self?.handleAutomationEvent(event, payload: payload)
            }
        }
        s.agentsChangedHandler = { [weak self] in
            MainActor.assumeIsolated {
                self?.refreshAutomationAgents()
            }
        }
        s.undoRedoHandler = { [weak self] redo in
            MainActor.assumeIsolated {
                guard let self else { return false }
                // The undo stack is shared with the user's own edits (many exist only
                // there), so only replay steps the automation made itself.
                let a = self.automation
                guard a.undoSerial == self.undoActivity.serial else { return false }
                if redo {
                    guard a.redoCount > 0, self.undoManager.canRedo else { return false }
                    self.undoManager.redo()
                    a.redoCount -= 1
                    a.undoCount += 1
                } else {
                    guard a.undoCount > 0, self.undoManager.canUndo else { return false }
                    self.undoManager.undo()
                    a.undoCount -= 1
                    a.redoCount += 1
                }
                a.undoSerial = self.undoActivity.serial
                return true
            }
        }
        s.willHandleHandler = { [weak self] in
            MainActor.assumeIsolated {
                self?.noteAutomationSelection()
            }
        }
        s.saveHandler = { [weak self] path, writeFseq in
            MainActor.assumeIsolated {
                guard let self else { return "The sequence is not available." }
                return self.automationSave(path: path, writeFseq: writeFseq)
            }
        }
        s.renderHandler = { [weak self] in
            MainActor.assumeIsolated {
                guard let self, self.isSequenceLoaded else { return "No sequence is open." }
                self.startBackgroundRender()
                return nil
            }
        }
        s.lightsHandler = { [weak self] on in
            MainActor.assumeIsolated {
                guard let self else { return "Output is not available." }
                if self.isOutputting == on { return nil }
                return self.toggleOutput()
            }
        }
        s.busyHandler = { [weak self] in
            MainActor.assumeIsolated {
                guard let self else { return nil }
                if self.openInFlight { return "a sequence is opening or closing" }
                // Both rebuild the models off the main thread; commands that
                // need no sequence (layout pictures, model info) would walk them mid-rebuild.
                if self.loadInFlight { return "the show folder is loading" }
                if self.isExtractingPackage { return "a packaged sequence is opening" }
                return nil
            }
        }
        automation.server = s
        return s
    }

    /// saveSequence from automation: the checks the Save button makes, with
    /// the reason when it can't save rather than a sheet nobody is watching.
    private func automationSave(path: String?, writeFseq: Bool) -> String? {
        guard isSequenceLoaded else { return "No sequence is open." }
        if let path {
            if !writeFseq { noteFseqOutdated(forXsq: path) }
            return saveSequenceAs(path: path) ? nil : "The sequence was not saved (see the log)."
        }
        if isReadOnly { return "This sequence is read-only; save it under a new name (seq)." }
        if collab.blocksPlainSave { return "The collaboration session host saves this sequence; save a copy under a new name (seq)." }
        if document.changedSequenceFileName() != nil {
            return "The sequence file was changed by another app; save from the iPad to choose what to keep."
        }
        if !writeFseq { noteFseqOutdated(forXsq: document.currentSequencePath()) }
        return saveSequence(writeFseq: writeFseq) ? nil : "The sequence was not saved (see the log)."
    }

    /// The `.xsq` about to be saved says that this fseq is out of date.
    private func noteFseqOutdated(forXsq path: String) {
        guard let fseqPath = FolderConfig.fseqPath(forXsq: path) else { return }
        document.setOutdatedFseq(atPath: fseqPath)
    }

    /// The settings changed, or the app came to the foreground.
    func automationPreferencesChanged() {
        let port = AutomationState.port
        guard port == 1 || port == 2 else {
            automation.server?.stop()
            refreshAutomationState()
            return
        }
        let s = ensureAutomationServer()
        s.approvalMode = AutomationState.approval
        s.collabClient = collab.role == .client
        s.start(onPort: port, allowNetwork: AutomationState.allowNetwork)
        refreshAutomationState()
    }

    /// Going to the background: iOS suspends the app and its sockets.
    func automationSuspend() {
        automation.server?.stop()
        refreshAutomationState()
    }

    func endAutomationSessions() {
        automation.server?.endAllSessions()
        refreshAutomationState()
    }

    func automationSequenceClosed() {
        automation.server?.sequenceClosed()
        refreshAutomationAgents()
    }

    func refreshAutomationAgents() {
        let list = isSequenceLoaded ? (automation.server?.agents() ?? []) : []
        automation.agents = list
        automation.agentClients = isSequenceLoaded ? (automation.server?.agentClients() ?? []) : []
        if automation.agentClients.isEmpty { automation.agentNotice = nil }
    }

    func undoAgentSteps(_ agent: XLAutomationAgentClient, count: Int) {
        guard let s = automation.server else { return }
        var message: NSString?
        let ok = s.undoAgentClientSteps(client: agent.client, count: count, message: &message)
        if let m = message as String?, !m.isEmpty {
            automation.agentNotice = m
        } else {
            automation.agentNotice = ok ? nil : "Nothing was undone."
        }
        refreshAutomationAgents()
    }

    func stopAgent(_ agent: XLAutomationAgentClient) {
        automation.server?.stopAgentClient(agent.client)
        refreshAutomationAgents()
    }

    func closeAgent(_ agent: XLAutomationAgentClient) {
        automation.server?.closeAgentClient(agent.client)
        refreshAutomationAgents()
    }

    /// The collaboration overlay plus each automation agent's focus rows
    /// (tinted, with its name) and time span (a band), so it reads like a
    /// collaborator without a session.
    var displayOverlay: CollabOverlay {
        let agents = automation.agents
        if agents.isEmpty { return collab.overlay }
        var o = collab.overlay
        for ag in agents {
            if ag.focusRows.isEmpty && ag.focusStartMS < 0 { continue }
            let names = Set(ag.focusRows)
            for row in rows where row.timing == nil && row.layerIndex == 0 && names.contains(row.displayName) {
                if o.assigned[row.id] != nil { continue }
                o.assigned[row.id] = CollabOverlay.Assigned(color: ag.colorRGB, name: ag.client, mine: false,
                                                            text: "\(ag.client) is working here", canRelease: false)
            }
            if ag.focusStartMS >= 0, ag.focusEndMS >= ag.focusStartMS {
                o.bands.append(CollabOverlay.Band(startMS: ag.focusStartMS, endMS: ag.focusEndMS,
                                                  color: ag.colorRGB, name: ag.client))
            }
        }
        return o
    }

    func answerAutomationPrompt(allow: Bool) {
        guard let s = automation.server, let req = automation.prompt else { return }
        automation.prompt = nil
        if Date().timeIntervalSince(automation.promptShownAt) < AutomationState.promptGuardSeconds {
            // Probably a double-tap meant for the previous prompt: put this one
            // back unanswered.
            Task { @MainActor [weak self] in
                try? await Task.sleep(for: .milliseconds(600))
                guard let self, self.automation.prompt == nil, s.isRequestPending(req.requestId) else { return }
                self.automation.promptShownAt = Date()
                self.automation.prompt = req
                self.watchAutomationPrompt()
            }
            return
        }
        if !s.answerRequest(req.requestId, allow: allow) {
            automation.notice = "That automation request had already ended; nothing was allowed."
        }
        showNextAutomationPromptSoon()
    }

    private func refreshAutomationState() {
        let s = automation.server
        automation.listening = s?.listening ?? false
        automation.statusText = s?.statusText ?? "Off"
        automation.activeClients = s?.activeClients() ?? []
    }

    /// Presenting the next alert from inside the dismissing alert's own action
    /// can lose it; wait until the first is gone.
    private func showNextAutomationPromptSoon() {
        Task { @MainActor [weak self] in
            try? await Task.sleep(for: .milliseconds(600))
            self?.showNextAutomationPrompt()
        }
    }

    private func showNextAutomationPrompt() {
        guard automation.prompt == nil, let s = automation.server else { return }
        automation.prompt = s.nextPendingRequest()
        if automation.prompt != nil {
            automation.promptShownAt = Date()
            watchAutomationPrompt()
        }
    }

    /// Requests expire on their own; withdraw the prompt when its request
    /// stops waiting, so an answer that no longer counts isn't offered.
    private func watchAutomationPrompt() {
        Task { @MainActor [weak self] in
            while let self, let req = self.automation.prompt {
                try? await Task.sleep(for: .seconds(5))
                guard self.automation.prompt?.requestId == req.requestId else { return }
                if self.automation.server?.isRequestPending(req.requestId) != true {
                    self.automation.prompt = nil
                    self.automation.notice = "An automation edit request expired before it was answered."
                    self.showNextAutomationPromptSoon()
                    return
                }
            }
        }
    }

    private func noteAutomationSelection() {
        guard isSequenceLoaded else {
            automation.selectionUids = []
            automation.primaryUid = 0
            return
        }
        automation.selectionUids = selectedEffects.map { document.effectUid(forRow: Int32($0.rowIndex), at: Int32($0.effectIndex)) }
        automation.primaryUid = selectedEffect.map { document.effectUid(forRow: Int32($0.rowIndex), at: Int32($0.effectIndex)) } ?? 0
    }

    /// An automation edit can move the selected effects to other indices or
    /// remove them; follow them by id instead of dropping the selection.
    private func restoreAutomationSelection() {
        let uids = automation.selectionUids
        let primary = automation.primaryUid
        automation.selectionUids = []
        automation.primaryUid = 0
        guard selectedEffect != nil || !selectedEffects.isEmpty else { return }
        func current(_ uid: UInt64) -> EffectSelection? {
            guard uid != 0, let loc = document.location(ofEffectUid: uid), loc.count == 2 else { return nil }
            let r = loc[0].intValue, i = loc[1].intValue
            guard r >= 0, r < rows.count, i >= 0, i < rows[r].effects.count else { return nil }
            let e = rows[r].effects[i]
            return EffectSelection(rowIndex: r, effectIndex: i, name: e.name, startTimeMS: e.startTimeMS, endTimeMS: e.endTimeMS)
        }
        let found = Set(uids.compactMap(current))
        if found.isEmpty {
            clearSelection()
            return
        }
        // Same quiet update as a collaborator's edit: no inspector or scrub change.
        if found != selectedEffects || selectedEffect.map({ !found.contains($0) }) == true {
            if found.count == 1, let only = found.first {
                if selectedEffect?.name != only.name { selectedEffectMetadata = loadEffectMetadata(only.name) }
                selectedEffect = only
                selectedEffects = found
            } else {
                setMultiSelection(found, preferredAnchor: current(primary))
            }
        }
        if let sel = selectedEffect {
            var merged: [String: String] = [:]
            for (k, v) in document.effectSettings(forRow: Int32(sel.rowIndex), at: Int32(sel.effectIndex)) { merged[k] = v }
            for (k, v) in document.effectPalette(forRow: Int32(sel.rowIndex), at: Int32(sel.effectIndex)) { merged[k] = v }
            if merged != selectedEffectSettings { selectedEffectSettings = merged }
        }
    }

    private func handleAutomationEvent(_ event: XLAutomationEvent, payload: Any?) {
        switch event {
        case .prompt:
            showNextAutomationPrompt()
        case .editApplied:
            guard let edit = payload as? XLAutomationEdit, isSequenceLoaded else { return }
            reloadRows()
            reloadTagPositions()
            reloadSongStructure(ifChanged: true)
            restoreAutomationSelection()
            // A command that failed and was rolled back leaves no step: only
            // what is shown is refreshed. One whose rollback failed leaves its
            // step on the core stack, so it gets its Foundation step too.
            if edit.stepKept {
                isDirty = true
                let serialBefore = undoActivity.serial
                registerCoreUndo(edit.label.isEmpty ? "Automation Edit" : edit.label) {
                    $0.reloadTagPositions()
                    $0.reloadSongStructure(ifChanged: true)
                }
                let chained = automation.undoSerial == serialBefore && automation.undoCount > 0
                automation.undoCount = chained ? automation.undoCount + 1 : 1
                automation.redoCount = 0
                automation.undoSerial = undoActivity.serial
            }
            trackRenderCompletion()
            inspectorRevision &+= 1
        case .sessionsChanged:
            refreshAutomationState()
            if let req = automation.prompt, automation.server?.isRequestPending(req.requestId) != true {
                automation.prompt = nil
                showNextAutomationPromptSoon()
            }
        case .stateChanged:
            refreshAutomationState()
        case .layoutApplied:
            // Records were rebuilt: the layout selection follows renames and
            // drops what was removed.
            if let c = payload as? XLAutomationLayoutChange, !c.removed.isEmpty || !c.renamed.isEmpty {
                var renames: [String: String] = [:]
                for pair in c.renamed where pair.count == 2 { renames[pair[0]] = pair[1] }
                let removed = Set(c.removed)
                let fix: (String) -> String? = { removed.contains($0) ? nil : (renames[$0] ?? $0) }
                layoutEditorSelection = Set(layoutEditorSelection.compactMap(fix))
                if let one = layoutEditorSelectedModel { layoutEditorSelectedModel = fix(one) }
            }
            afterIncomingShowChanges()
            NotificationCenter.default.post(name: .layoutEditorModelMoved, object: "LayoutEditor", userInfo: [:])
        @unknown default:
            break
        }
    }
}

/// The approval prompt, shown over the whole app.
struct AutomationPromptModifier: ViewModifier {
    @Bindable var viewModel: SequencerViewModel

    func body(content: Content) -> some View {
        content
            .alert(item: $viewModel.automation.prompt) { req in
                Alert(title: Text("Automation Edit Request"),
                      message: Text(Self.message(for: req, sequence: viewModel.sequenceName ?? "")),
                      primaryButton: .cancel(Text("Deny")) { viewModel.answerAutomationPrompt(allow: false) },
                      secondaryButton: .default(Text("Allow")) { viewModel.answerAutomationPrompt(allow: true) })
            }
            .overlay(alignment: .top) {
                if let notice = viewModel.automation.notice {
                    HStack(spacing: 8) {
                        Image(systemName: "network.badge.shield.half.filled")
                        Text(notice).font(.callout)
                        Button {
                            viewModel.automation.notice = nil
                        } label: {
                            Image(systemName: "xmark.circle.fill")
                        }
                        .buttonStyle(.plain)
                        .accessibilityLabel("Dismiss")
                    }
                    .padding(.horizontal, 12)
                    .padding(.vertical, 8)
                    .background(.regularMaterial, in: Capsule())
                    .padding(.top, 8)
                }
            }
    }

    static func message(for req: XLAutomationRequest, sequence: String) -> String {
        var msg: String
        if req.forLayoutOnly {
            msg = "\(req.client) wants to change the layout (models, groups and view objects)."
        } else {
            msg = "\(req.client) wants to edit \"\(sequence.isEmpty ? "the open sequence" : sequence)\""
                + (req.layout ? " and the layout (models, groups and view objects)." : ".")
        }
        if !req.callerDescription.isEmpty {
            msg += "\n\nRequest from: \(req.callerDescription)."
        }
        if !req.purpose.isEmpty {
            msg += "\n\n\"\(req.purpose)\""
        }
        if !req.forLayoutOnly {
            msg += req.rows.isEmpty ? "\n\nIt may change any row." : "\n\nOnly these rows: \(req.rows.joined(separator: ", "))."
        }
        msg += "\n\nEach change appears as it is made and can be undone"
            + (req.layout ? " (layout changes with the layout editor's Undo)" : "")
            + ". You can stop it in Settings > Automation."
        return msg
    }
}


/// "Claude is editing": one row per automation client with a session or steps
/// on the open sequence, however many sessions it used. Scrolls past a few rows
/// so the grid keeps its room.
struct AutomationAgentBar: View {
    @Bindable var viewModel: SequencerViewModel

    var body: some View {
        let agents = viewModel.automation.agentClients
        if viewModel.isSequenceLoaded && !agents.isEmpty {
            VStack(spacing: 0) {
                if agents.count <= Self.maxVisibleRows {
                    rows(agents)
                } else {
                    ScrollView(.vertical) { rows(agents) }
                        .frame(height: CGFloat(Self.maxVisibleRows) * Self.rowHeight)
                }
                if let notice = viewModel.automation.agentNotice {
                    HStack(spacing: 8) {
                        Image(systemName: "exclamationmark.triangle")
                        Text(notice).font(.caption).lineLimit(3)
                        Spacer()
                        Button {
                            viewModel.automation.agentNotice = nil
                        } label: {
                            Image(systemName: "xmark")
                        }
                        .buttonStyle(.plain)
                        .accessibilityLabel("Dismiss")
                    }
                    .padding(.horizontal, 12)
                    .padding(.vertical, 4)
                    .background(Color.orange.opacity(0.18))
                }
            }
            .background(.regularMaterial)
        }
    }

    private static let maxVisibleRows = 3
    private static let rowHeight: CGFloat = 34

    private func rows(_ agents: [XLAutomationAgentClient]) -> some View {
        VStack(spacing: 0) {
            ForEach(agents, id: \.client) { agent in
                row(agent)
            }
        }
    }

    private func row(_ agent: XLAutomationAgentClient) -> some View {
        let live = agent.live
        let undoable = agent.steps.filter { !$0.undone }.count
        let text = agent.message
        return HStack(spacing: 8) {
            Circle()
                .fill(CollabOverlay.color(agent.colorRGB))
                .frame(width: 10, height: 10)
                .opacity(live ? 1 : 0.4)
            Text(live ? "\(agent.client) is editing" : "\(agent.client) finished")
                .font(.caption.weight(.semibold))
            if !text.isEmpty {
                Text(text).font(.caption).foregroundStyle(.secondary).lineLimit(1)
            }
            Spacer()
            if !agent.steps.isEmpty {
                Menu {
                    ForEach(Array(agent.steps.enumerated().reversed()), id: \.offset) { _, step in
                        Text(step.undone ? "\(step.label) (undone)" : step.label)
                    }
                } label: {
                    Text("\(undoable) step\(undoable == 1 ? "" : "s")").font(.caption)
                }
            }
            if live {
                Button("Stop") { viewModel.stopAgent(agent) }
            } else {
                Button("Close") { viewModel.closeAgent(agent) }
                    .help("Remove \(agent.client) from the list. Its changes stay; Undo can still take them back.")
            }
            Button("Undo Last") { viewModel.undoAgentSteps(agent, count: 1) }
                .disabled(undoable == 0)
            Button("Undo All") { viewModel.undoAgentSteps(agent, count: 0) }
                .disabled(undoable == 0)
        }
        .buttonStyle(.bordered)
        .controlSize(.small)
        .padding(.horizontal, 12)
        .padding(.vertical, 4)
    }
}
