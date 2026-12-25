import Board
import Foundation
import Meaning
import SwiftUI
import Testing

@testable import HighRaven

@MainActor
struct AppModelTests {
    private let link =
        "highraven:pair?v=1&host=192.0.2.10&port=47611&name=Home&key=" + String(repeating: "0123456789abcdef", count: 4)

    @Test func aLinkOffersItsCollectorAlsoWhileAnotherSheetIsOpen() throws {
        let model = AppModel()
        model.sheet = .collectors
        model.open(try #require(URL(string: link)))
        // SwiftUI says that the collectors have closed once pairing takes their place.
        model.sheetClosed()
        #expect(model.sheet == .pair)
        #expect(model.offered?.name == "Home")

        model.sheet = nil
        model.sheetClosed()
        #expect(model.offered == nil)
    }

    @Test func aSessionOpensOverWhateverShows() {
        let model = AppModel()
        model.sheet = .collectors
        model.parts.look.view = "by-project"
        model.parts.look.search = "map"
        let target = SessionTarget("claude:1", of: SampleBoard.home.fingerprint)
        model.open(target)
        #expect(model.sheet == nil)
        #expect(model.parts.desk.open?.target == target)
        // The way back leads to the first view.
        #expect(model.parts.look.view == nil)
        #expect(model.parts.look.search == "")
    }

    @Test func comesBackToWhereOneWas() {
        let model = AppModel()
        model.phaseChanged(to: .active)
        model.open(SessionTarget("claude:1", of: SampleBoard.home.fingerprint))
        model.parts.look.view = "by-project"
        model.phaseChanged(to: .background)
        model.phaseChanged(to: .active)
        #expect(model.parts.look.view == "by-project")
        #expect(model.parts.desk.open?.target.sessionId == "claude:1")

        // Another start, as after the system ended the app.
        model.phaseChanged(to: .background)
        let next = AppModel()
        #expect(next.parts.look.view == "by-project")
        #expect(next.parts.desk.open?.target.sessionId == "claude:1")

        next.parts.look.view = nil
        next.parts.desk.close()
        next.phaseChanged(to: .background)
        #expect(AppModel().parts.desk.open == nil)
    }

    /// The app that has a collector keeps the views that it has.
    @Test func onlyANewInstallationHasTheActivityToo() throws {
        let file = try storageFolder().appending(path: "views.json")
        try? FileManager.default.removeItem(at: file)
        defer { try? FileManager.default.removeItem(at: file) }
        #expect(AppModel().parts.views.views.views.map(\.type) == ["sessions", "sessions", "activity"])
        try FileManager.default.removeItem(at: file)

        let model = AppModel()
        // It may have written them already.
        try? FileManager.default.removeItem(at: file)
        let home = NewlyPaired(
            fingerprint: SampleBoard.home.fingerprint, name: "Home",
            addresses: [Address(host: "192.0.2.10", port: 47611)], token: Token("hrv_sample"))
        try model.collectors.add(home)
        defer { try? model.collectors.remove(home.fingerprint) }
        #expect(AppModel().parts.views.views.views.map(\.type) == ["sessions", "sessions"])
    }

    /// The first start after an update. The files are those of the app that this runs in.
    @Test func theSwitchesOfAnOlderVersionBecomeLayouts() throws {
        let folder = try storageFolder()
        let names = ["views.json", "settings.json", "layouts.json"]
        func removeAll() { for name in names { try? FileManager.default.removeItem(at: folder.appending(path: name)) } }
        removeAll()
        defer { removeAll() }
        try Data(
            #"""
            {"version": 1, "has_now": true, "views": [
              {"id": "a", "name": "Short", "type": "sessions", "settings": {"summaries": false}}]}
            """#.utf8
        ).write(to: folder.appending(path: "views.json"))
        try Data(#"{"version": 1, "status_as_square": true}"#.utf8).write(to: folder.appending(path: "settings.json"))
        for _ in 1...2 {
            let layouts = AppModel().parts.layouts
            #expect(layouts.layouts.own.map(\.name) == ["Short", "From Settings"])
            #expect(layouts.layouts.standard.look.status == .symbol && layouts.layouts.standard.look.summary)
            #expect(layouts.uses(of: layouts.layouts.own[0].id) == 1)
        }
    }

    private func open(_ link: String, in model: AppModel) throws { model.open(try #require(URL(string: link))) }

    @Test func theLinkOfASessionOnlyOpensItsDetails() throws {
        let model = AppModel()
        let home = NewlyPaired(
            fingerprint: SampleBoard.home.fingerprint, name: "Home",
            addresses: [Address(host: "192.0.2.10", port: 47611)], token: Token("hrv_sample"))
        try model.collectors.add(home)
        defer { try? model.collectors.remove(home.fingerprint) }
        let shown = model.collectors.state
        model.sheet = .collectors
        model.parts.look.view = "by-project"
        try open("highraven:session/claude%3A7", in: model)
        // Of the collector that shows now, also when another one shows later.
        #expect(model.parts.desk.open?.target == SessionTarget("claude:7", of: shown.shown?.fingerprint))
        #expect(model.parts.look.view == nil)
        #expect(model.sheet == nil)
        #expect(model.collectors.state == shown)

        for bad in ["highraven:session/", "highraven:session/a%0Ab", "highraven:session/..", "highraven:archive/a"] {
            try open(bad, in: model)
            #expect(model.parts.desk.open?.target.sessionId == "claude:7")
            #expect(model.message == nil)
        }
        model.parts.desk.close()
    }

    @Test func withoutACollectorTheLinkOfASessionSaysSo() throws {
        let model = AppModel()
        model.parts.desk.close()
        try #require(model.collectors.state.all.isEmpty)
        try open("highraven:session/claude:7", in: model)
        #expect(model.parts.desk.open == nil)
        #expect(model.message?.contains("not paired") == true)
    }

    /// Only when it comes to the front, and never in these tests: the scheme says so to the app.
    @Test func asksForUpdatesWhenItIsOpened() async throws {
        let file = URL.temporaryDirectory.appending(path: "\(UUID().uuidString).json")
        defer { try? FileManager.default.removeItem(at: file) }
        var asked = 0
        let updates = Updates(file: file, current: "1.3.0") {
            asked += 1
            return #"{"schema": 1, "version": "1.4.0", "url": "https://example.com/r", "assets": {"ios": {}}}"#
        }
        let model = AppModel(updates: updates)
        model.phaseChanged(to: .background)
        model.phaseChanged(to: .inactive)
        try await Task.sleep(for: .milliseconds(100))
        #expect(asked == 0)
        model.phaseChanged(to: .active)
        for _ in 1...6000 where !updates.state.isNews { try await Task.sleep(for: .milliseconds(5)) }
        #expect(asked == 1)
        #expect(updates.state.isNews)

        // Nothing else may be over the board.
        #expect(model.showsOnlyTheBoard)
        model.sheet = .collectors
        #expect(!model.showsOnlyTheBoard)
        model.sheet = nil
        model.message = "Something"
        #expect(!model.showsOnlyTheBoard)

        #expect(AppModel().updates.state.current == Updates.unversioned)
    }

    /// A tap can come just before the system says that the app is in front.
    @Test func aTapAfterALongTimeStillOpensItsSession() {
        let model = AppModel()
        model.phaseChanged(to: .background)
        model.leftAt = .now.adding(seconds: -3600)
        model.open(SessionTarget("claude:1", of: SampleBoard.home.fingerprint))
        model.phaseChanged(to: .active)
        #expect(model.parts.desk.open?.target.sessionId == "claude:1")
        // And without one the app begins anew.
        model.leftAt = .now.adding(seconds: -3600)
        model.phaseChanged(to: .active)
        #expect(model.parts.desk.open == nil)
    }
}
