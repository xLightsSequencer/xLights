import Foundation
import UIKit

// Auto-uploads diagnostic zips to the same endpoint the desktop app
// uses (https://dankulp.com/crashUpload/index.php), so iPad reports
// land in the existing triage bin alongside Mac/Win/Linux ones.
//
// Pipeline:
//
//   1. App launch → bootstrap()
//      - reads any stale session sentinel (= previous run crashed
//        without an orderly background handoff) and stages a small
//        diagnostic zip via XLLogPackager.stagePendingUpload()
//      - writes a fresh session sentinel
//      - subscribes to XLMetricKitDidReceivePayloads to stage on
//        every MetricKit delivery (~24h after the underlying event)
//      - kickoff()
//
//   2. scenePhase = .active → beginCurrentSession() + kickoff()
//   3. scenePhase = .background → endCurrentSession()
//
//   kickoff() walks Library/Logs/PendingUpload/*.zip and POSTs each
//   via foreground URLSession. On HTTP 200 the file is deleted; on
//   any other outcome it stays for the next sweep.
//
// Honors the opt-in toggle exposed via Settings.bundle (UserDefaults
// key XLSendCrashReports, default true). Toggling off short-circuits
// kickoff() but does NOT delete already-staged files, other than
// oversized ones after launch — they sit indefinitely until either
// the user turns the toggle back on or reinstalls.

@MainActor
final class XLDiagnosticUploader {
    static let shared = XLDiagnosticUploader()

    nonisolated private static let endpointURL =
        URL(string: "https://dankulp.com/crashUpload/index.php")!
    nonisolated private static let optInDefaultsKey = "XLSendCrashReports"

    // Multipart boundary chosen to byte-match the desktop wxDebugReport
    // upload, since the receiving server already expects this exact
    // shape from desktop clients.
    nonisolated private static let multipartBoundary = "------------------------b29a7c2fe47b9481"

    nonisolated private let session: URLSession
    nonisolated private let workQueue = DispatchQueue(
        label: "org.xlights.diagnostic-upload", qos: .utility)
    private var didSubscribeToMetricKit = false
    /// The first `scenePhase == .active` IS the launch. `bootstrap()` already
    /// schedules the first sweep 20s out precisely to stay clear of the launch
    /// window, so uploading here undoes that — Apple's launch-time samples name
    /// `kickoff` and `pruneStaleDiagnosticsAsync` among the slow frames. Later
    /// activations are genuine foreground returns and do upload.
    private var sawLaunchActivation = false

    nonisolated static var isOptedIn: Bool {
        // Debug builds never upload. Stopping the debugger, killing
        // the app from Xcode, and other normal dev interactions all
        // synthesise crash-like signals; uploading those would
        // pollute the triage bin. The session sentinel still clears
        // and re-arms in bootstrap() so a debug run can't leave a
        // stale breadcrumb that a later release-build run picks up.
        #if DEBUG
        return false
        #else
        let defaults = UserDefaults.standard
        if defaults.object(forKey: optInDefaultsKey) == nil {
            return true
        }
        return defaults.bool(forKey: optInDefaultsKey)
        #endif
    }

    private init() {
        let cfg = URLSessionConfiguration.default
        cfg.allowsCellularAccess = true
        cfg.waitsForConnectivity = true
        cfg.timeoutIntervalForRequest = 60
        cfg.timeoutIntervalForResource = 120
        session = URLSession(configuration: cfg)
    }

    func bootstrap() {
        let hadStaleSession = XLDiagnosticSession.readStaleSentinel() != nil
        if hadStaleSession {
            XLDiagnosticSession.clearStaleSentinel()
        }
        XLDiagnosticSession.beginCurrentSession()

        if !didSubscribeToMetricKit {
            didSubscribeToMetricKit = true
            NotificationCenter.default.addObserver(
                forName: Notification.Name("XLMetricKitDidReceivePayloads"),
                object: nil,
                queue: nil
            ) { [weak self] _ in
                self?.stagePendingUploadAsync()
                self?.kickoff()
            }
        }

        // bootstrap() runs inline in XLightsApp.init(), so anything started here
        // competes with the launch itself - zipping the previous session's logs
        // and sweeping the diagnostics directory both showed up inside Apple's
        // launch-time samples. None of it is needed to get the app on screen,
        // so hold it all until the launch window has closed.
        workQueue.asyncAfter(deadline: .now() + 20) { [weak self] in
            guard let self else { return }
            self.removeUnusableReportsAsync()
            // A crash record can outlive the sentinel: a fault while
            // backgrounded has already run endCurrentSession(), so staging on
            // the sentinel alone would sit on the report indefinitely.
            if hadStaleSession || XLCrashCapture.hasPendingRecord() {
                self.stagePendingUploadAsync()
            }
            self.pruneStaleDiagnosticsAsync()
            self.kickoff()
        }
    }

    // Four full logs zip to a few MB, so one this big has packed earlier reports,
    // and uploadFile() would read all of it into memory.
    nonisolated private static func isOversized(_ report: URL) -> Bool {
        let size = (try? report.resourceValues(forKeys: [.fileSizeKey]))?.fileSize ?? 0
        return size > 50 * 1024 * 1024
    }

    // Oversized reports, and what an interrupted zip left in the temporary folder.
    nonisolated private func removeUnusableReportsAsync() {
        workQueue.async {
            let fm = FileManager.default
            if let lib = try? fm.url(
                for: .libraryDirectory, in: .userDomainMask,
                appropriateFor: nil, create: false
            ) {
                let pending = lib
                    .appendingPathComponent("Logs", isDirectory: true)
                    .appendingPathComponent("PendingUpload", isDirectory: true)
                let reports = (try? fm.contentsOfDirectory(
                    at: pending, includingPropertiesForKeys: [.fileSizeKey])) ?? []
                for report in reports where Self.isOversized(report) {
                    try? fm.removeItem(at: report)
                }
            }

            let isReport = { (url: URL) in url.lastPathComponent.hasPrefix("xLights-diag-") }
            let leftovers = (try? fm.contentsOfDirectory(
                at: fm.temporaryDirectory, includingPropertiesForKeys: nil)) ?? []
            for item in leftovers {
                // NSFileCoordinator zips into a CoordinatedZipFile folder of its own.
                let isZipFolder = item.lastPathComponent.hasPrefix("CoordinatedZipFile")
                let contents = isZipFolder
                    ? (try? fm.contentsOfDirectory(at: item, includingPropertiesForKeys: nil)) ?? []
                    : []
                if isReport(item) || contents.contains(where: isReport) {
                    try? fm.removeItem(at: item)
                }
            }
        }
    }

    // Pre-fix builds let Library/Logs/Diagnostics/*.json grow forever
    // (the auto-upload path copied but never deleted). Sweep anything
    // older than the cutoff once the app is up so existing backlogs drain.
    // Recent files are left for the next stagePendingUpload() to bundle
    // and prune.
    nonisolated private func pruneStaleDiagnosticsAsync() {
        workQueue.async {
            let fm = FileManager.default
            guard let lib = try? fm.url(
                for: .libraryDirectory, in: .userDomainMask,
                appropriateFor: nil, create: false
            ) else { return }
            let diagnosticsDir = lib
                .appendingPathComponent("Logs", isDirectory: true)
                .appendingPathComponent("Diagnostics", isDirectory: true)

            guard let entries = try? fm.contentsOfDirectory(
                at: diagnosticsDir,
                includingPropertiesForKeys: [.contentModificationDateKey],
                options: [.skipsHiddenFiles]
            ) else { return }

            let cutoff = Date().addingTimeInterval(-7 * 24 * 60 * 60)
            for entry in entries {
                let values = try? entry.resourceValues(
                    forKeys: [.contentModificationDateKey])
                guard let mtime = values?.contentModificationDate,
                      mtime < cutoff else { continue }
                try? fm.removeItem(at: entry)
            }
        }
    }

    func beginCurrentSession() {
        XLDiagnosticSession.beginCurrentSession()
    }

    /// `kickoff()` for the scenePhase observer: a no-op on the launch
    /// activation, an upload sweep on every foreground return after it.
    func kickoffOnForegroundReturn() {
        guard sawLaunchActivation else {
            sawLaunchActivation = true
            return
        }
        kickoff()
    }

    func endCurrentSession() {
        XLDiagnosticSession.endCurrentSession()
    }

    nonisolated func kickoff() {
        guard Self.isOptedIn else { return }
        workQueue.async {
            let fm = FileManager.default
            guard let lib = try? fm.url(
                for: .libraryDirectory, in: .userDomainMask,
                appropriateFor: nil, create: false
            ) else { return }
            let pending = lib
                .appendingPathComponent("Logs", isDirectory: true)
                .appendingPathComponent("PendingUpload", isDirectory: true)

            guard let entries = try? fm.contentsOfDirectory(
                at: pending,
                includingPropertiesForKeys: nil,
                options: [.skipsHiddenFiles]
            ) else { return }

            for entry in entries where entry.pathExtension.lowercased() == "zip" {
                // This can run before the sweep that follows launch.
                if Self.isOversized(entry) {
                    try? fm.removeItem(at: entry)
                    continue
                }
                self.uploadFile(at: entry)
            }
        }
    }

    nonisolated private func stagePendingUploadAsync() {
        // Same opt-out as kickoff(): skip the zip build entirely in
        // debug builds and when the user has disabled crash reports.
        guard Self.isOptedIn else { return }
        workQueue.async {
            do {
                _ = try XLLogPackager.stagePendingUpload()
            } catch {
                NSLog("XLDiagnosticUploader: stagePendingUpload failed: \(error)")
            }
        }
    }

    nonisolated private func uploadFile(at fileURL: URL) {
        guard let body = buildMultipartBody(fileURL: fileURL) else { return }

        var request = URLRequest(url: Self.endpointURL)
        request.httpMethod = "POST"
        request.setValue(
            "multipart/form-data; boundary=\(Self.multipartBoundary)",
            forHTTPHeaderField: "Content-Type")

        let task = session.uploadTask(with: request, from: body) {
            _, response, _ in
            guard let http = response as? HTTPURLResponse,
                  http.statusCode == 200 else {
                return
            }
            try? FileManager.default.removeItem(at: fileURL)
        }
        task.resume()
    }

    nonisolated private func buildMultipartBody(fileURL: URL) -> Data? {
        guard let fileData = try? Data(contentsOf: fileURL) else { return nil }

        let info = Bundle.main.infoDictionary ?? [:]
        let version = (info["CFBundleShortVersionString"] as? String) ?? "0"
        let build = (info["CFBundleVersion"] as? String) ?? "0"

        let stampFmt = DateFormatter()
        // Without en_US_POSIX, a 12-hour region rewrites HH to hh plus a
        // localised AM/PM marker, putting non-ASCII bytes in the upload name.
        stampFmt.locale = Locale(identifier: "en_US_POSIX")
        stampFmt.dateFormat = "yyyy-MM-dd_HH-mm-ss-SSS"
        stampFmt.timeZone = TimeZone(abbreviation: "UTC")
        let stamp = stampFmt.string(from: Date())

        // Match the desktop wxDebugReport filename shape exactly so
        // server-side filing and grep-by-platform stays coherent.
        let arch: String
        #if arch(arm64)
        arch = "arm64"
        #elseif arch(x86_64)
        arch = "x86_64"
        #else
        arch = "unknown"
        #endif
        let postName = "xLights-iPad-iOS_\(arch)_\(version)-\(build)_\(stamp).zip"

        var body = Data()
        // Desktop attaches the user's email to crash/diagnostic reports for
        // attribution (`OtherSettingsPanel.cpp:183`). Mirror that here when
        // the user has set one (`@AppStorage("xLightsEmail")`).
        let email = (UserDefaults.standard.string(forKey: "xLightsEmail") ?? "")
            .trimmingCharacters(in: .whitespacesAndNewlines)
        if !email.isEmpty {
            body.append("--\(Self.multipartBoundary)\n".data(using: .utf8)!)
            body.append(
                "Content-Disposition: form-data; name=\"email\"\n\n\(email)\n"
                    .data(using: .utf8)!)
        }
        body.append("--\(Self.multipartBoundary)\n".data(using: .utf8)!)
        body.append("Content-Type: application/octet-stream\n".data(using: .utf8)!)
        body.append(
            "Content-Disposition: form-data; name=\"userfile\"; filename=\"\(postName)\"\n\n"
                .data(using: .utf8)!)
        body.append(fileData)
        body.append("\n".data(using: .utf8)!)
        body.append("--\(Self.multipartBoundary)--\n".data(using: .utf8)!)
        return body
    }
}
