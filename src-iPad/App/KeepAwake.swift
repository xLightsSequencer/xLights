import UIKit

/// Keeps the iPad from locking itself while something needs the app running.
/// A locked iPad suspends the app and can end it, and with it a render, the
/// playback, or a finished render that is only in memory.
@MainActor
enum KeepAwake {
    enum Reason {
        case rendering, batchRender, playing, lightMapping
        /// A finished render that is not in an fseq. On battery this only
        /// holds for `renderedBatteryLimit`.
        case rendered
    }

    private static let renderedBatteryLimit: TimeInterval = 30 * 60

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
        if reason == .rendered { restartBatteryLimit() }
        update()
    }

    private static func restartBatteryLimit() {
        batteryTimer?.invalidate()
        batteryTimer = nil
        batteryLimitReached = false
        guard reasons.contains(.rendered) else { return }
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
        batteryTimer = Timer.scheduledTimer(withTimeInterval: renderedBatteryLimit,
                                            repeats: false) { _ in
            MainActor.assumeIsolated {
                batteryLimitReached = true
                update()
            }
        }
    }

    private static func update() {
        var active = reasons
        if batteryLimitReached { active.remove(.rendered) }
        let awake = !active.isEmpty
        if UIApplication.shared.isIdleTimerDisabled != awake {
            UIApplication.shared.isIdleTimerDisabled = awake
        }
    }
}
