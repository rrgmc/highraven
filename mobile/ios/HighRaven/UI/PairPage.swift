import Accessibility
import Board
import SwiftUI

/// What a person does on the page of a pairing.
struct PairActions {
    var scan: () -> Void = {}
    var connect: (PairingTarget) -> Void = { _ in }
    var confirm: () -> Void = {}
    var deny: () -> Void = {}
    /// Back to the start, with what was typed.
    var again: () -> Void = {}
    /// Leaves the pairing, and ends it when it runs.
    var close: () -> Void = {}
}

struct TypedAddress {
    var host = ""
    var port = String(usualPort)
    var isWrong = false
}

struct PairPage: View {
    let state: PairingState
    var actions = PairActions()
    /// From a link that another app opened. Nothing happens before a yes to it.
    var offered: PairingTarget?
    var isCameraRefused = false
    @Binding var typed: TypedAddress

    var body: some View {
        Reading {
            switch state {
            case .running(let target, .connecting): Busy(text: connecting(to: target), cancel: actions.close)
            case .running(_, .comparing(let comparison)): Compare(comparison: comparison, actions: actions)
            case .running(_, .finishing): Busy(text: "Finishing…")
            case .paired(let name):
                Heading("Paired with \(name)")
                Explanation("This device can show its sessions now. It reports nothing.")
                MainButton("Done", action: actions.close)
            case .addressTaken(let name):
                Heading("\(name) is paired already")
                Explanation("This device knows its new address now. Nothing else has changed.")
                MainButton("Done", action: actions.close)
            case .notAllowed(let target): LocalNetwork(target: target, actions: actions)
            case .failed(let target, let why): Failed(target: target, why: why, actions: actions)
            case .nothing:
                if let offered {
                    Offer(target: offered, actions: actions)
                } else {
                    ByCode(isCameraRefused: isCameraRefused, scan: actions.scan)
                    Divider()
                    ByAddress(typed: $typed, connect: actions.connect)
                }
            }
        }
        .navigationTitle("Pair with a collector")
        .navigationBarTitleDisplayMode(.inline)
    }

    private func connecting(to target: PairingTarget) -> String {
        "Connecting to \(target.name.isEmpty ? target.addresses.text : target.name)…"
    }
}

private struct ByCode: View {
    let isCameraRefused: Bool
    let scan: () -> Void

    var body: some View {
        Heading("Scan the code")
        Explanation(
            "On the computer, choose Pair a Machine… in the menu of the collector’s icon. Without a screen there, "
                + "run highraven-collector pair.")
        MainButton("Scan the code…", action: scan)
        if isCameraRefused {
            Explanation(
                "High Raven may not use the camera. Turn it on in \(cameraPlace), or type the address below.")
            SettingsButton()
        } else {
            Text("The camera only reads the code. No picture is kept or sent.")
                .font(.footnote)
                .foregroundStyle(.secondary)
        }
    }
}

private struct ByAddress: View {
    private enum Field {
        case host
        case port
    }

    @Binding var typed: TypedAddress
    let connect: (PairingTarget) -> Void
    @FocusState private var field: Field?

    var body: some View {
        Heading("Or type its address")
        Explanation("For a collector that shows no code. Pairing has to be open there too.")
        labelled("Address") {
            TextField("192.0.2.10", text: $typed.host)
                .keyboardType(.URL)
                .textContentType(.URL)
                .textInputAutocapitalization(.never)
                .autocorrectionDisabled()
                .submitLabel(.next)
                .focused($field, equals: .host)
                .onSubmit { field = .port }
        }
        labelled("Port") {
            TextField(String(usualPort), text: $typed.port)
                .keyboardType(.numbersAndPunctuation)  // that of numbers alone has no key to go on
                .submitLabel(.go)
                .focused($field, equals: .port)
                .onSubmit(go)
        }
        if typed.isWrong {
            Text("This is no address with a port.").foregroundStyle(.red)
        }
        MainButton("Connect", action: go)
            .disabled(typed.host.allSatisfy(\.isWhitespace))
            .onChange(of: typed.host) { typed.isWrong = false }
            .onChange(of: typed.port) { typed.isWrong = false }
    }

    private func labelled(_ name: String, @ViewBuilder _ field: () -> some View) -> some View {
        VStack(alignment: .leading, spacing: 4) {
            Text(name).font(.subheadline).accessibilityHidden(true)
            field()
                .textFieldStyle(.roundedBorder)
                .accessibilityLabel(name)
        }
    }

    private func go() {
        guard let address = Address(typed: typed.host, port: typed.port) else {
            typed.isWrong = true
            return
        }
        field = nil
        connect(PairingTarget(addresses: [address]))
    }
}

private struct Offer: View {
    let target: PairingTarget
    let actions: PairActions

    var body: some View {
        Heading("Pair with \(target.name)?")
        Explanation(
            "A link asks this device to connect to a collector at \(target.addresses.text). Go on only if you scanned "
                + "its code just now.")
        MainButton("Connect") { actions.connect(target) }
        OtherButton("Cancel", action: actions.close)
    }
}

private struct Busy: View {
    let text: String
    var cancel: (() -> Void)?

    var body: some View {
        HStack(spacing: 16) {
            ProgressView()
            Text(text)
        }
        .onAppear { AccessibilityNotification.Announcement(text).post() }
        if let cancel { OtherButton("Cancel", action: cancel) }
    }
}

private struct Compare: View {
    let comparison: PairingStep.Comparison
    let actions: PairActions

    var body: some View {
        let name = comparison.collectorName
        Heading("Does \(name) show this number?")
            .keepsScreenOn()
        // In one line at any text size: the digits are compared one by one, and seen at once.
        Text("\(comparison.number.prefix(3)) \(comparison.number.dropFirst(3))")
            .font(.system(size: 72, weight: .semibold, design: .monospaced))
            .lineLimit(1)
            .minimumScaleFactor(0.3)
            .frame(maxWidth: .infinity)
            .accessibilityLabel("The number is \(comparison.number.map(String.init).joined(separator: " "))")
        if comparison.isConfirmed {
            Busy(text: "Now choose Allow on \(name).", cancel: actions.close)
        } else {
            Explanation("Look at the screen of \(name), and compare every digit.")
            if comparison.isAllowed {
                Explanation("\(name) has allowed this device. Compare the number before you go on.")
            }
            MainButton("They match", action: actions.confirm)
            OtherButton("They differ", action: actions.deny)
        }
    }
}

private struct LocalNetwork: View {
    let target: PairingTarget
    let actions: PairActions

    var body: some View {
        Heading("High Raven has to reach your computer")
        Explanation(
            "Your sessions come straight from the collector on your own network. For that, this device wants your "
                + "permission. High Raven connects to the collectors that you pair with, and looks for nothing else.")
        Explanation(
            "When it asks about devices on your local networks, choose Allow. It asks only once. To allow it later, "
                + "turn on High Raven in \(localNetworkPlace). Then come back: High Raven tries again by itself.")
        MainButton("Try again") { actions.connect(target) }
        SettingsButton()
        OtherButton("Cancel", action: actions.close)
    }
}

private struct Failed: View {
    let target: PairingTarget
    let why: PairingFailure
    let actions: PairActions

    var body: some View {
        Heading("Not paired")
        Explanation(why.words(for: target))
        MainButton("Try again") {
            // A code that was read is still good, unless its key is the trouble.
            if target.fingerprint != nil && why != .wrongKey { actions.connect(target) } else { actions.again() }
        }
        OtherButton("Close", action: actions.close)
    }
}
