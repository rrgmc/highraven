package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import com.rangelreale.highraven.notices.NoticeText
import java.time.Duration
import java.time.LocalDate
import java.time.ZoneOffset
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class TextCasesTest(private val case: SharedCase) {
    @get:Rule
    val elsewhere = ElsewhereRule()

    @Test
    fun writes() = case.expect(JsonPrimitive(Written.getValue(case.input.text("text")).write(case.input)))

    /** One of the texts: the keys that it is made from, and how. */
    private class Text(vararg keys: String, val write: (JsonObject) -> String) {
        val keys = keys.toSet()
    }

    companion object {
        private val Written = mapOf(
            "tokens" to Text("count") { Texts.tokens(it.long("count")) },
            "percent" to Text("part", "all") { Texts.percent(it.long("part"), it.long("all")) },
            "age" to Text("then", "now") { Texts.age(it.time("then"), it.now()) },
            "notice_time" to Text("then", "now", "utc_offset") { Texts.noticeTime(it.time("then"), it.now(), it.zone()) },
            "duration" to Text("seconds") { Texts.duration(it.long("seconds")) },
            "silence" to Text("seconds") { Texts.silence(it.long("seconds")) },
            "checks_left" to Text("seconds") { Texts.checksLeft(it.long("seconds")) },
            "least_left" to Text("seconds") { Texts.leastLeft(it.long("seconds")) },
            "wait_left" to Text("seconds") { Texts.waitLeft(it.long("seconds")) },
            "range_left" to Text("least", "most") { Texts.rangeLeft(it.long("least"), it.long("most")) },
            "max_age" to Text("seconds") { Texts.maxAge(Duration.ofSeconds(it.long("seconds"))) },
            "clock" to Text("time", "utc_offset") { Texts.clock(it.time("time"), it.zone()) },
            "moment" to Text("time", "now", "utc_offset") { Texts.moment(it.time("time"), it.now(), it.zone()) },
            "day" to Text("day", "today") {
                Texts.day(LocalDate.parse(it.text("day")), LocalDate.parse(it.text("today")))
            },
            "state" to Text("state") { Texts.state(checkNotNull(named<SessionState>(it.text("state")))) },
            "status" to Text("kind") { Texts.statusValue(it.text("kind")) },
            "badge" to Text("session") { Texts.badge(Session.fromJson(it.obj("session"))) },
            "reason" to Text("status") { Texts.reason(WorkStatus.fromJson(it.obj("status"))) },
            "background" to Text("subagents", "wait_pr", "background") {
                Texts.background(it.int("subagents"), it.text("wait_pr"), it.flag("background"))
            },
            "activity" to Text("entry") { Texts.activity(Activity.fromJson(it.obj("entry")), ZoneOffset.UTC) },
            "activity_reason" to Text("entry") { Texts.activityReason(Activity.fromJson(it.obj("entry"))) },
            "notice" to Text("kind", "reason") { NoticeText.state(it.text("kind"), it.text("reason")) },
            "asked" to Text("reason", "question") { Texts.asked(it.text("reason"), it.text("question")) },
            "agent" to Text("agent") { Texts.agent(it.text("agent")) },
            "app" to Text("agent") { Texts.app(it.text("agent")) },
            "lasting" to Text("since", "now") { Texts.lasting(it.time("since"), it.now()) },
            // A collector says nothing of its list before it is loaded.
            "level" to Text("attention", "session", "now") {
                val session = Session.fromJson(it.obj("session"))
                Texts.attention(AttentionChoices.fromJson(it.obj("attention")), checkNotNull(session.attention), it.now())
            },
            "unseen" to Text("since", "now", "utc_offset") { Texts.unseen(it.time("since"), it.now(), it.zone()) },
            "model" to Text("tokens") { Texts.model(Tokens.fromJson(it.obj("tokens"))) },
            "cache" to Text("session", "now", "utc_offset") { Texts.cache(Session.fromJson(it.obj("session")), it.now(), it.zone()) },
            "forge_trouble" to Text("trouble", "now", "utc_offset") {
                Texts.forgeTrouble(ForgeTrouble.fromJson(it.obj("trouble")), it.now(), it.zone())
            },
            "counted" to Text("count") { Texts.counted(HoursCount.fromJson(it.obj("count"))) },
        )

        private fun JsonObject.now() = checkNotNull(time("now"))

        private fun JsonObject.zone() = ZoneOffset.of(text("utc_offset"))

        /** A text that is not in the list above fails, by its name. */
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = listOf("text.json", "attention/text.json").flatMap { file ->
            SharedCases.of(file, "text", Written.mapValues { it.value.keys }, optional = setOf("attention"))
        }
    }
}
