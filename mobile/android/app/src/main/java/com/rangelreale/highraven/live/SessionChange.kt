package com.rangelreale.highraven.live

import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive

/** What a viewer may change of a session (docs/protocol.md, "A viewer's token"). */
sealed interface SessionChange {
    /** The last part of its path. */
    val path: String
    val body: JsonObject

    data class Archive(val isArchived: Boolean) : SessionChange {
        override val path get() = "archived"
        override val body get() = JsonObject(mapOf("archived" to JsonPrimitive(isArchived)))
    }

    /** Of this session alone: 0 is Uncategorized, and null follows the project's default again. */
    data class SetCategory(val category: Long?) : SessionChange {
        override val path get() = "category"
        override val body get() = JsonObject(mapOf("category" to (category?.let(::JsonPrimitive) ?: JsonNull)))
    }

    /** For later: it no longer counts as one that needs me. [wait] is what it waits for, and null takes it back. */
    data class SetAside(val wait: String?) : SessionChange {
        override val path get() = "aside"
        override val body get() = JsonObject(mapOf("wait" to (wait?.let(::JsonPrimitive) ?: JsonNull)))
    }
}

enum class ChangeAnswer {
    /** It is made. The stream tells of it as of any other change. */
    Done,

    /** The collector does not know the session, or the category, any more. */
    Unknown,

    /** The session waits for something else by now, which I have not seen. */
    Outdated,

    /** It answered with another error. */
    Refused,

    /** Whether it was made is not known when the connection broke after it was sent. */
    NoAnswer,
}
