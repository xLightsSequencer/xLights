import UIKit

/// Keeps the iPad from locking itself while something needs the app running.
/// A locked iPad suspends the app and can end it, and with it a render, the
/// playback, or a finished render that is only in memory.
@MainActor
enum KeepAwake {
    enum Reason {
        case rendering, batchRender, playing, lightMapping
        /// Renders other than Render All: an edit, a range, a loop region.
        case partialRender
        /// A finished render that is not in an fseq.
        case rendered
        /// A stopped render that starts again by itself, which it can only do
        /// while the app is active.
        case renderInterrupted
    }

    /// Nothing is running for these, so on battery they only hold for
    /// `batteryLimit`.
    private static let limitedOnBattery: Set<Reason> = [.rendered, .renderInterrupted]
    private static let batteryLimit: TimeInterval = 30 * 60

    private static var reasons: Set<Reason> = []
    private static var batteryTimer: Timer?
    private static var batteryLimitReached = false
    private static var batteryObserver: NSObjectProtocol?

    static func isOn(_ reason: Reason) -> Bool { reasons.contains(reason) }

    static func set(_ reason: Reason, _ on: Bool) {
        if on {
            reasons.insert(reason)
        } else {
            reasons.remove(reason)
        }
        if limitedOnBattery.contains(reason) { restartBatteryLimit() }
        update()
    }

    private static func restartBatteryLimit() {
        batteryTimer?.invalidate()
        batteryTimer = nil
        batteryLimitReached = false
        guard !reasons.isDisjoint(with: limitedOnBattery) else { return }
        if batteryObserver == nil {
            UIDevice.current.isBatteryMonitoringEnabled = true
            batteryObserver = NotificationCenter.default.addObserver(
                forName: UIDevice.batteryStateDidChangeNotification,
                object: nil, queue: .main) { _ in
                MainActor.assumeIsolated {
                    restartBatteryLimit()
                    update()
                }
            }
        }
        guard UIDevice.current.batteryState == .unplugged else { return }
        batteryTimer = Timer.scheduledTimer(withTimeInterval: batteryLimit,
                                            repeats: false) { _ in
            MainActor.assumeIsolated {
                batteryLimitReached = true
                update()
            }
        }
    }

    private static func update() {
        var active = reasons
        if batteryLimitReached { active.subtract(limitedOnBattery) }
        let awake = !active.isEmpty
        if UIApplication.shared.isIdleTimerDisabled != awake {
            UIApplication.shared.isIdleTimerDisabled = awake
        }
    }
}
