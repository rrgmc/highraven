import Meaning
import TestSupport
import Testing

/// The invented sessions show every part of a row, so that each choice of a layout changes the preview.
@Suite struct PreviewSessionsTests {
    private let list = PreviewSessions.list
    private var sessions: [Session] {
        list.rows.compactMap { if case .session(let session, _) = $0 { session } else { nil } }
    }

    @Test func areFourWithSomethingToSayEach() throws {
        #expect(
            sessions.map(\.id) == ["preview:question", "preview:tasks", "preview:branches", "preview:failure"])
        #expect(sessions.map(\.state) == [.needsInput, .working, .finished, .error])
        #expect(sessions[0].needs?.message.isEmpty == false && sessions[1].tasks.count == 6)
        #expect(sessions[3].failure != nil)
        #expect(sessions.map(\.isUnseen) == [true, false, false, false])
        let branches = try #require(
            sessions[2].branches(
                changed(SessionLook()) { ($0.repositories, $0.mostRepositories) = (.atMost, 3) },
                now: PreviewSessions.now))
        #expect(branches.lines.count == 3 && branches.more == 4 && branches.problems == 1)
        #expect(branches.lines[0].pulls.first?.problem == .conflict)
    }

    @Test func differInProjectAndMachineAlone() {
        #expect(Set(sessions.map(\.project)).count > 1 && Set(sessions.map(\.machine)).count > 1)
        #expect(Set(sessions.map(\.account)).count == 1 && Set(sessions.map(\.agent)).count == 1)
        #expect(sessions.allSatisfy { !$0.account.isEmpty && !$0.agent.isEmpty })
    }

    @Test func showTheStripesAndTheHighlight() {
        let look = changed(SessionLook()) { ($0.stripes, $0.highlightsLatest) = (true, true) }
        #expect(
            list.rows.grounds(look, order: PreviewSessions.settings.order)
                == [
                    "preview:tasks": RowGround(isStriped: true, isLatest: true),
                    "preview:failure": RowGround(isStriped: true),
                ])
    }
}
