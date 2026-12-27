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
    func saysWhoseMoveItIs(_ one: SharedCase) {
        let session = Session(json: one.input.object("session"))
        var said: JSONObject = ["status": .object(session.status.json), "depends_on_me": .bool(session.dependsOnMe)]
        said["status_after_work"] = session.statusAfterWork.map { .object($0.json) }
        one.expect(.object(said))
    }
}

@Suite struct TaskCases: CasesSuite {
    static let file = "tasks.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["session", "now"]) }

    @Test(arguments: try cases())
    func followsTheTasks(_ one: SharedCase) throws {
        let session = Session(json: one.input.object("session"))
        let left = session.timeLeft(now: try #require(one.input.time("now")))
        one.expect(
            .object([
                "completed": .integer(session.tasks.completed),
                "current": session.tasks.current.map { .text($0.text) } ?? .null,
                "may_be_out_of_date": .bool(session.tasksMayBeOutOfDate),
                "left_ms": left.map { .integer(Int($0 / .milliseconds(1))) } ?? .null,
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
        one.expect(
            .object([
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
                "steps": shown.steps.isEmpty ? .null : .list(shown.steps.map { .text($0.rawValue) }),
            ]))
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

@Suite struct SinceLookCases: CasesSuite {
    static let file = "since_look.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["entries", "forge", "look"]) }

    @Test(arguments: try cases())
    func saysWhatHappenedSince(_ one: SharedCase) {
        let since = Activity.since(
            look: one.input.time("look"), in: one.input.objects("entries").map(Activity.init(json:)),
            forge: one.input.objects("forge").map(RepoStatus.init(json:)))
        one.expect(
            .list(
                since.map {
                    var json: JSONObject = ["kind": .text($0.kind.rawValue)]
                    switch $0.kind {
                    case .steps: json["steps"] = .list($0.steps.map(JSON.text))
                    case .pull: (json["pull"], json["merged"]) = (.text($0.pull), .bool($0.isMerged))
                    case .need: (json["question"], json["reason"]) = (.text($0.question), .text($0.reason))
                    default: json["summary"] = .text($0.summary)
                    }
                    return .object(json)
                }))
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

/// Only what the line is made from: the line itself does not show it yet (docs/milestones.md, M26).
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
                "bold": .bool(session.isUnseen),
                "tooltip": session.isUnseen ? .text(words) : .null,
                "said": session.isUnseen ? .text(Texts.unseen) : .null,
            ]))
    }
}
