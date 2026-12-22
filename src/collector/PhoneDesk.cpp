#include "collector/PhoneDesk.h"

#include "collector/Board.h"

#include <QLoggingCategory>
#include <QMap>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace std::chrono_literals;

PhoneDesk::PhoneDesk(Board &board, const NoticeRules &rules, const Timing &timing, Clock clock)
    : m_board(board), m_rules(rules), m_timing(timing), m_clock(std::move(clock))
{
    m_timer.setSingleShot(true);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &PhoneDesk::look);
    // The claims of before the restart are gone with it.
    adopt(true);
    lookLater();
    connect(&board, &Board::noticeAdded, this, [this] {
        if (m_rules.phones != NoticeRules::Phones::Away)
            return;
        // Only reads: this can come in the middle of a transaction of whoever told it, and what is
        // due is decided after that.
        m_mustAdopt = true;
        guard([this] { adopt(); });
        lookLater();
    });
}

void PhoneDesk::setRules(const NoticeRules &rules)
{
    m_rules = rules;
    if (rules.phones == NoticeRules::Phones::Away)
        return;
    for (auto &[id, waiting] : m_waiting) {
        if (!waiting.goes)
            waiting.goes = true;
    }
    lookLater();
}

void PhoneDesk::claimed(qint64 notice, std::optional<std::chrono::milliseconds> idle)
{
    const auto it = m_waiting.find(notice);
    if (it == m_waiting.end())
        return;
    Waiting &waiting = it->second;
    const Time now = m_clock();
    // Too late, also when look() has not come yet: as for the other computers.
    if (waiting.goes || now >= waiting.due)
        return;
    if (!std::exchange(waiting.isClaimed, true))
        waiting.due = now + m_timing.gather;
    if (idle)
        waiting.lastInput = std::max(waiting.lastInput.value_or(Time::min()), now - *idle);
    lookLater();
}

void PhoneDesk::look()
{
    guard([this] {
        if (m_mustAdopt)
            adopt();
        const Time now = m_clock();
        QMap<qint64, bool> decided;
        for (auto &[id, waiting] : m_waiting) {
            if (!waiting.goes && now >= waiting.due) {
                // Once: if the database fails now, it stays at that.
                waiting.goes = !waiting.lastInput || now - *waiting.lastInput >= m_rules.awayAfter;
                waiting.lastInput.reset();
            }
            if (waiting.goes)
                decided.insert(id, *waiting.goes);
        }
        m_board.decidePhones(decided);
        std::erase_if(m_waiting,
                      [&decided](const auto &waiting) { return decided.contains(waiting.first); });
    });
    lookLater();
}

// Nothing of what fails is lost: look() tries again.
void PhoneDesk::guard(const std::function<void()> &work)
{
    m_hasFailed = false;
    try {
        work();
    } catch (const StoreError &error) {
        m_hasFailed = true;
        qWarning("cannot decide whether phones get a notice: %s", qPrintable(error.message()));
    }
}

// Takes the undecided notices of the board that it does not have yet.
void PhoneDesk::adopt(std::optional<bool> decided)
{
    const Time due = m_clock() + m_timing.firstClaim;
    const QList<qint64> undecided = m_board.undecidedForPhones();
    for (const qint64 id : undecided)
        m_waiting.try_emplace(id, Waiting{due, false, std::nullopt, decided});
    m_mustAdopt = false;
}

void PhoneDesk::lookLater()
{
    if (m_hasFailed) {
        m_timer.start(m_timing.again);
        return;
    }
    std::optional<Time> next;
    const Time now = m_clock();
    for (const auto &[id, waiting] : m_waiting) {
        const Time due = waiting.goes ? now : waiting.due;
        next = std::min(next.value_or(due), due);
    }
    if (next)
        m_timer.start(std::max(std::chrono::ceil<std::chrono::milliseconds>(*next - now), 0ms));
    else
        m_timer.stop();
}

} // namespace highraven
