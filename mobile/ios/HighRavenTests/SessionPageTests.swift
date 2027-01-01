import Board
import Meaning
import SwiftUI
import Testing

@testable import HighRaven

extension WindowTests {
    /// Who works for a session, what its next prompt costs, and which token does not work.
    @MainActor
    @Suite(.serialized) struct SessionPageTests {
        private let rejected = ForgeTrouble(
            host: "github.com", kind: "github", owners: ["example"], trouble: ForgeTrouble.rejected)
        private let words =
            "github.com rejects the collector's token for example. Its pull requests and checks are out of date."

        private func view(_ parts: BoardParts) -> some View {
            Shell(parts: parts).environment(\.fixedNow, SampleBoard.now).environment(\.timeZone, .gmt)
        }

        @Test func theDetailsHaveTheSubagentsAndTheCache() async throws {
            let parts = Sample.now.parts(SampleBoard.busy)
            parts.open(SessionTarget("claude:links", of: SampleBoard.home.fingerprint))
            let said = try await Spoken.text(of: view(parts), height: 3000)
            for text in [
                "Subagents: 3 running", "Try the links of the first pages: running, Explore · medium · 16 min",
                "Look up where the lost pages went: running, general-purpose · 8 min",
                "Try the links of the maps: ended, Explore · medium · 13 min",
                "And 1 more, of which nothing else is known.", "The cache stays warm until 12:40.",
                "claude-opus, medium effort",
            ] {
                #expect(said.contains(text), "\(text) in \(said)")
            }
        }

        /// As the desktop's: its state with since when, then whose it is. What a switch does is further down.
        @Test func theTopHasTheStatusAndThePills() async throws {
            let parts = Sample.now.parts(SampleBoard.busy)
            let board = try #require(parts.board as? SampleBoard)
            let at = try #require(board.state.data.sessions.firstIndex { $0.id == "claude:links" })
            board.state.data.sessions[at].project = "example/shop"
            board.state.data.sessions[at].machine = "laptop"
            board.state.data.sessions[at].account = "work"
            board.state.data.sessions[at].switches = ["favorite"]
            parts.open(SessionTarget("claude:links", of: SampleBoard.home.fingerprint))
            let said = try await Spoken.text(of: view(parts), height: 3000)
            var rest = said[...]
            for text in [
                "since ", "Favorite", "Project: example/shop", "Account: work", "Agent: Claude Code", "Machine: laptop",
                "Stays on the board. A filter can show only your favorites.",
            ] {
                let place = try #require(rest.range(of: text), "\(text) in \(said)")
                rest = rest[place.upperBound...]
            }
        }

        @Test func theWarningOfATokenStaysAwayOnceItWasRead() async throws {
            let parts = Sample.now.parts(SampleBoard.connected)
            let board = try #require(parts.board as? SampleBoard)
            board.state.data.forgeTroubles = [rejected]
            try await inWindow(view(parts), width: 400, height: 700) { window in
                @MainActor func shows() -> Bool { Spoken.text(in: window).contains(words) }
                try await waitUntil("the warning is there") { shows() }
                #expect(Spoken.element("Dismiss", in: window)?.accessibilityActivate() == true)
                try await waitUntil("the warning is gone") { !shows() }
                // Another try of the collector is the same trouble.
                var again = rejected
                again.until = SampleBoard.now.adding(seconds: 1800)
                board.state.data.forgeTroubles = [again]
                try await Task.sleep(for: .milliseconds(200))
                #expect(!shows() && parts.look.dismissedTroubles == [rejected.key])
                // Once it was over it is a new one.
                board.state.data.forgeTroubles = []
                try await waitUntil("it is forgotten") { parts.look.dismissedTroubles.isEmpty }
                board.state.data.forgeTroubles = [rejected]
                try await waitUntil("the warning is back") { shows() }
                // Nobody knows without the collector.
                board.state.link = .trying(since: SampleBoard.now, .noAnswer)
                try await waitUntil("the warning went with the connection") { !shows() }
            }
        }
    }
}
