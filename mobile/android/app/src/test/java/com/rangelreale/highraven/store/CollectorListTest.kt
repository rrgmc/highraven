package com.rangelreale.highraven.store

import com.rangelreale.highraven.connection.Address
import com.rangelreale.highraven.connection.NewlyPaired
import com.rangelreale.highraven.connection.Token
import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.NamedCollector
import java.io.File
import java.io.IOException
import javax.crypto.KeyGenerator
import javax.crypto.SecretKey
import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

/** In memory, as the Keystore is only there on a device. */
class MemoryKeys : SealKeys {
    var key: SecretKey? = null

    override fun existing() = key
    override fun make(): SecretKey = KeyGenerator.getInstance("AES").apply { init(256) }.generateKey().also { key = it }
}

fun fingerprint(digit: String) = checkNotNull(Fingerprint.fromText(digit.repeat(64)))

fun newlyPaired(digit: String, name: String) =
    NewlyPaired(fingerprint(digit), name, listOf(Address("192.0.2.$digit", 47611)), Token("hrv_" + digit.repeat(43)))

class CollectorListTest {
    @get:Rule
    val folder = TemporaryFolder()

    private val keys = MemoryKeys()
    private val file get() = File(folder.root, "deep/collectors.json")

    private fun open() = CollectorList(file, TokenSeal(keys)).also { runBlocking { it.load() } }

    @Test
    fun keepsWhatItWasGiven() = runBlocking {
        val list = open()
        assertTrue(list.state.value.isLoaded)
        assertNull(list.state.value.shown)
        list.add(newlyPaired("1", "Home"))
        list.add(newlyPaired("2", "Laptop"))
        assertEquals("Home", list.state.value.shown?.name) // the first one, until another is chosen
        list.show(fingerprint("2"))
        list.end(fingerprint("1"), Ended.Moved(NamedCollector("Desk", fingerprint("3"))))
        assertEquals(list.state.value, open().state.value)
        assertEquals("Laptop", open().state.value.shown?.name)
        assertEquals(Token("hrv_" + "2".repeat(43)), open().state.value.shown?.token)
        assertEquals(listOf("collectors.json"), file.parentFile?.list()?.toList())
    }

    @Test
    fun noTokenIsInTheFile() = runBlocking {
        open().add(newlyPaired("1", "Home"))
        assertFalse("hrv_" in file.readText())
        assertFalse("1".repeat(43) in file.readText().replace(fingerprint("1").text, ""))
    }

    @Test
    fun withoutTheKeyItHasToPairAgain() = runBlocking {
        open().add(newlyPaired("1", "Home"))
        val key = keys.key
        keys.key = null
        val list = open()
        assertNull(list.state.value.shown?.token)
        assertTrue(list.state.value.shown?.needsPairing == true)
        // A key that comes back, after the system was busy, is as good as before.
        list.addAddresses(fingerprint("1"), listOf(Address("198.51.100.1", 1)))
        keys.key = key
        assertFalse(open().state.value.shown?.needsPairing == true)
        // Pairing again makes a new key.
        keys.key = null
        open().add(newlyPaired("1", "Home"))
        assertFalse(open().state.value.shown?.needsPairing == true)
    }

    @Test
    fun aTokenOpensOnlyForItsCollector() = runBlocking {
        open().add(newlyPaired("1", "Home"))
        file.writeText(file.readText().replace(fingerprint("1").text, fingerprint("4").text))
        assertNull(open().state.value.shown?.token)
    }

    @Test
    fun aFileThatMakesNoSenseIsNone() = runBlocking {
        file.parentFile?.mkdirs()
        for (text in listOf("", "hello", "[]", """{"collectors": [{"fingerprint": "x"}, 5]}""")) {
            file.writeText(text)
            assertEquals(Collectors(isLoaded = true), open().state.value)
        }
    }

    @Test
    fun aNewPrimaryTakesThePlaceOfTheOneThatNamedIt() = runBlocking {
        val list = open()
        list.add(newlyPaired("1", "Home"))
        list.add(newlyPaired("2", "Desk"))
        list.end(fingerprint("1"), Ended.Moved(NamedCollector("Laptop", fingerprint("3"))))
        list.add(newlyPaired("3", "Laptop"))
        assertEquals(listOf("Desk", "Laptop"), list.state.value.all.map { it.name })
        assertEquals("Laptop", list.state.value.shown?.name)
    }

    @Test
    fun pairingAgainKeepsThePlace() = runBlocking {
        val list = open()
        list.add(newlyPaired("1", "Home"))
        list.add(newlyPaired("2", "Desk"))
        list.end(fingerprint("1"), Ended.Removed)
        list.add(newlyPaired("1", "Home again"))
        assertEquals(listOf("Home again", "Desk"), list.state.value.all.map { it.name })
        assertNull(list.state.value.shown?.ended)
    }

    @Test
    fun whereItAnsweredComesFirst() = runBlocking {
        val list = open()
        list.add(newlyPaired("1", "Home"))
        val old = list.state.value.shown?.addresses.orEmpty()
        val new = List(9) { Address("198.51.100.$it", 1) }
        list.addAddresses(fingerprint("1"), listOf(new[0]) + old)
        assertEquals(listOf(new[0]) + old, list.state.value.shown?.addresses)
        list.addAddresses(fingerprint("1"), new)
        // The link alone names the others, so they push out none of those that are known.
        assertEquals(listOf(new[0]) + old + new.subList(1, 7), list.state.value.shown?.addresses)
        list.addAddresses(fingerprint("1"), List(8) { Address("203.0.113.$it", 1) })
        assertEquals(listOf(Address("203.0.113.0", 1), new[0]) + old + new.subList(1, 6), list.state.value.shown?.addresses)
    }

    @Test
    fun removingShowsAnother() = runBlocking {
        val list = open()
        list.add(newlyPaired("1", "Home"))
        list.add(newlyPaired("2", "Desk"))
        list.remove(fingerprint("1"))
        assertEquals("Desk", list.state.value.shown?.name)
        list.remove(fingerprint("2"))
        assertEquals(Collectors(isLoaded = true), open().state.value)
    }

    @Test
    fun aFailedWriteChangesNothingVital() {
        val list = open()
        runBlocking { list.add(newlyPaired("1", "Home")) }
        val before = list.state.value
        file.delete()
        file.mkdirs()
        File(file, "in the way").writeText("")
        assertThrows(IOException::class.java) { runBlocking { list.add(newlyPaired("2", "Desk")) } }
        assertThrows(IOException::class.java) { runBlocking { list.remove(fingerprint("1")) } }
        assertEquals(before, list.state.value)
        // What the collector says still counts, for as long as the app runs.
        runBlocking { list.end(fingerprint("1"), Ended.Removed) }
        assertEquals(Ended.Removed, list.state.value.shown?.ended)
    }
}
