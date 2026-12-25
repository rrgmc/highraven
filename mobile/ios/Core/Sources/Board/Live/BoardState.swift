import Meaning

public struct BoardState: Hashable, Sendable {
    /// Nil while this device is paired with none.
    public var collector: ShownCollector?
    public var link: LinkState
    /// The sessions that are not archived, in no order, and what goes with them.
    public var data: BoardData
    /// When `data` was last known to be true. Nil when there is none yet. Says nothing while connected.
    public var dataAt: Instant?
    /// False only until the app has read its files.
    public var isLoaded: Bool
    /// Which sessions sent a notification a short while ago. Not in the last copy, as they soon go.
    public var notices = NoticeMarks()

    public init(
        collector: ShownCollector? = nil, link: LinkState = .closed, data: BoardData = BoardData(),
        dataAt: Instant? = nil, isLoaded: Bool = false
    ) {
        self.collector = collector
        self.link = link
        self.data = data
        self.dataAt = dataAt
        self.isLoaded = isLoaded
    }

    /// What shows is what is. Without it, an empty list is no news, and changes are disabled.
    public var isLive: Bool { link == .connected }
}

public struct ShownCollector: Hashable, Sendable {
    public var fingerprint: Fingerprint
    public var name: String
    /// There are others to choose from, so its name should show.
    public var isOneOfSeveral: Bool

    public init(fingerprint: Fingerprint, name: String, isOneOfSeveral: Bool = false) {
        self.fingerprint = fingerprint
        self.name = name
        self.isOneOfSeveral = isOneOfSeveral
    }
}

/// How it stands between this device and the shown collector. Android calls it `Link`, a name that
/// SwiftUI has taken.
public enum LinkState: Hashable, Sendable {
    /// Nobody looks, so there is no connection.
    case closed
    /// The user has paused the app, so there is no connection until they resume it.
    case paused(since: Instant)
    /// With everything loaded.
    case connected
    /// Goes on by itself. The trouble is why the last try failed, and nil while the first one runs.
    case trying(since: Instant, Trouble?)
    /// Never again with this token: this device has to be paired again.
    case removed
    /// Another collector took its place, which this device can pair with. Nil when it named none.
    case moved(to: NamedCollector?)
    /// The Keychain does not give the token, so this device has to be paired again.
    case tokenLost
}

public enum Trouble: Hashable, Sendable, CaseIterable {
    /// Nothing answers, or the connection broke.
    case noAnswer
    /// Something else answers at that address. Nothing was sent to it.
    case wrongKey
    /// The system keeps this app from the local network, or still asks whether it may.
    case notAllowed
    /// A secondary that takes no other computers for now.
    case othersOff
    /// The collector speaks another version of the protocol.
    case otherVersion
    /// Another answer that is an error, or that makes no sense.
    case refused
}
