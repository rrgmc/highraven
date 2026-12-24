import Foundation

/// Which sessions a view shows (docs/design.md, "Panel settings"). Each field narrows the others.
public struct SessionFilter: Hashable, Sendable {
    /// The values of one field are alternatives, whatever their case. An exclusion always wins.
    public struct Field: Hashable, Sendable {
        /// Empty lets every value in.
        public var include: [String]
        public var exclude: [String]

        public init(include: [String] = [], exclude: [String] = []) {
            self.include = include
            self.exclude = exclude
        }

        init(json: JSONObject) {
            self.init(include: json.texts("include"), exclude: json.texts("exclude"))
        }

        /// The names are those that one value goes by.
        public func matches(_ names: String...) -> Bool {
            if include.isEmpty && exclude.isEmpty { return true }
            let names = names.map(Letters.init(ignoringCase:))
            func hasOne(_ values: [String]) -> Bool {
                values.contains { names.contains(Letters(ignoringCase: $0)) }
            }
            return !hasOne(exclude) && (include.isEmpty || hasOne(include))
        }

        /// Whether it lets in nothing but these.
        func asksOnlyFor(_ names: String...) -> Bool {
            let names = names.map(Letters.init(ignoringCase:))
            return !include.isEmpty && include.allSatisfy { names.contains(Letters(ignoringCase: $0)) }
        }

        var json: JSONObject {
            var json: JSONObject = [:]
            json.say("include", include)
            json.say("exclude", exclude)
            return json
        }
    }

    public var state = Field()
    /// The status, never the second one.
    public var status = Field()
    public var project = Field()
    public var machine = Field()
    public var account = Field()
    /// By name, as each collector has its own; "" is Uncategorized.
    public var category = Field()
    public var agent = Field()
    /// Since the session's last event; zero for any age.
    public var maxAge = Duration.zero

    public init() {}

    public init(json: JSONObject) {
        for (key, field) in Self.fields { self[keyPath: field] = Field(json: json.object(key)) }
        maxAge = .seconds(max(0, json.integer(Self.maxAgeKey)))
    }

    public func matches(_ session: Session, now: Instant) -> Bool {
        matchesState(session) && matchesStatus(session.status.kind) && project.matches(session.project)
            && machine.matches(session.machine) && account.matches(session.account)
            && category.matches(session.category.name) && agent.matches(session.agent)
            && (maxAge == .zero
                || .milliseconds(now.milliseconds - session.lastEventAt.orOldest.milliseconds) <= maxAge)
    }

    private func matchesState(_ session: Session) -> Bool {
        // It is not in a list of only what needs me.
        if session.isSetAside && state.asksOnlyFor(SessionState.needsInput.rawValue, SessionState.error.rawValue) {
            return false
        }
        // Ready and idle read as one, so a value of either takes both.
        return session.state.asSeen == .idle
            ? state.matches(SessionState.idle.rawValue, SessionState.ready.rawValue)
            : state.matches(session.state.rawValue)
    }

    /// One that is set aside counts among those that need me where the filter asks for others too, so that
    /// it stays in the lists that it was in.
    private func matchesStatus(_ kind: StatusKind) -> Bool {
        if status.matches(kind.rawValue) { return true }
        let needsYou = StatusKind.needsYou.rawValue
        return kind == .setAside && Field(exclude: status.exclude).matches(kind.rawValue)
            && !status.asksOnlyFor(needsYou) && status.matches(needsYou)
    }

    /// Over what was read, so that the keys that only a newer version knows are kept.
    func json(over stored: JSONObject = [:]) -> JSONObject {
        var json = stored
        for (key, field) in Self.fields { json[key] = self[keyPath: field].json.nonEmpty }
        json[Self.maxAgeKey] = nil
        json.say(Self.maxAgeKey, maxAge.wholeSeconds)
        return json
    }

    private static let maxAgeKey = "max_age_seconds"

    private static var fields: [(String, WritableKeyPath<SessionFilter, Field>)] {
        [
            ("state", \.state), ("status", \.status), ("project", \.project), ("machine", \.machine),
            ("account", \.account), ("category", \.category), ("agent", \.agent),
        ]
    }
}

extension JSONObject {
    /// As a value, or nil for one that has nothing in it.
    var nonEmpty: JSON? { isEmpty ? nil : .object(self) }
}

extension Duration {
    /// Without the part of a second.
    var wholeSeconds: Int { Int(components.seconds) }
}
