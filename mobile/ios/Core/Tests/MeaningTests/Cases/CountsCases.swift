import TestSupport
import Testing

@testable import Meaning

@Suite struct CountsCases: CasesSuite {
    static let file = "counts.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["now", "sessions", "settings"]) }

    private func given(_ one: SharedCase) -> [Session] { one.input.objects("sessions").map(Session.init(json:)) }

    private func settings(_ one: SharedCase) -> SessionCountsSettings {
        SessionCountsSettings(json: one.input.object("settings"))
    }

    private func shown(
        _ one: SharedCase, _ sessions: [Session], _ settings: SessionCountsSettings
    ) throws -> SessionCounts {
        SessionCounts(sessions, categories: Categories(), settings: settings, now: try #require(one.input.time("now")))
    }

    @Test(arguments: try cases())
    func countsTheGroups(_ one: SharedCase) throws {
        let settings = settings(one)
        let counts = try shown(one, given(one), settings)
        one.expect(
            .object([
                "view": .text(settings.look.rawValue), "centered": .bool(settings.centered),
                "count": .integer(counts.count), "needs_input": .integer(counts.needsInput),
                "groups": .list(groups(counts.groups[...], depth: 0).map(JSON.object)),
                "columns": .texts(counts.columns.map(\.value)),
            ]))
    }

    /// The collector sends them in any order, and settings are read again at each start.
    @Test(arguments: try cases())
    func isTheSameFromAnotherOrderAndFromWrittenSettings(_ one: SharedCase) throws {
        let settings = settings(one)
        let again = SessionCountsSettings(json: settings.json)
        #expect(try shown(one, given(one), settings) == shown(one, given(one).reversed(), again))
    }

    /// So a tap on a box lists as many sessions as the box says.
    @Test(arguments: try cases())
    func eachGroupHoldsAsManyAsItSays(_ one: SharedCase) throws {
        let (settings, sessions) = (settings(one), given(one))
        let counts = try shown(one, sessions, settings)
        var all = settings.asList
        all.group = []
        let now = try #require(one.input.time("now"))
        let listed = SessionList(sessions, categories: Categories(), settings: all, now: now).rows
            .compactMap { if case .session(let session, _) = $0 { session } else { nil } }
        for group in counts.groups {
            let place = GroupPlace(levels: settings.group, path: group.path)
            #expect(listed.count(where: place.holds) == group.count, "\(group.path)")
        }
        #expect(listed.count(where: GroupPlace(levels: settings.group, path: "").holds) == counts.count)
    }

    /// Every session in one box, in each look.
    @Test(arguments: try cases())
    func theBoxesHaveAllSessions(_ one: SharedCase) throws {
        let settings = settings(one)
        let counts = try shown(one, given(one), settings)
        let boxes = counts.parts(settings.group).flatMap { part -> [SessionList.GroupRow] in
            if case .block(let groups) = part { groups.flatMap(\.boxes) } else { [] }
        }
        #expect(boxes.reduce(0) { $0 + $1.count } == counts.count)
    }

    private func groups(_ rows: ArraySlice<SessionList.GroupRow>, depth: Int) -> [JSONObject] {
        rows.indices.filter { rows[$0].depth == depth }.map { at in
            let row = rows[at]
            var json: JSONObject = [
                "group": .text(row.level.rawValue), "value": .text(row.value), "label": .text(row.label),
                "path": .text(row.path), "count": .integer(row.count),
            ]
            json.say("needs_input", row.needsInput)
            json.say("stuck", row.stuck)
            json.say("list", groups(rows[(at + 1)...].prefix { $0.depth > depth }, depth: depth + 1))
            return json
        }
    }
}
