package com.rangelreale.highraven.meaning

/** What a session belongs to, as a pill of its row. */
data class RowPill(
    /** One of the [PILL_LEVELS]. */
    val level: GroupLevel,
    val value: String,
    /** Without its name. */
    val isIcon: Boolean,
)

/** What has a pill, in the order of the pills. */
val PILL_LEVELS: List<GroupLevel> = listOf(GroupLevel.Project, GroupLevel.Account, GroupLevel.Agent, GroupLevel.Machine)

/**
 * The pills of one session, in a list with these groups. What the groups name has none, and the
 * account has one only with [hasSeveralAccounts]: whether the collector has them, whichever this list has.
 */
fun pillsOf(session: Session, look: SessionLook, group: List<GroupLevel>, hasSeveralAccounts: Boolean): List<RowPill> =
    PILL_LEVELS.mapNotNull { level ->
        val value = valueOf(level, session)
        val field = look.fieldAt(level)
        val isShown = field != SessionLook.Field.Hidden && level !in group && (level != GroupLevel.Account || hasSeveralAccounts)
        if (value.isEmpty() || !isShown) null else RowPill(level, value, field == SessionLook.Field.Icon)
    }
