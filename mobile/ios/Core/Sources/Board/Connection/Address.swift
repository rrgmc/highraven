import Foundation
import Meaning

/// The port of a collector that has no other.
public let usualPort = 47611

/// Where a collector may be. Whoever answers there has to have its key, so this is never trusted.
public struct Address: Hashable, Sendable, CustomStringConvertible {
    /// A name, or an address: IPv6 without brackets.
    public let host: String
    public let port: Int

    public init(host: String, port: Int) {
        self.host = host
        self.port = port
    }

    /// What a person typed, whose host may have the port behind it. Nil when it cannot be one.
    public init?(typed host: String, port: String) {
        let text = host.trimmingCharacters(in: .whitespacesAndNewlines)
        var place = text[...]
        var itsPort = ""[...]
        if let bracketed = text.wholeMatch(of: /\[([^\]]*)\](?::([0-9]+))?/) {
            place = bracketed.1
            itsPort = bracketed.2 ?? ""
        } else if text.count(where: { $0 == ":" }) == 1, let colon = text.firstIndex(of: ":") {
            place = text[..<colon]
            itsPort = text[text.index(after: colon)...]
        }
        let typed = itsPort.isEmpty ? port.trimmingCharacters(in: .whitespacesAndNewlines) : String(itsPort)
        guard typed.utf8.count <= 5, typed.allSatisfy({ $0.isASCII && $0.isNumber }),
            let number = typed.isEmpty ? usualPort : Int(typed), (1...65_535).contains(number)
        else { return nil }
        self.init(host: String(place), port: number)
        guard isPossible else { return nil }
    }

    public var description: String { "\(hostInLink):\(port)" }

    /// It asks no name service, so it fails at once while the system asks about the local network
    /// (docs/platforms.md, "iOS"). A name waits for its whole time limit then.
    var isLiteral: Bool { LiteralAddress(host) != nil }

    private var hostInLink: String { host.contains(":") ? "[\(host)]" : host }

    private var isPossible: Bool {
        if host.isEmpty || host.contains(where: { $0.isWhitespace || "/?#@%\\[]".contains($0) }) { return false }
        return host.contains(":") ? isLiteral : url(path: []) != nil
    }

    /// Each part of the path is one, whatever is in it, and so is each value of the query.
    func url(path: [String], query: [String: String] = [:]) -> URL? {
        func encoded(_ text: String) -> String? { text.addingPercentEncoding(withAllowedCharacters: .unreserved) }
        var parts = URLComponents()
        parts.scheme = "https"
        parts.host = hostInLink
        parts.port = port
        parts.percentEncodedPath = "/" + path.compactMap(encoded).joined(separator: "/")
        if !query.isEmpty {
            // By hand, as `queryItems` leaves a "+", which others read as a space.
            parts.percentEncodedQuery = query.sorted { $0.key < $1.key }
                .compactMap { key, value in encoded(key).flatMap { key in encoded(value).map { "\(key)=\($0)" } } }
                .joined(separator: "&")
        }
        return parts.url
    }
}

extension CharacterSet {
    /// What needs no "%" anywhere in a link (RFC 3986).
    fileprivate static let unreserved = CharacterSet(
        charactersIn: "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~")
}

extension [Address] {
    /// Addresses before names, else in the order that they have.
    var literalsFirst: [Address] { filter(\.isLiteral) + filter { !$0.isLiteral } }

    /// Each once, the first of two that are the same.
    var withoutRepeats: [Address] {
        var seen: Set<Address> = []
        return filter { seen.insert($0).inserted }
    }

    /// As a sentence has them.
    public var text: String { map(\.description).joined(separator: ", ") }
}
