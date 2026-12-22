package com.rangelreale.highraven.connection

import org.junit.Assert.assertEquals
import org.junit.Test

class AddressTest {
    @Test
    fun whatAPersonTypes() {
        val cases = mapOf(
            ("192.0.2.10" to "47611") to Address("192.0.2.10", 47611),
            (" 192.0.2.10 " to "") to Address("192.0.2.10", USUAL_PORT),
            ("192.0.2.10:5000" to "47611") to Address("192.0.2.10", 5000),
            ("home.example" to " 80 ") to Address("home.example", 80),
            ("2001:db8::1" to "47611") to Address("2001:db8::1", 47611),
            ("[2001:db8::1]" to "47611") to Address("2001:db8::1", 47611),
            ("[2001:db8::1]:5000" to "47611") to Address("2001:db8::1", 5000),
            ("" to "47611") to null,
            ("home" to "0") to null,
            ("home" to "65536") to null,
            ("home" to "+80") to null,
            ("home:" to "x") to null,
            ("https://home" to "47611") to null,
            ("home/path" to "47611") to null,
            ("user@home" to "47611") to null,
            ("two words" to "47611") to null,
            ("[2001:db8::1" to "47611") to null,
        )
        for ((typed, expected) in cases) assertEquals("$typed", expected, Address.typed(typed.first, typed.second))
    }

    @Test
    fun whichNeedThePermission() {
        fun isLocal(host: String) = Address(host, 1).isLocal
        val local = listOf(
            "192.168.1.5", "10.0.0.1", "172.16.0.1", "172.31.9.9", "169.254.1.1", "100.64.0.1", "100.127.0.1",
            "fd00::1", "fe80::1", "home", "home.local",
        )
        val others = listOf("192.0.2.10", "172.32.0.1", "100.128.0.1", "2001:db8::1", "127.0.0.1", "::1")
        assertEquals(local, (local + others).filter(::isLocal))
    }

    @Test
    fun itsTextHasBracketsWhereTheyBelong() {
        assertEquals("192.0.2.10:1", Address("192.0.2.10", 1).toString())
        assertEquals("[2001:db8::1]:1", Address("2001:db8::1", 1).toString())
    }
}
