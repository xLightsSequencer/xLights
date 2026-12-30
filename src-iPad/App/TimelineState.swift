import CoreGraphics
import Observation
import QuartzCore
import SwiftUI

/// Shared horizontal-scroll + zoom state for the effects grid. The three
/// right-column cells (ruler+waveform, timing effects, main grid) all bind
/// to this so they stay aligned. Sequence duration is NOT held here — it
/// lives on the view model and is read directly to avoid initial-render
/// races where a stale zero duration would yield a collapsed content width
/// that the scroll views' hosted SwiftUI Canvases couldn't recover from.
@Observable
final class TimelineState {
    var hScrollOffsetPx: CGFloat = 0
    var pixelsPerMS: CGFloat = 0.1

    /// Zoom limits, shared by every way to zoom. The minimum is the
    /// farthest out "Zoom To" preset ("Fit ~10 min").
    static let minPixelsPerMS: CGFloat = 0.0017
    static let maxPixelsPerMS: CGFloat = 2.0

    static func clampedZoom(_ ppms: CGFloat) -> CGFloat {
        min(max(ppms, minPixelsPerMS), maxPixelsPerMS)
    }

    /// Mach-time stamp of the most recent user pan/pinch on any of the
    /// grid canvases. Follow-playhead auto-scroll (B93) suppresses itself
    /// for a short grace window after the last interaction so a user who
    /// scrolls during playback has a moment to look before the playhead
    /// drags the viewport back. Read from the AutoFollowPlayhead subview;
    /// deliberately *not* observed — updates must not invalidate views.
    @ObservationIgnored var lastUserInteractionAt: CFTimeInterval = 0

    func contentWidth(forDurationMS durationMS: Int) -> CGFloat {
        max(CGFloat(durationMS) * pixelsPerMS, 1)
    }

    func timeMS(atX x: CGFloat) -> Int { Int(x / pixelsPerMS) }
    func x(forTimeMS ms: Int) -> CGFloat { CGFloat(ms) * pixelsPerMS }

    /// Width of the visible part of the timeline, without the row headers.
    @ObservationIgnored var viewportWidthPx: CGFloat = 0

    /// Zoom, keeping `ms` at its place on screen when it is visible, or
    /// else the time at the left edge. Keeping the pixel offset instead
    /// would scroll past the end of the sequence when zooming out.
    func zoom(to ppms: CGFloat, keepingMS ms: Int? = nil) {
        var anchorMS = hScrollOffsetPx / pixelsPerMS
        var anchorScreenX: CGFloat = 0
        if let ms {
            let screenX = x(forTimeMS: ms) - hScrollOffsetPx
            if screenX >= 0 && screenX <= viewportWidthPx {
                anchorMS = CGFloat(ms)
                anchorScreenX = screenX
            }
        }
        pixelsPerMS = Self.clampedZoom(ppms)
        hScrollOffsetPx = max(0, anchorMS * pixelsPerMS - anchorScreenX)
    }

    func noteUserInteraction() {
        lastUserInteractionAt = CACurrentMediaTime()
    }
}

// F-4 — focusable bridge between the scene's command bar and the
// SequencerView's local timeline state. The menu-bar zoom items
// (View → Zoom In / Zoom Out) read the current instance via
// `@FocusedValue(\.timeline)`; SequencerView exposes it with
// `.focusedSceneValue(\.timeline, timeline)`.
struct TimelineFocusedValueKey: FocusedValueKey {
    typealias Value = TimelineState
}

extension FocusedValues {
    var timeline: TimelineState? {
        get { self[TimelineFocusedValueKey.self] }
        set { self[TimelineFocusedValueKey.self] = newValue }
    }
}
