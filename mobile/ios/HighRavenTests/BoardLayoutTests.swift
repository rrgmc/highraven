import Board
import Meaning
import SwiftUI
import Testing
import UIKit

@testable import HighRaven

extension WindowTests {
    /// The board on a tablet: what shows, and how often it is drawn.
    @MainActor
    @Suite(.serialized) struct BoardLayoutTests {
        private let board = SampleBoard(SampleBoard.many(60))

        /// With Now, By project and All.
        private func parts() -> BoardParts {
            let folder = URL.temporaryDirectory.appending(path: UUID().uuidString)
            let parts = BoardParts(
                board: board,
                views: ViewList(
                    file: folder.appending(path: "views.json"), nowName: "Now", byProjectName: "By project"),
                layouts: LayoutList(file: folder.appending(path: "layouts.json")),
                settings: AppSettings(file: folder.appending(path: "settings.json")))
            parts.viewDesk.change { $0.add(SavedView(id: "2", name: "All", type: SavedView.sessions)) }
            parts.changeBoard { $0.isOn = true }
            return parts
        }

        /// In a window of its own. The clock stands still, so that no minute ends in the middle.
        private func show(
            _ parts: BoardParts, width: Double, text: DynamicTypeSize = .large, _ look: () async throws -> Void
        ) async throws {
            let scene = try #require(UIApplication.shared.connectedScenes.compactMap { $0 as? UIWindowScene }.first)
            let window = UIWindow(windowScene: scene)
            window.frame = CGRect(x: 0, y: 0, width: width, height: 768)
            let shell = Shell(parts: parts).environment(\.fixedNow, SampleBoard.now).environment(
                \.dynamicTypeSize, text)
            let host = UIHostingController(rootView: shell)
            host.traitOverrides.horizontalSizeClass = width < 600 ? .compact : .regular
            window.rootViewController = host
            window.isHidden = false
            window.layoutIfNeeded()
            // The lists find their places first.
            try await Task.sleep(for: .milliseconds(800))
            try await look()
            window.isHidden = true
        }

        /// What was drawn since the last time, but for how often a row's place was worked out.
        private func taken() -> [String: Int] { Drawn.take().filter { $0.key != "row layout" } }

        /// The columns that were drawn, from the left.
        private func columns() -> [String] { taken().keys.filter { $0.hasPrefix("column") }.sorted() }

        @Test func aStillBoardIsNotDrawnAgain() async throws {
            try await show(parts(), width: 1024) {
                #expect(!Drawn.take().isEmpty)
                try await Task.sleep(for: .seconds(2))
                #expect(taken() == [:])
            }
        }

        /// Changes the title of the first session of "All", as it is the newest, and says what that drew, once
        /// nothing more is drawn: a slow machine takes its time.
        private func change(_ number: Int) async throws -> [String: Int] {
            _ = Drawn.take()
            board.state.data.sessions[0].title = "Changed \(number)"
            var all: [String: Int] = [:]
            var still = 0
            for _ in 0..<200 where still < 3 {
                try await Task.sleep(for: .milliseconds(50))
                let more = Drawn.take()
                still = more.isEmpty && !all.isEmpty ? still + 1 : 0
                all.merge(more, uniquingKeysWith: +)
            }
            return all
        }

        /// In a new process SwiftUI does not ask `==` yet, and draws equal rows too: for seconds, or for minutes in
        /// a new simulator on a slow machine. Goes on once it did not for some changes in a row, and says how many
        /// changes there were.
        private func changeUntilQuiet(_ isQuiet: ([String: Int]) -> Bool) async throws -> Int {
            var (number, quiet) = (0, 0)
            let start = ContinuousClock.now
            while quiet < 5 && start.duration(to: .now) < .seconds(300) {
                number += 1
                quiet = isQuiet(try await change(number)) ? quiet + 1 : 0
                // It gets ready beside the app, so leave it some time.
                if quiet == 0 { try await Task.sleep(for: .milliseconds(300)) }
            }
            return number
        }

        private func rows(_ drawn: [String: Int]) -> Int {
            drawn["row", default: 0]
        }

        /// The columns look at each change, and leave their rows alone.
        @Test func aChangeOfOneSessionDrawsNoOtherOne() async throws {
            try await show(parts(), width: 1024) {
                let number = try await changeUntilQuiet { rows($0) <= 3 }
                for more in 1...10 {
                    let all = try await change(number + more)
                    #expect((1...3).contains(rows(all)), "at most once in each column: \(all)")
                    #expect(all["row layout", default: 0] <= rows(all), "\(all)")
                }
            }
        }

        @Test func theOtherTypesOfAViewAreColumnsToo() async throws {
            let parts = parts()
            board.feeds = { query, before, limit in SampleBoard.feed(query, before: before, limit: limit) }
            for (place, type) in [ViewType.activity, .notifications, .hours].enumerated() {
                parts.viewDesk.change {
                    $0.add(
                        SavedView(id: type.rawValue, name: type.label, type: type.rawValue, settings: type.newSettings))
                }
                parts.changeBoard { $0.show(type.rawValue, at: place, of: parts.views.views) }
            }
            try await show(parts, width: 1024) {
                // What they show is asked for first.
                var first: [String: Int] = [:]
                for _ in 0..<1500 where first["feed line"] == nil || first["hour line"] == nil {
                    first.merge(Drawn.take(), uniquingKeysWith: +)
                    try await Task.sleep(for: .milliseconds(20))
                }
                #expect(first["feed line", default: 0] > 0 && first["hour line", default: 0] > 0, "\(first)")
                // Their lines do not come from the board, so a change there draws none of them.
                let number = try await changeUntilQuiet { lines($0) == 0 }
                for more in 1...10 {
                    let all = try await change(number + more)
                    #expect(lines(all) == 0, "\(all)")
                }
            }
        }

        private func lines(_ drawn: [String: Int]) -> Int {
            ["feed line", "hour line"].compactMap { drawn[$0] }.reduce(0, +)
        }

        @Test(arguments: [
            (1024.0, DynamicTypeSize.large, 3), (768, .large, 2), (1024, .accessibility1, 2),
            (1024, .accessibility5, 1),
            (380, .large, 0),
        ])
        func thereAreAsManyColumnsAsFit(_ width: Double, _ text: DynamicTypeSize, _ count: Int) async throws {
            let parts = parts()
            _ = Drawn.take()
            try await show(parts, width: width, text: text) {
                #expect(columns() == Array(["column 0", "column 1", "column 2"].prefix(count)))
            }
            // The last one that can be on the left.
            parts.look.column = 9
            _ = Drawn.take()
            try await show(parts, width: width, text: text) {
                #expect(columns() == Array(["column 0", "column 1", "column 2"].suffix(count)))
            }
        }

        @Test func aNarrowWindowKeepsWhatWasOpen() async throws {
            let parts = parts()
            parts.changeBoard { $0.show("2", at: 0, of: parts.views.views) }
            let columns = parts.settings.board.columns(of: parts.views.views)
            let target = SessionTarget("claude:search", of: SampleBoard.home.fingerprint)
            parts.open(target)
            for width in [1024.0, 380, 1024] {
                try await show(parts, width: width) {}
                #expect(parts.desk.open?.target == target)
                #expect(parts.settings.board.isOn && parts.settings.board.columns(of: parts.views.views) == columns)
            }
        }

        /// A tap on a notice comes while they are open.
        @Test func theSettingsMakeRoomForASession() {
            let parts = parts()
            parts.look.showsScreenSettings = true
            #expect(parts.hasPage)
            parts.open(SessionTarget("claude:search"))
            #expect(!parts.hasPage && !parts.look.showsScreenSettings)
        }

        /// Pairing comes and goes over the board.
        @Test func theScreenStaysOnForAsLongAsOneWantsIt() {
            final class Screen { var isOn = false }
            let screen = Screen()
            let keeper = ScreenKeeper { screen.isOn = $0 }
            let (board, pairing) = (UUID(), UUID())
            keeper.set(board, false)
            #expect(!screen.isOn)
            keeper.set(board, true)
            keeper.set(pairing, true)
            keeper.set(pairing, false)
            #expect(screen.isOn)
            keeper.set(board, false)
            #expect(!screen.isOn)
        }
    }
}
