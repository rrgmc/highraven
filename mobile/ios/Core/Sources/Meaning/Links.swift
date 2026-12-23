import Foundation

private let maxLink = 500
private let maxRepoName = 300
private let maxTagName = 100

/// Where a link comes from, which says what forms it may have.
public enum LinkKind: Sendable {
    case web, app, local, pullRequest, tag

    /// The page of a check, as the forge gives it: any host can be behind it, so it has to be as
    /// strict as `web`. Only the phone apps open one.
    case check
}

/// Whether a link may be opened. They come from other computers, and an app's link can do more than
/// show a session, so only the forms that are known here are.
public func mayOpen(_ kind: LinkKind, _ link: String) -> Bool {
    switch kind {
    case .web, .check: link.utf16.count <= maxLink && isWebAddress(link, schemes: ["https"])
    case .app, .local: isAppLink(link)
    case .pullRequest: isPullRequest(link)
    case .tag: isWebAddress(link, schemes: ["https", "http"]) && !link.utf8.contains { "?#".utf8.contains($0) }
    }
}

/// Where a session can be opened in its agent's own app or page. Each is empty when there is none.
public struct OpenLinks: Hashable, Sendable {
    /// A page, on any computer or phone.
    public var web: String
    /// The agent's app, on any device that has it.
    public var app: String
    /// The agent's app on the session's own computer, so never on a phone.
    public var local: String

    public init(web: String = "", app: String = "", local: String = "") {
        self.web = web
        self.app = app
        self.local = local
    }

    /// Keeps only what may be opened.
    public init(json: JSONObject) {
        func link(_ kind: LinkKind, _ key: String) -> String {
            let link = json.text(key)
            return !link.isEmpty && mayOpen(kind, link) ? link : ""
        }
        self.init(web: link(.web, "web"), app: link(.app, "app"), local: link(.local, "local"))
    }

    public var json: JSONObject {
        var json: JSONObject = [:]
        json.say("web", web)
        json.say("app", app)
        json.say("local", local)
        return json
    }
}

// The links are taken apart by hand: `URL` repairs what it is given, and a repaired link is not the
// one that was looked at.

/// A new agent's app adds its form here.
private func isAppLink(_ link: String) -> Bool {
    for start in ["claude://claude.ai/code/session_", "claude://claude.ai/epitaxy/local_"] {
        guard link.utf8.starts(with: start.utf8) else { continue }
        let id = link.utf8.dropFirst(start.utf8.count)
        return (1...100).contains(id.count) && id.allSatisfy { isPart($0, of: "-") }
    }
    return false
}

private func isPullRequest(_ link: String) -> Bool {
    guard link.utf8.count <= maxLink, let address = link.afterScheme(["https", "http"], exactly: true) else {
        return false
    }
    let parts = address.split(separator: UInt8(ascii: "/"), omittingEmptySubsequences: false)
    guard parts.count >= 5, isHost(parts[0], of: ".-", portDigits: 1...5, largestPort: nil), let number = parts.last,
        (1...9).contains(number.count), number.allSatisfy(isDigit), number.first != UInt8(ascii: "0")
    else { return false }
    func isAt(_ fromEnd: Int, _ word: String) -> Bool { parts[parts.count - fromEnd].elementsEqual(word.utf8) }
    let path: ArraySlice<Substring.UTF8View>
    if parts.count == 5 && isAt(2, "pull") {
        path = parts[1..<3]
    } else if parts.count >= 6 && isAt(2, "merge_requests") && isAt(3, "-") {
        path = parts[1..<(parts.count - 3)]
    } else {
        return false
    }
    let isPath = path.allSatisfy { part in
        !part.isEmpty && part.allSatisfy { isPart($0, of: "._-") }
            && ![".", "..", "-"].contains { part.elementsEqual($0.utf8) }
    }
    return isPath && path.reduce(parts[0].count) { $0 + 1 + $1.count } <= maxRepoName
}

/// A user before the host has no place in it, and neither has a host that is not written in ASCII.
private func isWebAddress(_ link: String, schemes: [String]) -> Bool {
    guard isAnAddress(Array(link.utf8)), let address = link.afterScheme(schemes, exactly: false) else { return false }
    let host = address.prefix { !"/?#".utf8.contains($0) }
    guard host.first == UInt8(ascii: "[") else { return isHost(host, of: "._-", portDigits: 0...5) }
    guard let end = host.firstIndex(of: UInt8(ascii: "]")) else { return false }
    let number = host[..<end].dropFirst()
    return !number.isEmpty && number.allSatisfy { hexDigit($0) != nil || ":.".utf8.contains($0) }
        && isPort(host[end...].dropFirst(), digits: 0...5)
}

/// "example.com:8080", with letters, digits and `others` in the name.
private func isHost(
    _ host: Substring.UTF8View, of others: String, portDigits: ClosedRange<Int>, largestPort: Int? = 65_535
) -> Bool {
    let name = host.prefix { $0 != UInt8(ascii: ":") }
    return !name.isEmpty && name.allSatisfy { isPart($0, of: others) }
        && isPort(host.dropFirst(name.count), digits: portDigits, largest: largestPort)
}

/// Also nothing at all.
private func isPort(_ port: Substring.UTF8View, digits: ClosedRange<Int>, largest: Int? = 65_535) -> Bool {
    guard port.first == UInt8(ascii: ":") else { return port.isEmpty }
    let number = port.dropFirst()
    guard digits.contains(number.count), number.allSatisfy(isDigit) else { return false }
    guard let largest else { return true }
    return number.reduce(0) { $0 * 10 + Int($1 - UInt8(ascii: "0")) } <= largest
}

private func isPart(_ byte: UInt8, of others: String) -> Bool {
    isLetter(byte) || isDigit(byte) || others.utf8.contains(byte)
}

/// Whether all of it can be in an address, as QUrl's strict mode has it.
private func isAnAddress(_ link: [UInt8]) -> Bool {
    link.indices.allSatisfy { at in
        switch link[at] {
        case UInt8(ascii: "%"):
            at + 2 < link.count && hexDigit(link[at + 1]) != nil && hexDigit(link[at + 2]) != nil
        case ...0x20, 0x7f: false
        case let byte: !"\"<>\\^`{|}".utf8.contains(byte)
        }
    }
}

extension String {
    /// What follows "https://", or nil when it has none of the schemes.
    fileprivate func afterScheme(_ schemes: [String], exactly: Bool) -> Substring.UTF8View? {
        for scheme in schemes {
            let start = utf8.prefix(scheme.utf8.count + 3)
            let isIt = start.elementsEqual((scheme + "://").utf8) { a, b in
                a == b || (!exactly && isLetter(a) && a | 0x20 == b)
            }
            if isIt { return utf8.dropFirst(start.count) }
        }
        return nil
    }
}

/// A tag's name that an address can hold as it is. Git allows more, which no release has.
func isTagName(_ name: String) -> Bool {
    guard let first = name.utf8.first, let last = name.utf8.last else { return false }
    return name.utf8.count <= maxTagName && name.utf8.allSatisfy { isPart($0, of: "._+/-") }
        && !"-./".utf8.contains(first) && !"/.".utf8.contains(last) && !name.hasSuffix(".lock")
        && !["..", "//", "/."].contains { name.contains($0) }
}

/// "host/path" as a repository is named here, with at least two parts in its path.
func isRepoName(_ repo: String) -> Bool {
    let parts = repo[...].utf8.split(separator: UInt8(ascii: "/"), omittingEmptySubsequences: false)
    return repo.utf8.count <= maxRepoName && parts.count >= 3
        && isHost(parts[0], of: ".-", portDigits: 1...maxRepoName, largestPort: nil)
        && parts.dropFirst().allSatisfy { part in
            !part.isEmpty && part.allSatisfy { isPart($0, of: "_.-") }
                && ![".", ".."].contains { part.elementsEqual($0.utf8) }
        }
}
