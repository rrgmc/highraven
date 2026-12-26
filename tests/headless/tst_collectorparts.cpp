#include "headless/CollectorParts.h"
#include "platform/core/AppPaths.h"
#include "platform/core/InstanceLock.h"
#include "tray/CollectorRole.h"
#include "watcher/TrackingPause.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;

class CollectorPartsTest : public QObject
{
    Q_OBJECT

private slots:
    void partsToRun_data();
    void partsToRun();
    void aLookIsNoSignOfAgents();
    void names();
};

namespace
{

bool write(const QString &file, const QByteArray &text)
{
    QFile out(file);
    return QDir().mkpath(QFileInfo(file).path()) && out.open(QIODevice::WriteOnly) &&
           out.write(text) == text.size();
}

} // namespace

// docs/one-app.md, "The two parts".
void CollectorPartsTest::partsToRun_data()
{
    QTest::addColumn<QByteArray>("collector"); // its config.json, empty for none
    QTest::addColumn<bool>("hasAgents");
    QTest::addColumn<bool>("isPaused");
    QTest::addColumn<bool>("watching");
    QTest::addColumn<bool>("storing");
    const QByteArray unstated = "{}";
    const QByteArray primary = R"({"role": "primary"})";
    const QByteArray secondary = R"({"role": "secondary"})";
    const QByteArray off = R"({"role": "off"})";
    QTest::newRow("a new server") << QByteArray() << false << false << false << true;
    QTest::newRow("a server without a role") << unstated << false << false << false << true;
    QTest::newRow("a server") << primary << false << false << false << true;
    QTest::newRow("a laptop without a role") << QByteArray() << true << false << true << false;
    QTest::newRow("a laptop") << off << true << false << true << false;
    QTest::newRow("both, without a role") << unstated << true << false << true << true;
    QTest::newRow("both") << primary << true << false << true << true;
    QTest::newRow("a secondary") << secondary << true << false << true << true;
    QTest::newRow("both, paused") << primary << true << true << false << true;
    // Something has to run.
    QTest::newRow("a laptop, paused") << off << true << true << true << false;
    QTest::newRow("neither") << off << false << false << true << false;
}

void CollectorPartsTest::partsToRun()
{
    QFETCH(QByteArray, collector);
    QFETCH(bool, hasAgents);
    QFETCH(bool, isPaused);
    const QTemporaryDir folder;
    const AppPaths paths(folder.path());
    if (!collector.isEmpty())
        QVERIFY(write(paths.configFile(App::Collector), collector));
    if (hasAgents)
        QVERIFY(write(paths.agentFoldersFile(), "{}"));
    if (isPaused) {
        QString error;
        QVERIFY2(setTrackingPaused(paths, true, &error), qPrintable(error));
    }
    const CollectorParts parts = highraven::partsToRun(paths);
    QTEST(parts.watching, "watching");
    QTEST(parts.storing, "storing");
}

void CollectorPartsTest::aLookIsNoSignOfAgents()
{
    const QTemporaryDir folder;
    const AppPaths paths(folder.path());
    QVERIFY(InstanceLock(paths, App::Watcher).take() == InstanceLock::Result::Taken);
    QVERIFY(!hasAgentsToWatch(paths));
}

void CollectorPartsTest::names()
{
    QVERIFY(partNamed(QStringLiteral("watching"))->watching);
    QVERIFY(partNamed(QStringLiteral("storing"))->storing);
    QVERIFY(!partNamed(QStringLiteral("dancing")));
}

QTEST_GUILESS_MAIN(CollectorPartsTest)
#include "tst_collectorparts.moc"
