import TestSupport
import Testing

@testable import Meaning

@Suite struct UsageCases: CasesSuite {
    static let file = "usage.json"

    static func cases() throws -> [SharedCase] {
        try SharedCases.of(file, keys: ["usage", "sessions", "settings", "now", "utc_offset"])
    }

    @Test(arguments: try cases())
    func showsTheAccounts(_ one: SharedCase) throws {
        let now = try #require(one.input.time("now"))
        let zone = zone(one.input.text("utc_offset"))
        let accounts = AccountUsage.list(
            UsageReading.list(from: one.input), sessions: one.input.objects("sessions").map(Session.init(json:)),
            settings: UsageSettings(json: one.input.object("settings")), now: now)
        one.expect(
            .list(
                accounts.map { account in
                    var json: JSONObject = [
                        "title": .text(account.title), "agent": .text(Texts.agent(account.agent)),
                        "sessions": .integer(account.sessions), "read": .text(Texts.readAgo(account.takenAt, now: now)),
                    ]
                    json.say("old", account.isOld)
                    json.say(
                        "limits",
                        account.limits.map { limit in
                            var json: JSONObject = [
                                "name": .text(Texts.usageLimit(limit)),
                                "text": .text(Texts.usage(limit, now: now, in: zone)),
                            ]
                            json["used"] = limit.used(at: now).map(JSON.integer)
                            return json
                        })
                    json["trouble"] = account.trouble.map { .text(Texts.usageTrouble($0, agent: account.agent)) }
                    return .object(json)
                }))
    }

    /// Both are read again at each start.
    @Test(arguments: try cases())
    func isTheSameWhenItWasWritten(_ one: SharedCase) {
        let readings = UsageReading.list(from: one.input)
        #expect(readings.map { UsageReading(json: $0.json) } == readings)
        let settings = UsageSettings(json: one.input.object("settings"))
        let written = UsageSettings(json: settings.json)
        #expect(written.filter == settings.filter)
        #expect(written.order == settings.order && written.modelLimits == settings.modelLimits)
        #expect(written.json == settings.json)
    }
}
