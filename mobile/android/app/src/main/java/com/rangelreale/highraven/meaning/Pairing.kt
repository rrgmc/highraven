package com.rangelreale.highraven.meaning

import java.nio.ByteBuffer
import java.security.MessageDigest
import kotlinx.serialization.json.JsonObject

// The arithmetic of pairing and what the collector answers (docs/protocol.md, "Pairing", which also
// says why it is like this). The random values and the proof are bytes that the caller makes.

const val PAIRING_VERSION = 1

/** Of the two random values, of the proof and of every hash, in bytes. */
const val PAIRING_SIZE = 32

/** Bytes as messages have them. */
fun toHex(bytes: ByteArray): String = bytes.toHexString()

/** Exactly [count] bytes in lower-case hexadecimal, or null: a value has one way to be written. */
fun fromHex(text: String, count: Int = PAIRING_SIZE): ByteArray? =
    if (text.length == count * 2 && text.all { it in '0'..'9' || it in 'a'..'f' }) text.hexToByteArray() else null

/**
 * Which key a collector has, and so which collector it is: the SHA-256 of the public key's
 * SubjectPublicKeyInfo, as 64 lower-case hexadecimal digits.
 */
@JvmInline
value class Fingerprint private constructor(val text: String) {
    val bytes: ByteArray get() = text.hexToByteArray()

    override fun toString(): String = text

    companion object {
        fun ofPublicKey(subjectPublicKeyInfo: ByteArray) =
            Fingerprint(toHex(MessageDigest.getInstance("SHA-256").digest(subjectPublicKeyInfo)))

        fun fromText(text: String): Fingerprint? = fromHex(text)?.let { Fingerprint(text) }
    }
}

/**
 * Stands in for a key of this device, for one pairing: whoever can show the [proof] is the device
 * that the number was about.
 */
fun machineKeyOf(proof: ByteArray): ByteArray = hashOf("highraven pairing 1: machine key", proof)

/** Fixes the device's random value without showing it. */
fun pairingCommitment(machineName: String, machineKey: ByteArray, machineRandom: ByteArray): ByteArray =
    hashOf("highraven pairing 1: commitment", machineName.encodeToByteArray(), machineKey, machineRandom)

/** The six digits that both sides show, such as "042317". */
fun pairingNumber(
    /** Of the key that the connection has shown. */
    collector: Fingerprint,
    collectorName: String,
    machineName: String,
    machineKey: ByteArray,
    machineRandom: ByteArray,
    collectorRandom: ByteArray,
): String {
    val hash = hashOf(
        "highraven pairing 1: number",
        collector.bytes,
        collectorName.encodeToByteArray(),
        machineName.encodeToByteArray(),
        machineKey,
        machineRandom,
        collectorRandom,
    )
    return (ByteBuffer.wrap(hash).getLong().toULong() % 1_000_000u).toString().padStart(6, '0')
}

// Each part comes after its size, so no two lists of parts make the same bytes.
private fun hashOf(label: String, vararg parts: ByteArray): ByteArray {
    val hash = MessageDigest.getInstance("SHA-256")
    for (part in listOf(label.encodeToByteArray(), *parts)) {
        hash.update(ByteBuffer.allocate(Int.SIZE_BYTES).putInt(part.size).array())
        hash.update(part)
    }
    return hash.digest()
}

/** The collector's answer to `start`. */
class PairingStarted(val id: String, val collectorName: String, val collectorRandom: ByteArray) {
    companion object {
        /** Null when it is malformed, or has a name that may not be shown beside the number. */
        fun fromJson(json: JsonObject): PairingStarted? {
            val id = json.text("id").ifEmpty { return null }
            val name = json.text("name").takeIf(::isShownName) ?: return null
            val random = fromHex(json.text("random")) ?: return null
            return PairingStarted(id, name, random)
        }
    }
}

/** Whether the answer to `reveal` or `status` says that the collector's user clicked Allow. */
fun isPairingAllowed(answer: JsonObject): Boolean = answer.text("state") == "allowed"

/** The collector's answer to `collect`. */
sealed interface PairingCollected {
    /** This device's one token. */
    data class Viewer(val token: String) : PairingCollected {
        override fun toString() = "Viewer" // never the token, in a log or anywhere else
    }

    /**
     * From a collector that does not know viewers and took this device for a computer. The token is
     * good for one thing: to remove itself again, with `DELETE /machines/this`.
     */
    data class TooOld(val uiToken: String) : PairingCollected {
        override fun toString() = "TooOld"
    }

    companion object {
        /** Null when it has neither. */
        fun fromJson(json: JsonObject): PairingCollected? {
            val viewer = json.text("viewer_token")
            val ui = json.text("ui_token")
            return when {
                ViewerToken.matches(viewer) -> Viewer(viewer)
                UiToken.matches(ui) -> TooOld(ui)
                else -> null
            }
        }
    }
}

private val ViewerToken = Regex("hrv_[A-Za-z0-9_-]{43}")
private val UiToken = Regex("hru_[A-Za-z0-9_-]{43}")
