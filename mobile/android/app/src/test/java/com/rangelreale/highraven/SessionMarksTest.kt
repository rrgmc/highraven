package com.rangelreale.highraven

import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.live.ChangeAnswer
import com.rangelreale.highraven.live.Link
import com.rangelreale.highraven.live.SampleBoard
import com.rangelreale.highraven.live.SessionChange
import com.rangelreale.highraven.live.ShownCollector
import com.rangelreale.highraven.meaning.CategorySource
import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionAttention
import com.rangelreale.highraven.meaning.SessionCategory
import com.rangelreale.highraven.meaning.SessionStatus
import com.rangelreale.highraven.meaning.StatusKind
import java.util.concurrent.CopyOnWriteArrayList
import java.util.concurrent.atomic.AtomicInteger
import kotlin.time.Duration
import kotlin.time.Duration.Companion.hours
import kotlin.time.Duration.Companion.milliseconds
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.delay
import kotlinx.coroutines.runBlocking
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.Timeout

class SessionMarksTest {
    @get:Rule
    val limit: Timeout = Timeout.seconds(120)

    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Default)
    private val board = SampleBoard()
    private val home = checkNotNull(board.state.value.collector).fingerprint
    private val session = board.state.value.data.sessions.first()
    private val asked = CopyOnWriteArrayList<SessionChange>()
    private val refreshes = AtomicInteger()
    private val archive = SessionChange.Archive(true)

    @After
    fun close() = scope.cancel()

    private fun test(work: suspend CoroutineScope.() -> Unit) = runBlocking(Dispatchers.Default) { work() }

    private fun marks(patience: Duration = 1.hours) = SessionMarks(scope, board, refreshes::incrementAndGet, patience)

    private fun answer(how: suspend (SessionChange) -> ChangeAnswer) {
        board.changes = { id, change ->
            assertEquals(session.id, id)
            asked += change
            how(change)
        }
    }

    private suspend fun SessionMarks.result() = checkNotNull(state.waitFor { it.result != null }.result)

    private fun BoardState.having(sessions: List<Session>) = copy(data = data.copy(sessions = sessions))

    @Test
    fun itIsUnderWayUntilTheBoardShowsIt() = test {
        val answers = CompletableDeferred<ChangeAnswer>()
        answer { answers.await() }
        val marks = marks()
        marks.change(session, archive)
        assertEquals(archive, marks.state.value.of(home, session.id))
        assertNull(marks.state.value.of(home, "claude:2"))
        // Another one for the same session has to wait for this one to end.
        marks.change(session, SessionChange.SetCategory(3))
        answers.complete(ChangeAnswer.Done)
        delay(50)
        assertEquals(archive, marks.state.value.of(home, session.id))
        board.state.value = board.state.value.having(emptyList())
        val result = marks.result()
        assertEquals(ChangeAnswer.Done, result.answer)
        assertTrue(marks.state.value.underWay.isEmpty())
        assertEquals(listOf<SessionChange>(archive), asked.toList())
        assertEquals(1, refreshes.get())

        marks.said(result)
        assertNull(marks.state.value.result)
    }

    @Test
    fun undoTakesItBack() = test {
        val all = board.state.value
        answer {
            board.state.value = if (it == archive) all.having(emptyList()) else all
            ChangeAnswer.Done
        }
        val marks = marks()
        marks.change(session, archive)
        marks.undo(marks.result())
        val undone = checkNotNull(marks.state.waitFor { it.result?.asked?.change == SessionChange.Archive(false) }.result)
        assertEquals(ChangeAnswer.Done, undone.answer)
        assertNull(undone.undo)
        assertEquals(listOf<SessionChange>(archive, SessionChange.Archive(false)), asked.toList())
    }

    @Test
    fun aCategoryShowsByItsSource() = test {
        fun with(category: SessionCategory) {
            board.state.value = board.state.value.having(listOf(session.copy(category = category)))
        }
        with(SessionCategory(3, "Client work", source = CategorySource.Project))
        answer { ChangeAnswer.Done }
        val marks = marks()
        // By hand, it is another thing than from the project, though the name is the same.
        marks.change(session, SessionChange.SetCategory(3))
        waitUntil("it is asked for") { asked.size == 1 }
        delay(50)
        assertNotNull(marks.state.value.of(home, session.id))
        with(SessionCategory(3, "Client work", source = CategorySource.Manual))
        assertNull(marks.result().undo)
        marks.change(session, SessionChange.SetCategory(null))
        with(SessionCategory(3, "Client work", source = CategorySource.Project))
        marks.state.waitFor { it.result?.asked?.change == SessionChange.SetCategory(null) }
        Unit
    }

    @Test
    fun settingAsideIsTakenBack() = test {
        fun with(kind: StatusKind) {
            board.state.value = board.state.value.having(listOf(session.copy(status = SessionStatus(kind))))
        }
        answer { ChangeAnswer.Done }
        val marks = marks()
        marks.change(session, SessionChange.SetAside("e1"))
        waitUntil("it is asked for") { asked.size == 1 }
        delay(50)
        assertNotNull(marks.state.value.of(home, session.id))
        with(StatusKind.SetAside)
        marks.undo(marks.result())
        with(StatusKind.NeedsYou)
        val undone = checkNotNull(marks.state.waitFor { it.result?.asked?.change == SessionChange.SetAside(null) }.result)
        assertNull(undone.undo)
    }

    @Test
    fun aLevelItsNoteAndASwitchShowWhenTheBoardHasThem() = test {
        val (_, usual, held) = sampleAttention.levels
        val endless = sampleAttention.switches.first()
        fun with(attention: SessionAttention?, vararg switches: String) {
            board.state.value = board.state.value.having(listOf(session.copy(attention = attention, switches = switches.toList())))
        }
        answer { ChangeAnswer.Done }
        val marks = marks()
        val steps: List<Pair<SessionChange, () -> Unit>> = listOf(
            SessionChange.SetLevel(held) to { with(SessionAttention("held")) },
            SessionChange.SetLevel(held, "The vendor") to { with(SessionAttention("held", "The vendor")) },
            SessionChange.SetLevel(held, "") to { with(SessionAttention("held")) },
            SessionChange.SetSwitch(endless, true) to { with(SessionAttention("held"), "endless") },
            SessionChange.SetSwitch(endless, false) to { with(SessionAttention("held")) },
            SessionChange.SetLevel(usual) to { with(null) },
        )
        for ((at, step) in steps.withIndex()) {
            val (change, happens) = step
            marks.change(session, change)
            waitUntil("$change is asked for") { asked.size == at + 1 }
            delay(50)
            assertEquals(change, marks.state.value.of(home, session.id))
            happens()
            val result = checkNotNull(marks.state.waitFor { it.result?.asked?.change == change }.result)
            assertEquals(ChangeAnswer.Done, result.answer)
            assertNull("the menu has the way back", result.undo)
        }
    }

    @Test
    fun aTitleShowsWhenTheBoardHasItAndIsSaidAsItIsByThen() = test {
        fun with(title: String, original: String?) {
            board.state.value = board.state.value.having(listOf(session.copy(title = title, isRenamed = original != null, originalTitle = original.orEmpty())))
        }
        answer { ChangeAnswer.Done }
        val marks = marks()
        suspend fun change(change: SessionChange.SetTitle, happens: () -> Unit): String {
            val before = asked.size
            marks.change(board.state.value.data.sessions.single(), change)
            waitUntil("$change is asked for") { asked.size == before + 1 }
            delay(50)
            assertEquals(change, marks.state.value.of(home, session.id))
            happens()
            val result = checkNotNull(marks.state.waitFor { it.result?.asked?.change == change }.result)
            assertNull("the menu has the way back", result.undo)
            return result.asked.title
        }
        with("Add a cart", null)
        assertEquals("The cart", change(SessionChange.SetTitle("The cart")) { with("The cart", "Add a cart") })
        assertEquals("Add a cart", change(SessionChange.SetTitle(null)) { with("Add a cart", null) })
        // The agent's own title changed meanwhile.
        assertEquals("The basket", change(SessionChange.SetTitle("The basket")) { with("The basket", "Add a cart") })
        assertEquals("Add a cart", change(SessionChange.SetTitle(null)) { with("Add a cart and more", null) })
    }

    /** A new event can have brought the session back before the board could show that it was gone. */
    @Test
    fun itDoesNotWaitForEver() = test {
        answer { ChangeAnswer.Done }
        val marks = marks(patience = 20.milliseconds)
        marks.change(session, archive)
        assertEquals(ChangeAnswer.Done, marks.result().answer)
    }

    @Test
    fun aFailureIsSaidOnceAndNotTriedAgain() = test {
        answer { ChangeAnswer.Refused }
        val marks = marks()
        marks.change(session, archive)
        val result = marks.result()
        assertEquals(ChangeAnswer.Refused, result.answer)
        assertNull(result.undo)
        marks.said(result)
        board.state.value = SampleBoard.with(Link.Closed)
        marks.change(session, archive)
        assertEquals(ChangeAnswer.NoAnswer, marks.result().answer)
        board.state.value = SampleBoard.connected
        delay(50)
        assertEquals(1, asked.size)
        assertEquals(0, refreshes.get())
    }

    /** The undo is for the collector that it was archived on, whichever shows by then. */
    @Test
    fun undoNeverReachesAnotherCollector() = test {
        answer {
            board.state.value = board.state.value.having(emptyList())
            ChangeAnswer.Done
        }
        val marks = marks()
        marks.change(session, archive)
        val result = marks.result()
        val other = checkNotNull(Fingerprint.fromText("fedcba9876543210".repeat(4)))
        board.state.value = SampleBoard.connected.copy(collector = ShownCollector(other, "Office"))
        marks.undo(result)
        assertEquals(ChangeAnswer.NoAnswer, marks.state.waitFor { it.result != null && it.result !== result }.result?.answer)
        assertEquals(1, asked.size)
    }
}
