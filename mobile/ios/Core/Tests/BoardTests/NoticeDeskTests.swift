import Foundation
import Meaning
import TestSupport
import Testing

@testable import Board

@MainActor
@Suite(.timeLimit(.minutes(2))) struct NoticeDeskTests {
    /// Remembers what the desk asked of it, and shows it as the system does.
    private final class FakeSystem: NoticeSystem {
        var notices: [String: CollectorNotice] = [:]
        /// What came, as "claude:1 needs_input".
        var told: [String] = []
        /// How often it was asked what shows.
        var looks = 0

        func show(_ notice: CollectorNotice) async {
            notices[ShownNotice(notice).id] = notice
            told.append("\(notice.notice.sessionId) \(notice.notice.kind)")
        }

        func shown() async -> [ShownNotice] {
            looks += 1
            return notices.values.map(ShownNotice.init)
        }

        func takeBack(_ ids: [String]) { for id in ids { notices[id] = nil } }

        var shows: Set<String> { Set(notices.values.map { "\($0.notice.sessionId) \($0.notice.kind)" }) }
    }

    private let folder = TestFolder()
    private let board = SampleBoard()
    private let system = FakeSystem()
    private let list: CollectorList
    private let home = SampleBoard.home.fingerprint
    private let laptop = fingerprint("2")
    private var file: URL { folder.url.appending(path: "notices.json") }

    init() throws {
        list = CollectorList(file: folder.url.appending(path: "collectors.json"), tokens: MemoryTokens())
        list.load()
        try list.add(
            NewlyPaired(
                fingerprint: home, name: "Home", addresses: [Address(host: "192.0.2.1", port: usualPort)],
                token: Token("hrv_" + String(repeating: "1", count: 43))))
        try list.add(newlyPaired("2", "Laptop"))
    }

    private func memory() -> NoticeMemory {
        let memory = NoticeMemory(file: file)
        memory.load()
        return memory
    }

    @discardableResult
    private func follow() -> NoticeDesk {
        let desk = NoticeDesk(
            board: board, collectors: list, memory: memory(), system: system, rest: .milliseconds(5))
        desk.follow()
        desk.follow()  // changes nothing
        return desk
    }

    /// Of a session of the sample board: claude:1 waits for an answer.
    private func tell(
        _ id: Int, _ session: String = "claude:1", _ kind: String = "needs_input", wait: String? = nil,
        time at: String = "2026-12-01T12:00:00Z", of collector: Fingerprint? = nil
    ) {
        let notice = changed(Notice(id: id, kind: kind, time: time(at), sessionId: session)) {
            $0.waitEventId = wait ?? "wait \(id)"
        }
        board.tell(CollectorNotice(collector: collector ?? home, notice: notice))
    }

    private func change(_ session: String, _ how: (inout Session) -> Void) {
        board.state.data.sessions = board.state.data.sessions.map { $0.id == session ? changed($0, how) : $0 }
    }

    private func told(_ what: String...) async throws {
        try await waitUntil("it told of \(what), not \(system.told)") { system.told == what }
    }

    private func shows(_ what: String...) async throws {
        try await waitUntil("it shows \(what)") { system.shows == Set(what) }
    }

    /// Everything that was said until now has been looked at: the second look began after it.
    private func settle() async throws {
        for _ in 1...2 {
            let before = system.looks
            change("codex:3") { $0.title += "." }
            try await waitUntil("it looks again") { system.looks > before }
        }
    }

    @Test func eachWaitShowsOnceWhoeverBringsIt() async throws {
        let desk = follow()
        tell(7, wait: "wait")
        try await told("claude:1 needs_input")
        tell(7, wait: "wait")  // after a lost connection
        try await settle()
        var next = board.state
        next.collector?.fingerprint = laptop
        board.state = next
        tell(90, wait: "wait", of: laptop)
        tell(91, wait: "next", of: laptop)
        try await told("claude:1 needs_input", "claude:1 needs_input")
        withExtendedLifetime(desk) {}
    }

    @Test func aRestartRepeatsNothing() async throws {
        var desk = follow()
        tell(7)
        try await told("claude:1 needs_input")
        try await waitUntil("it is remembered") { memory().wasShown("wait 7") }
        desk = follow()
        tell(7)
        tell(8)
        try await told("claude:1 needs_input", "claude:1 needs_input")
        withExtendedLifetime(desk) {}
    }

    @Test func anIdOfAnotherDatabaseIsAnotherNotice() async throws {
        let desk = follow()
        tell(1, wait: "")
        try await told("claude:1 needs_input")
        tell(1, wait: "")
        try await settle()
        tell(1, wait: "", time: "2026-12-02T12:00:00Z")
        try await told("claude:1 needs_input", "claude:1 needs_input")
        withExtendedLifetime(desk) {}
    }

    @Test func aNewerOneTakesThePlaceOfTheSessionsLast() async throws {
        let desk = follow()
        tell(1)
        tell(2, "claude:2", "all_merged")
        try await shows("claude:1 needs_input", "claude:2 all_merged")
        tell(3, "claude:2", "from_the_future")
        try await shows("claude:1 needs_input", "claude:2 from_the_future")
        #expect(system.notices.count == 2)
        withExtendedLifetime(desk) {}
    }

    @Test func itGoesWhenTheMatterIsSettled() async throws {
        let desk = follow()
        tell(1)
        tell(2, "claude:2", "all_merged")
        try await shows("claude:1 needs_input", "claude:2 all_merged")
        // A change that settles nothing.
        change("claude:1") { $0.title = "Another" }
        try await settle()
        #expect(system.notices.count == 2)
        change("claude:1") { $0.state = .working }
        try await shows("claude:2 all_merged")
        // Archived, or gone.
        board.state.data.sessions.removeAll { $0.id == "claude:2" }
        try await shows()
        withExtendedLifetime(desk) {}
    }

    /// Also one that an earlier run of the app has shown.
    @Test func whatWasSettledWhileTheAppWasClosedGoesAtItsNextStart() async throws {
        for (session, kind) in [("claude:1", "needs_input"), ("claude:2", "needs_input")] {
            await system.show(CollectorNotice(collector: home, notice: Notice(id: 1, kind: kind, sessionId: session)))
        }
        let connected = board.state
        board.state.link = .trying(since: SampleBoard.now, nil)
        let desk = follow()
        try await waitUntil("it has looked") { system.looks > 0 }
        #expect(system.notices.count == 2)  // an old copy says nothing
        board.state = connected
        try await shows("claude:1 needs_input")
        withExtendedLifetime(desk) {}
    }

    @Test func theSystemsOldAnswerTakesNothingNewBack() async throws {
        let desk = follow()
        change("claude:2") {
            $0.state = .finished
            $0.status = SessionStatus(.readyToMerge)
        }
        // The system may still say what was there before, which is settled.
        let old = CollectorNotice(collector: home, notice: Notice(id: 1, kind: "needs_input", sessionId: "claude:2"))
        tell(2, "claude:2", "ready_to_merge")
        try await shows("claude:2 ready_to_merge")
        system.notices[ShownNotice(old).id] = old
        try await settle()
        #expect(system.notices.count == 1)
        withExtendedLifetime(desk) {}
    }

    @Test func whatWasMissedShowsOnlyWhenItIsNotSettledYet() async throws {
        let connected = board.state
        board.state.link = .trying(since: SampleBoard.now, .noAnswer)
        let desk = follow()
        tell(1)
        tell(2)  // of the same session, so that one alone shows
        tell(3, "claude:2")  // it works again
        tell(4, "claude:9")  // archived meanwhile
        // One that is taken only once the board is there again is none that was missed.
        try await waitUntil("all have come") { desk.waitingCount == 4 }
        #expect(await staysFalse { !system.told.isEmpty })
        board.state = connected
        try await told("claude:1 needs_input")
        try await waitUntil("all are remembered") { (1...4).allSatisfy { memory().wasShown("wait \($0)") } }
        withExtendedLifetime(desk) {}
    }

    @Test func itGoesWhenIActedOnItAtAnotherDevice() async throws {
        let desk = follow()
        tell(1)
        tell(2, "claude:2", "all_merged")
        try await shows("claude:1 needs_input", "claude:2 all_merged")
        board.tellHandled([1], of: laptop)  // which means another one with it
        board.tellHandled([2, 9], of: home)
        try await shows("claude:1 needs_input")
        // A newer one of the session took its place, and the system may still say the old one.
        tell(3)
        try await told("claude:1 needs_input", "claude:2 all_merged", "claude:1 needs_input")
        board.tellHandled([1], of: home)
        try await settle()
        #expect(system.notices.count == 1)
        withExtendedLifetime(desk) {}
    }

    @Test func whatWasHandledBeforeItShowedNeverShows() async throws {
        let connected = board.state
        board.state.link = .trying(since: SampleBoard.now, .noAnswer)
        let desk = follow()
        tell(1)
        tell(2, "claude:2", "from_the_future")
        try await waitUntil("both have come") { desk.waitingCount == 2 }
        board.tellHandled([1], of: home)
        try await waitUntil("one is left") { desk.waitingCount == 1 }
        board.state = connected
        try await told("claude:2 from_the_future")
        withExtendedLifetime(desk) {}
    }

    /// The status of a session says nothing of a tag, or of a check that is not required.
    @Test func aFailedCheckThatNoStatusTellsOfStays() async throws {
        let desk = follow()
        tell(1, "claude:2", "ci_failed")
        try await shows("claude:2 ci_failed")
        try await settle()
        #expect(system.notices.count == 1)
        change("claude:2") {
            $0.state = .finished
            $0.status = SessionStatus(.pullBlocked)
        }
        tell(2, "claude:2", "ci_failed")
        try await told("claude:2 ci_failed", "claude:2 ci_failed")
        try await settle()
        #expect(system.notices.count == 1)
        // The status told of this one, and tells when it is over.
        change("claude:2") { $0.status = SessionStatus(.readyToMerge) }
        try await shows()
        tell(3, "claude:2", "ci_failed")
        try await shows("claude:2 ci_failed")
        board.state.data.sessions.removeAll { $0.id == "claude:2" }
        try await shows()
        withExtendedLifetime(desk) {}
    }

    /// Only the shown one's come, and only it says what is settled.
    @Test func theNoticesOfAnotherCollectorAreLeftAlone() async throws {
        await system.show(
            CollectorNotice(collector: laptop, notice: Notice(id: 1, kind: "needs_input", sessionId: "claude:2")))
        let desk = follow()
        tell(5, "claude:1", of: laptop)
        tell(6, "claude:1")
        try await told("claude:2 needs_input", "claude:1 needs_input")
        try await settle()
        #expect(system.notices.count == 2)
        // One that has taken this device off its list, and stays in the list here.
        list.end(laptop, .removed)
        try await shows("claude:1 needs_input")
        // One that this device is paired with no more.
        try list.remove(home)
        try await shows()
        withExtendedLifetime(desk) {}
    }

    @Test func oneAboutNoSessionStays() async throws {
        let desk = follow()
        tell(1, "", "from_the_future")
        try await told(" from_the_future")
        try await settle()
        #expect(system.notices.count == 1)
        withExtendedLifetime(desk) {}
    }

    @Test func theMemoryDoesNotGrowForEver() {
        let memory = memory()
        for id in 1...400 { memory.setShown(["wait \(id)"]) }
        #expect(!self.memory().wasShown("wait 100"))
        #expect(self.memory().wasShown("wait 101"))
        #expect(self.memory().wasShown("wait 400"))
    }

    @Test func thePermissionIsOfferedOnce() {
        #expect(!memory().wasOffered)
        memory().setOffered()
        #expect(memory().wasOffered)
    }

    @Test func aDamagedFileStartsAfresh() throws {
        try Data(#"{"offered": tru"#.utf8).write(to: file)
        #expect(!memory().wasOffered)
        try Data(#"{"shown": "wait", "offered": true}"#.utf8).write(to: file)
        #expect(memory().wasOffered)
        #expect(!memory().wasShown("wait"))
    }
}
