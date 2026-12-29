import Board
import Meaning
import SwiftUI
import UIKit.UIGestureRecognizerSubclass

/// What the times of a screen are counted to.
struct Moment: Hashable {
    var now: Instant
    var zone: TimeZone

    func text(_ time: Instant?) -> String { Texts.moment(time, now: now, in: zone) }
    func age(_ time: Instant?) -> String { Texts.age(time, now: now) }
    func isJustNow(_ time: Instant) -> Bool { time.seconds(to: now) < 60 }

    /// "since 11:52 · 8 min". Empty when it is not known.
    func since(_ time: Instant?) -> String {
        guard let time else { return "" }
        return "since \(text(time)) · \(isJustNow(time) ? "just now" : age(time))"
    }
}

extension EnvironmentValues {
    /// Of a board with invented data. Nil for the real clock.
    @Entry var fixedNow: Instant?
    /// The seconds between two ticks of `AtMoment`.
    @Entry var momentStep = 10.0
}

/// Draws its content again as time goes on. While there is no connection, the moment is the one at which the
/// copy was true, so an old copy does not grow older by itself.
struct AtMoment<Content: View>: View {
    let state: BoardState
    /// For what is not true for ever in an old copy either.
    var isAlwaysNow = false
    @ViewBuilder var content: (Moment) -> Content
    @Environment(\.fixedNow) private var fixedNow
    @Environment(\.momentStep) private var step
    @Environment(\.timeZone) private var zone

    var body: some View {
        // No text here changes more often than each minute, and the step is how late one can be. Between two
        // ticks the moment stays the same, so a change draws only what it changed.
        TimelineView(.periodic(from: Date(timeIntervalSinceReferenceDate: 0), by: step)) { tick in
            let now = fixedNow ?? Instant(tick.date)
            content(Moment(now: state.isLive || isAlwaysNow ? now : state.dataAt ?? now, zone: zone))
        }
    }
}

/// The newest value, but while it is held the one from before.
@MainActor
final class Held<Value> {
    private var value: Value?

    /// Also while it is held, `isHarmless` lets a value through that moves nothing.
    func take(_ newest: Value, isHeld: Bool, isHarmless: (_ after: Value) -> Bool = { _ in false }) -> Value {
        if isHeld, let value, !isHarmless(value) { return value }
        value = newest
        return newest
    }
}

/// What was worked out last, for as long as what it was worked out from is the same.
@MainActor
final class Memo<Key: Equatable, Value> {
    private var last: (key: Key, value: Value)?

    func callAsFunction(_ key: Key, _ work: () -> Value) -> Value {
        if let last, last.key == key { return last.value }
        let value = work()
        last = (key, value)
        return value
    }
}

/// Whether a finger is on a list, the list still runs on after it, or a menu is open that a long press
/// began. Nothing should move there then.
@MainActor
@Observable
final class Touch {
    fileprivate(set) var isOn = false
}

/// Another row for the top of a list, once: the one there is gone.
struct Jump: Hashable {
    var row: String
    /// Another one each time.
    var number: Int
}

/// The ID of what is above the first row of a list.
private let listStart = "top"

extension BoardLook {
    /// Whether the list with this name shows its first row, as far as it is known.
    func isAtTop(of list: String) -> Bool { (tops[list] ?? listStart) == listStart }
}

/// A list that keeps its place: when something comes in above, when the device is turned, and when the
/// other layout shows it. What is in it needs IDs that are texts.
///
/// It is no `List`, as that one does not say which row is at its top.
struct KeptScroll<Content: View>: View {
    let name: String
    let look: BoardLook
    var touch: Touch?
    var jump: Jump?
    @ViewBuilder var content: Content

    var body: some View {
        // Another list begins where that one was, and all of them at their tops after a reset.
        KeptList(name: name, look: look, touch: touch, jump: jump, content: content).id("\(look.resets) \(name)")
    }
}

private struct KeptList<Content: View>: View {
    let name: String
    let look: BoardLook
    let touch: Touch?
    let jump: Jump?
    let content: Content
    /// The row at the top. In a state of the view, as the list goes back to its last known value whenever this
    /// is drawn and has another one, also in the middle of a swipe.
    @State private var top: String?
    @State private var settling = Settling()
    @State private var width = 0.0

    init(name: String, look: BoardLook, touch: Touch?, jump: Jump?, content: Content) {
        self.name = name
        self.look = look
        self.touch = touch
        self.jump = jump
        self.content = content
        _top = State(initialValue: look.tops[name] ?? listStart)
    }

    var body: some View {
        ScrollViewReader { scroller in
            ScrollView {
                LazyVStack(alignment: .leading, spacing: 0) {
                    // Shows what comes in above the first row, as a list keeps its first line where it is.
                    Color.clear.frame(height: 1).id(listStart)
                    content
                }
                .scrollTargetLayout()
                .background { if let touch { TouchWatch(touch: touch) } }
            }
            .scrollPosition(id: $top, anchor: .top)
            .onChange(of: top) { if let top, !settling.isOn { look.tops[name] = top } }
            .onChange(of: jump) { if let jump { top = jump.row } }
            .onGeometryChange(for: Double.self, of: { $0.size.width }) {
                settling.isOn = true
                width = $0
            }
            .task(id: width) { await settle(scroller) }
            .onDisappear { settling.isOn = true }
        }
    }

    /// A new list, and one of another width, moves until its bars and its rows have their heights. What is at
    /// its top until then is not where one was.
    private func settle(_ scroller: ScrollViewProxy) async {
        settling.isOn = true
        try? await Task.sleep(for: .milliseconds(300))
        if Task.isCancelled { return }
        if let id = look.tops[name] { scroller.scrollTo(id, anchor: .top) }
        try? await Task.sleep(for: .milliseconds(100))
        if !Task.isCancelled { settling.isOn = false }
    }

    private final class Settling {
        var isOn = true
    }
}

/// Watches the fingers on the scroll view that it is in, and takes nothing from them. SwiftUI has no way to:
/// a gesture of its own on a list keeps the list from scrolling, and the phases of scrolling came with
/// iOS 18.
struct TouchWatch: UIViewRepresentable {
    let touch: Touch

    func makeUIView(context: Context) -> WatchView { WatchView(touch: touch) }
    func updateUIView(_ view: WatchView, context: Context) {}

    final class WatchView: UIView {
        private let recognizer: Recognizer

        init(touch: Touch) {
            recognizer = Recognizer(touch: touch)
            super.init(frame: .zero)
        }

        required init?(coder: NSCoder) { nil }

        override func didMoveToWindow() {
            super.didMoveToWindow()
            recognizer.view?.removeGestureRecognizer(recognizer)
            guard window != nil else {
                recognizer.touch.isOn = false
                return
            }
            var above = superview
            while let view = above, !(view is UIScrollView) { above = view.superview }
            above?.addGestureRecognizer(recognizer)
        }
    }

    /// Never recognizes anything.
    final class Recognizer: UIGestureRecognizer {
        let touch: Touch
        private var end: Task<Void, Never>?
        /// Whether a menu has no look before it opens. iPadOS 17 gives it one from the start, for good.
        private var hasLookOnlyOpen = false

        init(touch: Touch) {
            self.touch = touch
            super.init(target: nil, action: nil)
            cancelsTouchesInView = false
            delaysTouchesEnded = false
        }

        override func canPrevent(_ other: UIGestureRecognizer) -> Bool { false }
        override func canBePrevented(by other: UIGestureRecognizer) -> Bool { false }

        override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent) {
            end?.cancel()
            touch.isOn = true
            // No menu is open yet, or it would have taken the finger.
            hasLookOnlyOpen = !hasMenuWithLook
        }

        override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent) { lifted(event) }
        override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent) { lifted(event) }

        private func lifted(_ event: UIEvent) {
            let left = event.touches(for: self) ?? []
            if left.allSatisfy({ $0.phase == .ended || $0.phase == .cancelled }) { state = .failed }
        }

        /// Also when the system ends the touch in another way.
        override func reset() {
            super.reset()
            end = Task { [weak self] in
                repeat {
                    try? await Task.sleep(for: .milliseconds(100))
                    if Task.isCancelled { return }
                } while self?.isMoving == true || self?.hasOpenMenu == true
                self?.touch.isOn = false
            }
        }

        private var isMoving: Bool {
            guard let list = view as? UIScrollView else { return false }
            return list.isTracking || list.isDragging || list.isDecelerating
        }

        /// SwiftUI does not say when a menu closes.
        private var hasOpenMenu: Bool { hasLookOnlyOpen ? hasMenuWithLook : isCovered }

        /// The menus of SwiftUI are interactions of the view that all of a page is in.
        private var hasMenuWithLook: Bool {
            sequence(first: view, next: { $0?.superview }).contains { place in
                place?.interactions.contains {
                    ($0 as? UIContextMenuInteraction).map { $0.menuAppearance != .unknown } == true
                } == true
            }
        }

        /// Whether a finger would meet something over the whole page, as an open menu lies over it in the window.
        private var isCovered: Bool {
            guard let list = view, let window = list.window else { return false }
            let middle = list.convert(CGPoint(x: list.bounds.midX, y: list.bounds.midY), to: window)
            guard let hit = window.hitTest(middle, with: nil),
                let page = sequence(first: list, next: \.superview).first(where: { $0.superview === window })
            else { return false }
            return !hit.isDescendant(of: page)
        }
    }
}
