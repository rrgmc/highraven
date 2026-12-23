import Foundation
import Meaning

/// Where to pair: from a code, or typed.
public struct PairingTarget: Hashable, Sendable {
    public var addresses: [Address]
    /// From a code: no other key is accepted, from the first connection on.
    public var fingerprint: Fingerprint?
    /// To show before the collector has said its name; empty for a typed address.
    public var name: String

    public init(addresses: [Address], fingerprint: Fingerprint? = nil, name: String = "") {
        self.addresses = addresses
        self.fingerprint = fingerprint
        self.name = name
    }

    public init(_ link: PairingLink) {
        self.init(
            addresses: link.hosts.map { Address(host: $0, port: link.port) }, fingerprint: link.fingerprint,
            name: link.name)
    }
}

/// What there is after both sides said yes.
public struct NewlyPaired: Hashable, Sendable {
    public var fingerprint: Fingerprint
    public var name: String
    public var addresses: [Address]
    public var token: Token

    public init(fingerprint: Fingerprint, name: String, addresses: [Address], token: Token) {
        self.fingerprint = fingerprint
        self.name = name
        self.addresses = addresses
        self.token = token
    }
}

/// How far a pairing is.
public enum PairingStep: Hashable, Sendable {
    case connecting
    /// Both sides show the number, and wait for the two yeses, which come in any order.
    case comparing(Comparison)
    case finishing

    public struct Comparison: Hashable, Sendable {
        public var collectorName: String
        /// Six digits.
        public var number: String
        /// They match, said here.
        public var isConfirmed = false
        /// Allow, clicked there.
        public var isAllowed = false

        public init(collectorName: String, number: String) {
            self.collectorName = collectorName
            self.number = number
        }
    }
}

/// How a pairing ended.
public enum PairingEnd: Hashable, Sendable {
    case paired(Fingerprint, name: String)
    /// This device has that collector already, and knows now where it is. Nothing was started.
    case knownAlready(Fingerprint, [Address])
    case failed(PairingFailure)
}

public enum PairingFailure: Hashable, Sendable, CaseIterable {
    case unreachable
    /// The system keeps this app from the local network, or still asks whether it may.
    case notAllowed
    /// Something else answers at that address than what the code says.
    case wrongKey
    /// Something answers there, and it is no collector.
    case notACollector
    case notOpen
    case busy
    /// The collector speaks an older version of pairing than this app, or a newer one.
    case collectorTooOld
    case appTooOld
    /// The collector took this device for a computer. It was removed again, and has no token.
    case doesNotKnowPhones
    /// The same, but the collector has not confirmed the removal, so it may still list this device.
    case doesNotKnowPhonesAndLists
    /// The collector's user said no.
    case refused
    /// The five minutes are over.
    case expired
    /// The user of this device said that the numbers differ.
    case numbersDiffer
    /// The collector's user closed it, or the collector lost sight of this device.
    case over
    /// The collector could not store this device.
    case notStoredThere
    /// This device could not keep its token, so it removed itself again.
    case notStoredHere
    /// An answer that makes no sense.
    case failed
}

/// Pairs this device with one collector, as a viewer (docs/protocol.md, "Pairing", which says why it
/// is like this). One object is one try: it never starts again by itself, as each start costs the
/// collector one of its few tries.
///
/// Without a fingerprint from a code, the key of the first connection is taken. The number is made
/// from that key, so the two yeses prove it. Until both are there, nothing is kept and no secret is
/// sent: neither the proof nor a token.
@MainActor
final class ViewerPairing {
    struct Timing: Sendable {
        /// Between two questions whether the user there has said yes.
        var poll: Duration = .seconds(1)
        var answer: Duration = .seconds(10)
        /// For the words that nobody waits for.
        var goodbye: Duration = .seconds(3)
        /// The collector ends it after five minutes, and two more to collect.
        var everything: Duration = .seconds(8 * 60)
    }

    // Questions in a row without an answer. The collector forgets a device after 20 s.
    private static let mostSilences = 4
    private static let largestAnswer = 16 * 1024

    private let name: String
    private let target: PairingTarget
    private let isKnown: (Fingerprint) -> Bool
    private let keep: (NewlyPaired) throws -> Void
    private let timing: Timing
    private let proof: Data
    private let machineRandom: Data
    private let client: PinnedClient

    private var doTheyMatch: Bool?
    private let said = Signal()

    private(set) var step = PairingStep.connecting {
        didSet { onStep(step) }
    }
    var onStep: (PairingStep) -> Void = { _ in }

    init(
        deviceName: String, target: PairingTarget,
        /// Whether this device is paired with that collector, so that only its address is new.
        isKnown: @escaping (Fingerprint) -> Bool,
        /// Stores what was made. When it throws, this device takes itself off the collector's list.
        keep: @escaping (NewlyPaired) throws -> Void,
        timing: Timing = Timing(), random: (Int) -> Data = randomBytes
    ) {
        name = shownName(deviceName)
        self.target = target
        self.isKnown = isKnown
        self.keep = keep
        self.timing = timing
        proof = random(pairingSize)
        machineRandom = random(pairingSize)
        client = PinnedClient(key: target.fingerprint)
    }

    /// They match.
    func confirm() { say(true) }

    /// They do not.
    func deny() { say(false) }

    private func say(_ match: Bool) {
        guard doTheyMatch == nil else { return }
        doTheyMatch = match
        if match { changeComparison { $0.isConfirmed = true } }
        said.set()
    }

    private func changeComparison(_ change: (inout PairingStep.Comparison) -> Void) {
        guard case .comparing(var comparison) = step else { return }
        change(&comparison)
        step = .comparing(comparison)
    }

    /// Once. To give it up, cancel the task that runs it: the collector is told.
    func run() async -> PairingEnd {
        let working = Task { await pair() }
        let timer = Task {
            try await Task.sleep(for: timing.everything)
            working.cancel()
        }
        let end = await withTaskCancellationHandler {
            await working.value
        } onCancel: {
            working.cancel()
        }
        timer.cancel()
        client.close()
        return end
    }

    private func pair() async -> PairingEnd {
        let reached = await client.reach(target.addresses.literalsFirst)
        if Task.isCancelled { return .failed(.expired) }
        guard case .at(let address, let health) = reached else {
            if case .nowhere(let why) = reached { return .failed(PairingFailure(why)) }
            return .failed(.failed)
        }
        guard let key = client.key else { return .failed(.failed) }
        let addresses = ([address] + target.addresses).withoutRepeats
        if isKnown(key) { return .knownAlready(key, addresses) }
        guard health?.json?.text("app") == "highraven-collector" else { return .failed(.notACollector) }

        let machineKey = machineKey(proof: proof)
        let commitment = pairingCommitment(machineName: name, machineKey: machineKey, machineRandom: machineRandom)
        let answer = await ask(
            address, "start",
            [
                "version": .integer(pairingVersion), "kind": .text("viewer"), "name": .text(name),
                "machine_key": .text(toHex(machineKey)), "commitment": .text(toHex(commitment)),
            ])
        guard let json = answer.json else { return .failed(PairingFailure(answer)) }
        guard let started = PairingStarted(json: json) else { return .failed(.failed) }

        var end = await compare(address, key, started)
        if end == nil {
            step = .finishing
            // From here on the collector may have this device in its list, so it is seen to the end: a
            // task of its own goes on when this one is cancelled.
            end = await Task { await collect(address, key, started, addresses) }.value
        } else if Task.isCancelled || end == .failed(.numbersDiffer) {
            // For the collector it is not over yet.
            _ = await Task {
                await ask(address, "cancel", ["id": .text(started.id)], limit: timing.goodbye)
            }.value
        }
        return end ?? .failed(.failed)
    }

    /// Nil when both sides have said yes.
    private func compare(_ address: Address, _ key: Fingerprint, _ started: PairingStarted) async -> PairingEnd? {
        let revealed = await ask(
            address, "reveal", ["id": .text(started.id), "random": .text(toHex(machineRandom))])
        if Task.isCancelled { return .failed(.expired) }
        guard revealed.json != nil else { return .failed(PairingFailure(revealed)) }
        let number = pairingNumber(
            collector: key, collectorName: started.collectorName, machineName: name,
            machineKey: machineKey(proof: proof), machineRandom: machineRandom,
            collectorRandom: started.collectorRandom)
        step = .comparing(PairingStep.Comparison(collectorName: started.collectorName, number: number))
        if doTheyMatch == true { changeComparison { $0.isConfirmed = true } }

        var silences = 0
        var isAllowed = false
        while true {
            if doTheyMatch == false { return .failed(.numbersDiffer) }
            if doTheyMatch == true && isAllowed { return nil }
            await said.wait(atMost: timing.poll)
            if Task.isCancelled { return .failed(.expired) }
            if doTheyMatch == false || (doTheyMatch == true && isAllowed) { continue }
            let answer = await ask(address, "status", ["id": .text(started.id)])
            if Task.isCancelled { return .failed(.expired) }
            switch answer {
            case .ok(let json):
                silences = 0
                if isPairingAllowed(json) {
                    isAllowed = true
                    changeComparison { $0.isAllowed = true }
                }
            case .unreachable where silences + 1 < Self.mostSilences: silences += 1
            default: return .failed(PairingFailure(answer))
            }
        }
    }

    private func collect(
        _ address: Address, _ key: Fingerprint, _ started: PairingStarted, _ addresses: [Address]
    ) async -> PairingEnd {
        var answer = Answer.unreachable
        // The collector gives the same token again, in case an answer was lost.
        for silence in 0..<Self.mostSilences where answer == .unreachable {
            if silence > 0 { try? await Task.sleep(for: timing.poll) }
            answer = await ask(address, "collect", ["id": .text(started.id), "proof": .text(toHex(proof))])
        }
        guard let json = answer.json else { return .failed(PairingFailure(answer)) }
        switch PairingCollected(json: json) {
        case .viewer(let text):
            let token = Token(text)
            do {
                try keep(
                    NewlyPaired(fingerprint: key, name: started.collectorName, addresses: addresses, token: token))
                return .paired(key, name: started.collectorName)
            } catch {
                await removeThisDevice(key, address, token)
                return .failed(.notStoredHere)
            }
        case .tooOld(let token):
            let isRemoved = await removeThisDevice(key, address, Token(token))
            return .failed(isRemoved ? .doesNotKnowPhones : .doesNotKnowPhonesAndLists)
        case nil: return .failed(.failed)
        }
    }

    // With a client that knows the key: both users have confirmed it by now.
    @discardableResult
    private func removeThisDevice(_ key: Fingerprint, _ address: Address, _ token: Token) async -> Bool {
        let client = PinnedClient(key: key)
        for silence in 0..<Self.mostSilences {
            if silence > 0 { try? await Task.sleep(for: timing.poll) }
            if await client.removeThisDevice(address, token, limit: timing.answer) { return true }
        }
        return false
    }

    private func ask(
        _ address: Address, _ step: String, _ rest: JSONObject, limit: Duration? = nil
    ) async -> Answer {
        let message = rest.merging(["step": .text(step)]) { $1 }
        return await client.send(
            "POST", address, ["pair"], body: message, limit: limit ?? timing.answer, most: Self.largestAnswer)
    }
}

extension PinnedClient {
    /// Takes this device off the collector's list. Also true when it is not on it any more.
    func removeThisDevice(_ address: Address, _ token: Token, limit: Duration) async -> Bool {
        let answer = await send(
            "DELETE", address, ["machines", "this"], token: token, limit: limit, most: Self.largestRefusal)
        return answer.json != nil || answer.status == 401
    }
}

/// From the system's own generator for secrets.
func randomBytes(_ count: Int) -> Data {
    var generator = SystemRandomNumberGenerator()
    return Data((0..<count).map { _ in UInt8.random(in: .min ... .max, using: &generator) })
}

extension PairingFailure {
    /// What stands for an answer that ended a pairing.
    init(_ answer: Answer) {
        switch answer {
        case .wrongKey: self = .wrongKey
        case .notAllowed: self = .notAllowed
        case .unreachable: self = .unreachable
        case .nonsense, .ok: self = .failed
        case .refused(let status, let refusal): self = Self.of(status, refusal)
        }
    }

    private static func of(_ status: Int, _ refusal: Refusal) -> PairingFailure {
        switch refusal.code {
        case "pairing_closed": .notOpen
        case "pairing_busy": .busy
        case "protocol_version": (refusal.version ?? 0) > pairingVersion ? .appTooOld : .collectorTooOld
        case "pairing_over":
            switch refusal.reason {
            case "refused": .refused
            case "expired": .expired
            default: .over
            }
        case "store": .notStoredThere
        case "stopping": .unreachable
        default: status == 404 ? .notACollector : .failed
        }
    }
}
