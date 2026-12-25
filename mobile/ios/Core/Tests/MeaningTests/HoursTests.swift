import Foundation
import Meaning
import TestSupport
import Testing

/// What is written back of the settings of the hours, and how an hour reads on this device.
@Suite struct HoursTests {
    @Test func whatIsNotKnownIsKept() {
        let stored = json(
            """
            {"filter": {"mood": {"include": ["calm"]}, "state": {"exclude": ["ended"]}}, "dashboard_filter": false,
             "columns": ["mood", "machine"], "size": {"rows": 3},
             "count": {"waiting": true, "background": true, "longest_wait_seconds": 90, "least_seconds": 60,
              "list": "longest", "naps": true}}
            """)
        let settings = HoursSettings(json: stored)
        #expect(settings.json == stored)

        // Also when what is known changes, or says nothing any more.
        let changedOne = changed(settings) {
            $0.filter = SessionFilter()
            $0.count.least = .seconds(300)
            $0.showsMachine = false
        }
        #expect(
            changedOne.json
                == json(
                    """
                    {"filter": {"mood": {"include": ["calm"]}}, "dashboard_filter": false, "size": {"rows": 3},
                     "count": {"waiting": true, "background": true, "longest_wait_seconds": 90, "least_seconds": 300,
                      "list": "longest", "naps": true}}
                    """))
        let list = changed(settings) { $0.count.list = .summaryOrWorked }
        #expect(list.json.object("count").text("list") == "summary")
    }

    @Test func aNewOneHasTheDefaultsOfTheDesktop() {
        #expect(
            HoursSettings().json
                == json(
                    """
                    {"count": {"waiting": false, "background": true, "longest_wait_seconds": 1800, "least_seconds": 60,
                      "list": "worked"}}
                    """))
        let shows = changed(HoursSettings()) { $0.showsMachine = true }
        #expect(shows.showsMachine)
        #expect(shows.json.texts("columns") == ["machine"])
        #expect(changed(shows) { $0.showsMachine = false }.json["columns"] == nil)
    }

    @Test func whatIsAskedFor() {
        #expect(HoursRequest().query.keys.sorted() == ["count"])
        #expect(HoursRequest(day: day("2026-12-01")).query["day"] == "2026-12-01")
    }

    private func hour(_ start: String) -> Hour { Hour(start: time(start), end: time(start).adding(seconds: 3600)) }

    /// The day is the collector's. Its hours are told by this device's clock, as on the desktop.
    @Test func anHourSaysItsDayWhereThatIsAnotherOneHere() {
        let day = day("2026-12-01")
        #expect(hour("2026-12-01T00:00:00Z").span(of: day, in: .gmt) == "00:00–01:00")
        #expect(hour("2026-12-01T23:00:00Z").span(of: day, in: .gmt, to: " to ") == "23:00 to 00:00")
        #expect(hour("2026-12-01T00:00:00Z").span(of: day, in: zone("America/New_York")) == "Nov 30 19:00–20:00")
        #expect(hour("2026-12-01T23:00:00Z").span(of: day, in: zone("Asia/Kathmandu")) == "Dec 2 04:45–05:45")
        #expect(Hour().span(of: day, in: .gmt) == "–")
    }

    @Test func theHoursOfAChangeOfTheClocks() {
        let berlin = zone("Europe/Berlin")
        // Twice the same hour of the clock.
        #expect(hour("2026-10-25T00:00:00Z").span(of: day("2026-10-25"), in: berlin) == "02:00–02:00")
        #expect(hour("2026-10-25T01:00:00Z").span(of: day("2026-10-25"), in: berlin) == "02:00–03:00")
        #expect(hour("2026-03-29T00:00:00Z").span(of: day("2026-03-29"), in: berlin) == "01:00–03:00")
    }

    @Test func aDayThatMakesNoSenseIsNone() {
        let day = HoursDay(json: json(#"{"day": "today", "today": "2026-13-01", "hours": [1, {"sessions": [2]}]}"#))
        #expect(day.day == nil && day.today == nil && day.firstDay == nil)
        #expect(day.hours.count == 2)
        #expect(day.counted == 0)
    }
}
