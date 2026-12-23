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
    /// The details of the session with this ID, as ntfy's messages have it. It names no collector.
    case session(String)
    /// This app has to be updated.
    case otherVersion
    /// Nothing that this app knows. It just opens.
    case nothing

    public init(_ link: String) {
        let sessionId = Session.id(ofLink: link)
        self =
            switch readPairingLink(link) {
            case .read(let link): .pair(PairingTarget(link))
            case .otherVersion: .otherVersion
            case .notALink: isSessionId(sessionId) ? .session(sessionId) : .nothing
            }
    }
}

private let longestId = 500

/// Whether a session can have this ID, by its look alone. The collector alone says whether one does.
public func isSessionId(_ text: String) -> Bool {
    // Two dots are no name but a step up, where the ID is a part of a path.
    !text.isEmpty && text.utf16.count <= longestId && text != "." && text != ".."
        && !text.unicodeScalars.contains { $0.properties.generalCategory == .control }
}
