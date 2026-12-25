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
        let list = ViewList(file: file ?? self.file, nowName: "Now", byProjectName: "By project")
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
    @Test func theFirstStartMakesNowAndByProject() throws {
        let list = loaded()
        #expect(list.views.views.map(\.name) == ["Now", "By project"])
        #expect(list.views.views.map(\.type) == ["sessions", "sessions"])
        #expect(try settings(list).filter.status.exclude == ["merged", "ended"])
        #expect(try settings(list).group == [.status] && settings(list).collapsed == ["status=idle"])
        let second = SessionListSettings(json: list.views.views[1].settings)
        #expect(second.filter.state.exclude == ["ended"] && second.group == [.project])
        #expect(second.needsInputFirst && second.order == .lastActivity)
        #expect(!FileManager.default.fileExists(atPath: file.path))
    }

    /// It took the place of a page of the app. Who deletes it does not get it again.
    @Test func whoHadViewsBeforeGetsNowOnce() throws {
        try write(#"{"version": 1, "views": [{"id": "a", "name": "Mine", "type": "sessions"}, {"id": "b"}]}"#)
        #expect(loaded().views.views.map(\.id) == ["now", "a", "b"])
        let list = loaded()
        #expect(list.views.views.map(\.id) == ["now", "a", "b"])
        #expect(list.change { $0.remove("now") })
        #expect(loaded().views.views.map(\.id) == ["a", "b"])
    }

    /// It stays without the second one when that one is deleted, or when the app is older than it.
    @Test func onlyANewInstallationHasTheActivityToo() throws {
        func names(also: SavedView? = ViewList.activityView("Activity")) -> [String] {
            let list = ViewList(file: file, nowName: "Now", byProjectName: "By project")
            list.load(also: also)
            return list.views.views.map { "\($0.name): \($0.type)" }
        }
        let all = ["Now: sessions", "By project: sessions", "Activity: activity"]
        #expect(names() == all)
        #expect(names(also: nil) == all, "the next start is not the first, and has paired by then")
        loaded().change { $0.remove("activity") }
        #expect(names() == ["Now: sessions", "By project: sessions"])
        try write("no JSON")
        #expect(names() == ["Now: sessions", "By project: sessions"])
        #expect(try written() == "no JSON")
    }

    @Test func keepsWhatIsCollapsed() throws {
        #expect(try fold(loaded(), "project=a"))
        #expect(try settings(loaded()).collapsed == ["status=idle", "project=a"])
        #expect(loaded().views.views.first?.name == "Now")
    }

    /// Another device can have written them, or an older version that did not know them has kept them.
    @Test func keepsTheLevelsAndSwitchesOfAFilter() throws {
        try write(
            """
            {"version": 1, "views": [{"id": "now", "name": "Mine", "type": "sessions", "settings":
              {"filter": {"attention": {"exclude": ["asleep"]}, "switches": {"include": ["starred"]}},
               "group": ["attention"]}}]}
            """)
        #expect(try settings(loaded()).group == [.attention])
        #expect(try fold(loaded(), "attention=asleep"))
        let again = try settings(loaded())
        #expect(again.filter.attention.exclude == ["asleep"] && again.filter.switches.include == ["starred"])
        #expect(again.group == [.attention] && again.collapsed == ["attention=asleep"])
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
        #expect(try settings(list).collapsed == ["status=idle", "project=a"])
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
        #expect(try settings(loaded()).collapsed == ["status=idle", "project=a"])
        #expect(try String(contentsOf: file.appendingPathExtension("broken"), encoding: .utf8) == broken)
    }

    /// The tabs go by their IDs.
    @Test func eachViewHasAnIdOfItsOwn() throws {
        try write(
            #"{"version": 1, "views": [{"id": "a", "name": "1"}, {"id": "a", "name": "2"}, {"name": "3"}, {}]}"#)
        let list = loaded()
        let views = list.views.views
        #expect(views.map(\.name) == ["Now", "1", "2", "3", ""])
        #expect(views[1].id == "a")
        #expect(Set(views.map(\.id)).subtracting([""]).count == 5)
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
        #expect(try settings(list).collapsed == ["status=idle", "project=a"])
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

    /// Once they were chosen on a page. They are read for the layouts that take their place.
    @Test func readsTheSymbolsOfAnOlderVersion() throws {
        #expect(loaded().symbols == SymbolLook())
        try write(#"{"version": 1, "state_as_circle": true, "status_as_square": false}"#)
        #expect(loaded().symbols == SymbolLook(state: true))
    }

    @Test func whatIsNotKnownIsKept() throws {
        try write(#"{"version": 2, "later": {"a": 1}, "state_as_circle": true, "board": {"wide": 1}}"#)
        #expect(loaded().change(board: onBoard))
        #expect(loaded().board == onBoard)
        #expect(
            jsonObject(of: try Data(contentsOf: file))
                == json(
                    """
                    {"version": 2, "later": {"a": 1}, "state_as_circle": true,
                     "board": {"wide": 1, "on": true, "keep_screen_on": false}}
                    """))
    }

    @Test func aDamagedFileIsAsNone() throws {
        try write("{")
        #expect(loaded().symbols == SymbolLook())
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
        #expect(look.shownView(of: views)?.name == "By project")
    }
}
