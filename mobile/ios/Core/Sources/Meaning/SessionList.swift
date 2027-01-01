import Foundation

/// A view of the sessions, line by line. What is in a collapsed group has no line.
public struct SessionList: Hashable, Sendable {
    public var rows: [Row]
    /// How many sessions there are, also in the collapsed groups.
    public var count: Int
    public var needsInput: Int

    public enum Row: Hashable, Sendable, Identifiable {
        /// With how many groups it is in.
        case session(Session, depth: Int)
        case group(GroupRow)

        /// The same for as long as the row stands for the same thing, and no other row has it.
        public var id: String {
            switch self {
            case .session(let session, _): session.id
            // No session's ID begins like this.
            case .group(let group): "/" + group.path
            }
        }

        /// How many groups it is in.
        public var depth: Int {
            switch self {
            case .session(_, let depth): depth
            case .group(let group): group.depth
            }
        }
    }

    public struct GroupRow: Hashable, Sendable {
        /// How many groups it is in.
        public var depth: Int
        public var level: GroupLevel
        /// What the level has for its sessions: "example/shop", "needs_input".
        public var value: String
        /// "shop"
        public var label: String
        /// Of a category; empty otherwise.
        public var color: String
        /// Of a level that the collector knows (`AttentionChoice.icon`); empty otherwise.
        public var icon: String
        /// Of the groups down to it: its name in the settings' `collapsed` and `pinned`.
        public var path: String
        public var count: Int
        public var needsInput: Int
        /// Of those, without the guesses.
        public var surelyNeedsMe: Int
        public var stuck: Int
        public var isCollapsed: Bool
        public var isPinned: Bool

        /// "example/shop", which tells two projects with the same short name apart.
        public var fullLabel: String { level == .project && !value.isEmpty ? value : label }
    }

    /// Which of the sessions show now, in which groups and in which order. The same rule as on the
    /// desktop, which `tests/cases/view.json` compares. The categories give the groups my own order, and the
    /// attention gives those by level their names and their order. The looks give projects a text of my own.
    /// The search comes after the filter, and is never saved with a view.
    public init(
        _ sessions: some Collection<Session>, categories: Categories, attention: AttentionChoices = AttentionChoices(),
        looks: PillLooks = PillLooks(), settings: SessionListSettings, now: Instant,
        search: SessionSearch = SessionSearch()
    ) {
        let shown = sessions.filter { settings.letsIn($0, now: now) && search.matches($0) }
        count = shown.count
        needsInput = shown.count(where: \.countsAsNeedingInput)
        let groups = Groups(settings: settings, categories: categories, attention: attention, looks: looks)
        rows = groups.rows(of: shown.ordered(by: settings, now: now), depth: 0, path: "")
    }
}

extension SessionListSettings {
    func letsIn(_ session: Session, now: Instant) -> Bool {
        let isOnly = archived && onlyArchived
        if !session.isArchived {
            return !(isOnly && filter.status.include.isEmpty) && filter.matches(session, now: now)
        }
        if !archived { return false }
        // Asked for alone, "Hidden" is one of the statuses that the filter wants.
        var ofArchived = filter
        if isOnly { ofArchived.status.include = [] }
        return ofArchived.matches(session, now: now)
    }
}

extension [Session] {
    fileprivate func ordered(by settings: SessionListSettings, now: Instant) -> [Session] {
        // By a number or by a text, and each worked out once.
        // One that is out of the way comes after the others, in any order.
        let parts = map { 2 * part(of: $0, settings) + ($0.isApart ? 1 : 0) }
        let keys = map { $0.key(settings.order, finished: settings.finished, now: now) }
        // An order that goes both ways leaves hardly two alike, and has no second one.
        let isSecondUsed = !settings.order.canReverse
        let seconds = isSecondUsed ? map { $0.key(settings.thenBy, finished: .byStatus, now: now) } : keys
        return indices.sorted { a, b in
            if parts[a] != parts[b] { return parts[a] < parts[b] }
            // Only an order itself is turned round, never its parts nor what decides between two that are alike.
            if keys[a] != keys[b] { return (keys[a] < keys[b]) != settings.isReversed }
            if isSecondUsed, seconds[a] != seconds[b] { return (seconds[a] < seconds[b]) != settings.thenReversed }
            let (aLast, bLast) = (self[a].lastEventAt.orOldest, self[b].lastEventAt.orOldest)
            return aLast == bLast ? self[a].id < self[b].id : aLast > bLast
        }.map { self[$0] }
    }
}

extension Session {
    /// What an order goes by, the lowest first.
    fileprivate func key(
        _ order: SessionOrder, finished: FinishedPlace, now: Instant
    ) -> (number: Int, letters: Letters) {
        let number =
            switch order {
            case .status: isArchived ? .max : statusNumber(finished)
            case .finish: finishNumber(now: now)
            case .lastActivity: -lastEventAt.orOldest.milliseconds
            case .start: -startedAt.orOldest.milliseconds
            case .title: 0
            }
        return (number, Letters(ignoringCase: order == .title ? title : ""))
    }

    /// What ends, then what only begins after a wait that nobody knows the end of, then those that show no time left.
    /// Each by that time, of a guess by its middle.
    private func finishNumber(now: Instant) -> Int {
        guard let shown = shownLeft(now: now), let left = shown.secondsLeft else { return .max }
        let likely = shown.secondsLeftFrom.map { ($0 + left) / 2 } ?? left
        return shown.leftAfter.isEmpty ? likely : 1_000_000_000_000 + likely
    }

    private func statusNumber(_ finished: FinishedPlace) -> Int {
        // What is certain goes before a guess.
        let number = 2 * status.kind.rank + (mayNeedInput ? 1 : 0)
        switch status.kind {
        // There is nothing left to do in it, for me or for the agent.
        case .finished, .idle, .ended:
            // Further than the ranks of all kinds.
            switch finished {
            case .byStatus: return number
            case .first: return number - 1000
            case .last: return number + 1000
            }
        default: return number
        }
    }

    /// Not one that I set aside, or whose level leaves it out.
    var countsAsNeedingInput: Bool { state == .needsInput && !isLeftOut }

    /// It waits for me, which is no guess: this is what stands out.
    public var surelyNeedsMe: Bool { countsAsNeedingInput && !mayNeedInput }
}

/// The part of the list that it is in, whatever the order.
private func part(of session: Session, _ settings: SessionListSettings) -> Int {
    if settings.heldLast && session.isPutOff { return 12 }  // after the ended ones
    let part = settings.needsInputFirst ? 2 * needsInputRank(session) : 6
    // Before all those that do not need input, also when it ended.
    let isRaised = settings.favoritesFirst && session.isFavorite && !session.isApart
    return isRaised ? min(part, 5) : part
}

private func needsInputRank(_ session: Session) -> Int {
    if session.state == .ended { return 5 }
    if session.isApart { return 4 }
    if session.state == .needsInput && session.isLeftOut { return 2 }  // as a question that can wait
    if session.mayNeedInput { return 1 }  // after what is certain
    if session.asksMeanwhile { return 2 }
    return session.state == .needsInput ? 0 : 3
}

/// The groups of the sessions, each with what is in it after it.
struct Groups {
    let settings: SessionListSettings
    /// Without the sessions. Each group then keeps its place when one of its sessions needs input: there the
    /// numbers would jump around.
    let areAlone: Bool
    let collapsed: Set<String>
    let pinned: Set<String>
    let categoryRanks: [Int: Int]
    let attention: AttentionChoices
    let looks: PillLooks

    init(
        settings: SessionListSettings, categories: Categories, attention: AttentionChoices, looks: PillLooks,
        areAlone: Bool = false
    ) {
        self.settings = settings
        self.areAlone = areAlone
        self.attention = attention
        self.looks = looks
        collapsed = Set(settings.collapsed)
        pinned = Set(settings.pinned)
        categoryRanks = Dictionary(
            categories.categories.enumerated().map { ($1.id, $0) }, uniquingKeysWith: { $1 })
    }

    func rows(of sessions: [Session], depth: Int, path: String) -> [SessionList.Row] {
        guard depth < settings.group.count else { return areAlone ? [] : sessions.map { .session($0, depth: depth) } }
        let level = settings.group[depth]
        // By the exact letters of the value, which two groups can have the same label for.
        let groups = Dictionary(grouping: sessions) { Letters(level.value(of: $0)) }.map { value, members in
            let row = row(level, members, depth: depth, outer: path)
            let order = (row.isPinned ? 0 : 1, rank(row, members[0]), Letters(ignoringCase: row.label), value)
            return (order: order, row: row, members: members)
        }
        var rows: [SessionList.Row] = []
        for group in groups.sorted(by: { $0.order < $1.order }) {
            rows.append(.group(group.row))
            if !group.row.isCollapsed { rows += self.rows(of: group.members, depth: depth + 1, path: group.row.path) }
        }
        return rows
    }

    private func row(_ level: GroupLevel, _ members: [Session], depth: Int, outer: String) -> SessionList.GroupRow {
        let value = level.value(of: members[0])
        let path = level.path(of: value, in: outer)
        return SessionList.GroupRow(
            depth: depth, level: level, value: value, label: level.label(of: members[0], attention, looks),
            color: level == .category ? members[0].category.color : "",
            icon: level == .attention || level == .status && members[0].isApart && !members[0].isArchived
                ? attention.level(members[0].level)?.icon ?? "" : "",
            path: path, count: members.count,
            needsInput: members.count(where: \.countsAsNeedingInput),
            surelyNeedsMe: members.count(where: \.surelyNeedsMe),
            stuck: members.count { $0.isStuck && !$0.isLeftOut },
            isCollapsed: collapsed.contains(path), isPinned: pinned.contains(path))
    }

    /// Among the groups of its level, before their letters.
    private func rank(_ row: SessionList.GroupRow, _ member: Session) -> Int {
        switch row.level {
        // Mine, then those that are not in my list, and Uncategorized last.
        case .category: member.category.id == 0 ? .max : categoryRanks[member.category.id] ?? .max - 1
        // With room after each for a group that is no status: a level goes after what I set aside.
        case .status:
            member.isArchived ? .max : member.isApart ? 2 * StatusKind.setAside.rank + 1 : 2 * member.status.kind.rank
        // As in the menu.
        case .attention: attention.index(ofLevel: member.level) ?? .max
        // One that needs input goes first, and the one without a name last.
        case .project, .machine, .account, .agent:
            (row.needsInput > 0 && !areAlone ? 0 : 2) + (row.value.isEmpty ? 1 : 0)
        }
    }
}

/// One group of a view with these levels, outermost first, by its `GroupRow.path`. An empty one is that of all
/// sessions.
public struct GroupPlace: Hashable, Sendable {
    public var levels: [GroupLevel]
    public var path: String

    public init(levels: [GroupLevel], path: String) {
        self.levels = levels
        self.path = path
    }

    private var depth: Int { path.isEmpty ? 0 : path.utf8.count { $0 == UInt8(ascii: "/") } + 1 }

    /// The levels of the groups in it.
    public var inner: [GroupLevel] { Array(levels.dropFirst(depth)) }

    /// False for all when the view has no such levels any more.
    public func holds(_ session: Session) -> Bool {
        levels.prefix(depth).reduce("") { $1.path(of: $1.value(of: session), in: $0) } == path
    }
}

/// The group of the archived sessions among those by status. The collector has no such status.
public let hiddenStatus = "hidden"

extension GroupLevel {
    /// "project=example%2Fshop/machine=laptop"
    func path(of value: String, in outer: String) -> String {
        (outer.isEmpty ? "" : outer + "/") + rawValue + "=" + percentEncoded(value)
    }

    func value(of session: Session) -> String {
        switch self {
        case .category: session.category.name
        case .project: session.project
        case .machine: session.machine
        case .account: session.account
        // No status has a name like that of a level.
        case .status:
            session.isArchived ? hiddenStatus : session.isApart ? "attention:" + session.level : session.status.kind.rawValue
        case .attention: session.level
        case .agent: session.agent
        }
    }

    fileprivate func label(of session: Session, _ attention: AttentionChoices, _ looks: PillLooks) -> String {
        let value = value(of: session)
        return switch self {
        case .category: value.isEmpty ? Texts.uncategorized : value
        // As its pill, but for an icon alone. The others keep their names.
        case .project:
            value.isEmpty
                ? "(no project)"
                : looks.look(of: PillField.project.rawValue, value).heading(for: PillField.project.shortName(of: value))
        case .machine: value.isEmpty ? "(no machine)" : value
        case .account: value.isEmpty ? "(no account)" : value
        case .status:
            session.isArchived
                ? Texts.hidden : session.isApart ? Texts.level(attention, session.level) : Texts.status(session.status.kind)
        case .attention: Texts.level(attention, value)
        case .agent: Texts.agent(value)
        }
    }
}

/// UTF-8, with all but A-Z a-z 0-9 - . _ ~ as %XX.
private func percentEncoded(_ text: String) -> String {
    var encoded = ""
    for byte in text.utf8 {
        if isLetter(byte) || isDigit(byte) || "-._~".utf8.contains(byte) {
            encoded.unicodeScalars.append(Unicode.Scalar(byte))
        } else {
            encoded += "%" + hexText([byte]).uppercased()
        }
    }
    return encoded
}
