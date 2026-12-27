package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class SinceLookCasesTest(private val case: SharedCase) {
    @Test
    fun saysWhatHappenedSince() {
        val entries = case.input.objects("entries").map(Activity::fromJson)
        val forge = case.input.objects("forge").map(RepoStatus::fromJson)
        val since = sinceLook(entries, forge, case.input.time("look")).map { entry ->
            buildJsonObject {
                put("kind", JsonPrimitive(entry.kind.wire))
                when (entry.kind) {
                    ActivityKind.Steps -> put("steps", JsonArray(entry.steps.map(::JsonPrimitive)))
                    ActivityKind.Pull -> {
                        put("pull", JsonPrimitive(entry.pull))
                        put("merged", JsonPrimitive(entry.isMerged))
                    }
                    ActivityKind.Need -> {
                        put("question", JsonPrimitive(entry.question))
                        put("reason", JsonPrimitive(entry.reason))
                    }
                    else -> put("summary", JsonPrimitive(entry.summary))
                }
            }
        }
        case.expect(JsonArray(since))
    }

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("since_look.json", setOf("entries", "forge", "look"))
    }
}
