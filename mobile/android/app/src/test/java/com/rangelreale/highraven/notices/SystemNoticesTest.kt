package com.rangelreale.highraven.notices

import android.app.Application
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.content.Context
import android.content.Intent
import android.net.Uri
import com.rangelreale.highraven.MainActivity
import com.rangelreale.highraven.SessionTarget
import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.isSettled
import com.rangelreale.highraven.meaning.Notice
import com.rangelreale.highraven.meaning.Waiting
import java.time.Instant
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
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
        notices.withdraw { it == ShownNotice(home.text, "claude:1", "needs_input", 1) }
        assertEquals(listOf(SessionTarget("claude:1", laptop.text)), tapped())
    }

    @Test
    fun takesBackWhatWasHandledElsewhere() {
        notices.show(home, notice("claude:1").copy(id = 7))
        notices.show(home, notice("claude:2").copy(id = 8))
        notices.show(laptop, notice("claude:1").copy(id = 7))
        notices.withdrawHandled(home, setOf(6, 7))
        assertEquals(setOf(SessionTarget("claude:2", home.text), SessionTarget("claude:1", laptop.text)), tapped().toSet())
        // One that took the place of a handled one stays.
        notices.show(home, notice("claude:2").copy(id = 9))
        notices.withdrawHandled(home, setOf(8))
        assertEquals(2, titles().size)
    }

    @Test
    fun whoeverWipesOneAwaySaysWhichItWas() {
        notices.show(home, notice("claude:1").copy(id = 7))
        notices.show(home, notice("claude:2").copy(id = 8))
        notices.show(home, notice("claude:1").copy(id = 9)) // in the place of the first
        val cleared = manager.activeNotifications.map { shadowOf(it.notification.deleteIntent) }
        assertTrue(cleared.all { it.isBroadcast && it.isImmutable })
        assertTrue(cleared.all { it.savedIntent.component?.className == NoticeCleared::class.java.name })
        assertTrue(cleared.all { it.savedIntent.getStringExtra(NoticeCleared.COLLECTOR) == home.text })
        assertEquals(setOf(8L, 9L), cleared.map { it.savedIntent.getLongExtra(NoticeCleared.ID, 0) }.toSet())
    }

    /** What a launcher makes of the notifications: at least one for each that may count. */
    private fun numberOnTheIcon(): Int = manager.activeNotifications.map { it.notification }
        .filter { manager.getNotificationChannel(it.channelId).canShowBadge() }.sumOf { maxOf(1, it.number) }

    @Test
    fun theIconCountsTheNotificationsOfTheSessionsAlone() {
        notices.changeLasting(WatchState.Connected("Home"))
        notices.tellSilence(NoticeWatch.Silence("Home", Instant.now()))
        assertEquals(0, numberOnTheIcon())
        notices.show(home, notice("claude:1"))
        notices.show(home, notice("claude:2").copy(kind = "ci_failed")) // of a pull request
        assertEquals(1, numberOnTheIcon())
    }

    @Test
    fun theLastingOneSaysNothingOfTheSessionsAndTurnsNothingOff() {
        val lasting = notices.lasting(WatchState.Connected("Home"))
        assertEquals("Connected to Home", lasting.extras.getString(Notification.EXTRA_TITLE))
        assertNull(lasting.extras.getString(Notification.EXTRA_TEXT))
        assertEquals(0, lasting.number)
        val button = shadowOf(lasting.actions.single().actionIntent)
        assertTrue(button.isActivity && button.isImmutable)
        assertTrue(MainActivity.isForNotices(button.savedIntent))
        val tap = shadowOf(lasting.contentIntent).savedIntent
        assertFalse(MainActivity.isForNotices(tap))
        assertFalse(tap.filterEquals(button.savedIntent)) // else the system takes one for the other
    }

    @Test
    fun aLostConnectionHasAChannelOfItsOwnAndGoesOnceItIsBack() {
        notices.changeLasting(WatchState.Connected("Home"))
        notices.tellSilence(NoticeWatch.Silence("Home", Instant.now()))
        val (lasting, lost) = manager.activeNotifications.sortedBy { it.id }.map { it.notification }
        assertEquals("Not connected to Home", lost.extras.getString(Notification.EXTRA_TITLE))
        assertTrue(lost.channelId != lasting.channelId)
        assertEquals(NotificationManager.IMPORTANCE_LOW, manager.getNotificationChannel(lost.channelId).importance)
        notices.takeBackSilence()
        assertEquals(listOf(lasting.channelId), manager.activeNotifications.map { it.notification.channelId })
    }

    @Test
    fun thePermissionIsAskedForUntilTheSystemAsksNoMore() {
        assertEquals(NoticePermission.CanAsk, noticePermission(isAllowed = false, wasRefused = false, mayExplain = false))
        assertEquals(NoticePermission.CanAsk, noticePermission(isAllowed = false, wasRefused = true, mayExplain = true))
        assertEquals(NoticePermission.Refused, noticePermission(isAllowed = false, wasRefused = true, mayExplain = false))
        assertEquals(NoticePermission.Allowed, noticePermission(isAllowed = true, wasRefused = true, mayExplain = false))
    }

    @Test
    fun whoWaitsNoMoreNeedsNoNotification() {
        val waiting = Waiting(setOf("claude:1"), setOf("claude:2"))
        assertFalse(isSettled("needs_input", "claude:1", waiting))
        assertFalse(isSettled("may_need_input", "claude:2", waiting))
        assertTrue(isSettled("needs_input", "claude:3", waiting))
        for (kind in listOf("error", "ci_failed", "all_merged")) assertFalse(kind, isSettled(kind, "claude:3", waiting))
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

/** The first start of a version with other channels than the one before. */
@RunWith(RobolectricTestRunner::class)
@Config(application = Application::class)
class OldChannelsTest {
    private val manager get() = RuntimeEnvironment.getApplication().getSystemService(NotificationManager::class.java)
    private val notices by lazy { SystemNotices(RuntimeEnvironment.getApplication()) }

    @Test
    fun theChannelOfTheNumberIsGone() {
        manager.createNotificationChannel(NotificationChannel("count", "Old", NotificationManager.IMPORTANCE_LOW))
        notices.makeChannels()
        assertEquals(setOf("waits", "pull_requests", "lost", "service"), manager.notificationChannels.map { it.id }.toSet())
    }

    @Test
    fun theOldChannelOfThePullsLeavesWhatTheUserSet() {
        manager.createNotificationChannel(
            NotificationChannel("pulls", "Old", NotificationManager.IMPORTANCE_HIGH).apply { enableVibration(true) },
        )
        repeat(2) { // each start of the app
            notices.makeChannels()
            assertNull(manager.getNotificationChannel("pulls"))
            val pulls = manager.getNotificationChannel("pull_requests")
            assertEquals(NotificationManager.IMPORTANCE_HIGH, pulls.importance)
            assertTrue(pulls.shouldVibrate())
            assertFalse(pulls.canShowBadge())
        }
    }
}
