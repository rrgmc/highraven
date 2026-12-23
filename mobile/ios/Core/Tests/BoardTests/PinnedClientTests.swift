import Foundation
import Meaning
import Network
import Testing

@testable import Board

private let tls12 = tls_protocol_version_t.TLSv12.rawValue
private let tls13 = tls_protocol_version_t.TLSv13.rawValue

@Suite(.timeLimit(.minutes(2))) struct PinnedClientTests {
    /// The two ways to ask, for each of which the system wants the key checked in a place of its own.
    enum Form: CaseIterable {
        case data
        case bytes

        func ask(_ client: PinnedClient, _ address: Address) async throws -> Int? {
            let token = client.check.takesFirst ? nil : Token("hrv_" + String(repeating: "x", count: 43))
            let request = try #require(client.request(address, ["sessions"], [:], token, silence: .seconds(20)))
            let response =
                switch self {
                case .data: try await client.session.data(for: request).1
                case .bytes: try await client.session.bytes(for: request).1
                }
            return (response as? HTTPURLResponse)?.statusCode
        }
    }

    @Test(arguments: Form.allCases, [tls12, tls13])
    func aServerWithAnotherKeyGetsNoByteOfARequest(_ form: Form, _ version: UInt16) async throws {
        let server = try await LocalServer(.other, tls: version...version) { _ in .text(200, "{}") }
        let client = PinnedClient(key: TestIdentity.home.fingerprint)
        await #expect(throws: URLError.self) { try await form.ask(client, server.address) }
        #expect(client.check.hasRefused(server.address))
        try await waitUntil("the server has seen the end of it") {
            server.seen.opened > 0 && server.seen.ended == server.seen.opened
        }
        #expect(server.seen.bytes == 0)

        // Who knows its key reaches it, so the server does count what comes.
        #expect(try await form.ask(PinnedClient(key: TestIdentity.other.fingerprint), server.address) == 200)
        #expect(server.seen.bytes > 0)
        await server.close()
    }

    /// A resumed TLS session is not checked again, so it must not come from a client with another key.
    @Test(arguments: [tls12, tls13])
    func aSessionOfAnotherClientIsNotResumed(_ version: UInt16) async throws {
        let server = try await LocalServer(.home, tls: version...version) { _ in .text(200, "{}") }
        let right = PinnedClient(key: TestIdentity.home.fingerprint)
        #expect(await right.health(server.address) == .ok([:]))
        let before = server.seen.bytes
        #expect(await PinnedClient(key: TestIdentity.other.fingerprint).health(server.address) == .wrongKey)
        #expect(server.seen.bytes == before)
        await server.close()
    }

    @Test func aChangedKeyIsRefusedByTheSameClient() async throws {
        let first = try await LocalServer(.home) { _ in .text(200, "{}") }
        let client = PinnedClient(key: TestIdentity.home.fingerprint)
        #expect(await client.health(first.address) == .ok([:]))
        await first.close()
        let second = try await LocalServer(.other, port: first.port) { _ in .text(200, "{}") }
        #expect(await client.health(first.address) == .wrongKey)
        #expect(second.seen.bytes == 0)
        await second.close()
    }

    @Test func withoutAKeyTheFirstOneStaysAndNoTokenIsSent() async throws {
        let first = try await LocalServer(.home) { _ in .text(200, "{}") }
        let client = PinnedClient(key: nil)
        #expect(client.key == nil)
        #expect(await client.send("GET", first.address, ["sessions"], token: Token("hrv_x")) == .wrongKey)
        #expect(first.seen.opened == 0)
        #expect(await client.health(first.address) == .ok([:]))
        #expect(client.key == TestIdentity.home.fingerprint)
        await first.close()
        let second = try await LocalServer(.other, port: first.port) { _ in .text(200, "{}") }
        #expect(await client.health(first.address) == .wrongKey)
        #expect(second.seen.bytes == 0)
        #expect(client.key == TestIdentity.home.fingerprint)
        await second.close()
    }

    @Test func aRedirectIsNotFollowed() async throws {
        let other = try await LocalServer(.home) { _ in .text(200, "{}") }
        let link = "https://127.0.0.1:\(other.port)/pair"
        let server = try await LocalServer(.home) { _ in .text(307, "", headers: ["Location": link]) }
        let client = PinnedClient(key: TestIdentity.home.fingerprint)
        #expect(await client.send("POST", server.address, ["pair"]).status == 307)
        #expect(other.seen.opened == 0)
        await server.close()
        await other.close()
    }

    @Test func anAnswerThatIsTooLargeOrNoJsonIsNone() async throws {
        let server = try await LocalServer(.home) { asked in
            .text(200, asked.path == "/large" ? #"{"a": "\#(String(repeating: "x", count: 1000))"}"# : "hello")
        }
        let client = PinnedClient(key: TestIdentity.home.fingerprint)
        #expect(await client.send("GET", server.address, ["large"], most: 100) == .nonsense)
        #expect(await client.send("GET", server.address, ["large"]).json?.text("a").count == 1000)
        #expect(await client.send("GET", server.address, ["words"]) == .nonsense)
        await server.close()
    }

    /// A name or a filter with what an address could take for its own.
    @Test func whatIsAskedArrivesAsItWas() async throws {
        let server = try await LocalServer(.home) { asked in
            let query = asked.query["filter"].map(JSON.text) ?? .null
            let answer: JSONObject = ["path": .text(asked.path), "filter": query]
            return .text(200, answer.jsonText)
        }
        let client = PinnedClient(key: TestIdentity.home.fingerprint)
        let filter = "R&D + 50% = ü #1?"
        let answer = await client.send("GET", server.address, ["sessions", "claude:a b/c"], query: ["filter": filter])
        #expect(answer.json == ["path": .text("/sessions/claude:a b/c"), "filter": .text(filter)])
        await server.close()
    }

    /// Both on a new connection and on one that was used before, where the system may try again.
    @Test(arguments: [false, true])
    func whatIsAskedOnceIsNotAskedAgain(_ isUsed: Bool) async throws {
        let asked = Counter()
        let server = try await LocalServer(.home) { request in
            if request.path == "/healthz" { return .text(200, "{}") }
            asked.add()
            return .broken
        }
        let client = PinnedClient(key: TestIdentity.home.fingerprint)
        if isUsed { _ = await client.health(server.address) }
        let opened = server.seen.opened
        for method in ["POST", "PUT"] {
            let before = asked.count
            #expect(await client.send(method, server.address, ["pair"]) == .unreachable)
            #expect(asked.count == before + 1, "\(method)")
            if isUsed && method == "POST" { #expect(server.seen.opened == opened, "it was used again") }
            if isUsed { _ = await client.health(server.address) }
        }
        await server.close()
    }

    @Test func reachesTheAddressThatAnswers() async throws {
        let other = try await LocalServer(.other) { _ in .text(200, "{}") }
        let server = try await LocalServer(.home) { _ in .text(200, "{}") }
        let gone = Address(host: "127.0.0.1", port: 1)
        let client = PinnedClient(key: TestIdentity.home.fingerprint)
        let reached = await client.reach([gone, other.address, server.address], apart: .milliseconds(50))
        #expect(reached == .at(server.address, health: .ok([:])))
        #expect(other.seen.bytes == 0)
        // Another key says more than nobody at all.
        #expect(await client.reach([other.address, gone]) == .nowhere(.wrongKey))
        #expect(await client.reach([gone]) == .nowhere(.unreachable))
        #expect(await client.reach([]) == .nowhere(.unreachable))
        await server.close()
        await other.close()
    }

    /// One that never answers holds up nobody.
    @Test func aSilentAddressDoesNotHoldUpTheNext() async throws {
        let silent = try await LocalServer(.home) { _ in .stream(FakeStream()) }
        let server = try await LocalServer(.home) { _ in .text(200, "{}") }
        let client = PinnedClient(key: TestIdentity.home.fingerprint)
        let reached = await client.reach([silent.address, server.address], apart: .milliseconds(20))
        #expect(reached == .at(server.address, health: .ok([:])))
        await silent.close()
        await server.close()
    }

    @Test func aSilentStreamEnds() async throws {
        let server = try await LocalServer(.home) { _ in
            let stream = FakeStream()
            stream.send(": hello\n\n")
            return .stream(stream)
        }
        let client = PinnedClient(key: TestIdentity.home.fingerprint)
        var parts: [StreamPart] = []
        for await part in client.follow(server.address, ["stream"], token: Token("x"), silence: .seconds(1)) {
            parts.append(part)
        }
        #expect(parts.first == .heard)
        #expect(parts.last == .ended(.unreachable))
        await server.close()
    }

    @Test func aStreamOutlastsTheCollectorsSilence() {
        // Its comments come every 25 s, and the request's own limit is the one that counts.
        #expect(LiveBoard.Timing().silence > .seconds(30))
        let client = PinnedClient(key: TestIdentity.home.fingerprint)
        let request = client.request(Address(host: "home", port: 1), ["stream"], [:], nil, silence: .seconds(40))
        #expect(request?.timeoutInterval == 40)
    }

    @Test func nobodyWhoStopsListeningKeepsTheStream() async throws {
        let server = try await LocalServer(.home) { _ in
            let stream = FakeStream()
            stream.event("reset")
            return .stream(stream)
        }
        let client = PinnedClient(key: TestIdentity.home.fingerprint)
        for await part in client.follow(server.address, ["stream"], token: Token("x")) {
            if case .event = part { break }
        }
        client.close()
        try await waitUntil("the connection is closed") { server.seen.ended == 1 }
        await server.close()
    }
}

extension PinnedClient {
    fileprivate func health(_ address: Address) async -> Answer { await send("GET", address, ["healthz"]) }
}
