import Board
import Foundation
import Meaning
import SwiftUI
import Testing
import UIKit

@testable import HighRaven

extension WindowTests {
    /// What shows that a session has news that I have not seen (docs/design.md, "A session's line").
    @MainActor
    @Suite(.serialized) struct UnseenTests {
        private static let since = Instant(text: "2026-12-01T11:26:00Z")!
        private let news = "New since you last looked (news from 11:26)"

        private func session(_ title: String = "Fix the login", isUnseen: Bool) -> Session {
            var session = Session(id: "claude:1")
            (session.title, session.state) = (title, .finished)
            session.unseenSince = isUnseen ? Self.since : nil
            return session
        }

        private func row(
            _ session: Session, _ look: SessionLook = SessionLook(), now: Instant = SampleBoard.now,
            zone: TimeZone = .gmt, width: Double = 380, notice: Notice? = nil
        ) -> some View {
            SessionButton(session: session) {
                SessionRow(
                    session: session, list: ListLook(look), moment: Moment(now: now, zone: zone), notice: notice)
            }
            .frame(width: width)
        }

        private func image(_ view: some View) throws -> UIImage {
            try #require(ImageRenderer(content: view.background(.white)).uiImage)
        }

        /// How much of it is dark.
        private func ink(_ view: some View) throws -> Int {
            let image = try #require(try image(view).cgImage)
            var pixels = [UInt8](repeating: 0, count: image.width * image.height)
            let context = try #require(
                CGContext(
                    data: &pixels, width: image.width, height: image.height, bitsPerComponent: 8,
                    bytesPerRow: image.width, space: CGColorSpaceCreateDeviceGray(),
                    bitmapInfo: CGImageAlphaInfo.none.rawValue))
            context.draw(image, in: CGRect(x: 0, y: 0, width: image.width, height: image.height))
            return pixels.reduce(0) { $0 + 255 - Int($1) }
        }

        private func count(_ part: String, in text: String) -> Int { text.components(separatedBy: part).count - 1 }

        /// The cases that the desktop and Android have too: the row itself, in each built-in layout.
        @Test func aRowShowsWhatTheSharedCasesSay() async throws {
            let file = (0..<4).reduce(URL(filePath: #filePath)) { file, _ in file.deletingLastPathComponent() }
                .appending(path: "tests/cases/unseen.json")
            let cases = try #require(jsonObject(of: try String(contentsOf: file, encoding: .utf8))).objects("cases")
            #expect(!cases.isEmpty)
            for one in cases {
                let (input, expected) = (one.objectOrNil("input") ?? [:], one.objectOrNil("expected") ?? [:])
                let session = Session(json: input.objectOrNil("session") ?? [:])
                var seen = session
                seen.unseenSince = nil
                let now = try #require(input.time("now"))
                for layout in SessionLayouts().all {
                    let name = Comment(rawValue: "\(one.text("name")), \(layout.name)")
                    let (inked, plain) = (
                        try ink(row(session, layout.look, now: now)), try ink(row(seen, layout.look, now: now))
                    )
                    #expect(expected["bold"] == .bool(inked > plain), name)
                    #expect(inked >= plain, name)
                    let text = try await Spoken.text(of: row(session, layout.look, now: now))
                    #expect(count(Texts.unseen, in: text) == (expected["said"] == .null ? 0 : 1), name)
                    if expected["said"] != .null {
                        #expect(text.contains("\(session.title), \(expected.text("said"))"), name)
                    }
                    #expect(!text.contains("news from"), name)
                }
            }
        }

        /// Bold letters are wider, and could need one more line.
        @Test(arguments: [DynamicTypeSize.large, .xSmall, .xxxLarge, .accessibility2])
        func noRowIsHigherForItsNews(_ size: DynamicTypeSize) throws {
            let titles = [
                "Fix the login", "Use the same words everywhere in the app",
                "Colors that people with color blindness can tell apart, in every list and on every page of the app",
            ]
            for title in titles {
                for width in stride(from: 200.0, through: 420, by: 11) {
                    let (seen, unseen) = (
                        try image(row(session(title, isUnseen: false), width: width).dynamicTypeSize(size)),
                        try image(row(session(title, isUnseen: true), width: width).dynamicTypeSize(size))
                    )
                    #expect(seen.size == unseen.size, "\(title), \(width) wide")
                }
            }
        }

        /// The setting of the system, with which all text is heavier.
        @Test func boldTextLeavesADifference() throws {
            func ink(_ isUnseen: Bool, _ weight: LegibilityWeight) throws -> Int {
                try self.ink(row(session(isUnseen: isUnseen)).environment(\.legibilityWeight, weight))
            }
            #expect(try ink(false, .bold) > ink(false, .regular), "the setting is not taken")
            #expect(try ink(true, .bold) > ink(false, .bold))
        }

        /// The bell stays beside a bold title.
        @Test func theBellIsSpokenAfterTheNews() async throws {
            var notice = Notice(id: 1, kind: "needs_input", sessionId: "claude:1")
            notice.time = SampleBoard.now
            let text = try await Spoken.text(of: row(session(isUnseen: true), notice: notice))
            #expect(text.contains("Fix the login, New since you last looked, Sent a notification"), "\(text)")
        }

        private func isUnseen(_ id: String, in window: UIWindow) throws -> Bool {
            let title = try #require(SampleBoard.busy.data.session(id)).title
            return Spoken.element(title, in: window)?.accessibilityLabel?.contains(Texts.unseen) == true
        }

        /// As when it is opened on another device, and in each layout of the window.
        @Test(arguments: [(380.0, false), (1024, false), (1024, true)])
        func aRowThatShowsBecomesPlain(_ width: Double, _ hasBoard: Bool) async throws {
            let board = SampleBoard(SampleBoard.busy)
            let parts = Sample.now.parts(board)
            parts.changeBoard { $0.isOn = hasBoard }
            let shell = Shell(parts: parts).environment(\.fixedNow, SampleBoard.now)
            try await inWindow(shell, width: width) { window in
                try await waitUntil("it is unseen") { try! isUnseen("claude:search", in: window) }
                let at = try #require(board.state.data.sessions.firstIndex { $0.id == "claude:search" })
                board.state.data.sessions[at].unseenSince = nil
                try await waitUntil("it is seen") { try! !isUnseen("claude:search", in: window) }
                #expect(Spoken.text(in: window).contains("Add a search field"))
            }
        }

        /// It has no notice here.
        @Test(arguments: [380.0, 1024]) func aTapOnARowTellsOnce(_ width: Double) async throws {
            var opened: [SessionTarget] = []
            let folder = URL.temporaryDirectory.appending(path: UUID().uuidString)
            var state = SampleBoard.busy
            state.notices = NoticeMarks()
            let at = try #require(state.data.sessions.firstIndex { $0.id == "claude:search" })
            // It has a button, and nothing opens for it in the test.
            state.data.sessions[at].open.web = "no link"
            let target = SessionTarget("claude:search", of: SampleBoard.home.fingerprint)
            let board = SampleBoard(state)
            let parts = BoardParts(
                board: board,
                views: ViewList(file: folder.appending(path: "views.json"), first: Sample.firstViews),
                layouts: LayoutList(file: folder.appending(path: "layouts.json")),
                settings: AppSettings(file: folder.appending(path: "settings.json")), opened: { opened.append($0) })
            let shell = Shell(parts: parts).environment(\.fixedNow, SampleBoard.now)
            try await inWindow(shell, width: width) { window in
                try await waitUntil("the row is there") { try! isUnseen("claude:search", in: window) }
                #expect(opened.isEmpty, "nothing is selected by itself")
                #expect(Spoken.element("Add a search field", in: window)?.accessibilityActivate() == true)
                try await waitUntil("the page is there") { parts.desk.open != nil }
                #expect(opened == [target])
                // News that comes while the page is open says nothing of whether somebody looks.
                board.state.data.sessions[at].unseenSince = SampleBoard.now
                try await waitUntil("the page took it") { parts.desk.open?.session?.unseenSince == SampleBoard.now }
                #expect(opened == [target])
                // To open it in its agent's app does.
                try await waitUntil("the button is there") { Spoken.element("Open in Claude", in: window) != nil }
                #expect(Spoken.element("Open in Claude", in: window)?.accessibilityActivate() == true)
                #expect(opened == [target, target])
            }
        }

        /// The words go as soon as the collector was told, and what is below them stays where it is.
        @Test func thePageSaysItUntilItIsSeen() async throws {
            var state = SampleBoard.busy
            let at = try #require(state.data.sessions.firstIndex { $0.id == "claude:search" })
            state.data.sessions[at].unseenSince = Self.since
            let board = SampleBoard(state)
            let parts = Sample.now.parts(board)
            parts.open(SessionTarget("claude:search", of: SampleBoard.home.fingerprint))
            let page = SessionPage(parts: parts, actions: ShellActions()).environment(\.fixedNow, SampleBoard.now)
                .environment(\.timeZone, .gmt).environment(\.parts, parts)
            try await inWindow(page, width: 380, height: 4000) { window in
                @MainActor func place() -> CGRect? { Spoken.element("Timeline", in: window)?.accessibilityFrame }
                try await waitUntil("it says so") { Spoken.text(in: window).contains(news) }
                // Until the timeline is loaded too.
                try await waitUntil("the timeline is there") { parts.desk.open?.timeline != nil }
                try await Task.sleep(for: .milliseconds(200))
                let before = try #require(place())
                board.state.data.sessions[at].unseenSince = nil
                try await waitUntil("it is gone") { !Spoken.text(in: window).contains(Texts.unseen) }
                #expect(place() == before)
            }
        }

        @Test func thePageOfASeenSessionSaysNothingOfNews() async throws {
            let parts = Sample.now.parts(SampleBoard.busy)
            parts.open(SessionTarget("claude:tests", of: SampleBoard.home.fingerprint))
            let page = SessionPage(parts: parts, actions: ShellActions()).environment(\.fixedNow, SampleBoard.now)
                .environment(\.parts, parts)
            let text = try await Spoken.text(of: page, height: 4000)
            #expect(text.contains("Last activity") && !text.contains("News"), "\(text)")
        }
    }
}
