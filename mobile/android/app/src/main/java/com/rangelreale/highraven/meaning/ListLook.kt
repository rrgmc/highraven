package com.rangelreale.highraven.meaning

import kotlin.time.Duration
import kotlin.time.Duration.Companion.seconds

/** How the rows of one list look: worked out once for the list, and not for each row. */
data class ListLook(
    val look: SessionLook = SessionLook(),
    val rows: RowsLook = RowsLook(),
    /** The groups of the list. What they name has no pill, and no category. */
    val group: List<GroupLevel> = emptyList(),
    /** Whether the collector has them, which says if a session's account needs its pill. */
    val hasSeveralAccounts: Boolean = false,
) {
    private val hasProjectAtTitle: Boolean get() = look.projectPlace == SessionLook.ProjectPlace.AfterTitle

    /** Without the project where that is after the title. */
    fun pillsOf(session: Session): List<RowPill> =
        pillsOf(session, look, group, hasSeveralAccounts).filterNot { hasProjectAtTitle && it.level == GroupLevel.Project }

    /** The project right after the title, in place of its pill. */
    fun projectAtTitle(session: Session): RowPill? =
        if (hasProjectAtTitle) pillsOf(session, look, group, hasSeveralAccounts).find { it.level == GroupLevel.Project } else null

    /**
     * The project whose picture is before the lines of the row, also when its pill is hidden. Null where the list
     * has no pictures. Empty for a session without a project, whose place stays empty, so that all titles start at one place.
     */
    fun pictureOf(session: Session): String? =
        session.project.takeIf { look.projectPlace == SessionLook.ProjectPlace.Picture && GroupLevel.Project !in group }
}

/** What is behind a row, besides the plain ones. */
data class RowGround(
    /** One of every two. */
    val isStriped: Boolean = false,
    /** The session of its group that was active last. Its highlight goes before the stripe. */
    val isLatest: Boolean = false,
    /** It waits for me, which goes before both. */
    val needsMe: Boolean = false,
)

/** How the highlight of the last active session goes, as on the desktop (docs/design.md, "The colors of the rows"). */
object Highlight {
    /** After the last activity. */
    val STAYS = 15.seconds
    val FADES = 2.seconds

    /** From 1, all of it, to 0, so long after the last activity. */
    fun strengthAt(age: Duration): Float = (1 - (age - STAYS) / FADES).coerceIn(0.0, 1.0).toFloat()
}

/**
 * By the ID of the session, for a list in this [order]. The stripes start again in each group, and the
 * last active session goes before them. It is not marked where it is alone in its group, nor in a list
 * by last activity, where its place says it already. One that needs me has that ground alone.
 */
fun List<SessionList.Row>.grounds(rows: RowsLook, order: SessionOrder): Map<String, RowGround> {
    val marksLatest = rows.highlight != RowsLook.Highlighted.Off && order != SessionOrder.LastActivity
    if (!rows.stripes && !marksLatest && !rows.edges) return emptyMap()
    val members = mutableListOf<Session>()
    return buildMap {
        fun endGroup() {
            val latest = if (marksLatest && members.size > 1) members.maxBy { it.lastEventAt.orOldest() } else null
            members.forEachIndexed { at, one ->
                val ground = if (rows.edges && one.surelyNeedsMe) {
                    RowGround(needsMe = true)
                } else {
                    RowGround(isStriped = rows.stripes && at % 2 == 1, isLatest = one === latest)
                }
                if (ground != RowGround()) put(one.id, ground)
            }
            members.clear()
        }
        for (row in this@grounds) {
            when (row) {
                is SessionList.SessionRow -> members += row.session
                is SessionList.GroupRow -> endGroup()
            }
        }
        endGroup()
    }
}
