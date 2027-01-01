package com.rangelreale.highraven.live

import com.rangelreale.highraven.meaning.Categories
import com.rangelreale.highraven.meaning.NoticeList
import com.rangelreale.highraven.meaning.NoticeMarks
import com.rangelreale.highraven.meaning.PillLooks
import com.rangelreale.highraven.meaning.jsonObjectOf
import com.rangelreale.highraven.meaning.sessionsFrom
import com.rangelreale.highraven.store.BoardData

// More invented sessions, to look at the screens: every kind of row once. The iOS app has the same
// ones, in SampleSessions.swift.

/** A busy day of an invented person. */
val SampleBoard.Companion.busy: BoardState by lazy {
    SampleBoard.connected.copy(
        data = BoardData(
            sessions = sessionsFrom(read(BUSY_SESSIONS)),
            categories = Categories.fromJson(read(BUSY_CATEGORIES)),
            looks = PillLooks.fromJson(read(BUSY_LOOKS)),
            canRename = true,
        ),
        notices = NoticeMarks().with(NoticeList.fromJson(read(BUSY_NOTICES)), SampleBoard.now),
    )
}

private fun read(text: String) = checkNotNull(jsonObjectOf(text))

private const val BUSY_NOTICES = """
    {"notices": [
      {"id": 1, "kind": "needs_input", "session": "claude:search", "time": "2026-12-01T11:57:00Z"},
      {"id": 2, "kind": "pr_blocked", "session": "claude:keys", "time": "2026-12-01T11:59:30Z"}
    ], "newest": 2}
"""

private const val BUSY_CATEGORIES = """
    {"categories": [{"id": 1, "name": "Client work", "colour": "#e11d48"},
                    {"id": 2, "name": "Tools", "colour": "#0ea5e9"}], "projects": {"example/shop": 1}}
"""

/** An orange disk on a teal tile, as a PNG. */
internal const val SAMPLE_IMAGE =
    "iVBORw0KGgoAAAANSUhEUgAAAIAAAACAAgMAAAC+UIlYAAAACVBMVEUAAAAPdm75cxaVjRlxAAAAAXRSTlMAQObYZgAAATVJREFUeNrtmE0Sgy" +
        "AMhXHRI3Afj+BCXHAE7+MRWJhTtuMfoCGvFMd22r4t3yRhBpM8lZplDlKhtGHU+vObYdVsgEkIBPAhdApYqqhMUrWcYc2h00Ar3mG9RyUBtVzC" +
        "XAQEtAS0oMapSgRUMlBj4CYDzQmAloH2SwADlAtYIicBj/M9EQEdTRqSQD8DYwpYAsQh1DFAHCIEaBMPdB4YWMB6wLEAEZdDcRnCHBmADQHHAH" +
        "0IjAxAxFap2BKCIp4HbAy4fKCPgTEfIOLveR7Q7YHhesDuAfcH3gV8wnu44Nmf8G2W94fyHgXbIG6ksBWXd3s4UPBIgkMNjkU8WOFohsMdrwdw" +
        "wcAryktb0I+sixcs3uXuoNyhYBNU7rOglYNmENtJaEihpYWmGNtqaMyxtYc/B6TfC3csFTxBPPRkhwAAAABJRU5ErkJggg=="

private const val BUSY_LOOKS = """
    {"looks": [{"field": "machine", "value": "laptop", "icon": "lucide:laptop", "shows": "icon"},
               {"field": "account", "value": "me@example.com", "icon": "brand:claude", "shows": "text",
                "text": "mine"},
               {"field": "project", "value": "example/shop", "icon": "image:1c85ebe09688381734e6e621487ea5a0", "image": "$SAMPLE_IMAGE"},
               {"field": "project", "value": "example/docs", "icon": "lucide:book-open"}]}
"""

private const val BUSY_SESSIONS = """
    {"sessions": [
      {"id": "claude:search", "agent": "claude", "agent_version": "2.1.300", "machine": "laptop",
       "account": "me@example.com", "project": "example/shop", "cwd": "/home/me/projects/shop",
       "title": "Add a search field to the order list", "state": "needs_input",
       "state_since": "2026-12-01T11:52:00Z", "wait": "e1",
       "status": {"kind": "needs_you"},
       "work": {"kind": "pr_blocked", "reason": "checks_failed",
         "pull": "https://github.com/example/shop/pull/42"},
       "needs": {"reason": "question", "questions": 2,
         "message": "Should the search also look in orders that are older than a year?",
         "options": ["Yes, in all of them", "Only in the last year", "Ask in the search field"]},
       "open": {"web": "https://claude.ai/code/session_example"},
       "started_at": "2026-12-01T08:10:00Z", "last_event_at": "2026-12-01T11:52:00Z",
       "last_prompt_at": "2026-12-01T11:20:00Z",
       "summary": "The field is there and finds orders by number, name and city. Older orders are left.",
       "summary_at": "2026-12-01T11:41:00Z",
       "tasks": [{"text": "Read how the list is loaded", "status": "completed"},
                 {"text": "Add the field", "status": "completed"},
                 {"text": "Search in older orders", "status": "in_progress",
                  "started_at": "2026-12-01T11:40:00Z"},
                 {"text": "Write the tests", "status": "pending"}],
       "tasks_at": "2026-12-01T11:40:00Z", "tasks_since": "2026-12-01T10:40:00Z",
       "tokens": {"model": "claude-opus", "context": 142000, "window": 200000},
       "category": {"id": 1, "name": "Client work", "colour": "#e11d48", "source": "project"},
       "repos": [{"dir": ".", "repo": "github.com/example/shop", "branch": "order-search",
                  "touched_at": "2026-12-01T11:50:00Z"},
                 {"dir": "../search", "repo": "github.com/example/search", "branch": "main",
                  "touched_at": "2026-12-01T10:50:00Z"}],
       "forge": [{"dir": ".", "repo": "github.com/example/shop", "pulls": [
           {"url": "https://github.com/example/shop/pull/42", "number": 42,
            "title": "Search in the order list", "state": "open", "review": "changes_requested",
            "polled_at": "2026-12-01T11:58:00Z",
            "checks": {"state": "failure", "total": 9, "passed": 6, "failed": 1, "running": 1, "queued": 1,
              "eta_seconds": 200, "failing": [{"name": "Tests on Linux",
                "url": "https://github.com/example/shop/actions/runs/1"}]}},
           {"url": "https://github.com/example/shop/pull/40", "number": 40, "title": "Load the list in pages",
            "state": "merged"}]},
         {"dir": "../search", "repo": "github.com/example/search", "commit": {"sha": "abc",
            "default": true, "polled_at": "2026-12-01T11:58:00Z",
            "checks": {"state": "success", "total": 4, "passed": 4}}}]},
      {"id": "claude:login", "agent": "claude", "machine": "desk", "account": "me@example.com",
       "project": "example/shop", "title": "Let people sign in with a key", "state": "needs_input",
       "state_since": "2026-12-01T11:57:20Z", "state_event_at": "2026-12-01T11:56:00Z",
       "state_event": "PreToolUse", "state_confidence": "inferred", "status": {"kind": "needs_you"},
       "needs": {"reason": "permission", "tool": "Bash"}, "last_event_at": "2026-12-01T11:56:00Z",
       "category": {"id": 1, "name": "Client work", "colour": "#e11d48", "source": "project"},
       "tokens": {"context": 171000, "window": 200000},
       "repos": [{"dir": ".", "repo": "github.com/example/shop", "branch": "sign-in",
                  "touched_at": "2026-12-01T11:50:00Z"}]},
      {"id": "claude:invoice", "agent": "claude", "machine": "desk", "project": "example/shop",
       "title": "Send invoices as PDF", "state": "finished", "state_since": "2026-12-01T10:02:00Z",
       "status": {"kind": "finished"},
       "work": {"kind": "ready_to_merge", "pull": "https://github.com/example/shop/pull/38", "left": true},
       "summary": "Each order has its invoice as a PDF, and the mail to the customer links to it.",
       "summary_at": "2026-12-01T10:02:00Z", "last_event_at": "2026-12-01T10:02:00Z",
       "repos": [{"dir": ".", "repo": "github.com/example/shop", "branch": "invoices",
                  "touched_at": "2026-12-01T10:00:00Z"}],
       "forge": [{"dir": ".", "repo": "github.com/example/shop", "pulls": [
           {"url": "https://github.com/example/shop/pull/38", "number": 38, "title": "Invoices as PDF",
            "state": "open", "review": "approved", "mergeable": "mergeable",
            "checks": {"state": "success", "total": 9, "passed": 9}}]}]},
      {"id": "claude:tests", "agent": "claude", "machine": "desk", "project": "example/shop",
       "title": "Speed up the tests", "state": "working", "state_since": "2026-12-01T11:48:00Z",
       "status": {"kind": "working"}, "last_event_at": "2026-12-01T11:59:30Z",
       "tokens": {"context": 38000, "window": 200000},
       "tasks": [{"text": "Measure", "status": "completed"},
                 {"text": "Share the database", "status": "in_progress",
                  "started_at": "2026-12-01T11:55:00Z"},
                 {"text": "Run them side by side", "status": "pending"}],
       "tasks_at": "2026-12-01T11:55:00Z",
       "repos": [{"dir": ".", "repo": "github.com/example/shop", "branch": "fast-tests",
                  "touched_at": "2026-12-01T11:59:00Z"}]},
      {"id": "codex:docs", "agent": "codex", "machine": "desk", "project": "example/docs",
       "title": "Write the install steps for each system", "state": "finished",
       "state_since": "2026-12-01T09:15:00Z",
       "status": {"kind": "finished"},
       "work": {"kind": "not_landed", "reason": "not_pushed", "branch": "install-steps", "left": true},
       "summary": "The steps for Windows, macOS and Linux are written, with a picture for each.",
       "summary_at": "2026-12-01T09:15:00Z", "last_event_at": "2026-12-01T09:15:00Z",
       "category": {"id": 2, "name": "Tools", "colour": "#0ea5e9", "source": "session"},
       "repos": [{"dir": ".", "repo": "github.com/example/docs", "branch": "install-steps",
                  "touched_at": "2026-12-01T09:10:00Z"}]},
      {"id": "claude:links", "agent": "claude", "machine": "laptop", "project": "example/docs",
       "title": "Find the links that lead nowhere", "renamed": true, "original_title": "Check the docs", "state": "background",
       "state_since": "2026-12-01T11:44:00Z", "status": {"kind": "background"}, "subagents": 3,
       "subagent_runs": [
         {"id": "s1", "type": "Explore", "task": "Try the links of the first pages", "effort": "medium",
          "started_at": "2026-12-01T11:44:00Z"},
         {"id": "s2", "type": "general-purpose", "task": "Look up where the lost pages went", "parent": "s1",
          "started_at": "2026-12-01T11:52:00Z"},
         {"id": "s3", "type": "Explore", "task": "Try the links of the maps", "effort": "medium",
          "started_at": "2026-12-01T11:44:30Z", "ended_at": "2026-12-01T11:57:30Z"}],
       "cache": {"until": "2026-12-01T12:40:00Z", "tokens": 61000},
       "last_event_at": "2026-12-01T11:58:00Z",
       "summary": "Three agents read a third of the pages each.", "summary_at": "2026-12-01T11:44:00Z",
       "last_prompt_at": "2026-12-01T11:30:00Z",
       "progress": {"percent": 65, "guess": true, "done": 13, "total": 20, "eta_seconds": 2400, "every_seconds": 900,
         "goal": "Every link of the guide leads somewhere", "now": "The pages about maps",
         "next": "Mend the links that are left",
         "steps": [{"text": "List the pages", "status": "completed"},
                   {"text": "Try each link", "status": "in_progress"},
                   {"text": "Mend them", "status": "pending"}]},
       "progress_at": "2026-12-01T11:50:00Z",
       "tokens": {"model": "claude-opus", "effort": "medium", "context": 61000, "window": 200000}},
      {"id": "claude:style", "agent": "claude", "machine": "laptop", "project": "example/docs",
       "title": "Use the same words everywhere", "state": "finished", "state_since": "2026-12-01T11:31:00Z",
       "status": {"kind": "finished"},
       "last_event_at": "2026-12-01T11:31:00Z",
       "repos": [{"dir": ".", "repo": "github.com/example/docs", "branch": "same-words",
                  "touched_at": "2026-12-01T11:30:00Z"}],
       "forge": [{"dir": ".", "repo": "github.com/example/docs", "pulls": [
           {"url": "https://github.com/example/docs/pull/7", "number": 7, "title": "Use the same words",
            "state": "open", "polled_at": "2026-12-01T11:59:00Z",
            "checks": {"state": "pending", "total": 5, "passed": 3, "running": 2, "eta_seconds": 150}}]}]},
      {"id": "claude:map", "agent": "claude", "machine": "studio", "project": "example/map",
       "title": "Draw the map with fewer tiles", "state": "working", "stuck": true,
       "state_since": "2026-12-01T10:40:00Z", "status": {"kind": "working"},
       "last_event_at": "2026-12-01T10:58:00Z", "open": {"web": "https://claude.ai/code/session_map"}},
      {"id": "claude:colors", "agent": "claude", "machine": "studio", "project": "example/map",
       "title": "Colors that people with color blindness can tell apart", "state": "idle",
       "state_since": "2026-11-30T16:20:00Z", "status": {"kind": "idle"}, "stale": true,
       "last_event_at": "2026-11-30T16:20:00Z", "summary": "Two sets of colors to choose from.",
       "summary_at": "2026-11-30T16:20:00Z",
       "tasks": [{"text": "Collect", "status": "completed"}, {"text": "Choose", "status": "pending"}]},
      {"id": "claude:export", "agent": "claude", "machine": "studio", "project": "example/map",
       "title": "Export a map as a picture", "state": "error", "state_since": "2026-12-01T11:36:00Z",
       "failure": {"reason": "limit", "limit": "five_hours", "until": "2026-12-01T13:30:00Z"},
       "status": {"kind": "failed"}, "last_event_at": "2026-12-01T11:36:00Z"},
      {"id": "claude:draft", "agent": "claude", "machine": "desk", "project": "example/map",
       "title": "Read maps of the old format", "state": "finished", "state_since": "2026-12-01T08:45:00Z",
       "status": {"kind": "finished"},
       "last_event_at": "2026-12-01T08:45:00Z", "last_prompt_at": "2026-12-01T08:30:00Z",
       "progress": {"percent": 40, "done": 2, "total": 5, "now": "Read the old headers"},
       "progress_at": "2026-12-01T08:20:00Z",
       "repos": [{"dir": ".", "repo": "github.com/example/map", "branch": "old-format",
                  "touched_at": "2026-12-01T08:40:00Z"}],
       "forge": [{"dir": ".", "repo": "github.com/example/map", "pulls": [
           {"url": "https://github.com/example/map/pull/3", "number": 3, "title": "Old maps",
            "state": "open", "draft": true}]}]},
      {"id": "claude:keys", "agent": "claude", "machine": "studio", "account": "team@example.com",
       "project": "example/notes", "title": "Move every app to the new sign-in", "state": "finished",
       "state_since": "2026-12-01T11:12:00Z",
       "status": {"kind": "finished"},
       "work": {"kind": "pr_blocked", "reason": "conflict", "pull": "https://github.com/example/notes/pull/21", "left": true},
       "summary": "Seven apps use the new sign-in. Four of them still need a hand.",
       "summary_at": "2026-12-01T11:12:00Z", "last_event_at": "2026-12-01T11:12:00Z",
       "last_prompt_at": "2026-12-01T09:00:00Z",
       "tokens": {"context": 118000, "window": 200000},
       "tasks": [{"text": "Change the apps", "status": "completed"},
                 {"text": "Remove the old way", "status": "pending"}],
       "repos": [
         {"dir": ".", "repo": "github.com/example/notes", "branch": "new-sign-in",
          "touched_at": "2026-12-01T11:10:00Z"},
         {"dir": "../search", "repo": "github.com/example/search", "branch": "new-sign-in",
          "touched_at": "2026-12-01T11:00:00Z"},
         {"dir": "../api", "repo": "github.com/example/api", "branch": "sign-in-keys",
          "touched_at": "2026-12-01T10:50:00Z"},
         {"dir": "../mail", "repo": "github.com/example/mail", "branch": "new-sign-in",
          "touched_at": "2026-12-01T10:40:00Z"},
         {"dir": "../site", "repo": "github.com/example/site", "branch": "new-sign-in",
          "touched_at": "2026-12-01T10:30:00Z"},
         {"dir": "../tools", "repo": "github.com/example/tools", "branch": "new-sign-in",
          "touched_at": "2026-12-01T10:20:00Z"},
         {"dir": "../calendar", "repo": "github.com/example/calendar", "branch": "new-sign-in",
          "touched_at": "2026-12-01T10:10:00Z"}],
       "forge": [
         {"dir": ".", "repo": "github.com/example/notes", "pulls": [
           {"url": "https://github.com/example/notes/pull/21", "number": 21, "title": "New sign-in",
            "state": "open", "mergeable": "conflicting",
            "checks": {"state": "success", "total": 6, "passed": 6}}]},
         {"dir": "../search", "repo": "github.com/example/search", "pulls": [
           {"url": "https://github.com/example/search/pull/8", "number": 8, "title": "New sign-in",
            "state": "open", "review": "approved",
            "checks": {"state": "success", "total": 4, "passed": 4}}]},
         {"dir": "../api", "repo": "github.com/example/api", "pulls": [
           {"url": "https://github.com/example/api/pull/64", "number": 64, "title": "Sign in with keys",
            "state": "open", "polled_at": "2026-12-01T11:58:00Z",
            "checks": {"state": "failure", "total": 7, "passed": 4, "failed": 2, "running": 1}},
           {"url": "https://github.com/example/api/pull/65", "number": 65, "title": "Forget old keys",
            "state": "open", "draft": true}]},
         {"dir": "../mail", "repo": "github.com/example/mail", "pulls": [
           {"url": "https://github.com/example/mail/pull/12", "number": 12, "title": "New sign-in",
            "state": "open", "review": "changes_requested"}]},
         {"dir": "../site", "repo": "github.com/example/site", "pulls": [
           {"url": "https://github.com/example/site/pull/30", "number": 30, "title": "New sign-in",
            "state": "open", "polled_at": "2026-12-01T11:59:00Z",
            "checks": {"state": "pending", "total": 5, "passed": 3, "running": 2, "eta_seconds": 200}}]},
         {"dir": "../calendar", "repo": "github.com/example/calendar", "pulls": [
           {"url": "https://github.com/example/calendar/pull/5", "number": 5, "title": "New sign-in",
            "state": "open", "checks": {"state": "failure", "total": 3, "passed": 2, "failed": 1}}]}]},
      {"id": "claude:start", "agent": "claude", "machine": "laptop", "project": "example/notes",
       "title": "Start the notes app faster", "state": "finished", "state_since": "2026-12-01T07:30:00Z",
       "status": {"kind": "finished"}, "work": {"kind": "merged", "left": true}, "last_event_at": "2026-12-01T07:30:00Z",
       "summary": "It starts in half the time, and the change is merged.",
       "summary_at": "2026-12-01T07:30:00Z",
       "repos": [{"dir": ".", "repo": "github.com/example/notes", "branch": "main",
                  "touched_at": "2026-12-01T07:20:00Z"}],
       "forge": [{"dir": ".", "repo": "github.com/example/notes", "pulls": [
           {"url": "https://github.com/example/notes/pull/19", "number": 19, "title": "Start faster",
            "state": "merged"}],
           "tags": [{"name": "v1.4.0", "url": "https://github.com/example/notes/releases/tag/v1.4.0",
             "sha": "def", "checks": {"state": "pending", "total": 3, "passed": 1, "running": 2}}]}]}
    ]}
"""
