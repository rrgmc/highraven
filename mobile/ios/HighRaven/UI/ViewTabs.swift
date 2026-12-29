import Board
import Meaning
import SwiftUI
import UIKit

/// My views on a phone, a tab each, with one more button that adds a view.
struct ViewTabs: View {
    let parts: BoardParts

    var body: some View {
        let views = parts.views.views
        let shown = parts.look.shownView(of: views)?.id
        TabRow(shown: shown) {
            ForEach(views.views) { view in
                TabButton(text: view.shownName, isShown: view.id == shown) { parts.viewDesk.show(view.id) }
                    .modifier(WithViewMenu(view: view, parts: parts, isColumn: false))
                    .id(Optional(view.id))
            }
            Button(action: parts.viewDesk.openAdd) {
                Image(systemName: "plus")
                    .font(.subheadline.weight(.medium))
                    .frame(minWidth: 44, minHeight: 44)
                    .contentShape(.rect)
            }
            .buttonStyle(.plain)
            .foregroundStyle(.secondary)
            .accessibilityLabel("Add a view")
        }
        .background(.bar)
    }
}

/// Gives a view its menu, by a long press and as actions of VoiceOver.
struct WithViewMenu: ViewModifier {
    let view: SavedView
    let parts: BoardParts
    /// The views are one below the other, as in browse.
    let isColumn: Bool

    func body(content: Content) -> some View {
        let views = parts.views.views.views
        let place = views.firstIndex { $0.id == view.id } ?? 0
        content
            .contextMenu {
                Section {
                    if let type = view.knownType {
                        Button(type.formTitle, systemImage: ViewFormButton.symbol) { parts.viewDesk.openForm(view.id) }
                    }
                    ViewLayoutPicker(view: view, parts: parts)
                    ForEach(ViewAction.allCases, id: \.self) { action in
                        let isPossible = action.isPossible(at: place, of: views.count)
                        Button(role: action == .delete ? .destructive : nil) {
                            act(action)
                        } label: {
                            Label(action.label(isColumn: isColumn), systemImage: action.symbol(isColumn: isColumn))
                            if action == .delete && !isPossible { Text("The last view cannot be deleted.") }
                        }
                        .disabled(!isPossible)
                    }
                } header: {
                    Text(view.shownName)
                }
            }
            .accessibilityActions {
                if let type = view.knownType { Button(type.formTitle) { parts.viewDesk.openForm(view.id) } }
                // Not one for each of them, which could be many.
                if view.knownType == .sessions {
                    Button("Layout…") { parts.viewDesk.openForm(view.id, isAboutTheLayout: true) }
                }
                ForEach(ViewAction.allCases.filter { $0.isPossible(at: place, of: views.count) }, id: \.self) {
                    action in
                    Button(action.label(isColumn: isColumn)) { act(action) }
                }
            }
    }

    private func act(_ action: ViewAction) {
        let desk = parts.viewDesk
        switch action {
        case .rename: desk.openRename(view.id)
        case .moveBack: move(by: -1)
        case .moveOn: move(by: 1)
        case .duplicate: withAnimation { desk.duplicate(view.id) }
        case .delete: desk.askToDelete(view.id)
        }
    }

    private func move(by places: Int) {
        withAnimation { parts.viewDesk.move(view.id, by: places) }
        let views = parts.views.views.views
        let place = (views.firstIndex { $0.id == view.id } ?? 0) + 1
        AccessibilityNotification.Announcement("\(view.shownName): \(place) of \(views.count)").post()
    }
}

extension ViewAction {
    func label(isColumn: Bool) -> String {
        switch self {
        case .rename: "Rename…"
        case .moveBack: isColumn ? "Move up" : "Move left"
        case .moveOn: isColumn ? "Move down" : "Move right"
        case .duplicate: "Duplicate"
        case .delete: "Delete…"
        }
    }

    func symbol(isColumn: Bool) -> String {
        switch self {
        case .rename: "pencil"
        case .moveBack: isColumn ? "arrow.up" : "arrow.left"
        case .moveOn: isColumn ? "arrow.down" : "arrow.right"
        case .duplicate: "plus.square.on.square"
        case .delete: "trash"
        }
    }
}

/// In the bar of a view: its settings. None for a type that is not known.
struct ViewFormButton: View {
    static var symbol: String { "line.3.horizontal.decrease" }

    let view: SavedView?
    let parts: BoardParts

    var body: some View {
        if let view, let type = view.knownType {
            Button(type.formTitle, systemImage: Self.symbol) { parts.viewDesk.openForm(view.id) }
        }
    }
}

/// Tells of a swipe to the side over what this is behind. A gesture of SwiftUI on a list would keep it from
/// scrolling, and pages of the system would hold every view at once.
struct SwipeWatch: UIViewRepresentable {
    /// To the next one, or to the one before.
    let swiped: (_ places: Int) -> Void

    func makeUIView(context: Context) -> WatchView { WatchView() }
    func updateUIView(_ view: WatchView, context: Context) { view.swiped = swiped }

    final class WatchView: UIView, UIGestureRecognizerDelegate {
        var swiped: (Int) -> Void = { _ in }
        private var recognizers: [UISwipeGestureRecognizer] = []
        private weak var touch: UITouch?

        override func didMoveToWindow() {
            super.didMoveToWindow()
            for recognizer in recognizers { recognizer.view?.removeGestureRecognizer(recognizer) }
            recognizers = []
            guard window != nil else { return }
            // The view of the page, which all that is in it has above itself.
            let page = sequence(first: self as UIResponder, next: \.next).first { $0 is UIViewController }
            guard let whole = (page as? UIViewController)?.view else { return }
            recognizers = [UISwipeGestureRecognizer.Direction.left, .right].map { direction in
                let recognizer = UISwipeGestureRecognizer(target: self, action: #selector(swipe))
                recognizer.direction = direction
                recognizer.delegate = self
                whole.addGestureRecognizer(recognizer)
                return recognizer
            }
        }

        @objc private func swipe(_ recognizer: UISwipeGestureRecognizer) {
            endOtherTouches(than: recognizer)
            // As one reads: the next one is where the text goes on.
            let isOn = (recognizer.direction == .left) == (effectiveUserInterfaceLayoutDirection == .leftToRight)
            swiped(isOn ? 1 : -1)
        }

        /// Not on the tabs, which scroll to the side themselves.
        func gestureRecognizer(_ recognizer: UIGestureRecognizer, shouldReceive touch: UITouch) -> Bool {
            guard bounds.contains(touch.location(in: self)) else { return false }
            // Nor on a table that is wider than the page.
            var above = touch.view
            while let view = above, view !== recognizer.view {
                if let list = view as? UIScrollView, list.contentSize.width > list.bounds.width + 1 { return false }
                above = view.superview
            }
            self.touch = touch
            return true
        }

        /// The rows take each touch at once, and would keep a swipe from being seen.
        func gestureRecognizer(
            _ recognizer: UIGestureRecognizer, shouldRecognizeSimultaneouslyWith other: UIGestureRecognizer
        ) -> Bool {
            true
        }

        /// Without this, a swipe that ends on the row where it began opens that row too.
        private func endOtherTouches(than recognizer: UIGestureRecognizer) {
            guard let page = recognizer.view else { return }
            for other in touch?.gestureRecognizers ?? [] {
                // The one of a list only follows the finger, and has to see it go.
                if other === recognizer || other is TouchWatch.Recognizer { continue }
                guard other.isEnabled, other.view?.isDescendant(of: page) == true else { continue }
                other.isEnabled = false
                other.isEnabled = true
            }
        }
    }
}
