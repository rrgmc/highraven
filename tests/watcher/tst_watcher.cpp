#include "watcher/Watcher.h"

#include <QTemporaryDir>
#include <QTest>

using namespace highraven;

class WatcherTest : public QObject
{
    Q_OBJECT

private slots:
    void oneForEachFolder();
};

void WatcherTest::oneForEachFolder()
{
    const QTemporaryDir folder;
    const AppPaths paths(folder.path());
    {
        Watcher first(paths, {});
        QCOMPARE(first.start(), InstanceLock::Result::Taken);
        Watcher second(paths, {});
        QCOMPARE(second.start(), InstanceLock::Result::AlreadyRunning);
    }
    Watcher third(paths, {});
    QCOMPARE(third.start(), InstanceLock::Result::Taken);
}

QTEST_GUILESS_MAIN(WatcherTest)
#include "tst_watcher.moc"
