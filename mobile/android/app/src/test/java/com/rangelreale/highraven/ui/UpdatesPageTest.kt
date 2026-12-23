package com.rangelreale.highraven.ui

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.junit4.v2.createComposeRule
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import com.rangelreale.highraven.updates.Answer
import com.rangelreale.highraven.updates.Release
import com.rangelreale.highraven.updates.UpdateState
import org.junit.Assert.assertEquals
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(qualifiers = "w411dp-h891dp")
class UpdatesPageTest {
    @get:Rule
    val compose = createComposeRule()

    private val release = Release("1.4.0", "• A new list", "https://example.com/app.apk")
    private val done = mutableListOf<String>()

    private fun text(text: String) = compose.onNodeWithText(text, substring = true)

    @Test
    fun thePageHasTheSwitchTheAnswerAndTheDownload() {
        var state by mutableStateOf(UpdateState("1.3.0"))
        compose.setContent {
            HighRavenTheme { UpdatesPage(state, { done += "on: $it" }, { done += "check" }, { done += it.link }, {}) }
        }
        text("You have version 1.3.0.").assertIsDisplayed()
        text("Download").assertDoesNotExist()
        text("Check for updates once a day").performClick()
        text("Check now").performClick()
        state = state.copy(answer = Answer.Asking)
        text("Check now").assertIsNotEnabled()
        state = state.copy(answer = Answer.Latest)
        text("This is the latest version.").assertIsDisplayed()
        state = state.copy(answer = Answer.Failed)
        text("could not check").assertIsDisplayed()
        state = state.copy(answer = Answer.None, release = release)
        text("Version 1.4.0 is available").assertIsDisplayed()
        text("A new list").assertIsDisplayed()
        text("Download").performClick()
        assertEquals(listOf("on: false", "check", release.link), done)
    }

    @Test
    fun theNotice() {
        compose.setContent {
            HighRavenTheme { UpdateNotice(release, "1.3.0", { done += "download" }, { done += "later" }) }
        }
        text("Version 1.4.0 is available").assertIsDisplayed()
        text("You have version 1.3.0.").assertIsDisplayed()
        text("Later").performClick()
        text("Download").performClick()
        assertEquals(listOf("later", "download"), done)
    }

    @Test
    fun theLineSaysWhenThereIsOne() {
        var state by mutableStateOf(UpdateState("1.3.0"))
        compose.setContent { HighRavenTheme { UpdatesLine(state) { done += "open" } } }
        text("You have version 1.3.0.").assertIsDisplayed()
        state = state.copy(release = release)
        text("Version 1.4.0 is available").assertIsDisplayed()
        text("Updates").performClick()
        assertEquals(listOf("open"), done)
    }
}
