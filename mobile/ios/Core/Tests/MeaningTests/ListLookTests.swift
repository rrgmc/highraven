import Meaning
import TestSupport
import Testing

/// What is behind the rows of a list.
@Suite struct ListLookTests {
    /// Each session has the hour in which it was active last, and "|" begins another group.
    private func grounds(_ hours: String, _ look: RowsLook, by order: SessionOrder = .title) -> String {
        var sessions: [Session] = []
        var project = 0
        for hour in hours {
            if hour == "|" {
                project += 1
                continue
            }
            let id = String("abcdefgh".dropFirst(sessions.count).prefix(1))
            let at = hour == "-" ? "" : #", "last_event_at": "2026-12-01T0\#(hour):00:00Z""#
            sessions.append(
                Session(json: json(#"{"id": "\#(id)", "title": "\#(id)", "project": "p\#(project)"\#(at)}"#)))
        }
        var settings = SessionListSettings()
        settings.group = project > 0 ? [.project] : []
        settings.order = order
        let list = SessionList(
            sessions, categories: Categories(json: [:]), settings: settings,
            now: time("2026-12-01T12:00:00Z"))
        // "a=" is striped, and "a*" the last active one.
        return list.rows.grounds(look, order: order).sorted { $0.key < $1.key }
            .map { $0.key + ($0.value.isLatest ? "*" : "=") }.joined()
    }

    private struct Case: CustomTestStringConvertible {
        let testDescription: String
        let hours: String
        var stripes = false
        var latest = false
        var order = SessionOrder.title
        let expected: String

        init(
            _ name: String, _ hours: String, stripes: Bool = false, latest: Bool = false,
            by order: SessionOrder = .title, _ expected: String
        ) {
            (testDescription, self.hours, self.stripes, self.latest) = (name, hours, stripes, latest)
            (self.order, self.expected) = (order, expected)
        }
    }

    @Test(arguments: [
        Case("a plain look", "123|45", ""),
        Case("every second one", "1234", stripes: true, "b=d="),
        Case("the stripes start again in each group", "123|45|6", stripes: true, "b=e="),
        Case("the last active one", "132", latest: true, "b*"),
        Case("that of each group", "132|45", latest: true, "b*e*"),
        Case("one without a time", "-1", latest: true, "b*"),
        Case("the first of two as late", "1221", latest: true, "b*"),
        Case("one alone", "1|2", latest: true, ""),
        Case("by last activity it is the first anyway", "321", latest: true, by: .lastActivity, ""),
        Case("the last active one goes before a stripe", "1324", stripes: true, latest: true, "b=d*"),
        Case("both by last activity", "1324", stripes: true, latest: true, by: .lastActivity, "a=b="),
    ])
    private func whatIsBehindARow(_ one: Case) {
        // Whether it fades does not say where it is.
        let highlights: [RowsLook.HighlightShown] = one.latest ? [.fades, .stays] : [.off]
        for highlight in highlights {
            let look = changed(RowsLook()) { ($0.stripes, $0.highlight) = (one.stripes, highlight) }
            #expect(grounds(one.hours, look, by: one.order) == one.expected, "\(highlight)")
        }
    }

    /// Before the stripes and the last active one. A guess has only those.
    @Test func whatNeedsMeHasAGroundOfItsOwn() throws {
        func one(_ id: String, _ more: String = "") -> Session {
            Session(
                json: json(
                    #"{"id": "\#(id)", "title": "\#(id)", "last_event_at": "2026-12-01T09:00:00Z", "state": "needs_input"\#(more)}"#
                ))
        }
        let sessions = [one("a"), one("b"), one("c"), one("d", #", "state_confidence": "inferred""#)]
        let settings = changed(SessionListSettings()) {
            ($0.group, $0.order, $0.needsInputFirst) = ([.project], .title, false)
        }
        let list = SessionList(
            sessions, categories: Categories(json: [:]), settings: settings, now: time("2026-12-01T12:00:00Z"))
        func grounds(_ change: (inout RowsLook) -> Void) -> [String: RowGround] {
            list.rows.grounds(changed(RowsLook(), change), order: settings.order)
        }
        let mine = RowGround(needsMe: true)
        #expect(
            grounds { ($0.stripes, $0.highlight) = (true, .stays) }
                == ["a": mine, "b": mine, "c": mine, "d": RowGround(isStriped: true)])
        #expect(grounds { $0.stripes = false } == ["a": mine, "b": mine, "c": mine])
        #expect(grounds { ($0.stripes, $0.edges) = (false, false) }.isEmpty)
        guard case .group(let group) = try #require(list.rows.first) else {
            Issue.record("no group")
            return
        }
        #expect(group.needsInput == 4 && group.surelyNeedsMe == 3)
    }

    @Test func theHighlightStaysAndThenFades() {
        #expect([-5, 0, 15, 16, 17, 300].map { Highlight.strength(at: $0) } == [1, 1, 1, 0.5, 0, 0])
        #expect(Highlight.strength(at: .infinity) == 0)
    }
}
