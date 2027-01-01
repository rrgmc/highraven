import Board
import Meaning
import SwiftUI
import Testing
import UIKit

@testable import HighRaven

extension WindowTests {
    @MainActor
    @Suite(.serialized) struct SessionMenuTests {
        private let board = SampleBoard(SampleBoard.busy)
        private let session: Session

        init() throws {
            session = try #require(SampleBoard.busy.data.session("claude:search"))
        }

        private func parts() -> BoardParts { Sample.now.parts(board) }

        // MARK: Texts

        private func text(_ change: SessionChange, _ answer: ChangeAnswer = .done, title: String? = nil) async throws
            -> String
        {
            board.changes = { _, _ in answer }
            // The board shows at once what was asked for.
            board.state.data.sessions = change == .archive(false) ? [session] : []
            board.state.data.attention = levels
            let marks = SessionMarks(board)
            var asked = session
            if let title { asked.title = title }
            marks.change(asked, change)
            try await waitUntil("it has ended") { marks.state.result != nil }
            return try #require(marks.state.result).text(board.state.data)
        }

        @Test func saysHowAChangeEnded() async throws {
            let ends: [(SessionChange, String)] = [
                (.archive(true), "Hidden"), (.archive(false), "No longer hidden"), (.setCategory(2), "Category Tools"),
                (.setCategory(0), "No category"), (.setCategory(nil), "The project’s category"),
                (.setAside("e1"), "Set aside"), (.setAside(nil), "Taken back"), (.setLevel("asleep"), "Asleep"),
                (.setLevel("usual"), "Usual"), (.setLevel("later_on"), "Later on"),
                (.setLevel("asleep", note: "The vendor"), "Note saved"),
                (.setLevel("asleep", note: ""), "Note removed"), (.setSwitch("starred", true), "Marked as Starred"),
                (.setSwitch("starred", false), "No longer marked as Starred"),
            ]
            for (change, end) in ends {
                #expect(try await text(change) == "\(end): Add a search field to the order list")
            }
            #expect(try await text(.archive(true), title: "") == "Hidden: (no title)")
            let long = try await text(.archive(true), title: String(repeating: "word ", count: 30))
            #expect(long.hasSuffix("word…") && long.count < 75)
        }

        @Test func saysWhyAChangeFailed() async throws {
            #expect(
                try await text(.archive(true), .noAnswer)
                    == "Home did not answer, so the change may not have been made.")
            #expect(try await text(.archive(true), .refused) == "Home did not take the change.")
            #expect(
                try await text(.setAside("e1"), .outdated)
                    == "It waits for something else by now: Add a search field to the order list")
            #expect(try await text(.setAside("e1"), .unknown) == "Home does not know this session any more.")
            #expect(try await text(.archive(true), .unknown) == "Home does not know this session any more.")
            #expect(
                try await text(.setCategory(2), .unknown)
                    == "Home does not know this session or this category any more.")
            #expect(LookAnswer.done.trouble("Home") == nil)
            #expect(LookAnswer.readOnly.trouble("Home") == "Home copies the pills from its primary. Change them there.")
            for answer in [LookAnswer.refused, .noAnswer] {
                #expect(answer.trouble("Home")?.hasPrefix("Home ") == true)
            }
        }

        @Test func onlyWhatNeedsMeCanBeSetAside() throws {
            #expect(session.asideChange == .setAside("e1"))
            var aside = session
            aside.status = SessionStatus(.setAside)
            #expect(aside.asideChange == .setAside(nil))
            #expect(try #require(SampleBoard.busy.data.session("claude:tests")).asideChange == nil)
        }

        @Test func saysWhyNothingCanBeChanged() {
            #expect(MenuOffer(SampleBoard.busy).whyNot(underWay: nil) == nil)
            #expect(MenuOffer(SampleBoard.busy).whyNot(underWay: .archive(true)) == "Hiding…")
            #expect(
                MenuOffer(SampleBoard.with(.closed)).whyNot(underWay: .archive(true))
                    == "Nothing can be changed while Home is not connected.")
        }

        // MARK: Levels and switches

        /// Of names that no app knows.
        private let levels = AttentionChoices(
            levels: [
                AttentionChoice(id: "loud", name: "Loud", about: "Tells of all.", icon: "lucide:bell-ring"),
                AttentionChoice(id: "usual", name: "Usual", icon: "lucide:bell", isDefault: true),
                AttentionChoice(id: "asleep", name: "Asleep", about: "Tells of nothing.", icon: "lucide:no-such-icon"),
            ], switches: [AttentionChoice(id: "starred", name: "Starred", about: "I like it.")])

        private func board(_ change: (inout Session) -> Void) -> Session {
            var session = session
            change(&session)
            board.state.data.attention = levels
            board.state.data.sessions = [session]
            return session
        }

        /// What is in the menu, on a page, as the system shows a menu apart from the app.
        private struct Items: View {
            let session: Session
            let parts: BoardParts
            var isLevels = false
            var isInDetails = false

            var body: some View {
                Form {
                    if isLevels {
                        LevelItems(session: session, parts: parts)
                    } else {
                        SessionMenuItems(session: session, parts: parts, isInDetails: isInDetails)
                    }
                }
                .environment(\.menuOffer, MenuOffer(parts.board.state))
            }
        }

        @Test func theMenuHasTheLevelsInOrderWithATick() async throws {
            let held = board { $0.attention = SessionAttention(level: "asleep", note: "The vendor") }
            let text = try await Spoken.text(of: Items(session: held, parts: parts(), isLevels: true))
            let places = ["Loud", "Usual", "Asleep", "Note…"].map { text.range(of: $0)?.lowerBound }
            #expect(places.allSatisfy { $0 != nil } && places.compactMap(\.self) == places.compactMap(\.self).sorted())
            #expect(text.contains("Tells of nothing.") && text.contains("The vendor"), "\(text)")
            // The value of what has a tick is 1, which VoiceOver says as "selected" in a menu.
            let marks = text.components(separatedBy: ", ").filter { $0 == "0" || $0 == "1" }
            #expect(marks == ["0", "0", "1"], "\(text)")
        }

        @Test func theMenuHasEachSwitchAndTheLevelThatIsSo() async throws {
            let starred = board { $0.switches = ["starred"] }
            let text = try await Spoken.text(of: Items(session: starred, parts: parts()))
            for part in ["Attention", "Usual", "Starred", "I like it."] { #expect(text.contains(part), "\(text)") }
            #expect(text.components(separatedBy: ", ").contains("1"), "\(text)")
        }

        @Test func onlyTheListsHideASession() async throws {
            let shown = board { $0.isArchived = false }
            #expect(try await Spoken.text(of: Items(session: shown, parts: parts())).contains("Hide"))
            let details = try await Spoken.text(of: Items(session: shown, parts: parts(), isInDetails: true))
            #expect(!details.contains("Hide") && details.contains("Category"), "\(details)")
            let hidden = board { $0.isArchived = true }
            #expect(try await Spoken.text(of: Items(session: hidden, parts: parts(), isInDetails: true)).contains("Unhide"))
        }

        // MARK: The note

        private func note(_ session: Session, before: String, _ state: BoardState? = nil) async throws -> String {
            let state = state ?? board.state
            let page = NavigationStack {
                NotePage(
                    session: session, before: before, attention: levels, offer: MenuOffer(state), underWay: nil
                ) { _ in }
            }
            return try await Spoken.text(of: page)
        }

        @Test func theNotePageSaysWhatItIsOf() async throws {
            let held = board { $0.attention = SessionAttention(level: "asleep", note: "The vendor") }
            let text = try await note(held, before: "The vendor")
            for part in [held.title, "Note", "The vendor", "the level Asleep.", "10 of 200 characters"] {
                #expect(text.contains(part), "\(text)")
            }
            // It ended while the page was open.
            let ended = try await note(board { _ in }, before: "The vendor")
            #expect(ended.contains("Its level has ended, and only a level has a note."), "\(ended)")
            let offline = try await note(held, before: "", SampleBoard.with(.closed))
            #expect(offline.contains("Nothing can be changed while Home is not connected."), "\(offline)")
        }

        // MARK: The title

        private func renamed(_ original: String = "Add a search field") -> Session {
            board { ($0.title, $0.isRenamed, $0.originalTitle) = ("The search", true, original) }
        }

        @Test func aSessionCanBeRenamedAndGetItsOwnTitleBack() async throws {
            let plain = try await Spoken.text(of: Items(session: board { _ in }, parts: parts()))
            #expect(plain.contains("Rename…") && !plain.contains("Restore Original Title"), "\(plain)")
            for isInDetails in [false, true] {
                let items = Items(session: renamed(), parts: parts(), isInDetails: isInDetails)
                let text = try await Spoken.text(of: items)
                for part in ["Rename…", "Restore Original Title", "Add a search field"] {
                    #expect(text.contains(part), "\(text)")
                }
            }
            // An old collector does not know the request.
            board.state.data.canRename = false
            let old = try await Spoken.text(of: Items(session: renamed(), parts: parts()))
            #expect(!old.contains("Rename…") && !old.contains("Restore Original Title"), "\(old)")
        }

        @Test func saysHowARenamingEnded() async throws {
            #expect(try await text(.setTitle("The search")) == "Renamed: The search")
            #expect(try await text(.setTitle(nil)) == "Original title restored: (no title)")
        }

        @Test func theTitlePageStartsWithTheTitle() async throws {
            func page(_ session: Session, _ state: BoardState? = nil) async throws -> String {
                let offer = MenuOffer(state ?? board.state)
                return try await Spoken.text(
                    of: NavigationStack {
                        TitlePage(session: session, before: session.title, offer: offer, underWay: nil) { _ in }
                    })
            }
            let text = try await page(renamed())
            for part in ["Rename the session", "The search", "10 of 80 characters", "Original title: Add a search field"] {
                #expect(text.contains(part), "\(text)")
            }
            #expect(!(try await page(board { _ in }).contains("Original title:")))
            let offline = try await page(renamed(), SampleBoard.with(.closed))
            #expect(offline.contains("Nothing can be changed while Home is not connected."), "\(offline)")
        }

        // MARK: Under an open menu

        private final class Menu: UIContextMenuInteraction {
            var isOpen = false
            override var menuAppearance: UIContextMenuInteraction.appearance { isOpen ? .rich : .unknown }
        }

        /// As on iPadOS 17, where it has a look also while it is closed.
        private final class MenuWithLook: UIContextMenuInteraction {
            override var menuAppearance: UIContextMenuInteraction.appearance { .rich }
        }

        private final class NoMenus: NSObject, UIContextMenuInteractionDelegate {
            func contextMenuInteraction(
                _ interaction: UIContextMenuInteraction, configurationForMenuAtLocation location: CGPoint
            ) -> UIContextMenuConfiguration? { nil }
        }

        /// As the system does it: the finger is lifted while the menu is open.
        @Test func aListHoldsStillUntilItsMenuCloses() async throws {
            let touch = Touch()
            let noMenus = NoMenus()
            let menu = Menu(delegate: noMenus)
            let window = UIWindow(frame: CGRect(x: 0, y: 0, width: 380, height: 700))
            let page = UIView(frame: window.bounds)
            page.addInteraction(menu)
            let list = UIScrollView(frame: window.bounds)
            page.addSubview(list)
            window.addSubview(page)
            list.addSubview(TouchWatch.WatchView(touch: touch))
            let watch = try #require(list.gestureRecognizers?.first { $0 is TouchWatch.Recognizer })

            watch.touchesBegan([], with: UIEvent())
            #expect(touch.isOn)
            menu.isOpen = true
            watch.reset()
            try await Task.sleep(for: .milliseconds(500))
            #expect(touch.isOn, "a card must not go away under its menu")
            menu.isOpen = false
            try await waitUntil("the list goes on") { !touch.isOn }
        }

        @Test func aListGoesOnWhereAClosedMenuHasALook() async throws {
            let touch = Touch()
            let noMenus = NoMenus()
            let scene = try #require(UIApplication.shared.connectedScenes.compactMap { $0 as? UIWindowScene }.first)
            let window = UIWindow(windowScene: scene)
            window.frame = CGRect(x: 0, y: 0, width: 380, height: 700)
            // Nothing is met in a hidden one.
            window.isHidden = false
            defer { window.isHidden = true }
            let page = UIView(frame: window.bounds)
            page.addInteraction(MenuWithLook(delegate: noMenus))
            let list = UIScrollView(frame: window.bounds)
            page.addSubview(list)
            window.addSubview(page)
            list.addSubview(TouchWatch.WatchView(touch: touch))
            let watch = try #require(list.gestureRecognizers?.first { $0 is TouchWatch.Recognizer })

            watch.touchesBegan([], with: UIEvent())
            watch.reset()
            try await waitUntil("the list goes on after a tap") { !touch.isOn }

            watch.touchesBegan([], with: UIEvent())
            let menu = UIView(frame: window.bounds)
            window.addSubview(menu)
            watch.reset()
            try await Task.sleep(for: .milliseconds(500))
            #expect(touch.isOn, "a card must not go away under its menu")
            menu.removeFromSuperview()
            try await waitUntil("the list goes on after the menu") { !touch.isOn }
        }

        /// Where `TouchWatch` looks for it: around the list, not in it.
        @Test func theMenusOfAListAreAroundIt() async throws {
            func views(in view: UIView) -> [UIView] { [view] + view.subviews.flatMap(views(in:)) }
            func hasMenus(_ view: UIView) -> Bool { view.interactions.contains { $0 is UIContextMenuInteraction } }
            func list(in window: UIWindow) -> UIView? {
                views(in: window).first { $0.gestureRecognizers?.contains { $0 is TouchWatch.Recognizer } == true }
            }
            try await inWindow(Shell(parts: parts())) { window in
                try await waitUntil("the list is there") { list(in: window) != nil }
                let shown = try #require(list(in: window))
                let around = sequence(first: shown, next: \.superview)
                try await waitUntil("it has menus") { around.contains(where: hasMenus) }
                #expect(!views(in: shown).dropFirst().contains(where: hasMenus))
            }
        }
    }
}
