package com.rangelreale.highraven.system

import org.junit.Assert.assertEquals
import org.junit.Test

class LocalNetworkStateTest {
    @Test
    fun belowAndroid17ThereIsNothingToAsk() {
        for (version in 34..36) {
            assertEquals(LocalNetworkState.Allowed, localNetworkState(version, isGranted = false, wasRefused = true, mayExplain = false))
        }
    }

    @Test
    fun fromAndroid17OnItIsAskedUntilItIsRefusedForGood() {
        fun state(isGranted: Boolean, wasRefused: Boolean, mayExplain: Boolean) =
            localNetworkState(37, isGranted, wasRefused, mayExplain)
        assertEquals(LocalNetworkState.CanAsk, state(isGranted = false, wasRefused = false, mayExplain = false))
        assertEquals(LocalNetworkState.CanAsk, state(isGranted = false, wasRefused = true, mayExplain = true))
        assertEquals(LocalNetworkState.Refused, state(isGranted = false, wasRefused = true, mayExplain = false))
        assertEquals(LocalNetworkState.Allowed, state(isGranted = true, wasRefused = true, mayExplain = false))
    }
}
