import Board
import Meaning
import SwiftUI
import Testing

@testable import HighRaven

extension WindowTests {
    @MainActor
    @Suite(.serialized) struct UsageViewTests {
        private func parts(
            _ settings: UsageSettings = UsageSettings(), _ state: BoardState = SampleBoard.connected
        ) -> BoardParts {
            let parts = Sample.now.parts(state)
            parts.viewDesk.change {
                $0.add(SavedView(id: "usage", name: "Usage", type: SavedView.usage, settings: settings.json))
            }
            parts.look.view = "usage"
            return parts
        }

        private func said(_ parts: BoardParts, at now: Instant = SampleBoard.now) async throws -> String {
            try await Spoken.text(
                of: Shell(parts: parts).environment(\.fixedNow, now).environment(\.timeZone, .gmt), height: 900)
        }

        @Test func showsEachAccountWithItsLimits() async throws {
            let said = try await said(parts())
            for text in [
                "~/.claude · laptop", "Claude Code", "0 sessions · read 4 min ago",
                "5 hours: 12% used, starts again at 14:00, in 2 h", "Week: 40% used, starts again on Sat 15:00",
                "Week · Fable: 3% used", "0 sessions · read 1 h ago",
                "5 hours: started again at 11:00, not read since", "No plan with limits",
            ] {
                #expect(said.contains(text), "\(said)")
            }
        }

        /// An old copy is not true for ever.
        @Test func aLimitStartsAgainWhileNothingIsConnected() async throws {
            let old = SampleBoard.with(.trying(since: SampleBoard.now, .noAnswer))
            let said = try await said(parts(UsageSettings(), old), at: SampleBoard.now.adding(seconds: 7200))
            #expect(said.contains("5 hours: started again at 14:00, not read since"), "\(said)")
            #expect(said.contains("read 2 h ago"), "\(said)")
        }

        @Test func saysWhyThereIsNothing() async throws {
            var settings = UsageSettings()
            settings.filter.agent.include = ["gemini"]
            #expect(try await said(parts(settings)).contains("The filter of this view lets nothing through."))
            var state = SampleBoard.connected
            state.data.usage = []
            #expect(try await said(parts(UsageSettings(), state)).contains("No usage was read yet"))
            state.data.usage = nil
            #expect(
                try await said(parts(UsageSettings(), state)).contains("The usage of the accounts cannot be loaded"))
        }

        @Test func theFormHasOnlyWhatCounts() async throws {
            let form = UsageForm(state: SampleBoard.connected, settings: .constant(UsageSettings()))
            let said = try await Spoken.text(of: form, height: 900)
            for text in ["Claude Code", "Codex", "Sort by", "Show the limits of single models"] {
                #expect(said.contains(text), "\(said)")
            }
            #expect(!said.contains("laptop") && !said.contains("Last active"), "\(said)")
        }
    }
}
