package com.rangelreale.highraven.notices

import com.rangelreale.highraven.connection.Address
import com.rangelreale.highraven.connection.Answer
import com.rangelreale.highraven.connection.PinnedClient
import com.rangelreale.highraven.connection.Reached
import com.rangelreale.highraven.connection.ServerEvent
import com.rangelreale.highraven.connection.StreamPart
import com.rangelreale.highraven.connection.Token
import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.StreamEvent
import com.rangelreale.highraven.meaning.Waiting
import com.rangelreale.highraven.meaning.streamEventOf
import com.rangelreale.highraven.store.CollectorList
import com.rangelreale.highraven.store.Ended
import com.rangelreale.highraven.store.PairedCollector
import java.time.Instant
import kotlin.time.Duration
import kotlin.time.Duration.Companion.milliseconds
import kotlin.time.Duration.Companion.minutes
import kotlin.time.Duration.Companion.seconds
import kotlin.time.toJavaDuration
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.NonCancellable
import kotlinx.coroutines.async
import kotlinx.coroutines.channels.Channel
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.collectLatest
import kotlinx.coroutines.flow.distinctUntilChanged
import kotlinx.coroutines.flow.filter
import kotlinx.coroutines.flow.firstOrNull
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.flow.mapNotNull
import kotlinx.coroutines.launch
import kotlinx.coroutines.selects.select
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeoutOrNull

/** What the lasting notification of the service says. */
sealed interface WatchState {
    /** Before the app has read its files. */
    data object Starting : WatchState
    data class Connecting(val name: String) : WatchState

    /** Also for some minutes after the connection broke, as most breaks are over by then. */
    data class Connected(val name: String) : WatchState

    /** No notices come, and it goes on trying. */
    data class Away(val name: String, val since: Instant) : WatchState

    /** This app may not reach the local network. */
    data class NoPermission(val name: String) : WatchState

    /** No collector is left, so there is nothing to do. */
    data object NoCollector : WatchState

    /** Never again with this token. */
    data class NeedsPairing(val name: String) : WatchState
}

/** The device's sleep, in which no wait of a program goes on. */
interface Power {
    /** Until [mayRest], and never for long. */
    fun stayAwake()
    fun mayRest()

    /** Wakes the device once, about then: [NoticeWatch.woken]. It takes the place of the one before. */
    fun wakeAfter(wait: Duration)

    /** Nothing more is to come. */
    fun close()
}

/**
 * Follows the notices of the shown collector while the app is closed (docs/mobile.md, "Android: the
 * background service"). It has to cost little: the collector's word wakes the device, no wake lock is
 * held while nothing happens, and the tries become rare while nobody answers.
 */
class NoticeWatch(
    private val collectors: CollectorList,
    private val memory: NoticeMemory,
    private val desk: NoticeDesk,
    /** Told which sessions wait, in the order of the notices: before the next one shows. */
    private val settle: (Fingerprint, Waiting) -> Unit,
    /** Told which notices I acted on at some device, by their IDs. */
    private val handled: (Fingerprint, Set<Long>) -> Unit,
    /** Each change of the network that this device uses. */
    private val networkChanges: Flow<Unit>,
    private val hasNetwork: () -> Boolean,
    /** Whether the system lets this app connect to these. */
    private val mayReach: (List<Address>) -> Boolean,
    private val power: Power,
    private val timing: Timing = Timing(),
    private val clock: () -> Instant = Instant::now,
    /** Since some moment, with the time in which the device slept. */
    private val elapsed: () -> Duration,
) {
    data class Timing(
        /** Before the second try. It doubles with each. */
        val firstWait: Duration = 2.seconds,
        /** A change of the network, the screen that turns on and the opened app end it early. */
        val lastWait: Duration = 15.minutes,
        /** A connection that lasted this long starts with the first wait again. */
        val steady: Duration = 1.minutes,
        /** The collector sends a comment every 25 s. */
        val silence: Duration = 60.seconds,
        /** How often a connection is looked at, in case it died while the device slept. */
        val look: Duration = 15.minutes,
        /** After waking, for what waited on the way. */
        val grace: Duration = 5.seconds,
        /** Until the user is told that nobody answers. */
        val patience: Duration = 3.minutes,
    )

    private val told = MutableStateFlow<WatchState>(WatchState.Starting)
    val state: StateFlow<WatchState> = told.asStateFlow()

    private val silence = MutableStateFlow<Silence?>(null)

    /** Set once nobody has answered for as long as the user chose, until somebody does. */
    val silent: StateFlow<Silence?> = silence.asStateFlow()

    data class Silence(val name: String, val since: Instant)

    private val networkChanged = Channel<Unit>(Channel.CONFLATED)
    private val hurry = Channel<Unit>(Channel.CONFLATED)
    private val wakes = Channel<Unit>(Channel.CONFLATED)

    /** Does not wait for the next try. A connection that stands is left alone. */
    fun tryNow() {
        hurry.trySend(Unit)
    }

    /** What [Power.wakeAfter] asked for. */
    fun woken() {
        power.stayAwake()
        wakes.trySend(Unit)
    }

    /** Until it is cancelled. */
    suspend fun run() = withContext(Dispatchers.Default.limitedParallelism(1)) {
        try {
            launch { networkChanges.collect { networkChanged.trySend(Unit) } }
            collectors.state.filter { it.isLoaded }.map { it.shown }.distinctUntilChanged().collectLatest { collector ->
                silence.value = null
                when {
                    collector == null -> told.value = WatchState.NoCollector
                    collector.token == null || collector.ended != null ->
                        told.value = WatchState.NeedsPairing(collector.name)
                    else -> Following(collector, collector.token).run()
                }
            }
        } finally {
            power.close()
        }
    }

    /** How a connection ended. */
    private sealed interface Lost {
        /** Another network, so nothing is known against the collector. */
        data object NetworkChanged : Lost
        data object NoAnswer : Lost
        data object NoPermission : Lost

        /** It will hardly take soon what it refuses now. */
        data object Refused : Lost
        data class Over(val ended: Ended) : Lost
    }

    private inner class Following(private val collector: PairedCollector, private val token: Token) {
        private val client = PinnedClient(collector.fingerprint)

        /** Where it answered last. */
        private var place: Address? = null
        private var openedAt: Duration? = null
        private var heardAt = elapsed()
        private var since = clock()

        suspend fun run() {
            told.value = WatchState.Connecting(collector.name)
            var wait = timing.firstWait
            try {
                while (true) {
                    networkChanged.tryReceive()
                    hurry.tryReceive()
                    wakes.tryReceive()
                    openedAt = null
                    power.stayAwake()
                    val lost = when {
                        !mayReach(collector.addresses) -> Lost.NoPermission
                        !hasNetwork() -> Lost.NoAnswer
                        else -> connect()
                    }
                    if (openedAt?.let { heardAt - it >= timing.steady } == true) wait = timing.firstWait
                    when (lost) {
                        Lost.NetworkChanged -> {
                            client.close() // its connections are of the old network
                            wait = timing.firstWait
                            continue
                        }
                        // The list changes, which ends this.
                        is Lost.Over -> withContext(NonCancellable) { collectors.end(collector.fingerprint, lost.ended) }
                        Lost.NoPermission, Lost.Refused, Lost.NoAnswer -> Unit
                    }
                    tell(lost)
                    val pause = untilTheWarning(if (lost == Lost.NoAnswer) wait else timing.lastWait)
                    power.wakeAfter(pause)
                    power.mayRest()
                    val isNewNetwork = waitFor(pause)
                    wait = when {
                        isNewNetwork || lost == Lost.NoPermission -> timing.firstWait
                        else -> (wait * 2).coerceAtMost(timing.lastWait)
                    }
                }
            } finally {
                client.close()
                power.mayRest()
            }
        }

        /** Not past the moment at which the user wants to know. */
        private fun untilTheWarning(pause: Duration): Duration {
            val left = memory.warnAfter.value?.let { it - (clock().toEpochMilli() - since.toEpochMilli()).milliseconds }
            return if (left == null || !left.isPositive()) pause else minOf(pause, left.coerceAtLeast(timing.firstWait))
        }

        private fun tell(lost: Lost) {
            val limit = memory.warnAfter.value
            if (limit != null && since + limit.toJavaDuration() <= clock()) silence.value = Silence(collector.name, since)
            told.value = when {
                lost == Lost.NoPermission -> WatchState.NoPermission(collector.name)
                since + timing.patience.toJavaDuration() <= clock() -> WatchState.Away(collector.name, since)
                told.value is WatchState.NoPermission -> WatchState.Connecting(collector.name)
                else -> return
            }
        }

        /** True when it ended for another network. */
        private suspend fun waitFor(wait: Duration): Boolean = withTimeoutOrNull(wait) {
            select {
                networkChanged.onReceive { true }
                hurry.onReceive { false }
                // The time limit does not go on while the device sleeps, and the alarm does.
                wakes.onReceive { false }
            }
        } ?: false

        private suspend fun connect(): Lost = coroutineScope {
            val reading = async { read() }
            var lost: Lost? = null
            while (lost == null) {
                lost = select {
                    reading.onAwait { it }
                    networkChanged.onReceive { Lost.NetworkChanged }
                    wakes.onReceive { if (isDead()) Lost.NoAnswer else null }
                }
            }
            reading.cancel()
            lost
        }

        /** Looks whether something was heard while the device slept, in which no time limit runs out. */
        private suspend fun isDead(): Boolean {
            if (openedAt == null) return false // it has a limit of its own, and the device is awake now
            if (elapsed() - heardAt > timing.silence) {
                val before = heardAt
                delay(timing.grace)
                if (heardAt == before) return true
            }
            power.wakeAfter(timing.look)
            power.mayRest()
            return false
        }

        private suspend fun read(): Lost {
            val address = findPlace() ?: return Lost.NoAnswer
            place = address
            return client.follow(
                address, listOf("stream"), token, memory.readTo(collector.fingerprint), timing.silence, mapOf("only" to "notices"),
            ).mapNotNull(::endOf).firstOrNull() ?: Lost.NoAnswer
        }

        private suspend fun findPlace(): Address? {
            // Where it was a moment ago is the likeliest.
            val places = (listOfNotNull(place) + collector.addresses).distinct()
            return places.singleOrNull() ?: (client.reach(places) as? Reached.At)?.address
        }

        /** Null for what does not end the stream. */
        private fun endOf(part: StreamPart): Lost? {
            if (part !is StreamPart.Ended) {
                heardAt = elapsed()
                since = clock()
            }
            return when (part) {
                StreamPart.Heard -> null
                is StreamPart.Event -> take(part.event)
                is StreamPart.Ended -> endOf(part.why)
            }
        }

        private fun endOf(why: Answer?): Lost {
            val refused = why as? Answer.Refused ?: return Lost.NoAnswer
            return when {
                refused.status == 401 && refused.refusal.code == "moved" -> Lost.Over(Ended.Moved(refused.refusal.primary))
                refused.status == 401 -> Lost.Over(Ended.Removed)
                refused.status < 500 -> Lost.Refused
                else -> Lost.NoAnswer // it stops, or takes no other devices for now
            }
        }

        private fun take(event: ServerEvent): Lost? {
            when (val news = streamEventOf(event.name, event.data)) {
                StreamEvent.Reset -> {
                    // Where it goes on from. After another database it is not what was asked for.
                    if (event.id.isNotEmpty()) memory.setReadTo(collector.fingerprint, event.id)
                    if (openedAt == null) openedAt = elapsed()
                    told.value = WatchState.Connected(collector.name)
                    silence.value = null
                    power.wakeAfter(timing.look)
                    power.mayRest()
                }
                is StreamEvent.Noticed -> {
                    power.stayAwake()
                    desk.take(collector.fingerprint, news.notice, event.id.ifEmpty { null })
                    power.mayRest()
                }
                is StreamEvent.NoticesHandled -> {
                    power.stayAwake()
                    handled(collector.fingerprint, news.ids)
                    power.mayRest()
                }
                is StreamEvent.WaitingChanged -> {
                    power.stayAwake()
                    settle(collector.fingerprint, news.waiting)
                    power.mayRest()
                }
                StreamEvent.Removed -> return Lost.Over(Ended.Removed)
                is StreamEvent.Moved -> return Lost.Over(Ended.Moved(news.primary))
                else -> Unit
            }
            return null
        }
    }
}
