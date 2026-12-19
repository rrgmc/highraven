#include "collector/Collector.h"

#include <QTemporaryDir>
#include <QTest>

using namespace highraven;

class CollectorTest : public QObject
{
    Q_OBJECT

private slots:
    void oneForEachFolder();
};

void CollectorTest::oneForEachFolder()
{
    const QTemporaryDir folder;
    const AppPaths paths(folder.path());
    {
        Collector first(paths);
        QCOMPARE(first.start(), InstanceLock::Result::Taken);
        Collector second(paths);
        QCOMPARE(second.start(), InstanceLock::Result::AlreadyRunning);
    }
    Collector third(paths);
    QCOMPARE(third.start(), InstanceLock::Result::Taken);
}

QTEST_GUILESS_MAIN(CollectorTest)
#include "tst_collector.moc"
