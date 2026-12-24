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
