package com.rangelreale.highraven.meaning

import java.time.Instant

/**
 * What the place Now shows, from the top (docs/mobile.md, "Now"). Each session that is not archived
 * is in one of them, but for those that are over, merged or ended.
 */
data class NowList(
    /** The cards: exactly the sessions that the collector counts for its tray. */
    val dependOnMe: List<Session>,
    /** At work first, then what waits for a merge queue, checks or a review. */
    val working: List<Session>,
    /** Stopped, with a pull request that is blocked or ready to merge, or work that has none. */
    val toFinish: List<Session>,
    /** Also one with a draft or a pull request without checks, or of which nothing is known yet. */
    val idle: List<Session>,
)

/** `tests/cases/mobile/now.json` has its rules: only the phone apps have this order. */
fun nowListOf(sessions: Collection<Session>): NowList {
    val (mine, others) = sessions.filter { !it.isArchived }.partition { it.dependsOnMe }
    return NowList(
        mine.sortedWith(compareBy<Session> { it.cardRank }.then(LongestFirst)),
        others.filter { it.status.kind == StatusKind.Working || it.status.kind == StatusKind.Waiting }
            .sortedWith(compareBy<Session> { it.status.kind == StatusKind.Waiting }.then(LongestFirst)),
        others.filter { it.finishRank != null }.sortedWith(compareBy<Session> { it.finishRank }.then(LongestFirst)),
        others.filter { it.status.kind in setOf(StatusKind.Idle, StatusKind.YourTurn, StatusKind.Unknown) }
            .sortedWith(compareByDescending<Session> { it.stateSince.orOldest() }.thenBy { it.id }),
    )
}

/**
 * Since when it is as it shows on Now. A state is as old as its last change, but one that is possibly
 * stuck was at work until it was last heard of.
 */
val Session.waitsSince: Instant?
    get() = if (isStuck && status.kind != StatusKind.NeedsYou) lastEventAt ?: stateSince else stateSince

/** It asks something that is certain, or its turn failed. */
private val Session.asksForSure: Boolean get() = status.kind == StatusKind.NeedsYou && !mayNeedInput

private val Session.cardRank: Int
    get() = when {
        asksForSure -> 0
        isStuck -> 1
        else -> 2
    }

/** Null for one with nothing left to finish. */
private val Session.finishRank: Int?
    get() = when (status.kind) {
        StatusKind.PullBlocked -> 0
        StatusKind.ReadyToMerge -> 1
        StatusKind.NotLanded -> 2
        else -> null
    }

/** One whose time is not known goes last. */
private val LongestFirst: Comparator<Session> =
    compareBy<Session, Instant?>(nullsLast()) { it.waitsSince }.thenBy { it.id }
