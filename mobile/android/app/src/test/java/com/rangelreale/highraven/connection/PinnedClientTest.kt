package com.rangelreale.highraven.connection

import com.rangelreale.highraven.FakeCollector
import com.rangelreale.highraven.fingerprintOf
import com.rangelreale.highraven.newKey
import kotlin.time.Duration.Companion.milliseconds
import kotlin.time.Duration.Companion.seconds
import kotlinx.coroutines.flow.toList
import kotlinx.coroutines.runBlocking
import okhttp3.TlsVersion
import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test

class PinnedClientTest {
    private suspend fun PinnedClient.health(address: Address) = send("GET", address, listOf("healthz"))

    @Test
    fun takesTheRightKeyWhateverTheCertificateSays() = runBlocking {
        FakeCollector().use { collector ->
            assertTrue(PinnedClient(collector.fingerprint).health(collector.address) is Answer.Ok)
        }
    }

    @Test
    fun aWrongKeyIsSentNothing() = runBlocking {
        for (tls in listOf(TlsVersion.TLS_1_3, TlsVersion.TLS_1_2)) {
            FakeCollector(tls = listOf(tls)).use { collector ->
                val client = PinnedClient(fingerprintOf(newKey()))
                val token = Token("hrv_" + "x".repeat(43))
                assertEquals(Answer.WrongKey, client.send("GET", collector.address, listOf("sessions"), token = token))
                assertEquals("$tls", 0, collector.requests)
                // The same collector is reached by who knows its key.
                assertTrue(PinnedClient(collector.fingerprint).health(collector.address) is Answer.Ok)
            }
        }
    }

    @Test
    fun aChangedKeyIsRefusedByTheSameClient() = runBlocking {
        val first = FakeCollector()
        val client = PinnedClient(first.fingerprint)
        assertTrue(client.health(first.address) is Answer.Ok)
        val address = first.address
        first.close()
        FakeCollector(port = address.port).use { second ->
            assertEquals(Answer.WrongKey, client.health(address))
            assertEquals(0, second.requests)
        }
    }

    /** A resumed TLS session is not checked again, so it must not come from a client with another key. */
    @Test
    fun aSessionOfAnotherClientIsNotResumed() = runBlocking {
        for (tls in listOf(TlsVersion.TLS_1_3, TlsVersion.TLS_1_2)) {
            FakeCollector(tls = listOf(tls)).use { collector ->
                val right = PinnedClient(collector.fingerprint)
                assertTrue(right.health(collector.address) is Answer.Ok)
                val before = collector.requests
                assertEquals(Answer.WrongKey, PinnedClient(fingerprintOf(newKey())).health(collector.address))
                assertEquals(before, collector.requests)
                right.close() // the next connection is a new one, or resumes its own
                assertTrue(right.health(collector.address) is Answer.Ok)
            }
        }
    }

    @Test
    fun withoutAKeyTheFirstOneStays() = runBlocking {
        val first = FakeCollector()
        val client = PinnedClient.takingFirstKey()
        assertEquals(null, client.key)
        assertTrue(client.health(first.address) is Answer.Ok)
        assertEquals(first.fingerprint, client.key)
        val address = first.address
        first.close()
        FakeCollector(port = address.port).use { second ->
            assertEquals(Answer.WrongKey, client.health(address))
            assertEquals(0, second.requests)
            assertEquals(first.fingerprint, client.key)
        }
    }

    @Test
    fun withoutAKeyThereIsNoToken() {
        val client = PinnedClient.takingFirstKey()
        assertThrows(IllegalArgumentException::class.java) {
            runBlocking { client.send("GET", Address("127.0.0.1", 1), listOf("sessions"), token = Token("hrv_x")) }
        }
    }

    @Test
    fun aRedirectIsNotFollowed() = runBlocking {
        FakeCollector().use { other ->
            FakeCollector().use { collector ->
                collector.answers = {
                    mockwebserver3.MockResponse.Builder().code(307)
                        .addHeader("Location", "https://127.0.0.1:${other.port}/pair").build()
                }
                val answer = PinnedClient(collector.fingerprint).send("POST", collector.address, listOf("pair"))
                assertEquals(307, (answer as Answer.Refused).status)
                assertEquals(0, other.requests)
            }
        }
    }

    @Test
    fun anAnswerThatIsTooLargeOrNoJsonIsNone() = runBlocking {
        FakeCollector().use { collector ->
            val client = PinnedClient(collector.fingerprint)
            collector.health = "{\"a\": \"${"x".repeat(1000)}\"}"
            assertEquals(Answer.Nonsense, client.send("GET", collector.address, listOf("healthz"), most = 100))
            collector.health = "hello"
            assertEquals(Answer.Nonsense, client.health(collector.address))
        }
    }

    @Test
    fun reachesTheAddressThatAnswers() = runBlocking {
        FakeCollector().use { other ->
            FakeCollector().use { collector ->
                val gone = Address("127.0.0.1", 1)
                val client = PinnedClient(collector.fingerprint)
                val reached = client.reach(listOf(gone, other.address, collector.address), apart = 50.milliseconds)
                assertEquals(collector.address, (reached as Reached.At).address)
                assertEquals(0, other.requests)
                // Another key says more than nobody at all.
                assertEquals(Reached.Nowhere(Answer.WrongKey), client.reach(listOf(other.address, gone)))
                assertEquals(Reached.Nowhere(Answer.Unreachable), client.reach(listOf(gone)))
            }
        }
    }

    @Test
    fun aSilentStreamEnds() = runBlocking {
        FakeCollector().use { collector ->
            val client = PinnedClient(collector.fingerprint)
            val parts = client.follow(collector.address, listOf("stream"), Token(collector.viewerToken), silence = 1.seconds).toList()
            assertEquals(StreamPart.Ended(Answer.Unreachable), parts.last())
        }
    }

    @Test
    fun aTokenShowsInNoText() {
        val token = Token("hrv_secret")
        val texts = listOf("$token", "${NewlyPaired(fingerprintOf(newKey()), "Home", emptyList(), token)}")
        assertTrue(texts.none { "secret" in it })
    }
}
