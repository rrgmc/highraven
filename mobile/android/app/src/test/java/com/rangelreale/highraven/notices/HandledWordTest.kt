package com.rangelreale.highraven.notices

import com.rangelreale.highraven.FakeCollector
import com.rangelreale.highraven.FakeCollector.Companion.refusal
import com.rangelreale.highraven.connection.NewlyPaired
import com.rangelreale.highraven.connection.Token
import com.rangelreale.highraven.store.CollectorList
import com.rangelreale.highraven.store.Ended
import com.rangelreale.highraven.store.MemoryKeys
import com.rangelreale.highraven.store.TokenSeal
import java.io.File
import kotlinx.coroutines.runBlocking
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import org.junit.rules.Timeout

class HandledWordTest {
    @get:Rule
    val folder = TemporaryFolder()

    @get:Rule
    val limit: Timeout = Timeout.seconds(120)

    private val home = FakeCollector()
    private val laptop = FakeCollector()
    private val list by lazy { CollectorList(File(folder.root, "collectors.json"), TokenSeal(MemoryKeys())) }
    private var mayReach = true
    private val word by lazy { HandledWord(list, { mayReach }) }

    @After
    fun close() {
        home.close()
        laptop.close()
    }

    private fun test(work: suspend () -> Unit) = runBlocking {
        for (one in listOf(home, laptop)) {
            list.add(NewlyPaired(one.fingerprint, one.name, listOf(one.address), Token(one.viewerToken)))
        }
        list.show(home.fingerprint)
        work()
    }

    @Test
    fun tellsTheCollectorThatTheNoticeIsOf() = test {
        word.cleared(laptop.fingerprint.text, 7)
        word.opened(laptop.fingerprint.text, "claude:1")
        assertEquals(listOf("""{"notices":[7]}""", """{"session":"claude:1"}"""), laptop.handled.toList())
        assertEquals(0, home.requests)
        // A link names no collector, so it is of the one that shows.
        word.opened(null, "claude:2")
        assertEquals(listOf("""{"session":"claude:2"}"""), home.handled.toList())
    }

    @Test
    fun saysNothingWhereThereIsNothingToSay() = test {
        word.cleared(home.fingerprint.text, 0) // shown by an older version
        word.cleared("ab".repeat(32), 7) // not paired any more
        word.cleared("", 7)
        word.opened(null, "")
        mayReach = false
        word.cleared(home.fingerprint.text, 7)
        mayReach = true
        list.end(home.fingerprint, Ended.Removed)
        word.cleared(home.fingerprint.text, 7)
        assertEquals(0, home.requests + laptop.requests)
    }

    @Test
    fun anOlderCollectorIsAskedOnce() = test {
        home.refuses = refusal(403, "forbidden")
        word.cleared(home.fingerprint.text, 7)
        assertEquals(listOf("POST /notices/handled"), home.asked.toList())
    }
}
