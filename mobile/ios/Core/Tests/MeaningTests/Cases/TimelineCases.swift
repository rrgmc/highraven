import Foundation
import Meaning
import TestSupport
import Testing

@Suite struct TimelineCases: CasesSuite {
    static let file = "timeline.json"

    static func cases() throws -> [SharedCase] {
        try SharedCases.of(file, keys: ["entries", "now", "utc_offset"], optional: ["is_complete", "open", "look"])
    }

    @Test(arguments: try cases())
    func readsTurns(_ one: SharedCase) throws {
        let now = try #require(one.input.time("now"))
        let more = one.input.flagOrNil("is_complete") == false ? "1" : ""
        let timeline = Timeline(entries: ActivityPage(json: one.input).entries, more: more)
        let open = Set(one.input.texts("open").map { "t:" + $0 })
        let rows = timeline.rows(in: zone(one.input.text("utc_offset")), open: open, look: one.input.time("look"))
        one.expect(.list(rows.map { .object(told($0, now)) }))
    }

    private func told(_ row: Timeline.Row, _ now: Instant) -> JSONObject {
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
        case .turn(let turn, let lines, let isOpen):
            changed([
                "turn": .text(turn.entries[0].cursor), "text": .text(Texts.turn(turn, now: now)),
                "lines": .list(
                    lines.map { line in
                        .object(
                            changed(["kind": .text(line.kind.rawValue), "text": .text(line.text)]) {
                                if !line.link.isEmpty { $0["link"] = .text(line.link) }
                            })
                    }),
            ]) {
                let waited = Texts.waited(turn)
                if !waited.isEmpty { $0["waited"] = .text(waited) }
                if isOpen { $0["open"] = .bool(true) }
            }
        case .entry(let entry, let lasted):
            changed(["entry": .text(entry.cursor)]) { $0["seconds"] = lasted.map(JSON.integer) }
        case .idle(let seconds, _): ["idle": .text(Texts.idle(for: seconds))]
        case .look: ["look": .text(Texts.lookedHere)]
        case .moment(let entry):
            ["moment": .text(entry.cursor), "text": .text(Texts.activity(entry, in: .gmt))]
        }
    }
}
