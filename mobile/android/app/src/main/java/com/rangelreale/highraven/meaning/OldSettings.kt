package com.rangelreale.highraven.meaning

import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive

// Up to version 1.14 a filter had the agent's "state" beside the "status", and a list could be
// grouped by either. Now one status says both (docs/design.md, "Settings of earlier versions"). The
// cases are in tests/cases/old_settings.json, for the desktop too.

/** These settings of a view, with its filter and its groups by the status alone. */
internal fun JsonObject.withOneStatus(): JsonObject {
    val changed = buildMap {
        objectOrNull("filter")?.let { put("filter", filterWithOneStatus(it)) }
        for (key in listOf("group", "columns")) {
            val levels = this@withOneStatus[key] as? JsonArray ?: continue
            if (OLD in levels) put(key, JsonArray(levels.map { if (it == OLD) JsonPrimitive("status") else it }.distinct()))
        }
    }
    return JsonObject(this + changed)
}

private val OLD = JsonPrimitive("state")

/** A status that was chosen beside the state stays, unless it names only what is no status any more. */
private fun filterWithOneStatus(filter: JsonObject): JsonObject {
    val state = filter.obj("state")
    val rest = JsonObject(filter - "state")
    val chosen = filter.obj("status")
    if ((chosen.texts("include") + chosen.texts("exclude")).any { it !in GONE }) return rest
    val status = buildMap {
        for (key in listOf("include", "exclude")) {
            val values = state.texts(key).flatMap(::statusesOf).distinct()
            if (values.isNotEmpty()) put(key, jsonTexts(values))
        }
    }
    return if (status.isEmpty()) rest else JsonObject(rest + ("status" to JsonObject(status)))
}

/** Those that say what the state did. Finished and idle counted as one, and a wait on CI alone was in the background. */
private fun statusesOf(state: String): List<String> = when (state) {
    "needs_input" -> listOf("needs_you")
    "error" -> listOf("failed")
    "finished", "idle" -> listOf("finished", "idle")
    "background" -> listOf("background", "waiting")
    else -> listOf(state)
}

/** They said how the work stood, which is no status any more. */
private val GONE = setOf("pr_blocked", "ready_to_merge", "your_turn", "not_landed", "ready_to_archive", "merged")

/**
 * The choices of a layout with the status alone. Up to version 1.14 the state had a look of its own, and stays in
 * words where it was. Up to 1.10 the status could be hidden.
 */
internal fun choicesWithOneStatus(choices: JsonObject): JsonObject {
    val state = choices.text("state")
    val status = choices.text("status")
    val rest = JsonObject(choices - "state")
    return when {
        state == "label" && status == "symbol" -> JsonObject(rest + ("status" to JsonPrimitive("label")))
        state == "symbol" && status == "hidden" -> JsonObject(rest + ("status" to JsonPrimitive("symbol")))
        else -> rest
    }
}
