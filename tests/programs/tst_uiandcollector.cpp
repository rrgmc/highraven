// The UI and the collector as they run: the UI's data over the real collector program, through a
// crash of it, and the real UI beside them.
#include "collector/Events.h"
#include "platform/channel/UiChannel.h"
#include "platform/core/AppPaths.h"
#include "support/AskCollector.h"
#include "support/Program.h"
#include "support/TestFolder.h"
#include "support/Wait.h"
#include "ui/data/CollectorData.h"
#include "ui/data/PairedChoice.h"

#include <QJsonArray>

using namespace highraven;

class UiAndCollectorTest : public QObject
{
    Q_OBJECT

private slots:
    void init() { folder = std::make_unique<TestFolder>(); }

    void followsThroughACrash()
    {
        PairedChoice choice(AppPaths(folder->path()));
        QVERIFY(!choice.current());
        CollectorData data(choice);
        data.start(); // before there is a collector
        QCOMPARE(data.client().state(), CollectorClient::State::NoCollector);
        QVERIFY(!data.isLoaded());
        {
            Program collector("highraven-collector", arguments());
            collector.start();
            QVERIFY2(collector.waitForOutput("running for"), collector.errorOutput().constData());
            QTRY_VERIFY_WITH_TIMEOUT(data.isLive(), 30000); // paired by itself
            testing::Script one("one");
            post(one.start(currentTime()));
            QTRY_VERIFY(data.find(one.key()));
            data.setArchived(one.key(), true);
            QTRY_VERIFY(!data.find(one.key()));
            data.setArchived(one.key(), false);
            QTRY_VERIFY(data.find(one.key()));
            QVERIFY(collector.kill());
        }
        QTRY_VERIFY_WITH_TIMEOUT(!data.isLive(), 30000);
        QCOMPARE(data.sessions().size(), 1); // what it had

        Program again("highraven-collector", arguments());
        again.start();
        QVERIFY2(again.waitForOutput("running for"), again.errorOutput().constData());
        QTRY_VERIFY_WITH_TIMEOUT(data.isLive(), 30000); // by itself
        QCOMPARE(data.sessions().size(), 1);
        testing::Script two("two");
        post(two.start(currentTime()));
        QTRY_VERIFY(data.find(two.key()));
        QVERIFY(again.stop());
    }

    // As a click on a notification will: the details window of a session, in the UI that runs.
    void opensASession()
    {
        const AppPaths paths(folder->path());
        Program collector("highraven-collector", arguments());
        collector.start();
        QVERIFY2(collector.waitForOutput("running for"), collector.errorOutput().constData());
        Program ui("highraven", {"--data", folder->path()});
        ui.start();
        QVERIFY(ui.process().waitForStarted());
        const auto ask = [&](const QJsonObject &request) {
            return uichannel::send(paths, request, 30000);
        };
        QCOMPARE(ask(uichannel::request(uichannel::ping)), uichannel::Answer::Done);
        QCOMPARE(ask(uichannel::request(uichannel::openSession, {{"id", "claude:one"}})),
                 uichannel::Answer::Done);
        QCOMPARE(ask(uichannel::request(uichannel::openSession)), uichannel::Answer::Refused);
        QCOMPARE(ui.process().state(), QProcess::Running);
#ifdef Q_OS_WIN // where a program with windows has no console to be asked through
        QVERIFY(ui.kill());
#else
        QVERIFY(ui.stop());
        QCOMPARE(ui.process().exitCode(), 0);
#endif
        // Qt's platform without a screen says what it cannot do, and on macOS that its font is
        // slow.
        for (const QByteArray &line : ui.errorOutput().split('\n'))
            QVERIFY2(line.trimmed().isEmpty() || line.startsWith("This plugin does not support") ||
                         line.startsWith("qt.qpa.fonts:"),
                     line.constData());
        QVERIFY(collector.stop());
    }

private:
    QStringList arguments() const { return {"--data", folder->path(), "run", "storing"}; }
    void post(const Event &event)
    {
        const PinnedAnswer answer = testing::askCollector(
            AppPaths(folder->path()), "POST", "/events", {{"events", QJsonArray{event.toJson()}}});
        QVERIFY2(answer.status == 200, qPrintable(answer.error));
    }

    std::unique_ptr<TestFolder> folder;
};

QTEST_GUILESS_MAIN(UiAndCollectorTest)
#include "tst_uiandcollector.moc"
