import CoreGraphics
import Observation

/// Shared vertical-scroll state for the effects grid. Row 3's two cells
/// (model headers and main grid) bind to this, and the timing band's two
/// cells to one of their own. Row 1 doesn't: it's vertically locked.
@Observable
final class RowsScrollState {
    /// Every scroll goes through here, so none can leave the rows.
    var vScrollOffsetPx: CGFloat {
        get { offset }
        set {
            let y = newValue.isFinite ? min(max(newValue, 0), maxOffsetPx) : 0
            guard y != offset else { return }
            offset = y
            // Int() traps on out-of-range values.
            let p = Int(min(y / Self.pageHeight, 1_000_000))
            if p != page { page = p }
        }
    }
    private var offset: CGFloat = 0

    /// The offset that shows the end of the last row: the height of the rows
    /// less the height of the area that shows them, or 0 when they all fit.
    @ObservationIgnored var maxOffsetPx: CGFloat = .greatestFiniteMagnitude {
        didSet { if offset > maxOffsetPx { vScrollOffsetPx = maxOffsetPx } }
    }

    static let pageHeight: CGFloat = 600
    /// Which `pageHeight` step the offset is in. Views that only need to know
    /// roughly where the grid is read this, so they don't run on every frame.
    private(set) var page = 0
}
