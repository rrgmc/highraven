// What one program asks of another: the channel of Reporter and the collector, taking over, the
// autostart command, a session's address, and opening the UI.
#include "platform/channel/AutostartCommand.h"
#include "platform/channel/ProgramChannel.h"
#include "platform/channel/SessionLink.h"
#include "platform/channel/TakeOver.h"
#include "platform/channel/UiChannel.h"
#include "platform/channel/UiOpener.h"
#include "support/Wait.h"

#include <QSignalSpy>
#include <QTemporaryDir>

#include <atomic>
#include <future>

using namespace highraven;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// A program that runs: holds the lock and answers, in the test's thread.
class Running
{
public:
    Running(const AppPaths &paths, App app, bool tray)
        : m_lock(paths, app),
          m_channel(paths, app,
                    [this, tray](const QJsonObject &request, const ProgramChannel::Answer &done) {
                        const QString action = request.value("do"_L1).toString();
                        asked << action;
                        done({{"ok"_L1, true}, {"tray"_L1, tray}});
                        if (action == "giveWay"_L1 && obeys)
                            m_lock.release();
                    })
    {
        if (m_lock.take() != InstanceLock::Result::Taken || !m_channel.listen(nullptr))
            qFatal("cannot run");
    }

    QStringList asked;
    bool obeys = true;

private:
    InstanceLock m_lock;
    ProgramChannel m_channel;
};

// Something that blocks, while this thread answers.
template <typename Work>
auto aside(Work work)
{
    auto result = std::async(std::launch::async, work);
    while (result.wait_for(0ms) != std::future_status::ready)
        QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents | QEventLoop::AllEvents, 10);
    return result.get();
}

class FakeAutostart : public Autostart
{
public:
    State state() const override { return m_state; }
    bool setOn(bool on, QString *error) override
    {
        if (refuses) {
            *error = u"no"_s;
            return false;
        }
        m_state = on ? State::On : State::Off;
        return true;
    }
    bool refuses = false;
    State m_state = State::Off;
};

} // namespace

class ProgramChannelTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_folder = std::make_unique<QTemporaryDir>();
        m_paths = std::make_unique<AppPaths>(m_folder->path());
    }
    void eachProgramHasItsOwn();
    void takesOver();
    void leavesAnotherIconAlone();
    void givesUp();
    void startsWhenNothingRuns();
    void autostartCommand();
    void links_data();
    void links();
    void opensTheRunningUi();
    void startsTheUi();
    void saysThatTheUiDoesNotStart();

private:
    InstanceLock::Result takeOver(std::chrono::milliseconds limit)
    {
        return aside([this, limit] {
            InstanceLock lock(*m_paths, App::Reporter);
            return startOrTakeOver(*m_paths, App::Reporter, [&lock] { return lock.take(); }, limit);
        });
    }

    std::unique_ptr<QTemporaryDir> m_folder;
    std::unique_ptr<AppPaths> m_paths;
};

void ProgramChannelTest::eachProgramHasItsOwn()
{
    Running reporter(*m_paths, App::Reporter, false);
    Running collector(*m_paths, App::Collector, true);
    const auto ask = [this](App app) {
        return aside([this, app] {
            return askProgram(*m_paths, app, {{"do"_L1, "status"_L1}}, 10s).value_or(QJsonObject());
        });
    };
    QCOMPARE(ask(App::Reporter).value("tray"_L1), QJsonValue(false));
    QCOMPARE(ask(App::Collector).value("tray"_L1), QJsonValue(true));
    QCOMPARE(reporter.asked.size(), 1);
    QCOMPARE(collector.asked.size(), 1);
}

void ProgramChannelTest::takesOver()
{
    Running headless(*m_paths, App::Reporter, false);
    QCOMPARE(takeOver(30s), InstanceLock::Result::Taken);
    QCOMPARE(headless.asked, (QStringList{u"status"_s, u"giveWay"_s}));
}

void ProgramChannelTest::leavesAnotherIconAlone()
{
    Running tray(*m_paths, App::Reporter, true);
    QCOMPARE(takeOver(30s), InstanceLock::Result::AlreadyRunning);
    QCOMPARE(tray.asked, QStringList{u"status"_s});
}

void ProgramChannelTest::givesUp()
{
    Running stubborn(*m_paths, App::Reporter, false);
    stubborn.obeys = false;
    QCOMPARE(takeOver(200ms), InstanceLock::Result::AlreadyRunning);
    QVERIFY(stubborn.asked.contains("giveWay"_L1));
}

void ProgramChannelTest::startsWhenNothingRuns()
{
    QCOMPARE(takeOver(0ms), InstanceLock::Result::Taken);
}

void ProgramChannelTest::autostartCommand()
{
    FakeAutostart autostart;
    const auto run = [&](const QStringList &arguments, Autostart *of) {
        return runAutostartCommand(u"test"_s, *m_paths, App::Reporter, arguments, of);
    };
    qunsetenv("CLAUDECODE");
    QCOMPARE(run({u"autostart"_s}, &autostart), 2);
    QCOMPARE(run({u"autostart"_s, u"maybe"_s}, &autostart), 2);
    QCOMPARE(run({u"autostart"_s, u"on"_s}, &autostart), 0);
    QCOMPARE(autostart.state(), Autostart::State::On);
    QCOMPARE(run({u"autostart"_s, u"status"_s}, &autostart), 0);
    QCOMPARE(autostart.state(), Autostart::State::On);
    QCOMPARE(run({u"autostart"_s, u"off"_s}, &autostart), 0);
    QCOMPARE(autostart.state(), Autostart::State::Off);
    autostart.refuses = true;
    QCOMPARE(run({u"autostart"_s, u"on"_s}, &autostart), 1);
    QCOMPARE(run({u"autostart"_s, u"on"_s}, nullptr), 1);
    autostart.refuses = false;
#ifdef Q_OS_WIN
    // In a session the registry may not be Windows' own.
    qputenv("CLAUDECODE", "1");
    QCOMPARE(run({u"autostart"_s, u"on"_s}, &autostart), 1);
    QCOMPARE(autostart.state(), Autostart::State::Off);
    qunsetenv("CLAUDECODE");
#endif

    // With one that runs, that one does it.
    Running reporter(*m_paths, App::Reporter, true);
    aside([&] { return run({u"autostart"_s, u"on"_s}, &autostart); });
    QCOMPARE(reporter.asked, QStringList{u"autostart"_s});
    QCOMPARE(autostart.state(), Autostart::State::Off);

    QCOMPARE(answerAutostart({{"set"_L1, "on"_L1}}, &autostart).value("state"_L1), "on"_L1);
    QCOMPARE(answerAutostart({}, &autostart).value("state"_L1), "on"_L1);
    QCOMPARE(answerAutostart({}, nullptr).value("ok"_L1), QJsonValue(false));
}

void ProgramChannelTest::links_data()
{
    QTest::addColumn<QString>("link");
    QTest::addColumn<QString>("session");
    QTest::newRow("a session") << u"highraven:session/claude%3A0f-1"_s << u"claude:0f-1"_s;
    QTest::newRow("in capitals") << u"HIGHRAVEN:session/x"_s << u"x"_s;
    QTest::newRow("accents") << u"highraven:session/%C3%A7"_s << u"\u00e7"_s;
    QTest::newRow("nothing") << QString() << QString();
    QTest::newRow("no session") << u"highraven:session/"_s << QString();
    QTest::newRow("something else") << u"highraven:delete/x"_s << QString();
    QTest::newRow("another scheme") << u"https://example.com/session/x"_s << QString();
    QTest::newRow("a line break") << u"highraven:session/a%0Ab"_s << QString();
    QTest::newRow("too long") << u"highraven:session/"_s + QString(2000, u'x') << QString();
}

void ProgramChannelTest::links()
{
    QFETCH(const QString, link);
    QFETCH(const QString, session);
    QCOMPARE(sessionOfLink(link), session);
    QCOMPARE(isSessionLink(link), link.startsWith("highraven:session/"_L1, Qt::CaseInsensitive));
    if (!session.isEmpty()) {
        QCOMPARE(sessionOfLink(sessionLink(session)), session);
    }
}

void ProgramChannelTest::opensTheRunningUi()
{
    QList<QJsonObject> got;
    UiChannelServer ui(*m_paths, [&got](const QString &, const QJsonObject &request) {
        got << request;
        return true;
    });
    QVERIFY(ui.listen());
    std::atomic<int> starts = 0;
    UiOpener opener(*m_paths, [&starts](const AppPaths &, QString *) { return ++starts > 0; });
    QSignalSpy opened(&opener, &UiOpener::opened);
    opener.open(u"claude:0f"_s);
    opener.open();
    QTRY_COMPARE(opened.size(), 2);
    QCOMPARE(got.value(0).value("do"_L1), "openSession"_L1);
    QCOMPARE(got.value(0).value("id"_L1), "claude:0f"_L1);
    QCOMPARE(got.value(1).value("do"_L1), "show"_L1);
    QCOMPARE(starts, 0);
}

void ProgramChannelTest::startsTheUi()
{
    QString got;
    std::unique_ptr<UiChannelServer> ui;
    UiOpener opener(*m_paths, [&](const AppPaths &, QString *) {
        QMetaObject::invokeMethod(this, [&] {
            ui = std::make_unique<UiChannelServer>(
                *m_paths, [&got](const QString &, const QJsonObject &request) {
                    got = request.value("id"_L1).toString();
                    return true;
                });
            ui->listen();
        });
        return true;
    });
    QSignalSpy opened(&opener, &UiOpener::opened);
    opener.open(u"claude:0f"_s);
    QTRY_COMPARE_WITH_TIMEOUT(opened.size(), 1, 30000);
    QCOMPARE(got, u"claude:0f"_s);
}

void ProgramChannelTest::saysThatTheUiDoesNotStart()
{
    UiOpener opener(*m_paths, [](const AppPaths &, QString *error) {
        *error = u"gone"_s;
        return false;
    });
    QSignalSpy failed(&opener, &UiOpener::failed);
    opener.open();
    QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, 30000);
    QCOMPARE(failed.value(0).value(0).toString(), u"gone"_s);
}

QTEST_GUILESS_MAIN(ProgramChannelTest)
#include "tst_programchannel.moc"
