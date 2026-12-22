package com.rangelreale.highraven.connection

import com.rangelreale.highraven.FakeCollector
import com.rangelreale.highraven.FakeCollector.Companion.json
import com.rangelreale.highraven.FakeCollector.Companion.over
import com.rangelreale.highraven.FakeCollector.Companion.refusal
import com.rangelreale.highraven.fingerprintOf
import com.rangelreale.highraven.newKey
import com.rangelreale.highraven.waitFor
import com.rangelreale.highraven.waitUntil
import java.io.IOException
import kotlin.time.Duration.Companion.milliseconds
import kotlin.time.Duration.Companion.seconds
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.async
import kotlinx.coroutines.cancelAndJoin
import kotlinx.coroutines.runBlocking
import mockwebserver3.MockResponse
import mockwebserver3.SocketEffect
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.Timeout

class ViewerPairingTest {
    @get:Rule
    val limit: Timeout = Timeout.seconds(120)

    private val collector = FakeCollector()
    private val kept = mutableListOf<NewlyPaired>()
    private var known: (com.rangelreale.highraven.meaning.Fingerprint) -> Boolean = { false }
    private var keep: suspend (NewlyPaired) -> Unit = { kept += it }

    private val byCode get() = PairingTarget(listOf(collector.address), collector.fingerprint, "Home")
    private val typed get() = PairingTarget(listOf(collector.address))

    @After
    fun close() = collector.close()

    private fun pairing(target: PairingTarget) = ViewerPairing(
        "My phone",
        target,
        { known(it) },
        { keep(it) },
        ViewerPairing.Timing(poll = 10.milliseconds, answer = 5.seconds, goodbye = 5.seconds),
    )

    private suspend fun ViewerPairing.comparing() = step.waitFor { it is PairingStep.Comparing } as PairingStep.Comparing

    private fun ending(target: PairingTarget = byCode, during: suspend (ViewerPairing) -> Unit = {}): PairingEnd = runBlocking(Dispatchers.Default) {
        val pairing = pairing(target)
        val end = async { pairing.run() }
        during(pairing)
        end.await()
    }

    private fun assertFailed(why: PairingFailure, end: PairingEnd) {
        assertEquals(PairingEnd.Failed(why), end)
        assertTrue("nothing is kept", kept.isEmpty())
    }

    @Test
    fun pairsByACodeAndByATypedAddress() {
        for (target in listOf(byCode, typed)) {
            kept.clear()
            collector.isAllowed = false
            val end = ending(target) {
                val shown = it.comparing()
                assertEquals("Home", shown.collectorName)
                assertEquals(collector.number, shown.number)
                assertTrue("nothing is kept before the two yeses", kept.isEmpty())
                it.confirm()
                collector.isAllowed = true
            }
            assertEquals(PairingEnd.Paired(collector.fingerprint, "Home"), end)
            assertEquals(collector.fingerprint, kept.single().fingerprint)
            assertEquals(listOf(collector.address), kept.single().addresses)
            assertEquals(Token(collector.viewerToken), kept.single().token)
            assertFalse("cancel" in collector.steps)
        }
    }

    /** Allow alone is not enough: a false collector would simply say it. */
    @Test
    fun theProofWaitsForBothYeses() {
        collector.isAllowed = true
        ending {
            it.step.waitFor { step -> step is PairingStep.Comparing && step.isAllowed }
            val polls = collector.steps.count { step -> step == "status" }
            waitUntil("some more questions") { collector.steps.count { step -> step == "status" } > polls + 3 }
            assertFalse("collect" in collector.steps)
            it.confirm()
        }
        collector.isAllowed = false
        collector.steps.clear()
        ending {
            it.comparing()
            it.confirm()
            waitUntil("some questions") { collector.steps.count { step -> step == "status" } > 3 }
            assertFalse("collect" in collector.steps)
            collector.isAllowed = true
        }
        assertEquals(2, kept.size)
    }

    @Test
    fun numbersThatDifferEndIt() {
        collector.isAllowed = true
        val end = ending {
            it.comparing()
            it.deny()
        }
        assertFailed(PairingFailure.NumbersDiffer, end)
        assertEquals("cancel", collector.steps.last())
        assertFalse("collect" in collector.steps)
    }

    @Test
    fun leavingTellsTheCollector() = runBlocking(Dispatchers.Default) {
        val pairing = pairing(byCode)
        val end = async { pairing.run() }
        pairing.comparing()
        end.cancelAndJoin()
        assertEquals("cancel", collector.steps.last())
        assertTrue(kept.isEmpty())
    }

    @Test
    fun aCodeWithAnotherKeySendsNothing() {
        assertFailed(PairingFailure.WrongKey, ending(byCode.copy(fingerprint = fingerprintOf(newKey()))))
        assertEquals(0, collector.requests)
    }

    @Test
    fun aKnownCollectorOnlyHasANewAddress() {
        known = { it == collector.fingerprint }
        for (target in listOf(byCode, typed)) {
            assertEquals(PairingEnd.KnownAlready(collector.fingerprint, listOf(collector.address)), ending(target))
        }
        assertTrue(collector.steps.isEmpty())
    }

    @Test
    fun saysWhyItCannotStart() {
        collector.isOpen = false
        assertFailed(PairingFailure.NotOpen, ending())
        val answers = mapOf(
            refusal(409, "pairing_busy") to PairingFailure.Busy,
            refusal(426, "protocol_version", ""","version": 2""") to PairingFailure.AppTooOld,
            refusal(426, "protocol_version", ""","version": 0""") to PairingFailure.CollectorTooOld,
            refusal(503, "stopping") to PairingFailure.Unreachable,
            refusal(400, "bad_request") to PairingFailure.Failed,
            json(200, """{"id": "p1", "name": "Ho\u202eme", "random": "${"07".repeat(32)}"}""") to PairingFailure.Failed,
            json(200, """{"id": "p1", "name": "Home", "random": "07"}""") to PairingFailure.Failed,
            json(200, "hello") to PairingFailure.Failed,
        )
        for ((answer, why) in answers) {
            collector.answers = { answer }
            assertFailed(why, ending())
        }
        collector.health = """{"app": "something-else"}"""
        assertFailed(PairingFailure.NotACollector, ending(typed))
        collector.close()
        assertFailed(PairingFailure.Unreachable, ending())
    }

    @Test
    fun saysHowTheCollectorEndedIt() {
        val reasons = mapOf(
            "refused" to PairingFailure.Refused,
            "expired" to PairingFailure.Expired,
            "cancelled" to PairingFailure.Over,
            "failed" to PairingFailure.Over,
            "unknown" to PairingFailure.Over,
        )
        for ((reason, why) in reasons) {
            collector.answers = { if (it == "status") over(reason) else null }
            assertFailed(why, ending { it.comparing() })
        }
        collector.answers = { if (it == "collect") refusal(500, "store") else null }
        collector.isAllowed = true
        assertFailed(PairingFailure.NotStoredThere, ending { it.confirm() })
    }

    @Test
    fun aShortSilenceIsNoEndAndALongOneIs() {
        val lost = MockResponse.Builder().onResponseStart(SocketEffect.ShutdownConnection).build()
        var silences = 2
        collector.answers = { if (it == "status" && silences-- > 0) lost else null }
        collector.isAllowed = true
        assertTrue(ending { it.confirm() } is PairingEnd.Paired)
        kept.clear()

        collector.answers = { if (it == "status") lost else null }
        assertFailed(PairingFailure.Unreachable, ending())
    }

    @Test
    fun aLostTokenIsAskedForAgain() {
        val lost = MockResponse.Builder().onResponseStart(SocketEffect.ShutdownConnection).build()
        var losses = 1
        collector.answers = { if (it == "collect" && losses-- > 0) lost else null }
        collector.isAllowed = true
        assertTrue(ending { it.confirm() } is PairingEnd.Paired)
        assertEquals(1, kept.size)
    }

    /** A start costs the collector one of five tries, so it is never sent twice. */
    @Test
    fun aStartIsSentOnce() {
        collector.answers = {
            if (it == "start") MockResponse.Builder().onResponseStart(SocketEffect.ShutdownConnection).build() else null
        }
        assertFailed(PairingFailure.Unreachable, ending())
        assertEquals(listOf("start"), collector.steps)
    }

    @Test
    fun aCollectorThatDoesNotKnowPhonesForgetsThisOne() {
        collector.knowsViewers = false
        collector.isAllowed = true
        assertFailed(PairingFailure.DoesNotKnowPhones, ending { it.confirm() })
        assertEquals(1, collector.removals)
    }

    @Test
    fun whatCannotBeKeptIsTakenBack() {
        keep = { throw IOException("the disk is full") }
        collector.isAllowed = true
        assertFailed(PairingFailure.NotStoredHere, ending { it.confirm() })
        assertEquals(1, collector.removals)
    }
}
