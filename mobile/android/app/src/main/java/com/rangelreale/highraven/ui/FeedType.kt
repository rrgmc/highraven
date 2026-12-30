package com.rangelreale.highraven.ui

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyListState
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.SideEffect
import androidx.compose.runtime.derivedStateOf
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshotFlow
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.pluralStringResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.compose.LocalLifecycleOwner
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.lifecycle.repeatOnLifecycle
import com.rangelreale.highraven.R
import com.rangelreale.highraven.live.Board
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.live.FeedDesk
import com.rangelreale.highraven.live.FeedDesks
import com.rangelreale.highraven.live.LoadedFeed
import com.rangelreale.highraven.meaning.Activity
import com.rangelreale.highraven.meaning.Feed
import com.rangelreale.highraven.meaning.FeedQuery
import com.rangelreale.highraven.meaning.FeedSettings
import com.rangelreale.highraven.meaning.GroupLevel
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionFilter
import com.rangelreale.highraven.meaning.Texts
import com.rangelreale.highraven.meaning.View
import com.rangelreale.highraven.meaning.goesOnFrom
import com.rangelreale.highraven.meaning.isNoticeForMe
import com.rangelreale.highraven.meaning.longTextOf
import com.rangelreale.highraven.meaning.missingFrom
import com.rangelreale.highraven.meaning.placeIn
import com.rangelreale.highraven.notices.NoticeText
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId
import kotlin.time.Duration.Companion.seconds
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow

/** What happened in all sessions: the desktop's Activity. */
internal class ActivityType(board: Board) : FeedType(board, onlyNotices = false) {
    override val id = View.ACTIVITY
    override val label = R.string.type_activity
    override val about = R.string.type_activity_about
}

/** The notices alone: the desktop's Notifications. */
internal class NotificationsType(board: Board) : FeedType(board, onlyNotices = true) {
    override val id = View.NOTIFICATIONS
    override val label = R.string.type_notifications
    override val about = R.string.type_notifications_about
}

/** What the two have in common, which is all but what they show. */
internal abstract class FeedType(board: Board, private val onlyNotices: Boolean) : ViewType {
    override val formTitle = R.string.form_feed

    private val desks = FeedDesks(board)

    @Composable
    override fun Content(shown: ShownView) {
        val settings = remember(shown.settings) { FeedSettings.fromJson(shown.settings) }
        val collector = shown.state.collector ?: return
        val query = FeedQuery(settings.filter, onlyNotices)
        // Another list begins at its top, and the same one where it was.
        key(collector.fingerprint.text + query.parameters) {
            val desk = remember { desks.of(collector.fingerprint, query) }
            FeedView(desk, shown, settings, onlyNotices)
        }
    }

    @Composable
    override fun Form(form: ShownForm) {
        val settings = remember(form.settings) { FeedSettings.fromJson(form.settings) }
        fun change(how: (FeedSettings) -> FeedSettings) = form.onChange { how(FeedSettings.fromJson(it)).toJson() }
        val filters = filterTabs(form.state, settings.filter, { how -> change { it.copy(filter = how(it.filter)) } })
        val view = FormTab(R.string.form_view) {
            Column {
                for (level in FeedSettings.COLUMNS) {
                    val name = if (level == GroupLevel.Machine) R.string.form_machine else R.string.form_account
                    SwitchRow(stringResource(name), level in settings.columns) { isOn -> change { it.withColumn(level, isOn) } }
                }
            }
        }
        FormTabs(filters + view)
    }
}

/** So many rows before the end, the next page is asked for. */
private const val AHEAD = 30

private fun isNearEnd(list: LazyListState) = list.layoutInfo.let { info ->
    info.totalItemsCount == 0 || (info.visibleItemsInfo.lastOrNull()?.index ?: 0) >= info.totalItemsCount - AHEAD
}

@Composable
private fun FeedView(desk: FeedDesk, shown: ShownView, settings: FeedSettings, onlyNotices: Boolean) {
    val state = shown.state
    val loaded by desk.state.collectAsStateWithLifecycle()
    val zone = ZoneId.systemDefault()
    val list = rememberLazyListState()
    val atTop = remember { MutableStateFlow(false) }
    var count by rememberSaveable { mutableIntStateOf(0) }
    LaunchedEffect(desk) { desk.follow(atTop, wanted = count) }

    val feed = loaded.feed
    val newest = remember(feed, zone) { (if (onlyNotices) feed?.noticeRows(zone) else feed?.rows(zone)).orEmpty() }
    Column(Modifier.fillMaxSize()) {
        if (!shown.search.isEmpty) {
            SmallText(stringResource(R.string.feed_no_search), Modifier.padding(horizontal = 16.dp, vertical = 8.dp), maxLines = Int.MAX_VALUE)
        }
        if (feed == null || newest.isEmpty()) {
            NothingInFeed(state, loaded, settings.filter, onlyNotices, desk::tryAgain, shown.onEdit)
        } else {
            LaunchedEffect(list) { snapshotFlow { list.firstVisibleItemIndex == 0 }.collect { atTop.value = it } }
            SideEffect { count = feed.entries.size }
            FeedList(newest, loaded, list, shown, settings, onlyNotices, zone, desk::tryAgain)
        }
    }
    val isNearEnd by remember(list) { derivedStateOf { isNearEnd(list) } }
    val hasMore = feed != null && feed.more.isNotEmpty() && !feed.isFull && loaded.failed == null && state.isLive
    LaunchedEffect(isNearEnd, hasMore, feed?.more) {
        if (!hasMore) return@LaunchedEffect
        // What the last page brought is on the screen by then.
        withFrameNanos {}
        if (newest.isEmpty() || isNearEnd(list)) desk.askOlder()
    }
}

@Composable
private fun FeedList(
    newest: List<Feed.Row>,
    loaded: LoadedFeed,
    list: LazyListState,
    shown: ShownView,
    settings: FeedSettings,
    onlyNotices: Boolean,
    zone: ZoneId,
    onTryAgain: () -> Unit,
) {
    val isTouched = remember { mutableStateOf(false) }
    val isHeld = isTouched.value || list.isScrollInProgress
    val before = remember { ShownRows(newest) }
    // Nothing moves under a finger, but what is older comes in below, or a long scroll would stop at each page.
    val rows = if (!isHeld || newest.goesOnFrom(before.rows)) newest else before.rows
    val now = realNow()
    val today = now.atZone(zone).toLocalDate()
    SideEffect {
        if (before.rows === rows) return@SideEffect
        // The list holds on to its first row. When that is gone, as a turn that ended is, the next one takes its place.
        val first = list.firstVisibleItemIndex - 1
        if (first >= 0) placeIn(before.rows, rows, first)?.let { list.requestScrollToItem(it + 1) }
        before.rows = rows
    }
    LazyColumn(Modifier.fillMaxSize().watchTouch(isTouched), list, PaddingValues(bottom = 16.dp)) {
        // The list stays at its top only when something is there that never goes.
        item("top") {
            if (loaded.failed == LoadedFeed.Part.Newest) {
                Trouble(stringResource(R.string.feed_not_new, shown.state.collector?.name.orEmpty()), onTryAgain)
            } else {
                Spacer(Modifier.height(1.dp))
            }
        }
        items(rows, { it.key }, { it::class }) { row ->
            when (row) {
                is Feed.Row.Day -> Text(
                    Texts.day(row.day, today),
                    Modifier.fillMaxWidth().headingBand().padding(horizontal = 16.dp, vertical = 8.dp).semantics { heading() },
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    style = MaterialTheme.typography.titleSmall,
                )
                is Feed.Row.Entry -> {
                    // The details need no more than its ID, and an archived session is not on the board.
                    FeedRow(row, settings, onlyNotices, zone, now) { shown.onOpen(Session(id = row.entry.sessionId)) }
                    HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
                }
            }
        }
        item("end") { FeedEnd(shown.state, loaded, zone, today, onTryAgain) }
    }
}

private class ShownRows(var rows: List<Feed.Row>)

/** By the real clock, also of an old list: when something happened does not depend on when it was loaded. */
@Composable
private fun realNow(): Instant {
    val clock = LocalClock.current
    val lifecycle = LocalLifecycleOwner.current.lifecycle
    var now by remember(clock) { mutableStateOf(clock()) }
    LaunchedEffect(lifecycle, clock) {
        lifecycle.repeatOnLifecycle(Lifecycle.State.STARTED) {
            while (true) {
                now = clock()
                delay(30.seconds)
            }
        }
    }
    return now
}

/** What the desktop's line has, below each other. */
@Composable
private fun FeedRow(row: Feed.Row.Entry, settings: FeedSettings, onlyNotices: Boolean, zone: ZoneId, now: Instant, onOpen: () -> Unit) {
    val entry = row.entry
    val isGuess = entry.isInferred && (onlyNotices || row.isForMe)
    val tone = if (onlyNotices) toneOfNotice(entry.detail) else toneOf(entry)
    Row(
        Modifier
            .fillMaxWidth()
            .clickable(onClickLabel = stringResource(R.string.open_details), onClick = onOpen)
            .heightIn(min = 48.dp)
            .padding(horizontal = 16.dp, vertical = 8.dp),
        horizontalArrangement = Arrangement.spacedBy(10.dp),
    ) {
        if (onlyNotices) {
            // As wide as the longest one, or the titles would not stand below each other.
            val width = with(LocalDensity.current) { 44.sp.toDp() }
            SmallText(Texts.noticeTime(entry.time, now, zone), Modifier.padding(top = 2.dp).widthIn(min = width))
        } else {
            SmallText(Texts.clock(entry.time, zone), Modifier.padding(top = 2.dp))
        }
        Dot(tone.shades.mark, Modifier.padding(top = 5.dp), isOutline = isGuess)
        Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(3.dp)) {
            Text(
                entry.title.ifEmpty { stringResource(R.string.no_title) },
                style = MaterialTheme.typography.titleSmall,
                maxLines = 2,
                overflow = TextOverflow.Ellipsis,
            )
            BadgeLine {
                val text = if (onlyNotices) NoticeText.state(entry.detail, entry.reason) else Texts.feed(row, zone)
                if (if (onlyNotices) isNoticeForMe(entry.detail) else row.isForMe) {
                    Badge(
                        text,
                        tone,
                        form = if (isGuess) BadgeForm.Broken else BadgeForm.Filled,
                        spoken = if (isGuess) stringResource(R.string.feed_guess, text) else text,
                    )
                } else {
                    Text(text, style = MaterialTheme.typography.bodyMedium)
                }
                val place = placeOf(entry, settings.columns)
                if (place.isNotEmpty()) SmallText(place)
            }
            val text = longTextOf(entry, zone)
            if (text.isNotEmpty()) SmallText(text, maxLines = 3)
        }
    }
}

/** The project without its owner, as on the desktop, and what else a line should say. */
private fun placeOf(entry: Activity, columns: List<GroupLevel>) = listOf(
    Texts.project(entry.project),
    if (GroupLevel.Machine in columns) entry.machine else "",
    if (GroupLevel.Account in columns) entry.account else "",
).filter { it.isNotEmpty() }.joinToString(" · ")

internal fun toneOfNotice(kind: String): Tone = when (kind) {
    "needs_input", "may_need_input", "stuck" -> Tone.Attention
    "error", "ci_failed", "pr_blocked" -> Tone.Bad
    "pr_merged", "all_merged", "pushed" -> Tone.Merged
    "ready_to_merge", "tag_passed" -> Tone.Good
    else -> Tone.Neutral
}

/** What comes after the last row, or why nothing does. */
@Composable
private fun FeedEnd(state: BoardState, loaded: LoadedFeed, zone: ZoneId, today: LocalDate, onTryAgain: () -> Unit) {
    val feed = loaded.feed ?: return
    val text = when {
        loaded.failed == LoadedFeed.Part.Older && state.isLive -> return Trouble(stringResource(R.string.feed_no_older), onTryAgain)
        feed.more.isEmpty() -> feed.logStart?.let { stringResource(R.string.feed_start, Texts.day(it.atZone(zone).toLocalDate(), today)) }
        feed.isFull -> stringResource(R.string.feed_full)
        !state.isLive -> stringResource(R.string.feed_offline_older, state.collector?.name.orEmpty())
        else -> stringResource(R.string.session_loading)
    }
    if (text != null) SmallText(text, Modifier.padding(horizontal = 16.dp, vertical = 8.dp), maxLines = Int.MAX_VALUE)
}

@Composable
private fun Trouble(text: String, onTryAgain: () -> Unit) = Column(Modifier.padding(horizontal = 16.dp, vertical = 4.dp)) {
    SmallText(text, Modifier.semantics { liveRegion = LiveRegionMode.Polite }, maxLines = Int.MAX_VALUE)
    QuietButton(stringResource(R.string.timeline_again), onTryAgain)
}

/** Before there is anything to show, and why there is nothing. */
@Composable
private fun NothingInFeed(
    state: BoardState,
    loaded: LoadedFeed,
    filter: SessionFilter,
    onlyNotices: Boolean,
    onTryAgain: () -> Unit,
    onEdit: () -> Unit,
) = Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp), Arrangement.spacedBy(4.dp)) {
    val feed = loaded.feed
    val name = state.collector?.name.orEmpty()
    val isFiltered = filter != SessionFilter()
    val isOver = feed != null && (feed.more.isEmpty() || feed.isFull)
    val hasFailed = loaded.failed != null && state.isLive
    val title = when {
        hasFailed -> stringResource(R.string.feed_failed, name)
        !isOver && !state.isLive -> stringResource(R.string.feed_offline, name)
        !isOver -> stringResource(R.string.session_loading)
        isFiltered -> stringResource(R.string.feed_filtered)
        onlyNotices -> stringResource(R.string.feed_no_notifications)
        else -> stringResource(R.string.feed_no_activity)
    }
    Text(title, Modifier.semantics { liveRegion = LiveRegionMode.Polite }, style = MaterialTheme.typography.titleLarge)
    if (hasFailed) QuietButton(stringResource(R.string.timeline_again), onTryAgain)
    if (!isOver || !isFiltered) return@Column
    val quiet = MaterialTheme.colorScheme.onSurfaceVariant
    Text(stringResource(R.string.feed_filtered_text), color = quiet, style = MaterialTheme.typography.bodyMedium)
    // Categories go by name, and another collector can have others.
    val missing = state.data.categories.missingFrom(filter)
    if (missing.isNotEmpty()) {
        Text(
            pluralStringResource(R.plurals.view_no_category, missing.size, name, missing.joinToString("”, “")),
            color = quiet,
            style = MaterialTheme.typography.bodyMedium,
        )
    }
    QuietButton(stringResource(R.string.view_change_filter), onEdit)
}
