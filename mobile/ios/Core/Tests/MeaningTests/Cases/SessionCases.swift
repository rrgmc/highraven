import Meaning
import TestSupport
import Testing

@Suite struct SessionCases: CasesSuite {
    static let file = "session.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["session"]) }

    /// What is expected names only the fields that the case is about.
    @Test(arguments: try cases())
    func reads(_ one: SharedCase) throws {
        guard case .object(let expected) = one.expected else { throw NoFields() }
        #expect(!expected.isEmpty)
        let read = Session(json: one.input.object("session")).json
        one.expect(.object(Dictionary(uniqueKeysWithValues: expected.keys.map { ($0, read[$0] ?? .null) })))
    }

    private struct NoFields: Error {}

    @Test(arguments: try cases())
    func isTheSameAfterItsCopyWasReadAgain(_ one: SharedCase) {
        let session = Session(json: one.input.object("session"))
        #expect(jsonObject(of: session.json.jsonText).map(Session.init(json:)) == session)
    }
}

@Suite struct StatusCases: CasesSuite {
    static let file = "status.json"
    static let attentionFile: String? = "attention/status.json"

    static func cases() throws -> [SharedCase] { try files.flatMap { try SharedCases.of($0, keys: ["session"]) } }

    @Test(arguments: try cases())
    func saysWhatItDoes(_ one: SharedCase) {
        let session = Session(json: one.input.object("session"))
        var said: JSONObject = ["status": .object(session.status.json), "depends_on_me": .bool(session.dependsOnMe)]
        said["work"] = session.work.map { .object($0.json) }
        said["work_badge"] = session.workBadge.map { .text($0.rawValue) }
        one.expect(.object(said))
    }
}

@Suite struct TaskCases: CasesSuite {
    static let file = "tasks.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["session", "now"]) }

    @Test(arguments: try cases())
    func followsTheTasks(_ one: SharedCase) throws {
        let session = Session(json: one.input.object("session"))
        let left = session.listLeft(now: try #require(one.input.time("now")))
        one.expect(
            .object([
                "completed": .integer(session.tasks.completed),
                "current": session.tasks.current.map { .text($0.text) } ?? .null,
                "may_be_out_of_date": .bool(session.tasksMayBeOutOfDate),
                "left": left.map { .list([.integer($0.least), .integer($0.most)]) } ?? .null,
            ]))
    }
}

@Suite struct ProgressCases: CasesSuite {
    static let file = "progress.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["session", "now"]) }

    @Test(arguments: try cases())
    func showsTheProgress(_ one: SharedCase) throws {
        let now = try #require(one.input.time("now"))
        guard let shown = Session(json: one.input.object("session")).shownProgress(now: now) else {
            return one.expect(.null)
        }
        var json: JSONObject = [
            "source": .text(shown.source.rawValue),
            "percent": shown.percent.map(JSON.integer) ?? .null,
            "guess": .bool(shown.isGuess),
            "done": .integer(shown.done),
            "total": .integer(shown.total),
            "step": .text(shown.step),
            "step_from": .text(shown.isStepReported ? "report" : "tasks"),
            "old": .bool(shown.isOld),
            "left_s": shown.secondsLeft.map(JSON.integer) ?? .null,
            "at_least": .bool(shown.isLeftAtLeast),
            "left_after": .text(shown.leftAfter),
            "steps": shown.steps.isEmpty ? .null : .list(shown.steps.map { .text($0.rawValue) }),
        ]
        if let from = shown.secondsLeftFrom { json["left_from_s"] = .integer(from) }
        if !shown.shares.isEmpty { json["shares"] = .list(shown.shares.map(JSON.integer)) }
        one.expect(.object(json))
    }
}

@Suite struct SchedulesCases: CasesSuite {
    static let file = "schedules.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["session", "now"]) }

    @Test(arguments: try cases())
    func saysWhenTheNextOneComes(_ one: SharedCase) throws {
        let now = try #require(one.input.time("now"))
        let session = Session(json: one.input.object("session"))
        func time(_ at: Instant?) -> JSON { at.map { .text($0.text) } ?? .null }
        func json(_ its: ReportSchedule?) -> JSON {
            its.map { .object(["due": time($0.due), "ends": time($0.ends)]) } ?? .null
        }
        one.expect(
            .object(["progress": json(session.progressSchedule(now: now)), "summary": json(session.summarySchedule(now: now))]))
    }
}

@Suite struct TimesCases: CasesSuite {
    static let file = "times.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["session", "received_at", "now"]) }

    @Test(arguments: try cases())
    func countsOn(_ one: SharedCase) throws {
        let times = Session(json: one.input.object("session")).times(
            until: try #require(one.input.time("now")), receivedAt: try #require(one.input.time("received_at")))
        one.expect(
            .object([
                "worked": .integer(times.worked), "waiting": .integer(times.waiting), "idle": .integer(times.idle),
                "background": .integer(times.background),
            ]))
    }
}

@Suite struct SearchCases: CasesSuite {
    static let file = "search.json"
    static let attentionFile: String? = "attention/search.json"

    static func cases() throws -> [SharedCase] {
        try files.flatMap { try SharedCases.of($0, keys: ["search", "session"]) }
    }

    @Test(arguments: try cases())
    func finds(_ one: SharedCase) {
        one.expect(.bool(SessionSearch(one.input.text("search")).matches(Session(json: one.input.object("session")))))
    }
}

@Suite struct OldProjectsCases: CasesSuite {
    static let file = "old_projects.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["now", "sessions"], optional: ["looks"]) }

    @Test(arguments: try cases())
    func leavesOutOldProjects(_ one: SharedCase) throws {
        let old = oldProjects(
            one.input.objects("sessions").map { Session(json: $0) }, looks: PillLooks(json: one.input),
            now: try #require(one.input.time("now")))
        one.expect(.list(old.sorted().map { .text($0) }))
    }
}

@Suite struct FailureCases: CasesSuite {
    static let file = "mobile/failure.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["session", "now", "utc_offset"]) }

    @Test(arguments: try cases())
    func saysWhyItFailed(_ one: SharedCase) throws {
        let session = Session(json: one.input.object("session"))
        let now = try #require(one.input.time("now"))
        one.expect(.text(Texts.failure(session, now: now, in: zone(one.input.text("utc_offset")))))
    }
}

@Suite struct RenameCases: CasesSuite {
    static let file = "mobile/rename.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["session", "before", "typed"]) }

    @Test(arguments: try cases())
    func saysWhatIsAskedOfTheCollector(_ one: SharedCase) {
        let session = Session(json: one.input.object("session"))
        let new = session.newTitle(before: one.input.text("before"), typed: one.input.text("typed"))
        one.expect(new.map { .object(["title": $0.text.map(JSON.text) ?? .null]) } ?? .null)
    }

    /// The field takes no more, and no emoji of several characters in two.
    @Test func aFieldTakesWhatFits() {
        let most = String(repeating: "a", count: 80)
        #expect(NewTitle.fitting(most) == most)
        #expect(NewTitle.fitting(most + "b") == most)
        #expect(NewTitle.fitting(String(most.dropLast()) + "👩‍🚀") == String(most.dropLast()))
    }
}

/// Only what the line is made from. The line itself is in the tests of the app (`UnseenTests`).
@Suite struct UnseenCases: CasesSuite {
    static let file = "unseen.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["session", "now", "utc_offset"]) }

    @Test(arguments: try cases())
    func saysWhatIsNew(_ one: SharedCase) throws {
        let session = Session(json: one.input.object("session"))
        let now = try #require(one.input.time("now"))
        let words = Texts.unseen(session.unseenSince, now: now, in: zone(one.input.text("utc_offset")))
        one.expect(
            .object([
                "badge": session.isUnseen ? .text(Texts.newBadge) : .null,
                "tooltip": session.isUnseen ? .text(words) : .null,
                "said": session.isUnseen ? .text(Texts.unseen) : .null,
            ]))
    }
}
