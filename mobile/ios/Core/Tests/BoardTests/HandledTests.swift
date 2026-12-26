import Foundation
import Meaning
import TestSupport
import Testing

@testable import Board

@MainActor
@Suite(.timeLimit(.minutes(2))) struct HandledTests {
    private let folder = TestFolder()
    private let list: CollectorList
    private let home: FakeCollector
    private let laptop: FakeCollector
    /// A busy computer can need more than the app gives a collector.
    private let patient = Duration.seconds(60)

    init() async throws {
        list = CollectorList(file: folder.url.appending(path: "collectors.json"), tokens: MemoryTokens())
        list.load()
        home = try await FakeCollector()
        laptop = try await FakeCollector(.other)
        for one in [home, laptop] {
            try list.add(
                NewlyPaired(
                    fingerprint: one.fingerprint, name: one.name, addresses: [one.address],
                    token: Token(one.viewerToken)))
        }
    }

    private func end() async {
        await home.close()
        await laptop.close()
    }

    @Test func tellsTheCollectorThatTheNoticeIsOf() async {
        await list.tellCleared(7, of: laptop.fingerprint, limit: patient)
        await list.tellOpened(SessionTarget("claude:1", of: laptop.fingerprint), limit: patient)
        #expect(laptop.handled == [#"{"notices":[7]}"#, #"{"session":"claude:1"}"#])
        #expect(home.asked.isEmpty)
        // A link names no collector, so it is of the one that shows.
        await list.tellOpened(SessionTarget("claude:2", of: nil), limit: patient)
        #expect(home.handled == [#"{"session":"claude:2"}"#])
        await end()
    }

    /// With the token of a viewer, the only one that the collector takes here.
    @Test func anOpenedSessionIsToldOnceAlsoWithoutANotice() async {
        home.notices = #"{"notices": [], "newest": 0}"#
        await list.tellOpened(SessionTarget("claude:1", of: home.fingerprint), limit: patient)
        #expect(home.handled == [#"{"session":"claude:1"}"#])
        await end()
    }

    @Test func saysNothingWhereThereIsNothingToSay() async {
        await list.tellCleared(7, of: fingerprint("9"))  // not paired any more
        await list.tellOpened(SessionTarget("claude:1", of: fingerprint("9")))
        list.end(home.fingerprint, .removed)
        await list.tellCleared(7, of: home.fingerprint, limit: patient)
        #expect(home.asked.isEmpty && laptop.asked.isEmpty)
        await end()
    }
}
