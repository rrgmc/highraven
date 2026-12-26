package com.rangelreale.highraven.ui

import android.content.ActivityNotFoundException
import android.content.Context
import android.content.Intent
import androidx.compose.runtime.Composable
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.res.stringResource
import androidx.core.net.toUri
import com.rangelreale.highraven.R
import com.rangelreale.highraven.meaning.CategorySource
import com.rangelreale.highraven.meaning.LinkKind
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionState
import com.rangelreale.highraven.meaning.SessionStatus
import com.rangelreale.highraven.meaning.StatusKind
import com.rangelreale.highraven.meaning.StatusReason
import com.rangelreale.highraven.meaning.Texts
import com.rangelreale.highraven.meaning.accountToOpenWith
import com.rangelreale.highraven.meaning.mayOpen
import com.rangelreale.highraven.system.AgentNotices
import java.time.Duration
import java.time.Instant
import java.time.ZoneId

// The sentences about a session that more than one screen has. The short texts are in Texts.

@Composable
internal fun titleOf(session: Session): String = session.title.ifEmpty { stringResource(R.string.no_title) }

internal fun momentText(time: Instant?, now: Instant): String = Texts.moment(time, now, ZoneId.systemDefault())

/** "since 11:52 · 8 min". Empty when it is not known. */
@Composable
internal fun sinceText(since: Instant?, now: Instant): String {
    if (since == null) return ""
    val long = if (isJustNow(since, now)) stringResource(R.string.since_just_now) else Texts.age(since, now)
    return stringResource(R.string.since, momentText(since, now), long)
}

internal fun isJustNow(then: Instant, now: Instant): Boolean = Duration.between(then, now).seconds < 60

/** "Client work (the project's default)" */
@Composable
internal fun categoryText(session: Session): String {
    val category = session.category
    return when {
        category.id == 0L -> Texts.UNCATEGORIZED
        category.source == CategorySource.Project -> stringResource(R.string.about_category_default, category.name)
        else -> category.name
    }
}

/** Why its last turn failed: "5-hour limit, resets at 07:00". Empty when it did not, or when that is not known. */
internal fun failureText(session: Session, now: Instant): String = Texts.failure(session, now, ZoneId.systemDefault())

/** What it asks of me, or why it stopped. Null when it asks nothing. */
@Composable
internal fun askText(session: Session, now: Instant): String? {
    val needs = session.needs
    return when {
        session.state == SessionState.Error -> failureText(session, now).ifEmpty { stringResource(R.string.turn_failed) }
        session.state != SessionState.NeedsInput && !session.asksMeanwhile -> null
        needs == null -> stringResource(R.string.wants_something)
        needs.message.isNotEmpty() && needs.questions > 1 ->
            stringResource(R.string.question_of_several, needs.message, needs.questions)
        needs.message.isNotEmpty() -> needs.message
        needs.isPlan -> stringResource(R.string.plan_to_approve)
        needs.tool.isEmpty() -> stringResource(R.string.wants_something)
        else -> stringResource(if (session.mayNeedInput) R.string.may_want_tool else R.string.wants_tool, needs.tool)
    }
}

/** The names of the answers that its question offers. */
internal fun answersOf(session: Session): List<String> =
    session.needs?.options.orEmpty().takeIf { session.state == SessionState.NeedsInput || session.asksMeanwhile }.orEmpty()

/** What is left to do about a pull request or a branch. Null for a status without a trouble. */
@Composable
internal fun troubleText(status: SessionStatus): String? {
    val text = when (status.kind) {
        StatusKind.PullBlocked -> when (status.reason) {
            StatusReason.ChecksFailed -> R.string.trouble_checks
            StatusReason.Conflict -> R.string.trouble_conflict
            StatusReason.ChangesRequested -> R.string.trouble_changes
            else -> R.string.trouble_blocked
        }
        StatusKind.ReadyToMerge -> R.string.trouble_ready
        StatusKind.YourTurn -> if (status.reason == StatusReason.Draft) R.string.trouble_draft else R.string.trouble_open
        StatusKind.NotLanded ->
            if (status.reason == StatusReason.NotPushed) R.string.trouble_not_pushed else R.string.trouble_no_pull
        else -> return null
    }
    return stringResource(text, if (status.kind == StatusKind.NotLanded) status.branch else "#" + pullNumber(status))
}

internal fun pullNumber(status: SessionStatus): String = status.pull.substringAfterLast('/')

/** "Open in Claude", with the account where there are several. */
@Composable
internal fun openText(session: Session, others: Collection<Session>): String {
    val app = Texts.app(session.agent)
    val account = session.accountToOpenWith(others)
    return if (account.isEmpty()) stringResource(R.string.open_app, app) else stringResource(R.string.open_app_account, app, account)
}

/** Opens a link of another computer, once it was looked at. */
internal class LinkOpener(
    private val context: Context,
    private val notices: AgentNotices,
    /** The user went to the session where it can be answered, which is a look at it too. */
    private val onOpened: (Session) -> Unit = {},
    private val onFailed: (link: String) -> Unit,
) {
    /** In its agent's own app: through that app's notification where there is one, else by its page. */
    fun openSession(session: Session) {
        onOpened(session)
        if (!notices.open(session)) open(LinkKind.Web, session.open.web)
    }

    fun open(kind: LinkKind, link: String) {
        if (!mayOpen(kind, link)) return
        try {
            context.startActivity(Intent(Intent.ACTION_VIEW, link.toUri()).addCategory(Intent.CATEGORY_BROWSABLE))
        } catch (_: ActivityNotFoundException) {
            onFailed(link)
        } catch (_: SecurityException) { // an app that takes the address, but not from others
            onFailed(link)
        }
    }
}

internal val LocalLinks = staticCompositionLocalOf<LinkOpener?> { null }
