import Foundation
import Meaning
import Testing

@testable import Board

@MainActor
@Suite(.timeLimit(.minutes(2))) struct ViewerPairingTests {
    @MainActor
    final class Kept {
        var all: [NewlyPaired] = []
        var isFull = false
        var known: Fingerprint?

        func keep(_ new: NewlyPaired) throws {
            if isFull { throw CocoaError(.fileWriteOutOfSpace) }
            all.append(new)
        }
    }

    private let collector: FakeCollector
    private let kept = Kept()

    init() async throws {
        collector = try await FakeCollector()
    }

    private var byCode: PairingTarget {
        PairingTarget(addresses: [collector.address], fingerprint: collector.fingerprint, name: "Home")
    }
    private var typed: PairingTarget { PairingTarget(addresses: [collector.address]) }

    private func pairing(_ target: PairingTarget) -> ViewerPairing {
        ViewerPairing(
            deviceName: "My phone", target: target, isKnown: { [kept] in $0 == kept.known },
            keep: { [kept] in try kept.keep($0) },
            timing: ViewerPairing.Timing(poll: .milliseconds(10), answer: .seconds(10), goodbye: .seconds(10)))
    }

    private func comparing(_ pairing: ViewerPairing) async throws -> PairingStep.Comparison {
        var found: PairingStep.Comparison?
        try await waitUntil("the numbers show") {
            if case .comparing(let comparison) = pairing.step { found = comparison }
            return found != nil
        }
        return try #require(found)
    }

    private func end(
        _ target: PairingTarget? = nil, _ during: (ViewerPairing) async throws -> Void = { _ in }
    ) async throws -> PairingEnd {
        let pairing = pairing(target ?? byCode)
        let end = Task { await pairing.run() }
        try await during(pairing)
        return await end.value
    }

    private func expect(
        _ why: PairingFailure, _ end: PairingEnd, sourceLocation: SourceLocation = #_sourceLocation
    ) {
        #expect(end == .failed(why), sourceLocation: sourceLocation)
        #expect(kept.all.isEmpty, "nothing is kept", sourceLocation: sourceLocation)
    }

    private func count(_ step: String) -> Int { collector.steps.count { $0 == step } }

    @Test(arguments: [true, false])
    func pairs(byCode isByCode: Bool) async throws {
        let end = try await end(isByCode ? byCode : typed) { pairing in
            let shown = try await comparing(pairing)
            #expect(shown.collectorName == "Home")
            #expect(shown.number == collector.number)
            #expect(shown.number.count == 6)
            #expect(kept.all.isEmpty, "nothing is kept before the two yeses")
            pairing.confirm()
            collector.isAllowed = true
        }
        #expect(end == .paired(collector.fingerprint, name: "Home"))
        #expect(
            kept.all == [
                NewlyPaired(
                    fingerprint: collector.fingerprint, name: "Home", addresses: [collector.address],
                    token: Token(collector.viewerToken))
            ])
        #expect(!collector.steps.contains("cancel"))
        await collector.close()
    }

    /// Allow alone is not enough: a false collector would simply say it.
    @Test func theProofWaitsForBothYeses() async throws {
        collector.isAllowed = true
        _ = try await end { pairing in
            try await waitUntil("the other side has said yes") {
                if case .comparing(let shown) = pairing.step { shown.isAllowed } else { false }
            }
            let questions = count("status")
            try await waitUntil("some more questions") { count("status") > questions + 3 }
            #expect(count("collect") == 0)
            pairing.confirm()
        }
        collector.isAllowed = false
        collector.steps = []
        _ = try await end { pairing in
            _ = try await comparing(pairing)
            pairing.confirm()
            try await waitUntil("some questions") { count("status") > 3 }
            #expect(count("collect") == 0)
            collector.isAllowed = true
        }
        #expect(kept.all.count == 2)
        await collector.close()
    }

    @Test func numbersThatDifferEndIt() async throws {
        collector.isAllowed = true
        let end = try await end { pairing in
            _ = try await comparing(pairing)
            pairing.deny()
        }
        expect(.numbersDiffer, end)
        #expect(collector.steps.last == "cancel")
        #expect(count("collect") == 0)
        await collector.close()
    }

    @Test func leavingTellsTheCollector() async throws {
        let pairing = pairing(byCode)
        let running = Task { await pairing.run() }
        _ = try await comparing(pairing)
        running.cancel()
        _ = await running.value
        #expect(collector.steps.last == "cancel")
        #expect(kept.all.isEmpty)
        await collector.close()
    }

    @Test func aCodeWithAnotherKeySendsNothing() async throws {
        var target = byCode
        target.fingerprint = TestIdentity.other.fingerprint
        expect(.wrongKey, try await end(target))
        #expect(collector.server.seen.bytes == 0)
        await collector.close()
    }

    @Test func aKnownCollectorOnlyHasANewAddress() async throws {
        kept.known = collector.fingerprint
        for target in [byCode, typed] {
            #expect(try await end(target) == .knownAlready(collector.fingerprint, [collector.address]))
        }
        #expect(collector.steps.isEmpty)
        await collector.close()
    }

    @Test func saysWhyItCannotStart() async throws {
        collector.isOpen = false
        expect(.notOpen, try await end())
        let random = String(repeating: "07", count: 32)
        let answers: [(Reply, PairingFailure)] = [
            (refusal(409, "pairing_busy"), .busy),
            (refusal(426, "protocol_version", #", "version": 2"#), .appTooOld),
            (refusal(426, "protocol_version", #", "version": 0"#), .collectorTooOld),
            (refusal(503, "stopping"), .unreachable),
            (refusal(400, "bad_request"), .failed),
            (.text(200, #"{"id": "p1", "name": "Ho\#u{202e}me", "random": "\#(random)"}"#), .failed),
            (.text(200, #"{"id": "p1", "name": "Home", "random": "07"}"#), .failed),
            (.text(200, "hello"), .failed),
        ]
        for (answer, why) in answers {
            collector.pairs = { _ in answer }
            expect(why, try await end())
        }
        collector.health = #"{"app": "something-else"}"#
        expect(.notACollector, try await end(typed))
        await collector.close()
        expect(.unreachable, try await end())
    }

    @Test func saysHowTheCollectorEndedIt() async throws {
        let reasons: [(String, PairingFailure)] = [
            ("refused", .refused), ("expired", .expired), ("cancelled", .over), ("failed", .over), ("unknown", .over),
        ]
        for (reason, why) in reasons {
            collector.pairs = { $0 == "status" ? over(reason) : nil }
            expect(why, try await end())
        }
        collector.pairs = { $0 == "collect" ? refusal(500, "store") : nil }
        collector.isAllowed = true
        expect(.notStoredThere, try await end { $0.confirm() })
        await collector.close()
    }

    @Test func aShortSilenceIsNoEndAndALongOneIs() async throws {
        var silences = 2
        collector.pairs = { step in
            guard step == "status" else { return nil }
            silences -= 1
            return silences >= 0 ? .broken : nil
        }
        collector.isAllowed = true
        #expect(try await end { $0.confirm() } == .paired(collector.fingerprint, name: "Home"))
        kept.all = []
        collector.pairs = { $0 == "status" ? .broken : nil }
        expect(.unreachable, try await end())
        await collector.close()
    }

    @Test func aLostTokenIsAskedForAgain() async throws {
        collector.pairs = { [collector] step in
            step == "collect" && collector.steps.count { $0 == "collect" } == 1 ? .broken : nil
        }
        collector.isAllowed = true
        #expect(try await end { $0.confirm() } == .paired(collector.fingerprint, name: "Home"))
        #expect(kept.all.count == 1)
        #expect(count("collect") == 2)
        await collector.close()
    }

    /// A start costs the collector one of five tries, so it is never sent twice.
    @Test func aStartIsSentOnce() async throws {
        collector.pairs = { $0 == "start" ? .broken : nil }
        expect(.unreachable, try await end())
        #expect(collector.steps == ["start"])
        await collector.close()
    }

    @Test func aCollectorThatDoesNotKnowPhonesForgetsThisOne() async throws {
        collector.knowsViewers = false
        collector.isAllowed = true
        expect(.doesNotKnowPhones, try await end { $0.confirm() })
        #expect(collector.removals == 1)
        await collector.close()
    }

    @Test func whatCannotBeKeptIsTakenBack() async throws {
        kept.isFull = true
        collector.isAllowed = true
        expect(.notStoredHere, try await end { $0.confirm() })
        #expect(collector.removals == 1)
        await collector.close()
    }

    @Test func itsSecretsAreNew() {
        #expect(randomBytes(32).count == 32)
        #expect(randomBytes(32) != randomBytes(32))
    }
}
