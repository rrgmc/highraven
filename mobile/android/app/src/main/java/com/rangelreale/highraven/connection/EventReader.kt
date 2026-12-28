package com.rangelreale.highraven.connection

import java.io.ByteArrayOutputStream
import java.io.IOException

/** One event of a stream. */
data class ServerEvent(
    val name: String,
    val data: String,
    /** The last one that the stream has given, with this event or before it; empty for none. */
    val id: String,
)

/**
 * Whether a stream can have given it, or it is empty. It goes back in a header, which throws at what no
 * header may hold.
 */
fun isNoticeId(text: String) = text.length <= LONGEST_ID && text.all { it in '0'..'9' }

private const val LONGEST_ID = 19 // digits, of 64 bits

/** Reads server-sent events from bytes that are cut anywhere. One for each connection. */
class EventReader(private val longest: Int = LONGEST_EVENT) {
    private val line = ByteArrayOutputStream()
    private var isFirstLine = true
    private var hasEndedInCr = false // a line feed that follows belongs to it

    private var name = ""
    private var data: StringBuilder? = null
    private var id = ""

    /** The events that these bytes complete. */
    fun read(bytes: ByteArray, count: Int = bytes.size): List<ServerEvent> {
        val events = mutableListOf<ServerEvent>()
        for (at in 0 until count) {
            val byte = bytes[at]
            val isSecondOfTwo = hasEndedInCr && byte == LF
            hasEndedInCr = byte == CR
            when {
                isSecondOfTwo -> Unit
                byte == CR || byte == LF -> {
                    takeLine(line.toString("UTF-8"))?.let(events::add)
                    line.reset()
                }
                else -> {
                    line.write(byte.toInt())
                    if (line.size() + (data?.length ?: 0) > longest) throw IOException("an event is too long")
                }
            }
        }
        return events
    }

    private fun takeLine(text: String): ServerEvent? {
        val line = if (isFirstLine) text.removePrefix("\uFEFF") else text
        isFirstLine = false
        if (line.isEmpty()) return finish()
        val value = line.substringAfter(':', "").removePrefix(" ")
        when (line.substringBefore(':')) { // nothing before it is a comment
            "event" -> name = value
            "data" -> data = data?.append('\n')?.append(value) ?: StringBuilder(value)
            "id" -> if (isNoticeId(value)) id = value
        }
        return null
    }

    private fun finish(): ServerEvent? {
        val event = data?.let { ServerEvent(name.ifEmpty { "message" }, it.toString(), id) }
        name = ""
        data = null
        return event
    }

    private companion object {
        const val CR = '\r'.code.toByte()
        const val LF = '\n'.code.toByte()
        const val LONGEST_EVENT = 16 * 1024 * 1024
    }
}
