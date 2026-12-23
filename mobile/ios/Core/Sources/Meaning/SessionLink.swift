import Foundation

private let start = "highraven:session/"
private let longestLink = 1000

extension Session {
    /// The one of "highraven:session/claude:…", which ntfy's messages have. Empty when it is no such link.
    public static func id(ofLink link: String) -> String {
        let head = String(decoding: link.utf8.prefix(start.utf8.count), as: UTF8.self)
        guard link.utf16.count <= longestLink, areSame(head, start),
            let decoded = percentDecoded(String(decoding: link.utf8.dropFirst(start.utf8.count), as: UTF8.self))
        else { return "" }
        let id = trimmed(decoded)
        return id.unicodeScalars.contains(where: isControl) ? "" : id
    }

    /// The account to name where a session is opened: only when the agent has another one here too, as
    /// its app shows the sessions of one at a time. Empty otherwise.
    public func accountToOpenWith(among others: some Collection<Session>) -> String {
        others.contains { $0.agent == agent && !$0.account.isEmpty && $0.account != account } ? account : ""
    }
}
