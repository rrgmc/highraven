package com.rangelreale.highraven.notices

import android.app.AlarmManager
import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import android.os.PowerManager
import android.os.SystemClock
import kotlin.time.Duration

/** Wake locks that end by themselves, and alarms that need no permission and also come in deep sleep. */
class DevicePower(context: Context) : Power {
    private val alarms = context.getSystemService(AlarmManager::class.java)
    private val wake = PendingIntent.getBroadcast(
        context, 0, Intent(WAKE).setPackage(context.packageName), PendingIntent.FLAG_IMMUTABLE,
    )
    private val lock = context.getSystemService(PowerManager::class.java)
        .newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "highraven:notices")
        .apply { setReferenceCounted(false) }
    private var isClosed = false

    @Synchronized
    override fun stayAwake() {
        if (!isClosed) lock.acquire(LONGEST_AWAKE)
    }

    @Synchronized
    override fun mayRest() {
        if (lock.isHeld) lock.release()
    }

    /** Not to the second, which is what an exact alarm would need a permission for. */
    @Synchronized
    override fun wakeAfter(wait: Duration) {
        if (isClosed) return
        alarms.setAndAllowWhileIdle(
            AlarmManager.ELAPSED_REALTIME_WAKEUP, SystemClock.elapsedRealtime() + wait.inWholeMilliseconds, wake,
        )
    }

    @Synchronized
    override fun close() {
        isClosed = true
        alarms.cancel(wake)
        mayRest()
    }

    companion object {
        /** The alarm, for a receiver of the service. */
        const val WAKE = "com.rangelreale.highraven.WAKE"

        // A try has 10 s for each address, which it asks nearly at the same time, and 10 more to answer.
        private const val LONGEST_AWAKE = 20_000L
    }
}
