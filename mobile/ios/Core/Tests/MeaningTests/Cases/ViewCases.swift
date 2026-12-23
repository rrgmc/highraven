import TestSupport
import Testing

@testable import Meaning

@Suite struct ViewCases: CasesSuite {
    static let file = "view.json"

    static func cases() throws -> [SharedCase] {
        try SharedCases.of(file, keys: ["now", "sessions", "settings"], optional: ["categories"])
    }

    private func given(_ one: SharedCase) -> [Session] { one.input.objects("sessions").map(Session.init(json:)) }

    private func shown(_ one: SharedCase, _ sessions: [Session], _ settings: SessionListSettings) throws -> SessionList
    {
        SessionList(
            sessions, categories: Categories(json: one.input), settings: settings,
            now: try #require(one.input.time("now")))
    }

    @Test(arguments: try cases())
    func filtersGroupsAndOrders(_ one: SharedCase) throws {
        let given = given(one)
        #expect(given.count == Set(given.map(\.id)).subtracting([""]).count, "each session needs an ID of its own")
        let list = try shown(one, given, SessionListSettings(json: one.input.object("settings")))
        one.expect(
            .object([
                "count": .integer(list.count), "needs_input": .integer(list.needsInput),
                "list": self.list(of: list.rows, depth: 0),
            ]))
        #expect(list.rows.count == Set(list.rows.map(\.id)).count, "each row needs a key of its own")
    }

    /// The collector sends them in any order, and settings are read again at each start.
    @Test(arguments: try cases())
    func isTheSameFromAnotherOrderAndFromWrittenSettings(_ one: SharedCase) throws {
        let given = given(one)
        let settings = SessionListSettings(json: one.input.object("settings"))
        let again = SessionListSettings(json: settings.json)
        #expect(try shown(one, given, settings) == shown(one, given.reversed(), again))
    }

    /// A tap at a time, from a new view. So the form of a view reaches every list that a panel of the desktop
    /// can show.
    @Test(arguments: try cases())
    func theFormLeadsToTheSameList(_ one: SharedCase) throws {
        let wanted = SessionListSettings(json: one.input.object("settings"))
        var made = SessionListSettings()
        for field in FilterField.allCases {
            let chosen = wanted.filter[keyPath: field.path]
            // Neither form has a value that is both asked for and left out. Such a one is only left out.
            if chosen.include.contains(where: { value in chosen.exclude.contains { field.isSame($0, value) } }) {
                return
            }
            for (values, choice) in [(chosen.include, Choice.only), (chosen.exclude, .not)] {
                for value in values {
                    while made.filter.choice(of: field, value) != choice {
                        made.filter.choose(field, value, made.filter.choice(of: field, value).next)
                    }
                }
            }
        }
        made.filter.maxAge = wanted.filter.maxAge
        for depth in wanted.group.indices { made.group = made.group.with(wanted.group[depth], at: depth) }
        made.group = made.group.with(nil, at: wanted.group.count)
        (made.order, made.reversed) = (wanted.order, wanted.reversed)
        (made.needsInputFirst, made.archived) = (wanted.needsInputFirst, wanted.archived)
        for path in wanted.collapsed { made.setCollapsed(path, true) }
        for path in wanted.pinned { made.setPinned(path, true) }
        let sessions = given(one)
        let again = SessionListSettings(json: made.json)
        #expect(try shown(one, sessions, again) == shown(one, sessions, wanted))
    }

    /// The rows that are in so many groups, each group with what is in it.
    private func list(of rows: [SessionList.Row], depth: Int) -> JSON {
        .list(
            rows.enumerated().filter { $1.depth == depth }.map { index, row in
                switch row {
                case .session(let session, _): return .text(session.id)
                case .group(let group):
                    var json: JSONObject = [
                        "group": .text(group.level.rawValue), "value": .text(group.value), "label": .text(group.label),
                        "path": .text(group.path), "count": .integer(group.count),
                    ]
                    json.say("needs_input", group.needsInput)
                    json.say("stuck", group.stuck)
                    json.say("pinned", group.isPinned)
                    json.say("collapsed", group.isCollapsed)
                    let inIt = Array(rows[(index + 1)...].prefix { $0.depth > depth })
                    if group.isCollapsed {
                        #expect(inIt.isEmpty)
                    } else {
                        json["list"] = list(of: inIt, depth: depth + 1)
                    }
                    return .object(json)
                }
            })
    }
}
