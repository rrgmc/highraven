import Foundation
import TestSupport
import Testing

@testable import Meaning

/// The cases of personal-ai-shared's spec/update-check/vectors that a phone can meet, as in Android's
/// `ReleaseTest`.
@Suite struct ReleaseTests {
    private let page = "https://example.com/r"

    @Test func versionsHaveAnOrder() {
        let inOrder = [
            "0.9.0", "1.0.0-1", "1.0.0-alpha", "1.0.0-alpha.1", "1.0.0-alpha.beta", "1.0.0-beta", "1.0.0-beta.2",
            "1.0.0-beta.11", "1.0.0-rc.1", "1.0.0", "1.0.1", "1.0.10", "1.0.4294967296", "1.9.0", "1.10.0", "2.0.0",
        ]
        for (i, one) in inOrder.enumerated() {
            for (j, other) in inOrder.enumerated() {
                #expect(compareVersions(one, other) == (i - j).signum(), "\(one) and \(other)")
            }
        }
        #expect(compareVersions("v1.2.3", "1.2.3") == 0)
        #expect(compareVersions("1.0.0-rc.1+sha.abc", "1.0.0-rc.1") == 0)
    }

    @Test(arguments: [
        "", "dev", "1.2", "1.2.3.4", "01.2.3", "1.2.3-01", "1.2.3-rc..1", "1.2.3-", " 1.2.3", "vv1.2.3", "1.-2.3",
        "1.2.3+", "1.2.3+a+b", "1.2.3-é", "١.2.3", "1.2.3\n",
    ])
    func whatIsNoVersion(_ odd: String) {
        #expect(compareVersions(odd, "1.0.0") == nil)
        #expect(compareVersions("1.0.0", odd) == nil)
    }

    private func manifest(_ version: String = "1.3.0", assets: String = #"{"ios": {}}"#) -> Manifest? {
        Manifest(#"{"schema": 1, "version": "\#(version)", "url": "\#(page)", "assets": \#(assets)}"#)
    }

    /// Unlike Android's, which has a file that the browser can install.
    @Test func theLinkIsThePageOfTheRelease() {
        let assets = #"{"ios": {"url": "https://example.com/a.ipa"}, "linux": {"url": "https://example.com/l"}}"#
        #expect(manifest(assets: assets)?.newer(than: "1.2.0") == Release(version: "1.3.0", link: page))
    }

    @Test(arguments: [#"{"android": {"url": "https://example.com/a.apk"}}"#, #"{"ios": null}"#, "{}", "[]"])
    func aReleaseWithoutThisAppIsNotTold(_ assets: String) throws {
        // It is a manifest all the same, so the check did not fail.
        #expect(try #require(manifest(assets: assets)).newer(than: "1.2.0") == nil)
    }

    @Test func onlyANewerOneCounts() throws {
        let manifest = try #require(manifest())
        #expect(manifest.newer(than: "1.2.9") != nil)
        #expect(manifest.newer(than: "1.3.0-rc.1") != nil)
        for current in ["1.3.0", "1.4.0", "dev"] { #expect(manifest.newer(than: current) == nil) }
    }

    @Test(arguments: [
        "", "<html>Not Found</html>", "[1]",
        #"{"schema": 2, "version": "9.0.0", "url": "https://example.com/r"}"#,
        #"{"schema": "1", "version": "9.0.0", "url": "https://example.com/r"}"#,
        #"{"version": "9.0.0", "url": "https://example.com/r"}"#,
        #"{"schema": 1, "version": "latest", "url": "https://example.com/r"}"#,
        #"{"schema": 1, "version": 1, "url": "https://example.com/r"}"#,
        #"{"schema": 1, "version": "9.0.0"}"#,
        #"{"schema": 1, "version": "9.0.0", "url": "/releases"}"#,
        #"{"schema": 1, "version": "9.0.0", "url": "javascript:alert(1)"}"#,
        #"{"schema": 1, "version": "9.0.0", "url": "http://example.com/r"}"#,
    ])
    func whatIsNoManifest(_ text: String) { #expect(Manifest(text) == nil) }

    @Test func aVersionThatFillsTheScreenIsNone() {
        #expect(manifest("9.0." + String(repeating: "9", count: 90)) != nil)
        #expect(manifest("9.0." + String(repeating: "9", count: 100)) == nil)
    }

    @Test func onceADay() {
        let now = time("2026-11-28T12:00:00Z")
        #expect(isCheckDue(last: nil, now: now))
        #expect(!isCheckDue(last: time("2026-11-27T12:00:01Z"), now: now))
        #expect(isCheckDue(last: time("2026-11-27T12:00:00Z"), now: now))
        #expect(isCheckDue(last: time("2027-01-01T00:00:00Z"), now: now))  // the clock was set back
    }

    @Test func notesWithoutTheirMarks() {
        let notes =
            "### Added\r\n\r\n- **File > Settings…** has `a page`, see [here](https://example.com).\n- Two\n"
        #expect(plainNotes(notes) == "Added\n\n• File > Settings… has a page, see here.\n• Two")
    }

    /// They are read at each start, so none may hold it up. Without a limit these take minutes.
    @Test(.timeLimit(.minutes(1)), arguments: ["[", "[](", "**", "`", "**a", " ", "#", "- "])
    func oddNotesTakeNoTime(_ part: String) {
        let notes = plainNotes(String(repeating: part, count: 1_000_000 / part.count))
        #expect(notes.unicodeScalars.count <= 20_001)
    }
}
