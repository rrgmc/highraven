package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import kotlinx.serialization.json.JsonPrimitive
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class SearchCasesTest(private val case: SharedCase) {
    @get:Rule
    val elsewhere = ElsewhereRule()

    @Test
    fun finds() {
        val search = SessionSearch(case.input.text("search"))
        case.expect(JsonPrimitive(search.matches(Session.fromJson(case.input.obj("session")))))
    }


    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = listOf("search.json", "attention/search.json").flatMap { SharedCases.of(it, setOf("search", "session")) }
    }
}
