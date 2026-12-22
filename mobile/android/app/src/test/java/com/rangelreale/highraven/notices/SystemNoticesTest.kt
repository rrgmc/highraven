package com.rangelreale.highraven.notices

import android.app.Application
import android.app.Notification
import android.app.NotificationManager
import android.content.Context
import android.content.Intent
import android.net.Uri
import com.rangelreale.highraven.MainActivity
import com.rangelreale.highraven.SessionTarget
import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.Notice
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(application = Application::class)
class SystemNoticesTest {
    private val context: Context get() = RuntimeEnvironment.getApplication()
    private val manager get() = context.getSystemService(NotificationManager::class.java)
    private val notices by lazy { SystemNotices(context) }
    private val home = checkNotNull(Fingerprint.fromText("ab".repeat(32)))
    private val laptop = checkNotNull(Fingerprint.fromText("cd".repeat(32)))

    private fun notice(session: String, question: String = "Which one?") =
        Notice(1, "needs_input", null, session, title = "Shop", question = question)

    private fun titles() = manager.activeNotifications.map { it.notification.extras.getString(Notification.EXTRA_TEXT) }

    /** What the activity gets from a tap on each. */
    private fun tapped() = manager.activeNotifications.map {
        val tap = shadowOf(it.notification.contentIntent)
        assertTrue(tap.isImmutable)
        assertEquals(MainActivity::class.java.name, tap.savedIntent.component?.className)
        MainActivity.targetOf(tap.savedIntent)
    }

    @Before
    fun makeChannels() = notices.makeChannels()

    @Test
    fun aTapOpensTheSessionOfItsNotification() {
        notices.show(home, notice("claude:1"))
        notices.show(home, notice("claude:2"))
        notices.show(laptop, notice("claude:1"))
        assertEquals(
            setOf(SessionTarget("claude:1", home.text), SessionTarget("claude:2", home.text), SessionTarget("claude:1", laptop.text)),
            tapped().toSet(),
        )
    }

    @Test
    fun aNewerOneTakesThePlaceOfTheSessionsLast() {
        notices.show(home, notice("claude:1", "First?"))
        notices.show(home, notice("claude:1", "Second?"))
        assertEquals(1, titles().size)
        assertTrue(titles().single().orEmpty().startsWith("Second?"))
    }

    @Test
    fun takesBackOnlyWhatIsOver() {
        notices.show(home, notice("claude:1"))
        notices.show(laptop, notice("claude:1"))
        notices.withdraw { collector, session, kind -> collector == home.text && session == "claude:1" && kind == "needs_input" }
        assertEquals(listOf(SessionTarget("claude:1", laptop.text)), tapped())
    }

    @Test
    fun anIntentOfAnotherAppIsOnlyAWish() {
        fun link(text: String) = MainActivity.targetOf(Intent(Intent.ACTION_VIEW, Uri.parse(text)))
        fun session(id: String) = MainActivity.targetOf(MainActivity.openSession(context, home, id))
        assertEquals(SessionTarget("claude:1"), link("highraven:session/claude%3A1"))
        assertNull(link("highraven:pair?v=1"))
        assertNull(MainActivity.targetOf(Intent(Intent.ACTION_MAIN)))
        assertNull(session(""))
        assertNull(session("claude:\n1"))
        assertNull(session("x".repeat(501)))
    }
}
