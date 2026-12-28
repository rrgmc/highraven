import Foundation
import Meaning
import Observation

/// A collector that this device is paired with.
public struct PairedCollector: Hashable, Sendable, Identifiable {
    /// Why it takes this device's token no more, and never will again.
    public enum Ended: Hashable, Sendable {
        /// This device was taken off its list.
        case removed
        /// Another one took its place, which this device can pair with. Nil when it named none.
        case moved(to: NamedCollector?)
    }

    public var fingerprint: Fingerprint
    public var name: String
    /// The likeliest first.
    public var addresses: [Address]
    /// Nil when the Keychain does not give it: then this device has to pair again.
    public var token: Token?
    public var ended: Ended?

    public init(
        fingerprint: Fingerprint, name: String, addresses: [Address], token: Token?, ended: Ended? = nil
    ) {
        self.fingerprint = fingerprint
        self.name = name
        self.addresses = addresses
        self.token = token
        self.ended = ended
    }

    public var id: Fingerprint { fingerprint }
    public var needsPairing: Bool { token == nil || ended != nil }
}

public struct Collectors: Hashable, Sendable {
    public var all: [PairedCollector]
    /// Chosen by hand. Nil only while there is none.
    public var shown: PairedCollector?
    /// False until the file was read.
    public var isLoaded: Bool

    public init(all: [PairedCollector] = [], shown: PairedCollector? = nil, isLoaded: Bool = false) {
        self.all = all
        self.shown = shown
        self.isLoaded = isLoaded
    }

    public subscript(_ fingerprint: Fingerprint) -> PairedCollector? { all.first { $0.fingerprint == fingerprint } }

    /// Whether its sessions may stay on this device: not once it was taken off that collector's list.
    public func mayKeep(_ fingerprint: Fingerprint) -> Bool {
        self[fingerprint].map { $0.ended != .removed } ?? false
    }
}

/// The paired collectors, in one file, with their tokens in the Keychain.
///
/// What is vital happens as a whole, or it throws and nothing has changed. The rest counts at once,
/// and is lost with the app when the disk took no change.
@MainActor
@Observable
public final class CollectorList {
    private static let mostAddresses = 8

    public private(set) var state = Collectors()

    @ObservationIgnored private let file: URL
    @ObservationIgnored private let tokens: any TokenKeeper
    /// The file is there, and could not be read.
    @ObservationIgnored private var isUnreadable = false
    /// Told after each change, in the same moment.
    @ObservationIgnored private var listeners: [() -> Void] = []

    public init(file: URL, tokens: any TokenKeeper) {
        self.file = file
        self.tokens = tokens
    }

    func onChange(_ listener: @escaping () -> Void) { listeners.append(listener) }

    /// Once, before anything else.
    public func load() {
        let stored = StoredText(file)
        var json: JSONObject?
        if case .text(let text) = stored { json = jsonObject(of: text) }
        var all: [PairedCollector] = []
        for one in json?.objects("collectors").compactMap(collector(from:)) ?? []
        where !all.contains(where: { $0.fingerprint == one.fingerprint }) {
            all.append(one)
        }
        // A new installation has no file, and the Keychain may have the tokens of an old one. It is not
        // done for a file that cannot be read now, whose tokens are still good.
        if case .nothing = stored { try? tokens.removeAll(but: []) }
        if case .unreadable = stored { isUnreadable = true } else { isUnreadable = false }
        if json != nil { try? tokens.removeAll(but: Set(all.filter { $0.ended != .removed }.map(\.fingerprint))) }
        set(all, shown: Fingerprint(text: json?.text("shown") ?? ""))
    }

    /// For what could not be read before, as while the device was locked.
    public func readWhatIsMissing() {
        if isUnreadable { return load() }
        var all = state.all
        for place in all.indices where all[place].token == nil {
            all[place].token = tokens.token(of: all[place].fingerprint)
        }
        set(all, shown: state.shown?.fingerprint)
    }

    /// Adds one, or takes the place of the entry that it had. A collector that has stepped down for
    /// it leaves the list, and the new one shows if that one did. Otherwise what shows stays.
    public func add(_ new: NewlyPaired) throws {
        // One that could not be read is not written over: it has the others.
        if isUnreadable { throw CocoaError(.fileReadNoPermission) }
        let entry = PairedCollector(
            fingerprint: new.fingerprint, name: new.name, addresses: Array(new.addresses.prefix(Self.mostAddresses)),
            token: new.token)
        var all = state.all
        var shown = state.shown?.fingerprint
        let replaced = all.filter {
            if case .moved(let primary?) = $0.ended { primary.fingerprint == new.fingerprint } else { false }
        }
        if replaced.contains(where: { $0.fingerprint == shown }) { shown = new.fingerprint }
        if let place = all.firstIndex(where: { $0.fingerprint == new.fingerprint }) {
            all[place] = entry
        } else {
            all.append(entry)
        }
        all.removeAll(where: replaced.contains)
        let old = tokens.token(of: new.fingerprint)
        try tokens.keep(new.token, of: new.fingerprint)
        do {
            try write(all, shown)
        } catch {
            if let old { try? tokens.keep(old, of: new.fingerprint) } else { try? tokens.remove(of: new.fingerprint) }
            throw error
        }
        for one in replaced { try? tokens.remove(of: one.fingerprint) }
        set(all, shown: shown)
    }

    public func show(_ fingerprint: Fingerprint) {
        change(state.all, shown: fingerprint)
    }

    /// It may be at these too now, and has just answered at the first. That one comes first. The others
    /// come after those known already, as only the link names them, and it proves nothing.
    public func addAddresses(_ addresses: [Address], of fingerprint: Fingerprint) {
        changeOne(fingerprint) {
            $0.addresses = Array(
                (addresses.prefix(1) + $0.addresses + addresses).withoutRepeats.prefix(Self.mostAddresses))
        }
    }

    /// The token of a device that was removed opens nothing any more, so it goes.
    public func end(_ fingerprint: Fingerprint, _ ended: PairedCollector.Ended) {
        changeOne(fingerprint) {
            $0.ended = ended
            if ended == .removed { $0.token = nil }
        }
        if ended == .removed { try? tokens.remove(of: fingerprint) }
    }

    /// With its token.
    public func remove(_ fingerprint: Fingerprint) throws {
        let all = state.all.filter { $0.fingerprint != fingerprint }
        try write(all, state.shown?.fingerprint)
        // One that stays belongs to no collector any more, and goes at the next start.
        try? tokens.remove(of: fingerprint)
        set(all, shown: state.shown?.fingerprint)
    }

    private func changeOne(_ fingerprint: Fingerprint, _ how: (inout PairedCollector) -> Void) {
        var all = state.all
        guard let place = all.firstIndex(where: { $0.fingerprint == fingerprint }) else { return }
        how(&all[place])
        change(all, shown: state.shown?.fingerprint)
    }

    private func change(_ all: [PairedCollector], shown: Fingerprint?) {
        try? write(all, shown)
        set(all, shown: shown)
    }

    private func set(_ all: [PairedCollector], shown: Fingerprint?) {
        let next = Collectors(
            all: all, shown: all.first { $0.fingerprint == shown } ?? all.first, isLoaded: true)
        if next == state { return }
        state = next
        for tell in listeners { tell() }
    }

    private func write(_ all: [PairedCollector], _ shown: Fingerprint?) throws {
        var json: JSONObject = ["version": .integer(1), "collectors": .list(all.map { .object($0.json) })]
        if let shown = all.first(where: { $0.fingerprint == shown }) ?? all.first {
            json["shown"] = .text(shown.fingerprint.text)
        }
        try writeWhole(file, json.jsonText)
    }

    private func collector(from json: JSONObject) -> PairedCollector? {
        let name = json.text("name")
        guard let fingerprint = Fingerprint(text: json.text("fingerprint")), isShownName(name) else { return nil }
        let ended: PairedCollector.Ended? =
            switch json.text("ended") {
            case "removed": .removed
            case "moved": .moved(to: NamedCollector(json: json.object("primary")))
            default: nil
            }
        return PairedCollector(
            fingerprint: fingerprint, name: name,
            addresses: json.objects("addresses").compactMap {
                Address(typed: $0.text("host"), port: String($0.int("port")))
            },
            token: tokens.token(of: fingerprint), ended: ended)
    }
}

extension PairedCollector {
    /// As the file has it, without the token.
    fileprivate var json: JSONObject {
        var json: JSONObject = [
            "fingerprint": .text(fingerprint.text), "name": .text(name),
            "addresses": .list(addresses.map { .object(["host": .text($0.host), "port": .integer($0.port)]) }),
        ]
        switch ended {
        case nil: break
        case .removed: json["ended"] = .text("removed")
        case .moved(let primary):
            json["ended"] = .text("moved")
            json["primary"] = primary.map {
                .object(["name": .text($0.name), "fingerprint": .text($0.fingerprint.text)])
            }
        }
        return json
    }
}
