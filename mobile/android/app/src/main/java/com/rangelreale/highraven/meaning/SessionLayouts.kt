package com.rangelreale.highraven.meaning

import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive

/** A look with a name, which the views of the sessions choose (docs/design.md, "Session layouts"). */
data class SessionLayout(
    val id: String,
    val name: String,
    val look: SessionLook,
    /** It cannot be changed, renamed or deleted. */
    val isBuiltIn: Boolean = false,
    /** As it was read. What only a newer version knows of it is written back. */
    val stored: JsonObject = NoJson,
) {
    /** As they are saved. Two layouts that have the same ones look the same, also in a newer version. */
    val choices: JsonObject get() = look.toJson(stored.obj("choices"))

    fun toJson(): JsonObject =
        JsonObject(stored + mapOf("id" to JsonPrimitive(id), "name" to JsonPrimitive(name), "choices" to choices))

    companion object {
        fun fromJson(json: JsonObject) = SessionLayout(
            id = json.text("id"),
            name = layoutName(json.text("name")),
            look = SessionLook.fromJson(json.obj("choices")),
            stored = json,
        )
    }
}

/** The layouts of this device, and which one is the default. */
data class SessionLayouts(
    /** Without the built-in ones. */
    val own: List<SessionLayout> = emptyList(),
    /** The ID of the default one, which can be gone: see [standard]. */
    val defaultId: String = FULL,
    /** As it was read. */
    val stored: JsonObject = NoJson,
) {
    /** The built-in ones first. */
    val all: List<SessionLayout> get() = BUILT_IN + own

    operator fun get(id: String): SessionLayout? = all.find { it.id == id }

    /** The default one: Full when that is gone. */
    val standard: SessionLayout get() = this[defaultId] ?: BUILT_IN.first()

    /** The one of a view that names [id]: the default when that is empty, or gone. */
    fun used(id: String): SessionLayout = this[id] ?: standard

    /** At the end. A name that is taken gets a number. */
    fun added(newId: String, name: String, look: SessionLook) = with(SessionLayout(newId, layoutName(name), look))

    /** With all that it has, also what is not known here. */
    fun duplicated(id: String, newId: String): SessionLayouts =
        this[id]?.let { with(it.copy(id = newId, isBuiltIn = false)) } ?: this

    private fun with(layout: SessionLayout) = copy(own = own + layout.copy(name = freeName(layout.name)))

    // Those that follow do nothing to a built-in one.

    /** An empty name does nothing. */
    fun renamed(id: String, name: String): SessionLayouts {
        val clean = cleanLine(name, LONGEST_NAME)
        return if (clean.isEmpty()) this else changed(id) { it.copy(name = freeName(clean, except = id)) }
    }

    fun withLook(id: String, look: SessionLook) = changed(id) { it.copy(look = look) }

    private fun changed(id: String, how: (SessionLayout) -> SessionLayout) =
        copy(own = own.map { if (it.id == id) how(it) else it })

    /** Its views follow the default from then on. When it was the default, Full is that. */
    fun without(id: String): SessionLayouts {
        val left = own.filter { it.id != id }
        return if (left.size == own.size) this else copy(own = left, defaultId = if (defaultId == id) FULL else defaultId)
    }

    fun withDefault(id: String): SessionLayouts = if (this[id] == null) this else copy(defaultId = id)

    /** The one that has this look and nothing that is not known here. */
    fun findByLook(look: SessionLook): SessionLayout? = look.toJson().let { choices -> all.find { it.choices == choices } }

    private fun freeName(name: String, except: String = "") =
        freeName(name, all.filter { it.id != except }.map { it.name }.toSet())

    /** Whether the views from before there were layouts have got theirs: see [convertedLooks]. */
    val isConverted: Boolean get() = stored.flag(CONVERTED)

    fun converted() = copy(stored = JsonObject(stored + (CONVERTED to JsonPrimitive(true))))

    fun toJson(): JsonObject = JsonObject(
        mapOf("version" to JsonPrimitive(1)) + stored +
            mapOf("default" to JsonPrimitive(defaultId), "layouts" to JsonArray(own.map { it.toJson() })),
    )

    companion object {
        const val FULL = "full"
        private const val CONVERTED = "converted"

        /**
         * With the IDs, names and purposes of the desktop's, and values for a small screen
         * (docs/mobile.md, "What the built-in layouts show").
         */
        private val BUILT_IN: List<SessionLayout> = listOf(
            SessionLayout(FULL, "Full", SessionLook(), isBuiltIn = true),
            // As many sessions as fit: two lines for most of them.
            SessionLayout(
                "compact",
                "Compact",
                SessionLook(
                    state = SessionLook.Mark.Symbol,
                    status = SessionLook.Mark.Symbol,
                    project = SessionLook.Field.WhenDifferent,
                    account = SessionLook.Field.Hidden,
                    machine = SessionLook.Field.WhenDifferent,
                    progress = SessionLook.Progress.Count,
                    summary = false,
                    repositories = SessionLook.Repositories.Hidden,
                    pulls = SessionLook.Pulls.Problems,
                    checks = SessionLook.ChecksShown.UnlessPassed,
                    context = SessionLook.Context.From80,
                ),
                isBuiltIn = true,
            ),
            // What matters now. A pull request with a problem is told by the status, which stays in words.
            SessionLayout(
                "calm",
                "Calm",
                SessionLook(
                    state = SessionLook.Mark.Symbol,
                    project = SessionLook.Field.WhenDifferent,
                    account = SessionLook.Field.Hidden,
                    machine = SessionLook.Field.Hidden,
                    progress = SessionLook.Progress.Hidden,
                    repositories = SessionLook.Repositories.Hidden,
                    pulls = SessionLook.Pulls.Hidden,
                    context = SessionLook.Context.From80,
                    spacing = SessionLook.Spacing.Medium,
                ),
                isBuiltIn = true,
            ),
            // The branches and their checks, those with a problem first.
            SessionLayout(
                "pull_requests",
                "Pull requests",
                SessionLook(
                    state = SessionLook.Mark.Symbol,
                    project = SessionLook.Field.WhenDifferent,
                    account = SessionLook.Field.Hidden,
                    machine = SessionLook.Field.Hidden,
                    progress = SessionLook.Progress.Hidden,
                    summary = false,
                    repositories = SessionLook.Repositories.AtMost,
                    mostRepositories = 5,
                    context = SessionLook.Context.Hidden,
                ),
                isBuiltIn = true,
            ),
        )

        /**
         * Leaves out one without an ID, or with that of another. One that has the name of another gets
         * a number, as the built-in ones cannot be renamed.
         */
        fun fromJson(json: JsonObject): SessionLayouts {
            val empty = SessionLayouts(defaultId = json.text("default").ifEmpty { FULL }, stored = json)
            return json.objects("layouts").map(SessionLayout::fromJson).fold(empty) { layouts, layout ->
                if (layout.id.isEmpty() || layouts[layout.id] != null) layouts else layouts.with(layout)
            }
        }
    }
}

/** How many views of the sessions look as the layout [id] says, also those that follow the default. */
fun Views.countUsing(id: String, layouts: SessionLayouts): Int =
    views.count { it.type == View.SESSIONS && layouts.used(it.settings.text(SessionListSettings.LAYOUT)).id == id }

private const val LONGEST_NAME = 80

/** In one line, and never empty. */
private fun layoutName(name: String) = cleanLine(name, LONGEST_NAME).ifEmpty { "Layout" }
