package com.rangelreale.highraven.live

import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.HoursDay
import com.rangelreale.highraven.meaning.HoursRequest
import java.time.Instant
import java.time.LocalDate
import kotlin.time.Duration.Companion.seconds
import kotlinx.coroutines.CoroutineStart
import kotlinx.coroutines.channels.Channel
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch

/** What is known of one request for the hours. */
data class LoadedHours(
    /** The newest answer. One that failed leaves the one before. */
    val day: HoursDay? = null,
    /** When it was asked for. */
    val at: Instant? = null,
    val isLoading: Boolean = false,
    /** Why the last try gave nothing. Null when it did. */
    val failure: HoursAnswer? = null,
)

/** The days that a collector has, which are the same whatever is asked of it. */
data class KnownDays(val today: LocalDate, val first: LocalDate)

/**
 * The hours that show, asked for as the desktop does: when something happened, and today's each half
 * a minute, as its working times go on. The last answers stay, so a tab that one comes back to shows
 * at once what it did, also without a connection. They are in memory alone.
 *
 * Only for one thread, the screens'.
 */
internal class HoursDesk(private val board: Board) {
    /** One request to one collector. */
    data class Subject(val collector: Fingerprint, val request: HoursRequest)

    private val kept = object : LinkedHashMap<Subject, MutableStateFlow<LoadedHours>>(16, 0.75f, true) {
        override fun removeEldestEntry(eldest: MutableMap.MutableEntry<Subject, MutableStateFlow<LoadedHours>>?) = size > MOST_KEPT
    }
    private val days = mutableMapOf<Fingerprint, KnownDays>()

    fun state(of: Subject): StateFlow<LoadedHours> = flowOf(of).asStateFlow()

    /** By its last answer, to any request. */
    fun daysOf(collector: Fingerprint): KnownDays? = days[collector]

    /** This device was taken off its list, so nothing of it stays. */
    fun forget(collector: Fingerprint) {
        kept.forEach { (subject, hours) -> if (subject.collector == collector) hours.value = LoadedHours() }
        days.remove(collector)
    }

    /** Asks now, and then again and again. End it when nobody looks, or without a connection. */
    suspend fun follow(of: Subject, clock: () -> Instant) = coroutineScope {
        val told = flowOf(of)
        val wanted = Channel<Unit>(Channel.CONFLATED)
        wanted.trySend(Unit)
        // Before the first request, so that nothing is missed.
        launch(start = CoroutineStart.UNDISPATCHED) { board.activity.collect { wanted.trySend(Unit) } }
        if (of.request.day == null) {
            launch {
                while (true) {
                    delay(TICK)
                    wanted.trySend(Unit)
                }
            }
        }
        while (true) {
            wanted.receive()
            val spacing = launch { delay(SPACING) }
            ask(of, told, clock)
            spacing.join()
        }
    }

    private suspend fun ask(of: Subject, told: MutableStateFlow<LoadedHours>, clock: () -> Instant) {
        val at = clock()
        told.update { it.copy(isLoading = true) }
        try {
            when (val answer = board.hours(of.request)) {
                is HoursAnswer.Here -> {
                    answer.day.today?.let { today -> days[of.collector] = KnownDays(today, answer.day.firstDay ?: today) }
                    told.update { it.copy(day = answer.day, at = at, failure = null) }
                }
                else -> told.update { it.copy(failure = answer) }
            }
        } finally {
            told.update { it.copy(isLoading = false) }
        }
    }

    private fun flowOf(of: Subject) = kept.getOrPut(of) { MutableStateFlow(LoadedHours()) }

    private companion object {
        /** As the desktop's clock. */
        val TICK = 30.seconds

        /** Not more than one in this time, however much happens. */
        val SPACING = 1.seconds
        const val MOST_KEPT = 16
    }
}
