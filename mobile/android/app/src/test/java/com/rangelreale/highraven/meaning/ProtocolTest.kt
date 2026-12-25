package com.rangelreale.highraven.meaning

import java.time.Instant
import java.time.LocalDate
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/** What the shared cases do not have: the other answers of the collector, and its live stream. */
class ProtocolTest {
    private fun json(text: String) = checkNotNull(jsonObjectOf(text))

    @Test
    fun theStream() {
        assertEquals(StreamEvent.Reset, streamEventOf("reset", ""))
        assertEquals(StreamEvent.ActivityChanged, streamEventOf("activity", "{}"))
        assertEquals(StreamEvent.ForgeAccessChanged, streamEventOf("forge_access", "{}"))
        assertEquals(StreamEvent.Removed, streamEventOf("removed", "{}"))
        assertEquals(
            StreamEvent.WaitingChanged(Waiting(setOf("claude:s1", "codex:s2"), setOf("claude:s3"))),
            streamEventOf("waiting", """{"sessions": ["claude:s1", "codex:s2"], "meanwhile": ["claude:s3"]}"""),
        )
        assertEquals(StreamEvent.WaitingChanged(Waiting(emptySet())), streamEventOf("waiting", "{}"))
        assertEquals(StreamEvent.NoticesHandled(setOf(7, 5_000_000_000)), streamEventOf("handled", """{"notices": [7, "8", 5000000000]}"""))
        assertEquals(
            StreamEvent.SessionChanged(Session("claude:s1", state = SessionState.Idle, status = SessionStatus(StatusKind.Idle))),
            streamEventOf("session", """{"id": "claude:s1", "state": "idle"}"""),
        )
        assertEquals(
            StreamEvent.CategoriesChanged(Categories(listOf(Category(3, "Work", "#0d6efd")), mapOf("shop" to 3L))),
            streamEventOf(
                "categories",
                """{"categories": [{"id": 3, "name": "Work", "colour": "#0d6efd"}], "projects": {"shop": 3}}""",
            ),
        )
        assertEquals(
            StreamEvent.ForgeTroublesChanged(listOf(ForgeTrouble("github.com", "github", listOf("example"), "rejected", null))),
            streamEventOf(
                "forges",
                """{"troubles": [{"host": "github.com", "kind": "github", "owners": ["example"], "trouble": "rejected"}]}""",
            ),
        )
        assertEquals(
            StreamEvent.Moved(NamedCollector("Laptop", checkNotNull(Fingerprint.fromText("ab".repeat(32))))),
            streamEventOf("moved", """{"primary": {"name": "Laptop", "fingerprint": "${"ab".repeat(32)}"}}"""),
        )
    }

    @Test
    fun aStreamThatMakesNoSense() {
        // Of a newer collector, or not for a viewer.
        assertNull(streamEventOf("weather", "{}"))
        assertNull(streamEventOf("settings", "{}"))
        // Nothing that is there is replaced by what was not read.
        for (event in listOf("session", "categories", "accounts", "forges", "notice", "handled")) assertNull(event, streamEventOf(event, "{\"id\""))
        assertNull(streamEventOf("session", """{"state": "idle"}"""))
        // The stream has ended all the same.
        assertEquals(StreamEvent.Moved(null), streamEventOf("moved", ""))
    }

    @Test
    fun aNotice() {
        val notice = (streamEventOf(
            "notice",
            """
            {"id": 5000000000, "kind": "pr_blocked", "time": "2026-12-18T10:30:00.000Z", "session": "claude:s1",
             "title": "Add a cart", "project": "example/shop", "machine": "laptop", "question": "Which one?", "reason": "question",
             "status": {"kind": "pr_blocked", "reason": "conflict", "pull": "https://github.com/example/shop/pull/8"},
             "wait_event_id": "e1", "claim": true}
            """,
        ) as StreamEvent.Noticed).notice
        assertEquals(
            Notice(
                5_000_000_000, "pr_blocked", Instant.parse("2026-12-18T10:30:00Z"), "claude:s1", "Add a cart",
                "example/shop", "laptop", "Which one?", "question",
                SessionStatus(StatusKind.PullBlocked, StatusReason.Conflict, "https://github.com/example/shop/pull/8"),
                "e1",
            ),
            notice,
        )
    }

    @Test
    fun aTimeline() {
        val history = SessionHistory.fromJson(
            json(
                """
                {"entries": [
                   {"cursor": "9", "time": "2026-12-18T10:30:00.000Z", "kind": "state", "state": "needs_input",
                    "inferred": true, "from": "working", "session": "claude:s1", "title": "Add a cart"},
                   {"cursor": "8", "kind": "dreamt", "state": "dreaming", "from": "dreaming"},
                   {"cursor": "7", "kind": "summary", "summary": "Adding a cart", "summary_source": "manual"}],
                 "more": "7", "log_start": "2026-12-01T00:00:00.000Z", "start_is_cut": true,
                 "days": [{"day": "2026-12-18", "worked_seconds": 60, "idle_seconds": 5}, {"day": "yesterday"}]}
                """,
            ),
        )
        val (first, second, third) = history.page.entries
        assertEquals(
            Activity(
                "9", Instant.parse("2026-12-18T10:30:00Z"), ActivityKind.State, SessionState.NeedsInput,
                isInferred = true, from = SessionState.Working, sessionId = "claude:s1", title = "Add a cart",
            ),
            first,
        )
        assertEquals(Activity("8"), second)
        assertEquals(SummarySource.Manual, third.summarySource)
        assertEquals("7" to Instant.parse("2026-12-01T00:00:00Z"), history.page.more to history.page.logStart)
        assertTrue(history.isStartCut)
        assertEquals(listOf(WorkDay(LocalDate.of(2026, 12, 18), WorkTimes(worked = 60, idle = 5))), history.days)
        assertEquals(SessionHistory(), SessionHistory.fromJson(json("{}")))
    }

    @Test
    fun theLists() {
        val sessions = sessionsFrom(json("""{"sessions": [{"id": "a"}, {"title": "no ID"}, 5, {"id": "b"}]}"""))
        assertEquals(listOf("a", "b"), sessions.map { it.id })
        assertEquals(emptyList<Session>(), sessionsFrom(json("""{"sessions": "none"}""")))
        assertEquals(
            listOf(Account("0a1b", "claude", "work", listOf(Account.Place("laptop", "~/.claude-work")))),
            accountsFrom(
                json(
                    """{"accounts": [{"id": "0a1b", "agent": "claude", "name": "work",
                        "places": [{"machine": "laptop", "place": "~/.claude-work"}]}]}""",
                ),
            ),
        )
    }

    @Test
    fun numbersAsTheDesktopReadsThem() {
        val numbers = json("""{"whole": 3.0, "part": 3.5, "text": "3", "large": 5000000000, "flag": "true"}""")
        assertEquals(listOf(3L, 0L, 0L, 5_000_000_000L), listOf("whole", "part", "text", "large").map { numbers.long(it) })
        assertEquals(0, numbers.int("large"))
        assertFalse(numbers.flag("flag"))
        assertNull(jsonObjectOf("[1]"))
        assertNull(jsonObjectOf("{"))
    }

    @Test
    fun answersThatRefuse() {
        val moved = Refusal.fromJson(
            json("""{"error": "moved", "message": "gone", "primary": {"name": "Laptop", "fingerprint": "${"0f".repeat(32)}"}}"""),
        )
        assertEquals("moved" to "Laptop", moved.code to moved.primary?.name)
        assertEquals("expired", Refusal.fromJson(json("""{"error": "pairing_over", "reason": "expired"}""")).reason)
        // A name that could mislead, or a key that is none, names no collector.
        assertNull(NamedCollector.fromJson(json("""{"name": "a\u202eb", "fingerprint": "${"0f".repeat(32)}"}""")))
        assertNull(NamedCollector.fromJson(json("""{"name": "Laptop", "fingerprint": "${"0F".repeat(32)}"}""")))
    }

    @Test
    fun answersOfPairing() {
        val random = "02".repeat(32)
        val started = checkNotNull(PairingStarted.fromJson(json("""{"id": "p1", "name": "Home", "random": "$random"}""")))
        assertEquals("p1" to "Home", started.id to started.collectorName)
        assertArrayEquals(ByteArray(32) { 2 }, started.collectorRandom)
        for (malformed in listOf(
            """{"name": "Home", "random": "$random"}""",
            """{"id": "p1", "name": "", "random": "$random"}""",
            """{"id": "p1", "name": " Home", "random": "$random"}""",
            """{"id": "p1", "name": "Home", "random": "02"}""",
        )) assertNull(malformed, PairingStarted.fromJson(json(malformed)))

        assertTrue(isPairingAllowed(json("""{"state": "allowed"}""")))
        assertFalse(isPairingAllowed(json("""{"state": "waiting"}""")))

        val viewer = "hrv_" + "a".repeat(43)
        val ui = "hru_" + "a".repeat(43)
        assertEquals(PairingCollected.Viewer(viewer), PairingCollected.fromJson(json("""{"viewer_token": "$viewer"}""")))
        assertEquals(PairingCollected.TooOld(ui), PairingCollected.fromJson(json("""{"ui_token": "$ui", "reporter_token": "x"}""")))
        assertNull(PairingCollected.fromJson(json("""{"viewer_token": "$ui"}""")))
        assertFalse(viewer in PairingCollected.Viewer(viewer).toString())
    }

    @Test
    fun namesThatCanBeShown() {
        val names = mapOf(
            "Ana's laptop (work)" to "Ana's laptop (work)",
            "máquina ラップトップ 🐦" to "máquina ラップトップ 🐦",
            "  a \t b\n" to "a b",
            "a\u00a0b" to "a b",
            "a\u0007b\u001b[31m" to "ab[31m",
            "a\u202eb\u2066c" to "abc",
            "a \u200b b" to "a b",
            "\u200b \u0001" to "unnamed",
            "x".repeat(100) to "x".repeat(64),
            "x".repeat(63) + "🐦" to "x".repeat(63),
        )
        for ((text, name) in names) {
            assertEquals(name, toShownName(text))
            assertTrue(isShownName(name))
            assertEquals(text == name, isShownName(text))
        }
        assertFalse(isShownName(""))
    }

    @Test
    fun linksThatPretend() {
        for (link in listOf(
            "https://evil.example\\@claude.ai/",
            "https://claude.ai:99999/",
            "https://claude.ai/%zz",
            "https://claude.ai/a\nb",
            "https://cläude.ai/",
        )) assertFalse(link, mayOpen(LinkKind.Web, link))
        assertTrue(mayOpen(LinkKind.Web, "https://claude.ai/caf%C3%A9?q=\u00e9"))
        assertTrue(mayOpen(LinkKind.Tag, "http://[::1]:8080/team/app/-/tags/v2"))
    }
}
