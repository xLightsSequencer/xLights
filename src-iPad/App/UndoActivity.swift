import Foundation
import Observation

/// Owns the sequencer's `UndoManager` and counts every change to its
/// history: a new undo group opening (something registered an undo
/// outside an already open group), an undo, or a redo. Code that wants
/// to fold a later edit into the undo it registered itself compares
/// `serial` with the value it saw right after registering; if the
/// serial moved, something else has happened since.
///
/// UndoManager opens a group lazily, on the first registration in a
/// run-loop pass, so idle passes don't move the serial.
@Observable @MainActor
final class UndoActivity {
    /// UndoManager isn't observable. Reading `changes` with it makes a view
    /// that shows canUndo, canRedo or an action name follow the history.
    var manager: UndoManager {
        _ = changes
        return undoManager
    }
    private let undoManager = UndoManager()
    /// Moves with `serial`, and once more when a group closes: when it opens,
    /// its undo isn't in it yet.
    private var changes = 0
    @ObservationIgnored private(set) var serial = 0
    @ObservationIgnored nonisolated(unsafe) private var tokens: [NSObjectProtocol] = []

    init() {
        let names: [Notification.Name] = [
            .NSUndoManagerDidOpenUndoGroup,
            .NSUndoManagerDidCloseUndoGroup,
            .NSUndoManagerDidUndoChange,
            .NSUndoManagerDidRedoChange,
        ]
        for name in names {
            tokens.append(NotificationCenter.default.addObserver(
                forName: name, object: undoManager, queue: nil) { [weak self] _ in
                    // UndoManager is main-actor bound and posts on the main thread.
                    MainActor.assumeIsolated {
                        guard let self else { return }
                        self.changes &+= 1
                        if name != .NSUndoManagerDidCloseUndoGroup { self.serial &+= 1 }
                    }
                })
        }
    }

    /// UndoManager posts nothing for this.
    func removeAllActions() {
        undoManager.removeAllActions()
        changes &+= 1
    }

    deinit {
        for token in tokens {
            NotificationCenter.default.removeObserver(token)
        }
    }
}
