import Board
import Meaning
import SwiftUI
import Testing
import UIKit

@testable import HighRaven

/// The board on a tablet: what shows, and how often it is drawn.
@MainActor
@Suite(.serialized) struct BoardLayoutTests {
    private let board = SampleBoard(SampleBoard.many(60))

    /// With Now, By project and All.
    private func parts() -> BoardParts {
        let folder = URL.temporaryDirectory.appending(path: UUID().uuidString)
        let parts = BoardParts(
            board: board, views: ViewList(file: folder.appending(path: "views.json"), firstName: "By project"),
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
        let shell = Shell(parts: parts).environment(\.fixedNow, SampleBoard.now).environment(\.dynamicTypeSize, text)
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

    /// The columns look at each change, and leave their rows alone.
    @Test func aChangeOfOneSessionDrawsNoOtherOne() async throws {
        // The first one of "All", as it is the newest.
        let at = 0
        try await show(parts(), width: 1024) {
            _ = Drawn.take()
            for number in 1...3 {
                board.state.data.sessions[at].title = "Changed \(number)"
                try await Task.sleep(for: .milliseconds(300))
                let all = Drawn.take()
                let rows = ["card", "short row", "row"].compactMap { all[$0] }.reduce(0, +)
                #expect((1...3).contains(rows), "at most once in each column: \(all)")
                #expect(all["row layout", default: 0] <= rows, "\(all)")
            }
        }
    }

    @Test(arguments: [
        (1024.0, DynamicTypeSize.large, 3), (768, .large, 2), (1024, .accessibility1, 2), (1024, .accessibility5, 1),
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
        parts.changeBoard { $0.show(.view("2"), at: 0, of: parts.views.views) }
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
        parts.look.showsBoardSettings = true
        #expect(parts.hasPage)
        parts.open(SessionTarget("claude:search"))
        #expect(!parts.hasPage && !parts.look.showsBoardSettings)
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
