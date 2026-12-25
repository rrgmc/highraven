import Meaning
import TestSupport
import Testing

/// What is behind the rows of a list.
@Suite struct ListLookTests {
    private let latest = changed(SessionLook()) { $0.highlightsLatest = true }
    private let striped = changed(SessionLook()) { $0.stripes = true }

    /// Each session has the hour in which it was active last, and "|" begins another group.
    private func grounds(_ hours: String, _ look: SessionLook, by order: SessionOrder = .title) -> String {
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

    @Test func aPlainLookHasNone() { #expect(grounds("123|45", SessionLook()) == "") }

    @Test func theStripesStartAgainInEachGroup() {
        #expect(grounds("1234", striped) == "b=d=")
        #expect(grounds("123|45|6", striped) == "b=e=")
    }

    @Test func eachGroupHasItsLastActiveOne() {
        #expect(grounds("132", latest) == "b*")
        #expect(grounds("132|45", latest) == "b*e*")
        #expect(grounds("-1", latest) == "b*")
    }

    @Test func theFirstOfTwoAsLateIsTheOne() { #expect(grounds("1221", latest) == "b*") }

    @Test func oneAloneOrInAListByLastActivityIsNotMarked() {
        #expect(grounds("1|2", latest) == "")
        #expect(grounds("321", latest, by: .lastActivity) == "")
    }

    @Test func theLastActiveOneGoesBeforeAStripe() {
        let both = changed(striped) { $0.highlightsLatest = true }
        #expect(grounds("1324", both) == "b=d*")
        #expect(grounds("1324", both, by: .lastActivity) == "a=b=")
    }

    @Test func theHighlightStaysAndThenFades() {
        #expect([-5, 0, 15, 16, 17, 300].map { Highlight.strength(at: $0) } == [1, 1, 1, 0.5, 0, 0])
        #expect(Highlight.strength(at: .infinity) == 0)
    }
}
