package com.rangelreale.highraven.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.PathEffect
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.rangelreale.highraven.R
import com.rangelreale.highraven.meaning.Checks
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionLook
import com.rangelreale.highraven.meaning.SessionLook.Mark
import com.rangelreale.highraven.meaning.SessionState
import com.rangelreale.highraven.meaning.SessionStatus
import com.rangelreale.highraven.meaning.StatusKind
import com.rangelreale.highraven.meaning.StatusReason
import com.rangelreale.highraven.meaning.TaskStatus
import com.rangelreale.highraven.meaning.Texts
import com.rangelreale.highraven.meaning.completed
import com.rangelreale.highraven.meaning.hasFailingChecks
import com.rangelreale.highraven.meaning.hasUnfinishedTasks
import com.rangelreale.highraven.meaning.isLeftOut
import com.rangelreale.highraven.meaning.shownProgress
import java.time.Instant

/** How a badge is drawn. */
internal enum class BadgeForm {
    /** What is so. */
    Filled,

    /** What waits beside the status. */
    Outlined,

    /** A guess. */
    Broken,
}

private val BadgeShape = RoundedCornerShape(6.dp)

@Composable
internal fun Badge(text: String, tone: Tone, modifier: Modifier = Modifier, form: BadgeForm = BadgeForm.Filled, spoken: String = text) {
    val shades = tone.shades
    val line = shades.mark
    val drawn = when (form) {
        BadgeForm.Filled -> Modifier.background(shades.fill, BadgeShape)
        BadgeForm.Outlined, BadgeForm.Broken -> Modifier.drawBehind {
            val width = 1.dp.toPx()
            val dashes = if (form == BadgeForm.Broken) PathEffect.dashPathEffect(floatArrayOf(4.dp.toPx(), 3.dp.toPx())) else null
            drawRoundRect(
                line,
                Offset(width / 2, width / 2),
                Size(size.width - width, size.height - width),
                CornerRadius(6.dp.toPx()),
                Stroke(width, pathEffect = dashes),
            )
        }
    }
    Text(
        text,
        // On the screen's own color the words need no more than the usual ink.
        color = if (form == BadgeForm.Filled) shades.ink else MaterialTheme.colorScheme.onSurface,
        style = MaterialTheme.typography.labelMedium,
        maxLines = 1,
        overflow = TextOverflow.Ellipsis,
        modifier = modifier
            .then(drawn)
            .padding(horizontal = 7.dp, vertical = 2.dp)
            .then(if (spoken == text) Modifier else Modifier.semantics { contentDescription = spoken }),
    )
}

/** Whether its badge says more than the state, which is a circle where the status is a square. */
internal val Session.isStatusItsOwn: Boolean get() = Texts.badge(this) != Texts.state(this)

/**
 * What a session's status is, as a label or a symbol, as [look] has them. Where the status is hidden, it is
 * the state. A status that says the same as the state is a label where either of them is one, and shows in
 * the place of a state that is hidden.
 */
@Composable
internal fun StatusBadge(session: Session, look: SessionLook = SessionLook()) {
    val form = if (session.mayNeedInput && !session.isLeftOut) BadgeForm.Broken else BadgeForm.Filled

    @Composable
    fun Shown(mark: Mark, word: String, tone: Tone, isSquare: Boolean = false) = when (mark) {
        Mark.Label -> Badge(word, tone, form = form)
        Mark.Symbol -> SymbolAlone(word, tone, isSquare, form)
        Mark.Hidden -> Unit
    }
    val isInWords = look.status == Mark.Label
    when {
        !session.isStatusItsOwn ->
            Shown(if (look.state == Mark.Hidden || isInWords) look.status else look.state, Texts.badge(session), toneOf(session))
        look.status != Mark.Hidden -> Shown(look.status, Texts.badge(session), toneOf(session), isSquare = true)
        else -> Shown(look.state, Texts.state(session), toneOfState(session))
    }
}

/** What it asked does not stand out once it does not count. */
private fun toneOfState(session: Session): Tone {
    val isBusy = session.state == SessionState.Working || session.state == SessionState.Background
    return if (session.isLeftOut && !isBusy) Tone.Neutral else toneOf(session.state)
}

/** What waits beside the status. */
@Composable
internal fun AfterWorkBadge(status: SessionStatus, look: SessionLook = SessionLook()) {
    val word = Texts.status(status)
    val spoken = stringResource(R.string.after_work_spoken, word)
    when (look.status) {
        Mark.Label -> Badge(word, toneOf(status), form = BadgeForm.Outlined, spoken = spoken)
        Mark.Symbol -> SymbolAlone(spoken, toneOf(status), isSquare = true, BadgeForm.Outlined)
        Mark.Hidden -> Unit
    }
}

/** In place of a label, so it is a little larger than a dot beside one, and TalkBack says the label. */
@Composable
private fun SymbolAlone(spoken: String, tone: Tone, isSquare: Boolean, form: BadgeForm) = Dot(
    tone.shades.mark,
    Modifier.size(14.dp).semantics { contentDescription = spoken },
    isOutline = form != BadgeForm.Filled,
    isSquare = isSquare,
    isBroken = form == BadgeForm.Broken,
)

/** Possibly stuck, failing checks, stale and archived. */
@Composable
internal fun AttentionBadges(session: Session) {
    if (session.isStuck) Badge(stringResource(R.string.tag_stuck), if (session.isLeftOut) Tone.Neutral else Tone.Attention)
    // The second status says it already, while the session is at work.
    if (session.forge.hasFailingChecks && session.statusAfterWork?.reason != StatusReason.ChecksFailed) {
        Badge(stringResource(R.string.tag_checks_failing), Tone.Bad)
    }
    if (session.isStale) Badge(stringResource(R.string.tag_stale), Tone.Neutral)
    if (session.isArchived) Badge(stringResource(R.string.tag_archived), Tone.Neutral)
}

/**
 * "2/4", of a session that stopped before its list was done. With only the count of the progress also that
 * of one at work, or "~60%".
 */
@Composable
internal fun CountBadge(session: Session, progress: SessionLook.Progress, now: Instant) {
    if (progress == SessionLook.Progress.Hidden) return
    if (session.hasUnfinishedTasks(now)) {
        val done = session.tasks.completed
        return Badge("$done/${session.tasks.size}", Tone.Neutral, spoken = stringResource(R.string.tasks_title, done, session.tasks.size))
    }
    val shown = session.shownProgress(now)?.takeIf { progress == SessionLook.Progress.Count } ?: return
    val percent = shown.percent?.let { percentText(it, shown.isGuess) }
    val count = if (shown.total > 0) "${shown.done}/${shown.total}" else percent ?: return
    val known = listOfNotNull(
        percent,
        if (shown.total > 0) stringResource(R.string.progress_count, shown.done, shown.total) else null,
        leftText(shown.secondsLeft),
    )
    Badge(count, Tone.Neutral, spoken = stringResource(R.string.progress_title, known.joinToString(", ")))
}

/** Badges beside each other, on as many lines as they need. */
@OptIn(ExperimentalLayoutApi::class)
@Composable
internal fun BadgeLine(modifier: Modifier = Modifier, content: @Composable () -> Unit) = FlowRow(
    modifier,
    horizontalArrangement = Arrangement.spacedBy(6.dp),
    verticalArrangement = Arrangement.spacedBy(4.dp),
    itemVerticalAlignment = Alignment.CenterVertically,
) { content() }

/**
 * Says nothing by itself: what it stands for is written beside it, or said by [SymbolAlone]. As on
 * the desktop, a status is square, and a state is round.
 */
@Composable
internal fun Dot(
    color: Color,
    modifier: Modifier = Modifier,
    isOutline: Boolean = false,
    isSquare: Boolean = false,
    /** Of an outline: that of a guess. */
    isBroken: Boolean = false,
) = Box(
    modifier.size(10.dp).then(
        if (isOutline) {
            Modifier.drawBehind {
                val width = 2.dp.toPx()
                val dashes = if (isBroken) PathEffect.dashPathEffect(floatArrayOf(3.dp.toPx(), 2.dp.toPx())) else null
                drawRoundRect(
                    color,
                    Offset(width / 2, width / 2),
                    Size(size.width - width, size.height - width),
                    CornerRadius(if (isSquare) 2.dp.toPx() else size.minDimension / 2),
                    Stroke(width, pathEffect = dashes),
                )
            }
        } else {
            Modifier.background(color, if (isSquare) RoundedCornerShape(2.dp) else CircleShape)
        },
    ),
)

/** Parts of a whole, in a thin bar. None when there is nothing to show. */
@Composable
internal fun PartsBar(parts: List<Pair<Color, Long>>, modifier: Modifier = Modifier) {
    val shown = parts.filter { it.second > 0 }
    if (shown.isEmpty()) return
    Row(modifier.height(6.dp).clip(CircleShape), horizontalArrangement = Arrangement.spacedBy(1.dp)) {
        shown.forEach { (color, count) -> Part(color, count.toFloat()) }
    }
}

@Composable
private fun RowScope.Part(color: Color, weight: Float) = Box(Modifier.weight(weight).fillMaxHeight().background(color))

/**
 * A piece for each step of a session: blue for done, paler for the one that goes on, red for failed,
 * and gray for to do, or for all of what may not be so any more.
 */
@Composable
internal fun StepsBar(steps: List<TaskStatus>, isOld: Boolean, modifier: Modifier = Modifier) {
    val busy = (if (isOld) Tone.Neutral else Tone.Busy).shades.mark
    val failed = (if (isOld) Tone.Neutral else Tone.Bad).shades.mark
    val track = MaterialTheme.colorScheme.surfaceVariant
    Row(modifier.height(6.dp).clip(CircleShape), horizontalArrangement = Arrangement.spacedBy(1.5.dp)) {
        steps.forEach {
            val color = when (it) {
                TaskStatus.Completed -> busy
                TaskStatus.InProgress -> busy.copy(alpha = 0.45f)
                TaskStatus.Failed -> failed
                TaskStatus.Pending -> track
            }
            Part(color, 1f)
        }
    }
}

/** How full something is, from 0 to 1, clockwise from the top. */
@Composable
internal fun Pie(share: Float, tone: Tone, modifier: Modifier = Modifier) {
    val color = tone.shades.mark
    val track = MaterialTheme.colorScheme.surfaceVariant
    Box(
        modifier.size(12.dp).drawBehind {
            drawCircle(track)
            drawArc(color, startAngle = -90f, sweepAngle = 360f * share.coerceIn(0f, 1f), useCenter = true)
        },
    )
}

/** The checks by how they are. Skipped ones have no part. */
@Composable
internal fun ChecksBar(checks: Checks, modifier: Modifier = Modifier) = PartsBar(
    listOf(
        Tone.Good.shades.mark to checks.passed.toLong(),
        Tone.Bad.shades.mark to checks.failed.toLong(),
        Tone.Attention.shades.mark to checks.running.toLong(),
        Tone.Neutral.shades.mark to checks.queued.toLong(),
    ),
    modifier,
)

/** How full it is, from 0 to 1. */
@Composable
internal fun Meter(share: Float, tone: Tone, modifier: Modifier = Modifier) = Box(
    modifier.fillMaxWidth().height(6.dp).background(MaterialTheme.colorScheme.surfaceVariant, CircleShape),
) {
    Box(Modifier.fillMaxWidth(share.coerceIn(0f, 1f)).fillMaxHeight().background(tone.shades.mark, CircleShape))
}
