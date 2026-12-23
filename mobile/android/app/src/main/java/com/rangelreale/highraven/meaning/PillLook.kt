package com.rangelreale.highraven.meaning

import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject

/** How the pill of one project, machine or account looks (docs/pills.md). */
data class PillLook(
    /** Of the icon set; empty for the field's own. */
    val icon: String = "",
    val shows: Shows = Shows.Name,
    /** The short one. */
    val text: String = "",
) {
    enum class Shows(override val wire: String) : Named {
        /** In full. */
        Name("name"),

        /** The short one. */
        Text("text"),

        /** Alone. */
        Icon("icon"),
    }

    /** Whether it changes nothing. */
    val isPlain: Boolean get() = icon.isEmpty() && shows == Shows.Name

    /** What to write for this name: nothing for an icon alone. */
    fun labelFor(name: String): String = when (shows) {
        Shows.Name -> name
        Shows.Text -> text.ifEmpty { name }
        Shows.Icon -> ""
    }

    companion object {
        /** The longest short text, in characters. */
        const val MOST_TEXT = 24
    }
}

/** The look of one pill, as `PUT /looks` takes it and `GET /looks` gives it (docs/protocol.md, "Looks"). */
data class ChosenLook(
    /** "project", "machine" or "account", and "agent", which has no pill here. */
    val field: String,
    /** "laptop" */
    val value: String,
    val look: PillLook,
) {
    fun toJson(): JsonObject = buildJsonObject {
        put("field", JsonPrimitive(field))
        put("value", JsonPrimitive(value))
        put("shows", JsonPrimitive(look.shows.wire))
        say("icon", look.icon)
        say("text", look.text)
    }
}

/** The looks that were chosen, each for a field and its value. */
data class PillLooks(private val looks: Map<Pair<String, String>, PillLook> = emptyMap()) {
    /** A plain one when none was chosen. */
    fun of(field: String, value: String): PillLook = looks[field to value] ?: PillLook()

    /** A plain one takes away what was chosen. */
    fun with(chosen: ChosenLook): PillLooks {
        val key = chosen.field to chosen.value
        return PillLooks(if (chosen.look.isPlain) looks - key else looks + (key to chosen.look))
    }

    /** As `GET /looks` gives them. */
    fun toJson(): JsonObject =
        JsonObject(mapOf("looks" to JsonArray(looks.map { (key, look) -> ChosenLook(key.first, key.second, look).toJson() })))

    companion object {
        /** Skips what it cannot use, as a newer collector may know more. */
        fun fromJson(json: JsonObject): PillLooks = PillLooks(
            json.objects("looks").mapNotNull { one ->
                val look = PillLook(
                    one.text("icon"),
                    named<PillLook.Shows>(one.text("shows")) ?: PillLook.Shows.Name,
                    cleanName(one.text("text"), PillLook.MOST_TEXT),
                )
                val key = one.text("field") to one.text("value")
                (key to look).takeUnless { key.first.isEmpty() || key.second.isEmpty() || look.isPlain }
            }.toMap(),
        )
    }
}
