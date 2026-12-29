import TestSupport
import Testing

@testable import Meaning

@Suite struct SessionCountsTests {
    @Test func writesOnlyWhatIsNotTheDefault() {
        #expect(SessionCountsSettings().json == json(#"{"group": ["project", "status"]}"#))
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
        let newer = json(#"{"group": ["mood", "status"], "view": "pie", "filter_from": "x", "slices": 3}"#)
        let settings = SessionCountsSettings(json: newer)
        #expect(settings.json == newer)
        let table = changed(settings) { ($0.look, $0.group) = (.table, [.agent]) }.json
        #expect(table == json(#"{"group": ["agent"], "view": "table", "filter_from": "x", "slices": 3}"#))
        #expect(changed(SessionCountsSettings(json: table)) { $0.look = .boxes }.json["view"] == nil)
    }

    @Test func aGroupIsNoneOfOtherLevels() {
        let session = Session(json: json(#"{"id": "a", "state": "working", "project": "a/b", "machine": "laptop"}"#))
        let place = GroupPlace(levels: [.project, .status], path: "project=a%2Fb")
        #expect(place.holds(session) && place.inner == [.status])
        #expect(!GroupPlace(levels: [.machine], path: "project=a%2Fb").holds(session))
    }

    @Test func boxesShareTheWidth() {
        func lines(_ count: Int, _ least: Double) -> [Int] { boxesInLines(count, least: least, width: 300, gap: 10) }
        #expect(lines(0, 100) == [] && lines(3, 90) == [3] && lines(4, 90) == [2, 2] && lines(5, 90) == [3, 2])
        #expect(lines(2, 400) == [1, 1], "one that is wider than the screen")
        #expect(boxesInLines(4, least: 90, width: .infinity, gap: 10) == [4])
    }

    /// Cut names rather than a second line, but a second line rather than names that cannot be read.
    @Test func boxesStayInOneLineWhileTheirNamesCanBeRead() {
        func lines(_ count: Int, _ cut: Double) -> [Int] {
            boxesInLines(count, least: 140, cut: cut, width: 300, gap: 10)
        }
        #expect(lines(3, 90) == [3] && lines(2, 90) == [2] && lines(1, 90) == [1] && lines(0, 90) == [])
        #expect(lines(3, 94) == [2, 1] && lines(4, 90) == [2, 2], "as with whole names")
    }

    @Test func aBoxIsNamedShortAndInFull() throws {
        let sessions = ["example/shop", "sample/shop", ""].enumerated().map { at, project in
            Session(json: ["id": .text("\(at)"), "state": .text("working"), "project": .text(project)])
        }
        let looks = PillLooks(
            json: json(#"{"looks": [{"field": "project", "value": "sample/shop", "shows": "text", "text": "Other"}]}"#))
        let counts = SessionCounts(
            sessions, categories: Categories(), looks: looks, settings: SessionCountsSettings(),
            now: Instant(milliseconds: 0))
        let boxes = counts.groups.filter { $0.depth == 1 }
        #expect(boxes.map(counts.name) == ["Other · Working", "shop · Working", "(no project) · Working"])
        #expect(
            boxes.map(counts.fullName)
                == ["sample/shop · Working", "example/shop · Working", "(no project) · Working"])
    }
}
