package com.rangelreale.highraven.meaning

/** How the rows of one list look: worked out once for the list, and not for each row. */
data class ListLook(
    val look: SessionLook = SessionLook(),
    /** The groups of the list. What they name has no pill, and no category. */
    val group: List<GroupLevel> = emptyList(),
    /** In what the sessions of the list are not all alike: [SessionList.differing]. */
    val differing: Set<GroupLevel> = emptySet(),
) {
    fun pillsOf(session: Session): List<RowPill> = pillsOf(session, look, group, differing)
}

/** What is behind a row, besides the plain ones. */
enum class RowGround {
    /** One of every two. */
    Stripe,

    /** The session of its group that was active last. */
    Latest,
}

/**
 * By the ID of the session, for a list in this [order]. The stripes start again in each group, and the
 * last active session goes before them. It is not marked where it is alone in its group, nor in a list
 * by last activity, where its place says it already.
 */
fun List<SessionList.Row>.grounds(look: SessionLook, order: SessionOrder): Map<String, RowGround> {
    val marksLatest = look.highlightsLatest && order != SessionOrder.LastActivity
    if (!look.stripes && !marksLatest) return emptyMap()
    val members = mutableListOf<Session>()
    return buildMap {
        fun endGroup() {
            if (look.stripes) members.forEachIndexed { at, one -> if (at % 2 == 1) put(one.id, RowGround.Stripe) }
            if (marksLatest && members.size > 1) put(members.maxBy { it.lastEventAt.orOldest() }.id, RowGround.Latest)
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
