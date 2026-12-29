package com.rangelreale.highraven.ui

import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.hasContentDescription
import androidx.compose.ui.test.hasScrollToNodeAction
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.junit4.v2.createComposeRule
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollToNode
import com.rangelreale.highraven.OpenSession
import com.rangelreale.highraven.SessionTarget
import com.rangelreale.highraven.live.Link
import com.rangelreale.highraven.live.SampleBoard
import com.rangelreale.highraven.live.busy
import com.rangelreale.highraven.meaning.ForgeTrouble
import java.time.Instant
import java.util.TimeZone
import org.junit.After
import org.junit.Before
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

/** Who works for a session, what its next prompt costs, and which token does not work. */
@RunWith(RobolectricTestRunner::class)
@Config(qualifiers = "w411dp-h891dp")
class SessionDetailsTest {
    @get:Rule
    val compose = createComposeRule()

    private val zone = TimeZone.getDefault()
    private val rejected = ForgeTrouble("github.com", "github", listOf("example"), ForgeTrouble.REJECTED, null)

    @Before
    fun setUp() = TimeZone.setDefault(TimeZone.getTimeZone("UTC"))

    @After
    fun tearDown() = TimeZone.setDefault(zone)

    @Test
    fun theDetailsHaveTheSubagentsAndTheCache() {
        val session = checkNotNull(SampleBoard.busy.data.sessions.find { it.id == "claude:links" })
        val open = OpenSession(SessionTarget(session.id, checkNotNull(SampleBoard.busy.collector).fingerprint.text), session = session)
        compose.setContent {
            CompositionLocalProvider(LocalClock provides { SampleBoard.now }) {
                HighRavenTheme { SessionScreen(SampleBoard.busy, open, null, SessionActions()) }
            }
        }
        val list = compose.onNode(hasScrollToNodeAction())
        for (line in listOf(
            "Try the links of the first pages: running, Explore · medium · 16 min",
            "Look up where the lost pages went: running, general-purpose · 8 min",
            "Try the links of the maps: ended, Explore · medium · 13 min",
        )) {
            list.performScrollToNode(hasContentDescription(line))
        }
        for (text in listOf(
            "Subagents: 3 running",
            "And 1 more, of which nothing else is known.",
            "The cache stays warm until 12:40.",
            "claude-opus, medium effort",
        )) {
            list.performScrollToNode(hasText(text))
        }
    }

    @Test
    fun theWarningOfATokenStaysAwayOnceItWasRead() {
        var state by mutableStateOf(SampleBoard.connected.let { it.copy(data = it.data.copy(forgeTroubles = listOf(rejected))) })
        fun tell(vararg troubles: ForgeTrouble) {
            state = state.copy(data = state.data.copy(forgeTroubles = troubles.toList()))
            compose.waitForIdle()
        }
        compose.setContent {
            CompositionLocalProvider(LocalClock provides { SampleBoard.now }) { HighRavenTheme { Shell(state, ShellActions()) } }
        }
        val text = "github.com rejects the collector's token for example. Its pull requests and checks are out of date."
        compose.onNodeWithText(text).assertIsDisplayed()
        compose.onNodeWithText("Dismiss").performClick()
        compose.onNodeWithText(text).assertDoesNotExist()
        // Another try of the collector is the same trouble.
        tell(rejected.copy(until = Instant.parse("2026-12-01T12:30:00Z")))
        compose.onNodeWithText("Dismiss").assertDoesNotExist()
        // Once it was over it is a new one.
        tell()
        tell(rejected)
        compose.onNodeWithText(text).assertIsDisplayed()
        // Nobody knows without the collector.
        state = state.copy(link = Link.Trying(SampleBoard.now))
        compose.waitForIdle()
        compose.onNodeWithText(text).assertDoesNotExist()
    }
}
