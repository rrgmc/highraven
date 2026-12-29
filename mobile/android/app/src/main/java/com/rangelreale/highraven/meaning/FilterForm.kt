package com.rangelreale.highraven.meaning

import java.text.Collator
import java.time.Duration

// What the form of a view offers and what a tap in it does, as in the desktop's (src/ui/sessions,
// FilterForm and GroupEditor).

/** The fields of a filter whose values can be chosen, in the form's order. */
enum class FilterField(
    val of: (SessionFilter) -> SessionFilter.Field,
    val put: (SessionFilter, SessionFilter.Field) -> SessionFilter,
) {
    State({ it.state }, { filter, field -> filter.copy(state = field) }),
    Active({ it.active }, { filter, field -> filter.copy(active = field) }),
    Status({ it.status }, { filter, field -> filter.copy(status = field) }),
    Attention({ it.attention }, { filter, field -> filter.copy(attention = field) }),

    /** The desktop's "Marked as". */
    Switches({ it.switches }, { filter, field -> filter.copy(switches = field) }),
    Category({ it.category }, { filter, field -> filter.copy(category = field) }),
    Project({ it.project }, { filter, field -> filter.copy(project = field) }),
    Machine({ it.machine }, { filter, field -> filter.copy(machine = field) }),
    Account({ it.account }, { filter, field -> filter.copy(account = field) }),
    Agent({ it.agent }, { filter, field -> filter.copy(agent = field) }),
    ;

    /** Whether one button stands for both. */
    internal fun isSame(a: String, b: String): Boolean = when (this) {
        // Matched whatever their case, as each collector has its own.
        Category, Attention, Switches -> a.equals(b, ignoreCase = true)
        // Finished and idle read as one.
        State -> a == b || setOf(a, b) == setOf(SessionState.Finished.wire, SessionState.Idle.wire)
        else -> a == b
    }
}

/** What a filter says of one value. */
enum class Choice {
    Any,
    Only,
    Not,
    ;

    /** After a tap. */
    val next: Choice get() = entries[(ordinal + 1) % entries.size]
}

data class FilterValue(
    val value: String,
    /** Chosen before, and nothing has it now. */
    val isGone: Boolean,
)

fun SessionFilter.choiceOf(field: FilterField, value: String): Choice {
    val chosen = field.of(this)
    return when {
        chosen.exclude.any { field.isSame(it, value) } -> Choice.Not
        chosen.include.any { field.isSame(it, value) } -> Choice.Only
        else -> Choice.Any
    }
}

fun SessionFilter.with(field: FilterField, value: String, choice: Choice): SessionFilter {
    val chosen = field.of(this)
    fun List<String>.and(isIn: Boolean) = filterNot { field.isSame(it, value) } + listOfNotNull(value.takeIf { isIn })
    return field.put(
        this,
        SessionFilter.Field(chosen.include.and(choice == Choice.Only), chosen.exclude.and(choice == Choice.Not)),
    )
}

/** The archived sessions stand among the work statuses of the form, as "Hidden", but the collector has no such status: they show with the others, alone, or not. */
val SessionListSettings.archivedChoice: Choice
    get() = when {
        !archived -> Choice.Not
        onlyArchived -> Choice.Only
        else -> Choice.Any
    }

fun SessionListSettings.withArchived(choice: Choice) = copy(archived = choice != Choice.Not, onlyArchived = choice == Choice.Only)

/** Archived sessions that show with the others are no filter, so they stay. */
fun SessionListSettings.withoutFilter(): SessionListSettings =
    copy(filter = SessionFilter()).let { if (archivedChoice == Choice.Only) it.withArchived(Choice.Not) else it }

/** What a filter can be made of now. */
data class FilterValues(private val known: Map<FilterField, List<String>>, private val oldProjects: Set<String> = emptySet()) {
    /**
     * Those of [field] that there are, and after them the ones that [filter] names, or that are in
     * [seen], which nothing has any more, or which are old projects.
     */
    fun of(field: FilterField, filter: SessionFilter, seen: Collection<String> = emptyList()): List<FilterValue> {
        val values = known.getValue(field).map { FilterValue(it, isGone = false) }.toMutableList()
        for (value in field.of(filter).let { it.include + it.exclude } + seen) {
            if (values.none { field.isSame(it.value, value) }) {
                values += FilterValue(value, isGone = field != FilterField.Project || value !in oldProjects)
            }
        }
        return values
    }

    fun offers(field: FilterField, filter: SessionFilter): Boolean = field.of(filter) != SessionFilter.Field() || when (field) {
        // It only counts once there are several.
        FilterField.Agent -> known.getValue(field).size > 1
        // Empty until they are loaded, and then nothing offers them.
        FilterField.Attention, FilterField.Switches -> known.getValue(field).isNotEmpty()
        else -> true
    }

    companion object {
        fun from(
            sessions: Collection<Session>,
            categories: Categories,
            attention: AttentionChoices = AttentionChoices(),
            oldProjects: Set<String> = emptySet(),
        ): FilterValues {
            val byLetters = Collator.getInstance()
            fun values(of: (Session) -> String) =
                sessions.map(of).distinct().sortedWith(compareBy<String, String>(byLetters) { it }.thenBy { it })
            // By what the buttons say.
            val projects = sessions.map { it.project }.distinct()
                .sortedWith(compareBy<String, String>(byLetters) { Texts.project(it) }.thenBy { it })
            return FilterValues(
                mapOf(
                    // Idle takes a finished turn too.
                    FilterField.State to (SessionState.entries - SessionState.Finished).sortedBy(::stateRank).map { it.wire },
                    FilterField.Active to listOf(SessionFilter.ACTIVE_NOW),
                    FilterField.Status to StatusKind.entries.map { it.wire },
                    // A session says nothing of the default level, so the filter calls it "".
                    FilterField.Attention to attention.levels.map { if (it.isDefault) "" else it.id },
                    FilterField.Switches to attention.switches.map { it.id },
                    FilterField.Category to categories.categories.map { it.name } + "",
                    FilterField.Project to projects - oldProjects,
                    FilterField.Machine to values(Session::machine),
                    FilterField.Account to values(Session::account),
                    FilterField.Agent to values(Session::agent),
                ),
                oldProjects,
            )
        }
    }
}

/** The names of categories that [filter] asks for and that the collector does not have. */
fun Categories.missingFrom(filter: SessionFilter): List<String> =
    filter.category.include.filter { name -> name.isNotEmpty() && categories.none { it.name.equals(name, ignoreCase = true) } }

/** The ages that a filter can have, with [current], which another version can have written. */
fun filterAges(current: Duration): List<Duration> =
    (listOf(0L, 1, 4, 24, 3 * 24, 7 * 24, 30 * 24).map(Duration::ofHours) + current).distinct().sorted()

/**
 * What the level at [depth] can be: what those outside it do not have. By attention only where the
 * collector has levels, or where the groups go by it already.
 */
fun levelsAt(group: List<GroupLevel>, depth: Int, hasAttention: Boolean): List<GroupLevel> =
    GroupLevel.entries.filter { it != GroupLevel.Attention || hasAttention || it in group } - group.take(depth).toSet()

/** With [level] at [depth], from where it was further in. Null ends the groups there. */
fun withLevel(group: List<GroupLevel>, depth: Int, level: GroupLevel?): List<GroupLevel> =
    if (level == null) group.take(depth) else (group.take(depth) + level + group.drop(depth + 1).filter { it != level }).distinct()
