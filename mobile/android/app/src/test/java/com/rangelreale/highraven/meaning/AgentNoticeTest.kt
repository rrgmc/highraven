package com.rangelreale.highraven.meaning

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class AgentNoticeTest {
    private fun session(agent: String, page: String) =
        Session.fromJson(checkNotNull(jsonObjectOf("""{"id": "$agent:1", "agent": "$agent", "open": {"web": "$page"}}""")))

    @Test
    fun theMarkOfAClaudeSessionIsTheHashOfItsRemoteId() {
        val session = session("claude", "https://claude.ai/code/session_01AB")
        assertEquals(AgentApp.Claude, session.agentApp())
        // printf session_01AB | shasum -a 256
        assertEquals("d39deaaa8b592c456a08f058375188c1f4ef1c4ad7ab25a17945699a07a89fcc", session.markIn(AgentApp.Claude))
    }

    @Test
    fun withoutItsPageItHasNone() {
        assertNull(session("claude", "").markIn(AgentApp.Claude))
        assertNull(session("claude", "https://claude.ai/code/session_01AB?x=1").markIn(AgentApp.Claude))
        assertNull(session("claude", "https://example.com/code/session_01AB").markIn(AgentApp.Claude))
    }

    @Test
    fun anotherAgentHasNoSuchApp() {
        assertNull(session("codex", "").agentApp())
    }
}
