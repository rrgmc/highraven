import TestSupport
import Testing

@testable import Meaning

@Suite struct LookCases: CasesSuite {
    static let file = "look.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["choices"], optional: ["change"]) }

    @Test(arguments: try cases())
    func readsAndWritesChoices(_ one: SharedCase) { one.expectChoices() }
}

@Suite struct RowsCases: CasesSuite {
    static let file = "rows.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["rows"], optional: ["change"]) }

    @Test(arguments: try cases())
    func readsAndWritesTheRows(_ one: SharedCase) { one.expectRows() }
}

@Suite struct PillCases: CasesSuite {
    static let file = "pills.json"

    static func cases() throws -> [SharedCase] {
        try SharedCases.of(file, keys: ["now", "settings", "choices", "sessions"], optional: ["accounts"])
    }

    @Test(arguments: try cases())
    func choosesPills(_ one: SharedCase) throws {
        let settings = SessionListSettings(json: one.input.object("settings"))
        let look = SessionLook(json: one.input.object("choices"))
        let list = SessionList(
            one.input.objects("sessions").map(Session.init(json:)), categories: Categories(json: [:]),
            settings: settings, now: try #require(one.input.time("now")))
        let accounts = Account.list(from: one.input)
        var pills: JSONObject = [:]
        for case .session(let session, _) in list.rows {
            pills[session.id] = .texts(
                session.pills(look, group: settings.group, hasSeveralAccounts: accounts.areSeveral).map {
                    ($0.isIcon ? "icon:" : "") + $0.level.rawValue
                })
        }
        one.expect(.object(pills))
    }
}

@Suite struct BranchCases: CasesSuite {
    static let file = "branches.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["now", "choices", "session"]) }

    @Test(arguments: try cases())
    func choosesBranches(_ one: SharedCase) throws { try one.expectBranches() }
}

/// The line of all pull requests, in the words of the desktop.
@Suite struct PullsSummaryCases: CasesSuite {
    static let file = "pulls_summary.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["now", "session"]) }

    @Test(arguments: try cases())
    func sumsUpPullRequests(_ one: SharedCase) throws {
        let summary = Session(json: one.input.object("session")).pullsSummary(now: try #require(one.input.time("now")))
        one.expect(summary.map { .object(json(of: $0)) } ?? .null)
    }

    private func json(of summary: PullsSummary) -> JSONObject {
        var json: JSONObject = ["bar": .null]
        if let checks = summary.checks {
            var bar: JSONObject = [:]
            bar.say("passed", checks.passed)
            bar.say("failed", checks.failed)
            bar.say("running", checks.running)
            bar.say("queued", checks.queued)
            json["bar"] = .object(bar)
            json["percent"] = .integer(checks.percentDone)
        }
        if let left = summary.secondsLeft { json["left"] = .text(Texts.checksLeft(seconds: left)) }
        json["items"] = .texts(
            summary.live.map(text) + summary.waits.map(text) + summary.tags.map(\.name) + summary.over.map(text))
        return json
    }

    private func text(_ group: [PullStatus]) -> String {
        let first = group[0]
        if group.count == 1 { return "#\(first.number)" }
        let word =
            switch first.state {
            case "open": first.isDraft ? "drafts" : "open"
            case "": "PRs"
            default: first.state
            }
        return "\(group.count) \(word)"
    }

    private func text(_ wait: PullWait) -> String {
        guard let count = wait.count else {
            return switch wait.kind {
            case .conflict: "conflict"
            case .checksFailed: "failing"
            case .changesRequested: "changes requested"
            case .approved: "approved"
            case .queue: "queue \(wait.place)" + (wait.secondsLeft.map { ", " + Texts.checksLeft(seconds: $0) } ?? "")
            }
        }
        return switch wait.kind {
        case .conflict: "\(count) in conflict"
        case .checksFailed: "\(count) failing"
        case .changesRequested: "\(count) with changes requested"
        case .approved: "\(count) approved"
        case .queue: "\(count) in the queue"
        }
    }
}

/// What only the phones do: tests/cases/README.md, "mobile/layouts.json".
@Suite struct LayoutCases: CasesSuite {
    static let file = "mobile/layouts.json"

    static func cases() throws -> [SharedCase] {
        try SharedCases.of(
            file, by: "rule",
            keys: [
                "choices": ["choices"], "rows": ["rows"],
                "project": ["choices", "group", "session"],
                "one_line": ["now", "choices", "session"],
                "summary_room": ["room", "gap", "parts"], "built_in": ["id"],
            ])
    }

    @Test(arguments: try cases())
    func isAsOnEveryPhone(_ one: SharedCase) throws {
        switch one.input.text("rule") {
        case "choices": one.expectChoices()
        case "rows": one.expectRows()
        case "project": placesTheProject(one)
        case "one_line": try showsOneLine(one)
        case "summary_room": try leavesOutWhatHasNoRoom(one)
        default: try isBuiltIn(one)
        }
    }

    private func placesTheProject(_ one: SharedCase) {
        let session = Session(json: one.input.object("session"))
        let list = ListLook(
            SessionLook(json: one.input.object("choices")),
            group: one.input.texts("group").compactMap(GroupLevel.init(rawValue:)))
        func text(_ pill: RowPill) -> String { (pill.isIcon ? "icon:" : "") + pill.level.rawValue }
        one.expect(
            .object([
                "picture": list.picture(of: session).map { .text($0) } ?? .null,
                "at_title": list.projectAtTitle(of: session).map { .text(text($0)) } ?? .null,
                "pills": .texts(list.pills(of: session).map(text)),
            ]))
    }

    private func showsOneLine(_ one: SharedCase) throws {
        let look = SessionLook(json: one.input.object("choices"))
        let brief = Session(json: one.input.object("session")).repoBrief(look, now: try #require(one.input.time("now")))
        one.expect(
            brief.map {
                .object([
                    "name": .text($0.line.name), "branch": .text($0.line.branch),
                    "pull": $0.pull.map { .integer($0.number) } ?? .null, "others": .integer($0.others),
                ])
            } ?? .null)
    }

    private func leavesOutWhatHasNoRoom(_ one: SharedCase) throws {
        let parts = try one.input.objects("parts").map {
            (part: try #require(SummaryPart(rawValue: $0.text("part"))), width: Double($0.int("width")))
        }
        let fits = SummaryPart.fitting(parts, gap: Double(one.input.int("gap")), room: Double(one.input.int("room")))
        one.expect(.texts(zip(parts, fits).filter(\.1).map(\.0.part.rawValue)))
    }

    private func isBuiltIn(_ one: SharedCase) throws {
        let layout = try #require(SessionLayouts()[one.input.text("id")])
        #expect(layout.isBuiltIn)
        one.expect(.object(["name": .text(layout.name), "choices": unlikeFull(layout.look)]))
    }

    private func unlikeFull(_ look: SessionLook) -> JSON {
        let full = SessionLook().json
        return .object(look.json.filter { full[$0.key] != $0.value })
    }
}

extension SharedCase {
    /// What a layout's choices are read as and written back as, of the keys that the case names.
    fileprivate func expectChoices() {
        expect(input.object("choices"), { SessionLook(json: $0).json }, { SessionLook(json: $0).json(over: $1) })
    }

    /// The same of how the rows of all lists look.
    fileprivate func expectRows() {
        expect(input.object("rows"), { RowsLook(json: $0).json }, { RowsLook(json: $0).json(over: $1) })
    }

    /// `read` gives every choice of what is stored, and `write` puts such choices over what was stored.
    private func expect(
        _ stored: JSONObject, _ read: (JSONObject) -> JSONObject, _ write: (JSONObject, JSONObject) -> JSONObject
    ) {
        let shown = read(read(stored).merging(input.object("change")) { $1 })
        func named(_ part: String, _ json: JSONObject) -> JSON {
            guard case .object(let all) = expected else { return .null }
            let keys = all.object(part).keys
            return .object(json.filter { keys.contains($0.key) })
        }
        expect(.object(["shown": named("shown", shown), "written": named("written", write(shown, stored))]))
    }

    /// The lines of a session's branches, with the pull requests, tags and bars of checks that show.
    fileprivate func expectBranches() throws {
        let look = SessionLook(json: input.object("choices"))
        let session = Session(json: input.object("session"))
        let now = try #require(input.time("now"))
        let branches = try #require(session.branches(look, now: now))
        expect(
            .object([
                "lines": .list(branches.lines.map { .object(json(of: $0, look)) }), "more": .integer(branches.more),
                "problems": .integer(branches.problems),
            ]))
    }

    private func json(of line: RepoLine, _ look: SessionLook) -> JSONObject {
        let items = line.items(inRow: true)
        let pulls = items.compactMap { if case .pull(let pull) = $0 { pull.number } else { nil } }
        let tags = items.compactMap { if case .tag(let tag) = $0 { tag.name } else { nil } }
        let bars = items.compactMap { item -> String? in
            switch item {
            case .pull(let pull): pull.isOpen && look.shows(pull.checks) ? "#\(pull.number)" : nil
            case .tag(let tag): look.shows(tag.checks) ? tag.name : nil
            case .commit(let commit): look.shows(commit.checks) ? "commit" : nil
            }
        }
        var json: JSONObject = ["name": .text(line.name)]
        json.say("branch", line.branch)
        json.say("faded", line.isFaded)
        if !pulls.isEmpty { json["pulls"] = .list(pulls.map { .integer($0) }) }
        json.say("tags", tags)
        json.say("bars", bars)
        return json
    }
}
