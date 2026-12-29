package com.rangelreale.highraven.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyListScope
import androidx.compose.foundation.lazy.items
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.ReadOnlyComposable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.text.drawText
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.max
import androidx.compose.ui.unit.sp
import com.rangelreale.highraven.R
import com.rangelreale.highraven.meaning.Activity
import com.rangelreale.highraven.meaning.ActivityKind
import com.rangelreale.highraven.meaning.LinkKind
import com.rangelreale.highraven.meaning.Spell
import com.rangelreale.highraven.meaning.Spent
import com.rangelreale.highraven.meaning.Texts
import com.rangelreale.highraven.meaning.Timeline
import com.rangelreale.highraven.meaning.TimelineLine
import com.rangelreale.highraven.meaning.changesState
import com.rangelreale.highraven.meaning.mayOpen
import com.rangelreale.highraven.meaning.moreInTimeline
import com.rangelreale.highraven.meaning.stripOf
import java.time.Instant
import java.time.ZoneId

/** The timeline of a session: each day with how it was spent, and its turns, which open into their entries. */
internal fun LazyListScope.timelineRows(rows: List<Timeline.Row>, now: Instant, zone: ZoneId, onFold: (key: String) -> Unit) =
    items(rows, { it.key }, { it::class }) { row ->
        when (row) {
            is Timeline.Row.Day -> Day(row, now, zone)
            is Timeline.Row.Turn -> Turn(row, now, zone) { onFold(row.key) }
            is Timeline.Row.Entry -> Entry(row.entry, row.lasted, zone)
            is Timeline.Row.Idle -> SmallText(Texts.idleFor(row.seconds), Modifier.padding(start = 40.dp, end = 16.dp, top = 4.dp, bottom = 4.dp))
            Timeline.Row.Look -> LookedHere()
            is Timeline.Row.Moment -> Moment(row.entry, zone)
        }
    }

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun Day(row: Timeline.Row.Day, now: Instant, zone: ZoneId) = Column(
    Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 8.dp).semantics(mergeDescendants = true) { heading() },
    Arrangement.spacedBy(4.dp),
) {
    val today = now.atZone(zone).toLocalDate()
    // Below each other with a large text.
    FlowRow(Modifier.fillMaxWidth(), Arrangement.SpaceBetween) {
        Text(Texts.day(row.day, today), Modifier.padding(end = 8.dp).alignByBaseline(), style = MaterialTheme.typography.titleSmall)
        // The rest of the day is not loaded yet.
        if (!row.isPartial) SmallText(Texts.turnsOfDay(row.turns, row.waits), Modifier.alignByBaseline())
    }
    val spells = row.spellsUntil(now, zone)
    if (spells.isEmpty()) return@Column
    Strip(spells, Modifier.fillMaxWidth())
    Row {
        SmallText(Texts.clock(spells.first().from, zone), Modifier.weight(1f))
        SmallText(if (row.goesOn && row.day == today) stringResource(R.string.timeline_now) else Texts.clock(spells.last().to, zone))
    }
    if (row.isFirst) {
        BadgeLine {
            Legend(Spent.Working, R.string.time_working)
            Legend(Spent.Waiting, R.string.time_waiting)
            Legend(Spent.Idle, R.string.time_idle)
        }
    }
}

@Composable
private fun Legend(spent: Spent, name: Int) = Row(
    Modifier.padding(end = 8.dp),
    Arrangement.spacedBy(6.dp),
    Alignment.CenterVertically,
) {
    Dot(colorOf(spent), shape = DotShape.Square)
    SmallText(stringResource(name))
}

@Composable @ReadOnlyComposable
private fun colorOf(spent: Spent): Color = when (spent) {
    Spent.Working -> Tone.Busy.shades.mark
    Spent.Waiting -> Tone.Attention.shades.mark
    Spent.Idle, Spent.Away -> Tone.Neutral.shades.mark.copy(alpha = 0.4f)
}

/** The time that was spent, from left to right. It says nothing by itself: the rows below it do. */
@Composable
private fun Strip(spells: List<Spell>, modifier: Modifier = Modifier) {
    val colors = Spent.entries.associateWith { colorOf(it) }
    val measurer = rememberTextMeasurer()
    val style = MaterialTheme.typography.bodySmall.copy(color = MaterialTheme.colorScheme.onSurfaceVariant)
    val textHeight = with(LocalDensity.current) { 16.sp.toDp() }
    Canvas(modifier.height(max(BAR, textHeight))) {
        fun text(seconds: Long) = measurer.measure(Texts.duration(seconds), style, maxLines = 1)
        val parts = stripOf(spells, size.width.toDp().value) { seconds -> text(seconds).size.width.toDp().value + 2 * AROUND_REST }
        val bar = BAR.toPx()
        for (part in parts) {
            val left = part.left.dp.toPx()
            val width = part.right.dp.toPx() - left
            val rest = part.rest
            if (rest != null) {
                val drawn = text(rest)
                drawText(drawn, topLeft = Offset(left + (width - drawn.size.width) / 2, (size.height - drawn.size.height) / 2))
            } else {
                val corner = CornerRadius(minOf(2.dp.toPx(), width / 2))
                drawRoundRect(colors.getValue(part.spent), Offset(left, (size.height - bar) / 2), Size(width, bar), corner)
            }
        }
    }
}

private val BAR = 14.dp

/** On both sides of a long rest's duration, in dp. */
private const val AROUND_REST = 6f

@Composable
private fun Turn(row: Timeline.Row.Turn, now: Instant, zone: ZoneId, onFold: () -> Unit) {
    val turn = row.turn
    val folds = if (turn.canOpen) {
        val state = stringResource(if (row.isOpen) R.string.unfolded else R.string.folded)
        val label = stringResource(if (row.isOpen) R.string.timeline_close else R.string.timeline_open)
        Modifier.clickable(onClickLabel = label, role = Role.Button, onClick = onFold).semantics { stateDescription = state }
    } else {
        Modifier.semantics(mergeDescendants = true) {}
    }
    Column(
        Modifier.fillMaxWidth().then(folds).heightIn(min = 48.dp).padding(horizontal = 16.dp, vertical = 8.dp),
        Arrangement.spacedBy(4.dp, Alignment.CenterVertically),
    ) {
        Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            SmallText(Texts.clock(turn.start, zone), Modifier.padding(top = 2.dp))
            Dot(
                (if (turn.goesOn) toneOf(turn.last) else Tone.Neutral).shades.mark,
                Modifier.padding(top = 5.dp),
                isOutline = turn.goesOn && turn.last.isInferred,
            )
            Column(Modifier.weight(1f), Arrangement.spacedBy(2.dp)) {
                Text(Texts.turn(turn, now), style = MaterialTheme.typography.titleSmall)
                val more = listOf(if (turn.goesOn) Texts.activityReason(turn.last) else "", Texts.waited(turn)).filter { it.isNotEmpty() }
                if (more.isNotEmpty()) SmallText(more.joinToString(" · "), maxLines = 3)
            }
            if (turn.canOpen) {
                Icon(
                    painterResource(if (row.isOpen) R.drawable.ic_unfolded else R.drawable.ic_folded),
                    contentDescription = null,
                    Modifier.size(20.dp),
                    tint = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }
        }
        row.lines.forEach { Line(it) }
    }
}

/** What happened in a turn. A pull request opens in the browser when its address is a plain one. */
@Composable
private fun Line(line: TimelineLine) {
    val links = LocalLinks.current
    val label = stringResource(R.string.open_browser)
    val opens = line.kind == TimelineLine.Kind.Pull && mayOpen(LinkKind.PullRequest, line.link)
    Row(
        Modifier
            .fillMaxWidth()
            .then(
                if (opens) {
                    Modifier.clickable(onClickLabel = label) { links?.open(LinkKind.PullRequest, line.link) }.heightIn(min = 48.dp)
                } else {
                    Modifier
                },
            )
            .padding(start = 24.dp),
        Arrangement.spacedBy(8.dp),
        if (opens) Alignment.CenterVertically else Alignment.Top,
    ) {
        val (icon, tone) = markOf(line.kind)
        val mark = Modifier.padding(top = if (opens) 0.dp else 1.dp).size(16.dp)
        if (icon != null) {
            Icon(painterResource(icon), null, mark, if (tone == Tone.Neutral) MaterialTheme.colorScheme.onSurfaceVariant else tone.shades.mark)
        }
        Text(
            line.text,
            Modifier.weight(1f),
            color = MaterialTheme.colorScheme.onSurfaceVariant,
            style = MaterialTheme.typography.bodySmall,
            maxLines = 3,
            overflow = TextOverflow.Ellipsis,
        )
        if (opens) Icon(painterResource(R.drawable.ic_open), null, Modifier.size(20.dp), MaterialTheme.colorScheme.onSurfaceVariant)
    }
}

private fun markOf(kind: TimelineLine.Kind): Pair<Int?, Tone> = when (kind) {
    TimelineLine.Kind.Summary -> R.drawable.ic_summary to Tone.Neutral
    TimelineLine.Kind.Failure -> R.drawable.ic_failure to Tone.Bad
    TimelineLine.Kind.Steps -> R.drawable.ic_done to Tone.Good
    TimelineLine.Kind.Pull -> R.drawable.ic_branch to Tone.Neutral
    TimelineLine.Kind.Tag -> R.drawable.ic_pin to Tone.Neutral
    TimelineLine.Kind.Need -> R.drawable.ic_question to Tone.Attention
    TimelineLine.Kind.Notice -> R.drawable.ic_bell to Tone.Neutral
    TimelineLine.Kind.Compact -> R.drawable.ic_note to Tone.Neutral
    TimelineLine.Kind.More -> null to Tone.Neutral
}

/** In the turn above it, which is open. */
@Composable
private fun Entry(entry: Activity, lasted: Long?, zone: ZoneId) {
    val isState = entry.kind == ActivityKind.State
    val more = listOfNotNull(
        Texts.activity(entry, zone).takeIf { isState && it.isNotEmpty() },
        if (entry.isInferred && isState) stringResource(R.string.timeline_guess) else null,
        lasted?.let { stringResource(R.string.for_time, Texts.silence(it)) },
    )
    Row(
        Modifier.fillMaxWidth().padding(start = 40.dp, end = 16.dp, top = 4.dp, bottom = 4.dp).semantics(mergeDescendants = true) {},
        horizontalArrangement = Arrangement.spacedBy(10.dp),
    ) {
        SmallText(Texts.clock(entry.time, zone), Modifier.padding(top = 2.dp))
        // An outline for a guess, and for what changed nothing.
        Dot(toneOf(entry).shades.mark, Modifier.padding(top = 5.dp), isOutline = entry.isInferred || !entry.changesState)
        Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(2.dp)) {
            Text(if (isState) Texts.state(entry) else Texts.activity(entry, zone), style = MaterialTheme.typography.bodyMedium)
            if (more.isNotEmpty()) SmallText(more.joinToString(" · "), maxLines = 3)
            val text = entry.moreInTimeline
            if (text.isNotEmpty()) SmallText(text, maxLines = 12)
        }
    }
}

/** Between what is new and what I have seen. */
@Composable
private fun LookedHere() = Row(
    Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 6.dp),
    Arrangement.spacedBy(10.dp),
    Alignment.CenterVertically,
) {
    HorizontalDivider(Modifier.weight(1f))
    Text(Texts.LOOKED_HERE, style = MaterialTheme.typography.bodySmall)
    HorizontalDivider(Modifier.weight(1f))
}

/** Outside of any turn: no work, so an outline. */
@Composable
private fun Moment(entry: Activity, zone: ZoneId) = Row(
    Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 6.dp).semantics(mergeDescendants = true) {},
    Arrangement.spacedBy(10.dp),
) {
    SmallText(Texts.clock(entry.time, zone), Modifier.padding(top = 2.dp))
    Dot(Tone.Neutral.shades.mark, Modifier.padding(top = 5.dp), isOutline = true)
    Column(Modifier.weight(1f)) {
        Text(Texts.activity(entry, zone), color = MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodyMedium)
        val text = entry.moreInTimeline
        if (text.isNotEmpty()) SmallText(text, maxLines = 12)
    }
}
