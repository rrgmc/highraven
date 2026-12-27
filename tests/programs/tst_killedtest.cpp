// Of the tests themselves: a test that is killed takes the watcher along that its hook started
// (support/TestGuard.h). Nothing else would end that one, as it is made to outlive the hook.
#include "CollectorPrograms.h"
#include "platform/core/ProcessIdentity.h"

#include <QCoreApplication>
#include <QThread>

#include <cstdio>

using namespace highraven;
using namespace Qt::StringLiterals;

namespace
{

// This program again, as the test that is killed: a hook starts a watcher in a folder of its own.
int beTheKilledTest()
{
    const testing::Machine machine(u"laptop"_s);
    // Or on macOS the watcher's app would start a collector too.
    testing::write(machine.paths().configFile(App::Collector), {{"role"_L1, "off"_L1}});
    machine.work(u"session"_s);
    qint64 watcher = 0;
    if (!testing::waitUntil([&] { return (watcher = machine.status()["pid"_L1].toInteger()) > 0; }))
        return 1;
    std::printf("%s\n%lld\n", qPrintable(QFileInfo(machine.data()).path()),
                static_cast<long long>(watcher));
    std::fflush(stdout);
    QThread::sleep(testing::waitLimit()); // until it is killed
    return 0;
}

} // namespace

class KilledTestTest : public QObject
{
    Q_OBJECT

private slots:
    void takesItsWatcherAlong();
};

void KilledTestTest::takesItsWatcherAlong()
{
    Program test(QString(), {u"--killed"_s});
    test.process().setProgram(QCoreApplication::applicationFilePath());
    test.start();
    QTRY_VERIFY2(test.output().count('\n') == 2, test.errorOutput().constData());
    const QList<QByteArray> said = test.output().split('\n');
    const qint64 watcher = said[1].trimmed().toLongLong();
    QVERIFY(watcher > 0);
    QVERIFY(lookAtProcess(watcher).state == ProcessState::Running);

    QVERIFY(test.kill());
    QTRY_VERIFY(lookAtProcess(watcher).state != ProcessState::Running);
    // It had no time to remove its folder. Windows can hold its files for a moment longer.
    QTRY_VERIFY(QDir(QString::fromUtf8(said[0].trimmed())).removeRecursively());
}

int main(int argc, char *argv[])
{
    QCoreApplication application(argc, argv);
    if (application.arguments().contains(u"--killed"_s))
        return beTheKilledTest();
    KilledTestTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_killedtest.moc"
