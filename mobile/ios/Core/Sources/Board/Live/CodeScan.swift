import Meaning

/// What the camera has seen, until it was the code of a collector.
public struct CodeScan: Hashable, Sendable {
    public enum Hint: Hashable, Sendable {
        /// The code of something else.
        case notALink
        /// The code of a newer collector: this app has to be updated.
        case otherVersion
    }

    public private(set) var hint: Hint?
    private var isDone = false

    public init() {}

    /// Where to pair, once: the camera sees the same code many times in a second.
    public mutating func saw(_ text: String) -> PairingTarget? {
        if isDone { return nil }
        switch readPairingLink(text) {
        case .read(let link):
            isDone = true
            return PairingTarget(link)
        case .notALink: hint = .notALink
        case .otherVersion: hint = .otherVersion
        }
        return nil
    }
}

/// What a link asks for that another app opened. It is a wish and no more: nothing happens before a
/// person says yes to it.
public enum OpenedLink: Hashable, Sendable {
    case pair(PairingTarget)
    /// This app has to be updated.
    case otherVersion
    /// Nothing that this app knows. It just opens.
    case nothing

    // `highraven:session/<id>`, from ntfy's messages, comes here too (`Session.id(ofLink:)`).
    public init(_ link: String) {
        self =
            switch readPairingLink(link) {
            case .read(let link): .pair(PairingTarget(link))
            case .otherVersion: .otherVersion
            case .notALink: .nothing
            }
    }
}
