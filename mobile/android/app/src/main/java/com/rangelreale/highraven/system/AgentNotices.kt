package com.rangelreale.highraven.system

import android.app.ActivityOptions
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.os.Build
import android.os.Bundle
import android.provider.Settings
import android.service.notification.NotificationListenerService
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.agentApp
import com.rangelreale.highraven.meaning.markIn

/**
 * The way to the notifications that show now, which the system gives only once the user allowed it.
 * It is connected while the app is open (the manifest says so), and keeps nothing of them.
 */
class AgentNoticeListener : NotificationListenerService() {
    override fun onListenerConnected() {
        connected = this
    }

    override fun onListenerDisconnected() {
        connected = null
    }

    override fun onDestroy() {
        connected = null
        super.onDestroy()
    }

    companion object {
        /** Null while the system lets it see nothing. On the main thread only. */
        internal var connected: AgentNoticeListener? = null
            private set
    }
}

/**
 * Opens a session through the notification that its agent's own app shows for it. Claude's app offers
 * to change the account for its own notifications, and for no link.
 */
class AgentNotices(private val context: Context) {
    private val listener = ComponentName(context, AgentNoticeListener::class.java)
    private val manager = context.getSystemService(NotificationManager::class.java)

    fun mayRead(): Boolean = manager.isNotificationListenerAccessGranted(listener)

    fun setOpen(isOpen: Boolean) = when {
        !mayRead() -> Unit
        isOpen -> NotificationListenerService.requestRebind(listener)
        else -> NotificationListenerService.requestUnbind(listener)
    }

    /** The page of the system's settings where the user allows it, or takes it back. */
    fun settings(): Intent = Intent(Settings.ACTION_NOTIFICATION_LISTENER_DETAIL_SETTINGS)
        .putExtra(Settings.EXTRA_NOTIFICATION_LISTENER_COMPONENT_NAME, listener.flattenToString())

    /** False when that app shows no notification of the session. */
    fun open(session: Session): Boolean {
        val app = session.agentApp() ?: return false
        val mark = session.markIn(app) ?: return false
        val shown = try {
            AgentNoticeListener.connected?.activeNotifications.orEmpty()
        } catch (_: SecurityException) { // taken back just now
            return false
        }
        // The system says whose a notification is. Of who made its tap it says nothing here, as this
        // app does not see the other one.
        val tap = shown.filter { it.packageName == app.packageName && it.notification.extras.getString(app.sessionMark) == mark }
            .firstNotNullOfOrNull { shownOne -> shownOne.notification.contentIntent?.takeIf { it.isActivity } }
            ?: return false
        return try {
            tap.send(context, 0, null, null, null, null, mayStart())
            true
        } catch (_: PendingIntent.CanceledException) {
            false
        }
    }

    /** Without it the system does not let the other app's screen come to the front. */
    private fun mayStart(): Bundle {
        @Suppress("DEPRECATION") // its successor came with Android 16
        val mode = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.BAKLAVA) {
            ActivityOptions.MODE_BACKGROUND_ACTIVITY_START_ALLOW_IF_VISIBLE
        } else {
            ActivityOptions.MODE_BACKGROUND_ACTIVITY_START_ALLOWED
        }
        return ActivityOptions.makeBasic().setPendingIntentBackgroundActivityStartMode(mode).toBundle()
    }
}
