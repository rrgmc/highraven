import Foundation
import TestSupport
import Testing

@testable import Meaning

@Suite struct TimeTests {
    /// Every day of 3000 years, and what the system's calendar says of some of them.
    @Test func theCalendar() throws {
        var calendar = Calendar(identifier: .gregorian)
        calendar.timeZone = .gmt
        var expected = try #require(LocalDate(year: 1583, month: 1, day: 1))
        for number in expected.dayNumber..<(expected.dayNumber + 1_000_000) {
            let day = LocalDate(dayNumber: number)
            if day != expected || LocalDate(year: day.year, month: day.month, day: day.day) != day {
                Issue.record("\(day) is not \(expected)")
                return
            }
            if number % 997 == 0 {
                let parts = calendar.dateComponents(
                    [.year, .month, .day, .weekday], from: Date(timeIntervalSince1970: Double(number) * 86_400))
                #expect([parts.year, parts.month, parts.day] == [day.year, day.month, day.day])
                // The system's begins with a Sunday, from 1.
                #expect(parts.weekday == (day.weekday + 1) % 7 + 1)
            }
            expected = day.adding(days: 1)
        }
        #expect(LocalDate(text: "2028-02-29") != nil)
        for wrong in ["2026-02-29", "2100-02-29", "2026-13-01", "2026-00-01", "2026-01-00", "2026-1-1", "today", ""] {
            #expect(LocalDate(text: wrong) == nil, "\(wrong)")
        }
    }

    @Test func aTimeIsWrittenAsTheCollectorWritesIt() {
        for (text, written) in [
            "2026-12-18T10:30:00.000Z": "2026-12-18T10:30:00.000Z",
            "2026-12-18t10:30:00.5+05:45": "2026-12-18T04:45:00.500Z",
            "2026-12-31 23:59:60Z": "2027-01-01T00:00:00.000Z",
            "1969-12-31T23:59:59.9999-00:30": "1970-01-01T00:29:59.999Z",
            "0001-01-01T00:00:00Z": "0001-01-01T00:00:00.000Z",
        ] {
            #expect(Instant(text: text)?.text == written, "\(text)")
        }
        #expect(Instant(milliseconds: -1).text == "1969-12-31T23:59:59.999Z")
        for wrong in [
            "1970-01-01T00:00:00Z", "2026-12-18", "2026-12-18T10:30Z", "2026-12-18T24:00:00Z", "2026-12-18T10:30:00.Z",
            "2026-12-18T10:30:00", "2026-12-18T10:30:00+5:45", "2026-12-18T10:30:00Z ", "２０26-12-18T10:30:00Z",
        ] {
            #expect(Instant(text: wrong) == nil, "\(wrong)")
        }
    }

    @Test func aDateIsCutToItsMillisecond() {
        let now = Instant.now
        #expect(Instant(now.date.addingTimeInterval(0.0004)) == now)
        #expect(time("2026-12-18T10:30:00.123Z").date.timeIntervalSince1970 == 1_797_589_800.123)
        for milliseconds in (0..<2000).map({ 1_797_589_800_000 + $0 }) {
            let moment = Instant(milliseconds: milliseconds)
            #expect(Instant(moment.date) == moment)
        }
    }
}
