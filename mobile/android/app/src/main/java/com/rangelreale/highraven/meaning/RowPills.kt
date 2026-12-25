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
 * Those of the [PILL_LEVELS] in which the sessions are not all alike. Of the account: whether the collector has several
 * [accounts], whichever these sessions have, as one at work of several still has to say which it is.
 */
internal fun differingIn(sessions: List<Session>, accounts: List<Account>): Set<GroupLevel> = PILL_LEVELS.filter { level ->
    if (level == GroupLevel.Account) areSeveral(accounts) else sessions.any { valueOf(level, it) != valueOf(level, sessions.first()) }
}.toSet()

/**
 * The pills of one session, in a list with these groups whose sessions differ in [differing]
 * ([SessionList.differing]). What the groups name has none.
 */
fun pillsOf(session: Session, look: SessionLook, group: List<GroupLevel>, differing: Set<GroupLevel>): List<RowPill> =
    PILL_LEVELS.mapNotNull { level ->
        val value = valueOf(level, session)
        val field = look.fieldAt(level)
        val isHidden = field == SessionLook.Field.Hidden || (field == SessionLook.Field.WhenDifferent && level !in differing)
        if (value.isEmpty() || level in group || isHidden) null else RowPill(level, value, field == SessionLook.Field.Icon)
    }
