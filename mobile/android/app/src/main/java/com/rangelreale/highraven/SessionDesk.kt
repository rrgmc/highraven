package com.rangelreale.highraven

import com.rangelreale.highraven.live.Board
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.live.FoundSession
import com.rangelreale.highraven.live.Link
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.Timeline
import java.time.Instant
import java.time.ZoneOffset
import kotlin.time.Duration
import kotlin.time.Duration.Companion.seconds
import kotlinx.coroutines.CoroutineDispatcher
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.channels.Channel
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.distinctUntilChanged
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch

/** Which session to open: of the shown collector when [collector], the text of its fingerprint, is null. */
data class SessionTarget(val sessionId: String, val collector: String? = null)

/** What the details show. */
data class OpenSession(
    val target: SessionTarget,
    val found: Found = Found.Looking,
    /** As it was last known, also when [found] says that it is there no more. */
    val session: Session? = null,
    /** When [session] was told. Null for one of the last copy, whose times then do not go on. */
    val receivedAt: Instant? = null,
    /** How far I had seen it when it was opened, which is a look too. Null when I never looked. */
    val look: Instant? = null,
    /** Null until its first page is there. */
    val timeline: Timeline? = null,
    /** The timeline's last request got no answer. */
    val timelineFailed: Boolean = false,
    val isLoadingOlder: Boolean = false,
) {
    internal fun with(told: Session, receivedAt: Instant?) = copy(
        found = Found.Here,
        session = told,
        receivedAt = receivedAt,
        look = if (session == null) told.seenUntil else look,
    )

    enum class Found {
        /** Nobody has said yet. */
        Looking,
        Here,

        /** The collector does not know it, or no more. */
        Unknown,

        /** It is of a collector that does not show now. */
        OtherCollector,
    }
}

/** At most so many in one go, for a session with days of nothing to tell. */
private const val OLDER_PAGES = 10

/**
 * The session whose details are open, kept up to date with the board. It goes on when the device is
 * turned and its screen is made anew.
 */
class SessionDesk(
    private val scope: CoroutineScope,
    private val board: Board,
    /** Between two requests for the same timeline: a busy session changes all the time. */
    private val rest: Duration = 2.seconds,
    private val clock: () -> Instant = Instant::now,
) {
    private val told = MutableStateFlow<OpenSession?>(null)
    val state: StateFlow<OpenSession?> = told.asStateFlow()

    // One thread at a time, so nothing here needs a lock.
    private val oneByOne: CoroutineDispatcher = Dispatchers.Default.limitedParallelism(1)
    private var job: Job? = null
    private var following: Following? = null
    private var older: Job? = null

    /** From the main thread, as the rest. The same one again changes nothing. */
    fun open(target: SessionTarget) {
        if (told.value?.target == target && job?.isActive == true) return
        close()
        told.value = OpenSession(target)
        val now = Following(target)
        following = now
        job = scope.launch(oneByOne) { now.run() }
    }

    fun close() {
        job?.cancel()
        job = null
        following = null
        older = null
        told.value = null
    }

    /** Asks again, after the timeline got no answer. */
    fun tryAgain() {
        following?.news?.trySend(Unit)
    }

    /** The timeline's next page, and those after it for as long as they tell nothing: then nothing would change on the page. */
    fun loadOlder() {
        val now = told.value ?: return
        if (now.timeline?.more.isNullOrEmpty() || older?.isActive == true) return
        older = scope.launch(oneByOne + (job ?: return)) {
            change(now.target) { it.copy(isLoadingOlder = true) }
            var pages = 0
            while (pages++ < OLDER_PAGES && loadPage(now.target)) Unit
            change(now.target) { it.copy(isLoadingOlder = false) }
        }
    }

    /** Whether another one should follow it. */
    private suspend fun loadPage(target: SessionTarget): Boolean {
        val timeline = told.value?.takeIf { it.target == target }?.timeline ?: return false
        if (timeline.more.isEmpty()) return false
        val page = board.history(target.sessionId, timeline.more)
        change(target) {
            it.copy(
                // It can have begun anew meanwhile, and this page would not fit.
                timeline = if (page != null && it.timeline?.more == timeline.more) it.timeline.withOlder(page) else it.timeline,
                timelineFailed = page == null,
            )
        }
        return page != null && told.value?.timeline?.told == timeline.told
    }

    /** How many lines it has, in whatever zone. */
    private val Timeline.told: Int get() = rows(ZoneOffset.UTC).count { it is Timeline.Row.Entry }

    private fun change(target: SessionTarget, how: (OpenSession) -> OpenSession) =
        told.update { if (it?.target == target) how(it) else it }

    private inner class Following(private val target: SessionTarget) {
        val news = Channel<Unit>(Channel.CONFLATED)

        /** The last that the board had of it. What [refresh] was told is newer, so it only counts when it changes. */
        private var copy: Session? = null

        private fun isShown(state: BoardState) =
            target.collector == null || state.collector?.fingerprint?.text == target.collector

        private fun inCopy(state: BoardState) = state.data.sessions.find { it.id == target.sessionId }

        suspend fun run() = coroutineScope {
            launch {
                board.state.map { state -> listOf(state.isLoaded && isShown(state), state.link == Link.Removed, state.isLive, inCopy(state)) }
                    .distinctUntilChanged()
                    .collect { take(board.state.value) }
            }
            launch { board.activity.collect { news.trySend(Unit) } }
            for (one in news) {
                refresh()
                delay(rest)
            }
        }

        private fun take(state: BoardState) {
            if (!state.isLoaded) return
            if (!isShown(state)) {
                copy = null
                change(target) { OpenSession(target, OpenSession.Found.OtherCollector) }
                return
            }
            if (state.link == Link.Removed) {
                copy = null
                change(target) { OpenSession(target, OpenSession.Found.Unknown) }
                return
            }
            val session = inCopy(state)
            if (session != null && session != copy) {
                // How long ago the first one was told is not known, and refresh() asks for it anew.
                val receivedAt = if (copy == null || !state.isLive) null else clock()
                change(target) { it.with(session, receivedAt) }
            } else if (session == null) {
                // It can be archived, so refresh() asks.
                change(target) { if (it.found == OpenSession.Found.OtherCollector) OpenSession(target) else it }
            }
            copy = session
            if (state.isLive) news.trySend(Unit)
        }

        private suspend fun refresh() {
            val before = board.state.value
            if (!before.isLive || !isShown(before)) return
            val copy = inCopy(before)
            // The copy has no archived ones, and does not say since when it is as it is.
            if (copy == null || told.value?.receivedAt == null) {
                val answer = board.session(target.sessionId)
                // The stream can have been quicker, and then what it said is newer.
                if (isShown(board.state.value) && inCopy(board.state.value) == copy) {
                    when (answer) {
                        is FoundSession.Here -> change(target) { it.with(answer.session, clock()) }
                        FoundSession.Unknown -> change(target) { it.copy(found = OpenSession.Found.Unknown) }
                        FoundSession.NoAnswer -> Unit
                    }
                }
                if (answer == FoundSession.Unknown) return
            }
            val page = board.history(target.sessionId)
            change(target) {
                val timeline = if (page == null) it.timeline else (it.timeline ?: Timeline()).withNewest(page)
                it.copy(timeline = timeline, timelineFailed = page == null)
            }
        }
    }
}
