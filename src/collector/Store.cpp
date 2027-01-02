#include "collector/Store.h"

#include "collector/Schema.h"
#include "platform/core/SystemChanges.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

QString toText(const QJsonObject &json)
{
    return QString::fromUtf8(QJsonDocument(json).toJson(QJsonDocument::Compact));
}

QJsonObject toJson(const QVariant &text)
{
    return QJsonDocument::fromJson(text.toString().toUtf8()).object();
}

// SQLite takes a null QString for NULL, which no column here allows.
QString notNull(const QString &text)
{
    return text.isNull() ? u""_s : text;
}

QVariant idOrNull(qint64 id)
{
    return id == 0 ? QVariant() : QVariant(id);
}

const QString kLogStart = u"log_start"_s;
const QString kSettingsRevision = u"settings_revision"_s;
const QString kSettingsDigest = u"settings_digest"_s;
const QString kWatchedKinds = u"watched_kinds"_s;
const QString kCategoriesFrom = u"categories_from"_s;
const QString kMarksChanged = u"marks_changed"_s;
const QString kMarksFetched = u"marks_fetched"_s;
const QString kLooks = u"pill_looks"_s;

// notices.phones (collector/Schema.cpp).
const QString kPhonesGet = u""_s;
const QString kPhonesWait = u"waiting"_s;
const QString kPhonesHeld = u"held"_s;

// Of a query for their IDs and payloads.
QList<Notice> noticesOf(QSqlQuery &query)
{
    QList<Notice> notices;
    while (query.next()) {
        Notice notice = Notice::fromJson(toJson(query.value(1)));
        notice.id = query.value(0).toLongLong();
        notices.append(notice);
    }
    return notices;
}

QList<qint64> idsOf(QSqlQuery &query)
{
    QList<qint64> ids;
    while (query.next())
        ids.append(query.value(0).toLongLong());
    return ids;
}

} // namespace

Store::Transaction::Transaction(Store &store) : m_database(store.m_database)
{
    if (!m_database.transaction())
        throw StoreError(m_database.lastError().text());
}

Store::Transaction::~Transaction()
{
    if (m_open)
        m_database.rollback();
}

void Store::Transaction::commit()
{
    // A failed commit leaves the transaction open, and the destructor undoes it.
    if (!m_database.commit())
        throw StoreError(m_database.lastError().text());
    m_open = false;
}

Store::Store(const QString &file)
    : m_connection(QUuid::createUuid().toString()),
      m_database(QSqlDatabase::addDatabase(u"QSQLITE"_s, m_connection))
{
    m_database.setDatabaseName(file);
    m_database.setConnectOptions(u"QSQLITE_BUSY_TIMEOUT=5000"_s);
    try {
        if (!m_database.open())
            throw StoreError(m_database.lastError().text());
        run(u"PRAGMA journal_mode = WAL"_s);
        // With WAL this can lose the last commits when the power fails, never damage the file.
        // A test needs nothing after a power failure, and waits long for a slow disk: many make
        // a database for each function.
        run(maySetUpSystem() ? u"PRAGMA synchronous = NORMAL"_s : u"PRAGMA synchronous = OFF"_s);
        run(u"PRAGMA foreign_keys = ON"_s);
        setUpSchema(m_database);
    } catch (const StoreError &error) {
        close();
        throw StoreError(u"%1: %2"_s.arg(file, error.message()));
    }
}

Store::~Store()
{
    close();
}

void Store::close()
{
    // Closing the last connection writes the -wal file into the database and deletes it.
    m_database.close();
    m_database = QSqlDatabase();
    QSqlDatabase::removeDatabase(m_connection);
}

QSqlQuery Store::run(const QString &statement, const QVariantList &values) const
{
    QSqlQuery query(m_database);
    query.setForwardOnly(true);
    bool done = query.prepare(statement);
    if (done) {
        for (const QVariant &value : values) {
            query.addBindValue(value.typeId() == QMetaType::QString ? notNull(value.toString())
                                                                    : value);
        }
        done = query.exec();
    }
    if (!done)
        throw StoreError(query.lastError().text());
    return query;
}

QList<Store::StoredSession> Store::sessions() const
{
    QList<StoredSession> all;
    QSqlQuery query =
        run(u"SELECT id, archived, unarchived_at, category_manual, category_id, base, "
            "archived_mark, archived_at, category_at, marks_changed, marks_unsent, "
            "other_computer, owner, aside_wait, seen_until, seen_at, seen_changed, seen_unsent, "
            "title, title_at, title_changed, title_unsent "
            "FROM sessions ORDER BY id"_s);
    while (query.next()) {
        StoredSession session;
        session.id = query.value(0).toString();
        session.archived = query.value(1).toBool();
        session.unarchivedAt = timeFromText(query.value(2).toString());
        session.isCategoryManual = query.value(3).toBool();
        session.categoryId = query.value(4).toLongLong();
        session.base = toJson(query.value(5));
        session.marks.archived = query.value(6).toBool();
        session.marks.archivedAt = timeFromText(query.value(7).toString());
        session.marks.categoryAt = timeFromText(query.value(8).toString());
        session.marks.changed = query.value(9).toLongLong();
        session.marks.unsent = query.value(10).toInt();
        session.isOtherComputers = query.value(11).toBool();
        session.owner = query.value(12).toLongLong();
        session.asideWait = query.value(13).toString();
        if (!query.isNull(14)) {
            session.seen = Seen{timeFromText(query.value(14).toString()),
                                timeFromText(query.value(15).toString()),
                                query.value(16).toLongLong(), query.value(17).toBool()};
        }
        session.title = {query.value(18).toString(), timeFromText(query.value(19).toString()),
                         query.value(20).toLongLong(), query.value(21).toBool()};
        all.append(session);
    }
    QHash<QString, QHash<QString, Time>> told;
    query = run(u"SELECT session_id, kind, since FROM told_waits"_s);
    while (query.next())
        told[query.value(0).toString()].insert(query.value(1).toString(),
                                               timeFromText(query.value(2).toString()));
    QHash<QString, QMap<QString, Attention>> attention;
    query = run(u"SELECT session_id, name, value, note, since, set_at, wait, known_until, "
                "changed, unsent FROM session_attention"_s);
    while (query.next()) {
        attention[query.value(0).toString()].insert(
            query.value(1).toString(),
            {query.value(2).toString(), query.value(3).toString(),
             timeFromText(query.value(4).toString()), timeFromText(query.value(5).toString()),
             query.value(6).toString(), timeFromText(query.value(7).toString()),
             query.value(8).toLongLong(), query.value(9).toBool()});
    }
    for (StoredSession &session : all) {
        session.told = told.value(session.id);
        session.attention = attention.value(session.id);
    }
    return all;
}

void Store::addSession(const QString &id, bool archived)
{
    run(u"INSERT INTO sessions (id, archived) VALUES (?, ?) ON CONFLICT(id) DO NOTHING"_s,
        {id, archived});
}

void Store::deleteSession(const QString &id)
{
    for (const QString &table :
         {u"events"_s, u"session_attention"_s, u"told_waits"_s, u"forge_notices"_s})
        run(u"DELETE FROM %1 WHERE session_id = ?"_s.arg(table), {id});
    run(u"DELETE FROM sessions WHERE id = ?"_s, {id});
}

void Store::setArchived(const QString &id, bool archived, Time unarchivedAt)
{
    run(u"UPDATE sessions SET archived = ?, unarchived_at = ? WHERE id = ?"_s,
        {archived, timeToText(unarchivedAt), id});
}

void Store::setSessionCategory(const QString &id, bool isManual, qint64 categoryId)
{
    run(u"UPDATE sessions SET category_manual = ?, category_id = ? WHERE id = ?"_s,
        {isManual, idOrNull(categoryId), id});
}

void Store::setMarks(const QString &id, const Marks &marks)
{
    run(u"UPDATE sessions SET archived_mark = ?, archived_at = ?, category_at = ?, "
        "marks_changed = ?, marks_unsent = ? WHERE id = ?"_s,
        {marks.archived, timeToText(marks.archivedAt), timeToText(marks.categoryAt), marks.changed,
         marks.unsent, id});
}

void Store::setAside(const QString &id, const QString &wait)
{
    // Never null, which the column does not take.
    run(u"UPDATE sessions SET aside_wait = ? WHERE id = ?"_s, {wait.isEmpty() ? u""_s : wait, id});
}

void Store::setSeen(const QString &id, const Seen &seen)
{
    run(u"UPDATE sessions SET seen_until = ?, seen_at = ?, seen_changed = ?, seen_unsent = ? "
        "WHERE id = ?"_s,
        {timeToText(seen.until), timeToText(seen.at), seen.changed, seen.isUnsent, id});
}

void Store::setTitle(const QString &id, const Title &title)
{
    run(u"UPDATE sessions SET title = ?, title_at = ?, title_changed = ?, title_unsent = ? "
        "WHERE id = ?"_s,
        {title.text, timeToText(title.at), title.changed, title.isUnsent, id});
}

void Store::setAttention(const QString &id, const QString &name, const Attention &attention)
{
    run(u"INSERT INTO session_attention (session_id, name, value, note, since, set_at, wait, "
        "known_until, changed, unsent) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?) ON CONFLICT(session_id, name) DO UPDATE SET "
        "value = excluded.value, note = excluded.note, since = excluded.since, "
        "set_at = excluded.set_at, wait = excluded.wait, known_until = excluded.known_until, "
        "changed = excluded.changed, unsent = excluded.unsent"_s,
        {id, name, attention.value, attention.note, timeToText(attention.since),
         timeToText(attention.setAt), attention.wait, timeToText(attention.knownUntil),
         attention.changed, attention.isUnsent});
}

void Store::setOtherComputers(const QString &id)
{
    run(u"UPDATE sessions SET other_computer = 1 WHERE id = ?"_s, {id});
}

void Store::setOwner(const QString &id, qint64 machine)
{
    run(u"UPDATE sessions SET owner = ? WHERE id = ?"_s, {machine, id});
}

qint64 Store::nextMarkNumber()
{
    const qint64 next = newestMarkNumber() + 1;
    setSetting(kMarksChanged, QString::number(next));
    return next;
}

qint64 Store::newestMarkNumber() const
{
    return setting(kMarksChanged).toLongLong();
}

qint64 Store::marksFetched() const
{
    return setting(kMarksFetched).toLongLong();
}

void Store::setMarksFetched(qint64 number)
{
    setSetting(kMarksFetched, QString::number(number));
}

void Store::forgetUnsentMarks()
{
    run(u"UPDATE sessions SET marks_unsent = 0 WHERE marks_unsent != 0"_s);
    run(u"UPDATE sessions SET seen_unsent = 0 WHERE seen_unsent != 0"_s);
    run(u"UPDATE sessions SET title_unsent = 0 WHERE title_unsent != 0"_s);
    run(u"UPDATE session_attention SET unsent = 0 WHERE unsent != 0"_s);
}

QJsonObject Store::base(const QString &id) const
{
    QSqlQuery query = run(u"SELECT base FROM sessions WHERE id = ?"_s, {id});
    return query.next() ? toJson(query.value(0)) : QJsonObject();
}

void Store::setBase(const QString &id, const QJsonObject &base)
{
    run(u"UPDATE sessions SET base = ? WHERE id = ?"_s, {toText(base), id});
}

bool Store::addEvent(const Event &event)
{
    const QSqlQuery query = run(u"INSERT INTO events (id, session_id, type, time, payload) "
                                "VALUES (?, ?, ?, ?, ?) ON CONFLICT(id) DO NOTHING"_s,
                                {event.id, event.sessionKey(), highraven::toText(event.type),
                                 timeToText(event.time), toText(event.toJson())});
    return query.numRowsAffected() > 0;
}

bool Store::hasEvent(const QString &id) const
{
    return run(u"SELECT 1 FROM events WHERE id = ?"_s, {id}).next();
}

std::optional<Time> Store::eventTime(const QString &id) const
{
    QSqlQuery query = run(u"SELECT time FROM events WHERE id = ?"_s, {id});
    return query.next() ? std::optional(timeFromText(query.value(0).toString())) : std::nullopt;
}

void Store::readEvents(const QString &sessionId, const std::function<void(Event &&)> &take,
                       Time before) const
{
    QStringList conditions;
    QVariantList values;
    if (!sessionId.isEmpty()) {
        conditions << u"session_id = ?"_s;
        values << sessionId;
    }
    if (isSet(before)) {
        conditions << u"time < ?"_s;
        values << timeToText(before);
    }
    QString statement = u"SELECT payload FROM events"_s;
    if (!conditions.isEmpty())
        statement += u" WHERE "_s + conditions.join(u" AND "_s);
    QSqlQuery query = run(statement + u" ORDER BY session_id, time"_s, values);
    while (query.next()) {
        if (auto event = Event::fromJson(toJson(query.value(0))))
            take(std::move(*event));
    }
}

QStringList Store::sessionsWithEventsBefore(Time time, int limit) const
{
    QStringList ids;
    QSqlQuery query = run(u"SELECT DISTINCT session_id FROM events WHERE time < ? LIMIT ?"_s,
                          {timeToText(time), limit});
    while (query.next())
        ids.append(query.value(0).toString());
    return ids;
}

void Store::deleteEvents(const QString &sessionId, Time before)
{
    run(u"DELETE FROM events WHERE session_id = ? AND time < ?"_s, {sessionId, timeToText(before)});
}

qint64 Store::eventCount() const
{
    QSqlQuery query = run(u"SELECT count(*) FROM events"_s);
    return query.next() ? query.value(0).toLongLong() : 0;
}

Categories Store::categories() const
{
    Categories all;
    QSqlQuery query = run(u"SELECT id, name, colour FROM categories ORDER BY position, id"_s);
    while (query.next()) {
        all.categories.append(
            {query.value(0).toLongLong(), query.value(1).toString(), query.value(2).toString()});
    }
    query = run(u"SELECT project, category_id FROM project_categories"_s);
    while (query.next())
        all.projects.insert(query.value(0).toString(), query.value(1).toLongLong());
    return all;
}

qint64 Store::addCategory(const QString &name, const QString &color)
{
    return run(u"INSERT INTO categories (name, colour, position) "
               "VALUES (?, ?, (SELECT coalesce(max(position), 0) + 1 FROM categories))"_s,
               {name, color})
        .lastInsertId()
        .toLongLong();
}

void Store::updateCategory(const Category &category)
{
    run(u"UPDATE categories SET name = ?, colour = ? WHERE id = ?"_s,
        {category.name, category.color, category.id});
}

void Store::deleteCategory(qint64 id)
{
    Transaction transaction(*this);
    // The foreign keys do the rest, but do not know that such a session follows its project again.
    run(u"UPDATE sessions SET category_manual = 0 WHERE category_id = ?"_s, {id});
    run(u"DELETE FROM categories WHERE id = ?"_s, {id});
    transaction.commit();
}

void Store::orderCategories(const QList<qint64> &ids)
{
    Transaction transaction(*this);
    for (qsizetype i = 0; i < ids.size(); ++i)
        run(u"UPDATE categories SET position = ? WHERE id = ?"_s, {i + 1, ids.at(i)});
    transaction.commit();
}

void Store::setProjectCategory(const QString &project, qint64 categoryId)
{
    if (categoryId == 0) {
        run(u"DELETE FROM project_categories WHERE project = ?"_s, {project});
        return;
    }
    run(u"INSERT INTO project_categories (project, category_id) VALUES (?, ?) "
        "ON CONFLICT(project) DO UPDATE SET category_id = excluded.category_id"_s,
        {project, categoryId});
}

void Store::replaceCopied(const Categories &categories, const QHash<QString, QString> &accountNames,
                          const PillLooks &looks)
{
    // The foreign keys take the categories off the sessions, and the projects' defaults with them.
    run(u"UPDATE sessions SET category_manual = 0 WHERE category_id IS NOT NULL"_s);
    run(u"DELETE FROM project_categories"_s);
    run(u"DELETE FROM categories"_s);
    for (qsizetype i = 0; i < categories.categories.size(); ++i) {
        const Category &category = categories.categories.at(i);
        run(u"INSERT INTO categories (id, name, colour, position) VALUES (?, ?, ?, ?)"_s,
            {category.id, category.name, category.color, i + 1});
    }
    for (auto it = categories.projects.cbegin(); it != categories.projects.cend(); ++it)
        setProjectCategory(it.key(), it.value());
    run(u"DELETE FROM account_names"_s);
    for (auto it = accountNames.cbegin(); it != accountNames.cend(); ++it)
        setAccountName(it.key(), it.value());
    setLooks(looks);
}

QString Store::categoriesFrom() const
{
    return setting(kCategoriesFrom);
}

void Store::setCategoriesFrom(const QString &fingerprint)
{
    setSetting(kCategoriesFrom, fingerprint);
}

QHash<QString, QString> Store::accountNames() const
{
    QHash<QString, QString> names;
    QSqlQuery query = run(u"SELECT id, name FROM account_names"_s);
    while (query.next())
        names.insert(query.value(0).toString(), query.value(1).toString());
    return names;
}

void Store::setAccountName(const QString &id, const QString &name)
{
    if (name.isEmpty()) {
        run(u"DELETE FROM account_names WHERE id = ?"_s, {id});
        return;
    }
    run(u"INSERT INTO account_names (id, name) VALUES (?, ?) "
        "ON CONFLICT(id) DO UPDATE SET name = excluded.name"_s,
        {id, name});
}

PillLooks Store::looks() const
{
    return PillLooks::fromJson(QJsonDocument::fromJson(setting(kLooks).toUtf8()).array());
}

void Store::setLooks(const PillLooks &looks)
{
    setSetting(kLooks,
               QString::fromUtf8(QJsonDocument(looks.toJson()).toJson(QJsonDocument::Compact)));
}

qint64 Store::addNotice(const Notice &notice, bool phonesWait)
{
    return run(u"INSERT INTO notices (time, payload, phones, session) VALUES (?, ?, ?, ?)"_s,
               {timeToText(notice.time), toText(notice.toJson()),
                phonesWait ? kPhonesWait : kPhonesGet, notNull(notice.sessionId)})
        .lastInsertId()
        .toLongLong();
}

QList<Notice> Store::noticesAfter(qint64 id, Time since) const
{
    QSqlQuery query =
        run(u"SELECT id, payload FROM notices WHERE id > ? AND time >= ? ORDER BY id"_s,
            {id, timeToText(since)});
    return noticesOf(query);
}

QList<Notice> Store::openNoticesAfter(qint64 id, Time since) const
{
    QSqlQuery query = run(u"SELECT id, payload FROM notices WHERE id > ? AND time >= ?"
                          "    AND handled = 0 ORDER BY id"_s,
                          {id, timeToText(since)});
    return noticesOf(query);
}

QList<Notice> Store::notice(qint64 id, Time since) const
{
    QSqlQuery query = run(u"SELECT id, payload FROM notices WHERE id = ? AND time >= ?"_s,
                          {id, timeToText(since)});
    return noticesOf(query);
}

QList<Notice> Store::phoneNoticesAfter(qint64 id, Time since) const
{
    // One that is older than `since` holds up nothing, whatever became of it.
    const QString from = timeToText(since);
    QSqlQuery query = run(u"SELECT id, payload FROM notices WHERE id > ? AND time >= ?"
                          "    AND phones = ? AND handled = 0 AND NOT EXISTS ("
                          "        SELECT 1 FROM notices AS earlier WHERE earlier.id < notices.id"
                          "            AND earlier.time >= ? AND earlier.phones = ?)"
                          " ORDER BY id"_s,
                          {id, from, kPhonesGet, from, kPhonesWait});
    return noticesOf(query);
}

QList<qint64> Store::undecidedForPhones() const
{
    QSqlQuery query = run(u"SELECT id FROM notices WHERE phones = ? ORDER BY id"_s, {kPhonesWait});
    return idsOf(query);
}

void Store::decidePhones(qint64 id, bool goes)
{
    run(u"UPDATE notices SET phones = ? WHERE id = ? AND phones = ?"_s,
        {goes ? kPhonesGet : kPhonesHeld, id, kPhonesWait});
}

qint64 Store::newestNoticeId() const
{
    QSqlQuery query = run(u"SELECT seq FROM sqlite_sequence WHERE name = 'notices'"_s);
    return query.next() ? query.value(0).toLongLong() : 0;
}

QList<qint64> Store::handleNotices(const QList<qint64> &ids)
{
    QList<qint64> changed;
    for (const qint64 id : ids) {
        const QSqlQuery query =
            run(u"UPDATE notices SET handled = 1 WHERE id = ? AND handled = 0"_s, {id});
        if (query.numRowsAffected() > 0)
            changed.append(id);
    }
    return changed;
}

QList<Notice> Store::openNoticesOf(const QString &sessionId) const
{
    if (sessionId.isEmpty())
        return {};
    QSqlQuery query =
        run(u"SELECT id, payload FROM notices WHERE session = ? AND handled = 0 ORDER BY id"_s,
            {sessionId});
    return noticesOf(query);
}

QList<qint64> Store::handleNoticesOf(const QString &sessionId)
{
    if (sessionId.isEmpty())
        return {};
    QSqlQuery query =
        run(u"SELECT id FROM notices WHERE session = ? AND handled = 0 ORDER BY id"_s, {sessionId});
    return handleNotices(idsOf(query));
}

bool Store::isNoticeHandled(qint64 id) const
{
    QSqlQuery query = run(u"SELECT handled FROM notices WHERE id = ?"_s, {id});
    return query.next() && query.value(0).toBool();
}

QList<qint64> Store::handledNotices(int count) const
{
    QSqlQuery query =
        run(u"SELECT id FROM (SELECT id FROM notices WHERE handled = 1 ORDER BY id DESC LIMIT ?)"
            " ORDER BY id"_s,
            {count});
    return idsOf(query);
}

void Store::deleteNotices(Time before)
{
    run(u"DELETE FROM notices WHERE time < ?"_s, {timeToText(before)});
}

void Store::setTold(const QString &sessionId, const QString &kind, Time since)
{
    run(u"INSERT INTO told_waits (session_id, kind, since) VALUES (?, ?, ?) "
        "ON CONFLICT(session_id, kind) DO UPDATE SET since = excluded.since"_s,
        {sessionId, kind, timeToText(since)});
}

QStringList Store::watchedKinds() const
{
    return setting(kWatchedKinds).split(u' ', Qt::SkipEmptyParts);
}

void Store::setWatchedKinds(const QStringList &kinds)
{
    setSetting(kWatchedKinds, kinds.join(u' '));
}

Time Store::logStart() const
{
    return timeFromText(setting(kLogStart));
}

void Store::setLogStart(Time time)
{
    setSetting(kLogStart, timeToText(time));
}

Store::SettingsRevision Store::settingsRevision() const
{
    return {setting(kSettingsRevision).toLongLong(), setting(kSettingsDigest)};
}

void Store::setSettingsRevision(const SettingsRevision &revision)
{
    Transaction transaction(*this);
    setSetting(kSettingsRevision, QString::number(revision.number));
    setSetting(kSettingsDigest, revision.configDigest);
    transaction.commit();
}

QString Store::setting(const QString &name) const
{
    QSqlQuery query = run(u"SELECT value FROM settings WHERE name = ?"_s, {name});
    return query.next() ? query.value(0).toString() : QString();
}

void Store::setSetting(const QString &name, const QString &value)
{
    run(u"INSERT INTO settings (name, value) VALUES (?, ?) "
        "ON CONFLICT(name) DO UPDATE SET value = excluded.value"_s,
        {name, value});
}

} // namespace highraven
