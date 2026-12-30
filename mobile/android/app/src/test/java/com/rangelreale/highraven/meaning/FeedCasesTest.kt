package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import java.time.ZoneOffset
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class FeedCasesTest(private val case: SharedCase) {
    @Test
    fun folds() {
        val feed = Feed().withNewest(ActivityPage.fromJson(case.input))
        val zone = ZoneOffset.of(case.input.text("utc_offset"))
        val rows = feed.rows(zone)
        case.expect(
            JsonArray(
                rows.map { row ->
                    buildJsonObject {
                        when (row) {
                            is Feed.Row.Day -> put("day", JsonPrimitive(row.day.toString()))
                            is Feed.Row.Entry -> {
                                put("cursor", JsonPrimitive(row.entry.cursor))
                                put("text", JsonPrimitive(Texts.feed(row, zone)))
                                longTextOf(row.entry, zone).takeIf { it.isNotEmpty() }?.let { put("more", JsonPrimitive(it)) }
                            }
                        }
                    }
                },
            ),
        )
    }

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("feed.json", setOf("entries", "utc_offset"))
    }
}
