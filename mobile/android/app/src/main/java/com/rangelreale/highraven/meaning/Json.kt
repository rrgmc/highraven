package com.rangelreale.highraven.meaning

import java.time.Instant
import kotlinx.serialization.SerializationException
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonObjectBuilder
import kotlinx.serialization.json.JsonPrimitive

// Reading and writing JSON as src/protocol/Json.h does: a key that is missing, or whose value is of
// another type, says nothing, and what says nothing is not written. So one odd value never loses
// the session that has it.

internal val NoJson = JsonObject(emptyMap())

/** Null for a text that is not a JSON object. */
fun jsonObjectOf(text: String): JsonObject? = try {
    Json.parseToJsonElement(text) as? JsonObject
} catch (_: SerializationException) {
    null
}

internal fun JsonObject.text(key: String): String =
    (this[key] as? JsonPrimitive)?.takeIf { it.isString }?.content.orEmpty()

/** Null also for a number that is not whole. */
internal fun JsonObject.longOrNull(key: String): Long? = this[key]?.longOrNull()

private fun JsonElement.longOrNull(): Long? {
    val number = (this as? JsonPrimitive)?.takeUnless { it.isString }?.content ?: return null
    return number.toLongOrNull()
        ?: number.toDoubleOrNull()?.takeIf { it % 1.0 == 0.0 && it in -MOST_EXACT..MOST_EXACT }?.toLong()
}

internal fun JsonObject.long(key: String): Long = longOrNull(key) ?: 0

internal fun JsonObject.int(key: String): Int =
    longOrNull(key)?.takeIf { it in Int.MIN_VALUE..Int.MAX_VALUE }?.toInt() ?: 0

internal fun JsonObject.flagOrNull(key: String): Boolean? =
    (this[key] as? JsonPrimitive)?.takeUnless { it.isString }?.content?.toBooleanStrictOrNull()

internal fun JsonObject.flag(key: String): Boolean = flagOrNull(key) ?: false

internal fun JsonObject.time(key: String): Instant? = timeFromText(text(key))

internal fun JsonObject.objectOrNull(key: String): JsonObject? = this[key] as? JsonObject

/** Empty when there is none. */
internal fun JsonObject.obj(key: String): JsonObject = objectOrNull(key) ?: NoJson

/** The values of a list. One that is no object is read as an empty one. */
internal fun JsonObject.objects(key: String): List<JsonObject> =
    (this[key] as? JsonArray).orEmpty().map { it as? JsonObject ?: NoJson }

/** The texts of a list, without what is none. */
internal fun JsonObject.texts(key: String): List<String> =
    (this[key] as? JsonArray).orEmpty().mapNotNull { value ->
        (value as? JsonPrimitive)?.takeIf { it.isString }?.content
    }

/** The whole numbers of a list, without what is none. */
internal fun JsonObject.longs(key: String): List<Long> =
    (this[key] as? JsonArray).orEmpty().mapNotNull { it.longOrNull() }

internal fun JsonObjectBuilder.say(key: String, value: String) {
    if (value.isNotEmpty()) put(key, JsonPrimitive(value))
}

internal fun JsonObjectBuilder.say(key: String, value: Instant?) {
    if (value != null) put(key, JsonPrimitive(timeToText(value)))
}

internal fun JsonObjectBuilder.say(key: String, value: Long) {
    if (value != 0L) put(key, JsonPrimitive(value))
}

internal fun JsonObjectBuilder.say(key: String, value: Int) = say(key, value.toLong())

internal fun JsonObjectBuilder.say(key: String, value: Boolean) {
    if (value) put(key, JsonPrimitive(true))
}

internal fun JsonObjectBuilder.say(key: String, values: List<JsonElement>) {
    if (values.isNotEmpty()) put(key, JsonArray(values))
}

internal fun jsonTexts(values: List<String>): JsonArray = JsonArray(values.map { JsonPrimitive(it) })

/**
 * What was read, with the choices that are [now] others than [before]. One that is still the same stays
 * as it was written there, and one that was missing is added.
 */
internal fun JsonObject.withChanged(before: Map<String, JsonPrimitive>, now: Map<String, JsonPrimitive>): JsonObject =
    JsonObject(this + now.filter { (key, value) -> key !in this || before[key] != value })

/** The values of an enum by what the protocol calls them. */
interface Named {
    val wire: String
}

/** Null for a name that only a newer version knows. Names are compared letter by letter. */
internal inline fun <reified E> named(name: String): E? where E : Enum<E>, E : Named =
    enumValues<E>().find { it.wire == name }

/** The largest number up to which a double holds every whole one. */
private const val MOST_EXACT = 9007199254740992.0
