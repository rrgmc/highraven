package com.rangelreale.highraven.meaning

import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject

enum class GroupLevel(override val wire: String) : Named {
    Category("category"),
    Project("project"),
    Machine("machine"),
    Account("account"),
    Status("status"),
    State("state"),
    Agent("agent"),
}

enum class SessionOrder(
    override val wire: String,
    /**
     * Whether it can go the other way. Those that put what is mine to do first cannot: the other way
     * round would only bury it.
     */
    val canReverse: Boolean = false,
) : Named {
    NeedsInput("needs_input"),
    Status("status"),

    /** What may end soonest, by [Session.timeLeft], and then those that it cannot tell of. */
    Finish("finish"),
    LastActivity("last_activity", canReverse = true),
    Start("start", canReverse = true),
    Title("title", canReverse = true),
}

/** The settings of a view of the sessions, in the format of the desktop's panels. */
data class SessionListSettings(
    val filter: SessionFilter = SessionFilter(),
    /** Outermost first. */
    val group: List<GroupLevel> = listOf(GroupLevel.Project, GroupLevel.Machine),
    val order: SessionOrder = SessionOrder.NeedsInput,
    /** The oldest first, or Z to A. Kept with an order that cannot go the other way. */
    val reversed: Boolean = false,
    /** Whether the step that a session works on shows. */
    val tasks: Boolean = true,
    val summaries: Boolean = true,
    val repositories: Boolean = true,
    val ended: Boolean = true,
    val archived: Boolean = false,
    /** The paths of groups; the newest last. */
    val collapsed: List<String> = emptyList(),
    /** The paths of groups that go before the others at their level. */
    val pinned: List<String> = emptyList(),
    /** As it was read. What only a newer version knows of it is written back. */
    val stored: JsonObject = NoJson,
) {
    val isReversed: Boolean get() = reversed && order.canReverse

    fun withCollapsed(path: String, isCollapsed: Boolean) = copy(collapsed = collapsed.with(path, isCollapsed))

    fun withPinned(path: String, isPinned: Boolean) = copy(pinned = pinned.with(path, isPinned))

    fun toJson(): JsonObject {
        val written = buildJsonObject {
            val merged = filter.toJson(stored.obj("filter"))
            if (merged.isNotEmpty()) put("filter", merged)
            put("group", jsonTexts(group.map { it.wire }))
            put("order", JsonPrimitive(order.wire))
            say("reversed", reversed)
            put("tasks", JsonPrimitive(tasks))
            put("summaries", JsonPrimitive(summaries))
            put("repositories", JsonPrimitive(repositories))
            put("ended", JsonPrimitive(ended))
            put("archived", JsonPrimitive(archived))
            say("collapsed", jsonTexts(collapsed))
            say("pinned", jsonTexts(pinned))
        }
        // Those that are left out when they say nothing.
        return JsonObject(stored - setOf("filter", "reversed", "collapsed", "pinned") + written)
    }

    companion object {
        fun fromJson(json: JsonObject): SessionListSettings {
            val default = SessionListSettings()
            return SessionListSettings(
                filter = SessionFilter.fromJson(json.obj("filter")),
                group = if (json["group"] is JsonArray) {
                    json.texts("group").mapNotNull { named<GroupLevel>(it) }.distinct()
                } else {
                    default.group
                },
                order = named<SessionOrder>(json.text("order")) ?: default.order,
                reversed = json.flagOrNull("reversed") ?: default.reversed,
                tasks = json.flagOrNull("tasks") ?: default.tasks,
                summaries = json.flagOrNull("summaries") ?: default.summaries,
                repositories = json.flagOrNull("repositories") ?: default.repositories,
                ended = json.flagOrNull("ended") ?: default.ended,
                archived = json.flagOrNull("archived") ?: default.archived,
                collapsed = json.texts("collapsed"),
                pinned = json.texts("pinned"),
                stored = json,
            )
        }
    }
}

// More than anyone looks at: groups come and go, and their paths would pile up.
private const val MAX_PATHS = 200

private fun List<String>.with(path: String, isIn: Boolean): List<String> =
    (this - path + listOfNotNull(path.takeIf { isIn })).takeLast(MAX_PATHS)

/**
 * A tab with one panel (docs/mobile.md, "Views"). A type that is not known here, and all that it
 * has, stays as it is.
 */
data class View(
    val id: String,
    val name: String,
    /** [SESSIONS], or a type that shows as unknown. */
    val type: String,
    /** Those of its type: [SessionListSettings] for the sessions. */
    val settings: JsonObject = NoJson,
    /** As it was read. */
    val stored: JsonObject = NoJson,
) {
    fun toJson(): JsonObject = buildJsonObject {
        for ((key, value) in stored) put(key, value)
        put("id", JsonPrimitive(id))
        put("name", JsonPrimitive(name))
        put("type", JsonPrimitive(type))
        // Those of a newer version may have another form, and stay too.
        if (settings != stored.obj("settings")) put("settings", settings)
    }

    companion object {
        const val SESSIONS = "sessions"

        fun fromJson(json: JsonObject) =
            View(json.text("id"), json.text("name"), json.text("type"), json.obj("settings"), json)
    }
}

/** Every view of this device, in the order of its tabs. */
data class Views(
    val views: List<View> = emptyList(),
    /** As it was read. */
    val stored: JsonObject = NoJson,
) {
    fun toJson(): JsonObject = JsonObject(
        mapOf("version" to JsonPrimitive(1)) + stored + mapOf("views" to JsonArray(views.map { it.toJson() })),
    )

    companion object {
        fun fromJson(json: JsonObject) = Views(json.objects("views").map(View::fromJson), json)
    }
}
