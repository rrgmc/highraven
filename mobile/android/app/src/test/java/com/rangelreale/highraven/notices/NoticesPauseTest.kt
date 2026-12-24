package com.rangelreale.highraven.notices

import android.app.Application
import android.content.Intent
import com.rangelreale.highraven.connection.Address
import com.rangelreale.highraven.connection.NewlyPaired
import com.rangelreale.highraven.connection.Token
import com.rangelreale.highraven.live.SampleBoard
import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.store.CollectorList
import com.rangelreale.highraven.store.MemoryKeys
import com.rangelreale.highraven.store.TokenSeal
import java.time.Instant
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.emptyFlow
import kotlinx.coroutines.runBlocking
import kotlinx.coroutines.withTimeout
import kotlin.time.Duration.Companion.milliseconds
import kotlin.time.Duration.Companion.seconds
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config

/** The service for the notices of a closed app, when the user pauses the app. */
@RunWith(RobolectricTestRunner::class)
@Config(application = Application::class)
class NoticesPauseTest {
    @get:Rule
    val folder = TemporaryFolder()

    private val app: Application get() = RuntimeEnvironment.getApplication()
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Default)
    private val home = checkNotNull(Fingerprint.fromText("ab".repeat(32)))
    private val paused = MutableStateFlow<Instant?>(SampleBoard.now)

    @After
    fun close() = scope.cancel()

    private suspend fun started(): Intent = withTimeout(30.seconds) {
        var next: Intent? = null
        while (next == null) {
            next = shadowOf(app).nextStartedService
            if (next == null) delay(10.milliseconds)
        }
        next
    }

    @Test
    fun theServiceStartsOnlyOnceTheUserResumes() = runBlocking {
        val list = CollectorList(folder.root.resolve("collectors.json"), TokenSeal(MemoryKeys()))
        list.load()
        list.add(NewlyPaired(home, "Home", listOf(Address("192.0.2.10", 47611)), Token("a".repeat(43))))
        val notices = Notices(
            app, scope, folder.root.resolve("notices.json"), list, SampleBoard(), emptyFlow(), { true }, { true }, paused,
        )
        notices.load()
        notices.memory.setInBackground(true)
        notices.memory.setReadTo(home, "7")
        notices.follow()
        notices.setOpen(true)
        var isAsked = false
        notices.startInBackground { isAsked = true }
        withTimeout(30.seconds) { while (!isAsked) delay(10.milliseconds) }
        assertNull(shadowOf(app).nextStartedService)

        paused.value = null
        assertEquals(NoticeService::class.java.name, started().component?.className)
        assertEquals("what came meanwhile stays away", "", notices.memory.readTo(home))
    }
}
