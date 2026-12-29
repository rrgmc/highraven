package com.rangelreale.highraven.live

import com.rangelreale.highraven.meaning.ActivityPage
import com.rangelreale.highraven.meaning.ChosenLook
import com.rangelreale.highraven.meaning.FeedQuery
import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.HoursDay
import com.rangelreale.highraven.meaning.HoursRequest
import com.rangelreale.highraven.meaning.SessionHistory
import com.rangelreale.highraven.meaning.jsonObjectOf
import com.rangelreale.highraven.meaning.sessionsFrom
import com.rangelreale.highraven.meaning.usageFrom
import com.rangelreale.highraven.store.BoardData
import java.time.Instant
import kotlinx.coroutines.awaitCancellation
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.MutableSharedFlow
import kotlinx.coroutines.flow.MutableStateFlow

/** An invented board, for previews and tests. Set [state] to show another. */
class SampleBoard(start: BoardState = connected) : Board {
    override val state = MutableStateFlow(start)
    override val notices: Flow<CollectorNews> = MutableSharedFlow()
    override val activity = MutableSharedFlow<Unit>(extraBufferCapacity = 8)

    /** What [history] and [session] answer. */
    @Volatile
    var histories: (sessionId: String, before: String) -> SessionHistory? = { _, _ -> SessionHistory(ActivityPage()) }

    /** What [feed] answers. */
    @Volatile
    var feeds: suspend (query: FeedQuery, before: String, limit: Int) -> ActivityPage? = { _, _, _ -> ActivityPage() }

    @Volatile
    var sessions: (sessionId: String) -> FoundSession = { id ->
        state.value.data.sessions.find { it.id == id }?.let(FoundSession::Here) ?: FoundSession.Unknown
    }

    /** What [hours] answers. */
    @Volatile
    var days: suspend (request: HoursRequest) -> HoursAnswer = { HoursAnswer.Here(someHours) }

    /** What [change] answers. It changes [state] itself where the collector would tell of it. */
    @Volatile
    var changes: suspend (sessionId: String, change: SessionChange) -> ChangeAnswer = { _, _ -> ChangeAnswer.Done }

    /** What [setLook] answers. It changes [state] itself where the collector would tell of it. */
    @Volatile
    var looks: suspend (chosen: ChosenLook) -> LookAnswer = { LookAnswer.Done }

    override fun tryNow() = Unit

    override suspend fun history(sessionId: String, before: String) = histories(sessionId, before)

    override suspend fun feed(collector: Fingerprint, query: FeedQuery, before: String, limit: Int) =
        if (state.value.isLive && state.value.collector?.fingerprint == collector) feeds(query, before, limit) else null

    override suspend fun hours(request: HoursRequest) = days(request)

    override suspend fun session(sessionId: String) = sessions(sessionId)

    override suspend fun keepArchived(): Nothing = awaitCancellation()

    override suspend fun change(collector: Fingerprint, sessionId: String, change: SessionChange) =
        if (state.value.isLive && state.value.collector?.fingerprint == collector) changes(sessionId, change) else ChangeAnswer.NoAnswer

    override suspend fun setLook(collector: Fingerprint, chosen: ChosenLook) =
        if (state.value.isLive && state.value.collector?.fingerprint == collector) looks(chosen) else LookAnswer.NoAnswer

    companion object {
        /** When [connected] is. */
        val now: Instant = Instant.parse("2026-12-01T12:00:00Z")

        private val home = ShownCollector(checkNotNull(Fingerprint.fromText("0123456789abcdef".repeat(4))), "Home")

        private val some = sessionsFrom(
            checkNotNull(
                jsonObjectOf(
                    """
                    {"sessions": [
                      {"id": "claude:1", "agent": "claude", "machine": "laptop", "project": "example/shop",
                       "title": "Add a search field", "state": "needs_input", "state_since": "2026-12-01T11:52:00Z", "wait": "e1",
                       "needs": {"reason": "question", "message": "Should the search also look in old orders?"},
                       "last_event_at": "2026-12-01T11:52:00Z"},
                      {"id": "claude:2", "agent": "claude", "machine": "desk", "project": "example/shop",
                       "title": "Speed up the tests", "state": "working", "state_since": "2026-12-01T11:58:00Z",
                       "last_event_at": "2026-12-01T11:59:30Z",
                       "tasks": [{"text": "Measure", "status": "completed"}, {"text": "Share the database", "status": "in_progress"}]},
                      {"id": "codex:3", "agent": "codex", "machine": "desk", "project": "example/docs",
                       "title": "Write the install steps", "state": "finished", "state_since": "2026-12-01T10:15:00Z",
                       "last_event_at": "2026-12-01T10:15:00Z"}
                    ]}
                    """,
                ),
            ),
        )

        /** Of the day of [now], until then. */
        val someHours = HoursDay.fromJson(
            checkNotNull(
                jsonObjectOf(
                    """
                    {"day": "2026-12-01", "today": "2026-12-01", "first_day": "2026-11-24", "hours": [
                      {"start": "2026-12-01T12:00:00Z", "end": "2026-12-01T13:00:00Z", "current": true, "needs_input": 1,
                       "counted_seconds": 0, "lines": [], "sessions": []},
                      {"start": "2026-12-01T11:00:00Z", "end": "2026-12-01T12:00:00Z", "needs_input": 1, "ended": 2,
                       "worked_seconds": 4500, "counted_seconds": 4500,
                       "lines": [{"session": "claude:1", "title": "Add a search field", "project": "example/shop", "machine": "laptop",
                         "summary": "The field finds old orders too", "summary_at": "2026-12-01T11:40:00Z", "state": "needs_input"}],
                       "sessions": [
                         {"session": "claude:2", "title": "Speed up the tests", "project": "example/shop", "machine": "desk",
                          "worked_seconds": 3000, "background_seconds": 1200, "idle_seconds": 600, "counted_seconds": 3000},
                         {"session": "claude:1", "title": "Add a search field", "project": "example/shop", "machine": "laptop",
                          "worked_seconds": 1500, "waiting_seconds": 480, "counted_seconds": 1500}]},
                      {"start": "2026-12-01T10:00:00Z", "end": "2026-12-01T11:00:00Z", "stuck": 1,
                       "worked_seconds": 900, "counted_seconds": 900, "lines": [],
                       "sessions": [{"session": "codex:3", "title": "Write the install steps", "project": "example/docs",
                         "machine": "desk", "worked_seconds": 900, "counted_seconds": 900}]}
                    ]}
                    """,
                ),
            ),
        )

        /** Two accounts, one of them near its limit, and one that has none. */
        val someUsage = usageFrom(
            checkNotNull(
                jsonObjectOf(
                    """
                    {"usage": [
                      {"agent": "claude", "account_id": "a1", "account_place": "~/.claude", "machine": "laptop", "taken_at": "2026-12-01T11:56:00Z",
                       "limits": [{"minutes": 300, "used": 12, "resets_at": "2026-12-01T14:00:00Z"},
                         {"minutes": 10080, "used": 40, "resets_at": "2026-12-05T15:00:00Z"},
                         {"minutes": 10080, "scope": "Fable", "used": 3}]},
                      {"agent": "codex", "account_id": "b2", "account_place": "~/.codex", "machine": "desk", "taken_at": "2026-12-01T10:15:00Z",
                       "limits": [{"minutes": 300, "used": 90, "resets_at": "2026-12-01T11:00:00Z"},
                         {"minutes": 10080, "used": 85, "resets_at": "2026-12-04T09:30:00Z"}]},
                      {"agent": "claude", "account_id": "c3", "account_place": "~/.claude-api", "machine": "desk",
                       "taken_at": "2026-12-01T12:00:00Z", "trouble": "no_plan"}
                    ]}
                    """,
                ),
            ),
        )

        val connected = BoardState(home, Link.Connected, BoardData(some, usage = someUsage), now, isLoaded = true)
        val notPaired = BoardState(isLoaded = true)

        /** The same board, as it shows while something is in the way. */
        fun with(link: Link) = connected.copy(link = link, dataAt = now.minusSeconds(1200))
    }
}
