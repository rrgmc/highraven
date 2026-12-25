import Foundation
import Meaning
import TestSupport
import Testing

/// What the shared cases do not have: the other answers of the collector, and its live stream.
@Suite struct ProtocolTests {
    private let key = String(repeating: "ab", count: 32)

    @Test func theStream() throws {
        #expect(StreamEvent(event: "reset", data: "") == .reset)
        #expect(StreamEvent(event: "activity", data: "{}") == .activityChanged)
        #expect(StreamEvent(event: "forge_access", data: "{}") == .forgeAccessChanged)
        #expect(StreamEvent(event: "removed", data: "{}") == .removed)
        #expect(
            StreamEvent(event: "handled", data: #"{"notices": [7, "8", 5000000000]}"#)
                == .noticesHandled([7, 5_000_000_000]))
        let session = changed(Session(id: "claude:s1")) {
            $0.state = .idle
            $0.status = SessionStatus(.idle)
        }
        #expect(
            StreamEvent(event: "session", data: #"{"id": "claude:s1", "state": "idle"}"#) == .sessionChanged(session))
        #expect(
            StreamEvent(
                event: "categories",
                data: ##"{"categories": [{"id": 3, "name": "Work", "colour": "#0d6efd"}], "projects": {"shop": 3}}"##)
                == .categoriesChanged(
                    Categories(categories: [OwnCategory(id: 3, name: "Work", colour: "#0d6efd")], projects: ["shop": 3])
                ))
        #expect(
            StreamEvent(
                event: "looks", data: #"{"looks": [{"field": "machine", "value": "laptop", "shows": "icon"}]}"#)
                == .looksChanged(
                    changed(PillLooks()) {
                        $0.choose(ChosenLook(field: "machine", value: "laptop", look: PillLook(shows: .icon)))
                    }))
        #expect(
            StreamEvent(
                event: "forges",
                data: #"""
                    {"troubles": [{"host": "github.com", "kind": "github", "owners": ["example"], "trouble": "rejected"}]}
                    """#)
                == .forgeTroublesChanged([
                    ForgeTrouble(host: "github.com", kind: "github", owners: ["example"], trouble: "rejected")
                ]))
        #expect(
            StreamEvent(event: "moved", data: #"{"primary": {"name": "Laptop", "fingerprint": "\#(key)"}}"#)
                == .moved(to: NamedCollector(name: "Laptop", fingerprint: try #require(Fingerprint(text: key)))))
    }

    @Test func aStreamThatMakesNoSense() {
        // Of a newer collector, or not for a viewer.
        #expect(StreamEvent(event: "weather", data: "{}") == nil)
        #expect(StreamEvent(event: "settings", data: "{}") == nil)
        // Nothing that is there is replaced by what was not read.
        for event in ["session", "categories", "looks", "accounts", "forges", "notice", "handled"] {
            #expect(StreamEvent(event: event, data: #"{"id""#) == nil, "\(event)")
        }
        #expect(StreamEvent(event: "session", data: #"{"state": "idle"}"#) == nil)
        // The stream has ended all the same.
        #expect(StreamEvent(event: "moved", data: "") == .moved(to: nil))
    }

    @Test func aNotice() {
        let notice = changed(
            Notice(id: 5_000_000_000, kind: "pr_blocked", time: time("2026-12-18T10:30:00Z"), sessionId: "claude:s1")
        ) {
            $0.title = "Add a cart"
            $0.project = "example/shop"
            $0.machine = "laptop"
            $0.question = "Which one?"
            $0.reason = "question"
            $0.status = SessionStatus(.pullBlocked, .conflict, pull: "https://github.com/example/shop/pull/8")
            $0.waitEventId = "e1"
        }
        let data = """
            {"id": 5000000000, "kind": "pr_blocked", "time": "2026-12-18T10:30:00.000Z", "session": "claude:s1",
             "title": "Add a cart", "project": "example/shop", "machine": "laptop", "question": "Which one?",
             "reason": "question", "wait_event_id": "e1", "claim": true,
             "status": {"kind": "pr_blocked", "reason": "conflict", "pull": "https://github.com/example/shop/pull/8"}}
            """
        #expect(StreamEvent(event: "notice", data: data) == .noticed(notice))
    }

    @Test func aTimeline() throws {
        let history = SessionHistory(
            json: json(
                """
                {"entries": [
                   {"cursor": "9", "time": "2026-12-18T10:30:00.000Z", "kind": "state", "state": "needs_input",
                    "inferred": true, "from": "working", "session": "claude:s1", "title": "Add a cart"},
                   {"cursor": "8", "kind": "dreamt", "state": "dreaming", "from": "dreaming"},
                   {"cursor": "7", "kind": "summary", "summary": "Adding a cart", "summary_source": "manual"}],
                 "more": "7", "log_start": "2026-12-01T00:00:00.000Z", "start_is_cut": true,
                 "days": [{"day": "2026-12-18", "worked_seconds": 60, "idle_seconds": 5}, {"day": "yesterday"}]}
                """))
        try #require(history.page.entries.count == 3)
        let first = changed(Activity()) {
            $0.cursor = "9"
            $0.time = time("2026-12-18T10:30:00Z")
            $0.state = .needsInput
            $0.isInferred = true
            $0.from = .working
            $0.sessionId = "claude:s1"
            $0.title = "Add a cart"
        }
        #expect(history.page.entries[0] == first)
        #expect(history.page.entries[1] == changed(Activity()) { $0.cursor = "8" })
        #expect(history.page.entries[2].summarySource == .manual)
        #expect(history.page.more == "7" && history.page.logStart == time("2026-12-01T00:00:00Z"))
        #expect(history.isStartCut)
        #expect(history.days == [WorkDay(day: day("2026-12-18"), times: WorkTimes(worked: 60, idle: 5))])
        #expect(SessionHistory(json: [:]) == SessionHistory())
    }

    @Test func theLists() {
        let list = Session.list(from: json(#"{"sessions": [{"id": "a"}, {"title": "no ID"}, 5, {"id": "b"}]}"#))
        #expect(list.map(\.id) == ["a", "b"])
        #expect(Session.list(from: json(#"{"sessions": "none"}"#)).isEmpty)
        #expect(
            Account.list(
                from: json(
                    """
                    {"accounts": [{"id": "0a1b", "agent": "claude", "name": "work",
                      "places": [{"machine": "laptop", "place": "~/.claude-work"}]}]}
                    """))
                == [
                    Account(
                        id: "0a1b", agent: "claude", name: "work",
                        places: [Account.Place(machine: "laptop", place: "~/.claude-work")])
                ])
    }

    /// A number can be of any size, and must not end the app.
    @Test func numbersThatNoSessionHas() {
        let most = Int.max
        let session = Session(
            json: json(
                """
                {"id": "a", "state": "working", "started_at": "0000-01-01T00:00:00Z", "worked_seconds": \(most),
                 "tokens": {"context": \(most), "window": \(most)}, "tasks_since": "0000-01-01T00:00:00Z",
                 "tasks_at": "9999-12-31T00:00:00Z", "tasks": [{"text": "a", "status": "completed"}, {"text": "b"}]}
                """))
        _ = session.times(until: time("9999-12-31T00:00:00Z"), receivedAt: time("0000-01-01T00:00:00Z"))
        #expect(session.timeLeft(now: time("0000-01-01T00:00:00Z")) != nil)
        #expect(Texts.percent(most - 1, of: most) == "99%")
        #expect(Texts.percent(most, of: 1) == "100%")
        #expect(Texts.tokens(most) == "\(most / 1_000_000)M")
        let filter = SessionFilter(json: json(#"{"max_age_seconds": \#(most)}"#))
        #expect(filter.matches(session, now: time("2026-12-18T10:30:00Z")))
        #expect(FeedQuery(filter: filter).parameters == ["filter": #"{"max_age_seconds":\#(most)}"#])
        let hour = #"{"counted_seconds": \#(most)}"#
        _ = HoursDay(json: json(#"{"hours": [\#(hour), \#(hour)]}"#)).counted
    }

    @Test func answersThatRefuse() {
        let moved = Refusal(
            json: json(
                #"{"error": "moved", "message": "gone", "primary": {"name": "Laptop", "fingerprint": "\#(key)"}}"#))
        #expect(moved.code == "moved" && moved.primary?.name == "Laptop" && moved.version == nil)
        #expect(Refusal(json: json(#"{"error": "pairing_over", "reason": "expired"}"#)).reason == "expired")
        #expect(Refusal(json: json(#"{"error": "protocol_version", "version": 3}"#)).version == 3)
        // A name that could mislead, or a key that is none, names no collector.
        #expect(NamedCollector(json: json(#"{"name": "a\u202eb", "fingerprint": "\#(key)"}"#)) == nil)
        #expect(NamedCollector(json: json(#"{"name": "Laptop", "fingerprint": "\#(key.uppercased())"}"#)) == nil)
    }

    @Test func answersOfPairing() throws {
        let random = String(repeating: "02", count: 32)
        let started = try #require(
            PairingStarted(json: json(#"{"id": "p1", "name": "Home", "random": "\#(random)"}"#)))
        #expect(started.id == "p1" && started.collectorName == "Home")
        #expect(started.collectorRandom == Data(repeating: 2, count: 32))
        for malformed in [
            #"{"name": "Home", "random": "\#(random)"}"#, #"{"id": "p1", "name": "", "random": "\#(random)"}"#,
            #"{"id": "p1", "name": " Home", "random": "\#(random)"}"#, #"{"id": "p1", "name": "Home", "random": "02"}"#,
        ] {
            #expect(PairingStarted(json: json(malformed)) == nil, "\(malformed)")
        }

        #expect(isPairingAllowed(json(#"{"state": "allowed"}"#)))
        #expect(!isPairingAllowed(json(#"{"state": "waiting"}"#)))

        let viewer = "hrv_" + String(repeating: "a", count: 43)
        let ui = "hru_" + String(repeating: "a", count: 43)
        let collected = try #require(PairingCollected(json: json(#"{"viewer_token": "\#(viewer)"}"#)))
        #expect(collected == .viewer(token: viewer))
        #expect(
            PairingCollected(json: json(#"{"ui_token": "\#(ui)", "reporter_token": "x"}"#)) == .tooOld(uiToken: ui))
        #expect(PairingCollected(json: json(#"{"viewer_token": "\#(ui)"}"#)) == nil)
        var dumped = "\(collected) \(String(reflecting: [collected]))"
        dump([collected], to: &dumped)
        #expect(!dumped.contains(viewer))
    }

    @Test(arguments: [
        ("Ana's laptop (work)", "Ana's laptop (work)"), ("máquina ラップトップ 🐦", "máquina ラップトップ 🐦"),
        ("  a \t b\n", "a b"), ("a\u{a0}b", "a b"), ("a\u{7}b\u{1b}[31m", "ab[31m"), ("a\u{202e}b\u{2066}c", "abc"),
        ("a \u{200b} b", "a b"), ("\u{200b} \u{1}", "unnamed"),
        (String(repeating: "x", count: 100), String(repeating: "x", count: 64)),
        (String(repeating: "x", count: 63) + "🐦", String(repeating: "x", count: 63)),
    ])
    func namesThatCanBeShown(_ text: String, _ name: String) {
        #expect(shownName(text) == name)
        #expect(isShownName(name))
        #expect(isShownName(text) == (text == name))
        #expect(!isShownName(""))
    }

    @Test func linksThatPretend() {
        for link in [
            #"https://evil.example\@claude.ai/"#, "https://claude.ai:99999/", "https://claude.ai/%zz",
            "https://claude.ai/a\nb", "https://cläude.ai/", "https://claude.ai/%2", "https://[::1", "https://[]/",
        ] {
            #expect(!mayOpen(.web, link), "\(link)")
        }
        #expect(mayOpen(.web, "https://claude.ai/caf%C3%A9?q=\u{e9}"))
        #expect(mayOpen(.tag, "http://[::1]:8080/team/app/-/tags/v2"))
    }

    @Test func addressesThatAreWrittenOut() {
        #expect(LiteralAddress("192.168.1.20")?.bytes == [192, 168, 1, 20])
        #expect(LiteralAddress("fd00::1")?.bytes == [0xfd] + Array(repeating: 0, count: 14) + [1])
        for name in [
            "home.local", "192.168.1", "192.168.1.256", "192.168.01.2", "1.2.3.4 ", "fe80::1%en0", "::ffff:1.2.3.4", "",
        ] {
            #expect(LiteralAddress(name) == nil, "\(name)")
        }
    }
}
