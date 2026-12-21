// The menus of the two programs, over the real Reporter and the real collector.
#include "FakeTrayPlace.h"
#include "collector/Collector.h"
#include "collector/CollectorConfig.h"
#include "collector/PairingDesk.h"
#include "dialogs/ConnectDialog.h"
#include "dialogs/DurationField.h"
#include "dialogs/ForgeTokensDialog.h"
#include "dialogs/MachinesDialog.h"
#include "dialogs/PairMachineDialog.h"
#include "paired/CollectorWatch.h"
#include "platform/channel/StopProgram.h"
#include "platform/core/PrivateFiles.h"
#include "reporter/Reporter.h"
#include "reporter/TrackingPause.h"
#include "secure/Tls.h"
#include "support/AskCollector.h"
#include "support/Program.h"
#include "support/TestFolder.h"
#include "support/Wait.h"
#include "tray/AgentsDialog.h"
#include "tray/CollectorSettingsDialog.h"
#include "tray/CollectorTray.h"
#include "tray/OwnCollector.h"
#include "tray/ReporterSettingsDialog.h"
#include "tray/ReporterTray.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTabWidget>
#include <QTcpServer>
#include <QTreeWidget>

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

bool makePrimary(const AppPaths &paths)
{
    const QString folder = paths.dataFolder(App::Collector);
    if (!ensurePrivateFolder(folder))
        return false;
    QFile file(QDir(folder).filePath(u"config.json"_s));
    const QByteArray config = R"({"role": "primary", "listen": "127.0.0.1", "port": 0})";
    return file.open(QIODevice::WriteOnly) && file.write(config) == config.size();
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
    void reporter();
    void reporterSettings();
    void reporterOfATestCopy();
    void collector();
    void collectorSettings();
    void pairsFromTheMenus();
    void oneApp();
    void oneAppSettings();

private:
    std::unique_ptr<TestFolder> m_folder;
    std::unique_ptr<AppPaths> m_paths;
};

void ProgramTraysTest::reporter()
{
    Reporter::Options options;
    options.tray = true;
    options.autostart = std::make_unique<FakeAutostart>();
    Reporter reporter(*m_paths, std::move(options));
    QCOMPARE(reporter.start(), InstanceLock::Result::Taken);
    QCOMPARE(reporter.status().value("tray"_L1), QJsonValue(true));
    FakeTrayPlace place;
    Tray tray(reporterTray(reporter, *m_paths), place.place(), Tray::Timing());
    QVERIFY(place.icon->toolTip.contains("No collector is paired"_L1));
    QVERIFY(tray.menu().actions().first()->text() != "High Raven Reporter"_L1); // a test copy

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

void ProgramTraysTest::reporterSettings()
{
    Reporter::Options options;
    options.tray = true;
    options.autostart = std::make_unique<FakeAutostart>();
    Reporter reporter(*m_paths, std::move(options));
    QCOMPARE(reporter.start(), InstanceLock::Result::Taken);
    FakeTrayPlace place;
    Tray tray(reporterTray(reporter, *m_paths), place.place(), Tray::Timing());
    const auto open = [&tray] {
        entry(tray.menu(), u"Settings"_s)->trigger();
        return shownOf<ReporterSettingsDialog>().value(0);
    };

    // Nothing is written for a look.
    ReporterSettingsDialog *dialog = open();
    QVERIFY(dialog);
    part<QPushButton>(dialog, "ok")->click();
    QVERIFY(!dialog->isVisible());
    QVERIFY(!QFile::exists(m_paths->configFile(App::Reporter)));
    QVERIFY(!QFile::exists(m_paths->reporterStartFile()));

    dialog = open();
    part<QCheckBox>(dialog, "automatic")->setChecked(true);
    part<QSpinBox>(dialog, "interval")->setValue(0);
    part<QSpinBox>(dialog, "heartbeat")->setValue(5);
    auto *claude = part<QLineEdit>(dialog, "claude");
    claude->setText(u"nowhere/claude"_s);
    part<QPushButton>(dialog, "ok")->click();
    QVERIFY(dialog->isVisible()); // there is no such program, and so nothing has changed
    QVERIFY(claude->isVisible()); // its page is in front
    QVERIFY(part<QLabel>(dialog, "problem")->isVisible());
    QVERIFY(!QFile::exists(m_paths->configFile(App::Reporter)));
    claude->clear();
    part<QPushButton>(dialog, "ok")->click();
    QVERIFY(!dialog->isVisible());

    QCOMPARE(reporter.config().heartbeat, std::chrono::seconds(5));
    QCOMPARE(reporter.status()["summaries"_L1]["automatic"_L1], QJsonValue(true));
    QString error;
    const auto written = ReporterConfig::load(*m_paths, error);
    QVERIFY2(written, qPrintable(error));
    QCOMPARE(*written, reporter.config());

    // Cancel leaves everything, and so does Escape on a page that is a dialog itself.
    dialog = open();
    part<QCheckBox>(dialog, "automatic")->setChecked(false);
    dialog->showPage(ReporterSettingsDialog::kAgentsPage);
    auto *agents = dialog->findChild<AgentsDialog *>();
    QVERIFY(agents && agents->isVisible());
    QTest::keyClick(agents, Qt::Key_Escape);
    QVERIFY(!dialog->isVisible());
    QVERIFY(reporter.config().summaries.automatic);

    // Hooks start what the logon entry starts.
    dialog = open();
    part<QCheckBox>(dialog, "startAtSignIn")->setChecked(true);
    part<QPushButton>(dialog, "ok")->click();
    QCOMPARE(reporter.autostart()->state(), Autostart::State::On);
    QFile file(m_paths->reporterStartFile());
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QString program = QJsonDocument::fromJson(file.readAll())["program"_L1].toString();
    QVERIFY2(program.contains("highraven-reporter-tray"_L1), qPrintable(program));
    file.close();
    dialog = open();
    part<QCheckBox>(dialog, "startAtSignIn")->setChecked(false);
    part<QPushButton>(dialog, "ok")->click();
    QVERIFY(!QFile::exists(m_paths->reporterStartFile()));
}

void ProgramTraysTest::reporterOfATestCopy()
{
    Reporter reporter(*m_paths, Reporter::systemOptions(*m_paths, true));
    QCOMPARE(reporter.start(), InstanceLock::Result::Taken);
    FakeTrayPlace place;
    Tray tray(reporterTray(reporter, *m_paths), place.place(), Tray::Timing());
    entry(tray.menu(), u"Settings"_s)->trigger();
    const ReporterSettingsDialog *dialog = shownOf<ReporterSettingsDialog>().value(0);
    QVERIFY(dialog);
    QVERIFY(!part<QCheckBox>(dialog, "startAtSignIn")->isEnabled());
}

void ProgramTraysTest::collector()
{
    Collector::Options options;
    options.tray = true;
    options.autostart = std::make_unique<FakeAutostart>();
    QVERIFY(letTheSystemChooseThePort(*m_paths));
    Collector collector(*m_paths, std::move(options));
    QVERIFY2(collector.start() == InstanceLock::Result::Taken, qPrintable(collector.errorString()));
    FakeTrayPlace place;
    Tray tray(collectorTray(collector, *m_paths), place.place(), Tray::Timing());
    QVERIFY(place.icon->toolTip.contains("Listening at"_L1));
    QVERIFY(!entry(tray.menu(), u"No machine is paired"_s)->isEnabled());

    // Its settings window speaks to it as a program beside it would, and has it start again.
    const QSignalSpy restarts(&collector, &Collector::restartWanted);
    entry(tray.menu(), u"Settings"_s)->trigger();
    CollectorSettingsDialog *dialog = shownOf<CollectorSettingsDialog>().value(0);
    QVERIFY(dialog);
    QVERIFY(waitUntil([dialog] { return dialog->isLoaded(); }, kLong));
    QVERIFY(part<QCheckBox>(dialog, "startAtSignIn")->isEnabled());
    part<QCheckBox>(dialog, "error")->setChecked(true);
    part<QLineEdit>(dialog, "name")->setText(u"Attic"_s);
    part<QPushButton>(dialog, "ok")->click();
    QVERIFY(waitUntil([dialog] { return !dialog->isVisible(); }, kLong));
    QVERIFY(collector.config().notices.error);
    QCOMPARE(restarts.count(), 1);
}

// The settings window over the collector program in a process of its own, as the one app will have
// it (docs/one-app.md).
void ProgramTraysTest::collectorSettings()
{
    QVERIFY(letTheSystemChooseThePort(*m_paths));
    Program collector(u"highraven-collector"_s, {u"--data"_s, m_folder->path(), u"run"_s});
    collector.start();
    QVERIFY2(collector.waitForOutput("running for"), collector.errorOutput().constData());
    FakeAutostart autostart;
    const auto open = [this, &autostart] {
        auto dialog = std::make_unique<CollectorSettingsDialog>(*m_paths, u"Home"_s, &autostart);
        dialog->show();
        return dialog;
    };
    const auto isLoaded = [](const CollectorSettingsDialog &dialog) {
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

    // Nothing is written for a look.
    const QByteArray asItWas = file();
    auto dialog = open();
    QVERIFY(isLoaded(*dialog));
    QCOMPARE(part<QSpinBox>(dialog.get(), "port")->value(), 0);
    QCOMPARE(part<QComboBox>(dialog.get(), "listen")->currentData().toString(), u"127.0.0.1"_s);
    part<QPushButton>(dialog.get(), "ok")->click();
    QVERIFY(isClosed(*dialog));
    QCOMPARE(file(), asItWas);

    // These count at once.
    dialog = open();
    QVERIFY(isLoaded(*dialog));
    const QSignalSpy restarts(dialog.get(), &CollectorSettingsDialog::restartWanted);
    part<QCheckBox>(dialog.get(), "startAtSignIn")->setChecked(true);
    part<QCheckBox>(dialog.get(), "error")->setChecked(true);
    part<DurationField>(dialog.get(), "after")->setValue(std::chrono::seconds(90));
    part<DurationField>(dialog.get(), "stuckLimit")->setValue(std::chrono::hours(1));
    part<DurationField>(dialog.get(), "archiveIdle")->setValue({});
    part<QLineEdit>(dialog.get(), "ntfy")->setText(u"no address"_s);
    part<QPushButton>(dialog.get(), "ok")->click();
    QVERIFY(dialog->isVisible());
    QVERIFY(part<QLineEdit>(dialog.get(), "ntfy")->isVisible()); // its page is in front
    QVERIFY(part<QLabel>(dialog.get(), "problem")->text().contains("ntfy"_L1));
    QCOMPARE(file(), asItWas);
    part<QLineEdit>(dialog.get(), "ntfy")->setText(u"https://ntfy.example/topic"_s);
    QTest::keyClicks(part<QLineEdit>(dialog.get(), "ntfyToken"), u"tk_example"_s);
    part<QPushButton>(dialog.get(), "ok")->click();
    QVERIFY(isClosed(*dialog));
    QCOMPARE(autostart.state(), Autostart::State::On);
    const QJsonObject expected{
        {"listen"_L1, "127.0.0.1"_L1},
        {"port"_L1, 0},
        {"notify"_L1, QJsonObject{{"error"_L1, true}, {"after"_L1, "90s"_L1}}},
        {"rules"_L1, QJsonObject{{"stuck"_L1, "1h"_L1}, {"archive_idle"_L1, "0"_L1}}},
        {"ntfy"_L1, QJsonObject{{"address"_L1, "https://ntfy.example/topic"_L1},
                                {"token"_L1, "tk_example"_L1}}}};
    QCOMPARE(QJsonDocument::fromJson(file()).object(), expected);
    // The collector runs with them.
    QJsonObject now = settings();
    QCOMPARE(now["rules"_L1]["stuck"_L1].toString(), u"1h"_s);
    QCOMPARE(now["notify"_L1]["error"_L1].toBool(), true);
    QCOMPARE(now["ntfy"_L1]["address"_L1].toString(), u"https://ntfy.example/topic"_s);
    QVERIFY(now["ntfy"_L1]["has_token"_L1].toBool());
    QVERIFY(!QJsonDocument(now).toJson().contains("tk_example"));
    QCOMPARE(restarts.count(), 0);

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
    QJsonObject written = QJsonDocument::fromJson(file()).object();
    QCOMPARE(written["ntfy"_L1]["token"_L1].toString(), u"tk_example"_s);
    QCOMPARE(written["rules"_L1]["stale"_L1].toString(), u"1d"_s);
    QCOMPARE(settings()["rules"_L1]["stale"_L1].toString(), u"1d"_s);

    // A port that is taken would leave no collector.
    QTcpServer other;
    QVERIFY(other.listen(QHostAddress::LocalHost));
    dialog = open();
    QVERIFY(isLoaded(*dialog));
    const QSignalSpy restartsNow(dialog.get(), &CollectorSettingsDialog::restartWanted);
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
    QCOMPARE(restartsNow.count(), 0);
    part<QSpinBox>(dialog.get(), "port")->setValue(0);
    QVERIFY(!restart->isVisible());
    part<QLineEdit>(dialog.get(), "name")->setText(u"Attic"_s);
    QVERIFY(restart->isVisible());
    ok->click();
    QVERIFY(isClosed(*dialog));
    QCOMPARE(QJsonDocument::fromJson(file())["name"_L1].toString(), u"Attic"_s);
    QCOMPARE(restartsNow.count(), 1);

    // Until it starts again, which is for whoever started it, the window says that it has to.
    dialog = open();
    QVERIFY(isLoaded(*dialog));
    QCOMPARE(part<QLineEdit>(dialog.get(), "name")->text(), u"Attic"_s);
    QVERIFY(part<QLabel>(dialog.get(), "restart")->isVisible());
    const QSignalSpy wanted(dialog.get(), &CollectorSettingsDialog::restartWanted);
    part<QPushButton>(dialog.get(), "ok")->click();
    QVERIFY(isClosed(*dialog));
    QCOMPARE(wanted.count(), 1);
    QVERIFY(collector.stop());
}

// Neither dialog holds up its program, so both can be in this one.
void ProgramTraysTest::pairsFromTheMenus()
{
    const TestFolder other;
    const AppPaths there(other.path());
    QVERIFY(letTheSystemChooseThePort(there));
    Collector collector(there, Collector::Options());
    QVERIFY2(collector.start() == InstanceLock::Result::Taken, qPrintable(collector.errorString()));
    Reporter reporter(*m_paths, Reporter::Options());
    QCOMPARE(reporter.start(), InstanceLock::Result::Taken);
    FakeTrayPlace place;
    auto collectorIcon =
        std::make_unique<Tray>(collectorTray(collector, there), place.place(), Tray::Timing());
    FakeTrayPlace otherPlace;
    Tray reporterIcon(reporterTray(reporter, *m_paths), otherPlace.place(), Tray::Timing());

    entry(collectorIcon->menu(), u"Pair a Machine"_s)->trigger();
    QTRY_VERIFY(collector.pairing().isOpen());
    entry(reporterIcon.menu(), u"Connect to a Collector"_s)->trigger();
    entry(reporterIcon.menu(), u"Connect to a Collector"_s)->trigger(); // the same one again
    QCOMPARE(shownOf<ConnectDialog>().size(), 1);
    QCOMPARE(shownOf<ReporterSettingsDialog>().size(), 0); // in no test by itself
    ConnectDialog *connecting = shownOf<ConnectDialog>().first();
    connecting->findChild<QLineEdit *>(u"address"_s)
        ->setText(u"127.0.0.1:%1"_s.arg(collector.port()));
    connecting->findChild<QPushButton *>(u"next"_s)->click();
    PairMachineDialog *allowing = shownOf<PairMachineDialog>().value(0);
    QVERIFY(allowing);
    auto *yes = allowing->findChild<QPushButton *>(u"allow"_s);
    QTRY_VERIFY(yes->isVisible() && yes->isEnabled());
    yes->click();
    connecting->findChild<QPushButton *>(u"next"_s)->click();
    QTRY_COMPARE(shownOf<ConnectDialog>().size(), 0);
    QTRY_COMPARE(reporter.collectors().links().size(), std::size_t(1));
    QTRY_VERIFY(reporter.collectors().links().front()->isAnswering());
    QCOMPARE(collector.status()["machines"_L1].toInteger(), 1);

    entry(collectorIcon->menu(), u"Settings"_s)->trigger();
    const CollectorSettingsDialog *settings = shownOf<CollectorSettingsDialog>().value(0);
    QVERIFY(settings);
    auto *pages = settings->findChild<QTabWidget *>();
    const auto *machines = settings->findChild<MachinesDialog *>();
    QVERIFY(machines);
    pages->setCurrentIndex(pages->indexOf(machines));
    QTRY_COMPARE(machines->findChild<QTreeWidget *>()->topLevelItemCount(), 1);
    const auto *tokens = settings->findChild<ForgeTokensDialog *>();
    QVERIFY(tokens);
    pages->setCurrentIndex(pages->indexOf(tokens));
    QTRY_VERIFY(part<QPushButton>(tokens, "addToken")->isEnabled()); // the collector has answered

    // The dialogs go with their icon, before the collector that they speak to.
    collectorIcon.reset();
    QCOMPARE(shownOf<CollectorSettingsDialog>().size(), 0);
    QCOMPARE(shownOf<PairMachineDialog>().size(), 0);
}

// docs/one-app.md, "The icon and the settings".
void ProgramTraysTest::oneApp()
{
    using State = CollectorStarter::State;
    const LeftOver left{*m_paths};
    QVERIFY(makePrimary(*m_paths));
    Reporter reporter(*m_paths, Reporter::Options());
    QCOMPARE(reporter.start(), InstanceLock::Result::Taken);
    OwnCollector collector(*m_paths, quickCollector());
    FakeTrayPlace place;
    Tray::Timing timing;
    timing.look = std::chrono::milliseconds(20);
    Tray tray(reporterTray(reporter, *m_paths, &collector), place.place(), timing);
    // One icon, with the lines of both: the tool tip is too short for them with a test folder.
    const auto shows = [&tray](const QString &part) {
        emit tray.menu().aboutToShow();
        return hasEntry(tray.menu(), part);
    };
    QTRY_VERIFY_WITH_TIMEOUT(shows(u"This computer's collector: running"_s), kLongMs);
    QVERIFY(place.icon->toolTip.contains("High Raven Reporter"_L1));
    QVERIFY(hasEntry(tray.menu(), u"Stop Reporter and Collector"_s));
    QVERIFY(hasEntry(tray.menu(), u"Connect to a Collector"_s));
    QVERIFY(!hasEntry(tray.menu(), u"Pair a Machine"_s)); // only programs of this computer reach it

    // Off: as Reporter alone.
    QString error;
    QVERIFY(collector.setRole(CollectorRole::Off, &error));
    QTRY_VERIFY_WITH_TIMEOUT(
        collector.starter().state() == State::Off && !collector.starter().isStopping(), kLongMs);
    QVERIFY(!isProgramRunning(*m_paths, App::Collector));
    emit tray.menu().aboutToShow();
    QVERIFY(hasEntry(tray.menu(), u"Stop Reporter"_s));
    QVERIFY(!hasEntry(tray.menu(), u"Stop Reporter and Collector"_s));
    QVERIFY(!shows(u"This computer's collector"_s));
}

void ProgramTraysTest::oneAppSettings()
{
    using State = CollectorStarter::State;
    const LeftOver left{*m_paths};
    QVERIFY(makePrimary(*m_paths));
    Reporter reporter(*m_paths, Reporter::Options());
    QCOMPARE(reporter.start(), InstanceLock::Result::Taken);
    OwnCollector collector(*m_paths, quickCollector());
    QTRY_COMPARE_WITH_TIMEOUT(collector.starter().state(), State::Running, kLongMs);
    FakeTrayPlace place;
    Tray tray(reporterTray(reporter, *m_paths, &collector), place.place(), Tray::Timing());
    const auto open = [&tray] {
        entry(tray.menu(), u"Settings"_s)->trigger();
        return shownOf<ReporterSettingsDialog>().value(0);
    };
    const auto isClosed = [](const QDialog *dialog) {
        return waitUntil([dialog] { return !dialog->isVisible(); }, kLong);
    };
    const auto file = [this] {
        QFile in(m_paths->configFile(App::Collector));
        return in.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(in.readAll()).object()
                                            : QJsonObject();
    };

    // Reporter's pages, then the collector's.
    ReporterSettingsDialog *dialog = open();
    QVERIFY(dialog);
    QVERIFY(waitUntil([dialog] { return dialog->isLoaded(); }, kLong));
    const auto *pages = dialog->findChild<QTabWidget *>();
    QStringList titles;
    for (int i = 0; i < pages->count(); ++i)
        titles << pages->tabText(i);
    QCOMPARE(titles, (QStringList{u"General"_s, u"Coding Agents"_s, u"Summaries"_s, u"Collector"_s,
                                  u"Paired Machines"_s, u"GitHub and GitLab"_s, u"Notifications"_s,
                                  u"Time Limits"_s}));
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
    dialog->showPage(ReporterSettingsDialog::kCollectorPage);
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
    role = part<QComboBox>(dialog, "role");
    QCOMPARE(CollectorRole(role->currentData().toInt()), CollectorRole::Off);
    role->setCurrentIndex(role->findData(int(CollectorRole::Primary)));
    part<QPushButton>(dialog, "ok")->click();
    QVERIFY(isClosed(dialog));
    QCOMPARE(file()["role"_L1].toString(), u"primary"_s);
    QTRY_COMPARE_WITH_TIMEOUT(collector.starter().state(), State::Running, kLongMs);
    collector.stopNow();
}

QTEST_MAIN(ProgramTraysTest)
#include "tst_programtrays.moc"
