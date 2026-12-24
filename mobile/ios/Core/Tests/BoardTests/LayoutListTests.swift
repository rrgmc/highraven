import Foundation
import Meaning
import TestSupport
import Testing

@testable import Board

/// The file of the session layouts, and how the views get theirs from what an older version stored.
@MainActor
@Suite struct LayoutListTests {
    private let folder = TestFolder()
    private var file: URL { folder.url.appending(path: "layouts.json") }
    private var viewFile: URL { folder.url.appending(path: "views.json") }
    private var settingsFile: URL { folder.url.appending(path: "settings.json") }

    private struct Choices {
        let layouts: LayoutList
        let views: ViewList

        /// The look of each view, by its name.
        @MainActor var looks: [String: SessionLook] {
            Dictionary(
                uniqueKeysWithValues: views.views.views.map {
                    ($0.name, layouts.layouts.used($0.settings.text("layout")).look)
                })
        }
    }

    /// As at a start of the app. `isPaired` is for one that had a collector already.
    private func start(isPaired: Bool = true, layouts: URL? = nil, views: URL? = nil) -> Choices {
        let layouts = LayoutList(file: layouts ?? file)
        let views = ViewList(file: views ?? viewFile, nowName: "Now", byProjectName: "By project")
        loadChoices(
            AppSettings(file: settingsFile), layouts, views, also: isPaired ? nil : ViewList.activityView("Activity"))
        return Choices(layouts: layouts, views: views)
    }

    private func write(_ text: String, to file: URL) throws {
        try FileManager.default.createDirectory(at: file.deletingLastPathComponent(), withIntermediateDirectories: true)
        try Data(text.utf8).write(to: file)
    }

    private func written(_ file: URL) throws -> String { try String(contentsOf: file, encoding: .utf8) }
    private func exists(_ file: URL) -> Bool { FileManager.default.fileExists(atPath: file.path) }

    /// Three views of an older version: one as in the whole app, and two with switches of their own.
    private let oldViews = """
        {"version": 1, "has_now": true, "views": [
          {"id": "a", "name": "Plain", "type": "sessions", "settings": {"group": ["status"]}},
          {"id": "b", "name": "Short", "type": "sessions", "settings": {"summaries": false, "tasks": false}},
          {"id": "c", "name": "Words", "type": "sessions", "settings": {"state_as_circle": false, "times": false}},
          {"id": "d", "name": "Feed", "type": "activity", "settings": {}}]}
        """
    private let oldSettings = #"{"version": 1, "state_as_circle": true}"#

    private func writeOldFiles() throws {
        try write(oldViews, to: viewFile)
        try write(oldSettings, to: settingsFile)
    }

    /// What the three looked like, and what a view that chooses nothing gets.
    private func looksAsBefore(_ choices: Choices) {
        let looks = choices.looks
        let inAll = changed(SessionLook()) { $0.state = .symbol }
        #expect(looks["Plain"] == inAll)
        #expect(looks["Short"] == changed(inAll) { ($0.summary, $0.progress) = (false, .hidden) })
        #expect(looks["Words"] == changed(SessionLook()) { $0.lastActivity = false })
        #expect(choices.layouts.layouts.standard.look == inAll)
        #expect(choices.layouts.layouts.own.map(\.name) == ["Plain", "Short", "Words"])
        #expect(choices.layouts.layouts.isConverted)
    }

    // MARK: The conversion

    @Test func eachViewLooksAsBefore() throws {
        try writeOldFiles()
        looksAsBefore(start())
        let (layouts, views) = (try written(file), try written(viewFile))
        looksAsBefore(start())
        #expect(try written(file) == layouts && written(viewFile) == views, "it happens once")
        for old in [#""summaries":false"#, #""state_as_circle":false"#] { #expect(views.contains(old)) }
        #expect(try written(settingsFile) == oldSettings)
    }

    /// The app can end after each of the three writes, and begins again with what is there.
    @Test(arguments: [1, 2]) func goesOnAfterAnInterruption(_ writes: Int) throws {
        try writeOldFiles()
        _ = start()
        var json = try #require(jsonObject(of: written(file)))
        json["converted"] = nil
        try write(json.jsonText, to: file)
        if writes == 1 { try write(oldViews, to: viewFile) }

        let again = start()
        looksAsBefore(again)
        #expect(again.layouts.layouts.own.map(\.id) == json.objects("layouts").map { $0.text("id") })
        looksAsBefore(start())
    }

    /// The same with a real failure: the layouts are written, and the views cannot be.
    @Test func goesOnWhenTheViewsCouldNotBeWritten() throws {
        try write(oldSettings, to: settingsFile)
        let locked = folder.url.appending(path: "locked/views.json")
        try write(oldViews, to: locked)
        let place = locked.deletingLastPathComponent().path
        try FileManager.default.setAttributes([.posixPermissions: 0o555], ofItemAtPath: place)
        let first = start(views: locked)
        try FileManager.default.setAttributes([.posixPermissions: 0o755], ofItemAtPath: place)
        #expect(!first.layouts.layouts.isConverted && first.layouts.layouts.own.count == 3)
        #expect(try written(locked) == oldViews)
        looksAsBefore(start(views: locked))
    }

    /// Else a stored view would name a layout that is not there, and would never look as before.
    @Test func leavesTheViewsAloneWhenTheLayoutsCouldNotBeWritten() throws {
        try writeOldFiles()
        try write("no folder", to: folder.url.appending(path: "full"))
        let first = start(layouts: folder.url.appending(path: "full/layouts.json"))
        #expect(!first.layouts.layouts.isConverted)
        #expect(try written(viewFile) == oldViews)
        looksAsBefore(start())
    }

    @Test(arguments: [
        "hello", #"{"version": 1, "views": [1]}"#, #"{"version": 9, "tabs": []}"#,
        #"{"version": 2, "has_now": true, "views": [{"id": "a", "type": "sessions", "settings": {"times": false}}]}"#,
    ])
    func convertsNothingWithViewsThatItDoesNotUnderstand(_ views: String) throws {
        try write(views, to: viewFile)
        try write(oldSettings, to: settingsFile)
        let choices = start()
        #expect(!exists(file) && !choices.layouts.layouts.isConverted)
        #expect(try written(viewFile) == views)
        #expect(choices.looks.values.allSatisfy { $0 == SessionLook() })
    }

    @Test(arguments: [
        "hello", "", "{}", #"{"version": 1, "layouts": [1]}"#, #"{"version": 2, "layouts": []}"#,
        #"{"version": 9, "looks": {}}"#,
    ])
    func convertsNothingWithLayoutsThatItDoesNotUnderstand(_ layouts: String) throws {
        try writeOldFiles()
        try write(layouts, to: file)
        let choices = start()
        #expect(try written(file) == layouts && written(viewFile) == oldViews)
        #expect(choices.looks.values.allSatisfy { $0 == SessionLook() })
    }

    @Test func aNewInstallationHasNothingToConvert() throws {
        let first = start(isPaired: false)
        #expect(first.layouts.layouts.isConverted && first.layouts.layouts.defaultId == "full")
        #expect(first.layouts.layouts.own.isEmpty)
        // It ended before the views were written.
        try FileManager.default.removeItem(at: viewFile)
        let next = start(isPaired: false)
        #expect(next.views.views.views.map(\.name) == ["Now", "By project", "Activity"])
        #expect(next.views.views.views.allSatisfy { $0.settings["layout"] == nil }, "they follow the default")
        #expect(start().views.views.json == next.views.views.json)
    }

    /// One that never wrote its views down has the first two, which looked as in the whole app.
    @Test func anOlderAppWithoutAFileOfViewsIsConvertedToo() throws {
        try write(oldSettings, to: settingsFile)
        let choices = start()
        #expect(choices.layouts.layouts.isConverted)
        #expect(Set(choices.looks.values) == [changed(SessionLook()) { $0.state = .symbol }])
        #expect(choices.layouts.layouts.own.map(\.name) == ["Now"])
    }

    /// An older version is installed again, and a view is added with it.
    @Test func aViewThatComesLaterFollowsTheDefault() throws {
        try writeOldFiles()
        start().views.change {
            $0.add(SavedView(id: "e", name: "Late", type: "sessions", settings: ["summaries": .bool(false)]))
        }
        let looks = start().looks
        #expect(looks["Late"] == looks["Plain"])
    }

    // MARK: The file

    @Test func aChangeIsThereAtTheNextStart() {
        #expect(
            start(isPaired: false).layouts.change {
                $0.add("x", name: "Mine", look: changed(SessionLook()) { $0.stripes = true })
                $0.setDefault("x")
            })
        let again = start().layouts.layouts
        #expect(again.standard.name == "Mine" && again.standard.look.stripes && again.isConverted)
    }

    @Test func keepsWhatOnlyANewerVersionKnows() throws {
        try write(
            """
            {"version": 1, "default": "x", "converted": true, "later": 1, "layouts": [
              {"id": "x", "name": "Mine", "icon": "star", "choices": {"pulls": "mine", "glow": 2, "title": "beside"}}]}
            """, to: file)
        let list = start().layouts
        #expect(list.layouts.standard.look == SessionLook())
        #expect(list.change { $0.setLook("x", changed(SessionLook()) { $0.summary = false }) })
        let text = try written(file)
        for kept in [
            #""later":1"#, #""icon":"star""#, #""pulls":"mine""#, #""glow":2"#, #""title":"beside""#,
            #""summary":false"#,
        ] {
            #expect(text.contains(kept), "\(kept)")
        }
    }

    @Test func aFileOfANewerVersionIsNeverWrittenOver() throws {
        let newer = #"{"version": 2, "default": "x", "layouts": [{"id": "x", "name": "Mine", "choices": {}}]}"#
        try write(newer, to: file)
        let list = start().layouts
        #expect(list.layouts == SessionLayouts())
        #expect(!list.change { $0.setDefault("calm") })
        #expect(list.layouts.defaultId == "calm", "it lasts until the app ends")
        #expect(try written(file) == newer)
    }

    /// The views have named their layouts since the first start, and one that follows the default stays so.
    @Test func aDamagedFileIsSetAsideAtTheFirstChange() throws {
        try write(
            #"{"version": 1, "has_now": true, "views": [{"id": "a", "type": "sessions", "settings": {"times": false}}]}"#,
            to: viewFile)
        try write("{", to: file)
        let list = start().layouts
        #expect(try written(file) == "{", "only looking changes nothing")
        #expect(list.change { $0.setDefault("calm") })
        #expect(try written(file.appendingPathExtension("broken")) == "{")
        let again = start()
        #expect(again.layouts.layouts.defaultId == "calm" && again.layouts.layouts.isConverted)
        #expect(again.views.views["a"]?.settings["layout"] == nil)
    }
}

@MainActor
@Suite struct LayoutDeskTests {
    private let folder = TestFolder()
    private final class Said { var times = 0 }

    private func desk(_ said: Said = Said()) -> (LayoutDesk, ViewList) {
        let views = ViewList(file: folder.url.appending(path: "views.json"), nowName: "Now", byProjectName: "A")
        let list = LayoutList(file: folder.url.appending(path: "layouts.json"))
        list.load()
        return (LayoutDesk(list, views: views) { said.times += 1 }, views)
    }

    @Test func aLayoutIsAddedCopiedChangedAndDeleted() throws {
        let (desk, views) = desk()
        let id = desk.add(name: "New layout")
        #expect(desk.layouts[id]?.look == SessionLook() && desk.uses(of: id) == 0 && desk.uses(of: "full") == 2)
        let viewDesk = ViewDesk(views, look: BoardLook()) {}
        viewDesk.choose(layout: id, for: "now")
        #expect(desk.uses(of: id) == 1 && desk.uses(of: "full") == 1)
        desk.setLook(id, changed(SessionLook()) { $0.summary = false })
        desk.rename(id, to: "Calm")
        desk.rename(id, to: " ")
        #expect(desk.layouts[id]?.name == "Calm 2")
        let copy = desk.duplicate(id)
        #expect(desk.layouts[copy]?.look.summary == false && desk.layouts[copy]?.name == "Calm 3")
        desk.setDefault(id)
        #expect(desk.uses(of: id) == 2)
        desk.delete(id)
        #expect(desk.layouts.standard.id == "full" && desk.uses(of: "full") == 2)
        viewDesk.choose(layout: "", for: "now")
        #expect(views.views["now"]?.settings["layout"] == nil)
    }

    /// Not once for each of the many choices.
    @Test func saysOnceThatItCouldNotBeStored() throws {
        try FileManager.default.createDirectory(at: folder.url, withIntermediateDirectories: true)
        try Data(#"{"version": 9}"#.utf8).write(to: folder.url.appending(path: "layouts.json"))
        let said = Said()
        let (desk, _) = desk(said)
        desk.setDefault("calm")
        desk.setDefault("compact")
        #expect(said.times == 1 && desk.layouts.standard.id == "compact")
    }
}
