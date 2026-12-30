/// Whether an entry tells something, or only that a state changed or what another entry says too.
struct Telling: Hashable {
    var isTold = false
    /// Of a question: until it was answered, in seconds. Nil when that is not known, or not over.
    var waited: Int?
}

/// A session that waits for me, and the entry that says so.
private struct Wait {
    var entry: Int
    var state: SessionState
    /// By a question or a failure.
    var isExplained = false
}

extension [Activity] {
    /// For each of these entries, newest first, of one session or of many. A state that waits for me is told only
    /// where no question or failure explains it. The same rules as src/ui/data/TellingEntries.cpp.
    var telling: [Telling] {
        var told = [Telling](repeating: Telling(), count: count)
        var waits: [String: Wait] = [:]
        for (at, entry) in enumerated().reversed() {
            let wait = waits[entry.sessionId]
            func end() {
                guard let wait, wait.state == .needsInput else { return }
                told[wait.entry].waited = self[wait.entry].time.orOldest.seconds(to: entry.time.orOldest)
            }
            switch entry.kind {
            case .start, .end:
                told[at].isTold = true
                end()
                waits[entry.sessionId] = nil
            case .state:
                // A filter can leave out what came in between, and then the end of the wait too.
                let goesOnFromIt = wait != nil && (entry.from == nil || entry.from == wait?.state)
                if goesOnFromIt && entry.state == wait?.state { continue }
                if goesOnFromIt { end() }
                waits[entry.sessionId] = nil
                if entry.state == .needsInput || entry.state == .error {
                    told[at].isTold = true
                    waits[entry.sessionId] = Wait(entry: at, state: entry.state)
                }
            case .need:
                told[at].isTold = true
                guard let wait else { continue }
                if wait.isExplained { end() } else { told[wait.entry].isTold = false }
                waits[entry.sessionId] = Wait(entry: at, state: wait.state, isExplained: true)
            case .notice: told[at].isTold = !repeated.contains(entry.detail)
            case .stuck, .summary, .steps, .pull, .tag, .compact: told[at].isTold = true
            }
        }
        return told
    }
}

/// The notices of what the entries of the session say themselves.
private let repeated: Set = ["needs_input", "may_need_input", "error", "stuck", "turn_finished"]
