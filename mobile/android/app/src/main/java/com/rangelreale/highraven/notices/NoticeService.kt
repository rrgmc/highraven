package com.rangelreale.highraven.notices

import android.app.Service
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.ServiceInfo
import android.os.IBinder
import com.rangelreale.highraven.HighRaven
import com.rangelreale.highraven.R
import kotlin.time.Duration.Companion.milliseconds
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.MainScope
import kotlinx.coroutines.cancel
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.collectLatest
import kotlinx.coroutines.flow.combine
import kotlinx.coroutines.flow.distinctUntilChanged
import kotlinx.coroutines.flow.onEach
import kotlinx.coroutines.launch

/**
 * Keeps the app alive for the notices of the shown collector (docs/mobile.md, "Android: the background
 * service"), and says so in a lasting notification. What it does is in [NoticeWatch].
 */
class NoticeService : Service() {
    private val scope: CoroutineScope = MainScope()
    private val notices get() = (application as HighRaven).notices
    private var watch: NoticeWatch? = null

    /** Whether the lasting notification is to stay. */
    private var isGoingOn = false

    /** The user wiped it away. A change would bring it back. */
    private var isWiped = false

    private val signals = object : BroadcastReceiver() {
        override fun onReceive(context: Context, intent: Intent) {
            when {
                intent.action == DevicePower.WAKE -> watch?.woken()
                intent.action == SystemNotices.WIPED -> isWiped = true
                // The user turned the notifications off in the system's settings, so nobody would see any.
                !notices.system.mayShow() -> stopSelf()
                // Somebody is here, and the device is awake anyway.
                else -> watch?.tryNow()
            }
        }
    }

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        // At once, whatever comes after it: the system ends an app that waits with this.
        // The system starts it again also after the user took the permission away, and nobody would see any.
        if (!goToForeground() || !notices.system.mayShow()) {
            stopSelf()
            return START_NOT_STICKY
        }
        if (watch == null) start()
        return START_STICKY
    }

    private fun goToForeground(): Boolean = try {
        startForeground(
            SystemNotices.LASTING,
            notices.system.lasting(watch?.state?.value ?: WatchState.Starting),
            ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE,
        )
        true
    } catch (_: RuntimeException) { // each refusal is a class of its own
        notices.system.tellStopped(getString(R.string.service_refused))
        false
    }

    private fun start() {
        // Not ACTION_USER_PRESENT, which comes from the system's UI: only an exported receiver gets it.
        val filter = IntentFilter(DevicePower.WAKE).apply {
            addAction(Intent.ACTION_SCREEN_ON)
            addAction(SystemNotices.WIPED)
        }
        registerReceiver(signals, filter, RECEIVER_NOT_EXPORTED)
        val watch = notices.newWatch(DevicePower(this)).also { this.watch = it }
        scope.launch {
            notices.load()
            // The system can start it again by itself.
            if (notices.isPaused()) return@launch stopSelf()
            launch { watch.run() }
            launch {
                combine(watch.silent, notices.memory.warnAfter) { silence, limit -> silence.takeIf { limit != null } }
                    .distinctUntilChanged()
                    .collect { if (it == null) notices.system.takeBackSilence() else notices.system.tellSilence(it) }
            }
            // This is first: a start by the system can come after it was turned off.
            combine(notices.memory.inBackground, notices.pausedSince, watch.state) { isWanted, paused, state -> (isWanted && paused == null) to state }
                .distinctUntilChanged()
                .onEach { (isWanted, state) -> tell(isWanted, state) }
                .collectLatest { (_, state) ->
                    delay(QUIET)
                    if (isGoingOn && !isWiped) notices.system.changeLasting(state)
                }
        }
    }

    private fun tell(isWanted: Boolean, state: WatchState) {
        notices.watching.value = state
        isGoingOn = isWanted && state != WatchState.NoCollector && state !is WatchState.NeedsPairing
        when {
            isGoingOn -> notices.system.takeBackStopped()
            // Nothing comes of this until the user pairs again, which starts it again.
            isWanted && state is WatchState.NeedsPairing -> {
                notices.system.tellStopped(notices.system.textOf(state))
                stopSelf()
            }
            else -> stopSelf()
        }
    }

    override fun onDestroy() {
        scope.cancel()
        if (watch != null) unregisterReceiver(signals)
        notices.watching.value = null
        notices.system.takeBackSilence()
        super.onDestroy()
    }

    companion object {
        private val QUIET = 300.milliseconds

        fun start(context: Context) = Intent(context, NoticeService::class.java)
    }
}

/** After a start of the device, once it was unlocked, and after an update of the app, which ends its service. */
class StartWithDevice : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        if (intent.action != Intent.ACTION_BOOT_COMPLETED && intent.action != Intent.ACTION_MY_PACKAGE_REPLACED) return
        val pending = goAsync()
        (context.applicationContext as HighRaven).notices.startInBackground(pending::finish)
    }
}
