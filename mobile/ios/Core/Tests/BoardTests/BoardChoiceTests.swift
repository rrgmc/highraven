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

    @Test func aPauseLastsUntilItIsEnded() {
        func started() -> Instant? {
            let settings = AppSettings(file: file)
            settings.load()
            return settings.pausedSince
        }
        let settings = AppSettings(file: file)
        let noon = Instant(milliseconds: 1_796_126_400_000)
        #expect(started() == nil)
        #expect(settings.change(pausedSince: noon))
        #expect(started() == noon)
        settings.change(pausedSince: nil)
        #expect(started() == nil)
    }

    @Test func beginsWithTheFirstViews() {
        let choice = BoardChoice()
        #expect(!choice.isOn && !choice.keepsScreenOn)
        #expect(choice.columns(of: views("a")) == ["a"])
        #expect(choice.columns(of: views("a", "b", "c", "d")) == ["a", "b", "c"])
    }

    @Test func aColumnShowsWhatIsChosen() {
        let all = views("a", "b", "c", "d")
        var choice = BoardChoice()
        choice.show("d", at: 1, of: all)
        #expect(choice.columns(of: all) == ["a", "d", "c"])
        choice.show("b", at: 9, of: all)
        #expect(choice.columns(of: all) == ["a", "d", "c"])
    }

    /// Two lists of one name would take each other's place.
    @Test func noTwoColumnsShowTheSame() {
        let all = views("a", "b", "c", "d")
        var choice = BoardChoice()
        choice.show("a", at: 2, of: all)
        #expect(choice.columns(of: all) == ["c", "b", "a"], "they change places")
        choice.show("a", at: 2, of: all)
        #expect(choice.columns(of: all) == ["c", "b", "a"])
        let stored = BoardChoice(json: json(#"{"columns": ["view:d", "view:a", "view:d", "view:a", "view:b"]}"#))
        #expect(stored.columns(of: all) == ["d", "a", "b"])
    }

    /// Now was a page of the app once, and is a view since.
    @Test func aColumnWithNowShowsTheViewOfThatName() {
        let stored = BoardChoice(json: json(#"{"columns": ["view:a", "now"]}"#))
        #expect(stored.columns(of: views("now", "a", "b")) == ["a", "now"])
        #expect(stored.columns(of: views("a", "b")) == ["a"], "it was deleted")
    }

    @Test func columnsAreAddedAndRemoved() {
        let all = views("a", "b", "c")
        var choice = BoardChoice()
        #expect(choice.next(of: all) == nil, "there are three")
        choice.removeColumn(at: 0, of: all)
        #expect(choice.columns(of: all) == ["b", "c"] && choice.next(of: all) == "a")
        choice.addColumn(of: all)
        #expect(choice.columns(of: all) == ["b", "c", "a"])
        for _ in 1...5 { choice.removeColumn(at: 0, of: all) }
        #expect(choice.columns(of: all) == ["a"], "the last one stays")
        #expect(BoardChoice().next(of: views("a")) == nil, "there is nothing left to show")
    }

    @Test func aColumnGoesWithItsView() {
        var choice = BoardChoice()
        choice.show("d", at: 1, of: views("a", "b", "c", "d"))
        #expect(choice.columns(of: views("c", "b", "a")) == ["a", "c"], "one that moved stays")
        choice.removeColumn(at: 0, of: views("a", "b", "c", "d"))
        #expect(choice.columns(of: views("b")) == ["b"], "none of them is left")
        // The views can be another list for once, as when their file cannot be read.
        #expect(choice.columns(of: views("a", "b", "c", "d")) == ["d", "c"])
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
        #expect(loaded().board.columns(of: views("x")) == ["x"], "nothing was chosen")
        choice.keepsScreenOn = true
        choice.show("b", at: 0, of: all)
        #expect(loaded().change(board: choice))
        #expect(loaded().board == choice)
        #expect(loaded().board.columns(of: all) == ["b", "a"])
    }

    /// Beside each other in one file, and neither change loses the other.
    @Test func thePlaceOfTheDetailsIsThereAtTheNextStart() {
        func loaded() -> AppSettings {
            let settings = AppSettings(file: file)
            settings.load()
            return settings
        }
        #expect(!loaded().hasDetailsBeside, "over the list at first")
        #expect(loaded().change(hasDetailsBeside: true))
        var choice = BoardChoice()
        choice.isOn = true
        #expect(loaded().change(board: choice))
        #expect(loaded().hasDetailsBeside && loaded().board.isOn)
        #expect(loaded().change(hasDetailsBeside: false))
        #expect(!loaded().hasDetailsBeside && loaded().board.isOn)
    }

    @Test func whatIsNotKnownIsKept() throws {
        try FileManager.default.createDirectory(at: folder.url, withIntermediateDirectories: true)
        try Data(#"{"version": 2, "board": {"on": true, "columns": ["view:a", "clock"], "later": 1}}"#.utf8)
            .write(to: file)
        let settings = AppSettings(file: file)
        settings.load()
        var choice = settings.board
        #expect(choice.isOn && choice.columns(of: views("a", "b")) == ["a"])
        choice.isOn = false
        settings.change(board: choice)
        #expect(
            jsonObject(of: try Data(contentsOf: file))
                == json(
                    #"{"version": 2, "board": {"on": false, "keep_screen_on": false, "columns": ["view:a"], "later": 1}}"#
                ))
    }
}
