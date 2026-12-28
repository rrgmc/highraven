/// The projects that nobody works on any more: all of their sessions are hidden, and none had an event in the
/// last 14 days. One with a look of its own never is one, and neither is "", for the sessions without a
/// project. The filters leave them out (docs/design.md, "Old projects").
public func oldProjects(_ sessions: some Collection<Session>, looks: PillLooks, now: Instant) -> Set<String> {
    let isOldAfter = 14 * 24 * 3600  // seconds
    var old: Set<String> = []
    var inUse: Set<String> = [""]
    for session in sessions {
        let isLongAgo = session.lastEventAt.map { $0.seconds(to: now) >= isOldAfter } ?? true
        if session.isArchived && isLongAgo { old.insert(session.project) } else { inUse.insert(session.project) }
    }
    return old.subtracting(inUse).filter { looks.look(of: "project", $0).isPlain }
}
