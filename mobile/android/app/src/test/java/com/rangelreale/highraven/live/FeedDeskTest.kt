package com.rangelreale.highraven.live

import com.rangelreale.highraven.meaning.Activity
import com.rangelreale.highraven.meaning.ActivityPage
import com.rangelreale.highraven.meaning.FeedQuery
import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.waitFor
import com.rangelreale.highraven.waitUntil
import java.util.concurrent.CopyOnWriteArrayList
import kotlin.time.Duration
import kotlin.time.Duration.Companion.milliseconds
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.cancelAndJoin
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.launch
import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotSame
import org.junit.Assert.assertNull
import org.junit.Assert.assertSame
import org.junit.Rule
import org.junit.Test
import org.junit.rules.Timeout

class FeedDeskTest {
    @get:Rule
    val limit: Timeout = Timeout.seconds(120)

    /** Entries with numbers, of which [newest] is the last that happened. */
    @Volatile
    private var newest = 250

    @Volatile
    private var answers = true
    private val asked = CopyOnWriteArrayList<Pair<String, Int>>()
    private val board = SampleBoard().apply {
        feeds = { _, before, limit ->
            asked += before to limit
            val first = if (before.isEmpty()) newest else before.toInt() - 1
            val last = maxOf(first - limit + 1, 1)
            ActivityPage((first downTo last).map { Activity("$it", sessionId = "claude:1") }, if (last > 1) "$last" else "").takeIf { answers }
        }
    }
    private val home = checkNotNull(SampleBoard.connected.collector).fingerprint
    private val atTop = MutableStateFlow(false)
    private fun desk(rest: Duration = 1.milliseconds) = FeedDesk(board, home, FeedQuery(), rest)

    private val LoadedFeed.numbers get() = feed?.entries?.map { it.cursor.toInt() }
    private suspend fun FeedDesk.waitForNumbers(numbers: IntProgression) = state.waitFor { it.numbers == numbers.toList() && !it.isLoadingOlder }
    private fun test(work: suspend CoroutineScope.() -> Unit) = runBlocking { work() }

    @Test
    fun loadsPagesAndKeepsThemAsNewsCome() = test {
        val desk = desk()
        val job = launch { desk.follow(atTop) }
        desk.waitForNumbers(250 downTo 151)
        desk.askOlder()
        desk.waitForNumbers(250 downTo 51)
        desk.askOlder()
        assertEquals("", desk.waitForNumbers(250 downTo 1).feed?.more)
        newest = 252
        board.activity.emit(Unit)
        desk.waitForNumbers(252 downTo 1)
        assertEquals("all that shows is asked for", "" to 250, asked.last())
        job.cancelAndJoin()
    }

    @Test
    fun nothingStaysWhenThisDeviceWasRemoved() = test {
        val desk = desk()
        val job = launch { desk.follow(atTop) }
        desk.waitForNumbers(250 downTo 151)
        board.state.value = BoardState(SampleBoard.connected.collector, Link.Removed, isLoaded = true)
        desk.state.waitFor { it == LoadedFeed() }
        job.cancelAndJoin()
    }

    /** Whoever is there needs nothing older, and it is asked for again when it is wanted. */
    @Test
    fun atTheTopOnlyThePageOfTheNewestIsAskedFor() = test {
        val desk = desk()
        val job = launch { desk.follow(atTop) }
        desk.waitForNumbers(250 downTo 151)
        desk.askOlder()
        desk.waitForNumbers(250 downTo 51)
        atTop.value = true
        newest = 251
        board.activity.emit(Unit)
        desk.waitForNumbers(251 downTo 152)
        assertEquals("" to 100, asked.last())
        job.cancelAndJoin()
    }

    /** A new process goes back to the same place in the list. */
    @Test
    fun beginsWithAsManyAsThereWere() = test {
        val desk = desk()
        val job = launch { desk.follow(atTop, wanted = 240) }
        desk.waitForNumbers(250 downTo 11)
        assertEquals(listOf("" to 240), asked.toList())
        job.cancelAndJoin()
    }

    @Test
    fun asksForNothingWhileNobodyFollows() = test {
        val desk = desk()
        val job = launch { desk.follow(atTop) }
        desk.waitForNumbers(250 downTo 151)
        job.cancelAndJoin()
        val count = asked.size
        newest = 260
        board.activity.emit(Unit)
        board.state.value = SampleBoard.connected.copy(dataAt = SampleBoard.now.plusSeconds(9))
        delay(50)
        assertEquals(count, asked.size)
        // What it had is there at once, and then the news.
        assertEquals(250, desk.state.value.numbers?.first())
        val again = launch { desk.follow(atTop) }
        desk.waitForNumbers(260 downTo 151)
        again.cancelAndJoin()
    }

    @Test
    fun saysWhatFailedAndTriesAgain() = test {
        answers = false
        val desk = desk()
        val job = launch { desk.follow(atTop) }
        assertNull(desk.state.waitFor { it.failed == LoadedFeed.Part.Newest }.feed)
        answers = true
        desk.tryAgain()
        assertNull(desk.waitForNumbers(250 downTo 151).failed)
        answers = false
        desk.askOlder()
        assertEquals(100, desk.state.waitFor { it.failed == LoadedFeed.Part.Older && !it.isLoadingOlder }.feed?.entries?.size)
        answers = true
        desk.tryAgain()
        assertNull(desk.waitForNumbers(250 downTo 51).failed)
        job.cancelAndJoin()
    }

    /** The banner says it, and the list comes by itself. */
    @Test
    fun withoutAConnectionNothingFailed() = test {
        board.state.value = SampleBoard.with(Link.Closed)
        val desk = desk()
        val job = launch { desk.follow(atTop) }
        desk.tryAgain()
        delay(50)
        assertEquals(LoadedFeed(), desk.state.value)
        assertEquals(emptyList<Any>(), asked.toList())
        board.state.value = SampleBoard.connected
        desk.waitForNumbers(250 downTo 151)
        // It was loaded anew, as after a reset of the stream.
        newest = 251
        board.state.value = SampleBoard.connected.copy(dataAt = SampleBoard.now.plusSeconds(9))
        desk.waitForNumbers(251 downTo 151)
        job.cancelAndJoin()
    }

    @Test
    fun restsBetweenTwoRequestsButLosesNoNews() = test {
        val desk = desk(rest = 30.milliseconds)
        val gate = CompletableDeferred<Unit>()
        val feeds = board.feeds
        board.feeds = { query, before, limit -> feeds(query, before, limit).also { gate.await() } }
        val job = launch { desk.follow(atTop) }
        waitUntil("the first request runs") { asked.size == 1 }
        repeat(20) { board.activity.emit(Unit) }
        newest = 251
        gate.complete(Unit)
        desk.waitForNumbers(251 downTo 151)
        delay(100)
        assertEquals("the twenty were one", 2, asked.size)
        job.cancelAndJoin()
    }

    /** A long list costs more, so it is asked for less often, but one who goes back to its top wants the news. */
    @Test
    fun theTopEndsALongRest() = test {
        val desk = desk(rest = 1.milliseconds)
        val job = launch { desk.follow(atTop, wanted = 200) }
        desk.waitForNumbers(250 downTo 51)
        job.cancelAndJoin()
        val slow = FeedDesk(board, home, FeedQuery(), rest = 200.milliseconds)
        val follows = launch { slow.follow(atTop, wanted = 1000 * 1000) }
        slow.waitForNumbers(250 downTo 1)
        newest = 251
        board.activity.emit(Unit)
        atTop.value = true
        slow.waitForNumbers(251 downTo 152)
        follows.cancelAndJoin()
    }

    @Test
    fun theLastFewListsAreKept() {
        val desks = FeedDesks(board, most = 2)
        val first = desks.of(home, FeedQuery())
        desks.of(home, FeedQuery(onlyNotices = true))
        assertSame(first, desks.of(home, FeedQuery()))
        desks.of(checkNotNull(Fingerprint.fromText("f".repeat(64))), FeedQuery())
        assertSame(first, desks.of(home, FeedQuery()))
        val other = desks.of(home, FeedQuery(onlyNotices = true))
        desks.of(checkNotNull(Fingerprint.fromText("e".repeat(64))), FeedQuery())
        assertSame(other, desks.of(home, FeedQuery(onlyNotices = true)))
        assertNotSame(first, desks.of(home, FeedQuery()))
    }
}
