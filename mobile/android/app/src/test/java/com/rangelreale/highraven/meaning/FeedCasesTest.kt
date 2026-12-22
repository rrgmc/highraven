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
        val shows = case.input.text("shows")
        check(shows == "activity" || shows == "notifications") { shows }
        val feed = Feed().withNewest(ActivityPage.fromJson(case.input))
        val rows = feed.rows(ZoneOffset.of(case.input.text("utc_offset")), onlyNotices = shows == "notifications")
        case.expect(
            JsonArray(
                rows.map { row ->
                    buildJsonObject {
                        when (row) {
                            is Feed.Row.Day -> put("day", JsonPrimitive(row.day.toString()))
                            is Feed.Row.Entry -> {
                                put("cursor", JsonPrimitive(row.entry.cursor))
                                row.worked?.let { put("worked_seconds", JsonPrimitive(it)) }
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
        fun cases() = SharedCases.of("feed.json", setOf("entries", "shows", "utc_offset"))
    }
}
