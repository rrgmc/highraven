import Foundation

/// How a view of the counts shows its groups. The innermost ones are the boxes, or the columns of a table.
public enum CountsLook: String, CaseIterable, Sendable {
    /// Large ones below the name of their group.
    case boxes
    /// Small ones.
    case lines
    /// Large ones, in a card for each group.
    case cards
    /// A number for each group and column.
    case table
}

/// The settings of a view of the counts, in the format of the desktop's panels.
public struct SessionCountsSettings: ViewSettings {
    public var filter = SessionFilter()
    /// Outermost first.
    public var group = [GroupLevel.project, .status]
    public var look = CountsLook.boxes
    /// The text in the boxes. The numbers of a table always are.
    public var centered = false
    /// Whether a group has the icon that was chosen for its pill or its level, or an agent its logo.
    public var groupIcons = false
    /// These two as in `SessionListSettings`.
    public var archived = false
    public var onlyArchived = false
    /// As it was read. What only a newer version knows of it is written back.
    public private(set) var stored: JSONObject = [:]

    public init() {}

    public init(json: JSONObject) {
        filter = SessionFilter(json: json.object("filter"))
        if case .list = json["group"] { group = GroupLevel.levels(json.texts("group")) }
        look = json.named("view") ?? look
        centered = json.flag("centered")
        groupIcons = json.flag("group_icons")
        archived = json.flag("archived")
        onlyArchived = archived && json.flag("archived_only")
        stored = json
    }

    /// Those of a list of the sessions that count.
    public var asList: SessionListSettings {
        var list = SessionListSettings()
        (list.filter, list.group, list.groupIcons) = (filter, group, groupIcons)
        (list.archived, list.onlyArchived) = (archived, onlyArchived)
        return list
    }

    public var archivedChoice: Choice {
        get { asList.archivedChoice }
        set {
            var list = asList
            list.archivedChoice = newValue
            (archived, onlyArchived) = (list.archived, list.onlyArchived)
        }
    }

    public var json: JSONObject {
        let before = SessionCountsSettings(json: stored)
        var json = stored
        let filter = filter.json(over: stored.object("filter"))
        json["filter"] = filter.isEmpty ? nil : .object(filter)
        // What was not changed stays as a newer version wrote it, with the names that are not known here.
        if group != before.group || json["group"] == nil { json["group"] = .texts(group.map(\.rawValue)) }
        if look != before.look { json["view"] = look == .boxes ? nil : .text(look.rawValue) }
        json["centered"] = centered ? .bool(true) : nil
        json["group_icons"] = groupIcons ? .bool(true) : nil
        json["archived"] = archived ? .bool(true) : nil
        json["archived_only"] = archived && onlyArchived ? .bool(true) : nil
        return json
    }
}

/// How many sessions each group has.
public struct SessionCounts: Hashable, Sendable {
    /// The groups, each before those in it.
    public var groups: [SessionList.GroupRow]
    /// The innermost groups wherever they are, in their order: the columns of a table. None with less than two
    /// levels.
    public var columns: [SessionList.GroupRow]
    public var count: Int
    public var needsInput: Int

    /// The same rule as on the desktop, which `tests/cases/counts.json` compares.
    public init(
        _ sessions: some Collection<Session>, categories: Categories, attention: AttentionChoices = AttentionChoices(),
        looks: PillLooks = PillLooks(), settings: SessionCountsSettings, now: Instant,
        search: SessionSearch = SessionSearch()
    ) {
        let list = settings.asList
        let shown = sessions.filter { list.letsIn($0, now: now) && search.matches($0) }
        func grouped(by levels: [GroupLevel]) -> [SessionList.GroupRow] {
            var list = list
            list.group = levels
            return Groups(settings: list, categories: categories, attention: attention, looks: looks, areAlone: true)
                .rows(of: shown, depth: 0, path: "")
                .compactMap { if case .group(let group) = $0 { group } else { nil } }
        }
        groups = grouped(by: settings.group)
        columns = settings.group.count > 1 ? grouped(by: settings.group.suffix(1)) : []
        count = shown.count
        needsInput = shown.count(where: \.countsAsNeedingInput)
    }

    /// What shows, from the top.
    public enum Part: Hashable, Sendable {
        /// Of a group that has others with boxes in it.
        case heading(SessionList.GroupRow)
        /// The groups with boxes that are in the same one.
        case block([Named])
    }

    /// A group with its boxes. It has no row where there is only one level, and so no name.
    public struct Named: Hashable, Sendable {
        public var row: SessionList.GroupRow?
        public var boxes: [SessionList.GroupRow]
    }

    /// For groups by these levels. Without any, there is one box with all sessions.
    public func parts(_ levels: [GroupLevel]) -> [Part] {
        if count == 0 { return [] }
        if levels.count < 2 { return [.block([Named(row: nil, boxes: levels.isEmpty ? [all] : groups)])] }
        let names = levels.count - 2
        var parts: [Part] = []
        var named: [Named] = []
        for group in groups {
            if group.depth < names {
                if !named.isEmpty { parts.append(.block(named)) }
                named = []
                parts.append(.heading(group))
            } else if group.depth == names {
                named.append(Named(row: group, boxes: []))
            } else {
                named[named.count - 1].boxes.append(group)
            }
        }
        return parts + [.block(named)]
    }

    /// "shop · Working", of the group and those around it.
    public func name(of row: SessionList.GroupRow) -> String { name(of: row, \.label) }

    /// "example/shop · Working"
    public func fullName(of row: SessionList.GroupRow) -> String { name(of: row, \.fullLabel) }

    private func name(of row: SessionList.GroupRow, _ label: (SessionList.GroupRow) -> String) -> String {
        (groups.filter { row.path.hasPrefix($0.path + "/") } + [row]).map(label).joined(separator: " · ")
    }

    private var all: SessionList.GroupRow {
        // It is no group, so nothing goes by its level.
        SessionList.GroupRow(
            depth: 0, level: .status, value: "", label: Texts.allSessions, color: "", icon: "", path: "", count: count,
            // Counts have no badge that is solid.
            needsInput: needsInput, surelyNeedsMe: 0, stuck: 0, isCollapsed: false, isPinned: false)
    }
}

/// How many of the boxes, each at least so wide, are in each line. Every line is as wide as the others, and has
/// about as many. All are in one line where they fit with their names `cut`, which makes them narrower.
public func boxesInLines(
    _ count: Int, least: Double, cut: Double = .infinity, width: Double, gap: Double
) -> [Int] {
    if count == 0 { return [] }
    if Double(count) * (cut + gap) - gap <= width { return [count] }
    // A width can be endless while a layout asks around.
    let fitting = ((width + gap) / (least + gap)).rounded(.down)
    let most = fitting < Double(count) ? max(1, Int(fitting)) : count
    let lines = (count + most - 1) / most
    return (0..<lines).map { count / lines + ($0 < count % lines ? 1 : 0) }
}
