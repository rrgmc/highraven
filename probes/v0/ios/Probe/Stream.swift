import Foundation

/// Milliseconds that count on while the device sleeps, unlike `SuspendingClock`.
func now() -> Int {
    Int(clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW) / 1_000_000)
}

/// GET /stream, connected again for as long as it is open. It logs every connect, end and reset.
@MainActor
final class Stream {
    private let setup: Setup
    private let host: Setup.Host
    // The collector sends a comment every 25 s, so more silence than this is a dead connection.
    private let silence: TimeInterval = 40
    private let pinned: PinnedSession
    private let onReset: () -> Void
    private var loop: Task<Void, Never>?
    private var reading: Task<Void, Error>?
    private var pause: Task<Void, Never>?
    private var isOpen = true
    private var hurry = false

    private let opened = now()
    private var lastHeard: Int?
    private var connects = 0, ends = 0, resets = 0, events = 0, comments = 0, longestSilence = 0

    init(_ setup: Setup, _ host: Setup.Host, onReset: @escaping () -> Void) {
        self.setup = setup
        self.host = host
        self.onReset = onReset
        pinned = PinnedSession(setup.fingerprint, silence: silence)
        loop = Task { await run() }
    }

    /// Give up the connection, if there is one, and the wait before the next.
    func connectAgain(_ why: String) {
        log("stream: connect again now, \(why)")
        hurry = true
        reading?.cancel()
        pause?.cancel()
    }

    var secondsSinceHeard: Int? { lastHeard.map { (now() - $0) / 1000 } }

    func close() {
        isOpen = false
        reading?.cancel()
        pause?.cancel()
        pinned.session.invalidateAndCancel()
        log(summary)
    }

    private var summary: String {
        "stream: open \((now() - opened) / 1000) s, \(connects) connects, \(ends) ends, \(resets) resets, "
            + "\(events) events, \(comments) comments, longest silence \(longestSilence / 1000) s"
    }

    private func run() async {
        var wait = 1
        while isOpen {
            let begin = now()
            hurry = false
            let next = Task { try await read() }
            reading = next
            do {
                try await next.value
                log("stream: ENDED by the collector after \((now() - begin) / 1000) s")
            } catch {
                let silence = secondsSinceHeard.map { ", last heard \($0) s ago" } ?? ""
                log("stream: ENDED after \((now() - begin) / 1000) s\(silence): \(described(error))")
            }
            ends += 1
            if now() - begin > 5000 { wait = 1 }
            guard isOpen else { break }
            if !hurry {
                log("stream: next try in \(wait) s")
                let seconds = wait
                let rest = Task { _ = try? await Task.sleep(for: .seconds(seconds)) }
                pause = rest
                await rest.value
            }
            wait = min(wait * 2, 30)
        }
    }

    private func read() async throws {
        guard var request = setup.request(host, "/stream") else { return }
        request.timeoutInterval = silence  // the request's own limit wins over the session's
        let begin = now()
        let (bytes, answer) = try await pinned.session.bytes(for: request)
        let status = (answer as? HTTPURLResponse)?.statusCode ?? 0
        guard status == 200 else { return log("stream: status \(status)") }
        connects += 1
        log("stream: CONNECTED to \(host.name) in \(now() - begin) ms")
        lastHeard = now()
        var name = ""
        // `lines` leaves the empty ones out, so an event is taken at its data.
        for try await line in bytes.lines {
            longestSilence = max(longestSilence, now() - (lastHeard ?? now()))
            lastHeard = now()
            if line.hasPrefix(":") {
                comments += 1
            } else if line.hasPrefix("event: ") {
                name = String(line.dropFirst(7))
            } else if line.hasPrefix("data: ") {
                events += 1
                log("stream: \(name), \(line.utf8.count) bytes")
                if name == "reset" {
                    resets += 1
                    onReset()
                }
                if name == "removed" { isOpen = false }
            }
        }
    }
}
