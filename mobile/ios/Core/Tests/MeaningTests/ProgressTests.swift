import Meaning
import TestSupport
import Testing

@Suite struct ProgressTests {
    private let now = time("2026-12-18T12:00:00Z")

    private func session(_ text: String) -> Session { Session(json: json(text)) }

    /// Without its step, a line needs a number, and leaves the summary there.
    @Test func aLineWithoutTextNeedsANumber() {
        let now = time("2026-12-01T12:00:00Z")
        func session(_ more: String) -> Session {
            Session(
                json: json(
                    #"{"id": "a", "state": "working", "progress_at": "2026-12-01T11:59:00Z", \#(more)}"#))
        }
        func look(_ progress: SessionLook.Progress) -> SessionLook { changed(SessionLook()) { $0.progress = progress } }
        let tasks = session(#""tasks": [{"text": "One", "status": "in_progress"}, {"text": "Two"}]"#)
        let report = session(#""progress": {"now": "The pages", "percent": 40}"#)
        let onlyLeft = session(#""progress": {"now": "The pages", "eta_seconds": 1800}"#)
        let onlyText = session(#""progress": {"now": "The pages"}"#)
        for one in [tasks, report, onlyLeft] {
            #expect(look(.line).progressLine(of: one, now: now) == look(.numbers).progressLine(of: one, now: now))
            #expect(look(.numbers).progressLine(of: one, now: now) != nil)
        }
        #expect(look(.line).progressLine(of: onlyText, now: now) != nil)
        #expect(look(.numbers).progressLine(of: onlyText, now: now) == nil)
        for progress in [SessionLook.Progress.count, .hidden] {
            #expect(!look(progress).hasProgressLine && look(progress).progressLine(of: tasks, now: now) == nil)
        }
        let shown = tasks.shownProgress(now: now)
        #expect(!look(.line).showsSummary(below: shown) && look(.numbers).showsSummary(below: shown))
        #expect(look(.line).showsSummary(below: report.shownProgress(now: now)))
        #expect(!changed(look(.numbers)) { $0.summary = false }.showsSummary(below: shown))
    }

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

    /// The details have the bar of the lists over the tasks, unless a report has its own.
    @Test func theTasksHaveABarWithoutAReport() {
        func bar(_ state: String, _ statuses: [String], _ more: String = "") -> ShownProgress? {
            let tasks = statuses.map { #"{"text": "Build", "status": "\#($0)"}"# }.joined(separator: ",")
            return session(
                #"{"id": "claude:1", "state": "\#(state)", "tasks": [\#(tasks)], "tasks_at": "2026-12-18T11:30:00Z"\#(more)}"#
            ).tasksBar(now: now)
        }
        let working = bar("working", ["completed", "in_progress", "pending"])
        #expect(working?.steps == [.completed, .inProgress, .pending] && working?.isOld == false)
        let stopped = bar("idle", ["completed", "in_progress", "pending"])
        #expect(stopped?.steps == [.completed, .inProgress, .pending] && stopped?.isOld == true)
        #expect(stopped?.isStopped == true && stopped?.secondsLeft == nil)
        // The checks go on whatever the session does, so their time is not old.
        let checked = bar(
            "idle", ["completed", "pending"],
            #", "forge": [{"pulls": [{"state": "open", "checks": {"running": 1, "eta_seconds": 1700}, "polled_at": "2026-12-18T12:00:00Z"}]}]"#
        )
        #expect(checked?.secondsLeft == 1700 && checked?.isLeftAtLeast == true && checked?.isLeftOld == false)
        let long = bar("working", ["completed", "in_progress"] + Array(repeating: "pending", count: 18))
        #expect(long?.steps == [] && long?.percent == 5)

        #expect(bar("idle", ["completed"]) == nil)
        #expect(bar("ended", ["completed", "pending"]) == nil)
        #expect(bar("idle", []) == nil)
        func report(_ percent: Int) -> String {
            #", "progress": {"percent": \#(percent)}, "progress_at": "2026-12-18T11:40:00Z""#
        }
        for state in ["working", "idle"] {
            #expect(bar(state, ["completed", "in_progress"], report(60)) == nil, "it has a bar of its own")
            let asked = #", "my_prompt_at": "2026-12-18T11:50:00Z""#
            #expect(bar(state, ["completed", "in_progress"], report(100) + asked) != nil, "a report that was dropped")
        }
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

    /// A badge with the count of the list would then only say it again.
    @Test func knowsWhetherItHasTheCountOfAList() {
        func has(_ progress: String) -> Bool? {
            let one = session(
                """
                {"id": "claude:1", "state": "idle", "tasks_at": "2026-12-18T11:30:00Z",
                 "tasks": [{"text": "Build", "status": "completed"}, {"text": "Test"}],
                 "progress": \(progress), "progress_at": "2026-12-18T11:20:00Z"}
                """)
            return one.shownProgress(now: now)?.hasCount(of: one.tasks)
        }
        #expect(has(#"{"percent": 97, "done": 1, "total": 2}"#) == true)
        #expect(has(#"{"done": 0, "total": 2}"#) == false)
        #expect(has(#"{"done": 1, "total": 3}"#) == false)
        #expect(has(#"{"percent": 50}"#) == false)
    }

    /// Its details drop it with its line: at once when it was all done, else after its three intervals or an hour.
    @Test func dropsAReportThatHasBeenOutOfDate() {
        func asked(_ progress: String) -> Session {
            session(
                #"{"id": "claude:1", "my_prompt_at": "2026-12-18T11:50:00Z", "progress": \#(progress), "progress_at": "2026-12-18T11:40:00Z"}"#
            )
        }
        #expect(asked(#"{"percent": 100}"#).reportToShow(now: now) == nil)
        let often = asked(#"{"percent": 60, "every_seconds": 600}"#)
        #expect(often.reportToShow(now: time("2026-12-18T12:09:59Z")) == often.progress)
        #expect(often.reportToShow(now: time("2026-12-18T12:10:00Z")) == nil)
        let once = asked(#"{"percent": 60}"#)
        #expect(once.reportToShow(now: time("2026-12-18T12:39:59Z")) == once.progress)
        #expect(once.reportToShow(now: time("2026-12-18T12:40:00Z")) == nil)
        #expect(Session(id: "claude:1").reportToShow(now: now) == nil)
    }
}
