import Meaning

// What happened on the invented day of `SampleBoard.busy`, and on the days before it.

extension SampleBoard {
    /// A page of it. The filter does not count here.
    public nonisolated static func feed(_ query: FeedQuery, before: String, limit: Int) -> ActivityPage {
        let entries = happened.filter { !query.onlyNotices || $0.kind == .notice }
        let from = entries.firstIndex { $0.cursor == before }.map { $0 + 1 } ?? 0
        let page = Array(entries[from...].prefix(limit))
        let isLast = from + page.count == entries.count
        return ActivityPage(entries: page, more: isLast ? "" : page.last?.cursor ?? "", logStart: happened.last?.time)
    }

    private nonisolated static let happened = ActivityPage(json: read(newestFeed)).entries + older

    /// Enough of them for some pages: a turn each, of 20 minutes.
    private nonisolated static let older: [Activity] = (0..<130).flatMap { number in
        let session = busy.data.sessions[number % busy.data.sessions.count]
        let end = now.adding(seconds: -79_200 - number * 4_200)
        return [(SessionState.finished, SessionState.working, 0), (.working, .finished, 1200)].map { state, from, ago in
            var entry = Activity()
            entry.cursor = "o\(number).\(ago)"
            entry.time = end.adding(seconds: -ago)
            (entry.state, entry.from) = (state, from)
            (entry.sessionId, entry.title) = (session.id, session.title)
            (entry.project, entry.machine, entry.account) = (session.project, session.machine, session.account)
            return entry
        }
    }

    private nonisolated static let newestFeed = """
        {"entries": [
          {"cursor": "n16", "time": "2026-12-01T11:57:20Z", "kind": "notice", "detail": "may_need_input",
           "inferred": true, "session": "claude:login", "title": "Let people sign in with a key",
           "project": "example/shop", "machine": "desk", "account": "me@example.com"},
          {"cursor": "n15", "time": "2026-12-01T11:57:20Z", "kind": "state", "state": "needs_input",
           "from": "working", "inferred": true, "session": "claude:login",
           "title": "Let people sign in with a key", "project": "example/shop", "machine": "desk",
           "account": "me@example.com"},
          {"cursor": "n14", "time": "2026-12-01T11:52:05Z", "kind": "notice", "detail": "needs_input",
           "reason": "question", "question": "Should the search also look in orders that are older than a year?",
           "session": "claude:search", "title": "Add a search field to the order list",
           "project": "example/shop", "machine": "laptop", "account": "me@example.com"},
          {"cursor": "n13", "time": "2026-12-01T11:52:00Z", "kind": "need", "state": "needs_input",
           "reason": "question", "question": "Should the search also look in orders that are older than a year?",
           "session": "claude:search", "title": "Add a search field to the order list",
           "project": "example/shop", "machine": "laptop", "account": "me@example.com"},
          {"cursor": "n12", "time": "2026-12-01T11:48:00Z", "kind": "state", "state": "working", "from": "finished",
           "session": "claude:tests", "title": "Speed up the tests", "project": "example/shop",
           "machine": "desk"},
          {"cursor": "n11b", "time": "2026-12-01T11:46:00Z", "kind": "steps", "state": "working",
           "steps": ["Find the slow tests", "Run them side by side"], "session": "claude:tests",
           "title": "Speed up the tests", "project": "example/shop", "machine": "desk"},
          {"cursor": "n11", "time": "2026-12-01T11:44:00Z", "kind": "state", "state": "background",
           "from": "working", "subagents": 3, "session": "claude:links",
           "title": "Find the links that lead nowhere", "project": "example/docs", "machine": "laptop"},
          {"cursor": "n10", "time": "2026-12-01T11:41:00Z", "kind": "summary",
           "summary": "The field is there and finds orders by number, name and city. Older orders are left.",
           "session": "claude:search", "title": "Add a search field to the order list",
           "project": "example/shop", "machine": "laptop", "account": "me@example.com"},
          {"cursor": "n9b", "time": "2026-12-01T11:40:00Z", "kind": "pull", "state": "working",
           "pull": "https://github.com/example/shop/pull/41", "session": "claude:search",
           "title": "Add a search field to the order list", "project": "example/shop", "machine": "laptop",
           "account": "me@example.com"},
          {"cursor": "n9", "time": "2026-12-01T11:36:10Z", "kind": "notice", "detail": "error",
           "session": "claude:export", "title": "Export a map as a picture", "project": "example/map",
           "machine": "studio"},
          {"cursor": "n8", "time": "2026-12-01T11:36:00Z", "kind": "need", "state": "error",
           "failure": {"reason": "server"},
           "session": "claude:export", "title": "Export a map as a picture", "project": "example/map",
           "machine": "studio"},
          {"cursor": "n7", "time": "2026-12-01T11:20:00Z", "kind": "state", "state": "working", "from": "finished",
           "session": "claude:search", "title": "Add a search field to the order list",
           "project": "example/shop", "machine": "laptop", "account": "me@example.com"},
          {"cursor": "n6", "time": "2026-12-01T10:58:00Z", "kind": "stuck", "state": "working",
           "session": "claude:map", "title": "Draw the map with fewer tiles", "project": "example/map",
           "machine": "studio"},
          {"cursor": "n5", "time": "2026-12-01T10:02:10Z", "kind": "notice", "detail": "ready_to_merge",
           "status": {"kind": "ready_to_merge", "pull": "https://github.com/example/shop/pull/38"},
           "session": "claude:invoice", "title": "Send invoices as PDF", "project": "example/shop",
           "machine": "desk"},
          {"cursor": "n4", "time": "2026-12-01T10:02:00Z", "kind": "state", "state": "finished", "from": "working",
           "session": "claude:invoice", "title": "Send invoices as PDF", "project": "example/shop",
           "machine": "desk"},
          {"cursor": "n3", "time": "2026-12-01T09:20:00Z", "kind": "state", "state": "working", "from": "finished",
           "session": "claude:invoice", "title": "Send invoices as PDF", "project": "example/shop",
           "machine": "desk"},
          {"cursor": "n2", "time": "2026-12-01T07:30:10Z", "kind": "notice", "detail": "pr_merged",
           "session": "claude:start", "title": "Start the notes app faster", "project": "example/notes",
           "machine": "laptop"},
          {"cursor": "n1", "time": "2026-12-01T07:10:00Z", "kind": "end", "session": "claude:none", "title": "",
           "project": "example/notes", "machine": "laptop"}]}
        """
}
