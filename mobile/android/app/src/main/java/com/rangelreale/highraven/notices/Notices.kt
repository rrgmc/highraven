package com.rangelreale.highraven.notices

import android.content.Context
import android.os.SystemClock
import com.rangelreale.highraven.R
import com.rangelreale.highraven.connection.Address
import com.rangelreale.highraven.live.Board
import com.rangelreale.highraven.store.CollectorList
import java.io.File
import kotlin.time.Duration
import kotlin.time.Duration.Companion.milliseconds
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Deferred
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.async
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.conflate
import kotlinx.coroutines.flow.distinctUntilChanged
import kotlinx.coroutines.flow.filter
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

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
) {
    val system = SystemNotices(context)
    val memory = NoticeMemory(file)
    private val desk = NoticeDesk(memory, system::show)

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
            board.notices.collect { desk.take(it.collector, it.notice) }
        }
        // What the board shows as over needs no notification. Without the board nothing says so.
        scope.launch(Dispatchers.Default) {
            board.state.filter { it.isLive }.conflate().collect { state ->
                val sessions = state.data.sessions.associateBy { it.id }
                system.withdraw { collector, session, kind ->
                    collector == state.collector?.fingerprint?.text && isSettled(kind, sessions[session])
                }
            }
        }
        scope.launch {
            collectors.state.filter { it.isLoaded }.map { it.all.map { one -> one.fingerprint.text } }.distinctUntilChanged()
                .collect { paired -> system.withdraw { collector, _, _ -> collector !in paired } }
        }
        // A collector that was paired just now, or chosen in place of one that needs pairing.
        scope.launch { collectors.state.collect { if (isOpen) startIfWanted() } }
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

    private var running: NoticeWatch? = null

    fun newWatch(power: Power) = NoticeWatch(
        collectors, memory, desk,
        settle = { from, waiting ->
            system.withdraw { collector, session, kind -> collector == from.text && isSettled(kind, session, waiting) }
        },
        networkChanges, hasNetwork, mayReach, power,
        elapsed = { SystemClock.elapsedRealtime().milliseconds },
    ).also { running = it }

    private suspend fun startIfWanted() {
        load()
        val shown = collectors.state.first { it.isLoaded }.shown
        val isOfUse = memory.inBackground.value && system.mayShow() && shown?.needsPairing == false
        if (!isOfUse || watching.value != null) return
        try {
            context.startForegroundService(NoticeService.start(context))
        } catch (_: IllegalStateException) { // Android does not let it start from where the app is now
            system.tellStopped(context.getString(R.string.service_refused))
        } catch (_: SecurityException) {
            system.tellStopped(context.getString(R.string.service_refused))
        }
    }
}
