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

        private func parts() -> BoardParts {
            let folder = URL.temporaryDirectory.appending(path: UUID().uuidString)
            return BoardParts(
                board: board,
                views: ViewList(
                    file: folder.appending(path: "views.json"), nowName: "Now", byProjectName: "By project"),
                layouts: LayoutList(file: folder.appending(path: "layouts.json")),
                settings: AppSettings(file: folder.appending(path: "settings.json")))
        }

        private func waitUntil(_ what: Comment, _ isIt: () -> Bool) async throws {
            let end = ContinuousClock.now + .seconds(30)
            while !isIt() {
                try #require(ContinuousClock.now < end, what)
                try await Task.sleep(for: .milliseconds(10))
            }
        }

        // MARK: Texts

        private func text(_ change: SessionChange, _ answer: ChangeAnswer = .done, title: String? = nil) async throws
            -> String
        {
            board.changes = { _, _ in answer }
            // The board shows at once what was asked for.
            board.state.data.sessions = []
            let marks = SessionMarks(board)
            var asked = session
            if let title { asked.title = title }
            marks.change(asked, change)
            try await waitUntil("it has ended") { marks.state.result != nil }
            return try #require(marks.state.result).text(SampleBoard.busy.data)
        }

        @Test func saysHowAChangeEnded() async throws {
            #expect(try await text(.archive(true)) == "Archived: Add a search field to the order list")
            #expect(try await text(.setCategory(2)) == "Category Tools: Add a search field to the order list")
            #expect(try await text(.setCategory(0)) == "No category: Add a search field to the order list")
            #expect(try await text(.setCategory(nil)) == "The project’s category: Add a search field to the order list")
            #expect(try await text(.setAside("e1")) == "Set aside: Add a search field to the order list")
            #expect(try await text(.setAside(nil)) == "Taken back: Add a search field to the order list")
            #expect(try await text(.archive(true), title: "") == "Archived: (no title)")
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
            for answer in [LookAnswer.tooOld, .refused, .noAnswer] {
                #expect(answer.trouble("Home")?.hasPrefix("Home ") == true)
            }
        }

        @Test func onlyWhatNeedsMeCanBeSetAside() throws {
            #expect(session.asideChange == .setAside("e1"))
            var aside = session
            aside.status = SessionStatus(.setAside)
            #expect(aside.asideChange == .setAside(nil))
            var tooOld = session  // its collector
            tooOld.wait = ""
            #expect(tooOld.asideChange == nil)
            #expect(try #require(SampleBoard.busy.data.session("claude:tests")).asideChange == nil)
        }

        @Test func saysWhyNothingCanBeChanged() {
            #expect(MenuOffer(SampleBoard.busy).whyNot(underWay: nil) == nil)
            #expect(MenuOffer(SampleBoard.busy).whyNot(underWay: .archive(true)) == "Archiving…")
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

        @Test func saysHowALevelASwitchOrANoteEnded() async throws {
            board.state.data.attention = levels
            let title = "Add a search field to the order list"
            func said(_ change: SessionChange, _ answer: ChangeAnswer = .done) async throws -> String {
                board.changes = { _, _ in answer }
                board.state.data.sessions = []
                let marks = SessionMarks(board)
                marks.change(session, change)
                try await waitUntil("it has ended") { marks.state.result != nil }
                return try #require(marks.state.result).text(board.state.data)
            }
            #expect(try await said(.setLevel("asleep")) == "Asleep: \(title)")
            #expect(try await said(.setLevel("usual")) == "Usual: \(title)")
            #expect(try await said(.setLevel("later_on")) == "Later on: \(title)")
            #expect(try await said(.setLevel("asleep", note: "The vendor")) == "Note saved: \(title)")
            #expect(try await said(.setLevel("asleep", note: "")) == "Note removed: \(title)")
            #expect(try await said(.setSwitch("starred", true)) == "Marked as Starred: \(title)")
            #expect(try await said(.setSwitch("starred", false)) == "No longer marked as Starred: \(title)")
            #expect(try await said(.setLevel("asleep"), .refused) == "Home did not take the change.")
            #expect(try await said(.setLevel("asleep"), .unknown) == "Home does not know this session any more.")
            #expect(
                try await said(.setSwitch("starred", true), .noAnswer)
                    == "Home did not answer, so the change may not have been made.")
        }

        /// What is in the menu, on a page, as the system shows a menu apart from the app.
        private struct Items: View {
            let session: Session
            let parts: BoardParts
            var isLevels = false

            var body: some View {
                Form {
                    if isLevels {
                        LevelItems(session: session, parts: parts)
                    } else {
                        SessionMenuItems(session: session, parts: parts)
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

        @Test func anOlderCollectorHasNoneOfIt() async throws {
            _ = board { _ in }
            board.state.data.attention = AttentionChoices()
            let text = try await Spoken.text(of: Items(session: session, parts: parts()))
            #expect(text.contains("Archive") && !text.contains("Attention") && !text.contains("Starred"), "\(text)")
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
            let scene = try #require(UIApplication.shared.connectedScenes.compactMap { $0 as? UIWindowScene }.first)
            let window = UIWindow(windowScene: scene)
            window.rootViewController = UIHostingController(rootView: Shell(parts: parts()))
            window.isHidden = false
            window.layoutIfNeeded()
            defer { window.isHidden = true }
            func views(in view: UIView) -> [UIView] { [view] + view.subviews.flatMap(views(in:)) }
            func hasMenus(_ view: UIView) -> Bool { view.interactions.contains { $0 is UIContextMenuInteraction } }
            func list() -> UIView? {
                views(in: window).first { $0.gestureRecognizers?.contains { $0 is TouchWatch.Recognizer } == true }
            }
            try await waitUntil("the list is there") { list() != nil }
            let around = sequence(first: try #require(list()), next: \.superview)
            try await waitUntil("it has menus") { around.contains(where: hasMenus) }
            #expect(!views(in: try #require(list())).dropFirst().contains(where: hasMenus))
        }
    }
}
