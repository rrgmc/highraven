package com.rangelreale.highraven.meaning

import java.security.MessageDigest

/** An agent's own app for Android, whose notifications say which session each is of. */
enum class AgentApp(
    val agent: String,
    val packageName: String,
    /** The extra of a notification that has [Session.markIn]. */
    val sessionMark: String,
) {
    Claude("claude", "com.anthropic.claude", "com.anthropic.claude.notification.extra.SESSION_ID_HASH"),
}

fun Session.agentApp(): AgentApp? = AgentApp.entries.find { it.agent == agent }

private val ClaudePage = Regex("https://claude\\.ai/code/(session_[A-Za-z0-9]+)")

/** What the notifications of this session have as their mark. Null when it is not known. */
fun Session.markIn(app: AgentApp): String? = when (app) {
    // The ID of Remote Control, as in its address: SHA-256, in hexadecimal digits.
    AgentApp.Claude -> ClaudePage.matchEntire(open.web)?.let { page ->
        MessageDigest.getInstance("SHA-256").digest(page.groupValues[1].encodeToByteArray()).joinToString("") { "%02x".format(it) }
    }
}
