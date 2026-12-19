#include "reporter/Reporter.h"

#include <QTemporaryDir>
#include <QTest>

using namespace highraven;

class ReporterTest : public QObject
{
    Q_OBJECT

private slots:
    void oneForEachFolder();
};

void ReporterTest::oneForEachFolder()
{
    const QTemporaryDir folder;
    const AppPaths paths(folder.path());
    {
        Reporter first(paths, {});
        QCOMPARE(first.start(), InstanceLock::Result::Taken);
        Reporter second(paths, {});
        QCOMPARE(second.start(), InstanceLock::Result::AlreadyRunning);
    }
    Reporter third(paths, {});
    QCOMPARE(third.start(), InstanceLock::Result::Taken);
}

QTEST_GUILESS_MAIN(ReporterTest)
#include "tst_reporter.moc"
