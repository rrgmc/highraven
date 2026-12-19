#include "platform/core/ServiceStates.h"

#include <QList>
#include <QTest>

#include <thread>

using namespace highraven;
using State = ServiceStates::State;

class ServiceStatesTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void goesThroughItsLife();
    void countsUpWhileItStartsAndStops();
    void stopsCountingWhenItHangs();
    void stopsOnce();
    void doesNotStopBeforeItRuns();
    void tellsWhyItCouldNotStart();
    void saysNothingAfterTheEnd();
    void takesCallsFromSeveralThreads();

private:
    QList<ServiceStates::Report> m_sent;
    std::unique_ptr<ServiceStates> m_states;
};

void ServiceStatesTest::init()
{
    m_sent.clear();
    m_states = std::make_unique<ServiceStates>(
        [this](const ServiceStates::Report &report) { m_sent.append(report); });
}

void ServiceStatesTest::goesThroughItsLife()
{
    m_states->starting();
    m_states->running();
    QVERIFY(m_states->stopping());
    m_states->stopped(0);

    QCOMPARE(m_sent.size(), 4);
    const State states[] = {State::Starting, State::Running, State::Stopping, State::Stopped};
    for (int i = 0; i < 4; ++i) {
        QCOMPARE(m_sent[i].state, states[i]);
        QCOMPARE(m_sent[i].takesStop, states[i] == State::Running);
        QCOMPARE(m_sent[i].exitCode, 0u);
        // Windows wants a time only for what is not finished.
        const bool isPending = states[i] == State::Starting || states[i] == State::Stopping;
        QCOMPARE(m_sent[i].wait.count() > 0, isPending);
        QCOMPARE(m_sent[i].checkPoint > 0, isPending);
    }
}

void ServiceStatesTest::countsUpWhileItStartsAndStops()
{
    m_states->beat(); // before anything
    QVERIFY(m_sent.isEmpty());
    m_states->starting();
    m_states->beat();
    m_states->beat();
    QCOMPARE(m_sent.last().checkPoint, 3u);
    m_states->running();
    m_states->beat();
    QCOMPARE(m_sent.size(), 4); // a running one has nothing to say
    m_states->stopping();
    QCOMPARE(m_sent.last().checkPoint, 1u);
    m_states->beat();
    QCOMPARE(m_sent.last().checkPoint, 2u);
    QCOMPARE(m_sent.last().state, State::Stopping);
    QVERIFY(m_sent.last().wait > ServiceStates::kBeatEvery);
}

void ServiceStatesTest::stopsCountingWhenItHangs()
{
    m_states->starting();
    m_states->running();
    m_states->stopping();
    for (int i = 0; i < 1000; ++i)
        m_states->beat();
    QCOMPARE(m_sent.last().checkPoint * ServiceStates::kBeatEvery, ServiceStates::kLongestStop);
}

void ServiceStatesTest::stopsOnce()
{
    m_states->starting();
    m_states->running();
    QVERIFY(m_states->stopping());
    QVERIFY(!m_states->stopping()); // the shutdown after the notice of it
    QCOMPARE(m_sent.size(), 3);
}

void ServiceStatesTest::doesNotStopBeforeItRuns()
{
    QVERIFY(!m_states->stopping());
    m_states->starting();
    QVERIFY(!m_states->stopping());
    QCOMPARE(m_sent.size(), 1);
}

void ServiceStatesTest::tellsWhyItCouldNotStart()
{
    m_states->starting();
    m_states->stopped(2);
    QCOMPARE(m_sent.last().state, State::Stopped);
    QCOMPARE(m_sent.last().exitCode, 2u);
}

void ServiceStatesTest::saysNothingAfterTheEnd()
{
    m_states->starting();
    m_states->stopped(1);
    m_states->beat();
    m_states->running();
    m_states->starting();
    m_states->stopped(0);
    QVERIFY(!m_states->stopping());
    QCOMPARE(m_sent.size(), 2); // Windows may end the process from here on
}

void ServiceStatesTest::takesCallsFromSeveralThreads()
{
    std::thread beats([this] {
        for (int i = 0; i < 2000; ++i)
            m_states->beat();
    });
    m_states->starting();
    m_states->running();
    std::thread control([this] { m_states->stopping(); });
    control.join();
    m_states->stopped(0);
    beats.join();
    QCOMPARE(m_sent.last().state, State::Stopped);
}

QTEST_GUILESS_MAIN(ServiceStatesTest)
#include "tst_servicestates.moc"
