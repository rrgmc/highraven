package com.rangelreale.highraven.ui

import android.content.Intent
import android.net.Uri
import android.os.Looper
import androidx.compose.ui.semantics.SemanticsActions
import androidx.compose.ui.test.assertIsSelected
import androidx.compose.ui.test.hasContentDescription
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.isSelectable
import androidx.compose.ui.test.junit4.v2.createEmptyComposeRule
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.text.TextLayoutResult
import androidx.compose.ui.text.font.FontWeight
import androidx.test.core.app.ActivityScenario
import androidx.test.platform.app.InstrumentationRegistry
import com.rangelreale.highraven.FakeCollector
import com.rangelreale.highraven.FakeStream
import com.rangelreale.highraven.HighRaven
import com.rangelreale.highraven.LIMIT
import com.rangelreale.highraven.MainActivity
import com.rangelreale.highraven.connection.NewlyPaired
import com.rangelreale.highraven.connection.Token
import com.rangelreale.highraven.meaning.Texts
import com.rangelreale.highraven.notices.HandledWord
import com.rangelreale.highraven.store.LastView
import java.io.InputStream
import java.io.OutputStream
import java.security.Key
import java.security.KeyStoreSpi
import java.security.Provider
import java.security.SecureRandom
import java.security.Security
import java.security.cert.Certificate
import java.security.spec.AlgorithmParameterSpec
import java.util.Collections
import java.util.Date
import java.util.Enumeration
import javax.crypto.KeyGenerator
import javax.crypto.KeyGeneratorSpi
import javax.crypto.SecretKey
import kotlinx.coroutines.runBlocking
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Before
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config

/**
 * What makes a session seen, in the whole app with a collector that only pretends: each way to open its
 * page says so once, with the token of a viewer and without any notice.
 */
@RunWith(RobolectricTestRunner::class)
@Config(application = HighRaven::class, qualifiers = "w411dp-h891dp")
class OpenedSessionTest {
    @get:Rule
    val compose = createEmptyComposeRule()

    private val collector = FakeCollector()
    private val app: HighRaven get() = RuntimeEnvironment.getApplication() as HighRaven
    private lateinit var activity: ActivityScenario<MainActivity>
    private lateinit var stream: FakeStream

    private val news = ""","unseen_since": "2026-12-18T10:26:00.000Z""""

    // In one line, as the stream has it.
    private fun session(more: String = "", title: String = "One") =
        """{"id": "claude:1", "agent": "claude", "title": "$title", "state": "working", "open": {"web": "$PAGE"}$more}"""

    @Before
    fun pair() {
        Security.addProvider(InventedKeystore)
        collector.sessions = """{"sessions": [${session(news)}]}"""
        runBlocking { app.collectors.add(NewlyPaired(collector.fingerprint, collector.name, listOf(collector.address), Token(collector.viewerToken))) }
    }

    @After
    fun close() {
        app.board.setLookedAt(false)
        if (::activity.isInitialized) activity.close()
        collector.close()
        Security.removeProvider(InventedKeystore.name)
    }

    private fun start(intent: Intent = Intent(app, MainActivity::class.java)) {
        activity = ActivityScenario.launch(intent)
        // As when the app comes to the front, which nothing tells it here.
        app.board.setLookedAt(true)
        // Not by waiting for the queue, as the app needs this thread to connect.
        waitFor("a stream") { collector.streams.isNotEmpty() }
        stream = collector.streams.remove()
        stream.event("reset")
    }

    /** With the app's own work on this thread, which else waits for the test. */
    private fun waitFor(what: String, isIt: () -> Boolean) = compose.waitUntil(what, LIMIT.inWholeMilliseconds) {
        shadowOf(Looper.getMainLooper()).idle()
        isIt()
    }

    private fun waitForText(text: String) = waitFor(text) { compose.onAllNodesWithText(text, useUnmergedTree = true).fetchSemanticsNodes().isNotEmpty() }

    private fun waitForPage() = waitFor("the page") { compose.onAllNodesWithText("Session").fetchSemanticsNodes().isNotEmpty() }

    private fun isBold(title: String): Boolean {
        val results = mutableListOf<TextLayoutResult>()
        val node = compose.onNode(hasText(title), useUnmergedTree = true).fetchSemanticsNode()
        node.config[SemanticsActions.GetTextLayoutResult].action?.invoke(results)
        return results.single().layoutInput.style.fontWeight == FontWeight.Bold
    }

    private val seen = """{"session":"claude:1"}"""

    /** What was said until now. A word that starts later has arrived by then, so one on its way most likely has too. */
    private fun said(): List<String> {
        val last = """{"session":"last"}"""
        runBlocking { HandledWord(app.collectors, { true }).opened(null, "last") }
        compose.waitForIdle()
        return collector.handled.filter { it != last }
    }

    @Test
    fun aTapOnItsRowSaysSoAndTheRowIsPlainOnceTheCollectorSaysSo() {
        start()
        waitForText("One")
        assertEquals(true, isBold("One"))
        assertEquals("a list is no look", emptyList<String>(), said())
        compose.onNodeWithText("One").performClick()
        waitForPage()
        waitFor("it is told") { collector.handled.contains(seen) }
        stream.event("session", session())
        waitFor("no news on the page") { app.board.state.value.data.sessions.single().unseenSince == null }
        compose.onNodeWithContentDescription("Back").performClick()
        waitForText("One")
        assertEquals(false, isBold("One"))
        compose.onNode(hasContentDescription(Texts.UNSEEN, substring = true), useUnmergedTree = true).assertDoesNotExist()
        assertEquals(listOf(seen), said())
    }

    /** Closed by the user, so that the system has saved nothing of the screen. */
    @Test
    fun theAppOpensOnTheLastView() {
        fun tab(name: String) = compose.onNode(hasText(name) and isSelectable())
        start()
        waitForText("One")
        tab("Activity").performClick()
        waitFor("it is kept") { app.lastView.id == "activity" }
        activity.close()
        app.board.setLookedAt(false)
        start()
        waitFor("the tabs") { compose.onAllNodes(hasText("Activity") and isSelectable()).fetchSemanticsNodes().isNotEmpty() }
        tab("Activity").assertIsSelected()
        assertEquals("activity", LastView(app.noBackupFilesDir.resolve("look.json")).apply { load() }.id)
    }

    /** As when it was opened on another device: the row changes where it is. */
    @Test
    fun aRowFollowsWhatOthersHaveSeen() {
        start()
        waitForText("One")
        assertEquals(true, isBold("One"))
        stream.event("session", session())
        waitFor("it is plain") { !isBold("One") }
        stream.event("session", session(news))
        waitFor("it is bold") { isBold("One") }
        assertEquals(emptyList<String>(), said())
    }

    @Test
    fun aPageThatStaysOpenSaysNothingOfLaterNewsNorOfATurnedDevice() {
        start()
        waitForText("One")
        compose.onNodeWithText("One").performClick()
        waitForPage()
        waitFor("it is told") { collector.handled.contains(seen) }
        stream.event("session", session(news, "One with news"))
        waitForText("One with news")
        assertEquals(listOf(seen), said())
        // The same as when the system has ended the app and brings it back.
        activity.recreate()
        waitForPage()
        assertEquals(listOf(seen), said())
        // To go on in the agent's app is a look at it.
        compose.onNodeWithText("Open in Claude").performClick()
        waitFor("it is told again") { collector.handled.count { it == seen } == 2 }
        assertEquals(listOf(seen, seen), said())
    }

    @Test
    fun itsNotificationSaysSo() {
        start(MainActivity.openSession(app, collector.fingerprint, "claude:1"))
        waitForPage()
        waitFor("it is told") { collector.handled.contains(seen) }
        activity.recreate()
        waitForPage()
        assertEquals(listOf(seen), said())
        // Tapped again while its page shows.
        val again = MainActivity.openSession(app, collector.fingerprint, "claude:1")
        activity.onActivity { InstrumentationRegistry.getInstrumentation().callActivityOnNewIntent(it, again) }
        waitFor("it is told again") { collector.handled.count { it == seen } == 2 }
        assertEquals(listOf(seen, seen), said())
    }

    @Test
    fun aLinkToItSaysSo() {
        start(Intent(Intent.ACTION_VIEW, Uri.parse("highraven:session/claude:1")).setClass(app, MainActivity::class.java))
        waitForPage()
        waitFor("it is told") { collector.handled.contains(seen) }
        assertEquals(listOf(seen), said())
    }
}

private const val PAGE = "https://claude.ai/code/session_01AB"

/** The JVM has no Keystore of Android's. This one keeps the app's one key in memory. */
private object InventedKeystore : Provider("AndroidKeyStore", 1.0, "for tests") {
    private fun readResolve(): Any = InventedKeystore
    @Volatile private var key: SecretKey? = null

    init {
        putService(Made("KeyStore", "AndroidKeyStore") { Store() })
        putService(Made("KeyGenerator", "AES") { Generator() })
    }

    private class Made(type: String, name: String, private val make: () -> Any) : Service(InventedKeystore, type, name, "", null, null) {
        override fun newInstance(parameter: Any?): Any = make()
    }

    private class Generator : KeyGeneratorSpi() {
        override fun engineInit(random: SecureRandom?) = Unit
        override fun engineInit(params: AlgorithmParameterSpec?, random: SecureRandom?) = Unit
        override fun engineInit(size: Int, random: SecureRandom?) = Unit
        override fun engineGenerateKey(): SecretKey =
            KeyGenerator.getInstance("AES", "SunJCE").apply { init(256) }.generateKey().also { key = it }
    }

    private class Store : KeyStoreSpi() {
        override fun engineGetKey(alias: String?, password: CharArray?): Key? = key
        override fun engineLoad(stream: InputStream?, password: CharArray?) = Unit
        override fun engineStore(stream: OutputStream?, password: CharArray?) = Unit
        override fun engineGetCertificateChain(alias: String?): Array<Certificate>? = null
        override fun engineGetCertificate(alias: String?): Certificate? = null
        override fun engineGetCreationDate(alias: String?): Date? = null
        override fun engineSetKeyEntry(alias: String?, key: Key?, password: CharArray?, chain: Array<out Certificate>?) = Unit
        override fun engineSetKeyEntry(alias: String?, key: ByteArray?, chain: Array<out Certificate>?) = Unit
        override fun engineSetCertificateEntry(alias: String?, cert: Certificate?) = Unit
        override fun engineDeleteEntry(alias: String?) = Unit
        override fun engineAliases(): Enumeration<String> = Collections.emptyEnumeration()
        override fun engineContainsAlias(alias: String?) = key != null
        override fun engineSize() = if (key == null) 0 else 1
        override fun engineIsKeyEntry(alias: String?) = key != null
        override fun engineIsCertificateEntry(alias: String?) = false
        override fun engineGetCertificateAlias(cert: Certificate?): String? = null
    }
}
