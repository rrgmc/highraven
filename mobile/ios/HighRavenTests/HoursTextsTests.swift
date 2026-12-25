import Board
import Foundation
import Meaning
import Testing

@testable import HighRaven

@Suite struct HoursTextsTests {
    private func hours(_ text: String) -> HoursDay { HoursDay(json: jsonObject(of: text) ?? [:]) }

    private func session(_ times: String) throws -> HourSession {
        let day = hours(#"{"hours": [{"sessions": [{"session": "claude:1", \#(times)}]}]}"#)
        return try #require(day.hours.first?.sessions.first)
    }

    private let handed = #""worked_seconds": 3000, "background_seconds": 1200, "idle_seconds": 600"#

    @Test func saysWhichTimesCount() throws {
        var count = HoursCount()
        count.background = false
        #expect(
            timeTexts(of: try session(handed + #", "counted_seconds": 1800"#), count) == [
                "Counted: 30 min",
                "Working: 50 min, of it 30 min counted, and 20 min while only subagents or its own tasks ran, "
                    + "not counted",
                "Idle: 10 min, not counted",
            ])
        count.background = true
        #expect(
            timeTexts(of: try session(handed + #", "counted_seconds": 3000"#), count)[1]
                == "Working: 50 min, counted, of it 20 min while only subagents or its own tasks ran")
    }

    @Test func saysHowAWaitCounts() throws {
        let one = try session(#""worked_seconds": 600, "waiting_seconds": 480, "counted_seconds": 600"#)
        var count = HoursCount()
        func wait() -> String? { timeTexts(of: one, count).last }
        count.waiting = false
        #expect(timeTexts(of: one, count)[1] == "Working: 10 min, counted")
        #expect(wait() == "Waiting for my answer: 8 min, not counted")
        count.waiting = true
        #expect(wait() == "Waiting for my answer: 8 min, counted, a wait for 30 min at most")
        count.longestWait = .zero
        #expect(wait() == "Waiting for my answer: 8 min, counted")
    }

    @Test func saysTheTotal() {
        let day = hours(#"{"day": "2026-12-01", "today": "2026-12-01", "counted_seconds": 5400}"#)
        var count = HoursCount()
        count.waiting = false
        #expect(totalText(day, count).hasSuffix(" worked"))
        count.waiting = true
        #expect(totalText(day, count).hasSuffix(" worked or waiting"))
    }

    @Test func namesTheDay() {
        let now = SampleBoard.now
        let today = LocalDate(now, in: .gmt)
        let days = KnownDays(today: today, first: today.adding(days: -5))
        let loaded = LoadedHours(day: SampleBoard.someHours, at: now)
        func text(
            _ day: LocalDate? = nil, _ loaded: LoadedHours = LoadedHours(), _ days: KnownDays? = nil,
            isOld: Bool = false, now: Instant = now
        ) -> String { dayText(day, loaded, days, isOld: isOld, now: now, in: .gmt) }

        #expect(text() == "Today", "nothing is known yet")
        #expect(text(nil, loaded, days) == "Today")
        #expect(text(today.adding(days: -1), LoadedHours(), days) == "Yesterday")
        #expect(text(today.adding(days: -1)) == "Monday, November 30", "nobody said what today is")
        let tomorrow = now.adding(seconds: 86_400)
        #expect(text(nil, loaded, days, isOld: true) == "Today")
        #expect(text(nil, loaded, days, isOld: true, now: tomorrow) == "Tuesday, December 1")
    }
}
