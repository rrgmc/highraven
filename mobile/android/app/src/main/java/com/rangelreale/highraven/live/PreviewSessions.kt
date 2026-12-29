package com.rangelreale.highraven.live

import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.jsonObjectOf
import com.rangelreale.highraven.meaning.sessionsFrom

/**
 * The invented sessions of a layout's preview, as they are at [SampleBoard.now], so that every part of a
 * row shows: one asks something, one works through a list of tasks, one has seven branches, four of them
 * with a problem, and one failed. They differ in project and machine, and agree in account and agent.
 * They are those of the desktop (src/ui/sessions/PreviewSessions.cpp).
 */
val previewSessions: List<Session> by lazy { sessionsFrom(checkNotNull(jsonObjectOf(SESSIONS))) }

private const val SESSIONS = """
    {"sessions": [
      {"id": "preview:question", "agent": "claude", "machine": "air", "account": "work", "project": "shop",
       "title": "Fix the login button on phones", "state": "needs_input", "status": {"kind": "needs_you"},
       "state_since": "2026-12-01T11:56:00Z", "last_event_at": "2026-12-01T11:56:00Z",
       "unseen_since": "2026-12-01T11:56:00Z",
       "needs": {"reason": "question", "message": "The print view has the old button too. Should I change it?",
         "options": ["Change it too", "Leave it"]},
       "summary": "The button is in its own row now, and all tests pass.", "summary_at": "2026-12-01T11:55:00Z",
       "tokens": {"context": 148000, "window": 200000},
       "repos": [{"dir": ".", "repo": "github.com/example/shop", "branch": "fix-login", "touched_at": "2026-12-01T11:50:00Z"}],
       "forge": [{"dir": ".", "repo": "github.com/example/shop", "pulls": [
         {"url": "https://github.com/example/shop/pull/123", "number": 123, "state": "open", "review": "approved",
          "polled_at": "2026-12-01T12:00:00Z",
          "checks": {"state": "pending", "total": 17, "passed": 14, "running": 3, "eta_seconds": 180}}]}]},
      {"id": "preview:tasks", "agent": "claude", "machine": "mini", "account": "work", "project": "site",
       "title": "Dark theme for the blog", "state": "working", "status": {"kind": "working"},
       "state_since": "2026-12-01T11:48:00Z", "last_event_at": "2026-12-01T11:59:00Z",
       "tasks": [{"text": "Find every fixed colour", "status": "completed"},
                 {"text": "Choose the dark colours", "status": "completed"},
                 {"text": "Use them in pages", "status": "completed"},
                 {"text": "Use them in the code examples", "status": "in_progress", "started_at": "2026-12-01T11:48:00Z"},
                 {"text": "Compare both themes", "status": "pending"},
                 {"text": "Write down how to add a colour", "status": "pending"}],
       "tasks_at": "2026-12-01T11:48:00Z", "tasks_since": "2026-12-01T10:00:00Z",
       "summary": "The pages have both themes. The code examples come next.", "summary_at": "2026-12-01T11:47:00Z",
       "tokens": {"context": 43000, "window": 200000},
       "repos": [{"dir": ".", "repo": "github.com/example/site", "branch": "dark-theme", "touched_at": "2026-12-01T11:58:00Z"}],
       "forge": [{"dir": ".", "repo": "github.com/example/site", "pulls": [
         {"url": "https://github.com/example/site/pull/18", "number": 18, "state": "open", "draft": true,
          "checks": {"state": "success", "total": 8, "passed": 8}}]}]},
      {"id": "preview:branches", "agent": "claude", "machine": "mini", "account": "work", "project": "shop",
       "title": "Read the new tax rates", "state": "finished", "state_since": "2026-12-01T11:34:00Z",
       "status": {"kind": "finished"},
       "work": {"kind": "pr_blocked", "reason": "conflict", "pull": "https://github.com/example/shop-cart/pull/41", "left": true},
       "last_event_at": "2026-12-01T11:34:00Z",
       "summary": "All seven repositories have the new rates now.", "summary_at": "2026-12-01T11:34:00Z",
       "tokens": {"context": 112000, "window": 200000},
       "repos": [
         {"dir": ".", "repo": "github.com/example/shop", "branch": "tax-rates", "touched_at": "2026-12-01T11:34:00Z"},
         {"dir": "../shop-api", "repo": "github.com/example/shop-api", "branch": "tax-rates", "touched_at": "2026-12-01T11:33:00Z"},
         {"dir": "../shop-cart", "repo": "github.com/example/shop-cart", "branch": "tax-rates", "touched_at": "2026-12-01T11:32:00Z"},
         {"dir": "../shop-mail", "repo": "github.com/example/shop-mail", "branch": "tax-rates", "touched_at": "2026-12-01T11:31:00Z"},
         {"dir": "../shop-admin", "repo": "github.com/example/shop-admin", "branch": "tax-rates", "touched_at": "2026-12-01T11:30:00Z"},
         {"dir": "../shop-reports", "repo": "github.com/example/shop-reports", "branch": "tax-rates", "touched_at": "2026-12-01T11:29:00Z"},
         {"dir": "../shop-docs", "repo": "github.com/example/shop-docs", "branch": "tax-rates", "touched_at": "2026-12-01T11:28:00Z"}],
       "forge": [
         {"dir": ".", "repo": "github.com/example/shop", "pulls": [
           {"url": "https://github.com/example/shop/pull/150", "number": 150, "state": "open", "review": "approved",
            "checks": {"state": "success", "total": 16, "passed": 16}}]},
         {"dir": "../shop-api", "repo": "github.com/example/shop-api", "pulls": [
           {"url": "https://github.com/example/shop-api/pull/88", "number": 88, "state": "open", "polled_at": "2026-12-01T12:00:00Z",
            "checks": {"state": "pending", "total": 11, "passed": 9, "running": 2, "eta_seconds": 180}}]},
         {"dir": "../shop-cart", "repo": "github.com/example/shop-cart", "pulls": [
           {"url": "https://github.com/example/shop-cart/pull/41", "number": 41, "state": "open", "mergeable": "conflicting",
            "checks": {"state": "success", "total": 7, "passed": 7}}]},
         {"dir": "../shop-mail", "repo": "github.com/example/shop-mail", "pulls": [
           {"url": "https://github.com/example/shop-mail/pull/12", "number": 12, "state": "open",
            "checks": {"state": "failure", "total": 5, "passed": 4, "failed": 1}}]},
         {"dir": "../shop-admin", "repo": "github.com/example/shop-admin", "pulls": [
           {"url": "https://github.com/example/shop-admin/pull/35", "number": 35, "state": "open", "review": "changes_requested",
            "checks": {"state": "success", "total": 8, "passed": 8}}]},
         {"dir": "../shop-reports", "repo": "github.com/example/shop-reports", "pulls": [
           {"url": "https://github.com/example/shop-reports/pull/27", "number": 27, "state": "open",
            "checks": {"state": "failure", "total": 7, "passed": 5, "failed": 2}}]},
         {"dir": "../shop-docs", "repo": "github.com/example/shop-docs", "pulls": [
           {"url": "https://github.com/example/shop-docs/pull/9", "number": 9, "state": "open",
            "checks": {"state": "success", "total": 3, "passed": 3}}]}]},
      {"id": "preview:failure", "agent": "claude", "machine": "air", "account": "work", "project": "site",
       "title": "Make the search find older posts", "state": "error", "status": {"kind": "failed"},
       "state_since": "2026-12-01T11:13:00Z", "last_event_at": "2026-12-01T11:13:00Z",
       "failure": {"reason": "limit", "limit": "five_hours", "until": "2026-12-01T13:35:00Z"},
       "tasks": [{"text": "Read how the index is made", "status": "completed"},
                 {"text": "Add the older posts", "status": "completed"},
                 {"text": "Measure its size", "status": "in_progress", "started_at": "2026-12-01T11:10:00Z"},
                 {"text": "Compare the results", "status": "pending"}],
       "tasks_at": "2026-12-01T11:10:00Z", "tasks_since": "2026-12-01T09:00:00Z",
       "tokens": {"context": 189000, "window": 200000}}
    ]}
"""
