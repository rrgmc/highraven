package com.rangelreale.highraven.ui

import android.os.Looper
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.junit4.v2.createComposeRule
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.test.core.app.ActivityScenario
import com.rangelreale.highraven.HighRaven
import com.rangelreale.highraven.MainActivity
import com.rangelreale.highraven.store.TextSize
import org.junit.Assert.assertEquals
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
class TextSizeRowTest {
    @get:Rule
    val compose = createComposeRule()

    @Test
    fun offersTheSystemsSizeAndItsOwn() {
        val chosen = mutableListOf<Int?>()
        compose.setContent { HighRavenTheme { TextSizeRow(90, systemPercent = 130) { chosen += it } } }
        compose.onNode(hasText("Text size") and hasText("90%")).performClick()
        compose.onNodeWithText("80%").performClick()
        compose.onNode(hasText("Text size")).performClick()
        compose.onNodeWithText("Same as the system (130%)").performClick()
        assertEquals(listOf(80, null), chosen)
    }
}

/** Of the whole activity, so that its menus and dialogs have it too. */
@RunWith(RobolectricTestRunner::class)
@Config(application = HighRaven::class, fontScale = 1.3f)
class TextSizeOfTheAppTest {
    private val app get() = RuntimeEnvironment.getApplication() as HighRaven

    private fun ActivityScenario<MainActivity>.scale(): Float {
        shadowOf(Looper.getMainLooper()).idle()
        var scale = 0f
        onActivity { scale = it.resources.configuration.fontScale }
        return scale
    }

    @Test
    fun aChoiceShowsAtOnceAndTheSystemsComesBack() {
        ActivityScenario.launch(MainActivity::class.java).use { activity ->
            assertEquals(1.3f, activity.scale())
            app.textSize.set(80)
            assertEquals(0.8f, activity.scale())
            assertEquals("the system's is still known", 1.3f, app.resources.configuration.fontScale)
            app.textSize.set(null)
            assertEquals(1.3f, activity.scale())
        }
    }

    @Test
    fun theAppOpensWithIt() {
        TextSize(app.noBackupFilesDir.resolve("textsize.json")).set(90)
        app.textSize.load()
        ActivityScenario.launch(MainActivity::class.java).use { assertEquals(0.9f, it.scale()) }
    }
}
