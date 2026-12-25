package com.rangelreale.highraven.notices

import android.app.Activity
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import android.graphics.drawable.Icon
import android.os.Bundle
import android.Manifest
import com.rangelreale.highraven.MainActivity
import com.rangelreale.highraven.R
import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.isAboutPulls
import com.rangelreale.highraven.meaning.Notice
import com.rangelreale.highraven.meaning.Texts
import java.time.Instant
import java.time.ZoneId

/** Whether this app may show notifications. */
enum class NoticePermission { Allowed, CanAsk, Refused }

fun noticePermission(isAllowed: Boolean, wasRefused: Boolean, mayExplain: Boolean): NoticePermission = when {
    isAllowed -> NoticePermission.Allowed
    // Before the first question the system says "do not explain" as well as after the last one.
    wasRefused && !mayExplain -> NoticePermission.Refused
    else -> NoticePermission.CanAsk
}

/** What a notification that shows is about. */
data class ShownNotice(
    /** The text of its fingerprint. */
    val collector: String,
    val session: String,
    val kind: String,
    /** The notice's ID. 0 for one that an older version of this app has shown. */
    val id: Long,
)

/** The notifications as Android has them. From any thread. */
class SystemNotices(private val context: Context) {
    private val manager = context.getSystemService(NotificationManager::class.java)

    /** Also after a change of the language, which gives them their new names. */
    fun makeChannels() {
        fun channel(id: String, name: Int, about: Int, importance: Int) =
            NotificationChannel(id, context.getString(name), importance).apply { description = context.getString(about) }

        // Not in the number on the app's icon, which only a new channel can say. It takes over what the
        // user set for the old one. A channel that is there keeps its own, but for a lower importance.
        fun pulls(): NotificationChannel {
            val before = manager.getNotificationChannel(PULLS) ?: manager.getNotificationChannel(OLD_PULLS)
            val importance = before?.importance ?: NotificationManager.IMPORTANCE_DEFAULT
            return channel(PULLS, R.string.channel_pulls, R.string.channel_pulls_about, importance).apply {
                setShowBadge(false)
                if (before == null) return@apply
                setSound(before.sound, before.audioAttributes)
                vibrationPattern = before.vibrationPattern // before the switch, which it turns on
                enableVibration(before.shouldVibrate())
                enableLights(before.shouldShowLights())
                lockscreenVisibility = before.lockscreenVisibility
            }
        }
        manager.createNotificationChannels(
            listOf(
                channel(WAITS, R.string.channel_waits, R.string.channel_waits_about, NotificationManager.IMPORTANCE_HIGH),
                pulls(),
                channel(LOST, R.string.channel_lost, R.string.channel_lost_about, NotificationManager.IMPORTANCE_LOW)
                    .apply { setShowBadge(false) },
                channel(SERVICE, R.string.channel_service, R.string.channel_service_about, NotificationManager.IMPORTANCE_LOW)
                    .apply { setShowBadge(false) },
            ),
        )
        manager.deleteNotificationChannel(OLD_PULLS)
        manager.deleteNotificationChannel(OLD_COUNT)
    }

    fun mayShow(): Boolean = manager.areNotificationsEnabled()

    fun permission(activity: Activity, wasRefused: Boolean): NoticePermission =
        noticePermission(mayShow(), wasRefused, activity.shouldShowRequestPermissionRationale(PERMISSION))

    /** In the place of the one that the session had. */
    fun show(collector: Fingerprint, notice: Notice) {
        val channel = if (isAboutPulls(notice.kind)) PULLS else WAITS
        val body = NoticeText.body(notice)
        val open = if (notice.sessionId.isEmpty()) toApp() else MainActivity.openSession(context, collector, notice.sessionId)
        val notification = basic(channel)
            .setContentTitle(NoticeText.title(notice))
            .setContentText(body)
            .setStyle(Notification.BigTextStyle().bigText(body))
            // When it was, which is not now when the device could not hear of it before.
            .setWhen((notice.time ?: Instant.now()).toEpochMilli())
            .setShowWhen(true)
            .setAutoCancel(true)
            .setContentIntent(activity(open))
            .setDeleteIntent(NoticeCleared.of(context, collector, notice))
            // What a lock screen shows that hides what is sensitive: neither the title nor the question.
            .setVisibility(Notification.VISIBILITY_PRIVATE)
            .setPublicVersion(
                basic(channel)
                    .setContentTitle(NoticeText.heading(notice.kind).ifEmpty { context.getString(R.string.notice_hidden) })
                    .setWhen((notice.time ?: Instant.now()).toEpochMilli())
                    .setShowWhen(true)
                    .build(),
            )
            .addExtras(
                Bundle().apply {
                    putString(COLLECTOR, collector.text)
                    putString(SESSION, notice.sessionId)
                    putString(KIND, notice.kind)
                    putLong(ID, notice.id)
                },
            )
            .build()
        manager.notify("${collector.text}/${notice.sessionId}", NOTICE, notification)
    }

    /** Takes back those that show, and of which this says that they are over. */
    fun withdraw(isOver: (ShownNotice) -> Boolean) {
        manager.activeNotifications.filter { it.id == NOTICE }.forEach {
            val about = it.notification.extras
            val shown = ShownNotice(
                about.getString(COLLECTOR).orEmpty(), about.getString(SESSION).orEmpty(), about.getString(KIND).orEmpty(), about.getLong(ID),
            )
            if (isOver(shown)) {
                manager.cancel(it.tag, NOTICE)
            }
        }
    }

    /** Takes back those that the user acted on elsewhere. */
    fun withdrawHandled(collector: Fingerprint, ids: Set<Long>) = withdraw { it.collector == collector.text && it.id in ids }

    /**
     * What Android wants to show for as long as the service runs. It says nothing of the sessions, which
     * have notifications of their own, so that nobody misses anything who hides it.
     */
    fun lasting(state: WatchState): Notification = basic(SERVICE)
        .setContentTitle(textOf(state))
        .setContentIntent(activity(toApp()))
        .setDeleteIntent(wiped())
        .setCategory(Notification.CATEGORY_SERVICE)
        .setVisibility(Notification.VISIBILITY_SECRET)
        .setOngoing(true)
        .setOnlyAlertOnce(true)
        .setShowWhen(false)
        .addAction(toSettings())
        .build()

    fun changeLasting(state: WatchState) = manager.notify(LASTING, lasting(state))

    /** Says why the service does not run though it should. A tap opens the app, which starts it again. */
    fun tellStopped(why: String) = manager.notify(
        STOPPED,
        basic(LOST)
            .setContentTitle(context.getString(R.string.service_stopped_title))
            .setContentText(why)
            .setStyle(Notification.BigTextStyle().bigText(why))
            .setContentIntent(activity(toApp()))
            .setAutoCancel(true)
            .build(),
    )

    fun takeBackStopped() = manager.cancel(STOPPED)

    /** Says that nobody has answered for as long as the user chose. */
    fun tellSilence(silence: NoticeWatch.Silence) {
        val since = Texts.moment(silence.since, Instant.now(), ZoneId.systemDefault())
        val text = context.getString(R.string.silence_text, since)
        manager.notify(
            SILENCE,
            basic(LOST)
                .setContentTitle(context.getString(R.string.silence_title, silence.name))
                .setContentText(text)
                .setStyle(Notification.BigTextStyle().bigText(text))
                .setContentIntent(activity(toApp()))
                .setAutoCancel(true)
                .addAction(toSettings())
                .build(),
        )
    }

    fun takeBackSilence() = manager.cancel(SILENCE)

    fun textOf(state: WatchState): String = when (state) {
        WatchState.Starting, WatchState.NoCollector -> context.getString(R.string.service_starting)
        is WatchState.Connecting -> context.getString(R.string.service_connecting, state.name)
        is WatchState.Connected -> context.getString(R.string.service_connected, state.name)
        is WatchState.Away ->
            context.getString(R.string.service_away, state.name, Texts.moment(state.since, Instant.now(), ZoneId.systemDefault()))
        is WatchState.NoPermission -> context.getString(R.string.service_no_permission, state.name)
        is WatchState.NeedsPairing -> context.getString(R.string.service_needs_pairing, state.name)
    }

    private fun basic(channel: String) = Notification.Builder(context, channel).setSmallIcon(R.drawable.ic_notice)

    private fun activity(intent: Intent): PendingIntent =
        PendingIntent.getActivity(context, 0, intent, PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT)

    /** Tells the service, while it runs, that the user wiped its lasting notification away. */
    private fun wiped(): PendingIntent =
        PendingIntent.getBroadcast(context, 0, Intent(WIPED).setPackage(context.packageName), PendingIntent.FLAG_IMMUTABLE)

    /** To where one chooses what shows. A button that turned all of it off was pressed by mistake. */
    private fun toSettings(): Notification.Action = Notification.Action.Builder(
        null as Icon?, context.getString(R.string.service_settings), activity(MainActivity.openNotices(context)),
    ).build()

    /** As the launcher opens it, so that it comes back as it was. */
    private fun toApp(): Intent = Intent(context, MainActivity::class.java)
        .setAction(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER)

    companion object {
        const val PERMISSION = Manifest.permission.POST_NOTIFICATIONS

        const val WIPED = "com.rangelreale.highraven.LASTING_WIPED"

        /** The ID of the lasting notification. */
        const val LASTING = 1
        private const val STOPPED = 2
        private const val NOTICE = 3
        private const val SILENCE = 4

        // Never to be renamed: the system keeps what the user set for each.
        private const val WAITS = "waits"
        private const val PULLS = "pull_requests"
        private const val LOST = "lost"

        /** Of the lasting notification alone, so that who turns it off misses nothing else. */
        const val SERVICE = "service"

        /** Up to 1.3.1. */
        private const val OLD_PULLS = "pulls"

        /** Up to 1.4.0. */
        private const val OLD_COUNT = "count"

        private const val COLLECTOR = "highraven.collector"
        private const val SESSION = "highraven.session"
        private const val KIND = "highraven.kind"
        private const val ID = "highraven.id"
    }
}
