package com.rangelreale.highraven.ui

import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.PathParser
import com.rangelreale.highraven.meaning.IconLibrary
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment

/** The icon set as the app has it. */
@RunWith(RobolectricTestRunner::class)
class PillIconsTest {
    private val library = RuntimeEnvironment.getApplication().assets.open("icons.tsv").use(IconLibrary::read)

    @Test
    fun everyIconCanBeDrawn() {
        assertTrue("${library.all.size} icons", library.all.size > 5000)
        assertEquals("every ID is there once", library.all.size, library.all.distinctBy { it.id }.size)
        for (icon in library.all) {
            for (shape in listOf(icon.fill, icon.lines).filter { it.isNotEmpty() }) {
                val nodes = try {
                    PathParser().parsePathString(shape).toNodes()
                } catch (wrong: RuntimeException) {
                    throw AssertionError("${icon.id} cannot be read", wrong)
                }
                assertTrue(icon.id, nodes.size > 1)
            }
            if (icon.colour.isNotEmpty()) assertNotNull(icon.id, colourFrom("#${icon.colour}"))
        }
    }

    /** As on the desktop (tests/ui/tst_pilllooks.cpp). */
    @Test
    fun theSearch() {
        fun ids(text: String) = library.search(text).map { it.id }
        assertTrue("brand:claude" in ids("claude"))
        assertTrue("by another name of it", "brand:openai" in ids("openai"))
        assertTrue("lucide:square-terminal" in ids("square  terminal"))
        assertEquals("lucide:laptop", ids("Laptop").first())
        assertTrue("only the start of a word", library.search("git").none { it.title == "Digital Ocean" })
        assertEquals(library.all.size, library.search(" ").size)
        assertTrue(library.search("no such icon").isEmpty())
        assertNull(library.find("later:thing"))
    }

    @Test
    fun aLogoKeepsItsColourWhereItShows() {
        val ink = Color(0xFF123456)
        fun colour(id: String, ground: Color) = colourOf(checkNotNull(library.find(id)), ink, ground)
        assertEquals(Color(0xFFD97757), colour("brand:claude", Color.White))
        assertEquals("black on black", ink, colour("brand:openai", Color.Black))
        assertEquals("a line icon", ink, colour("lucide:laptop", Color.White))
    }
}
