import Meaning
import TestSupport
import Testing

@Suite struct ProgressTests {
    private let now = time("2026-12-18T12:00:00Z")

    private func session(_ text: String) -> Session { Session(json: json(text)) }

    @Test func saysSinceWhen() {
        let working = session(
            """
            {"id": "claude:1", "state": "working", "tasks_at": "2026-12-18T11:30:00Z",
             "tasks": [{"text": "Build", "status": "in_progress", "started_at": "2026-12-18T11:20:00Z"}]}
            """)
        #expect(working.shownProgress(now: now)?.since == working.tasks[0].startedAt)
        #expect(working.shownProgress(now: now)?.since != nil)
        let reported = session(
            #"{"id": "claude:1", "state": "finished", "progress": {"percent": 60}, "progress_at": "2026-12-18T11:40:00Z"}"#
        )
        #expect(reported.shownProgress(now: now)?.since == reported.progressAt)
        #expect(reported.progressAt != nil)
    }

    @Test func aReportTakesThePlaceOfAnUnfinishedList() {
        func stopped(_ state: String = "finished", _ status: String = "pending", _ more: String = "") -> Session {
            session(
                """
                {"id": "claude:1", "state": "\(state)", "last_prompt_at": "2026-12-18T11:00:00Z",
                 "tasks": [{"text": "Build", "status": "\(status)"}], "tasks_at": "2026-12-18T11:30:00Z"\(more)}
                """)
        }
        func report(_ percent: Int, _ time: String) -> String {
            #", "progress": {"percent": \#(percent)}, "progress_at": "2026-12-18T\#(time):00Z""#
        }
        #expect(stopped().hasUnfinishedTasks(now: now))
        #expect(stopped("finished", "failed").hasUnfinishedTasks(now: now))
        #expect(!stopped("finished", "completed").hasUnfinishedTasks(now: now))
        #expect(!stopped("working").hasUnfinishedTasks(now: now))
        #expect(!stopped("ended").hasUnfinishedTasks(now: now))
        #expect(!Session(id: "claude:1").hasUnfinishedTasks(now: now))
        #expect(!stopped("finished", "pending", report(60, "11:40")).hasUnfinishedTasks(now: now))
        #expect(stopped("finished", "pending", report(60, "11:20")).hasUnfinishedTasks(now: now), "the list is newer")
        #expect(stopped("finished", "pending", report(100, "10:40")).hasUnfinishedTasks(now: now), "a report that does not show")
        let asked = #", "my_prompt_at": "2026-12-18T11:50:00Z""#
        #expect(!stopped("finished", "pending", report(60, "11:40") + asked).hasUnfinishedTasks(now: now))
        #expect(
            stopped("finished", "pending", report(60, "11:40") + asked)
                .hasUnfinishedTasks(now: time("2026-12-18T12:40:00Z")), "a report that was dropped")
    }

    /// Its details drop it with its line. One that was all done stays there until then.
    @Test func dropsAReportThatHasBeenOutOfDate() {
        let asked = session(
            #"{"id": "claude:1", "my_prompt_at": "2026-12-18T11:50:00Z", "progress": {"percent": 100}, "progress_at": "2026-12-18T11:40:00Z"}"#
        )
        #expect(asked.reportToShow(now: now) == asked.progress)
        #expect(asked.shownProgress(now: now) == nil)
        #expect(asked.reportToShow(now: time("2026-12-18T12:39:59Z")) == asked.progress)
        #expect(asked.reportToShow(now: time("2026-12-18T12:40:00Z")) == nil)
        #expect(Session(id: "claude:1").reportToShow(now: now) == nil)
    }
}
