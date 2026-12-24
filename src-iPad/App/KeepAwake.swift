import UIKit

/// Keeps the iPad from locking itself while something needs the app running.
/// A locked iPad suspends the app and can end it, and with it a render, the
/// playback, or a finished render that is only in memory.
@MainActor
enum KeepAwake {
    enum Reason {
        case rendering, batchRender, playing, lightMapping, exporting, uploading
        /// Renders other than Render All: an edit, a range, a loop region.
        case partialRender
        /// A finished render that is not in an fseq.
        case rendered
        /// A stopped render that starts again by itself, which it can only do
        /// while the app is active.
        case renderInterrupted
    }

    /// Nothing is running for these, so they only hold for a while.
    private static let limited: Set<Reason> = [.rendered, .renderInterrupted]
    private static let batteryLimit: TimeInterval = 30 * 60
    private static let pluggedInLimit: TimeInterval = 4 * 60 * 60

    private static var reasons: Set<Reason> = []
    private static var limitTimer: Timer?
    private static var limitReached = false
    private static var limitIsForBattery = false
    private static var batteryObserver: NSObjectProtocol?

    static func isOn(_ reason: Reason) -> Bool { reasons.contains(reason) }

    static func set(_ reason: Reason, _ on: Bool) {
        if on {
            reasons.insert(reason)
        } else {
            reasons.remove(reason)
        }
        if limited.contains(reason) { restartLimit() }
        update()
    }

    private static func restartLimit() {
        limitTimer?.invalidate()
        limitTimer = nil
        limitReached = false
        guard !reasons.isDisjoint(with: limited) else { return }
        if batteryObserver == nil {
            UIDevice.current.isBatteryMonitoringEnabled = true
            batteryObserver = NotificationCenter.default.addObserver(
                forName: UIDevice.batteryStateDidChangeNotification,
                object: nil, queue: .main) { _ in
                MainActor.assumeIsolated {
                    // Charging and full alternate on a charger; only
                    // plugging in or unplugging starts the limit over.
                    guard limitIsForBattery != (UIDevice.current.batteryState == .unplugged) else { return }
                    restartLimit()
                    update()
                }
            }
        }
        limitIsForBattery = UIDevice.current.batteryState == .unplugged
        limitTimer = Timer.scheduledTimer(withTimeInterval: limitIsForBattery ? batteryLimit : pluggedInLimit,
                                          repeats: false) { _ in
            MainActor.assumeIsolated {
                limitReached = true
                update()
            }
        }
    }

    private static func update() {
        var active = reasons
        if limitReached { active.subtract(limited) }
        let awake = !active.isEmpty
        if UIApplication.shared.isIdleTimerDisabled != awake {
            UIApplication.shared.isIdleTimerDisabled = awake
        }
    }
}
