package com.rangelreale.highraven.meaning

/** The Android app of an agent that shows notifications of its sessions. Null for one without. */
fun packageOfAgent(agent: String): String? = when (agent) {
    "claude" -> "com.anthropic.claude"
    else -> null
}

/**
 * Which of the notifications of its agent's app is this session's, by their [titles]: that is all
 * they say of it. Null when that is not certain, as another session can have the same title.
 */
fun Session.noticeAmong(titles: List<String>, others: Collection<Session>): Int? {
    val own = title.trim()
    // One without an address is in no app, so it has no notification there either.
    val isShared = others.any { it.id != id && it.agent == agent && it.open.web.isNotEmpty() && it.title.trim() == own }
    if (own.isEmpty() || isShared) return null
    return titles.indices.singleOrNull { titles[it].trim() == own }
}
