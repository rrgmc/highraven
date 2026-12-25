import Foundation
import Meaning
import Observation

/// What can be done with a view, beside changing its settings.
public enum ViewAction: CaseIterable, Sendable {
    case rename
    /// To the left on a phone, and up in browse.
    case moveBack
    case moveOn
    case duplicate
    case delete

    public func isPossible(at place: Int, of count: Int) -> Bool {
        switch self {
        case .rename, .duplicate: true
        case .moveBack: place > 0
        case .moveOn: place < count - 1
        case .delete: count > 1
        }
    }
}

/// A page about one of my views, or about a new one.
public struct ViewPage: Hashable, Sendable, Identifiable {
    public enum Kind: Hashable, Sendable {
        case add
        /// The ID of the view.
        case rename(String)
        case form(String)
    }

    /// Another one each time that a page opens. The form of a new view takes the place of the page that
    /// added it, and has its ID.
    public let id: Int
    public let kind: Kind
    /// Its form begins where the layout is chosen.
    public var isAboutTheLayout = false
}

/// Every change of my views, and the page over the board that belongs to it, for both layouts.
@MainActor
@Observable
public final class ViewDesk {
    public private(set) var page: ViewPage?
    /// The one that is to be deleted, once that is confirmed.
    public private(set) var leaving: SavedView?

    @ObservationIgnored private let list: ViewList
    @ObservationIgnored private let look: BoardLook
    @ObservationIgnored private let notStored: () -> Void
    @ObservationIgnored private var count = 0
    /// A change could not be stored while a page was open, which nothing can be said over.
    @ObservationIgnored private var hasToSay = false

    /// `notStored` says that a change lasts only until the app ends.
    public init(_ list: ViewList, look: BoardLook, notStored: @escaping () -> Void) {
        self.list = list
        self.look = look
        self.notStored = notStored
    }

    public func change(_ how: (inout SavedViews) -> Void) {
        // The first one shows until another is chosen. It still does when it is the first no more.
        let shown = look.shownView(of: list.views)?.id
        if look.view != shown { look.view = shown }
        if !list.change(how) { sayNotStored() }
    }

    /// Of a change to the views, or to what they use.
    public func sayNotStored() {
        if page == nil { notStored() } else { hasToSay = true }
    }

    /// Empty to follow the default.
    public func choose(layout: String, for view: String) {
        change { $0.change(view) { (settings: inout SessionListSettings) in settings.layout = layout } }
    }

    // MARK: Pages

    private func open(_ kind: ViewPage.Kind, isAboutTheLayout: Bool = false) {
        count += 1
        page = ViewPage(id: count, kind: kind, isAboutTheLayout: isAboutTheLayout)
    }

    public func openAdd() { open(.add) }

    public func openRename(_ id: String) { open(.rename(id)) }

    /// The view shows too, as what comes of its settings is behind the form.
    public func openForm(_ id: String, isAboutTheLayout: Bool = false) {
        show(id)
        open(.form(id), isAboutTheLayout: isAboutTheLayout)
    }

    public func close() { page = nil }

    /// Once the page is off the screen.
    public func pageClosed() {
        guard page == nil, hasToSay else { return }
        hasToSay = false
        notStored()
    }

    // MARK: Changes

    public func show(_ id: String) { look.view = id }

    /// To the view that is so many places on, where there is one.
    public func show(by places: Int) {
        let views = list.views.views
        guard let shown = look.shownView(of: list.views), let at = views.firstIndex(of: shown),
            views.indices.contains(at + places)
        else { return }
        look.view = views[at + places].id
    }

    /// At the end. What it is to show is the next question, so its form takes the place of the page.
    public func add(_ type: String, name: String, settings: JSONObject) {
        let view = SavedView(id: Self.newId(), name: name.trimmed, type: type, settings: settings)
        change { $0.add(view) }
        show(view.id)
        if let page { self.page = ViewPage(id: page.id, kind: .form(view.id)) } else { open(.form(view.id)) }
    }

    public func rename(_ id: String, to name: String) {
        let name = name.trimmed
        if !name.isEmpty && name != list.views[id]?.name { change { $0[id]?.name = name } }
        close()
    }

    public func move(_ id: String, by places: Int) { change { $0.move(id, by: places) } }

    public func duplicate(_ id: String) {
        let copy = Self.newId()
        change { $0.duplicate(id, newId: copy) }
        if list.views[copy] != nil { show(copy) }
    }

    /// Asks first.
    public func askToDelete(_ id: String) { leaving = list.views[id] }

    public func keep() { leaving = nil }

    /// After a yes. The one that takes its place shows then, or the one before the last.
    public func delete(_ id: String) {
        leaving = nil
        let at = list.views.views.firstIndex { $0.id == id } ?? 0
        change { $0.remove(id) }
        let left = list.views.views
        if look.view == id && list.views[id] == nil { look.view = left[min(at, left.count - 1)].id }
    }

    private static func newId() -> String { UUID().uuidString.lowercased() }
}

extension String {
    fileprivate var trimmed: String { trimmingCharacters(in: .whitespacesAndNewlines) }
}
