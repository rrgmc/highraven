// This computer's collector as the one app has it: its role, and the real collector that it starts
// and stops for it.
#include "platform/channel/StopProgram.h"
#include "platform/core/AppPaths.h"
#include "platform/core/PrivateFiles.h"
#include "platform/core/XdgAutostart.h"
#include "support/Program.h"
#include "support/TestFolder.h"
#include "support/Wait.h" // above the first QTRY_*
#include "tray/CollectorRole.h"
#include "tray/OwnCollector.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTimeZone>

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

// The entry at sign-in of the collector's own app of 0.4.0, in a folder of the test: the one of
// Linux, which every system can write.
std::unique_ptr<Autostart> oldEntry(const QString &folder)
{
    return std::make_unique<XdgAutostart>(autostartEntry(App::Collector), folder);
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
    void writesThePrimaryRole();
    void firstStart_data();
    void firstStart();
    void firstStartIsOnce();
    void startsNoneWhenOff();
    void startsAndStopsForTheRole();
    void saysWhatASecondaryIsFor();
    void restarts();
    void becomesThePrimary();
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
    QTest::addColumn<bool>("stated");
    QTest::addColumn<bool>("wrong");
    QTest::newRow("no file") << QByteArray() << CollectorRole::Off << QString() << false << false;
    // As the collector apps of before have it: until the first start writes a role.
    QTest::newRow("no role") << QByteArray(R"({"name": "Attic"})") << CollectorRole::Off
                             << u"Attic"_s << false << false;
    QTest::newRow("off") << QByteArray(R"({"role": "off"})") << CollectorRole::Off << QString()
                         << true << false;
    QTest::newRow("primary") << QByteArray(R"({"role": "primary", "name": " Home "})")
                             << CollectorRole::Primary << u"Home"_s << true << false;
    QTest::newRow("secondary")
        << QByteArray(R"({"role": "secondary", "primary": {"name": "Home", "fingerprint": "x"}})")
        << CollectorRole::Secondary << QString() << true << false;
    // Of a newer app: it runs.
    QTest::newRow("unknown") << QByteArray(R"({"role": "tertiary"})") << CollectorRole::Primary
                             << QString() << true << false;
    QTest::newRow("not JSON") << QByteArray("{") << CollectorRole::Off << QString() << false
                              << true;
    QTest::newRow("not an object")
        << QByteArray("[]") << CollectorRole::Off << QString() << false << true;
}

void OwnCollectorTest::roleFromTheFile()
{
    QFETCH(QByteArray, file);
    QFETCH(CollectorRole, role);
    QFETCH(QString, name);
    QFETCH(bool, stated);
    QFETCH(bool, wrong);
    const TestFolder folder;
    const AppPaths paths(folder.path());
    if (!file.isEmpty())
        writeConfig(paths, file);
    const CollectorRoleFile read = readCollectorRole(paths);
    QCOMPARE(read.role, role);
    QCOMPARE(read.name, name);
    QCOMPARE(read.stated, stated);
    QCOMPARE(!read.error.isEmpty(), wrong);
    QCOMPARE(read.primary, role == CollectorRole::Secondary ? u"Home"_s : QString());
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
    file.close();

    // Unless it is to be stated.
    QVERIFY(QFile::remove(paths.configFile(App::Collector)));
    QVERIFY2(writeCollectorRole(paths, CollectorRole::Off, &error, RoleWrite::Always),
             qPrintable(error));
    QCOMPARE(config(paths), (QJsonObject{{"role"_L1, "off"_L1}}));
}

// Make This the Primary (docs/one-app.md, "When the primary is gone for good").
void OwnCollectorTest::writesThePrimaryRole()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    const QDateTime since(QDate(2026, 12, 21), QTime(9, 30), QTimeZone::UTC);
    QString error;
    // Only a secondary.
    const QByteArray primary = R"({"role": "primary", "name": "Attic"})";
    writeConfig(paths, primary);
    QVERIFY(!writePrimaryRole(paths, since, &error));
    QVERIFY2(error.contains("not a secondary"_L1), qPrintable(error));
    QCOMPARE(config(paths), QJsonDocument::fromJson(primary).object());

    const QJsonObject github{
        {"host"_L1, "github.com"_L1}, {"kind"_L1, "github"_L1}, {"token"_L1, "SECRET"_L1}};
    const QString fingerprint(64, u'a');
    QJsonObject secondary{
        {"role"_L1, "secondary"_L1},
        {"name"_L1, "Laptop"_L1},
        {"port"_L1, 0},
        {"primary"_L1, QJsonObject{{"name"_L1, "Home"_L1},
                                   {"fingerprint"_L1, fingerprint},
                                   {"copied_at"_L1, "2026-12-20T08:00:00.000Z"_L1}}},
        {"other_computers"_L1, true},
        // What a newer primary knows, which this one kept unused.
        {"rules"_L1, QJsonObject{{"stuck"_L1, "1h"_L1}, {"of_the_future"_L1, "2h"_L1}}},
        {"notify"_L1, QJsonObject{{"error"_L1, false}, {"of_the_future"_L1, true}}},
        {"forges"_L1, QJsonArray{github}},
        {"ntfy"_L1, QJsonObject{{"address"_L1, "http://ntfy.example/topic"_L1}}}};
    writeConfig(paths, QJsonDocument(secondary).toJson());
    QVERIFY2(writePrimaryRole(paths, since, &error), qPrintable(error));
    QJsonObject wanted = secondary;
    wanted.insert("role"_L1, "primary"_L1);
    wanted.remove("primary"_L1);
    wanted.remove("other_computers"_L1);
    wanted.insert("replaces"_L1, QJsonObject{{"name"_L1, "Home"_L1},
                                             {"fingerprint"_L1, fingerprint},
                                             {"since"_L1, "2026-12-21T09:30:00.000Z"_L1}});
    wanted.insert("rules"_L1, QJsonObject{{"stuck"_L1, "1h"_L1}});
    wanted.insert("notify"_L1, QJsonObject{{"error"_L1, false}});
    QCOMPARE(config(paths), wanted); // the tokens for GitHub and GitLab too
    QVERIFY(isPrivate(paths.configFile(App::Collector)));
    QCOMPARE(readCollectorRole(paths).role, CollectorRole::Primary);

    // Once.
    QVERIFY(!writePrimaryRole(paths, since, &error));
    QCOMPARE(config(paths), wanted);
}

// docs/one-app.md, "From the two apps of today".
void OwnCollectorTest::firstStart_data()
{
    using Entry = Autostart::State;
    QTest::addColumn<Entry>("entry"); // of the collector's own app
    QTest::addColumn<bool>("runs");
    QTest::addColumn<bool>("service");
    QTest::addColumn<CollectorRole>("role");
    QTest::addColumn<bool>("appAtSignIn");
    QTest::newRow("no collector") << Entry::Off << false << false << CollectorRole::Off << false;
    QTest::newRow("starts at sign-in")
        << Entry::On << false << false << CollectorRole::Primary << true;
    QTest::newRow("another copy starts at sign-in")
        << Entry::Other << false << false << CollectorRole::Primary << true;
    QTest::newRow("turned off at sign-in")
        << Entry::Refused << false << false << CollectorRole::Off << false;
    // Such as one that the app of 0.4.0 runs still.
    QTest::newRow("runs") << Entry::Off << true << false << CollectorRole::Primary << false;
    // The app of today, which has the same entry.
    QTest::newRow("a new computer, with the app at sign-in")
        << Entry::On << false << false << CollectorRole::Off << false;
    QTest::newRow("a service") << Entry::On << false << true << CollectorRole::Off << false;
}

void OwnCollectorTest::firstStart()
{
    QFETCH(Autostart::State, entry);
    QFETCH(bool, runs);
    QFETCH(bool, service);
    QFETCH(CollectorRole, role);
    QFETCH(bool, appAtSignIn);
    const TestFolder folder;
    const AppPaths paths(folder.path());
    const LeftOver left{paths};
    const QString signIn = QDir(folder.path()).filePath(u"autostart"_s);
    const QByteArray before = R"({"name": "Attic", "listen": "127.0.0.1", "port": 0})";
    const bool isNew = QByteArrayView(QTest::currentDataTag()).startsWith("a new computer");
    if ((entry != Autostart::State::Off || runs) && !isNew)
        writeConfig(paths, before);
    if (entry != Autostart::State::Off)
        QVERIFY(oldEntry(signIn)->setOn(true, nullptr));
    const QString file = XdgAutostart(autostartEntry(App::Collector), signIn).file();
    if (entry == Autostart::State::Other || entry == Autostart::State::Refused) {
        QFile desktop(file);
        QVERIFY(desktop.open(QIODevice::WriteOnly | QIODevice::Truncate));
        desktop.write(entry == Autostart::State::Other
                          ? "[Desktop Entry]\nExec=/elsewhere/highraven-collector-tray\n"
                          : "[Desktop Entry]\nExec=/elsewhere/highraven-collector-tray\n"
                            "Hidden=true\n");
    }
    QCOMPARE(oldEntry(signIn)->state(), entry);
    Program running(u"highraven-collector"_s, {u"--data"_s, folder.path(), u"run"_s, u"storing"_s});
    if (runs) {
        running.start();
        QVERIFY2(running.waitForOutput("running for"), running.errorOutput().constData());
    }

    OwnCollector::Options options = quickOptions();
    options.starter.hasService = [service] { return service; };
    options.oldSignIn = [signIn] { return oldEntry(signIn); };
    int putAtSignIn = 0;
    options.appToSignIn = [&putAtSignIn](QString *) {
        ++putAtSignIn;
        return true;
    };
    OwnCollector collector(paths, options);
    QCOMPARE(collector.role(), role);
    // Written, so that this happens once, with the rest of the file as it was.
    const QJsonObject written = config(paths);
    QCOMPARE(written.value("role"_L1).toString(),
             role == CollectorRole::Off ? u"off"_s : u"primary"_s);
    if (written.size() > 1)
        QCOMPARE(written.value("name"_L1).toString(), u"Attic"_s);
    // The app has the same one.
    QCOMPARE(QFile::exists(file), entry != Autostart::State::Off);
    QCOMPARE(putAtSignIn, appAtSignIn ? 1 : 0);
    if (role == CollectorRole::Off) {
        QCOMPARE(collector.starter().state(), State::Off);
    } else {
        // The one that runs is used as it is.
        const State wanted = runs ? State::Found : State::Running;
        QTRY_COMPARE_WITH_TIMEOUT(collector.starter().state(), wanted, kLimitMs);
    }
    collector.stopNow();
}

// What the first start wrote counts from then on, whatever there is later.
void OwnCollectorTest::firstStartIsOnce()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    const LeftOver left{paths};
    const QString signIn = QDir(folder.path()).filePath(u"autostart"_s);
    OwnCollector::Options options = quickOptions();
    options.oldSignIn = [signIn] { return oldEntry(signIn); };
    {
        const OwnCollector first(paths, options);
        QCOMPARE(first.role(), CollectorRole::Off);
    }
    QVERIFY(readCollectorRole(paths).stated);
    writeConfig(paths, R"({"role": "off", "listen": "127.0.0.1", "port": 0})");
    QVERIFY(oldEntry(signIn)->setOn(true, nullptr));
    Program running(u"highraven-collector"_s, {u"--data"_s, folder.path(), u"run"_s, u"storing"_s});
    running.start();
    QVERIFY2(running.waitForOutput("running for"), running.errorOutput().constData());
    OwnCollector collector(paths, options);
    QCOMPARE(collector.role(), CollectorRole::Off);
    QCOMPARE(collector.starter().state(), State::Off);
    QCOMPARE(oldEntry(signIn)->state(), Autostart::State::On);
    QCOMPARE(config(paths).value("role"_L1).toString(), u"off"_s);
    QVERIFY(running.stop());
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
    QVERIFY2(hasLine(view, "this computer: running"_L1), qPrintable(view.lines.join(u'|')));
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

// It waits for its primary to be away, and is no collector that anybody else uses.
void OwnCollectorTest::saysWhatASecondaryIsFor()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    const LeftOver left{paths};
    writeConfig(paths, R"({"role": "secondary", "port": 0, "primary": {"name": "Home",)"
                       R"( "fingerprint": ")" +
                           QByteArray(64, 'a') + R"("}})");
    OwnCollector collector(paths, quickOptions());
    QTRY_COMPARE_WITH_TIMEOUT(collector.starter().state(), State::Running, kLimitMs);
    QTRY_VERIFY_WITH_TIMEOUT(!collector.starter().status().isEmpty(), kLimitMs);
    const TrayView view = collector.view();
    QVERIFY2(view.lines.contains(u"Stands in for Home when it cannot be reached"_s),
             qPrintable(view.lines.join(u'|')));
    QVERIFY2(!hasLine(view, "running"_L1), qPrintable(view.lines.join(u'|')));
    collector.stopNow();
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

// A secondary that is made the primary starts again as one, with the file that says so.
void OwnCollectorTest::becomesThePrimary()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    const LeftOver left{paths};
    writeConfig(paths, R"({"role": "secondary", "listen": "127.0.0.1", "port": 0,
        "primary": {"name": "Home", "fingerprint": ")" +
                           QByteArray(64, 'a') + R"("}})");
    OwnCollector collector(paths, quickOptions());
    QCOMPARE(collector.role(), CollectorRole::Secondary);
    QTRY_COMPARE_WITH_TIMEOUT(collector.starter().state(), State::Running, kLimitMs);
    QTRY_VERIFY_WITH_TIMEOUT(collector.starter().status().contains("copy"_L1), kLimitMs);
    const qint64 before = collector.starter().processId();
    QString error;
    QSignalSpy changed(&collector, &OwnCollector::changed);
    QVERIFY2(collector.becomePrimary(&error), qPrintable(error));
    QVERIFY(!changed.isEmpty());
    QCOMPARE(collector.role(), CollectorRole::Primary);
    QVERIFY(collector.primary().isEmpty());
    QCOMPARE(config(paths)["replaces"_L1]["name"_L1].toString(), u"Home"_s);
    QTRY_VERIFY_WITH_TIMEOUT(collector.starter().state() == State::Running &&
                                 collector.starter().processId() != before &&
                                 !collector.starter().status().isEmpty(),
                             kLimitMs);
    QVERIFY(!collector.starter().status().contains("copy"_L1)); // it copies no more

    // A primary is not made one again.
    QVERIFY(!collector.becomePrimary(&error));
    QVERIFY(!error.isEmpty());
    collector.stopNow();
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
    const TrayView watcher{.health = Health::Waiting, .lines = {u"Home: not reached"_s}};
    const TrayView good{.health = Health::Good, .lines = {u"running"_s}};
    const TrayView trouble{.health = Health::Trouble, .lines = {u"stopped"_s}};
    QCOMPARE(joinedView(watcher, good).health, Health::Waiting);
    QCOMPARE(joinedView(watcher, trouble).health, Health::Trouble);
    QCOMPARE(joinedView(watcher, trouble).lines,
             (QStringList{u"Home: not reached"_s, u"stopped"_s}));
    QCOMPARE(joinedView(watcher, {.health = Health::Good, .lines = {}}), watcher);
    const TrayView with{.health = Health::Good, .lines = {}, .withCollector = true};
    QVERIFY(joinedView(watcher, with).withCollector);
}

QTEST_MAIN(OwnCollectorTest)
#include "tst_owncollector.moc"
