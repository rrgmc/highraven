// The rules of personal-ai-shared's spec/update-check, which the desktop has from its C++ library and
// Android from its `Release.kt`: how the update.json of a release is read, and when one is newer.

/// More than any real version has. The text of one goes into the title of a notice.
private let longestVersion = 100
/// Of the notes as they are written. Ours have a few thousand.
private let mostNotes = 20_000

/// A release that is newer than this app.
public struct Release: Hashable, Sendable {
    public var version: String
    /// Without the marks of Markdown. Can be empty.
    public var notes: String
    /// Its page. An `.ipa` has to be signed before a device takes it, so a link to the file helps nobody.
    public var link: String

    public init(version: String, notes: String = "", link: String) {
        self.version = version
        self.notes = notes
        self.link = link
    }
}

/// What an update.json says.
public struct Manifest: Hashable, Sendable {
    private let release: Release
    /// Whether the release has this app. Without it there is nothing to install.
    private let hasApp: Bool

    /// Nil for what is no manifest that this version knows.
    public init?(_ text: String) {
        guard let json = jsonObject(of: text), json.integerOrNil("schema") == 1 else { return nil }
        let version = json.text("version")
        let page = json.text("url")
        guard version.utf8.count <= longestVersion, Version(version) != nil, mayOpen(.web, page) else { return nil }
        release = Release(version: version, notes: plainNotes(json.text("notes")), link: page)
        hasApp = json.object("assets").objectOrNil("ios") != nil
    }

    /// The release, when it has this app and is newer than the version that runs.
    public func newer(than current: String) -> Release? {
        guard hasApp, let order = compareVersions(release.version, current), order > 0 else { return nil }
        return release
    }
}

private struct Version {
    var numbers: [Substring]
    var prerelease: [Substring]

    init?(_ text: String) {
        func parts(_ text: Substring) -> [Substring] { text.split(separator: ".", omittingEmptySubsequences: false) }
        func isPart(_ part: Substring) -> Bool {
            !part.isEmpty && part.utf8.allSatisfy { isLetter($0) || isDigit($0) || $0 == UInt8(ascii: "-") }
        }
        func hasLeadingZero(_ part: Substring) -> Bool { isNumber(part) && part.utf8.count > 1 && part.first == "0" }

        let whole = text.first == "v" || text.first == "V" ? text.dropFirst() : text[...]
        let build = whole.split(separator: "+", maxSplits: 1, omittingEmptySubsequences: false)
        let halves = build[0].split(separator: "-", maxSplits: 1, omittingEmptySubsequences: false)
        numbers = parts(halves[0])
        prerelease = halves.count > 1 ? parts(halves[1]) : []
        guard numbers.count == 3, numbers.allSatisfy(isNumber), prerelease.allSatisfy(isPart),
            !(numbers + prerelease).contains(where: hasLeadingZero),
            build.count == 1 || parts(build[1]).allSatisfy(isPart)
        else { return nil }
    }
}

private func isNumber(_ text: Substring) -> Bool { !text.isEmpty && text.utf8.allSatisfy(isDigit) }

private func compare<Value: Comparable>(_ one: Value, _ other: Value) -> Int {
    one == other ? 0 : one < other ? -1 : 1
}

/// Of any length, without leading zeros.
private func compareNumbers(_ one: Substring, _ other: Substring) -> Int {
    let lengths = compare(one.utf8.count, other.utf8.count)
    return lengths != 0 ? lengths : compare(one, other)
}

private func compareParts(_ one: Substring, _ other: Substring) -> Int {
    switch (isNumber(one), isNumber(other)) {
    case (true, true): compareNumbers(one, other)
    case (true, false): -1
    case (false, true): 1
    case (false, false): compare(one, other)
    }
}

/// Below 0, 0 or above 0, as Semantic Versioning orders them. Nil when one of them is no version.
func compareVersions(_ one: String, _ other: String) -> Int? {
    guard let a = Version(one), let b = Version(other) else { return nil }
    if let order = zip(a.numbers, b.numbers).lazy.map(compareNumbers).first(where: { $0 != 0 }) { return order }
    // A release is above its prereleases.
    if a.prerelease.isEmpty || b.prerelease.isEmpty { return compare(b.prerelease.count, a.prerelease.count) }
    if let order = zip(a.prerelease, b.prerelease).lazy.map(compareParts).first(where: { $0 != 0 }) { return order }
    return compare(a.prerelease.count, b.prerelease.count)
}

private let dayInSeconds = 24 * 60 * 60

/// Whether a day has passed since the last check. A clock that was set back counts as one.
public func isCheckDue(last: Instant?, now: Instant) -> Bool {
    guard let last else { return true }
    return last > now || last.adding(seconds: dayInSeconds) <= now
}

/// Markdown as a reader sees it, as far as our own notes use it.
///
/// The text comes from the network, so no pattern may take long for an odd one: each stops where it
/// could begin again.
func plainNotes(_ markdown: String) -> String {
    var text = markdown.replacing("\r\n", with: "\n")
    if text.unicodeScalars.count > mostNotes { text = String(text.unicodeScalars.prefix(mostNotes)) + "…" }
    text.replace(/^ {0,3}#{1,6} +/.anchorsMatchLineEndings(), with: "")
    text.replace(/^( *)[-*+] +/.anchorsMatchLineEndings()) { "\($0.1)• " }
    text.replace(/!?\[([^\[\]]*)\]\([^()]*\)/) { $0.1 }
    text.replace(/\*\*([^*]+)\*\*/) { $0.1 }
    text.replace(/`([^`]*)`/) { $0.1 }
    return trimmed(text)
}
