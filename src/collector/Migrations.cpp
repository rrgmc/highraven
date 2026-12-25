#include "collector/Migrations.h"

#include "collector/StoreError.h"

#include <QSqlError>
#include <QSqlQuery>

namespace highraven
{

using namespace Qt::StringLiterals;

const QList<QStringList> &migrations()
{
    // Times are texts of a fixed width in UTC (timeToText), so they compare as they are.
    static const QList<QStringList> steps{
        // 1 (M2). What a session is now is never stored: SessionTimeline works it out from `base`,
        // which is what the deleted events said, and from the events that are left.
        {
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
            // category_manual with no category_id is Uncategorized by hand, which wins over the
            // project's default.
            u"CREATE TABLE sessions ("
            "    id              TEXT PRIMARY KEY,"
            "    archived        INTEGER NOT NULL DEFAULT 0,"
            "    unarchived_at   TEXT NOT NULL DEFAULT '',"
            "    category_manual INTEGER NOT NULL DEFAULT 0,"
            "    category_id     INTEGER REFERENCES categories(id) ON DELETE SET NULL,"
            "    base            TEXT NOT NULL DEFAULT ''"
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
            "    payload TEXT NOT NULL"
            ")"_s,
            u"CREATE INDEX notices_time ON notices(time)"_s,
            u"CREATE TABLE settings (name TEXT PRIMARY KEY, value TEXT NOT NULL)"_s,
        },
        // 2 (M8). What GitHub and GitLab said. `repo` is "host/path" in lower case, and a payload
        // is what the API gives. Which session shows what is worked out, never stored.
        {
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
        },
        // 3 (M7). The waits that were notified: of each session and kind the latest, by when it
        // began.
        {
            u"CREATE TABLE told_waits ("
            "    session_id TEXT NOT NULL REFERENCES sessions(id),"
            "    kind       TEXT NOT NULL,"
            "    since      TEXT NOT NULL,"
            "    PRIMARY KEY (session_id, kind)"
            ")"_s,
        },
        // 4 (M4). The paired machines, and the removed ones, which are told so. Of the tokens only
        // the hashes are kept (secure/Tokens.h).
        {
            u"CREATE TABLE machines ("
            "    id             INTEGER PRIMARY KEY AUTOINCREMENT,"
            "    name           TEXT NOT NULL,"
            "    reporter_token TEXT NOT NULL UNIQUE,"
            "    ui_token       TEXT NOT NULL UNIQUE,"
            "    local          INTEGER NOT NULL,"
            "    paired_at      TEXT NOT NULL,"
            "    last_heard     TEXT NOT NULL DEFAULT '',"
            "    removed_at     TEXT NOT NULL DEFAULT ''"
            ")"_s,
        },
        // 5. The names that I gave the accounts. Which accounts there are, the sessions say.
        {
            u"CREATE TABLE account_names (id TEXT PRIMARY KEY, name TEXT NOT NULL)"_s,
        },
        // 6 (M15). Whether a machine's collector is a secondary of this one ("asked", "allowed", or
        // empty), and the hashes of its token: the one that works, and the last one that was taken
        // back, which is told so.
        {
            u"ALTER TABLE machines ADD COLUMN secondary TEXT NOT NULL DEFAULT ''"_s,
            u"ALTER TABLE machines ADD COLUMN collector_token TEXT NOT NULL DEFAULT ''"_s,
            u"ALTER TABLE machines ADD COLUMN revoked_collector_token TEXT NOT NULL DEFAULT ''"_s,
        },
        // 7 (M15). The marks made by hand have their time, so that the latest counts between a
        // primary and a secondary (docs/one-app.md, "Sessions' marks"). `archived` is also what
        // the clocks and new events do, so the archive by hand is a column of its own; the category
        // by hand is category_manual and category_id. An empty time is no mark. marks_changed is
        // the number of the last change of a session's marks, for GET /marks, and marks_unsent says
        // which were made here and are not yet taken by the primary: 1 the archive, 2 the category.
        //
        // An archive of before cannot be told from one of the clocks, so it is no mark. A category
        // of before gets the time of the session's last event, which is the same on every collector
        // that has the session, so that two old marks are a tie; or of the migration, when the log
        // has none and neither does the base.
        {
            u"ALTER TABLE sessions ADD COLUMN archived_mark INTEGER NOT NULL DEFAULT 0"_s,
            u"ALTER TABLE sessions ADD COLUMN archived_at TEXT NOT NULL DEFAULT ''"_s,
            u"ALTER TABLE sessions ADD COLUMN category_at TEXT NOT NULL DEFAULT ''"_s,
            u"ALTER TABLE sessions ADD COLUMN marks_changed INTEGER NOT NULL DEFAULT 0"_s,
            u"ALTER TABLE sessions ADD COLUMN marks_unsent INTEGER NOT NULL DEFAULT 0"_s,
            u"UPDATE sessions SET marks_changed = 1, category_at = coalesce("
            "    (SELECT max(time) FROM events WHERE events.session_id = sessions.id),"
            "    CASE WHEN json_valid(base) THEN nullif(json_extract(base, '$.last_time'), '') END,"
            "    strftime('%Y-%m-%dT%H:%M:%fZ', 'now')) "
            "WHERE category_manual = 1"_s,
            u"INSERT INTO settings (name, value) SELECT 'marks_changed', '1' "
            "WHERE EXISTS (SELECT 1 FROM sessions WHERE marks_changed = 1)"_s,
        },
        // 8 (M17). Moving to a new primary (docs/protocol.md, "Moving to a new primary"). On a
        // primary, the name and fingerprint that a secondary's collector named; empty until it
        // does. On a secondary, the primary's machines as it gave them last, with the hashes of
        // their tokens: `secondary` is whether one may be a secondary, and `collector_name` and
        // `collector_fingerprint` its collector, once named. Their revision and the primary are
        // in `settings`, as is the primary's own revision of both lists.
        {
            u"ALTER TABLE machines ADD COLUMN collector_name TEXT NOT NULL DEFAULT ''"_s,
            u"ALTER TABLE machines ADD COLUMN collector_fingerprint TEXT NOT NULL DEFAULT ''"_s,
            u"CREATE TABLE primary_machines ("
            "    position              INTEGER PRIMARY KEY,"
            "    name                  TEXT NOT NULL,"
            "    reporter_token        TEXT NOT NULL,"
            "    ui_token              TEXT NOT NULL,"
            "    local                 INTEGER NOT NULL,"
            "    secondary             INTEGER NOT NULL,"
            "    collector_name        TEXT NOT NULL,"
            "    collector_fingerprint TEXT NOT NULL"
            ")"_s,
        },
        // 9 (M16). Whether a session had an event from another computer's token, which a
        // secondary never sends or takes the marks of (docs/one-app.md, "A secondary for other
        // computers"): a name says less, as two computers can have the same one. Sessions of
        // before have none; a secondary did not take other computers before this version.
        {
            u"ALTER TABLE sessions ADD COLUMN other_computer INTEGER NOT NULL DEFAULT 0"_s,
        },
        // 10 (M17). A computer of the old primary that has moved here, once this collector took
        // that one's place (docs/protocol.md, "A computer moving"): when it moved, empty while it
        // has not. One that has not moved waits, and its owner can remove it.
        {
            u"ALTER TABLE primary_machines ADD COLUMN moved_at TEXT NOT NULL DEFAULT ''"_s,
        },
        // 11. The commit of a tag that a session pushed (docs/collector.md, "Tags"), as a forge
        // last said it: `sha` empty and `status` "not_pushed" or "no_access" while it has none.
        // Its checks are in commit_checks.
        {
            u"CREATE TABLE tag_commits ("
            "    repo      TEXT NOT NULL,"
            "    name      TEXT NOT NULL,"
            "    sha       TEXT NOT NULL,"
            "    status    TEXT NOT NULL,"
            "    looked_at TEXT NOT NULL,"
            "    PRIMARY KEY (repo, name)"
            ")"_s,
        },
        // 12 (M12). Viewers, the phones and tablets, beside the machines (docs/protocol.md, "A
        // viewer's token"): `kind` is "machine" or "viewer", and a viewer has the hash of its one
        // token in viewer_token and none in the other two. Those were NOT NULL, which only a new
        // table changes. Every row of before is a machine, and keeps its ID. No row was ever
        // deleted, so the next ID goes on from the last one too.
        {
            u"CREATE TABLE new_machines ("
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
            "    secondary               TEXT NOT NULL DEFAULT '',"
            "    collector_token         TEXT NOT NULL DEFAULT '',"
            "    revoked_collector_token TEXT NOT NULL DEFAULT '',"
            "    collector_name          TEXT NOT NULL DEFAULT '',"
            "    collector_fingerprint   TEXT NOT NULL DEFAULT '',"
            "    CHECK (CASE kind"
            "        WHEN 'machine' THEN reporter_token IS NOT NULL AND ui_token IS NOT NULL"
            "            AND viewer_token IS NULL"
            "        WHEN 'viewer' THEN reporter_token IS NULL AND ui_token IS NULL"
            "            AND viewer_token IS NOT NULL AND local = 0"
            "        ELSE 0 END)"
            ")"_s,
            u"INSERT INTO new_machines (id, kind, name, reporter_token, ui_token, local,"
            "    paired_at, last_heard, removed_at, secondary, collector_token,"
            "    revoked_collector_token, collector_name, collector_fingerprint) "
            "SELECT id, 'machine', name, reporter_token, ui_token, local,"
            "    paired_at, last_heard, removed_at, secondary, collector_token,"
            "    revoked_collector_token, collector_name, collector_fingerprint "
            "FROM machines ORDER BY id"_s,
            u"DROP TABLE machines"_s,
            u"ALTER TABLE new_machines RENAME TO machines"_s,
        },
        // 13 (M12). Whether a notice goes to the viewers and to ntfy (docs/collector.md, "Phones
        // only when away"): '' when it does, as every one of before did, "waiting" while that is
        // not decided, and "held" when it does not, for good.
        {
            u"ALTER TABLE notices ADD COLUMN phones TEXT NOT NULL DEFAULT ''"_s,
        },
        // 14. The machine that a session belongs to, by its ID in `machines`: only its events are
        // taken while it is paired (docs/protocol.md, "Whose a session is"). 0 for none, as for
        // every session of before: the first machine that sends for it gets it.
        {
            u"ALTER TABLE sessions ADD COLUMN owner INTEGER NOT NULL DEFAULT 0"_s,
        },
        // 15 (M13). How much of each account's plan is used: the newest reading of each account
        // from each machine, as POST /usage had it, with the machine's name.
        {
            u"CREATE TABLE usage_readings ("
            "    agent      TEXT NOT NULL,"
            "    account_id TEXT NOT NULL,"
            "    machine    INTEGER NOT NULL," // its ID in `machines`, or 0 for the owner
            "    taken_at   TEXT NOT NULL,"
            "    payload    TEXT NOT NULL,"
            "    PRIMARY KEY (agent, account_id, machine)"
            ")"_s,
        },
        // 16. Whether the user has dealt with a notice on one device, so that the others take it
        // away (docs/collector.md, "Handled on one device"), and the session that it is about,
        // which is empty for the ones of before.
        {
            u"ALTER TABLE notices ADD COLUMN handled INTEGER NOT NULL DEFAULT 0"_s,
            u"ALTER TABLE notices ADD COLUMN session TEXT NOT NULL DEFAULT ''"_s,
        },
        // 17. What a session needed me for when I set it aside (docs/collector.md, "Set aside"):
        // the ID of the event that asked. It counts for as long as the session waits for that.
        {
            u"ALTER TABLE sessions ADD COLUMN aside_wait TEXT NOT NULL DEFAULT ''"_s,
        },
        // 18 (M25). What I said of a session by hand (docs/collector.md, "Attention"): its level,
        // and each switch, in a row of its own, so that a new one needs no column.
        {
            u"CREATE TABLE session_attention ("
            "    session_id TEXT NOT NULL REFERENCES sessions(id),"
            "    name       TEXT NOT NULL," // 'level', or the ID of a switch
            "    value      TEXT NOT NULL," // the ID of the level, or '1' or '0' of a switch
            "    note       TEXT NOT NULL,"
            "    since      TEXT NOT NULL," // what ends it comes after this
            "    set_at     TEXT NOT NULL," // the last change by hand, also of the note alone
            "    wait       TEXT NOT NULL," // what the session waited for when it was set
            "    PRIMARY KEY (session_id, name)"
            ")"_s,
        },
        // 19. Those are marks too (docs/protocol.md, "Marks"): how far the session had come when I
        // set the level, the number of the row's last change, and whether the primary has not taken
        // it yet. A secondary asks for all of its primary's marks again, as the primary left out
        // the kinds that this one did not know.
        {
            u"ALTER TABLE session_attention ADD COLUMN known_until TEXT NOT NULL DEFAULT ''"_s,
            u"ALTER TABLE session_attention ADD COLUMN changed INTEGER NOT NULL DEFAULT 1"_s,
            u"ALTER TABLE session_attention ADD COLUMN unsent INTEGER NOT NULL DEFAULT 1"_s,
            u"UPDATE session_attention SET known_until = since"_s,
            u"DELETE FROM settings WHERE name = 'marks_fetched'"_s,
        },
        // 20. The state of a finished turn is called "finished", and was "ready". Only the base of
        // a session keeps a state: the events have none.
        {
            u"UPDATE sessions SET base = json_set(base, '$.session.state', 'finished') "
            "WHERE json_valid(base) AND json_extract(base, '$.session.state') = 'ready'"_s,
        },
    };
    return steps;
}

void migrate(QSqlDatabase &database)
{
    const auto run = [&database](const QString &statement) {
        QSqlQuery query(database);
        if (!query.exec(statement))
            throw StoreError(query.lastError().text());
        return query.next() ? query.value(0).toInt() : 0;
    };
    const int version = run(u"PRAGMA user_version"_s);
    const qsizetype newest = migrations().size();
    if (version > newest) {
        throw StoreError(u"the database has version %1, and this collector knows up to %2: it is "
                         "from a newer High Raven"_s.arg(version)
                             .arg(newest));
    }
    for (qsizetype step = version; step < newest; ++step) {
        if (!database.transaction())
            throw StoreError(database.lastError().text());
        try {
            for (const QString &statement : migrations().at(step))
                run(statement);
            run(u"PRAGMA user_version = %1"_s.arg(step + 1));
        } catch (const StoreError &) {
            database.rollback();
            throw;
        }
        if (!database.commit())
            throw StoreError(database.lastError().text());
    }
}

} // namespace highraven
