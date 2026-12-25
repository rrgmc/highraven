#pragma once

#include "support/TestClock.h"
#include "support/TestLimits.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEvent>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>

#include <chrono>

#ifdef QT_WIDGETS_LIB
#include <QApplication>
#include <QMetaObject>
#include <QPointer>
#include <QWidget>

#include <concepts>
#include <functional>
#endif

// Include this in place of <QTest> in a test that waits, above its first QTRY_*: a file that
// includes it too late still compiles, and waits in Qt's way.
//
// Every wait for a condition, the QTRY_* macros included, has the limits of support/TestLimits.h:
// at least kWaitFloor whatever limit the test wrote, and never past the test's deadline. When one
// fails it says so at once: Qt's macros wait twice their time again, to tell how long it would have
// taken, and a test whose waits are long is then stopped by ctest without a word.
//
// Qt's QTRY_* macros also sleep for 10 ms after each pass of the event loop, and look at their
// condition every 50 ms. With both ends of a connection in this thread, every step of it waits for
// such a sleep, and a connection that takes 50 ms takes 400. Here an event is handled as soon as it
// comes, and the condition is looked at after each pass.
namespace highraven::testing
{

// Waits for events, for 10 ms at most, as not every condition changes with an event of this thread.
inline void handleNextEvents()
{
    if (TestClock::current) {
        TestClock::current->handleNextEvents(TestClock::Passing::AsSet);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        return;
    }
    QTimer wake;
    wake.setTimerType(Qt::PreciseTimer);
    wake.setSingleShot(true);
    wake.start(10);
    QCoreApplication::processEvents(QEventLoop::AllEvents | QEventLoop::WaitForMoreEvents);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

// Until `condition` holds, as QTest::qWaitFor(), with the limit that waitLimit() makes of `asked`.
// False when it did not, after a warning if the deadline ended the wait.
template <typename Condition>
[[nodiscard]] bool waitUntil(Condition condition, std::chrono::milliseconds asked = {})
{
    const std::chrono::milliseconds limit = waitLimit(asked);
    QElapsedTimer clock;
    clock.start();
    while (!condition()) {
        if (clock.durationElapsed() >= limit) {
            if (isPastTheDeadline())
                sayWaitFailed("a condition", limit);
            return false;
        }
        handleNextEvents();
    }
    return true;
}
template <typename Condition>
[[nodiscard]] bool waitUntil(Condition condition, int askedMs)
{
    return waitUntil(condition, std::chrono::milliseconds(askedMs));
}

// Until `spy` has one more signal, as QSignalSpy::wait(), with the limits of waitUntil().
[[nodiscard]] inline bool waitForSignal(QSignalSpy &spy, std::chrono::milliseconds asked = {})
{
    const qsizetype before = spy.size();
    return waitUntil([&spy, before] { return spy.size() > before; }, asked);
}

// To see that nothing happens: whether `condition` stays false for the whole of `time`, which no
// floor or deadline changes. With a time of the test's own (VirtualTime.h) it is that one which
// passes, with many turns of the event loop in it however slow the machine is.
template <typename Condition>
[[nodiscard]] bool staysFalse(Condition condition, std::chrono::milliseconds time)
{
    if (TestClock *own = TestClock::current) {
        const SteadyClock::time_point end = own->time() + time;
        while (!condition()) {
            if (own->time() >= end)
                return true;
            if (isPastTheDeadline()) {
                sayWaitFailed("the test's time to pass", time);
                return false;
            }
            own->handleNextEvents(TestClock::Passing::Always);
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        }
        return false;
    }
    QElapsedTimer clock;
    clock.start();
    while (!condition()) {
        if (clock.durationElapsed() >= time)
            return true;
        handleNextEvents();
    }
    return false;
}

// Handles events for `time`, as QTest::qWait() but at once as they come.
inline void handleEventsFor(std::chrono::milliseconds time)
{
    (void)staysFalse([] { return false; }, time);
}

#ifdef QT_WIDGETS_LIB
// Waits until `widget` is exposed, using waitLimitMs() instead of Qt's 5 s default.
[[nodiscard]] inline bool waitForWindowExposed(QWidget *widget,
                                               std::chrono::milliseconds asked = {})
{
    const int ms = waitLimitMs(asked);
    if (QTest::qWaitForWindowExposed(widget, ms))
        return true;
    if (isPastTheDeadline())
        sayWaitFailed("window exposed", std::chrono::milliseconds(ms));
    return false;
}

// Waits until `widget` is active, using waitLimitMs() instead of Qt's 5 s default.
[[nodiscard]] inline bool waitForWindowActive(QWidget *widget,
                                              std::chrono::milliseconds asked = {})
{
    const int ms = waitLimitMs(asked);
    if (QTest::qWaitForWindowActive(widget, ms))
        return true;
    if (isPastTheDeadline())
        sayWaitFailed("window active", std::chrono::milliseconds(ms));
    return false;
}

namespace detail
{
class DialogWatcher : public QObject
{
public:
    using Match = std::function<bool(QWidget *)>;
    using Action = std::function<void(QWidget *)>;

    DialogWatcher(Match match, Action action, std::chrono::milliseconds asked)
        : QObject(qApp),
          m_match(std::move(match)),
          m_action(std::move(action)),
          m_limit(waitLimit(asked)),
          m_timeout(this)
    {
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (widget->isVisible() && m_match(widget)) {
                dispatch(widget);
                return;
            }
        }
        qApp->installEventFilter(this);
        m_timeout.setSingleShot(true);
        QObject::connect(&m_timeout, &QTimer::timeout, this, [this] {
            if (m_triggered)
                return;
            m_triggered = true;
            qApp->removeEventFilter(this);
            sayWaitFailed("dialog to show", m_limit);
            deleteLater();
        });
        m_timeout.start(waitLimitMs(asked));
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (m_triggered || event->type() != QEvent::Show)
            return false;
        auto *widget = qobject_cast<QWidget *>(watched);
        if (!widget || !widget->isWindow() || !m_match(widget))
            return false;
        dispatch(widget);
        return false;
    }

private:
    void dispatch(QWidget *widget)
    {
        m_triggered = true;
        m_timeout.stop();
        qApp->removeEventFilter(this);
        const QPointer<QWidget> guard(widget);
        Action action = std::move(m_action);
        QMetaObject::invokeMethod(
            qApp,
            [guard, action = std::move(action)]() mutable {
                if (guard)
                    action(guard.data());
            },
            Qt::QueuedConnection);
        deleteLater();
    }

    Match m_match;
    Action m_action;
    std::chrono::milliseconds m_limit;
    QTimer m_timeout;
    bool m_triggered = false;
};
} // namespace detail

// Runs `does` on the next top-level widget matching `match` once it is shown (or on the next
// event-loop turn if already visible), with a scaled timeout from TestLimits.h.
template <std::predicate<QWidget *> Match, typename Does>
void onDialogShown(Match match, Does does, std::chrono::milliseconds asked = {})
{
    new detail::DialogWatcher(std::move(match), std::move(does), asked);
}

template <typename Does>
void onDialogShown(const QString &name, Does does, std::chrono::milliseconds asked = {})
{
    onDialogShown([name](QWidget *widget) { return widget->objectName() == name; }, std::move(does),
                  asked);
}
#endif

} // namespace highraven::testing

// The macros that all of Qt's QTRY_* expand to (6.10.3). Should another version of Qt call them
// something else, these would no longer be used, and that has to be seen.
#if !defined(QTRY_IMPL) || !defined(QTRY_LOOP_IMPL)
#error "Qt Test no longer has QTRY_IMPL and QTRY_LOOP_IMPL: see support/Wait.h"
#endif

// The loop. It leaves qt_test_i: the milliseconds that it took.
#undef QTRY_LOOP_IMPL
#define QTRY_LOOP_IMPL(expr, timeoutValue, step)                                                   \
    if (!(expr)) {                                                                                 \
        QTest::qWait(0);                                                                           \
    }                                                                                              \
    const std::chrono::milliseconds timeoutValueMs(timeoutValue);                                  \
    Q_UNUSED(step)                                                                                 \
    auto qt_test_i = std::chrono::milliseconds(0);                                                 \
    QElapsedTimer qt_test_clock;                                                                   \
    qt_test_clock.start();                                                                         \
    for (; qt_test_i < timeoutValueMs &&                                                           \
           !(QTest::runningTest() && QTest::currentTestResolved()) && !(expr);                     \
         qt_test_i = std::chrono::milliseconds(qt_test_clock.elapsed())) {                         \
        highraven::testing::handleNextEvents();                                                    \
    }

// The limit as waitLimit() makes it, and no second wait after it. The QVERIFY or QCOMPARE that
// follows fails with the values.
#undef QTRY_IMPL
#define QTRY_IMPL(expr, timeoutAsGiven)                                                            \
    const auto qt_test_timeoutAsMs =                                                               \
        highraven::testing::waitLimit(std::chrono::milliseconds{timeoutAsGiven});                  \
    QTRY_LOOP_IMPL(expr, qt_test_timeoutAsMs, 0)                                                   \
    if (!(QTest::runningTest() && QTest::currentTestResolved()) && !(expr))                        \
        highraven::testing::sayWaitFailed(#expr, qt_test_i);
