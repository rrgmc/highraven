package com.rangelreale.highraven

import com.rangelreale.highraven.meaning.LinkCasesTest
import com.rangelreale.highraven.meaning.PairingCasesTest
import com.rangelreale.highraven.meaning.SessionCasesTest
import com.rangelreale.highraven.meaning.StatusCasesTest
import com.rangelreale.highraven.meaning.TaskCasesTest
import com.rangelreale.highraven.meaning.TextCasesTest
import com.rangelreale.highraven.meaning.ViewCasesTest
import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class SharedCasesTest {
    @Test
    fun theFolderIsTheRepositorys() {
        assertTrue("${SharedCases.folder}", SharedCases.folder.resolveSibling("CMakeLists.txt").isFile)
    }

    /** Which test runs a file, each with every case that it has: none is left out on a phone. */
    @Test
    fun everyFileHasItsTest() {
        val tests = mapOf(
            "link.json" to LinkCasesTest.cases(),
            "pairing.json" to PairingCasesTest.cases(),
            "session.json" to SessionCasesTest.cases(),
            "status.json" to StatusCasesTest.cases(),
            "tasks.json" to TaskCasesTest.cases(),
            "text.json" to TextCasesTest.cases(),
            "view.json" to ViewCasesTest.cases(),
        )
        val files = SharedCases.folder.walkTopDown().filter { it.extension == "json" }.map(File::getName).toSet()
        // The app reads no pairing link yet (docs/mobile.md, V2, item 3).
        val later = setOf("pairing_link.json")
        assertEquals(tests.keys + later, files)
    }

    /** The meaning needs nothing of Android, so its tests need no device. */
    @Test
    fun theMeaningIsPlainKotlin() {
        val sources = File("src/main/java/com/rangelreale/highraven/meaning").walkTopDown().filter { it.isFile }.toList()
        assertTrue(sources.isNotEmpty())
        for (source in sources) {
            val wrong = source.readLines().filter { Regex("\\b(android|androidx)\\.").containsMatchIn(it) }
            assertEquals("$source", emptyList<String>(), wrong)
        }
    }
}
