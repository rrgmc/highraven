package com.rangelreale.highraven.connection

import java.io.IOException
import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Test

class EventReaderTest {
    private fun read(text: String, cut: Int = Int.MAX_VALUE): List<ServerEvent> {
        val reader = EventReader()
        return text.encodeToByteArray().toList().chunked(cut).flatMap { reader.read(it.toByteArray()) }
    }

    @Test
    fun readsEventsAndTheirIds() {
        val events = read("event: reset\ndata: {}\n\nevent: notice\nid: 7\ndata: {\"id\":7}\n\nevent: activity\ndata: {}\n\n")
        val expected = listOf(
            ServerEvent("reset", "{}", ""),
            ServerEvent("notice", "{\"id\":7}", "7"),
            ServerEvent("activity", "{}", "7"), // the last one still counts
        )
        assertEquals(expected, events)
    }

    @Test
    fun anyEndOfALineWillDo() {
        val expected = listOf(ServerEvent("a", "1", ""), ServerEvent("b", "2", ""))
        for (end in listOf("\n", "\r\n", "\r")) {
            assertEquals(expected, read("event: a\ndata: 1\n\nevent: b\ndata: 2\n\n".replace("\n", end)))
        }
    }

    /** Also inside a character of several bytes, and between the two of a CRLF. */
    @Test
    fun aCutAnywhereChangesNothing() {
        val text = "\uFEFFevent: session\r\ndata: {\"title\":\"Büro 🐦\"}\r\n\r\n: still here\r\n\r\nevent: b\r\ndata: 2\r\n\r\n"
        val whole = read(text)
        assertEquals(listOf(ServerEvent("session", "{\"title\":\"Büro 🐦\"}", ""), ServerEvent("b", "2", "")), whole)
        for (cut in 1..text.length) assertEquals("cut at $cut", whole, read(text, cut))
    }

    @Test
    fun dataOfSeveralLinesIsJoined() {
        assertEquals(listOf(ServerEvent("message", "one\n\n two", "")), read("data: one\ndata\ndata:  two\n\n"))
    }

    @Test
    fun commentsAndWhatIsNotFinishedSayNothing() {
        assertEquals(emptyList<ServerEvent>(), read(": still here\n\n\n\nretry: 5\n\nevent: a\n\nevent: b\ndata: 1\n"))
        // The name of an event without data is not that of the next.
        assertEquals(listOf(ServerEvent("message", "1", "")), read("event: a\n\ndata: 1\n\n"))
    }

    @Test
    fun anIdCanBeTakenBack() {
        assertEquals(listOf("5", ""), read("id: 5\ndata: 1\n\nid\ndata: 2\n\n").map { it.id })
        assertEquals(listOf("5"), read("id: 5\nid: 6\u0000\ndata: 1\n\n").map { it.id })
    }

    /** It goes back in a header, which takes no such thing. */
    @Test
    fun anIdIsANumber() {
        for (id in listOf("é", "7\u0007", "-7", "7 ", "x", "1".repeat(20))) {
            assertEquals(id, listOf("5"), read("id: 5\nid: $id\ndata: 1\n\n").map { it.id })
        }
        assertEquals(listOf("9223372036854775807"), read("id: 9223372036854775807\ndata: 1\n\n").map { it.id })
    }

    @Test
    fun anEndlessEventEndsTheStream() {
        val reader = EventReader(longest = 100)
        reader.read(("data: " + "x".repeat(60) + "\n").encodeToByteArray())
        assertThrows(IOException::class.java) { reader.read(("data: " + "x".repeat(60)).encodeToByteArray()) }
    }
}
