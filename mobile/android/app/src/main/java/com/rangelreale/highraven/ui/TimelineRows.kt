package com.rangelreale.highraven.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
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
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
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
import com.rangelreale.highraven.meaning.SessionState
import com.rangelreale.highraven.meaning.Spell
import com.rangelreale.highraven.meaning.Spent
import com.rangelreale.highraven.meaning.Texts
import com.rangelreale.highraven.meaning.Timeline
import com.rangelreale.highraven.meaning.mayOpen
import com.rangelreale.highraven.meaning.stripOf
import com.rangelreale.highraven.meaning.timelineText
import java.time.Instant
import java.time.ZoneId

/** The timeline of a session: each day with how it was spent, and what happened. */
internal fun LazyListScope.timelineRows(rows: List<Timeline.Row>, now: Instant, zone: ZoneId) =
    items(rows, { it.key }, { it::class }) { row ->
        when (row) {
            is Timeline.Row.Day -> Day(row, now, zone)
            is Timeline.Row.Entry -> Entry(row, zone)
            Timeline.Row.Look -> LookedHere()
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

/** Something that happened. A pull request opens in the browser when its address is a plain one. */
@Composable
private fun Entry(row: Timeline.Row.Entry, zone: ZoneId) {
    val entry = row.entry
    val links = LocalLinks.current
    val label = stringResource(R.string.open_browser)
    val opens = entry.kind == ActivityKind.Pull && mayOpen(LinkKind.PullRequest, entry.pull)
    // What says the most stands out.
    val isQuiet = when (entry.kind) {
        ActivityKind.Need, ActivityKind.Summary, ActivityKind.Stuck, ActivityKind.State -> false
        else -> true
    }
    Row(
        Modifier
            .fillMaxWidth()
            .then(
                if (opens) {
                    Modifier.clickable(onClickLabel = label) { links?.open(LinkKind.PullRequest, entry.pull) }.heightIn(min = 48.dp)
                } else {
                    Modifier.semantics(mergeDescendants = true) {}
                },
            )
            .padding(horizontal = 16.dp, vertical = 6.dp),
        Arrangement.spacedBy(10.dp),
        if (opens) Alignment.CenterVertically else Alignment.Top,
    ) {
        val top = if (opens) 0.dp else 2.dp
        SmallText(Texts.clock(entry.time, zone), Modifier.padding(top = top))
        Mark(entry, Modifier.padding(top = top))
        Column(Modifier.weight(1f), Arrangement.spacedBy(2.dp)) {
            Text(
                timelineText(entry, zone),
                color = if (isQuiet) MaterialTheme.colorScheme.onSurfaceVariant else MaterialTheme.colorScheme.onSurface,
                style = MaterialTheme.typography.bodyMedium,
                // There are no tooltips on a phone.
                maxLines = 12,
                overflow = TextOverflow.Ellipsis,
            )
            if (row.waited != null) SmallText(Texts.waited(row.waited))
        }
        if (opens) Icon(painterResource(R.drawable.ic_open), null, Modifier.size(20.dp), MaterialTheme.colorScheme.onSurfaceVariant)
    }
}

@Composable
private fun Mark(entry: Activity, modifier: Modifier) {
    val icon = when (entry.kind) {
        ActivityKind.Summary -> R.drawable.ic_summary
        ActivityKind.Need -> if (entry.failure == null) R.drawable.ic_question else R.drawable.ic_failure
        ActivityKind.State -> if (entry.state == SessionState.Error) R.drawable.ic_failure else R.drawable.ic_question
        ActivityKind.Steps -> R.drawable.ic_done
        ActivityKind.Pull -> R.drawable.ic_branch
        ActivityKind.Tag -> R.drawable.ic_pin
        ActivityKind.Notice -> R.drawable.ic_bell
        ActivityKind.Compact -> R.drawable.ic_note
        ActivityKind.Start, ActivityKind.End, ActivityKind.Stuck -> null
    }
    Box(modifier.size(16.dp), Alignment.Center) {
        if (icon == null) {
            val isStuck = entry.kind == ActivityKind.Stuck
            Dot((if (isStuck) Tone.Attention else Tone.Neutral).shades.mark, isOutline = !isStuck)
        } else {
            val tone = toneOf(entry)
            Icon(painterResource(icon), null, Modifier.size(16.dp), if (tone == Tone.Neutral) MaterialTheme.colorScheme.onSurfaceVariant else tone.shades.mark)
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
