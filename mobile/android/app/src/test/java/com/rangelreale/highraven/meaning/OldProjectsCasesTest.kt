package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonPrimitive
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class OldProjectsCasesTest(private val case: SharedCase) {
    @Test
    fun leavesOutOldProjects() {
        val old = oldProjects(
            case.input.objects("sessions").map(Session::fromJson),
            PillLooks.fromJson(case.input),
            checkNotNull(case.input.time("now")),
        )
        case.expect(JsonArray(old.sorted().map(::JsonPrimitive)))
    }

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("old_projects.json", setOf("now", "sessions"), optional = setOf("looks"))
    }
}
