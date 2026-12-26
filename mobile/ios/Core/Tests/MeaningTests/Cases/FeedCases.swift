import Meaning
import TestSupport
import Testing

@Suite struct FeedCases: CasesSuite {
    static let file = "feed.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["entries", "utc_offset"]) }

    @Test(arguments: try cases())
    func folds(_ one: SharedCase) throws {
        let feed = Feed().withNewest(ActivityPage(json: one.input))
        let rows = feed.rows(in: zone(one.input.text("utc_offset")))
        one.expect(
            .list(
                rows.map { row in
                    switch row {
                    case .day(let day, _): .object(["day": .text(day.description)])
                    case .entry(let entry, let worked):
                        .object(
                            changed(["cursor": .text(entry.cursor)]) { json in
                                json["worked_seconds"] = worked.map(JSON.integer)
                            })
                    }
                }))
    }
}
