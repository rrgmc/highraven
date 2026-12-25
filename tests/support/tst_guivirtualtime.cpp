#include "platform/core/SteadyClock.h"
#include "platform/core/WallClock.h"
#include "support/VirtualTime.h"
#include "support/Wait.h"
#include "ui/data/CollectorData.h"

#include <QBasicTimer>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPaintEvent>
#include <QPushButton>
#include <QTimer>
#include <QTimerEvent>
#include <QWidget>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;

namespace
{

class PaintWidget : public QWidget
{
public:
    explicit PaintWidget(QWidget *parent = nullptr) : QWidget(parent) {}

    void startPulse(std::chrono::milliseconds interval)
    {
        m_interval = interval;
        m_timer.start(interval, this);
    }

    void startChainedPulse(std::chrono::milliseconds interval)
    {
        m_chained = true;
        m_interval = interval;
        m_timer.start(interval, this);
    }

    int paints = 0;
    int ticks = 0;

protected:
    void paintEvent(QPaintEvent *event) override
    {
        ++paints;
        QWidget::paintEvent(event);
        if (m_chained && !m_timer.isActive())
            m_timer.start(m_interval, this);
    }

    void timerEvent(QTimerEvent *event) override
    {
        if (event->timerId() == m_timer.timerId()) {
            ++ticks;
            if (m_chained)
                m_timer.stop();
            update();
            return;
        }
        QWidget::timerEvent(event);
    }

private:
    QBasicTimer m_timer;
    std::chrono::milliseconds m_interval{0};
    bool m_chained = false;
};

} // namespace

// VirtualTime with QApplication and widgets under QT_QPA_PLATFORM=offscreen.
class GuiVirtualTimeTest : public QObject
{
    Q_OBJECT

public:
    static void initMain() { VirtualTime::installForGui(); }

private slots:
    void cleanup() { m_time.passWhileWaiting(false); }

    void showsAndExposesWindow()
    {
        PaintWidget widget;
        widget.resize(200, 120);
        widget.show();
        QVERIFY(waitForWindowExposed(&widget));
        QVERIFY(widget.isVisible());
        QVERIFY(widget.paints >= 1);
    }

    void advancesTimersAndClocksInstantly()
    {
        int timerFired = 0;
        QTimer timer;
        connect(&timer, &QTimer::timeout, this, [&] { ++timerFired; });
        timer.start(10s);

        PaintWidget widget;
        widget.resize(100, 100);
        widget.show();
        QVERIFY(waitForWindowExposed(&widget));
        widget.startPulse(15s);

        const SteadyClock::time_point steadyStart = SteadyClock::now();
        const WallClock::time_point wallStart = WallClock::now();
        const Time dataStart = currentTime();

        QElapsedTimer realClock;
        realClock.start();
        m_time.advance(60s);
        const qint64 realElapsedMs = realClock.elapsed();

        QCOMPARE(timerFired, 6);
        QCOMPARE(widget.ticks, 4);
        QVERIFY(SteadyClock::now() - steadyStart == 60s);
        QVERIFY(WallClock::now() - wallStart == 60s);
        QCOMPARE(currentTime() - dataStart, 60s);
        QVERIFY2(realElapsedMs < 50,
                 qPrintable(QStringLiteral("60s virtual took %1 ms real").arg(realElapsedMs)));
    }

    void chainedTimerAndPaintWork()
    {
        PaintWidget widget;
        widget.resize(120, 80);
        widget.show();
        QVERIFY(waitForWindowExposed(&widget));
        const int beforePaints = widget.paints;
        widget.startChainedPulse(80ms);

        // Mirrors BusyDots: timer stops and calls update(), then paintEvent() re-arms it.
        m_time.advance(400ms);
        QCOMPARE(widget.ticks, 5);
        QVERIFY(widget.paints >= beforePaints + 5);
    }

    void updateAndPaintWork()
    {
        PaintWidget widget;
        widget.resize(160, 100);
        widget.show();
        QVERIFY(waitForWindowExposed(&widget));
        const int before = widget.paints;

        widget.update();
        QTRY_VERIFY(widget.paints > before);
    }

    void mouseAndKeyEventsWork()
    {
        QPushButton button(QStringLiteral("Press"));
        button.resize(120, 40);
        button.show();
        QVERIFY(waitForWindowExposed(&button));
        int clicks = 0;
        connect(&button, &QPushButton::clicked, this, [&] { ++clicks; });
        QTest::mouseClick(&button, Qt::LeftButton);
        QCOMPARE(clicks, 1);

        QLineEdit edit;
        edit.resize(160, 32);
        edit.show();
        QVERIFY(waitForWindowExposed(&edit));
        edit.setFocus();
        QTest::keyClicks(&edit, QStringLiteral("hello"));
        QCOMPARE(edit.text(), QStringLiteral("hello"));
    }

private:
    VirtualTime &m_time = VirtualTime::get();
};

QTEST_MAIN(GuiVirtualTimeTest)
#include "tst_guivirtualtime.moc"
