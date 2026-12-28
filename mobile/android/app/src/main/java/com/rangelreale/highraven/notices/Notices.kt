package com.rangelreale.highraven.notices

import android.content.Context
import android.os.SystemClock
import com.rangelreale.highraven.R
import com.rangelreale.highraven.SessionTarget
import com.rangelreale.highraven.connection.Address
import com.rangelreale.highraven.live.Board
import com.rangelreale.highraven.live.CollectorNotice
import com.rangelreale.highraven.live.HandledNotices
import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.isSettled
import com.rangelreale.highraven.store.CollectorList
import java.io.File
import java.time.Instant
import kotlin.time.Duration
import kotlin.time.Duration.Companion.milliseconds
import kotlin.time.Duration.Companion.seconds
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Deferred
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.async
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.conflate
import kotlinx.coroutines.flow.distinctUntilChanged
import kotlinx.coroutines.flow.filter
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeoutOrNull

/**
 * What tells the user of a session while the app does not show it (docs/mobile.md, "Notifications"):
 * the notifications of the app's own stream while it is open, and the service for the rest.
 */
class Notices(
    private val context: Context,
    private val scope: CoroutineScope,
    file: File,
    private val collectors: CollectorList,
    private val board: Board,
    private val networkChanges: Flow<Unit>,
    private val hasNetwork: () -> Boolean,
    private val mayReach: (List<Address>) -> Boolean,
    /** Since when the user has paused the app. The service then ends itself. */
    val pausedSince: StateFlow<Instant?>,
) {
    val system = SystemNotices(context) { board.state.value.data.looks }
    val memory = NoticeMemory(file)
    private val desk = NoticeDesk(memory, system::show)
    private val handled = HandledWord(collectors, mayReach)

    /** What the service does. Null while it does not run. */
    val watching = MutableStateFlow<WatchState?>(null)

    private val loading: Deferred<Unit> = scope.async(Dispatchers.IO) {
        system.makeChannels()
        memory.load()
    }
    private var isOpen = false

    suspend fun load() = loading.await()

    /** Once, as the app starts. */
    fun follow() {
        scope.launch(Dispatchers.Default) {
            load()
            board.notices.collect { news ->
                when (news) {
                    is CollectorNotice -> desk.take(news.collector, news.notice)
                    is HandledNotices -> system.withdrawHandled(news.collector, news.ids)
                }
            }
        }
        // What the board shows as over needs no notification. Without the board nothing says so.
        scope.launch(Dispatchers.Default) {
            board.state.filter { it.isLive }.conflate().collect { state ->
                val sessions = state.data.sessions.associateBy { it.id }
                system.withdraw {
                    it.collector == state.collector?.fingerprint?.text && isSettled(it.kind, sessions[it.session])
                }
            }
        }
        scope.launch {
            collectors.state.filter { it.isLoaded }
                .map { it.all.map { one -> one.fingerprint }.filter(it::mayKeep).map(Fingerprint::text) }.distinctUntilChanged()
                .collect { kept -> system.withdraw { it.collector !in kept } }
        }
        scope.launch {
            var wasPaused = false
            pausedSince.collect { since ->
                if (since == null && wasPaused) resume()
                wasPaused = since != null
            }
        }
        // A collector that was paired just now, or chosen in place of one that needs pairing.
        scope.launch { collectors.state.collect { if (isOpen) startIfWanted() } }
    }

    private suspend fun resume() {
        withContext(Dispatchers.IO) {
            load()
            memory.skipMissed()
        }
        // One that the pause has ended may still be about to go, as after two quick taps.
        withTimeoutOrNull(2.seconds) { watching.first { it == null } }
        startIfWanted()
    }

    /** Known once the app has read its files. */
    suspend fun isPaused(): Boolean {
        collectors.state.first { it.isLoaded }
        return pausedSince.value != null
    }

    /** Whether the app shows. Only then does Android always let the service start. */
    fun setOpen(isOpen: Boolean) {
        this.isOpen = isOpen
        if (!isOpen) return
        scope.launch { startIfWanted() }
        running?.tryNow()
    }

    fun setInBackground(on: Boolean) {
        scope.launch {
            withContext(Dispatchers.IO) {
                load()
                memory.setInBackground(on)
            }
            if (on) startIfWanted() else system.takeBackStopped() // and the service ends itself
        }
    }

    /** How long the service gets no answer before the user is told. Null: never. */
    fun setWarnAfter(wait: Duration?) {
        scope.launch {
            withContext(Dispatchers.IO) {
                load()
                memory.setWarnAfter(wait)
            }
            running?.tryNow() // the pause that goes on ends when the old time does
        }
    }

    fun startInBackground(then: () -> Unit) {
        scope.launch {
            try {
                startIfWanted()
            } finally {
                then()
            }
        }
    }

    /** The user opened a session, from its notification or in the app. */
    fun opened(target: SessionTarget) {
        scope.launch { handled.opened(target.collector, target.sessionId) }
    }

    /** The user wiped a notification away. */
    fun cleared(collector: String, id: Long, then: () -> Unit) {
        scope.launch {
            try {
                handled.cleared(collector, id)
            } finally {
                then()
            }
        }
    }

    private var running: NoticeWatch? = null

    fun newWatch(power: Power) = NoticeWatch(
        collectors, memory, desk,
        settle = { from, waiting ->
            system.withdraw { it.collector == from.text && isSettled(it.kind, it.session, waiting) }
        },
        handled = system::withdrawHandled,
        networkChanges, hasNetwork, mayReach, power,
        elapsed = { SystemClock.elapsedRealtime().milliseconds },
    ).also { running = it }

    private suspend fun startIfWanted() {
        load()
        val shown = collectors.state.first { it.isLoaded }.shown
        val isOfUse = memory.inBackground.value && system.mayShow() && shown?.needsPairing == false
        if (!isOfUse || isPaused() || watching.value != null) return
        try {
            context.startForegroundService(NoticeService.start(context))
        } catch (_: IllegalStateException) { // Android does not let it start from where the app is now
            system.tellStopped(context.getString(R.string.service_refused))
        } catch (_: SecurityException) {
            system.tellStopped(context.getString(R.string.service_refused))
        }
    }
}
