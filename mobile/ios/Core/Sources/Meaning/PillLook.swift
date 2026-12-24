import Foundation

/// How the pill of one project, machine or account looks (docs/pills.md).
public struct PillLook: Hashable, Sendable {
    public enum Shows: String, CaseIterable, Sendable {
        /// In full.
        case name
        /// The short one.
        case text
        /// Alone.
        case icon
    }

    /// The longest short text, in characters.
    public static let mostText = 24

    /// Of the icon set; empty for the field's own.
    public var icon: String
    public var shows: Shows
    /// The short one.
    public var text: String

    public init(icon: String = "", shows: Shows = .name, text: String = "") {
        self.icon = icon
        self.shows = shows
        self.text = text
    }

    /// Whether it changes nothing.
    public var isPlain: Bool { icon.isEmpty && shows == .name }

    /// What to write for this name: nothing for an icon alone.
    public func label(for name: String) -> String {
        switch shows {
        case .name: name
        case .text: text.isEmpty ? name : text
        case .icon: ""
        }
    }
}

/// What a pill here can stand for.
public enum PillField: String, CaseIterable, Sendable {
    case project
    case machine
    case account
    /// Not in `Session.pillOwners`: no list can show it yet (docs/milestones.md, M24).
    case agent
}

/// Whose look is changed: that of the machine "laptop".
public struct PillOwner: Hashable, Sendable {
    public var field: PillField
    public var name: String

    public init(_ field: PillField, _ name: String) {
        self.field = field
        self.name = name
    }
}

extension Session {
    /// The pills whose looks can be changed here, in the order of the desktop.
    public var pillOwners: [PillOwner] {
        [PillOwner(.project, project), PillOwner(.account, account), PillOwner(.machine, machine)]
            .filter { !$0.name.isEmpty }
    }
}

/// The look of one pill while it is chosen.
public struct PillForm: Hashable, Sendable {
    public let owner: PillOwner
    /// Of the icon set; empty for the field's own. One that this version does not know is kept.
    public var icon: String
    public var shows: PillLook.Shows
    /// The short one, as it is typed. What is over the limit is not taken.
    public var text: String {
        didSet { if text.unicodeScalars.count > PillLook.mostText { text = Self.shortened(text) } }
    }

    public init(_ owner: PillOwner, _ look: PillLook) {
        self.owner = owner
        icon = look.icon
        shows = look.shows
        text = look.text
    }

    public var chosen: ChosenLook {
        ChosenLook(
            field: owner.field.rawValue, value: owner.name,
            look: PillLook(icon: icon, shows: shows, text: cleanName(text, maxLength: PillLook.mostText)))
    }

    /// A short text that says nothing would show the full name.
    public var isComplete: Bool { shows != .text || !chosen.look.text.isEmpty }

    private static func shortened(_ text: String) -> String {
        String(String.UnicodeScalarView(text.unicodeScalars.prefix(PillLook.mostText)))
    }
}

/// The look of one pill, as `PUT /looks` takes it and `GET /looks` gives it (docs/protocol.md, "Looks").
public struct ChosenLook: Hashable, Sendable {
    /// "project", "machine", "account" or "agent".
    public var field: String
    /// "laptop"
    public var value: String
    public var look: PillLook

    public init(field: String, value: String, look: PillLook) {
        self.field = field
        self.value = value
        self.look = look
    }

    public var json: JSONObject {
        var json: JSONObject = ["field": .text(field), "value": .text(value), "shows": .text(look.shows.rawValue)]
        json.say("icon", look.icon)
        json.say("text", look.text)
        return json
    }
}

/// The looks that were chosen, each for a field and its value.
public struct PillLooks: Hashable, Sendable {
    private struct Key: Hashable {
        var field: String
        var value: String
    }

    private var looks: [Key: PillLook] = [:]

    public init() {}

    /// Skips what it cannot use, as a newer collector may know more.
    public init(json: JSONObject) {
        for one in json.objects("looks") {
            let look = PillLook(
                icon: one.text("icon"), shows: one.named("shows") ?? .name,
                text: cleanName(one.text("text"), maxLength: PillLook.mostText))
            let key = Key(field: one.text("field"), value: one.text("value"))
            if !key.field.isEmpty && !key.value.isEmpty && !look.isPlain { looks[key] = look }
        }
    }

    /// A plain one when none was chosen.
    public func look(of field: String, _ value: String) -> PillLook {
        looks[Key(field: field, value: value)] ?? PillLook()
    }

    /// A plain one takes away what was chosen.
    public mutating func choose(_ chosen: ChosenLook) {
        looks[Key(field: chosen.field, value: chosen.value)] = chosen.look.isPlain ? nil : chosen.look
    }

    /// As `GET /looks` gives them.
    public var json: JSONObject {
        let chosen = looks.sorted { ($0.key.field, $0.key.value) < ($1.key.field, $1.key.value) }
        return [
            "looks": .list(
                chosen.map { .object(ChosenLook(field: $0.key.field, value: $0.key.value, look: $0.value).json) })
        ]
    }
}
