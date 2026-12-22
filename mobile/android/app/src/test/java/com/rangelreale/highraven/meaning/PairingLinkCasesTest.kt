package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class PairingLinkCasesTest(private val case: SharedCase) {
    @Test
    fun readsIt() {
        case.expect(
            buildJsonObject {
                when (val read = readPairingLink(case.input.text("link"))) {
                    is ReadLink.Read -> {
                        put("hosts", jsonTexts(read.link.hosts))
                        put("port", JsonPrimitive(read.link.port))
                        put("name", JsonPrimitive(read.link.name))
                        put("key", JsonPrimitive(read.link.fingerprint.text))
                    }
                    ReadLink.NotALink -> put("refused", JsonPrimitive("not_a_link"))
                    ReadLink.OtherVersion -> put("refused", JsonPrimitive("other_version"))
                }
            },
        )
    }

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("pairing_link.json", setOf("link"))
    }
}
