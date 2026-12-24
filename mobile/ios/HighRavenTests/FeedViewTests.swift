import Board
import Foundation
import Meaning
import SwiftUI
import Testing
import UIKit

@testable import HighRaven

extension WindowTests {
    @MainActor
    @Suite(.serialized, .timeLimit(.minutes(3))) struct FeedViewTests {
        private final class Log {
            var feeds: [FeedQuery] = []
            var days = 0
            var entries: [Activity] = []
            var more = ""
        }

        private let log = Log()

        /// The board with the view of that type, which shows.
        private func parts(_ type: ViewType) throws -> (BoardParts, SampleBoard) {
            let parts = Sample.now.parts(SampleBoard.busy)
            let board = try #require(parts.board as? SampleBoard)
            board.feeds = { [log] query, before, _ in
                log.feeds.append(query)
                return ActivityPage(entries: before.isEmpty ? log.entries : [], more: before.isEmpty ? log.more : "")
            }
            board.days = { [log] _ in
                log.days += 1
                return .here(SampleBoard.someHours)
            }
            parts.look.place = .views
            parts.viewDesk.change {
                $0.add(SavedView(id: "one", name: "One", type: type.rawValue, settings: type.newSettings))
            }
            parts.look.view = "one"
            return (parts, board)
        }

        private func entry(_ number: Int, _ change: (inout Activity) -> Void = { _ in }) -> Activity {
            var entry = Activity()
            entry.cursor = "\(number)"
            entry.kind = .summary
            entry.time = SampleBoard.now.adding(seconds: number - 1000)
            (entry.sessionId, entry.title, entry.summary) = ("claude:search", "Title \(number)", "Summary \(number)")
            change(&entry)
            return entry
        }

        private func show(_ parts: BoardParts, width: Double = 380, _ look: () async throws -> Void) async throws {
            let scene = try #require(UIApplication.shared.connectedScenes.compactMap { $0 as? UIWindowScene }.first)
            let window = UIWindow(windowScene: scene)
            window.frame = CGRect(x: 0, y: 0, width: width, height: 700)
            let host = UIHostingController(
                rootView: Shell(parts: parts).environment(\.fixedNow, SampleBoard.now).environment(\.timeZone, .gmt))
            host.traitOverrides.horizontalSizeClass = width < 600 ? .compact : .regular
            window.rootViewController = host
            window.isHidden = false
            window.layoutIfNeeded()
            defer {
                window.isHidden = true
                window.rootViewController = nil
            }
            try await look()
        }

        private func waitUntil(_ what: Comment, _ isSo: () -> Bool) async throws {
            for _ in 0..<1500 where !isSo() { try await Task.sleep(for: .milliseconds(20)) }
            try #require(isSo(), what)
        }

        private func staysFalse(for looks: Int = 15, _ isSo: () -> Bool) async throws -> Bool {
            for _ in 0..<looks {
                if isSo() { return false }
                try await Task.sleep(for: .milliseconds(20))
            }
            return !isSo()
        }

        @Test(arguments: [380.0, 1024]) func theFeedIsFollowedOnlyWhileItShows(_ width: Double) async throws {
            log.entries = [entry(1)]
            let (parts, board) = try parts(.notifications)
            try await show(parts, width: width) {
                try await waitUntil("it is asked for") { log.feeds.count == 1 }
                #expect(log.feeds[0].onlyNotices)
                parts.look.place = .now
                // The page goes, and the pause after the last request ends.
                _ = try await staysFalse(for: 60) { false }
                let count = log.feeds.count
                board.tellOfActivity()
                board.state.dataAt = SampleBoard.now.adding(seconds: 9)
                let isStill = try await staysFalse { log.feeds.count != count }
                #expect(isStill)
                parts.look.place = .views
                try await waitUntil("it is asked for again") { log.feeds.count > count }
            }
        }

        @Test(arguments: [380.0, 1024]) func theHoursAreFollowedOnlyWhileTheyShow(_ width: Double) async throws {
            let (parts, board) = try parts(.hours)
            try await show(parts, width: width) {
                try await waitUntil("they are asked for") { log.days == 1 }
                parts.look.place = .now
                _ = try await staysFalse(for: 60) { false }
                let count = log.days
                board.tellOfActivity()
                let areStill = try await staysFalse { log.days != count }
                #expect(areStill)
                parts.look.place = .views
                try await waitUntil("they are asked for again") { log.days > count }
            }
        }

        /// Entries that this version does not show, such as those of a later one.
        @Test func asksForOlderOnesWhenNothingOfAPageShows() async throws {
            log.more = "0"
            let (parts, _) = try parts(.activity)
            try await show(parts) { try await waitUntil("the next page is asked for") { log.feeds.count == 2 } }
        }

        /// A list holds on to its first row, and that can go.
        @Test func thePlaceStaysWhenItsRowGoes() async throws {
            log.entries = (1...90).reversed().map { entry($0) }
            let (parts, board) = try parts(.activity)
            let name = FeedView.name("one", parts.feeds.desk(of: SampleBoard.home.fingerprint, FeedQuery()))
            parts.look.tops[name] = "e:50"
            try await show(parts) {
                try await waitUntil("it is asked for") { log.feeds.count == 1 }
                let keepsItsPlace = try await staysFalse { parts.look.tops[name] != "e:50" }
                #expect(keepsItsPlace, "where it was")
                log.entries.removeAll { $0.cursor == "50" }
                board.tellOfActivity()
                try await waitUntil("the next one is at the top") { parts.look.tops[name] == "e:49" }
                log.entries.insert(entry(91), at: 0)
                board.tellOfActivity()
                let count = log.feeds.count
                try await waitUntil("the news are there") { log.feeds.count > count }
                let staysAfterNews = try await staysFalse { parts.look.tops[name] != "e:49" }
                #expect(staysAfterNews, "nothing moves")
            }
        }

        @Test func aLineSaysWhereItWas() {
            let one = changed { ($0.project, $0.machine, $0.account) = ("example/shop", "desk", "me@example.com") }
            #expect(one.place([]) == "shop")
            #expect(one.place([.machine, .account]) == "shop · desk · me@example.com")
            #expect(changed { $0.machine = "desk" }.place([.machine]) == "desk")
            #expect("example/shop".withoutOwner == "shop" && "shop".withoutOwner == "shop" && "".withoutOwner == "")
        }

        private func changed(_ change: (inout Activity) -> Void) -> Activity {
            var entry = Activity()
            change(&entry)
            return entry
        }
    }
}
