package com.rangelreale.highraven.meaning

import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonObjectBuilder
import kotlinx.serialization.json.JsonPrimitive

/** What the lists of sessions show as a coloured symbol alone: the state as a circle, and the status as a square. */
data class SymbolLook(val state: Boolean = false, val status: Boolean = false)

/** What one view has in place of that. What it does not say is as in every view. */
data class SymbolChoice(val state: Boolean? = null, val status: Boolean? = null) {
    fun over(all: SymbolLook) = SymbolLook(state ?: all.state, status ?: all.status)

    internal fun writeTo(json: JsonObjectBuilder) {
        // Also when it is false, as nothing is another choice.
        if (state != null) json.put(STATE, JsonPrimitive(state))
        if (status != null) json.put(STATUS, JsonPrimitive(status))
    }

    companion object {
        private const val STATE = "state_as_circle"
        private const val STATUS = "status_as_square"
        internal val KEYS = setOf(STATE, STATUS)

        fun fromJson(json: JsonObject) = SymbolChoice(json.flagOrNull(STATE), json.flagOrNull(STATUS))
    }
}
