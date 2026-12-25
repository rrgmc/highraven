package com.rangelreale.highraven.system

import android.app.Notification
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.os.Process
import android.service.notification.StatusBarNotification
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.jsonObjectOf
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.Robolectric
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment
import org.robolectric.Shadows.shadowOf

private const val CLAUDE = "com.anthropic.claude"
private const val MARK = "com.anthropic.claude.notification.extra.SESSION_ID_HASH"
private const val OWN = "d39deaaa8b592c456a08f058375188c1f4ef1c4ad7ab25a17945699a07a89fcc"

@RunWith(RobolectricTestRunner::class)
class AgentNoticesTest {
    private val context: Context get() = RuntimeEnvironment.getApplication()
    private val notices by lazy { AgentNotices(context) }
    private val service = Robolectric.buildService(AgentNoticeListener::class.java).create()
    private val session = Session.fromJson(
        checkNotNull(jsonObjectOf("""{"id": "claude:1", "agent": "claude", "title": "Shop", "open": {"web": "https://claude.ai/code/session_01AB"}}""")),
    )

    @After
    fun endTheService() {
        service.destroy()
    }

    private fun tap(action: String): PendingIntent =
        PendingIntent.getActivity(context, 0, Intent(action).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK), PendingIntent.FLAG_IMMUTABLE)
            // As on a phone, where the system does not name an app that this one does not see.
            .also { shadowOf(it).setCreatorPackage(null) }

    private fun posted(id: Int, tap: PendingIntent?, app: String = CLAUDE, mark: String? = OWN) {
        val notice = Notification.Builder(context, "any").setContentTitle("Shop: Claude").setContentIntent(tap).build()
        notice.extras.putString(MARK, mark)
        @Suppress("DEPRECATION")
        val shown = StatusBarNotification(app, app, id, null, 1, 1, 0, notice, Process.myUserHandle(), 0)
        shadowOf(service.get()).addActiveNotification(shown)
    }

    private fun started(): String? = shadowOf(RuntimeEnvironment.getApplication()).nextStartedActivity?.action

    @Test
    fun itOpensTheNotificationOfTheSession() {
        posted(1, tap("other"), mark = OWN.reversed())
        posted(3, tap("unmarked"), mark = null)
        posted(2, tap("own"))
        service.get().onListenerConnected()
        assertTrue(notices.open(session))
        assertEquals("own", started())
    }

    @Test
    fun onlyAScreenOfTheAgentsAppCounts() {
        posted(1, tap("another app"), app = "com.example")
        posted(2, null)
        posted(3, PendingIntent.getBroadcast(context, 0, Intent("no screen"), PendingIntent.FLAG_IMMUTABLE))
        service.get().onListenerConnected()
        assertFalse(notices.open(session))
        assertNull(started())
    }

    @Test
    fun withoutTheConnectionThereIsNone() {
        posted(1, tap("own"))
        assertFalse(notices.open(session))
        service.get().onListenerConnected()
        service.get().onListenerDisconnected()
        assertFalse(notices.open(session))
        assertNull(started())
    }

    @Test
    fun theSystemSaysWhetherItIsAllowed() {
        assertFalse(notices.mayRead())
        val listener = ComponentName(context, AgentNoticeListener::class.java)
        shadowOf(context.getSystemService(NotificationManager::class.java)).setNotificationListenerAccessGranted(listener, true)
        assertTrue(notices.mayRead())
    }
}
