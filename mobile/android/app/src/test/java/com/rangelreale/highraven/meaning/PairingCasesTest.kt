package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class PairingCasesTest(private val case: SharedCase) {
    @get:Rule
    val elsewhere = ElsewhereRule()

    private fun bytes(key: String) = checkNotNull(fromHex(case.input.text(key))) { key }

    @Test
    fun makesTheNumber() {
        val name = case.input.text("machine_name")
        val key = machineKeyOf(bytes("proof"))
        val random = bytes("machine_random")
        val number = pairingNumber(
            collector = checkNotNull(Fingerprint.fromText(case.input.text("fingerprint"))),
            collectorName = case.input.text("collector_name"),
            machineName = name,
            machineKey = key,
            machineRandom = random,
            collectorRandom = bytes("collector_random"),
        )
        case.expect(
            buildJsonObject {
                put("machine_key", JsonPrimitive(toHex(key)))
                put("commitment", JsonPrimitive(toHex(pairingCommitment(name, key, random))))
                put("number", JsonPrimitive(number))
            },
        )
    }

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of(
            "pairing.json",
            setOf("fingerprint", "collector_name", "machine_name", "proof", "machine_random", "collector_random"),
        )
    }
}
