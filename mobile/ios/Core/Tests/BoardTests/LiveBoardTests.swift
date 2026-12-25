import Foundation
import Meaning
import TestSupport
import Testing
import os

@testable import Board

@MainActor
@Suite(.timeLimit(.minutes(2))) struct LiveBoardTests {
    private let folder = TestFolder()
    private let list: CollectorList
    private let copies: LastCopies
    private let collector: FakeCollector
    private let archive = SessionChange.archive(true)

    init() async throws {
        list = CollectorList(file: folder.url.appending(path: "collectors.json"), tokens: MemoryTokens())
        list.load()
        copies = LastCopies(folder: folder.url.appending(path: "copies")) { [list] in list.state[$0] != nil }
        collector = try await FakeCollector()
    }

    private func board(
        wait: Duration = .milliseconds(20), silence: Duration = .seconds(40), followAgain: Duration = .seconds(15)
    ) -> LiveBoard {
        LiveBoard(
            collectors: list, copies: copies,
            timing: LiveBoard.Timing(
                firstWait: wait, lastWait: wait, goodbye: .seconds(20), followAgain: followAgain, silence: silence))
    }

    private func pair(_ with: FakeCollector? = nil, addresses: [Address]? = nil) throws {
        let one = with ?? collector
        try list.add(
            NewlyPaired(
                fingerprint: one.fingerprint, name: one.name, addresses: addresses ?? [one.address],
                token: Token(one.viewerToken)))
    }

    private func session(_ id: Int, _ title: String, _ more: String = "") -> String {
        #"{"id": "claude:\#(id)", "agent": "claude", "title": "\#(title)", "state": "working"\#(more)}"#
    }

    private func list(_ sessions: String...) -> String { #"{"sessions": [\#(sessions.joined(separator: ", "))]}"# }

    @discardableResult
    private func connected(_ board: LiveBoard, _ to: FakeCollector? = nil) async throws -> FakeStream {
        let one = to ?? collector
        let stream = try await one.nextStream()
        stream.event("reset")
        try await waitUntil("it is connected") {
            board.state.isLive && board.state.collector?.fingerprint == one.fingerprint
        }
        return stream
    }

    private func shows(_ board: LiveBoard, _ titles: String...) async throws {
        try await waitUntil("it shows \(titles)") { board.state.data.sessions.map(\.title) == titles }
    }

    private func fails(_ board: LiveBoard, _ trouble: Trouble) async throws {
        try await waitUntil("it says \(trouble)") {
            if case .trying(_, trouble) = board.state.link { true } else { false }
        }
    }

    /// So that nothing of a test goes on after it.
    private func end(_ boards: LiveBoard...) async {
        for board in boards {
            board.setLookedAt(false)
            await board.settle()
        }
        await collector.close()
    }

    @Test func loadsEverythingAtResetAndFollows() async throws {
        try pair()
        collector.sessions = list(session(1, "One"), session(2, "Two"))
        let board = board()
        await board.settle()
        #expect(board.state.link == .closed)
        #expect(collector.asked.isEmpty)  // nobody looks yet
        board.setLookedAt(true)
        let stream = try await connected(board)
        try await shows(board, "One", "Two")
        #expect(board.state.collector?.name == "Home")
        #expect(board.state.data.categories.categories.map(\.name) == ["Client work"])
        #expect(board.state.data.accounts.map(\.name) == ["work"])
        #expect(board.state.data.forgeTroubles.map(\.host) == ["github.com"])
        try await waitUntil("it says that it follows") { collector.following == [true] }

        stream.event("session", session(2, "Two again"))
        try await shows(board, "One", "Two again")
        stream.event("session", session(3, "Three"))
        try await shows(board, "One", "Two again", "Three")
        stream.event("session", session(1, "One", #","archived": true"#))
        try await shows(board, "Two again", "Three")
        stream.event("categories", #"{"categories": [], "projects": {}}"#)
        stream.event("forges", #"{"troubles": []}"#)
        try await waitUntil("both are empty") {
            board.state.data.categories.categories.isEmpty && board.state.data.forgeTroubles.isEmpty
        }
        // What is for others, or only for a newer version, changes nothing.
        stream.event("settings")
        stream.event("later", "[1")
        stream.event("session", "hello")
        stream.event("forge_access")

        collector.sessions = list(session(9, "All new"))
        stream.event("reset")
        try await shows(board, "All new")
        #expect(!collector.asked.contains { $0.contains("forges/access") })
        await end(board)
    }

    /// They are many, so only while something shows them, and never on disk.
    @Test func loadsTheArchivedOnesOnlyWhileTheyAreNeeded() async throws {
        try pair()
        collector.sessions = list(session(1, "One"), session(2, "Two", #","archived": true"#))
        let board = board()
        board.setLookedAt(true)
        let stream = try await connected(board)
        try await shows(board, "One")
        #expect(board.state.data.archived == nil)
        #expect(collector.queries["/sessions"] == [[:]])

        let showing = Task { await board.keepArchived() }
        try await waitUntil("the archived ones are there") { board.state.data.archived?.map(\.title) == ["Two"] }
        #expect(board.state.data.sessions.map(\.title) == ["One"], "they are apart")
        #expect(collector.queries["/sessions"] == [[:], ["archived": "1"]])
        stream.event("session", session(1, "One", #","archived": true"#))
        try await waitUntil("both are archived") {
            board.state.data.sessions.isEmpty && board.state.data.archived?.count == 2
        }
        stream.event("session", session(2, "Two"))
        try await shows(board, "Two")

        // The next connection still wants them, and then nobody does.
        board.setLookedAt(false)
        await board.settle()
        #expect(await copies.read(collector.fingerprint)?.data.sessions.map(\.title) == ["Two"])
        board.setLookedAt(true)
        let next = try await connected(board)
        #expect(collector.queries["/sessions"]?.last == ["archived": "1"])
        showing.cancel()
        await showing.value
        next.event("reset")
        try await waitUntil("they are gone") { board.state.data.archived == nil }
        #expect(collector.queries["/sessions"]?.last == [:])
        await end(board)
    }

    @Test func asksForOneSessionAndItsTimeline() async throws {
        try pair()
        let board = board()
        #expect(await board.session("claude:1") == .noAnswer)
        #expect(await board.history(of: "claude:1", before: "") == nil)
        board.setLookedAt(true)
        let stream = try await connected(board)
        guard case .here(let found) = await board.session("claude:1") else {
            Issue.record("it was not found")
            return
        }
        #expect(found.title == "One, asked for")
        #expect(await board.session("claude:9") == .unknown)
        #expect(await board.history(of: "claude:1", before: "9")?.page.more == "7")
        #expect(collector.queries["/sessions/claude:1/history"] == [["before": "9"]])
        #expect(await board.history(of: "claude:9", before: "") == nil)

        var filter = SessionFilter()
        filter.state = SessionFilter.Field(include: ["needs_input"])
        filter.maxAge = .seconds(300)
        collector.activity = #"{"entries": [{"cursor": "7", "kind": "notice"}], "more": "7"}"#
        let query = FeedQuery(filter: filter, onlyNotices: true)
        #expect(await board.feed(of: collector.fingerprint, query, before: "9", limit: 200)?.more == "7")
        #expect(
            // As the desktop's panel sends it.
            collector.queries["/activity"] == [
                [
                    "limit": "200", "before": "9", "kind": "notice",
                    "filter": #"{"max_age_seconds":300,"state":{"include":["needs_input"]}}"#,
                ]
            ])
        #expect(await board.feed(of: collector.fingerprint, FeedQuery(), before: "", limit: 9)?.entries.count == 1)
        #expect(collector.queries["/activity"]?.last == ["limit": "9"])
        #expect(await board.feed(of: fingerprint("9"), FeedQuery(), before: "", limit: 9) == nil, "another one's")

        var news = board.activity().makeAsyncIterator()
        stream.event("activity")
        #expect(await news.next() != nil)
        await end(board)
    }

    @Test func givesTheHoursOfADay() async throws {
        try pair()
        let board = board()
        var filter = SessionFilter()
        // Its name has what an address could take for its own.
        filter.category = SessionFilter.Field(include: ["R&D + 50% = ü #1"])
        let request = HoursRequest(day: day("2026-12-18"), filter: filter)
        #expect(await board.hours(request) == .noAnswer)
        board.setLookedAt(true)
        try await connected(board)
        guard case .here(let answer) = await board.hours(request) else {
            Issue.record("there are no hours")
            return
        }
        #expect(answer.today == day("2026-12-18"))
        #expect(collector.queries["/hours"] == [request.query])
        #expect(request.query["filter"]?.contains("R&D + 50% = ü #1") == true)
        collector.hours = refusal(400, "malformed")
        #expect(await board.hours(request) == .refused)
        #expect(board.state.isLive)
        await end(board)
    }

    @Test func asksForAChangeOnceAndShowsItWhenTheStreamSaysSo() async throws {
        try pair()
        collector.sessions = list(session(1, "One"), session(2, "Two"))
        let board = board()
        #expect(await board.change("claude:1", of: collector.fingerprint, archive) == .noAnswer)
        #expect(collector.changes.isEmpty)
        board.setLookedAt(true)
        let stream = try await connected(board)
        #expect(await board.change("claude:1", of: collector.fingerprint, archive) == .done)
        #expect(board.state.data.sessions.count == 2)
        stream.event("session", session(1, "One", #","archived": true"#))
        try await shows(board, "Two")
        let others: [SessionChange] = [
            .archive(false), .setCategory(3), .setCategory(0), .setCategory(nil), .setAside("e1"), .setAside(nil),
            .setLevel("asleep"), .setLevel("asleep", note: "The vendor"), .setLevel("asleep", note: ""),
            .setSwitch("starred", true), .setSwitch("starred", false),
        ]
        for change in others {
            #expect(await board.change("claude:1", of: collector.fingerprint, change) == .done)
        }
        #expect(
            collector.changes == [
                #"archived {"archived":true}"#, #"archived {"archived":false}"#, #"category {"category":3}"#,
                #"category {"category":0}"#, #"category {"category":null}"#,
                #"aside {"wait":"e1"}"#, #"aside {"wait":null}"#,
                // Without a note, the session keeps the one that it has.
                #"attention {"level":"asleep"}"#, #"attention {"level":"asleep","note":"The vendor"}"#,
                #"attention {"level":"asleep","note":""}"#,
                #"switches {"starred":true}"#, #"switches {"starred":false}"#,
            ])
        await end(board)
    }

    @Test func aChangeThatFailsIsNotTriedAgain() async throws {
        try pair()
        let board = board()
        board.setLookedAt(true)
        try await connected(board)
        #expect(await board.change("claude:9", of: collector.fingerprint, archive) == .unknown)
        collector.changed = refusal(500, "store")
        #expect(await board.change("claude:1", of: collector.fingerprint, archive) == .refused)
        collector.changed = refusal(409, "conflict")
        #expect(await board.change("claude:1", of: collector.fingerprint, .setAside("e1")) == .outdated)
        // It takes the request, and then the connection breaks.
        collector.changed = .broken
        #expect(await board.change("claude:1", of: collector.fingerprint, archive) == .noAnswer)
        // The same ID can be another session on another collector.
        #expect(await board.change("claude:1", of: fingerprint("9"), archive) == .noAnswer)
        #expect(collector.changes.count == 3)
        await end(board)
    }

    @Test func theLooksOfPillsAreLoadedFollowedAndChanged() async throws {
        try pair()
        let board = board()
        let chosen = ChosenLook(
            field: "machine", value: "desk", look: PillLook(icon: "lucide:monitor", shows: .text, text: "D"))
        #expect(await board.setLook(chosen, of: collector.fingerprint) == .noAnswer)
        board.setLookedAt(true)
        let stream = try await connected(board)
        #expect(
            board.state.data.looks?.look(of: "machine", "laptop") == PillLook(icon: "lucide:laptop", shows: .icon))
        var looks = PillLooks()
        looks.choose(chosen)
        stream.event("looks", looks.json.jsonText)
        try await waitUntil("the look is another") { board.state.data.looks == looks }

        #expect(await board.setLook(chosen, of: collector.fingerprint) == .done)
        #expect(collector.changes == ["looks \(chosen.json.jsonText)"])
        let answers: [(Reply, LookAnswer)] = [
            (refusal(409, "read_only"), .readOnly), (refusal(403, "forbidden"), .tooOld),
            (refusal(400, "malformed"), .refused),
        ]
        for (answer, expected) in answers {
            collector.changed = answer
            #expect(await board.setLook(chosen, of: collector.fingerprint) == expected)
        }
        #expect(await board.setLook(chosen, of: fingerprint("9")) == .noAnswer)
        #expect(collector.changes.count == 4)
        await end(board)
    }

    @Test func theLevelsAndSwitchesAreLoadedAndASessionComesWithItsOwn() async throws {
        try pair()
        collector.sessions = list(session(1, "One"))
        let board = board()
        board.setLookedAt(true)
        let stream = try await connected(board)
        #expect(board.state.data.attention == AttentionChoices(json: json(FakeCollector.levels)))
        #expect(MenuOffer(board.state).attention.levels.map(\.name) == ["Usual", "Asleep"])
        stream.event(
            "session",
            session(1, "One", #","attention": {"level": "asleep", "note": "The vendor"}, "switches": ["starred"]"#))
        try await waitUntil("it has its level") { board.state.data.sessions.first?.level == "asleep" }
        #expect(board.state.data.sessions.first?.switches == ["starred"])

        // A failure says nothing of them, and an update of the collector can bring others.
        collector.attention = refusal(500, "store")
        collector.sessions = list(session(2, "Two"))
        stream.event("reset")
        try await shows(board, "Two")
        #expect(board.state.data.attention.levels.count == 2)
        collector.attention = .text(200, #"{"levels": [{"id": "new", "name": "New"}], "switches": []}"#)
        collector.sessions = list(session(3, "Three"))
        stream.event("reset")
        try await shows(board, "Three")
        #expect(board.state.data.attention.levels.map(\.name) == ["New"])
        await end(board)
    }

    @Test func aCollectorWithoutLevelsIsFollowedToo() async throws {
        try pair()
        collector.attention = refusal(404, "not_found")
        collector.sessions = list(session(1, "One"))
        // What a newer one, or this one before, has left in the copy.
        let known = BoardData(attention: AttentionChoices(json: json(FakeCollector.levels)))
        await copies.write(LastCopy(at: time("2026-12-01T12:00:00Z"), data: known), of: collector.fingerprint)
        let board = board()
        board.setLookedAt(true)
        try await connected(board)
        try await shows(board, "One")
        #expect(board.state.data.attention.isEmpty)
        await end(board)
    }

    @Test func aCollectorWithoutLooksIsFollowedToo() async throws {
        try pair()
        collector.looks = nil
        let board = board()
        board.setLookedAt(true)
        try await connected(board)
        #expect(board.state.data.looks == nil)
        await end(board)
    }

    /// A change that comes while the list is on its way counts after it.
    @Test func aChangeDuringTheLoadIsKept() async throws {
        try pair()
        collector.sessions = list(session(1, "Old"))
        let board = board()
        let mayAnswer = Signal()
        collector.beforeSessions = { await mayAnswer.wait() }
        let news = board.notices()
        board.setLookedAt(true)
        let stream = try await collector.nextStream()
        stream.event("reset")
        try await waitUntil("the list is asked for") { collector.asked.contains("GET /sessions") }
        stream.event("session", session(1, "New"))
        // What comes after it has arrived, so it has too.
        stream.event("notice", #"{"id": 1, "kind": "ready"}"#, id: "1")
        stream.event("handled", #"{"notices": [1]}"#)
        var told: [CollectorNews] = []
        for await one in news {
            told.append(one)
            if told.count == 2 { break }
        }
        #expect(
            told == [
                .notice(
                    CollectorNotice(
                        collector: collector.fingerprint, notice: Notice(id: 1, kind: "ready", sessionId: ""))),
                .handled([1], of: collector.fingerprint),
            ])
        #expect(!board.state.isLive)
        mayAnswer.set()
        try await shows(board, "New")
        #expect(board.state.isLive)
        await end(board)
    }

    @Test func aNewAccountIsAskedFor() async throws {
        try pair()
        let board = board()
        board.setLookedAt(true)
        let stream = try await connected(board)
        func asked() -> Int { collector.asked.count { $0 == "GET /accounts" } }
        stream.event("session", session(1, "One", #","account_id": "a1""#))
        try await shows(board, "One")
        #expect(asked() == 1)
        stream.event("session", session(2, "Two", #","account_id": "b2""#))
        try await waitUntil("the accounts are asked for") { asked() == 2 }
        await end(board)
    }

    @Test func aPauseClosesTheStreamAndAsksNobodyUntilItEnds() async throws {
        try pair()
        collector.sessions = list(session(1, "One"))
        let board = board()
        let since = Instant(milliseconds: 1_796_126_400_000)
        board.setLookedAt(true)
        try await connected(board)
        try await waitUntil("it follows") { collector.following.count == 1 }
        board.setPaused(since: since)
        await board.settle()
        #expect(board.state.link == .paused(since: since))
        #expect(board.state.data.sessions.map(\.title) == ["One"] && board.state.dataAt != nil)
        #expect(collector.following == [true, false])

        // Neither another network nor a look at the app ends it.
        let before = collector.asked.count
        board.networkChanged()
        board.tryNow()
        board.setLookedAt(false)
        board.setLookedAt(true)
        await board.settle()
        #expect(board.state.link == .paused(since: since))
        for change in [.setAside("e1"), .setLevel("asleep"), .setSwitch("starred", true)] as [SessionChange] {
            #expect(await board.change("claude:1", of: collector.fingerprint, change) == .noAnswer)
        }
        #expect(!MenuOffer(board.state).canChange(underWay: nil))
        #expect(collector.asked.count == before)

        board.setPaused(since: nil)
        try await connected(board)
        try await shows(board, "One")
        await end(board)
    }

    @Test func leavingSaysSoClosesTheStreamAndKeepsACopy() async throws {
        try pair()
        collector.sessions = list(session(1, "One"))
        let board = board()
        board.setLookedAt(true)
        try await connected(board)
        try await waitUntil("it follows") { collector.following.count == 1 }
        board.setLookedAt(false)
        await board.settle()
        #expect(board.state.link == .closed)
        #expect(board.state.data.sessions.map(\.title) == ["One"])  // still there for the eye
        let at = try #require(board.state.dataAt)
        #expect(collector.following == [true, false])
        #expect(await copies.read(collector.fingerprint)?.at == at)
        try await waitUntil("the connections are closed: \(collector.server.seen)") {
            collector.server.seen.ended == collector.server.seen.opened
        }

        // The next start of the app has it before the collector answers.
        collector.refuses = refusal(503, "stopping")
        let next = self.board()
        next.setLookedAt(true)
        try await fails(next, .noAnswer)
        #expect(next.state.data.sessions.map(\.title) == ["One"])
        #expect(next.state.dataAt == at)

        // Coming back opens a new stream.
        collector.refuses = nil
        board.setLookedAt(true)
        next.setLookedAt(false)
        await next.settle()
        try await connected(board)
        await end(board)
    }

    @Test func saysAgainThatItFollowsUntilThereIsAnAnswer() async throws {
        try pair()
        collector.followingAnswers = [.broken, refusal(503, "stopping")]
        let board = board(followAgain: .milliseconds(20))
        board.setLookedAt(true)
        try await connected(board)
        try await waitUntil("it is told a third time") { collector.following.count == 3 }
        #expect(await staysFalse { collector.following.count > 3 })
        await end(board)
        #expect(collector.following == [true, true, true, false])
    }

    @Test(arguments: [400, 403, 404, 409])
    func aRefusalToBeFollowedIsNotAskedAgain(_ status: Int) async throws {
        try pair()
        collector.followingAnswers = [refusal(status, "no")]
        let board = board(followAgain: .milliseconds(20))
        board.setLookedAt(true)
        try await connected(board)
        try await waitUntil("it follows") { collector.following == [true] }
        #expect(await staysFalse { collector.following.count > 1 })
        await end(board)
    }

    @Test func saysItNoMoreOnceTheStreamOrTheLookIsOver() async throws {
        try pair()
        collector.followingAnswers = Array(repeating: refusal(503, "stopping"), count: 100)
        let board = board(followAgain: .milliseconds(500))
        board.setLookedAt(true)
        let first = try await connected(board)
        try await waitUntil("it follows") { !collector.following.isEmpty }
        first.end()
        let second = try await collector.nextStream()
        let before = collector.following.count
        #expect(await staysFalse(for: .milliseconds(800)) { collector.following.count > before })

        second.event("reset")
        try await waitUntil("it is connected again") { board.state.isLive }
        try await waitUntil("it follows again") { collector.following.count > before }
        board.setLookedAt(false)
        await board.settle()
        #expect(collector.following.last == false)
        let after = collector.following.count
        #expect(await staysFalse(for: .milliseconds(800)) { collector.following.count > after })
        await end(board)
    }

    @Test func connectsAgainByItselfAndAsksForMissedNotices() async throws {
        try pair()
        let board = board()
        board.setLookedAt(true)
        let stream = try await connected(board)
        stream.event("notice", #"{"id": 7, "kind": "needs_input"}"#, id: "7")
        stream.event("session", session(1, "One"))
        try await shows(board, "One")
        collector.sessions = list(session(2, "Two"))
        stream.end()
        try await waitUntil("the connection is lost") { !board.state.isLive }
        try await connected(board)
        try await shows(board, "Two")
        #expect(collector.lastEventIds == [nil, "7"])
        await end(board)
    }

    /// Also of a notification that came while the app was closed, and until it was handled, here or elsewhere.
    @Test func knowsWhichSessionsSentANotification() async throws {
        try pair()
        func notice(_ id: Int, _ session: Int, _ kind: String = "turn_finished") -> String {
            #"{"id": \#(id), "kind": "\#(kind)", "session": "claude:\#(session)", "time": "\#(Date.now.ISO8601Format())"}"#
        }
        collector.sessions = list(session(1, "One"), session(2, "Two"), session(3, "Three"))
        // The third one works again, so nobody has to answer it.
        collector.notices = #"{"notices": [\#(notice(1, 1)), \#(notice(2, 3, "needs_input"))], "newest": 2}"#
        let board = board()
        func marked(_ ids: Int...) async throws {
            try await waitUntil("\(ids) have a mark") {
                board.state.isLive
                    && (1...3).filter { board.state.notices.of("claude:\($0)", now: .now) != nil } == ids
            }
        }
        board.setLookedAt(true)
        let stream = try await connected(board)
        try await marked(1)
        stream.event("notice", notice(3, 2, "needs_input"), id: "3")
        try await marked(1, 2)
        stream.event("session", session(2, "Two"))
        try await marked(1)
        stream.event("notice", notice(4, 2), id: "4")
        try await marked(1, 2)
        stream.event("handled", #"{"notices": [1]}"#)
        try await marked(2)
        // Nobody listened when that was handled.
        collector.notices = #"{"notices": [\#(notice(5, 3))], "newest": 5}"#
        stream.end()
        try await waitUntil("the connection is lost") { !board.state.isLive }
        let next = try await connected(board)
        try await marked(3)
        // An older collector: what is known stays.
        collector.notices = nil
        next.end()
        try await waitUntil("the connection is lost again") { !board.state.isLive }
        try await connected(board)
        try await marked(3)
        await end(board)
    }

    @Test func thePausesGrowUntilOneAnswers() async throws {
        try pair()
        collector.refuses = refusal(503, "stopping")
        let board = LiveBoard(
            collectors: list, copies: copies,
            timing: LiveBoard.Timing(firstWait: .milliseconds(50), lastWait: .milliseconds(200)))
        let began = ContinuousClock.now
        board.setLookedAt(true)
        try await waitUntil("five tries") { collector.asked.count { $0 == "GET /stream" } >= 5 }
        // 50, 100, 200 and 200 ms.
        #expect(ContinuousClock.now - began >= .milliseconds(550))
        collector.refuses = nil
        try await connected(board)
        await end(board)
    }

    /// A board that stands on a desk is drawn again with each change, also overnight with the collector off.
    @Test func aTryThatFailsLikeTheOneBeforeChangesNothing() async throws {
        try pair()
        collector.refuses = refusal(503, "stopping")
        let board = board()
        board.setLookedAt(true)
        try await fails(board, .noAnswer)
        let changed = OSAllocatedUnfairLock(initialState: false)
        withObservationTracking {
            _ = board.state
        } onChange: {
            changed.withLock { $0 = true }
        }
        let before = collector.asked.count
        try await waitUntil("three more tries") { collector.asked.count >= before + 3 }
        #expect(!changed.withLock { $0 })
        await end(board)
    }

    @Test func aSilentConnectionIsGivenUp() async throws {
        try pair()
        let board = board(silence: .seconds(1))
        board.setLookedAt(true)
        // Its first stream stays open, and says nothing.
        try await waitUntil("it asks again") { collector.lastEventIds.count >= 2 }
        await end(board)
    }

    /// Neither a wait nor an old connection holds it up.
    @Test func aChangeOfTheNetworkConnectsAtOnce() async throws {
        try pair()
        let board = board(wait: .seconds(3600))
        board.setLookedAt(true)
        try await connected(board)
        // Several within a moment, as when the device goes over to another network.
        for _ in 0..<3 { board.networkChanged() }
        let stream = try await connected(board)  // with the old stream still open
        collector.refuses = refusal(503, "stopping")
        stream.end()
        try await fails(board, .noAnswer)
        collector.refuses = nil
        board.networkChanged()
        try await connected(board).end()
        try await fails(board, .noAnswer)
        board.tryNow()
        try await connected(board)
        await end(board)
    }

    @Test func aRemovedDeviceNeverAsksAgain() async throws {
        try pair()
        let board = board()
        board.setLookedAt(true)
        try await connected(board).event("removed")
        try await waitUntil("it is removed") { board.state.link == .removed }
        #expect(list.state.shown?.ended == .removed)
        let before = collector.asked.count
        board.networkChanged()
        board.tryNow()
        board.setLookedAt(false)
        board.setLookedAt(true)
        await board.settle()
        #expect(board.state.link == .removed)
        #expect(collector.asked.count == before)
        await end(board)
    }

    @Test func aRefusedTokenEndsItToo() async throws {
        try pair()
        collector.refuses = refusal(401, "removed")
        let board = board()
        board.setLookedAt(true)
        try await waitUntil("it is removed") { board.state.link == .removed }
        await end(board)
    }

    @Test func aCollectorThatSteppedDownNamesTheNewOne() async throws {
        let next = NamedCollector(name: "Laptop", fingerprint: fingerprint("9"))
        let primary = #""primary": {"name": "Laptop", "fingerprint": "\#(next.fingerprint.text)"}"#
        try pair()
        let board = board()
        board.setLookedAt(true)
        try await connected(board).event("moved", "{\(primary)}")
        try await waitUntil("it has moved") { board.state.link == .moved(to: next) }
        try list.remove(collector.fingerprint)
        try await waitUntil("there is none") { board.state == BoardState(isLoaded: true) }

        collector.refuses = refusal(401, "moved", ", \(primary)")
        try pair()
        try await waitUntil("it has moved") { board.state.link == .moved(to: next) }
        await end(board)
    }

    @Test func aSecondaryThatTakesNobodyIsTriedAgain() async throws {
        try pair()
        collector.refuses = refusal(503, "others_off")
        let board = board()
        board.setLookedAt(true)
        try await fails(board, .othersOff)
        collector.refuses = nil
        try await connected(board)
        #expect(list.state.shown?.ended == nil)
        await end(board)
    }

    @Test func aRefusalWaitsLong() async throws {
        try pair()
        collector.refuses = refusal(426, "protocol_version", #", "version": 2"#)
        let board = LiveBoard(
            collectors: list, copies: copies,
            timing: LiveBoard.Timing(firstWait: .milliseconds(1), lastWait: .seconds(3600)))
        board.setLookedAt(true)
        try await fails(board, .otherVersion)
        #expect(await staysFalse { collector.asked.count > 1 })
        await end(board)
    }

    @Test func anotherKeyGetsNoToken() async throws {
        let other = try await FakeCollector(.other)
        try pair(addresses: [other.address])
        let board = board()
        board.setLookedAt(true)
        try await fails(board, .wrongKey)
        #expect(other.server.seen.bytes == 0)
        await end(board)
        await other.close()
    }

    @Test func findsItAtAnyOfItsAddresses() async throws {
        let other = try await FakeCollector(.other)
        try pair(addresses: [other.address, Address(host: "127.0.0.1", port: 1), collector.address])
        let board = board()
        board.setLookedAt(true)
        try await connected(board)
        #expect(other.server.seen.bytes == 0)
        await end(board)
        await other.close()
    }

    @Test func showsTheOneThatIsChosen() async throws {
        let other = try await FakeCollector(.other)
        other.name = "Laptop"
        try pair()
        try pair(other)
        collector.sessions = list(session(1, "At home"))
        let board = board()
        board.setLookedAt(true)
        try await connected(board)
        #expect(board.state.collector?.isOneOfSeveral == true)
        try await waitUntil("the first one is followed") { collector.following == [true] }
        list.show(other.fingerprint)
        try await connected(board, other)
        #expect(board.state.data.sessions.isEmpty)
        #expect(collector.following == [true, false])

        try list.remove(other.fingerprint)
        try await shows(board, "At home")  // its copy, at once
        #expect(board.state.collector?.isOneOfSeveral == false)
        try list.remove(collector.fingerprint)
        try await waitUntil("there is none") { board.state == BoardState(isLoaded: true) }
        try await waitUntil("no copy is left") {
            (try? FileManager.default.contentsOfDirectory(atPath: folder.url.appending(path: "copies").path)) == []
        }
        await end(board)
        await other.close()
    }

    @Test func aTokenThatCannotBeReadHasToBePairedAgain() async throws {
        let tokens = MemoryTokens()
        tokens.isLocked = true
        let locked = CollectorList(file: folder.url.appending(path: "locked.json"), tokens: tokens)
        locked.load()
        try locked.add(newlyPaired("1", "Home"))
        let again = CollectorList(file: folder.url.appending(path: "locked.json"), tokens: tokens)
        again.load()
        let board = LiveBoard(collectors: again, copies: copies)
        await board.settle()
        #expect(board.state.link == .tokenLost)
        tokens.isLocked = false
        again.readWhatIsMissing()
        await board.settle()
        #expect(board.state.link == .closed)
        await end(board)
    }

    @Test func theNetworkIsNewsOnlyWhenItIsAnotherOne() {
        typealias Look = PathNews.Look
        var news = PathNews()
        let looks = [
            Look(isUsable: true, way: ["en0"]),  // the one there is
            Look(isUsable: true, way: ["en0"]),
            Look(isUsable: true, way: ["pdp_ip0"]),
            Look(isUsable: false, way: []),  // nothing to connect with
            Look(isUsable: true, way: ["pdp_ip0"]),
        ]
        var isNews: [Bool] = []
        for look in looks { isNews.append(news.isNews(look)) }
        #expect(isNews == [false, false, true, false, true])
    }

    @Test func theSampleIsABoard() async {
        let sample = SampleBoard()
        #expect(sample.state.isLive)
        #expect(sample.state.data.sessions.count == 3)
        #expect(await sample.session("claude:1") == sample.state.data.session("claude:1").map(FoundSession.here))
        #expect(await sample.session("claude:9") == .unknown)
        #expect(await sample.change("claude:1", of: SampleBoard.home.fingerprint, archive) == .done)
        #expect(await sample.change("claude:1", of: fingerprint("9"), archive) == .noAnswer)
        #expect(SampleBoard.someHours.hours.count == 3)
        sample.state = SampleBoard.with(.removed)
        #expect(await sample.change("claude:1", of: SampleBoard.home.fingerprint, archive) == .noAnswer)
        var notices = sample.notices().makeAsyncIterator()
        sample.tell(CollectorNotice(collector: SampleBoard.home.fingerprint, notice: Notice(json: [:])))
        #expect(await notices.next() != nil)
    }
}
