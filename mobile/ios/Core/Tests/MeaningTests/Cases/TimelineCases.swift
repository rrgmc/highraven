import Foundation
import Meaning
import TestSupport
import Testing

@Suite struct TimelineCases: CasesSuite {
    static let file = "timeline.json"

    static func cases() throws -> [SharedCase] {
        try SharedCases.of(file, keys: ["entries", "utc_offset"], optional: ["is_complete", "look"])
    }

    @Test(arguments: try cases())
    func readsTurns(_ one: SharedCase) throws {
        let more = one.input.flagOrNil("is_complete") == false ? "1" : ""
        let timeline = Timeline(entries: ActivityPage(json: one.input).entries, more: more)
        let zone = zone(one.input.text("utc_offset"))
        one.expect(.list(timeline.rows(in: zone, look: one.input.time("look")).map { .object(told($0, zone)) }))
    }

    private func told(_ row: Timeline.Row, _ zone: TimeZone) -> JSONObject {
        switch row {
        case .day(let day):
            changed([
                "day": .text(day.date.description),
                "spells": .list(
                    day.spells.map { spell in
                        .object(
                            changed(["spent": .text(spell.spent.rawValue), "from": .text(spell.from.text)]) {
                                $0["to"] = spell.to.map { .text($0.text) }
                            })
                    }),
            ]) {
                if day.isPartial {
                    $0["partial"] = .bool(true)
                } else {
                    $0["text"] = .text(Texts.turnsOfDay(day.turns, waits: day.waits))
                }
            }
        case .entry(let one):
            changed(["entry": .text(one.entry.cursor), "text": .text(one.entry.timelineText(in: zone))]) {
                $0["waited"] = one.waited.map { .text(Texts.waited($0)) }
            }
        case .look: ["look": .text(Texts.lookedHere)]
        }
    }
}
