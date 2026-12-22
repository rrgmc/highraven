package com.rangelreale.highraven.connection

import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.PAIRING_SIZE
import com.rangelreale.highraven.meaning.PAIRING_VERSION
import com.rangelreale.highraven.meaning.PairingCollected
import com.rangelreale.highraven.meaning.PairingStarted
import com.rangelreale.highraven.meaning.Refusal
import com.rangelreale.highraven.meaning.isPairingAllowed
import com.rangelreale.highraven.meaning.machineKeyOf
import com.rangelreale.highraven.meaning.pairingCommitment
import com.rangelreale.highraven.meaning.pairingNumber
import com.rangelreale.highraven.meaning.toHex
import com.rangelreale.highraven.meaning.toShownName
import java.security.SecureRandom
import kotlin.time.Duration
import kotlin.time.Duration.Companion.minutes
import kotlin.time.Duration.Companion.seconds
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.NonCancellable
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeoutOrNull
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonObjectBuilder
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject

/** Where to pair: from a code, or typed. */
data class PairingTarget(
    val addresses: List<Address>,
    /** From a code: no other key is accepted, from the first connection on. */
    val fingerprint: Fingerprint? = null,
    /** To show before the collector has said its name; empty for a typed address. */
    val name: String = "",
)

/** What there is after both sides said yes. */
class NewlyPaired(val fingerprint: Fingerprint, val name: String, val addresses: List<Address>, val token: Token)

/** How far a pairing is. */
sealed interface PairingStep {
    data object Connecting : PairingStep

    /** Both sides show the number, and wait for the two yeses, which come in any order. */
    data class Comparing(
        val collectorName: String,
        /** Six digits. */
        val number: String,
        /** They match, said here. */
        val isConfirmed: Boolean = false,
        /** Allow, clicked there. */
        val isAllowed: Boolean = false,
    ) : PairingStep

    data object Finishing : PairingStep
}

/** How a pairing ended. */
sealed interface PairingEnd {
    data class Paired(val fingerprint: Fingerprint, val name: String) : PairingEnd

    /** This device has that collector already, and knows now where it is. Nothing was started. */
    data class KnownAlready(val fingerprint: Fingerprint, val addresses: List<Address>) : PairingEnd
    data class Failed(val why: PairingFailure) : PairingEnd
}

enum class PairingFailure {
    Unreachable,

    /** Something else answers at that address than what the code says. */
    WrongKey,

    /** Something answers there, and it is no collector. */
    NotACollector,
    NotOpen,
    Busy,

    /** The collector speaks an older version of pairing than this app, or a newer one. */
    CollectorTooOld,
    AppTooOld,

    /** The collector took this device for a computer. It was removed again, and has no token. */
    DoesNotKnowPhones,

    /** The same, but the collector has not confirmed the removal, so it may still list this device. */
    DoesNotKnowPhonesAndLists,

    /** The collector's user said no. */
    Refused,

    /** The five minutes are over. */
    Expired,

    /** The user of this device said that the numbers differ. */
    NumbersDiffer,

    /** The collector's user closed it, or the collector lost sight of this device. */
    Over,

    /** The collector could not store this device. */
    NotStoredThere,

    /** This device could not keep its token, so it removed itself again. */
    NotStoredHere,

    /** An answer that makes no sense. */
    Failed,
}

/**
 * Pairs this device with one collector, as a viewer (docs/protocol.md, "Pairing", which says why it
 * is like this). One object is one try: it never starts again by itself, as each start costs the
 * collector one of its few tries.
 *
 * Without a fingerprint from a code, the key of the first connection is taken. The number is made
 * from that key, so the two yeses prove it. Until both are there, nothing is kept and no secret is
 * sent: neither the proof nor a token.
 */
class ViewerPairing(
    deviceName: String,
    private val target: PairingTarget,
    /** Whether this device is paired with that collector, so that only its address is new. */
    private val isKnown: (Fingerprint) -> Boolean,
    /** Stores what was made. When it throws, this device takes itself off the collector's list. */
    private val keep: suspend (NewlyPaired) -> Unit,
    private val timing: Timing = Timing(),
    random: (Int) -> ByteArray = { ByteArray(it).also(SecureRandom()::nextBytes) },
) {
    data class Timing(
        /** Between two questions whether the user there has said yes. */
        val poll: Duration = 1.seconds,
        val answer: Duration = 10.seconds,
        /** For the words that nobody waits for. */
        val goodbye: Duration = 3.seconds,
        /** The collector ends it after five minutes, and two more to collect. */
        val everything: Duration = 8.minutes,
    )

    private val name = toShownName(deviceName)
    private val proof = random(PAIRING_SIZE)
    private val machineKey = machineKeyOf(proof)
    private val machineRandom = random(PAIRING_SIZE)

    private val client = target.fingerprint?.let(::PinnedClient) ?: PinnedClient.takingFirstKey()
    private val doTheyMatch = CompletableDeferred<Boolean>()

    private val progress = MutableStateFlow<PairingStep>(PairingStep.Connecting)
    val step: StateFlow<PairingStep> = progress.asStateFlow()

    /** They match. */
    fun confirm() {
        doTheyMatch.complete(true)
        progress.update { (it as? PairingStep.Comparing)?.copy(isConfirmed = true) ?: it }
    }

    /** They do not. */
    fun deny() {
        doTheyMatch.complete(false)
    }

    /** Once. To give it up, cancel the coroutine that runs it: the collector is told. */
    suspend fun run(): PairingEnd = try {
        withTimeoutOrNull(timing.everything) { pair() } ?: failed(PairingFailure.Expired)
    } finally {
        client.close()
    }

    private suspend fun pair(): PairingEnd {
        val reached = when (val reached = client.reach(target.addresses)) {
            is Reached.At -> reached
            is Reached.Nowhere -> return failed(failureOf(reached.why))
        }
        val key = client.key ?: return failed(PairingFailure.Failed)
        val addresses = listOf(reached.address) + (target.addresses - reached.address)
        if (isKnown(key)) return PairingEnd.KnownAlready(key, addresses)
        if (!isCollector(reached.health)) return failed(PairingFailure.NotACollector)

        val address = reached.address
        val start = message("start") {
            put("version", JsonPrimitive(PAIRING_VERSION))
            put("kind", JsonPrimitive("viewer"))
            put("name", JsonPrimitive(name))
            put("machine_key", JsonPrimitive(toHex(machineKey)))
            put("commitment", JsonPrimitive(toHex(pairingCommitment(name, machineKey, machineRandom))))
        }
        val answer = ask(address, start, once = true)
        if (answer !is Answer.Ok) return failed(failureOf(answer))
        val started = PairingStarted.fromJson(answer.json) ?: return failed(PairingFailure.Failed)

        var isOver = false
        try {
            val end = compare(address, key, started) ?: withContext(NonCancellable) {
                // From here on the collector may have this device in its list, so it is seen to the end.
                progress.value = PairingStep.Finishing
                collect(address, key, started, addresses)
            }
            // After a no of this user it is not over yet, for the collector.
            isOver = end != failed(PairingFailure.NumbersDiffer)
            return end
        } finally {
            if (!isOver) {
                withContext(NonCancellable) {
                    ask(address, message("cancel") { put("id", JsonPrimitive(started.id)) }, limit = timing.goodbye)
                }
            }
        }
    }

    /** Null when both sides have said yes. */
    private suspend fun compare(address: Address, key: Fingerprint, started: PairingStarted): PairingEnd? {
        val id = JsonPrimitive(started.id)
        val reveal = message("reveal") {
            put("id", id)
            put("random", JsonPrimitive(toHex(machineRandom)))
        }
        when (val revealed = ask(address, reveal)) {
            is Answer.Ok -> Unit
            else -> return failed(failureOf(revealed))
        }
        val number = pairingNumber(key, started.collectorName, name, machineKey, machineRandom, started.collectorRandom)
        progress.value = PairingStep.Comparing(started.collectorName, number)

        var silences = 0
        var isAllowed = false
        while (true) {
            if (doTheyMatch.isCompleted) {
                if (!doTheyMatch.await()) return failed(PairingFailure.NumbersDiffer)
                if (isAllowed) return null
                delay(timing.poll)
            } else {
                withTimeoutOrNull(timing.poll) { doTheyMatch.await() }
                if (doTheyMatch.isCompleted) continue
            }
            val answer = ask(address, message("status") { put("id", id) })
            when {
                answer is Answer.Ok -> {
                    silences = 0
                    isAllowed = isAllowed || isPairingAllowed(answer.json)
                    progress.update { (it as? PairingStep.Comparing)?.copy(isAllowed = isAllowed) ?: it }
                }
                answer != Answer.Unreachable || ++silences >= MOST_SILENCES -> return failed(failureOf(answer))
            }
        }
    }

    private suspend fun collect(address: Address, key: Fingerprint, started: PairingStarted, addresses: List<Address>): PairingEnd {
        val collect = message("collect") {
            put("id", JsonPrimitive(started.id))
            put("proof", JsonPrimitive(toHex(proof)))
        }
        var answer = ask(address, collect)
        var silences = 1
        // The collector gives the same token again, in case an answer was lost.
        while (answer == Answer.Unreachable && silences++ < MOST_SILENCES) {
            delay(timing.poll)
            answer = ask(address, collect)
        }
        if (answer !is Answer.Ok) return failed(failureOf(answer))
        return when (val collected = PairingCollected.fromJson(answer.json)) {
            is PairingCollected.Viewer -> {
                val token = Token(collected.token)
                try {
                    keep(NewlyPaired(key, started.collectorName, addresses, token))
                    PairingEnd.Paired(key, started.collectorName)
                } catch (_: Exception) { // of the disk or of the Keystore, whose own are of many kinds
                    removeThisDevice(key, address, token)
                    failed(PairingFailure.NotStoredHere)
                }
            }
            is PairingCollected.TooOld -> failed(
                if (removeThisDevice(key, address, Token(collected.uiToken))) {
                    PairingFailure.DoesNotKnowPhones
                } else {
                    PairingFailure.DoesNotKnowPhonesAndLists
                },
            )
            null -> failed(PairingFailure.Failed)
        }
    }

    // With a client that knows the key: both users have confirmed it by now.
    private suspend fun removeThisDevice(key: Fingerprint, address: Address, token: Token): Boolean {
        val client = PinnedClient(key)
        try {
            repeat(MOST_SILENCES) {
                if (it > 0) delay(timing.poll)
                if (client.removeThisDevice(address, token, timing.answer)) return true
            }
            return false
        } finally {
            client.close()
        }
    }

    private suspend fun ask(address: Address, message: JsonObject, once: Boolean = false, limit: Duration = timing.answer): Answer =
        client.send("POST", address, listOf("pair"), body = message, limit = limit, most = LARGEST_ANSWER, once = once)

    private fun message(step: String, rest: JsonObjectBuilder.() -> Unit): JsonObject = buildJsonObject {
        put("step", JsonPrimitive(step))
        rest()
    }

    private companion object {
        // Questions in a row without an answer. The collector forgets a device after 20 s.
        const val MOST_SILENCES = 4
        const val LARGEST_ANSWER = 16L * 1024
    }
}

/** Takes this device off the collector's list. Also true when it is not on it any more. */
suspend fun PinnedClient.removeThisDevice(address: Address, token: Token, limit: Duration): Boolean {
    val answer = send("DELETE", address, listOf("machines", "this"), token = token, limit = limit, most = PinnedClient.LARGEST_REFUSAL)
    return answer is Answer.Ok || (answer is Answer.Refused && answer.status == 401)
}

private fun isCollector(health: Answer?) =
    health is Answer.Ok && health.json["app"] == JsonPrimitive("highraven-collector")

private fun failed(why: PairingFailure) = PairingEnd.Failed(why)

private fun failureOf(answer: Answer): PairingFailure = when (answer) {
    Answer.WrongKey -> PairingFailure.WrongKey
    Answer.Unreachable -> PairingFailure.Unreachable
    Answer.Nonsense, is Answer.Ok -> PairingFailure.Failed
    is Answer.Refused -> failureOf(answer.status, answer.refusal)
}

private fun failureOf(status: Int, refusal: Refusal): PairingFailure = when (refusal.code) {
    "pairing_closed" -> PairingFailure.NotOpen
    "pairing_busy" -> PairingFailure.Busy
    "protocol_version" ->
        if ((refusal.version ?: 0) > PAIRING_VERSION) PairingFailure.AppTooOld else PairingFailure.CollectorTooOld
    "pairing_over" -> when (refusal.reason) {
        "refused" -> PairingFailure.Refused
        "expired" -> PairingFailure.Expired
        else -> PairingFailure.Over
    }
    "store" -> PairingFailure.NotStoredThere
    "stopping" -> PairingFailure.Unreachable
    else -> if (status == 404) PairingFailure.NotACollector else PairingFailure.Failed
}
