package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonObject
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

/** What a layout's choices are read as and written back as, of the keys that the case names. */
internal fun SharedCase.expectChoices() {
    val stored = input.obj("choices")
    val read = SessionLook.fromJson(stored)
    // Without a change it is what was read, and nothing else.
    val look = input.objectOrNull("change")?.let { SessionLook.fromJson(JsonObject(read.toJson() + it)) } ?: read
    fun of(part: String, json: JsonObject): JsonElement = JsonObject(json.filterKeys { it in expectedAt(part) })
    expect(JsonObject(mapOf("shown" to of("shown", look.toJson()), "written" to of("written", look.toJson(stored)))))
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
