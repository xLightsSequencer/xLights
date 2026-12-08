import SwiftUI
import MetalKit
import Observation

/// Diagnostic state surfaced by the preview pane to its host view.
/// `XLMetalBridge` reports each silent-fail reason via `errorReason`;
/// the coordinator copies it here on every draw attempt. The host
/// reads `bannerMessage` — non-nil iff the failure has persisted past
/// a small grace period, so transient init failures (drawable not yet
/// sized, document not loaded yet) don't flicker the banner.
@MainActor
@Observable
final class PreviewStatus {
    /// Latest reason from the bridge, or `nil` when the most recent
    /// frame drew cleanly. Bare reason text is set by the bridge —
    /// e.g. "No Metal layer attached", "Drawable size is 0x0
    /// (waiting for layout)", "No model selected".
    fileprivate(set) var errorReason: String? = nil
    /// True after the first frame that completed `EndDrawing`.
    fileprivate(set) var hasRenderedSuccessfully: Bool = false
    /// Wall-clock deadline; while now < deadline, suppress the banner.
    /// Set to `now + initialGrace` whenever a fresh error appears.
    private var bannerDeadline: Date = .distantFuture
    private static let initialGrace: TimeInterval = 1.0

    func update(reason: String?, rendered: Bool) {
        let cleaned = (reason?.isEmpty == false) ? reason : nil
        if cleaned != errorReason {
            errorReason = cleaned
            // New error → start a fresh grace period; cleared error
            // → no deadline at all so banner clears immediately.
            bannerDeadline = (cleaned != nil)
                ? Date().addingTimeInterval(Self.initialGrace)
                : .distantFuture
        }
        hasRenderedSuccessfully = rendered
    }

    /// What the host view should render. nil = no banner.
    var bannerMessage: String? {
        guard let reason = errorReason else { return nil }
        if Date() < bannerDeadline { return nil }
        return reason
    }
}

/// Pans and zooms a preview's camera with a pinch.
@MainActor
struct CameraPinch {
    private var scale: CGFloat = 1.0
    private var centroid: CGPoint = .zero
    private var touches = 0
    private var active = false

    /// While this is true a one-finger pan, which can go on once a second finger lands, must not move the camera too.
    var ownsCamera: Bool { active && touches != 1 }

    mutating func end() {
        active = false
    }

    mutating func begin(_ recognizer: UIPinchGestureRecognizer) {
        active = true
        scale = recognizer.scale
        centroid = recognizer.location(in: recognizer.view)
        touches = recognizer.numberOfTouches
    }

    /// Pans and zooms the camera by what changed since the last call. False if that is nothing.
    mutating func apply(_ recognizer: UIPinchGestureRecognizer, to bridge: XLMetalBridge) -> Bool {
        // The centroid jumps when a finger goes down or lifts, so start again from there.
        if recognizer.numberOfTouches != touches {
            begin(recognizer)
            return false
        }
        // One is a finger left behind; a trackpad pinch has none.
        guard touches != 1, recognizer.scale > 0, scale > 0,
              let size = recognizer.view?.bounds.size else { return false }
        let now = recognizer.location(in: recognizer.view)
        bridge.panCamera(byScreenDX: Float(now.x - centroid.x), dY: Float(now.y - centroid.y))
        bridge.zoomCamera(byScale: Float(recognizer.scale / scale),
                          dX: Float(now.x - size.width / 2),
                          dY: Float(now.y - size.height / 2))
        begin(recognizer)
        return true
    }
}

/// Shared preview pane — wraps an MTKView backed by an `XLMetalBridge` and
/// routes gestures (pinch to zoom, drag to pan/orbit, double-tap to reset)
/// through the bridge's PreviewCamera API. Both `HousePreviewView` and
/// `ModelPreviewView` construct this with different bridge names and
/// `previewModelName` bindings.
///
/// When `previewModelName` is a non-empty string, the bridge restricts drawing
/// to that model and skips view objects — that's Model Preview mode.
struct PreviewPaneView: UIViewRepresentable {
    @Environment(SequencerViewModel.self) var viewModel

    let previewName: String
    let previewModelName: String?
    @Binding var controlsVisible: Bool
    let settings: PreviewSettings
    /// Optional diagnostic surface. When non-nil, the coordinator
    /// posts the bridge's error state into it on every draw so the
    /// host view (HousePreviewView et al.) can paint a banner over
    /// the pane when the preview can't render.
    let status: PreviewStatus?

    func makeCoordinator() -> Coordinator {
        Coordinator()
    }

    func makeUIView(context: Context) -> MTKView {
        let view = MTKView()
        view.device = MTLCreateSystemDefaultDevice()
        view.colorPixelFormat = .bgra8Unorm
        view.clearColor = MTLClearColorMake(0, 0, 0, 1)
        view.isPaused = true
        view.enableSetNeedsDisplay = true
        view.delegate = context.coordinator
        // UIView defaults isMultipleTouchEnabled to false, which silently drops
        // the second touch — pinch, two-finger pan, and rotation all never fire
        // without this flag.
        view.isMultipleTouchEnabled = true

        context.coordinator.bridge = XLMetalBridge(name: previewName)
        if let layer = view.layer as? CAMetalLayer {
            context.coordinator.bridge?.attach(layer)
        }
        context.coordinator.bridge?.setPreviewModel(previewModelName ?? "")
        context.coordinator.mtkView = view
        context.coordinator.previewNameForNotifications = previewName
        context.coordinator.registerNotifications(previewName: previewName)
        // Phase J-2 (touch UX) — register the bridge so the
        // floating inline action bar (which lives outside this
        // UIViewRepresentable's view tree) can reach it without
        // an explicit injection. The registry holds a weak ref,
        // so no explicit teardown is needed when the bridge dies.
        if let bridge = context.coordinator.bridge {
            XLightsBridgeBox.register(bridge, forPreviewName: previewName)
        }

        // Gestures — pinch to zoom, single-finger drag to orbit (3D) or pan
        // (2D), two-finger drag to pan, two-finger rotate to roll (3D), and
        // double-tap to reset.
        let pinch = UIPinchGestureRecognizer(
            target: context.coordinator,
            action: #selector(Coordinator.handlePinch(_:)))
        view.addGestureRecognizer(pinch)

        pinch.delegate = context.coordinator
        context.coordinator.marqueePinch = pinch

        // One-finger drag only — orbit in 3D, pan in 2D. Capped at 1 touch so
        // adding a second finger cancels this recognizer and pinch takes over
        // (which also handles two-finger pan via its centroid).
        let oneFingerPan = UIPanGestureRecognizer(
            target: context.coordinator,
            action: #selector(Coordinator.handleOneFingerPan(_:)))
        oneFingerPan.minimumNumberOfTouches = 1
        oneFingerPan.maximumNumberOfTouches = 1
        oneFingerPan.delegate = context.coordinator
        view.addGestureRecognizer(oneFingerPan)
        context.coordinator.marqueeOneFingerPan = oneFingerPan

        // Two-finger pan is handled inside the pinch recognizer via its
        // centroid (see handlePinch). A dedicated UIPanGestureRecognizer
        // with min=2/max=2 refused to fire alongside pinch+rotate even with
        // simultaneous-recognition enabled — UIKit seems to starve the
        // translation component when pinch/rotate have already begun. Pinch
        // fires the instant two fingers touch down, so hanging pan off it
        // guarantees the pan updates while pinch is active.

        let rotate = UIRotationGestureRecognizer(
            target: context.coordinator,
            action: #selector(Coordinator.handleRotate(_:)))
        rotate.delegate = context.coordinator
        view.addGestureRecognizer(rotate)
        context.coordinator.marqueeRotate = rotate

        // J-4 marquee — two-finger long-press + drag → multi-
        // model rect selection. Only fires on the LayoutEditor
        // pane (handler gates by `previewNameForNotifications`).
        // 0.4s hold matches the effects grid; allowableMovement
        // is generous (16 pt) because two fingers wiggle more
        // than one. We tag the recognizer by `name` so the
        // existing single-finger context-menu long-press
        // (`handleLongPress`) is unambiguously distinct.
        let marqueeLP = UILongPressGestureRecognizer(
            target: context.coordinator,
            action: #selector(Coordinator.handleMarqueeLongPress(_:)))
        marqueeLP.numberOfTouchesRequired = 2
        marqueeLP.minimumPressDuration = 0.4
        marqueeLP.allowableMovement = 16
        marqueeLP.name = "marqueeLP"
        marqueeLP.delegate = context.coordinator
        view.addGestureRecognizer(marqueeLP)

        let dblTap = UITapGestureRecognizer(
            target: context.coordinator,
            action: #selector(Coordinator.handleDoubleTap(_:)))
        dblTap.numberOfTapsRequired = 2
        view.addGestureRecognizer(dblTap)

        // Phase J-2 — single-tap to select a model. Only consumes the
        // tap on the LayoutEditor pane (the handler bails on others).
        // Set to require dblTap to fail so a real double-tap doesn't
        // also fire two single-taps.
        let singleTap = UITapGestureRecognizer(
            target: context.coordinator,
            action: #selector(Coordinator.handleSingleTap(_:)))
        singleTap.numberOfTapsRequired = 1
        singleTap.require(toFail: dblTap)
        view.addGestureRecognizer(singleTap)

        // Phase J-2 (touch UX) — Pencil hover + trackpad pointer
        // hover. Cursor-equivalent for handle highlight; reads the
        // hover location and asks the bridge to update
        // `highlighted_handle` so DrawAxisTool tints the matched
        // axis. LayoutEditor pane only — the handler bails on
        // others. Available on iPadOS 13.4+ (works for trackpad)
        // and gets full Pencil hover on M2+ iPads.
        let hover = UIHoverGestureRecognizer(
            target: context.coordinator,
            action: #selector(Coordinator.handleHover(_:)))
        view.addGestureRecognizer(hover)

        // Phase J-2 (touch UX) — long-press → contextual menu.
        // LayoutEditor pane only. Hit-tests for vertex / segment /
        // curve-control handles and posts a notification with the
        // hit info so the SwiftUI editor view can present the
        // matching menu (Delete Point / Add Point / Define Curve /
        // Remove Curve).
        let longPress = UILongPressGestureRecognizer(
            target: context.coordinator,
            action: #selector(Coordinator.handleLongPress(_:)))
        longPress.minimumPressDuration = 0.45
        view.addGestureRecognizer(longPress)

        // Phase J-3 (touch UX) — Pencil 2 / Pencil Pro hardware
        // gestures. Double-tap cycles the axis tool on the
        // selected model (Move → Scale → Rotate); Pro-only squeeze
        // triggers layout-undo. Both LayoutEditor-only — the
        // coordinator gates by `previewNameForNotifications`
        // before acting. Pencil 1 has neither — nothing breaks,
        // delegate just never fires.
        let pencil = UIPencilInteraction()
        pencil.delegate = context.coordinator
        view.addInteraction(pencil)

        return view
    }

    func updateUIView(_ uiView: MTKView, context: Context) {
        context.coordinator.viewModel = viewModel
        context.coordinator.settings = settings
        context.coordinator.status = status
        context.coordinator.bridge?.setPreviewModel(previewModelName ?? "")

        // Push appearance toggles that the bridge needs to know about. Mode
        // and view-object visibility both affect draw output, so flip
        // setNeedsDisplay when they change even outside of playback.
        if let bridge = context.coordinator.bridge {
            if bridge.is3D() != settings.is3D {
                bridge.setIs3D(settings.is3D)
                uiView.setNeedsDisplay()
            }
            if bridge.orthographic() != settings.orthographic {
                bridge.setOrthographic(settings.orthographic)
                uiView.setNeedsDisplay()
            }
            if bridge.showViewObjects() != settings.showViewObjects {
                bridge.setShowViewObjects(settings.showViewObjects)
                uiView.setNeedsDisplay()
            }
            // J-2 — push the LayoutEditor selection through to the
            // bridge whenever the view-model state changes (sidebar
            // pick, canvas tap, group switch deselect). Repaint after
            // the push so the ring appears immediately.
            if previewName == "LayoutEditor" {
                let newSel = viewModel.layoutEditorSelectedModel ?? ""
                // J-4 (multi-select) — the extras set is the secondary
                // selection: every model in the selection except the
                // primary. Tracked separately so a sidebar pick / tap
                // doesn't redraw N rings on each update unless the set
                // changed. Encoded as a stable string for cheap diff.
                let primary = viewModel.layoutEditorSelectedModel
                let extras = viewModel.layoutEditorSelection
                    .filter { $0 != primary }
                let extrasKey = extras.sorted().joined(separator: "\n")
                if context.coordinator.lastPushedSelection != newSel {
                    // Clear any lingering hover highlight on the
                    // previously-selected model — without this, the
                    // old model's last-hovered handle stays yellow
                    // until the user re-hovers there. `clearHovered`
                    // reads `_selectedModelName` which still holds
                    // the old value at this point.
                    _ = bridge.clearHoveredHandle(for: viewModel.document)
                    bridge.setSelectedModel(viewModel.layoutEditorSelectedModel)
                    context.coordinator.lastPushedSelection = newSel
                    uiView.setNeedsDisplay()
                }
                if context.coordinator.lastPushedExtras != extrasKey {
                    bridge.setExtraSelectedModels(Array(extras))
                    context.coordinator.lastPushedExtras = extrasKey
                    uiView.setNeedsDisplay()
                }
                // Others in a live collaboration session: tint what they
                // have selected (or open in an editor) in their colour.
                var remote: [String: NSNumber] = [:]
                for (name, mark) in viewModel.collab.layoutMarks {
                    if mark.isLocked {
                        remote[name] = NSNumber(value: mark.lockColor)
                    } else if let first = mark.outlines.first {
                        remote[name] = NSNumber(value: first)
                    }
                }
                if context.coordinator.lastPushedRemoteSelection != remote {
                    bridge.setRemoteLayoutSelection(remote)
                    context.coordinator.lastPushedRemoteSelection = remote
                    uiView.setNeedsDisplay()
                }
                // J-6 — Group + ViewObject sidebar selection.
                // Cyan tint on group members; handles on the
                // picked view object. Bridge holds the
                // last-pushed value but we still diff in Swift
                // so we only setNeedsDisplay when needed.
                let newGroup = viewModel.layoutEditorSelectedGroup ?? ""
                if context.coordinator.lastPushedGroup != newGroup {
                    bridge.setSelectedGroup(viewModel.layoutEditorSelectedGroup)
                    context.coordinator.lastPushedGroup = newGroup
                    uiView.setNeedsDisplay()
                }
                // Controller placement boxes set to "Controller Tab Only"
                // appear and disappear with the tab, so the canvas has to
                // know which tab is active, not just which controller is
                // picked. Pushed before the object selection below, which
                // depends on it.
                let ctrlTab = (viewModel.layoutEditorActiveTab ==
                               LayoutSidebarTab.controllers.rawValue)
                if context.coordinator.lastPushedControllersTab != ctrlTab {
                    bridge.setControllersTabActive(ctrlTab)
                    context.coordinator.lastPushedControllersTab = ctrlTab
                    uiView.setNeedsDisplay()
                }
                // The bridge's selected-view-object is what draws handles and
                // anchors a drag. On the Controllers tab the selection lives in
                // `layoutEditorSelectedController` instead, so resolve it to
                // that controller's box — writing `layoutEditorSelectedObject`
                // would flip the sidebar to the Objects tab via the J-11 mutex.
                let effectiveObject: String? = {
                    if ctrlTab, let c = viewModel.layoutEditorSelectedController {
                        return viewModel.document.controllerObjectName(forController: c)
                    }
                    return viewModel.layoutEditorSelectedObject
                }()
                let newObject = effectiveObject ?? ""
                if context.coordinator.lastPushedObject != newObject {
                    bridge.setSelectedViewObject(effectiveObject)
                    context.coordinator.lastPushedObject = newObject
                    uiView.setNeedsDisplay()
                }
                // J-31 — Controllers tab sidebar selection. Drives
                // the same group-member tint so models on the
                // selected controller stand out on the canvas.
                let newCtrl = viewModel.layoutEditorSelectedController ?? ""
                if context.coordinator.lastPushedController != newCtrl {
                    bridge.setSelectedController(viewModel.layoutEditorSelectedController)
                    context.coordinator.lastPushedController = newCtrl
                    uiView.setNeedsDisplay()
                }
                // Grid + canvas-bbox overlays. Bridge holds the last-
                // pushed value and repaints on change.
                if bridge.showLayoutGrid() != settings.showLayoutGrid {
                    bridge.setShowLayoutGrid(settings.showLayoutGrid)
                    uiView.setNeedsDisplay()
                }
                if bridge.showLayoutBoundingBox() != settings.showLayoutBoundingBox {
                    bridge.setShowLayoutBoundingBox(settings.showLayoutBoundingBox)
                    uiView.setNeedsDisplay()
                }
                if bridge.snapToGrid() != settings.snapToGrid {
                    bridge.setSnapToGrid(settings.snapToGrid)
                    // No repaint needed — snap only affects future
                    // moves, not current rendered state.
                }
                if bridge.snapToModels() != settings.snapToModels {
                    bridge.setSnapToModels(settings.snapToModels)
                }
                if bridge.showAlignGrid() != settings.showAlignGrid {
                    bridge.setShowAlignGrid(settings.showAlignGrid)
                    uiView.setNeedsDisplay()
                }
                if bridge.uniformModifier() != settings.uniformModifier {
                    bridge.setUniformModifier(settings.uniformModifier)
                }
                if bridge.lockAxis() != settings.lockAxis {
                    bridge.setLockAxis(settings.lockAxis)
                }
                if bridge.showFirstPixel() != settings.showFirstPixel {
                    bridge.setShowFirstPixel(settings.showFirstPixel)
                    uiView.setNeedsDisplay()
                }
                if bridge.handleScale() != settings.handleScale {
                    bridge.setHandleScale(settings.handleScale)
                    uiView.setNeedsDisplay()
                }
                if bridge.showZoneIndicator() != settings.showZoneIndicator {
                    bridge.setShowZoneIndicator(settings.showZoneIndicator)
                    uiView.setNeedsDisplay()
                }
                if bridge.showViewCube() != settings.showViewCube {
                    bridge.setShowViewCube(settings.showViewCube)
                    uiView.setNeedsDisplay()
                }
            }
        }

        // Read so the pane is also redrawn, at a still playhead, when a render
        // ends and while a full one fills in the frames.
        _ = viewModel.renderedBackgroundsRevision
        _ = viewModel.renderingPreviewRevision

        // The display link drives per-frame redraws. Keep it running not
        // just during full playback but also while the selection-scoped
        // scrub loop is advancing `playPositionMS` — otherwise the
        // preview freezes on the effect start frame.
        let needsAnimation = viewModel.isPlaying || viewModel.isScrubbing
        if needsAnimation {
            if context.coordinator.displayLink == nil {
                context.coordinator.startDisplayLink(frameIntervalMS: viewModel.frameIntervalMS)
            }
        } else {
            // Read so a seek or ruler drag while stopped redraws the pane.
            _ = viewModel.playPositionMS
            context.coordinator.stopDisplayLink()
            uiView.setNeedsDisplay()
        }
    }

    class Coordinator: NSObject, MTKViewDelegate, UIGestureRecognizerDelegate, UIPencilInteractionDelegate {
        var bridge: XLMetalBridge?
        var viewModel: SequencerViewModel?
        var settings: PreviewSettings?
        var status: PreviewStatus?
        weak var mtkView: MTKView?
        /// J-2 — most recent selection name pushed into the bridge,
        /// so updateUIView can detect Δ vs. the live view-model
        /// state and repaint exactly when the selection changes.
        var lastPushedSelection: String = ""
        // J-4 (multi-select) — sorted-newline-joined extras keys.
        // Empty when the secondary selection is empty.
        var lastPushedExtras: String = ""
        // J-6 (sidebar canvas sync) — last group / view-object name
        // pushed into the bridge. Diff'd against the live view-model
        // value so picking in another tab doesn't repaint when
        // nothing relevant changed.
        var lastPushedGroup: String = ""
        var lastPushedObject: String = ""
        var lastPushedController: String = ""
        var lastPushedControllersTab: Bool = false
        /// J-2 — true while a one-finger pan started on the
        /// LayoutEditor's selected model and is dragging the model
        /// rather than the camera. Set in .began, cleared in .ended.
        var lastPushedRemoteSelection: [String: NSNumber] = [:]
        var draggingLayoutModel: Bool = false
        var layoutDragModelName: String? = nil
        /// A matrix created by drag; its size prompt opens once the drag ends.
        var pendingNewMatrixName: String? = nil
        /// J-13 — drag-to-move a selected view object. Mirrors
        /// `draggingLayoutModel` but routes through
        /// `bridge.moveViewObject` rather than `moveModel`.
        var draggingLayoutViewObject: Bool = false
        var layoutDragViewObjectName: String? = nil
        /// J-2 — index of the resize handle being dragged
        /// (0..3 corners), -1 when not dragging a handle.
        /// Mutually exclusive with `draggingLayoutModel`.
        var draggingLayoutHandle: Int = -1
        /// J-2 UX — pinch-on-model = uniform scale of the selected
        /// model. Mutually exclusive with camera-zoom pinch.
        var pinchingLayoutModel: Bool = false
        var pinchScaleModelName: String? = nil
        /// J-2 UX — two-finger twist on model = rotate Z of the
        /// selected model. Mutually exclusive with camera-rotate
        /// twist.
        var twistingLayoutModel: Bool = false
        var twistRotateModelName: String? = nil

        /// J-4 marquee — two-finger long-press + drag rectangle
        /// for multi-model selection on the LayoutEditor pane.
        /// Tracks the anchor + current touch in view coords; the
        /// `marqueeLayer` is the dashed overlay rendered above the
        /// MTKView. Disabled-recognizer list is restored on end so
        /// pinch/pan resume after the marquee completes.
        fileprivate var marqueeStart: CGPoint? = nil
        fileprivate var marqueeCurrent: CGPoint? = nil
        fileprivate var marqueeLayer: CAShapeLayer? = nil
        fileprivate weak var marqueePinch: UIPinchGestureRecognizer? = nil
        fileprivate weak var marqueeOneFingerPan: UIPanGestureRecognizer? = nil
        fileprivate weak var marqueeRotate: UIRotationGestureRecognizer? = nil
        // nonisolated(unsafe): touched from the nonisolated deinit. Real use is
        // main-thread-only (set/invalidated from display-link lifecycle calls).
        nonisolated(unsafe) var displayLink: CADisplayLink?
        private var lastDrawnMS: Int = -1
        /// Runs only while the camera turns to a tapped side of the view cube.
        nonisolated(unsafe) private var viewCubeLink: CADisplayLink?

        private var cameraPinch = CameraPinch()
        private var panLastTranslation: CGPoint = .zero
        private var orbitStartAngleX: Float = 0
        // nonisolated(unsafe): NSObjectProtocol isn't Sendable, but observers are
        // appended on the main thread during registerNotifications and only read
        // again in deinit.
        nonisolated(unsafe) private var notificationObservers: [NSObjectProtocol] = []

        // Allow pinch + rotate to fire together (plus the one-finger pan),
        // so rolling while pinching composes naturally.
        func gestureRecognizer(_ gestureRecognizer: UIGestureRecognizer,
                               shouldRecognizeSimultaneouslyWith other: UIGestureRecognizer) -> Bool {
            return true
        }

        // MARK: - Overlay button notifications

        /// Apply a per-bridge mutation if `objectName` (extracted from
        /// the notification's `object`) matches this pane's preview
        /// name. Refreshes the MTKView afterwards. `@MainActor` because
        /// every observer pins itself to `queue: .main` and the body
        /// touches main-actor state (`bridge`, `mtkView`).
        @MainActor
        private func applyToBridge(objectName: String?,
                                    previewName: String,
                                    block: (XLMetalBridge) -> Void) {
            guard let bridge, objectName == previewName else { return }
            block(bridge)
            mtkView?.setNeedsDisplay()
        }

        /// Register for zoom/reset notifications scoped to this preview's
        /// name. The overlay buttons in HousePreviewView post with the
        /// preview name as `object` so each pane picks up only its own.
        ///
        /// `Notification` isn't Sendable, so each observer extracts the
        /// Sendable bits (`object` as String, `userInfo` strings)
        /// before crossing into `MainActor.assumeIsolated` — Swift 6
        /// strict concurrency flags moving the whole notification
        /// across the boundary even though the assume-isolated body
        /// runs synchronously on the same thread.
        func registerNotifications(previewName: String) {
            let center = NotificationCenter.default
            let step: Float = 1.5
            notificationObservers.append(center.addObserver(
                forName: .previewZoomIn, object: nil, queue: .main
            ) { [weak self] note in
                let objectName = note.object as? String
                MainActor.assumeIsolated {
                    self?.applyToBridge(objectName: objectName,
                                         previewName: previewName) { b in
                        b.zoomCamera(byScale: step, dX: 0, dY: 0)
                    }
                }
            })
            notificationObservers.append(center.addObserver(
                forName: .previewZoomOut, object: nil, queue: .main
            ) { [weak self] note in
                let objectName = note.object as? String
                MainActor.assumeIsolated {
                    self?.applyToBridge(objectName: objectName,
                                         previewName: previewName) { b in
                        b.zoomCamera(byScale: 1 / step, dX: 0, dY: 0)
                    }
                }
            })
            notificationObservers.append(center.addObserver(
                forName: .previewZoomReset, object: nil, queue: .main
            ) { [weak self] note in
                let objectName = note.object as? String
                MainActor.assumeIsolated {
                    self?.applyToBridge(objectName: objectName,
                                         previewName: previewName) { b in
                        b.resetCameraZoom()
                    }
                }
            })
            notificationObservers.append(center.addObserver(
                forName: .previewResetCamera, object: nil, queue: .main
            ) { [weak self] note in
                let objectName = note.object as? String
                MainActor.assumeIsolated {
                    self?.applyToBridge(objectName: objectName,
                                         previewName: previewName) { b in
                        b.resetCamera()
                    }
                }
            })

            // Fit-all / fit-model — both resolve model bounds through
            // the document's render context, so we have to pull the
            // doc off the view model each time (it can change across
            // sequence loads).
            notificationObservers.append(center.addObserver(
                forName: .previewFitAll, object: nil, queue: .main
            ) { [weak self] note in
                let objectName = note.object as? String
                MainActor.assumeIsolated {
                    guard let self,
                          let bridge = self.bridge,
                          let viewModel = self.viewModel,
                          objectName == previewName else { return }
                    _ = bridge.fitAllModels(for: viewModel.document)
                    self.mtkView?.setNeedsDisplay()
                }
            })
            notificationObservers.append(center.addObserver(
                forName: .previewFitModel, object: nil, queue: .main
            ) { [weak self] note in
                let objectName = note.object as? String
                let modelName = note.userInfo?["name"] as? String ?? ""
                MainActor.assumeIsolated {
                    guard let self,
                          let bridge = self.bridge,
                          let viewModel = self.viewModel,
                          objectName == previewName else { return }
                    _ = bridge.fitModelNamed(modelName, for: viewModel.document)
                    self.mtkView?.setNeedsDisplay()
                }
            })

            // Image export — capture the current MTKView contents and push
            // the resulting UIImage through a share sheet. Scoped by preview
            // name like the zoom / reset observers above.
            notificationObservers.append(center.addObserver(
                forName: .previewSaveImage, object: nil, queue: .main
            ) { [weak self] note in
                let objectName = note.object as? String
                MainActor.assumeIsolated {
                    guard let self, objectName == previewName else { return }
                    self.captureAndShare()
                }
            })

            // Layout-group change — every pane drops its cached
            // background texture so the next draw reloads the correct
            // file for the new group. Not scoped by preview name: the
            // render context is shared across panes, so the change
            // applies globally.
            notificationObservers.append(center.addObserver(
                forName: Notification.Name("XLLayoutGroupChanged"),
                object: nil, queue: .main
            ) { [weak self] _ in
                MainActor.assumeIsolated {
                    guard let self else { return }
                    self.bridge?.invalidateBackgroundCache()
                    self.mtkView?.setNeedsDisplay()
                }
            })

            // J-2 — repaint the canvas after a Layout Editor model
            // edit that didn't go through the gesture path (keyboard
            // nudge, undo, sidebar property commit). Drag's
            // per-frame setNeedsDisplay handles the gesture path on
            // its own.
            notificationObservers.append(center.addObserver(
                forName: .layoutEditorModelMoved, object: nil, queue: .main
            ) { [weak self] note in
                let objectName = note.object as? String
                MainActor.assumeIsolated {
                    guard let self, objectName == previewName else { return }
                    self.mtkView?.setNeedsDisplay()
                }
            })

            // Viewpoint commands — scoped to this pane by previewName
            // (each pane has its own camera, so apply/save target the
            // correct one). The reply broadcasts via
            // `previewViewpointListChanged` so the overlay's menu can
            // refresh after a save/delete.
            notificationObservers.append(center.addObserver(
                forName: .previewViewpointCommand, object: nil, queue: .main
            ) { [weak self] note in
                let objectName = note.object as? String
                let action = (note.userInfo?["action"] as? String) ?? ""
                let name = note.userInfo?["name"] as? String
                MainActor.assumeIsolated {
                    guard let self, objectName == previewName else { return }
                    self.handleViewpointCommand(action: action, name: name)
                }
            })
        }

        private func handleViewpointCommand(action: String, name: String?) {
            guard let bridge, let viewModel else { return }
            let doc = viewModel.document
            switch action {
            case "refresh":
                break
            case "apply":
                guard let n = name else { return }
                _ = bridge.applyViewpointNamed(n, for: doc)
                settings?.orthographic = bridge.orthographic()
                mtkView?.setNeedsDisplay()
            case "save":
                guard let n = name, !n.isEmpty else { return }
                _ = bridge.saveCurrentView(as: n, for: doc)
            case "delete":
                guard let n = name else { return }
                _ = bridge.deleteViewpointNamed(n, for: doc)
            case "restore":
                bridge.restoreDefaultViewpoint(for: doc)
                settings?.orthographic = bridge.orthographic()
                mtkView?.setNeedsDisplay()
            default:
                return
            }
            // Broadcast the current (possibly updated) list back to the
            // overlay for this pane so its menu reflects the latest.
            let names = bridge.viewpointNames(for: doc)
            NotificationCenter.default.post(name: .previewViewpointListChanged,
                                            object: self.previewNameForNotifications,
                                            userInfo: ["names": names])
        }

        /// Captured at registration time so the command handler can
        /// echo back on the same channel the overlay listens on.
        fileprivate var previewNameForNotifications: String = ""

        /// Capture the current drawable into a UIImage and present a share
        /// sheet. `drawHierarchy(in:afterScreenUpdates:)` handles CAMetalLayer
        /// — `afterScreenUpdates: true` forces a redraw before the capture
        /// so the snapshot never misses the latest frame when playback is
        /// paused (the MTKView defaults to isPaused+enableSetNeedsDisplay).
        private func captureAndShare() {
            guard let mtkView else { return }
            // Ensure the layer is up-to-date for panes that aren't actively
            // animating. setNeedsDisplay alone isn't enough because the
            // snapshot happens synchronously.
            mtkView.setNeedsDisplay()
            let renderer = UIGraphicsImageRenderer(bounds: mtkView.bounds)
            let image = renderer.image { _ in
                mtkView.drawHierarchy(in: mtkView.bounds, afterScreenUpdates: true)
            }
            let activityVC = UIActivityViewController(activityItems: [image],
                                                     applicationActivities: nil)
            // iPad requires a source for the popover — anchor at the
            // preview's centre. On iPhone it's a sheet and the source is
            // ignored.
            if let popover = activityVC.popoverPresentationController {
                popover.sourceView = mtkView
                popover.sourceRect = CGRect(x: mtkView.bounds.midX,
                                            y: mtkView.bounds.midY,
                                            width: 0, height: 0)
                popover.permittedArrowDirections = []
            }
            Self.presentTopmost(activityVC)
        }

        /// Walk the foreground scene's root view controller chain and
        /// present from whatever is topmost — keeps the share sheet working
        /// whether or not another sheet/popover is already up.
        private static func presentTopmost(_ vc: UIViewController) {
            guard let scene = UIApplication.shared.connectedScenes
                .compactMap({ $0 as? UIWindowScene })
                .first(where: { $0.activationState == .foregroundActive })
                ?? UIApplication.shared.connectedScenes
                    .compactMap({ $0 as? UIWindowScene }).first,
                  let window = scene.keyWindow ?? scene.windows.first,
                  var presenter = window.rootViewController else { return }
            while let next = presenter.presentedViewController {
                presenter = next
            }
            presenter.present(vc, animated: true)
        }

        // MARK: - Gestures

        // Pinch handles both zoom (scale) and two-finger pan (centroid
        // translation). Carrying pan here side-steps a UIKit quirk where a
        // dedicated UIPanGestureRecognizer with min=2/max=2 refuses to begin
        // while pinch/rotate are active, even with simultaneous-recognition
        // enabled. Pinch fires the moment two fingers touch, so the centroid
        // delta gives us reliable two-finger pan for free.
        /// A live collaboration session waits for a drag, pinch or twist of
        /// layout objects to end before it sends the change.
        private func syncLayoutGesture() {
            let active = draggingLayoutModel || draggingLayoutHandle >= 0 || draggingLayoutViewObject
                || pinchingLayoutModel || twistingLayoutModel
            viewModel?.document.setLayoutGestureActive(active)
        }

        @objc func handlePinch(_ recognizer: UIPinchGestureRecognizer) {
            guard let bridge else { return }
            defer { syncLayoutGesture() }
            switch recognizer.state {
            case .began:
                // J-2 UX — pinch on the LayoutEditor's selected model body
                // = uniform scale. Pinch elsewhere stays camera zoom.
                pinchingLayoutModel = false
                if previewNameForNotifications == "LayoutEditor",
                   let viewModel,
                   let view = mtkView,
                   let sel = viewModel.layoutEditorSelectedModel,
                   !sel.isEmpty {
                    let centroid = recognizer.location(in: view)
                    let hit = bridge.pickModel(atScreenPoint: centroid,
                                                viewSize: view.bounds.size,
                                                for: viewModel.document)
                    if hit == sel,
                       bridge.beginPinchScale(forModel: sel,
                                              for: viewModel.document) {
                        pinchingLayoutModel = true
                        pinchScaleModelName = sel
                        viewModel.document.pushLayoutUndoSnapshot(forModel: sel)
                    }
                }
                // J-15 — pinch-to-scale on a selected view object.
                if !pinchingLayoutModel,
                   previewNameForNotifications == "LayoutEditor",
                   let viewModel,
                   let view = mtkView,
                   let voSel = viewModel.layoutEditorSelectedObject,
                   !voSel.isEmpty,
                   voSel != "2D Background" {
                    let centroid = recognizer.location(in: view)
                    let voHit = bridge.pickViewObject(atScreenPoint: centroid,
                                                       viewSize: view.bounds.size,
                                                       for: viewModel.document)
                    if voHit == voSel,
                       bridge.beginPinchScale(forViewObject: voSel,
                                               for: viewModel.document) {
                        viewModel.document.pushLayoutUndoSnapshot(forViewObject: voSel)
                        pinchingLayoutModel = true
                        pinchScaleModelName = voSel
                    }
                }
                if !pinchingLayoutModel {
                    cameraPinch.begin(recognizer)
                }
            case .changed:
                if pinchingLayoutModel, let viewModel {
                    _ = bridge.applyPinchScaleFactor(recognizer.scale,
                                                     for: viewModel.document)
                    mtkView?.setNeedsDisplay()
                    return
                }
                guard cameraPinch.apply(recognizer, to: bridge) else { return }
                mtkView?.setNeedsDisplay()
            case .ended, .cancelled, .failed:
                cameraPinch.end()
                if pinchingLayoutModel {
                    bridge.endPinchScale()
                    if let name = pinchScaleModelName {
                        NotificationCenter.default.post(
                            name: .layoutEditorModelMoved,
                            object: previewNameForNotifications,
                            userInfo: ["model": name])
                    }
                    pinchingLayoutModel = false
                    pinchScaleModelName = nil
                }
            default:
                break
            }
        }

        // MARK: - View cube

        /// Side of the orientation cube under the gesture, nil when it is off the cube.
        private func viewCubeSide(under recognizer: UIGestureRecognizer) -> Int? {
            guard let bridge, let view = mtkView else { return nil }
            let side = bridge.viewCubeSide(atScreenPoint: recognizer.location(in: view))
            return side >= 0 ? side : nil
        }

        /// With `framingSelection` the camera also centres and fits what is selected.
        private func turnToViewCubeSide(_ side: Int, framingSelection: Bool) {
            // The cube turns under the pointer; the next hover lights the right side.
            _ = bridge?.setViewCubeHighlight(-1)
            if framingSelection, let viewModel {
                bridge?.turn(toViewCubeSide: side, framingSelectionFor: viewModel.document)
            } else {
                bridge?.turn(toViewCubeSide: side)
            }
            viewCubeLink?.invalidate()
            let link = CADisplayLink(target: self, selector: #selector(viewCubeLinkFired))
            link.add(to: .main, forMode: .common)
            viewCubeLink = link
        }

        @objc private func viewCubeLinkFired() {
            if bridge?.stepViewCubeTurn() != true {
                viewCubeLink?.invalidate()
                viewCubeLink = nil
            }
            mtkView?.setNeedsDisplay()
        }

        @objc func handleOneFingerPan(_ recognizer: UIPanGestureRecognizer) {
            guard let bridge else { return }
            defer { syncLayoutGesture() }
            switch recognizer.state {
            case .began:
                // A drag that starts on the view cube always orbits, whatever
                // is behind it. By now the finger has already moved, so go
                // back to where it touched down.
                if let view = mtkView {
                    let now = recognizer.location(in: view)
                    let moved = recognizer.translation(in: view)
                    let start = CGPoint(x: now.x - moved.x, y: now.y - moved.y)
                    if bridge.viewCubeSide(atScreenPoint: start) >= 0 {
                        draggingLayoutModel = false
                        draggingLayoutHandle = -1
                        draggingLayoutViewObject = false
                        panLastTranslation = .zero
                        return
                    }
                }
                // J-3 (touch UX) — Add Model drag-to-size. If the
                // user picked a type from the Add menu, the next
                // drag creates the model at touch-down and sizes
                // it via the descriptor `BeginCreate` session as
                // the finger moves. Mirrors desktop's click-drag-
                // release flow.
                if previewNameForNotifications == "LayoutEditor",
                   let viewModel,
                   let view = mtkView,
                   let pendingType = viewModel.layoutPendingNewModelType {
                    let touch = recognizer.location(in: view)
                    if let newName = bridge.createModel(
                        ofType: pendingType,
                        atScreenPoint: touch,
                        viewSize: view.bounds.size,
                        for: viewModel.document) {
                        viewModel.layoutPendingNewModelType = nil
                        viewModel.layoutSelectSingle(newName)
                        if pendingType == "Matrix" {
                            pendingNewMatrixName = newName
                        }
                        // Polyline-style models enter mid-create
                        // mode after this drag; the .ended branch
                        // keeps the in-progress flag set so the
                        // next tap appends a vertex rather than
                        // creating a fresh model.
                        if bridge.modelUsesPolyPointLocation(newName,
                                                              for: viewModel.document) {
                            viewModel.layoutPolylineInProgress = newName
                        }
                        layoutDragModelName = newName
                        // Sentinel: any non-negative value routes
                        // .changed through `dragHandle`, which
                        // forwards to whichever `_dragSession`
                        // the bridge has open — including the
                        // creation session.
                        draggingLayoutHandle = 0
                        draggingLayoutModel = false
                        return
                    }
                }
                // J-3 (touch UX) — polyline mid-creation drag.
                // Each follow-on touch appends a vertex; pan
                // continues to size that new segment. Same
                // sentinel scheme as the fresh-create path so
                // .changed routes through `dragHandle`.
                if previewNameForNotifications == "LayoutEditor",
                   let viewModel,
                   let view = mtkView,
                   let polyName = viewModel.layoutPolylineInProgress {
                    let touch = recognizer.location(in: view)
                    if bridge.appendVertex(toPolyline: polyName,
                                            atScreenPoint: touch,
                                            viewSize: view.bounds.size,
                                            for: viewModel.document) {
                        layoutDragModelName = polyName
                        draggingLayoutHandle = 0
                        draggingLayoutModel = false
                        return
                    }
                }
                // J-2 — on the LayoutEditor pane, a one-finger drag
                // whose origin lands on a resize handle resizes the
                // selected model. If it lands on the model's body
                // (not a handle) it moves the model. Other panes
                // (and drags on empty space / unselected models /
                // 3D mode / locked models) keep the existing
                // camera-pan behaviour.
                draggingLayoutModel = false
                draggingLayoutHandle = -1
                draggingLayoutViewObject = false
                bridge.endSnap()
                layoutDragViewObjectName = nil
                // J-13 — drag-to-move a selected view object (2D
                // only for now). Checked BEFORE the model path so
                // a VO under the touch wins when the user has it
                // selected. 3D body-drag for VOs is deferred.
                if previewNameForNotifications == "LayoutEditor",
                   let viewModel,
                   let view = mtkView,
                   let voSel = viewModel.layoutEditorSelectedObject,
                   !voSel.isEmpty,
                   voSel != "2D Background" {
                    let touch = recognizer.location(in: view)
                    let viewSize = view.bounds.size
                    // J-14 — handle drag first (endpoints of a
                    // two-point ruler, corners of a boxed VO).
                    let voHandle = bridge.pickViewObjectHandle(atScreenPoint: touch,
                                                                viewSize: viewSize,
                                                                for: viewModel.document)
                    if voHandle >= 0 {
                        // J-17 — undo snapshot before the edit.
                        viewModel.document.pushLayoutUndoSnapshot(forViewObject: voSel)
                        draggingLayoutHandle = voHandle
                        layoutDragModelName = voSel
                        recognizer.setTranslation(.zero, in: view)
                    } else {
                        // J-13 (2D) / J-15 (3D) — body drag.
                        let voHit = bridge.pickViewObject(atScreenPoint: touch,
                                                           viewSize: viewSize,
                                                           for: viewModel.document)
                        if voHit == voSel {
                            if bridge.is3D() {
                                // 3D path uses the plane-anchor
                                // session; absolute-touch deltas
                                // are computed each .changed.
                                if bridge.beginBodyDrag3D(forViewObject: voSel,
                                                          atScreenPoint: touch,
                                                          viewSize: viewSize,
                                                          for: viewModel.document) {
                                    viewModel.document.pushLayoutUndoSnapshot(forViewObject: voSel)
                                    draggingLayoutViewObject = true
                                    layoutDragViewObjectName = voSel
                                }
                            } else {
                                viewModel.document.pushLayoutUndoSnapshot(forViewObject: voSel)
                                draggingLayoutViewObject = true
                                layoutDragViewObjectName = voSel
                                recognizer.setTranslation(.zero, in: view)
                            }
                        }
                    }
                }
                if previewNameForNotifications == "LayoutEditor",
                   !draggingLayoutViewObject,
                   let viewModel,
                   let view = mtkView,
                   let sel = viewModel.layoutEditorSelectedModel,
                   !sel.isEmpty {
                    let touch = recognizer.location(in: view)
                    let viewSize = view.bounds.size
                    // Handle hit-test runs first in both 2D and 3D —
                    // `pickHandle` returns a legacy handle id (corner,
                    // rotate, vertex, segment-CP, etc.) and the bridge
                    // opens a descriptor drag session for it. If no
                    // handle is hit, fall back to the 2D body-drag
                    // path. 3D body-drag requires camera-aware delta
                    // math we haven't shipped yet, so it gates on
                    // `!is3D()`.
                    let handle = bridge.pickHandle(atScreenPoint: touch,
                                                   viewSize: viewSize,
                                                   for: viewModel.document)
                    if handle >= 0 {
                        draggingLayoutHandle = handle
                        layoutDragModelName = sel
                        viewModel.document.pushLayoutUndoSnapshot(forModel: sel)
                        recognizer.setTranslation(.zero, in: view)
                    } else {
                        let hit = bridge.pickModel(atScreenPoint: touch,
                                                   viewSize: viewSize,
                                                   for: viewModel.document)
                        if hit == sel {
                            if bridge.is3D() {
                                // 3D body-drag: latch a plane-anchor
                                // through the model's centre Z so
                                // subsequent .changed updates can
                                // compute an absolute-touch-to-world
                                // delta. Falls through to orbit if
                                // the camera is parallel to the plane.
                                if bridge.beginBodyDrag3D(forModel: sel,
                                                          atScreenPoint: touch,
                                                          viewSize: viewSize,
                                                          for: viewModel.document) {
                                    draggingLayoutModel = true
                                    layoutDragModelName = sel
                                    // A body drag carries the Model Set peers along.
                                    viewModel.document.pushLayoutUndoSnapshot(forModels: [sel],
                                                                              includingSetPeers: true)
                                }
                            } else {
                                draggingLayoutModel = true
                                layoutDragModelName = sel
                                viewModel.document.pushLayoutUndoSnapshot(forModels: [sel],
                                                                          includingSetPeers: true)
                                recognizer.setTranslation(.zero, in: view)
                            }
                        }
                    }
                }
                if !draggingLayoutModel && draggingLayoutHandle < 0 && !draggingLayoutViewObject {
                    panLastTranslation = .zero
                }
            case .changed:
                // J-13/J-15 — view-object body drag. Runs before
                // the model paths so a VO drag doesn't fall
                // through to camera-pan.
                if draggingLayoutViewObject,
                   let view = mtkView,
                   let viewModel,
                   let name = layoutDragViewObjectName {
                    if bridge.is3D() {
                        // 3D — absolute-touch math, bridge tracks
                        // the latched plane anchor (shared with
                        // the model path via _bodyDrag3D state).
                        let touch = recognizer.location(in: view)
                        bridge.dragBody3D(toScreenPoint: touch,
                                          viewSize: view.bounds.size,
                                          for: viewModel.document)
                    } else {
                        let t = recognizer.translation(in: view)
                        bridge.moveViewObject(name,
                                              byDeltaDX: t.x,
                                              dY: t.y,
                                              viewSize: view.bounds.size,
                                              for: viewModel.document)
                        recognizer.setTranslation(.zero, in: view)
                    }
                    mtkView?.setNeedsDisplay()
                    return
                }
                if draggingLayoutHandle >= 0,
                   let view = mtkView,
                   let viewModel {
                    // Resize uses the absolute touch location (not a
                    // delta) so the dragged corner stays under the
                    // finger. The bridge anchors the opposite corner
                    // and rebuilds width/height/centre.
                    let touch = recognizer.location(in: view)
                    bridge.dragHandle(draggingLayoutHandle,
                                      toScreenPoint: touch,
                                      viewSize: view.bounds.size,
                                      for: viewModel.document)
                    mtkView?.setNeedsDisplay()
                    return
                }
                if draggingLayoutModel,
                   let view = mtkView,
                   let viewModel,
                   let name = layoutDragModelName {
                    if bridge.is3D() {
                        // 3D path uses the absolute touch point — the
                        // bridge tracks the latched plane anchor.
                        let touch = recognizer.location(in: view)
                        bridge.dragBody3D(toScreenPoint: touch,
                                          viewSize: view.bounds.size,
                                          for: viewModel.document)
                    } else {
                        let t = recognizer.translation(in: view)
                        bridge.moveModel(name,
                                         byDeltaDX: t.x,
                                         dY: t.y,
                                         viewSize: view.bounds.size,
                                         for: viewModel.document)
                        // Reset so the next .changed reports an
                        // incremental delta rather than a cumulative one.
                        recognizer.setTranslation(.zero, in: view)
                    }
                    mtkView?.setNeedsDisplay()
                    return
                }
                let t = recognizer.translation(in: mtkView)
                let dx = Float(t.x - panLastTranslation.x)
                let dy = Float(t.y - panLastTranslation.y)
                panLastTranslation = t
                if pinchingLayoutModel || cameraPinch.ownsCamera {
                    return
                }
                if bridge.is3D() {
                    // 3D orbit: drag right -> rotate Y; drag down -> rotate X
                    bridge.offsetCameraAngleX(dy * 0.4, angleY: dx * 0.4)
                } else {
                    bridge.panCamera(byScreenDX: dx, dY: dy)
                }
                mtkView?.setNeedsDisplay()
            case .ended, .cancelled, .failed:
                bridge.endSnap()
                mtkView?.setNeedsDisplay()
                if (draggingLayoutModel || draggingLayoutHandle >= 0),
                   let name = layoutDragModelName {
                    // Final summary refresh so the side panel sees
                    // the new centre + dimension values. Convention:
                    // object = previewName so the bridge coordinator
                    // can listen for repaint, model name in userInfo.
                    NotificationCenter.default.post(
                        name: .layoutEditorModelMoved,
                        object: previewNameForNotifications,
                        userInfo: ["model": name])
                }
                if draggingLayoutViewObject,
                   let voName = layoutDragViewObjectName {
                    NotificationCenter.default.post(
                        name: .layoutEditorModelMoved,
                        object: previewNameForNotifications,
                        userInfo: ["model": voName])
                }
                // J-15 — VO 3D body-drag uses the shared
                // `_bodyDrag3D…` state on the bridge, so we have
                // to close it here too. End-method clears the
                // target-is-VO flag.
                if draggingLayoutViewObject && bridge.is3D() {
                    bridge.endBodyDrag3D()
                }
                draggingLayoutViewObject = false
                layoutDragViewObjectName = nil
                if draggingLayoutHandle >= 0,
                   let viewModel {
                    // Clear active_axis on the model so the next pick
                    // starts clean (without this, MoveHandle3D's
                    // switch hits stale axis state on the next drag).
                    bridge.endHandleDrag(for: viewModel.document)
                }
                if draggingLayoutModel && bridge.is3D() {
                    bridge.endBodyDrag3D()
                }
                draggingLayoutModel = false
                draggingLayoutHandle = -1
                layoutDragModelName = nil
                if let matrix = pendingNewMatrixName, let viewModel {
                    pendingNewMatrixName = nil
                    viewModel.layoutNewMatrixToSize = matrix
                }
            default:
                break
            }
        }

        @objc func handleRotate(_ recognizer: UIRotationGestureRecognizer) {
            guard let bridge else { return }
            defer { syncLayoutGesture() }
            // UIRotationGestureRecognizer's sign is opposite of what feels right
            // for a "grab the house and turn it" gesture — rotating fingers
            // clockwise returns a positive rotation, but the camera yaw needs
            // to move counter-clockwise to make the scene follow the fingers.
            switch recognizer.state {
            case .began:
                // J-2 UX — twist on the LayoutEditor's selected model body
                // = rotate Z. Twist elsewhere stays camera-yaw.
                twistingLayoutModel = false
                if previewNameForNotifications == "LayoutEditor",
                   let viewModel,
                   let view = mtkView,
                   let sel = viewModel.layoutEditorSelectedModel,
                   !sel.isEmpty {
                    let centroid = recognizer.location(in: view)
                    let hit = bridge.pickModel(atScreenPoint: centroid,
                                                viewSize: view.bounds.size,
                                                for: viewModel.document)
                    if hit == sel,
                       bridge.beginTwistRotate(forModel: sel,
                                                for: viewModel.document) {
                        twistingLayoutModel = true
                        twistRotateModelName = sel
                        viewModel.document.pushLayoutUndoSnapshot(forModel: sel)
                    }
                }
                // J-15 — twist on a selected view object → rotate Z.
                if !twistingLayoutModel,
                   previewNameForNotifications == "LayoutEditor",
                   let viewModel,
                   let view = mtkView,
                   let voSel = viewModel.layoutEditorSelectedObject,
                   !voSel.isEmpty,
                   voSel != "2D Background" {
                    let centroid = recognizer.location(in: view)
                    let voHit = bridge.pickViewObject(atScreenPoint: centroid,
                                                       viewSize: view.bounds.size,
                                                       for: viewModel.document)
                    if voHit == voSel,
                       bridge.beginTwistRotate(forViewObject: voSel,
                                                for: viewModel.document) {
                        viewModel.document.pushLayoutUndoSnapshot(forViewObject: voSel)
                        twistingLayoutModel = true
                        twistRotateModelName = voSel
                    }
                }
                if !twistingLayoutModel {
                    orbitStartAngleX = bridge.cameraAngleY()
                }
            case .changed:
                if twistingLayoutModel, let viewModel {
                    _ = bridge.applyTwistRotationRadians(recognizer.rotation,
                                                          for: viewModel.document)
                    mtkView?.setNeedsDisplay()
                    return
                }
                let delta = -Float(recognizer.rotation) * 180.0 / .pi
                bridge.setCameraAngleX(bridge.cameraAngleX(),
                                       angleY: orbitStartAngleX + delta)
                mtkView?.setNeedsDisplay()
            case .ended, .cancelled, .failed:
                if twistingLayoutModel {
                    bridge.endTwistRotate()
                    if let name = twistRotateModelName {
                        NotificationCenter.default.post(
                            name: .layoutEditorModelMoved,
                            object: previewNameForNotifications,
                            userInfo: ["model": name])
                    }
                    twistingLayoutModel = false
                    twistRotateModelName = nil
                }
            default:
                break
            }
        }

        @objc func handleDoubleTap(_ recognizer: UITapGestureRecognizer) {
            if let side = viewCubeSide(under: recognizer) {
                turnToViewCubeSide(side, framingSelection: recognizer.modifierFlags.contains(.alternate))
                return
            }
            bridge?.resetCamera()
            mtkView?.setNeedsDisplay()
        }

        /// Phase J-2 (touch UX) — long-press on a handle posts a
        /// `.layoutEditorContextMenu` notification with the hit
        /// info. The LayoutEditorView observes this and presents a
        /// `.confirmationDialog` whose items match the hit type.
        @objc func handleLongPress(_ recognizer: UILongPressGestureRecognizer) {
            guard recognizer.state == .began,
                  previewNameForNotifications == "LayoutEditor",
                  let viewModel,
                  let bridge,
                  let view = mtkView else { return }
            if let side = viewCubeSide(under: recognizer) {
                turnToViewCubeSide(side, framingSelection: true)
                return
            }
            let point = recognizer.location(in: view)
            guard let info = bridge.inspectHandle(
                atScreenPoint: point,
                viewSize: view.bounds.size,
                for: viewModel.document
            ) else { return }
            NotificationCenter.default.post(
                name: .layoutEditorContextMenu,
                object: previewNameForNotifications,
                userInfo: info)
        }

        // MARK: - J-4 marquee (two-finger long-press + drag)

        /// Two-finger long-press + drag → multi-model rect select
        /// on the LayoutEditor pane. On `.began` we hide pinch /
        /// pan / rotate so a finger spread mid-marquee can't fire
        /// a zoom / orbit alongside, and draw a dashed overlay
        /// rect. On `.ended` we call the bridge's
        /// `pickModelsInRect:` and replace the selection.
        @objc func handleMarqueeLongPress(_ recognizer: UILongPressGestureRecognizer) {
            guard previewNameForNotifications == "LayoutEditor",
                  let view = mtkView,
                  let viewModel,
                  let bridge else { return }

            switch recognizer.state {
            case .began:
                // Bounce any conflicting recognizer that may have
                // already begun on the first finger, then disable
                // them for the marquee's duration. Re-enabled on
                // end / cancel.
                if let pan = marqueeOneFingerPan,
                   pan.state == .began || pan.state == .changed {
                    pan.isEnabled = false
                    pan.isEnabled = true
                }
                marqueeOneFingerPan?.isEnabled = false
                marqueePinch?.isEnabled = false
                marqueeRotate?.isEnabled = false

                let p = recognizer.location(in: view)
                marqueeStart = p
                marqueeCurrent = p
                showMarqueeOverlay(in: view)
                updateMarqueeOverlay()
            case .changed:
                guard marqueeStart != nil else { return }
                marqueeCurrent = recognizer.location(in: view)
                updateMarqueeOverlay()
            case .ended:
                defer { restoreRecognizersAfterMarquee() }
                guard let start = marqueeStart,
                      let end   = marqueeCurrent else {
                    hideMarqueeOverlay()
                    return
                }
                marqueeStart = nil
                marqueeCurrent = nil
                hideMarqueeOverlay()
                let rect = CGRect(x: min(start.x, end.x),
                                  y: min(start.y, end.y),
                                  width:  abs(end.x - start.x),
                                  height: abs(end.y - start.y))
                // Tiny rectangles (accidental hold-and-release) —
                // leave existing selection alone. 6 pt minimum on
                // either axis matches the effects grid threshold.
                if rect.width < 6 && rect.height < 6 { return }
                let hits = bridge.pickModels(in: rect,
                                              viewSize: view.bounds.size,
                                              for: viewModel.document)
                viewModel.layoutEditorSelection = Set(hits as [String])
                viewModel.layoutEditorSelectedModel = hits.first as String?
                NotificationCenter.default.post(
                    name: .layoutEditorModelMoved,
                    object: previewNameForNotifications,
                    userInfo: [:])
                view.setNeedsDisplay()
            case .cancelled, .failed:
                marqueeStart = nil
                marqueeCurrent = nil
                hideMarqueeOverlay()
                restoreRecognizersAfterMarquee()
            default:
                break
            }
        }

        private func restoreRecognizersAfterMarquee() {
            marqueeOneFingerPan?.isEnabled = true
            marqueePinch?.isEnabled = true
            marqueeRotate?.isEnabled = true
        }

        private func showMarqueeOverlay(in view: UIView) {
            if marqueeLayer == nil {
                let layer = CAShapeLayer()
                layer.fillColor = UIColor.systemBlue.withAlphaComponent(0.12).cgColor
                layer.strokeColor = UIColor.systemBlue.cgColor
                layer.lineWidth = 1.5
                layer.lineDashPattern = [4, 3]
                layer.zPosition = 1000
                view.layer.addSublayer(layer)
                marqueeLayer = layer
            }
            marqueeLayer?.isHidden = false
        }

        private func updateMarqueeOverlay() {
            guard let layer = marqueeLayer,
                  let start = marqueeStart,
                  let end   = marqueeCurrent else { return }
            let rect = CGRect(x: min(start.x, end.x),
                              y: min(start.y, end.y),
                              width:  abs(end.x - start.x),
                              height: abs(end.y - start.y))
            // CALayer geometry updates are implicitly animated; the
            // dashed rectangle would lag behind the finger. Wrap in
            // a no-animation transaction so it tracks live.
            CATransaction.begin()
            CATransaction.setDisableActions(true)
            layer.path = CGPath(rect: rect, transform: nil)
            CATransaction.commit()
        }

        private func hideMarqueeOverlay() {
            marqueeLayer?.isHidden = true
            marqueeLayer?.path = nil
        }

        // MARK: - Pencil interactions (J-3)

        /// Phase J-3 (touch UX) — Pencil 2 / Pencil Pro double-tap
        /// on the barrel. Cycles the axis tool on the selected
        /// model so the user can swap between Move / Scale /
        /// Rotate without going to the toolbar. Fires once on
        /// `.ended` so a rapid double-tap doesn't double-advance.
        /// Only acts when the editor pane has focus + a model is
        /// selected. iOS hands us the user's preferred action via
        /// `tap.action` (Switch Eraser / Show Palette / etc.); we
        /// override entirely since we don't have eraser semantics.
        func pencilInteraction(_ interaction: UIPencilInteraction,
                                didReceiveTap tap: UIPencilInteraction.Tap) {
            // Tap events are atomic (no phase) — fire once per
            // double-tap. Just gate by pane + selection.
            guard previewNameForNotifications == "LayoutEditor",
                  let viewModel,
                  let bridge,
                  let view = mtkView else { return }
            if bridge.cycleAxisToolForSelectedModel(for: viewModel.document),
               let sel = viewModel.layoutEditorSelectedModel {
                // Sync the SwiftUI toolbar's highlighted tool with
                // the new bridge-side axis_tool. The toolbar reads
                // from `settings.axisTool` (not the bridge), so
                // without this push the gizmo cycles but the
                // toolbar pill stays stale.
                let next = viewModel.document.axisTool(forModel: sel)
                if next != "none" {
                    settings?.axisTool = next
                }
                // Repaint + property-panel refresh via the standard
                // mutation notification.
                NotificationCenter.default.post(
                    name: .layoutEditorModelMoved,
                    object: previewNameForNotifications,
                    userInfo: ["model": sel])
                view.setNeedsDisplay()
            }
        }

        /// Phase J-3 (touch UX) — Pencil Pro squeeze on the barrel.
        /// Maps to layout-undo; LayoutEditorView listens for the
        /// notification and routes through its `performUndo()`.
        /// Fires once on `.ended` so a quick squeeze undoes one
        /// step, not the whole stack.
        func pencilInteraction(_ interaction: UIPencilInteraction,
                                didReceiveSqueeze squeeze: UIPencilInteraction.Squeeze) {
            guard squeeze.phase == .ended else { return }
            guard previewNameForNotifications == "LayoutEditor" else { return }
            NotificationCenter.default.post(
                name: .layoutEditorPencilUndo,
                object: previewNameForNotifications)
        }

        /// Phase J-2 (touch UX) — Pencil / trackpad hover.
        /// `UIHoverGestureRecognizer` fires for both Pencil hover
        /// (M2+ iPads, Pencil 2 / Pencil Pro) and trackpad pointer
        /// movement on any iPad. The bridge does a quick hit-test
        /// and updates `highlighted_handle` on the selected model
        /// so `DrawAxisTool` tints the matched axis yellow — the
        /// touch equivalent of desktop's mouse-hover affordance.
        @objc func handleHover(_ recognizer: UIHoverGestureRecognizer) {
            guard previewNameForNotifications == "LayoutEditor",
                  let viewModel,
                  let bridge,
                  let view = mtkView else { return }
            switch recognizer.state {
            case .began, .changed:
                let point = recognizer.location(in: view)
                let size = view.bounds.size
                let side = bridge.viewCubeSide(atScreenPoint: point)
                if bridge.setViewCubeHighlight(side) { view.setNeedsDisplay() }
                let changed = side >= 0
                    ? bridge.clearHoveredHandle(for: viewModel.document)
                    : bridge.setHoveredHandleAtScreenPoint(
                        point, viewSize: size, for: viewModel.document)
                if changed { view.setNeedsDisplay() }
            case .ended, .cancelled, .failed:
                if bridge.setViewCubeHighlight(-1) { view.setNeedsDisplay() }
                if bridge.clearHoveredHandle(for: viewModel.document) {
                    view.setNeedsDisplay()
                }
            default:
                break
            }
        }

        /// Phase J-2 — single-tap selects the topmost model under the
        /// touch on the LayoutEditor pane only. Other panes ignore the
        /// tap (the recognizer is installed for everyone, but the
        /// handler is preview-name gated). 3D mode currently bails
        /// (full ray-cast hit testing lands with the gizmo work).
        @objc func handleSingleTap(_ recognizer: UITapGestureRecognizer) {
            if let side = viewCubeSide(under: recognizer) {
                turnToViewCubeSide(side, framingSelection: recognizer.modifierFlags.contains(.alternate))
                return
            }
            // Color Dropper (desktop View ▸ Windows ▸ Color Dropper).
            // When dropper mode is armed, a tap on ANY preview samples
            // the node colour under the touch and pushes it to recent
            // colours, then disarms (one-shot, matching the desktop
            // eyedropper). Checked before the LayoutEditor guard so it
            // works on the House / Model previews too.
            if let viewModel, viewModel.colorDropperActive,
               let bridge, let view = mtkView {
                let pt = recognizer.location(in: view)
                if let hex = bridge.sampledColorHexNearPoint(
                    pt, viewSize: view.bounds.size,
                    for: viewModel.document) {
                    viewModel.colorDropperSampled(hex: hex)
                } else {
                    viewModel.colorDropperMissed()
                }
                return
            }
            // Node Inspect (desktop layout hover tooltip). When armed,
            // a tap on any preview reports the node under the touch.
            if let viewModel, viewModel.nodeInspectActive,
               let bridge, let view = mtkView {
                let pt = recognizer.location(in: view)
                if let info = bridge.nodeInfoNearPoint(
                    pt, viewSize: view.bounds.size,
                    for: viewModel.document) {
                    viewModel.nodeInspectHit(
                        model: info["model"] as? String ?? "",
                        node: (info["node"] as? NSNumber)?.intValue ?? 0,
                        channel: (info["channel"] as? NSNumber)?.intValue ?? 0,
                        controller: info["controller"] as? String ?? "",
                        port: info["port"] as? String ?? "")
                } else {
                    viewModel.nodeInspectMissed()
                }
                return
            }
            guard previewNameForNotifications == "LayoutEditor",
                  let viewModel,
                  let bridge,
                  let view = mtkView else { return }
            let point = recognizer.location(in: view)
            let size = view.bounds.size
            // J-3 (touch UX) — polyline mid-creation. Each follow-
            // on tap appends a vertex to the in-progress polyline.
            // Checked before the fresh-model branch so the second-
            // through-Nth tap routes here instead of starting a
            // new model.
            if let polyName = viewModel.layoutPolylineInProgress {
                if bridge.appendVertex(toPolyline: polyName,
                                        atScreenPoint: point,
                                        viewSize: size,
                                        for: viewModel.document) {
                    // Tap-only: commit the BeginExtend session so
                    // the new vertex stays put. The next tap opens
                    // a fresh AddHandle + BeginExtend cycle.
                    bridge.endHandleDrag(for: viewModel.document)
                    NotificationCenter.default.post(
                        name: .layoutEditorModelMoved,
                        object: previewNameForNotifications,
                        userInfo: ["model": polyName])
                    view.setNeedsDisplay()
                }
                return
            }
            // J-4 (import) — pending .xmodel import. The user
            // already picked a file via the importer sheet; this
            // tap drops it at the touch point. Run before the
            // creation-mode branch so a stray creation flag
            // doesn't intercept.
            if let importPath = viewModel.layoutPendingImportPath {
                // PR #6365 parity — multi-model xmodel files return
                // multiple names. The primary lands at the touch
                // point; siblings get batch-placed to the right.
                // Select the primary single-mode when there's only
                // one, or multi-select the whole batch so the user
                // can immediately reposition them as a group.
                let importedNames: [String]?
                if let mode = viewModel.layoutPendingImportGdtfMode {
                    importedNames = bridge.importGdtf(
                        fromPath: importPath,
                        mode: mode,
                        atScreenPoint: point,
                        viewSize: size,
                        targetLayoutGroup: viewModel.layoutPendingImportTargetGroup,
                        for: viewModel.document)
                } else {
                    importedNames = bridge.importXmodel(
                        fromPath: importPath,
                        atScreenPoint: point,
                        viewSize: size,
                        targetLayoutGroup: viewModel.layoutPendingImportTargetGroup,
                        for: viewModel.document)
                }
                if let names = importedNames,
                   let primary = names.first {
                    viewModel.layoutImportNotice = bridge.lastImportNameChangesMessage
                    viewModel.layoutPendingImportPath = nil
                    viewModel.layoutPendingImportTargetGroup = nil
                    viewModel.layoutPendingImportGdtfMode = nil
                    if names.count == 1 {
                        viewModel.layoutSelectSingle(primary)
                    } else {
                        viewModel.layoutSelectSingle(primary)
                        for extra in names.dropFirst() {
                            viewModel.layoutEditorSelection.insert(extra)
                        }
                    }
                    NotificationCenter.default.post(
                        name: .layoutEditorModelMoved,
                        object: previewNameForNotifications,
                        userInfo: ["model": primary])
                    view.setNeedsDisplay()
                }
                return
            }
            // J-3 (touch UX) — Add Model. Tap-without-drag: the
            // user picked a type but didn't drag, so commit the
            // model at its `CreateDefaultModel` geometry. The
            // pan handler's drag-to-size path takes over when
            // there IS movement; this branch only fires when the
            // gesture never qualified as a pan.
            if let type = viewModel.layoutPendingNewModelType {
                if let newName = bridge.createModel(ofType: type,
                                                     atScreenPoint: point,
                                                     viewSize: size,
                                                     for: viewModel.document) {
                    viewModel.layoutPendingNewModelType = nil
                    viewModel.layoutSelectSingle(newName)
                    if type == "Matrix" {
                        viewModel.layoutNewMatrixToSize = newName
                    }
                    // Polyline-style models stay in "append vertex"
                    // mode until the user taps Done. Single-vertex
                    // models commit the BeginCreate session here.
                    if bridge.modelUsesPolyPointLocation(newName,
                                                         for: viewModel.document) {
                        viewModel.layoutPolylineInProgress = newName
                        bridge.endHandleDrag(for: viewModel.document)
                    } else {
                        bridge.endHandleDrag(for: viewModel.document)
                    }
                    NotificationCenter.default.post(
                        name: .layoutEditorModelMoved,
                        object: previewNameForNotifications,
                        userInfo: ["model": newName])
                    view.setNeedsDisplay()
                }
                return
            }
            // 3D-only: tapping the active centre handle cycles
            // translate / scale / rotate (mirrors desktop
            // LayoutPanel.cpp:3725). Try this first so the tap is
            // consumed before model-selection runs.
            if bridge.handleCenterHandleTap(atScreenPoint: point,
                                             viewSize: size,
                                             for: viewModel.document) {
                // Sync the SwiftUI toolbar's highlighted tool with
                // the bridge-side axis_tool we just advanced.
                if let sel = viewModel.layoutEditorSelectedModel {
                    let next = viewModel.document.axisTool(forModel: sel)
                    if next != "none" {
                        settings?.axisTool = next
                    }
                }
                view.setNeedsDisplay()
                return
            }
            // J-13 — heightmap edit short-circuit. When the user
            // has armed terrain edit mode for a specific terrain,
            // taps on the canvas modify its heightmap rather than
            // selecting models. The bridge returns NO if the touch
            // misses the terrain footprint, in which case we fall
            // through to normal pick.
            if let terrainName = viewModel.terrainEditTarget {
                let signed = viewModel.terrainEditRaise
                    ? viewModel.terrainEditDelta
                    : -viewModel.terrainEditDelta
                // J-17 — snapshot PointData BEFORE the edit so
                // each tap is independently undoable.
                viewModel.document.pushTerrainHeightmapUndoSnapshot(terrainName)
                let ok = bridge.editTerrainHeight(terrainName,
                                                   atScreenPoint: point,
                                                   viewSize: size,
                                                   delta: signed,
                                                   brushRadiusPoints: viewModel.terrainEditBrushPoints,
                                                   for: viewModel.document)
                if ok {
                    NotificationCenter.default.post(
                        name: .layoutEditorModelMoved,
                        object: previewNameForNotifications,
                        userInfo: ["model": terrainName])
                    view.setNeedsDisplay()
                    return
                }
                // Miss falls through so the user can still tap
                // elsewhere to select a different object.
            }
            // Bridge hit-test returns the model name (or nil for empty
            // space). Tap on empty space deselects so the side panel
            // collapses its property form back to the model list.
            let hit = bridge.pickModel(atScreenPoint: point,
                                       viewSize: size,
                                       for: viewModel.document)
            // J-13 — when no model is under the touch, try view
            // objects. Selecting one flips the sidebar to the
            // Objects tab via the J-11 mutex.
            // J-20.6 — but only when the user is NOT actively on
            // the Models tab. Otherwise tapping empty space picks
            // up things like the House mesh, which is on the
            // Objects tab — the user expects an empty-space tap
            // to simply deselect.
            if hit == nil && viewModel.layoutEditorActiveTab != "models" {
                if let voHit = bridge.pickViewObject(atScreenPoint: point,
                                                       viewSize: size,
                                                       for: viewModel.document) {
                    // A controller placement box belongs to the Controllers
                    // tab, not the Objects tab — routing it through
                    // layoutEditorSelectedObject would flip the sidebar to a
                    // tab that doesn't list it.
                    if let ctrl = viewModel.document.controllerName(forViewObject: voHit) {
                        viewModel.layoutEditorSelectedController = ctrl
                    } else {
                        viewModel.layoutEditorSelectedObject = voHit
                    }
                    return
                }
            }
            if viewModel.layoutEditMode {
                // J-4 (multi-select) — toggle membership. Tap on
                // empty space is treated as a no-op so the user
                // doesn't accidentally wipe a selection by missing
                // a model with a finger. They use the toolbar's
                // Clear / Done to leave edit mode entirely.
                if let name = hit, !name.isEmpty {
                    if viewModel.layoutEditorSelection.contains(name) {
                        viewModel.layoutEditorSelection.remove(name)
                        // If the primary just got dropped, promote
                        // whatever's still in the set to the
                        // primary slot so the gizmo / action bar
                        // re-anchor cleanly.
                        if viewModel.layoutEditorSelectedModel == name {
                            viewModel.layoutEditorSelectedModel =
                                viewModel.layoutEditorSelection.first
                        }
                    } else {
                        viewModel.layoutEditorSelection.insert(name)
                        // Most-recently-tapped becomes the primary
                        // — matches Adobe / Figma "last-clicked is
                        // the key model" convention. Align/match
                        // ops use this as the leader.
                        viewModel.layoutEditorSelectedModel = name
                    }
                }
            } else {
                // Single-select: replace selection wholesale.
                viewModel.layoutEditorSelectedModel = hit
                if let name = hit, !name.isEmpty {
                    viewModel.layoutEditorSelection = [name]
                } else {
                    viewModel.layoutEditorSelection.removeAll()
                }
            }
        }

        // MARK: - Display link

        func startDisplayLink(frameIntervalMS: Int) {
            stopDisplayLink()
            let link = CADisplayLink(target: self, selector: #selector(displayLinkFired))
            let fps = max(1, 1000 / max(frameIntervalMS, 1))
            link.preferredFramesPerSecond = fps
            link.add(to: .main, forMode: .common)
            displayLink = link
        }

        func stopDisplayLink() {
            displayLink?.invalidate()
            displayLink = nil
        }

        @objc func displayLinkFired() {
            guard let viewModel else { return }
            let currentMS = viewModel.playPositionMS
            if currentMS != lastDrawnMS {
                lastDrawnMS = currentMS
                mtkView?.setNeedsDisplay()
            }
        }

        // MARK: - MTKViewDelegate

        func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) {
            let scale = view.contentScaleFactor
            bridge?.setDrawableSize(size, scale: scale)
            // The MTKView is configured with `isPaused = true` +
            // `enableSetNeedsDisplay = true` so it only renders
            // on explicit redraw requests. Without this kick,
            // resizing the sidebar (or hide/show) leaves the
            // last-rendered texture stretched to fit the new
            // drawable until the user taps something — which
            // misaligns the camera projection used for hit-
            // testing, so taps land at the wrong cells.
            view.setNeedsDisplay()
        }

        func draw(in view: MTKView) {
            guard let viewModel, let bridge else { return }
            bridge.drawModels(for: viewModel.document, atMS: Int32(viewModel.playPositionMS), pointSize: 2.0)
            if bridge.modelsWereBusy() {
                DispatchQueue.main.asyncAfter(deadline: .now() + 0.1) { [weak view] in
                    view?.setNeedsDisplay()
                }
            }
            // Post the bridge's diagnostic state to the host so the
            // overlay banner can decide whether to surface a message.
            // Cheap (two property reads) and the @Observable update
            // collapses to a no-op when the values haven't changed.
            if let status {
                status.update(reason: bridge.errorReason(),
                              rendered: bridge.hasRenderedSuccessfully())
            }
        }

        deinit {
            // Inline cleanup — deinit is nonisolated, so we can't call the
            // @MainActor stopDisplayLink() method. Invalidate directly.
            displayLink?.invalidate()
            displayLink = nil
            viewCubeLink?.invalidate()
            for obs in notificationObservers {
                NotificationCenter.default.removeObserver(obs)
            }
        }
    }
}
