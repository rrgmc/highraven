package com.rangelreale.highraven.ui

import androidx.annotation.DrawableRes
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.wrapContentHeight
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.layout.Layout
import androidx.compose.ui.layout.Placeable
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.pluralStringResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Constraints
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.LayoutDirection
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.rangelreale.highraven.R
import com.rangelreale.highraven.meaning.Checks
import com.rangelreale.highraven.meaning.GroupLevel
import com.rangelreale.highraven.meaning.PullStatus
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionListSettings
import com.rangelreale.highraven.meaning.SessionState
import com.rangelreale.highraven.meaning.ShownProgress
import com.rangelreale.highraven.meaning.StatusKind
import com.rangelreale.highraven.meaning.Texts
import com.rangelreale.highraven.meaning.Tokens
import com.rangelreale.highraven.meaning.current
import com.rangelreale.highraven.meaning.hasFailingChecks
import com.rangelreale.highraven.meaning.isSetAside
import com.rangelreale.highraven.meaning.repoBrief
import com.rangelreale.highraven.meaning.secondsLeft
import com.rangelreale.highraven.meaning.shownProgress
import java.time.Instant

/** A session in a view: what the desktop's row has, in lines of their own (docs/mobile.md, "A session's row"). */
@Composable
internal fun SessionRow(session: Session, settings: SessionListSettings, now: Instant, onOpen: () -> Unit, modifier: Modifier = Modifier) {
    val isFaded = session.isStale || session.state == SessionState.Ended
    val quiet = MaterialTheme.colorScheme.onSurfaceVariant
    val look = settings.symbols.over(LocalSymbolLook.current)
    RowLines(
        modifier
            .fillMaxWidth()
            .clicks(sessionClicks(session, onOpen))
            .edge(edgeOf(session))
            .padding(horizontal = 16.dp, vertical = 10.dp),
        badges = {
            BadgeLine {
                StatusBadge(session, look)
                session.statusAfterWork?.let { AfterWorkBadge(it, look) }
                AttentionBadges(session)
                if (settings.tasks) UnfinishedBadge(session)
            }
        },
        age = { if (settings.times) Age(session.lastEventAt, now) },
        text = {
            Text(
                titleOf(session),
                color = if (isFaded) quiet else MaterialTheme.colorScheme.onSurface,
                style = MaterialTheme.typography.titleSmall,
                maxLines = 2,
                overflow = TextOverflow.Ellipsis,
            )
            Doing(session, settings, now)
        },
        place = { Place(session, settings) },
        rest = {
            RepoBriefLine(session, settings, now)
            ChangeUnderWay(session)
        },
    )
}

/**
 * The lines of a row. [place] is at the end of the first one, before the [age], where all of it fits
 * there beside the [badges], and else has a line of its own below the [text]. TalkBack reads them in
 * the same order either way.
 */
@Composable
private fun RowLines(
    modifier: Modifier,
    badges: @Composable () -> Unit,
    age: @Composable () -> Unit,
    text: @Composable () -> Unit,
    place: @Composable () -> Unit,
    rest: @Composable () -> Unit,
) {
    @Composable
    fun Lines(content: @Composable () -> Unit) = Column(verticalArrangement = Arrangement.spacedBy(4.dp)) { content() }
    Layout(listOf(badges, age, { Lines(text) }, place, { Lines(rest) }), modifier) { (badgesPart, agePart, textPart, placePart, restPart), constraints ->
        val width = constraints.maxWidth
        val loose = Constraints(maxWidth = width)
        val gap = 8.dp.roundToPx()
        val ageBox = agePart.firstOrNull()?.measure(loose)
        val forAge = ageBox?.let { it.width + gap } ?: 0
        val wanted = badgesPart.first().maxIntrinsicWidth(Constraints.Infinity)
        val placeWanted = placePart.firstOrNull()?.maxIntrinsicWidth(Constraints.Infinity) ?: 0
        val placeBox = placePart.firstOrNull()?.measure(loose)
        val isBeside = placeBox != null && wanted + gap + placeWanted + forAge <= width
        val forPlace = if (isBeside) placeWanted + gap else 0
        val badgesBox = badgesPart.first().measure(Constraints(maxWidth = (width - forAge - forPlace).coerceAtLeast(0)))
        val first = listOfNotNull(badgesBox, ageBox, placeBox.takeIf { isBeside })
        val firstHeight = first.maxOf { it.height }
        // One that says nothing has no height, and leaves no gap.
        val below = listOfNotNull(textPart.first().measure(loose), placeBox.takeUnless { isBeside }, restPart.first().measure(loose))
            .filter { it.height > 0 }
        val between = 4.dp.roundToPx()
        layout(width, firstHeight + below.sumOf { it.height + between }) {
            fun Placeable.placeFirst(x: Int) = placeRelative(x, (firstHeight - height) / 2)
            badgesBox.placeFirst(0)
            ageBox?.let { it.placeFirst(width - it.width) }
            if (isBeside) placeBox?.let { it.placeFirst(width - forAge - it.width) }
            var y = firstHeight
            for (box in below) {
                box.placeRelative(0, y + between)
                y += between + box.height
            }
        }
    }
}

/** A colour at the row's beginning, for what the badges say too. */
@Composable
private fun edgeOf(session: Session): Color? = when {
    session.state == SessionState.Error && !session.isSetAside || session.status.kind == StatusKind.PullBlocked -> Tone.Bad.shades.mark
    // Not while a failed check waits beside the work: the session may fix it.
    session.forge.hasFailingChecks && session.statusAfterWork?.kind != StatusKind.PullBlocked -> Tone.Bad.shades.mark
    session.state == SessionState.NeedsInput && !session.isSetAside -> Tone.Attention.shades.mark
    else -> null
}

private fun Modifier.edge(colour: Color?): Modifier = if (colour == null) this else drawBehind {
    val width = 4.dp.toPx()
    val left = if (layoutDirection == LayoutDirection.Ltr) 0f else size.width - width
    drawRect(colour, Offset(left, 0f), Size(width, size.height))
}

@Composable
internal fun Age(then: Instant?, now: Instant) {
    if (then == null) return
    val text = Texts.age(then, now)
    val spoken = if (isJustNow(then, now)) stringResource(R.string.since_just_now) else stringResource(R.string.ago_spoken, text)
    Text(
        text,
        Modifier.semantics { contentDescription = spoken },
        color = MaterialTheme.colorScheme.onSurfaceVariant,
        style = MaterialTheme.typography.labelMedium,
    )
}

/**
 * A line of what happens, with an icon that says of what kind it is, beside the first line of its
 * text. The icons of a row are in one column. TalkBack has the text alone.
 */
@Composable
private fun IconLine(@DrawableRes icon: Int, tint: Color, firstLine: Dp, content: @Composable RowScope.() -> Unit) =
    Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
        Box(Modifier.height(firstLine), contentAlignment = Alignment.Center) {
            // It grows with the text.
            Icon(painterResource(icon), contentDescription = null, Modifier.size(with(LocalDensity.current) { 14.sp.toDp() }), tint = tint)
        }
        content()
    }

/**
 * Why it failed or the question, else how far it is and what it works on, else the summary. What it
 * reported leaves the summary there, below it. No setting of a view hides the first two.
 */
@Composable
private fun Doing(session: Session, settings: SessionListSettings, now: Instant) {
    val failure = failureText(session, now)
    if (failure.isNotEmpty()) return FailureLine(failure, session.isSetAside)
    val question = session.needs?.takeIf { it.message.isNotEmpty() || it.isPlan }?.let { askText(session, now) }.orEmpty()
    val quiet = MaterialTheme.colorScheme.onSurfaceVariant
    val progress = if (settings.tasks) session.shownProgress else null
    val hasSummary = settings.summaries && session.summary.isNotEmpty()
    val asks = question.isNotEmpty() && (session.state == SessionState.NeedsInput || session.asksMeanwhile)
    val waits = asks && session.state == SessionState.NeedsInput && !session.isSetAside
    val (icon, text) = when {
        asks -> R.drawable.ic_question to question
        progress != null -> {
            ProgressLine(progress, now)
            if (!progress.isReport || !hasSummary) return
            R.drawable.ic_summary to session.summary
        }
        hasSummary -> R.drawable.ic_summary to session.summary
        else -> return
    }
    val style = MaterialTheme.typography.bodyMedium
    val height = with(LocalDensity.current) { style.lineHeight.toDp() }
    // A question that can wait, or that is set aside, does not stand out.
    IconLine(icon, if (waits) Tone.Attention.shades.mark else quiet, height) {
        Text(
            text,
            Modifier.weight(1f),
            color = if (waits) MaterialTheme.colorScheme.onSurface else quiet,
            style = style,
            // Most questions can be read whole without opening the session.
            maxLines = if (waits) 4 else 2,
            overflow = TextOverflow.Ellipsis,
        )
    }
}

@Composable
private fun FailureLine(text: String, isQuiet: Boolean) {
    val colour = if (isQuiet) MaterialTheme.colorScheme.onSurfaceVariant else Tone.Bad.shades.mark
    val style = MaterialTheme.typography.bodyMedium
    IconLine(R.drawable.ic_failure, colour, with(LocalDensity.current) { style.lineHeight.toDp() }) {
        Text(text, Modifier.weight(1f), color = colour, style = style, maxLines = 2, overflow = TextOverflow.Ellipsis)
    }
}

/** A bar, "50%", and [progressText]. */
@Composable
private fun ProgressLine(progress: ShownProgress, now: Instant) {
    val quiet = MaterialTheme.colorScheme.onSurfaceVariant
    val style = MaterialTheme.typography.bodyMedium
    val height = with(LocalDensity.current) { style.lineHeight.toDp() }
    IconLine(R.drawable.ic_tasks, quiet, height) {
        if (progress.percent != null) {
            Box(Modifier.height(height), contentAlignment = Alignment.Center) {
                ProgressBar(progress.percent, progress.isOld, Modifier.width(48.dp))
            }
            Text(percentText(progress.percent, progress.isGuess), color = quiet, style = style)
        }
        Text(
            progressText(progress, now),
            Modifier.weight(1f),
            color = quiet,
            style = style,
            maxLines = 2,
            overflow = TextOverflow.Ellipsis,
        )
    }
}

/** Only drawn: the percentage beside it says the same. */
@Composable
internal fun ProgressBar(percent: Int, isOld: Boolean, modifier: Modifier = Modifier) {
    val tone = if (isOld) Tone.Neutral else if (percent == 100) Tone.Good else Tone.Busy
    val shape = RoundedCornerShape(3.dp)
    Box(modifier.height(6.dp).clip(shape).background(MaterialTheme.colorScheme.surfaceVariant)) {
        Box(Modifier.fillMaxHeight().fillMaxWidth(percent / 100f).background(tone.shades.mark))
    }
}

/** "~60%" is a guess. */
@Composable
internal fun percentText(percent: Int, isGuess: Boolean): String =
    stringResource(if (isGuess) R.string.percent_guess else R.string.percent, percent)

/** "2/4 Share the database · 3 min", without what is not known. */
@Composable
internal fun progressText(progress: ShownProgress, now: Instant): String {
    val count = if (progress.total > 0) "${progress.done}/${progress.total}" else ""
    val text = listOf(count, progress.step).filter { it.isNotEmpty() }.joinToString(" ")
    if (progress.isOld && !progress.isReport) return stringResource(R.string.step_out_of_date, text)
    return listOf(text, Texts.age(progress.since, now)).filter { it.isNotEmpty() }.joinToString(" · ")
}

/** Where it is, but for what its groups say already, and how full its context is. */
@Composable
private fun Place(session: Session, settings: SessionListSettings) {
    fun unless(level: GroupLevel, field: Field, text: String) = (field to text).takeIf { text.isNotEmpty() && level !in settings.group }
    val fields = listOfNotNull(
        unless(GroupLevel.Project, Field.Project, session.project),
        unless(GroupLevel.Account, Field.Account, session.account),
        unless(GroupLevel.Machine, Field.Machine, session.machine),
    )
    val category = session.category.takeIf { it.id != 0L && GroupLevel.Category !in settings.group }
    val tokens = session.tokens?.takeIf { settings.context && it.context > 0 }
    if (fields.isEmpty() && category == null && tokens == null) return
    BadgeLine {
        fields.forEach { (field, text) -> FieldPill(field, text) }
        if (category != null) CategoryMark(category.name, category.colour)
        if (tokens != null) ContextSize(tokens)
    }
}

@Composable
internal fun SmallText(text: String, modifier: Modifier = Modifier, maxLines: Int = 1) = Text(
    text,
    modifier,
    color = MaterialTheme.colorScheme.onSurfaceVariant,
    style = MaterialTheme.typography.bodySmall,
    maxLines = maxLines,
    overflow = TextOverflow.Ellipsis,
)

/** My own colour, which can be any, so the name stands beside it and not on it. */
@Composable
internal fun CategoryMark(name: String, colour: String) =
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
        Dot(colourFrom(colour) ?: Tone.Neutral.shades.mark)
        SmallText(name)
    }

internal fun toneOf(tokens: Tokens): Tone {
    val percent = if (tokens.window > 0) tokens.context * 100 / tokens.window else 0
    return if (percent >= 90) Tone.Bad else if (percent >= 80) Tone.Attention else Tone.Neutral
}

@Composable
private fun ContextSize(tokens: Tokens) {
    val count = Texts.tokens(tokens.context)
    val text = if (tokens.window > 0) "$count · ${Texts.percent(tokens.context, tokens.window)}" else count
    val spoken = stringResource(R.string.context_spoken, text)
    when (val tone = toneOf(tokens)) {
        Tone.Neutral -> SmallText(text, Modifier.semantics { contentDescription = spoken })
        else -> Badge(text, tone, form = BadgeForm.Outlined, spoken = spoken)
    }
}

/** "shop · search  #12 open  3 passed  +2", or only one half of it. */
@Composable
private fun RepoBriefLine(session: Session, settings: SessionListSettings, now: Instant) {
    val brief = session.repoBrief(settings.repositories, settings.pulls, now) ?: return
    // As high as a badge, which has 2 dp above and below its text.
    val height = with(LocalDensity.current) { MaterialTheme.typography.labelMedium.lineHeight.toDp() } + 4.dp
    IconLine(R.drawable.ic_branch, MaterialTheme.colorScheme.onSurfaceVariant, height) {
        BadgeLine(Modifier.weight(1f)) {
            if (settings.repositories) {
                val name = listOf(brief.line.name, brief.line.branch).filter { it.isNotEmpty() }.joinToString(" · ")
                SmallText(name, Modifier.heightIn(min = height).wrapContentHeight())
            }
            if (!settings.pulls) return@BadgeLine
            val pull = brief.pull
            if (pull != null) {
                PullBadge(pull)
                if (pull.isOpen) pull.checks?.let { ChecksBrief(it, pull.polledAt, now) }
            } else {
                brief.line.status?.commit?.let { commit -> commit.checks?.let { ChecksBrief(it, commit.polledAt, now) } }
            }
            if (brief.others > 0) {
                val spoken = pluralStringResource(R.plurals.pull_others_spoken, brief.others, brief.others)
                SmallText(stringResource(R.string.pull_others, brief.others), Modifier.semantics { contentDescription = spoken })
            }
        }
    }
}

@Composable
internal fun PullBadge(pull: PullStatus) = Badge("#${pull.number} ${pullStateText(pull)}", toneOf(pull))

@Composable
internal fun pullStateText(pull: PullStatus): String = stringResource(
    when {
        pull.status == "no_access" -> R.string.no_access
        pull.isOpen -> if (pull.isDraft) R.string.pull_draft else R.string.pull_open
        pull.state == "merged" -> R.string.pull_merged
        pull.state == "closed" -> R.string.pull_closed
        else -> R.string.pull_unread
    },
)

/** The bar, what is wrong or goes on, and the time left. */
@Composable
internal fun ChecksBrief(checks: Checks, polledAt: Instant?, now: Instant) {
    val text = listOfNotNull(
        checks.failed.takeIf { it > 0 }?.let { stringResource(R.string.checks_failed, it) },
        checks.running.takeIf { it > 0 }?.let { stringResource(R.string.checks_running, it) },
        checks.queued.takeIf { it > 0 }?.let { stringResource(R.string.checks_queued, it) },
        checks.secondsLeft(polledAt, now)?.let { stringResource(R.string.checks_left, Texts.checksLeft(it)) },
    ).ifEmpty { listOfNotNull(checks.passed.takeIf { it > 0 }?.let { stringResource(R.string.checks_passed, it) }) }
    if (text.isEmpty()) return
    Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
        ChecksBar(checks, Modifier.width(48.dp))
        SmallText(text.joinToString(", "))
    }
}
