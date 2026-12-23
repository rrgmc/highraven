package com.rangelreale.highraven.store

import com.rangelreale.highraven.meaning.SymbolLook
import com.rangelreale.highraven.meaning.jsonObjectOf
import java.io.File
import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class AppSettingsTest {
    @get:Rule
    val folder = TemporaryFolder()

    private val file by lazy { File(folder.root, "settings.json") }

    private fun loaded(file: File = this.file) = AppSettings(file).also { runBlocking { it.load() } }

    @Test
    fun aChangeIsThereAtTheNextStart() = runBlocking {
        val settings = loaded()
        assertEquals(SymbolLook(), settings.symbols.value)
        assertTrue(settings.changeSymbols { it.copy(status = true) })
        assertTrue(settings.changeSymbols { it.copy(state = true) })
        assertEquals(SymbolLook(state = true, status = true), loaded().symbols.value)
        assertTrue(settings.changeSymbols { it.copy(status = false) })
        assertEquals(SymbolLook(state = true), loaded().symbols.value)
    }

    @Test
    fun whatIsNotKnownIsKept() = runBlocking {
        file.writeText("""{"version": 2, "later": {"a": 1}, "state_as_circle": true}""")
        loaded().changeSymbols { it.copy(state = false) }
        assertEquals(
            jsonObjectOf("""{"version": 2, "later": {"a": 1}, "state_as_circle": false, "status_as_square": false}"""),
            jsonObjectOf(file.readText()),
        )
    }

    @Test
    fun aDamagedFileIsAsNone() {
        file.writeText("{")
        assertEquals(SymbolLook(), loaded().symbols.value)
    }

    @Test
    fun aChangeThatCannotBeWrittenLastsUntilTheEnd() = runBlocking {
        val settings = loaded(File(folder.newFile("not a folder"), "settings.json"))
        assertFalse(settings.changeSymbols { it.copy(state = true) })
        assertEquals(SymbolLook(state = true), settings.symbols.value)
    }
}
