package com.rangelreale.highraven.meaning

private const val START = "highraven:session/"
private const val LONGEST_LINK = 1000

/** The session of "highraven:session/claude:…", which ntfy's messages have. Empty when it is no such link. */
fun sessionOfLink(link: String): String {
    if (link.length > LONGEST_LINK || !link.startsWith(START, ignoreCase = true)) return ""
    val id = decoded(link.substring(START.length))?.trim(::isSpace).orEmpty()
    return id.takeIf { it.none(Char::isISOControl) }.orEmpty()
}

/**
 * The account to name where a session is opened: only when the agent has another one here too, as
 * its app shows the sessions of one at a time. Empty otherwise.
 */
fun Session.accountToOpenWith(others: Collection<Session>): String =
    account.takeIf { others.any { it.agent == agent && it.account.isNotEmpty() && it.account != account } }.orEmpty()
