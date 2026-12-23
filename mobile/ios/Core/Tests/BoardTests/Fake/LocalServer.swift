import Foundation
import Network
import Security
import os

@testable import Board

/// What a server was asked.
struct Asked: Sendable {
    var method = ""
    var path = ""
    var query: [String: String] = [:]
    /// The names in small letters.
    var headers: [String: String] = [:]
    var body = Data()
}

enum Reply: Sendable {
    case text(Int, String, headers: [String: String] = [:])
    case stream(FakeStream)
    /// The connection breaks in place of an answer.
    case broken
}

/// A stream that says what the test wants, when it wants it.
final class FakeStream: Sendable {
    fileprivate let parts: AsyncStream<String>
    private let writer: AsyncStream<String>.Continuation

    init() {
        (parts, writer) = AsyncStream.makeStream()
    }

    func send(_ text: String) { writer.yield(text) }

    func event(_ name: String, _ data: String = "{}", id: String = "") {
        send("event: \(name)\n" + (id.isEmpty ? "" : "id: \(id)\n") + "data: \(data)\n\n")
    }

    func end() { writer.finish() }
}

/// An HTTPS server on this computer alone. It ends TLS itself, so it knows what really reached it.
final class LocalServer: Sendable {
    struct Seen {
        /// Connections that a client opened, and those that are over.
        var opened = 0
        var ended = 0
        /// Bytes of requests, after the handshake.
        var bytes = 0
    }

    private let listener: NWListener
    private let queue = DispatchQueue(label: "server")
    private let state = OSAllocatedUnfairLock(initialState: Seen())
    private let open = OSAllocatedUnfairLock(uncheckedState: [NWConnection]())
    let port: Int

    var seen: Seen { state.withLock { $0 } }
    var address: Address { Address(host: "127.0.0.1", port: port) }

    init(
        _ identity: TestIdentity, port: Int = 0,
        tls: ClosedRange<UInt16> = tls_protocol_version_t.TLSv12.rawValue...tls_protocol_version_t.TLSv13.rawValue,
        answer: @escaping @Sendable (Asked) async -> Reply
    ) async throws {
        let options = NWProtocolTLS.Options()
        let security = options.securityProtocolOptions
        guard let local = sec_identity_create(identity.identity),
            let oldest = tls_protocol_version_t(rawValue: tls.lowerBound),
            let newest = tls_protocol_version_t(rawValue: tls.upperBound)
        else { throw CancellationError() }
        sec_protocol_options_set_local_identity(security, local)
        sec_protocol_options_set_min_tls_protocol_version(security, oldest)
        sec_protocol_options_set_max_tls_protocol_version(security, newest)
        let parameters = NWParameters(tls: options)
        parameters.allowLocalEndpointReuse = true
        parameters.requiredLocalEndpoint = .hostPort(
            host: "127.0.0.1", port: NWEndpoint.Port(rawValue: UInt16(port)) ?? .any)
        listener = try NWListener(using: parameters)
        let (states, tell) = AsyncStream.makeStream(of: NWListener.State.self)
        listener.stateUpdateHandler = { tell.yield($0) }
        listener.newConnectionHandler = { [state, open, queue] connection in
            state.withLock { $0.opened += 1 }
            open.withLockUnchecked { $0.append(connection) }
            connection.stateUpdateHandler = { now in
                switch now {
                case .ready:
                    Task {
                        await serve(connection, count: { size in state.withLock { $0.bytes += size } }, answer)
                        connection.cancel()
                    }
                case .failed, .waiting: connection.cancel()
                case .cancelled: state.withLock { $0.ended += 1 }
                default: break
                }
            }
            connection.start(queue: queue)
        }
        listener.start(queue: queue)
        for await now in states {
            if case .failed(let error) = now { throw error }
            if case .ready = now { break }
        }
        self.port = Int(listener.port?.rawValue ?? 0)
    }

    /// Also breaks every connection. Afterwards its port is free.
    func close() async {
        for connection in open.withLockUnchecked({ $0 }) { connection.cancel() }
        let (states, tell) = AsyncStream.makeStream(of: Void.self)
        listener.stateUpdateHandler = { if case .cancelled = $0 { tell.finish() } }
        listener.cancel()
        for await _ in states {}
    }
}

private func serve(
    _ connection: NWConnection, count: @Sendable (Int) -> Void, _ answer: @Sendable (Asked) async -> Reply
) async {
    var received = Data()
    /// False at the end of the connection.
    func readMore() async -> Bool {
        let (part, isOver) = await withCheckedContinuation { continuation in
            connection.receive(minimumIncompleteLength: 1, maximumLength: 64 * 1024) { part, _, isOver, error in
                continuation.resume(returning: (part ?? Data(), isOver || error != nil))
            }
        }
        count(part.count)
        received += part
        return !part.isEmpty || !isOver
    }
    func write(_ text: String) async -> Bool {
        await withCheckedContinuation { continuation in
            connection.send(
                content: Data(text.utf8), completion: .contentProcessed { continuation.resume(returning: $0 == nil) })
        }
    }
    while true {
        let end = Data("\r\n\r\n".utf8)
        while received.range(of: end) == nil {
            guard await readMore() else { return }
        }
        guard let head = received.range(of: end) else { return }
        var asked = readHead(String(decoding: received[..<head.lowerBound], as: UTF8.self))
        received = Data(received[head.upperBound...])
        let size = Int(asked.headers["content-length"] ?? "") ?? 0
        while received.count < size {
            guard await readMore() else { return }
        }
        asked.body = Data(received.prefix(size))
        received = Data(received.dropFirst(size))
        switch await answer(asked) {
        case .broken: return
        case .text(let status, let text, let headers):
            let more = headers.map { "\($0): \($1)\r\n" }.joined()
            let head = "HTTP/1.1 \(status) .\r\nContent-Type: application/json\r\n\(more)"
            let size = status == 204 ? "" : "Content-Length: \(text.utf8.count)\r\n"
            guard await write("\(head)\(size)\r\n\(text)") else { return }
        case .stream(let stream):
            guard await write("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nConnection: close\r\n\r\n") else {
                return
            }
            // A client sends nothing more, so what comes now is the end.
            connection.receive(minimumIncompleteLength: 1, maximumLength: 1) { _, _, _, _ in connection.cancel() }
            for await part in stream.parts {
                guard await write(part) else { return }
            }
            return
        }
    }
}

private func readHead(_ text: String) -> Asked {
    var asked = Asked()
    let lines = text.components(separatedBy: "\r\n")
    let first = lines[0].split(separator: " ").map(String.init)
    asked.method = first[0]
    let parts = URLComponents(string: first[1])
    asked.path = parts?.path ?? ""
    for item in parts?.queryItems ?? [] { asked.query[item.name] = item.value ?? "" }
    for line in lines.dropFirst() {
        guard let colon = line.firstIndex(of: ":") else { continue }
        asked.headers[line[..<colon].lowercased()] =
            line[line.index(after: colon)...].trimmingCharacters(in: .whitespaces)
    }
    return asked
}

/// Counts from any thread.
final class Counter: Sendable {
    private let state = OSAllocatedUnfairLock(initialState: 0)
    var count: Int { state.withLock { $0 } }
    func add() { state.withLock { $0 += 1 } }
}
