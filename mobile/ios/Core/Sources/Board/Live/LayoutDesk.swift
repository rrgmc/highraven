import Foundation
import Meaning
import Observation

/// Every change of my session layouts, and of the rows of all lists. Each counts at once.
@MainActor
@Observable
public final class LayoutDesk {
    @ObservationIgnored private let list: LayoutList
    @ObservationIgnored private let views: ViewList
    @ObservationIgnored private let notStored: () -> Void
    /// Said once: a layout has many choices, and each of them would say it again.
    @ObservationIgnored private var hasSaid = false

    /// `notStored` says that a change lasts only until the app ends.
    public init(_ list: LayoutList, views: ViewList, notStored: @escaping () -> Void) {
        self.list = list
        self.views = views
        self.notStored = notStored
    }

    public var layouts: SessionLayouts { list.layouts }

    /// How many views look so.
    public func uses(of id: String) -> Int { layouts.count(of: views.views, using: id) }

    private func change(_ how: (inout SessionLayouts) -> Void) {
        let isStored = list.change(how)
        if !isStored && !hasSaid { notStored() }
        hasSaid = !isStored
    }

    /// As Full, until it is changed. Gives its ID.
    public func add(name: String) -> String {
        let id = Self.newId()
        change { $0.add(id, name: name, look: SessionLook()) }
        return id
    }

    /// Gives the ID of the copy.
    public func duplicate(_ id: String) -> String {
        let copy = Self.newId()
        change { $0.duplicate(id, newId: copy) }
        return copy
    }

    /// An empty name does nothing, and one that another layout has gets a number.
    public func rename(_ id: String, to name: String) {
        var renamed = layouts
        renamed.rename(id, name)
        if renamed != layouts { change { $0 = renamed } }
    }

    public func setLook(_ id: String, _ look: SessionLook) { change { $0.setLook(id, look) } }
    /// Of all lists, whatever their layout.
    public func setRows(_ rows: RowsLook) { change { $0.rows = rows } }
    /// After a yes. A built-in one looks again as it came.
    public func reset(_ id: String) { change { $0.reset(id) } }
    public func setDefault(_ id: String) { change { $0.setDefault(id) } }

    /// After a yes. Its views follow the default then.
    public func delete(_ id: String) { change { $0.remove(id) } }

    private static func newId() -> String { UUID().uuidString.lowercased() }
}
