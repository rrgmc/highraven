package com.rangelreale.highraven.meaning

import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject

/** One of my own labels for sessions. */
data class Category(
    val id: Long,
    val name: String,
    /** "#rrggbb" */
    val colour: String,
) {
    companion object {
        fun fromJson(json: JsonObject) = Category(json.long("id"), json.text("name"), json.text("colour"))
    }
}

/** What `GET /categories` and the stream give: every category in my order, and the projects' defaults. */
data class Categories(
    val categories: List<Category> = emptyList(),
    /** Project to the ID of its default category. */
    val projects: Map<String, Long> = emptyMap(),
) {
    companion object {
        fun fromJson(json: JsonObject): Categories {
            val defaults = json.obj("projects")
            return Categories(
                json.objects("categories").map(Category::fromJson),
                defaults.keys.associateWith { defaults.long(it) },
            )
        }
    }
}

enum class CategorySource(override val wire: String) : Named {
    /** Uncategorized, since nothing says otherwise. */
    None("none"),

    /** The project's default. */
    Project("project"),

    /** Put there by hand, which may also be Uncategorized. */
    Manual("manual"),
}

/** The category that counts for a session. */
data class SessionCategory(
    /** 0 is Uncategorized. */
    val id: Long = 0,
    val name: String = "",
    val colour: String = "",
    val source: CategorySource = CategorySource.None,
) {
    fun toJson(): JsonObject = buildJsonObject {
        put("id", JsonPrimitive(id))
        put("source", JsonPrimitive(source.wire))
        say("name", name)
        say("colour", colour)
    }

    companion object {
        fun fromJson(json: JsonObject) = SessionCategory(
            json.long("id"),
            json.text("name"),
            json.text("colour"),
            named<CategorySource>(json.text("source")) ?: CategorySource.None,
        )
    }
}
