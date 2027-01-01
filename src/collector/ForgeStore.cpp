#include "collector/ForgeStore.h"

#include "collector/Store.h"

#include <QJsonDocument>
#include <QSqlQuery>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

const QString kByOthers = u"forges_by_others"_s;

QString toText(const QJsonObject &json)
{
    return QString::fromUtf8(QJsonDocument(json).toJson(QJsonDocument::Compact));
}

QJsonObject jsonAt(const QSqlQuery &query, int column)
{
    return QJsonDocument::fromJson(query.value(column).toByteArray()).object();
}

Time timeOf(const QSqlQuery &query, int column)
{
    return timeFromText(query.value(column).toString());
}

} // namespace

ForgeTables ForgeStore::load() const
{
    ForgeTables tables;
    QSqlQuery query = m_store.run(u"SELECT repo, number, settled, payload FROM pulls"_s);
    while (query.next()) {
        tables.pulls.insert({query.value(0).toString(), query.value(1).toInt()},
                            {PullStatus::fromJson(jsonAt(query, 3)), query.value(2).toBool()});
    }
    query = m_store.run(u"SELECT repo, sha, payload FROM commit_checks"_s);
    while (query.next()) {
        tables.commits.insert({query.value(0).toString(), query.value(1).toString()},
                              CommitStatus::fromJson(jsonAt(query, 2)));
    }
    query = m_store.run(u"SELECT repo, branch, head_sha, number, looked_at FROM branch_pulls"_s);
    while (query.next()) {
        tables.branches.insert(
            {query.value(0).toString(), query.value(1).toString()},
            {query.value(2).toString(), query.value(3).toInt(), timeOf(query, 4)});
    }
    query = m_store.run(u"SELECT repo, name, sha, status, looked_at FROM tag_commits"_s);
    while (query.next()) {
        tables.tags.insert(
            {query.value(0).toString(), query.value(1).toString()},
            {query.value(2).toString(), query.value(3).toString(), timeOf(query, 4)});
    }
    query = m_store.run(
        u"SELECT repo, default_branch, default_at, no_access, polled_at FROM forge_repos"_s);
    while (query.next()) {
        tables.repositories.insert(query.value(0).toString(),
                                   {query.value(1).toString(), timeOf(query, 2),
                                    query.value(3).toBool(), timeOf(query, 4)});
    }
    query = m_store.run(u"SELECT repo, name, seconds FROM check_durations"_s);
    while (query.next()) {
        tables.durations[query.value(0).toString()].insert(query.value(1).toString(),
                                                           query.value(2).toInt());
    }
    query = m_store.run(u"SELECT repo, sha, at, payload FROM check_runs"_s);
    while (query.next()) {
        PastRun run = PastRun::fromJson(jsonAt(query, 3));
        run.endedAt = timeOf(query, 2);
        tables.runs[query.value(0).toString()].insert(query.value(1).toString(), run);
    }
    return tables;
}

void ForgeStore::save(const ForgeTables &changed, Time now)
{
    for (auto it = changed.pulls.begin(); it != changed.pulls.end(); ++it) {
        m_store.run(u"INSERT OR REPLACE INTO pulls (repo, number, settled, polled_at, payload) "
                    "VALUES (?, ?, ?, ?, ?)"_s,
                    {it.key().first, it.key().second, it->isSettled,
                     timeToText(it->status.polledAt), toText(it->status.toJson())});
    }
    for (auto it = changed.commits.begin(); it != changed.commits.end(); ++it) {
        m_store.run(
            u"INSERT OR REPLACE INTO commit_checks (repo, sha, polled_at, payload) "
            "VALUES (?, ?, ?, ?)"_s,
            {it.key().first, it.key().second, timeToText(it->polledAt), toText(it->toJson())});
    }
    for (auto it = changed.branches.begin(); it != changed.branches.end(); ++it) {
        m_store.run(
            u"INSERT OR REPLACE INTO branch_pulls (repo, branch, head_sha, number, looked_at) "
            "VALUES (?, ?, ?, ?, ?)"_s,
            {it.key().first, it.key().second, it->headSha, it->number, timeToText(it->lookedAt)});
    }
    for (auto it = changed.tags.begin(); it != changed.tags.end(); ++it) {
        m_store.run(
            u"INSERT OR REPLACE INTO tag_commits (repo, name, sha, status, looked_at) "
            "VALUES (?, ?, ?, ?, ?)"_s,
            {it.key().first, it.key().second, it->sha, it->status, timeToText(it->lookedAt)});
    }
    for (auto it = changed.repositories.begin(); it != changed.repositories.end(); ++it) {
        m_store.run(u"INSERT OR REPLACE INTO forge_repos "
                    "(repo, default_branch, default_at, no_access, polled_at) "
                    "VALUES (?, ?, ?, ?, ?)"_s,
                    {it.key(), it->defaultBranch, timeToText(it->defaultAt), it->hasNoAccess,
                     timeToText(it->polledAt)});
    }
    for (auto repo = changed.durations.begin(); repo != changed.durations.end(); ++repo) {
        for (auto it = repo->begin(); it != repo->end(); ++it) {
            m_store.run(u"INSERT OR REPLACE INTO check_durations (repo, name, seconds, at) "
                        "VALUES (?, ?, ?, ?)"_s,
                        {repo.key(), it.key(), it.value(), timeToText(now)});
        }
    }
    for (auto repo = changed.runs.begin(); repo != changed.runs.end(); ++repo) {
        for (auto run = repo->begin(); run != repo->end(); ++run) {
            if (run->jobs.isEmpty()) {
                m_store.run(u"DELETE FROM check_runs WHERE repo = ? AND sha = ?"_s,
                            {repo.key(), run.key()});
                continue;
            }
            m_store.run(u"INSERT OR REPLACE INTO check_runs (repo, sha, at, payload) "
                        "VALUES (?, ?, ?, ?)"_s,
                        {repo.key(), run.key(), timeToText(run->endedAt), toText(run->toJson())});
        }
    }
}

bool ForgeStore::remember(const QString &sessionId, const QString &kind, const QString &subject,
                          Time now)
{
    const QSqlQuery query =
        m_store.run(u"INSERT OR IGNORE INTO forge_notices (session_id, kind, subject, at) "
                    "VALUES (?, ?, ?, ?)"_s,
                    {sessionId, kind, subject, timeToText(now)});
    return query.numRowsAffected() > 0;
}

QSet<QString> ForgeStore::byOthers() const
{
    const QStringList digests = m_store.setting(kByOthers).split(u' ', Qt::SkipEmptyParts);
    return {digests.begin(), digests.end()};
}

void ForgeStore::setByOthers(const QSet<QString> &digests)
{
    m_store.setSetting(kByOthers, QStringList(digests.values()).join(u' '));
}

void ForgeStore::prune(Time before)
{
    const QVariantList time{timeToText(before)};
    Store::Transaction transaction(m_store);
    m_store.run(u"DELETE FROM pulls WHERE polled_at < ?"_s, time);
    m_store.run(u"DELETE FROM commit_checks WHERE polled_at < ?"_s, time);
    m_store.run(u"DELETE FROM branch_pulls WHERE looked_at < ?"_s, time);
    m_store.run(u"DELETE FROM tag_commits WHERE looked_at < ?"_s, time);
    m_store.run(u"DELETE FROM forge_repos WHERE polled_at < ?"_s, time);
    m_store.run(u"DELETE FROM check_durations WHERE at < ?"_s, time);
    m_store.run(u"DELETE FROM check_runs WHERE at < ?"_s, time);
    m_store.run(u"DELETE FROM forge_notices WHERE at < ?"_s, time);
    transaction.commit();
}

} // namespace highraven
