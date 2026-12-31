import Foundation

/// How the rows of one list look: worked out once for the list, and not for each row.
public struct ListLook: Hashable, Sendable {
    public var look: SessionLook
    /// The same in all lists.
    public var rows: RowsLook
    /// The groups of the list. What they name has no category and no pill.
    public var group: [GroupLevel]
    /// Whether the collector has them, which says if a session's account needs its pill.
    public var hasSeveralAccounts: Bool
    /// The width of the widest numbers of the list, which the wide bars leave free where the lines of progress
    /// have no text. The app measures it. 0 where it does not matter.
    public var numbersWidth = 0.0

    public init(
        _ look: SessionLook = SessionLook(), rows: RowsLook = RowsLook(), group: [GroupLevel] = [],
        hasSeveralAccounts: Bool = false
    ) {
        self.look = look
        self.rows = rows
        self.group = group
        self.hasSeveralAccounts = hasSeveralAccounts
    }

    /// Without the project where that is after the title.
    public func pills(of session: Session) -> [RowPill] {
        allPills(of: session).filter { look.projectPlace != .afterTitle || $0.level != .project }
    }

    /// The project right after the title, in place of its pill.
    public func projectAtTitle(of session: Session) -> RowPill? {
        look.projectPlace == .afterTitle ? allPills(of: session).first { $0.level == .project } : nil
    }

    /// The project whose picture is before the lines of the row, also when its pill is hidden. Nil where the list
    /// has no pictures. Empty for a session without a project, whose place stays empty, so that all titles start at
    /// one place.
    public func picture(of session: Session) -> String? {
        look.projectPlace == .picture && !group.contains(.project) ? session.project : nil
    }

    private func allPills(of session: Session) -> [RowPill] {
        session.pills(look, group: group, hasSeveralAccounts: hasSeveralAccounts)
    }
}

/// What is behind a row, besides the plain ones.
public struct RowGround: Hashable, Sendable {
    /// One of every two.
    public var isStriped: Bool
    /// The session of its group that was active last. Its highlight goes before the stripe.
    public var isLatest: Bool
    /// It waits for me, which goes before both.
    public var needsMe: Bool

    public init(isStriped: Bool = false, isLatest: Bool = false, needsMe: Bool = false) {
        self.isStriped = isStriped
        self.isLatest = isLatest
        self.needsMe = needsMe
    }
}

/// How the highlight of the last active session goes, as on the desktop (docs/design.md, "The colors of the
/// rows"). In seconds.
public enum Highlight {
    /// After the last activity.
    public static let stays = 15.0
    public static let fades = 2.0

    /// From 1, all of it, to 0, so long after the last activity.
    public static func strength(at age: Double) -> Double { min(max(1 - (age - stays) / fades, 0), 1) }
}

extension [SessionList.Row] {
    /// By the ID of the session, for a list in this order. The stripes start again in each group, and the
    /// last active session goes before them. It is not marked where it is alone in its group, nor in a list
    /// by last activity, where its place says it already. One that needs me has that ground alone.
    public func grounds(_ look: RowsLook, order: SessionOrder) -> [String: RowGround] {
        let marksLatest = look.highlight != .off && order != .lastActivity
        if !look.stripes && !marksLatest && !look.edges { return [:] }
        var grounds: [String: RowGround] = [:]
        var members: [Session] = []
        func endGroup() {
            if look.stripes {
                for (at, one) in members.enumerated() where at % 2 == 1 { grounds[one.id] = RowGround(isStriped: true) }
            }
            if marksLatest, members.count > 1,
                let latest = members.max(by: { $0.lastEventAt.orOldest < $1.lastEventAt.orOldest })
            {
                grounds[latest.id, default: RowGround()].isLatest = true
            }
            if look.edges {
                for one in members where one.surelyNeedsMe { grounds[one.id] = RowGround(needsMe: true) }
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
