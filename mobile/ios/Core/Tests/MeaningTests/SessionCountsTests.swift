import TestSupport
import Testing

@testable import Meaning

@Suite struct SessionCountsTests {
    @Test func writesOnlyWhatIsNotTheDefault() {
        #expect(SessionCountsSettings().json == json(#"{"group": ["project", "state"]}"#))
        let changedOne = changed(SessionCountsSettings()) {
            ($0.group, $0.look, $0.centered) = ([], .cards, true)
            $0.archivedChoice = .only
        }
        #expect(
            changedOne.json
                == json(
                    #"{"group": [], "view": "cards", "centered": true, "archived": true, "archived_only": true}"#))
    }

    @Test func keepsWhatANewerVersionKnows() {
        let newer = json(#"{"group": ["mood", "state"], "view": "pie", "filter_from": "x", "slices": 3}"#)
        let settings = SessionCountsSettings(json: newer)
        #expect(settings.json == newer)
        let table = changed(settings) { ($0.look, $0.group) = (.table, [.agent]) }.json
        #expect(table == json(#"{"group": ["agent"], "view": "table", "filter_from": "x", "slices": 3}"#))
        #expect(changed(SessionCountsSettings(json: table)) { $0.look = .boxes }.json["view"] == nil)
    }

    @Test func aGroupIsNoneOfOtherLevels() {
        let session = Session(json: json(#"{"id": "a", "state": "working", "project": "a/b", "machine": "laptop"}"#))
        let place = GroupPlace(levels: [.project, .state], path: "project=a%2Fb")
        #expect(place.holds(session) && place.inner == [.state])
        #expect(!GroupPlace(levels: [.machine], path: "project=a%2Fb").holds(session))
    }

    @Test func boxesShareTheWidth() {
        func lines(_ count: Int, _ least: Double) -> [Int] { boxesInLines(count, least: least, width: 300, gap: 10) }
        #expect(lines(0, 100) == [] && lines(3, 90) == [3] && lines(4, 90) == [2, 2] && lines(5, 90) == [3, 2])
        #expect(lines(2, 400) == [1, 1], "one that is wider than the screen")
        #expect(boxesInLines(4, least: 90, width: .infinity, gap: 10) == [4])
    }
}
