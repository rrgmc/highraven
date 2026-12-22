package com.rangelreale.highraven

import com.rangelreale.highraven.connection.PairingEnd
import com.rangelreale.highraven.connection.PairingTarget
import com.rangelreale.highraven.connection.ViewerPairing
import com.rangelreale.highraven.connection.PinnedClient
import com.rangelreale.highraven.connection.Token
import com.rangelreale.highraven.meaning.toHex
import java.io.ByteArrayOutputStream
import java.io.File
import java.io.PrintStream
import java.util.logging.Handler
import java.util.logging.Level
import java.util.logging.LogRecord
import java.util.logging.Logger
import kotlin.time.Duration.Companion.milliseconds
import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class SecretsTest {
    /** Also with every logger of the libraries turned up. */
    @Test
    fun noSecretIsInALog() {
        val seen = ByteArrayOutputStream()
        val (out, err) = System.out to System.err
        val root = Logger.getLogger("")
        val libraries = listOf(
            "okhttp3.OkHttpClient", "okhttp3.internal.http2.Http2", "okhttp3.internal.concurrent.TaskRunner",
            "mockwebserver3.MockWebServer",
        ).map(Logger::getLogger)
        val handler = object : Handler() {
            override fun publish(record: LogRecord) = seen.write("${record.message} ${record.thrown}\n".encodeToByteArray())
            override fun flush() = Unit
            override fun close() = Unit
        }
        val proof = ByteArray(32) { 5 }
        try {
            System.setOut(PrintStream(seen, true))
            System.setErr(PrintStream(seen, true))
            root.addHandler(handler)
            libraries.forEach {
                it.level = Level.ALL
                it.addHandler(handler)
            }
            FakeCollector().use { collector ->
                collector.isAllowed = true
                val pairing = ViewerPairing(
                    "Phone", PairingTarget(listOf(collector.address), collector.fingerprint), { false }, {},
                    ViewerPairing.Timing(poll = 5.milliseconds), { proof },
                )
                pairing.confirm()
                assertTrue(runBlocking { pairing.run() } is PairingEnd.Paired)
                val client = PinnedClient(collector.fingerprint)
                runBlocking { client.send("GET", collector.address, listOf("sessions"), token = Token(collector.viewerToken)) }
                assertTrue(collector.asked.none { "hrv_" in it })
            }
        } finally {
            System.setOut(out)
            System.setErr(err)
            root.removeHandler(handler)
            libraries.forEach {
                it.level = null
                it.removeHandler(handler)
            }
        }
        assertTrue("the log was not seen at all", "MockWebServer" in seen.toString())
        assertFalse("hrv_" in seen.toString())
        assertFalse(toHex(proof) in seen.toString())
    }

    /** The app writes no log of its own. Whoever adds one has to say here what may be in it. */
    @Test
    fun theAppWritesNoLog() {
        val writes = Regex("\\b(Log\\.[a-z]+|println|printStackTrace|HttpLoggingInterceptor)\\b")
        val found = File("src/main/java").walkTopDown().filter { it.isFile && writes.containsMatchIn(it.readText()) }
        assertEquals(emptyList<File>(), found.toList())
    }
}
