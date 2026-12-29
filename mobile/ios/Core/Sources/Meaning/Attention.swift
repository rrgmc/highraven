/// How much I let a session disturb me (docs/protocol.md, "Attention"). The collector works out what that
/// means, so the app counts and draws a session rightly whose level it does not know. A session that I said
/// nothing of has none.
public struct SessionAttention: Hashable, Sendable {
    /// The longest note, in characters.
    public static let mostNote = 200

    /// The ID of its `AttentionChoice`.
    public var level: String
    /// One line of mine, or empty.
    public var note: String
    /// When I set the level.
    public var since: Instant?
    /// What the session waits for now depends on me. False too while it waits for nothing.
    public var counts: Bool
    /// How its line is drawn.
    public var isDimmed: Bool
    /// The level puts the session off, so a list can have it last.
    public var isHeld: Bool

    /// The start of what was typed that fits in a note. A character of Unicode counts as one, as at the
    /// collector, so an emoji of several is kept as a whole or not at all.
    public static func fitting(_ typed: String) -> String {
        var fitting = typed
        while fitting.unicodeScalars.count > mostNote { fitting.removeLast() }
        return fitting
    }

    /// The note that comes of what was typed: one line, as the collector keeps it.
    public static func note(of typed: String) -> String { fitting(oneLine(withoutControls(typed))) }

    public init(
        level: String, note: String = "", since: Instant? = nil, counts: Bool = false, isDimmed: Bool = false,
        isHeld: Bool = false
    ) {
        self.level = level
        self.note = note
        self.since = since
        self.counts = counts
        self.isDimmed = isDimmed
        self.isHeld = isHeld
    }

    public init(json: JSONObject) {
        level = json.text("level")
        note = json.text("note")
        since = json.time("since")
        counts = json.flag("counts")
        isDimmed = json.flag("dimmed")
        isHeld = json.flag("held")
    }

    public var json: JSONObject {
        // Both answers are always said: a reader must not have to know what is meant without them.
        var json: JSONObject = ["level": .text(level), "counts": .bool(counts), "dimmed": .bool(isDimmed)]
        json.say("note", note)
        json.say("since", since)
        if isHeld { json["held"] = .bool(true) }
        return json
    }
}

/// One level or one switch that the collector has.
public struct AttentionChoice: Hashable, Sendable, Identifiable {
    public var id: String
    public var name: String
    /// What it does, in one sentence.
    public var about: String
    /// Of the icon set (docs/pills.md, "The icon set").
    public var icon: String
    /// The level of a session that has no `SessionAttention`.
    public var isDefault: Bool

    public init(id: String, name: String, about: String = "", icon: String = "", isDefault: Bool = false) {
        self.id = id
        self.name = name
        self.about = about
        self.icon = icon
        self.isDefault = isDefault
    }

    init(json: JSONObject) {
        id = json.text("id")
        name = json.text("name")
        about = json.text("about")
        icon = json.text("icon")
        isDefault = json.flag("default")
    }

    var json: JSONObject {
        var json: JSONObject = ["id": .text(id), "name": .text(name)]
        json.say("about", about)
        json.say("icon", icon)
        json.say("default", isDefault)
        return json
    }
}

/// `GET /attention`: what there is to choose from, in the order of the menu. This is all that the app knows of
/// the levels and the switches, so that a newer collector can have others. Only the favorites have a rule of
/// their own here, as a list can put them first.
public struct AttentionChoices: Hashable, Sendable {
    static let favorite = "favorite"

    public var levels: [AttentionChoice]
    public var switches: [AttentionChoice]

    public init(levels: [AttentionChoice] = [], switches: [AttentionChoice] = []) {
        self.levels = levels
        self.switches = switches
    }

    public init(json: JSONObject) {
        func choices(_ key: String) -> [AttentionChoice] {
            // One without an ID cannot be asked for.
            json.objects(key).map(AttentionChoice.init(json:)).filter { !$0.id.isEmpty }.distinct { $0.id }
        }
        levels = choices("levels")
        switches = choices("switches")
    }

    public var json: JSONObject {
        ["levels": .list(levels.map { .object($0.json) }), "switches": .list(switches.map { .object($0.json) })]
    }

    /// So it is until they are loaded.
    public var isEmpty: Bool { levels.isEmpty && switches.isEmpty }

    /// Where the level is in the list: for "" the default one. Nil for one that is not in it.
    func index(ofLevel id: String) -> Int? { levels.firstIndex { id.isEmpty ? $0.isDefault : $0.id == id } }

    /// The same, as a filter has it. Nil for one that is not in the list, such as before it is loaded.
    public func level(_ id: String) -> AttentionChoice? { index(ofLevel: id).map { levels[$0] } }

    public func theSwitch(_ id: String) -> AttentionChoice? { switches.first { $0.id == id } }
}
