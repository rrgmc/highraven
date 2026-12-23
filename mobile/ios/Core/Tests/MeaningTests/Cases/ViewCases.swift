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
