import Meaning
import Observation

/// What the menu of a session offers now, for every session of the shown collector.
public struct MenuOffer: Hashable, Sendable {
    /// Nil while this device is paired with none.
    public var collector: ShownCollector?
    /// Nothing can be changed with an old copy.
    public var isLive: Bool
    /// A collector that is too old for the looks of pills sends none.
    public var hasLooks: Bool

    public init(_ board: BoardState = BoardState()) {
        collector = board.collector
        isLive = board.isLive
        hasLooks = board.data.looks != nil
    }

    /// Whether a session takes a change: only one at a time.
    public func canChange(underWay: SessionChange?) -> Bool { isLive && underWay == nil }

    public func hasPills(_ session: Session) -> Bool { hasLooks && !session.pillOwners.isEmpty }
}

/// What the menu of a session opened: its categories, or its pills.
public struct MenuPage: Hashable, Sendable, Identifiable {
    public enum Kind: Hashable, Sendable {
        case categories
        case pills
    }

    /// Another one each time.
    public let id: Int
    public let kind: Kind
    /// As it was when the menu showed it.
    public let session: Session
    public let collector: Fingerprint
}

/// The page over the board that belongs to the menu of a session, for both layouts.
@MainActor
@Observable
public final class MenuDesk {
    public private(set) var page: MenuPage?

    @ObservationIgnored private let board: any SessionBoard
    @ObservationIgnored private let details: SessionDesk
    @ObservationIgnored private var count = 0

    public init(_ board: any SessionBoard, details: SessionDesk) {
        self.board = board
        self.details = details
    }

    public func open(_ kind: MenuPage.Kind, for session: Session) {
        guard let collector = board.state.collector else { return }
        count += 1
        page = MenuPage(id: count, kind: kind, session: session, collector: collector.fingerprint)
    }

    public func close() { page = nil }

    /// Closes only this one, as another can be open by now.
    public func close(_ page: MenuPage) {
        if self.page?.id == page.id { close() }
    }

    /// The session as it is now. The board seldom has an archived one, which its details have. Nil when it
    /// was archived elsewhere, or is gone.
    public func session(of page: MenuPage) -> Session? {
        guard isHere(page) else { return nil }
        if let session = board.state.data.session(page.session.id) { return session }
        guard let open = details.open, open.found == .here, open.target.sessionId == page.session.id else { return nil }
        return open.session
    }

    /// Another collector has other categories and looks, and a session with this ID is another one there.
    public func isHere(_ page: MenuPage) -> Bool { board.state.collector?.fingerprint == page.collector }
}
