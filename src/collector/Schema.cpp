#include "collector/Schema.h"

#include "collector/StoreError.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>

#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// How long the jobs of a commit took, once all of them passed.
QString checkRuns()
{
    return u"CREATE TABLE check_runs ("
           "    repo    TEXT NOT NULL,"
           "    sha     TEXT NOT NULL,"
           "    at      TEXT NOT NULL,"
           "    payload TEXT NOT NULL,"
           "    PRIMARY KEY (repo, sha)"
           ")"_s;
}

// Times are texts of a fixed width in UTC (timeToText), so they compare as they are.
const QStringList &statements()
{
    static const QStringList all{
        u"CREATE TABLE categories ("
        "    id       INTEGER PRIMARY KEY AUTOINCREMENT,"
        "    name     TEXT NOT NULL,"
        "    colour   TEXT NOT NULL,"
        "    position INTEGER NOT NULL"
        ")"_s,
        u"CREATE TABLE project_categories ("
        "    project     TEXT PRIMARY KEY,"
        "    category_id INTEGER NOT NULL REFERENCES categories(id) ON DELETE CASCADE"
        ")"_s,
        // What a session is now is never stored: SessionTimeline works it out from `base`, which is
        // what the deleted events said, and from the events that are left.
        //
        // category_manual with no category_id is Uncategorized by hand, which wins over the
        // project's default.
        //
        // The marks made by hand have their time, so that the latest counts between a primary and a
        // secondary (docs/one-app.md, "Sessions' marks"). `archived` is also what the clocks and
        // new events do, so the archive by hand is a column of its own; the category by hand is
        // category_manual and category_id. An empty time is no mark. marks_changed is the number of
        // the last change of a session's marks, for GET /marks, and marks_unsent says which were
        // made here and are not yet taken by the primary: 1 the archive, 2 the category.
        u"CREATE TABLE sessions ("
        "    id              TEXT PRIMARY KEY,"
        "    archived        INTEGER NOT NULL DEFAULT 0,"
        "    unarchived_at   TEXT NOT NULL DEFAULT '',"
        "    category_manual INTEGER NOT NULL DEFAULT 0,"
        "    category_id     INTEGER REFERENCES categories(id) ON DELETE SET NULL,"
        "    base            TEXT NOT NULL DEFAULT '',"
        "    archived_mark   INTEGER NOT NULL DEFAULT 0,"
        "    archived_at     TEXT NOT NULL DEFAULT '',"
        "    category_at     TEXT NOT NULL DEFAULT '',"
        "    marks_changed   INTEGER NOT NULL DEFAULT 0,"
        "    marks_unsent    INTEGER NOT NULL DEFAULT 0,"
        // Whether it had an event from another computer's token, which a secondary never sends or
        // takes the marks of (docs/one-app.md, "A secondary for other computers"): a name says
        // less, as two computers can have the same one.
        "    other_computer  INTEGER NOT NULL DEFAULT 0,"
        // The machine that it belongs to, by its ID in `machines`: only its events are taken while
        // it is paired (docs/protocol.md, "Whose a session is"). With 0, for none, the first
        // machine that sends for it gets it.
        "    owner           INTEGER NOT NULL DEFAULT 0,"
        // What it needed me for when I set it aside (docs/collector.md, "Set aside"): the ID of the
        // event that asked. It counts for as long as the session waits for that.
        "    aside_wait      TEXT NOT NULL DEFAULT '',"
        // How far the session had come when I last looked at it (docs/collector.md, "Seen and
        // unseen"), by the clock of its computer. Empty for never. NULL for a session from before
        // version 21: the board then counts all that it has as seen, and notes how far that is.
        "    seen_until      TEXT DEFAULT '',"
        // That is a mark too: when I looked, the number of its last change for GET /marks, and
        // whether the primary has not taken it yet.
        "    seen_at         TEXT NOT NULL DEFAULT '',"
        "    seen_changed    INTEGER NOT NULL DEFAULT 0,"
        "    seen_unsent     INTEGER NOT NULL DEFAULT 0,"
        // The title that I gave it (docs/collector.md, "My own titles"); empty for the agent's. A
        // mark as well, also when I took it back: then title_at says when.
        "    title           TEXT NOT NULL DEFAULT '',"
        "    title_at        TEXT NOT NULL DEFAULT '',"
        "    title_changed   INTEGER NOT NULL DEFAULT 0,"
        "    title_unsent    INTEGER NOT NULL DEFAULT 0"
        ")"_s,
        u"CREATE TABLE events ("
        "    number     INTEGER PRIMARY KEY,"
        "    id         TEXT NOT NULL UNIQUE,"
        "    session_id TEXT NOT NULL REFERENCES sessions(id),"
        "    type       TEXT NOT NULL,"
        "    time       TEXT NOT NULL,"
        "    payload    TEXT NOT NULL"
        ")"_s,
        u"CREATE INDEX events_session_time ON events(session_id, time)"_s,
        u"CREATE INDEX events_time ON events(time)"_s,
        // AUTOINCREMENT: an ID is never used again, also when its notice was deleted, since a
        // client goes on from the last one it saw.
        u"CREATE TABLE notices ("
        "    id      INTEGER PRIMARY KEY AUTOINCREMENT,"
        "    time    TEXT NOT NULL,"
        "    payload TEXT NOT NULL,"
        // Whether it goes to the viewers and to ntfy (docs/collector.md, "Phones only when away"):
        // '' when it does, "waiting" while that is not decided, and "held" when it does not, for
        // good.
        "    phones  TEXT NOT NULL DEFAULT '',"
        // Whether the user has dealt with it on one device, so that the others take it away
        // (docs/collector.md, "Handled on one device"), and the session that it is about.
        "    handled INTEGER NOT NULL DEFAULT 0,"
        "    session TEXT NOT NULL DEFAULT ''"
        ")"_s,
        u"CREATE INDEX notices_time ON notices(time)"_s,
        u"CREATE TABLE settings (name TEXT PRIMARY KEY, value TEXT NOT NULL)"_s,

        // What GitHub and GitLab said. `repo` is "host/path" in lower case, and a payload is what
        // the API gives. Which session shows what is worked out, never stored.
        u"CREATE TABLE pulls ("
        "    repo      TEXT NOT NULL,"
        "    number    INTEGER NOT NULL,"
        "    settled   INTEGER NOT NULL," // not polled any more
        "    polled_at TEXT NOT NULL,"
        "    payload   TEXT NOT NULL,"
        "    PRIMARY KEY (repo, number)"
        ")"_s,
        u"CREATE TABLE commit_checks ("
        "    repo      TEXT NOT NULL,"
        "    sha       TEXT NOT NULL,"
        "    polled_at TEXT NOT NULL,"
        "    payload   TEXT NOT NULL,"
        "    PRIMARY KEY (repo, sha)"
        ")"_s,
        // What was found for a branch when its head commit was `head_sha`; number 0 for none.
        u"CREATE TABLE branch_pulls ("
        "    repo      TEXT NOT NULL,"
        "    branch    TEXT NOT NULL,"
        "    head_sha  TEXT NOT NULL,"
        "    number    INTEGER NOT NULL,"
        "    looked_at TEXT NOT NULL,"
        "    PRIMARY KEY (repo, branch)"
        ")"_s,
        // How long a check took when it last passed.
        u"CREATE TABLE check_durations ("
        "    repo    TEXT NOT NULL,"
        "    name    TEXT NOT NULL,"
        "    seconds INTEGER NOT NULL,"
        "    at      TEXT NOT NULL,"
        "    PRIMARY KEY (repo, name)"
        ")"_s,
        checkRuns(),
        u"CREATE TABLE forge_repos ("
        "    repo           TEXT PRIMARY KEY,"
        "    default_branch TEXT NOT NULL,"
        "    default_at     TEXT NOT NULL,"
        "    no_access      INTEGER NOT NULL,"
        "    polled_at      TEXT NOT NULL"
        ")"_s,
        // What a session was told, so that it is told once.
        u"CREATE TABLE forge_notices ("
        "    session_id TEXT NOT NULL,"
        "    kind       TEXT NOT NULL,"
        "    subject    TEXT NOT NULL,"
        "    at         TEXT NOT NULL,"
        "    PRIMARY KEY (session_id, kind, subject)"
        ")"_s,
        // The commit of a tag that a session pushed (docs/collector.md, "Tags"), as a forge last
        // said it: `sha` empty and `status` "not_pushed" or "no_access" while it has none. Its
        // checks are in commit_checks.
        u"CREATE TABLE tag_commits ("
        "    repo      TEXT NOT NULL,"
        "    name      TEXT NOT NULL,"
        "    sha       TEXT NOT NULL,"
        "    status    TEXT NOT NULL,"
        "    looked_at TEXT NOT NULL,"
        "    PRIMARY KEY (repo, name)"
        ")"_s,

        // The waits that were notified: of each session and kind the latest, by when it began.
        u"CREATE TABLE told_waits ("
        "    session_id TEXT NOT NULL REFERENCES sessions(id),"
        "    kind       TEXT NOT NULL,"
        "    since      TEXT NOT NULL,"
        "    PRIMARY KEY (session_id, kind)"
        ")"_s,
        // What I said of a session by hand (docs/collector.md, "Attention"): its level, and each
        // switch, in a row of its own, so that a new one needs no column. Those are marks too
        // (docs/protocol.md, "Marks"): how far the session had come when I set the level, the
        // number of the row's last change, and whether the primary has not taken it yet.
        u"CREATE TABLE session_attention ("
        "    session_id  TEXT NOT NULL REFERENCES sessions(id),"
        "    name        TEXT NOT NULL," // 'level', or the ID of a switch
        "    value       TEXT NOT NULL," // the ID of the level, or '1' or '0' of a switch
        "    note        TEXT NOT NULL,"
        "    since       TEXT NOT NULL," // what ends it comes after this
        "    set_at      TEXT NOT NULL," // the last change by hand, also of the note alone
        "    wait        TEXT NOT NULL," // what the session waited for when it was set
        "    known_until TEXT NOT NULL DEFAULT '',"
        "    changed     INTEGER NOT NULL DEFAULT 1,"
        "    unsent      INTEGER NOT NULL DEFAULT 1,"
        "    PRIMARY KEY (session_id, name)"
        ")"_s,
        // The names that I gave the accounts. Which accounts there are, the sessions say.
        u"CREATE TABLE account_names (id TEXT PRIMARY KEY, name TEXT NOT NULL)"_s,
        // How much of each account's plan is used: the newest reading of each account from each
        // machine, as POST /usage had it, with the machine's name.
        u"CREATE TABLE usage_readings ("
        "    agent      TEXT NOT NULL,"
        "    account_id TEXT NOT NULL,"
        "    machine    INTEGER NOT NULL," // its ID in `machines`, or 0 for the owner
        "    taken_at   TEXT NOT NULL,"
        "    payload    TEXT NOT NULL,"
        "    PRIMARY KEY (agent, account_id, machine)"
        ")"_s,

        // The paired machines, and the removed ones, which are told so. Of the tokens only the
        // hashes are kept (secure/Tokens.h). `kind` is "machine" or "viewer", for the phones and
        // tablets (docs/protocol.md, "A viewer's token"): a viewer has the hash of its one token in
        // viewer_token and none in the other two.
        u"CREATE TABLE machines ("
        "    id                      INTEGER PRIMARY KEY AUTOINCREMENT,"
        "    kind                    TEXT NOT NULL,"
        "    name                    TEXT NOT NULL,"
        "    reporter_token          TEXT UNIQUE,"
        "    ui_token                TEXT UNIQUE,"
        "    viewer_token            TEXT UNIQUE,"
        "    local                   INTEGER NOT NULL,"
        "    paired_at               TEXT NOT NULL,"
        "    last_heard              TEXT NOT NULL DEFAULT '',"
        "    removed_at              TEXT NOT NULL DEFAULT '',"
        // Whether its collector is a secondary of this one ("asked", "allowed", or empty), and the
        // hashes of its token: the one that works, and the last one that was taken back, which is
        // told so.
        "    secondary               TEXT NOT NULL DEFAULT '',"
        "    collector_token         TEXT NOT NULL DEFAULT '',"
        "    revoked_collector_token TEXT NOT NULL DEFAULT '',"
        // The name and fingerprint that a secondary's collector named; empty until it does.
        "    collector_name          TEXT NOT NULL DEFAULT '',"
        "    collector_fingerprint   TEXT NOT NULL DEFAULT '',"
        "    CHECK (CASE kind"
        "        WHEN 'machine' THEN reporter_token IS NOT NULL AND ui_token IS NOT NULL"
        "            AND viewer_token IS NULL"
        "        WHEN 'viewer' THEN reporter_token IS NULL AND ui_token IS NULL"
        "            AND viewer_token IS NOT NULL AND local = 0"
        "        ELSE 0 END)"
        ")"_s,
        // On a secondary, the primary's machines as it gave them last, with the hashes of their
        // tokens (docs/protocol.md, "Moving to a new primary"): `secondary` is whether one may be a
        // secondary, and `collector_name` and `collector_fingerprint` its collector, once named.
        // Their revision and the primary are in `settings`, as is the primary's own revision of
        // both lists.
        u"CREATE TABLE primary_machines ("
        "    position              INTEGER PRIMARY KEY,"
        "    name                  TEXT NOT NULL,"
        "    reporter_token        TEXT NOT NULL,"
        "    ui_token              TEXT NOT NULL,"
        "    local                 INTEGER NOT NULL,"
        "    secondary             INTEGER NOT NULL,"
        "    collector_name        TEXT NOT NULL,"
        "    collector_fingerprint TEXT NOT NULL,"
        // When one has moved here, once this collector took the old primary's place
        // (docs/protocol.md, "A computer moving"): empty while it has not. One that has not moved
        // waits, and its owner can remove it.
        "    moved_at              TEXT NOT NULL DEFAULT ''"
        ")"_s,
    };
    return all;
}

// What brings a database of the version before to `version`.
QStringList stepsTo(int version)
{
    switch (version) {
    case 21:
        return {u"ALTER TABLE sessions ADD COLUMN seen_until TEXT DEFAULT ''"_s,
                u"ALTER TABLE sessions ADD COLUMN seen_at TEXT NOT NULL DEFAULT ''"_s,
                u"ALTER TABLE sessions ADD COLUMN seen_changed INTEGER NOT NULL DEFAULT 0"_s,
                u"ALTER TABLE sessions ADD COLUMN seen_unsent INTEGER NOT NULL DEFAULT 0"_s,
                u"UPDATE sessions SET seen_until = NULL"_s};
    case 22:
        return {checkRuns()};
    case 23:
        return {u"ALTER TABLE sessions ADD COLUMN title TEXT NOT NULL DEFAULT ''"_s,
                u"ALTER TABLE sessions ADD COLUMN title_at TEXT NOT NULL DEFAULT ''"_s,
                u"ALTER TABLE sessions ADD COLUMN title_changed INTEGER NOT NULL DEFAULT 0"_s,
                u"ALTER TABLE sessions ADD COLUMN title_unsent INTEGER NOT NULL DEFAULT 0"_s};
    default:
        return {};
    }
}

} // namespace

void setUpSchema(QSqlDatabase &database)
{
    const auto run = [&database](const QString &statement) {
        QSqlQuery query(database);
        if (!query.exec(statement))
            throw StoreError(query.lastError().text());
        return query.next() ? query.value(0).toInt() : 0;
    };
    const int version = run(u"PRAGMA user_version"_s);
    if (version == kSchemaVersion)
        return;
    if (version != 0 && (version < kOldestSchemaVersion || version > kSchemaVersion)) {
        throw StoreError(u"the database has version %1, and this collector knows only %2: another "
                         "version of High Raven made it"_s.arg(version)
                             .arg(kSchemaVersion));
    }
    if (!database.transaction())
        throw StoreError(database.lastError().text());
    try {
        QStringList steps = version == 0 ? statements() : QStringList();
        for (int next = version + 1; version != 0 && next <= kSchemaVersion; ++next)
            steps += stepsTo(next);
        for (const QString &statement : std::as_const(steps))
            run(statement);
        run(u"PRAGMA user_version = %1"_s.arg(kSchemaVersion));
    } catch (const StoreError &) {
        database.rollback();
        throw;
    }
    if (!database.commit())
        throw StoreError(database.lastError().text());
}

} // namespace highraven
