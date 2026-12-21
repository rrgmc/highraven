// Hundreds of hooks at the same moment, while Reporter stops, starts again, is slow or is not
// there: every event must come out, once.
#include "handover/HookCopy.h"
#include "platform/core/InstanceLock.h"
#include "reporter/Endpoint.h"
#include "support/Wait.h"

#include <QDeadlineTimer>
#include <QHostAddress>
#include <QSet>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

#include <algorithm>
#include <numeric>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;

namespace
{

// All at once, against Reporter as it runs.
constexpr int kCrowd = 300;
// Where Reporter stops, is slow or is not there. Starting the hooks is most of the test's time:
// under load, 100 of them took up to 9 s.
constexpr int kHooks = 100;

// Every wait of the test ends by this, so that a test too slow says what was missing before ctest
// stops it without a word: ctest's limit for it (HIGHRAVEN_TEST_LIMIT, in seconds), less the time
// to give up. Not with QTRY_*: when one fails, Qt waits twice its time again, to tell how long it
// would have taken.
QDeadlineTimer testDeadline()
{
    bool given = false;
    const int limit = qEnvironmentVariableIntValue("HIGHRAVEN_TEST_LIMIT", &given);
    return QDeadlineTimer(std::chrono::seconds(given ? limit : 120) - 20s);
}

// Hands the requests on at once, and the answers only after `delay`.
class SlowAnswers : public QObject
{
public:
    SlowAnswers(quint16 target, std::chrono::milliseconds delay)
    {
        m_server.setListenBacklogSize(1024);
        m_server.setMaxPendingConnections(1024);
        if (!m_server.listen(QHostAddress::LocalHost))
            qFatal("cannot listen");
        connect(&m_server, &QTcpServer::newConnection, this, [this, target, delay] {
            while (QTcpSocket *hook = m_server.nextPendingConnection())
                join(hook, target, delay);
        });
    }
    quint16 port() const { return m_server.serverPort(); }

private:
    void join(QTcpSocket *hook, quint16 target, std::chrono::milliseconds delay)
    {
        auto *reporter = new QTcpSocket(hook);
        reporter->connectToHost(QHostAddress::LocalHost, target);
        const auto pass = [hook, reporter] { reporter->write(hook->readAll()); };
        connect(hook, &QTcpSocket::readyRead, reporter, pass);
        connect(reporter, &QTcpSocket::readyRead, hook, [hook, reporter, delay] {
            QTimer::singleShot(delay, hook, [hook, answer = reporter->readAll()] {
                hook->write(answer);
                hook->disconnectFromHost();
            });
        });
        // Not when the hook goes: what it sent is on its way.
        connect(reporter, &QTcpSocket::disconnected, hook,
                [hook, delay] { QTimer::singleShot(2 * delay, hook, &QObject::deleteLater); });
        pass();
    }

    QTcpServer m_server;
};

} // namespace

// The hooks of `crowd`, started and let go.
#define RELEASE(crowd)                                                                             \
    do {                                                                                           \
        QString why;                                                                               \
        QVERIFY2((crowd).start(&why), qPrintable(why));                                            \
        QVERIFY2((crowd).release(&why), qPrintable(why));                                          \
    } while (false)

// Until all hooks of `crowd` have ended, each as it must.
#define WAIT_FOR_ALL(crowd)                                                                        \
    do {                                                                                           \
        QString why;                                                                               \
        QVERIFY2((crowd).wait(m_deadline, &why), qPrintable(why));                                 \
    } while (false)

class NothingLostTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void whileItRuns();
    void whileItStopsAndStarts();
    void whileItIsNotThere();
    void whileItIsSlow();
    void whileItsOwnerIsBusy();

private:
    void startIntake();
    std::chrono::milliseconds timeLeft() const;
    bool waitForEvents(qsizetype count);
    void checkAllCameOnce(int count);
    QString whatCame(int count) const;

    const QDeadlineTimer m_deadline = testDeadline();
    std::unique_ptr<HookCopy> m_copy;
    std::unique_ptr<RecordingSink> m_sink;
    std::unique_ptr<InstanceLock> m_lock; // held as by a running Reporter
    std::unique_ptr<Intake> m_intake;
};

void NothingLostTest::init()
{
    if (m_deadline.hasExpired())
        QFAIL("no time left: the functions before took all of it");
    m_intake.reset();
    m_sink = std::make_unique<RecordingSink>();
    m_lock.reset();
    m_copy = std::make_unique<HookCopy>();
}

void NothingLostTest::startIntake()
{
    m_lock = std::make_unique<InstanceLock>(m_copy->paths(), App::Reporter);
    QCOMPARE(m_lock->take(), InstanceLock::Result::Taken);
    m_intake =
        std::make_unique<Intake>(m_copy->paths(), *m_sink, Intake::Options{.spoolInterval = 200ms});
    m_sink->intake = m_intake.get();
    QString error;
    QVERIFY2(m_intake->start(&error), qPrintable(error));
}

std::chrono::milliseconds NothingLostTest::timeLeft() const
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        m_deadline.remainingTimeAsDuration());
}

bool NothingLostTest::waitForEvents(qsizetype count)
{
    return waitUntil([&] { return m_sink->events.size() >= count; }, timeLeft());
}

// Of events 0 to `count`, how many came, which did not and which came twice, and what the spool
// still holds.
QString NothingLostTest::whatCame(int count) const
{
    QList<int> numbers = m_sink->numbers();
    std::sort(numbers.begin(), numbers.end());
    QStringList missing, twice;
    for (int number = 0; number < count; ++number) {
        const auto [first, last] = std::equal_range(numbers.cbegin(), numbers.cend(), number);
        if (first == last)
            missing << QString::number(number);
        else if (last - first > 1)
            twice << QString::number(number);
    }
    const auto some = [](const QStringList &list) {
        return list.size() <= 20 ? list.join(u' ')
                                 : list.first(20).join(u' ') + QStringLiteral(" ...");
    };
    return QStringLiteral("%1 of %2 events came; missing (%3): %4; twice (%5): %6; %7 in the spool")
        .arg(m_sink->events.size())
        .arg(count)
        .arg(missing.size())
        .arg(some(missing))
        .arg(twice.size())
        .arg(some(twice))
        .arg(m_copy->spoolFiles().size());
}

void NothingLostTest::checkAllCameOnce(int count)
{
    const bool came =
        waitUntil([&] { return m_sink->events.size() >= count && m_copy->spoolFiles().isEmpty(); },
                  timeLeft());
    QVERIFY2(came, qPrintable(whatCame(count)));
    QTest::qWait(500); // two more looks at the spool, for one that comes twice
    QList<int> numbers = m_sink->numbers();
    std::sort(numbers.begin(), numbers.end());
    QList<int> expected(count);
    std::iota(expected.begin(), expected.end(), 0);
    QVERIFY2(numbers == expected, qPrintable(whatCame(count)));
}

void NothingLostTest::whileItRuns()
{
    startIntake();
    HookCrowd crowd(*m_copy, 0, kCrowd);
    RELEASE(crowd);
    WAIT_FOR_ALL(crowd);
    checkAllCameOnce(kCrowd);
}

void NothingLostTest::whileItStopsAndStarts()
{
    startIntake();
    for (int wave = 0; wave < 3; ++wave) {
        HookCrowd crowd(*m_copy, wave * kHooks, kHooks, 5000);
        RELEASE(crowd);
        // In the middle of them.
        QVERIFY2(waitForEvents(m_sink->events.size() + kHooks / 10),
                 qPrintable(QStringLiteral("wave %1: %2").arg(wave).arg(whatCame(3 * kHooks))));
        m_intake->stopTaking(wave == 1 ? Intake::Stop::OnPurpose : Intake::Stop::Ending);
        m_intake->stop();
        m_intake.reset();
        m_lock.reset();
        if (wave == 2) // and once with nobody there until all have ended
            WAIT_FOR_ALL(crowd);
        startIntake();
        WAIT_FOR_ALL(crowd);
    }
    checkAllCameOnce(3 * kHooks);
}

void NothingLostTest::whileItIsNotThere()
{
    HookCrowd crowd(*m_copy, 0, kHooks);
    RELEASE(crowd);
    WAIT_FOR_ALL(crowd);
    QCOMPARE(m_copy->spoolFiles().size(), kHooks);
    startIntake();
    checkAllCameOnce(kHooks);
    // In the order in which the hooks started.
    QVERIFY(std::is_sorted(m_sink->events.cbegin(), m_sink->events.cend(),
                           [](const HandOver &a, const HandOver &b) { return a.at < b.at; }));
}

// The event arrives, but its hook gives up before the answer and spools it as well.
void NothingLostTest::whileItIsSlow()
{
    startIntake();
    const SlowAnswers slow(m_intake->port(), 300ms);
    QString error;
    QVERIFY(Endpoint(m_copy->paths()).announce(slow.port(), &error));
    HookCrowd crowd(*m_copy, 0, kHooks);
    RELEASE(crowd);
    WAIT_FOR_ALL(crowd);
    checkAllCameOnce(kHooks);
}

// Reporter's own thread does not even look, and the hooks still get their answers.
void NothingLostTest::whileItsOwnerIsBusy()
{
    startIntake();
    HookCrowd crowd(*m_copy, 0, kCrowd / 10);
    RELEASE(crowd);
    QTest::qSleep(1000); // no event loop, so nothing reaches the sink
    QCOMPARE(m_sink->events.size(), 0);
    WAIT_FOR_ALL(crowd);
    checkAllCameOnce(kCrowd / 10);
}

QTEST_GUILESS_MAIN(NothingLostTest)
#include "tst_nothinglost.moc"
