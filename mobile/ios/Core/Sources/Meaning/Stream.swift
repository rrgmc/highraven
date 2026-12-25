import Foundation

/// What the live stream says to a viewer (docs/protocol.md, "The live stream").
public enum StreamEvent: Hashable, Sendable {
    /// Load everything again. Always the first of a connection.
    case reset
    case sessionChanged(Session)
    case categoriesChanged(Categories)
    case looksChanged(PillLooks)
    case accountsChanged([Account])
    /// The feed has something new.
    case activityChanged
    case forgeTroublesChanged([ForgeTrouble])
    /// The tokens for GitHub and GitLab that the app has may be old.
    case forgeAccessChanged
    case noticed(Notice)
    /// The IDs of notices that I acted on at some device, so that no other one needs to show them.
    case noticesHandled(Set<Int>)
    /// This device has to be paired again: never try again with this token.
    case removed
    /// Another collector took this one's place: pair with it, and never try again with this token.
    case moved(to: NamedCollector?)

    /// Nil for an event that is not for a viewer, that only a newer version knows, or that makes no sense.
    public init?(event: String, data: String) {
        /// Nothing that is there is replaced by what was not read.
        func read() -> JSONObject? { jsonObject(of: data) }
        let known: StreamEvent? =
            switch event {
            case "reset": .reset
            case "session": read().map(Session.init(json:)).flatMap { $0.id.isEmpty ? nil : .sessionChanged($0) }
            case "categories": read().map { .categoriesChanged(Categories(json: $0)) }
            case "looks": read().map { .looksChanged(PillLooks(json: $0)) }
            case "accounts": read().map { .accountsChanged(Account.list(from: $0)) }
            case "activity": .activityChanged
            case "forges": read().map { .forgeTroublesChanged(ForgeTrouble.list(from: $0)) }
            case "forge_access": .forgeAccessChanged
            case "notice": read().map { .noticed(Notice(json: $0)) }
            case "handled": read().map { .noticesHandled(Set($0.integers("notices"))) }
            case "removed": .removed
            // The stream has ended all the same.
            case "moved": .moved(to: read().flatMap { NamedCollector(json: $0.object("primary")) })
            default: nil
            }
        guard let known else { return nil }
        self = known
    }
}

/// A collector that another one speaks of.
public struct NamedCollector: Hashable, Sendable {
    public var name: String
    public var fingerprint: Fingerprint

    public init(name: String, fingerprint: Fingerprint) {
        self.name = name
        self.fingerprint = fingerprint
    }

    /// Nil for one without a key, or with a name that may not be shown.
    public init?(json: JSONObject) {
        let name = json.text("name")
        guard let fingerprint = Fingerprint(text: json.text("fingerprint")), isShownName(name) else { return nil }
        self.init(name: name, fingerprint: fingerprint)
    }
}

/// The body of an answer that is an error (docs/protocol.md, "Errors").
public struct Refusal: Hashable, Sendable {
    /// "removed", "moved", "others_off", "pairing_closed" and so on; empty when it says none
    public var code: String
    public var message: String
    /// The collector in its place, for "moved".
    public var primary: NamedCollector?
    /// Why a pairing is over: "refused", "expired", "cancelled", "failed" or "unknown".
    public var reason: String
    /// The collector's own, for "protocol_version". Nil when it says none.
    public var version: Int?

    public init(json: JSONObject) {
        code = json.text("error")
        message = json.text("message")
        primary = NamedCollector(json: json.object("primary"))
        reason = json.text("reason")
        version = json.integerOrNil("version") == nil ? nil : json.int("version")
    }
}
