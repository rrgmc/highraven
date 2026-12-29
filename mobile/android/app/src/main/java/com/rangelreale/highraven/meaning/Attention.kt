package com.rangelreale.highraven.meaning

import java.time.Instant
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject

// How much a session may disturb me (docs/protocol.md, "Attention"). The collector says which levels
// and switches there are, and what each does. No code here names one of
// them, but for the favorites, which a list can put first.

/** The switch of a session that I want to find again. */
internal const val FAVORITE_SWITCH = "favorite"

/** The level that I gave a session, and what it does to it now. One with the default level has none. */
data class SessionAttention(
    val level: String,
    /** One line on why. */
    val note: String = "",
    val since: Instant? = null,
    /** Whether what the session waits for now depends on me. */
    val counts: Boolean = false,
    /** Whether its row is drawn faded. */
    val dimmed: Boolean = false,
    /** Whether the level puts the session off, so that a list can have it last. */
    val held: Boolean = false,
) {
    fun toJson(): JsonObject = buildJsonObject {
        put("level", JsonPrimitive(level))
        say("note", note)
        say("since", since)
        put("counts", JsonPrimitive(counts))
        put("dimmed", JsonPrimitive(dimmed))
        say("held", held)
    }

    companion object {
        /** The longest note that a collector takes, in characters. */
        const val MAX_NOTE = 200

        fun fromJson(json: JsonObject) = SessionAttention(
            json.text("level"),
            cleanLine(json.text("note"), MAX_NOTE),
            json.time("since"),
            json.flag("counts"),
            json.flag("dimmed"),
            json.flag("held"),
        )
    }
}

/** A level or a switch, as the collector describes it. */
data class AttentionChoice(
    val id: String,
    /** As the menu has it. */
    val name: String = "",
    /** What it does, in a sentence. */
    val about: String = "",
    /** Of the icon set. The app may not have it. */
    val icon: String = "",
    val isDefault: Boolean = false,
) {
    fun toJson(): JsonObject = buildJsonObject {
        put("id", JsonPrimitive(id))
        say("name", name)
        say("about", about)
        say("icon", icon)
        say("default", isDefault)
    }

    companion object {
        fun fromJson(json: JsonObject) =
            AttentionChoice(json.text("id"), json.text("name"), json.text("about"), json.text("icon"), json.flag("default"))
    }
}

/** What the collector has, in the order of the menu. Empty until it is loaded. */
data class AttentionChoices(
    val levels: List<AttentionChoice> = emptyList(),
    val switches: List<AttentionChoice> = emptyList(),
) {
    val isEmpty: Boolean get() = levels.isEmpty() && switches.isEmpty()

    /** The level of a session with this [attention]. Null for one that is not in the list. */
    fun levelOf(attention: SessionAttention?): AttentionChoice? =
        levels.find { if (attention == null) it.isDefault else it.id == attention.level }

    fun switchOf(id: String): AttentionChoice? = switches.find { it.id == id }

    fun toJson(): JsonObject = buildJsonObject {
        say("levels", levels.map { it.toJson() })
        say("switches", switches.map { it.toJson() })
    }

    companion object {
        fun fromJson(json: JsonObject): AttentionChoices {
            // Without an ID it could not be asked for.
            fun choices(key: String) =
                json.objects(key).map(AttentionChoice::fromJson).filter { it.id.isNotEmpty() }.distinctBy { it.id }
            return AttentionChoices(choices("levels"), choices("switches"))
        }
    }
}

/** What it waits for does not count as mine to do: I set it aside, or its level leaves it out. */
val Session.isLeftOut: Boolean get() = isSetAside || attention?.counts == false

/** It is out of my way: after the others, and in a group of its level where they go by status. */
val Session.isApart: Boolean get() = attention != null && attention.dimmed && !attention.counts

/**
 * Its level puts it off, as On Hold and Muted do, and it asked nothing new that counts. A collector
 * from before [SessionAttention.held] says it only of those that are apart.
 */
val Session.isPutOff: Boolean get() = attention != null && (attention.held || attention.dimmed) && !attention.counts

internal val Session.isFavorite: Boolean get() = FAVORITE_SWITCH in switches
