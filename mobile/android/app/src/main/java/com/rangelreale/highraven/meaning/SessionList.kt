package com.rangelreale.highraven.meaning

import java.time.Instant

/** A view of the sessions, line by line. What is in a collapsed group has no line. */
data class SessionList(
    val rows: List<Row>,
    /** How many sessions there are, also in the collapsed groups. */
    val count: Int,
    val needsInput: Int,
) {
    sealed interface Row {
        /** The same for as long as the row stands for the same thing, and no other row has it. */
        val key: String

        /** How many groups it is in. */
        val depth: Int
    }

    data class SessionRow(val session: Session, override val depth: Int) : Row {
        override val key: String get() = session.id
    }

    data class GroupRow(
        override val depth: Int,
        val level: GroupLevel,
        /**
         * What the level has for its sessions: "example/shop", "needs_input". By status, those that are
         * out of my way have "attention:" and the ID of their level.
         */
        val value: String,
        /** A project goes by its short name, or by the text that I gave its pill. */
        val label: String,
        /** Of a category; empty otherwise. */
        val color: String,
        /** Of a level that the collector knows ([AttentionChoice.icon]); empty otherwise. */
        val icon: String,
        /** Of the groups down to it: its name in the settings' `collapsed` and `pinned`. */
        val path: String,
        val count: Int,
        val needsInput: Int,
        /** Of those, without the guesses. */
        val surelyNeedsMe: Int,
        val stuck: Int,
        val isCollapsed: Boolean,
        val isPinned: Boolean,
    ) : Row {
        // No session's ID begins like this.
        override val key: String get() = "/$path"

        /** For TalkBack, as a phone has no tooltips: also who owns a project. */
        val fullName: String get() = if (level == GroupLevel.Project && value.isNotEmpty()) value else label
    }
}

/**
 * Which of the sessions show at [now], in which groups and in which order. The same rule as on the
 * desktop, which `tests/cases/view.json` compares. [categories] give the groups my own order, and
 * [attention] their names and order by the level. [looks] have the texts that I gave the projects.
 */
fun sessionListOf(
    sessions: Collection<Session>,
    categories: Categories,
    settings: SessionListSettings,
    now: Instant,
    /** After the filter, and never saved with a view. */
    search: SessionSearch = SessionSearch(),
    attention: AttentionChoices = AttentionChoices(),
    looks: PillLooks = PillLooks(),
): SessionList {
    val shown = sessions
        .filter { settings.letsIn(it, now) && search.matches(it) }
        .sortedWith(orderOf(settings, now))
    val rows = groupRows(shown, categories, settings, attention, looks) { session, depth -> SessionList.SessionRow(session, depth) }
    return SessionList(rows, shown.size, shown.count { it.countsAsNeedingInput })
}

/**
 * The groups of the sessions, each with what is in it after it. Without [rowOf] the groups are alone, and each
 * keeps its place when one of its sessions needs input: there the numbers would jump around.
 */
internal fun groupRows(
    sessions: List<Session>,
    categories: Categories,
    settings: SessionListSettings,
    attention: AttentionChoices,
    looks: PillLooks,
    rowOf: ((Session, depth: Int) -> SessionList.Row)?,
): List<SessionList.Row> {
    val categoryRanks = categories.categories.withIndex().associate { (index, category) -> category.id to index }

    fun rowsOf(sessions: List<Session>, depth: Int, path: String): List<SessionList.Row> {
        val level = settings.group.getOrNull(depth) ?: return rowOf?.let { row -> sessions.map { row(it, depth) } }.orEmpty()
        return sessions
            .groupBy { valueOf(level, it) }
            .map { (value, members) -> groupOf(level, value, members, depth, path, settings, attention, looks) to members }
            .sortedWith(groupOrder(level, categoryRanks, attention, needsInputFirst = rowOf != null))
            .flatMap { (row, members) ->
                listOf(row) + if (row.isCollapsed) emptyList() else rowsOf(members, depth + 1, row.path)
            }
    }
    return rowsOf(sessions, 0, "")
}

internal fun SessionListSettings.letsIn(session: Session, now: Instant): Boolean {
    val isOnly = archived && onlyArchived
    if (!session.isArchived) return !(isOnly && filter.status.include.isEmpty()) && filter.matches(session, now)
    // Asked for alone, "Hidden" is one of the statuses that the filter wants.
    val ofArchived = if (isOnly) filter.copy(status = filter.status.copy(include = emptyList())) else filter
    return archived && ofArchived.matches(session, now)
}

// In lower case by the code of each letter, so the same in every language of the system.
private val ByLetters: Comparator<String> = String.CASE_INSENSITIVE_ORDER

/** What ends, then what only begins after a wait that nobody knows the end of, then those that show no time left. */
private fun finishRank(shown: ShownProgress?): Int = if (shown == null) 2 else if (shown.leftAfter.isEmpty()) 0 else 1

/** The middle of a guess. */
private fun likelyLeft(shown: ShownProgress?): Long {
    val left = shown?.secondsLeft ?: return 0
    return shown.secondsLeftFrom?.let { (it + left) / 2 } ?: left
}

private fun orderOf(settings: SessionListSettings, now: Instant): Comparator<Session> {
    val part: Comparator<Session> = compareBy { partOf(it, settings) }
    val then = eitherWay(settings.thenBy, settings.thenReversed)
    val chosen: Comparator<Session> = when (settings.order) {
        // What is certain goes before a guess.
        SessionOrder.Status -> compareBy<Session>(
            { it.isArchived },
            { finishedRank(it, settings.finished) },
            { it.status.kind },
            { it.mayNeedInput },
        ).then(then)
        SessionOrder.Finish -> compareBy<Session> { finishRank(it.shownLeft(now)) }
            .thenBy { likelyLeft(it.shownLeft(now)) }.then(then)
        SessionOrder.LastActivity, SessionOrder.Start, SessionOrder.Title -> eitherWay(settings.order, settings.reversed)
    }
    // Those that are out of my way are after the others in any order.
    // Only an order itself is turned round, never its parts nor what decides between two that are alike.
    val isApart: Comparator<Session> = compareBy { it.isApart }
    return part.then(isApart).then(chosen)
        .thenByDescending { it.lastEventAt.orOldest() }
        .thenBy { it.id }
}

/** One of [SessionOrder.seconds]. */
private fun eitherWay(order: SessionOrder, reversed: Boolean): Comparator<Session> {
    val usual: Comparator<Session> = when (order) {
        SessionOrder.Title -> compareBy(ByLetters) { it.title }
        SessionOrder.Start -> compareByDescending { it.startedAt.orOldest() }
        else -> compareByDescending { it.lastEventAt.orOldest() }
    }
    return if (reversed) usual.reversed() else usual
}

private fun finishedRank(session: Session, place: FinishedPlace): Int = when (session.status.kind) {
    // There is nothing left to do in it, for me or for the agent.
    StatusKind.Finished, StatusKind.Idle, StatusKind.Ended -> when (place) {
        FinishedPlace.ByStatus -> 0
        FinishedPlace.First -> -1
        FinishedPlace.Last -> 1
    }
    else -> 0
}

/** Not one that I set aside, or whose level leaves it out. */
internal val Session.countsAsNeedingInput: Boolean get() = state == SessionState.NeedsInput && !isLeftOut

/** It waits for me, which is no guess: this is what stands out. */
val Session.surelyNeedsMe: Boolean get() = countsAsNeedingInput && !mayNeedInput

/** The part of the list that it is in, whatever the order. */
private fun partOf(session: Session, settings: SessionListSettings): Int {
    if (settings.heldLast && session.isPutOff) return 12 // after the ended ones
    val part = if (settings.needsInputFirst) 2 * needsInputRank(session) else 6
    // Before all those that do not need input, also when it ended.
    val isRaised = settings.favoritesFirst && session.isFavorite && !session.isApart
    return if (isRaised) minOf(part, 5) else part
}

private fun needsInputRank(session: Session): Int = when {
    session.state == SessionState.Ended -> 5
    session.isApart -> 4
    session.state == SessionState.NeedsInput && session.isLeftOut -> 2 // as a question that can wait
    session.mayNeedInput -> 1 // after what is certain
    session.state == SessionState.NeedsInput -> 0
    session.asksMeanwhile -> 2
    else -> 3
}

/** The group of the archived sessions among those by status. The collector has no such status. */
internal const val HIDDEN_STATUS = "hidden"

internal fun valueOf(level: GroupLevel, session: Session): String = when (level) {
    GroupLevel.Category -> session.category.name
    GroupLevel.Project -> session.project
    GroupLevel.Machine -> session.machine
    GroupLevel.Account -> session.account
    GroupLevel.Status -> when {
        session.isArchived -> HIDDEN_STATUS
        session.isApart -> "attention:" + session.attention?.level
        else -> session.status.kind.wire
    }
    GroupLevel.Attention -> session.attention?.level.orEmpty()
    GroupLevel.Agent -> session.agent
}

private fun labelOf(level: GroupLevel, value: String, session: Session, attention: AttentionChoices, looks: PillLooks): String = when (level) {
    GroupLevel.Category -> value.ifEmpty { Texts.UNCATEGORIZED }
    GroupLevel.Project ->
        if (value.isEmpty()) "(no project)" else looks.of(level.wire, value).headingFor(Texts.project(value))
    GroupLevel.Machine -> value.ifEmpty { "(no machine)" }
    GroupLevel.Account -> value.ifEmpty { "(no account)" }
    GroupLevel.Status -> when {
        session.isArchived -> Texts.HIDDEN
        session.isApart -> Texts.level(attention, session.attention?.level.orEmpty())
        else -> Texts.status(session.status.kind)
    }
    GroupLevel.Attention -> Texts.level(attention, value)
    GroupLevel.Agent -> Texts.agent(value)
}

/** "project=example%2Fshop/machine=laptop" */
private fun pathOf(outer: String, level: GroupLevel, value: String): String =
    (if (outer.isEmpty()) "" else "$outer/") + level.wire + "=" + percentEncoded(value)

/** One group of a view with these [levels], outermost first, by its [GroupRow.path][SessionList.GroupRow.path]. An empty one is that of all sessions. */
data class GroupPlace(val levels: List<GroupLevel>, val path: String) {
    private val depth: Int get() = if (path.isEmpty()) 0 else path.count { it == '/' } + 1

    /** The levels of the groups in it. */
    val inner: List<GroupLevel> get() = levels.drop(depth)

    /** False for all when the view has no such levels any more. */
    fun holds(session: Session): Boolean = levels.take(depth).fold("") { outer, level -> pathOf(outer, level, valueOf(level, session)) } == path
}

private fun groupOf(
    level: GroupLevel,
    value: String,
    members: List<Session>,
    depth: Int,
    outer: String,
    settings: SessionListSettings,
    attention: AttentionChoices,
    looks: PillLooks,
): SessionList.GroupRow {
    val path = pathOf(outer, level, value)
    val isOfLevel = level == GroupLevel.Attention || level == GroupLevel.Status && members.first().run { isApart && !isArchived }
    return SessionList.GroupRow(
        depth = depth,
        level = level,
        value = value,
        label = labelOf(level, value, members.first(), attention, looks),
        color = if (level == GroupLevel.Category) members.first().category.color else "",
        icon = if (isOfLevel) attention.levelOf(members.first().attention)?.icon.orEmpty() else "",
        path = path,
        count = members.size,
        needsInput = members.count { it.countsAsNeedingInput },
        surelyNeedsMe = members.count { it.surelyNeedsMe },
        stuck = members.count { it.isStuck && !it.isLeftOut },
        isCollapsed = path in settings.collapsed,
        isPinned = path in settings.pinned,
    )
}

private typealias Group = Pair<SessionList.GroupRow, List<Session>>

private fun groupOrder(
    level: GroupLevel,
    categoryRanks: Map<Long, Int>,
    attention: AttentionChoices,
    needsInputFirst: Boolean,
): Comparator<Group> {
    val ofLevel: Comparator<Group> = when (level) {
        // Mine, then those that are not in my list, and Uncategorized last.
        GroupLevel.Category -> compareBy { (_, members) ->
            val id = members.first().category.id
            if (id == 0L) Int.MAX_VALUE else categoryRanks[id] ?: (Int.MAX_VALUE - 1)
        }
        GroupLevel.Status -> compareBy(
            { (_, members) -> members.first().isArchived }, // what I hid is last
            // What is out of my way has its place after what I set aside.
            { (_, members) -> members.first().let { if (it.isApart) StatusKind.SetAside else it.status.kind } },
            { (_, members) -> members.first().isApart },
        )
        // In the order of the menu, and one that is not in it last.
        GroupLevel.Attention -> compareBy { (_, members) ->
            val at = attention.levels.indexOf(attention.levelOf(members.first().attention))
            if (at < 0) Int.MAX_VALUE else at
        }
        // One that needs input goes first, and the one without a name last.
        GroupLevel.Project, GroupLevel.Machine, GroupLevel.Account, GroupLevel.Agent ->
            compareBy({ (row, _) -> needsInputFirst && row.needsInput == 0 }, { (row, _) -> row.value.isEmpty() })
    }
    return compareByDescending<Group> { (row, _) -> row.isPinned }
        .then(ofLevel)
        .thenBy(ByLetters) { (row, _) -> row.label }
        .thenBy { (row, _) -> row.value }
}

/** UTF-8, with all but A-Z a-z 0-9 - . _ ~ as %XX. */
private fun percentEncoded(text: String): String = buildString {
    for (byte in text.encodeToByteArray()) {
        val c = (byte.toInt() and 0xff).toChar()
        if (c in 'A'..'Z' || c in 'a'..'z' || c in '0'..'9' || c in "-._~") {
            append(c)
        } else {
            append('%').append(byte.toHexString(HexFormat.UpperCase))
        }
    }
}
