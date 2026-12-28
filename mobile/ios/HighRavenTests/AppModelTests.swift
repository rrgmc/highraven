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
        // The way back leads to the view where one was.
        #expect(model.parts.look.view == "by-project")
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

    /// The session is forgotten after a while, and the view never.
    @Test func opensOnTheLastViewAlsoAfterALongTime() throws {
        let file = try storageFolder().appending(path: "look.json")
        defer { try? FileManager.default.removeItem(at: file) }
        LastLook(at: .now.adding(seconds: -86_400), view: "activity", session: SessionTarget("claude:1")).write(to: file)
        let model = AppModel()
        #expect(model.parts.look.view == "activity")
        #expect(model.parts.desk.open == nil)

        // The same when the app was there all the time.
        model.phaseChanged(to: .background)
        model.leftAt = .now.adding(seconds: -3600)
        model.phaseChanged(to: .active)
        #expect(model.parts.look.view == "activity")
    }

    /// A page that is only there again is no look at its session, and nothing else opens one by itself.
    @Test func onlyWhatTheUserOpensCountsAsSeen() async throws {
        let (first, second) = (
            SessionTarget("claude:1", of: SampleBoard.home.fingerprint),
            SessionTarget("claude:2", of: SampleBoard.home.fingerprint)
        )
        var told: [SessionTarget] = []
        let model = AppModel { told.append($0) }
        model.open(first)  // as a tap on its notification does
        model.phaseChanged(to: .background)
        var toldLater: [SessionTarget] = []
        let next = AppModel { toldLater.append($0) }
        #expect(next.parts.desk.open?.target == first)
        next.phaseChanged(to: .active)
        next.open(second)
        next.open(second)  // the tap on another notification of it
        next.parts.desk.close()
        next.phaseChanged(to: .background)
        try await waitUntil("it is told") { told.count >= 1 && toldLater.count >= 2 }
        #expect(told == [first])
        #expect(toldLater == [second, second])
    }

    @Test func aNewInstallationHasThreeViews() throws {
        try? FileManager.default.removeItem(at: try storageFolder().appending(path: "views.json"))
        #expect(AppModel().parts.views.views.views.map(\.name) == ["Now", "By project", "Activity"])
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
        #expect(model.parts.look.view == "by-project")
        #expect(model.sheet == nil)
        #expect(model.collectors.state == shown)

        // Which links are none is tested with `OpenedLink`.
        try open("highraven:archive/a", in: model)
        #expect(model.parts.desk.open?.target.sessionId == "claude:7")
        #expect(model.message == nil)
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
