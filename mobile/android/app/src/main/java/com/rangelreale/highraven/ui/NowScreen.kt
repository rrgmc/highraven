package com.rangelreale.highraven.ui

import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.FilledTonalButton
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.pluralStringResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.rangelreale.highraven.R
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.meaning.LinkKind
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionSearch
import com.rangelreale.highraven.meaning.SessionState
import com.rangelreale.highraven.meaning.StatusKind
import com.rangelreale.highraven.meaning.Texts
import com.rangelreale.highraven.meaning.mayOpen
import com.rangelreale.highraven.meaning.nowListOf
import com.rangelreale.highraven.meaning.shownProgress
import com.rangelreale.highraven.meaning.waitsSince
import java.time.Instant

/** Does anything wait for me? What depends on me as cards, then the rest in short rows. */
@Composable
internal fun NowScreen(state: BoardState, search: SessionSearch, onOpen: (Session) -> Unit, modifier: Modifier = Modifier) {
    val now = momentOf(state)
    val sessions = state.data.sessions
    val newest = remember(sessions, search) { nowListOf(sessions.filter(search::matches)) }
    val list = rememberLazyListState()
    val isTouched = remember { mutableStateOf(false) }
    // A card does not move under the finger, and neither does what it says.
    val shown = heldWhile(isTouched.value || list.isScrollInProgress, newest)
    var showsIdle by rememberSaveable { mutableStateOf(false) }
    val hasOthers = shown.working.isNotEmpty() || shown.toFinish.isNotEmpty() || shown.idle.isNotEmpty()

    LazyColumn(modifier.fillMaxSize().watchTouch(isTouched), list, PaddingValues(bottom = 16.dp)) {
        // The list keeps its first line where it is. Were that a card, a new one above it would not be seen.
        item("top") { Spacer(Modifier.height(4.dp)) }
        if (shown.dependOnMe.isNotEmpty()) {
            item("h:mine") {
                SectionTitle(pluralStringResource(R.plurals.depend_on_you, shown.dependOnMe.size, shown.dependOnMe.size), isLarge = true)
            }
            items(shown.dependOnMe, { "s:" + it.id }, { "card" }) { session ->
                SessionCard(session, sessions, now, { onOpen(session) }, Modifier.animateItem())
            }
        } else {
            item("h:none") { NothingDepends(state, search, now, hasOthers = hasOthers) }
        }
        if (shown.working.isNotEmpty()) {
            item("h:working") { SectionTitle(stringResource(R.string.now_working, shown.working.size)) }
            items(shown.working, { "s:" + it.id }, { "row" }) { session ->
                ShortRow(session, { onOpen(session) }, Modifier.animateItem()) { workingText(session, now) }
            }
        }
        if (shown.toFinish.isNotEmpty()) {
            item("h:finish") { SectionTitle(stringResource(R.string.now_to_finish, shown.toFinish.size)) }
            items(shown.toFinish, { "s:" + it.id }, { "row" }) { session ->
                ShortRow(session, { onOpen(session) }, Modifier.animateItem()) { finishText(session, now) }
            }
        }
        if (shown.idle.isNotEmpty()) {
            // What was searched for is not hidden.
            val isUnfolded = showsIdle || !search.isEmpty
            item("h:idle") { IdleTitle(shown.idle.size, isUnfolded, canFold = search.isEmpty) { showsIdle = !showsIdle } }
            if (isUnfolded) {
                items(shown.idle, { "s:" + it.id }, { "row" }) { session ->
                    ShortRow(session, { onOpen(session) }, Modifier.animateItem()) { idleText(session, now) }
                }
            }
        }
    }
}

@Composable
internal fun SectionTitle(text: String, modifier: Modifier = Modifier, isLarge: Boolean = false) = Text(
    text,
    modifier.fillMaxWidth().padding(start = 16.dp, end = 16.dp, top = 16.dp, bottom = 8.dp).semantics { heading() },
    style = if (isLarge) MaterialTheme.typography.headlineSmall else MaterialTheme.typography.titleMedium,
)

/** Said only when it is so: with an old copy, "nothing" would be a guess. */
@Composable
private fun NothingDepends(state: BoardState, search: SessionSearch, now: Instant, hasOthers: Boolean) {
    val (title, text) = when {
        !search.isEmpty && hasOthers -> stringResource(R.string.search_nothing_depends, search.text) to null
        !search.isEmpty -> stringResource(R.string.search_nothing, search.text) to stringResource(R.string.search_nothing_now)
        !state.isLive -> stringResource(R.string.nothing_depended, momentText(state.dataAt, LocalClock.current())) to null
        hasOthers -> stringResource(R.string.nothing_depends) to null
        else -> stringResource(R.string.nothing_depends) to stringResource(R.string.nothing_runs)
    }
    Column(Modifier.padding(horizontal = 16.dp, vertical = 16.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
        Text(title, Modifier.semantics { heading() }, style = MaterialTheme.typography.titleLarge)
        if (text != null) Text(text, color = MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodyMedium)
    }
}

@Composable
internal fun SessionCard(session: Session, others: Collection<Session>, now: Instant, onOpen: () -> Unit, modifier: Modifier = Modifier) {
    val shape = CardDefaults.shape
    Card(
        modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 5.dp).clip(shape).clicks(sessionClicks(session, onOpen)),
        shape,
        colors = CardDefaults.cardColors(MaterialTheme.colorScheme.surfaceContainer),
    ) {
        Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 14.dp, bottom = 12.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
            BadgeLine {
                StatusBadge(session)
                session.statusAfterWork?.let { AfterWorkBadge(it) }
                AttentionBadges(session)
                sinceText(session.waitsSince, now).takeIf { it.isNotEmpty() }?.let { SmallText(it) }
            }
            Text(titleOf(session), style = MaterialTheme.typography.titleMedium, maxLines = 3, overflow = TextOverflow.Ellipsis)
            val why = cardText(session, now)
            if (why.isNotEmpty()) Text(why, style = MaterialTheme.typography.bodyMedium, maxLines = 4, overflow = TextOverflow.Ellipsis)
            answersOf(session).takeIf { it.isNotEmpty() }?.let { SmallText(it.joinToString(" · "), maxLines = 3) }
            if (session.project.isNotEmpty() || session.machine.isNotEmpty()) {
                BadgeLine {
                    FieldPill(Field.Project, session.project)
                    FieldPill(Field.Machine, session.machine)
                }
            }
            ChangeUnderWay(session)
            CardButtons(session, others)
        }
    }
}

/** Where the answer is given: the session's own page for a question, the pull request for its trouble. */
@Composable
private fun CardButtons(session: Session, others: Collection<Session>) {
    val links = LocalLinks.current
    val page = session.open.web.takeIf { it.isNotEmpty() && (session.status.kind == StatusKind.NeedsYou || session.isStuck) }
    val pull = session.status.pull.takeIf { mayOpen(LinkKind.PullRequest, it) }
    if (page == null && pull == null) return
    BadgeLine {
        if (page != null) OpenButton(openText(session, others)) { links?.open(LinkKind.Web, page) }
        if (pull != null) {
            OpenButton(stringResource(R.string.open_pull, pullNumber(session.status).toInt())) { links?.open(LinkKind.PullRequest, pull) }
        }
    }
}

@Composable
internal fun OpenButton(text: String, onClick: () -> Unit) = FilledTonalButton(onClick) { Text(text) }

/** What a session at work does, else how long it has, and what one that waits is waiting for. */
@Composable
private fun workingText(session: Session, now: Instant): String {
    val age = Texts.age(session.stateSince, now)
    if (session.status.kind == StatusKind.Waiting) {
        return listOf(Texts.reason(session.status).ifEmpty { Texts.status(StatusKind.Waiting) }, age).filter { it.isNotEmpty() }
            .joinToString(" · ")
    }
    // A report from before the last prompt says less than that it works.
    session.shownProgress?.takeIf { session.state == SessionState.Working && !(it.isReport && it.isOld) }?.let { progress ->
        val percent = progress.percent?.let { percentText(it, progress.isGuess) }
        return listOfNotNull(percent, progressText(progress, now)).filter { it.isNotEmpty() }.joinToString(" ")
    }
    val background = Texts.background(session.subagents, session.waitPr, session.background)
        .takeIf { session.state == SessionState.Background }.orEmpty()
    return listOf(background.ifEmpty { Texts.state(session) }, age).filter { it.isNotEmpty() }.joinToString(" · ")
}

/** What is left to do, and for how long. */
@Composable
private fun finishText(session: Session, now: Instant): String =
    listOf(troubleText(session.status).orEmpty(), Texts.age(session.stateSince, now)).filter { it.isNotEmpty() }.joinToString(" · ")

/** How long, after how its pull request stands when that is a draft or has no checks. */
private fun idleText(session: Session, now: Instant): String {
    val pull = Texts.status(session.status).takeIf { session.status.kind == StatusKind.YourTurn && session.status.pull.isNotEmpty() }
    return listOfNotNull(pull, Texts.age(session.stateSince, now)).filter { it.isNotEmpty() }.joinToString(" · ")
}

@Composable
private fun ShortRow(session: Session, onOpen: () -> Unit, modifier: Modifier = Modifier, text: @Composable () -> String) {
    Row(
        modifier
            .fillMaxWidth()
            .clicks(sessionClicks(session, onOpen))
            .heightIn(min = 56.dp)
            .padding(horizontal = 16.dp, vertical = 8.dp),
        horizontalArrangement = Arrangement.spacedBy(12.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Dot(toneOf(session).shades.mark, isSquare = session.isStatusItsOwn)
        Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(2.dp)) {
            Text(titleOf(session), style = MaterialTheme.typography.bodyLarge, maxLines = 2, overflow = TextOverflow.Ellipsis)
            SmallText(text(), maxLines = 2)
            session.statusAfterWork?.let { AfterWorkBadge(it) }
            ChangeUnderWay(session)
        }
    }
}

@Composable
private fun IdleTitle(count: Int, isUnfolded: Boolean, canFold: Boolean, onFold: () -> Unit) {
    Column {
        HorizontalDivider(Modifier.padding(top = 8.dp))
        FoldRow(isUnfolded, canFold, onFold) {
            Text(stringResource(R.string.now_idle, count), Modifier.weight(1f), style = MaterialTheme.typography.titleMedium)
        }
    }
}

/** A heading that folds what is under it. */
@Composable
internal fun FoldRow(
    isUnfolded: Boolean,
    canFold: Boolean,
    onFold: () -> Unit,
    modifier: Modifier = Modifier,
    /** With a long press. */
    onMore: (() -> Unit)? = null,
    content: @Composable RowScope.() -> Unit,
) {
    val state = stringResource(if (isUnfolded) R.string.unfolded else R.string.folded)
    Row(
        modifier
            .fillMaxWidth()
            .combinedClickable(
                enabled = canFold,
                onClickLabel = stringResource(if (isUnfolded) R.string.fold else R.string.unfold),
                role = Role.Button,
                onLongClickLabel = onMore?.let { stringResource(R.string.more) },
                onLongClick = onMore,
                onClick = onFold,
            )
            .semantics {
                heading()
                stateDescription = state
            }
            .heightIn(min = 48.dp)
            .padding(horizontal = 12.dp, vertical = 8.dp),
        horizontalArrangement = Arrangement.spacedBy(8.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Icon(
            painterResource(if (isUnfolded) R.drawable.ic_unfolded else R.drawable.ic_folded),
            contentDescription = null,
            tint = MaterialTheme.colorScheme.onSurfaceVariant,
        )
        content()
    }
}
