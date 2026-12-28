package com.rangelreale.highraven.live

import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.HoursCount
import com.rangelreale.highraven.meaning.HoursDay
import com.rangelreale.highraven.meaning.HoursRequest
import com.rangelreale.highraven.meaning.SessionFilter
import java.time.LocalDate
import kotlin.time.Duration.Companion.minutes
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.ExperimentalCoroutinesApi
import kotlinx.coroutines.awaitCancellation
import kotlinx.coroutines.launch
import kotlinx.coroutines.test.TestScope
import kotlinx.coroutines.test.advanceTimeBy
import kotlinx.coroutines.test.currentTime
import kotlinx.coroutines.test.runCurrent
import kotlinx.coroutines.test.runTest
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

@OptIn(ExperimentalCoroutinesApi::class)
class HoursDeskTest {
    private val board = SampleBoard()
    private val desk = HoursDesk(board)
    private val home = checkNotNull(SampleBoard.connected.collector).fingerprint
    private val asked = mutableListOf<Long>()

    private fun subject(day: LocalDate? = null, of: Fingerprint = home) =
        HoursDesk.Subject(of, HoursRequest(day, SessionFilter(), HoursCount()))

    private fun of(day: String, today: String = day) =
        HoursAnswer.Here(HoursDay(LocalDate.parse(day), LocalDate.parse(today), LocalDate.parse("2026-11-20"), emptyList()))

    private fun TestScope.answers(answer: suspend () -> HoursAnswer) {
        board.days = {
            asked += currentTime
            answer()
        }
    }

    private fun TestScope.follow(what: HoursDesk.Subject) = backgroundScope.launch { desk.follow(what) { SampleBoard.now.plusMillis(currentTime) } }

    @Test
    fun todayIsAskedForAgainAndAgainAndAnotherDayWhenSomethingHappens() = runTest {
        answers { of("2026-12-01") }
        val today = follow(subject())
        advanceTimeBy(1.minutes)
        runCurrent()
        assertEquals(listOf(0L, 30_000L, 60_000L), asked)
        today.cancel()
        advanceTimeBy(5.minutes)
        assertEquals("nobody looks", 3, asked.size)

        follow(subject(LocalDate.of(2026, 11, 30)))
        advanceTimeBy(5.minutes)
        assertEquals(4, asked.size)
        board.activity.tryEmit(Unit)
        runCurrent()
        assertEquals(5, asked.size)
    }

    @Test
    fun forgetsWhatACollectorSaid() = runTest {
        answers { of("2026-12-01") }
        val today = follow(subject())
        runCurrent()
        assertEquals(LocalDate.parse("2026-12-01"), desk.state(subject()).value.day?.day)
        today.cancel()
        desk.forget(home)
        assertEquals(LoadedHours(), desk.state(subject()).value)
        assertEquals(null, desk.daysOf(home))
    }

    @Test
    fun isNotAskedForMoreThanOnceASecondNorTwiceAtOnce() = runTest {
        var isSlow = false
        val slow = CompletableDeferred<Unit>()
        answers {
            if (isSlow) slow.await()
            of("2026-12-01")
        }
        follow(subject(LocalDate.of(2026, 12, 1)))
        runCurrent()
        repeat(5) {
            board.activity.tryEmit(Unit)
            advanceTimeBy(100)
        }
        assertEquals(listOf(0L), asked)
        isSlow = true
        advanceTimeBy(1_000)
        assertEquals("all five at once", listOf(0L, 1_000L), asked)
        board.activity.tryEmit(Unit)
        advanceTimeBy(10_000)
        assertEquals("the one before still runs", 2, asked.size)
        slow.complete(Unit)
        runCurrent()
        assertEquals(3, asked.size)
    }

    /** At midnight today is another day, with no word of anybody. */
    @Test
    fun todayGoesOnToTheNextDay() = runTest {
        answers { if (currentTime < 45_000) of("2026-12-01") else of("2026-12-02") }
        follow(subject())
        runCurrent()
        assertEquals(LocalDate.of(2026, 12, 1), desk.state(subject()).value.day?.day)
        assertEquals(KnownDays(LocalDate.of(2026, 12, 1), LocalDate.of(2026, 11, 20)), desk.daysOf(home))
        advanceTimeBy(61_000)
        assertEquals(LocalDate.of(2026, 12, 2), desk.state(subject()).value.day?.day)
        assertEquals(LocalDate.of(2026, 12, 2), desk.daysOf(home)?.today)
    }

    @Test
    fun aFailureKeepsWhatWasThereAndTheNextAnswerEndsIt() = runTest {
        var next: HoursAnswer = of("2026-12-01")
        answers { next }
        follow(subject())
        runCurrent()
        next = HoursAnswer.NoAnswer
        advanceTimeBy(30_001)
        val failed = desk.state(subject()).value
        assertEquals(HoursAnswer.NoAnswer, failed.failure)
        assertEquals(LocalDate.of(2026, 12, 1), failed.day?.day)
        assertEquals("when the ones that show were asked for", SampleBoard.now, failed.at)
        assertFalse(failed.isLoading)
        next = of("2026-12-01")
        advanceTimeBy(30_001)
        val again = desk.state(subject()).value
        assertNull(again.failure)
        assertEquals(SampleBoard.now.plusSeconds(60), again.at)
    }

    @Test
    fun oneThatIsLeftIsNotLoadingAnyMoreAndEachKeepsItsOwn() = runTest {
        answers { awaitCancellation() }
        val work = follow(subject())
        runCurrent()
        assertTrue(desk.state(subject()).value.isLoading)
        work.cancel()
        runCurrent()
        assertFalse(desk.state(subject()).value.isLoading)

        answers { of("2026-12-01") }
        follow(subject())
        runCurrent()
        val other = checkNotNull(Fingerprint.fromText("fedcba9876543210".repeat(4)))
        assertNull(desk.state(subject(of = other)).value.day)
        assertNull(desk.daysOf(other))
        assertNull(desk.state(subject(LocalDate.of(2026, 12, 1))).value.day)
        // Not for ever: only the last ones that were looked at.
        repeat(20) { desk.state(subject(LocalDate.of(2026, 11, 1).plusDays(it.toLong()))) }
        assertNull(desk.state(subject()).value.day)
    }
}
