import Foundation
import Meaning
import TestSupport
import Testing

@testable import Board

/// The columns of the board, and what is kept of them.
@MainActor
@Suite struct BoardChoiceTests {
    private let folder = TestFolder()
    private var file: URL { folder.url.appending(path: "settings.json") }

    private func views(_ ids: String...) -> SavedViews {
        SavedViews(ids.map { SavedView(id: $0, name: $0, type: SavedView.sessions) })
    }

    @Test func beginsWithNowAndTheFirstViews() {
        let choice = BoardChoice()
        #expect(!choice.isOn && !choice.keepsScreenOn)
        #expect(choice.columns(of: views("a")) == [.now, .view("a")])
        #expect(choice.columns(of: views("a", "b", "c")) == [.now, .view("a"), .view("b")])
    }

    @Test func aColumnShowsWhatIsChosen() {
        let all = views("a", "b", "c")
        var choice = BoardChoice()
        choice.show(.view("c"), at: 1, of: all)
        #expect(choice.columns(of: all) == [.now, .view("c"), .view("b")])
        choice.show(.view("a"), at: 9, of: all)
        #expect(choice.columns(of: all) == [.now, .view("c"), .view("b")])
    }

    /// Two lists of one name would take each other's place.
    @Test func noTwoColumnsShowTheSame() {
        let all = views("a", "b", "c")
        var choice = BoardChoice()
        choice.show(.now, at: 2, of: all)
        #expect(choice.columns(of: all) == [.view("b"), .view("a"), .now], "they change places")
        choice.show(.now, at: 2, of: all)
        #expect(choice.columns(of: all) == [.view("b"), .view("a"), .now])
        let stored = BoardChoice(json: json(#"{"columns": ["now", "view:a", "now", "view:a", "view:b"]}"#))
        #expect(stored.columns(of: all) == [.now, .view("a"), .view("b")])
    }

    @Test func columnsAreAddedAndRemoved() {
        let all = views("a", "b")
        var choice = BoardChoice()
        #expect(choice.next(of: all) == nil, "there are three")
        choice.removeColumn(at: 0, of: all)
        #expect(choice.columns(of: all) == [.view("a"), .view("b")] && choice.next(of: all) == .now)
        choice.addColumn(of: all)
        #expect(choice.columns(of: all) == [.view("a"), .view("b"), .now])
        for _ in 1...5 { choice.removeColumn(at: 0, of: all) }
        #expect(choice.columns(of: all) == [.now], "the last one stays")
        #expect(BoardChoice().next(of: views("a")) == nil, "there is nothing left to show")
    }

    @Test func aColumnGoesWithItsView() {
        var choice = BoardChoice()
        choice.show(.view("c"), at: 1, of: views("a", "b", "c"))
        #expect(choice.columns(of: views("b", "a")) == [.now, .view("b")], "one that moved stays")
        choice.removeColumn(at: 0, of: views("a", "b", "c"))
        #expect(choice.columns(of: views("a")) == [.now])
        // The views can be another list for once, as when their file cannot be read.
        #expect(choice.columns(of: views("a", "b", "c")) == [.view("c"), .view("b")])
    }

    @Test func aChangeIsThereAtTheNextStart() throws {
        func loaded() -> AppSettings {
            let settings = AppSettings(file: file)
            settings.load()
            return settings
        }
        let all = views("a", "b")
        #expect(loaded().board == BoardChoice())
        var choice = BoardChoice()
        choice.isOn = true
        #expect(loaded().change(board: choice))
        #expect(loaded().board == choice)
        #expect(loaded().board.columns(of: views("x")) == [.now, .view("x")], "nothing was chosen")
        choice.keepsScreenOn = true
        choice.show(.view("b"), at: 0, of: all)
        #expect(loaded().change(board: choice))
        #expect(loaded().board == choice)
        #expect(loaded().board.columns(of: all) == [.view("b"), .view("a"), .now])
    }

    @Test func whatIsNotKnownIsKept() throws {
        try FileManager.default.createDirectory(at: folder.url, withIntermediateDirectories: true)
        try Data(#"{"version": 2, "board": {"on": true, "columns": ["now", "clock"], "later": 1}}"#.utf8)
            .write(to: file)
        let settings = AppSettings(file: file)
        settings.load()
        var choice = settings.board
        #expect(choice.isOn && choice.columns(of: views("a")) == [.now])
        choice.isOn = false
        settings.change(board: choice)
        #expect(
            jsonObject(of: try Data(contentsOf: file))
                == json(
                    #"{"version": 2, "board": {"on": false, "keep_screen_on": false, "columns": ["now"], "later": 1}}"#
                ))
    }
}
