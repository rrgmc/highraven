import Foundation

/// What a session belongs to, as a pill of its row.
public struct RowPill: Hashable, Sendable {
    /// One of the `GroupLevel.pills`.
    public var level: GroupLevel
    public var value: String
    /// Without its name.
    public var isIcon: Bool

    /// Nil for a level that has no pill.
    public var field: PillField? { PillField(rawValue: level.rawValue) }
}

extension GroupLevel {
    /// What has a pill, in the order of the pills.
    public static let pills: [GroupLevel] = [.project, .account, .agent, .machine]

    /// Those of the `pills` in which the sessions are not all alike. Of the account: whether the collector has
    /// several, whichever these sessions have, as one at work of several still has to say which it is.
    static func differing(in sessions: [Session], accounts: [Account]) -> Set<GroupLevel> {
        Set(
            pills.filter { level in
                if level == .account { return accounts.areSeveral }
                let first = sessions.first.map { Letters(level.value(of: $0)) }
                return sessions.contains { Letters(level.value(of: $0)) != first }
            })
    }
}

extension Session {
    /// Its pills in a list with these groups, whose sessions differ in `differing` (`SessionList.differing`).
    /// What the groups name has none.
    public func pills(_ look: SessionLook, group: [GroupLevel], differing: Set<GroupLevel>) -> [RowPill] {
        GroupLevel.pills.compactMap { level in
            let value = level.value(of: self)
            let field = look.field(at: level)
            let isHidden = field == .hidden || (field == .whenDifferent && !differing.contains(level))
            if value.isEmpty || group.contains(level) || isHidden { return nil }
            return RowPill(level: level, value: value, isIcon: field == .icon)
        }
    }
}
