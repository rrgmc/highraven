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
}

extension Session {
    /// For its page: each with its name, whatever a list leaves out.
    public var allPills: [RowPill] {
        GroupLevel.pills.compactMap { level in
            let value = level.value(of: self)
            return value.isEmpty ? nil : RowPill(level: level, value: value, isIcon: false)
        }
    }

    /// Its pills in a list with these groups. What the groups name has none, and the account has one only with
    /// `hasSeveralAccounts`: whether the collector has them, whichever this list has.
    public func pills(_ look: SessionLook, group: [GroupLevel], hasSeveralAccounts: Bool) -> [RowPill] {
        GroupLevel.pills.compactMap { level in
            let value = level.value(of: self)
            let field = look.field(at: level)
            if value.isEmpty || field == .hidden || group.contains(level) { return nil }
            if level == .account && !hasSeveralAccounts { return nil }
            return RowPill(level: level, value: value, isIcon: field == .icon)
        }
    }
}
