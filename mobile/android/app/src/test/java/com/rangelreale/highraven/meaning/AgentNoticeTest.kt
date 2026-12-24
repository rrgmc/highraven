package com.rangelreale.highraven.meaning

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class AgentNoticeTest {
    private fun session(id: String, title: String, agent: String = "claude", page: String = "https://claude.ai/code/session_$id") =
        Session.fromJson(checkNotNull(jsonObjectOf("""{"id": "$id", "agent": "$agent", "title": "$title", "open": {"web": "$page"}}""")))

    private val shop = session("1", "Shop")

    @Test
    fun theOneWithItsTitleIsItsNotification() {
        assertEquals(1, shop.noticeAmong(listOf("Garden", " Shop"), listOf(shop, session("2", "Garden"))))
        assertNull(shop.noticeAmong(listOf("Garden", "Shop window"), listOf(shop)))
        assertNull(shop.noticeAmong(emptyList(), listOf(shop)))
    }

    @Test
    fun aTitleOfTwoIsNotGuessedAt() {
        assertNull(shop.noticeAmong(listOf("Shop"), listOf(shop, session("2", "Shop"))))
        assertNull(shop.noticeAmong(listOf("Shop", "Shop"), listOf(shop)))
    }

    @Test
    fun oneThatIsNotInTheAppDoesNotCount() {
        assertEquals(0, shop.noticeAmong(listOf("Shop"), listOf(shop, session("2", "Shop", page = ""), session("3", "Shop", agent = "codex"))))
    }

    @Test
    fun withoutATitleNothingIsFound() {
        assertNull(session("1", "").noticeAmong(listOf(""), emptyList()))
    }
}
