import Foundation

/// How the rows of one list look: worked out once for the list, and not for each row.
public struct ListLook: Hashable, Sendable {
    public var look: SessionLook
    /// The groups of the list. What they name has no pill, and no category.
    public var group: [GroupLevel]
    /// In what the sessions of the list are not all alike: `SessionList.differing`.
    public var differing: Set<GroupLevel>

    public init(_ look: SessionLook = SessionLook(), group: [GroupLevel] = [], differing: Set<GroupLevel> = []) {
        self.look = look
        self.group = group
        self.differing = differing
    }

    public func pills(of session: Session) -> [RowPill] { session.pills(look, group: group, differing: differing) }
}

/// What is behind a row, besides the plain ones.
public enum RowGround: Hashable, Sendable {
    /// One of every two.
    case stripe
    /// The session of its group that was active last.
    case latest
}

extension [SessionList.Row] {
    /// By the ID of the session, for a list in this order. The stripes start again in each group, and the
    /// last active session goes before them. It is not marked where it is alone in its group, nor in a list
    /// by last activity, where its place says it already.
    public func grounds(_ look: SessionLook, order: SessionOrder) -> [String: RowGround] {
        let marksLatest = look.highlightsLatest && order != .lastActivity
        if !look.stripes && !marksLatest { return [:] }
        var grounds: [String: RowGround] = [:]
        var members: [Session] = []
        func endGroup() {
            if look.stripes { for (at, one) in members.enumerated() where at % 2 == 1 { grounds[one.id] = .stripe } }
            if marksLatest, members.count > 1,
                let latest = members.max(by: { $0.lastEventAt.orOldest < $1.lastEventAt.orOldest })
            {
                grounds[latest.id] = .latest
            }
            members = []
        }
        for row in self {
            if case .session(let session, _) = row { members.append(session) } else { endGroup() }
        }
        endGroup()
        return grounds
    }
}
