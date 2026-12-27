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

/// What only the phones do: tests/cases/README.md, "mobile/layouts.json".
@Suite struct LayoutCases: CasesSuite {
    static let file = "mobile/layouts.json"

    static func cases() throws -> [SharedCase] {
        try SharedCases.of(
            file, by: "rule",
            keys: [
                "choices": ["choices"], "rows": ["rows"],
                "one_line": ["now", "choices", "session"], "built_in": ["id"],
            ])
    }

    @Test(arguments: try cases())
    func isAsOnEveryPhone(_ one: SharedCase) throws {
        switch one.input.text("rule") {
        case "choices": one.expectChoices()
        case "rows": one.expectRows()
        case "one_line": try showsOneLine(one)
        default: try isBuiltIn(one)
        }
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
