package com.rangelreale.highraven.notices

import com.rangelreale.highraven.FakeCollector
import com.rangelreale.highraven.FakeCollector.Companion.refusal
import com.rangelreale.highraven.FakeStream
import com.rangelreale.highraven.LIMIT
import com.rangelreale.highraven.connection.NewlyPaired
import com.rangelreale.highraven.connection.Token
import com.rangelreale.highraven.store.CollectorList
import com.rangelreale.highraven.store.Ended
import com.rangelreale.highraven.store.MemoryKeys
import com.rangelreale.highraven.store.TokenSeal
import com.rangelreale.highraven.waitFor
import com.rangelreale.highraven.waitUntil
import java.io.File
import java.time.Instant
import java.util.concurrent.CopyOnWriteArrayList
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicReference
import kotlin.time.Duration
import kotlin.time.Duration.Companion.hours
import kotlin.time.Duration.Companion.milliseconds
import kotlin.time.Duration.Companion.minutes
import kotlin.time.Duration.Companion.seconds
import kotlin.time.toJavaDuration
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableSharedFlow
import kotlinx.coroutines.launch
import kotlinx.coroutines.runBlocking
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import org.junit.rules.Timeout

class NoticeWatchTest {
    @get:Rule
    val folder = TemporaryFolder()

    @get:Rule
    val limit: Timeout = Timeout.seconds(120)

    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Default)
    private val collector = FakeCollector()
    private val closing = mutableListOf<AutoCloseable>(collector)
    private val list by lazy { CollectorList(File(folder.root, "collectors.json"), TokenSeal(MemoryKeys())) }
    private val memory by lazy { NoticeMemory(File(folder.root, "notices.json")) }
    private val shown = CopyOnWriteArrayList<Long>()
    private val settled = CopyOnWriteArrayList<String>()
    private val handled = CopyOnWriteArrayList<Set<Long>>()
    private val network = MutableSharedFlow<Unit>(extraBufferCapacity = 8)
    private val power = FakePower()

    @Volatile
    private var mayReach = true

    @Volatile
    private var hasNetwork = true

    /** The time that passed besides, as while the device sleeps. */
    private val slept = AtomicReference(Duration.ZERO)

    /** Records what the device is asked for, and wakes nobody by itself. */
    private class FakePower : Power {
        val alarms = CopyOnWriteArrayList<Duration>()

        @Volatile var isAwake = false
        @Volatile var isClosed = false

        override fun stayAwake() {
            isAwake = true
        }

        override fun mayRest() {
            isAwake = false
        }

        override fun wakeAfter(wait: Duration) {
            alarms += wait
        }

        override fun close() {
            isClosed = true
        }
    }

    @After
    fun close() {
        scope.cancel()
        closing.forEach { it.close() }
    }

    private fun watch(firstWait: Duration = 10.milliseconds, lastWait: Duration = 40.milliseconds, grace: Duration = 50.milliseconds): NoticeWatch {
        val begin = System.nanoTime()
        val watch = NoticeWatch(
            list, memory, NoticeDesk(memory) { _, notice -> shown += notice.id },
            { from, waiting -> settled += "${from.text.take(4)}: ${waiting.needInput}" }, { _, ids -> handled += ids }, network, { hasNetwork }, { mayReach }, power,
            NoticeWatch.Timing(firstWait = firstWait, lastWait = lastWait, grace = grace),
            clock = { Instant.now() + slept.get().toJavaDuration() },
            elapsed = { (System.nanoTime() - begin).milliseconds / 1_000_000 + slept.get() },
        )
        scope.launch { watch.run() }
        return watch
    }

    private suspend fun pair(with: FakeCollector = collector) =
        list.add(NewlyPaired(with.fingerprint, with.name, listOf(with.address), Token(with.viewerToken)))

    private fun nextStream(of: FakeCollector = collector): FakeStream =
        checkNotNull(of.streams.poll(LIMIT.inWholeSeconds, TimeUnit.SECONDS)) { "no stream was opened" }

    private suspend fun connected(watch: NoticeWatch, reset: String = "5", of: FakeCollector = collector): FakeStream {
        val stream = nextStream(of)
        stream.event("reset", id = reset)
        watch.state.waitFor { it == WatchState.Connected(of.name) }
        waitUntil("it has read where it begins") { memory.readTo(of.fingerprint) == reset }
        return stream
    }

    private fun FakeStream.notice(id: Int, wait: String = "wait $id") =
        event("notice", """{"id": $id, "kind": "needs_input", "session": "claude:$id", "wait_event_id": "$wait"}""", id = "$id")

    private fun test(work: suspend CoroutineScope.() -> Unit) = runBlocking(Dispatchers.Default) { work() }

    @Test
    fun hearsTheNoticesAloneFromThenOn() = test {
        pair()
        val stream = connected(watch())
        stream.notice(6)
        waitUntil("the notice shows") { shown.toList() == listOf(6L) }
        waitUntil("the device may sleep again") { !power.isAwake }
        assertEquals(listOf("only=notices"), collector.streamQueries.toList())
        assertEquals(listOf(null), collector.lastEventIds.toList()) // nothing old at the first connection
        assertEquals(listOf("GET /stream"), collector.asked.toList()) // no sessions, and it does not count as following
    }

    @Test
    fun saysWhoWaits() = test {
        pair()
        connected(watch()).event("waiting", """{"sessions": ["claude:1", "claude:2"], "meanwhile": ["claude:3"]}""")
        waitUntil("it was told") { settled.toList() == listOf("${collector.fingerprint.text.take(4)}: [claude:1, claude:2]") }
        waitUntil("the device may sleep again") { !power.isAwake }
    }

    @Test
    fun hearsWhatWasHandledOnAnotherDevice() = test {
        pair()
        connected(watch()).event("handled", """{"notices": [6, 7]}""")
        waitUntil("it was told") { handled.toList() == listOf(setOf(6L, 7L)) }
        waitUntil("the device may sleep again") { !power.isAwake }
    }

    @Test
    fun asksForWhatItMissedAndRepeatsNothing() = test {
        pair()
        val watch = watch()
        val stream = connected(watch)
        stream.notice(6)
        waitUntil("the notice shows") { shown.size == 1 }
        stream.end()
        val next = connected(watch, reset = "6")
        assertEquals("6", collector.lastEventIds.last())
        next.notice(6)
        next.notice(7)
        waitUntil("the missed one shows") { shown.toList() == listOf(6L, 7L) }

        // And after a restart of the app.
        scope.launch { watch() }
        nextStream()
        assertEquals("7", collector.lastEventIds.last())
    }

    @Test
    fun aCollectorWithAnotherDatabaseSaysWhereItGoesOn() = test {
        pair()
        val watch = watch()
        connected(watch, reset = "900").end()
        connected(watch, reset = "3").end()
        nextStream()
        assertEquals(listOf(null, "900", "3"), collector.lastEventIds.toList())
    }

    /** Each wait is twice the one before, up to the longest, and none holds the device awake. */
    @Test
    fun triesMoreAndMoreSeldom() = test {
        pair()
        collector.refuses = refusal(503, "stopping")
        watch(firstWait = 1.milliseconds, lastWait = 8.milliseconds)
        waitUntil("it has tried often") { power.alarms.size >= 6 }
        assertEquals(listOf(1, 2, 4, 8, 8, 8).map { it.milliseconds }, power.alarms.take(6))
    }

    @Test
    fun whileItWaitsTheDeviceMaySleepAndTheAlarmEndsTheWait() = test {
        pair()
        collector.refuses = refusal(503, "stopping")
        val watch = watch(firstWait = 1.hours, lastWait = 1.hours)
        waitUntil("it waits") { power.alarms.size == 1 && !power.isAwake }
        collector.refuses = null
        watch.woken()
        connected(watch)
        waitUntil("the device may sleep again") { !power.isAwake }
    }

    @Test
    fun aNetworkAndAPersonEndTheWaitToo() = test {
        pair()
        hasNetwork = false
        val watch = watch(firstWait = 1.hours, lastWait = 1.hours)
        waitUntil("it waits") { power.alarms.size == 1 }
        assertEquals(0, collector.requests) // there was no network to ask over
        hasNetwork = true
        network.emit(Unit)
        val stream = connected(watch)
        collector.refuses = refusal(503, "stopping")
        val before = power.alarms.size
        stream.end()
        waitUntil("it waits again") { power.alarms.size > before }
        collector.refuses = null
        watch.tryNow()
        connected(watch)
        Unit
    }

    @Test
    fun aChangeOfTheNetworkLeavesTheOldConnection() = test {
        pair()
        val watch = watch(firstWait = 1.hours, lastWait = 1.hours)
        connected(watch)
        network.emit(Unit)
        connected(watch) // with the old stream still open
        Unit
    }

    /** No time limit of a program runs out while the device sleeps, so it looks when it is woken. */
    @Test
    fun aConnectionThatDiedInDeepSleepIsFoundOut() = test {
        pair()
        val watch = watch()
        connected(watch)
        waitUntil("it asks to be woken later") { power.alarms.lastOrNull() == 15.minutes }
        slept.set(20.minutes)
        watch.woken()
        connected(watch)
        Unit
    }

    @Test
    fun aConnectionThatWasHeardOfIsLeftAlone() = test {
        pair()
        val watch = watch(grace = 1.hours)
        val stream = connected(watch)
        val before = power.alarms.size
        watch.woken()
        waitUntil("it asks to be woken again") { power.alarms.size > before && !power.isAwake }
        // The comment that the collector sent meanwhile arrives after the device woke.
        slept.set(20.minutes)
        stream.send(": still here\n\n")
        delay(300)
        watch.woken()
        waitUntil("it asks once more") { power.alarms.size > before + 1 && !power.isAwake }
        assertEquals(1, collector.streamQueries.size)
    }

    @Test
    fun saysAfterSomeMinutesThatNobodyAnswers() = test {
        pair()
        val watch = watch()
        val stream = connected(watch)
        collector.refuses = refusal(503, "stopping")
        stream.end()
        waitUntil("it has tried") { power.alarms.size > 4 }
        assertEquals(WatchState.Connected("Home"), watch.state.value) // a restart is no news
        slept.set(4.minutes)
        watch.state.waitFor { it is WatchState.Away }
        collector.refuses = null
        connected(watch)
        Unit
    }

    @Test
    fun warnsOnceNobodyAnsweredForAsLongAsTheUserChose() = test {
        pair()
        val watch = watch()
        val stream = connected(watch)
        collector.refuses = refusal(503, "stopping")
        stream.end()
        slept.set(14.minutes)
        watch.state.waitFor { it is WatchState.Away }
        assertEquals(null, watch.silent.value)
        slept.set(16.minutes)
        val silence = checkNotNull(watch.silent.waitFor { it != null })
        assertEquals("Home", silence.name)
        val tries = power.alarms.size
        waitUntil("it has tried again") { power.alarms.size > tries + 2 }
        assertEquals(silence, watch.silent.value) // the same, so nothing shows anew
        collector.refuses = null
        connected(watch)
        watch.silent.waitFor { it == null }
        Unit
    }

    @Test
    fun whoeverWantsNoWarningGetsNone() = test {
        pair()
        memory.setWarnAfter(null)
        val watch = watch()
        val stream = connected(watch)
        collector.refuses = refusal(503, "stopping")
        stream.end()
        slept.set(5.hours)
        watch.state.waitFor { it is WatchState.Away }
        assertEquals(null, watch.silent.value)
    }

    @Test
    fun theDeviceWakesInTimeForTheWarning() = test {
        pair()
        memory.setWarnAfter(5.minutes)
        collector.refuses = refusal(403, "no") // which it tries again after the longest wait
        watch(lastWait = 1.hours)
        waitUntil("it waits") { power.alarms.isNotEmpty() }
        assertTrue("${power.alarms}", power.alarms.first() in 4.minutes..5.minutes)
    }

    @Test
    fun withoutThePermissionNothingIsTried() = test {
        pair()
        mayReach = false
        val watch = watch(lastWait = 1.hours)
        watch.state.waitFor { it == WatchState.NoPermission("Home") }
        assertEquals(0, collector.requests)
        mayReach = true
        watch.tryNow()
        connected(watch)
        Unit
    }

    @Test
    fun aRemovedDeviceNeverAsksAgain() = test {
        pair()
        val watch = watch()
        connected(watch).event("removed")
        watch.state.waitFor { it == WatchState.NeedsPairing("Home") }
        assertEquals(Ended.Removed, list.state.value.shown?.ended)
        val before = collector.requests
        network.emit(Unit)
        watch.tryNow()
        delay(300)
        assertEquals(before, collector.requests)
    }

    @Test
    fun aRefusedTokenEndsItToo() = test {
        pair()
        collector.refuses = refusal(401, "removed")
        watch().state.waitFor { it == WatchState.NeedsPairing("Home") }
        Unit
    }

    @Test
    fun withoutACollectorThereIsNothingToDo() = test {
        pair()
        val watch = watch()
        connected(watch)
        list.remove(collector.fingerprint)
        watch.state.waitFor { it == WatchState.NoCollector }
        assertFalse(power.isAwake)
    }

    @Test
    fun followsTheOneThatIsShown() = test {
        val other = FakeCollector().also(closing::add)
        other.name = "Laptop"
        pair()
        pair(other)
        val watch = watch()
        connected(watch).notice(6)
        waitUntil("the notice shows") { shown.size == 1 }
        list.show(other.fingerprint)
        connected(watch, reset = "40", of = other)
        assertEquals(listOf(null), other.lastEventIds.toList()) // from then on
        assertTrue(shown.size == 1)
    }

    @Test
    fun itsEndTakesBackTheAlarm() = test {
        pair()
        connected(watch())
        scope.cancel()
        waitUntil("everything is given back") { power.isClosed && !power.isAwake }
    }
}
