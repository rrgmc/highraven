import Foundation
import Meaning
import TestSupport
import Testing

@Suite struct TextCases: CasesSuite {
    static let file = "text.json"
    static let attentionFile: String? = "attention/text.json"

    /// One of the texts: the keys that it is made from, and how.
    private struct Text: Sendable {
        let keys: Set<String>
        let write: @Sendable (JSONObject) throws -> String

        init(_ keys: String..., write: @escaping @Sendable (JSONObject) throws -> String) {
            self.keys = Set(keys)
            self.write = write
        }
    }

    private static let written: [String: Text] = [
        "tokens": Text("count") { Texts.tokens($0.integer("count")) },
        "percent": Text("part", "all") { Texts.percent($0.integer("part"), of: $0.integer("all")) },
        "age": Text("then", "now") { Texts.age($0.time("then"), now: try now($0)) },
        "notice_time": Text("then", "now", "utc_offset") {
            Texts.noticeTime($0.time("then"), now: try now($0), in: zone($0.text("utc_offset")))
        },
        "duration": Text("seconds") { Texts.duration(seconds: $0.integer("seconds")) },
        "silence": Text("seconds") { Texts.silence($0.integer("seconds")) },
        "checks_left": Text("seconds") { Texts.checksLeft(seconds: $0.integer("seconds")) },
        "least_left": Text("seconds") { Texts.leastLeft(seconds: $0.integer("seconds")) },
        "wait_left": Text("seconds") { Texts.waitLeft(seconds: $0.integer("seconds")) },
        "range_left": Text("least", "most") {
            Texts.rangeLeft(least: $0.integer("least"), most: $0.integer("most"))
        },
        "max_age": Text("seconds") { Texts.maxAge(.seconds($0.integer("seconds"))) },
        "clock": Text("time", "utc_offset") { Texts.clock($0.time("time"), in: zone($0.text("utc_offset"))) },
        "moment": Text("time", "now", "utc_offset") {
            Texts.moment($0.time("time"), now: try now($0), in: zone($0.text("utc_offset")))
        },
        "day": Text("day", "today") { Texts.day(day($0.text("day")), today: day($0.text("today"))) },
        "state": Text("state") { Texts.state(try #require(SessionState(rawValue: $0.text("state")))) },
        "status": Text("kind") { Texts.status(value: $0.text("kind")) },
        "badge": Text("session") { Texts.badge(Session(json: $0.object("session"))) },
        "reason": Text("status") { Texts.reason(WorkStatus(json: $0.object("status"))) },
        "background": Text("subagents", "wait_pr", "background") {
            Texts.background(
                subagents: $0.int("subagents"), waitPr: $0.text("wait_pr"), background: $0.flag("background"))
        },
        "activity": Text("entry") { Texts.activity(Activity(json: $0.object("entry")), in: .gmt) },
        "activity_reason": Text("entry") { Texts.activityReason(Activity(json: $0.object("entry"))) },
        "notice": Text("kind", "reason") { NoticeText.state(kind: $0.text("kind"), reason: $0.text("reason")) },
        "asked": Text("reason", "question") { Texts.asked(reason: $0.text("reason"), question: $0.text("question")) },
        "agent": Text("agent") { Texts.agent($0.text("agent")) },
        "app": Text("agent") { Texts.app($0.text("agent")) },
        "lasting": Text("since", "now") { Texts.lasting($0.time("since"), now: try now($0)) },
        // Before the list is loaded there are no choices.
        "level": Text("session", "now") {
            Texts.attention(
                AttentionChoices(json: $0.object("attention")),
                try #require(Session(json: $0.object("session")).attention), now: try now($0))
        },
        "unseen": Text("since", "now", "utc_offset") {
            Texts.unseen($0.time("since"), now: try now($0), in: zone($0.text("utc_offset")))
        },
        "model": Text("tokens") { Texts.model(Tokens(json: $0.object("tokens"))) },
        "cache": Text("session", "now", "utc_offset") {
            Texts.cache(of: Session(json: $0.object("session")), now: try now($0), in: zone($0.text("utc_offset")))
        },
        "forge_trouble": Text("trouble", "now", "utc_offset") {
            Texts.forgeTrouble(
                ForgeTrouble(json: $0.object("trouble")), now: try now($0), in: zone($0.text("utc_offset")))
        },
        "counted": Text("count") { Texts.counted(HoursCount(json: $0.object("count"))) },
    ]

    private static func now(_ input: JSONObject) throws -> Instant { try #require(input.time("now")) }

    /// A text that is not in the list above fails, by its name.
    static func cases() throws -> [SharedCase] {
        try files.flatMap {
            try SharedCases.of($0, by: "text", keys: written.mapValues(\.keys), optional: ["level": ["attention"]])
        }
    }

    @Test(arguments: try cases())
    func writes(_ one: SharedCase) throws {
        one.expect(.text(try #require(Self.written[one.input.text("text")]).write(one.input)))
    }
}
