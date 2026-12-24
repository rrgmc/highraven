import TestSupport
import Testing

@testable import Meaning

@Suite struct HoursCases: CasesSuite {
    static let file = "hours.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["answer"]) }

    @Test(arguments: try cases())
    func listsTheHours(_ one: SharedCase) {
        let day = HoursDay(json: one.input.object("answer"))
        one.expect(
            .object(["counted_seconds": .integer(day.counted), "hours": .list(day.hours.map { .object(json(of: $0)) })])
        )
    }

    private func json(of hour: Hour) -> JSONObject {
        var json: JSONObject = [
            "counted_seconds": .integer(hour.counted),
            "sessions": .list(hour.sessions.map { .object(self.json(of: $0)) }),
        ]
        json.say("start", hour.start)
        json.say("end", hour.end)
        json.say("current", hour.isCurrent)
        json.say("needs_input", hour.needsInput)
        json.say("stuck", hour.stuck)
        json.say("ended", hour.ended)
        return json
    }

    private func json(of one: HourSession) -> JSONObject {
        var json: JSONObject = ["session": .text(one.id), "counted_seconds": .integer(one.counted)]
        json.say("title", one.title)
        json.say("project", one.project)
        json.say("machine", one.machine)
        json.say("summary", one.summary)
        json.say("state", one.state?.rawValue ?? "")
        json.say("stuck", one.isStuck)
        json.say("worked_seconds", one.times.worked)
        json.say("waiting_seconds", one.times.waiting)
        json.say("idle_seconds", one.times.idle)
        json.say("background_seconds", one.times.background)
        return json
    }
}

@Suite struct HoursSettingsCases: CasesSuite {
    static let file = "hours_settings.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["settings"]) }

    @Test(arguments: try cases())
    func asksForTheHours(_ one: SharedCase) {
        let settings = HoursSettings(json: one.input.object("settings"))
        one.expect(
            .object([
                "filter": .object(settings.filter.json()), "count": .object(settings.count.json),
                "columns": .texts(settings.columns.map(\.rawValue)),
            ]))
    }

    /// What is asked is what is said above, and written settings ask the same.
    @Test(arguments: try cases())
    func theRequestAndWrittenSettingsAreTheSame(_ one: SharedCase) {
        let settings = HoursSettings(json: one.input.object("settings"))
        let query = HoursRequest(filter: settings.filter, count: settings.count).query
        #expect(query["count"].flatMap(jsonObject(of:)) == settings.count.json)
        #expect((query["filter"].flatMap(jsonObject(of:)) ?? [:]) == settings.filter.json())
        let again = HoursSettings(json: settings.json)
        #expect(again.filter == settings.filter && again.count == settings.count && again.columns == settings.columns)
    }

    /// A tap or a number at a time, from a new view.
    @Test(arguments: try cases())
    func theFormAsksForTheSame(_ one: SharedCase) throws {
        let wanted = HoursSettings(json: one.input.object("settings"))
        var made = HoursSettings()
        made.filter = try #require(filterMade(by: wanted.filter))
        made.count.waiting = wanted.count.waiting
        made.count.background = wanted.count.background
        made.count.list = wanted.count.list
        func typed(_ time: Duration, _ most: Int) throws -> Duration {
            try #require(HoursCount.minutes("\(time.wholeSeconds / 60)", most: most))
        }
        made.count.longestWait = try typed(wanted.count.longestWait, HoursCount.mostWait)
        made.count.least = try typed(wanted.count.least, HoursCount.mostLeast)
        made.showsMachine = wanted.showsMachine
        let again = HoursSettings(json: made.json)
        #expect(
            HoursRequest(filter: again.filter, count: again.count).query
                == HoursRequest(filter: wanted.filter, count: wanted.count).query)
        #expect(again.showsMachine == wanted.showsMachine)
    }
}
