package com.rangelreale.highraven.notices

import android.app.Application
import android.graphics.Bitmap
import android.graphics.Color
import com.rangelreale.highraven.meaning.ChosenLook
import com.rangelreale.highraven.meaning.Notice
import com.rangelreale.highraven.meaning.PillLook
import com.rangelreale.highraven.meaning.PillLooks
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment

/** What the picture holds, as tests/ui/tst_noticepicture.cpp has it for the desktop. */
@RunWith(RobolectricTestRunner::class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(application = Application::class)
class NoticePictureTest {
    private val pictures = NoticePicture(RuntimeEnvironment.getApplication().assets)
    private val failed = Notice(35, "ci_failed", null, "claude:1", project = "example/web-shop")

    private fun looks(icon: String, project: String = failed.project) =
        PillLooks().with(ChosenLook("project", project, PillLook(icon)))

    /** Its upper left quarter, which the badge does not reach. */
    private fun Bitmap.project() = Bitmap.createBitmap(this, 0, 0, width / 2, height / 2)

    @Test
    fun showsTheChosenIcon() {
        val plain = pictures.draw(failed, PillLooks())
        assertEquals(Color.parseColor(ProjectSign.colorOf(failed.project)), plain.getPixel(110, 12))
        assertTrue("of another project", pictures.draw(failed, looks("lucide:bird", "example/other")).sameAs(plain))
        assertTrue("one of a newer version is as none", pictures.draw(failed, looks("lucide:not-there")).sameAs(plain))
        assertFalse(pictures.draw(failed, looks("lucide:bird")).sameAs(plain))
    }

    @Test
    fun showsTheStatus() {
        val kinds = listOf(
            "needs_input", "may_need_input", "stuck", "error", "ci_failed", "pr_blocked", "ready_to_merge", "turn_finished", "pr_merged",
            "all_merged", "tag_passed", "pushed", "not_landed", "from_the_future",
        )
        val drawn = kinds.map { pictures.draw(failed.copy(kind = it), PillLooks()) }
        // Only the badge differs, at the lower right, and each has its own.
        assertTrue(drawn.all { it.project().sameAs(drawn[0].project()) })
        drawn.forEachIndexed { at, one -> assertTrue(kinds[at], drawn.drop(at + 1).none { it.sameAs(one) }) }
        assertEquals("a gap around it", 0, Color.alpha(drawn[0].getPixel(200, 159)))
    }

    @Test
    fun leavesOutAProjectThatIsNotThere() {
        val alone = pictures.draw(failed.copy(project = ""), PillLooks())
        assertEquals(alone.getPixel(40, 128), alone.getPixel(NoticePicture.SIDE - 40, 128))
        assertTrue(Color.alpha(alone.getPixel(40, 128)) > 0)
    }
}
