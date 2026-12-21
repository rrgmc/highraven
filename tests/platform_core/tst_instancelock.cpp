#include "platform/core/InstanceLock.h"
#include "platform/core/PrivateFiles.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;

// Between two processes it is tested with the real programs, in tests/programs.
class InstanceLockTest : public QObject
{
    Q_OBJECT

private slots:
    void oneHolderAtATime();
    void appsAndFoldersAreApart();
    void saysWhatFailed();
};

void InstanceLockTest::oneHolderAtATime()
{
    const QTemporaryDir folder;
    const AppPaths paths(folder.path());
    InstanceLock first(paths, App::Watcher);
    InstanceLock second(paths, App::Watcher);
    QCOMPARE(first.take(), InstanceLock::Result::Taken);
    QCOMPARE(first.take(), InstanceLock::Result::Taken);
    QVERIFY(isPrivate(paths.dataFolder(App::Watcher)));
    QCOMPARE(second.take(), InstanceLock::Result::AlreadyRunning);
    QVERIFY(second.errorString().isEmpty());
    first.release();
    QCOMPARE(second.take(), InstanceLock::Result::Taken);
    QCOMPARE(first.take(), InstanceLock::Result::AlreadyRunning);
}

void InstanceLockTest::appsAndFoldersAreApart()
{
    const QTemporaryDir folder;
    const QTemporaryDir other;
    InstanceLock watcher(AppPaths(folder.path()), App::Watcher);
    InstanceLock collector(AppPaths(folder.path()), App::Collector);
    InstanceLock elsewhere(AppPaths(other.path()), App::Watcher);
    QCOMPARE(watcher.take(), InstanceLock::Result::Taken);
    QCOMPARE(collector.take(), InstanceLock::Result::Taken);
    QCOMPARE(elsewhere.take(), InstanceLock::Result::Taken);
}

void InstanceLockTest::saysWhatFailed()
{
    const QTemporaryDir folder;
    const QString path = folder.filePath(QStringLiteral("file"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    InstanceLock lock(AppPaths(path), App::Watcher);
    QCOMPARE(lock.take(), InstanceLock::Result::Failed);
    QVERIFY(!lock.errorString().isEmpty());
}

QTEST_GUILESS_MAIN(InstanceLockTest)
#include "tst_instancelock.moc"
