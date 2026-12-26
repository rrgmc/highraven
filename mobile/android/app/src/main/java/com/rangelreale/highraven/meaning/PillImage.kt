package com.rangelreale.highraven.meaning

import java.security.MessageDigest
import java.util.Base64

/** An icon that somebody took from a file: a PNG of 128 by 128 pixels (docs/pills.md, "An icon from a file"). */
class PillImage private constructor(
    /** What a look calls it: "image:" and the start of its hash. */
    val id: String,
    val png: ByteArray,
) {
    // The ID is that of its bytes.
    override fun equals(other: Any?) = other is PillImage && other.id == id

    override fun hashCode() = id.hashCode()

    override fun toString() = id

    /** As a look has it on the way. */
    val base64: String get() = Base64.getEncoder().encodeToString(png)

    companion object {
        private const val PREFIX = "image:"
        private const val SIDE = 128
        private const val MOST_BYTES = 80 * 1024

        // The signature, and the head of the first block up to the width and the height.
        private val START = byteArrayOf(0x89.toByte(), 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0, 0, 0, 13, 0x49, 0x48, 0x44, 0x52) +
            byteArrayOf(0, 0, 0, SIDE.toByte()) + byteArrayOf(0, 0, 0, SIDE.toByte())

        /** Whether a look with this icon means an image, also one that is not known here. */
        fun isId(icon: String): Boolean = icon.startsWith(PREFIX)

        /** Null for what is no such image, or not the one of this [id]. */
        fun of(id: String, base64: String): PillImage? {
            if (!isId(id) || base64.isEmpty() || base64.length > MOST_BYTES / 3 * 4 + 4) return null
            val png = try {
                Base64.getDecoder().decode(base64)
            } catch (_: IllegalArgumentException) {
                return null
            }
            if (png.size > MOST_BYTES || png.size < START.size || !START.indices.all { png[it] == START[it] }) return null
            val hash = MessageDigest.getInstance("SHA-256").digest(png).take(16).joinToString("") { "%02x".format(it) }
            return PillImage(id, png).takeIf { id == PREFIX + hash }
        }
    }
}
