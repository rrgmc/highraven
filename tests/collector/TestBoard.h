#pragma once

#include "Events.h"
#include "collector/Board.h"

#include <QTemporaryDir>

#include <memory>

namespace highraven::testing
{

// A board over a database of its own, with a clock that only the test moves.
class TestBoard
{
public:
    explicit TestBoard(const Rules &rules = {}, const QTimeZone &timeZone = QTimeZone::UTC)
        : m_settings{rules, [time = m_time] { return *time; }, timeZone}
    {
        reopen();
    }

    // As after a restart of the collector.
    void reopen()
    {
        m_board.reset();
        m_store.reset();
        m_store = std::make_unique<Store>(m_folder.filePath(QStringLiteral("collector.db")));
        m_board = std::make_unique<Board>(*m_store, m_settings);
    }

    void setTime(Time time) { *m_time = time; }
    Time time() const { return *m_time; }
    Store &store() { return *m_store; }
    Board &operator*() { return *m_board; }
    Board *operator->() { return m_board.get(); }

private:
    QTemporaryDir m_folder;
    std::shared_ptr<Time> m_time = std::make_shared<Time>(kNoon);
    Board::Settings m_settings;
    std::unique_ptr<Store> m_store;
    std::unique_ptr<Board> m_board;
};

} // namespace highraven::testing
