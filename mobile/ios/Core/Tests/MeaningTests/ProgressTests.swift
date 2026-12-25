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
        #expect(stopped().hasUnfinishedTasks)
        #expect(stopped("finished", "failed").hasUnfinishedTasks)
        #expect(!stopped("finished", "completed").hasUnfinishedTasks)
        #expect(!stopped("working").hasUnfinishedTasks)
        #expect(!stopped("ended").hasUnfinishedTasks)
        #expect(!Session(id: "claude:1").hasUnfinishedTasks)
        #expect(!stopped("finished", "pending", report(60, "11:40")).hasUnfinishedTasks)
        #expect(stopped("finished", "pending", report(60, "11:20")).hasUnfinishedTasks, "the list is newer")
        #expect(stopped("finished", "pending", report(100, "10:40")).hasUnfinishedTasks, "a report that does not show")
    }
}
