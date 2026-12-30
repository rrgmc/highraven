package com.rangelreale.highraven

import com.rangelreale.highraven.OpenSession.Found
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.live.FoundSession
import com.rangelreale.highraven.live.Link
import com.rangelreale.highraven.live.SampleBoard
import com.rangelreale.highraven.live.ShownCollector
import com.rangelreale.highraven.meaning.Activity
import com.rangelreale.highraven.meaning.ActivityKind
import com.rangelreale.highraven.meaning.ActivityPage
import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionHistory
import com.rangelreale.highraven.meaning.SessionState
import java.time.Instant
import java.util.concurrent.CopyOnWriteArrayList
import kotlin.time.Duration.Companion.milliseconds
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.runBlocking
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Rule
import org.junit.Test
import org.junit.rules.Timeout

class SessionDeskTest {
    @get:Rule
    val limit: Timeout = Timeout.seconds(120)

    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Default)
    private val board = SampleBoard()
    private val now = Instant.parse("2026-12-01T12:30:00Z")
    private val desk = SessionDesk(scope, board, rest = 5.milliseconds) { now }
    private val target = SessionTarget("claude:2")

    @After
    fun close() = scope.cancel()

    private fun test(work: suspend CoroutineScope.() -> Unit) = runBlocking(Dispatchers.Default) { work() }

    private suspend fun waitFor(isIt: (OpenSession) -> Boolean) = checkNotNull(desk.state.waitFor { it != null && isIt(it) })

    private fun BoardState.having(sessions: List<Session>) = copy(data = data.copy(sessions = sessions))

    private fun BoardState.changed(how: (Session) -> Session) =
        having(data.sessions.map { if (it.id == target.sessionId) how(it) else it })

    private fun page(numbers: IntProgression, more: String = "") =
        SessionHistory(ActivityPage(numbers.map { Activity(cursor = "$it") }, more))

    @Test
    fun showsTheCopyAtOnceAndThenWhatTheCollectorSays() = test {
        board.sessions = { FoundSession.Here(board.state.value.data.sessions.first { it.id == target.sessionId }.copy(cwd = "/new")) }
        desk.open(target)
        val open = waitFor { it.receivedAt != null && it.timeline != null }
        assertEquals("/new", open.session?.cwd)
        assertEquals(now, open.receivedAt)
        desk.close()
        assertNull(desk.state.value)
    }

    /** Opening it is a look too, after which the collector says so. */
    @Test
    fun keepsTheLookFromBeforeItWasOpened() = test {
        val before = Instant.parse("2026-12-01T11:00:00Z")
        board.state.value = board.state.value.changed { it.copy(seenUntil = before) }
        board.sessions = { FoundSession.Here(board.state.value.data.sessions.first { it.id == target.sessionId }) }
        desk.open(target)
        assertEquals(before, waitFor { it.receivedAt != null }.look)
        board.state.value = board.state.value.changed { it.copy(seenUntil = now) }
        assertEquals(before, waitFor { it.session?.seenUntil == now }.look)
    }

    @Test
    fun followsTheSession() = test {
        desk.open(target)
        waitFor { it.receivedAt != null }
        board.state.value = board.state.value.changed { it.copy(state = SessionState.Ended) }
        waitFor { it.session?.state == SessionState.Ended && it.found == Found.Here }
    }

    /** An answer that was on its way while the stream told of a change is older than that. */
    @Test
    fun aLateAnswerDoesNotCount() = test {
        val old = board.state.value.data.sessions.first { it.id == target.sessionId }
        var answers = 0
        board.sessions = {
            if (answers++ == 0) board.state.value = board.state.value.changed { it.copy(title = "New") }
            FoundSession.Here(old)
        }
        desk.open(target)
        waitFor { it.session?.title == "New" && it.receivedAt != null }
        waitUntil("the timeline is there") { desk.state.value?.timeline != null }
        assertEquals("New", desk.state.value?.session?.title)
    }

    @Test
    fun anArchivedOneIsAskedFor() = test {
        val archived = board.state.value.data.sessions.first { it.id == target.sessionId }.copy(isArchived = true)
        board.sessions = { FoundSession.Here(archived) }
        desk.open(target)
        waitFor { it.receivedAt != null }
        board.state.value = board.state.value.having(emptyList())
        waitFor { it.session?.isArchived == true && it.found == Found.Here }
    }

    @Test
    fun oneThatIsGoneStaysAsItWas() = test {
        desk.open(target)
        waitFor { it.receivedAt != null }
        board.state.value = board.state.value.having(emptyList())
        val open = waitFor { it.found == Found.Unknown }
        assertEquals("Speed up the tests", open.session?.title)
    }

    @Test
    fun oneThatWasNeverThereIsUnknown() = test {
        desk.open(SessionTarget("claude:none"))
        assertNull(waitFor { it.found == Found.Unknown }.session)
    }

    @Test
    fun withoutAConnectionTheCopyShows() = test {
        board.state.value = SampleBoard.with(Link.Closed)
        desk.open(target)
        val open = waitFor { it.found == Found.Here }
        assertNull(open.receivedAt)
        assertNull(open.timeline)
        // And it loads the rest once the collector is back.
        board.state.value = SampleBoard.connected
        waitFor { it.receivedAt != null && it.timeline != null }
    }

    @Test
    fun oneOfAnotherCollectorWaitsForIt() = test {
        val other = checkNotNull(Fingerprint.fromText("fedcba9876543210".repeat(4)))
        desk.open(target.copy(collector = other.text))
        assertNull(waitFor { it.found == Found.OtherCollector }.session)
        board.state.value = board.state.value.copy(collector = ShownCollector(other, "Office"))
        waitFor { it.found == Found.Here && it.session != null }
    }

    @Test
    fun closesWhenThisDeviceWasRemoved() = test {
        desk.open(target)
        waitFor { it.session != null && it.timeline != null }
        board.state.value = BoardState(board.state.value.collector, Link.Removed, isLoaded = true)
        val open = waitFor { it.found == Found.Unknown }
        assertNull(open.session)
        assertNull(open.timeline)
    }

    @Test
    fun loadsOlderPagesAndKeepsThem() = test {
        board.histories = { _, before -> if (before.isEmpty()) page(9 downTo 7, "7") else page(6 downTo 5) }
        desk.open(target)
        waitFor { it.timeline?.entries?.size == 3 }
        desk.loadOlder()
        waitFor { it.timeline?.entries?.size == 5 && !it.isLoadingOlder }

        board.histories = { _, _ -> page(10 downTo 8, "8") }
        board.activity.emit(Unit)
        val open = waitFor { it.timeline?.entries?.first()?.cursor == "10" }
        assertEquals((10 downTo 5).map { "$it" }, open.timeline?.entries?.map { it.cursor })
    }

    /** Else the button would seem to do nothing. */
    @Test
    fun loadsOnWhileThePagesTellNothing() = test {
        fun page(cursor: String, kind: ActivityKind) = SessionHistory(ActivityPage(listOf(Activity(cursor = cursor, kind = kind)), cursor))
        val pages = mapOf(
            "" to page("9", ActivityKind.Tag),
            "9" to page("8", ActivityKind.State),
            "8" to page("7", ActivityKind.State),
            "7" to page("6", ActivityKind.Tag),
            "6" to page("5", ActivityKind.Tag),
        )
        board.histories = { _, before -> pages[before] }
        desk.open(target)
        waitFor { it.timeline?.more == "9" }
        desk.loadOlder()
        val open = waitFor { it.timeline?.more != "9" && !it.isLoadingOlder }
        assertEquals("6", open.timeline?.more)
    }

    @Test
    fun saysThatTheTimelineFailedAndTriesAgain() = test {
        val asked = CopyOnWriteArrayList<String>()
        board.histories = { _, before ->
            asked += before
            null
        }
        desk.open(target)
        waitFor { it.timelineFailed }
        board.histories = { _, _ -> page(2 downTo 1) }
        desk.tryAgain()
        assertEquals(2, waitFor { !it.timelineFailed && it.timeline != null }.timeline?.entries?.size)
    }
}
