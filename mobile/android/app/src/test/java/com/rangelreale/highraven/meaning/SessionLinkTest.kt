package com.rangelreale.highraven.meaning

import org.junit.Assert.assertEquals
import org.junit.Test

class SessionLinkTest {
    @Test
    fun readsTheSessionOfALink() {
        val links = mapOf(
            "highraven:session/claude:01ab" to "claude:01ab",
            "highraven:session/claude%3A01ab" to "claude:01ab",
            "HighRaven:Session/claude:01ab" to "claude:01ab",
            "highraven:session/b%C3%BCro" to "büro",
            "highraven:session/" to "",
            "highraven:session/a%0Ab" to "",
            "highraven:session/a%zz" to "",
            "highraven:session/a%ff" to "",
            "highraven:session/" + "a".repeat(1000) to "",
            "highraven:pair?v=1" to "",
            "https://example.com/session/a" to "",
        )
        for ((link, id) in links) assertEquals(link, id, sessionOfLink(link))
    }

    @Test
    fun namesTheAccountOnlyWhereThereAreSeveral() {
        fun session(agent: String, account: String) = Session("$agent:$account", agent = agent, account = account)
        val work = session("claude", "work")
        assertEquals("", work.accountToOpenWith(listOf(work, session("codex", "home"), session("claude", ""))))
        assertEquals("work", work.accountToOpenWith(listOf(work, session("claude", "home"))))
        assertEquals("", session("claude", "").accountToOpenWith(listOf(work)))
    }
}
