#if DEBUG
    import Board
    import Meaning
    import SwiftUI

    /// The screens with invented data, to look at them without a collector: start the app with
    /// `-sample <name>`.
    enum Sample: String, CaseIterable {
        case notPaired, connected, noAnswer, notAllowed, removed, moved
        case collectors, pair, cameraRefused, offer, connecting, compare, confirmed, localNetwork, failed, paired
        case scan

        static var asked: Sample? { UserDefaults.standard.string(forKey: "sample").flatMap(Sample.init) }

        private static let target = PairingTarget(
            addresses: [Address(host: "192.0.2.10", port: usualPort)], fingerprint: SampleBoard.home.fingerprint,
            name: "Home")

        @MainActor @ViewBuilder
        var view: some View {
            switch self {
            case .notPaired: Shell(state: SampleBoard.notPaired)
            case .connected: Shell(state: SampleBoard.connected)
            case .noAnswer: Shell(state: SampleBoard.with(.trying(since: SampleBoard.now, .noAnswer)))
            case .notAllowed: Shell(state: SampleBoard.with(.trying(since: SampleBoard.now, .notAllowed)))
            case .removed: Shell(state: SampleBoard.with(.removed))
            case .moved:
                Shell(
                    state: SampleBoard.with(
                        .moved(to: NamedCollector(name: "Laptop", fingerprint: SampleBoard.home.fingerprint))))
            case .collectors: sheet { CollectorsPage(collectors: Self.several) }
            case .pair: sheet { page(.nothing) }
            case .cameraRefused: sheet { page(.nothing, isCameraRefused: true) }
            case .offer: sheet { page(.nothing, offered: Self.target) }
            case .connecting: sheet { page(.running(Self.target, .connecting)) }
            case .compare: sheet { page(comparing { _ in }) }
            case .confirmed: sheet { page(comparing { $0.isConfirmed = true }) }
            case .localNetwork: sheet { page(.notAllowed(Self.target)) }
            case .failed: sheet { page(.failed(Self.target, .unreachable)) }
            case .paired: sheet { page(.paired(name: "Home")) }
            case .scan: sheet { ScanPage { _ in } }
            }
        }

        private static let several: Collectors = {
            func one(_ name: String, _ host: String, _ ended: PairedCollector.Ended? = nil) -> PairedCollector {
                PairedCollector(
                    fingerprint: Fingerprint(publicKey: .init(name.utf8)), name: name,
                    addresses: [Address(host: host, port: usualPort)], token: Token(""), ended: ended)
            }
            let all = [
                one("Home", "192.0.2.10"), one("Laptop", "198.51.100.4"), one("Old desk", "192.0.2.7", .removed),
            ]
            return Collectors(all: all, shown: all[0], isLoaded: true)
        }()

        private func comparing(_ change: (inout PairingStep.Comparison) -> Void) -> PairingState {
            var comparison = PairingStep.Comparison(collectorName: "Home", number: "042317")
            change(&comparison)
            return .running(Self.target, .comparing(comparison))
        }

        @MainActor
        private func page(
            _ state: PairingState, offered: PairingTarget? = nil, isCameraRefused: Bool = false
        ) -> some View {
            PairPage(
                state: state, offered: offered, isCameraRefused: isCameraRefused, typed: .constant(TypedAddress()))
        }

        @MainActor
        private func sheet(@ViewBuilder _ content: () -> some View) -> some View {
            let page = NavigationStack {
                content().toolbar { ToolbarItem(placement: .cancellationAction) { Button("Close") {} } }
            }
            return Shell(state: SampleBoard.connected).sheet(isPresented: .constant(true)) { page }
        }
    }
#endif
