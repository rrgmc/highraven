import Foundation
import Meaning
import TestSupport
import Testing

@testable import Board

/// None of them asks the network, as in Android's `UpdatesTest`.
@MainActor
@Suite(.timeLimit(.minutes(2))) final class UpdatesTests {
    private let folder = TestFolder()
    private var now = time("2026-12-23T10:00:00Z")
    private var asked = 0
    private var latest: String? = "1.4.0"
    private var assets = #"{"ios": {"url": "https://example.com/a.ipa"}}"#

    /// One run of the app.
    private func started(_ current: String = "1.3.0", file: URL? = nil) -> Updates {
        let now: @MainActor @Sendable () -> Instant = { self.now }
        return Updates(file: file ?? folder.url.appending(path: "updates.json"), current: current, now: now) {
            self.asked += 1
            return self.latest.map {
                #"{"schema": 1, "version": "\#($0)", "url": "https://example.com/r", "notes": "- New", "#
                    + #""assets": \#(self.assets)}"#
            }
        }
    }

    private func opened(_ current: String = "1.3.0") async -> UpdateState {
        let app = started(current)
        await app.appOpened()
        return app.state
    }

    @Test func tellsOnceOfANewerVersion() async {
        let first = started()
        await first.appOpened()
        let release = Release(version: "1.4.0", notes: "• New", link: "https://example.com/r")
        #expect(first.state == UpdateState(current: "1.3.0", release: release, isNews: true))
        // The system ended the app before the notice was seen: it is known without asking again.
        #expect(started().state.isNews)
        #expect(await opened().isNews)
        #expect(asked == 1)
        first.dismiss()
        #expect(!first.state.isNews)
        let later = await opened()
        #expect(!later.isNews)
        #expect(later.release?.version == "1.4.0")  // still in the settings

        now = now.adding(seconds: 24 * 60 * 60)
        latest = "1.5.0"
        #expect(await opened().isNews)
        #expect(await opened("1.5.0").release == nil)  // it was installed
    }

    @Test func asksOnceADay() async {
        latest = "1.3.0"
        let app = started()
        for _ in 1...3 { await app.appOpened() }
        #expect(asked == 1)
        #expect(app.state == UpdateState(current: "1.3.0"))
        now = now.adding(seconds: 24 * 60 * 60)
        await app.appOpened()
        #expect(asked == 2)
    }

    @Test func isSilentWithoutANetwork() async {
        latest = nil
        let app = started()
        for _ in 1...2 { await app.appOpened() }
        #expect(await opened() == UpdateState(current: "1.3.0"))  // also after another start
        #expect(asked == 1)
        #expect(app.state == UpdateState(current: "1.3.0"))
        await app.checkNow()
        #expect(app.state.answer == .failed)
    }

    /// What was known stays when a later check fails.
    @Test func aFailedCheckForgetsNothing() async {
        let app = started()
        await app.checkNow()
        latest = "no version"
        await app.checkNow()
        #expect(app.state.answer == .failed)
        #expect(app.state.release?.version == "1.4.0")
    }

    @Test func canBeTurnedOff() async {
        started().setOn(false)
        let app = started()
        await app.appOpened()
        #expect(!app.state.isOn)
        #expect(asked == 0)
        await app.checkNow()
        #expect(app.state.release?.version == "1.4.0")
        #expect(app.state.answer == .none)
        latest = "1.3.0"
        await app.checkNow()
        #expect(app.state.answer == .latest)
    }

    @Test func aReleaseWithoutThisAppIsNotTold() async {
        assets = #"{"android": {"url": "https://example.com/a.apk"}}"#
        let app = started()
        await app.appOpened()
        #expect(app.state == UpdateState(current: "1.3.0"))
        await app.checkNow()
        #expect(app.state.answer == .latest)
    }

    @Test func aBuildWithoutAVersionDoesNotAsk() async {
        _ = await opened(Updates.unversioned)
        #expect(asked == 0)
    }

    @Test func worksWithoutADisk() async throws {
        let file = folder.url.appending(path: "not a folder")
        try FileManager.default.createDirectory(at: folder.url, withIntermediateDirectories: true)
        try Data().write(to: file)
        let app = started(file: file.appending(path: "updates.json"))
        await app.appOpened()
        #expect(app.state.isNews)
        app.dismiss()
        #expect(!app.state.isNews)
    }

    /// The one that is asked for by hand waits for the one that had begun.
    @Test func asksOnlyOnceAtATime() async throws {
        let (answers, answer) = AsyncStream.makeStream(of: String.self)
        var asked = 0
        let app = Updates(file: folder.url.appending(path: "updates.json"), current: "1.3.0") {
            asked += 1
            for await text in answers { return text }
            return nil
        }
        let automatic = Task { await app.appOpened() }
        try await waitUntil("it asks") { asked == 1 }
        await app.checkNow()
        #expect(app.state.answer == .asking)
        answer.yield(#"{"schema": 1, "version": "1.3.0", "url": "https://example.com/r"}"#)
        await automatic.value
        #expect(app.state.answer == .latest)
        #expect(asked == 1)
    }

    // The request, to a server on this computer.

    private func source(_ server: LocalServer, _ path: String, limit: Duration = .seconds(20)) -> ManifestSource {
        ManifestSource(
            version: "1.3.0", link: "https://127.0.0.1:\(server.port)\(path)", limit: limit,
            judge: KeyCheck(expected: TestIdentity.home.fingerprint))
    }

    @Test func asksWithNothingButItsVersion() async throws {
        let (requests, seen) = AsyncStream.makeStream(of: Asked.self)
        let server = try await LocalServer(.home) { asked in
            seen.yield(asked)
            let more = ["Location": "/cdn/update.json", "Set-Cookie": "a=b; Path=/; Secure"]
            return asked.path == "/latest" ? .text(302, "", headers: more) : .text(200, "{}")
        }
        #expect(await source(server, "/latest").fetch() == "{}")
        seen.finish()
        var paths: [String] = []
        for await asked in requests {
            paths.append(asked.path)
            #expect(asked.headers["user-agent"] == "highraven/1.3.0")
            #expect(asked.headers["accept-language"] == "en")
            let usual: Set = ["host", "accept", "accept-encoding", "accept-language", "connection", "user-agent"]
            #expect(Set(asked.headers.keys).subtracting(usual).isEmpty)
            #expect(asked.query.isEmpty && asked.body.isEmpty)
        }
        #expect(paths == ["/latest", "/cdn/update.json"])
        await server.close()
    }

    @Test func takesNoOddAnswer() async throws {
        let largest = ManifestSource.largest
        let server = try await LocalServer(.home) { asked in
            switch asked.path {
            case "/most": .text(200, String(repeating: "x", count: largest))
            case "/large": .text(200, String(repeating: "x", count: largest + 1))
            case "/broken": .broken
            case "/plain": .text(302, "{}", headers: ["Location": "http://127.0.0.1:1/update.json"])
            default: .text(404, "{}")
            }
        }
        #expect(await source(server, "/most").fetch()?.utf8.count == largest)
        for path in ["/large", "/broken", "/plain", "/none"] {
            #expect(await source(server, path).fetch() == nil, "\(path)")
        }
        await server.close()
    }

    /// One without a length, which goes on and on.
    @Test func anAnswerWithoutAnEndIsGivenUp() async throws {
        let stream = FakeStream()
        let server = try await LocalServer(.home) { _ in .stream(stream) }
        for _ in 0...16 { stream.send(String(repeating: "x", count: 64 * 1024)) }
        #expect(await source(server, "/").fetch() == nil)
        await server.close()
    }

    @Test func aSilentServerIsGivenUp() async throws {
        let server = try await LocalServer(.home) { _ in .stream(FakeStream()) }
        #expect(await source(server, "/", limit: .milliseconds(50)).fetch() == nil)
        await server.close()
    }

    @Test func aServerThatTheSystemDoesNotTrustIsAskedNothing() async throws {
        let server = try await LocalServer(.home) { _ in .text(200, "{}") }
        #expect(await ManifestSource(version: "1.3.0", link: "https://127.0.0.1:\(server.port)/").fetch() == nil)
        #expect(server.seen.bytes == 0)
        await server.close()
    }

    @Test func asksOnlyWithTLS() async {
        #expect(mayOpen(.web, ManifestSource.link))
        #expect(await ManifestSource(version: "1.3.0", link: "http://127.0.0.1:1/").fetch() == nil)
    }
}
