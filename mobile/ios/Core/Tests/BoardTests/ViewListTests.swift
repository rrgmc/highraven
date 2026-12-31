import Foundation
import Meaning
import TestSupport
import Testing

@testable import Board

@MainActor
@Suite struct ViewListTests {
    private let folder = TestFolder()
    private var file: URL { folder.url.appending(path: "views.json") }

    private func loaded(_ file: URL? = nil) -> ViewList {
        let list = ViewList(file: file ?? self.file, first: firstViews)
        list.load()
        return list
    }

    private func write(_ text: String) throws {
        try FileManager.default.createDirectory(at: folder.url, withIntermediateDirectories: true)
        try Data(text.utf8).write(to: file)
    }

    private func written() throws -> String { try String(contentsOf: file, encoding: .utf8) }

    private func settings(_ list: ViewList) throws -> SessionListSettings {
        SessionListSettings(json: try #require(list.views.views.first).settings)
    }

    private func fold(_ list: ViewList, _ path: String) throws -> Bool {
        let id = try #require(list.views.views.first).id
        return list.change { views in
            var settings = SessionListSettings(json: views[id]?.settings ?? [:])
            settings.setCollapsed(path, true)
            views[id]?.settings = settings.json
        }
    }

    /// Those of docs/mobile.md, "Views".
    @Test func theFirstStartHasNowAndByProject() throws {
        let list = loaded()
        #expect(list.views.views.map(\.name) == ["Now", "By project"])
        #expect(list.views.views.map(\.type) == ["sessions", "sessions"])
        #expect(try settings(list).filter.status.exclude == ["ended"])
        #expect(try settings(list).group == [.status] && settings(list).collapsed == ["status=finished", "status=idle"])
        let second = SessionListSettings(json: list.views.views[1].settings)
        #expect(second.filter.status.exclude == ["ended"] && second.group == [.project])
        #expect(second.needsInputFirst && second.order == .lastActivity)
        #expect([try settings(list), second].allSatisfy { $0.favoritesFirst && $0.heldLast })
        // So that a later version with other first views leaves these alone.
        #expect(loaded().views.json == list.views.json && FileManager.default.fileExists(atPath: file.path))
    }

    /// Until 1.15 they were written only once one was changed.
    @Test func theViewsOfAnAppThatWasUsedStayAsTheyWere() throws {
        let list = ViewList(file: file, first: firstViews)
        list.load(wasUsed: true)
        for view in [list, loaded()].flatMap(\.views.views) {
            let settings = SessionListSettings(json: view.settings)
            #expect(settings.needsInputFirst && !settings.favoritesFirst && !settings.heldLast)
            #expect(settings.filter.status.exclude == ["ended"])
        }
    }

    @Test func aListThatSaysNothingOfTheNewChoicesHasNone() throws {
        try write(#"{"version": 1, "views": [{"id": "a", "name": "Mine", "type": "sessions", "settings": {}}]}"#)
        let mine = try settings(loaded())
        #expect(!mine.favoritesFirst && !mine.heldLast && mine.filter == SessionFilter())
    }

    @Test func keepsWhatOnlyANewerVersionKnows() throws {
        try write(
            """
            {"version": 2, "more": 1, "views": [
              {"id": "a", "name": "Mine", "type": "sessions", "colour": "red",
               "settings": {"group": ["machine"], "wide": true}},
              {"id": "b", "name": "Later", "type": "something", "settings": {"x": 1}}]}
            """)
        #expect(try fold(loaded(), "machine=desk"))
        let text = try written()
        for kept in [
            #""more":1"#, #""version":2"#, #""colour":"red""#, #""wide":true"#, #""something""#, #""x":1"#,
            "machine=desk",
        ] {
            #expect(text.contains(kept), "\(kept)")
        }
    }

    /// A newer version finds its views again.
    @Test func aFileOfANewerVersionThatIsNotUnderstoodIsNotWrittenOver() throws {
        let newer = #"{"version": 3, "tabs": {"a": {"name": "Mine"}}}"#
        try write(newer)
        let list = loaded()
        #expect(list.views.views.first?.name == "Now")
        #expect(try !fold(list, "project=a"))
        #expect(try settings(list).collapsed == ["status=finished", "status=idle", "project=a"])
        #expect(try written() == newer)
    }

    /// Else no change would ever be stored again.
    @Test(arguments: [
        "hello", "", "[1]", "{}", #"{"version": 1, "views": []}"#, #"{"version": 1, "views": [1, {"id": "a"}]}"#,
    ])
    func aBrokenFileIsSetAside(_ broken: String) throws {
        try write("older")
        try FileManager.default.moveItem(at: file, to: file.appendingPathExtension("broken"))
        try write(broken)
        let list = loaded()
        #expect(list.views.views.first?.name == "Now")
        #expect(try written() == broken, "only looking changes nothing")
        #expect(try fold(list, "project=a"))
        #expect(try settings(loaded()).collapsed == ["status=finished", "status=idle", "project=a"])
        #expect(try String(contentsOf: file.appendingPathExtension("broken"), encoding: .utf8) == broken)
    }

    /// The tabs go by their IDs.
    @Test func eachViewHasAnIdOfItsOwn() throws {
        try write(
            #"{"version": 1, "views": [{"id": "a", "name": "1"}, {"id": "a", "name": "2"}, {"name": "3"}, {}]}"#)
        let list = loaded()
        let views = list.views.views
        #expect(views.map(\.name) == ["1", "2", "3", ""])
        #expect(views[0].id == "a")
        #expect(Set(views.map(\.id)).subtracting([""]).count == 4)
        #expect(list.change { $0.remove("a") })
        #expect(loaded().views.views.map(\.id) == views.map(\.id).filter { $0 != "a" })
    }

    @Test func theLastViewStays() {
        let list = loaded()
        #expect(list.change { $0 = SavedViews() })
        #expect(list.views.views.first?.name == "Now")
        #expect(loaded().views.views.first?.name == "Now")
    }

    @Test func saysWhenItCannotBeStored() throws {
        try write("no folder")
        let list = loaded(file.appending(path: "views.json"))
        #expect(try !fold(list, "project=a"))
        #expect(try settings(list).collapsed == ["status=finished", "status=idle", "project=a"])
    }
}

@MainActor
@Suite struct AppSettingsTests {
    private let folder = TestFolder()
    private var file: URL { folder.url.appending(path: "settings.json") }

    private func loaded(_ file: URL? = nil) -> AppSettings {
        let settings = AppSettings(file: file ?? self.file)
        settings.load()
        return settings
    }

    private func write(_ text: String) throws {
        try FileManager.default.createDirectory(at: folder.url, withIntermediateDirectories: true)
        try Data(text.utf8).write(to: file)
    }

    private let onBoard = changed(BoardChoice()) { $0.isOn = true }

    @Test func aDamagedFileIsAsNone() throws {
        try write("{")
        #expect(loaded().board == BoardChoice())
    }

    @Test func theTextSizeFollowsTheSystemUntilOneIsChosen() throws {
        #expect(loaded().textSize == nil)
        for size in TextSize.allCases {
            #expect(loaded().change(textSize: size))
            #expect(loaded().textSize == size)
        }
        loaded().change(board: onBoard)
        #expect(loaded().textSize == .percent160, "another choice leaves it")
        loaded().change(textSize: nil)
        #expect(loaded().textSize == nil && loaded().board == onBoard)
        try write(#"{"text_percent": 5}"#)
        #expect(loaded().textSize == nil, "a size that is not known")
    }

    @Test func aChangeThatCannotBeWrittenLastsUntilTheEnd() throws {
        try write("no folder")
        let settings = loaded(file.appending(path: "settings.json"))
        #expect(!settings.change(board: onBoard))
        #expect(settings.board == onBoard)
    }
}

@MainActor
@Suite struct BoardLookTests {
    private let folder = TestFolder()
    private var file: URL { folder.url.appending(path: "look.json") }
    private let at = time("2026-12-01T12:00:00Z")

    @Test func whereOneWasIsKept() {
        #expect(LastLook(file: file) == nil)
        for look in [
            LastLook(at: at),
            LastLook(at: at, view: "by-project", session: SessionTarget("claude:1")),
            LastLook(at: at, session: SessionTarget("claude:1", of: fingerprint("3"))),
        ] {
            look.write(to: file)
            #expect(LastLook(file: file) == look)
        }
    }

    @Test func itIsForgottenAfterTenMinutes() {
        let look = LastLook(at: at)
        #expect(look.isRecent(at))
        #expect(look.isRecent(at.adding(seconds: 600)))
        #expect(!look.isRecent(at.adding(seconds: 601)))
        // The clock was set back.
        #expect(!look.isRecent(at.adding(seconds: -5)))
    }

    @Test func aViewThatIsGoneGivesWayToTheFirst() {
        let views = SavedViews([ViewList.byProjectView("By project"), SavedView(id: "b", name: "B", type: "sessions")])
        let look = BoardLook()
        #expect(look.shownView(of: views)?.name == "By project")
        look.view = "b"
        #expect(look.shownView(of: views)?.name == "B")
        look.view = "gone"
        #expect(look.shownView(of: views)?.name == "By project")
        look.view = "b"
        look.reset()
        #expect(look.shownView(of: views)?.name == "B")
    }
}
