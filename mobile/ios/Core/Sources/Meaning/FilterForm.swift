import Foundation

// What the form of a view offers and what a tap in it does, as in the desktop's (src/ui/sessions,
// FilterForm and GroupEditor).

/// The fields of a filter whose values can be chosen, in the form's order.
public enum FilterField: CaseIterable, Sendable {
    case state, active, status, attention, switches, category, project, machine, account, agent

    public var path: WritableKeyPath<SessionFilter, SessionFilter.Field> {
        switch self {
        case .state: \.state
        case .active: \.active
        case .status: \.status
        case .attention: \.attention
        case .switches: \.switches
        case .category: \.category
        case .project: \.project
        case .machine: \.machine
        case .account: \.account
        case .agent: \.agent
        }
    }

    /// Whether one button stands for both.
    func isSame(_ a: String, _ b: String) -> Bool {
        switch self {
        // Matched whatever their case, as each collector has its own.
        case .category, .attention, .switches: areSame(a, b)
        // Finished and idle read as one.
        case .state: a == b || Set([a, b]) == [SessionState.finished.rawValue, SessionState.idle.rawValue]
        default: Letters(a) == Letters(b)
        }
    }
}

/// The fields in the two tabs of a form: how things go, and where.
public enum FilterPart: CaseIterable, Sendable {
    case state, place

    public var fields: [FilterField] {
        switch self {
        case .state: [.state, .active, .status, .attention, .switches]
        case .place: [.category, .project, .machine, .account, .agent]
        }
    }

    /// Whether the filter has something of this tab, which is easily forgotten while another one shows.
    public func isSet(in filter: SessionFilter) -> Bool {
        fields.contains { filter[keyPath: $0.path] != SessionFilter.Field() }
            || self == .state && filter.maxAge != .zero
    }
}

/// What a filter says of one value.
public enum Choice: Sendable {
    case any, only, not

    /// After a tap.
    public var next: Choice {
        switch self {
        case .any: .only
        case .only: .not
        case .not: .any
        }
    }
}

public struct FilterValue: Hashable, Sendable {
    public var value: String
    /// Chosen before, and nothing has it now.
    public var isGone: Bool

    public init(value: String, isGone: Bool) {
        self.value = value
        self.isGone = isGone
    }
}

extension SessionFilter {
    public func choice(of field: FilterField, _ value: String) -> Choice {
        let chosen = self[keyPath: field.path]
        if chosen.exclude.contains(where: { field.isSame($0, value) }) { return .not }
        return chosen.include.contains { field.isSame($0, value) } ? .only : .any
    }

    public mutating func choose(_ field: FilterField, _ value: String, _ choice: Choice) {
        func values(_ values: [String], isIn: Bool) -> [String] {
            values.filter { !field.isSame($0, value) } + (isIn ? [value] : [])
        }
        let chosen = self[keyPath: field.path]
        self[keyPath: field.path] = Field(
            include: values(chosen.include, isIn: choice == .only),
            exclude: values(chosen.exclude, isIn: choice == .not))
    }
}

extension SessionListSettings {
    /// The archived sessions stand among the work statuses of the form, as "Hidden", but are none: they show with the
    /// others, alone, or not.
    public var archivedChoice: Choice {
        get { !archived ? .not : onlyArchived ? .only : .any }
        set { (archived, onlyArchived) = (newValue != .not, newValue == .only) }
    }
}

/// What a filter can be made of now.
public struct FilterValues: Hashable, Sendable {
    private let known: [FilterField: [String]]
    private let oldProjects: Set<String>

    public init(
        sessions: some Collection<Session>, categories: Categories, attention: AttentionChoices = AttentionChoices(),
        oldProjects: Set<String> = []
    ) {
        self.oldProjects = oldProjects
        /// In the order of what each shows as.
        func values(_ of: (Session) -> String, shown: (String) -> String = { $0 }) -> [String] {
            // The one thing here that follows the language of the system, as on the desktop.
            sessions.map(of).distinct { Letters($0) }.sorted { a, b in
                let order = shown(a).localizedCompare(shown(b))
                return order == .orderedSame ? Letters(a) < Letters(b) : order == .orderedAscending
            }
        }
        known = [
            // Idle takes a finished turn too.
            .state: SessionState.allCases.filter { $0 != .finished }.sorted { $0.rank < $1.rank }.map(\.rawValue),
            .active: [SessionFilter.activeNow],
            .status: StatusKind.allCases.map(\.rawValue),
            // The default one is that of the sessions that have none.
            .attention: attention.levels.map { $0.isDefault ? "" : $0.id },
            .switches: attention.switches.map(\.id),
            .category: categories.categories.map(\.name) + [""],
            .project: values(\.project, shown: PillField.project.shortName).filter { !oldProjects.contains($0) },
            .machine: values(\.machine),
            .account: values(\.account),
            .agent: values(\.agent),
        ]
    }

    /// Those of the field that there are, and after them the ones that the filter names, or that are
    /// in `seen`, which nothing has any more, or which are old projects.
    public func values(of field: FilterField, in filter: SessionFilter, seen: [String] = []) -> [FilterValue] {
        var values = known[field, default: []].map { FilterValue(value: $0, isGone: false) }
        let chosen = filter[keyPath: field.path]
        for value in chosen.include + chosen.exclude + seen
        where !values.contains(where: { field.isSame($0.value, value) }) {
            values.append(FilterValue(value: value, isGone: field != .project || !oldProjects.contains(value)))
        }
        return values
    }

    /// The agent only counts once there are several, and the attention once its levels or switches are known.
    public func offers(_ field: FilterField, in filter: SessionFilter) -> Bool {
        if filter[keyPath: field.path] != SessionFilter.Field() { return true }
        let count = known[field, default: []].count
        return switch field {
        case .agent: count > 1
        case .attention, .switches: count > 0
        default: true
        }
    }
}

/// What an open form offers. It stays as it was when the form opened, so that no button moves under the
/// finger, and a value that only the filter had does not go with the tap that lets go of it.
public struct OfferedValues: Hashable, Sendable {
    private var values: FilterValues
    private var seen: [FilterField: [String]] = [:]

    public init(_ values: FilterValues, _ filter: SessionFilter) {
        self.values = values
        see(filter)
    }

    /// Once the sessions are other ones as a whole, such as after a connection.
    public mutating func renew(_ values: FilterValues, _ filter: SessionFilter) {
        self.values = values
        see(filter)
    }

    private mutating func see(_ filter: SessionFilter) {
        for field in FilterField.allCases {
            let chosen = filter[keyPath: field.path]
            seen[field] = (seen[field, default: []] + chosen.include + chosen.exclude).distinct { Letters($0) }
        }
    }

    public func values(of field: FilterField, in filter: SessionFilter) -> [FilterValue] {
        values.values(of: field, in: filter, seen: seen[field, default: []])
    }

    public func offers(_ field: FilterField, in filter: SessionFilter) -> Bool {
        values.offers(field, in: filter) || !seen[field, default: []].isEmpty
    }
}

extension Categories {
    /// The names of categories that the filter asks for and that the collector does not have.
    public func missing(from filter: SessionFilter) -> [String] {
        filter.category.include.filter { name in !name.isEmpty && !categories.contains { areSame($0.name, name) } }
    }
}

extension SessionFilter {
    /// The ages that a filter can have, with its own, which another version can have written.
    public var ages: [Duration] {
        ([0, 1, 4, 24, 3 * 24, 7 * 24, 30 * 24].map { .seconds($0 * 3600) } + [maxAge]).distinct { $0 }.sorted()
    }
}

/// The groups of a view, outermost first.
extension [GroupLevel] {
    /// How many levels a form shows: those that there are, and one more while there is another to choose.
    public var levelsOffered: Int { choices(at: count).isEmpty ? count : count + 1 }

    /// Nil where the groups have ended.
    public func level(at depth: Int) -> GroupLevel? { indices.contains(depth) ? self[depth] : nil }

    /// What the level at `depth` can be: what those outside it do not have.
    public func choices(at depth: Int) -> [GroupLevel] {
        GroupLevel.allCases.filter { !prefix(depth).contains($0) }
    }

    /// With `level` at `depth`, from where it was further in. Nil ends the groups there.
    public func with(_ level: GroupLevel?, at depth: Int) -> [GroupLevel] {
        guard let level else { return Array(prefix(depth)) }
        return (prefix(depth) + [level] + dropFirst(depth + 1)).distinct { $0 }
    }
}

extension HoursCount {
    /// In minutes, what a form takes at most, as on the desktop.
    public static let mostWait = 24 * 60
    public static let mostLeast = 60

    /// Any whole number of minutes up to `most`, as it was typed. Nil for anything else.
    public static func minutes(_ typed: String, most: Int) -> Duration? {
        guard !typed.isEmpty, typed.utf8.allSatisfy(isDigit), let minutes = Int(typed), minutes <= most else {
            return nil
        }
        return .seconds(minutes * 60)
    }
}
