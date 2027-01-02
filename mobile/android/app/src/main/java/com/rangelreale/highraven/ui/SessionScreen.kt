package com.rangelreale.highraven.ui

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.pluralStringResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.rangelreale.highraven.OpenSession
import com.rangelreale.highraven.OpenSession.Found
import com.rangelreale.highraven.R
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.meaning.Checks
import com.rangelreale.highraven.meaning.ForgeItem
import com.rangelreale.highraven.meaning.LinkKind
import com.rangelreale.highraven.meaning.PILL_LEVELS
import com.rangelreale.highraven.meaning.Progress
import com.rangelreale.highraven.meaning.PullStatus
import com.rangelreale.highraven.meaning.RepoLine
import com.rangelreale.highraven.meaning.ReportSchedule
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionState
import com.rangelreale.highraven.meaning.ShownProgress
import com.rangelreale.highraven.meaning.Subagents
import com.rangelreale.highraven.meaning.SummarySource
import com.rangelreale.highraven.meaning.TagStatus
import com.rangelreale.highraven.meaning.Task
import com.rangelreale.highraven.meaning.TaskStatus
import com.rangelreale.highraven.meaning.Texts
import com.rangelreale.highraven.meaning.Timeline
import com.rangelreale.highraven.meaning.Tokens
import com.rangelreale.highraven.meaning.WorkTimes
import com.rangelreale.highraven.meaning.completed
import com.rangelreale.highraven.meaning.isLeftOut
import com.rangelreale.highraven.meaning.isSetAside
import com.rangelreale.highraven.meaning.items
import com.rangelreale.highraven.meaning.mayOpen
import com.rangelreale.highraven.meaning.progressSchedule
import com.rangelreale.highraven.meaning.repoLines
import com.rangelreale.highraven.meaning.queueLeft
import com.rangelreale.highraven.meaning.reportedLeft
import com.rangelreale.highraven.meaning.secondsLeft
import com.rangelreale.highraven.meaning.shownProgress
import com.rangelreale.highraven.meaning.tasksBar
import com.rangelreale.highraven.meaning.summarySchedule
import com.rangelreale.highraven.meaning.valueOf
import java.time.Duration
import java.time.Instant
import java.time.ZoneId

/** What the buttons of the details do. */
internal class SessionActions(
    val onBack: () -> Unit = {},
    val onLoadOlder: () -> Unit = {},
    val onTryAgain: () -> Unit = {},
    /** To the collector that the session is of. */
    val onShowCollector: () -> Unit = {},
)

/** Everything that is known of one session, as it goes on. */
@Composable
internal fun SessionScreen(
    state: BoardState,
    open: OpenSession,
    /** The name of the session's collector while another one shows. Null when it is not paired any more. */
    otherCollector: String?,
    actions: SessionActions,
    /** What stands between the board and the collector. */
    banner: @Composable () -> Unit = {},
    messages: SnackbarHostState = remember { SnackbarHostState() },
) = Page(
    stringResource(R.string.session),
    actions.onBack,
    messages,
    // One that the collector does not know has nothing to change.
    { open.session?.takeIf { open.found != Found.Unknown }?.let { SessionMenuButton(it) } },
) { modifier ->
    Column(modifier.fillMaxSize()) {
        banner()
        val session = open.session
        val name = state.collector?.name.orEmpty()
        when {
            open.found == Found.OtherCollector -> Elsewhere(otherCollector, actions)
            session != null -> {
                if (open.found == Found.Unknown) Note(stringResource(R.string.session_gone, name)) else ArchivedNote(session, state.isLive)
                Details(state, open, session, actions)
            }
            open.found == Found.Unknown ->
                Message(stringResource(R.string.session_unknown, name), stringResource(R.string.session_unknown_text))
            state.isLive || !state.isLoaded -> Message(stringResource(R.string.session_loading), null)
            else -> Message(stringResource(R.string.session_not_loaded, name), null)
        }
    }
}

@Composable
private fun Note(text: String) = Surface(Modifier.fillMaxWidth(), color = MaterialTheme.colorScheme.secondaryContainer) {
    Text(
        text,
        Modifier.padding(horizontal = 16.dp, vertical = 12.dp).semantics { liveRegion = LiveRegionMode.Polite },
        style = MaterialTheme.typography.bodyMedium,
    )
}

@Composable
private fun Message(title: String, text: String?, more: @Composable ColumnScope.() -> Unit = {}) = Reading {
    Text(
        title,
        Modifier.semantics {
            heading()
            liveRegion = LiveRegionMode.Polite
        },
        style = MaterialTheme.typography.titleLarge,
    )
    if (text != null) Explanation(text)
    more()
}

@Composable
private fun Elsewhere(name: String?, actions: SessionActions) {
    if (name == null) {
        Message(stringResource(R.string.session_not_paired), null)
    } else {
        Message(stringResource(R.string.session_elsewhere, name), stringResource(R.string.session_elsewhere_text)) {
            Button(actions.onShowCollector) { Text(stringResource(R.string.session_show_collector, name)) }
        }
    }
}

@Composable
private fun Details(state: BoardState, open: OpenSession, session: Session, actions: SessionActions) {
    val now = momentOf(state)
    val zone = ZoneId.systemDefault()
    val timeline = open.timeline
    // The last that the page knew of, also once it was seen.
    var news by remember(session.id) { mutableStateOf(session.unseenSince) }
    if (session.isUnseen && news != session.unseenSince) news = session.unseenSince
    val rows = remember(timeline, zone, open.look) { timeline?.rows(zone, open.look).orEmpty() }
    LazyColumn(Modifier.fillMaxSize(), contentPadding = PaddingValues(bottom = 24.dp)) {
        item("header") { Header(session, now) }
        item("ask") { Question(session, state.data.sessions, now) }
        session.reportToShow(now)?.let { progress -> item("progress") { Reported(session, progress, now) } }
        if (session.tasks.isNotEmpty()) item("tasks") { Tasks(session, now) }
        val subagents = Subagents.of(session, now)
        if (subagents.lines.isNotEmpty()) item("subagents") { SubagentList(session, subagents, state.isLive) }
        if (session.summary.isNotEmpty()) item("summary") { Summary(session, now) }
        val repos = session.repoLines
        if (repos.isNotEmpty()) item("repos") { Repositories(repos, now) }
        val times = if (open.receivedAt == null) session.times else session.timesAt(open.receivedAt, now)
        val days = timeline?.history?.days.orEmpty()
        if (!times.isEmpty || days.isNotEmpty()) item("times") { WorkingTime(times, timeline, now, zone) }
        session.tokens?.let { tokens -> item("tokens") { TokenUse(tokens, Texts.cache(session, now, zone)) } }
        item("about") { About(session, news, now) }
        item("timeline") { SectionTitle(stringResource(R.string.timeline)) }
        timelineRows(rows, now, zone)
        item("end") { TimelineEnd(state, open, actions, now) }
    }
}

@Composable
private fun Header(session: Session, now: Instant) {
    Column(Modifier.padding(horizontal = 16.dp, vertical = 8.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
        SelectionContainer {
            Text(
                titleOf(session),
                Modifier.semantics { heading() },
                fontWeight = FontWeight.Bold,
                style = MaterialTheme.typography.headlineSmall,
            )
        }
        val since = sinceText(session.stateSince, now)
        val background = Texts.background(session.subagents, session.waitPr, session.background)
        BadgeLine {
            StatusBadge(session)
            // What its agent reported, for one that I set aside.
            if (session.isSetAside) Badge(Texts.state(session), if (session.isLeftOut) Tone.Neutral else toneOf(session.state))
            if (since.isNotEmpty()) SmallText(since, maxLines = 3)
            if (session.state == SessionState.Background && background.isNotEmpty()) SmallText(background, maxLines = 3)
            AttentionBadges(session)
            if (session.category.id != 0L) CategoryMark(session.category.name, session.category.color)
        }
        AttentionOnPage(session, now)
        // All of them, whatever the layout of the lists leaves out.
        BadgeLine {
            for (level in PILL_LEVELS) Field.of(level)?.let { FieldPill(it, valueOf(level, session)) }
        }
        ChangeUnderWay(session)
        // How its work stands is no part of the status, so only what it left is said here.
        session.work?.takeIf { it.isLeft }?.let { troubleText(it) }?.let { Text(it, style = MaterialTheme.typography.bodyMedium) }
        if (session.isStuck) {
            val text = session.lastEventAt?.let { stringResource(R.string.stuck_since, momentText(it, now)) }
                ?: stringResource(R.string.stuck_text)
            Text(text, style = MaterialTheme.typography.bodyMedium)
        }
    }
}

/** A part of the details, with its name above it. */
@Composable
private fun Section(title: String, content: @Composable ColumnScope.() -> Unit) = Column {
    SectionTitle(title)
    Card(
        Modifier.fillMaxWidth().padding(horizontal = 12.dp),
        colors = CardDefaults.cardColors(MaterialTheme.colorScheme.surfaceContainer),
    ) {
        Column(Modifier.padding(horizontal = 16.dp, vertical = 12.dp), verticalArrangement = Arrangement.spacedBy(8.dp), content = content)
    }
}

/** What it asks, in full, or why it stopped, and where it can be answered: never here. */
@Composable
private fun Question(session: Session, others: Collection<Session>, now: Instant) {
    val links = LocalLinks.current
    val page = session.open.web
    val ask = askText(session, now)
    if (ask == null) {
        // It can be opened at any time, not only for a question.
        if (page.isNotEmpty()) {
            Column(Modifier.padding(horizontal = 16.dp)) { OpenButton(openText(session, others)) { links?.openSession(session) } }
        }
        return
    }
    val title = when {
        session.isSetAside -> R.string.ask_aside
        session.state == SessionState.Error -> R.string.ask_error
        session.asksMeanwhile -> R.string.ask_meanwhile
        session.mayNeedInput -> R.string.ask_may_wait
        session.needsApproval -> R.string.ask_approval
        else -> R.string.ask_waits
    }
    Section(stringResource(title)) {
        SelectionContainer { Text(ask, style = MaterialTheme.typography.bodyLarge) }
        for (answer in answersOf(session)) Text("• $answer", style = MaterialTheme.typography.bodyMedium)
        if (session.mayNeedInput) SmallText(guessText(session, now), maxLines = Int.MAX_VALUE)
        if (session.isLeftOut) {
            SmallText(stringResource(if (session.isSetAside) R.string.ask_aside_text else R.string.ask_left_out), maxLines = Int.MAX_VALUE)
        }
        if (session.asksMeanwhile) SmallText(stringResource(R.string.ask_can_wait), maxLines = Int.MAX_VALUE)
        when {
            page.isNotEmpty() -> OpenButton(openText(session, others)) { links?.openSession(session) }
            else -> {
                SmallText(stringResource(R.string.ask_answer_there), maxLines = Int.MAX_VALUE)
                if (session.agent == "claude") SmallText(stringResource(R.string.open_how_claude), maxLines = Int.MAX_VALUE)
            }
        }
    }
}

@Composable
private fun guessText(session: Session, now: Instant): String {
    val event = session.stateEventAt ?: return stringResource(R.string.guess)
    val since = session.stateSince ?: return stringResource(R.string.guess)
    // The names are the agent's own, so they stand as they are.
    val what = listOf(session.stateEvent, session.needs?.tool.orEmpty()).filter { it.isNotEmpty() }.joinToString(" ")
    return stringResource(
        R.string.guess_why,
        what.ifEmpty { stringResource(R.string.guess_tool) },
        momentText(event, now),
        Texts.silence(Duration.between(event, since).seconds),
    )
}

/** "The next report is due in ~5 min. The reports end at 16:40.", by the words for one that is due, that comes, and for the end. */
@Composable
private fun scheduleText(schedule: ReportSchedule, isDue: Int, comes: Int, ends: Int, now: Instant): String = listOfNotNull(
    schedule.due?.let {
        if (now >= it) stringResource(isDue) else stringResource(comes, Texts.checksLeft(Duration.between(now, it).seconds.coerceAtLeast(1)))
    },
    schedule.ends?.let { stringResource(ends, momentText(it, now)) },
).joinToString(" ")

/** What the session said when it was asked how far it is. */
@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun Reported(session: Session, progress: Progress, now: Instant) {
    val isOld = session.isProgressOutdated(now)
    val shown = session.shownProgress(now)
    // Another count than that of the tasks, which stand below, is only in the note.
    val hasCount = progress.total > 0 && !session.reportsAnotherCount
    val count = stringResource(R.string.progress_count, progress.done, progress.total)
    val known = shown?.takeIf { it.hasReport } ?: session.reportedLeft(now).let {
        ShownProgress(ShownProgress.Source.Report, secondsLeft = it, leftAfter = if (it == null) "" else progress.after)
    }
    // What I look for first, so they are large.
    val numbers = listOfNotNull(
        progress.percent?.let { percentText(it, progress.isGuess) },
        leftSpoken(known),
    )
    Section(if (hasCount) stringResource(R.string.progress_title, count) else stringResource(R.string.progress)) {
        if (numbers.isNotEmpty()) {
            FlowRow(horizontalArrangement = Arrangement.spacedBy(16.dp)) {
                numbers.forEach {
                    val isLate = known.isOverdue && it === numbers.last()
                    Text(
                        it,
                        color = when {
                            isLate -> Tone.Late.shades.mark
                            isOld -> MaterialTheme.colorScheme.onSurfaceVariant
                            else -> MaterialTheme.colorScheme.onSurface
                        },
                        fontWeight = FontWeight.SemiBold,
                        style = MaterialTheme.typography.titleLarge,
                    )
                }
            }
        }
        if (shown != null && (shown.hasReport || shown.steps.isNotEmpty())) {
            ProgressBars(shown, BarsLook.Page, Modifier.fillMaxWidth())
        } else if (progress.percent != null) {
            ProgressBar(progress.percent, isOld, BarsLook.Page, Modifier.fillMaxWidth())
        }
        if (known.leftAfter.isNotEmpty()) {
            Text(stringResource(R.string.left_starts, known.leftAfter), style = MaterialTheme.typography.bodyMedium)
        }
        val said = listOf(R.string.progress_goal to progress.goal, R.string.progress_now to progress.now, R.string.progress_next to progress.next)
        said.filter { (_, text) -> text.isNotEmpty() }.forEach { (label, text) ->
            Text(stringResource(label, text), style = MaterialTheme.typography.bodyMedium)
        }
        progress.steps.forEach { TaskLine(it, isWorking = !isOld, mayBeOver = isOld, now) }
        val notes = listOfNotNull(
            session.progressAt?.let {
                if (isJustNow(it, now)) stringResource(R.string.progress_reported_now) else stringResource(R.string.progress_reported, Texts.age(it, now))
            },
            if (progress.isGuess) stringResource(R.string.progress_guess) else null,
            if (session.reportsAnotherCount) stringResource(R.string.progress_counted, progress.done, progress.total) else null,
            if (session.wasAskedSinceReport) stringResource(R.string.progress_outdated) else null,
            session.progressSchedule(now)?.let {
                scheduleText(it, R.string.progress_next_due, R.string.progress_next_in, R.string.progress_ends, now)
            },
        )
        SmallText(notes.joinToString(" "), maxLines = Int.MAX_VALUE)
    }
}

@Composable
private fun Tasks(session: Session, now: Instant) {
    val title = if (session.tasksMayBeOutOfDate) R.string.tasks_title_old else R.string.tasks_title
    Section(stringResource(title, session.tasks.completed, session.tasks.size)) {
        session.tasksBar(now)?.let { ProgressBars(it, BarsLook.Tasks, Modifier.fillMaxWidth().padding(bottom = 4.dp)) }
        session.tasks.forEach { TaskLine(it, isWorking = session.state == SessionState.Working, session.tasksMayBeOutOfDate, now) }
        val notes = listOfNotNull(
            if (session.tasksMayBeOutOfDate) stringResource(R.string.tasks_out_of_date, momentText(session.compactedAt, now)) else null,
            session.tasksAt?.let { tasksAgeText(it, session.tasksConfirmedAt, now) },
            session.listLeft(now)?.let {
                val range = Texts.rangeLeft(it.least, it.most)
                stringResource(if (range.startsWith("<")) R.string.tasks_left_within else R.string.tasks_left, range.drop(1))
            },
        )
        if (notes.isNotEmpty()) SmallText(notes.joinToString(" "), maxLines = Int.MAX_VALUE)
    }
}

/** When the agent last changed its list, and last sent it again as it was. */
@Composable
private fun tasksAgeText(updatedAt: Instant, confirmedAt: Instant?, now: Instant): String {
    val updated = Texts.age(updatedAt, now)
    val confirmed = Texts.age(confirmedAt, now)
    return when {
        isJustNow(updatedAt, now) -> stringResource(R.string.tasks_updated_now)
        confirmedAt == null || confirmed == updated -> stringResource(R.string.tasks_updated, updated)
        isJustNow(confirmedAt, now) -> stringResource(R.string.tasks_confirmed_now, updated)
        else -> stringResource(R.string.tasks_confirmed, updated, confirmed)
    }
}

@Composable
private fun TaskLine(task: Task, isWorking: Boolean, mayBeOver: Boolean, now: Instant) {
    val spoken = stringResource(
        when (task.status) {
            TaskStatus.Completed -> R.string.task_done
            TaskStatus.Failed -> R.string.task_failed
            TaskStatus.InProgress -> R.string.task_current
            TaskStatus.Pending -> R.string.task_pending
        },
        task.text,
    )
    val isCurrent = task.status == TaskStatus.InProgress
    Row(horizontalArrangement = Arrangement.spacedBy(10.dp), verticalAlignment = Alignment.CenterVertically) {
        val mark = Modifier.size(18.dp)
        fun tint(tone: Tone) = if (mayBeOver) Tone.Neutral else tone
        when (task.status) {
            TaskStatus.Completed -> Icon(painterResource(R.drawable.ic_done), null, mark, tint(Tone.Good).shades.mark)
            TaskStatus.Failed -> Icon(painterResource(R.drawable.ic_clear), null, mark, tint(Tone.Bad).shades.mark)
            else -> Dot(
                tint(if (isCurrent && isWorking) Tone.Busy else Tone.Neutral).shades.mark,
                Modifier.padding(4.dp),
                isOutline = !isCurrent,
            )
        }
        Text(
            task.text,
            Modifier.weight(1f).semantics { contentDescription = spoken },
            color = if (isCurrent || task.status == TaskStatus.Pending) Color.Unspecified else MaterialTheme.colorScheme.onSurfaceVariant,
            style = MaterialTheme.typography.bodyMedium,
            fontWeight = if (isCurrent && !mayBeOver) FontWeight.SemiBold else null,
        )
        if (isCurrent && isWorking && task.startedAt != null) SmallText(Texts.age(task.startedAt, now))
    }
}

// So that there is still room for the text.
private const val DEEPEST = 4

/** Who works for the session, each under the one that started it. */
@Composable
private fun SubagentList(session: Session, subagents: Subagents, isLive: Boolean) {
    val running = session.subagents
    Section(if (running == 0) stringResource(R.string.subagents) else pluralStringResource(R.plurals.subagents_running, running, running)) {
        subagents.lines.forEach { SubagentLine(it, isLive) }
        if (subagents.others > 0) {
            SmallText(pluralStringResource(R.plurals.subagents_others, subagents.others, subagents.others), maxLines = Int.MAX_VALUE)
        }
    }
}

@Composable
private fun SubagentLine(line: Subagents.Line, isLive: Boolean) {
    val state = when {
        line.asks -> R.string.subagent_asks
        line.isOver -> R.string.subagent_ended
        else -> R.string.subagent_runs
    }
    val tone = when {
        line.asks -> Tone.Attention
        line.isOver || !isLive -> Tone.Neutral
        else -> Tone.Busy
    }
    val spoken = listOf(stringResource(state, line.name), line.about).filter { it.isNotEmpty() }.joinToString(", ")
    Row(
        Modifier
            .fillMaxWidth()
            .padding(start = 16.dp * line.depth.coerceAtMost(DEEPEST))
            .clearAndSetSemantics { contentDescription = spoken },
        horizontalArrangement = Arrangement.spacedBy(10.dp),
    ) {
        Dot(tone.shades.mark, Modifier.padding(vertical = 6.dp))
        Column(Modifier.weight(1f)) {
            Text(
                line.name,
                color = if (line.isOver) MaterialTheme.colorScheme.onSurfaceVariant else Color.Unspecified,
                style = MaterialTheme.typography.bodyMedium,
            )
            if (line.about.isNotEmpty()) SmallText(line.about, maxLines = 2)
        }
    }
}

@Composable
private fun Summary(session: Session, now: Instant) = Section(stringResource(R.string.summary)) {
    SelectionContainer { Text(session.summary, style = MaterialTheme.typography.bodyLarge) }
    val notes = listOfNotNull(
        momentText(session.summaryAt, now).takeIf { it.isNotEmpty() },
        if (session.summarySource == SummarySource.Manual) stringResource(R.string.summary_on_request) else null,
        if (session.isSummaryOutdated) stringResource(R.string.summary_outdated) else null,
    )
    if (notes.isNotEmpty()) SmallText(notes.joinToString(" · "), maxLines = 3)
    session.summarySchedule(now)?.let {
        SmallText(scheduleText(it, R.string.summary_next_due, R.string.summary_next_in, R.string.summary_ends, now), maxLines = Int.MAX_VALUE)
    }
}

@Composable
private fun Repositories(repos: List<RepoLine>, now: Instant) = Section(stringResource(R.string.repositories)) {
    repos.forEachIndexed { index, line ->
        if (index > 0) HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
        Repository(line, now)
    }
}

@Composable
private fun Repository(line: RepoLine, now: Instant) {
    Column(Modifier.fadedIf(line.isFaded), verticalArrangement = Arrangement.spacedBy(2.dp)) {
        Text(line.name, style = MaterialTheme.typography.titleSmall)
        val status = when (line.status?.status) {
            "not_pushed" -> stringResource(R.string.not_pushed)
            "no_access" -> stringResource(R.string.no_access)
            "token_failing" -> stringResource(R.string.token_rejected)
            else -> ""
        }
        val where = listOf(line.repo, line.dir, line.branch, status).filter { it.isNotEmpty() }
        if (where.isNotEmpty()) SelectionContainer { SmallText(where.joinToString(" · "), maxLines = 4) }
    }
    for (item in line.items(isInRow = false)) {
        when (item) {
            is ForgeItem.Pull -> Pull(item.pull, now)
            is ForgeItem.Tag -> Tag(item.tag, now)
            is ForgeItem.Commit -> item.commit.checks?.let {
                SmallText(stringResource(R.string.commit_checks))
                ChecksInFull(it, item.commit.polledAt, now)
            }
        }
    }
}

/** Something with a page of its own. One that may not be opened shows all the same. */
@Composable
private fun Linked(kind: LinkKind, link: String, content: @Composable ColumnScope.() -> Unit) {
    val links = LocalLinks.current
    val mayOpen = mayOpen(kind, link)
    val label = stringResource(R.string.open_browser)
    Row(
        Modifier
            .fillMaxWidth()
            .then(if (mayOpen) Modifier.clickable(onClickLabel = label) { links?.open(kind, link) } else Modifier)
            .heightIn(min = 48.dp)
            .padding(vertical = 4.dp),
        horizontalArrangement = Arrangement.spacedBy(8.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(4.dp), content = content)
        if (mayOpen) {
            Icon(painterResource(R.drawable.ic_open), null, Modifier.size(20.dp), MaterialTheme.colorScheme.onSurfaceVariant)
        }
    }
}

@Composable
private fun Pull(pull: PullStatus, now: Instant) {
    Linked(LinkKind.PullRequest, pull.url) {
        if (pull.title.isNotEmpty()) Text(pull.title, style = MaterialTheme.typography.bodyMedium)
        BadgeLine {
            PullBadge(pull)
            if (pull.isOpen) {
                when (pull.review) {
                    "approved" -> Badge(stringResource(R.string.review_approved), Tone.Good, form = BadgeForm.Outlined)
                    "changes_requested" -> Badge(stringResource(R.string.review_changes), Tone.Attention, form = BadgeForm.Outlined)
                    "review_required" -> Badge(stringResource(R.string.review_required), Tone.Neutral, form = BadgeForm.Outlined)
                }
                if (pull.mergeable == "conflicting") Badge(stringResource(R.string.pull_conflict), Tone.Bad, form = BadgeForm.Outlined)
                if (pull.mergeQueue > 0) {
                    Badge(queueText(pull.mergeQueue, pull.queueLeft(now)), Tone.Busy, form = BadgeForm.Outlined)
                }
                if (pull.isUnpushed) Badge(stringResource(R.string.pull_unpushed), Tone.Neutral, form = BadgeForm.Outlined)
            }
        }
    }
    if (pull.isOpen && pull.checks != null) ChecksInFull(pull.checks, pull.polledAt, now)
}

@Composable
private fun Tag(tag: TagStatus, now: Instant) {
    Linked(LinkKind.Tag, tag.url) {
        BadgeLine {
            Badge(stringResource(R.string.tag_name, tag.name), toneOf(tag))
            when {
                tag.status == "not_pushed" -> SmallText(stringResource(R.string.not_pushed))
                tag.status == "no_access" -> SmallText(stringResource(R.string.no_access))
                tag.checks == null -> SmallText(stringResource(R.string.tag_no_checks))
            }
        }
    }
    if (tag.checks != null) ChecksInFull(tag.checks, tag.polledAt, now)
}

/** Each count, and the failed ones by their name, which open in the browser. */
@Composable
private fun ChecksInFull(checks: Checks, polledAt: Instant?, now: Instant) {
    val counts = listOf(
        R.string.checks_passed to checks.passed,
        R.string.checks_failed to checks.failed,
        R.string.checks_running to checks.running,
        R.string.checks_queued to checks.queued,
        R.string.checks_skipped to checks.skipped,
    ).filter { it.second > 0 }.map { (text, count) -> stringResource(text, count) }
    if (counts.isEmpty()) return
    val left = checks.secondsLeft(polledAt, now)?.let { if (it <= 0) Texts.overdue(it) else leftOf(it) }
    ChecksBar(checks, Modifier.fillMaxWidth())
    SmallText((counts + listOfNotNull(left)).joinToString(", "), maxLines = 3)
    checks.failing.forEach { failing ->
        Linked(LinkKind.Check, failing.url) {
            Text(
                stringResource(R.string.check_failed, failing.name.ifEmpty { stringResource(R.string.check_no_name) }),
                style = MaterialTheme.typography.bodyMedium,
            )
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun Numbers(numbers: List<Triple<String, String, Color?>>) = FlowRow(
    Modifier.fillMaxWidth(),
    horizontalArrangement = Arrangement.spacedBy(24.dp),
    verticalArrangement = Arrangement.spacedBy(8.dp),
) {
    numbers.forEach { (name, number, color) ->
        Column(Modifier.semantics(mergeDescendants = true) {}) {
            Text(number, style = MaterialTheme.typography.titleMedium)
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
                if (color != null) Dot(color)
                SmallText(name)
            }
        }
    }
}

// As many as anyone reads on a phone.
private const val MOST_DAYS = 14

@Composable
private fun WorkingTime(times: WorkTimes, timeline: Timeline?, now: Instant, zone: ZoneId) = Section(stringResource(R.string.working_time)) {
    val parts = listOf(
        Triple(R.string.time_working, times.worked, Tone.Busy.shades.mark),
        Triple(R.string.time_waiting, times.waiting, Tone.Attention.shades.mark),
        Triple(R.string.time_idle, times.idle, Tone.Neutral.shades.mark),
    )
    Numbers(parts.map { (name, seconds, color) -> Triple(stringResource(name), Texts.duration(seconds), color) })
    PartsBar(parts.map { it.third to it.second }, Modifier.fillMaxWidth())
    val days = timeline?.history?.days.orEmpty()
    // Of one day the total says the same.
    if (days.size >= 2) {
        HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
        val today = now.atZone(zone).toLocalDate()
        days.take(MOST_DAYS).forEach { (day, its) ->
            Column(Modifier.semantics(mergeDescendants = true) {}) {
                Text(Texts.day(day, today), style = MaterialTheme.typography.bodyMedium)
                SmallText(
                    stringResource(R.string.time_day, Texts.duration(its.worked), Texts.duration(its.waiting), Texts.duration(its.idle)),
                    maxLines = 3,
                )
            }
        }
    }
}

@Composable
private fun TokenUse(tokens: Tokens, cache: String) = Section(stringResource(R.string.tokens)) {
    val context = Texts.tokens(tokens.context)
    if (tokens.window > 0) {
        Text(
            stringResource(
                R.string.tokens_context_of,
                context,
                Texts.tokens(tokens.window),
                Texts.percent(tokens.context, tokens.window),
            ),
            style = MaterialTheme.typography.bodyMedium,
        )
        val tone = toneOf(tokens)
        Meter(tokens.context.toFloat() / tokens.window, if (tone == Tone.Neutral) Tone.Busy else tone)
    } else {
        Text(stringResource(R.string.tokens_context, context), style = MaterialTheme.typography.bodyMedium)
    }
    SmallText(stringResource(R.string.tokens_so_far), maxLines = 2)
    Numbers(
        listOf(
            R.string.tokens_input to tokens.input,
            R.string.tokens_cache_writes to tokens.cacheWrite,
            R.string.tokens_cache_reads to tokens.cacheRead,
            R.string.tokens_output to tokens.output,
        ).map { (name, count) -> Triple(stringResource(name), Texts.tokens(count), null) },
    )
    if (cache.isNotEmpty()) SmallText(cache, maxLines = Int.MAX_VALUE)
}

@Composable
private fun About(session: Session, news: Instant?, now: Instant) = Section(stringResource(R.string.about)) {
    if (session.isRenamed) Fact(R.string.about_original_title, originalTitleOf(session))
    Fact(R.string.about_project, session.project)
    Fact(R.string.about_machine, session.machine)
    Fact(R.string.about_account, session.account)
    Fact(R.string.about_category, categoryText(session))
    Fact(R.string.about_folder, session.cwd)
    Fact(R.string.about_agent, "${Texts.agent(session.agent)} ${session.agentVersion}".trim())
    Fact(R.string.about_model, session.tokens?.let(Texts::model).orEmpty())
    if (session.unreadable.isNotEmpty()) {
        val names = session.unreadable.map { name -> unreadableName(name)?.let { stringResource(it) } ?: name }
        Fact(R.string.about_unreadable, stringResource(R.string.about_unreadable_text, names.joinToString(", "), Texts.agent(session.agent)))
    }
    val choices = LocalAttention.current
    session.attention?.let { Fact(Texts.level(choices, it.level), choices.levelOf(it)?.about.orEmpty()) }
    for (id in session.switches) Fact(Texts.switchName(choices, id), choices.switchOf(id)?.about.orEmpty())
    Fact(R.string.about_started, momentText(session.startedAt, now))
    Fact(R.string.about_last_activity, momentText(session.lastEventAt, now))
    if (news != null) News(news, isOver = !session.isUnseen, now)
}

/** What the badge "New" in its row says. It goes soon after the page was opened, and leaves its place empty, so that nothing moves. */
@Composable
private fun News(since: Instant, isOver: Boolean, now: Instant) {
    Column(if (isOver) Modifier.alpha(0f).clearAndSetSemantics {} else Modifier) {
        SmallText(stringResource(R.string.about_news))
        Text(Texts.unseen(since, now, ZoneId.systemDefault()), style = MaterialTheme.typography.bodyMedium)
    }
}

/** The names of docs/protocol.md. One of a newer watcher shows as it is. */
private fun unreadableName(name: String): Int? = when (name) {
    "tool_calls" -> R.string.unreadable_tools
    "task_list" -> R.string.unreadable_tasks
    "question" -> R.string.unreadable_questions
    "pull_requests" -> R.string.unreadable_pulls
    "app_link" -> R.string.unreadable_app
    "remote_link" -> R.string.unreadable_remote
    "tokens" -> R.string.unreadable_tokens
    "steps" -> R.string.unreadable_steps
    "account" -> R.string.unreadable_account
    else -> null
}

@Composable
private fun Fact(name: Int, value: String) = Fact(stringResource(name), value)

@Composable
private fun Fact(name: String, value: String) {
    if (value.isEmpty()) return
    Column {
        SmallText(name)
        SelectionContainer { Text(value, style = MaterialTheme.typography.bodyMedium) }
    }
}

/** What comes after the last entry: more of them, or why there are none. */
@Composable
private fun TimelineEnd(state: BoardState, open: OpenSession, actions: SessionActions, now: Instant) {
    val timeline = open.timeline
    val text = when {
        open.timelineFailed && state.isLive -> stringResource(R.string.timeline_failed)
        timeline == null && !state.isLive -> stringResource(R.string.timeline_offline, state.collector?.name.orEmpty())
        timeline == null && open.found == Found.Unknown -> null
        timeline == null || open.isLoadingOlder -> stringResource(R.string.session_loading)
        timeline.isCut -> timeline.history.page.logStart?.let { stringResource(R.string.timeline_cut, momentText(it, now)) }
            ?: stringResource(R.string.timeline_cut_unknown)
        timeline.entries.isEmpty() -> stringResource(R.string.timeline_empty)
        else -> null
    }
    Column(Modifier.padding(horizontal = 16.dp, vertical = 4.dp)) {
        if (text != null) SmallText(text, maxLines = Int.MAX_VALUE)
        if (state.isLive && open.timelineFailed) {
            QuietButton(stringResource(R.string.timeline_again), actions.onTryAgain)
        } else if (state.isLive && !timeline?.more.isNullOrEmpty() && !open.isLoadingOlder) {
            QuietButton(stringResource(R.string.timeline_older), actions.onLoadOlder)
        }
    }
}
