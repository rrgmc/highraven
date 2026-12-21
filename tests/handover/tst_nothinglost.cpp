// Hundreds of hooks at the same moment, while Reporter stops, starts again, is slow or is not
// there: every event must come out, once.
#include "handover/HookCopy.h"
#include "platform/core/InstanceLock.h"
#include "reporter/Endpoint.h"
#include "support/Wait.h"

#include <QHostAddress>
#include <QSet>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

#include <algorithm>
#include <numeric>

using namespace highraven;
using namespace std::chrono_literals;

namespace
{

constexpr int kHooks = 300;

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
    void checkAllCameOnce(int count);

    std::unique_ptr<HookCopy> m_copy;
    std::unique_ptr<RecordingSink> m_sink;
    std::unique_ptr<InstanceLock> m_lock; // held as by a running Reporter
    std::unique_ptr<Intake> m_intake;
};

void NothingLostTest::init()
{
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

void NothingLostTest::checkAllCameOnce(int count)
{
    QTRY_VERIFY_WITH_TIMEOUT(m_sink->events.size() >= count && m_copy->spoolFiles().isEmpty(),
                             60000);
    QTest::qWait(500); // two more looks at the spool, for one that comes twice
    QList<int> numbers = m_sink->numbers();
    std::sort(numbers.begin(), numbers.end());
    QList<int> expected(count);
    std::iota(expected.begin(), expected.end(), 0);
    QCOMPARE(numbers, expected);
}

void NothingLostTest::whileItRuns()
{
    startIntake();
    HookCrowd crowd(*m_copy, 0, kHooks);
    QVERIFY(crowd.start());
    crowd.release();
    QVERIFY(crowd.wait());
    checkAllCameOnce(kHooks);
}

void NothingLostTest::whileItStopsAndStarts()
{
    startIntake();
    for (int wave = 0; wave < 3; ++wave) {
        HookCrowd crowd(*m_copy, wave * kHooks, kHooks, 5000);
        QVERIFY(crowd.start());
        crowd.release();
        // In the middle of them.
        const qsizetype some = m_sink->events.size() + kHooks / 10;
        QTRY_VERIFY_WITH_TIMEOUT(m_sink->events.size() >= some, 60000);
        m_intake->stopTaking(wave == 1 ? Intake::Stop::OnPurpose : Intake::Stop::Ending);
        m_intake->stop();
        m_intake.reset();
        m_lock.reset();
        if (wave == 2) // and once with nobody there until all have ended
            QVERIFY(crowd.wait());
        startIntake();
        QVERIFY(crowd.wait());
    }
    checkAllCameOnce(3 * kHooks);
}

void NothingLostTest::whileItIsNotThere()
{
    HookCrowd crowd(*m_copy, 0, kHooks);
    QVERIFY(crowd.start());
    crowd.release();
    QVERIFY(crowd.wait());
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
    QVERIFY(crowd.start());
    crowd.release();
    QVERIFY(crowd.wait());
    checkAllCameOnce(kHooks);
}

// Reporter's own thread does not even look, and the hooks still get their answers.
void NothingLostTest::whileItsOwnerIsBusy()
{
    startIntake();
    HookCrowd crowd(*m_copy, 0, kHooks / 10);
    QVERIFY(crowd.start());
    crowd.release();
    QTest::qSleep(1000); // no event loop, so nothing reaches the sink
    QCOMPARE(m_sink->events.size(), 0);
    QVERIFY(crowd.wait());
    checkAllCameOnce(kHooks / 10);
}

QTEST_GUILESS_MAIN(NothingLostTest)
#include "tst_nothinglost.moc"
