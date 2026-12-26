import Foundation

/// A look with a name, which the views of the sessions choose (docs/design.md, "Session layouts").
public struct SessionLayout: Hashable, Sendable, Identifiable {
    public fileprivate(set) var id: String
    public fileprivate(set) var name: String
    public fileprivate(set) var look: SessionLook
    /// It cannot be renamed or deleted, and a change of it can be taken back: see `SessionLayouts.reset`.
    public fileprivate(set) var isBuiltIn = false
    /// As it was read. What only a newer version knows of it is written back.
    fileprivate var stored: JSONObject = [:]

    fileprivate init(id: String, name: String, look: SessionLook) {
        self.id = id
        self.name = cleanLine(name, maxLength: longestName)
        // It is never without a name.
        if self.name.isEmpty { self.name = "Layout" }
        self.look = look
    }

    fileprivate init(builtIn id: String, _ name: String, _ change: (inout SessionLook) -> Void = { _ in }) {
        var look = SessionLook()
        change(&look)
        self.init(id: id, name: name, look: look)
        isBuiltIn = true
    }

    fileprivate init(json: JSONObject) {
        self.init(id: json.text("id"), name: json.text("name"), look: SessionLook(json: json.object("choices")))
        stored = json
    }

    /// As they are saved. Two layouts that have the same ones look the same, also in a newer version.
    public var choices: JSONObject { look.json(over: stored.object("choices")) }

    fileprivate var json: JSONObject {
        var json = stored
        json["id"] = .text(id)
        json["name"] = .text(name)
        json["choices"] = .object(choices)
        return json
    }
}

private let longestName = 80

/// With the IDs, names and purposes of the desktop's, and values for a small screen (docs/mobile.md, "What the
/// built-in layouts show").
private let builtIn = [
    SessionLayout(builtIn: SessionLayouts.full, "Full"),
    // As many sessions as fit: two lines for most of them.
    SessionLayout(builtIn: "compact", "Compact") {
        ($0.state, $0.status) = (.symbol, .symbol)
        ($0.project, $0.account, $0.machine) = (.unlessGrouped, .hidden, .unlessGrouped)
        $0.progress = .count
        $0.summary = false
        ($0.repositories, $0.pulls, $0.checks) = (.hidden, .problems, .unlessPassed)
        $0.context = .from80
    },
    // What matters now. A pull request with a problem is told by the status, which stays in words.
    SessionLayout(builtIn: "calm", "Calm") {
        $0.state = .symbol
        ($0.project, $0.account, $0.machine) = (.unlessGrouped, .hidden, .hidden)
        $0.progress = .hidden
        ($0.repositories, $0.pulls) = (.hidden, .hidden)
        $0.context = .from80
        $0.spacing = .medium
    },
    // The branches and their checks, those with a problem first.
    SessionLayout(builtIn: "pull_requests", "Pull requests") {
        $0.state = .symbol
        ($0.project, $0.account, $0.machine) = (.unlessGrouped, .hidden, .hidden)
        $0.progress = .hidden
        $0.summary = false
        ($0.repositories, $0.mostRepositories) = (.atMost, 5)
        $0.context = .hidden
    },
]

/// The layouts of this device, and which one is the default.
public struct SessionLayouts: Hashable, Sendable {
    public static let full = "full"

    /// Without the built-in ones.
    public private(set) var own: [SessionLayout] = []
    /// The built-in ones that no longer look as they came.
    private var changed: [SessionLayout] = []
    /// The ID of the default one, which can be gone: see `standard`.
    public private(set) var defaultId = Self.full
    /// As it was read.
    private var stored: JSONObject = [:]

    public init() {}

    /// Leaves out one without an ID, or with that of another. One that has the name of another gets a number,
    /// as the built-in ones cannot be renamed. A built-in one is there when it was changed.
    public init(json: JSONObject) {
        stored = json
        if !json.text("default").isEmpty { defaultId = json.text("default") }
        for var layout in json.objects("layouts").map(SessionLayout.init(json:)) where !layout.id.isEmpty {
            if let came = Self.came(layout.id) {
                if isChanged(came.id) || layout.choices == came.choices { continue }
                layout.name = came.name
                layout.isBuiltIn = true
                changed.append(layout)
            } else if self[layout.id] == nil {
                append(layout)
            }
        }
    }

    /// The built-in ones first.
    public var all: [SessionLayout] {
        builtIn.map { came in changed.first { $0.id == came.id } ?? came } + own
    }

    public subscript(id: String) -> SessionLayout? { all.first { $0.id == id } }

    /// The default one: Full when that is gone.
    public var standard: SessionLayout { self[defaultId] ?? all[0] }

    /// The one of a view that names this ID: the default when that is empty, or gone.
    public func used(_ id: String) -> SessionLayout { self[id] ?? standard }

    /// The ID for a choice among all of them: empty for a view that follows the default, also because the one
    /// that it names is gone.
    public func chosen(_ id: String) -> String { self[id] == nil ? "" : id }

    /// How many of these views look so, with those that follow the default when it is that.
    public func count(of views: SavedViews, using id: String) -> Int {
        views.views.count {
            $0.type == SavedView.sessions && used($0.settings.text(SessionListSettings.layoutKey)).id == id
        }
    }

    /// The one that has this look and nothing that is not known here.
    public func first(with look: SessionLook) -> SessionLayout? {
        let choices = look.json
        return all.first { $0.choices == choices }
    }

    /// At the end. A name that is taken gets a number.
    public mutating func add(_ newId: String, name: String, look: SessionLook) {
        append(SessionLayout(id: newId, name: name, look: look))
    }

    /// With all that it has, also what is not known here.
    public mutating func duplicate(_ id: String, newId: String) {
        guard var copy = self[id] else { return }
        copy.id = newId
        copy.isBuiltIn = false
        append(copy)
    }

    private mutating func append(_ layout: SessionLayout) {
        var layout = layout
        layout.name = freeName(layout.name)
        own.append(layout)
    }

    /// A built-in one that no longer looks as it came.
    public func isChanged(_ id: String) -> Bool { changed.contains { $0.id == id } }

    public mutating func setLook(_ id: String, _ look: SessionLook) {
        if let at = place(of: id) { own[at].look = look }
        guard let came = Self.came(id), var layout = self[id] else { return }
        layout.look = look
        reset(id)
        if layout.choices != came.choices { changed.append(layout) }
    }

    /// A built-in one looks again as it came.
    public mutating func reset(_ id: String) { changed.removeAll { $0.id == id } }

    private static func came(_ id: String) -> SessionLayout? { builtIn.first { $0.id == id } }

    // Those that follow do nothing to a built-in one.

    /// An empty name does nothing.
    public mutating func rename(_ id: String, _ name: String) {
        let clean = cleanLine(name, maxLength: longestName)
        guard !clean.isEmpty, let at = place(of: id) else { return }
        own[at].name = freeName(clean, except: id)
    }

    /// Its views follow the default from then on. When it was the default, Full is that.
    public mutating func remove(_ id: String) {
        guard let at = place(of: id) else { return }
        own.remove(at: at)
        if defaultId == id { defaultId = Self.full }
    }

    public mutating func setDefault(_ id: String) {
        if self[id] != nil { defaultId = id }
    }

    private func place(of id: String) -> Int? { own.firstIndex { $0.id == id } }

    private func freeName(_ name: String, except id: String? = nil) -> String {
        Meaning.freeName(name, used: Set(all.filter { $0.id != id }.map(\.name)))
    }

    /// Whether the views from before there were layouts have got theirs: see `convertLooks`.
    public var isConverted: Bool {
        get { stored.flag("converted") }
        set { stored["converted"] = .bool(newValue) }
    }

    public var json: JSONObject {
        var json = stored
        if json["version"] == nil { json["version"] = .integer(1) }
        json["default"] = .text(defaultId)
        json["layouts"] = .list((changed + own).map { .object($0.json) })
        return json
    }
}
