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
    Attention("attention"),
    Agent("agent"),
}

enum class SessionOrder(
    override val wire: String,
    /**
     * Whether it can go the other way. The status puts what is mine to do first, and the other way
     * round would only bury it.
     */
    val canReverse: Boolean = false,
) : Named {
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
    val group: List<GroupLevel> = listOf(GroupLevel.Project),
    /**
     * Those that need input go before the others and the ended ones after them, whatever the order
     * and its direction, which then hold within each part.
     */
    val needsInputFirst: Boolean = true,
    val order: SessionOrder = SessionOrder.LastActivity,
    /** The oldest first, or Z to A. Kept with an order that cannot go the other way. */
    val reversed: Boolean = false,
    // From here to the symbols: how a session looked before there were layouts. Only the conversion of an
    // older version uses them, and they are kept for that version.
    /** Whether the step that a session works on shows. */
    val tasks: Boolean = true,
    val summaries: Boolean = true,
    val repositories: Boolean = true,
    /** The pull requests and checks, with the repositories or without. */
    val pulls: Boolean = true,
    /** How full its context is. */
    val context: Boolean = true,
    /** How long ago it was active. On the desktop also how long it worked, which no row here has. */
    val times: Boolean = true,
    /** How the state and the status show. Written only when it was chosen for this view. */
    val symbols: SymbolChoice = SymbolChoice(),
    /** The ID of its [SessionLayout]; empty to follow the default. */
    val layout: String = "",
    val archived: Boolean = false,
    /** Only the archived ones, and those with the work statuses that the filter asks for. Counts only with [archived]. */
    val onlyArchived: Boolean = false,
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

    /** Every group that shows for these sessions, or none. The inner ones too, so that opening one shows only its groups. */
    fun withAllCollapsed(paths: Collection<String>) = copy(collapsed = paths.toList().takeLast(MAX_PATHS))

    fun toJson(): JsonObject {
        val before = fromJson(stored)
        val written = buildJsonObject {
            val merged = filter.toJson(stored.obj("filter"))
            if (merged.isNotEmpty()) put("filter", merged)
            // What was not changed stays as a newer version wrote it, with the names that are not known here.
            put("group", stored["group"]?.takeIf { group == before.group } ?: jsonTexts(group.map { it.wire }))
            put("needs_input_first", JsonPrimitive(needsInputFirst))
            put("order", stored["order"]?.takeIf { order == before.order && !hasOldOrder(stored) } ?: JsonPrimitive(order.wire))
            say("reversed", reversed)
            put("tasks", JsonPrimitive(tasks))
            put("summaries", JsonPrimitive(summaries))
            put("repositories", JsonPrimitive(repositories))
            put("pulls", JsonPrimitive(pulls))
            put("context", JsonPrimitive(context))
            put("times", JsonPrimitive(times))
            symbols.writeTo(this)
            if (layout == before.layout) stored[LAYOUT]?.let { put(LAYOUT, it) } else say(LAYOUT, layout)
            put("archived", JsonPrimitive(archived))
            // Apart, so that an older version shows them with the others.
            say("archived_only", archived && onlyArchived)
            say("collapsed", jsonTexts(collapsed))
            say("pinned", jsonTexts(pinned))
        }
        // Those that are left out when they say nothing, and the one that the filter says now.
        return JsonObject(stored - setOf("filter", "reversed", "archived_only", "collapsed", "pinned", "ended", LAYOUT) - SymbolChoice.KEYS + written)
    }

    companion object {
        internal const val LAYOUT = "layout"

        fun fromJson(json: JsonObject): SessionListSettings {
            val default = SessionListSettings()
            val order = named<SessionOrder>(json.text("order"))
            return SessionListSettings(
                filter = filterOf(json),
                group = if (json["group"] is JsonArray) {
                    json.texts("group").mapNotNull { named<GroupLevel>(it) }.distinct()
                } else {
                    default.group
                },
                needsInputFirst = json.flagOrNull("needs_input_first") ?: (order == null),
                order = order ?: default.order,
                // The old order had no other way, whatever was kept beside it.
                reversed = !hasOldOrder(json) && json.flagOrNull("reversed") ?: default.reversed,
                tasks = json.flagOrNull("tasks") ?: default.tasks,
                summaries = json.flagOrNull("summaries") ?: default.summaries,
                repositories = json.flagOrNull("repositories") ?: default.repositories,
                // Before this switch, a view without the repositories had none of these either.
                pulls = json.flagOrNull("pulls") ?: json.flagOrNull("repositories") ?: default.pulls,
                context = json.flagOrNull("context") ?: default.context,
                times = json.flagOrNull("times") ?: default.times,
                symbols = SymbolChoice.fromJson(json),
                layout = json.text(LAYOUT),
                archived = json.flagOrNull("archived") ?: default.archived,
                onlyArchived = json.flagOrNull("archived") == true && json.flagOrNull("archived_only") == true,
                collapsed = json.texts("collapsed"),
                pinned = json.texts("pinned"),
                stored = json,
            )
        }

        /** Once "needs_input" was an order of its own, and the others did without it. */
        private fun hasOldOrder(json: JsonObject) = json.text("order") == "needs_input"

        /** Once there was a switch of its own for the ended ones. Off, it was the same as leaving them out here. */
        private fun filterOf(json: JsonObject): SessionFilter {
            val filter = SessionFilter.fromJson(json.obj("filter"))
            val ended = SessionState.Ended.wire
            if (json.flagOrNull("ended") != false || ended in filter.state.exclude) return filter
            return filter.copy(state = filter.state.copy(exclude = filter.state.exclude + ended))
        }
    }
}

// More than anyone looks at: groups come and go, and their paths would pile up.
private const val MAX_PATHS = 200

private fun List<String>.with(path: String, isIn: Boolean): List<String> =
    (this - path + listOfNotNull(path.takeIf { isIn })).takeLast(MAX_PATHS)

/** [name], or with the first number that is not in [used]: "Sessions 2". */
internal fun freeName(name: String, used: Set<String>): String {
    if (name !in used) return name
    val base = name.replace(Regex(" \\d{1,3}$"), "")
    return generateSequence(2) { it + 1 }.map { "$base $it" }.first { it !in used }
}

/**
 * A tab with one panel (docs/mobile.md, "Views"). A type that is not known here, and all that it
 * has, stays as it is.
 */
data class View(
    val id: String,
    val name: String,
    /** [SESSIONS] or another one here, or a type that shows as unknown. */
    val type: String,
    /** Those of its type: [SessionListSettings] for the sessions, [FeedSettings] for the activity and the notifications. */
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
        const val ACTIVITY = "activity"
        const val NOTIFICATIONS = "notifications"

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
    operator fun get(id: String): View? = views.find { it.id == id }

    fun changed(id: String, how: (View) -> View) = copy(views = views.map { if (it.id == id) how(it) else it })

    /** At the end, or right after the view [after]. */
    fun added(view: View, after: String? = null): Views {
        val at = views.indexOfFirst { it.id == after }
        return copy(views = if (at < 0) views + view else views.take(at + 1) + view + views.drop(at + 1))
    }

    /** With all that it has, also what is not known here. */
    fun duplicated(id: String, newId: String): Views {
        val view = this[id] ?: return this
        return added(view.copy(id = newId, name = freeName(view.name)), after = id)
    }

    /** By so many places, and never past either end. */
    fun moved(id: String, by: Int): Views {
        val at = views.indexOfFirst { it.id == id }
        if (at < 0) return this
        val others = views.toMutableList()
        others.add((at + by).coerceIn(views.indices), others.removeAt(at))
        return copy(views = others)
    }

    /** The last one stays. */
    fun without(id: String): Views = if (views.size > 1) copy(views = views.filter { it.id != id }) else this

    /** [name], or with the first number that no view has: "Sessions 2". */
    fun freeName(name: String): String = freeName(name, views.map { it.name }.toSet())

    fun toJson(): JsonObject = JsonObject(
        mapOf("version" to JsonPrimitive(1)) + stored + mapOf("views" to JsonArray(views.map { it.toJson() })),
    )

    companion object {
        fun fromJson(json: JsonObject) = Views(json.objects("views").map(View::fromJson), json)
    }
}
