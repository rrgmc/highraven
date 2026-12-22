package com.rangelreale.highraven.meaning

import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.buildJsonObject

private const val MAX_LINK = 500
private const val MAX_REPO_NAME = 300
private const val MAX_TAG_NAME = 100

/** Where a link comes from, which says what forms it may have. */
enum class LinkKind {
    Web,
    App,
    Local,
    PullRequest,
    Tag,

    /**
     * The page of a check, as the forge gives it: any host can be behind it, so it has to be as
     * strict as [Web]. Only the phone apps open one.
     */
    Check,
}

/**
 * Whether a link may be opened. They come from other computers, and an app's link can do more than
 * show a session, so only the forms that are known here are.
 */
fun mayOpen(kind: LinkKind, link: String): Boolean = when (kind) {
    LinkKind.Web, LinkKind.Check -> link.length <= MAX_LINK && webScheme(link) == "https"
    LinkKind.App, LinkKind.Local -> AppLink.matches(link)
    LinkKind.PullRequest -> isPullRequest(link)
    LinkKind.Tag -> webScheme(link) != null && '?' !in link && '#' !in link
}

/** Where a session can be opened in its agent's own app or page. Each is empty when there is none. */
data class OpenLinks(
    /** A page, on any computer or phone. */
    val web: String = "",
    /** The agent's app, on any device that has it. */
    val app: String = "",
    /** The agent's app on the session's own computer, so never on a phone. */
    val local: String = "",
) {
    val isEmpty: Boolean get() = this == OpenLinks()

    fun toJson(): JsonObject = buildJsonObject {
        say("web", web)
        say("app", app)
        say("local", local)
    }

    companion object {
        /** Keeps only what may be opened. */
        fun fromJson(json: JsonObject): OpenLinks {
            fun link(kind: LinkKind, key: String) = json.text(key).takeIf { mayOpen(kind, it) }.orEmpty()
            return OpenLinks(link(LinkKind.Web, "web"), link(LinkKind.App, "app"), link(LinkKind.Local, "local"))
        }
    }
}

// A new agent's app adds its form here.
private val AppLink = Regex("claude://claude\\.ai/(?:code/session_|epitaxy/local_)[A-Za-z0-9-]{1,100}")

// PART is a part of the path: never "." or ".." or "-" alone.
private val PullRequest = Regex(
    "https?://([A-Za-z0-9.-]+(?::[0-9]{1,5})?)/(?:(PART/PART)/pull|(PART(?:/PART)+)/-/merge_requests)/[1-9][0-9]{0,8}"
        .replace("PART", "(?!(?:\\.\\.?|-)/)[A-Za-z0-9._-]+"),
)

private fun isPullRequest(link: String): Boolean {
    if (link.length > MAX_LINK) return false
    val (host, path, longPath) = PullRequest.matchEntire(link)?.destructured ?: return false
    return host.length + 1 + path.length + longPath.length <= MAX_REPO_NAME
}

// Read by hand, as java.net.URI is not the same on Android as in the tests. A user before the host
// has no place in it, and neither has a host that is not written in ASCII.
private val WebAddress = Regex(
    "([A-Za-z]+)://(?:[A-Za-z0-9._-]+|\\[[0-9A-Fa-f:.]+])(?::([0-9]{0,5}))?(?:[/?#].*)?",
    RegexOption.DOT_MATCHES_ALL,
)

/** "https" or "http", or null for anything but the address of a web page. */
private fun webScheme(link: String): String? {
    if (!link.indices.all { isInAddress(link, it) }) return null
    val (scheme, port) = WebAddress.matchEntire(link)?.destructured ?: return null
    if (port.isNotEmpty() && port.toInt() > 65535) return null
    return scheme.lowercase().takeIf { it == "https" || it == "http" }
}

/** Whether what stands [at] a place can be in an address, as QUrl's strict mode has it. */
private fun isInAddress(link: String, at: Int): Boolean = when (val c = link[at]) {
    '"', '<', '>', '\\', '^', '`', '{', '|', '}', '\u007f' -> false
    '%' -> at + 2 < link.length && isHexDigit(link[at + 1]) && isHexDigit(link[at + 2])
    else -> c > ' '
}

private fun isHexDigit(c: Char) = c in '0'..'9' || c in 'a'..'f' || c in 'A'..'F'

private val TagName = Regex("[A-Za-z0-9._+/-]+")
private val RepoName = Regex("[A-Za-z0-9.-]+(?::[0-9]+)?(?:/[A-Za-z0-9_.-]+){2,}")

/** A tag's name that an address can hold as it is. Git allows more, which no release has. */
internal fun isTagName(name: String): Boolean =
    name.length <= MAX_TAG_NAME && TagName.matches(name) && name.first() !in "-./" && name.last() !in "/." &&
        !name.endsWith(".lock") && listOf("..", "//", "/.").none { it in name }

/** "host/path" as a repository is named here, with at least two parts in its path. */
internal fun isRepoName(repo: String): Boolean =
    repo.length <= MAX_REPO_NAME && RepoName.matches(repo) && repo.split('/').drop(1).none { it == "." || it == ".." }
