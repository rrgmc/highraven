import Foundation
import Meaning
import Testing

@testable import Board

@MainActor
@Suite(.timeLimit(.minutes(2))) struct PairingDeskTests {
    private let folder = TestFolder()
    private let tokens = MemoryTokens()
    private let list: CollectorList
    private let desk: PairingDesk

    init() {
        list = CollectorList(file: folder.url.appending(path: "collectors.json"), tokens: tokens)
        list.load()
        desk = PairingDesk(
            collectors: list, deviceName: { "Tablet" }, timing: ViewerPairing.Timing(poll: .milliseconds(10)))
    }

    private func target(_ collector: FakeCollector) -> PairingTarget {
        PairingTarget(addresses: [collector.address], fingerprint: collector.fingerprint, name: "Home")
    }

    private func comparing() async throws {
        try await waitUntil("the numbers show") {
            if case .running(_, .comparing) = desk.state { true } else { false }
        }
    }

    @Test func aPairedCollectorIsInTheList() async throws {
        let collector = try await FakeCollector()
        collector.isAllowed = true
        desk.start(target(collector))
        #expect(desk.state == .running(target(collector), .connecting))
        try await comparing()
        #expect(list.state.all.isEmpty)
        desk.confirm()
        try await waitUntil("it is paired") { desk.state == .paired(name: "Home") }
        #expect(list.state.shown?.token == Token(collector.viewerToken))
        desk.close()
        #expect(desk.state == .nothing)

        // Again it is only its address that is new, unless this device was removed there.
        collector.steps = []
        desk.start(target(collector))
        try await waitUntil("its address is taken") { desk.state == .addressTaken(name: "Home") }
        #expect(collector.steps.isEmpty)
        list.end(collector.fingerprint, .removed)
        desk.start(target(collector))
        try await comparing()
        desk.close()
        try await waitUntil("the collector knows it") { collector.steps.last == "cancel" }
        #expect(desk.state == .nothing)
        await collector.close()
    }

    /// As while the system asks about the local network, which makes the app inactive.
    @Test func whatWasNotReachedIsTriedOnceMoreWhenTheAppIsActiveAgain() async throws {
        let place = try await FakeCollector()
        let there = place.address
        await place.close()
        let target = PairingTarget(addresses: [there], fingerprint: TestIdentity.home.fingerprint, name: "Home")
        desk.start(target)
        try await waitUntil("it fails") { desk.state == .failed(target, .unreachable) }

        let collector = try await FakeCollector(port: there.port)
        desk.becameActive()
        try await comparing()
        desk.close()
        await collector.close()

        desk.start(target)
        desk.becameActive()  // during the try, which fails afterwards
        try await waitUntil("both tries fail") { desk.state == .failed(target, .unreachable) }
        desk.becameActive()
        #expect(desk.state == .failed(target, .unreachable), "no third try")
    }

    /// Each start costs the collector one of its few tries.
    @Test(arguments: ["start", "reveal", "status"])
    func whatReachedTheCollectorIsNotTriedAgain(broken: String) async throws {
        let collector = try await FakeCollector()
        collector.pairs = { $0 == broken ? .broken : nil }
        desk.start(target(collector))
        try await waitUntil("it fails") { desk.state == .failed(target(collector), .unreachable) }
        desk.becameActive()
        #expect(desk.state == .failed(target(collector), .unreachable))
        #expect(collector.steps.count { $0 == "start" } == 1)
        await collector.close()
    }

    @Test func aCollectorThatIsNotOpenIsNotTriedAgain() async throws {
        let collector = try await FakeCollector()
        collector.isOpen = false
        desk.start(target(collector))
        try await waitUntil("it fails") { desk.state == .failed(target(collector), .notOpen) }
        desk.becameActive()
        #expect(desk.state == .failed(target(collector), .notOpen))
        #expect(collector.steps.count { $0 == "start" } == 1)
        await collector.close()
    }

    // Removing a collector.

    @Test func removingTellsTheCollectorAndForgetsIt() async throws {
        let collector = try await FakeCollector()
        try list.add(
            NewlyPaired(
                fingerprint: collector.fingerprint, name: "Home", addresses: [collector.address],
                token: Token(collector.viewerToken)))
        #expect(await list.forget(collector.fingerprint, limit: .seconds(60)) == .done)
        #expect(collector.removals == 1)
        #expect(list.state.all.isEmpty)
        #expect(tokens.tokens.isEmpty)
        #expect(await list.forget(collector.fingerprint) == .done)
        await collector.close()
    }

    @Test func aCollectorThatIsOffIsForgottenToo() async throws {
        let collector = try await FakeCollector()
        await collector.close()
        let new = NewlyPaired(
            fingerprint: collector.fingerprint, name: "Home", addresses: [collector.address],
            token: Token(collector.viewerToken))
        try list.add(new)
        #expect(await list.forget(collector.fingerprint) == .notTold)
        #expect(tokens.tokens.isEmpty)
        // One that has removed this device needs no word.
        try list.add(new)
        list.end(collector.fingerprint, .removed)
        #expect(await list.forget(collector.fingerprint) == .done)
        #expect(list.state.all.isEmpty)
    }

    // What the camera sees, and what a link says.

    private let link =
        "highraven:pair?v=1&host=192.0.2.10&port=47611&name=Home&key="
        + String(repeating: "ab", count: 32)

    @Test func theCameraFindsACollectorOnce() {
        var scan = CodeScan()
        let other = scan.saw("https://example.com")
        #expect(other == nil)
        #expect(scan.hint == .notALink)
        let newer = scan.saw(link.replacing("v=1", with: "v=2"))
        #expect(newer == nil)
        #expect(scan.hint == .otherVersion)
        let found = scan.saw(link)
        #expect(found?.addresses == [Address(host: "192.0.2.10", port: 47611)])
        #expect(found?.name == "Home")
        #expect(found?.fingerprint?.text == String(repeating: "ab", count: 32))
        let again = scan.saw(link)
        #expect(again == nil)
    }

    @Test func anOpenedLinkIsAWish() {
        var scan = CodeScan()
        let seen = scan.saw(link).map(OpenedLink.pair)
        #expect(OpenedLink(link) == seen)
        #expect(OpenedLink(link.replacing("v=1", with: "v=2")) == .otherVersion)
    }
}
