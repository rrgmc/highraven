// This computer's collector as the one app has it: its role, and the real collector that it starts
// and stops for it.
#include "platform/channel/StopProgram.h"
#include "platform/core/AppPaths.h"
#include "platform/core/PrivateFiles.h"
#include "support/Program.h"
#include "support/TestFolder.h"
#include "support/Wait.h" // above the first QTRY_*
#include "tray/CollectorRole.h"
#include "tray/OwnCollector.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

using namespace highraven;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

using State = CollectorStarter::State;
using Health = TrayView::Health;

namespace
{

constexpr int kLimitMs = 60000; // a sanitizer makes every start slow

OwnCollector::Options quickOptions()
{
    OwnCollector::Options options;
    options.starter.program = Program(u"highraven-collector"_s).process().program();
    options.starter.pauses = {200ms, 400ms, 800ms};
    options.starter.lookEvery = 20ms;
    options.starter.hasService = [] { return false; };
    options.afterCancelledEnd = 200ms;
    return options;
}

// Stops whatever collector is left in the folder, as a failed test can leave one that is nobody's
// child, and the folder cannot go while it runs on Windows.
struct LeftOver {
    AppPaths paths;
    ~LeftOver()
    {
        QString error;
        stopProgram(paths, App::Collector, &error);
    }
};

void writeConfig(const AppPaths &paths, const QByteArray &content)
{
    QVERIFY(ensurePrivateFolder(paths.dataFolder(App::Collector)));
    QFile file(paths.configFile(App::Collector));
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(content);
}

QJsonObject config(const AppPaths &paths)
{
    QFile file(paths.configFile(App::Collector));
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object()
                                          : QJsonObject();
}

bool hasLine(const TrayView &view, QLatin1StringView part)
{
    for (const QString &line : view.lines) {
        if (line.contains(part))
            return true;
    }
    return false;
}

} // namespace

class OwnCollectorTest : public QObject
{
    Q_OBJECT

private slots:
    void roleFromTheFile_data();
    void roleFromTheFile();
    void writesTheRole();
    void startsNoneWhenOff();
    void startsAndStopsForTheRole();
    void restarts();
    void stopsAtTheEndOfTheSession();
    void saysWhyItWaits();
    void saysWhenTheRoleCannotBeRead();
    void joinsTheWorseView();
};

void OwnCollectorTest::roleFromTheFile_data()
{
    QTest::addColumn<QByteArray>("file");
    QTest::addColumn<CollectorRole>("role");
    QTest::addColumn<QString>("name");
    QTest::addColumn<bool>("wrong");
    QTest::newRow("no file") << QByteArray() << CollectorRole::Off << QString() << false;
    // As the collector apps of before have it: until the first start writes a role.
    QTest::newRow("no role") << QByteArray(R"({"name": "Attic"})") << CollectorRole::Off
                             << u"Attic"_s << false;
    QTest::newRow("off") << QByteArray(R"({"role": "off"})") << CollectorRole::Off << QString()
                         << false;
    QTest::newRow("primary") << QByteArray(R"({"role": "primary", "name": " Home "})")
                             << CollectorRole::Primary << u"Home"_s << false;
    // Of a newer app: it runs.
    QTest::newRow("unknown") << QByteArray(R"({"role": "secondary"})") << CollectorRole::Primary
                             << QString() << false;
    QTest::newRow("not JSON") << QByteArray("{") << CollectorRole::Off << QString() << true;
    QTest::newRow("not an object") << QByteArray("[]") << CollectorRole::Off << QString() << true;
}

void OwnCollectorTest::roleFromTheFile()
{
    QFETCH(QByteArray, file);
    QFETCH(CollectorRole, role);
    QFETCH(QString, name);
    QFETCH(bool, wrong);
    const TestFolder folder;
    const AppPaths paths(folder.path());
    if (!file.isEmpty())
        writeConfig(paths, file);
    const CollectorRoleFile read = readCollectorRole(paths);
    QCOMPARE(read.role, role);
    QCOMPARE(read.name, name);
    QCOMPARE(!read.error.isEmpty(), wrong);
}

void OwnCollectorTest::writesTheRole()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    QString error;
    // Off needs no file.
    QVERIFY(writeCollectorRole(paths, CollectorRole::Off, &error));
    QVERIFY(!QFile::exists(paths.configFile(App::Collector)));
    QVERIFY2(writeCollectorRole(paths, CollectorRole::Primary, &error), qPrintable(error));
    QCOMPARE(config(paths), (QJsonObject{{"role"_L1, "primary"_L1}}));
    QVERIFY(isPrivate(paths.configFile(App::Collector))); // it can hold tokens

    // The rest stays as it is.
    writeConfig(paths, R"({"name": "Attic", "forges": [], "role": "primary"})");
    QVERIFY2(writeCollectorRole(paths, CollectorRole::Off, &error), qPrintable(error));
    QCOMPARE(
        config(paths),
        (QJsonObject{{"name"_L1, "Attic"_L1}, {"forges"_L1, QJsonArray()}, {"role"_L1, "off"_L1}}));

    // A file with a mistake is for its user to put right.
    writeConfig(paths, "{");
    QVERIFY(!writeCollectorRole(paths, CollectorRole::Primary, &error));
    QVERIFY(error.contains("config.json"_L1));
    QFile file(paths.configFile(App::Collector));
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), QByteArray("{"));
}

void OwnCollectorTest::startsNoneWhenOff()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    OwnCollector collector(paths, quickOptions());
    QCOMPARE(collector.role(), CollectorRole::Off);
    QCOMPARE(collector.starter().state(), State::Off);
    const TrayView view = collector.view();
    QCOMPARE(view.health, Health::Good);
    QVERIFY(view.lines.isEmpty());
    QVERIFY(!collector.canPair());
    QVERIFY(!isProgramRunning(paths, App::Collector));
    collector.stopNow(); // nothing to stop
}

void OwnCollectorTest::startsAndStopsForTheRole()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    const LeftOver left{paths};
    writeConfig(paths, R"({"role": "primary", "listen": "127.0.0.1", "port": 0})");
    OwnCollector collector(paths, quickOptions());
    QCOMPARE(collector.role(), CollectorRole::Primary);
    QVERIFY(hasLine(collector.view(), "starting"_L1));
    QTRY_COMPARE_WITH_TIMEOUT(collector.starter().state(), State::Running, kLimitMs);
    TrayView view = collector.view();
    QCOMPARE(view.health, Health::Good);
    QVERIFY2(hasLine(view, "collector: running"_L1), qPrintable(view.lines.join(u'|')));
    QCOMPARE(collector.otherMachines().value_or(-1), 0);
    QVERIFY(!collector.canPair()); // it listens on loopback alone

    QString error;
    QVERIFY2(collector.setRole(CollectorRole::Off, &error), qPrintable(error));
    QCOMPARE(collector.role(), CollectorRole::Off);
    QCOMPARE(config(paths).value("role"_L1).toString(), u"off"_s);
    QCOMPARE(config(paths).value("listen"_L1).toString(), u"127.0.0.1"_s);
    QTRY_COMPARE_WITH_TIMEOUT(collector.starter().state(), State::Off, kLimitMs);
    QTRY_VERIFY_WITH_TIMEOUT(!collector.starter().isStopping(), kLimitMs);
    QVERIFY(!isProgramRunning(paths, App::Collector));
    QVERIFY(collector.view().lines.isEmpty());

    QVERIFY2(collector.setRole(CollectorRole::Primary, &error), qPrintable(error));
    QTRY_COMPARE_WITH_TIMEOUT(collector.starter().state(), State::Running, kLimitMs);
    // The next app finds it as it was left.
    QCOMPARE(readCollectorRole(paths).role, CollectorRole::Primary);
    collector.stopNow();
    QCOMPARE(collector.starter().state(), State::Off);
    QVERIFY(!isProgramRunning(paths, App::Collector));
}

void OwnCollectorTest::restarts()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    const LeftOver left{paths};
    writeConfig(paths, R"({"role": "primary", "listen": "127.0.0.1", "port": 0})");
    OwnCollector collector(paths, quickOptions());
    QTRY_COMPARE_WITH_TIMEOUT(collector.starter().state(), State::Running, kLimitMs);
    const qint64 before = collector.starter().processId();
    collector.restart();
    QTRY_VERIFY_WITH_TIMEOUT(collector.starter().state() == State::Running &&
                                 collector.starter().processId() != before,
                             kLimitMs);

    // Changed to Off meanwhile, it stays stopped.
    collector.restart();
    QString error;
    QVERIFY(collector.setRole(CollectorRole::Off, &error));
    QTRY_VERIFY_WITH_TIMEOUT(
        collector.starter().state() == State::Off && !collector.starter().isStopping(), kLimitMs);
    QTest::qWait(300); // to see that it does not start
    QCOMPARE(collector.starter().state(), State::Off);
    QVERIFY(!isProgramRunning(paths, App::Collector));
}

void OwnCollectorTest::stopsAtTheEndOfTheSession()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    const LeftOver left{paths};
    writeConfig(paths, R"({"role": "primary", "listen": "127.0.0.1", "port": 0})");
    OwnCollector collector(paths, quickOptions());
    QTRY_COMPARE_WITH_TIMEOUT(collector.starter().state(), State::Running, kLimitMs);
    collector.sessionEnds();
    QCOMPARE(collector.starter().state(), State::Off);
    QVERIFY(!isProgramRunning(paths, App::Collector));
    // The app is still there: the sign-out was cancelled.
    QTRY_COMPARE_WITH_TIMEOUT(collector.starter().state(), State::Running, kLimitMs);
    collector.stopNow();
    QVERIFY(!isProgramRunning(paths, App::Collector));
}

void OwnCollectorTest::saysWhyItWaits()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    const LeftOver left{paths};
    writeConfig(paths, R"({"role": "primary", "listen": "127.0.0.1", "port": "none"})");
    OwnCollector collector(paths, quickOptions());
    QTRY_COMPARE_WITH_TIMEOUT(collector.starter().state(), State::Waiting, kLimitMs);
    const TrayView view = collector.view();
    QCOMPARE(view.health, Health::Trouble);
    QVERIFY2(hasLine(view, "starts again in"_L1), qPrintable(view.lines.join(u'|')));
    QVERIFY2(hasLine(view, "\"port\""_L1), qPrintable(view.lines.join(u'|'))); // its own words
    collector.stopNow();
}

void OwnCollectorTest::saysWhenTheRoleCannotBeRead()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    writeConfig(paths, "{");
    OwnCollector collector(paths, quickOptions());
    QCOMPARE(collector.role(), CollectorRole::Off);
    QVERIFY(!collector.roleError().isEmpty());
    QCOMPARE(collector.starter().state(), State::Off);
    const TrayView view = collector.view();
    QCOMPARE(view.health, Health::Trouble);
    QVERIFY(hasLine(view, "config.json"_L1));
    QString error;
    QVERIFY(!collector.setRole(CollectorRole::Primary, &error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(collector.starter().state(), State::Off);
}

void OwnCollectorTest::joinsTheWorseView()
{
    const TrayView reporter{.health = Health::Waiting, .lines = {u"Home: not reached"_s}};
    const TrayView good{.health = Health::Good, .lines = {u"running"_s}};
    const TrayView trouble{.health = Health::Trouble, .lines = {u"stopped"_s}};
    QCOMPARE(joinedView(reporter, good).health, Health::Waiting);
    QCOMPARE(joinedView(reporter, trouble).health, Health::Trouble);
    QCOMPARE(joinedView(reporter, trouble).lines,
             (QStringList{u"Home: not reached"_s, u"stopped"_s}));
    QCOMPARE(joinedView(reporter, {.health = Health::Good, .lines = {}}), reporter);
}

QTEST_MAIN(OwnCollectorTest)
#include "tst_owncollector.moc"
