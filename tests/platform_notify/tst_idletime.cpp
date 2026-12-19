#include "platform/notify/IdleTime.h"

#include <QElapsedTimer>
#include <QTest>

using namespace highraven;

class IdleTimeTest : public QObject
{
    Q_OBJECT

private slots:
    void countsTicks_data();
    void countsTicks();
    void asksTheSystem();
};

void IdleTimeTest::countsTicks_data()
{
    QTest::addColumn<quint32>("last");
    QTest::addColumn<quint32>("now");
    QTest::addColumn<qint64>("since");
    QTest::newRow("just now") << 5000U << 5000U << qint64(0);
    QTest::newRow("some time ago") << 5000U << 65000U << qint64(60000);
    QTest::newRow("the clock started again") << 0xFFFF'FF00U << 0x0000'0100U << qint64(0x200);
    QTest::newRow("just as it started again") << 0xFFFF'FFFFU << 0U << qint64(1);
    QTest::newRow("a month") << 0U << 2'592'000'000U << qint64(2'592'000'000);
    QTest::newRow("a little ahead") << 5016U << 5000U << qint64(0);
}

void IdleTimeTest::countsTicks()
{
    QFETCH(const quint32, last);
    QFETCH(const quint32, now);
    QFETCH(const qint64, since);
    QCOMPARE(qint64(sinceTick(last, now).count()), since);
}

// The number depends on the user, but an answer has to come, also where there is no desktop.
void IdleTimeTest::asksTheSystem()
{
    QElapsedTimer time;
    time.start();
    const auto idle = systemIdleTime();
    QVERIFY(!idle || idle->count() >= 0);
    QVERIFY(time.elapsed() < 5000);
}

QTEST_GUILESS_MAIN(IdleTimeTest)
#include "tst_idletime.moc"
