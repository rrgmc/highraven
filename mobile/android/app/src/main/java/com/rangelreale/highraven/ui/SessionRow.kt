package com.rangelreale.highraven.ui

import androidx.annotation.DrawableRes
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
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
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.layout.Layout
import androidx.compose.ui.layout.Placeable
import androidx.compose.ui.layout.layoutId
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.pluralStringResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.testTag
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.TextMeasurer
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Constraints
import androidx.compose.ui.unit.Density
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.LayoutDirection
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.rangelreale.highraven.R
import com.rangelreale.highraven.meaning.Checks
import com.rangelreale.highraven.meaning.ForgeItem
import com.rangelreale.highraven.meaning.GroupLevel
import com.rangelreale.highraven.meaning.ListLook
import com.rangelreale.highraven.meaning.Notice
import com.rangelreale.highraven.meaning.PullProblem
import com.rangelreale.highraven.meaning.PullStatus
import com.rangelreale.highraven.meaning.PullWait
import com.rangelreale.highraven.meaning.PullsSummary
import com.rangelreale.highraven.meaning.RepoBrief
import com.rangelreale.highraven.meaning.RepoLine
import com.rangelreale.highraven.meaning.RowGround
import com.rangelreale.highraven.meaning.RowPill
import com.rangelreale.highraven.meaning.RowsLook
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionAttention
import com.rangelreale.highraven.meaning.SessionCategory
import com.rangelreale.highraven.meaning.SessionLook
import com.rangelreale.highraven.meaning.SessionState
import com.rangelreale.highraven.meaning.ShownProgress
import com.rangelreale.highraven.meaning.WorkKind
import com.rangelreale.highraven.meaning.SummaryPart
import com.rangelreale.highraven.meaning.Texts
import com.rangelreale.highraven.meaning.Tokens
import com.rangelreale.highraven.meaning.branches
import com.rangelreale.highraven.meaning.current
import com.rangelreale.highraven.meaning.hasFailingChecks
import com.rangelreale.highraven.meaning.isApart
import com.rangelreale.highraven.meaning.isLeftOut
import com.rangelreale.highraven.meaning.items
import com.rangelreale.highraven.meaning.percentDone
import com.rangelreale.highraven.meaning.problem
import com.rangelreale.highraven.meaning.pullsSummary
import com.rangelreale.highraven.meaning.repoBrief
import com.rangelreale.highraven.meaning.secondsLeft
import com.rangelreale.highraven.meaning.shownProgress
import com.rangelreale.highraven.meaning.simplified
import com.rangelreale.highraven.meaning.stoppedProgress
import com.rangelreale.highraven.notices.NoticeText
import java.time.Instant
import kotlin.math.roundToInt

/**
 * A session in a view: what the desktop's row has, in lines of their own (docs/mobile.md, "A session's row").
 * [list] says which parts it has. No look hides the title, a question, a failure, the badges that ask for a
 * look, or the edge, which only the rows of all lists can leave out.
 */
@Composable
internal fun SessionRow(
    session: Session,
    list: ListLook,
    now: Instant,
    /** Null for one that only shows, as in the preview of a layout. */
    onOpen: (() -> Unit)?,
    modifier: Modifier = Modifier,
    ground: RowGround? = null,
    /** That it sent a short while ago. */
    notice: Notice? = null,
    /** How much of the highlight of the last active one shows, from 0 to 1. */
    highlight: () -> Float = { 1f },
    /** In pixels, of the list that it is in: see [widestNumbers]. */
    forNumbers: Int = 0,
) {
    val isFaded = session.attention?.dimmed == true || session.isStale || session.state == SessionState.Ended
    val quiet = MaterialTheme.colorScheme.onSurfaceVariant
    val look = list.look
    val whole = modifier
        .fillMaxWidth()
        .ground(ground, highlight)
        .then(if (onOpen == null) Modifier.semantics(mergeDescendants = true) {} else Modifier.clicks(sessionClicks(session, onOpen)))
        .edge(if (list.rows.edges) edgeOf(session) else null)
        .padding(horizontal = 16.dp, vertical = list.rows.spacing.padding)
    val marks = @Composable {
        AttentionBadges(session)
        CountBadge(session, look, now)
    }
    val age = @Composable { if (look.lastActivity) Age(session.lastEventAt, now) }
    val title = @Composable { itsModifier: Modifier ->
        Row(itsModifier, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            Title(
                session,
                list.projectAtTitle(session),
                if (session.hasMarks) ({ AttentionMarks(session, look, now) }) else null,
                if (isFaded) quiet else MaterialTheme.colorScheme.onSurface,
                Modifier.weight(1f, fill = false),
            )
            if (notice != null) NoticeBell(notice, now)
        }
    }
    val rest = @Composable {
        BranchLines(session, look, now)
        ChangeUnderWay(session)
    }
    val project = list.pictureOf(session)
    if (look.isTitleBeside) {
        Lines(whole) {
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                // Only here, so that the other lines have the whole width.
                if (project != null) BesideFirstLine { PictureOf(session, project, list, 20.dp, atMost = firstLine()) }
                BesideFirstLine { StatusBadge(session, look) }
                title(Modifier.weight(1f))
                BesideFirstLine(age)
            }
            BadgeLine {
                marks()
                PlaceParts(session, list)
            }
            Doing(session, look, now, forNumbers)
            rest()
        }
    } else {
        RowLines(
            whole,
            picture = { if (project != null) PictureOf(session, project, list, 36.dp) },
            badges = {
                BadgeLine {
                    StatusBadge(session, look)
                    marks()
                }
            },
            age = age,
            title = { title(Modifier) },
            text = { Doing(session, look, now, forNumbers) },
            place = { Place(session, list) },
            rest = rest,
        )
    }
}

/** It grows with the text from this [side], but leaves room for it. */
@Composable
private fun PictureOf(session: Session, project: String, list: ListLook, side: Dp, atMost: Dp = Dp.Infinity) = ProjectPicture(
    project,
    (side * LocalDensity.current.fontScale.coerceIn(1f, 1.5f)).coerceAtMost(atMost),
    // The pill says it too.
    isSpoken = list.pillsOf(session).none { it.level == GroupLevel.Project },
)

/** At the middle of the first line of the title beside it. */
@Composable
private fun BesideFirstLine(content: @Composable () -> Unit) = Box(
    Modifier.heightIn(min = firstLine()),
    contentAlignment = Alignment.Center,
) { content() }

/** How high the first line of the title is. */
@Composable
private fun firstLine(): Dp = with(LocalDensity.current) { MaterialTheme.typography.titleSmall.lineHeight.toDp() }

/** Below each other. One that says nothing has no height, and leaves no gap. */
@Composable
private fun Lines(modifier: Modifier, content: @Composable () -> Unit) = Layout(content, modifier) { lines, constraints ->
    val shown = lines.map { it.measure(Constraints(maxWidth = constraints.maxWidth)) }.filter { it.height > 0 }
    val between = 4.dp.roundToPx()
    layout(constraints.maxWidth, shown.sumOf { it.height } + between * (shown.size - 1).coerceAtLeast(0)) {
        var y = 0
        for (line in shown) {
            line.placeRelative(0, y)
            y += line.height + between
        }
    }
}

/**
 * Bold, so that it is found at a glance. While the session has news that I have not seen, the badge "New" is
 * after it. The collector alone decides that (docs/design.md, "A session's line"). TalkBack says it with
 * the title. Between them stand the [project], where its layout has it there, and the [marks]: they take no line
 * of their own, and stay where they are once the session is seen.
 */
@Composable
private fun Title(session: Session, project: RowPill?, marks: (@Composable () -> Unit)?, color: Color, modifier: Modifier) {
    val text = titleOf(session)
    val style = MaterialTheme.typography.titleSmall.copy(fontWeight = FontWeight.Bold)
    val isUnseen = session.isUnseen
    if (!isUnseen && project == null && marks == null) return Text(text, modifier, color, style = style, maxLines = TITLE_LINES, overflow = TextOverflow.Ellipsis)
    val measurer = rememberTextMeasurer()
    Layout(
        {
            Text(
                text,
                if (isUnseen) Modifier.semantics { contentDescription = "$text, ${Texts.UNSEEN}" } else Modifier,
                color,
                style = style,
                maxLines = TITLE_LINES,
                overflow = TextOverflow.Ellipsis,
            )
            if (project != null) FieldPill(Field.Project, project.value, isIcon = project.isIcon, isPlain = true)
            if (marks != null) Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) { marks() }
            if (isUnseen) NewBadge()
        },
        modifier,
    ) { parts, constraints ->
        val gap = 6.dp.roundToPx()
        fun less(by: Int) = if (constraints.hasBoundedWidth) maxOf(0, constraints.maxWidth - by) else Constraints.Infinity
        // A long name leaves most of the room to the title.
        val most = if (constraints.hasBoundedWidth) (constraints.maxWidth * MOST_FOR_PROJECT).roundToInt() else Constraints.Infinity
        val named = if (project == null) null else parts[1].measure(Constraints(maxWidth = most))
        val marked = if (marks == null) null else parts[if (project == null) 1 else 2].measure(Constraints())
        val badge = if (isUnseen) parts.last().measure(Constraints()) else null
        val forProject = named?.let { it.width + gap } ?: 0
        val lasting = forProject + (marked?.let { it.width + gap } ?: 0)
        val beside = lasting + (badge?.let { it.width + gap } ?: 0)
        // As high as without the badge, or all rows below would move once the session is seen. A title that has no
        // room beside the badge is cut.
        val alone = measurer.measure(text, style, TextOverflow.Ellipsis, maxLines = TITLE_LINES, constraints = Constraints(maxWidth = less(lasting)))
        val title = parts[0].measure(Constraints(maxWidth = less(beside), maxHeight = minOf(alone.size.height, constraints.maxHeight)))
        layout(minOf(title.width + beside, constraints.maxWidth), title.height) {
            title.placeRelative(0, 0)
            // In the middle of the first line. A little of them can be above and below.
            fun Placeable.placeAt(x: Int) = placeRelative(x, ((alone.getLineBottom(0) - height) / 2).roundToInt())
            named?.placeAt(title.width + gap)
            marked?.placeAt(title.width + forProject + gap)
            badge?.placeAt(title.width + lasting + gap)
        }
    }
}

/** Stronger than the other badges, to find at a glance. */
@Composable
private fun NewBadge() = Text(
    Texts.NEW_BADGE,
    Modifier.clearAndSetSemantics { testTag = NEW_BADGE_TAG }.background(newsColor, RoundedCornerShape(6.dp)).padding(horizontal = 6.dp, vertical = 1.dp),
    color = Color.White,
    fontWeight = FontWeight.SemiBold,
    style = MaterialTheme.typography.labelMedium,
    maxLines = 1,
)

/** For the tests: TalkBack has it with the title, and never alone. */
internal const val NEW_BADGE_TAG = "new"

private const val TITLE_LINES = 2

/** Of the line of the title. */
private const val MOST_FOR_PROJECT = 0.35f

/** Beside the first line of the title. */
@Composable
private fun NoticeBell(notice: Notice, now: Instant) {
    val age = notice.time?.let { if (isJustNow(it, now)) stringResource(R.string.since_just_now) else stringResource(R.string.ago_spoken, Texts.age(it, now)) }
    val spoken = stringResource(R.string.notice_spoken, listOfNotNull(NoticeText.heading(notice.kind, notice.reason), age).filter { it.isNotEmpty() }.joinToString(", "))
    Box(
        Modifier.height(with(LocalDensity.current) { MaterialTheme.typography.titleSmall.lineHeight.toDp() }),
        contentAlignment = Alignment.Center,
    ) {
        // It grows with the text.
        Icon(painterResource(R.drawable.ic_bell), spoken, Modifier.size(with(LocalDensity.current) { 14.sp.toDp() }), tint = notifiedColor)
    }
}

/** Above and below a row. */
private val RowsLook.Spacing.padding: Dp
    get() = when (this) {
        RowsLook.Spacing.Tight -> 10.dp
        RowsLook.Spacing.Medium -> 14.dp
        RowsLook.Spacing.Wide -> 18.dp
    }

/**
 * The lines of a row. The [picture] is before the first one and the [title], and as high as them, so that no row is
 * higher for it. The others begin under it, and have the whole width. [place] is at the end of the first one, before the
 * [age], where all of it fits there beside the [badges], and else has a line of its own below the [text]. TalkBack reads
 * them in the same order either way.
 */
@Composable
private fun RowLines(
    modifier: Modifier,
    picture: @Composable () -> Unit,
    badges: @Composable () -> Unit,
    age: @Composable () -> Unit,
    title: @Composable () -> Unit,
    text: @Composable () -> Unit,
    place: @Composable () -> Unit,
    rest: @Composable () -> Unit,
) {
    @Composable
    fun Lines(content: @Composable () -> Unit) = Column(verticalArrangement = Arrangement.spacedBy(4.dp)) { content() }
    Layout(listOf(picture, badges, age, title, { Lines(text) }, place, { Lines(rest) }), modifier) { parts, constraints ->
        val (picturePart, badgesPart, agePart, titlePart, textPart) = parts
        val (placePart, restPart) = parts.drop(5)
        val width = constraints.maxWidth
        val loose = Constraints(maxWidth = width)
        val gap = 8.dp.roundToPx()
        val pictureBox = picturePart.firstOrNull()?.measure(loose)
        val inset = pictureBox?.let { it.width + 10.dp.roundToPx() } ?: 0
        val head = (width - inset).coerceAtLeast(0)
        val ageBox = agePart.firstOrNull()?.measure(loose)
        val forAge = ageBox?.let { it.width + gap } ?: 0
        val badgesWanted = badgesPart.first().maxIntrinsicWidth(Constraints.Infinity)
        val placeWanted = placePart.firstOrNull()?.maxIntrinsicWidth(Constraints.Infinity) ?: 0
        val placeBox = placePart.firstOrNull()?.measure(loose)
        val isBeside = placeBox != null && badgesWanted + gap + placeWanted + forAge <= head
        val forPlace = if (isBeside) placeWanted + gap else 0
        val badgesBox = badgesPart.first().measure(Constraints(maxWidth = (head - forAge - forPlace).coerceAtLeast(0)))
        val first = listOfNotNull(badgesBox, ageBox, placeBox.takeIf { isBeside })
        val firstHeight = first.maxOf { it.height }
        val titleBox = titlePart.first().measure(Constraints(maxWidth = head))
        // One that says nothing has no height, and leaves no gap.
        val below = listOfNotNull(textPart.first().measure(loose), placeBox.takeUnless { isBeside }, restPart.first().measure(loose))
            .filter { it.height > 0 }
        val between = 4.dp.roundToPx()
        val headHeight = maxOf(firstHeight + between + titleBox.height, pictureBox?.height ?: 0)
        layout(width, headHeight + below.sumOf { it.height + between }) {
            fun Placeable.placeFirst(x: Int) = placeRelative(x, (firstHeight - height) / 2)
            pictureBox?.placeRelative(0, 0)
            badgesBox.placeFirst(inset)
            ageBox?.let { it.placeFirst(width - it.width) }
            if (isBeside) placeBox?.let { it.placeFirst(width - forAge - it.width) }
            titleBox.placeRelative(inset, firstHeight + between)
            var y = headHeight + between
            for (box in below) {
                box.placeRelative(0, y)
                y += box.height + between
            }
        }
    }
}

/**
 * A color at the row's beginning, for what the badges say too. Not for what does not count as mine to
 * do, nor for the pull requests of one that is out of my way.
 */
@Composable
private fun edgeOf(session: Session): Color? = when {
    session.state == SessionState.Error && !session.isLeftOut || session.isBlocked && !session.isApart -> Tone.Bad.shades.mark
    session.state == SessionState.NeedsInput && !session.isLeftOut -> Tone.Attention.shades.mark
    else -> null
}

private val Session.isBlocked: Boolean
    // Not while the session goes on, as it may see to it.
    get() = work?.takeIf { it.kind == WorkKind.PullBlocked }?.isLeft ?: forge.hasFailingChecks

private fun Modifier.edge(color: Color?): Modifier = if (color == null) this else drawBehind {
    val width = 4.dp.toPx()
    val left = if (layoutDirection == LayoutDirection.Ltr) 0f else size.width - width
    drawRect(color, Offset(left, 0f), Size(width, size.height))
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
 * reported leaves the summary there, below it. No look hides the first two. My note is below any of
 * them, in place of the summary: it says more than what the agent wrote.
 */
@Composable
private fun Doing(session: Session, look: SessionLook, now: Instant, forNumbers: Int) {
    val attention = session.attention?.takeIf { look.summary && it.note.isNotEmpty() }
    AgentsLine(session, look, now, forNumbers, hasSummary = attention == null && look.summary && session.summary.isNotEmpty())
    if (attention != null) NoteLine(attention, now)
}

@Composable
private fun AgentsLine(session: Session, look: SessionLook, now: Instant, forNumbers: Int, hasSummary: Boolean) {
    val failure = failureText(session, now)
    if (failure.isNotEmpty()) return FailureLine(failure, session.isLeftOut)
    val question = session.needs?.takeIf { it.message.isNotEmpty() || it.isPlan }?.let { askText(session, now) }.orEmpty()
    val quiet = MaterialTheme.colorScheme.onSurfaceVariant
    val progress = session.lineOfProgress(look, now)
    val asks = session.hasQuestion
    val waits = asks && session.state == SessionState.NeedsInput && !session.isLeftOut
    val (icon, text) = when {
        asks -> R.drawable.ic_question to question
        progress != null -> {
            ProgressLine(progress, look, now, forNumbers)
            // The step of its list says more than the summary, where it shows.
            if (progress.hasTasks && look.progress == SessionLook.Progress.Line || !hasSummary) return
            R.drawable.ic_summary to session.summary.simplified()
        }
        hasSummary -> R.drawable.ic_summary to session.summary.simplified()
        else -> return
    }
    val style = MaterialTheme.typography.bodyMedium
    val height = with(LocalDensity.current) { style.lineHeight.toDp() }
    // A question that can wait, or that does not count, does not stand out.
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
    val color = if (isQuiet) MaterialTheme.colorScheme.onSurfaceVariant else Tone.Bad.shades.mark
    val style = MaterialTheme.typography.bodyMedium
    IconLine(R.drawable.ic_failure, color, with(LocalDensity.current) { style.lineHeight.toDp() }) {
        Text(text, Modifier.weight(1f), color = color, style = style, maxLines = 2, overflow = TextOverflow.Ellipsis)
    }
}

/** What I noted, and how long the session has had its level. */
@Composable
private fun NoteLine(attention: SessionAttention, now: Instant) {
    val quiet = MaterialTheme.colorScheme.onSurfaceVariant
    val style = MaterialTheme.typography.bodyMedium
    val spoken = stringResource(R.string.attention_note_spoken, attention.note)
    IconLine(R.drawable.ic_note, quiet, with(LocalDensity.current) { style.lineHeight.toDp() }) {
        Text(
            listOf(attention.note, Texts.age(attention.since, now)).filter { it.isNotEmpty() }.joinToString(" · "),
            // The level before it says how long.
            Modifier.weight(1f).semantics { contentDescription = spoken },
            color = quiet,
            style = style,
            maxLines = 2,
            overflow = TextOverflow.Ellipsis,
        )
    }
}

private val Session.hasQuestion: Boolean
    get() = (state == SessionState.NeedsInput || asksMeanwhile) && needs?.let { it.message.isNotEmpty() || it.isPlan } == true

/** Why it failed and what it asks have the place of that line. */
internal fun Session.hasRoomForProgress(now: Instant): Boolean = !hasQuestion && failureText(this, now).isEmpty()

/**
 * What the line of its progress shows. Without its text, a report of only a text has none, and one that stopped
 * before its list was done has a gray bar, as in the desktop's first line.
 */
internal fun Session.lineOfProgress(look: SessionLook, now: Instant): ShownProgress? = when (look.progress) {
    SessionLook.Progress.Line -> shownProgress(now)
    SessionLook.Progress.Numbers -> shownProgress(now)?.takeIf { it.hasNumbers } ?: stoppedProgress(now)
    else -> null
}

/**
 * [ProgressBars], with "50%" beside them unless the steps say it, and [progressText] or only its numbers. The
 * percentage and the time left are what I look for, so they stand out unless they are old. Where the numbers do not
 * fit beside the bar, as with large text, all but the percentage goes below it, and the bar is as wide as in the
 * other rows.
 *
 * A wide bar has half of the line, or without the text of the progress all that [forNumbers] leaves, so that all wide
 * bars of a list are as wide as each other. None is smaller than a usual one.
 */
@Composable
private fun ProgressLine(progress: ShownProgress, look: SessionLook, now: Instant, forNumbers: Int) {
    val quiet = MaterialTheme.colorScheme.onSurfaceVariant
    val style = MaterialTheme.typography.bodyMedium
    val height = with(LocalDensity.current) { style.lineHeight.toDp() }
    val share = shareOf(progress)
    val count = countAndLeft(progress)
    val numbers = numbersOf(progress)
    val text = if (look.progress == SessionLook.Progress.Numbers) count else progressText(progress, now, markedLeft(progress))
    // "2/4" alone does not say of what.
    val what = when {
        progress.isOfChecks -> stringResource(R.string.checks_progress, progress.done, progress.total)
        progress.isStopped -> stringResource(R.string.tasks_title, progress.done, progress.total)
        else -> null
    }?.let { listOfNotNull(it, leftSpoken(progress)).joinToString(", ") }
        // "~30 min" alone does not say that it is left, nor "+5 min" that it is late.
        ?: leftSpoken(progress)?.let { text.text.replaceFirst(leftText(progress).orEmpty(), it) }

    @Composable
    fun Share() {
        if (share != null) Text(share, color = quiet, style = style, maxLines = 1)
    }

    @Composable
    fun Words(maxLines: Int, modifier: Modifier = Modifier) {
        val said = if (what == null) modifier else modifier.semantics { contentDescription = what }
        if (text.isNotEmpty()) Text(text, said, color = quiet, style = style, maxLines = maxLines, overflow = TextOverflow.Ellipsis)
    }

    @Composable
    fun Bar(modifier: Modifier) = Box(modifier.testTag(BAR_TAG).height(height), contentAlignment = Alignment.Center) {
        ProgressBars(progress, BarsLook.Row, Modifier.fillMaxWidth())
    }

    val wordsLines = if (look.progress == SessionLook.Progress.Numbers) 1 else 2
    val measurer = rememberTextMeasurer()
    IconLine(R.drawable.ic_tasks, quiet, height) {
        if (!progress.hasBar) {
            Row(Modifier.weight(1f), horizontalArrangement = Arrangement.spacedBy(NUMBERS_GAP)) {
                Share()
                Words(wordsLines, Modifier.weight(1f))
            }
            return@IconLine
        }
        BoxWithConstraints(Modifier.weight(1f)) {
            val density = LocalDensity.current
            val whole = constraints.maxWidth
            val room = whole - with(density) { BAR_GAP.roundToPx() }
            val needed = remember(numbers, style, density, measurer) { measurer.widthOf(numbers, style, density) }
            val usual = with(density) { BAR.roundToPx() }
            val bar = when {
                !look.wideBars -> usual
                look.progress == SessionLook.Progress.Numbers -> room - if (forNumbers > 0) forNumbers else needed
                else -> room / 2
            }.coerceAtLeast(usual)
            val barWidth = Modifier.width(with(density) { bar.toDp() })
            if (needed <= room - bar) {
                Row(horizontalArrangement = Arrangement.spacedBy(BAR_GAP)) {
                    Bar(barWidth)
                    Row(horizontalArrangement = Arrangement.spacedBy(NUMBERS_GAP)) {
                        Share()
                        Words(wordsLines, Modifier.weight(1f))
                    }
                }
            } else {
                // One line, so that the row is no higher than with two beside the bar, unless it would cut the time left.
                val isCut = remember(count, style, density, measurer) { measurer.widthOf(listOf(count), style, density) } > whole
                Column {
                    Row(horizontalArrangement = Arrangement.spacedBy(BAR_GAP)) {
                        Bar(barWidth)
                        Share()
                    }
                    Words(if (isCut) 2 else 1)
                }
            }
        }
    }
}

/** How wide these are beside each other, each in one line, in pixels. */
private fun TextMeasurer.widthOf(parts: List<AnnotatedString>, style: TextStyle, density: Density): Int =
    parts.sumOf { measure(it, style, softWrap = false, maxLines = 1, density = density).size.width } +
        with(density) { NUMBERS_GAP.roundToPx() } * (parts.size - 1).coerceAtLeast(0)

/** For the tests: it is only drawn. */
internal const val BAR_TAG = "bar"

/** How wide the bar of a row is, unless they are wide. */
private val BAR = 60.dp

/** Between the bar and what is after it. */
private val BAR_GAP = 6.dp

/** Between the percentage and what is after it. */
private val NUMBERS_GAP = 6.dp

/** Of what stands out in the line of the progress. */
private val marked: SpanStyle
    @Composable get() = SpanStyle(MaterialTheme.colorScheme.onSurface, fontWeight = FontWeight.SemiBold)

/** The same of the time left, in a color of its own once it is over. */
@Composable
private fun markedLeft(progress: ShownProgress): SpanStyle =
    if (progress.isOverdue) marked.copy(color = Tone.Late.shades.mark) else marked

/** "50%", unless the steps say it. */
@Composable
private fun shareOf(progress: ShownProgress): AnnotatedString? {
    if (progress.percent == null || progress.steps.isNotEmpty() && !progress.hasOwnShare) return null
    val text = percentText(progress.percent, progress.isGuess)
    return if (progress.isShareOld) AnnotatedString(text) else AnnotatedString(text, marked)
}

/** "2/4 · ~30 min", without what is not known. What the time left waits for is on the session's page. */
@Composable
private fun countAndLeft(progress: ShownProgress): AnnotatedString {
    val count = if (progress.total > 0) "${progress.done}/${progress.total}" else ""
    val left = leftText(progress).orEmpty()
    val text = listOf(count, left).filter { it.isNotEmpty() }.joinToString(" · ")
    val isMarked = left.isNotEmpty() && !progress.isLeftOld
    val mark = AnnotatedString.Range(markedLeft(progress), text.length - left.length, text.length)
    return AnnotatedString(text, if (isMarked) listOf(mark) else emptyList())
}

/** "50%" and [countAndLeft]. */
@Composable
private fun numbersOf(progress: ShownProgress): List<AnnotatedString> =
    listOfNotNull(shareOf(progress), countAndLeft(progress).takeIf { it.isNotEmpty() })

/**
 * How much the wide bars of a list of these [sessions] leave to the numbers beside them, in pixels, and 0 for a [look]
 * without such bars. It is worked out from all of them, as only those in sight have a row. It only grows while the
 * list is open, so that the bars do not jump back and forth as a time runs out.
 */
@Composable
internal fun widestNumbers(sessions: List<Session>, look: SessionLook, now: Instant): Int {
    if (!look.wideBars || look.progress != SessionLook.Progress.Numbers) return 0
    val style = MaterialTheme.typography.bodyMedium
    val density = LocalDensity.current
    val measurer = rememberTextMeasurer()
    val numbers = sessions.mapNotNull { it.lineOfProgress(look, now)?.takeIf { shown -> shown.hasBar } }.map { numbersOf(it) }.distinct()
    val needed = remember(numbers, style, density, measurer) {
        numbers.maxOfOrNull { measurer.widthOf(it, style, density) } ?: 0
    }
    val widest = remember(look, style, density) { intArrayOf(0) }
    widest[0] = maxOf(widest[0], needed)
    return widest[0]
}

/** How high the bars of a session's progress are, and the color of the steps that are done. */
internal enum class BarsLook(val height: Dp, val stepsUnder: Dp, val gap: Dp, val done: Tone) {
    /** Both fit in a line of text. */
    Row(height = 6.dp, stepsUnder = 3.dp, gap = 2.dp, done = Tone.Busy),

    /** There is more room, and the steps have the colors of the checklist under them. */
    Page(height = 10.dp, stepsUnder = 8.dp, gap = 6.dp, done = Tone.Good),

    /** Alone over the checklist, in the colors of the lists. */
    Tasks(height = 10.dp, stepsUnder = 8.dp, gap = 6.dp, done = Tone.Busy),
}

/**
 * A whole bar, or one with a piece for each step of its list, or the pieces under the whole one when it has a
 * share of its own. The pieces are gray when the list may be out of date.
 */
@Composable
internal fun ProgressBars(progress: ShownProgress, look: BarsLook, modifier: Modifier) =
    Column(modifier, verticalArrangement = Arrangement.spacedBy(look.gap)) {
        val hasWhole = progress.steps.isEmpty() || progress.hasOwnShare
        if (hasWhole && progress.percent != null) ProgressBar(progress.percent, progress.isShareOld, look, Modifier.fillMaxWidth())
        if (progress.steps.isNotEmpty()) {
            val height = if (hasWhole) look.stepsUnder else look.height
            StepsBar(progress.steps, progress.isOld, look.done, height, Modifier.fillMaxWidth(), progress.shares)
        }
    }

/** Only drawn: the percentage beside it says the same. */
@Composable
internal fun ProgressBar(percent: Int, isOld: Boolean, look: BarsLook, modifier: Modifier = Modifier) {
    val tone = if (isOld) Tone.Neutral else if (percent == 100) Tone.Good else Tone.Busy
    Box(modifier.height(look.height).clip(CircleShape).background(MaterialTheme.colorScheme.surfaceVariant)) {
        Box(Modifier.fillMaxHeight().fillMaxWidth(percent / 100f).background(tone.shades.mark))
    }
}

/** "~60%" is a guess. */
@Composable
internal fun percentText(percent: Int, isGuess: Boolean): String =
    stringResource(if (isGuess) R.string.percent_guess else R.string.percent, percent)

/** "~30 min left" of these [seconds] in [text], and only "+5 min" or "overdue" when none are left. */
@Composable
internal fun leftOf(seconds: Long, text: String = Texts.checksLeft(seconds)): String =
    if (seconds <= 0) text else stringResource(R.string.checks_left, text)

/**
 * "~30 min", ">30 min" when more may follow, or "∞ + 30 min" after a wait without a known end. As on the desktop
 * without "left", so that it fits beside the bar.
 */
internal fun leftText(progress: ShownProgress): String? = progress.secondsLeft?.let {
    when {
        progress.leftAfter.isNotEmpty() -> Texts.waitLeft(it)
        progress.secondsLeftFrom != null -> Texts.rangeLeft(progress.secondsLeftFrom, it)
        progress.isLeftAtLeast -> Texts.leastLeft(it)
        else -> Texts.checksLeft(it)
    }
}

/** The same where there is room, and for TalkBack: "~30 min left", or "overdue by 5 min". */
@Composable
internal fun leftSpoken(progress: ShownProgress): String? = progress.secondsLeft?.let {
    if (progress.isOverdue) Texts.overdue(it) else leftOf(it, leftText(progress).orEmpty())
}

/** [leftText] with what the work waits for: "∞ + 30 min after !123 merges". */
@Composable
internal fun leftWithWait(progress: ShownProgress, left: String? = leftText(progress)): String? = left?.let {
    if (progress.leftAfter.isEmpty()) it else stringResource(R.string.left_after, it, progress.leftAfter)
}

/**
 * "2/4 Share the database · 3 min", or "2/4 · ~30 min · Share the database · 3 min", without what is not
 * known. The time left has the style [marked] unless it is old.
 */
@Composable
internal fun progressText(progress: ShownProgress, now: Instant, marked: SpanStyle): AnnotatedString {
    val count = if (progress.total > 0) "${progress.done}/${progress.total}" else ""
    val left = leftText(progress)
    val text = listOf(count, leftWithWait(progress).orEmpty(), progress.step).filter { it.isNotEmpty() }.joinToString(if (left == null) " " else " · ")
    if (progress.isOld && !progress.isStepReported) return AnnotatedString(stringResource(R.string.step_out_of_date, text))
    val all = listOf(text, Texts.age(progress.since, now)).filter { it.isNotEmpty() }.joinToString(" · ")
    if (left == null || progress.isShareOld) return AnnotatedString(all)
    // Only the count is before it.
    val start = all.indexOf(left)
    return AnnotatedString(all, listOf(AnnotatedString.Range(marked, start, start + left.length)))
}

/** Where it is, but for what its groups say already, and how full its context is. */
@Composable
private fun Place(session: Session, list: ListLook) {
    if (list.pillsOf(session).isEmpty() && list.categoryOf(session) == null && list.look.tokensOf(session) == null) return
    BadgeLine { PlaceParts(session, list) }
}

@Composable
private fun PlaceParts(session: Session, list: ListLook) {
    for (pill in list.pillsOf(session)) Field.of(pill.level)?.let { FieldPill(it, pill.value, isIcon = pill.isIcon) }
    list.categoryOf(session)?.let { CategoryMark(it.name, it.color) }
    list.look.tokensOf(session)?.let { ContextSize(it) }
}

private fun ListLook.categoryOf(session: Session): SessionCategory? = session.category.takeIf { it.id != 0L && GroupLevel.Category !in group }

private fun SessionLook.tokensOf(session: Session): Tokens? = session.tokens?.takeIf { it.context > 0 && shows(it) }

private fun SessionLook.shows(tokens: Tokens): Boolean = when (context) {
    SessionLook.Context.Pie -> true
    SessionLook.Context.From80 -> toneOf(tokens) != Tone.Neutral
    SessionLook.Context.Hidden -> false
}

/** Of a time left in small text: one that is over stands out. */
@Composable
private fun leftColor(seconds: Long?): Color =
    if (seconds != null && seconds <= 0) Tone.Late.shades.mark else MaterialTheme.colorScheme.onSurfaceVariant

@Composable
internal fun SmallText(
    text: String,
    modifier: Modifier = Modifier,
    maxLines: Int = 1,
    color: Color = MaterialTheme.colorScheme.onSurfaceVariant,
) = Text(
    text,
    modifier,
    color = color,
    style = MaterialTheme.typography.bodySmall,
    maxLines = maxLines,
    overflow = TextOverflow.Ellipsis,
)

/** My own color, which can be any, so the name stands beside it and not on it. */
@Composable
internal fun CategoryMark(name: String, color: String) =
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
        Dot(colorFrom(color) ?: Tone.Neutral.shades.mark)
        SmallText(name)
    }

internal fun toneOf(tokens: Tokens): Tone {
    val percent = if (tokens.window > 0) tokens.context * 100 / tokens.window else 0
    return if (percent >= 90) Tone.Bad else if (percent >= 80) Tone.Attention else Tone.Neutral
}

/** A pie and its percentage. The tokens are in the details, and here only where the window is not known. */
@Composable
private fun ContextSize(tokens: Tokens) {
    val count = Texts.tokens(tokens.context)
    if (tokens.window <= 0) {
        val spoken = stringResource(R.string.context_spoken, count)
        return SmallText(count, Modifier.semantics { contentDescription = spoken })
    }
    val percent = Texts.percent(tokens.context, tokens.window)
    val spoken = stringResource(R.string.context_spoken, "$count · $percent")
    Row(
        Modifier.clearAndSetSemantics { contentDescription = spoken },
        horizontalArrangement = Arrangement.spacedBy(4.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Pie(tokens.context.toFloat() / tokens.window, toneOf(tokens))
        SmallText(percent)
    }
}

/** A line for each branch, or one for all of them. A summary of the pull requests is above them. */
@Composable
private fun BranchLines(session: Session, look: SessionLook, now: Instant) {
    if (look.pulls == SessionLook.Pulls.Summary) session.pullsSummary(now)?.let { PullsSummaryLine(it) }
    session.repoBrief(look, now)?.let { BriefLine(it, look, now) }
    val branches = session.branches(look, now) ?: return
    branches.lines.forEachIndexed { at, line ->
        BranchIconLine {
            BranchName(line)
            Forge(line, look, now)
            if (at == branches.lines.lastIndex && branches.more > 0) MoreBranches(branches.more, branches.problems)
        }
    }
}

/** "+5 more", or in red "+5 more, 1 with a problem". */
@Composable
private fun MoreBranches(more: Int, problems: Int) {
    val quiet = MaterialTheme.colorScheme.onSurfaceVariant
    val hasProblem = problems > 0
    val spoken =
        if (hasProblem) stringResource(R.string.branches_more_problems_spoken, more, problems) else stringResource(R.string.branches_more_spoken, more)
    SmallText(
        if (hasProblem) stringResource(R.string.branches_more_problems, more, problems) else stringResource(R.string.branches_more, more),
        Modifier.semantics { contentDescription = spoken },
        color = if (hasProblem) Tone.Bad.shades.mark else quiet,
    )
}

/** As high as a badge, which has 2 dp above and below its text. */
@Composable
private fun badgeHeight(): Dp = with(LocalDensity.current) { MaterialTheme.typography.labelMedium.lineHeight.toDp() } + 4.dp

@Composable
private fun BranchIconLine(content: @Composable () -> Unit) =
    IconLine(R.drawable.ic_branch, MaterialTheme.colorScheme.onSurfaceVariant, badgeHeight()) {
        BadgeLine(Modifier.weight(1f), content)
    }

/** "shop · search" */
@Composable
private fun BranchName(line: RepoLine) = SmallText(
    listOf(line.name, line.branch).filter { it.isNotEmpty() }.joinToString(" · "),
    Modifier.heightIn(min = badgeHeight()).wrapContentHeight().fadedIf(line.isFaded),
)

/** The name of a repository that the session is not busy with. What the forges say of it is not faded. */
internal fun Modifier.fadedIf(isFaded: Boolean): Modifier = if (isFaded) alpha(FADED) else this

private const val FADED = 0.6f

/** What hinders it is in its badge, as it is why its line comes first. */
@Composable
private fun PullWithChecks(pull: PullStatus, look: SessionLook, now: Instant) {
    val checks = pull.checks?.takeIf { pull.isOpen && look.shows(it) }
    // The checks beside it say themselves that one failed.
    val problem = pull.problem?.takeUnless { it == PullProblem.ChecksFailed && checks != null }
    if (problem == null) {
        PullBadge(pull)
    } else {
        val word = when (problem) {
            PullProblem.Conflict -> R.string.pull_conflict
            PullProblem.ChangesRequested -> R.string.review_changes
            PullProblem.ChecksFailed -> R.string.pull_checks_failing
        }
        Badge("#${pull.number} ${stringResource(word)}", toneOf(problem))
    }
    if (checks != null) ChecksBrief(checks, pull.polledAt, now)
}

/** The pull requests, the tags and the commit of a branch. */
@Composable
private fun Forge(line: RepoLine, look: SessionLook, now: Instant) {
    for (item in line.items(isInRow = true)) {
        when (item) {
            is ForgeItem.Pull -> PullWithChecks(item.pull, look, now)
            is ForgeItem.Tag -> {
                Badge(item.tag.name, toneOf(item.tag))
                item.tag.checks?.takeIf { look.shows(it) }?.let { ChecksBrief(it, item.tag.polledAt, now) }
            }
            is ForgeItem.Commit -> item.commit.checks?.takeIf { look.shows(it) }?.let { ChecksBrief(it, item.commit.polledAt, now) }
        }
    }
}

/** "shop · search  #12 open  3 passed  +2", or only one half of it. */
@Composable
private fun BriefLine(brief: RepoBrief, look: SessionLook, now: Instant) {
    val hasName = look.branches == SessionLook.Branches.OneLine
    val pull = brief.pull
    val status = brief.line.status
    // Without its name, a branch can have nothing left to show.
    if (!hasName && pull == null && brief.others == 0 && status?.tags.isNullOrEmpty() && !look.shows(status?.commit?.checks)) return
    BranchIconLine {
        if (hasName) BranchName(brief.line)
        when (look.pulls) {
            SessionLook.Pulls.Summary, SessionLook.Pulls.Hidden -> return@BranchIconLine
            SessionLook.Pulls.Problems -> if (pull != null) PullWithChecks(pull, look, now) else Forge(brief.line, look, now)
            SessionLook.Pulls.All, SessionLook.Pulls.ChecksUnlessPassed -> if (pull != null) {
                PullBadge(pull)
                pull.checks?.takeIf { pull.isOpen && look.shows(it) }?.let { ChecksBrief(it, pull.polledAt, now) }
            } else {
                status?.commit?.let { commit -> commit.checks?.takeIf { look.shows(it) }?.let { ChecksBrief(it, commit.polledAt, now) } }
            }
        }
        if (brief.others > 0) {
            val spoken = pluralStringResource(R.plurals.pull_others_spoken, brief.others, brief.others)
            SmallText(stringResource(R.string.pull_others, brief.others), Modifier.semantics { contentDescription = spoken })
        }
    }
}

/**
 * One bar for the checks of all, "82%" and "~3 min", then "3 open", "2 in conflict", "2 merged". The bar is
 * first, so that the bars of all rows are at one place, under those of the progress. TalkBack says all of
 * it, also what has no room.
 */
@Composable
private fun PullsSummaryLine(summary: PullsSummary) {
    val checks = summary.checks
    val left = summary.secondsLeft?.let { Texts.checksLeft(it) }
    val waits = summary.waits.map { waitText(it) to toneOf(it.kind) }
    val live = summary.live.map { groupText(it) to toneOf(it.first()) }
    val tags = summary.tags.map { it.name to toneOf(it) }
    val over = summary.over.map { groupText(it) to toneOf(it.first()) }
    val spoken = listOfNotNull(
        checks?.let { stringResource(R.string.checks_done_spoken, it.percentDone) },
        checks?.failed?.takeIf { it > 0 }?.let { stringResource(R.string.checks_failed, it) },
        summary.secondsLeft?.let { if (it <= 0) Texts.overdue(it) else leftOf(it) },
    ) + (live + waits + tags + over).map { it.first }
    IconLine(R.drawable.ic_pulls, MaterialTheme.colorScheme.onSurfaceVariant, badgeHeight()) {
        SummaryParts(Modifier.weight(1f).heightIn(min = badgeHeight()).clearAndSetSemantics { contentDescription = spoken.joinToString(", ") }) {
            if (checks != null) {
                ChecksBar(checks, Modifier.layoutId(SummaryPart.Bar).width(48.dp))
                Text(
                    percentText(checks.percentDone, isGuess = false),
                    Modifier.layoutId(SummaryPart.Percent),
                    color = MaterialTheme.colorScheme.onSurface,
                    fontWeight = FontWeight.SemiBold,
                    style = MaterialTheme.typography.bodySmall,
                )
            }
            if (left != null) SmallText(left, Modifier.layoutId(SummaryPart.TimeLeft), color = leftColor(summary.secondsLeft))
            summary.live.zip(live) { group, (text, tone) ->
                val isOpen = group.first().let { it.isOpen && !it.isDraft }
                Badge(text, tone, Modifier.layoutId(if (isOpen) SummaryPart.Open else SummaryPart.OtherLive))
            }
            summary.waits.zip(waits) { wait, (text, tone) -> SmallText(text, Modifier.layoutId(partOf(wait.kind)), color = tone.shades.mark) }
            for ((text, tone) in tags) Badge(text, tone, Modifier.layoutId(SummaryPart.Tag))
            for ((text, tone) in over) Badge(text, tone, Modifier.layoutId(SummaryPart.Over))
        }
    }
}

private fun partOf(wait: PullWait.Kind): SummaryPart = when (wait) {
    PullWait.Kind.Conflict -> SummaryPart.Conflict
    PullWait.Kind.ChecksFailed -> SummaryPart.ChecksFailed
    PullWait.Kind.ChangesRequested -> SummaryPart.ChangesRequested
    PullWait.Kind.Approved -> SummaryPart.Approved
    PullWait.Kind.Queue -> SummaryPart.Queue
}

/** One line of what has a [SummaryPart] as its layout ID, without what has no room ([SummaryPart.fitting]). */
@Composable
private fun SummaryParts(modifier: Modifier, content: @Composable () -> Unit) = Layout(content, modifier) { parts, constraints ->
    val gap = 6.dp.roundToPx()
    val boxes = parts.map { it.measure(Constraints()) }
    val fits = SummaryPart.fitting(parts.zip(boxes) { part, box -> part.layoutId as SummaryPart to box.width }, gap, constraints.maxWidth)
    val shown = boxes.filterIndexed { at, _ -> fits[at] }
    val height = maxOf(constraints.minHeight, shown.maxOfOrNull { it.height } ?: 0)
    layout(constraints.maxWidth, height) {
        var x = 0
        for (box in shown) {
            box.placeRelative(x, (height - box.height) / 2)
            x += box.width + gap
        }
    }
}

/** "3 open", or the number of a single one: "#8 closed". */
@Composable
private fun groupText(group: List<PullStatus>): String {
    val pull = group.first()
    if (group.size == 1) return pullText(pull)
    val text = when {
        pull.isOpen -> if (pull.isDraft) R.string.pulls_draft else R.string.pulls_open
        pull.state == "merged" -> R.string.pulls_merged
        pull.state == "closed" -> R.string.pulls_closed
        else -> R.string.pulls_unread
    }
    return stringResource(text, group.size)
}

/** "2 in conflict", or "conflict" of a single one. */
@Composable
private fun waitText(wait: PullWait): String {
    val count = wait.count
    return when (wait.kind) {
        PullWait.Kind.Conflict -> if (count == null) stringResource(R.string.pull_conflict) else stringResource(R.string.pulls_conflict, count)
        PullWait.Kind.ChecksFailed -> if (count == null) stringResource(R.string.pull_checks_failing) else stringResource(R.string.pulls_failing, count)
        PullWait.Kind.ChangesRequested -> if (count == null) stringResource(R.string.review_changes) else stringResource(R.string.pulls_changes, count)
        PullWait.Kind.Approved -> if (count == null) stringResource(R.string.review_approved) else stringResource(R.string.pulls_approved, count)
        PullWait.Kind.Queue -> if (count == null) queueText(wait.place, wait.secondsLeft) else stringResource(R.string.pulls_queue, count)
    }
}

/** "queue 2, ~8 min" */
@Composable
internal fun queueText(place: Int, secondsLeft: Long?): String =
    if (secondsLeft == null) stringResource(R.string.pull_queue, place) else stringResource(R.string.pull_queue_left, place, Texts.checksLeft(secondsLeft))

@Composable
private fun pullText(pull: PullStatus): String = "#${pull.number} ${pullStateText(pull)}"

@Composable
internal fun PullBadge(pull: PullStatus) = Badge(pullText(pull), toneOf(pull))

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
    val left = checks.secondsLeft(polledAt, now)
    val text = listOfNotNull(
        checks.failed.takeIf { it > 0 }?.let { stringResource(R.string.checks_failed, it) },
        checks.running.takeIf { it > 0 }?.let { stringResource(R.string.checks_running, it) },
        checks.queued.takeIf { it > 0 }?.let { stringResource(R.string.checks_queued, it) },
        left?.takeIf { it > 0 }?.let { leftOf(it) },
    ).ifEmpty { listOfNotNull(checks.passed.takeIf { it > 0 }?.let { stringResource(R.string.checks_passed, it) }) }
    if (text.isEmpty()) return
    val late = left?.takeIf { it <= 0 }
    Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
        ChecksBar(checks, Modifier.width(48.dp))
        SmallText(text.joinToString(", "))
        if (late != null) {
            val spoken = Modifier.semantics { contentDescription = Texts.overdue(late) }
            SmallText(Texts.checksLeft(late), spoken, color = leftColor(late))
        }
    }
}
