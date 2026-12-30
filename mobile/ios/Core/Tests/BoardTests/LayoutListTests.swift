import Foundation
import Meaning
import TestSupport
import Testing

@testable import Board

/// The file of the session layouts.
@MainActor
@Suite struct LayoutListTests {
    private let folder = TestFolder()
    private var file: URL { folder.url.appending(path: "layouts.json") }

    /// As at a start of the app.
    private func loaded() -> LayoutList {
        let list = LayoutList(file: file)
        list.load()
        return list
    }

    private func write(_ text: String) throws {
        try FileManager.default.createDirectory(at: folder.url, withIntermediateDirectories: true)
        try Data(text.utf8).write(to: file)
    }

    private func written(_ file: URL) throws -> String { try String(contentsOf: file, encoding: .utf8) }

    @Test func aChangeIsThereAtTheNextStart() {
        #expect(
            loaded().change {
                $0.add("x", name: "Mine", look: changed(SessionLook()) { $0.summary = false })
                $0.setDefault("x")
                $0.rows.stripes = false
            })
        let again = loaded().layouts
        #expect(again.standard.name == "Mine" && !again.standard.look.summary && !again.rows.stripes)
    }

    @Test func keepsWhatOnlyANewerVersionKnows() throws {
        try write(
            """
            {"version": 1, "default": "x", "later": 1, "rows": {"spacing": "none", "font": "large"}, "layouts": [
              {"id": "x", "name": "Mine", "icon": "star", "choices": {"pulls": "mine", "glow": 2, "title": "beside"}}]}
            """)
        let list = loaded()
        #expect(list.layouts.standard.look == SessionLook())
        #expect(list.change { $0.setLook("x", changed(SessionLook()) { $0.summary = false }) })
        let text = try written(file)
        for kept in [
            #""later":1"#, #""icon":"star""#, #""pulls":"mine""#, #""glow":2"#, #""title":"beside""#,
            #""summary":false"#, #""spacing":"none""#, #""font":"large""#,
        ] {
            #expect(text.contains(kept), "\(kept)")
        }
    }

    @Test func aFileOfANewerVersionIsNeverWrittenOver() throws {
        let newer = #"{"version": 2, "default": "x", "layouts": [{"id": "x", "name": "Mine", "choices": {}}]}"#
        try write(newer)
        let list = loaded()
        #expect(list.layouts == SessionLayouts())
        #expect(!list.change { $0.setDefault("calm") })
        #expect(list.layouts.defaultId == "calm", "it lasts until the app ends")
        #expect(try written(file) == newer)
    }

    @Test(arguments: ["{", "", "{}", #"{"version": 1, "layouts": [1]}"#])
    func aDamagedFileIsSetAsideAtTheFirstChange(_ damaged: String) throws {
        try write(damaged)
        let list = loaded()
        #expect(list.layouts == SessionLayouts())
        #expect(try written(file) == damaged, "only looking changes nothing")
        #expect(list.change { $0.setDefault("calm") })
        #expect(try written(file.appendingPathExtension("broken")) == damaged)
        #expect(loaded().layouts.defaultId == "calm")
    }
}

@MainActor
@Suite struct LayoutDeskTests {
    private let folder = TestFolder()
    private final class Said { var times = 0 }

    private func desk(_ said: Said = Said()) -> (LayoutDesk, ViewList) {
        let views = ViewList(file: folder.url.appending(path: "views.json"), first: firstViews)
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

    @Test func theRowsOfAllListsAreChanged() {
        let (desk, _) = desk()
        #expect(desk.layouts.rows == RowsLook())
        let wide = changed(RowsLook()) { ($0.highlight, $0.spacing) = (.fades, .wide) }
        desk.setRows(wide)
        #expect(desk.layouts.rows == wide && desk.layouts.all == SessionLayouts().all)
        #expect(self.desk().0.layouts.rows == wide, "at the next start too")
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
