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

@RunWith(RobolectricTestRunner::class)
class AgentNoticesTest {
    private val context: Context get() = RuntimeEnvironment.getApplication()
    private val notices by lazy { AgentNotices(context) }
    private val service = Robolectric.buildService(AgentNoticeListener::class.java).create()
    private val session = Session.fromJson(
        checkNotNull(jsonObjectOf("""{"id": "claude:1", "agent": "claude", "title": "Shop", "open": {"web": "https://claude.ai/code/session_1"}}""")),
    )

    @After
    fun endTheService() {
        service.destroy()
    }

    private fun tap(action: String): PendingIntent =
        PendingIntent.getActivity(context, 0, Intent(action).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK), PendingIntent.FLAG_IMMUTABLE)
            .also { shadowOf(it).setCreatorPackage(CLAUDE) }

    private fun posted(id: Int, tap: PendingIntent?, app: String = CLAUDE, flags: Int = 0, conversation: String? = "Shop") {
        val notice = Notification.Builder(context, "any").setContentTitle("Shop: Claude").setContentIntent(tap).build()
        notice.flags = flags
        notice.extras.putCharSequence(Notification.EXTRA_CONVERSATION_TITLE, conversation)
        @Suppress("DEPRECATION")
        val shown = StatusBarNotification(app, app, id, null, 1, 1, 0, notice, Process.myUserHandle(), 0)
        shadowOf(service.get()).addActiveNotification(shown)
    }

    private fun started(): String? = shadowOf(RuntimeEnvironment.getApplication()).nextStartedActivity?.action

    @Test
    fun itOpensTheNotificationOfTheSession() {
        posted(1, tap("other"), conversation = "Garden")
        posted(2, tap("own"))
        service.get().onListenerConnected()
        assertTrue(notices.open(session, listOf(session)))
        assertEquals("own", started())
    }

    @Test
    fun onlyATapOfTheAgentsAppCounts() {
        posted(1, tap("another app"), app = "com.example")
        posted(2, tap("summary"), flags = Notification.FLAG_GROUP_SUMMARY)
        posted(3, null)
        posted(4, tap("made by another").also { shadowOf(it).setCreatorPackage("com.example") })
        service.get().onListenerConnected()
        assertFalse(notices.open(session, listOf(session)))
        assertNull(started())
    }

    @Test
    fun withoutTheConnectionThereIsNone() {
        posted(1, tap("own"))
        assertFalse(notices.open(session, listOf(session)))
        service.get().onListenerConnected()
        service.get().onListenerDisconnected()
        assertFalse(notices.open(session, listOf(session)))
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
