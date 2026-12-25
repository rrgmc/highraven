#include "support/VirtualTime.h"

#include <QCoreApplication>
#include <QTimerEvent>

#include <algorithm>
#include <vector>

namespace highraven::testing
{

using namespace std::chrono_literals;

namespace
{

using Duration = QAbstractEventDispatcher::Duration;

constexpr Duration kLongestTurn = 10ms;
// Of what follows from one thing to the next at the same moment. A timer of 0 ms never ends it.
constexpr int kMostPasses = 100;

VirtualTime *installed = nullptr;

} // namespace

VirtualTime &VirtualTime::install(WindowEvents windowEvents)
{
    if (installed || QCoreApplication::instance())
        qFatal("the time of a test is installed once, before the application");
    installed = new VirtualTime(windowEvents);
    QCoreApplication::setEventDispatcher(installed); // the application deletes it
    TestClock::current = installed;
    SteadyClock::setSource([] { return installed->time(); });
    WallClock::setSource([] { return installed->wallTime(); });
    return *installed;
}

VirtualTime &VirtualTime::get()
{
    if (!installed)
        qFatal("the test has no time of its own: see support/VirtualTime.h");
    return *installed;
}

VirtualTime::VirtualTime(WindowEvents windowEvents)
    : m_system(systemDispatcher()),
      m_windowEvents(windowEvents),
      m_start(std::chrono::steady_clock::now().time_since_epoch()),
      m_wallStart(std::chrono::system_clock::now()),
      m_now(m_start.count())
{
    connect(m_system.get(), &QAbstractEventDispatcher::aboutToBlock, this,
            &QAbstractEventDispatcher::aboutToBlock);
    connect(m_system.get(), &QAbstractEventDispatcher::awake, this,
            &QAbstractEventDispatcher::awake);
}

VirtualTime::~VirtualTime()
{
    WallClock::setSource(nullptr);
    SteadyClock::setSource(nullptr);
    TestClock::current = nullptr;
    installed = nullptr;
}

SteadyClock::time_point VirtualTime::time() const
{
    return SteadyClock::time_point(
        std::chrono::duration_cast<SteadyClock::duration>(Duration(m_now.load())));
}

WallClock::time_point VirtualTime::wallTime() const
{
    const Duration elapsed = Duration(m_now.load()) - m_start;
    return m_wallStart + std::chrono::duration_cast<WallClock::duration>(elapsed);
}

void VirtualTime::advance(std::chrono::milliseconds by)
{
    const Duration end = Duration(m_now.load()) + by;
    for (;;) {
        handleAll();
        Duration next = end;
        for (const auto &[id, timer] : m_timers) {
            if (timer.due > Duration(m_now.load())) // not one of 0 ms, which is always due
                next = std::min(next, timer.due);
        }
        m_now = next.count();
        if (next >= end)
            break;
        fireDue();
    }
    handleAll();
}

void VirtualTime::handleAll()
{
    for (int pass = 0; pass < kMostPasses && processEvents(QEventLoop::AllEvents); ++pass)
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

void VirtualTime::handleNextEvents(Passing passing)
{
    const auto start = std::chrono::steady_clock::now();
    // With one ID for good: only QObject gives them back.
    if (m_wake == Qt::TimerId::Invalid)
        m_wake = m_system->registerTimer(kLongestTurn, Qt::PreciseTimer, this);
    else
        m_system->registerTimer(m_wake, kLongestTurn, Qt::PreciseTimer, this);
    processEvents(QEventLoop::AllEvents | QEventLoop::WaitForMoreEvents);
    m_system->unregisterTimer(m_wake);
    if (m_passes || passing == Passing::Always) {
        const Duration took = std::chrono::steady_clock::now() - start;
        m_now += std::min(took, kLongestTurn).count();
        fireDue();
    }
}

// Those that are due now, each once.
bool VirtualTime::fireDue()
{
    const Duration now(m_now.load());
    struct Due {
        Duration at;
        quint64 order;
        Qt::TimerId id;
        auto operator<=>(const Due &) const = default;
    };
    std::vector<Due> due;
    for (const auto &[id, timer] : m_timers) {
        if (timer.due <= now && !timer.isFiring)
            due.push_back({timer.due, timer.order, id});
    }
    std::ranges::sort(due);
    bool hasFired = false;
    for (const Due &one : due) {
        // One before it may have stopped it, or started it again.
        const auto it = m_timers.find(one.id);
        if (it == m_timers.end() || it->second.order != one.order || it->second.isFiring ||
            !it->second.object)
            continue;
        const quint64 order = ++m_order;
        it->second.due = now + it->second.interval;
        it->second.order = order;
        it->second.isFiring = true; // not again from an event loop inside of it
        QTimerEvent event(one.id);
        QCoreApplication::sendEvent(it->second.object, &event);
        hasFired = true;
        if (const auto after = m_timers.find(one.id);
            after != m_timers.end() && after->second.order == order)
            after->second.isFiring = false;
    }
    return hasFired;
}

bool VirtualTime::processEvents(QEventLoop::ProcessEventsFlags flags)
{
    bool handled = fireDue();
    if (m_windowEvents)
        handled = m_windowEvents(flags) || handled;
    if (handled)
        flags &= ~QEventLoop::ProcessEventsFlags(QEventLoop::WaitForMoreEvents);
    handled = m_system->processEvents(flags) || handled;
    if (m_windowEvents)
        handled = m_windowEvents(flags) || handled;
    return handled;
}

void VirtualTime::registerSocketNotifier(QSocketNotifier *notifier)
{
    m_system->registerSocketNotifier(notifier);
}

void VirtualTime::unregisterSocketNotifier(QSocketNotifier *notifier)
{
    m_system->unregisterSocketNotifier(notifier);
}

void VirtualTime::registerTimer(Qt::TimerId id, Duration interval, Qt::TimerType type,
                                QObject *object)
{
    m_timers.insert_or_assign(
        id, Timer{interval, Duration(m_now.load()) + interval, type, object, ++m_order});
    if (interval <= 0ns)
        m_system->wakeUp(); // it may be about to wait
}

bool VirtualTime::unregisterTimer(Qt::TimerId id)
{
    return m_timers.erase(id) > 0;
}

bool VirtualTime::unregisterTimers(QObject *object)
{
    return std::erase_if(m_timers,
                         [object](const auto &one) { return one.second.object == object; }) > 0;
}

QList<QAbstractEventDispatcher::TimerInfoV2> VirtualTime::timersForObject(QObject *object) const
{
    QList<TimerInfoV2> timers;
    for (const auto &[id, timer] : m_timers) {
        if (timer.object == object)
            timers.append({timer.interval, id, timer.type});
    }
    return timers;
}

QAbstractEventDispatcher::Duration VirtualTime::remainingTime(Qt::TimerId id) const
{
    const auto it = m_timers.find(id);
    return it == m_timers.end() ? Duration(-1)
                                : std::max(it->second.due - Duration(m_now.load()), Duration(0));
}

void VirtualTime::wakeUp()
{
    m_system->wakeUp();
}

void VirtualTime::interrupt()
{
    m_system->interrupt();
}

void VirtualTime::startingUp()
{
    m_system->startingUp();
}

void VirtualTime::closingDown()
{
    m_system->closingDown();
}

} // namespace highraven::testing
