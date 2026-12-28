package com.rangelreale.highraven.live

import com.rangelreale.highraven.meaning.Feed
import com.rangelreale.highraven.meaning.FeedQuery
import com.rangelreale.highraven.meaning.Fingerprint
import kotlin.time.Duration
import kotlin.time.Duration.Companion.seconds
import kotlinx.coroutines.channels.Channel
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.distinctUntilChanged
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withTimeoutOrNull

/** A list of what happened, as it stands. */
data class LoadedFeed(
    /** Null until its first page is there. */
    val feed: Feed? = null,
    /** The request that got no answer while the collector was there. */
    val failed: Part? = null,
    val isLoadingOlder: Boolean = false,
) {
    enum class Part { Newest, Older }
}

/**
 * What happened in all sessions of [collector], for one filter, in memory alone. It asks for nothing
 * unless somebody follows it. From the main thread only.
 */
class FeedDesk(
    private val board: Board,
    private val collector: Fingerprint,
    private val query: FeedQuery,
    /** Between two requests for the newest: a busy board changes all the time. */
    private val rest: Duration = 2.seconds,
) {
    private val told = MutableStateFlow(LoadedFeed())
    val state: StateFlow<LoadedFeed> = told.asStateFlow()

    // One request at a time, so that no page is of a list that another one has changed.
    private val asking = Mutex()
    private val news = Channel<Unit>(Channel.CONFLATED)
    private val older = Channel<Unit>(Channel.CONFLATED)

    // Two for a moment, when one of two views alike is swiped to the other.
    private val followers = mutableSetOf<StateFlow<Boolean>>()
    private val isAtTop get() = followers.all { it.value }

    /**
     * Keeps it up to date until it is canceled, so for as long as it can be seen. [atTop] says whether
     * its newest entry shows: then nobody needs the older pages, and they go. [wanted] is how many
     * entries there were when it was last seen, for a new process that goes back to the same place.
     */
    suspend fun follow(atTop: StateFlow<Boolean>, wanted: Int = 0): Unit = coroutineScope {
        followers += atTop
        try {
            launch {
                // When it was loaded anew, this may have changed too.
                board.state.map { Triple(isLive(it), isRemoved(it), it.dataAt) }
                    .distinctUntilChanged()
                    .collect { (isLive, isRemoved, _) ->
                        if (isLive) news.trySend(Unit)
                        if (isRemoved) told.value = LoadedFeed()
                    }
            }
            launch { board.activity.collect { news.trySend(Unit) } }
            launch { for (one in older) asking.withLock { loadOlder() } }
            while (true) {
                news.receive()
                val pages = asking.withLock { refresh(wanted) }
                delay(rest)
                // Many pages at once cost more, so they come less often, unless one is back at the top.
                if (pages > 1) withTimeoutOrNull(rest * (pages - 1)) { atTop.first { it } }
            }
        } finally {
            followers -= atTop
        }
    }

    /** The next page. Nothing when there is none. */
    fun askOlder() {
        older.trySend(Unit)
    }

    /** After a request that got no answer. */
    fun tryAgain() {
        if (told.value.failed == LoadedFeed.Part.Older) askOlder() else news.trySend(Unit)
    }

    /** How many pages it asked for. */
    private suspend fun refresh(wanted: Int): Int {
        val had = told.value.feed?.entries?.size ?: wanted
        val limit = if (isAtTop) PAGE else had.coerceIn(PAGE, LARGEST_PAGE)
        val page = board.feed(collector, query, limit = limit)
        told.update {
            when {
                isRemoved() -> LoadedFeed()
                page != null -> it.copy(feed = (it.feed ?: Feed()).withNewest(page, cut = isAtTop), failed = null)
                // Without a connection it says so already, and asks again by itself.
                isLive() -> it.copy(failed = LoadedFeed.Part.Newest)
                else -> it
            }
        }
        return (limit + PAGE - 1) / PAGE
    }

    private suspend fun loadOlder() {
        val feed = told.value.feed ?: return
        if (feed.more.isEmpty() || feed.isFull) return
        told.update { it.copy(isLoadingOlder = true, failed = null) }
        try {
            val page = board.feed(collector, query, feed.more, PAGE)
            told.update {
                when {
                    isRemoved() -> LoadedFeed()
                    page != null -> it.copy(feed = feed.withOlder(page))
                    isLive() -> it.copy(failed = LoadedFeed.Part.Older)
                    else -> it
                }
            }
        } finally {
            told.update { it.copy(isLoadingOlder = false) }
        }
    }

    private fun isLive(state: BoardState = board.state.value) = state.isLive && state.collector?.fingerprint == collector

    /** This device was taken off its list, so nothing of it stays. */
    private fun isRemoved(state: BoardState = board.state.value) =
        state.link == Link.Removed && state.collector?.fingerprint == collector

    companion object {
        const val PAGE = 100

        /** What the collector gives at most. */
        const val LARGEST_PAGE = 1000
    }
}

/**
 * The last lists that showed, so that one is there at once when its tab comes back. Few, and only for
 * as long as the app runs: what happened is never written down here.
 */
class FeedDesks(private val board: Board, private val most: Int = 3) {
    private val desks = LinkedHashMap<Pair<Fingerprint, FeedQuery>, FeedDesk>(0, 0.75f, true)

    fun of(collector: Fingerprint, query: FeedQuery): FeedDesk {
        val desk = desks.getOrPut(collector to query) { FeedDesk(board, collector, query) }
        while (desks.size > most) desks.remove(desks.keys.first())
        return desk
    }
}
