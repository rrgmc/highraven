// The menus of the app, over the real Watcher and the real collector.
#include "FakeTrayPlace.h"
#include "TestOwnCollector.h"
#include "collector/Collector.h"
#include "collector/Machines.h"
#include "collector/PairingDesk.h"
#include "collector/StepDown.h"
#include "dialogs/CategoriesDialog.h"
#include "dialogs/ConnectDialog.h"
#include "dialogs/DurationField.h"
#include "dialogs/ForgeTokensDialog.h"
#include "dialogs/MachinesDialog.h"
#include "dialogs/PairMachineDialog.h"
#include "forge/FakeGitHub.h"
#include "paired/CollectorPairer.h"
#include "paired/CollectorWatch.h"
#include "paired/PairedList.h"
#include "platform/channel/StopProgram.h"
#include "platform/core/PrivateFiles.h"
#include "protocol/Event.h"
#include "protocol/ProtocolVersion.h"
#include "protocol/Time.h"
#include "secure/LocalPairing.h"
#include "secure/PinnedClient.h"
#include "secure/Tls.h"
#include "support/AskCollector.h"
#include "support/Program.h"
#include "support/TestFolder.h"
#include "support/TestParts.h"
#include "support/Wait.h"
#include "tray/AgentsDialog.h"
#include "tray/OwnCollector.h"
#include "tray/WatcherSettingsDialog.h"
#include "tray/WatcherTray.h"
#include "watcher/TrackingPause.h"
#include "watcher/Watcher.h"

#include <highraven/Version.h>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QTabWidget>
#include <QTcpServer>

#include <algorithm>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;

namespace
{

class FakeAutostart : public Autostart
{
public:
    State state() const override { return m_state; }
    bool setOn(bool on, QString *) override
    {
        m_state = on ? State::On : State::Off;
        return true;
    }

private:
    State m_state = State::Off;
};

QAction *entry(const QMenu &menu, const QString &part)
{
    const QList<QAction *> actions = menu.actions();
    for (QAction *action : actions) {
        if (action->text().remove(u'&').contains(part))
            return action;
    }
    qFatal("no entry %s", qPrintable(part));
    return nullptr;
}

// Visible, by a part of its text.
bool hasEntry(const QMenu &menu, const QString &part)
{
    const QList<QAction *> actions = menu.actions();
    return std::any_of(actions.begin(), actions.end(), [&part](const QAction *action) {
        return action->isVisible() && action->text().remove(u'&').contains(part);
    });
}

constexpr std::chrono::seconds kLong(30);
constexpr int kLongMs = 60000;

// Sends events of a session to this computer's collector, as Watcher does with what the hooks
// tell it, with Watcher's token.
const QString kFixSha = QString(40, u'b');

bool report(const AppPaths &paths, const QString &session, const QList<EventType> &types,
            const QList<Repo> &repos = {})
{
    std::optional<KnownCollector> own;
    const bool isPaired = waitUntil(
        [&] {
            const auto list = PairedList(paths).load(nullptr);
            if (list && !list->collectors.isEmpty() && list->collectors.first().last)
                own = list->collectors.first();
            return own.has_value();
        },
        kLong);
    if (!isPaired)
        return false;
    QJsonArray events;
    Time time = std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now()) -
                std::chrono::minutes(10);
    for (const EventType type : types) {
        Event event;
        event.id = session + u'-' + QString::number(events.size());
        event.type = type;
        event.agent = u"claude"_s;
        event.nativeEvent = toText(type);
        event.machine = u"laptop"_s;
        event.account = u"work"_s;
        event.sessionId = session;
        event.time = time += std::chrono::minutes(1);
        if (type == EventType::TurnStart)
            event.repos = repos;
        events.append(event.toJson());
    }
    PinnedClient client(own->id);
    client.setAddress(own->last->host, own->last->port);
    client.setToken(own->watcherToken);
    client.setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
    std::optional<int> status;
    QObject::connect(client.send("POST", "/events", {{"events"_L1, events}}, kLong),
                     &PinnedReply::finished, &client,
                     [&status](const PinnedAnswer &answer) { status = answer.status; });
    return waitUntil([&status] { return status.has_value(); }, kLong) && *status == 200;
}

// The one app's collector, which runs the real program, on loopback.
OwnCollector::Options quickCollector()
{
    using namespace std::chrono_literals;
    OwnCollector::Options options;
    options.starter.program = Program(u"highraven-collector"_s).process().program();
    options.starter.lookEvery = 20ms;
    options.starter.hasService = [] { return false; };
    return options;
}

bool makePrimary(const AppPaths &paths, const QJsonArray &forges = {})
{
    const QString folder = paths.dataFolder(App::Collector);
    if (!ensurePrivateFolder(folder))
        return false;
    QFile file(QDir(folder).filePath(u"config.json"_s));
    QJsonObject json{{"role"_L1, "primary"_L1}, {"listen"_L1, "127.0.0.1"_L1}, {"port"_L1, 0}};
    if (!forges.isEmpty())
        json.insert("forges"_L1, forges);
    const QByteArray config = QJsonDocument(json).toJson();
    return file.open(QIODevice::WriteOnly) && file.write(config) == config.size();
}

// A port that was free when the folder was made can be another program's by now.
bool letTheSystemChooseThePort(const AppPaths &paths)
{
    const QString folder = paths.dataFolder(App::Collector);
    if (!ensurePrivateFolder(folder))
        return false;
    QFile file(QDir(folder).filePath(u"config.json"_s));
    const QByteArray config = R"({"listen": "127.0.0.1", "port": 0})";
    return file.open(QIODevice::WriteOnly) && file.write(config) == config.size();
}

// A collector of another computer, in this process, which tests start and stop.
bool configure(const AppPaths &paths, const QJsonObject &config)
{
    const QString folder = paths.dataFolder(App::Collector);
    if (!ensurePrivateFolder(folder))
        return false;
    QFile file(QDir(folder).filePath(u"config.json"_s));
    const QByteArray json = QJsonDocument(config).toJson();
    return file.open(QIODevice::WriteOnly) && file.write(json) == json.size();
}

QJsonObject named(const QString &name, quint16 port = 0)
{
    return {{"name"_L1, name}, {"listen"_L1, "127.0.0.1"_L1}, {"port"_L1, port}};
}

// Pairs this computer with it, as Connect to a Collector does, with the yes there.
bool pairQuietly(const AppPaths &paths, Collector &collector)
{
    PairingDesk &desk = collector.pairing();
    desk.open();
    const auto allowing = QObject::connect(&desk, &PairingDesk::changed, &desk, [&desk] {
        const PairingState::Request request = desk.state().request;
        if (!request.id.isEmpty() && !request.isAllowed)
            desk.allow(request.id);
    });
    CollectorPairer pairer(paths);
    QObject::connect(&pairer, &CollectorPairer::numberReady, &pairer, &CollectorPairer::confirm);
    bool paired = false;
    QObject::connect(&pairer, &CollectorPairer::paired, &pairer, [&paired] { paired = true; });
    const bool started = pairer.connectTo(u"127.0.0.1:%1"_s.arg(collector.port()));
    const bool done = started && waitUntil([&paired] { return paired; }, kLong);
    QObject::disconnect(allowing);
    return done;
}

// The one that this computer is paired with by that name.
std::optional<KnownCollector> pairedWith(const AppPaths &paths, const QString &name)
{
    QString error;
    const auto list = PairedList(paths).load(&error);
    if (!list)
        return std::nullopt;
    const auto found = std::ranges::find(list->collectors, name, &KnownCollector::name);
    return found == list->collectors.end() ? std::nullopt : std::optional(*found);
}

// What this computer's app does to let its collector be a secondary of that one, whose owner has
// said yes already (docs/protocol.md, "A secondary's token"): it asks with the UI's token, and
// keeps the answer in its list.
bool takeSecondaryToken(const AppPaths &paths, const QString &name, quint16 port)
{
    const auto known = pairedWith(paths, name);
    if (!known)
        return false;
    PinnedClient client(known->id);
    client.setAddress(u"127.0.0.1"_s, port);
    client.setToken(known->uiToken);
    client.setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
    QByteArray token;
    bool isDone = false;
    QObject::connect(
        client.send("POST", "/machines/this/secondary", {}, kLong), &PinnedReply::finished, &client,
        [&](const PinnedAnswer &answer) {
            token =
                answer.json().value_or(QJsonObject())["collector_token"_L1].toString().toLatin1();
            isDone = true;
        });
    QString error;
    return waitUntil([&isDone] { return isDone; }, kLong) && !token.isEmpty() &&
           PairedList(paths).change(
               [&](PairedList::Content &now) {
                   if (KnownCollector *found = now.find(known->id))
                       found->collectorToken = token;
               },
               &error);
}

// One request with that client, waited for.
PinnedAnswer call(PinnedClient &client, const QByteArray &method, const QByteArray &path,
                  const QJsonObject &body = {})
{
    PinnedAnswer answer;
    bool isDone = false;
    QObject::connect(client.send(method, path, body, kLong), &PinnedReply::finished, &client,
                     [&](const PinnedAnswer &given) {
                         answer = given;
                         isDone = true;
                     });
    if (!waitUntil([&isDone] { return isDone; }, kLong))
        qWarning("no answer to %s %s", method.constData(), path.constData());
    return answer;
}

template <typename Widget>
Widget *part(const QWidget *dialog, const char *name)
{
    auto *found = dialog->findChild<Widget *>(QString::fromLatin1(name));
    if (!found)
        qFatal("no %s", name);
    return found;
}

// The dialogs of that kind that show.
template <typename Dialog>
QList<Dialog *> shownOf()
{
    QList<Dialog *> shown;
    const QWidgetList windows = QApplication::topLevelWidgets();
    for (QWidget *window : windows) {
        if (auto *dialog = qobject_cast<Dialog *>(window); dialog && dialog->isVisible())
            shown.append(dialog);
    }
    return shown;
}

} // namespace

class ProgramTraysTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QVERIFY(useSystemTls()); }
    void init()
    {
        m_folder = std::make_unique<TestFolder>();
        m_paths = std::make_unique<AppPaths>(m_folder->path());
    }
    void watcher();
    void watcherSettings();
    void watcherOfATestCopy();
    void pairsFromTheMenus();
    void oneApp();
    void countsWhatDependsOnMe();
    void oneAppSettings();
    void collectorPages();
    void pagesOfASecondary();
    void becomesASecondaryWhenPairing();
    void becomesASecondaryOnThePage();
    void makesThisThePrimary();
    void asksTheOldPrimaryFirst();
    void followsItsCollectorThatSteppedDown();

private:
    std::unique_ptr<TestFolder> m_folder;
    std::unique_ptr<AppPaths> m_paths;
};

void ProgramTraysTest::watcher()
{
    Watcher::Options options;
    options.tray = true;
    options.autostart = std::make_unique<FakeAutostart>();
    Watcher watcher(*m_paths, std::move(options));
    QCOMPARE(watcher.start(), InstanceLock::Result::Taken);
    QCOMPARE(watcher.status().value("tray"_L1), QJsonValue(true));
    FakeTrayPlace place;
    Tray tray(watcherTray(watcher, *m_paths), place.place(), Tray::Timing());
    QVERIFY(place.icon->toolTip.contains("No collector is paired"_L1));
    const QList<QAction *> actions = tray.menu().actions();
    const auto first = std::ranges::find_if(actions, &QAction::isVisible);
    QVERIFY(first != actions.end());
    const QString title = (*first)->text();
    QVERIFY(!title.startsWith("High Raven Collector "_L1 + QLatin1String(kVersion))); // a test copy
    QVERIFY2(title.endsWith(u' ' + QLatin1String(kVersion)), qPrintable(title));

    QAction *pause = entry(tray.menu(), u"Pause tracking"_s);
    QVERIFY(!pause->isChecked());
    pause->trigger();
    QVERIFY(pause->isChecked());
    QVERIFY(isTrackingPaused(*m_paths));
    QVERIFY(place.icon->toolTip.contains("Tracking is paused"_L1));
    pause->trigger();
    QVERIFY(!isTrackingPaused(*m_paths));
    QVERIFY(!place.icon->toolTip.contains("paused"_L1));
}

void ProgramTraysTest::watcherSettings()
{
    Watcher::Options options;
    options.tray = true;
    options.autostart = std::make_unique<FakeAutostart>();
    Watcher watcher(*m_paths, std::move(options));
    QCOMPARE(watcher.start(), InstanceLock::Result::Taken);
    FakeTrayPlace place;
    Tray tray(watcherTray(watcher, *m_paths), place.place(), Tray::Timing());
    const auto open = [&tray] {
        entry(tray.menu(), u"Settings"_s)->trigger();
        return shownOf<WatcherSettingsDialog>().value(0);
    };

    // Nothing is written for a look.
    WatcherSettingsDialog *dialog = open();
    QVERIFY(dialog);
    part<QPushButton>(dialog, "ok")->click();
    QVERIFY(!dialog->isVisible());
    QVERIFY(!QFile::exists(m_paths->configFile(App::Watcher)));
    QVERIFY(!QFile::exists(m_paths->watcherStartFile()));

    dialog = open();
    part<QCheckBox>(dialog, "automatic")->setChecked(true);
    part<QSpinBox>(dialog, "interval")->setValue(0);
    part<QCheckBox>(dialog, "automaticProgress")->setChecked(true);
    QCOMPARE(part<QSpinBox>(dialog, "progressInterval")->minimum(), 1);
    part<QSpinBox>(dialog, "progressInterval")->setValue(7);
    part<QSpinBox>(dialog, "heartbeat")->setValue(5);
    QVERIFY(part<QCheckBox>(dialog, "readUsage")->isChecked());
    QCOMPARE(part<QSpinBox>(dialog, "usageInterval")->minimum(), 5);
    part<QSpinBox>(dialog, "usageInterval")->setValue(20);
    auto *claude = part<QLineEdit>(dialog, "claude");
    claude->setText(u"nowhere/claude"_s);
    part<QPushButton>(dialog, "ok")->click();
    QVERIFY(dialog->isVisible()); // there is no such program, and so nothing has changed
    QVERIFY(claude->isVisible()); // its page is in front
    QVERIFY(part<QLabel>(dialog, "problem")->isVisible());
    QVERIFY(!QFile::exists(m_paths->configFile(App::Watcher)));
    claude->clear();
    part<QPushButton>(dialog, "ok")->click();
    QVERIFY(!dialog->isVisible());

    QCOMPARE(watcher.config().heartbeat, std::chrono::seconds(5));
    QCOMPARE(watcher.config().usage.interval, std::chrono::minutes(20));
    QCOMPARE(watcher.status()["usage"_L1]["on"_L1], QJsonValue(true));
    QCOMPARE(watcher.status()["summaries"_L1]["automatic"_L1], QJsonValue(true));
    QCOMPARE(watcher.status()["progress"_L1]["automatic"_L1], QJsonValue(true));
    QCOMPARE(watcher.config().progress.interval, std::chrono::minutes(7));
    QString error;
    const auto written = WatcherConfig::load(*m_paths, error);
    QVERIFY2(written, qPrintable(error));
    QCOMPARE(*written, watcher.config());

    // Cancel leaves everything, and so does Escape on a page that is a dialog itself.
    dialog = open();
    part<QCheckBox>(dialog, "automatic")->setChecked(false);
    dialog->showPage(WatcherSettingsDialog::kAgentsPage);
    auto *agents = dialog->findChild<AgentsDialog *>();
    QVERIFY(agents && agents->isVisible());
    QTest::keyClick(agents, Qt::Key_Escape);
    QVERIFY(!dialog->isVisible());
    QVERIFY(watcher.config().summaries.automatic);

    // Hooks start what the logon entry starts.
    dialog = open();
    part<QCheckBox>(dialog, "startAtSignIn")->setChecked(true);
    part<QPushButton>(dialog, "ok")->click();
    QCOMPARE(watcher.autostart()->state(), Autostart::State::On);
    QFile file(m_paths->watcherStartFile());
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QString program = QJsonDocument::fromJson(file.readAll())["program"_L1].toString();
    QVERIFY2(program.contains("highraven-collector-tray"_L1), qPrintable(program));
    file.close();
    dialog = open();
    part<QCheckBox>(dialog, "startAtSignIn")->setChecked(false);
    part<QPushButton>(dialog, "ok")->click();
    QVERIFY(!QFile::exists(m_paths->watcherStartFile()));
}

void ProgramTraysTest::watcherOfATestCopy()
{
    Watcher watcher(*m_paths, Watcher::systemOptions(*m_paths, true));
    QCOMPARE(watcher.start(), InstanceLock::Result::Taken);
    FakeTrayPlace place;
    Tray tray(watcherTray(watcher, *m_paths), place.place(), Tray::Timing());
    entry(tray.menu(), u"Settings"_s)->trigger();
    const WatcherSettingsDialog *dialog = shownOf<WatcherSettingsDialog>().value(0);
    QVERIFY(dialog);
    QVERIFY(!part<QCheckBox>(dialog, "startAtSignIn")->isEnabled());
}

// Connecting the app to a collector of another folder, which is open for pairing.
void ProgramTraysTest::pairsFromTheMenus()
{
    const TestFolder other;
    const AppPaths there(other.path());
    QVERIFY(letTheSystemChooseThePort(there));
    Collector collector(there, Collector::Options());
    QVERIFY2(collector.start() == InstanceLock::Result::Taken, qPrintable(collector.errorString()));
    Watcher watcher(*m_paths, Watcher::Options());
    QCOMPARE(watcher.start(), InstanceLock::Result::Taken);
    FakeTrayPlace place;
    Tray watcherIcon(watcherTray(watcher, *m_paths), place.place(), Tray::Timing());

    // Neither dialog holds up the program, so both can be in this one.
    PairMachineDialog allowing(PairMachineDialog::ownerOf(there));
    allowing.show();
    QTRY_VERIFY(collector.pairing().isOpen());
    entry(watcherIcon.menu(), u"Connect to a Collector"_s)->trigger();
    entry(watcherIcon.menu(), u"Connect to a Collector"_s)->trigger(); // the same one again
    QCOMPARE(shownOf<ConnectDialog>().size(), 1);
    QCOMPARE(shownOf<WatcherSettingsDialog>().size(), 0); // in no test by itself
    ConnectDialog *connecting = shownOf<ConnectDialog>().first();
    connecting->findChild<QLineEdit *>(u"address"_s)
        ->setText(u"127.0.0.1:%1"_s.arg(collector.port()));
    connecting->findChild<QPushButton *>(u"next"_s)->click();
    auto *yes = allowing.findChild<QPushButton *>(u"allow"_s);
    QTRY_VERIFY(yes->isVisible() && yes->isEnabled());
    yes->click();
    connecting->findChild<QPushButton *>(u"next"_s)->click();
    QTRY_COMPARE(shownOf<ConnectDialog>().size(), 0);
    QTRY_COMPARE(watcher.collectors().links().size(), std::size_t(1));
    QTRY_VERIFY(watcher.collectors().links().front()->isAnswering());
    QCOMPARE(collector.status()["machines"_L1].toInteger(), 1);
}

// docs/one-app.md, "The icon and the settings".
void ProgramTraysTest::oneApp()
{
    using State = CollectorStarter::State;
    const LeftOver left{*m_paths};
    QVERIFY(makePrimary(*m_paths));
    Watcher watcher(*m_paths, Watcher::Options());
    QCOMPARE(watcher.start(), InstanceLock::Result::Taken);
    TestOwnCollector collector(*m_paths, quickCollector());
    FakeTrayPlace place;
    Tray::Timing timing;
    timing.look = std::chrono::milliseconds(20);
    Tray tray(watcherTray(watcher, *m_paths, &collector), place.place(), timing);
    // One icon, with the lines of both: the tool tip is too short for them with a test folder.
    const auto shows = [&tray](const QString &part) {
        emit tray.menu().aboutToShow();
        return hasEntry(tray.menu(), part);
    };
    QTRY_VERIFY_WITH_TIMEOUT(shows(u"Sessions kept on this computer: running"_s), kLongMs);
    QVERIFY(place.icon->toolTip.contains("High Raven Collector"_L1));
    QVERIFY(hasEntry(tray.menu(), u"Stop Collector"_s));
    QVERIFY(hasEntry(tray.menu(), u"Connect to a Collector"_s));
    QVERIFY(!hasEntry(tray.menu(), u"Pair a Machine"_s)); // only programs of this computer reach it

    // Off: as Watcher alone.
    QString error;
    QVERIFY(collector.setRole(CollectorRole::Off, &error));
    QTRY_VERIFY_WITH_TIMEOUT(
        collector.starter().state() == State::Off && !collector.starter().isStopping(), kLongMs);
    QVERIFY(!isProgramRunning(*m_paths, App::Collector));
    emit tray.menu().aboutToShow();
    QVERIFY(hasEntry(tray.menu(), u"Stop Collector"_s));
    QVERIFY(!shows(u"Sessions kept on this computer"_s));
}

// The tray counts the sessions that depend on me, and not a finished turn (M19), nor a pull
// request's trouble while the session is at work (M20).
void ProgramTraysTest::countsWhatDependsOnMe()
{
    const LeftOver left{*m_paths};
    FakeGitHub github;
    github.tokens.insert("SECRET-1", {});
    FakeGitHub::Pull pull;
    pull.title = u"Fix the login"_s;
    pull.headBranch = u"fix-login"_s;
    pull.headSha = kFixSha;
    pull.mergeable = u"CONFLICTING"_s;
    FakeGitHub::Repository repository;
    repository.pulls.insert(12, pull);
    repository.commits.insert(kFixSha, {FakeGitHub::passed(u"test"_s)});
    github.repositories.insert(u"example/shop"_s, repository);
    QVERIFY(makePrimary(*m_paths, {QJsonObject{{"host"_L1, "github.com"_L1},
                                               {"kind"_L1, "github"_L1},
                                               {"api"_L1, github.address()},
                                               {"token"_L1, "SECRET-1"_L1}}}));
    Watcher watcher(*m_paths, Watcher::Options());
    QCOMPARE(watcher.start(), InstanceLock::Result::Taken);
    TestOwnCollector collector(*m_paths, quickCollector());
    FakeTrayPlace place;
    Tray::Timing timing;
    timing.look = std::chrono::milliseconds(20);
    Tray tray(watcherTray(watcher, *m_paths, &collector), place.place(), timing);
    const auto shows = [&tray](const QString &part) {
        emit tray.menu().aboutToShow();
        return hasEntry(tray.menu(), part);
    };
    QTRY_VERIFY_WITH_TIMEOUT(shows(u"Sessions kept on this computer: running"_s), kLongMs);
    const auto states = [this] {
        QStringList states;
        const QJsonArray sessions = askCollector(*m_paths, "GET", "/sessions")
                                        .json()
                                        .value_or(QJsonObject())
                                        .value("sessions"_L1)
                                        .toArray();
        for (const QJsonValue &session : sessions)
            states << session["state"_L1].toString();
        states.sort();
        return states;
    };

    // A finished turn asked nothing.
    QVERIFY(report(*m_paths, u"s1"_s, {EventType::TurnStart, EventType::TurnEnd}));
    QTRY_COMPARE_WITH_TIMEOUT(states(), QStringList{u"finished"_s}, kLongMs);
    QTRY_VERIFY_WITH_TIMEOUT(collector.starter().status().contains("depend_on_you"_L1), kLongMs);
    QVERIFY(!shows(u"depend"_s));

    // A turn that failed waits on me.
    QVERIFY(report(*m_paths, u"s2"_s, {EventType::TurnStart, EventType::TurnError}));
    QTRY_COMPARE_WITH_TIMEOUT(states(), (QStringList{u"error"_s, u"finished"_s}), kLongMs);
    QTRY_VERIFY_WITH_TIMEOUT(shows(u"1 session depends on you"_s), kLongMs);

    // A conflict on its pull request does not count, whether the session is at work on it...
    const Repo shop{u"."_s, u"github.com/example/shop"_s, u"fix-login"_s, kFixSha, {}};
    QVERIFY(report(*m_paths, u"s3"_s, {EventType::TurnStart}, {shop}));
    const auto afterWork = [this] {
        return askCollector(*m_paths, "GET", "/sessions/claude:s3")
            .json()
            .value_or(QJsonObject())
            .value("status_after_work"_L1)["kind"_L1]
            .toString();
    };
    QTRY_COMPARE_WITH_TIMEOUT(afterWork(), u"pr_blocked"_s, kLongMs);
    QVERIFY(shows(u"1 session depends on you"_s));
    // ...or stopped, long enough ago, and left it.
    QVERIFY(report(*m_paths, u"s3"_s, {EventType::TurnStart, EventType::TurnEnd}, {shop}));
    QTRY_COMPARE_WITH_TIMEOUT(askCollector(*m_paths, "GET", "/sessions/claude:s3")
                                  .json()
                                  .value_or(QJsonObject())
                                  .value("status"_L1)["kind"_L1]
                                  .toString(),
                              u"pr_blocked"_s, kLongMs);
    QCOMPARE(afterWork(), QString());
    QVERIFY(report(*m_paths, u"s4"_s, {EventType::TurnStart, EventType::TurnError}));
    QTRY_VERIFY_WITH_TIMEOUT(shows(u"2 sessions depend on you"_s), kLongMs);
}

void ProgramTraysTest::oneAppSettings()
{
    using State = CollectorStarter::State;
    const LeftOver left{*m_paths};
    QVERIFY(makePrimary(*m_paths));
    Watcher watcher(*m_paths, Watcher::Options());
    QCOMPARE(watcher.start(), InstanceLock::Result::Taken);
    TestOwnCollector collector(*m_paths, quickCollector());
    QTRY_COMPARE_WITH_TIMEOUT(collector.starter().state(), State::Running, kLongMs);
    FakeTrayPlace place;
    Tray tray(watcherTray(watcher, *m_paths, &collector), place.place(), Tray::Timing());
    const auto open = [&tray] {
        entry(tray.menu(), u"Settings"_s)->trigger();
        return shownOf<WatcherSettingsDialog>().value(0);
    };
    const auto isClosed = [](const QDialog *dialog) {
        return waitUntil([dialog] { return !dialog->isVisible(); }, kLong);
    };
    const auto file = [this] {
        QFile in(m_paths->configFile(App::Collector));
        return in.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(in.readAll()).object()
                                            : QJsonObject();
    };

    // Watcher's pages, then the collector's.
    WatcherSettingsDialog *dialog = open();
    QVERIFY(dialog);
    QVERIFY(waitUntil([dialog] { return dialog->isLoaded(); }, kLong));
    const auto *pages = dialog->findChild<QTabWidget *>();
    QStringList titles;
    for (int i = 0; i < pages->count(); ++i)
        titles << pages->tabText(i);
    QCOMPARE(titles,
             (QStringList{u"General"_s, u"Coding Agents"_s, u"Summaries"_s, u"Account Usage"_s,
                          u"Role"_s, u"Paired Machines"_s, u"Categories"_s, u"GitHub and GitLab"_s,
                          u"Notifications"_s, u"Time Limits"_s}));
    auto *role = part<QComboBox>(dialog, "role");
    QCOMPARE(CollectorRole(role->currentData().toInt()), CollectorRole::Primary);
    part<QCheckBox>(dialog, "error")->setChecked(true);
    part<QLineEdit>(dialog, "name")->setText(u"Attic"_s);
    const qint64 before = collector.starter().processId();
    part<QPushButton>(dialog, "ok")->click();
    QVERIFY(isClosed(dialog));
    QCOMPARE(file()["name"_L1].toString(), u"Attic"_s);
    QVERIFY(file()["notify"_L1]["error"_L1].toBool());
    // A new name needs a start again.
    QTRY_VERIFY_WITH_TIMEOUT(collector.starter().state() == State::Running &&
                                 collector.starter().processId() != before,
                             kLongMs);

    // Off stops it, and keeps its settings.
    dialog = open();
    QVERIFY(waitUntil([dialog] { return dialog->isLoaded(); }, kLong));
    QCOMPARE(part<QLineEdit>(dialog, "name")->text(), u"Attic"_s);
    role = part<QComboBox>(dialog, "role");
    const auto *change = part<QLabel>(dialog, "roleChange");
    QVERIFY(!change->isVisible());
    role->setCurrentIndex(role->findData(int(CollectorRole::Off)));
    dialog->showPage(WatcherSettingsDialog::kCollectorPage);
    QVERIFY(change->isVisible());
    part<QPushButton>(dialog, "ok")->click();
    QVERIFY(isClosed(dialog));
    QCOMPARE(file()["role"_L1].toString(), u"off"_s);
    QCOMPARE(file()["name"_L1].toString(), u"Attic"_s);
    QTRY_VERIFY_WITH_TIMEOUT(
        collector.starter().state() == State::Off && !collector.starter().isStopping(), kLongMs);
    QVERIFY(!isProgramRunning(*m_paths, App::Collector));

    // While it is Off, only its role shows; choosing Primary starts it.
    dialog = open();
    QVERIFY(dialog->isLoaded());
    QVERIFY(!dialog->findChild<QWidget *>(u"notifications"_s));
    QVERIFY(!dialog->findChild<QLineEdit *>(u"name"_s));
    QVERIFY(dialog->findChild<QLabel *>(u"collectorData"_s)); // what it stored stays
    role = part<QComboBox>(dialog, "role");
    QCOMPARE(CollectorRole(role->currentData().toInt()), CollectorRole::Off);
    role->setCurrentIndex(role->findData(int(CollectorRole::Primary)));
    part<QPushButton>(dialog, "ok")->click();
    QVERIFY(isClosed(dialog));
    QCOMPARE(file()["role"_L1].toString(), u"primary"_s);
    QTRY_COMPARE_WITH_TIMEOUT(collector.starter().state(), State::Running, kLongMs);
    collector.stopNow();
}

// The collector's own pages, over the collector program that the app runs in a process of its own
// (docs/one-app.md, "Settings through the API").
void ProgramTraysTest::collectorPages()
{
    using State = CollectorStarter::State;
    const LeftOver left{*m_paths};
    QVERIFY(makePrimary(*m_paths));
    Watcher watcher(*m_paths, Watcher::Options());
    QCOMPARE(watcher.start(), InstanceLock::Result::Taken);
    TestOwnCollector collector(*m_paths, quickCollector());
    QTRY_COMPARE_WITH_TIMEOUT(collector.starter().state(), State::Running, kLongMs);
    const auto open = [this, &watcher, &collector] {
        auto dialog = std::make_unique<WatcherSettingsDialog>(watcher, *m_paths, QDir::homePath(),
                                                              &collector);
        dialog->show();
        dialog->showPage(WatcherSettingsDialog::kCollectorPage);
        return dialog;
    };
    const auto isLoaded = [](const WatcherSettingsDialog &dialog) {
        return waitUntil([&dialog] { return dialog.isLoaded(); }, kLong);
    };
    const auto isClosed = [](const QDialog &dialog) {
        return waitUntil([&dialog] { return !dialog.isVisible(); }, kLong);
    };
    const auto file = [this] {
        QFile in(m_paths->configFile(App::Collector));
        return in.open(QIODevice::ReadOnly) ? in.readAll() : QByteArray();
    };
    const auto settings = [this] {
        const PinnedAnswer answer = askCollector(*m_paths, "GET", "/settings");
        return answer.json().value_or(QJsonObject());
    };
    // The same collector, which has not started again.
    const qint64 first = collector.starter().processId();
    const auto isTheFirst = [&collector, first] {
        return collector.starter().state() == State::Running &&
               collector.starter().processId() == first;
    };

    // Nothing is written for a look.
    const QByteArray asItWas = file();
    auto dialog = open();
    QVERIFY(isLoaded(*dialog));
    QCOMPARE(part<QSpinBox>(dialog.get(), "port")->value(), 0);
    QCOMPARE(part<QComboBox>(dialog.get(), "listen")->currentData().toString(), u"127.0.0.1"_s);
    QVERIFY(part<QComboBox>(dialog.get(), "listen")->isEnabled());
    QVERIFY(part<QCheckBox>(dialog.get(), "otherComputers")->isHidden()); // a secondary's alone
    part<QPushButton>(dialog.get(), "ok")->click();
    QVERIFY(isClosed(*dialog));
    QCOMPARE(file(), asItWas);

    // These count at once.
    dialog = open();
    QVERIFY(isLoaded(*dialog));
    part<QCheckBox>(dialog.get(), "error")->setChecked(true);
    part<DurationField>(dialog.get(), "after")->setValue(std::chrono::seconds(90));
    QVERIFY(part<DurationField>(dialog.get(), "canWaitAfter")->value() == std::chrono::minutes(1));
    part<DurationField>(dialog.get(), "canWaitAfter")->setValue(std::chrono::minutes(2));
    // Phones only when away, which one computer alone can tell.
    auto *computers = part<QComboBox>(dialog.get(), "computers");
    auto *phones = part<QComboBox>(dialog.get(), "phones");
    auto *awayAfter = part<DurationField>(dialog.get(), "awayAfter");
    QCOMPARE(phones->currentIndex(), 0);
    QVERIFY(phones->isEnabled());
    QVERIFY(!awayAfter->isEnabled());
    QVERIFY(awayAfter->value() == std::chrono::minutes(5));
    phones->setCurrentIndex(1);
    QVERIFY(awayAfter->isEnabled());
    computers->setCurrentIndex(1);
    QCOMPARE(phones->currentIndex(), 0);
    QVERIFY(!phones->isEnabled() && !awayAfter->isEnabled());
    computers->setCurrentIndex(0);
    QVERIFY(phones->isEnabled());
    phones->setCurrentIndex(1);
    awayAfter->setValue(std::chrono::minutes(10));
    part<DurationField>(dialog.get(), "stuckLimit")->setValue(std::chrono::hours(1));
    QVERIFY(part<DurationField>(dialog.get(), "prAfterWork")->value() == std::chrono::minutes(1));
    part<DurationField>(dialog.get(), "prAfterWork")->setValue(std::chrono::minutes(3));
    part<DurationField>(dialog.get(), "archiveIdle")->setValue({});
    QVERIFY(part<DurationField>(dialog.get(), "keepSessions")->value() == std::chrono::days(365));
    part<DurationField>(dialog.get(), "keepSessions")->setValue(std::chrono::days(90));
    part<QLineEdit>(dialog.get(), "ntfy")->setText(u"no address"_s);
    part<QPushButton>(dialog.get(), "ok")->click();
    QVERIFY(waitUntil(
        [&dialog] { return part<QLabel>(dialog.get(), "problem")->text().contains("ntfy"_L1); },
        kLong));
    QVERIFY(dialog->isVisible());
    QVERIFY(part<QLineEdit>(dialog.get(), "ntfy")->isVisible()); // its page is in front
    QCOMPARE(file(), asItWas);
    part<QLineEdit>(dialog.get(), "ntfy")->setText(u"https://ntfy.example/topic"_s);
    QTest::keyClicks(part<QLineEdit>(dialog.get(), "ntfyToken"), u"tk_example"_s);
    part<QPushButton>(dialog.get(), "ok")->click();
    QVERIFY(isClosed(*dialog));
    const QJsonObject written = QJsonDocument::fromJson(file()).object();
    QCOMPARE(written["role"_L1].toString(), u"primary"_s);
    QCOMPARE(written["listen"_L1].toString(), u"127.0.0.1"_s);
    QCOMPARE(written["notify"_L1].toObject(), (QJsonObject{{"error"_L1, true},
                                                           {"after"_L1, "90s"_L1},
                                                           {"can_wait_after"_L1, "2m"_L1},
                                                           {"phones"_L1, "away"_L1},
                                                           {"away_after"_L1, "10m"_L1}}));
    QCOMPARE(written["rules"_L1].toObject(), (QJsonObject{{"stuck"_L1, "1h"_L1},
                                                          {"pr_after_work"_L1, "3m"_L1},
                                                          {"archive_idle"_L1, "0"_L1},
                                                          {"keep_sessions"_L1, "90d"_L1}}));
    QCOMPARE(written["ntfy"_L1].toObject(),
             (QJsonObject{{"address"_L1, "https://ntfy.example/topic"_L1},
                          {"token"_L1, "tk_example"_L1}}));
    // The collector runs with them.
    QJsonObject now = settings();
    QCOMPARE(now["rules"_L1]["stuck"_L1].toString(), u"1h"_s);
    QCOMPARE(now["rules"_L1]["pr_after_work"_L1].toString(), u"3m"_s);
    QCOMPARE(now["notify"_L1]["error"_L1].toBool(), true);
    QCOMPARE(now["notify"_L1]["phones"_L1].toString(), u"away"_s);
    QCOMPARE(now["ntfy"_L1]["address"_L1].toString(), u"https://ntfy.example/topic"_s);
    QVERIFY(now["ntfy"_L1]["has_token"_L1].toBool());
    QVERIFY(!QJsonDocument(now).toJson().contains("tk_example"));
    QVERIFY(isTheFirst());

    // The token is never shown, and stays.
    dialog = open();
    QVERIFY(isLoaded(*dialog));
    QCOMPARE(part<QLineEdit>(dialog.get(), "ntfy")->text(), u"https://ntfy.example/topic"_s);
    QCOMPARE(part<QLineEdit>(dialog.get(), "ntfyToken")->text(), QString());
    QVERIFY(part<DurationField>(dialog.get(), "archiveIdle")->value() ==
            std::chrono::milliseconds());
    part<DurationField>(dialog.get(), "stale")->setValue(std::chrono::days(1));
    part<QPushButton>(dialog.get(), "ok")->click();
    QVERIFY(isClosed(*dialog));
    const QJsonObject again = QJsonDocument::fromJson(file()).object();
    QCOMPARE(again["ntfy"_L1]["token"_L1].toString(), u"tk_example"_s);
    QCOMPARE(again["rules"_L1]["stale"_L1].toString(), u"1d"_s);
    QCOMPARE(settings()["rules"_L1]["stale"_L1].toString(), u"1d"_s);

    // A port that is taken would leave no collector.
    QTcpServer other;
    QVERIFY(other.listen(QHostAddress::LocalHost));
    dialog = open();
    QVERIFY(isLoaded(*dialog));
    const QByteArray before = file();
    auto *ok = part<QPushButton>(dialog.get(), "ok");
    const auto *restart = part<QLabel>(dialog.get(), "restart");
    QVERIFY(!restart->isVisible());
    part<QSpinBox>(dialog.get(), "port")->setValue(other.serverPort());
    QVERIFY(restart->isVisible());
    ok->click();
    const auto *problem = part<QLabel>(dialog.get(), "problem");
    QVERIFY(waitUntil([problem] { return problem->isVisible(); }, kLong));
    QVERIFY2(problem->text().contains("port"_L1), qPrintable(problem->text()));
    QVERIFY(dialog->isVisible());
    QVERIFY(restart->isVisible()); // its page is in front
    QCOMPARE(file(), before);
    QVERIFY(isTheFirst());
    part<QSpinBox>(dialog.get(), "port")->setValue(0);
    QVERIFY(!restart->isVisible());

    // A new name needs a start again, which the app does.
    part<QLineEdit>(dialog.get(), "name")->setText(u"Attic"_s);
    QVERIFY(restart->isVisible());
    ok->click();
    QVERIFY(isClosed(*dialog));
    QCOMPARE(QJsonDocument::fromJson(file())["name"_L1].toString(), u"Attic"_s);
    QTRY_VERIFY_WITH_TIMEOUT(collector.starter().state() == State::Running &&
                                 collector.starter().processId() != first,
                             kLongMs);
    dialog = open();
    QVERIFY(isLoaded(*dialog));
    QCOMPARE(part<QLineEdit>(dialog.get(), "name")->text(), u"Attic"_s);
    QVERIFY(!part<QLabel>(dialog.get(), "restart")->isVisible());

    // Its other pages speak to it too.
    QVERIFY(dialog->findChild<MachinesDialog *>());
    auto *pages = dialog->findChild<QTabWidget *>();
    const auto *tokens = dialog->findChild<ForgeTokensDialog *>();
    QVERIFY(tokens);
    pages->setCurrentIndex(pages->indexOf(tokens));
    QTRY_VERIFY_WITH_TIMEOUT(part<QPushButton>(tokens, "addToken")->isEnabled(), kLongMs);
    dialog.reset();
    collector.stopNow();
}

// What a secondary copies is shown, and changed on the primary alone (docs/one-app.md, "The icon
// and the settings").
void ProgramTraysTest::pagesOfASecondary()
{
    using State = CollectorStarter::State;
    const LeftOver left{*m_paths};
    const QString folder = m_paths->dataFolder(App::Collector);
    QVERIFY(ensurePrivateFolder(folder));
    {
        QFile config(QDir(folder).filePath(u"config.json"_s));
        const QByteArray json = R"({"role": "secondary", "listen": "127.0.0.1", "port": 0,
            "primary": {"name": "Home", "fingerprint": ")" +
                                QByteArray(64, 'a') + R"("}})";
        QVERIFY(config.open(QIODevice::WriteOnly) && config.write(json) == json.size());
    }
    Watcher watcher(*m_paths, Watcher::Options());
    QCOMPARE(watcher.start(), InstanceLock::Result::Taken);
    TestOwnCollector collector(*m_paths, quickCollector());
    QCOMPARE(collector.role(), CollectorRole::Secondary);
    QCOMPARE(collector.primary(), u"Home"_s);
    QTRY_COMPARE_WITH_TIMEOUT(collector.starter().state(), State::Running, kLongMs);
    const auto file = [this] {
        QFile in(m_paths->configFile(App::Collector));
        return in.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(in.readAll()).object()
                                            : QJsonObject();
    };
    const QJsonObject before = file();

    auto dialog =
        std::make_unique<WatcherSettingsDialog>(watcher, *m_paths, QDir::homePath(), &collector);
    dialog->show();
    dialog->showPage(WatcherSettingsDialog::kCollectorPage);
    QVERIFY(waitUntil([&dialog] { return dialog->isLoaded(); }, kLong));

    // It stays a secondary here.
    auto *role = part<QComboBox>(dialog.get(), "role");
    QCOMPARE(CollectorRole(role->currentData().toInt()), CollectorRole::Secondary);
    QVERIFY(role->currentText().contains("Home"_L1));
    const auto *items = qobject_cast<QStandardItemModel *>(role->model());
    QVERIFY(items);
    QVERIFY(!items->item(role->findData(int(CollectorRole::Primary)))->isEnabled());
    QVERIFY(items->item(role->findData(int(CollectorRole::Off)))->isEnabled());
    QVERIFY(!part<QComboBox>(dialog.get(), "listen")->isEnabled());
    QVERIFY(!part<QLabel>(dialog.get(), "listenHere")->isHidden());
    // How the copying goes: this computer has no token of the primary for it.
    const auto *copyState = part<QLabel>(dialog.get(), "copyState");
    QVERIFY(!copyState->isHidden());
    QVERIFY2(copyState->text().contains("no token of \"Home\""_L1), qPrintable(copyState->text()));
    QVERIFY2(copyState->text().contains("Not copied yet"_L1), qPrintable(copyState->text()));
    QVERIFY(part<QLineEdit>(dialog.get(), "name")->isEnabled()); // its own

    // Its switch, off at first, which lets it be reached as its settings say (docs/one-app.md, "A
    // secondary for other computers").
    auto *others = part<QCheckBox>(dialog.get(), "otherComputers");
    QVERIFY(!others->isHidden());
    QVERIFY(others->isEnabled());
    QVERIFY(!others->isChecked());
    others->setChecked(true);
    QVERIFY(part<QComboBox>(dialog.get(), "listen")->isEnabled());
    QVERIFY(part<QLabel>(dialog.get(), "listenHere")->isHidden());
    QVERIFY(!part<QLabel>(dialog.get(), "restart")->isHidden());
    others->setChecked(false);
    QVERIFY(!part<QComboBox>(dialog.get(), "listen")->isEnabled());
    QVERIFY(!part<QLabel>(dialog.get(), "listenHere")->isHidden());
    QVERIFY(part<QLabel>(dialog.get(), "restart")->isHidden());

    // The copied pages are off, and say where they are changed.
    for (const char *name : {"needsInput", "error", "ciFailed"})
        QVERIFY2(!part<QCheckBox>(dialog.get(), name)->isEnabled(), name);
    for (const char *name :
         {"after", "canWaitAfter", "guessAfter", "awayAfter", "stuckLimit", "keepEvents",
          "keepSessions"})
        QVERIFY2(!part<DurationField>(dialog.get(), name)->isEnabled(), name);
    for (const char *name : {"computers", "phones"})
        QVERIFY2(!part<QComboBox>(dialog.get(), name)->isEnabled(), name);
    for (const char *name : {"copiedNotifications", "copiedLimits"}) {
        const auto *copied = part<QLabel>(dialog.get(), name);
        QVERIFY2(!copied->isHidden(), name);
        QVERIFY2(copied->text().contains("\"Home\""_L1), qPrintable(copied->text()));
        QVERIFY2(copied->text().contains("Not copied yet"_L1), qPrintable(copied->text()));
    }
    // ntfy is its own, and unused while it is a secondary.
    QVERIFY(part<QLineEdit>(dialog.get(), "ntfy")->isEnabled());
    QVERIFY(!part<QLabel>(dialog.get(), "ntfyUnused")->isHidden());

    auto *pages = dialog->findChild<QTabWidget *>();
    auto *tokens = dialog->findChild<ForgeTokensDialog *>();
    QVERIFY(tokens);
    pages->setCurrentIndex(pages->indexOf(tokens));
    const auto *copied = part<QLabel>(tokens, "copied");
    QTRY_VERIFY_WITH_TIMEOUT(!copied->isHidden(), kLongMs);
    QVERIFY(copied->text().contains("Home"_L1));
    QVERIFY(!part<QPushButton>(tokens, "addToken")->isEnabled());
    auto *categories = dialog->findChild<CategoriesDialog *>();
    QVERIFY(categories);
    pages->setCurrentIndex(pages->indexOf(categories));
    QTRY_VERIFY_WITH_TIMEOUT(!part<QLabel>(categories, "copied")->isHidden(), kLongMs);
    QVERIFY(!part<QPushButton>(categories, "newCategory")->isEnabled());

    part<QLineEdit>(dialog.get(), "ntfy")->setText(u"https://ntfy.example/topic"_s);
    part<QPushButton>(dialog.get(), "ok")->click();
    QVERIFY(waitUntil([&dialog] { return !dialog->isVisible(); }, kLong));
    QJsonObject wanted = before;
    wanted.insert("ntfy"_L1, QJsonObject{{"address"_L1, "https://ntfy.example/topic"_L1}});
    QCOMPARE(file(), wanted);

    // Turned on, it starts again.
    const qint64 first = collector.starter().processId();
    dialog =
        std::make_unique<WatcherSettingsDialog>(watcher, *m_paths, QDir::homePath(), &collector);
    dialog->show();
    dialog->showPage(WatcherSettingsDialog::kCollectorPage);
    QVERIFY(waitUntil([&dialog] { return dialog->isLoaded(); }, kLong));
    part<QCheckBox>(dialog.get(), "otherComputers")->setChecked(true);
    part<QPushButton>(dialog.get(), "ok")->click();
    QVERIFY(waitUntil([&dialog] { return !dialog->isVisible(); }, kLong));
    wanted.insert("other_computers"_L1, true);
    QCOMPARE(file(), wanted);
    QTRY_VERIFY_WITH_TIMEOUT(collector.starter().state() == State::Running &&
                                 collector.starter().processId() != first,
                             kLongMs);
    dialog =
        std::make_unique<WatcherSettingsDialog>(watcher, *m_paths, QDir::homePath(), &collector);
    dialog->show();
    dialog->showPage(WatcherSettingsDialog::kCollectorPage);
    QVERIFY(waitUntil([&dialog] { return dialog->isLoaded(); }, kLong));
    QVERIFY(part<QCheckBox>(dialog.get(), "otherComputers")->isChecked());
    QVERIFY(part<QComboBox>(dialog.get(), "listen")->isEnabled());
    QVERIFY(part<QLabel>(dialog.get(), "restart")->isHidden());
    dialog.reset();
    collector.stopNow();
}

// "Work without it too" at the end of Connect to a Collector (docs/one-app.md, "Becoming a
// secondary"): the primary's owner ticks it beside Allow, and this computer's collector copies from
// it then.
void ProgramTraysTest::becomesASecondaryWhenPairing()
{
    using State = CollectorStarter::State;
    const LeftOver left{*m_paths};
    QVERIFY(makePrimary(*m_paths));
    const TestFolder other;
    const AppPaths there(other.path());
    QVERIFY(configure(there, named(u"Home"_s)));
    Collector home(there, Collector::Options());
    QVERIFY2(home.start() == InstanceLock::Result::Taken, qPrintable(home.errorString()));
    Watcher watcher(*m_paths, Watcher::Options());
    QCOMPARE(watcher.start(), InstanceLock::Result::Taken);
    TestOwnCollector collector(*m_paths, quickCollector());
    QTRY_COMPARE_WITH_TIMEOUT(collector.starter().state(), State::Running, kLongMs);
    QTRY_VERIFY_WITH_TIMEOUT(collector.wasUsed(), kLongMs);
    const qint64 first = collector.starter().processId();
    FakeTrayPlace place;
    Tray tray(watcherTray(watcher, *m_paths, &collector), place.place(), Tray::Timing());

    PairMachineDialog allowing(PairMachineDialog::ownerOf(there));
    allowing.show();
    QTRY_VERIFY(home.pairing().isOpen());
    entry(tray.menu(), u"Connect to a Collector"_s)->trigger();
    ConnectDialog *connecting = shownOf<ConnectDialog>().value(0);
    QVERIFY(connecting);
    auto *secondary = part<QCheckBox>(connecting, "secondary");
    QVERIFY(secondary->isVisible());
    QVERIFY(!secondary->isChecked()); // only on purpose
    const auto *note = part<QLabel>(connecting, "secondaryNote");
    QVERIFY(note->isVisible());
    QVERIFY(!note->text().contains("replaced"_L1));
    secondary->setChecked(true);
    // This computer's collector has settings of its own, which go.
    QVERIFY2(note->text().contains("replaced"_L1), qPrintable(note->text()));
    part<QLineEdit>(connecting, "address")->setText(u"127.0.0.1:%1"_s.arg(home.port()));
    part<QPushButton>(connecting, "next")->click();
    auto *tick = part<QCheckBox>(&allowing, "secondary");
    QTRY_VERIFY(tick->isVisible());
    QVERIFY(part<QLabel>(connecting, "asking")->isVisible());
    tick->setChecked(true);
    auto *yes = part<QPushButton>(&allowing, "allow");
    QTRY_VERIFY(yes->isEnabled());
    yes->click();
    part<QPushButton>(connecting, "next")->click();
    QTRY_COMPARE(shownOf<ConnectDialog>().size(), 0);
    QCOMPARE(home.machines().list().first().secondary, u"allowed"_s);

    // Its token is where its collector finds it, which copies from it now.
    const auto primary = pairedWith(*m_paths, u"Home"_s);
    QVERIFY(primary);
    QCOMPARE(kindOfToken(primary->collectorToken), TokenKind::Collector);
    QCOMPARE(collector.role(), CollectorRole::Secondary);
    QCOMPARE(collector.primary(), u"Home"_s);
    QJsonObject written;
    {
        // Not open while the collector writes it: Windows would refuse to replace it.
        QFile file(m_paths->configFile(App::Collector));
        QVERIFY(file.open(QIODevice::ReadOnly));
        written = QJsonDocument::fromJson(file.readAll()).object();
    }
    QCOMPARE(written["role"_L1].toString(), u"secondary"_s);
    QCOMPARE(written["primary"_L1]["name"_L1].toString(), u"Home"_s);
    QCOMPARE(written["primary"_L1]["fingerprint"_L1].toString(), primary->id.toString());
    QTRY_VERIFY_WITH_TIMEOUT(collector.starter().state() == State::Running &&
                                 collector.starter().processId() != first,
                             kLongMs);
    QJsonObject settings;
    const auto copied = [this, &settings] {
        settings = askCollector(*m_paths, "GET", "/settings").json().value_or(QJsonObject());
        return settings["role"_L1] == "secondary"_L1 &&
               settings["copy"_L1]["state"_L1] == "copied"_L1;
    };
    QVERIFY2(waitUntil(copied, kLong), QJsonDocument(settings).toJson().constData());
    allowing.close();
    collector.stopNow();
}

// Secondary on the page Collector, for a computer that is paired already: it asks the primary,
// and waits for its owner's yes.
void ProgramTraysTest::becomesASecondaryOnThePage()
{
    using State = CollectorStarter::State;
    const LeftOver left{*m_paths};
    QVERIFY(makePrimary(*m_paths));
    const TestFolder other;
    const AppPaths there(other.path());
    QVERIFY(configure(there, named(u"Home"_s)));
    Collector home(there, Collector::Options());
    QVERIFY2(home.start() == InstanceLock::Result::Taken, qPrintable(home.errorString()));
    // A secondary, which is never copied from.
    const TestFolder third;
    const AppPaths elsewhere(third.path());
    QVERIFY(configure(elsewhere, named(u"Office"_s)));
    auto office = std::make_unique<Collector>(elsewhere, Collector::Options());
    QVERIFY2(office->start() == InstanceLock::Result::Taken, qPrintable(office->errorString()));
    QVERIFY(pairQuietly(*m_paths, home));
    QVERIFY(pairQuietly(*m_paths, *office));
    const quint16 port = office->port();
    office.reset();
    QJsonObject ofASecondary = named(u"Office"_s, port);
    ofASecondary.insert("role"_L1, "secondary"_L1);
    ofASecondary.insert("primary"_L1,
                        QJsonObject{{"name"_L1, "Away"_L1}, {"fingerprint"_L1, QString(64, u'a')}});
    QVERIFY(configure(elsewhere, ofASecondary));
    office = std::make_unique<Collector>(elsewhere, Collector::Options());
    QVERIFY2(office->start() == InstanceLock::Result::Taken, qPrintable(office->errorString()));

    Watcher watcher(*m_paths, Watcher::Options());
    QCOMPARE(watcher.start(), InstanceLock::Result::Taken);
    TestOwnCollector collector(*m_paths, quickCollector());
    QTRY_COMPARE_WITH_TIMEOUT(collector.starter().state(), State::Running, kLongMs);
    QTRY_VERIFY_WITH_TIMEOUT(collector.wasUsed(), kLongMs);
    const qint64 first = collector.starter().processId();
    auto dialog =
        std::make_unique<WatcherSettingsDialog>(watcher, *m_paths, QDir::homePath(), &collector);
    SecondaryRequest::Options often;
    often.askEvery = std::chrono::milliseconds(50);
    dialog->setSecondaryOptions(often);
    dialog->show();
    dialog->showPage(WatcherSettingsDialog::kCollectorPage);
    QVERIFY(waitUntil([&dialog] { return dialog->isLoaded(); }, kLong));

    auto *role = part<QComboBox>(dialog.get(), "role");
    auto *primary = part<QComboBox>(dialog.get(), "primary");
    QVERIFY(!primary->isVisible());
    role->setCurrentIndex(role->findData(int(CollectorRole::Secondary)));
    QVERIFY(primary->isVisible());
    QCOMPARE(primary->count(), 2); // not this computer's own
    const auto *items = qobject_cast<QStandardItemModel *>(primary->model());
    QVERIFY(items);
    const int ofOffice = primary->findText(u"Office"_s);
    QVERIFY(ofOffice >= 0);
    QTRY_VERIFY_WITH_TIMEOUT(!items->item(ofOffice)->isEnabled(), kLongMs);
    QVERIFY2(items->item(ofOffice)->toolTip().contains("secondary"_L1),
             qPrintable(items->item(ofOffice)->toolTip()));
    QVERIFY(items->item(primary->findText(u"Home"_s))->isEnabled());
    primary->setCurrentIndex(primary->findText(u"Home"_s));
    const auto *change = part<QLabel>(dialog.get(), "roleChange");
    QVERIFY(change->isVisible());
    QVERIFY2(change->text().contains("\"Home\""_L1), qPrintable(change->text()));
    QVERIFY2(change->text().contains("replaced"_L1), qPrintable(change->text()));

    // It waits for the yes there, with the window open.
    part<QPushButton>(dialog.get(), "ok")->click();
    QTRY_VERIFY_WITH_TIMEOUT(change->text().contains("Waiting for the yes of \"Home\""_L1),
                             kLongMs);
    QTRY_COMPARE_WITH_TIMEOUT(home.machines().list().first().secondary, u"asked"_s, kLongMs);
    QVERIFY(dialog->isVisible());
    QVERIFY(!role->isEnabled());
    QCOMPARE(collector.role(), CollectorRole::Primary);
    QVERIFY(home.machines().allowSecondary(home.machines().list().first().id, true));
    QVERIFY(waitUntil([&dialog] { return !dialog->isVisible(); }, kLong));

    const auto known = pairedWith(*m_paths, u"Home"_s);
    QVERIFY(known);
    QCOMPARE(kindOfToken(known->collectorToken), TokenKind::Collector);
    QCOMPARE(collector.role(), CollectorRole::Secondary);
    QCOMPARE(collector.primary(), u"Home"_s);
    QCOMPARE(collector.primaryId(), known->id.toString());
    QTRY_VERIFY_WITH_TIMEOUT(collector.starter().state() == State::Running &&
                                 collector.starter().processId() != first,
                             kLongMs);
    QTRY_VERIFY_WITH_TIMEOUT(askCollector(*m_paths, "GET", "/settings")
                                     .json()
                                     .value_or(QJsonObject())["copy"_L1]["state"_L1] == "copied"_L1,
                             kLongMs);
    dialog.reset();
    collector.stopNow();
}

// A secondary that its primary removed, and then Make This the Primary (docs/one-app.md, "When the
// primary is gone for good"): it keeps what it has, and its settings are its own.
void ProgramTraysTest::makesThisThePrimary()
{
    using State = CollectorStarter::State;
    const LeftOver left{*m_paths};
    QVERIFY(makePrimary(*m_paths));
    const TestFolder other;
    const AppPaths there(other.path());
    QVERIFY(configure(there, named(u"Home"_s)));
    Collector home(there, Collector::Options());
    QVERIFY2(home.start() == InstanceLock::Result::Taken, qPrintable(home.errorString()));
    QCOMPARE(askCollector(there, "POST", "/categories", {{"name"_L1, "Garden"_L1}}).status, 201);
    const QJsonObject gitlab{
        {"host"_L1, "gitlab.example"_L1}, {"kind"_L1, "gitlab"_L1}, {"token"_L1, "SECRET-1"_L1}};
    QVERIFY(askCollector(there, "POST", "/forges/tokens", gitlab).status < 300);

    Watcher watcher(*m_paths, Watcher::Options());
    QCOMPARE(watcher.start(), InstanceLock::Result::Taken);
    TestOwnCollector collector(*m_paths, quickCollector());
    QTRY_COMPARE_WITH_TIMEOUT(collector.starter().state(), State::Running, kLongMs);
    QVERIFY(pairQuietly(*m_paths, home));
    QVERIFY(home.machines().allowSecondary(home.machines().list().first().id, true));
    QVERIFY(takeSecondaryToken(*m_paths, u"Home"_s, home.port()));
    const auto known = pairedWith(*m_paths, u"Home"_s);
    QVERIFY(known);
    QString error;
    QVERIFY2(collector.becomeSecondary(u"Home"_s, known->id.toString(), &error), qPrintable(error));
    QJsonObject settings;
    const auto copyIs = [this, &settings](QLatin1StringView state) {
        settings = askCollector(*m_paths, "GET", "/settings").json().value_or(QJsonObject());
        return settings["copy"_L1]["state"_L1] == state;
    };
    QVERIFY2(waitUntil([&] { return copyIs("copied"_L1); }, kLong),
             QJsonDocument(settings).toJson().constData());
    const auto file = [this] {
        QFile in(m_paths->configFile(App::Collector));
        return in.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(in.readAll()).object()
                                            : QJsonObject();
    };
    QCOMPARE(file()["forges"_L1].toArray(), QJsonArray{gitlab});

    // Offered on a secondary.
    const auto open = [this, &watcher, &collector] {
        auto dialog = std::make_unique<WatcherSettingsDialog>(watcher, *m_paths, QDir::homePath(),
                                                              &collector);
        dialog->show();
        dialog->showPage(WatcherSettingsDialog::kCollectorPage);
        return dialog;
    };
    auto dialog = open();
    QVERIFY(waitUntil([&dialog] { return dialog->isLoaded(); }, kLong));
    QVERIFY(part<QPushButton>(dialog.get(), "makePrimary")->isVisible());
    dialog.reset();

    // Removed by its primary: the copied tokens go, the rest stays as it was, and it says what
    // can be done.
    QVERIFY(home.machines().remove(home.machines().list().first().id));
    QVERIFY2(waitUntil([&] { return copyIs("revoked"_L1); }, kLong),
             QJsonDocument(settings).toJson().constData());
    QVERIFY(!file().contains("forges"_L1));
    QCOMPARE(settings["role"_L1].toString(), u"secondary"_s);
    QCOMPARE(settings["categories"_L1]["categories"_L1].toArray().size(), 1);
    QCOMPARE(askCollector(*m_paths, "PUT", "/settings",
                          {{"rules"_L1, QJsonObject{{"stuck"_L1, "2h"_L1}}}})
                 .json()
                 .value_or(QJsonObject())["error"_L1]
                 .toString(),
             u"read_only"_s);
    collector.refresh();
    QTRY_VERIFY_WITH_TIMEOUT(
        collector.view().lines.join(u'\n').contains("copies from \"Home\" no more"_L1), kLongMs);
    dialog = open();
    QVERIFY(waitUntil([&dialog] { return dialog->isLoaded(); }, kLong));
    const auto *copyState = part<QLabel>(dialog.get(), "copyState");
    QVERIFY2(copyState->text().contains("removed from \"Home\""_L1), qPrintable(copyState->text()));
    QVERIFY2(copyState->text().contains("Make This the Primary"_L1), qPrintable(copyState->text()));
    QVERIFY(!part<DurationField>(dialog.get(), "stuckLimit")->isEnabled());

    // The question says what happens, and Cancel changes nothing.
    auto *makePrimary = part<QPushButton>(dialog.get(), "makePrimary");
    QVERIFY(makePrimary->isVisible());
    const qint64 first = collector.starter().processId();
    const auto question = [&dialog] {
        return dialog->findChild<QMessageBox *>(u"makePrimaryQuestion"_s);
    };
    makePrimary->click();
    QTRY_VERIFY(question() && question()->isVisible());
    QVERIFY2(question()->text().contains("\"Home\""_L1), qPrintable(question()->text()));
    QVERIFY(question()->informativeText().contains("asked first"_L1));
    QVERIFY(question()->informativeText().contains("This computer moves to it"_L1));
    question()->reject();
    QTRY_VERIFY(!question());
    QCOMPARE(collector.role(), CollectorRole::Secondary);
    makePrimary->click();
    QTRY_VERIFY(question() && question()->isVisible());
    part<QPushButton>(question(), "makePrimaryYes")->click();

    // This computer's own dashboard follows it. Read before anything waits: Watcher tries the move
    // once the new primary answers, which refuses it here, and a move that is refused leaves the
    // list.
    QString listError;
    const auto list = PairedList(*m_paths).load(&listError);
    QVERIFY2(list && !list->collectors.isEmpty(), qPrintable(listError));
    QVERIFY(list->collectors.first().isLocal);
    QVERIFY(list->find(known->id)); // the old one stays, until the move is made
    // The click was this computer's yes to the move.
    QCOMPARE(list->moving.size(), 1);
    QVERIFY(list->moving.first().from == known->id);
    QVERIFY(list->moving.first().to == list->collectors.first().id);

    // The primary now, which starts again, and whose settings are changed here.
    QCOMPARE(collector.role(), CollectorRole::Primary);
    QVERIFY(!makePrimary->isVisible());
    auto *role = part<QComboBox>(dialog.get(), "role");
    QCOMPARE(CollectorRole(role->currentData().toInt()), CollectorRole::Primary);
    const auto *items = qobject_cast<QStandardItemModel *>(role->model());
    QVERIFY(items && items->item(role->findData(int(CollectorRole::Primary)))->isEnabled());
    QTRY_VERIFY_WITH_TIMEOUT(collector.starter().state() == State::Running &&
                                 collector.starter().processId() != first,
                             kLongMs);
    QVERIFY(waitUntil([&dialog] { return dialog->isLoaded(); }, kLong));
    QVERIFY(part<QLabel>(dialog.get(), "copyState")->isHidden());
    QVERIFY(part<QLabel>(dialog.get(), "copiedLimits")->isHidden());
    auto *stuck = part<DurationField>(dialog.get(), "stuckLimit");
    QVERIFY(stuck->isEnabled());
    QVERIFY(part<QCheckBox>(dialog.get(), "error")->isEnabled());
    stuck->setValue(std::chrono::hours(2));
    part<QPushButton>(dialog.get(), "ok")->click();
    QVERIFY(waitUntil([&dialog] { return !dialog->isVisible(); }, kLong));
    settings = askCollector(*m_paths, "GET", "/settings").json().value_or(QJsonObject());
    QCOMPARE(settings["role"_L1].toString(), u"primary"_s);
    QVERIFY(!settings.contains("copy"_L1));
    QCOMPARE(settings["rules"_L1]["stuck"_L1].toString(), u"2h"_s);
    QCOMPARE(settings["categories"_L1]["categories"_L1].toArray().size(), 1); // kept
    QVERIFY(file()["replaces"_L1]["fingerprint"_L1].toString() == known->id.toString());
    dialog.reset();
    collector.stopNow();
}

// docs/protocol.md, "Stepping down": while the old primary answers, Make This the Primary asks
// it first, and its owner says yes there.
void ProgramTraysTest::asksTheOldPrimaryFirst()
{
    using State = CollectorStarter::State;
    const LeftOver left{*m_paths};
    QVERIFY(makePrimary(*m_paths));
    const TestFolder other;
    const AppPaths there(other.path());
    QVERIFY(configure(there, named(u"Home"_s)));
    auto home = std::make_unique<Collector>(there, Collector::Options());
    QVERIFY2(home->start() == InstanceLock::Result::Taken, qPrintable(home->errorString()));
    const quint16 port = home->port();

    Watcher watcher(*m_paths, Watcher::Options());
    QCOMPARE(watcher.start(), InstanceLock::Result::Taken);
    TestOwnCollector collector(*m_paths, quickCollector());
    QTRY_COMPARE_WITH_TIMEOUT(collector.starter().state(), State::Running, kLongMs);
    QVERIFY(pairQuietly(*m_paths, *home));
    const qint64 laptop = home->machines().list().first().id;
    QVERIFY(home->machines().allowSecondary(laptop, true));
    QVERIFY(takeSecondaryToken(*m_paths, u"Home"_s, port));
    const auto known = pairedWith(*m_paths, u"Home"_s);
    QVERIFY(known);
    QString error;
    QVERIFY2(collector.becomeSecondary(u"Home"_s, known->id.toString(), &error), qPrintable(error));
    // Its collector has named itself to the primary, which it does as it copies.
    QVERIFY(waitUntil([&] { return home->machines().collectorOf(laptop).has_value(); }, kLong));

    auto dialog =
        std::make_unique<WatcherSettingsDialog>(watcher, *m_paths, QDir::homePath(), &collector);
    dialog->setStepDownOptions({.ask = {.askEvery = std::chrono::milliseconds(200),
                                        .answerLimit = std::chrono::seconds(5)}});
    dialog->show();
    dialog->showPage(WatcherSettingsDialog::kCollectorPage);
    QVERIFY(waitUntil([&dialog] { return dialog->isLoaded(); }, kLong));
    auto *makePrimary = part<QPushButton>(dialog.get(), "makePrimary");
    auto *anyway = part<QPushButton>(dialog.get(), "makePrimaryAnyway");
    const auto *said = part<QLabel>(dialog.get(), "roleChange");
    const auto ask = [&dialog, makePrimary] {
        makePrimary->click();
        QMessageBox *question = nullptr;
        QTRY_VERIFY((question = dialog->findChild<QMessageBox *>(u"makePrimaryQuestion"_s)) &&
                    question->isVisible());
        part<QPushButton>(question, "makePrimaryYes")->click();
    };
    const auto questions = [&home] {
        return home->stepDown().status().value("questions"_L1).toArray().size();
    };

    // Its owner says no: it stays a secondary.
    ask();
    QTRY_VERIFY2(said->text().contains("Waiting for the yes of \"Home\""_L1),
                 qPrintable(said->text()));
    QVERIFY(!makePrimary->isEnabled());
    QVERIFY(anyway->isHidden());
    QVERIFY(waitUntil([&] { return questions() == 1; }, kLong));
    home->stepDown().answer(laptop, false, StepDown::Then::Off);
    QTRY_VERIFY_WITH_TIMEOUT(said->text().contains("said no"_L1), kLongMs);
    QCOMPARE(collector.role(), CollectorRole::Secondary);
    QVERIFY(makePrimary->isEnabled());

    // Asked again, it stops answering: it may be made the primary anyway. Back, it is asked again.
    ask();
    QVERIFY(waitUntil([&] { return questions() == 1; }, kLong));
    // And its answer has arrived: one that never answered would be taken for gone.
    QTRY_VERIFY2_WITH_TIMEOUT(said->text().contains("Waiting for the yes of \"Home\""_L1),
                              qPrintable(said->text()), kLongMs);
    home.reset();
    QTRY_VERIFY_WITH_TIMEOUT(anyway->isVisible(), kLongMs);
    QVERIFY2(said->text().contains("does not answer"_L1), qPrintable(said->text()));
    QCOMPARE(collector.role(), CollectorRole::Secondary);
    QVERIFY(configure(there, named(u"Home"_s, port)));
    home = std::make_unique<Collector>(there, Collector::Options());
    QVERIFY2(home->start() == InstanceLock::Result::Taken, qPrintable(home->errorString()));
    QTRY_VERIFY_WITH_TIMEOUT(anyway->isHidden(), kLongMs);
    QVERIFY(waitUntil([&] { return questions() == 1; }, kLong));

    // Its owner says yes, and as it has no computer of its own it is turned off. This one takes
    // its last list of machines, and becomes the primary.
    const qint64 first = collector.starter().processId();
    home->stepDown().answer(laptop, true, StepDown::Then::Off);
    QTRY_COMPARE_WITH_TIMEOUT(collector.role(), CollectorRole::Primary, kLongMs);
    QTRY_VERIFY_WITH_TIMEOUT(collector.starter().state() == State::Running &&
                                 collector.starter().processId() != first,
                             kLongMs);
    QString configError;
    const auto config = CollectorConfig::load(there, configError);
    QVERIFY2(config, qPrintable(configError));
    QCOMPARE(config->role, CollectorConfig::Role::Off);
    QVERIFY(config->replacedBy);
    const auto own = LocalPairing::read(m_paths->dataFolder(App::Collector), &configError);
    QVERIFY2(own, qPrintable(configError));
    QCOMPARE(config->replacedBy->fingerprint, own->fingerprint);
    dialog.reset();
    collector.stopNow();
}

// docs/protocol.md, "Stepping down": the collector of this computer is the old primary, whose user
// answers here; then it is what that answer made it.
void ProgramTraysTest::followsItsCollectorThatSteppedDown()
{
    using State = CollectorStarter::State;
    const LeftOver left{*m_paths};
    QVERIFY(makePrimary(*m_paths));
    Watcher watcher(*m_paths, Watcher::Options());
    QCOMPARE(watcher.start(), InstanceLock::Result::Taken);
    OwnCollector::Options options = quickCollector();
    options.afterSteppingDown = std::chrono::milliseconds(100);
    TestOwnCollector collector(*m_paths, options);
    FakeTrayPlace place;
    Tray::Timing timing;
    timing.look = std::chrono::milliseconds(20);
    Tray tray(watcherTray(watcher, *m_paths, &collector), place.place(), timing);
    QTRY_COMPARE_WITH_TIMEOUT(collector.starter().state(), State::Running, kLongMs);
    const auto local = LocalPairing::read(m_paths->dataFolder(App::Collector), nullptr);
    QVERIFY(local);

    // Another computer pairs with it, and its collector is a secondary of it.
    const std::unique_ptr<PinnedClient> owner = PairMachineDialog::ownerOf(*m_paths);
    QVERIFY(owner);
    const TestFolder other;
    const AppPaths laptop(other.path());
    {
        PairMachineDialog allowing(PairMachineDialog::ownerOf(*m_paths));
        allowing.show();
        // The window opens pairing as it shows, which takes a request.
        QVERIFY(waitUntil(
            [&] {
                return call(*owner, "GET", "/pairing").json().value_or(QJsonObject())["open"_L1] ==
                       QJsonValue(true);
            },
            kLong));
        CollectorPairer pairer(laptop);
        QObject::connect(&pairer, &CollectorPairer::numberReady, &pairer,
                         &CollectorPairer::confirm);
        bool paired = false;
        QObject::connect(&pairer, &CollectorPairer::paired, &pairer, [&paired] { paired = true; });
        QVERIFY(pairer.connectTo(u"127.0.0.1:%1"_s.arg(local->port)));
        auto *yes = allowing.findChild<QPushButton *>(u"allow"_s);
        QTRY_VERIFY_WITH_TIMEOUT(yes->isVisible() && yes->isEnabled(), kLongMs);
        yes->click();
        QVERIFY(waitUntil([&paired] { return paired; }, kLong));
    }
    const QJsonArray machines =
        call(*owner, "GET", "/machines").json().value_or(QJsonObject())["machines"_L1].toArray();
    qint64 id = 0;
    for (const QJsonValue &one : machines) {
        if (!one["local"_L1].toBool())
            id = one["id"_L1].toInteger();
    }
    QVERIFY(id > 0);
    const QByteArray path = "/machines/" + QByteArray::number(id);
    QCOMPARE(call(*owner, "PUT", path + "/secondary", {{"allow"_L1, true}}).status, 200);
    QString error;
    const auto list = PairedList(laptop).load(&error);
    QVERIFY2(list && list->collectors.size() == 1, qPrintable(error));
    const KnownCollector known = list->collectors.first();
    PinnedClient asking(known.id);
    asking.setAddress(u"127.0.0.1"_s, local->port);
    asking.setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
    asking.setToken(known.uiToken);
    const QByteArray token = call(asking, "POST", "/machines/this/secondary")
                                 .json()
                                 .value_or(QJsonObject())["collector_token"_L1]
                                 .toString()
                                 .toLatin1();
    QVERIFY(!token.isEmpty());
    asking.setToken(token);
    const Fingerprint laptopKey = Fingerprint::ofPublicKey("laptop's collector");
    QCOMPARE(call(asking, "PUT", "/machines/this/collector",
                  {{"name"_L1, "Laptop"_L1}, {"fingerprint"_L1, laptopKey.toString()}})
                 .status,
             204);

    // It asks to take the place of this one: the icon says so, and offers the answer.
    QCOMPARE(call(asking, "POST", "/machines/this/primary", {{"since"_L1, QJsonValue::Null}})
                 .json()
                 .value_or(QJsonObject())["state"_L1]
                 .toString(),
             u"asked"_s);
    collector.refresh();
    QTRY_COMPARE_WITH_TIMEOUT(collector.stepDownQuestion(), u"Laptop"_s, kLongMs);
    QVERIFY(
        collector.view().lines.join(u'\n').contains("\"Laptop\" asks to become the primary"_L1));
    emit tray.menu().aboutToShow();
    QVERIFY(hasEntry(tray.menu(), u"Answer Laptop About the Primary"_s));

    // The yes, and it is turned off, as this computer's own machine never paired with it.
    QCOMPARE(
        call(*owner, "PUT", path + "/primary", {{"allow"_L1, true}, {"then"_L1, "off"_L1}}).status,
        200);
    QTRY_VERIFY_WITH_TIMEOUT(
        collector.starter().state() == State::Off && !collector.starter().isStopping(), kLongMs);
    QCOMPARE(collector.role(), CollectorRole::Off);
    QVERIFY(!isProgramRunning(*m_paths, App::Collector));
    QVERIFY(collector.stepDownQuestion().isEmpty());
}

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    ProgramTraysTest test;
    return QTest::qExec(&test, withPart(ProgramTraysTest::staticMetaObject, app.arguments()));
}
#include "tst_programtrays.moc"
