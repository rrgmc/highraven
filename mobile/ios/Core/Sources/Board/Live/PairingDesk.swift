import Foundation
import Meaning
import Observation

/// What the pairing screen shows of the pairing that runs, or of how it ended.
public enum PairingState: Hashable, Sendable {
    case nothing
    case running(PairingTarget, PairingStep)
    /// The system keeps the app from the local network, or asks right now whether it may. It starts again
    /// by itself when the app becomes active, which it does after that question and after a visit to the
    /// settings.
    case notAllowed(PairingTarget)
    case paired(name: String)
    /// Only the address was new.
    case addressTaken(name: String)
    case failed(PairingTarget, PairingFailure)
}

/// One pairing at a time, whatever screen shows.
@MainActor
@Observable
public final class PairingDesk {
    public private(set) var state = PairingState.nothing

    @ObservationIgnored private let collectors: CollectorList
    @ObservationIgnored private let deviceName: () -> String
    @ObservationIgnored private let timing: ViewerPairing.Timing
    @ObservationIgnored private var pairing: ViewerPairing?
    @ObservationIgnored private var job: Task<Void, Never>?
    /// The app became active since the try began.
    @ObservationIgnored private var hasBecomeActive = false
    /// The try that runs, or that failed, was begun by the app and not by a person.
    @ObservationIgnored private var isSecondTry = false
    /// How far the last one was at its end.
    @ObservationIgnored private var failedAt = PairingStep.connecting

    public convenience init(collectors: CollectorList, deviceName: @escaping () -> String) {
        self.init(collectors: collectors, deviceName: deviceName, timing: ViewerPairing.Timing())
    }

    init(collectors: CollectorList, deviceName: @escaping () -> String, timing: ViewerPairing.Timing) {
        self.collectors = collectors
        self.deviceName = deviceName
        self.timing = timing
    }

    public func start(_ target: PairingTarget) {
        isSecondTry = false
        begin(target)
    }

    private func begin(_ target: PairingTarget) {
        job?.cancel()
        hasBecomeActive = false
        let pairing = ViewerPairing(
            deviceName: deviceName(), target: target,
            // One that has to be paired again is as good as unknown.
            isKnown: { [collectors] in collectors.state[$0]?.needsPairing == false },
            keep: { [collectors] in try collectors.add($0) }, timing: timing)
        self.pairing = pairing
        state = .running(target, pairing.step)
        pairing.onStep = { [weak self, weak pairing] step in
            guard let self, let pairing, self.pairing === pairing else { return }
            state = .running(target, step)
        }
        job = Task { [weak self] in
            let end = await pairing.run()
            guard let self, self.pairing === pairing else { return }
            finish(target, pairing, end)
        }
    }

    private func finish(_ target: PairingTarget, _ pairing: ViewerPairing, _ end: PairingEnd) {
        self.pairing = nil
        failedAt = pairing.step
        switch end {
        case .paired(_, let name): state = .paired(name: name)
        case .knownAlready(let fingerprint, let addresses):
            collectors.addAddresses(addresses, of: fingerprint)
            state = .addressTaken(name: collectors.state[fingerprint]?.name ?? "")
        case .failed(let why):
            state = why == .notAllowed ? .notAllowed(target) : .failed(target, why)
            // By name, the first try can still fail after the system's question was answered.
            if hasBecomeActive { tryAgain() }
        }
    }

    /// The app shows and takes touches again.
    public func becameActive() {
        hasBecomeActive = true
        tryAgain()
    }

    /// What fails while the system asks about the local network is no failure. Once for one that was only
    /// not reached, and never for one that had begun, as each start costs the collector a try.
    private func tryAgain() {
        guard failedAt == .connecting else { return }
        switch state {
        case .notAllowed(let target): begin(target)
        case .failed(let target, .unreachable) where !isSecondTry:
            isSecondTry = true
            begin(target)
        default: break
        }
    }

    public func confirm() { pairing?.confirm() }

    public func deny() { pairing?.deny() }

    /// Ends what runs, which tells the collector, or forgets how the last one ended.
    public func close() {
        job?.cancel()
        job = nil
        pairing = nil
        state = .nothing
    }
}
