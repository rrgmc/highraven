package com.rangelreale.highraven.meaning

import java.time.Duration
import java.time.Instant

private val PROJECT_IS_OLD_AFTER: Duration = Duration.ofDays(14)

/**
 * The projects that nobody works on any more: all of their sessions are hidden, and none had an event
 * in the last 14 days. One with a look of its own never is one, and neither is "", for the sessions
 * without a project. The filters leave them out (docs/design.md, "Old projects").
 */
fun oldProjects(sessions: Collection<Session>, looks: PillLooks, now: Instant): Set<String> {
    val (old, inUse) = sessions.partition { session ->
        session.isArchived && session.lastEventAt?.let { Duration.between(it, now) >= PROJECT_IS_OLD_AFTER } != false
    }
    return old.map { it.project }.toSet() - inUse.map { it.project }.toSet() - "" -
        old.map { it.project }.filterNot { looks.of("project", it).isPlain }.toSet()
}
