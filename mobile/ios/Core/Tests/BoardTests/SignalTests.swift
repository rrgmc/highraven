import TestSupport
import Testing

@testable import Board

@MainActor
@Suite(.timeLimit(.minutes(2))) struct SignalTests {
    private let signal = Signal()

    /// As when one session's details take the place of another's.
    @Test func oneThatIsCancelledDoesNotTakeWhatIsMeantForTheNext() async throws {
        var waits = false
        let first = Task {
            waits = true
            await signal.wait()
        }
        try await waitUntil("the first one waits") { waits }
        first.cancel()
        signal.set()
        var isWoken = false
        let second = Task {
            await signal.wait()
            isWoken = true
        }
        try await waitUntil("the second one is woken") { isWoken }
        await second.value
        await first.value
    }
}
