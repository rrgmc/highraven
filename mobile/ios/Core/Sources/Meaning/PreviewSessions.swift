import Foundation

/// The sessions of the preview of a session layout. They are invented and part of the app, so that every part of
/// a row shows: one asks something, one works through a list of tasks, one has seven branches, four of them with
/// a problem, and one failed. They differ in project and machine, and agree in account and agent. They are those
/// of the desktop (src/ui/sessions/PreviewSessions.cpp). Only the first one has news that I have not seen.
public enum PreviewSessions {
    /// 2026-12-01, 12:00 UTC. Their times stand still.
    public static let now = Instant(milliseconds: 1_796_126_400_000)

    /// In no group, whose name would hide its pills. By their start and not by the last activity, where the
    /// highlight never shows.
    public static let settings: SessionListSettings = {
        var settings = SessionListSettings()
        settings.group = []
        settings.order = .start
        return settings
    }()

    public static let list = SessionList(
        Session.list(from: jsonObject(of: sessions) ?? [:]), categories: Categories(), settings: settings, now: now)

    private static let sessions = """
        {"sessions": [
          {"id": "preview:question", "agent": "claude", "account": "work", "project": "shop", "machine": "air",
           "title": "Fix the login button on phones", "state": "needs_input", "status": {"kind": "needs_you"},
           "started_at": "2026-12-01T09:00:00Z", "last_prompt_at": "2026-12-01T09:00:00Z",
           "state_since": "2026-12-01T11:56:00Z", "unseen_since": "2026-12-01T11:56:00Z",
           "last_event_at": "2026-12-01T11:56:00Z",
           "needs": {"reason": "question", "message": "The print view has the old button too. Should I change it?",
             "options": ["Change it too", "Leave it"]},
           "summary": "The button is in its own row now, and all tests pass.", "summary_at": "2026-12-01T11:55:00Z",
           "tokens": {"context": 148000, "window": 200000},
           "repos": [\(repo("shop", "fix-login", 0))],
           "forge": [\(pull("shop", 123, #""review": "approved""#, passed: 14, running: 3))]},
          {"id": "preview:tasks", "agent": "claude", "account": "work", "project": "site", "machine": "mini",
           "title": "Dark theme for the blog", "state": "working", "status": {"kind": "working"},
           "started_at": "2026-12-01T08:00:00Z", "last_prompt_at": "2026-12-01T08:00:00Z",
           "state_since": "2026-12-01T11:48:00Z", "last_event_at": "2026-12-01T11:59:00Z",
           "summary": "The pages have both themes. The code examples come next.",
           "summary_at": "2026-12-01T11:47:00Z", "tokens": {"context": 43000, "window": 200000},
           "tasks": [{"text": "Find every fixed colour", "status": "completed"},
                     {"text": "Choose the dark colours", "status": "completed"},
                     {"text": "Use them in pages", "status": "completed"},
                     {"text": "Use them in the code examples", "status": "in_progress",
                      "started_at": "2026-12-01T11:48:00Z"},
                     {"text": "Compare both themes", "status": "pending"},
                     {"text": "Write down how to add a colour", "status": "pending"}],
           "tasks_since": "2026-12-01T08:00:00Z", "tasks_at": "2026-12-01T11:48:00Z",
           "repos": [\(repo("site", "dark-theme", 0))],
           "forge": [\(pull("site", 18, #""draft": true"#, passed: 8))]},
          {"id": "preview:branches", "agent": "claude", "account": "work", "project": "shop", "machine": "mini",
           "title": "Read the new tax rates", "state": "finished",
           "status": {"kind": "finished"},
           "work": {"kind": "pr_blocked", "reason": "conflict",
             "pull": "https://github.com/example/shop-cart/pull/41", "left": true},
           "started_at": "2026-12-01T07:00:00Z", "last_prompt_at": "2026-12-01T07:00:00Z",
           "state_since": "2026-12-01T11:34:00Z", "last_event_at": "2026-12-01T11:34:00Z",
           "summary": "All seven repositories have the new rates now.", "summary_at": "2026-12-01T11:34:00Z",
           "tokens": {"context": 112000, "window": 200000},
           "repos": [\(taxes.enumerated().map { repo($1, "tax-rates", $0) }.joined(separator: ", "))],
           "forge": [\(pull("shop", 150, #""review": "approved""#, passed: 16)),
             \(pull("shop-api", 88, passed: 9, running: 2)),
             \(pull("shop-cart", 41, #""mergeable": "conflicting""#, passed: 7)),
             \(pull("shop-mail", 12, passed: 4, failed: 1)),
             \(pull("shop-admin", 35, #""review": "changes_requested""#, passed: 8)),
             \(pull("shop-reports", 27, passed: 5, failed: 2)), \(pull("shop-docs", 9, passed: 3))]},
          {"id": "preview:failure", "agent": "claude", "account": "work", "project": "site", "machine": "air",
           "title": "Make the search find older posts", "state": "error", "status": {"kind": "failed"},
           "started_at": "2026-12-01T06:00:00Z", "last_prompt_at": "2026-12-01T06:00:00Z",
           "state_since": "2026-12-01T11:13:00Z", "last_event_at": "2026-12-01T11:13:00Z",
           "failure": {"reason": "limit", "limit": "five_hours", "until": "2026-12-01T13:35:00Z"},
           "tokens": {"context": 189000, "window": 200000},
           "tasks": [{"text": "Read how the index is made", "status": "completed"},
                     {"text": "Add the older posts", "status": "completed"},
                     {"text": "Measure its size", "status": "in_progress"},
                     {"text": "Compare the results", "status": "pending"}],
           "tasks_since": "2026-12-01T06:00:00Z", "tasks_at": "2026-12-01T11:10:00Z"}
        ]}
        """

    private static let taxes = [
        "shop", "shop-api", "shop-cart", "shop-mail", "shop-admin", "shop-reports", "shop-docs",
    ]

    /// The one at 0 is the last that the session worked in.
    private static func repo(_ name: String, _ branch: String, _ place: Int) -> String {
        """
        {"dir": "\(name)", "repo": "github.com/example/\(name)", "branch": "\(branch)",
         "touched_at": "2026-12-01T11:\(34 - place):00Z"}
        """
    }

    private static func pull(
        _ name: String, _ number: Int, _ more: String = #""review": """#, passed: Int, failed: Int = 0,
        running: Int = 0
    ) -> String {
        """
        {"dir": "\(name)", "repo": "github.com/example/\(name)", "pulls": [
          {"url": "https://github.com/example/\(name)/pull/\(number)", "number": \(number), "state": "open", \(more),
           "polled_at": "2026-12-01T12:00:00Z",
           "checks": {"state": "\(failed > 0 ? "failure" : running > 0 ? "pending" : "success")",
             "total": \(passed + failed + running), "passed": \(passed), "failed": \(failed), "running": \(running),
             "eta_seconds": 180}}]}
        """
    }
}
