package com.rangelreale.highraven.meaning

import java.time.Instant
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject

/** How a view of the counts shows its groups. The innermost ones are the boxes, or the columns of a table. */
enum class CountsView(override val wire: String) : Named {
    /** Large ones below the name of their group. */
    Boxes("boxes"),

    /** Small ones. */
    Lines("lines"),

    /** Large ones, in a card for each group. */
    Cards("cards"),

    /** A number for each group and column. */
    Table("table"),
}

/** The settings of a view of the counts, in the format of the desktop's panels. */
data class SessionCountsSettings(
    val filter: SessionFilter = SessionFilter(),
    /** Outermost first. */
    val group: List<GroupLevel> = listOf(GroupLevel.Project, GroupLevel.Status),
    val view: CountsView = CountsView.Boxes,
    /** The text in the boxes. The numbers of a table always are. */
    val centered: Boolean = false,
    /** Whether a group has the icon that was chosen for its pill or its level, or an agent its logo. */
    val groupIcons: Boolean = false,
    /** These two as in [SessionListSettings]. */
    val archived: Boolean = false,
    val onlyArchived: Boolean = false,
    /** As it was read. What only a newer version knows of it is written back. */
    val stored: JsonObject = NoJson,
) {
    /** Those of a list of the sessions that count. */
    val asList: SessionListSettings
        get() = SessionListSettings(filter = filter, group = group, groupIcons = groupIcons, archived = archived, onlyArchived = onlyArchived)

    /** With what the form of a filter changed in [asList]. */
    fun withList(list: SessionListSettings) =
        copy(filter = list.filter, group = list.group, archived = list.archived, onlyArchived = list.onlyArchived)

    fun toJson(): JsonObject {
        val before = fromJson(stored)
        val written = buildJsonObject {
            val merged = filter.toJson(stored.obj("filter"))
            if (merged.isNotEmpty()) put("filter", merged)
            // What was not changed stays as a newer version wrote it, with the names that are not known here.
            put("group", stored["group"]?.takeIf { group == before.group } ?: jsonTexts(group.map { it.wire }))
            when {
                view == before.view -> stored["view"]?.let { put("view", it) }
                view != CountsView.Boxes -> put("view", JsonPrimitive(view.wire))
            }
            say("centered", centered)
            say("group_icons", groupIcons)
            say("archived", archived)
            say("archived_only", archived && onlyArchived)
        }
        // Those that are left out when they say nothing.
        return JsonObject(stored - setOf("filter", "view", "centered", "group_icons", "archived", "archived_only") + written)
    }

    companion object {
        fun fromJson(json: JsonObject): SessionCountsSettings {
            val default = SessionCountsSettings()
            val isArchived = json.flagOrNull("archived") == true
            return SessionCountsSettings(
                filter = SessionFilter.fromJson(json.obj("filter")),
                group = if (json["group"] is JsonArray) {
                    json.texts("group").mapNotNull { named<GroupLevel>(it) }.distinct()
                } else {
                    default.group
                },
                view = named<CountsView>(json.text("view")) ?: default.view,
                centered = json.flagOrNull("centered") == true,
                groupIcons = json.flagOrNull("group_icons") == true,
                archived = isArchived,
                onlyArchived = isArchived && json.flagOrNull("archived_only") == true,
                stored = json,
            )
        }
    }
}

/** How many sessions each group has. */
data class SessionCounts(
    /** The groups, each before those in it. */
    val groups: List<SessionList.GroupRow>,
    /** The innermost groups wherever they are, in their order: the columns of a table. None with less than two levels. */
    val columns: List<SessionList.GroupRow>,
    val count: Int,
    val needsInput: Int,
) {
    /** What shows, from the top. */
    sealed interface Part

    /** Of a group that has others with boxes in it. */
    data class Heading(val row: SessionList.GroupRow) : Part

    /** The groups with boxes that are in the same one. */
    data class Block(val groups: List<Named>) : Part

    /** A group with its boxes. Its [row] is null where there is only one level, and so no name. */
    data class Named(val row: SessionList.GroupRow?, val boxes: List<SessionList.GroupRow>)

    /** For groups by [levels]. Without any, there is one box with all sessions. */
    fun parts(levels: List<GroupLevel>): List<Part> {
        if (count == 0) return emptyList()
        if (levels.isEmpty()) return listOf(Block(listOf(Named(null, listOf(allOf(this))))))
        if (levels.size == 1) return listOf(Block(listOf(Named(null, groups))))
        val names = levels.size - 2
        val parts = mutableListOf<Part>()
        var at = 0
        while (at < groups.size) {
            if (groups[at].depth < names) {
                parts += Heading(groups[at++])
                continue
            }
            val named = mutableListOf<Named>()
            while (at < groups.size && groups[at].depth == names) {
                val row = groups[at]
                val boxes = groups.drop(at + 1).takeWhile { it.depth > names }
                named += Named(row, boxes)
                at += 1 + boxes.size
            }
            parts += Block(named)
        }
        return parts
    }

    /** "shop · Working", of the group and those around it. */
    fun nameOf(row: SessionList.GroupRow): String = around(row).joinToString(" · ") { it.label }

    /** "example/shop · Working", as TalkBack says it. */
    fun fullNameOf(row: SessionList.GroupRow): String = around(row).joinToString(" · ") { it.fullName }

    private fun around(row: SessionList.GroupRow) = groups.filter { row.path.startsWith(it.path + "/") } + row
}

private fun allOf(counts: SessionCounts) = SessionList.GroupRow(
    depth = 0,
    // It is no group, so nothing goes by its level.
    level = GroupLevel.Status,
    value = "",
    label = Texts.ALL_SESSIONS,
    color = "",
    icon = "",
    path = "",
    count = counts.count,
    needsInput = counts.needsInput,
    // Counts have no such badge.
    surelyNeedsMe = 0,
    stuck = 0,
    isCollapsed = false,
    isPinned = false,
)

/**
 * How many of the sessions show at [now] in each group. The same rule as on the desktop, which
 * `tests/cases/counts.json` compares.
 */
fun sessionCountsOf(
    sessions: Collection<Session>,
    categories: Categories,
    settings: SessionCountsSettings,
    now: Instant,
    search: SessionSearch = SessionSearch(),
    attention: AttentionChoices = AttentionChoices(),
    looks: PillLooks = PillLooks(),
): SessionCounts {
    val list = settings.asList
    val shown = sessions.filter { list.letsIn(it, now) && search.matches(it) }
    fun groupedBy(levels: List<GroupLevel>) =
        groupRows(shown, categories, list.copy(group = levels), attention, looks, rowOf = null).filterIsInstance<SessionList.GroupRow>()
    return SessionCounts(
        groupedBy(settings.group),
        if (settings.group.size > 1) groupedBy(settings.group.takeLast(1)) else emptyList(),
        shown.size,
        shown.count { it.countsAsNeedingInput },
    )
}

/**
 * How many of [count] boxes, each at least [least] wide, are in each line. Every line is as wide as the [width], and
 * has about as many as the others. They are all in one line where that leaves each of them [cut], with a name that is
 * cut but can be read.
 */
fun boxesInLines(count: Int, least: Int, width: Int, gap: Int, cut: Int = least): List<Int> {
    if (count == 0) return emptyList()
    if (count * (cut + gap) - gap <= width) return listOf(count)
    val most = ((width + gap) / (least + gap)).coerceIn(1, count)
    val lines = (count + most - 1) / most
    return List(lines) { count / lines + if (it < count % lines) 1 else 0 }
}
