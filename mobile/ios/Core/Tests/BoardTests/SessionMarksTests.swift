import Meaning
import TestSupport
import Testing

@testable import Board

@MainActor
@Suite(.timeLimit(.minutes(2))) struct SessionMarksTests {
    private final class Asked {
        var changes: [SessionChange] = []
        var refreshes = 0
    }

    private let board = SampleBoard()
    private let home = SampleBoard.home.fingerprint
    private let asked = Asked()
    private let session: Session

    init() throws {
        session = try #require(SampleBoard.connected.data.sessions.first)
    }

    private func marks(patience: Duration = .seconds(3600)) -> SessionMarks {
        SessionMarks(board, patience: patience) { [asked] in asked.refreshes += 1 }
    }

    private func answer(_ how: @escaping @MainActor (SessionChange) async -> ChangeAnswer) {
        board.changes = { [asked, session] id, change in
            #expect(id == session.id)
            asked.changes.append(change)
            return await how(change)
        }
    }

    private func result(of marks: SessionMarks) async throws -> ChangeResult {
        try await waitUntil("it has ended") { marks.state.result != nil }
        return try #require(marks.state.result)
    }

    private func give(_ category: SessionCategory) {
        board.state.data.sessions = [changed(session) { $0.category = category }]
    }

    @Test func itIsUnderWayUntilTheBoardShowsIt() async throws {
        let answers = Signal()
        answer { _ in
            await answers.wait()
            return .done
        }
        let marks = marks()
        marks.change(session, .archive(true))
        #expect(marks.underWay(session.id) == .archive(true))
        #expect(marks.underWay("claude:2") == nil)
        // Another one for the same session has to wait for this one to end.
        marks.change(session, .setCategory(3))
        try await waitUntil("it is asked for") { asked.changes.count == 1 }
        answers.set()
        #expect(await staysFalse { marks.underWay(session.id) == nil })
        board.state.data.sessions = []
        let result = try await result(of: marks)
        #expect(result.answer == .done)
        #expect(marks.state.underWay.isEmpty)
        #expect(asked.changes == [.archive(true)])
        #expect(asked.refreshes == 1)

        marks.said(result)
        #expect(marks.state.result == nil)
    }

    @Test func undoTakesItBack() async throws {
        let all = board.state.data.sessions
        answer { [board] in
            board.state.data.sessions = $0 == .archive(true) ? [] : all
            return .done
        }
        let marks = marks()
        marks.change(session, .archive(true))
        let archived = try await result(of: marks)
        #expect(archived.canUndo(on: board.state))
        marks.undo(archived)
        #expect(marks.state.result == nil)
        let undone = try await result(of: marks)
        #expect(undone.asked.change == .archive(false))
        #expect(undone.answer == .done)
        #expect(undone.undo == nil)
        #expect(asked.changes == [.archive(true), .archive(false)])
        // What was said of the first one is not about this one.
        marks.said(archived)
        #expect(marks.state.result == undone)
    }

    /// Something new in the session has brought it back already.
    @Test func undoOfOneThatIsBackIsNoTrouble() async throws {
        answer { [board] in
            if $0 == .archive(true) { board.state.data.sessions = [] }
            return .done
        }
        let marks = marks()
        marks.change(session, .archive(true))
        let archived = try await result(of: marks)
        board.state.data.sessions = [changed(session) { $0.title = "Something new" }]
        marks.undo(archived)
        #expect(try await result(of: marks).answer == .done)
    }

    @Test func aCategoryShowsByItsSource() async throws {
        give(SessionCategory(id: 3, name: "Client work", source: .project))
        answer { _ in .done }
        let marks = marks()
        // By hand, it is another thing than from the project, though the name is the same.
        marks.change(session, .setCategory(3))
        try await waitUntil("it is asked for") { asked.changes.count == 1 }
        #expect(await staysFalse { marks.underWay(session.id) == nil })
        give(SessionCategory(id: 3, name: "Client work", source: .manual))
        #expect(try await result(of: marks).undo == nil)

        marks.change(session, .setCategory(4))
        give(SessionCategory(id: 4, name: "Tools", source: .manual))
        _ = try await result(of: marks)
        marks.change(session, .setCategory(0))
        give(SessionCategory(source: .manual))
        _ = try await result(of: marks)
        marks.change(session, .setCategory(nil))
        give(SessionCategory(id: 3, name: "Client work", source: .project))
        _ = try await result(of: marks)
        #expect(asked.changes == [.setCategory(3), .setCategory(4), .setCategory(0), .setCategory(nil)])
    }

    @Test func aTitleShowsWhenTheBoardHasItAndIsSaidAsItIsByThen() async throws {
        func give(_ title: String, of original: String?) {
            board.state.data.sessions = [
                changed(session) {
                    ($0.title, $0.isRenamed, $0.originalTitle) = (title, original != nil, original ?? "")
                }
            ]
        }
        answer { _ in .done }
        let marks = marks()
        give("Add a cart", of: nil)
        let steps: [(SessionChange, String, () -> Void)] = [
            (.setTitle("The cart"), "The cart", { give("The cart", of: "Add a cart") }),
            (.setTitle(nil), "Add a cart", { give("Add a cart", of: nil) }),
            (.setTitle("The basket"), "The basket", { give("The basket", of: "Add a cart") }),
            // The agent's own title changed meanwhile.
            (.setTitle(nil), "Add a cart", { give("Add a cart and more", of: nil) }),
        ]
        for (number, (change, title, happens)) in steps.enumerated() {
            marks.change(try #require(board.state.data.sessions.first), change)
            try await waitUntil("it is asked for") { asked.changes.count == number + 1 }
            #expect(await staysFalse { marks.underWay(session.id) == nil })
            happens()
            let result = try await result(of: marks)
            #expect(result.asked.title == title)
            #expect(result.undo == nil, "the menu has the way back")
        }
    }

    @Test func settingAsideIsTakenBack() async throws {
        func give(_ kind: StatusKind) {
            board.state.data.sessions = [changed(session) { $0.status = SessionStatus(kind) }]
        }
        answer { _ in .done }
        let marks = marks()
        marks.change(session, .setAside("e1"))
        try await waitUntil("it is asked for") { asked.changes.count == 1 }
        #expect(await staysFalse { marks.underWay(session.id) == nil })
        give(.setAside)
        let aside = try await result(of: marks)
        marks.undo(aside)
        give(.needsYou)
        #expect(try await result(of: marks).undo == nil)
        #expect(asked.changes == [.setAside("e1"), .setAside(nil)])
    }

    private let levels = AttentionChoices(
        levels: [
            AttentionChoice(id: "usual", name: "Usual", isDefault: true), AttentionChoice(id: "asleep", name: "Asleep"),
            AttentionChoice(id: "loud", name: "Loud"),
        ], switches: [AttentionChoice(id: "starred", name: "Starred")])

    private func give(_ level: String?, note: String = "") -> Session {
        let one = changed(session) { $0.attention = level.map { SessionAttention(level: $0, note: note) } }
        board.state.data.sessions = [one]
        return one
    }

    @Test func aLevelShowsWithItsNoteAndIsTakenBack() async throws {
        board.state.data.attention = levels
        answer { _ in .done }
        let marks = marks()
        marks.change(session, .setLevel("asleep"))
        try await waitUntil("it is asked for") { asked.changes.count == 1 }
        #expect(await staysFalse { marks.underWay(session.id) == nil })
        let asleep = give("asleep")
        marks.undo(try await result(of: marks))
        #expect(marks.underWay(session.id) == .setLevel("usual"), "the default one, whatever it is called")
        try await waitUntil("it is asked for") { asked.changes.count == 2 }
        #expect(await staysFalse { marks.underWay(session.id) == nil })
        _ = give(nil)
        #expect(try await result(of: marks).undo == nil)

        // Of a note, until the board has just that one.
        marks.change(asleep, .setLevel("asleep", note: "The vendor"))
        _ = give("asleep", note: "Another")
        try await waitUntil("it is asked for") { asked.changes.count == 3 }
        #expect(await staysFalse { marks.underWay(session.id) == nil })
        _ = give("asleep", note: "The vendor")
        #expect(try await result(of: marks).undo == nil)

        // Back at the first one, it would not be as long as before.
        marks.change(asleep, .setLevel("loud"))
        _ = give("loud")
        #expect(try await result(of: marks).undo == nil)
    }

    @Test func aSwitchShowsOnceItIsSo() async throws {
        answer { _ in .done }
        let marks = marks()
        marks.change(session, .setSwitch("starred", true))
        try await waitUntil("it is asked for") { asked.changes.count == 1 }
        #expect(await staysFalse { marks.underWay(session.id) == nil })
        board.state.data.sessions = [changed(session) { $0.switches = ["starred"] }]
        #expect(try await result(of: marks).answer == .done)
        marks.change(session, .setSwitch("starred", false))
        board.state.data.sessions = [session]
        #expect(try await result(of: marks).undo == nil)
        #expect(asked.changes == [.setSwitch("starred", true), .setSwitch("starred", false)])
    }

    /// As any other change: it is said once, and nothing is kept for later.
    @Test(arguments: [SessionChange.setLevel("asleep"), .setLevel("asleep", note: "x"), .setSwitch("starred", true)])
    func aLevelThatIsRefusedOrOfflineChangesNothing(_ change: SessionChange) async throws {
        board.state.data.attention = levels
        let before = board.state
        answer { _ in .refused }
        let marks = marks()
        marks.change(session, change)
        let refused = try await result(of: marks)
        #expect(refused.answer == .refused && refused.undo == nil && board.state == before)
        board.state.link = .trying(since: SampleBoard.now, .noAnswer)
        marks.change(session, change)
        #expect(try await result(of: marks).answer == .noAnswer)
        board.state.link = .connected
        #expect(await staysFalse(for: .milliseconds(50)) { asked.changes.count > 1 })
        #expect(board.state == before)
    }

    /// It is not on the board, which so never shows the change.
    @Test func theCategoryOfAnArchivedOneIsAskedForAgain() async throws {
        board.state.data.sessions = []
        answer { _ in .done }
        let marks = marks()
        marks.change(session, .setCategory(3))
        #expect(try await result(of: marks).answer == .done)
        #expect(asked.refreshes == 1)
    }

    /// A new event can have brought the session back before the board could show that it was gone.
    @Test func itDoesNotWaitForEver() async throws {
        answer { _ in .done }
        let marks = marks(patience: .milliseconds(20))
        marks.change(session, .archive(true))
        #expect(try await result(of: marks).answer == .done)
    }

    @Test func aLostConnectionEndsTheWait() async throws {
        answer { _ in .done }
        let marks = marks()
        marks.change(session, .archive(true))
        try await waitUntil("it is asked for") { asked.changes.count == 1 }
        board.state.link = .trying(since: SampleBoard.now, .noAnswer)
        let archived = try await result(of: marks)
        // The collector has said yes, so that is what it says.
        #expect(archived.answer == .done)
        marks.undo(archived)
        #expect(try await result(of: marks).answer == .noAnswer)
        #expect(asked.changes == [.archive(true)])
    }

    @Test(arguments: [ChangeAnswer.refused, .unknown, .outdated, .noAnswer])
    func aFailureIsSaidOnceAndNotTriedAgain(_ failure: ChangeAnswer) async throws {
        let before = board.state
        answer { _ in failure }
        let marks = marks()
        marks.change(session, .archive(true))
        let result = try await result(of: marks)
        #expect(result.answer == failure)
        #expect(result.undo == nil)
        #expect(board.state == before)
        marks.said(result)
        #expect(await staysFalse(for: .milliseconds(50)) { asked.changes.count > 1 || marks.state.result != nil })
        #expect(asked.refreshes == 0)
    }

    @Test func withoutAConnectionNothingIsAsked() async throws {
        answer { _ in .done }
        let marks = marks()
        board.state = SampleBoard.with(.closed)
        marks.change(session, .archive(true))
        #expect(try await result(of: marks).answer == .noAnswer)
        board.state = SampleBoard.connected
        #expect(await staysFalse(for: .milliseconds(50)) { !asked.changes.isEmpty })
    }

    /// The undo is for the collector that it was archived on, whichever shows by then.
    @Test func undoNeverReachesAnotherCollector() async throws {
        answer { [board] _ in
            board.state.data.sessions = []
            return .done
        }
        let marks = marks()
        marks.change(session, .archive(true))
        let archived = try await result(of: marks)
        board.state = changed(SampleBoard.connected) {
            $0.collector = ShownCollector(fingerprint: fingerprint("f"), name: "Office")
        }
        #expect(!archived.canUndo(on: board.state))
        marks.undo(archived)
        // The session with the same ID there has nothing on its way.
        #expect(marks.underWay(session.id) == nil)
        #expect(try await result(of: marks).answer == .noAnswer)
        #expect(asked.changes == [.archive(true)])
    }
}
