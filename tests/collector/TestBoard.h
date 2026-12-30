#pragma once

#include "Events.h"
#include "collector/Board.h"

#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>

#include <memory>
#include <optional>

namespace highraven::testing
{

// News stays news until I look, without the limit of the badge "New".
inline Rules withoutNewsLimit()
{
    Rules rules;
    rules.newBadge = std::chrono::milliseconds::zero();
    return rules;
}

// A board over a database of its own, with a clock that only the test moves. The database is in
// memory until the first reopen(): a file takes many times longer, most of all on Windows.
class TestBoard
{
public:
    explicit TestBoard(const Rules &rules = {}, const QTimeZone &timeZone = QTimeZone::UTC,
                       const NoticeRules &notices = {},
                       const AttentionTable &attention = AttentionTable::builtIn())
        : m_settings{rules, [time = m_time] { return *time; }, timeZone, notices, attention}
    {
        startOver();
    }

    // As after a restart of the collector: what is stored is read from a file.
    void reopen()
    {
        m_board.reset();
        if (!m_folder) {
            m_folder.emplace();
            run(QStringLiteral("VACUUM INTO '%1'").arg(file()));
        }
        m_store.reset();
        open(file());
    }

    // The same after a change of "notify" in the config file.
    void reopen(const NoticeRules &notices)
    {
        m_settings.notices = notices;
        reopen();
    }

    // With nothing stored, and other settings.
    void startOver(const NoticeRules &notices)
    {
        m_settings.notices = notices;
        startOver();
    }

    // The same with another table of levels and switches.
    void startOver(const AttentionTable &table)
    {
        m_settings.attention = table;
        startOver();
    }
    // From the next start on.
    void setAttentionTable(const AttentionTable &table) { m_settings.attention = table; }

    // Runs a statement on the database, past the store.
    void run(const QString &statement)
    {
        QSqlQuery query(QSqlDatabase::database(m_connection));
        if (!query.exec(statement))
            qFatal("%s: %s", qPrintable(statement), qPrintable(query.lastError().text()));
    }

    void setTime(Time time) { *m_time = time; }
    Time time() const { return *m_time; }
    Store &store() { return *m_store; }
    Board &operator*() { return *m_board; }
    Board *operator->() { return m_board.get(); }

private:
    QString file() const { return m_folder->filePath(QStringLiteral("collector.db")); }

    void startOver()
    {
        m_board.reset();
        m_store.reset();
        m_folder.reset();
        open(QStringLiteral(":memory:"));
    }

    void open(const QString &database)
    {
        const QStringList before = QSqlDatabase::connectionNames();
        m_store = std::make_unique<Store>(database);
        for (const QString &name : QSqlDatabase::connectionNames()) {
            if (!before.contains(name))
                m_connection = name;
        }
        m_board = std::make_unique<Board>(*m_store, m_settings);
    }

    std::optional<QTemporaryDir> m_folder; // of the file, once there is one
    QString m_connection;                  // the store's
    std::shared_ptr<Time> m_time = std::make_shared<Time>(kNoon);
    Board::Settings m_settings;
    std::unique_ptr<Store> m_store;
    std::unique_ptr<Board> m_board;
};

} // namespace highraven::testing
