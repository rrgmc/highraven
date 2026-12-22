package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import kotlinx.serialization.json.JsonPrimitive
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class LinkCasesTest(private val case: SharedCase) {
    @get:Rule
    val elsewhere = ElsewhereRule()

    @Test
    fun opensOnlyKnownLinks() {
        val kind = Kinds.getValue(case.input.text("kind"))
        case.expect(JsonPrimitive(mayOpen(kind, case.input.text("link"))))
    }

    companion object {
        private val Kinds = mapOf(
            "web" to LinkKind.Web,
            "app" to LinkKind.App,
            "local" to LinkKind.Local,
            "pull_request" to LinkKind.PullRequest,
            "tag" to LinkKind.Tag,
        )

        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("link.json", "kind", Kinds.mapValues { setOf("link") })
    }
}
