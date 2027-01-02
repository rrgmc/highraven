/// What the collector is asked to call a session: a title of mine, or the agent's own again when `text` is nil.
public struct NewTitle: Hashable, Sendable {
    /// The longest title, in characters of Unicode. The collector refuses a longer one.
    public static let most = 80

    public var text: String?

    public init(_ text: String?) { self.text = text }

    /// The start of what was typed that fits in a title. An emoji of several characters is kept as a whole or
    /// not at all.
    public static func fitting(_ typed: String) -> String {
        var fitting = typed
        while fitting.unicodeScalars.count > most { fitting.removeLast() }
        return fitting
    }
}

extension Session {
    /// What was `typed` as the title, in a field that began with the title `before`. Nil when it asks for nothing:
    /// then the session gets no title of mine, also when its agent changed its own meanwhile
    /// (docs/protocol.md, "My own titles").
    public func newTitle(before: String, typed: String) -> NewTitle? {
        let text = cleanLine(typed, maxLength: NewTitle.most)
        if Letters(text) == Letters(cleanLine(before, maxLength: NewTitle.most)) || Letters(text) == Letters(title) {
            return nil
        }
        if !text.isEmpty && !(isRenamed && Letters(text) == Letters(originalTitle)) { return NewTitle(text) }
        return isRenamed ? NewTitle(nil) : nil
    }
}
