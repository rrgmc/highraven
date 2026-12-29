package com.rangelreale.highraven.meaning

import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import org.junit.Assert.assertEquals
import org.junit.Test

/** docs/design.md, "Settings of earlier versions". */
class OldLayoutTest {
    @Test
    fun aStateThatWasChosenSinceThenDoesNotComeBack() {
        val stored = JsonObject(mapOf("state" to JsonPrimitive("symbol"), "status" to JsonPrimitive("symbol"), "later" to JsonPrimitive(5)))
        val look = SessionLook.fromJson(stored)
        assertEquals(SessionLook.Mark.Symbol, look.status)
        for (mark in SessionLook.Mark.entries) {
            val written = look.copy(status = mark).toJson(stored)
            assertEquals(false, "state" in written)
            assertEquals(JsonPrimitive(5), written["later"])
            assertEquals(mark, SessionLook.fromJson(written).status)
        }
    }
}
