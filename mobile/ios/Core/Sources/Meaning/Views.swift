import Foundation

public enum GroupLevel: String, CaseIterable, Sendable {
    case category, project, machine, account, status, state, attention, agent

    /// Without the names that only a newer version knows, and each once.
    static func levels(_ names: [String]) -> [GroupLevel] {
        names.compactMap(GroupLevel.init(rawValue:)).distinct { $0 }
    }
}

public enum SessionOrder: String, CaseIterable, Sendable {
    case status
    /// What may end soonest, by `Session.timeLeft`, and then those that it cannot tell of.
    case finish
    case lastActivity = "last_activity"
    case start
    case title

    /// Whether it can go the other way. The status puts what is mine to do first, and the other way
    /// round would only bury it.
    public var canReverse: Bool {
        switch self {
        case .status, .finish: false
        case .lastActivity, .start, .title: true
        }
    }
}

/// The settings of one type of view, which keep what they do not know of it.
public protocol ViewSettings: Hashable, Sendable {
    init(json: JSONObject)
    var json: JSONObject { get }
}

/// The settings of a view of the sessions, in the format of the desktop's panels.
public struct SessionListSettings: ViewSettings {
    public var filter = SessionFilter()
    /// Outermost first.
    public var group = [GroupLevel.project]
    /// Those that need input go before the others and the ended ones after them, whatever the order
    /// and its direction, which then hold within each part.
    public var needsInputFirst = true
    public var order = SessionOrder.lastActivity
    /// The oldest first, or Z to A. Kept with an order that cannot go the other way.
    public var reversed = false
    // How a session looks is said by the layout. These switches are from before there were any: only
    // `convertLooks` reads them, and they stay for an older version.
    /// Whether the step that a session works on shows.
    public var tasks = true
    public var summaries = true
    public var repositories = true
    /// The pull requests and checks, with the repositories or without.
    public var pulls = true
    /// How full its context is.
    public var context = true
    /// How long ago it was active. On the desktop also how long it worked, which no row here has.
    public var times = true
    /// How the state and the status show. Written only when it was chosen for this view.
    public var symbols = SymbolChoice()
    /// The ID of its `SessionLayout`; empty to follow the default.
    public var layout = ""
    public var archived = false
    /// Only the archived ones, and those with the work statuses that the filter asks for. Counts only with
    /// `archived`.
    public var onlyArchived = false
    /// The paths of groups; the newest last.
    public private(set) var collapsed: [String] = []
    /// The paths of groups that go before the others at their level.
    public private(set) var pinned: [String] = []
    /// As it was read. What only a newer version knows of it is written back.
    public private(set) var stored: JSONObject = [:]

    static let layoutKey = "layout"

    public init() {}

    public init(json: JSONObject) {
        filter = SessionFilter(json: json.object("filter"))
        // Once there was a switch of its own for the ended ones. Off, it was the same as leaving them
        // out here.
        let ended = SessionState.ended.rawValue
        if json.flagOrNil("ended") == false && !filter.state.exclude.contains(ended) {
            filter.state.exclude.append(ended)
        }
        if case .list = json["group"] { group = GroupLevel.levels(json.texts("group")) }
        let known: SessionOrder? = json.named("order")
        order = known ?? order
        needsInputFirst = json.flagOrNil("needs_input_first") ?? (known == nil)
        // The old order had no other way, whatever was kept beside it.
        if !Self.hasOldOrder(json) { reversed = json.flagOrNil("reversed") ?? reversed }
        tasks = json.flagOrNil("tasks") ?? tasks
        summaries = json.flagOrNil("summaries") ?? summaries
        repositories = json.flagOrNil("repositories") ?? repositories
        // Before this switch, a view without the repositories had none of these either.
        pulls = json.flagOrNil("pulls") ?? repositories
        context = json.flagOrNil("context") ?? context
        times = json.flagOrNil("times") ?? times
        symbols = SymbolChoice(json: json)
        layout = json.text(Self.layoutKey)
        archived = json.flagOrNil("archived") ?? archived
        onlyArchived = archived && json.flagOrNil("archived_only") == true
        collapsed = json.texts("collapsed")
        pinned = json.texts("pinned")
        stored = json
    }

    /// Once "needs_input" was an order of its own, and the others did without it.
    private static func hasOldOrder(_ json: JSONObject) -> Bool { json.text("order") == "needs_input" }

    public var isReversed: Bool { reversed && order.canReverse }

    /// Whether the minute that goes by can move a session too: a filter with an age, or an order by the time
    /// that is left.
    public var goesByTime: Bool { filter.maxAge != .zero || order == .finish }

    public mutating func setCollapsed(_ path: String, _ isCollapsed: Bool) { collapsed.set(path, isIn: isCollapsed) }

    public mutating func setPinned(_ path: String, _ isPinned: Bool) { pinned.set(path, isIn: isPinned) }

    /// Every group that shows for these sessions, or none. The inner ones too, so that opening one shows
    /// only its groups.
    public mutating func collapse(all paths: [String]) { collapsed = paths.suffix(maxPaths) }

    public var json: JSONObject {
        let before = SessionListSettings(json: stored)
        var json = stored
        json["filter"] = filter.json(over: stored.object("filter")).nonEmpty
        // What was not changed stays as a newer version wrote it, with the names that are not known here.
        if group != before.group || json["group"] == nil { json["group"] = .texts(group.map(\.rawValue)) }
        if order != before.order || json["order"] == nil || Self.hasOldOrder(stored) {
            json["order"] = .text(order.rawValue)
        }
        json["needs_input_first"] = .bool(needsInputFirst)
        // The filter says it now.
        json["ended"] = nil
        json["reversed"] = reversed ? .bool(true) : nil
        json["tasks"] = .bool(tasks)
        json["summaries"] = .bool(summaries)
        json["repositories"] = .bool(repositories)
        json["pulls"] = .bool(pulls)
        json["context"] = .bool(context)
        json["times"] = .bool(times)
        symbols.write(to: &json)
        if layout != before.layout { json[Self.layoutKey] = layout.isEmpty ? nil : .text(layout) }
        json["archived"] = .bool(archived)
        // Apart, so that an older version shows them with the others.
        json["archived_only"] = archived && onlyArchived ? .bool(true) : nil
        json["collapsed"] = collapsed.isEmpty ? nil : .texts(collapsed)
        json["pinned"] = pinned.isEmpty ? nil : .texts(pinned)
        return json
    }
}

// More than anyone looks at: groups come and go, and their paths would pile up.
private let maxPaths = 200

extension [String] {
    fileprivate mutating func set(_ path: String, isIn: Bool) {
        self = (filter { $0 != path } + (isIn ? [path] : [])).suffix(maxPaths)
    }
}

/// The name, or with the first number that is not in use: "Sessions 2".
func freeName(_ name: String, used: Set<String>) -> String {
    guard used.contains(name) else { return name }
    var base = name[...]
    let number = name.utf8.reversed().prefix(while: isDigit).count
    if (1...3).contains(number), name.utf8.dropLast(number).last == UInt8(ascii: " ") {
        base = name.dropLast(number + 1)
    }
    // Of so many names, one is not in use.
    return (2...(used.count + 2)).lazy.map { "\(base) \($0)" }.first { !used.contains($0) } ?? name
}

/// A tab with one panel (docs/mobile.md, "Views"). A type that is not known here, and all that it has,
/// stays as it is. Android calls it `View`, a name that SwiftUI has taken.
public struct SavedView: Hashable, Sendable, Identifiable {
    public static let sessions = "sessions"
    public static let activity = "activity"
    public static let notifications = "notifications"
    public static let hours = "hours"

    public var id: String
    public var name: String
    /// `sessions` or another one here, or a type that shows as unknown.
    public var type: String
    /// Those of its type: `SessionListSettings` for the sessions, `FeedSettings` for the activity and the
    /// notifications, `HoursSettings` for the hours.
    public var settings: JSONObject
    /// As it was read.
    public private(set) var stored: JSONObject = [:]

    public init(id: String, name: String, type: String, settings: JSONObject = [:]) {
        self.id = id
        self.name = name
        self.type = type
        self.settings = settings
    }

    public init(json: JSONObject) {
        id = json.text("id")
        name = json.text("name")
        type = json.text("type")
        settings = json.object("settings")
        stored = json
    }

    public var json: JSONObject {
        var json = stored
        json["id"] = .text(id)
        json["name"] = .text(name)
        json["type"] = .text(type)
        // Those of a newer version may have another form, and stay too.
        if settings != stored.object("settings") { json["settings"] = .object(settings) }
        return json
    }
}

/// Every view of this device, in the order of its tabs.
public struct SavedViews: Hashable, Sendable {
    public private(set) var views: [SavedView]
    /// As it was read.
    public private(set) var stored: JSONObject = [:]

    public init(_ views: [SavedView] = []) {
        self.views = views
    }

    public init(json: JSONObject) {
        views = json.objects("views").map(SavedView.init(json:))
        stored = json
    }

    /// Whether the view Now was once among them, so that it does not come back after it was deleted.
    public var hadNow: Bool {
        get { stored.flag("has_now") }
        set { stored["has_now"] = .bool(newValue) }
    }

    /// Setting changes one that is there, and nothing else.
    public subscript(id: String) -> SavedView? {
        get { views.first { $0.id == id } }
        set {
            guard let newValue, let at = place(of: id) else { return }
            views[at] = newValue
        }
    }

    /// With a new ID for each one that has none, or that of another: the tabs go by them.
    public var withOwnIds: SavedViews {
        var used: Set<String> = []
        var changed = self
        for at in views.indices where views[at].id.isEmpty || !used.insert(views[at].id).inserted {
            changed.views[at].id = UUID().uuidString.lowercased()
        }
        return changed
    }

    private func place(of id: String?) -> Int? { views.firstIndex { $0.id == id } }

    /// At the end, or right after the view `after`.
    public mutating func add(_ view: SavedView, after: String? = nil) {
        views.insert(view, at: place(of: after).map { $0 + 1 } ?? views.count)
    }

    /// With all that it has, also what is not known here.
    public mutating func duplicate(_ id: String, newId: String) {
        guard var copy = self[id] else { return }
        copy.id = newId
        copy.name = freeName(copy.name)
        add(copy, after: id)
    }

    /// The settings of one view, from what is stored by then.
    public mutating func change<Settings: ViewSettings>(_ id: String, _ how: (inout Settings) -> Void) {
        guard let view = self[id] else { return }
        var settings = Settings(json: view.settings)
        how(&settings)
        self[id]?.settings = settings.json
    }

    /// By so many places, and never past either end.
    public mutating func move(_ id: String, by places: Int) {
        guard let at = place(of: id) else { return }
        let view = views.remove(at: at)
        views.insert(view, at: min(max(0, at + places), views.count))
    }

    /// The last one stays.
    public mutating func remove(_ id: String) {
        if views.count > 1 { views.removeAll { $0.id == id } }
    }

    /// The name, or with the first number that no view has: "Sessions 2".
    public func freeName(_ name: String) -> String { Meaning.freeName(name, used: Set(views.map(\.name))) }

    public var json: JSONObject {
        var json = stored
        if json["version"] == nil { json["version"] = .integer(1) }
        json["views"] = .list(views.map { .object($0.json) })
        return json
    }
}
