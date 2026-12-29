import Board
import Meaning
import SwiftUI
import Testing

@testable import HighRaven

@MainActor
@Suite struct ViewTests {
    private let folder = URL.temporaryDirectory.appending(path: UUID().uuidString)

    private final class Said { var messages: [String] = [] }

    private func parts(_ said: Said = Said()) -> BoardParts {
        BoardParts(
            board: SampleBoard(SampleBoard.busy),
            views: ViewList(file: folder.appending(path: "views.json"), first: Sample.firstViews),
            layouts: LayoutList(file: folder.appending(path: "layouts.json")),
            settings: AppSettings(file: folder.appending(path: "settings.json"))
        ) { said.messages.append($0) }
    }

    private func shown(_ parts: BoardParts) throws -> ShownView {
        ShownView(state: parts.board.state, view: try #require(parts.views.views["by-project"]), parts: parts)
    }

    @Test func aTypeIsStoredByTheNameOfTheDesktop() {
        #expect(ViewType.sessions.rawValue == SavedView.sessions)
        #expect(ViewType.counts.rawValue == SavedView.counts)
        #expect(ViewType.activity.rawValue == SavedView.activity)
        #expect(ViewType.notifications.rawValue == SavedView.notifications)
        #expect(ViewType.hours.rawValue == SavedView.hours)
        #expect(ViewType.usage.rawValue == SavedView.usage)
        #expect(ViewType.sessions.newSettings == SessionListSettings().json)
        #expect(ViewType.counts.newSettings == SessionCountsSettings().json)
        #expect(ViewType.notifications.newSettings == FeedSettings().json)
        #expect(ViewType.hours.newSettings == HoursSettings().json)
        #expect(ViewType.usage.newSettings == UsageSettings().json)
        #expect(SavedView(id: "a", name: "A", type: "weather").knownType == nil)
    }

    @Test func aViewWithoutANameGoesByItsType() {
        func name(_ name: String, _ type: String) -> String { SavedView(id: "a", name: name, type: type).shownName }
        #expect(name("Mine", "sessions") == "Mine")
        #expect(name(" ", "sessions") == "Sessions")
        #expect(name("", "weather") == "weather")
        #expect(name("", "") == "No name")
    }

    /// The form gets them once and changes them many times, also before it is drawn again.
    @Test func eachChangeOfTheFormStartsFromWhatIsStored() throws {
        let parts = parts()
        let settings = try shown(parts).settings(SessionListSettings.self)
        settings.wrappedValue.needsInputFirst = false
        settings.filter.wrappedValue.choose(.project, "example/shop", .only)
        parts.viewDesk.change {
            $0.change("by-project") { (other: inout SessionListSettings) in other.setCollapsed("project=a", true) }
        }
        settings.layout.wrappedValue = "calm"
        settings.group.wrappedValue = [.machine]
        // Three quick taps on "Hidden", and one more.
        for _ in 0..<4 { settings.archivedChoice.wrappedValue = settings.archivedChoice.wrappedValue.next }
        #expect(settings.wrappedValue.archivedChoice == .any)
        settings.archivedChoice.wrappedValue = settings.archivedChoice.wrappedValue.next

        let again = ViewList(file: folder.appending(path: "views.json"), first: [ViewList.nowView("none")])
        again.load()
        let read = SessionListSettings(json: try #require(again.views["by-project"]).settings)
        #expect(!read.needsInputFirst && read.filter.project.include == ["example/shop"])
        #expect(read.filter.state.exclude == ["ended"], "what it had")
        #expect(read.collapsed == ["project=a"] && read.layout == "calm" && read.group == [.machine])
        #expect(read.archived && read.onlyArchived)
        #expect(settings.wrappedValue == SessionListSettings(json: parts.views.views["by-project"]?.settings ?? [:]))
    }

    @Test func whatIsChosenHasTheNamesOfTheDesktop() {
        #expect(FilterPart.allCases.map(\.title) == ["Agent and work", "Project and machine"])
        #expect(FilterField.state.title == "Agent state" && FilterField.status.title == "Work status")
        #expect(GroupLevel.state.title == "Agent state" && GroupLevel.status.title == "Work status")
        #expect(SessionOrder.status.title == "Work status")
        #expect(FilterField.state.text(of: "needs_input", AttentionChoices()) == "Needs input")
        #expect(FilterField.state.text(of: "dreaming", AttentionChoices()) == "dreaming")
        #expect(FilterField.status.text(of: "pr_blocked", AttentionChoices()) == "PR blocked")
        #expect(FilterField.agent.text(of: "claude", AttentionChoices()) == "Claude Code")
        #expect(FilterField.project.text(of: "example/shop", AttentionChoices()) == "shop")
        #expect(FilterField.project.spoken(of: "example/shop", AttentionChoices()) == "example/shop")
        #expect(FilterField.project.spoken(of: "", AttentionChoices()) == "No project")
        #expect(FilterField.agent.spoken(of: "claude", AttentionChoices()) == "Claude Code")
        #expect(
            [FilterField.category, .project, .machine, .account, .agent].map { $0.text(of: "", AttentionChoices()) }
                == ["Uncategorized", "No project", "No machine", "No account", "No agent"])
        #expect(FilterField.attention.title == "Attention" && FilterField.switches.title == "Marked as")
        #expect(GroupLevel.attention.title == "Attention")
        let attention = SampleBoard.busy.data.attention
        #expect(attention.levels.map { FilterField.attention.text(of: $0.id, attention) } == attention.levels.map(\.name))
        #expect(FilterField.attention.text(of: "later_on", attention) == "Later on")
        #expect(attention.switches.map { FilterField.switches.text(of: $0.id, attention) } == ["Ongoing", "Favorite"])
        #expect(GroupLevel.text(nil, at: 0) == "No groups" && GroupLevel.text(nil, at: 1) == "No subgroups")
        #expect(GroupLevel.text(.machine, at: 0) == "Machine" && GroupLevel.text(.machine, at: 2) == "then Machine")
        #expect(SessionOrder.title.direction(reversed: true) == "Z to A")
        #expect(SessionOrder.start.direction(reversed: false) == "Newest first")
        #expect(SessionOrder.seconds.map(\.title) == ["Last activity", "Start", "Title"])
        #expect(FinishedPlace.allCases.map(\.title) == ["By their status", "First", "Last"])
    }

    /// A tap on a notice comes while the form or the settings of the board are open.
    @Test func aPageMakesRoomForASession() {
        let parts = parts()
        #expect(!parts.hasPage)
        parts.viewDesk.openForm("by-project")
        #expect(parts.hasPage)
        parts.open(SessionTarget("claude:search"))
        #expect(!parts.hasPage && parts.viewDesk.page == nil)
        parts.look.showsScreenSettings = true
        #expect(parts.hasPage)
        parts.open(SessionTarget("claude:search"))
        #expect(!parts.hasPage && !parts.look.showsScreenSettings)
        parts.viewDesk.askToDelete("by-project")
        #expect(parts.hasPage)
        parts.closePages()
        #expect(!parts.hasPage && parts.views.views["by-project"] != nil)
    }

    @Test func saysThatAChangeIsNotStored() throws {
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        try Data(#"{"version": 9}"#.utf8).write(to: folder.appending(path: "views.json"))
        let said = Said()
        let parts = parts(said)
        parts.views.load()
        parts.viewDesk.duplicate("by-project")
        #expect(said.messages.count == 1 && said.messages[0].hasPrefix("The change to your views could not be stored"))
    }
}
