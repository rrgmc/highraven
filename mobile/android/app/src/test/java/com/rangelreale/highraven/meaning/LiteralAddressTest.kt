package com.rangelreale.highraven.meaning

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class LiteralAddressTest {
    /** Android would ask the network for these, as names, and end the app that asks on its main thread. */
    @Test
    fun whatIsNoAddressIsNeverLookedUp() {
        val none = listOf(
            "", ":", ":::", "1:2", "192.0.2.10:47611", "example.org", "beef", "1::2::3", "1:2:3:4:5:6:7", "1:2:3:4:5:6:7:8:9",
            "1:2:3:4:5:6:7::8", "12345::", "::1:", ":1::", "::256.0.0.1", "::192.0.2", "192.0.2.1::", "::192.0.2.1:1", "::1%en0", "[::1]",
            "256.0.0.1", "192.0.2", "192.0.2.010",
        )
        for (text in none) assertNull(text, literalAddress(text))
    }

    @Test
    fun readsWhatIsOne() {
        val all = mapOf(
            "192.0.2.10" to "192.0.2.10",
            "::" to "0:0:0:0:0:0:0:0",
            "::1" to "0:0:0:0:0:0:0:1",
            "2001:DB8::10" to "2001:db8:0:0:0:0:0:10",
            "2001:db8::" to "2001:db8:0:0:0:0:0:0",
            "1:2:3:4:5:6:7:8" to "1:2:3:4:5:6:7:8",
            "1:2:3:4:5:6:7::" to "1:2:3:4:5:6:7:0",
            "64:ff9b::192.0.2.1" to "64:ff9b:0:0:0:0:c000:201",
            "1:2:3:4:5:6:192.0.2.1" to "1:2:3:4:5:6:c000:201",
        )
        for ((text, address) in all) assertEquals(text, address, literalAddress(text)?.hostAddress)
        assertNull("IPv4 in IPv6 is not connected to", literalAddress("::ffff:192.0.2.1"))
    }
}
