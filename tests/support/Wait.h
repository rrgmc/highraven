#pragma once

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEvent>
#include <QTest>
#include <QTimer>

#include <chrono>

// Include this in place of <QTest> in a test that waits for a connection in its own process.
//
// Qt's QTRY_* macros sleep for 10 ms after each pass of the event loop, and look at their condition
// every 50 ms. With both ends of a connection in this thread, every step of it waits for such a
// sleep, and a connection that takes 50 ms takes 400. Here an event is handled as soon as it comes,
// and the condition is looked at after each pass.
namespace highraven::testing
{

// Waits for events, for 10 ms at most, as not every condition changes with an event of this thread.
inline void handleNextEvents()
{
    QTimer wake;
    wake.setTimerType(Qt::PreciseTimer);
    wake.setSingleShot(true);
    wake.start(10);
    QCoreApplication::processEvents(QEventLoop::AllEvents | QEventLoop::WaitForMoreEvents);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

// As QTest::qWaitFor().
template <typename Condition>
[[nodiscard]] bool waitUntil(Condition condition, std::chrono::milliseconds limit)
{
    QElapsedTimer clock;
    clock.start();
    while (!condition()) {
        if (clock.durationElapsed() >= limit)
            return false;
        handleNextEvents();
    }
    return true;
}

} // namespace highraven::testing

// The loop in all of Qt's QTRY_* macros (6.10.3). Should another version of Qt call it something
// else, they wait in Qt's way again. They read qt_test_i afterwards: the milliseconds it took.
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
