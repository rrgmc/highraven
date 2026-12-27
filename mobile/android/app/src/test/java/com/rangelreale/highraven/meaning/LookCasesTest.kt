package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonObject
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

/** What a layout's choices are read as and written back as, of the keys that the case names. */
internal fun SharedCase.expectChoices() = expectWritten("choices", SessionLook::fromJson, SessionLook::toJson)

/** The same of how the rows of all lists look. */
internal fun SharedCase.expectRows() = expectWritten("rows", RowsLook::fromJson, RowsLook::toJson)

private fun <Look> SharedCase.expectWritten(key: String, read: (JsonObject) -> Look, write: (Look, JsonObject) -> JsonObject) {
    val stored = input.obj(key)
    val was = read(stored)
    // Without a change it is what was read, and nothing else.
    val look = input.objectOrNull("change")?.let { read(JsonObject(write(was, NoJson) + it)) } ?: was
    fun of(part: String, json: JsonObject): JsonElement = JsonObject(json.filterKeys { it in expectedAt(part) })
    expect(JsonObject(mapOf("shown" to of("shown", write(look, NoJson)), "written" to of("written", write(look, stored)))))
}

@RunWith(Parameterized::class)
class LookCasesTest(private val case: SharedCase) {
    @Test
    fun readsAndWritesChoices() = case.expectChoices()

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("look.json", setOf("choices"), setOf("change"))
    }
}

@RunWith(Parameterized::class)
class RowsCasesTest(private val case: SharedCase) {
    @Test
    fun readsAndWritesRows() = case.expectRows()

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("rows.json", setOf("rows"), setOf("change"))
    }
}
