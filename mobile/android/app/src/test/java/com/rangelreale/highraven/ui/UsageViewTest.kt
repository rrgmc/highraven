package com.rangelreale.highraven.ui

import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.junit4.v2.createComposeRule
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import com.rangelreale.highraven.live.Link
import com.rangelreale.highraven.live.SampleBoard
import com.rangelreale.highraven.meaning.UsageReading
import com.rangelreale.highraven.meaning.View
import com.rangelreale.highraven.meaning.Views
import com.rangelreale.highraven.meaning.jsonObjectOf
import java.time.Instant
import java.util.TimeZone
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Before
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode

@RunWith(RobolectricTestRunner::class)
@GraphicsMode(GraphicsMode.Mode.NATIVE) // else a letter has no width
@Config(qualifiers = "w411dp-h891dp")
class UsageViewTest {
    @get:Rule
    val compose = createComposeRule()

    private val sample = SampleBoard()
    private var views by mutableStateOf(Views())
    private var now by mutableStateOf(SampleBoard.now)
    private val zone = TimeZone.getDefault()

    @Before
    fun setUp() = TimeZone.setDefault(TimeZone.getTimeZone("UTC"))

    @After
    fun tearDown() = TimeZone.setDefault(zone)

    private fun show(settings: String = "{}") {
        views = Views(listOf(View("usage", "Usage", View.USAGE, checkNotNull(jsonObjectOf(settings)))))
        val types = viewTypesOf(sample)
        compose.setContent {
            val board by sample.state.collectAsState()
            val at = now
            CompositionLocalProvider(LocalClock provides { at }) {
                HighRavenTheme {
                    Shell(board, ShellActions(onViews = { how -> views = how(views) }), views = views, look = rememberLook(), types = types)
                }
            }
        }
        compose.waitForIdle()
    }

    private fun showWith(usage: List<UsageReading>?, link: Link = Link.Connected) {
        sample.state.value = sample.state.value.let { it.copy(link = link, data = it.data.copy(usage = usage)) }
        show()
    }

    private fun limit(spoken: String) = compose.onNodeWithContentDescription(spoken)

    private fun text(text: String) = compose.onNodeWithText(text, substring = true, useUnmergedTree = true)

    @Test
    fun showsEachAccountWithItsLimits() {
        show()
        text("~/.claude · laptop").assertIsDisplayed()
        limit("5 hours: 12% used, starts again at 14:00, in 2 h").assertIsDisplayed()
        limit("Week: 40% used, starts again on Sat 15:00").assertIsDisplayed()
        limit("Week · Fable: 3% used").assertIsDisplayed()
        text("0 sessions · read 1 h ago").assertIsDisplayed()
        limit("5 hours: started again at 11:00, not read since").assertIsDisplayed()
        text("No plan with limits").assertIsDisplayed()
    }

    /** An old copy is not true for ever. */
    @Test
    fun aLimitStartsAgainWhileNothingIsConnected() {
        sample.state.value = SampleBoard.with(Link.Trying(SampleBoard.now))
        now = Instant.parse("2026-12-01T14:00:00Z")
        show()
        limit("5 hours: started again at 14:00, not read since").assertIsDisplayed()
        text("0 sessions · read 3 h ago").assertExists()
    }

    @Test
    fun theFormChangesWhatShows() {
        show()
        compose.onNodeWithContentDescription("Filter and view").performClick()
        text("Machine").assertDoesNotExist()
        text("Claude Code").performClick()
        text("Show the limits of single models").performClick()
        text("Sort by").performClick()
        text("Name").performClick()
        compose.waitForIdle()
        assertEquals(
            jsonObjectOf("""{"filter": {"agent": {"include": ["claude"]}}, "order": "name", "model_limits": false}"""),
            views.views.single().settings,
        )
    }

    @Test
    fun saysWhyThereIsNothing() {
        showWith(emptyList())
        text("No usage was read yet").assertIsDisplayed()
    }

    @Test
    fun saysThatItWasNotLoaded() {
        showWith(null)
        text("The usage of the accounts cannot be loaded").assertIsDisplayed()
    }

    @Test
    fun saysThatTheFilterLeavesThemOut() {
        show("""{"filter": {"agent": {"include": ["gemini"]}}}""")
        text("Nothing to show").assertIsDisplayed()
        text("Change the filter…").performClick()
        text("Gemini CLI").assertIsDisplayed()
    }
}
