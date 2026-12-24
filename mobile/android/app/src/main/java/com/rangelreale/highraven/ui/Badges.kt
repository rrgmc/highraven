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
import com.rangelreale.highraven.meaning.SessionStatus
import com.rangelreale.highraven.meaning.StatusReason
import com.rangelreale.highraven.meaning.SymbolLook
import com.rangelreale.highraven.meaning.TaskStatus
import com.rangelreale.highraven.meaning.Texts
import com.rangelreale.highraven.meaning.completed
import com.rangelreale.highraven.meaning.hasFailingChecks
import com.rangelreale.highraven.meaning.isSetAside
import com.rangelreale.highraven.meaning.orOldest
import com.rangelreale.highraven.meaning.shownProgress
import com.rangelreale.highraven.meaning.SessionState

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
        // On the screen's own colour the words need no more than the usual ink.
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

/** What a session's status is, and what waits beside it: as labels, or as symbols where [look] has them. */
@Composable
internal fun StatusBadge(session: Session, look: SymbolLook = SymbolLook()) {
    val form = if (session.mayNeedInput && !session.isSetAside) BadgeForm.Broken else BadgeForm.Filled
    val isSquare = session.isStatusItsOwn
    if (if (isSquare) look.status else look.state) {
        SymbolAlone(Texts.badge(session), toneOf(session), isSquare, form)
    } else {
        Badge(Texts.badge(session), toneOf(session), form = form)
    }
}

@Composable
internal fun AfterWorkBadge(status: SessionStatus, look: SymbolLook = SymbolLook()) {
    val word = Texts.status(status)
    val spoken = stringResource(R.string.after_work_spoken, word)
    if (look.status) {
        SymbolAlone(spoken, toneOf(status), isSquare = true, BadgeForm.Outlined)
    } else {
        Badge(word, toneOf(status), form = BadgeForm.Outlined, spoken = spoken)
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
    if (session.isStuck) Badge(stringResource(R.string.tag_stuck), if (session.isSetAside) Tone.Neutral else Tone.Attention)
    // The second status says it already, while the session is at work.
    if (session.forge.hasFailingChecks && session.statusAfterWork?.reason != StatusReason.ChecksFailed) {
        Badge(stringResource(R.string.tag_checks_failing), Tone.Bad)
    }
    if (session.isStale) Badge(stringResource(R.string.tag_stale), Tone.Neutral)
    if (session.isArchived) Badge(stringResource(R.string.tag_archived), Tone.Neutral)
}

/** "2/4", of a session that stopped before its list was done. */
@Composable
internal fun UnfinishedBadge(session: Session) {
    val isOver = session.tasks.all { it.status == TaskStatus.Completed }
    if (session.state == SessionState.Working || session.state == SessionState.Ended || isOver) return
    // What it reported since says more, on a line of its own.
    if (session.progressAt.orOldest() >= session.tasksAt.orOldest() && session.shownProgress != null) return
    val done = session.tasks.completed
    Badge("$done/${session.tasks.size}", Tone.Neutral, spoken = stringResource(R.string.tasks_title, done, session.tasks.size))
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
    colour: Color,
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
                    colour,
                    Offset(width / 2, width / 2),
                    Size(size.width - width, size.height - width),
                    CornerRadius(if (isSquare) 2.dp.toPx() else size.minDimension / 2),
                    Stroke(width, pathEffect = dashes),
                )
            }
        } else {
            Modifier.background(colour, if (isSquare) RoundedCornerShape(2.dp) else CircleShape)
        },
    ),
)

/** Parts of a whole, in a thin bar. None when there is nothing to show. */
@Composable
internal fun PartsBar(parts: List<Pair<Color, Long>>, modifier: Modifier = Modifier) {
    val shown = parts.filter { it.second > 0 }
    if (shown.isEmpty()) return
    Row(modifier.height(6.dp).clip(CircleShape), horizontalArrangement = Arrangement.spacedBy(1.dp)) {
        shown.forEach { (colour, count) -> Part(colour, count.toFloat()) }
    }
}

@Composable
private fun RowScope.Part(colour: Color, weight: Float) = Box(Modifier.weight(weight).fillMaxHeight().background(colour))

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
