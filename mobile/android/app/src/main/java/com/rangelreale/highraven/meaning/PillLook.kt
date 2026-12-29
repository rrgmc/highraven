package com.rangelreale.highraven.meaning

import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject

/** How the pill of one project, account, agent or machine looks (docs/pills.md). */
data class PillLook(
    /** Of the icon set, or that of a [PillImage]; empty for the field's own. */
    val icon: String = "",
    val shows: Shows = Shows.Name,
    /** My own, usually a short one. */
    val text: String = "",
) {
    enum class Shows(override val wire: String) : Named {
        /** Its own, which of a project is the short one. */
        Name("name"),

        /** [text] */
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

    /** What a group of this [name] is called: as its pill, but a heading is never an icon alone. */
    fun headingFor(name: String): String = if (shows == Shows.Icon) name else labelFor(name)

    companion object {
        /** The longest [text], in characters. A project has room for its account too. */
        const val MOST_TEXT = 64
    }
}

/**
 * The look of one pill, as `PUT /looks` takes it (docs/protocol.md, "Looks"). It has no image: the collector knows
 * the one of the icon's ID.
 */
data class ChosenLook(
    /** "project", "machine", "account" or "agent". */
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

/** The looks that were chosen, each for a field and its value, and the images that they have, by their IDs. */
data class PillLooks(
    private val looks: Map<Pair<String, String>, PillLook> = emptyMap(),
    private val images: Map<String, PillImage> = emptyMap(),
) {
    /** Null for an icon that is none, and for one that did not come with the looks. */
    fun imageOf(icon: String): PillImage? = images[icon]

    /** A plain one when none was chosen. */
    fun of(field: String, value: String): PillLook = looks[field to value] ?: PillLook()

    /** A plain one takes away what was chosen. */
    fun with(chosen: ChosenLook): PillLooks {
        val key = chosen.field to chosen.value
        return copy(looks = if (chosen.look.isPlain) looks - key else looks + (key to chosen.look))
    }

    /** As `GET /looks` gives them. */
    fun toJson(): JsonObject = JsonObject(
        mapOf(
            "looks" to JsonArray(
                looks.map { (key, look) ->
                    val json = ChosenLook(key.first, key.second, look).toJson()
                    val image = images[look.icon] ?: return@map json
                    JsonObject(json + ("image" to JsonPrimitive(image.base64)))
                },
            ),
        ),
    )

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
            json.objects("looks").mapNotNull { PillImage.of(it.text("icon"), it.text("image")) }.associateBy { it.id },
        )
    }
}
