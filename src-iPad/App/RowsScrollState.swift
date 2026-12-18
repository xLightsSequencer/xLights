import CoreGraphics
import Observation

/// Shared vertical-scroll state for the effects grid. Row 3's two cells
/// (model headers and main grid) bind to this. Rows 1 and 2 do not —
/// they're vertically locked.
@Observable
final class RowsScrollState {
    var vScrollOffsetPx: CGFloat = 0 {
        didSet {
            let p = max(0, Int(vScrollOffsetPx / Self.pageHeight))
            if p != page { page = p }
        }
    }

    static let pageHeight: CGFloat = 600
    /// Which `pageHeight` step the offset is in. Views that only need to know
    /// roughly where the grid is read this, so they don't run on every frame.
    private(set) var page = 0
}
