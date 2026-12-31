import Board
import Meaning
import SwiftUI
import Testing

@testable import HighRaven

extension WindowTests {
    @MainActor
    @Suite(.serialized) struct CountsViewTests {
        private func parts(_ settings: SessionCountsSettings = SessionCountsSettings()) -> BoardParts {
            let parts = Sample.now.parts(SampleBoard.connected)
            parts.viewDesk.change {
                $0.add(SavedView(id: "counts", name: "Counts", type: SavedView.counts, settings: settings.json))
            }
            parts.look.view = "counts"
            return parts
        }

        private func view(_ parts: BoardParts) -> some View {
            Shell(parts: parts).environment(\.fixedNow, SampleBoard.now).environment(\.timeZone, .gmt)
        }

        @Test(arguments: CountsLook.allCases, [false, true])
        func everyLookSaysEveryBox(_ look: CountsLook, _ isCentered: Bool) async throws {
            var settings = SessionCountsSettings()
            (settings.look, settings.centered) = (look, isCentered)
            let said = try await Spoken.text(of: view(parts(settings)))
            for text in [
                "example/shop: 2 sessions, 1 needs input", "example/shop · Needs you: 1 session, 1 needs input",
                "example/shop · Working: 1 session", "example/docs · Finished: 1 session",
            ] {
                #expect(said.contains(text), "\(said)")
            }
        }

        /// The icons say nothing of their own, and take no name away.
        @Test(arguments: CountsLook.allCases)
        func theIconsLeaveTheNames(_ look: CountsLook) async throws {
            var settings = SessionCountsSettings()
            (settings.look, settings.group, settings.groupIcons) = (look, [.project, .agent], true)
            let said = try await Spoken.text(of: view(parts(settings)))
            #expect(said.contains("example/shop: 2 sessions, 1 needs input"), "\(said)")
            #expect(said.contains("example/shop · Claude Code: "), "\(said)")
        }

        @Test func withoutGroupsOneBoxHasAll() async throws {
            var settings = SessionCountsSettings()
            settings.group = []
            #expect(try await Spoken.text(of: view(parts(settings))).contains("All sessions: 3 sessions, 1 needs input"))
        }

        @Test func aTapListsTheSessionsOfTheBox() async throws {
            let parts = parts()
            try await inWindow(view(parts), width: 400, height: 700) { window in
                try await waitUntil("the box is there") { Spoken.element("example/shop · Working", in: window) != nil }
                #expect(Spoken.element("example/shop · Working", in: window)?.accessibilityActivate() == true)
                try await waitUntil("its session shows") { Spoken.text(in: window).contains("Speed up the tests") }
                #expect(!Spoken.text(in: window).contains("Add a search field"))
                #expect(parts.look.openGroups["counts"]?.name == "shop · Working")
                #expect(Spoken.element("example/shop · Working", in: window)?.accessibilityActivate() == true)
                try await waitUntil("the counts are back") { Spoken.element("example/docs · Finished", in: window) != nil }
                #expect(parts.look.openGroups.isEmpty)
            }
        }

        @Test func aGroupThatEmptiesKeepsItsName() async throws {
            let parts = parts()
            let place = GroupPlace(levels: [.project, .status], path: "project=example%2Fgone/status=idle")
            parts.look.openGroups["counts"] = OpenGroup(place: place, name: "example/gone · Idle")
            let said = try await Spoken.text(of: view(parts))
            #expect(said.contains("example/gone · Idle") && said.contains("No sessions here now"), "\(said)")
        }

        @Test func saysWhyThereIsNone() async throws {
            var settings = SessionCountsSettings()
            settings.filter.machine.include = ["phone"]
            let said = try await Spoken.text(of: view(parts(settings)))
            #expect(said.contains("The filter of this view lets no session through."), "\(said)")
        }
    }
}
