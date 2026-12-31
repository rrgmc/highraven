import Board
import Meaning
import SwiftUI
import Testing
import UIKit

@testable import HighRaven

extension WindowTests {
    /// The pages of the session layouts, and where a view chooses one, as VoiceOver says them.
    @MainActor
    @Suite(.serialized) struct LayoutPageTests {
        private let parts: BoardParts
        private var desk: LayoutDesk { parts.layouts }
        private let mine: String

        init() {
            parts = Sample.now.parts(SampleBoard.busy)
            mine = parts.layouts.add(name: "Mine")
        }

        private func page(_ id: String, width: Double = 390, height: Double = 2400) async throws -> String {
            let page = NavigationStack { LayoutPage(id: id, desk: desk, opened: .constant(id)) }
            return try await Spoken.text(of: page, width: width, height: height)
        }

        @Test func thePreviewStaysInSightWhereThereIsRoom() {
            func place(_ width: Double, isLow: Bool = false, hasLargeText: Bool = false) -> LayoutPage.Place {
                LayoutPage.Place(width: width, isLow: isLow, hasLargeText: hasLargeText)
            }
            #expect(place(402) == .above && place(580) == .above)
            #expect(place(704) == .beside && place(1180) == .beside)
            #expect(place(874, isLow: true) == .inTheList)
            #expect(place(402, hasLargeText: true) == .inTheList && place(1180, hasLargeText: true) == .inTheList)
        }

        @Test(arguments: [390.0, 1024]) func aPageHasTheNameThePreviewAndEveryChoice(_ width: Double) async throws {
            let text = try await page(mine, width: width)
            for part in [
                "Mine", "No view uses this layout.", "Preview", "Fix the login button on phones",
                "Dark theme for the blog",
                "Status and title", "Title, On its own line", "Pills", "Project’s place, With the other pills",
                "Project: Name", "Account: Icon",
                "Agent: Hidden", "Machine: Name",
                "A pill is left out when the list is grouped by it.", "Work", "Progress, On a line of its own",
                "Wide progress bars",
                "Branches, One line", "Pull requests, With their checks", "Context size, Always", "Summary",
                "Last activity", "Make it the default", "Duplicate", "Delete…",
            ] {
                #expect(text.contains(part), "\(part) in \(text)")
            }
            #expect(!text.contains("It is built in"))
            // These are of all lists.
            for part in ["Space", "Highlight", "Shade"] { #expect(!text.contains(part), "\(part) in \(text)") }
        }

        /// The whole name of what is only a symbol or an icon, and the question and the failure whatever is hidden.
        @Test func thePreviewIsSpokenAsTheListIs() async throws {
            var look = SessionLook()
            look.status = .symbol
            look.status = .symbol
            look.machine = .icon
            look.branches = .upTo2
            let text = try await Spoken.text(of: LayoutPreview(look: look, rows: RowsLook()), height: 900)
            for part in [
                "Needs you", "Account: work", "Machine: air", "Finished", "#41 conflict",
                "and 5 more, 2 with a problem",
            ] {
                #expect(text.contains(part), "\(part) in \(text)")
            }
            (look.project, look.account) = (.hidden, .hidden)
            look.branches = .hidden
            look.pulls = .hidden
            let less = try await Spoken.text(of: LayoutPreview(look: look, rows: RowsLook()), height: 900)
            #expect(!less.contains("#41") && !less.contains("Project:"), "\(less)")
            #expect(!less.contains("Account:"), "\(less)")
            #expect(less.contains("Should I change it?") && less.contains("5-hour limit, resets at 13:35"), "\(less)")
        }

        @Test func aBuiltInOneIsChangedAndReset() async throws {
            let text = try await page("compact")
            #expect(text.contains("As many sessions as fit. It is built in, so it keeps its name."), "\(text)")
            #expect(text.contains("Duplicate") && text.contains("Make it the default"))
            #expect(!text.contains("Delete…") && !text.contains("Reset…"))
            desk.setLook("compact", SessionLook())
            #expect(try await page("compact").contains("Reset…"))
            let changed = try await Spoken.text(of: NavigationStack { LayoutsPage(desk: desk) }, height: 1400)
            #expect(changed.contains("Compact, As many sessions as fit · not used · changed"), "\(changed)")
            desk.reset("compact")
            #expect(try await !page("compact").contains("Reset…"))
            #expect(try await page("full").contains("This is the default"))
        }

        @Test func thePageOfAllSaysWhichIsTheDefaultAndHowManyViewsUseEach() async throws {
            parts.viewDesk.choose(layout: mine, for: "now")
            let text = try await Spoken.text(of: NavigationStack { LayoutsPage(desk: desk) }, height: 1400)
            for part in [
                "Default layout", "Full, Everything · 1 view, Default", "Compact, As many sessions as fit · not used",
                "Mine, 1 view", "Add a layout",
            ] {
                #expect(text.contains(part), "\(part) in \(text)")
            }
        }

        @Test(arguments: [390.0, 1024]) func theFormOfAViewHasItsLayoutAndThePreview(_ width: Double) async throws {
            func form() async throws -> String {
                let view = try #require(parts.views.views["now"])
                let shown = ShownView(state: parts.board.state, view: view, parts: parts)
                return try await Spoken.text(
                    of: NavigationStack { ViewType.sessions.form(shown, start: .own) }, width: width, height: 2000)
            }
            let followed = try await form()
            for part in ["Layout, Default (Full)", "Session layouts", "Preview", "Fix the login button on phones"] {
                #expect(followed.contains(part), "\(part) in \(followed)")
            }
            parts.viewDesk.choose(layout: mine, for: "now")
            #expect(try await form().contains("Layout, Mine"))
            // The one that it names is gone.
            desk.delete(mine)
            #expect(try await form().contains("Layout, Default (Full)"))
        }

        /// In each view that uses it, and in one that follows the default when it is that.
        @Test func aChangeShowsInEveryViewThatUsesTheLayout() async throws {
            func list(_ view: String) async throws -> String {
                parts.look.view = view
                return try await Spoken.text(of: Shell(parts: parts), height: 3000)
            }
            let summary = "Three agents read a third"
            parts.viewDesk.choose(layout: mine, for: "now")
            for view in ["now", "by-project"] { #expect(try await list(view).contains(summary)) }
            var look = SessionLook()
            (look.summary, look.progress) = (false, .hidden)
            desk.setLook(mine, look)
            #expect(try await !list("now").contains(summary))
            #expect(try await list("by-project").contains(summary))
            desk.setDefault(mine)
            #expect(try await !list("by-project").contains(summary))
        }

        /// Every line of the desktop's branches is not offered here. It stays in the file until another is chosen.
        @Test func aLayoutOffersWhatAPhoneHasRoomFor() {
            #expect(
                SessionLook.BranchesShown.allCases.map(\.title)
                    == ["One line", "Up to 1", "Up to 2", "Up to 3", "Up to 5", "Hidden"])
            #expect(SessionLook.Title.allCases.map(\.title) == ["On its own line", "Beside the status"])
            #expect(
                SessionLook.ProjectPlace.allCases.map(\.title)
                    == ["With the other pills", "Also a picture at the left", "After the title"])
        }

        /// A label would leave the title too little room. Its place comes back with the circle.
        @Test func onlyACircleHasTheTitleBesideIt() async throws {
            var look = SessionLook()
            (look.status, look.title) = (.symbol, .beside)
            desk.setLook(mine, look)
            #expect(try await page(mine).contains("Title, Beside the status"))
            look.status = .label
            desk.setLook(mine, look)
            #expect(try await page(mine).contains("Title, On its own line"))
            #expect(desk.layouts[mine]?.look.title == .beside)
        }

        @Test func thePageOfAllHasTheRowsOfAllLists() async throws {
            func text() async throws -> String {
                try await Spoken.text(of: NavigationStack { LayoutsPage(desk: desk) }, height: 1400)
            }
            let first = try await text()
            for part in [
                "All lists",
                "Highlight the last active session, Off, Space between sessions, Small, "
                    + "Shade every other session",
                "Color sessions that need you",
                "A view sorted by last activity never shows the highlight.",
            ] {
                #expect(first.contains(part), "\(part) in \(first)")
            }
            desk.setRows(changed { ($0.highlight, $0.spacing) = (.fades, .wide) })
            let then = try await text()
            for part in ["Highlight the last active session, For 15 seconds", "Space between sessions, Large"] {
                #expect(then.contains(part), "\(part) in \(then)")
            }
        }

        private func changed(_ change: (inout RowsLook) -> Void) -> RowsLook {
            var rows = RowsLook()
            change(&rows)
            return rows
        }

        /// Whatever its layout, while it is on the screen.
        @Test func aChangeOfTheRowsShowsInEveryView() async throws {
            parts.viewDesk.choose(layout: mine, for: "now")
            let title = "Share the database"
            for view in ["now", "by-project"] {
                desk.setRows(RowsLook())
                parts.look.view = view
                try await inWindow(Shell(parts: parts), height: 3000) { window in
                    @MainActor func height() -> Double {
                        Double(Spoken.element(title, in: window)?.accessibilityFrame.height ?? 0)
                    }
                    try await waitUntil("the list is there: \(Spoken.text(in: window))") { height() > 0 }
                    let tight = height()
                    desk.setRows(changed { $0.spacing = .wide })
                    try await waitUntil("\(view) has more space") { abs(height() - tight - 16) < 1 }
                }
            }
        }

        @Test func thePreviewFollowsTheRowsOfAllLists() throws {
            func picture(_ rows: RowsLook) throws -> Data {
                let preview = LayoutPreview(look: SessionLook(), rows: rows).frame(width: 390).background(.white)
                return try #require(ImageRenderer(content: preview).uiImage?.pngData())
            }
            let first = try picture(RowsLook())
            #expect(try picture(RowsLook()) == first)
            #expect(try picture(changed { $0.spacing = .medium }) != first)
            #expect(try picture(changed { $0.stripes = false }) != first)
            #expect(try picture(changed { $0.edges = false }) != first)
            #expect(try picture(changed { $0.highlight = .stays }) != first)
        }

        @Test func theQuestionBeforeItIsDeletedSaysWhatBecomesOfItsViews() throws {
            let layout = try #require(desk.layouts[mine])
            #expect(layout.leavingText(0, isDefault: false).hasPrefix("No view uses it."))
            #expect(layout.leavingText(1, isDefault: false).hasPrefix("The view that uses it follows the default"))
            #expect(layout.leavingText(3, isDefault: false).hasPrefix("The 3 views that use it follow the default"))
            #expect(layout.leavingText(2, isDefault: true).contains("Full takes its place, also in 2 views."))
            #expect(layout.useText(2) == "2 views use this layout. A change shows in all of them.")
        }
    }
}
