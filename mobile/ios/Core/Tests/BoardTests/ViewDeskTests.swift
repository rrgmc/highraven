import Foundation
import Meaning
import TestSupport
import Testing

@testable import Board

/// What is done with my views, and which one shows after it.
@MainActor
@Suite struct ViewDeskTests {
    private let folder = TestFolder()
    private let list: ViewList
    private let look = BoardLook()
    private var file: URL { folder.url.appending(path: "views.json") }

    init() {
        list = ViewList(file: folder.url.appending(path: "views.json"), firstName: "A")
    }

    private final class Said { var times = 0 }

    /// With the views A, B and C, of which the first one shows.
    private func desk(_ said: Said = Said(), more: [String] = ["B", "C"]) -> ViewDesk {
        list.load()
        list.change { views in
            for name in more { views.add(SavedView(id: name, name: name, type: SavedView.sessions)) }
        }
        return ViewDesk(list, look: look) { said.times += 1 }
    }

    private var names: [String] { list.views.views.map(\.name) }
    private var shown: String? { look.shownView(of: list.views)?.name }
    private var first: String { list.views.views[0].id }

    /// At the next start.
    private func stored() -> [String] {
        let again = ViewList(file: file, firstName: "none")
        again.load()
        return again.views.views.map(\.name)
    }

    @Test func whatIsPossibleDependsOnThePlace() {
        func possible(_ place: Int, _ count: Int) -> [ViewAction] {
            ViewAction.allCases.filter { $0.isPossible(at: place, of: count) }
        }
        #expect(possible(0, 1) == [.rename, .duplicate])
        #expect(possible(0, 3) == [.rename, .moveOn, .duplicate, .delete])
        #expect(possible(1, 3) == ViewAction.allCases)
        #expect(possible(2, 3) == [.rename, .moveBack, .duplicate, .delete])
    }

    @Test func aNewViewShowsAndItsFormTakesThePlaceOfThePage() throws {
        let desk = desk()
        desk.openAdd()
        let page = try #require(desk.page)
        #expect(page.kind == .add)
        desk.add(SavedView.sessions, name: "  Client work ", settings: SessionListSettings().json)
        #expect(names == ["A", "B", "C", "Client work"])
        #expect(shown == "Client work" && look.place == .views)
        let added = try #require(list.views.views.last)
        #expect(desk.page?.kind == .form(added.id) && desk.page?.id == page.id, "it is the same page to the screen")
        #expect(added.settings == SessionListSettings().json, "the desktop's defaults")
        #expect(Set(list.views.views.map(\.id)).count == 4)
        #expect(stored() == names)
        desk.close()
        #expect(desk.page == nil)
    }

    @Test func aViewIsRenamedButNeverToNothing() {
        let desk = desk()
        desk.openRename("B")
        #expect(desk.page?.kind == .rename("B"))
        desk.rename("B", to: " Mine ")
        #expect(desk.page == nil)
        #expect(names == ["A", "Mine", "C"])
        desk.rename("B", to: "  ")
        desk.rename("gone", to: "X")
        #expect(names == ["A", "Mine", "C"] && stored() == names)
    }

    /// Nobody has chosen the first one yet, so it shows only because it is the first.
    @Test func theOneThatShowsStaysWhenItMoves() {
        let desk = desk()
        #expect(look.view == nil)
        desk.move(first, by: 1)
        #expect(names == ["B", "A", "C"] && shown == "A")
        desk.move("C", by: -2)
        #expect(names == ["C", "B", "A"] && shown == "A")
        desk.move("C", by: -1)
        #expect(names == ["C", "B", "A"] && stored() == names)
    }

    @Test func aCopyShowsBesideItsView() {
        let desk = desk()
        list.change { $0.change("B") { (settings: inout SessionListSettings) in settings.group = [.machine] } }
        desk.duplicate("B")
        #expect(names == ["A", "B", "B 2", "C"] && shown == "B 2" && stored() == names)
        #expect(SessionListSettings(json: list.views.views[2].settings).group == [.machine])
        desk.duplicate("gone")
        #expect(names.count == 4 && shown == "B 2")
    }

    @Test func deletingAsksFirst() {
        let desk = desk()
        desk.askToDelete("B")
        #expect(desk.leaving?.name == "B" && names.count == 3)
        desk.keep()
        #expect(desk.leaving == nil && names.count == 3)
        desk.askToDelete("B")
        // The screen may close the question before it tells of the yes.
        desk.keep()
        desk.delete("B")
        #expect(names == ["A", "C"] && shown == "A" && stored() == names)
        desk.delete("gone")
        #expect(names == ["A", "C"] && shown == "A")
    }

    @Test func afterTheOneThatShowsItsNeighbourDoes() {
        let desk = desk()
        desk.show("B")
        desk.delete("B")
        #expect(shown == "C", "it is where that one was")
        desk.delete("C")
        #expect(shown == "A", "there is none after it")
        desk.delete(first)
        #expect(names == ["A"] && shown == "A", "the last one stays")
        #expect(stored() == ["A"])
    }

    @Test func aFormShowsItsView() {
        let desk = desk()
        look.place = .now
        desk.openForm("C")
        #expect(desk.page?.kind == .form("C") && shown == "C" && look.place == .views)
        let page = desk.page
        desk.close()
        desk.openForm("C")
        #expect(desk.page?.id != page?.id)
    }

    @Test func aSwipeGoesNoFurtherThanTheEnds() {
        let desk = desk()
        desk.show(by: -1)
        #expect(shown == "A")
        desk.show(by: 1)
        desk.show(by: 1)
        desk.show(by: 1)
        #expect(shown == "C")
        desk.show(by: -1)
        #expect(shown == "B")
    }

    @Test func aTypeThatIsNotKnownIsRenamedAndCopiedAsItIs() {
        let desk = desk()
        list.change {
            $0.add(SavedView(json: json(#"{"id": "w", "name": "W", "type": "weather", "settings": [1], "x": 2}"#)))
        }
        desk.rename("w", to: "Rain")
        desk.duplicate("w")
        let copies = list.views.views.suffix(2).map(\.json)
        #expect(copies.first == json(#"{"id": "w", "name": "Rain", "type": "weather", "settings": [1], "x": 2}"#))
        #expect(copies.last?["settings"] == .list([.integer(1)]) && copies.last?["x"] == .integer(2))
        #expect(copies.last?.text("name") == "Rain 2")
    }

    // MARK: What cannot be stored

    /// Over a page nothing can be said, so it waits until that one is closed.
    @Test func saysOnceThatItCouldNotBeStored() throws {
        try FileManager.default.createDirectory(at: folder.url, withIntermediateDirectories: true)
        let newer = #"{"version": 9, "tabs": []}"#
        try Data(newer.utf8).write(to: file)
        let said = Said()
        let desk = desk(said)
        desk.move("C", by: -1)
        #expect(said.times == 1)
        desk.openForm("C")
        for _ in 1...3 { desk.change { $0["C"]?.settings["x"] = .integer(1) } }
        #expect(said.times == 1)
        desk.close()
        desk.pageClosed()
        desk.pageClosed()
        #expect(said.times == 2)
        #expect(names == ["A", "C", "B"], "it lasts until the app ends")
        #expect(try String(contentsOf: file, encoding: .utf8) == newer)
    }

    @Test func saysNothingWhenItIsStored() {
        let said = Said()
        let desk = desk(said)
        desk.openForm("C")
        desk.change { $0["C"]?.name = "D" }
        desk.close()
        desk.pageClosed()
        #expect(said.times == 0 && stored() == ["A", "B", "D"])
    }
}
