package com.rangelreale.highraven.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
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
import androidx.compose.material3.Icon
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
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import com.rangelreale.highraven.R
import com.rangelreale.highraven.meaning.Checks
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionLook
import com.rangelreale.highraven.meaning.SessionLook.Mark
import com.rangelreale.highraven.meaning.TaskStatus
import com.rangelreale.highraven.meaning.Texts
import com.rangelreale.highraven.meaning.WorkKind
import com.rangelreale.highraven.meaning.WorkReason
import com.rangelreale.highraven.meaning.completed
import com.rangelreale.highraven.meaning.hasCountOf
import com.rangelreale.highraven.meaning.hasFailingChecks
import com.rangelreale.highraven.meaning.hasUnfinishedTasks
import com.rangelreale.highraven.meaning.isLeftOut
import com.rangelreale.highraven.meaning.isSetAside
import com.rangelreale.highraven.meaning.shownProgress
import com.rangelreale.highraven.meaning.surelyNeedsMe
import com.rangelreale.highraven.meaning.workBadge
import java.time.Instant

/** How a badge is drawn. */
internal enum class BadgeForm {
    /** What is so. */
    Filled,

    /** What waits for me, to find at a glance: white on [urgentColor], whatever the tone. */
    Solid,

    /** Of a pull request, such as its review. */
    Outlined,

    /** A guess. */
    Broken,
}

private val BadgeShape = RoundedCornerShape(6.dp)

@Composable
internal fun Badge(
    text: String,
    tone: Tone,
    modifier: Modifier = Modifier,
    form: BadgeForm = BadgeForm.Filled,
    spoken: String = text,
    /** Before the text: a padlock. */
    isLocked: Boolean = false,
) {
    val shades = tone.shades
    val line = shades.mark
    val drawn = when (form) {
        BadgeForm.Filled -> Modifier.background(shades.fill, BadgeShape)
        BadgeForm.Solid -> Modifier.background(urgentColor, BadgeShape)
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
    // On the screen's own color the words need no more than the usual ink.
    val ink = when (form) {
        BadgeForm.Filled -> shades.ink
        BadgeForm.Solid -> Color.White
        BadgeForm.Outlined, BadgeForm.Broken -> MaterialTheme.colorScheme.onSurface
    }
    val words = @Composable { itsModifier: Modifier ->
        Text(
            text,
            color = ink,
            fontWeight = if (form == BadgeForm.Solid) FontWeight.SemiBold else null,
            style = MaterialTheme.typography.labelMedium,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
            modifier = itsModifier.then(if (spoken == text) Modifier else Modifier.semantics { contentDescription = spoken }),
        )
    }
    val inside = modifier.then(drawn).padding(horizontal = 7.dp, vertical = 2.dp)
    if (!isLocked) return words(inside)
    Row(inside, horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
        Dot(ink, shape = DotShape.Lock)
        words(Modifier)
    }
}

/** What a session's status is, as a label or a symbol, as [look] has it. One that is set aside is a square, and an approval a padlock. */
@Composable
internal fun StatusBadge(session: Session, look: SessionLook = SessionLook()) {
    val form = if (session.mayNeedInput && !session.isLeftOut) BadgeForm.Broken else BadgeForm.Filled
    when (look.status) {
        Mark.Label -> Badge(
            Texts.badge(session),
            toneOf(session),
            form = if (session.surelyNeedsMe) BadgeForm.Solid else form,
            isLocked = shapeOf(session) == DotShape.Lock,
        )
        Mark.Symbol -> SymbolAlone(Texts.badge(session), toneOf(session), shapeOf(session), form)
    }
}

/** In place of a label, so it is a little larger than a dot beside one, and TalkBack says the label. */
@Composable
private fun SymbolAlone(spoken: String, tone: Tone, shape: DotShape, form: BadgeForm) = Dot(
    tone.shades.mark,
    Modifier.size(14.dp).semantics { contentDescription = spoken },
    isOutline = form != BadgeForm.Filled,
    shape = shape,
    isBroken = form == BadgeForm.Broken,
)

/** Possibly stuck, failing checks, ready to merge, how it landed, stale and archived. */
@Composable
internal fun AttentionBadges(session: Session) {
    if (session.isStuck) Badge(stringResource(R.string.tag_stuck), if (session.isLeftOut) Tone.Neutral else Tone.Attention)
    // While the session goes on it may see to it, and the pull request says it.
    val isUnderWay = session.work?.let { !it.isLeft && it.reason == WorkReason.ChecksFailed } == true
    if (session.forge.hasFailingChecks && !isUnderWay) {
        Badge(stringResource(R.string.tag_checks_failing), Tone.Bad)
    }
    when (session.workBadge) {
        WorkKind.ReadyToMerge -> Badge(stringResource(R.string.tag_ready_to_merge), Tone.Good)
        WorkKind.Merged -> Badge(stringResource(R.string.tag_merged), Tone.Merged)
        WorkKind.TagPassed -> Badge(stringResource(R.string.tag_passed, Texts.shortRef(session.work?.tag.orEmpty())), Tone.Good)
        WorkKind.Pushed -> Badge(stringResource(R.string.tag_pushed, Texts.shortRef(session.work?.branch.orEmpty())), Tone.Merged)
        else -> Unit
    }
    if (session.isStale) Badge(stringResource(R.string.tag_stale), Tone.Neutral)
    if (session.isArchived) Badge(stringResource(R.string.tag_archived), Tone.Neutral)
}

/**
 * "2/4", of a session that stopped before its list was done. With only the count of the progress also that
 * of one at work, or "~60%".
 */
@Composable
internal fun CountBadge(session: Session, look: SessionLook, now: Instant) {
    val progress = look.progress
    if (progress == SessionLook.Progress.Hidden) return
    if (session.hasUnfinishedTasks(now)) {
        // Its line has the same count, in a gray bar or from a report that is older than the list.
        if (session.hasRoomForProgress(now) && session.lineOfProgress(look, now)?.hasCountOf(session.tasks) == true) return
        val done = session.tasks.completed
        return Badge("$done/${session.tasks.size}", Tone.Neutral, spoken = stringResource(R.string.tasks_title, done, session.tasks.size))
    }
    val shown = session.shownProgress(now)?.takeIf { progress == SessionLook.Progress.Count } ?: return
    val percent = shown.percent?.let { percentText(it, shown.isGuess) }
    val count = if (shown.total > 0) "${shown.done}/${shown.total}" else percent ?: return
    if (shown.isOfChecks) {
        val jobs = stringResource(R.string.checks_progress, shown.done, shown.total)
        return Badge(count, Tone.Neutral, spoken = listOfNotNull(jobs, leftSpoken(shown)).joinToString(", "))
    }
    val known = listOfNotNull(
        percent,
        if (shown.total > 0) stringResource(R.string.progress_count, shown.done, shown.total) else null,
        leftWithWait(shown, leftSpoken(shown)),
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
 * What a mark looks like, as on the desktop: a status is round, one that is set aside is square, and one that
 * waits for an approval is a padlock.
 */
internal enum class DotShape { Round, Square, Lock }

internal fun shapeOf(session: Session): DotShape = when {
    session.isSetAside -> DotShape.Square
    session.needsApproval -> DotShape.Lock
    else -> DotShape.Round
}

/** Says nothing by itself: what it stands for is written beside it, or said by [SymbolAlone]. */
@Composable
internal fun Dot(
    color: Color,
    modifier: Modifier = Modifier,
    isOutline: Boolean = false,
    shape: DotShape = DotShape.Round,
    /** Of an outline: that of a guess. */
    isBroken: Boolean = false,
) = if (shape == DotShape.Lock) {
    // Always filled, as no guess has it.
    Icon(painterResource(R.drawable.ic_lock), contentDescription = null, modifier.size(10.dp), tint = color)
} else {
    Box(
        modifier.size(10.dp).then(
            if (isOutline) {
                Modifier.drawBehind {
                    val width = 2.dp.toPx()
                    val dashes = if (isBroken) PathEffect.dashPathEffect(floatArrayOf(3.dp.toPx(), 2.dp.toPx())) else null
                    drawRoundRect(
                        color,
                        Offset(width / 2, width / 2),
                        Size(size.width - width, size.height - width),
                        CornerRadius(if (shape == DotShape.Square) 2.dp.toPx() else size.minDimension / 2),
                        Stroke(width, pathEffect = dashes),
                    )
                }
            } else {
                Modifier.background(color, if (shape == DotShape.Square) RoundedCornerShape(2.dp) else CircleShape)
            },
        ),
    )
}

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
private fun RowScope.Part(color: Color, weight: Float, content: @Composable BoxScope.() -> Unit = {}) =
    Box(Modifier.weight(weight).fillMaxHeight().background(color), content = content)

/**
 * A piece for each step of a session: [done] for done, pale blue for the one that goes on, red for failed,
 * and gray for to do, or for all of what may not be so any more. With [shares], of the jobs of checks, one that goes
 * on is orange, as in [ChecksBar], and filled so many percent.
 */
@Composable
internal fun StepsBar(
    steps: List<TaskStatus>,
    isOld: Boolean,
    done: Tone,
    height: Dp,
    modifier: Modifier = Modifier,
    shares: List<Int> = emptyList(),
) {
    val completed = (if (isOld) Tone.Neutral else done).shades.mark
    val busy = (if (isOld) Tone.Neutral else if (shares.isEmpty()) Tone.Busy else Tone.Attention).shades.mark
    val failed = (if (isOld) Tone.Neutral else Tone.Bad).shades.mark
    val track = MaterialTheme.colorScheme.surfaceVariant
    Row(modifier.height(height).clip(CircleShape), horizontalArrangement = Arrangement.spacedBy(1.5.dp)) {
        steps.forEachIndexed { index, step ->
            val color = when (step) {
                TaskStatus.Completed -> completed
                TaskStatus.InProgress -> busy.copy(alpha = 0.45f)
                TaskStatus.Failed -> failed
                TaskStatus.Pending -> track
            }
            val share = if (step == TaskStatus.InProgress) shares.getOrElse(index) { 0 } else 0
            Part(color, 1f) {
                if (share > 0) Box(Modifier.fillMaxWidth(share / 100f).fillMaxHeight().background(busy))
            }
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
        toneOfPassed(checks).shades.mark to checks.passed.toLong(),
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
