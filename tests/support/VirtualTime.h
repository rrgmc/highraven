#pragma once

#include "support/TestClock.h"

#include <QAbstractEventDispatcher>
#include <QPointer>

#include <atomic>
#include <chrono>
#include <map>
#include <memory>

namespace highraven::testing
{

// Time that the test moves, for the QTimers of the main thread and for SteadyClock. A slow machine
// then cannot make a limit of the product run out, and a test of a long pause takes no time.
//
// It stands still, also in QTRY_* and the other waits of Wait.h, until advance() moves it. For code
// that asks again and again, passWhileWaiting() lets it pass in these waits: each turn of the event
// loop counts for as long as it took, but for 10 ms at most. So it is never faster than the
// system's, and a slow step, or a moment in which the system runs something else, uses up no limit.
//
// Sockets, posted events and processes work as always, in the system's time: after advance(), wait
// with QTRY_* for what they bring. The rest goes by the system's clock too: QElapsedTimer,
// QDeadlineTimer, QDateTime, the timers of other threads, those inside of Qt's HTTP client, and
// QTest::qWait(), in which no time of the test passes. Not for a test with windows.
//
// The test class installs it, as Qt takes it only before there is an application:
//     static void initMain() { VirtualTime::install(); }
class VirtualTime final : public QAbstractEventDispatcherV2, public TestClock
{
    Q_OBJECT

public:
    static VirtualTime &install();
    static VirtualTime &get();
    ~VirtualTime() override;

    // Goes from timer to timer, in their order, and handles what has come at each.
    void advance(std::chrono::milliseconds by);
    void passWhileWaiting(bool passes = true) { m_passes = passes; }

    SteadyClock::time_point time() const override;
    void handleNextEvents(Passing passing) override;

    bool processEvents(QEventLoop::ProcessEventsFlags flags) override;
    void registerSocketNotifier(QSocketNotifier *notifier) override;
    void unregisterSocketNotifier(QSocketNotifier *notifier) override;
    void registerTimer(Qt::TimerId id, Duration interval, Qt::TimerType type,
                       QObject *object) override;
    bool unregisterTimer(Qt::TimerId id) override;
    bool unregisterTimers(QObject *object) override;
    QList<TimerInfoV2> timersForObject(QObject *object) const override;
    Duration remainingTime(Qt::TimerId id) const override;
    void wakeUp() override;
    void interrupt() override;
    void startingUp() override;
    void closingDown() override;

private:
    struct Timer {
        Duration interval;
        Duration due;
        Qt::TimerType type;
        QPointer<QObject> object;
        quint64 order; // of those that are due at once
        bool isFiring = false;
    };

    VirtualTime();
    bool fireDue();
    void handleAll();

    // The system's own, for all but the timers.
    const std::unique_ptr<QAbstractEventDispatcher> m_system;
    const Duration m_start;
    std::atomic<Duration::rep> m_now; // other threads may ask for it
    std::map<Qt::TimerId, Timer> m_timers;
    quint64 m_order = 0;
    Qt::TimerId m_wake = Qt::TimerId::Invalid; // of the system's
    bool m_passes = false;
};

// One per system: what QCoreApplication would use, in a program without windows.
std::unique_ptr<QAbstractEventDispatcher> systemDispatcher();

} // namespace highraven::testing
