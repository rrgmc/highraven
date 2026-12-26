package com.rangelreale.highraven.notices

import com.rangelreale.highraven.meaning.flag
import com.rangelreale.highraven.meaning.Notice
import com.rangelreale.highraven.meaning.obj
import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class NoticeCasesTest(private val case: SharedCase) {
    @Test
    fun saysWhatItIsAbout() {
        val notice = Notice.fromJson(case.input.obj("notice"))
        val lines = NoticeText.lines(notice, case.input.flag("shows_status"))
        val said = mutableMapOf("title" to lines.title, "subtitle" to lines.subtitle, "text" to lines.text)
        if (notice.project.isNotEmpty()) {
            said["initials"] = ProjectSign.initialsOf(notice.project)
            said["color"] = ProjectSign.colorOf(notice.project)
        }
        case.expect(JsonObject(said.mapValues { JsonPrimitive(it.value) }))
    }

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("notice.json", setOf("notice", "shows_status"))
    }
}
