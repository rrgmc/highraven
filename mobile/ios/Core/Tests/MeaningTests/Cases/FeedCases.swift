import Meaning
import TestSupport
import Testing

@Suite struct FeedCases: CasesSuite {
    static let file = "feed.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["entries", "utc_offset"]) }

    @Test(arguments: try cases())
    func folds(_ one: SharedCase) throws {
        let feed = Feed().withNewest(ActivityPage(json: one.input))
        let zone = zone(one.input.text("utc_offset"))
        one.expect(
            .list(
                feed.rows(in: zone).map { row in
                    switch row {
                    case .day(let day, _): .object(["day": .text(day.description)])
                    case .entry(let line):
                        .object(
                            changed([
                                "cursor": .text(line.entry.cursor), "text": .text(Texts.feed(line, in: zone)),
                            ]) { json in
                                let more = line.entry.longText(in: zone)
                                if !more.isEmpty { json["more"] = .text(more) }
                            })
                    }
                }))
    }
}
