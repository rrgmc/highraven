package com.rangelreale.highraven.meaning

import java.time.Duration
import java.time.Instant

/**
 * Which sessions sent a notification a short while ago, for the bell in their rows (docs/design.md, "A
 * session's line"). It goes by what the collector sent, whichever device showed it. The desktop has the
 * same in src/ui/data/NoticeMarks.h.
 */
data class NoticeMarks(
    /** By their IDs. */
    private val marks: List<Mark> = emptyList(),
    /** Those that are over: an answer can be older than what the stream said. */
    private val over: Set<Long> = emptySet(),
) {
    data class Mark(
        val notice: Notice,
        /**
         * The collector has said of the session what the notice says. Checks of a tag, or that are not
         * required, are in no status, so that none says either when they are over.
         */
        val wasTrue: Boolean = false,
    )

    /** With one that the collector tells of. */
    fun with(notice: Notice, now: Instant): NoticeMarks {
        if (notice.sessionId.isEmpty() || !notice.isNew(now) || notice.id in over) return this
        val (same, others) = marks.filter { it.notice.isNew(now) }
            .partition { it.notice.sessionId == notice.sessionId && isSameMatter(it.notice.kind, notice.kind) }
        // Known already, or older than what is known.
        if (same.any { it.notice.id >= notice.id }) return this
        return copy(marks = (others + Mark(notice)).sortedBy { it.notice.id })
    }

    /** Without those that I acted on, on any device (docs/collector.md, "Handled on one device"). */
    fun without(notices: Set<Long>) = NoticeMarks(marks.filter { it.notice.id !in notices }, over + notices)

    /** With what the collector lists. What it leaves out of that was handled while nobody listened. */
    fun with(listed: NoticeList, now: Instant): NoticeMarks {
        val ids = listed.notices.map { it.id }.toSet()
        val handled = marks.map { it.notice.id }.filter { it <= listed.newest && it !in ids }.toSet()
        return listed.notices.fold(without(handled)) { all, notice -> all.with(notice, now) }
    }

    /** Without what is over, by the session with this ID as it is now: null for one that is hidden or gone. */
    fun lookedAt(id: String, session: Session?): NoticeMarks {
        if (marks.none { it.notice.sessionId == id }) return this
        val ended = mutableSetOf<Long>()
        val looked = marks.map { mark ->
            val kind = mark.notice.kind
            when {
                mark.notice.sessionId != id -> mark
                !isSettled(kind, session) -> mark.copy(wasTrue = true)
                else -> mark.also { if (session == null || kind != "ci_failed" || mark.wasTrue) ended += mark.notice.id }
            }
        }
        return copy(marks = looked).without(ended)
    }

    /** The same with all of the sessions that are not hidden, by their IDs. */
    fun lookedAt(sessions: Map<String, Session>): NoticeMarks =
        marks.map { it.notice.sessionId }.distinct().fold(this) { all, id -> all.lookedAt(id, sessions[id]) }

    /** The newest that still counts. */
    fun of(sessionId: String, now: Instant): Notice? =
        marks.lastOrNull { it.notice.sessionId == sessionId && it.notice.isNew(now) }?.notice

    companion object {
        /** Long enough to look up which session a notification was from. */
        val SHOWN: Duration = Duration.ofMinutes(5)

        private fun Notice.isNew(now: Instant) = time != null && Duration.between(time, now) < SHOWN
    }
}
